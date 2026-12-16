// license:GPLv3+

#include "Runtime.h"
#include "Audio.h"
#include "Fonts.h"
#include "Gpu.h"
#include "Media.h"
#include "Prelude.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_GIF
#define STBI_ONLY_BMP
#include "stb_image.h"

namespace
{

const auto kStart = std::chrono::steady_clock::now();

double MonotonicMs()
{
   return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - kStart).count();
}

void PromiseRejectionTracker(JSContext* ctx, JSValueConst, JSValueConst reason, bool isHandled, void*)
{
   if (isHandled)
      return;
   GetRuntime(ctx)->Log(JSRT_LOG_ERROR, "Unhandled promise rejection: " + DescribeError(ctx, reason));
}

JSValue Native_Log(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   int level = argc > 0 ? static_cast<int>(ToNumber(ctx, argv[0], 1)) : 1;
   GetRuntime(ctx)->Log(level, argc > 1 ? ToStdString(ctx, argv[1]) : std::string());
   return JS_UNDEFINED;
}

JSValue Native_Now(JSContext* ctx, JSValueConst, int, JSValueConst*)
{
   return JS_NewFloat64(ctx, MonotonicMs());
}

JSValue Native_PostMessage(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   if (argc > 0)
      GetRuntime(ctx)->outbox.push_back(ToStdString(ctx, argv[0]));
   return JS_UNDEFINED;
}

JSValue Native_ReadFile(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   if (argc < 1)
      return JS_NULL;
   const std::string path = ResolveAssetPath(GetRuntime(ctx), ToStdString(ctx, argv[0]));
   std::vector<uint8_t> data;
   if (path.empty() || !ReadFileBytes(path, data))
      return JS_NULL;
   return JS_NewArrayBufferCopy(ctx, data.data(), data.size());
}

JSValue Native_DecodeImage(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   uint8_t* bytes;
   size_t size;
   if (argc < 1 || !GetBytes(ctx, argv[0], bytes, size) || size == 0)
      return JS_NULL;
   int w, h, n;
   stbi_uc* pixels = stbi_load_from_memory(bytes, static_cast<int>(size), &w, &h, &n, 4);
   if (!pixels)
      return JS_NULL;
   JSValue result = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, result, "width", JS_NewInt32(ctx, w));
   JS_SetPropertyStr(ctx, result, "height", JS_NewInt32(ctx, h));
   JS_SetPropertyStr(ctx, result, "data", JS_NewArrayBufferCopy(ctx, pixels, static_cast<size_t>(w) * h * 4));
   stbi_image_free(pixels);
   return result;
}

JSValue Native_Utf8Encode(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   size_t len = 0;
   const char* s = argc > 0 ? JS_ToCStringLen(ctx, &len, argv[0]) : nullptr;
   if (!s)
      return JS_NewArrayBufferCopy(ctx, nullptr, 0);
   JSValue result = JS_NewArrayBufferCopy(ctx, reinterpret_cast<const uint8_t*>(s), len);
   JS_FreeCString(ctx, s);
   return result;
}

JSValue Native_Utf8Decode(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   uint8_t* bytes;
   size_t size;
   if (argc < 1 || !GetBytes(ctx, argv[0], bytes, size))
      return JS_NewString(ctx, "");
   if (size >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF)
   {
      bytes += 3;
      size -= 3;
   }
   return JS_NewStringLen(ctx, reinterpret_cast<const char*>(bytes), size);
}

std::string ReadAll(const std::string& path, bool& ok)
{
   std::vector<uint8_t> data;
   ok = ReadFileBytes(path, data);
   return std::string(data.begin(), data.end());
}

}

static bool IsModuleSource(const std::string& code)
{
   size_t at = 0;
   while (at < code.size())
   {
      size_t start = at;
      while (start < code.size() && (code[start] == ' ' || code[start] == '\t'))
         start++;
      if (code.compare(start, 7, "import ") == 0 || code.compare(start, 7, "import{") == 0 || code.compare(start, 7, "export ") == 0 || code.compare(start, 7, "export{") == 0)
         return true;
      at = code.find('\n', at);
      if (at == std::string::npos)
         break;
      at++;
   }
   return false;
}

