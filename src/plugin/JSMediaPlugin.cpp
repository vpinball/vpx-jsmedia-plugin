// license:GPLv3+

#include "Plugin.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <climits>
#include <cstdlib>
#include <dlfcn.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <cctype>
#include <chrono>
#include <ctime>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace JSMedia {

LPI_IMPLEMENT_CPP

const MsgPluginAPI* msgApi = nullptr;
VPXPluginAPI* vpxApi = nullptr;
ScriptablePluginAPI* scriptApi = nullptr;
MediaAPI* mediaApi = nullptr;
uint32_t endpointId = 0;

namespace {

unsigned int getVpxApiMsgId = 0;
unsigned int getScriptApiMsgId = 0;
unsigned int getMediaApiMsgId = 0;
unsigned int onGameEndMsgId = 0;
unsigned int onPrepareFrameMsgId = 0;

constexpr auto kIdleAfter = std::chrono::milliseconds(250);
constexpr double kMaxCatchUpMs = 250.0;

MSGPI_INT_VAL_SETTING(frameRateProp, "FrameRate", "Frame rate", "How many times per second the media controller runs a frame", true, 10, 120, 60);
MSGPI_BOOL_VAL_SETTING(recordProp, "RecordBcp", "Record BCP", "Write every BCP message to a .bcp file next to the table, for replaying with js/dev.mjs", true, false);

std::mutex recordMutex;
FILE* recordFile = nullptr;

struct Runner
{
   std::thread thread;
   std::mutex mutex;
   std::condition_variable wake;
   bool stop = false;
   std::deque<std::string> inbox;
   std::deque<std::string> outbox;
   uint32_t resizeWidth = 0;
   uint32_t resizeHeight = 0;
   double fenceMs = 0.0;
   std::atomic<bool> running { false };
   std::atomic<bool> idle { false };
   std::mutex logMutex;
   std::vector<std::pair<int, std::string>> logs;
};

Runner runner;

void ThreadLog(void*, int level, const char* message)
{
   std::lock_guard lock(runner.logMutex);
   runner.logs.emplace_back(level, message);
}

void Run(std::filesystem::path app, uint32_t width, uint32_t height, int audioRate, int frameRate, double startMs)
{
   const std::string root = app.parent_path().string();
   const std::string script = app.filename().string();
   jsrt_config cfg {};
   const std::string library = (AssetsDirectory() / "lib").string();
   cfg.asset_root = root.c_str();
   cfg.library_root = library.c_str();
   cfg.width = width;
   cfg.height = height;
   cfg.log = ThreadLog;
   cfg.media = VpxMediaApi();
   cfg.audio_rate = static_cast<uint32_t>(audioRate);
   const auto start = std::chrono::steady_clock::now();
   jsrt* rt = jsrt_create(&cfg);
   StartAudioPump(rt, audioRate);
   uint32_t screensVersion = DisplaysVersion();
   SendScreens(rt);
   const bool ok = jsrt_eval_file(rt, script.c_str()) == 0;
   const auto loadMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
   ThreadLog(nullptr, ok ? JSRT_LOG_INFO : JSRT_LOG_ERROR, (std::string(ok ? "Started " : "Failed to start ") + app.string() + " in " + std::to_string(loadMs) + " ms").c_str());
   auto statStart = std::chrono::steady_clock::now();
   int statTicks = 0, statFrames = 0;
   double statMs = 0;
   const double periodMs = 1000.0 / std::clamp(frameRate, 10, 120);
   double timeMs = startMs;
   while (true)
   {
      std::deque<std::string> inbox;
      uint32_t rw = 0, rh = 0;
      double fenceMs;
      {
         std::unique_lock lock(runner.mutex);
         const bool woke = runner.wake.wait_for(lock, kIdleAfter, [&] { return runner.stop || !runner.inbox.empty() || runner.fenceMs >= timeMs + periodMs; });
         if (runner.stop)
            break;
         if (!woke && !runner.idle.exchange(true))
            ThreadLog(nullptr, JSRT_LOG_INFO, "Game time stopped, idling");
         inbox.swap(runner.inbox);
         std::swap(rw, runner.resizeWidth);
         std::swap(rh, runner.resizeHeight);
         fenceMs = runner.fenceMs;
      }
      if (rw && rh)
         jsrt_resize(rt, rw, rh);
      if (const uint32_t v = DisplaysVersion(); v != screensVersion)
      {
         screensVersion = v;
         SendScreens(rt);
      }
      for (const std::string& m : inbox)
         jsrt_post_message(rt, m.c_str());
      if (fenceMs < timeMs + periodMs)
         continue;
      if (runner.idle.exchange(false))
         ThreadLog(nullptr, JSRT_LOG_INFO, "Game time resumed");
      timeMs = fenceMs - timeMs > kMaxCatchUpMs ? fenceMs : timeMs + periodMs;
      const auto tickStart = std::chrono::steady_clock::now();
      const int fresh = jsrt_tick(rt, timeMs);
      statMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tickStart).count();
      statTicks++;
      statFrames += fresh;
      if (tickStart - statStart >= std::chrono::seconds(10))
      {
         const double secs = std::chrono::duration<double>(tickStart - statStart).count();
         char line[128];
         snprintf(line, sizeof(line), "%.1f ticks/s, %.1f frames/s, tick avg %.2f ms", statTicks / secs, statFrames / secs, statMs / std::max(1, statTicks));
         ThreadLog(nullptr, JSRT_LOG_INFO, line);
         statStart = tickStart;
         statTicks = statFrames = 0;
         statMs = 0;
      }
      if (fresh)
         PublishFrames(rt);
      {
         std::lock_guard lock(runner.mutex);
         while (const char* m = jsrt_poll_message(rt))
            runner.outbox.emplace_back(m);
      }
   }
   StopAudioPump();
   jsrt_destroy(rt);
   runner.running = false;
}

