// license:GPLv3+

#pragma once

#include "jsrt.h"
#include "quickjs.h"

#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct Gpu;
struct FontRegistry;
struct MediaRegistry;

struct Frame
{
   std::vector<uint8_t> pixels;
   uint32_t width = 0;
   uint32_t height = 0;
   uint32_t stride = 0;
   uint32_t serial = 0;
};

struct jsrt
{
   JSRuntime* rt = nullptr;
   JSContext* ctx = nullptr;
   std::string assetRoot;
   std::string libraryRoot;
   uint32_t width = 0;
   uint32_t height = 0;
   jsrt_log_fn logFn = nullptr;
   void* logUser = nullptr;
   JSValue host = JS_UNDEFINED;
   std::deque<std::string> outbox;
   std::string polled;
   std::map<std::string, Frame> frames;
   bool frameNew = false;

   Frame& PresentFrame(const std::string& screen);
   std::unique_ptr<Gpu> gpu;
   std::unique_ptr<FontRegistry> fonts;
   std::unique_ptr<MediaRegistry> mediaRegistry;
   jsrt_media_api media {};
   uint32_t audioRate = 0;
   void* audio = nullptr;
   double tickNow = 0;

   ~jsrt();

   void Log(int level, const std::string& message) const;
   void DrainJobs();
   bool Check(JSValue value, const char* where);
   void CallHost(const char* name, int argc, JSValue* argv);
};

jsrt* GetRuntime(JSContext* ctx);
void LogException(JSContext* ctx, const char* where);
std::string DescribeError(JSContext* ctx, JSValueConst value);
void EnsureClass(JSRuntime* rt, JSClassID& id, const char* name, JSClassFinalizer* finalizer);
std::string ToStdString(JSContext* ctx, JSValueConst value);
double ToNumber(JSContext* ctx, JSValueConst value, double fallback = 0.0);
bool GetBytes(JSContext* ctx, JSValueConst value, uint8_t*& data, size_t& size);
std::string ResolveAssetPath(const jsrt* rt, const std::string& path);
bool ReadFileBytes(const std::string& path, std::vector<uint8_t>& out);

void InitNative(JSContext* ctx, JSValueConst native);
void InitCanvas2D(JSContext* ctx, JSValueConst native);
void InitFonts(JSContext* ctx, JSValueConst native, const char* defaultFont);
void InitGpu(JSContext* ctx, JSValueConst native);

uint32_t AudioReadFrames(jsrt* rt, float* out, uint32_t frames);
void GpuTick(jsrt* rt);
void GpuShutdown(jsrt* rt);
void DestroyFonts(jsrt* rt);
