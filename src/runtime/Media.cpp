// license:GPLv3+

#include "Media.h"
#include "Runtime.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{

JSClassID gMediaClass = 0;

struct MediaHandle
{
   std::shared_ptr<MediaPlayer> player;
   MediaRegistry* registry = nullptr;
};

constexpr size_t kMaxQueuedFrames = 4;

std::shared_ptr<MediaPlayer> Arg(JSValueConst v)
{
   auto* h = static_cast<MediaHandle*>(JS_GetOpaque(v, gMediaClass));
   return h ? h->player : nullptr;
}

double NowSeconds(JSContext* ctx)
{
   return GetRuntime(ctx)->tickNow / 1000.0;
}

JSValue Media_Open(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   jsrt* rt = GetRuntime(ctx);
   if (!rt->media.open || argc < 1)
      return JS_NULL;
   const std::string path = ResolveAssetPath(rt, ToStdString(ctx, argv[0]));
   if (path.empty())
      return JS_NULL;
   auto* h = new MediaHandle();
   h->player = std::make_shared<MediaPlayer>(&rt->media, path, rt->audioRate);
   h->registry = rt->mediaRegistry.get();
   {
      std::lock_guard lock(rt->mediaRegistry->mutex);
      rt->mediaRegistry->players.push_back(h->player);
   }
   JSValue obj = JS_NewObjectClass(ctx, gMediaClass);
   JS_SetOpaque(obj, h);
   return obj;
}

JSValue Media_Play(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   if (auto p = argc > 0 ? Arg(argv[0]) : nullptr)
      p->Play(NowSeconds(ctx));
   return JS_UNDEFINED;
}

JSValue Media_Pause(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   if (auto p = argc > 0 ? Arg(argv[0]) : nullptr)
      p->Pause(NowSeconds(ctx));
   return JS_UNDEFINED;
}

JSValue Media_Seek(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   if (auto p = argc > 1 ? Arg(argv[0]) : nullptr)
      p->Seek(std::max(0.0, ToNumber(ctx, argv[1])), NowSeconds(ctx));
   return JS_UNDEFINED;
}

JSValue Media_Set(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   if (auto p = argc > 3 ? Arg(argv[0]) : nullptr)
   {
      p->SetLoop(JS_ToBool(ctx, argv[1]) > 0);
      p->volume = static_cast<float>(std::clamp(ToNumber(ctx, argv[2], 1), 0.0, 1.0));
      p->muted = JS_ToBool(ctx, argv[3]) > 0;
   }
   return JS_UNDEFINED;
}

JSValue Media_State(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   auto p = argc > 0 ? Arg(argv[0]) : nullptr;
   double s[9] = {};
   if (p)
   {
      s[0] = p->HasMetadata();
      s[1] = p->Duration();
      s[2] = p->CurrentTime();
      s[3] = p->IsPaused();
      s[4] = p->IsEnded();
      s[5] = p->HasError();
      s[6] = p->Width();
      s[7] = p->Height();
      s[8] = static_cast<double>(p->FrameSerial());
   }
   JSValue arr = JS_NewArray(ctx);
   for (uint32_t i = 0; i < 9; i++)
      JS_SetPropertyUint32(ctx, arr, i, JS_NewFloat64(ctx, s[i]));
   return arr;
}

JSValue Media_Close(JSContext*, JSValueConst, int argc, JSValueConst* argv)
{
   auto* h = argc > 0 ? static_cast<MediaHandle*>(JS_GetOpaque(argv[0], gMediaClass)) : nullptr;
   if (h)
      h->registry->Retire(std::move(h->player));
   return JS_UNDEFINED;
}

void Media_Finalizer(JSRuntime*, JSValue v)
{
   auto* h = static_cast<MediaHandle*>(JS_GetOpaque(v, gMediaClass));
   if (!h)
      return;
   h->registry->Retire(std::move(h->player));
   delete h;
}

}

MediaPlayer::MediaPlayer(const jsrt_media_api* api, std::string path, uint32_t audioRate)
   : m_api(api)
   , m_path(std::move(path))
   , m_audioRate(audioRate ? audioRate : 48000)
   , m_audio(static_cast<size_t>(m_audioRate) * 2 * 2)
{
   m_thread = std::thread([this] { Run(); });
}

MediaPlayer::~MediaPlayer()
{
   {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_quit = true;
   }
   m_cv.notify_all();
   if (m_thread.joinable())
      m_thread.join();
}

void MediaPlayer::Play(double now)
{
   if (m_playing)
      return;
   if (m_ended)
      Seek(0, now);
   m_playing = true;
   m_ended = false;
   m_clockBase = m_position;
   m_wallStart = now;
}