void Suspend()
{
   DisconnectControllers();
   StopRuntime();
   ClearDisplays();
   FlushRuntimeLog();
}

void MSGPIAPI OnGameEnd(const unsigned int, void*, void*) { Suspend(); }

double GameTimeMs() { return vpxApi && vpxApi->GetGameTime ? vpxApi->GetGameTime() * 1000.0 : 0.0; }

void MSGPIAPI OnPrepareFrame(const unsigned int, void*, void*)
{
   if (runner.running)
      SetTimeFence(GameTimeMs() / 1000.0);
}

std::string Lower(std::string s)
{
   std::ranges::transform(s, s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
   return s;
}

}

std::filesystem::path TableDirectory()
{
   if (!vpxApi || !vpxApi->GetTableInfo)
      return std::filesystem::current_path();
   VPXTableInfo info {};
   vpxApi->GetTableInfo(&info);
   if (!info.path || !*info.path)
      return std::filesystem::current_path();
   return PluginStrings::PathFromNative(info.path).parent_path();
}

std::filesystem::path PluginDirectory()
{
#ifdef _WIN32
   HMODULE module = nullptr;
   GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&PluginDirectory), &module);
   wchar_t buffer[MAX_PATH];
   GetModuleFileNameW(module, buffer, MAX_PATH);
   return std::filesystem::path(buffer).parent_path();
#else
   Dl_info info {};
   if (dladdr(reinterpret_cast<void*>(&PluginDirectory), &info) == 0 || !info.dli_fname)
      return {};
   char buffer[PATH_MAX];
   if (!realpath(info.dli_fname, buffer))
      return {};
   return std::filesystem::path(buffer).parent_path();
#endif
}

