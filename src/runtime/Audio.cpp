// license:GPLv3+

#include "Audio.h"
#include "Media.h"
#include "Runtime.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace
{

constexpr int kBlock = 128;
constexpr size_t kLeadFrames = 2048;
JSClassID gNodeClass = 0;

struct Event
{
   int type;
   double time;
   float value;
   double tc;
};

class Param
{
public:
   explicit Param(float v = 0)
      : value(v)
   {
   }

   float At(double t)
   {
      if (events.empty())
         return value;
      double prevT = 0;
      float prevV = value;
      size_t done = 0;
      for (size_t i = 0; i < events.size(); i++)
      {
         const Event& e = events[i];
         if (e.time > t)
         {
            if (e.type == 2 && e.time > prevT)
               return prevV + (e.value - prevV) * static_cast<float>((t - prevT) / (e.time - prevT));
            if (e.type == 3 && e.time > prevT && prevV * e.value > 0)
               return prevV * std::pow(e.value / prevV, static_cast<float>((t - prevT) / (e.time - prevT)));
            break;
         }
         if (e.type == 4)
         {
            const double end = i + 1 < events.size() ? std::min(events[i + 1].time, t) : t;
            prevV = e.value + (prevV - e.value) * static_cast<float>(std::exp(-(end - e.time) / std::max(1e-6, e.tc)));
         }
         else
            prevV = e.value;
         prevT = e.time;
         done = i;
      }
      if (done > 8 && events[done].time < t - 1.0 && events[done].type != 4)
      {
         value = events[done].value;
         events.erase(events.begin(), events.begin() + static_cast<long>(done) + 1);
         return prevV;
      }
      return prevV;
   }

   void Add(int type, double time, float v, double tc)
   {
      Event e { type, time, v, tc };
      auto it = std::upper_bound(events.begin(), events.end(), time, [](double t, const Event& x) { return t < x.time; });
      events.insert(it, e);
   }

   void Cancel(double time)
   {
      events.erase(std::remove_if(events.begin(), events.end(), [time](const Event& e) { return e.time >= time; }), events.end());
   }

   float value;
   std::vector<Event> events;
};

enum class Type
{
   Destination,
   Gain,
   Oscillator,
   Buffer,
   Media,
   Analyser,
   Panner,
   Pass,
   Compressor
};

struct Node
{
   int id = 0;
   Type type = Type::Pass;
   std::vector<Node*> inputs;
   std::vector<Node*> outputs;
   float out[2][kBlock] = {};
   uint64_t rendered = UINT64_MAX;
   bool jsAlive = true;
   bool ended = false;
   Param gain { 1 };
   Param frequency { 440 };
   Param detune { 0 };
   Param pan { 0 };
   Param playbackRate { 1 };
   int wave = 0;
   double start = -1;
   double stop = 1e30;
   double phase = 0;
   std::vector<std::vector<float>> buffer;
   double bufferRate = 48000;
   double bufferPos = 0;
   bool loop = false;
   std::weak_ptr<MediaPlayer> media;
   int fftSize = 2048;
   float minDb = -100, maxDb = -30, smoothing = 0.8f;
   std::vector<float> history;
   size_t historyPos = 0;
   std::vector<float> smoothed;
   Param threshold { -24 };
   Param knee { 30 };
   Param ratio { 12 };
   Param attack { 0.003f };
   Param release { 0.25f };
   Param reduction { 0 };
   std::vector<float> lookahead[2];
   size_t lookaheadPos = 0;
   float envelopeDb = 0;
};

struct DecodeJob
{
   JSValue resolve = JS_UNDEFINED;
   JSValue reject = JS_UNDEFINED;
   std::thread thread;
   std::atomic<bool> done { false };
   std::vector<float> left, right;
   std::string error;
};

struct Engine
{
   std::vector<std::unique_ptr<DecodeJob>> decodes;
   uint32_t rate = 48000;
   bool freeRunning = false;
   uint64_t block = 0;
   uint64_t frames = 0;
   double lastNow = -1;
   int nextId = 1;
   std::map<int, std::unique_ptr<Node>> nodes;
   Node* destination = nullptr;
   AudioRing ring { 8192 };
   std::recursive_mutex mutex;
};

Engine& E(JSContext* ctx)
{
   return *static_cast<Engine*>(GetRuntime(ctx)->audio);
}

double Now(const Engine& e)
{
   return static_cast<double>(e.frames) / e.rate;
}

void Pull(Engine& e, Node* n, jsrt* rt);

void SumInputs(Engine& e, Node* n, jsrt* rt)
{
   memset(n->out, 0, sizeof(n->out));
   for (Node* in : n->inputs)
   {
      Pull(e, in, rt);
      for (int c = 0; c < 2; c++)
         for (int i = 0; i < kBlock; i++)
            n->out[c][i] += in->out[c][i];
   }
}

float Wave(int wave, double phase)
{
   const double p = phase - std::floor(phase);
   switch (wave)
   {
   case 1: return p < 0.5 ? 1.f : -1.f;
   case 2: return static_cast<float>(2.0 * p - 1.0);
   case 3: return static_cast<float>(p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p);
   default: return static_cast<float>(std::sin(phase * 2.0 * M_PI));
   }
}

float CompressorCurveDb(float x, float threshold, float knee, float ratio)
{
   const float over = x - threshold;
   if (2.f * over < -knee)
      return x;
   if (knee > 0 && 2.f * std::fabs(over) <= knee)
   {
      const float k = over + knee / 2.f;
      return x + (1.f / ratio - 1.f) * k * k / (2.f * knee);
   }
   return threshold + over / ratio;
}

void Compress(Engine& e, Node* n, double t0)
{
   const float threshold = std::clamp(n->threshold.At(t0), -100.f, 0.f);
   const float knee = std::clamp(n->knee.At(t0), 0.f, 40.f);
   const float ratio = std::clamp(n->ratio.At(t0), 1.f, 20.f);
   const float attack = std::clamp(n->attack.At(t0), 0.f, 1.f);
   const float release = std::clamp(n->release.At(t0), 0.f, 1.f);
   const size_t delay = std::max<size_t>(1, static_cast<size_t>(0.006 * e.rate));
   if (n->lookahead[0].size() != delay)
   {
      n->lookahead[0].assign(delay, 0.f);
      n->lookahead[1].assign(delay, 0.f);
      n->lookaheadPos = 0;
   }
   const float attackCoef = attack > 0 ? std::exp(-1.f / (attack * static_cast<float>(e.rate))) : 0.f;
   const float releaseCoef = release > 0 ? std::exp(-1.f / (release * static_cast<float>(e.rate))) : 0.f;
   const float makeup = std::pow(10.f, -0.6f * CompressorCurveDb(0.f, threshold, knee, ratio) / 20.f);
   for (int i = 0; i < kBlock; i++)
   {
      const float l = n->out[0][i], r = n->out[1][i];
      const float peak = std::max(std::fabs(l), std::fabs(r));
      const float inDb = peak > 1e-6f ? 20.f * std::log10(peak) : -120.f;
      const float target = CompressorCurveDb(inDb, threshold, knee, ratio) - inDb;
      const float coef = target < n->envelopeDb ? attackCoef : releaseCoef;
      n->envelopeDb = target + (n->envelopeDb - target) * coef;
      const float g = std::pow(10.f, n->envelopeDb / 20.f) * makeup;
      n->out[0][i] = n->lookahead[0][n->lookaheadPos] * g;
      n->out[1][i] = n->lookahead[1][n->lookaheadPos] * g;
      n->lookahead[0][n->lookaheadPos] = l;
      n->lookahead[1][n->lookaheadPos] = r;
      n->lookaheadPos = (n->lookaheadPos + 1) % delay;
   }
   n->reduction.value = n->envelopeDb;
}

void Pull(Engine& e, Node* n, jsrt* rt)
{
   if (n->rendered == e.block)
      return;
   n->rendered = e.block;
   const double t0 = Now(e);
   const double dt = 1.0 / e.rate;
   switch (n->type)
   {
   case Type::Oscillator:
      memset(n->out, 0, sizeof(n->out));
      if (n->start < 0 || n->ended)
         break;
      for (int i = 0; i < kBlock; i++)
      {
         const double t = t0 + i * dt;
         if (t < n->start)
            continue;
         if (t >= n->stop)
         {
            n->ended = true;
            break;
         }
         const float f = n->frequency.At(t) * std::pow(2.f, n->detune.At(t) / 1200.f);
         const float s = Wave(n->wave, n->phase);
         n->out[0][i] = n->out[1][i] = s;
         n->phase += f * dt;
         if (n->phase > 1e6)
            n->phase -= std::floor(n->phase);
      }
      break;
   case Type::Buffer:
      memset(n->out, 0, sizeof(n->out));
      if (n->start < 0 || n->ended || n->buffer.empty())
         break;
      for (int i = 0; i < kBlock; i++)
      {
         const double t = t0 + i * dt;
         if (t < n->start)
            continue;
         const size_t len = n->buffer[0].size();
         if (t >= n->stop || (!n->loop && n->bufferPos >= len))
         {
            n->ended = true;
            break;
         }
         if (n->loop && len)
            n->bufferPos = std::fmod(n->bufferPos, static_cast<double>(len));
         const size_t idx = std::min(len - 1, static_cast<size_t>(n->bufferPos));
         n->out[0][i] = n->buffer[0][idx];
         n->out[1][i] = n->buffer[n->buffer.size() > 1 ? 1 : 0][idx];
         n->bufferPos += n->playbackRate.At(t) * n->bufferRate / e.rate;
      }
      break;
   case Type::Media:
   {
      memset(n->out, 0, sizeof(n->out));
      if (auto p = n->media.lock())
      {
         float tmp[kBlock * 2];
         const size_t got = p->ReadAudio(tmp, kBlock);
         const float v = p->Gain();
         for (size_t i = 0; i < got; i++)
         {
            n->out[0][i] = tmp[i * 2] * v;
            n->out[1][i] = tmp[i * 2 + 1] * v;
         }
      }
      break;
   }
   default:
      if (n->inputs.empty() && (n->type == Type::Gain || n->type == Type::Panner || n->type == Type::Pass))
      {
         memset(n->out, 0, sizeof(n->out));
         return;
      }
      SumInputs(e, n, rt);
      break;
   }
   if (n->type == Type::Gain)
   {
      for (int i = 0; i < kBlock; i++)
      {
         const float g = n->gain.At(t0 + i * dt);
         n->out[0][i] *= g;
         n->out[1][i] *= g;
      }
   }
   else if (n->type == Type::Panner)
   {
      for (int i = 0; i < kBlock; i++)
      {
         const float p = std::clamp(n->pan.At(t0 + i * dt), -1.f, 1.f);
         const float a = (p + 1.f) * static_cast<float>(M_PI) / 4.f;
         const float l = n->out[0][i], r = n->out[1][i];
         n->out[0][i] = (l + (p < 0 ? r : 0)) * std::cos(a);
         n->out[1][i] = (r + (p > 0 ? l : 0)) * std::sin(a);
      }
   }
   else if (n->type == Type::Compressor)
      Compress(e, n, t0);
   else if (n->type == Type::Analyser)
   {
      if (n->history.size() != static_cast<size_t>(n->fftSize))
      {
         n->history.assign(n->fftSize, 0.f);
         n->historyPos = 0;
      }
      for (int i = 0; i < kBlock; i++)
      {
         n->history[n->historyPos] = 0.5f * (n->out[0][i] + n->out[1][i]);
         n->historyPos = (n->historyPos + 1) % n->history.size();
      }
   }
   else if (n->type == Type::Destination)
   {
      if (rt->mediaRegistry)
      {
         float tmp[kBlock * 2];
         std::vector<std::weak_ptr<MediaPlayer>> players;
         {
            std::lock_guard lock(rt->mediaRegistry->mutex);
            players = rt->mediaRegistry->players;
         }
         for (auto& w : players)
         {
            auto p = w.lock();
            if (!p || p->captured || !p->HasAudio())
               continue;
            const size_t got = p->ReadAudio(tmp, kBlock);
            const float v = p->Gain();
            for (size_t i = 0; i < got; i++)
            {
               n->out[0][i] += tmp[i * 2] * v;
               n->out[1][i] += tmp[i * 2 + 1] * v;
            }
         }
      }
   }
}

void Collect(Engine& e)
{
   bool changed = true;
   while (changed)
   {
      changed = false;
      for (auto it = e.nodes.begin(); it != e.nodes.end();)
      {
         Node* n = it->second.get();
         const bool source = n->type == Type::Oscillator || n->type == Type::Buffer;
         const bool dead = n != e.destination && !n->jsAlive && ((source && (n->ended || n->start < 0)) || (!source && n->type != Type::Media && n->inputs.empty()) || (n->type == Type::Media && n->media.expired()));
         const bool finishedSource = source && n->ended && !n->outputs.empty();
         if (finishedSource)
         {
            for (Node* o : n->outputs)
               o->inputs.erase(std::remove(o->inputs.begin(), o->inputs.end(), n), o->inputs.end());
            n->outputs.clear();
            changed = true;
         }
         if (dead)
         {
            for (Node* o : n->outputs)
               o->inputs.erase(std::remove(o->inputs.begin(), o->inputs.end(), n), o->inputs.end());
            for (Node* i : n->inputs)
               i->outputs.erase(std::remove(i->outputs.begin(), i->outputs.end(), n), i->outputs.end());
            it = e.nodes.erase(it);
            changed = true;
         }
         else
            ++it;
      }
   }
}

void RenderBlock(Engine& e, jsrt* rt, float* out)
{
   Pull(e, e.destination, rt);
   for (int i = 0; i < kBlock; i++)
   {
      out[i * 2] = std::clamp(e.destination->out[0][i], -1.f, 1.f);
      out[i * 2 + 1] = std::clamp(e.destination->out[1][i], -1.f, 1.f);
   }
   e.block++;
   e.frames += kBlock;
}

struct Handle
{
   Engine* engine;
   int id;
};

Node* NodeArg(JSContext* ctx, JSValueConst v)
{
   auto* h = static_cast<Handle*>(JS_GetOpaque(v, gNodeClass));
   if (!h)
      return nullptr;
   auto it = E(ctx).nodes.find(h->id);
   return it == E(ctx).nodes.end() ? nullptr : it->second.get();
}

void Node_Finalizer(JSRuntime*, JSValue v)
{
   auto* h = static_cast<Handle*>(JS_GetOpaque(v, gNodeClass));
   if (!h)
      return;
   std::lock_guard lock(h->engine->mutex);
   auto it = h->engine->nodes.find(h->id);
   if (it != h->engine->nodes.end())
      it->second->jsAlive = false;
   delete h;
}

JSValue Audio_Node(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   std::lock_guard lock(E(ctx).mutex);
   Engine& e = E(ctx);
   static const char* const names[] = { "destination", "gain", "oscillator", "buffer", "media", "analyser", "panner", "pass", "compressor" };
   const std::string kind = argc > 0 ? ToStdString(ctx, argv[0]) : "pass";
   Type t = Type::Pass;
   for (int i = 0; i < static_cast<int>(std::size(names)); i++)
      if (kind == names[i])
         t = static_cast<Type>(i);
   Node* n;
   if (t == Type::Destination && e.destination)
      n = e.destination;
   else
   {
      auto node = std::make_unique<Node>();
      node->id = e.nextId++;
      node->type = t;
      n = node.get();
      e.nodes[n->id] = std::move(node);
      if (t == Type::Destination)
         e.destination = n;
   }
   JSValue obj = JS_NewObjectClass(ctx, gNodeClass);
   JS_SetOpaque(obj, new Handle { &e, n->id });
   return obj;
}

JSValue Audio_Connect(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   std::lock_guard lock(E(ctx).mutex);
   Node* src = argc > 1 ? NodeArg(ctx, argv[0]) : nullptr;
   Node* dst = argc > 1 ? NodeArg(ctx, argv[1]) : nullptr;
   if (src && dst && std::find(dst->inputs.begin(), dst->inputs.end(), src) == dst->inputs.end())
   {
      dst->inputs.push_back(src);
      src->outputs.push_back(dst);
   }
   return JS_UNDEFINED;
}

JSValue Audio_Disconnect(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   std::lock_guard lock(E(ctx).mutex);
   Node* src = argc > 0 ? NodeArg(ctx, argv[0]) : nullptr;
   Node* only = argc > 1 ? NodeArg(ctx, argv[1]) : nullptr;
   if (!src)
      return JS_UNDEFINED;
   for (Node* o : std::vector<Node*>(src->outputs))
   {
      if (only && o != only)
         continue;
      o->inputs.erase(std::remove(o->inputs.begin(), o->inputs.end(), src), o->inputs.end());
      src->outputs.erase(std::remove(src->outputs.begin(), src->outputs.end(), o), src->outputs.end());
   }
   return JS_UNDEFINED;
}

Param* ParamOf(Node* n, const std::string& name)
{
   if (name == "gain") return &n->gain;
   if (name == "frequency") return &n->frequency;
   if (name == "detune") return &n->detune;
   if (name == "pan") return &n->pan;
   if (name == "playbackRate") return &n->playbackRate;
   if (name == "threshold") return &n->threshold;
   if (name == "knee") return &n->knee;
   if (name == "ratio") return &n->ratio;
   if (name == "attack") return &n->attack;
   if (name == "release") return &n->release;
   if (name == "reduction") return &n->reduction;
   return nullptr;
}

JSValue Audio_Param(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   std::lock_guard lock(E(ctx).mutex);
   Node* n = argc > 2 ? NodeArg(ctx, argv[0]) : nullptr;
   Param* p = n ? ParamOf(n, ToStdString(ctx, argv[1])) : nullptr;
   if (!p)
      return JS_NewFloat64(ctx, 0);
   const int op = static_cast<int>(ToNumber(ctx, argv[2]));
   const float v = argc > 3 ? static_cast<float>(ToNumber(ctx, argv[3])) : 0.f;
   const double t = argc > 4 ? ToNumber(ctx, argv[4]) : 0.0;
   switch (op)
   {
   case 0:
      p->events.clear();
      p->value = v;
      break;
   case 1: p->Add(1, t, v, 0); break;
   case 2: p->Add(2, t, v, 0); break;
   case 3: p->Add(3, t, std::max(1e-6f, std::fabs(v)) * (v < 0 ? -1.f : 1.f), 0); break;
   case 4: p->Add(4, t, v, argc > 5 ? ToNumber(ctx, argv[5]) : 0.1); break;
   case 5: p->Cancel(t); break;
   default: break;
   }
   return JS_NewFloat64(ctx, p->At(Now(E(ctx))));
}

JSValue Audio_Set(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   std::lock_guard lock(E(ctx).mutex);
   Node* n = argc > 2 ? NodeArg(ctx, argv[0]) : nullptr;
   if (!n)
      return JS_UNDEFINED;
   const std::string key = ToStdString(ctx, argv[1]);
   if (key == "type")
   {
      const std::string w = ToStdString(ctx, argv[2]);
      n->wave = w == "square" ? 1 : w == "sawtooth" ? 2 : w == "triangle" ? 3 : 0;
   }
   else if (key == "start")
   {
      n->start = std::max(ToNumber(ctx, argv[2]), Now(E(ctx)));
      n->bufferPos = argc > 3 ? ToNumber(ctx, argv[3]) * n->bufferRate : 0;
   }
   else if (key == "stop")
      n->stop = ToNumber(ctx, argv[2]);
   else if (key == "loop")
      n->loop = JS_ToBool(ctx, argv[2]) > 0;
   else if (key == "media")
   {
      if (auto p = GetMediaPlayer(argv[2]))
      {
         p->captured = true;
         n->media = p;
      }
   }
   else if (key == "buffer")
   {
      n->buffer.clear();
      const int64_t count = [&] { int64_t l = 0; JS_GetLength(ctx, argv[2], &l); return l; }();
      for (int64_t c = 0; c < count; c++)
      {
         JSValue ch = JS_GetPropertyUint32(ctx, argv[2], static_cast<uint32_t>(c));
         uint8_t* data;
         size_t size;
         if (GetBytes(ctx, ch, data, size))
            n->buffer.emplace_back(reinterpret_cast<float*>(data), reinterpret_cast<float*>(data) + size / 4);
         JS_FreeValue(ctx, ch);
      }
      n->bufferRate = argc > 3 ? ToNumber(ctx, argv[3], 48000) : 48000;
   }
   else if (key == "analyser")
   {
      int size = static_cast<int>(ToNumber(ctx, argv[2], 2048));
      if (size < 32 || size > 32768 || (size & (size - 1)))
         size = 2048;
      n->fftSize = size;
      n->minDb = argc > 3 ? static_cast<float>(ToNumber(ctx, argv[3], -100)) : -100.f;
      n->maxDb = argc > 4 ? static_cast<float>(ToNumber(ctx, argv[4], -30)) : -30.f;
      n->smoothing = argc > 5 ? static_cast<float>(ToNumber(ctx, argv[5], 0.8)) : 0.8f;
   }
   return JS_UNDEFINED;
}

void Fft(std::vector<std::complex<float>>& a)
{
   const size_t n = a.size();
   for (size_t i = 1, j = 0; i < n; i++)
   {
      size_t bit = n >> 1;
      for (; j & bit; bit >>= 1)
         j ^= bit;
      j ^= bit;
      if (i < j)
         std::swap(a[i], a[j]);
   }
   for (size_t len = 2; len <= n; len <<= 1)
   {
      const float ang = -2.f * static_cast<float>(M_PI) / static_cast<float>(len);
      const std::complex<float> wl(std::cos(ang), std::sin(ang));
      for (size_t i = 0; i < n; i += len)
      {
         std::complex<float> w(1);
         for (size_t k = 0; k < len / 2; k++)
         {
            const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
            a[i + k] = u + v;
            a[i + k + len / 2] = u - v;
            w *= wl;
         }
      }
   }
}

JSValue Audio_AnalyserData(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   std::lock_guard lock(E(ctx).mutex);
   Node* n = argc > 2 ? NodeArg(ctx, argv[0]) : nullptr;
   uint8_t* data;
   size_t size;
   if (!n || !GetBytes(ctx, argv[2], data, size))
      return JS_UNDEFINED;
   const int kind = static_cast<int>(ToNumber(ctx, argv[1]));
   const size_t N = static_cast<size_t>(n->fftSize);
   if (n->history.size() != N)
      n->history.assign(N, 0.f);
   std::vector<float> time(N);
   for (size_t i = 0; i < N; i++)
      time[i] = n->history[(n->historyPos + i) % N];
   if (kind >= 2)
   {
      const size_t count = kind == 2 ? size : size / 4;
      for (size_t i = 0; i < count && i < N; i++)
      {
         if (kind == 2)
            data[i] = static_cast<uint8_t>(std::clamp(128.f * (1.f + time[i]), 0.f, 255.f));
         else
            reinterpret_cast<float*>(data)[i] = time[i];
      }
      return JS_UNDEFINED;
   }
   std::vector<std::complex<float>> a(N);
   for (size_t i = 0; i < N; i++)
   {
      const float x = static_cast<float>(i) / N;
      const float w = 0.42f - 0.5f * std::cos(2.f * static_cast<float>(M_PI) * x) + 0.08f * std::cos(4.f * static_cast<float>(M_PI) * x);
      a[i] = time[i] * w;
   }
   Fft(a);
   const size_t bins = N / 2;
   if (n->smoothed.size() != bins)
      n->smoothed.assign(bins, 0.f);
   const size_t count = kind == 0 ? size : size / 4;
   for (size_t i = 0; i < bins; i++)
   {
      const float mag = std::abs(a[i]) / N;
      n->smoothed[i] = n->smoothing * n->smoothed[i] + (1.f - n->smoothing) * mag;
      if (i >= count)
         continue;
      const float db = 20.f * std::log10(std::max(1e-12f, n->smoothed[i]));
      if (kind == 0)
         data[i] = static_cast<uint8_t>(std::clamp(255.f * (db - n->minDb) / (n->maxDb - n->minDb), 0.f, 255.f));
      else
         reinterpret_cast<float*>(data)[i] = db;
   }
   return JS_UNDEFINED;
}

void Decode(DecodeJob* job, jsrt_media_api api, std::filesystem::path path, uint32_t rate)
{
   void* media = api.open ? api.open(api.user, path.string().c_str()) : nullptr;
   if (!media)
   {
      job->error = "Unable to decode audio data";
      std::filesystem::remove(path);
      job->done = true;
      return;
   }
   double pos = 0;
   for (int guard = 0; guard < 10000000; guard++)
   {
      jsrt_media_unit unit {};
      if (api.read(media, &unit) != 0 || unit.type == JSRT_MEDIA_EOF || unit.type == JSRT_MEDIA_ERROR)
         break;
      if (unit.type != JSRT_MEDIA_AUDIO || !unit.samples || !unit.sample_rate)
         continue;
      const uint32_t ch = std::max(1u, unit.channels);
      const double step = static_cast<double>(unit.sample_rate) / rate;
      for (; pos < unit.frames; pos += step)
      {
         const size_t i = static_cast<size_t>(pos);
         job->left.push_back(unit.samples[i * ch]);
         job->right.push_back(unit.samples[i * ch + (ch > 1 ? 1 : 0)]);
      }
      pos -= unit.frames;
   }
   api.close(media);
   std::filesystem::remove(path);
   if (job->left.empty())
      job->error = "No audio in data";
   job->done = true;
}

JSValue Audio_Decode(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   jsrt* rt = GetRuntime(ctx);
   Engine& e = E(ctx);
   JSValue funcs[2];
   JSValue promise = JS_NewPromiseCapability(ctx, funcs);
   auto job = std::make_unique<DecodeJob>();
   job->resolve = funcs[0];
   job->reject = funcs[1];
   uint8_t* data;
   size_t size;
   std::error_code ec;
   static std::atomic<int> counter { 0 };
   const bool hasData = argc > 0 && GetBytes(ctx, argv[0], data, size) && size > 12;
   std::string ext = ".bin";
   if (hasData)
   {
      if (memcmp(data + 4, "ftyp", 4) == 0)
         ext = ".m4a";
      else if (memcmp(data, "RIFF", 4) == 0)
         ext = ".wav";
      else if (memcmp(data, "OggS", 4) == 0)
         ext = ".ogg";
      else if (memcmp(data, "fLaC", 4) == 0)
         ext = ".flac";
      else if (memcmp(data, "ID3", 3) == 0 || (data[0] == 0xFF && (data[1] & 0xE0) == 0xE0))
         ext = ".mp3";
   }
   const auto path = std::filesystem::temp_directory_path(ec) / ("jsrt-audio-" + std::to_string(reinterpret_cast<uintptr_t>(rt)) + "-" + std::to_string(counter++) + ext);
   bool written = false;
   if (hasData)
   {
      std::ofstream f(path, std::ios::binary);
      written = static_cast<bool>(f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size)));
   }
   if (!written || !rt->media.open)
   {
      std::filesystem::remove(path, ec);
      job->error = rt->media.open ? "Invalid audio data" : "No media decoder";
      job->done = true;
   }
   else
      job->thread = std::thread(Decode, job.get(), rt->media, path, e.rate);
   e.decodes.push_back(std::move(job));
   return promise;
}