void MediaPlayer::Pause(double now)
{
   if (!m_playing)
      return;
   Update(now);
   m_playing = false;
}

void MediaPlayer::Seek(double position, double now)
{
   {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_seekRequest = position;
      m_queue.clear();
      m_audioRead = m_audioCount = 0;
      m_eof = false;
   }
   m_cv.notify_all();
   m_position = m_clockBase = position;
   m_wallStart = now;
   m_ended = false;
}

void MediaPlayer::SetLoop(bool loop)
{
   m_loop = loop;
}

double MediaPlayer::CurrentTime() const
{
   if (m_duration > 0 && m_position > m_duration)
      return std::fmod(m_position, m_duration);
   return m_position;
}

void MediaPlayer::Update(double now)
{
   if (m_playing)
      m_position = m_clockBase + (now - m_wallStart);
   bool consumed = false;
   {
      std::lock_guard<std::mutex> lock(m_mutex);
      while (!m_queue.empty() && m_queue.front().pts <= m_position + 0.001)
      {
         m_current = std::move(m_queue.front());
         m_queue.pop_front();
         m_serial++;
         consumed = true;
      }
      if (m_current.rgba.empty() && !m_queue.empty())
      {
         m_current = std::move(m_queue.front());
         m_queue.pop_front();
         m_serial++;
         consumed = true;
      }
      if (m_playing && m_eof && m_queue.empty() && !m_loop && m_position >= std::max(m_duration.load(), m_current.pts) - 0.001)
      {
         m_playing = false;
         m_ended = true;
         m_position = m_duration > 0 ? m_duration.load() : m_position;
      }
   }
   if (consumed)
      m_cv.notify_all();
}

size_t MediaPlayer::ReadAudio(float* out, size_t frames)
{
   std::lock_guard<std::mutex> lock(m_mutex);
   if (!m_playing)
      return 0;
   const size_t cap = m_audio.size() / 2;
   const size_t n = std::min(frames, m_audioCount);
   for (size_t i = 0; i < n; i++)
   {
      const size_t idx = ((m_audioRead + i) % cap) * 2;
      out[i * 2] = m_audio[idx];
      out[i * 2 + 1] = m_audio[idx + 1];
   }
   m_audioRead = (m_audioRead + n) % cap;
   m_audioCount -= n;
   if (n)
      m_cv.notify_all();
   return n;
}

void MediaPlayer::PushAudio(const jsrt_media_unit& unit)
{
   if (!unit.samples || !unit.frames || !unit.sample_rate)
      return;
   const double step = static_cast<double>(unit.sample_rate) / m_audioRate;
   const uint32_t ch = std::max(1u, unit.channels);
   const size_t cap = m_audio.size() / 2;
   auto sample = [&](int64_t i, int c) -> float {
      if (i < 0)
         return m_lastSample[c];
      const uint32_t src = ch == 1 ? 0 : static_cast<uint32_t>(c);
      return unit.samples[static_cast<size_t>(i) * ch + src];
   };
   std::unique_lock<std::mutex> lock(m_mutex);
   while (m_resamplePos < unit.frames)
   {
      if (m_audioCount >= cap)
      {
         m_cv.wait_for(lock, std::chrono::milliseconds(5));
         if (m_quit || m_seekRequest >= 0)
            return;
         continue;
      }
      const int64_t i0 = static_cast<int64_t>(std::floor(m_resamplePos)) - 1;
      const float f = static_cast<float>(m_resamplePos - std::floor(m_resamplePos));
      const size_t idx = ((m_audioRead + m_audioCount) % cap) * 2;
      for (int c = 0; c < 2; c++)
         m_audio[idx + c] = sample(i0, c) * (1.f - f) + sample(i0 + 1, c) * f;
      m_audioCount++;
      m_resamplePos += step;
   }
   m_resamplePos -= unit.frames;
   m_lastSample[0] = sample(static_cast<int64_t>(unit.frames) - 1, 0);
   m_lastSample[1] = sample(static_cast<int64_t>(unit.frames) - 1, 1);
}