std::filesystem::path AssetsDirectory()
{
#if defined(JSMEDIA_STATIC_PLUGIN)
   VPXInfo info {};
   if (vpxApi)
      vpxApi->GetVpxInfo(&info);
   return std::filesystem::path(info.path ? info.path : "") / "plugins" / "jsmedia" / "assets";
#else
   return PluginDirectory() / "assets";
#endif
}

std::filesystem::path FindApp(const std::string& hint)
{
   std::error_code ec;
   std::vector<std::filesystem::path> candidates;
   if (!hint.empty())
   {
      std::filesystem::path name = PluginStrings::PathFromUTF8(hint);
      std::string stem = name.filename().string();
      for (const char* ext : { ".exe.lnk", ".lnk", ".exe", ".app", ".x86_64", ".arm64", ".pck", ".js" })
      {
         if (Lower(stem).ends_with(ext))
         {
            stem.resize(stem.size() - strlen(ext));
            break;
         }
      }
      const std::filesystem::path dir = name.is_absolute() ? name.parent_path() : TableDirectory() / name.parent_path();
      candidates.push_back(dir / stem / "main.js");
      candidates.push_back(dir / stem / "app.js");
      candidates.push_back(dir / (stem + ".js"));
      if (std::filesystem::is_directory(name, ec))
      {
         candidates.push_back(name / "main.js");
         candidates.push_back(name / "app.js");
      }
   }
   candidates.push_back(TableDirectory() / "media-controller" / "main.js");
   candidates.push_back(TableDirectory() / "media-controller" / "app.js");
   for (const auto& c : candidates)
      if (std::filesystem::is_regular_file(c, ec))
         return c;
   return {};
}

void StartRuntime(const std::filesystem::path& app)
{
   StopRuntime();
   uint32_t width = 1280, height = 720;
   FirstDisplaySize(width, height);
   const int audioRate = AudioOutputRate();
   {
      std::lock_guard lock(runner.mutex);
      runner.stop = false;
      runner.inbox.clear();
      runner.outbox.clear();
      runner.resizeWidth = runner.resizeHeight = 0;
      runner.fenceMs = GameTimeMs();
   }
   runner.idle = false;
   runner.running = true;
   if (recordProp_Get())
   {
      char name[64];
      const std::time_t now = std::time(nullptr);
      std::strftime(name, sizeof(name), "jsmedia-%Y%m%d-%H%M%S.bcp", std::localtime(&now));
      const std::filesystem::path path = TableDirectory() / name;
      std::lock_guard lock(recordMutex);
      recordFile = fopen(path.string().c_str(), "w");
      if (recordFile)
         LOGI("Recording BCP to " + path.string());
      else
         LOGE("Cannot record BCP to " + path.string());
   }
   LOGI("Starting " + app.string() + " at " + std::to_string(width) + "x" + std::to_string(height));
   runner.thread = std::thread(Run, app, width, height, audioRate, static_cast<int>(frameRateProp_Get()), GameTimeMs());
}

void StopRuntime()
{
   if (!runner.thread.joinable())
      return;
   {
      std::lock_guard lock(runner.mutex);
      runner.stop = true;
   }
   runner.wake.notify_all();
   runner.thread.join();
   {
      std::lock_guard lock(recordMutex);
      if (recordFile)
         fclose(recordFile);
      recordFile = nullptr;
   }
   FlushRuntimeLog();
}

bool IsRuntimeRunning()
{
   return runner.running;
}

bool IsRuntimeIdle()
{
   return runner.idle;
}

void SetTimeFence(double seconds)
{
   {
      std::lock_guard lock(runner.mutex);
      if (seconds * 1000.0 <= runner.fenceMs)
         return;
      runner.fenceMs = seconds * 1000.0;
   }
   runner.wake.notify_all();
}

void RecordBcp(const char* direction, const std::string& line)
{
   std::lock_guard lock(recordMutex);
   if (!recordFile)
      return;
   fprintf(recordFile, "%.0f %s %s\n", GameTimeMs(), direction, line.c_str());
   fflush(recordFile);
}