void FinishDecodes(JSContext* ctx, Engine& e)
{
   for (auto it = e.decodes.begin(); it != e.decodes.end();)
   {
      DecodeJob& job = **it;
      if (!job.done)
      {
         ++it;
         continue;
      }
      if (job.thread.joinable())
         job.thread.join();
      JSValue arg;
      if (job.error.empty())
      {
         arg = JS_NewArray(ctx);
         JS_SetPropertyUint32(ctx, arg, 0, JS_NewArrayBufferCopy(ctx, reinterpret_cast<const uint8_t*>(job.left.data()), job.left.size() * sizeof(float)));
         JS_SetPropertyUint32(ctx, arg, 1, JS_NewArrayBufferCopy(ctx, reinterpret_cast<const uint8_t*>(job.right.data()), job.right.size() * sizeof(float)));
      }
      else
      {
         arg = JS_NewError(ctx);
         JS_SetPropertyStr(ctx, arg, "message", JS_NewString(ctx, job.error.c_str()));
         JS_SetPropertyStr(ctx, arg, "name", JS_NewString(ctx, "EncodingError"));
      }
      JSValue r = JS_Call(ctx, job.error.empty() ? job.resolve : job.reject, JS_UNDEFINED, 1, &arg);
      JS_FreeValue(ctx, r);
      JS_FreeValue(ctx, arg);
      JS_FreeValue(ctx, job.resolve);
      JS_FreeValue(ctx, job.reject);
      it = e.decodes.erase(it);
   }
}