void MediaPlayer::Run()
{
   void* media = m_api->open(m_api->user, m_path.c_str());
   if (!media)
   {
      m_error = true;
      return;
   }
   jsrt_media_info info {};
   if (m_api->info(media, &info) == 0)
   {
      m_duration = info.duration;
      m_width = info.width;
      m_height = info.height;
      m_hasAudio = info.sample_rate > 0;
   }
   m_metadata = true;
   double lastPts = 0;
   while (true)
   {
      {
         std::unique_lock<std::mutex> lock(m_mutex);
         m_cv.wait_for(lock, std::chrono::milliseconds(10), [this] {
            return m_quit || m_seekRequest >= 0 || (!m_eof && m_queue.size() < kMaxQueuedFrames && m_audioCount < m_audio.size() / 4);
         });
         if (m_quit)
            break;
         if (m_seekRequest >= 0)
         {
            const double pos = m_seekRequest;
            m_seekRequest = -1;
            lock.unlock();
            m_api->seek(media, pos);
            lock.lock();
            m_queue.clear();
            m_audioRead = m_audioCount = 0;
            m_ptsOffset = 0;
            m_resamplePos = 0;
            m_eof = false;
            continue;
         }
         if (m_eof || m_queue.size() >= kMaxQueuedFrames || m_audioCount >= m_audio.size() / 4)
            continue;
      }
      jsrt_media_unit unit {};
      if (m_api->read(media, &unit) != 0 || unit.type == JSRT_MEDIA_ERROR)
      {
         m_error = true;
         std::lock_guard<std::mutex> lock(m_mutex);
         m_eof = true;
         continue;
      }
      if (unit.type == JSRT_MEDIA_VIDEO && unit.rgba)
      {
         VideoFrame f;
         f.pts = unit.pts + m_ptsOffset;
         f.width = unit.width;
         f.height = unit.height;
         f.rgba.resize(static_cast<size_t>(unit.width) * unit.height * 4);
         for (uint32_t y = 0; y < unit.height; y++)
            memcpy(&f.rgba[static_cast<size_t>(y) * unit.width * 4], unit.rgba + static_cast<size_t>(y) * unit.stride, static_cast<size_t>(unit.width) * 4);
         lastPts = std::max(lastPts, unit.pts);
         std::lock_guard<std::mutex> lock(m_mutex);
         if (m_seekRequest < 0)
            m_queue.push_back(std::move(f));
      }
      else if (unit.type == JSRT_MEDIA_AUDIO)
      {
         lastPts = std::max(lastPts, unit.pts);
         PushAudio(unit);
      }
      else if (unit.type == JSRT_MEDIA_EOF)
      {
         if (m_loop)
         {
            m_api->seek(media, 0);
            std::lock_guard<std::mutex> lock(m_mutex);
            m_ptsOffset += m_duration > 0 ? m_duration.load() : lastPts;
         }
         else
         {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_eof = true;
         }
      }
   }
   m_api->close(media);
}

void InitMedia(JSContext* ctx, JSValueConst native)
{
   EnsureClass(JS_GetRuntime(ctx), gMediaClass, "MediaHandle", Media_Finalizer);
   GetRuntime(ctx)->mediaRegistry = std::make_unique<MediaRegistry>();
   static const JSCFunctionListEntry kFunctions[] = {
      JS_CFUNC_DEF("mediaOpen", 1, Media_Open),
      JS_CFUNC_DEF("mediaPlay", 1, Media_Play),
      JS_CFUNC_DEF("mediaPause", 1, Media_Pause),
      JS_CFUNC_DEF("mediaSeek", 2, Media_Seek),
      JS_CFUNC_DEF("mediaSet", 4, Media_Set),
      JS_CFUNC_DEF("mediaState", 1, Media_State),
      JS_CFUNC_DEF("mediaClose", 1, Media_Close),
   };
   JS_SetPropertyFunctionList(ctx, native, kFunctions, sizeof(kFunctions) / sizeof(kFunctions[0]));
}

void MediaRegistry::Retire(std::shared_ptr<MediaPlayer> player)
{
   if (!player)
      return;
   player->Stop();
   std::lock_guard lock(mutex);
   retired.push_back(std::move(player));
}

void MediaUpdate(jsrt* rt, double nowMs)
{
   std::vector<std::weak_ptr<MediaPlayer>> list;
   std::vector<std::shared_ptr<MediaPlayer>> released;
   {
      std::lock_guard lock(rt->mediaRegistry->mutex);
      auto& retired = rt->mediaRegistry->retired;
      const auto unused = std::stable_partition(retired.begin(), retired.end(), [](const std::shared_ptr<MediaPlayer>& p) { return p.use_count() > 1; });
      released.assign(std::make_move_iterator(unused), std::make_move_iterator(retired.end()));
      retired.erase(unused, retired.end());
      auto& players = rt->mediaRegistry->players;
      players.erase(std::remove_if(players.begin(), players.end(), [](const std::weak_ptr<MediaPlayer>& w) { return w.expired(); }), players.end());
      list = players;
   }
   for (auto& w : list)
      if (auto p = w.lock())
         p->Update(nowMs / 1000.0);
}

std::shared_ptr<MediaPlayer> GetMediaPlayer(JSValueConst value)
{
   return Arg(value);
}