void PostToRuntime(std::string message)
{
   {
      std::lock_guard lock(runner.mutex);
      runner.inbox.push_back(std::move(message));
   }
   runner.wake.notify_all();
}

bool PopFromRuntime(std::string& message)
{
   std::lock_guard lock(runner.mutex);
   if (runner.outbox.empty())
      return false;
   message = std::move(runner.outbox.front());
   runner.outbox.pop_front();
   return true;
}

void ResizeRuntime(uint32_t width, uint32_t height)
{
   std::lock_guard lock(runner.mutex);
   runner.resizeWidth = width;
   runner.resizeHeight = height;
}

void FlushRuntimeLog()
{
   std::vector<std::pair<int, std::string>> logs;
   {
      std::lock_guard lock(runner.logMutex);
      logs.swap(runner.logs);
   }
   for (const auto& [level, text] : logs)
   {
      if (level >= JSRT_LOG_ERROR)
         LOGE(text);
      else if (level == JSRT_LOG_WARN)
         LOGW(text);
      else if (level == JSRT_LOG_INFO)
         LOGI(text);
      else
         LOGD(text);
   }
}

}

using namespace JSMedia;

MSGPI_EXPORT void MSGPIAPI JSMediaPluginLoad(const uint32_t sessionId, const MsgPluginAPI* api)
{
   msgApi = api;
   endpointId = sessionId;
   LPISetup(endpointId, msgApi);

   msgApi->RegisterSetting(endpointId, &frameRateProp);
   msgApi->RegisterSetting(endpointId, &recordProp);

   getVpxApiMsgId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_MSG_GET_API);
   msgApi->BroadcastMsg(endpointId, getVpxApiMsgId, &vpxApi);
   getScriptApiMsgId = msgApi->GetMsgID(SCRIPTPI_NAMESPACE, SCRIPTPI_MSG_GET_API);
   msgApi->BroadcastMsg(endpointId, getScriptApiMsgId, &scriptApi);
   getMediaApiMsgId = msgApi->GetMsgID(MEDIAPI_NAMESPACE, MEDIAPI_MSG_GET_API);
   msgApi->BroadcastMsg(endpointId, getMediaApiMsgId, &mediaApi);
   msgApi->SubscribeMsg(endpointId, onGameEndMsgId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_EVT_ON_GAME_END), OnGameEnd, nullptr);
   msgApi->SubscribeMsg(endpointId, onPrepareFrameMsgId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_EVT_ON_PREPARE_FRAME), OnPrepareFrame, nullptr);

   RegisterDisplays();
   RegisterAudio();
   RegisterScriptClasses();

   LOGI(std::string("JSMedia plugin v" JSMEDIA_PLUGIN_VERSION " (" JSMEDIA_PLUGIN_SHA ") loaded, media decoding ") + (mediaApi ? "available" : "unavailable"));
}

MSGPI_EXPORT void MSGPIAPI JSMediaPluginUnload()
{
   Suspend();
   msgApi->FlushPendingCallbacks(endpointId);
   UnregisterScriptClasses();
   UnregisterAudio();
   UnregisterDisplays();

   msgApi->UnsubscribeMsg(onGameEndMsgId, OnGameEnd, nullptr);
   msgApi->UnsubscribeMsg(onPrepareFrameMsgId, OnPrepareFrame, nullptr);
   msgApi->ReleaseMsgID(onGameEndMsgId);
   msgApi->ReleaseMsgID(onPrepareFrameMsgId);
   msgApi->ReleaseMsgID(getVpxApiMsgId);
   msgApi->ReleaseMsgID(getScriptApiMsgId);
   msgApi->ReleaseMsgID(getMediaApiMsgId);

   vpxApi = nullptr;
   scriptApi = nullptr;
   mediaApi = nullptr;
   msgApi = nullptr;
   endpointId = 0;
}