JSValue Audio_Time(JSContext* ctx, JSValueConst, int, JSValueConst*)
{
   std::lock_guard lock(E(ctx).mutex);
   return JS_NewFloat64(ctx, Now(E(ctx)));
}

JSValue Audio_Rate(JSContext* ctx, JSValueConst, int, JSValueConst*)
{
   return JS_NewInt32(ctx, static_cast<int32_t>(E(ctx).rate));
}

}

size_t AudioRing::Write(const float* in, size_t frames)
{
   const size_t n = std::min(frames, Space());
   const size_t w = m_write.load(std::memory_order_relaxed);
   for (size_t i = 0; i < n; i++)
   {
      const size_t idx = ((w + i) % m_capacity) * 2;
      m_data[idx] = in[i * 2];
      m_data[idx + 1] = in[i * 2 + 1];
   }
   m_write.store(w + n, std::memory_order_release);
   return n;
}

size_t AudioRing::Read(float* out, size_t frames)
{
   const size_t n = std::min(frames, Available());
   const size_t r = m_read.load(std::memory_order_relaxed);
   for (size_t i = 0; i < n; i++)
   {
      const size_t idx = ((r + i) % m_capacity) * 2;
      out[i * 2] = m_data[idx];
      out[i * 2 + 1] = m_data[idx + 1];
   }
   m_read.store(r + n, std::memory_order_release);
   return n;
}