static std::string FindModule(jsrt* r, const std::string& base, const std::string& name)
{
   namespace fs = std::filesystem;
   std::error_code ec;
   const fs::path wanted(name);
   if (name.starts_with("./") || name.starts_with("../"))
      return (fs::path(base).parent_path() / wanted).lexically_normal().string();
   if (wanted.is_absolute())
      return name;
   const std::string file = wanted.extension() == ".js" || wanted.extension() == ".mjs" ? name : name + ".js";
   for (const std::string& root : { r->assetRoot.empty() ? std::string() : r->assetRoot + "/lib", r->libraryRoot })
   {
      if (root.empty())
         continue;
      const fs::path candidate = fs::path(root) / file;
      if (fs::is_regular_file(candidate, ec))
         return candidate.lexically_normal().string();
   }
   return name;
}

static char* NormalizeModule(JSContext* ctx, const char* base, const char* name, void* opaque)
{
   return js_strdup(ctx, FindModule(static_cast<jsrt*>(opaque), base, name).c_str());
}

static JSModuleDef* LoadModule(JSContext* ctx, const char* name, void*)
{
   bool ok;
   const std::string code = ReadAll(name, ok);
   if (!ok)
   {
      JS_ThrowReferenceError(ctx, "could not load module '%s'", name);
      return nullptr;
   }
   JSValue compiled = JS_Eval(ctx, code.c_str(), code.size(), name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
   if (JS_IsException(compiled))
      return nullptr;
   JSModuleDef* module = static_cast<JSModuleDef*>(JS_VALUE_GET_PTR(compiled));
   JS_FreeValue(ctx, compiled);
   return module;
}

jsrt::~jsrt() = default;

void jsrt::Log(int level, const std::string& message) const
{
   if (logFn)
      logFn(logUser, level, message.c_str());
   else
      fprintf(level >= JSRT_LOG_WARN ? stderr : stdout, "%s\n", message.c_str());
}

void jsrt::DrainJobs()
{
   for (int i = 0; i < 100000; i++)
   {
      JSContext* jobCtx;
      const int r = JS_ExecutePendingJob(rt, &jobCtx);
      if (r == 0)
         break;
      if (r < 0)
         LogException(jobCtx, "job");
   }
}

bool jsrt::Check(JSValue value, const char* where)
{
   if (JS_IsException(value))
   {
      LogException(ctx, where);
      return false;
   }
   JS_FreeValue(ctx, value);
   return true;
}

void jsrt::CallHost(const char* name, int argc, JSValue* argv)
{
   JSValue fn = JS_GetPropertyStr(ctx, host, name);
   if (JS_IsFunction(ctx, fn))
      Check(JS_Call(ctx, fn, host, argc, argv), name);
   JS_FreeValue(ctx, fn);
   for (int i = 0; i < argc; i++)
      JS_FreeValue(ctx, argv[i]);
}

jsrt* GetRuntime(JSContext* ctx)
{
   return static_cast<jsrt*>(JS_GetContextOpaque(ctx));
}

std::string DescribeError(JSContext* ctx, JSValueConst value)
{
   std::string message = ToStdString(ctx, value);
   if (!JS_IsObject(value))
      return message;
   JSValue stack = JS_GetPropertyStr(ctx, value, "stack");
   if (JS_IsString(stack))
      message += "\n" + ToStdString(ctx, stack);
   JS_FreeValue(ctx, stack);
   return message;
}

void EnsureClass(JSRuntime* rt, JSClassID& id, const char* name, JSClassFinalizer* finalizer)
{
   if (id == 0)
      JS_NewClassID(rt, &id);
   if (JS_IsRegisteredClass(rt, id))
      return;
   JSClassDef def {};
   def.class_name = name;
   def.finalizer = finalizer;
   JS_NewClass(rt, id, &def);
}

void LogException(JSContext* ctx, const char* where)
{
   JSValue ex = JS_GetException(ctx);
   const std::string message = DescribeError(ctx, ex);
   JS_FreeValue(ctx, ex);
   GetRuntime(ctx)->Log(JSRT_LOG_ERROR, std::string(where) + ": " + message);
}

std::string ToStdString(JSContext* ctx, JSValueConst value)
{
   size_t len;
   const char* s = JS_ToCStringLen(ctx, &len, value);
   if (!s)
   {
      JS_FreeValue(ctx, JS_GetException(ctx));
      return std::string();
   }
   std::string result(s, len);
   JS_FreeCString(ctx, s);
   return result;
}

double ToNumber(JSContext* ctx, JSValueConst value, double fallback)
{
   if (JS_IsUndefined(value) || JS_IsNull(value))
      return fallback;
   double d;
   if (JS_ToFloat64(ctx, &d, value) < 0)
   {
      JS_FreeValue(ctx, JS_GetException(ctx));
      return fallback;
   }
   return d;
}

bool GetBytes(JSContext* ctx, JSValueConst value, uint8_t*& data, size_t& size)
{
   if (!JS_IsObject(value))
      return false;
   data = JS_GetArrayBuffer(ctx, &size, value);
   if (data)
      return true;
   JS_FreeValue(ctx, JS_GetException(ctx));
   size_t offset, length, bpe;
   JSValue buffer = JS_GetTypedArrayBuffer(ctx, value, &offset, &length, &bpe);
   if (JS_IsException(buffer))
   {
      JS_FreeValue(ctx, JS_GetException(ctx));
      JSValue b = JS_GetPropertyStr(ctx, value, "buffer");
      if (!JS_IsObject(b))
      {
         JS_FreeValue(ctx, b);
         return false;
      }
      size_t total;
      uint8_t* base = JS_GetArrayBuffer(ctx, &total, b);
      JS_FreeValue(ctx, b);
      if (!base)
      {
         JS_FreeValue(ctx, JS_GetException(ctx));
         return false;
      }
      offset = static_cast<size_t>(ToNumber(ctx, JS_GetPropertyStr(ctx, value, "byteOffset")));
      length = static_cast<size_t>(ToNumber(ctx, JS_GetPropertyStr(ctx, value, "byteLength")));
      if (offset + length > total)
         return false;
      data = base + offset;
      size = length;
      return true;
   }
   size_t total;
   uint8_t* base = JS_GetArrayBuffer(ctx, &total, buffer);
   JS_FreeValue(ctx, buffer);
   if (!base)
   {
      JS_FreeValue(ctx, JS_GetException(ctx));
      return false;
   }
   data = base + offset;
   size = length;
   return true;
}

std::string ResolveAssetPath(const jsrt* rt, const std::string& path)
{
   std::string rel = path;
   while (!rel.empty() && (rel[0] == '/' || rel[0] == '\\'))
      rel.erase(0, 1);
   size_t start = 0;
   while (start <= rel.size())
   {
      size_t end = rel.find_first_of("/\\", start);
      if (end == std::string::npos)
         end = rel.size();
      if (rel.compare(start, end - start, "..") == 0)
         return std::string();
      start = end + 1;
   }
   if (rt->assetRoot.empty())
      return rel;
   return rt->assetRoot + "/" + rel;
}

bool ReadFileBytes(const std::string& path, std::vector<uint8_t>& out)
{
   std::ifstream f(path, std::ios::binary | std::ios::ate);
   if (!f)
      return false;
   const std::streamsize size = f.tellg();
   if (size < 0)
      return false;
   out.resize(static_cast<size_t>(size));
   f.seekg(0);
   return size == 0 || static_cast<bool>(f.read(reinterpret_cast<char*>(out.data()), size));
}

void InitNative(JSContext* ctx, JSValueConst native)
{
   static const JSCFunctionListEntry kFunctions[] = {
      JS_CFUNC_DEF("log", 2, Native_Log),
      JS_CFUNC_DEF("now", 0, Native_Now),
      JS_CFUNC_DEF("postMessage", 1, Native_PostMessage),
      JS_CFUNC_DEF("readFile", 1, Native_ReadFile),
      JS_CFUNC_DEF("decodeImage", 1, Native_DecodeImage),
      JS_CFUNC_DEF("utf8Encode", 1, Native_Utf8Encode),
      JS_CFUNC_DEF("utf8Decode", 1, Native_Utf8Decode),
   };
   JS_SetPropertyFunctionList(ctx, native, kFunctions, sizeof(kFunctions) / sizeof(kFunctions[0]));
}

extern "C" {

jsrt* jsrt_create(const jsrt_config* config)
{
   auto* r = new jsrt();
   if (config->asset_root)
   {
      r->assetRoot = config->asset_root;
      while (r->assetRoot.size() > 1 && r->assetRoot.back() == '/')
         r->assetRoot.pop_back();
   }
   r->width = config->width ? config->width : 1280;
   r->height = config->height ? config->height : 720;
   r->logFn = config->log;
   r->logUser = config->log_user;
   if (config->media)
      r->media = *config->media;
   r->audioRate = config->audio_rate;
   if (config->library_root)
      r->libraryRoot = config->library_root;
   r->rt = JS_NewRuntime();
   JS_SetModuleLoaderFunc(r->rt, NormalizeModule, LoadModule, r);
   JS_SetMaxStackSize(r->rt, 0);
   JS_SetHostPromiseRejectionTracker(r->rt, PromiseRejectionTracker, nullptr);
   r->ctx = JS_NewContext(r->rt);
   JS_SetContextOpaque(r->ctx, r);

   JSValue global = JS_GetGlobalObject(r->ctx);
   JSValue native = JS_NewObject(r->ctx);
   JS_SetPropertyStr(r->ctx, native, "width", JS_NewInt32(r->ctx, static_cast<int32_t>(r->width)));
   JS_SetPropertyStr(r->ctx, native, "height", JS_NewInt32(r->ctx, static_cast<int32_t>(r->height)));
   InitNative(r->ctx, native);
   InitFonts(r->ctx, native, config->default_font);
   InitCanvas2D(r->ctx, native);
   InitGpu(r->ctx, native);
   InitMedia(r->ctx, native);
   InitAudio(r->ctx, native, config->audio_rate);
   JS_SetPropertyStr(r->ctx, global, "__native", native);

   const std::string prelude(reinterpret_cast<const char*>(kPrelude), sizeof(kPrelude));
   r->Check(JS_Eval(r->ctx, prelude.c_str(), prelude.size(), "<prelude>", JS_EVAL_TYPE_GLOBAL), "prelude");
   r->host = JS_GetPropertyStr(r->ctx, global, "__jsrt");
   JS_FreeValue(r->ctx, global);
   r->DrainJobs();
   return r;
}

void jsrt_destroy(jsrt* r)
{
   if (!r)
      return;
   JS_FreeValue(r->ctx, r->host);
   GpuReleaseJsState(r);
   ReleaseAudioJsState(r);
   JS_FreeContext(r->ctx);
   JS_FreeRuntime(r->rt);
   GpuShutdown(r);
   DestroyAudio(r);
   DestroyFonts(r);
   delete r;
}

int jsrt_eval(jsrt* r, const char* source, size_t length, const char* filename)
{
   const std::string code(source, length);
   const int type = IsModuleSource(code) ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL;
   const bool ok = r->Check(JS_Eval(r->ctx, code.c_str(), code.size(), filename ? filename : "<eval>", type), filename ? filename : "eval");
   r->DrainJobs();
   return ok ? 0 : -1;
}

int jsrt_eval_file(jsrt* r, const char* path)
{
   std::string resolved = path;
   if (!std::filesystem::path(resolved).is_absolute())
      resolved = ResolveAssetPath(r, resolved);
   bool ok;
   const std::string code = ReadAll(resolved, ok);
   if (!ok)
   {
      r->Log(JSRT_LOG_ERROR, "Cannot read " + resolved);
      return -1;
   }
   return jsrt_eval(r, code.data(), code.size(), resolved.c_str());
}

void jsrt_resize(jsrt* r, uint32_t width, uint32_t height)
{
   JSValue args[2] = { JS_NewInt32(r->ctx, static_cast<int32_t>(width)), JS_NewInt32(r->ctx, static_cast<int32_t>(height)) };
   r->CallHost("resize", 2, args);
   r->DrainJobs();
}

int jsrt_tick(jsrt* r, double now_ms)
{
   r->frameNew = false;
   r->tickNow = now_ms;
   MediaUpdate(r, now_ms);
   GpuTick(r);
   r->DrainJobs();
   JSValue now = JS_NewFloat64(r->ctx, now_ms);
   r->CallHost("tick", 1, &now);
   r->DrainJobs();
   for (int i = 0; i < 64; i++)
   {
      JSValue fn = JS_GetPropertyStr(r->ctx, r->host, "runTimers");
      JSValue n = JS_Call(r->ctx, fn, r->host, 0, nullptr);
      JS_FreeValue(r->ctx, fn);
      const double ran = JS_IsException(n) ? 0 : ToNumber(r->ctx, n);
      if (JS_IsException(n))
         LogException(r->ctx, "timers");
      JS_FreeValue(r->ctx, n);
      r->DrainJobs();
      if (ran <= 0)
         break;
   }
   r->CallHost("frame", 0, nullptr);
   r->DrainJobs();
   AudioRender(r, now_ms);
   r->CallHost("present", 0, nullptr);
   r->DrainJobs();
   GpuTick(r);
   r->DrainJobs();
   return r->frameNew ? 1 : 0;
}

Frame& jsrt::PresentFrame(const std::string& screen)
{
   Frame& f = frames[screen];
   f.serial++;
   frameNew = true;
   return f;
}

int jsrt_frame(jsrt* r, const uint8_t** rgba, uint32_t* width, uint32_t* height, uint32_t* stride)
{
   return jsrt_screen_frame(r, "", rgba, width, height, stride) ? 1 : 0;
}

uint32_t jsrt_screen_frame(jsrt* r, const char* name, const uint8_t** rgba, uint32_t* width, uint32_t* height, uint32_t* stride)
{
   auto it = r->frames.find(name ? name : "");
   if (it == r->frames.end() || it->second.pixels.empty())
      return 0;
   *rgba = it->second.pixels.data();
   *width = it->second.width;
   *height = it->second.height;
   *stride = it->second.stride;
   return it->second.serial;
}

void jsrt_set_screens(jsrt* r, const jsrt_screen* screens, uint32_t count)
{
   JSValue list = JS_NewArray(r->ctx);
   for (uint32_t i = 0; i < count; i++)
   {
      JSValue s = JS_NewObject(r->ctx);
      JS_SetPropertyStr(r->ctx, s, "name", JS_NewString(r->ctx, screens[i].name ? screens[i].name : ""));
      JS_SetPropertyStr(r->ctx, s, "width", JS_NewUint32(r->ctx, screens[i].width));
      JS_SetPropertyStr(r->ctx, s, "height", JS_NewUint32(r->ctx, screens[i].height));
      JS_SetPropertyUint32(r->ctx, list, i, s);
   }
   r->CallHost("screens", 1, &list);
   r->DrainJobs();
}

void jsrt_post_message(jsrt* r, const char* message)
{
   JSValue arg = JS_NewString(r->ctx, message);
   r->CallHost("message", 1, &arg);
   r->DrainJobs();
}

const char* jsrt_poll_message(jsrt* r)
{
   if (r->outbox.empty())
      return nullptr;
   r->polled = std::move(r->outbox.front());
   r->outbox.pop_front();
   return r->polled.c_str();
}

uint32_t jsrt_audio_read(jsrt* r, float* interleaved_stereo, uint32_t frames)
{
   return AudioReadFrames(r, interleaved_stereo, frames);
}

void jsrt_dispatch_key(jsrt* r, const char* type, const char* key, const char* code)
{
   JSValue args[3] = { JS_NewString(r->ctx, type), JS_NewString(r->ctx, key ? key : ""), JS_NewString(r->ctx, code ? code : "") };
   r->CallHost("key", 3, args);
   r->DrainJobs();
}

}