void InitAudio(JSContext* ctx, JSValueConst native, uint32_t rate)
{
   EnsureClass(JS_GetRuntime(ctx), gNodeClass, "AudioNodeHandle", Node_Finalizer);
   auto* e = new Engine();
   e->freeRunning = rate == 0;
   e->rate = rate ? rate : 48000;
   auto dest = std::make_unique<Node>();
   dest->id = e->nextId++;
   dest->type = Type::Destination;
   e->destination = dest.get();
   e->nodes[dest->id] = std::move(dest);
   GetRuntime(ctx)->audio = e;
   static const JSCFunctionListEntry kFunctions[] = {
      JS_CFUNC_DEF("audioNode", 1, Audio_Node),
      JS_CFUNC_DEF("audioConnect", 2, Audio_Connect),
      JS_CFUNC_DEF("audioDisconnect", 2, Audio_Disconnect),
      JS_CFUNC_DEF("audioParam", 6, Audio_Param),
      JS_CFUNC_DEF("audioSet", 4, Audio_Set),
      JS_CFUNC_DEF("audioAnalyserData", 3, Audio_AnalyserData),
      JS_CFUNC_DEF("audioTime", 0, Audio_Time),
      JS_CFUNC_DEF("audioRate", 0, Audio_Rate),
      JS_CFUNC_DEF("audioDecode", 1, Audio_Decode),
   };
   JS_SetPropertyFunctionList(ctx, native, kFunctions, sizeof(kFunctions) / sizeof(kFunctions[0]));
}

void AudioRender(jsrt* rt, double nowMs)
{
   Engine& e = *static_cast<Engine*>(rt->audio);
   std::lock_guard lock(e.mutex);
   float block[kBlock * 2];
   if (e.freeRunning)
   {
      if (e.lastNow < 0)
         e.lastNow = nowMs;
      const uint64_t target = static_cast<uint64_t>((nowMs - e.lastNow) / 1000.0 * e.rate) + kLeadFrames;
      int guard = 0;
      while (e.frames < target && guard++ < 400)
         RenderBlock(e, rt, block);
   }
   else
   {
      while (e.ring.Available() + kBlock <= kLeadFrames)
      {
         RenderBlock(e, rt, block);
         e.ring.Write(block, kBlock);
      }
   }
   Collect(e);
   FinishDecodes(rt->ctx, e);
}

uint32_t AudioReadFrames(jsrt* rt, float* out, uint32_t frames)
{
   Engine& e = *static_cast<Engine*>(rt->audio);
   std::lock_guard lock(e.mutex);
   if (!e.freeRunning)
   {
      float block[kBlock * 2];
      while (e.ring.Available() < frames && e.ring.Space() >= kBlock)
      {
         RenderBlock(e, rt, block);
         e.ring.Write(block, kBlock);
      }
   }
   const size_t got = e.ring.Read(out, frames);
   if (got < frames)
      memset(out + got * 2, 0, (frames - got) * 2 * sizeof(float));
   return static_cast<uint32_t>(got);
}

void ReleaseAudioJsState(jsrt* rt)
{
   Engine& e = *static_cast<Engine*>(rt->audio);
   for (auto& job : e.decodes)
   {
      if (job->thread.joinable())
         job->thread.join();
      JS_FreeValue(rt->ctx, job->resolve);
      JS_FreeValue(rt->ctx, job->reject);
   }
   e.decodes.clear();
}

void DestroyAudio(jsrt* rt)
{
   delete static_cast<Engine*>(rt->audio);
   rt->audio = nullptr;
}
