// license:GPLv3+

#include "Gpu.h"
#include "Canvas2D.h"
#include "Media.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>

namespace
{

struct EnumEntry
{
   const char* name;
   uint32_t value;
};

#include "GpuEnums.inc"

enum Kind
{
   kGpu,
   kAdapter,
   kDevice,
   kQueue,
   kBuffer,
   kTexture,
   kTextureView,
   kSampler,
   kShaderModule,
   kBindGroupLayout,
   kPipelineLayout,
   kBindGroup,
   kRenderPipeline,
   kComputePipeline,
   kCommandEncoder,
   kCommandBuffer,
   kRenderPass,
   kComputePass,
   kQuerySet,
   kKindCount
};

const char* const kKindNames[kKindCount] = { "GPU", "GPUAdapter", "GPUDevice", "GPUQueue", "GPUBuffer", "GPUTexture", "GPUTextureView", "GPUSampler", "GPUShaderModule",
   "GPUBindGroupLayout", "GPUPipelineLayout", "GPUBindGroup", "GPURenderPipeline", "GPUComputePipeline", "GPUCommandEncoder", "GPUCommandBuffer", "GPURenderPassEncoder",
   "GPUComputePassEncoder", "GPUQuerySet" };

JSClassID gClass[kKindCount] = {};

struct Obj
{
   Kind kind;
   void* handle = nullptr;
   WGPUDevice device = nullptr;
   uint64_t size = 0;
   uint32_t usage = 0;
   int mapState = 0;
   std::vector<JSValue> mapped;
   uint32_t width = 0, height = 0, depth = 1, mips = 1, samples = 1;
   WGPUTextureFormat format = WGPUTextureFormat_Undefined;
   WGPUTextureDimension dimension = WGPUTextureDimension_2D;
};

void Release(Obj* o)
{
   if (!o->handle)
      return;
   switch (o->kind)
   {
   case kAdapter: wgpuAdapterRelease(static_cast<WGPUAdapter>(o->handle)); break;
   case kDevice: wgpuDeviceRelease(static_cast<WGPUDevice>(o->handle)); break;
   case kQueue: wgpuQueueRelease(static_cast<WGPUQueue>(o->handle)); break;
   case kBuffer: wgpuBufferRelease(static_cast<WGPUBuffer>(o->handle)); break;
   case kTexture: wgpuTextureRelease(static_cast<WGPUTexture>(o->handle)); break;
   case kTextureView: wgpuTextureViewRelease(static_cast<WGPUTextureView>(o->handle)); break;
   case kSampler: wgpuSamplerRelease(static_cast<WGPUSampler>(o->handle)); break;
   case kShaderModule: wgpuShaderModuleRelease(static_cast<WGPUShaderModule>(o->handle)); break;
   case kBindGroupLayout: wgpuBindGroupLayoutRelease(static_cast<WGPUBindGroupLayout>(o->handle)); break;
   case kPipelineLayout: wgpuPipelineLayoutRelease(static_cast<WGPUPipelineLayout>(o->handle)); break;
   case kBindGroup: wgpuBindGroupRelease(static_cast<WGPUBindGroup>(o->handle)); break;
   case kRenderPipeline: wgpuRenderPipelineRelease(static_cast<WGPURenderPipeline>(o->handle)); break;
   case kComputePipeline: wgpuComputePipelineRelease(static_cast<WGPUComputePipeline>(o->handle)); break;
   case kCommandEncoder: wgpuCommandEncoderRelease(static_cast<WGPUCommandEncoder>(o->handle)); break;
   case kCommandBuffer: wgpuCommandBufferRelease(static_cast<WGPUCommandBuffer>(o->handle)); break;
   case kRenderPass: wgpuRenderPassEncoderRelease(static_cast<WGPURenderPassEncoder>(o->handle)); break;
   case kComputePass: wgpuComputePassEncoderRelease(static_cast<WGPUComputePassEncoder>(o->handle)); break;
   case kQuerySet: wgpuQuerySetRelease(static_cast<WGPUQuerySet>(o->handle)); break;
   default: break;
   }
   o->handle = nullptr;
}

template <Kind K>
void Finalizer(JSRuntime* rt, JSValue v)
{
   Obj* o = static_cast<Obj*>(JS_GetOpaque(v, gClass[K]));
   if (!o)
      return;
   for (JSValue m : o->mapped)
      JS_FreeValueRT(rt, m);
   Release(o);
   delete o;
}

using FinalizerFn = void (*)(JSRuntime*, JSValue);
const FinalizerFn kFinalizers[kKindCount] = { Finalizer<kGpu>, Finalizer<kAdapter>, Finalizer<kDevice>, Finalizer<kQueue>, Finalizer<kBuffer>, Finalizer<kTexture>,
   Finalizer<kTextureView>, Finalizer<kSampler>, Finalizer<kShaderModule>, Finalizer<kBindGroupLayout>, Finalizer<kPipelineLayout>, Finalizer<kBindGroup>,
   Finalizer<kRenderPipeline>, Finalizer<kComputePipeline>, Finalizer<kCommandEncoder>, Finalizer<kCommandBuffer>, Finalizer<kRenderPass>, Finalizer<kComputePass>,
   Finalizer<kQuerySet> };

Obj* Get(JSValueConst v, Kind k)
{
   return JS_IsObject(v) ? static_cast<Obj*>(JS_GetOpaque(v, gClass[k])) : nullptr;
}

template <typename T>
T H(JSValueConst v, Kind k)
{
   Obj* o = Get(v, k);
   return o ? static_cast<T>(o->handle) : nullptr;
}

Gpu& GetGpu(JSContext* ctx)
{
   return *GetRuntime(ctx)->gpu;
}

JSValue Wrap(JSContext* ctx, Kind kind, void* handle, WGPUDevice device = nullptr)
{
   if (!handle)
      return JS_NULL;
   JSValue v = JS_NewObjectClass(ctx, static_cast<int>(gClass[kind]));
   auto* o = new Obj();
   o->kind = kind;
   o->handle = handle;
   o->device = device;
   JS_SetOpaque(v, o);
   return v;
}

#define ARG(i) (argc > (i) ? argv[(i)] : JS_UNDEFINED)
#define METHOD(name) JSValue name(JSContext* ctx, [[maybe_unused]] JSValueConst self, [[maybe_unused]] int argc, [[maybe_unused]] JSValueConst* argv)

bool Defined(JSValueConst v)
{
   return !JS_IsUndefined(v) && !JS_IsNull(v);
}

struct Prop
{
   JSContext* ctx;
   JSValue v;
   Prop(JSContext* c, JSValueConst obj, const char* name)
      : ctx(c)
      , v(JS_IsObject(obj) ? JS_GetPropertyStr(c, obj, name) : JS_UNDEFINED)
   {
   }
   Prop(JSContext* c, JSValueConst obj, uint32_t index)
      : ctx(c)
      , v(JS_IsObject(obj) ? JS_GetPropertyUint32(c, obj, index) : JS_UNDEFINED)
   {
   }
   ~Prop() { JS_FreeValue(ctx, v); }
   Prop(const Prop&) = delete;
   Prop& operator=(const Prop&) = delete;
   bool Def() const { return Defined(v); }
   operator JSValueConst() const { return v; }
};

double Num(JSContext* ctx, JSValueConst obj, const char* name, double def)
{
   Prop p(ctx, obj, name);
   return p.Def() ? ToNumber(ctx, p.v, def) : def;
}

bool Bool(JSContext* ctx, JSValueConst obj, const char* name, bool def)
{
   Prop p(ctx, obj, name);
   return p.Def() ? JS_ToBool(ctx, p.v) > 0 : def;
}

uint32_t ParseEnum(const EnumEntry* table, const std::string& s, uint32_t def)
{
   for (const EnumEntry* e = table; e->name; e++)
      if (s == e->name)
         return e->value;
   return def;
}

const char* EnumName(const EnumEntry* table, uint32_t value)
{
   for (const EnumEntry* e = table; e->name; e++)
      if (e->value == value)
         return e->name;
   return "";
}

uint32_t Enum(JSContext* ctx, JSValueConst obj, const char* name, const EnumEntry* table, uint32_t def)
{
   Prop p(ctx, obj, name);
   if (!p.Def())
      return def;
   const std::string s = ToStdString(ctx, p.v);
   const uint32_t v = ParseEnum(table, s, 0xFFFFFFFFu);
   if (v == 0xFFFFFFFFu)
   {
      GetRuntime(ctx)->Log(JSRT_LOG_WARN, std::string("WebGPU: unknown value '") + s + "' for " + name);
      return def;
   }
   return v;
}

int64_t Length(JSContext* ctx, JSValueConst arr)
{
   int64_t len = 0;
   if (!JS_IsObject(arr) || JS_GetLength(ctx, arr, &len) < 0)
      return 0;
   return len;
}

struct Arena
{
   std::deque<std::string> strings;
   std::deque<std::vector<WGPUConstantEntry>> constants;
   std::deque<std::vector<WGPUVertexAttribute>> attributes;
   std::vector<WGPUTextureView> views;

   ~Arena()
   {
      for (WGPUTextureView v : views)
         wgpuTextureViewRelease(v);
   }

   WGPUStringView Str(const std::string& s)
   {
      strings.push_back(s);
      return { strings.back().data(), strings.back().size() };
   }
   WGPUStringView OptStr(JSContext* ctx, JSValueConst obj, const char* name)
   {
      Prop p(ctx, obj, name);
      if (!p.Def())
         return { nullptr, WGPU_STRLEN };
      return Str(ToStdString(ctx, p.v));
   }
};

WGPUExtent3D Extent(JSContext* ctx, JSValueConst v)
{
   WGPUExtent3D e { 1, 1, 1 };
   if (JS_IsArray(v))
   {
      const int64_t n = Length(ctx, v);
      if (n > 0) e.width = static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, 0u), 1));
      if (n > 1) e.height = static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, 1u), 1));
      if (n > 2) e.depthOrArrayLayers = static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, 2u), 1));
   }
   else if (JS_IsObject(v))
   {
      e.width = static_cast<uint32_t>(Num(ctx, v, "width", 1));
      e.height = static_cast<uint32_t>(Num(ctx, v, "height", 1));
      e.depthOrArrayLayers = static_cast<uint32_t>(Num(ctx, v, "depthOrArrayLayers", 1));
   }
   return e;
}

WGPUOrigin3D Origin(JSContext* ctx, JSValueConst v)
{
   WGPUOrigin3D o { 0, 0, 0 };
   if (JS_IsArray(v))
   {
      const int64_t n = Length(ctx, v);
      if (n > 0) o.x = static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, 0u)));
      if (n > 1) o.y = static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, 1u)));
      if (n > 2) o.z = static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, 2u)));
   }
   else if (JS_IsObject(v))
   {
      o.x = static_cast<uint32_t>(Num(ctx, v, "x", 0));
      o.y = static_cast<uint32_t>(Num(ctx, v, "y", 0));
      o.z = static_cast<uint32_t>(Num(ctx, v, "z", 0));
   }
   return o;
}

WGPUColor Color(JSContext* ctx, JSValueConst v)
{
   WGPUColor c { 0, 0, 0, 0 };
   if (JS_IsArray(v))
   {
      double* f[4] = { &c.r, &c.g, &c.b, &c.a };
      for (uint32_t i = 0; i < 4 && i < Length(ctx, v); i++)
         *f[i] = ToNumber(ctx, Prop(ctx, v, i));
   }
   else if (JS_IsObject(v))
   {
      c.r = Num(ctx, v, "r", 0);
      c.g = Num(ctx, v, "g", 0);
      c.b = Num(ctx, v, "b", 0);
      c.a = Num(ctx, v, "a", 0);
   }
   return c;
}

JSValue NewError(JSContext* ctx, const std::string& message)
{
   JSValue err = JS_NewError(ctx);
   JS_SetPropertyStr(ctx, err, "message", JS_NewString(ctx, message.c_str()));
   return err;
}

Pending* NewPending(JSContext* ctx, JSValue& promise)
{
   JSValue funcs[2];
   promise = JS_NewPromiseCapability(ctx, funcs);
   auto p = std::make_unique<Pending>();
   p->ctx = ctx;
   p->resolve = funcs[0];
   p->reject = funcs[1];
   Pending* raw = p.get();
   GetGpu(ctx).pending.push_back(std::move(p));
   return raw;
}

void Settle(Pending* p, bool ok, JSValue value)
{
   if (!p->cancelled)
   {
      JSContext* ctx = p->ctx;
      JSValue r = JS_Call(ctx, ok ? p->resolve : p->reject, JS_UNDEFINED, 1, &value);
      JS_FreeValue(ctx, r);
      JS_FreeValue(ctx, value);
      JS_FreeValue(ctx, p->resolve);
      JS_FreeValue(ctx, p->reject);
      JS_FreeValue(ctx, p->keep);
      auto& list = GetGpu(ctx).pending;
      list.remove_if([p](const std::unique_ptr<Pending>& e) { return e.get() == p; });
   }
}

JSValue Resolved(JSContext* ctx, JSValue value)
{
   JSValue promise;
   Pending* p = NewPending(ctx, promise);
   Settle(p, true, value);
   return promise;
}

JSValue Rejected(JSContext* ctx, const std::string& message)
{
   JSValue promise;
   Pending* p = NewPending(ctx, promise);
   Settle(p, false, NewError(ctx, message));
   return promise;
}

JSValue MakeSet(JSContext* ctx, const std::vector<std::string>& items)
{
   JSValue arr = JS_NewArray(ctx);
   for (uint32_t i = 0; i < items.size(); i++)
      JS_SetPropertyUint32(ctx, arr, i, JS_NewString(ctx, items[i].c_str()));
   JSValue global = JS_GetGlobalObject(ctx);
   JSValue ctor = JS_GetPropertyStr(ctx, global, "Set");
   JSValue set = JS_CallConstructor(ctx, ctor, 1, &arr);
   JS_FreeValue(ctx, ctor);
   JS_FreeValue(ctx, global);
   JS_FreeValue(ctx, arr);
   return set;
}

#define LIMITS_U32(X) X(maxTextureDimension1D) X(maxTextureDimension2D) X(maxTextureDimension3D) X(maxTextureArrayLayers) X(maxBindGroups) \
   X(maxBindGroupsPlusVertexBuffers) X(maxBindingsPerBindGroup) X(maxDynamicUniformBuffersPerPipelineLayout) X(maxDynamicStorageBuffersPerPipelineLayout) \
   X(maxSampledTexturesPerShaderStage) X(maxSamplersPerShaderStage) X(maxStorageBuffersPerShaderStage) X(maxStorageTexturesPerShaderStage) \
   X(maxUniformBuffersPerShaderStage) X(minUniformBufferOffsetAlignment) X(minStorageBufferOffsetAlignment) X(maxVertexBuffers) X(maxVertexAttributes) \
   X(maxVertexBufferArrayStride) X(maxInterStageShaderVariables) X(maxColorAttachments) X(maxColorAttachmentBytesPerSample) X(maxComputeWorkgroupStorageSize) \
   X(maxComputeInvocationsPerWorkgroup) X(maxComputeWorkgroupSizeX) X(maxComputeWorkgroupSizeY) X(maxComputeWorkgroupSizeZ) X(maxComputeWorkgroupsPerDimension)
#define LIMITS_U64(X) X(maxUniformBufferBindingSize) X(maxStorageBufferBindingSize) X(maxBufferSize)

JSValue LimitsObject(JSContext* ctx, const WGPULimits& l)
{
   JSValue o = JS_NewObject(ctx);
#define SET_LIMIT(name) JS_SetPropertyStr(ctx, o, #name, JS_NewFloat64(ctx, static_cast<double>(l.name)));
   LIMITS_U32(SET_LIMIT)
   LIMITS_U64(SET_LIMIT)
#undef SET_LIMIT
   return o;
}

std::vector<std::string> FeatureNames(const WGPUSupportedFeatures& f)
{
   std::vector<std::string> out;
   for (size_t i = 0; i < f.featureCount; i++)
   {
      const char* n = EnumName(kFeatureName, static_cast<uint32_t>(f.features[i]));
      if (*n)
         out.emplace_back(n);
   }
   return out;
}

void LogCallback(WGPULogLevel level, WGPUStringView message, void* userdata)
{
   auto* rt = static_cast<jsrt*>(userdata);
   rt->Log(level <= WGPULogLevel_Error ? JSRT_LOG_ERROR : JSRT_LOG_WARN, "wgpu: " + std::string(message.data ? message.data : "", message.data ? (message.length == WGPU_STRLEN ? strlen(message.data) : message.length) : 0));
}

std::string SV(WGPUStringView s)
{
   if (!s.data)
      return std::string();
   return std::string(s.data, s.length == WGPU_STRLEN ? strlen(s.data) : s.length);
}

void EnsureInstance(JSContext* ctx)
{
   Gpu& gpu = GetGpu(ctx);
   if (gpu.instance)
      return;
   wgpuSetLogCallback(LogCallback, GetRuntime(ctx));
   wgpuSetLogLevel(WGPULogLevel_Warn);
   WGPUInstanceExtras extras {};
   extras.chain.sType = static_cast<WGPUSType>(WGPUSType_InstanceExtras);
   extras.backends = WGPUInstanceBackend_All;
   if (const char* b = getenv("JSRT_WGPU_BACKEND"))
   {
      const std::string name = b;
      extras.backends = name == "vulkan" ? WGPUInstanceBackend_Vulkan : name == "metal" ? WGPUInstanceBackend_Metal : name == "dx12" ? WGPUInstanceBackend_DX12 : name == "gl" ? WGPUInstanceBackend_GL : WGPUInstanceBackend_All;
   }
   WGPUInstanceDescriptor desc = WGPU_INSTANCE_DESCRIPTOR_INIT;
   desc.nextInChain = &extras.chain;
   gpu.instance = wgpuCreateInstance(&desc);
}

WGPULimits AdapterLimits(WGPUAdapter adapter)
{
   WGPULimits limits = WGPU_LIMITS_INIT;
   wgpuAdapterGetLimits(adapter, &limits);
   limits.nextInChain = nullptr;
   limits.maxSamplersPerShaderStage = std::min(limits.maxSamplersPerShaderStage, 16u);
   limits.maxSampledTexturesPerShaderStage = std::min(limits.maxSampledTexturesPerShaderStage, 48u);
   return limits;
}

METHOD(Gpu_RequestAdapter)
{
   EnsureInstance(ctx);
   Gpu& gpu = GetGpu(ctx);
   if (!gpu.instance)
      return Resolved(ctx, JS_NULL);
   WGPURequestAdapterOptions opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
   opts.featureLevel = WGPUFeatureLevel_Core;
   opts.powerPreference = static_cast<WGPUPowerPreference>(Enum(ctx, ARG(0), "powerPreference", kPowerPreference, WGPUPowerPreference_HighPerformance));
   opts.forceFallbackAdapter = Bool(ctx, ARG(0), "forceFallbackAdapter", false);
   struct Result
   {
      WGPUAdapter adapter = nullptr;
      bool done = false;
      std::string message;
   } result;
   WGPURequestAdapterCallbackInfo cb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
   cb.mode = WGPUCallbackMode_AllowSpontaneous;
   cb.callback = [](WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void* u1, void*) {
      auto* r = static_cast<Result*>(u1);
      r->adapter = status == WGPURequestAdapterStatus_Success ? adapter : nullptr;
      r->message = SV(message);
      r->done = true;
   };
   cb.userdata1 = &result;
   wgpuInstanceRequestAdapter(gpu.instance, &opts, cb);
   for (int i = 0; i < 1000 && !result.done; i++)
      wgpuInstanceProcessEvents(gpu.instance);
   if (!result.adapter)
   {
      GetRuntime(ctx)->Log(JSRT_LOG_WARN, "WebGPU: no adapter " + result.message);
      return Resolved(ctx, JS_NULL);
   }
   JSValue a = Wrap(ctx, kAdapter, result.adapter);
   WGPUSupportedFeatures features = WGPU_SUPPORTED_FEATURES_INIT;
   wgpuAdapterGetFeatures(result.adapter, &features);
   JS_DefinePropertyValueStr(ctx, a, "features", MakeSet(ctx, FeatureNames(features)), JS_PROP_ENUMERABLE);
   wgpuSupportedFeaturesFreeMembers(features);
   const WGPULimits limits = AdapterLimits(result.adapter);
   JS_DefinePropertyValueStr(ctx, a, "limits", LimitsObject(ctx, limits), JS_PROP_ENUMERABLE);
   WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
   wgpuAdapterGetInfo(result.adapter, &info);
   JSValue infoObj = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, infoObj, "vendor", JS_NewString(ctx, SV(info.vendor).c_str()));
   JS_SetPropertyStr(ctx, infoObj, "architecture", JS_NewString(ctx, SV(info.architecture).c_str()));
   JS_SetPropertyStr(ctx, infoObj, "device", JS_NewString(ctx, SV(info.device).c_str()));
   JS_SetPropertyStr(ctx, infoObj, "description", JS_NewString(ctx, SV(info.description).c_str()));
   JS_SetPropertyStr(ctx, infoObj, "subgroupMinSize", JS_NewInt32(ctx, static_cast<int32_t>(info.subgroupMinSize)));
   JS_SetPropertyStr(ctx, infoObj, "subgroupMaxSize", JS_NewInt32(ctx, static_cast<int32_t>(info.subgroupMaxSize)));
   JS_SetPropertyStr(ctx, infoObj, "isFallbackAdapter", JS_FALSE);
   wgpuAdapterInfoFreeMembers(info);
   JS_DefinePropertyValueStr(ctx, a, "info", infoObj, JS_PROP_ENUMERABLE);
   JS_DefinePropertyValueStr(ctx, a, "isFallbackAdapter", JS_FALSE, JS_PROP_ENUMERABLE);
   return Resolved(ctx, a);
}

METHOD(Gpu_PreferredFormat)
{
   return JS_NewString(ctx, "rgba8unorm");
}

METHOD(Adapter_RequestDevice)
{
   WGPUAdapter adapter = H<WGPUAdapter>(self, kAdapter);
   if (!adapter)
      return Rejected(ctx, "Invalid adapter");
   jsrt* rt = GetRuntime(ctx);
   std::vector<WGPUFeatureName> features;
   Prop req(ctx, ARG(0), "requiredFeatures");
   for (int64_t i = 0; i < Length(ctx, req); i++)
   {
      const uint32_t f = ParseEnum(kFeatureName, ToStdString(ctx, Prop(ctx, req, static_cast<uint32_t>(i))), 0);
      if (f)
         features.push_back(static_cast<WGPUFeatureName>(f));
   }
   WGPULimits limits = AdapterLimits(adapter);
   Prop reqLimits(ctx, ARG(0), "requiredLimits");
   if (reqLimits.Def())
   {
#define READ_LIMIT(name) { Prop p(ctx, reqLimits, #name); if (p.Def()) limits.name = static_cast<decltype(limits.name)>(ToNumber(ctx, p.v)); }
      LIMITS_U32(READ_LIMIT)
      LIMITS_U64(READ_LIMIT)
#undef READ_LIMIT
   }
   WGPUDeviceDescriptor desc = WGPU_DEVICE_DESCRIPTOR_INIT;
   desc.requiredFeatureCount = features.size();
   desc.requiredFeatures = features.data();
   desc.requiredLimits = &limits;
   desc.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
   desc.deviceLostCallbackInfo.callback = [](WGPUDevice const*, WGPUDeviceLostReason reason, WGPUStringView message, void* u1, void*) {
      if (reason != WGPUDeviceLostReason_Destroyed && reason != WGPUDeviceLostReason_CallbackCancelled)
         static_cast<jsrt*>(u1)->Log(JSRT_LOG_ERROR, "WebGPU device lost: " + SV(message));
   };
   desc.deviceLostCallbackInfo.userdata1 = rt;
   desc.uncapturedErrorCallbackInfo.callback = [](WGPUDevice const*, WGPUErrorType type, WGPUStringView message, void* u1, void*) {
      auto* r = static_cast<jsrt*>(u1);
      const uint32_t n = r->gpu->errorCount++;
      if (n < 64 || n % 1000 == 0)
         r->Log(JSRT_LOG_ERROR, std::string("WebGPU ") + (type == WGPUErrorType_Validation ? "validation" : type == WGPUErrorType_OutOfMemory ? "out-of-memory" : "internal") + " error: " + SV(message));
   };
   desc.uncapturedErrorCallbackInfo.userdata1 = rt;
   struct Result
   {
      WGPUDevice device = nullptr;
      bool done = false;
      std::string message;
   } result;
   WGPURequestDeviceCallbackInfo cb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
   cb.mode = WGPUCallbackMode_AllowSpontaneous;
   cb.callback = [](WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message, void* u1, void*) {
      auto* r = static_cast<Result*>(u1);
      r->device = status == WGPURequestDeviceStatus_Success ? device : nullptr;
      r->message = SV(message);
      r->done = true;
   };
   cb.userdata1 = &result;
   wgpuAdapterRequestDevice(adapter, &desc, cb);
   for (int i = 0; i < 1000 && !result.done; i++)
      wgpuInstanceProcessEvents(GetGpu(ctx).instance);
   if (!result.device)
      return Rejected(ctx, "requestDevice failed: " + result.message);
   wgpuDeviceAddRef(result.device);
   GetGpu(ctx).devices.push_back(result.device);
   {
      wgpuDevicePushErrorScope(result.device, WGPUErrorFilter_Validation);
      WGPUTextureFormat srgb = WGPUTextureFormat_RGBA8UnormSrgb;
      WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
      td.size = { 1, 1, 1 };
      td.format = WGPUTextureFormat_RGBA8Unorm;
      td.usage = WGPUTextureUsage_TextureBinding;
      td.viewFormatCount = 1;
      td.viewFormats = &srgb;
      WGPUTexture probe = wgpuDeviceCreateTexture(result.device, &td);
      struct Probe
      {
         bool done = false;
         bool failed = false;
      } probeResult;
      WGPUPopErrorScopeCallbackInfo pcb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
      pcb.mode = WGPUCallbackMode_AllowSpontaneous;
      pcb.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView, void* u1, void*) {
         auto* p = static_cast<Probe*>(u1);
         p->failed = status == WGPUPopErrorScopeStatus_Success && type != WGPUErrorType_NoError;
         p->done = true;
      };
      pcb.userdata1 = &probeResult;
      wgpuDevicePopErrorScope(result.device, pcb);
      for (int i = 0; i < 100 && !probeResult.done; i++)
      {
         wgpuDevicePoll(result.device, true, nullptr);
         wgpuInstanceProcessEvents(GetGpu(ctx).instance);
      }
      if (probe)
         wgpuTextureRelease(probe);
      if (probeResult.failed)
      {
         GetGpu(ctx).noViewFormats.push_back(result.device);
         rt->Log(JSRT_LOG_WARN, "WebGPU: this device does not support texture view formats, they are ignored");
      }
   }
   JSValue d = Wrap(ctx, kDevice, result.device, result.device);
   JS_DefinePropertyValueStr(ctx, d, "queue", Wrap(ctx, kQueue, wgpuDeviceGetQueue(result.device), result.device), JS_PROP_ENUMERABLE);
   WGPUSupportedFeatures sf = WGPU_SUPPORTED_FEATURES_INIT;
   wgpuDeviceGetFeatures(result.device, &sf);
   JS_DefinePropertyValueStr(ctx, d, "features", MakeSet(ctx, FeatureNames(sf)), JS_PROP_ENUMERABLE);
   wgpuSupportedFeaturesFreeMembers(sf);
   WGPULimits dl = WGPU_LIMITS_INIT;
   wgpuDeviceGetLimits(result.device, &dl);
   JS_DefinePropertyValueStr(ctx, d, "limits", LimitsObject(ctx, dl), JS_PROP_ENUMERABLE);
   JSValue lostFuncs[2];
   JSValue lost = JS_NewPromiseCapability(ctx, lostFuncs);
   JS_FreeValue(ctx, lostFuncs[0]);
   JS_FreeValue(ctx, lostFuncs[1]);
   JS_DefinePropertyValueStr(ctx, d, "lost", lost, JS_PROP_ENUMERABLE);
   JSValue adapterInfo = JS_GetPropertyStr(ctx, self, "info");
   JS_DefinePropertyValueStr(ctx, d, "adapterInfo", adapterInfo, JS_PROP_ENUMERABLE);
   return Resolved(ctx, d);
}

WGPUDevice DeviceOf(JSValueConst self)
{
   return H<WGPUDevice>(self, kDevice);
}

METHOD(Device_CreateBuffer)
{
   WGPUDevice device = DeviceOf(self);
   Arena arena;
   WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   d.size = static_cast<uint64_t>(Num(ctx, ARG(0), "size", 0));
   d.usage = static_cast<WGPUBufferUsage>(Num(ctx, ARG(0), "usage", 0));
   d.mappedAtCreation = Bool(ctx, ARG(0), "mappedAtCreation", false);
   WGPUBuffer b = wgpuDeviceCreateBuffer(device, &d);
   JSValue v = Wrap(ctx, kBuffer, b, device);
   if (Obj* o = Get(v, kBuffer))
   {
      o->size = d.size;
      o->usage = static_cast<uint32_t>(d.usage);
      o->mapState = d.mappedAtCreation ? 2 : 0;
   }
   return v;
}

void FillTextureObj(Obj* o, const WGPUTextureDescriptor& d)
{
   o->width = d.size.width;
   o->height = d.size.height;
   o->depth = d.size.depthOrArrayLayers;
   o->mips = d.mipLevelCount;
   o->samples = d.sampleCount;
   o->format = d.format;
   o->dimension = d.dimension;
   o->usage = static_cast<uint32_t>(d.usage);
}

METHOD(Device_CreateTexture)
{
   WGPUDevice device = DeviceOf(self);
   Arena arena;
   JSValueConst desc = ARG(0);
   WGPUTextureDescriptor d = WGPU_TEXTURE_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, desc, "label");
   d.size = Extent(ctx, Prop(ctx, desc, "size"));
   d.format = static_cast<WGPUTextureFormat>(Enum(ctx, desc, "format", kTextureFormat, WGPUTextureFormat_RGBA8Unorm));
   d.usage = static_cast<WGPUTextureUsage>(Num(ctx, desc, "usage", 0));
   d.dimension = static_cast<WGPUTextureDimension>(Enum(ctx, desc, "dimension", kTextureDimension, WGPUTextureDimension_2D));
   d.mipLevelCount = static_cast<uint32_t>(Num(ctx, desc, "mipLevelCount", 1));
   d.sampleCount = static_cast<uint32_t>(Num(ctx, desc, "sampleCount", 1));
   std::vector<WGPUTextureFormat> viewFormats;
   Prop vf(ctx, desc, "viewFormats");
   for (int64_t i = 0; i < Length(ctx, vf); i++)
      viewFormats.push_back(static_cast<WGPUTextureFormat>(ParseEnum(kTextureFormat, ToStdString(ctx, Prop(ctx, vf, static_cast<uint32_t>(i))), WGPUTextureFormat_Undefined)));
   const auto& nvf = GetGpu(ctx).noViewFormats;
   if (std::find(nvf.begin(), nvf.end(), device) != nvf.end())
      viewFormats.clear();
   d.viewFormatCount = viewFormats.size();
   d.viewFormats = viewFormats.data();
   WGPUTexture t = wgpuDeviceCreateTexture(device, &d);
   JSValue v = Wrap(ctx, kTexture, t, device);
   if (Obj* o = Get(v, kTexture))
      FillTextureObj(o, d);
   return v;
}

METHOD(Device_CreateSampler)
{
   Arena arena;
   JSValueConst desc = ARG(0);
   WGPUSamplerDescriptor d = WGPU_SAMPLER_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, desc, "label");
   d.addressModeU = static_cast<WGPUAddressMode>(Enum(ctx, desc, "addressModeU", kAddressMode, WGPUAddressMode_ClampToEdge));
   d.addressModeV = static_cast<WGPUAddressMode>(Enum(ctx, desc, "addressModeV", kAddressMode, WGPUAddressMode_ClampToEdge));
   d.addressModeW = static_cast<WGPUAddressMode>(Enum(ctx, desc, "addressModeW", kAddressMode, WGPUAddressMode_ClampToEdge));
   d.magFilter = static_cast<WGPUFilterMode>(Enum(ctx, desc, "magFilter", kFilterMode, WGPUFilterMode_Nearest));
   d.minFilter = static_cast<WGPUFilterMode>(Enum(ctx, desc, "minFilter", kFilterMode, WGPUFilterMode_Nearest));
   d.mipmapFilter = static_cast<WGPUMipmapFilterMode>(Enum(ctx, desc, "mipmapFilter", kMipmapFilterMode, WGPUMipmapFilterMode_Nearest));
   d.lodMinClamp = static_cast<float>(Num(ctx, desc, "lodMinClamp", 0));
   d.lodMaxClamp = static_cast<float>(Num(ctx, desc, "lodMaxClamp", 32));
   d.compare = static_cast<WGPUCompareFunction>(Enum(ctx, desc, "compare", kCompareFunction, WGPUCompareFunction_Undefined));
   d.maxAnisotropy = static_cast<uint16_t>(Num(ctx, desc, "maxAnisotropy", 1));
   if (d.maxAnisotropy > 1 && (d.magFilter != WGPUFilterMode_Linear || d.minFilter != WGPUFilterMode_Linear || d.mipmapFilter != WGPUMipmapFilterMode_Linear))
      d.maxAnisotropy = 1;
   return Wrap(ctx, kSampler, wgpuDeviceCreateSampler(DeviceOf(self), &d));
}

METHOD(Device_CreateShaderModule)
{
   Arena arena;
   WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
   wgsl.code = arena.Str(ToStdString(ctx, Prop(ctx, ARG(0), "code")));
   WGPUShaderModuleDescriptor d = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
   d.nextInChain = &wgsl.chain;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   return Wrap(ctx, kShaderModule, wgpuDeviceCreateShaderModule(DeviceOf(self), &d));
}

METHOD(Device_CreateBindGroupLayout)
{
   Arena arena;
   Prop entries(ctx, ARG(0), "entries");
   std::vector<WGPUBindGroupLayoutEntry> list;
   for (int64_t i = 0; i < Length(ctx, entries); i++)
   {
      Prop e(ctx, entries, static_cast<uint32_t>(i));
      WGPUBindGroupLayoutEntry le = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
      le.binding = static_cast<uint32_t>(Num(ctx, e, "binding", 0));
      le.visibility = static_cast<WGPUShaderStage>(Num(ctx, e, "visibility", 0));
      Prop buffer(ctx, e, "buffer");
      Prop sampler(ctx, e, "sampler");
      Prop texture(ctx, e, "texture");
      Prop storage(ctx, e, "storageTexture");
      if (buffer.Def())
      {
         le.buffer.type = static_cast<WGPUBufferBindingType>(Enum(ctx, buffer, "type", kBufferBindingType, WGPUBufferBindingType_Uniform));
         le.buffer.hasDynamicOffset = Bool(ctx, buffer, "hasDynamicOffset", false);
         le.buffer.minBindingSize = static_cast<uint64_t>(Num(ctx, buffer, "minBindingSize", 0));
      }
      if (sampler.Def())
         le.sampler.type = static_cast<WGPUSamplerBindingType>(Enum(ctx, sampler, "type", kSamplerBindingType, WGPUSamplerBindingType_Filtering));
      if (texture.Def())
      {
         le.texture.sampleType = static_cast<WGPUTextureSampleType>(Enum(ctx, texture, "sampleType", kTextureSampleType, WGPUTextureSampleType_Float));
         le.texture.viewDimension = static_cast<WGPUTextureViewDimension>(Enum(ctx, texture, "viewDimension", kTextureViewDimension, WGPUTextureViewDimension_2D));
         le.texture.multisampled = Bool(ctx, texture, "multisampled", false);
      }
      if (storage.Def())
      {
         le.storageTexture.access = static_cast<WGPUStorageTextureAccess>(Enum(ctx, storage, "access", kStorageTextureAccess, WGPUStorageTextureAccess_WriteOnly));
         le.storageTexture.format = static_cast<WGPUTextureFormat>(Enum(ctx, storage, "format", kTextureFormat, WGPUTextureFormat_Undefined));
         le.storageTexture.viewDimension = static_cast<WGPUTextureViewDimension>(Enum(ctx, storage, "viewDimension", kTextureViewDimension, WGPUTextureViewDimension_2D));
      }
      list.push_back(le);
   }
   WGPUBindGroupLayoutDescriptor d = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   d.entryCount = list.size();
   d.entries = list.data();
   return Wrap(ctx, kBindGroupLayout, wgpuDeviceCreateBindGroupLayout(DeviceOf(self), &d));
}

METHOD(Device_CreatePipelineLayout)
{
   Arena arena;
   Prop layouts(ctx, ARG(0), "bindGroupLayouts");
   std::vector<WGPUBindGroupLayout> list;
   for (int64_t i = 0; i < Length(ctx, layouts); i++)
      list.push_back(H<WGPUBindGroupLayout>(Prop(ctx, layouts, static_cast<uint32_t>(i)), kBindGroupLayout));
   WGPUPipelineLayoutDescriptor d = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   d.bindGroupLayoutCount = list.size();
   d.bindGroupLayouts = list.data();
   return Wrap(ctx, kPipelineLayout, wgpuDeviceCreatePipelineLayout(DeviceOf(self), &d));
}

WGPUTextureView ViewOf(JSValueConst v, Arena& arena)
{
   if (WGPUTextureView view = H<WGPUTextureView>(v, kTextureView))
      return view;
   if (WGPUTexture tex = H<WGPUTexture>(v, kTexture))
   {
      WGPUTextureView view = wgpuTextureCreateView(tex, nullptr);
      arena.views.push_back(view);
      return view;
   }
   return nullptr;
}

METHOD(Device_CreateBindGroup)
{
   Arena arena;
   Prop entries(ctx, ARG(0), "entries");
   std::vector<WGPUBindGroupEntry> list;
   for (int64_t i = 0; i < Length(ctx, entries); i++)
   {
      Prop e(ctx, entries, static_cast<uint32_t>(i));
      WGPUBindGroupEntry be = WGPU_BIND_GROUP_ENTRY_INIT;
      be.binding = static_cast<uint32_t>(Num(ctx, e, "binding", 0));
      Prop res(ctx, e, "resource");
      if (WGPUSampler s = H<WGPUSampler>(res, kSampler))
         be.sampler = s;
      else if (WGPUTextureView view = ViewOf(res, arena))
         be.textureView = view;
      else if (WGPUBuffer b = H<WGPUBuffer>(res, kBuffer))
      {
         be.buffer = b;
         be.size = WGPU_WHOLE_SIZE;
      }
      else
      {
         Prop buf(ctx, res, "buffer");
         be.buffer = H<WGPUBuffer>(buf, kBuffer);
         be.offset = static_cast<uint64_t>(Num(ctx, res, "offset", 0));
         Prop size(ctx, res, "size");
         be.size = size.Def() ? static_cast<uint64_t>(ToNumber(ctx, size.v)) : WGPU_WHOLE_SIZE;
      }
      list.push_back(be);
   }
   WGPUBindGroupDescriptor d = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   d.layout = H<WGPUBindGroupLayout>(Prop(ctx, ARG(0), "layout"), kBindGroupLayout);
   d.entryCount = list.size();
   d.entries = list.data();
   return Wrap(ctx, kBindGroup, wgpuDeviceCreateBindGroup(DeviceOf(self), &d));
}

void ReadConstants(JSContext* ctx, JSValueConst stage, Arena& arena, size_t& count, const WGPUConstantEntry*& entries)
{
   count = 0;
   entries = nullptr;
   Prop c(ctx, stage, "constants");
   if (!JS_IsObject(c.v))
      return;
   JSPropertyEnum* props;
   uint32_t n;
   if (JS_GetOwnPropertyNames(ctx, &props, &n, c.v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
      return;
   arena.constants.emplace_back();
   auto& list = arena.constants.back();
   for (uint32_t i = 0; i < n; i++)
   {
      const char* key = JS_AtomToCString(ctx, props[i].atom);
      JSValue val = JS_GetProperty(ctx, c.v, props[i].atom);
      WGPUConstantEntry ce = WGPU_CONSTANT_ENTRY_INIT;
      ce.key = arena.Str(key ? key : "");
      ce.value = ToNumber(ctx, val);
      list.push_back(ce);
      JS_FreeValue(ctx, val);
      JS_FreeCString(ctx, key);
   }
   JS_FreePropertyEnum(ctx, props, n);
   count = list.size();
   entries = list.data();
}

WGPUBlendComponent BlendComponent(JSContext* ctx, JSValueConst v)
{
   WGPUBlendComponent c = WGPU_BLEND_COMPONENT_INIT;
   c.operation = static_cast<WGPUBlendOperation>(Enum(ctx, v, "operation", kBlendOperation, WGPUBlendOperation_Add));
   c.srcFactor = static_cast<WGPUBlendFactor>(Enum(ctx, v, "srcFactor", kBlendFactor, WGPUBlendFactor_One));
   c.dstFactor = static_cast<WGPUBlendFactor>(Enum(ctx, v, "dstFactor", kBlendFactor, WGPUBlendFactor_Zero));
   return c;
}

WGPUStencilFaceState StencilFace(JSContext* ctx, JSValueConst v)
{
   WGPUStencilFaceState s = WGPU_STENCIL_FACE_STATE_INIT;
   s.compare = static_cast<WGPUCompareFunction>(Enum(ctx, v, "compare", kCompareFunction, WGPUCompareFunction_Always));
   s.failOp = static_cast<WGPUStencilOperation>(Enum(ctx, v, "failOp", kStencilOperation, WGPUStencilOperation_Keep));
   s.depthFailOp = static_cast<WGPUStencilOperation>(Enum(ctx, v, "depthFailOp", kStencilOperation, WGPUStencilOperation_Keep));
   s.passOp = static_cast<WGPUStencilOperation>(Enum(ctx, v, "passOp", kStencilOperation, WGPUStencilOperation_Keep));
   return s;
}

WGPURenderPipeline CreateRenderPipeline(JSContext* ctx, WGPUDevice device, JSValueConst desc)
{
   Arena arena;
   WGPURenderPipelineDescriptor d = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, desc, "label");
   d.layout = H<WGPUPipelineLayout>(Prop(ctx, desc, "layout"), kPipelineLayout);

   Prop vertex(ctx, desc, "vertex");
   d.vertex.module = H<WGPUShaderModule>(Prop(ctx, vertex, "module"), kShaderModule);
   d.vertex.entryPoint = arena.OptStr(ctx, vertex, "entryPoint");
   ReadConstants(ctx, vertex, arena, d.vertex.constantCount, d.vertex.constants);
   std::vector<WGPUVertexBufferLayout> buffers;
   Prop vb(ctx, vertex, "buffers");
   for (int64_t i = 0; i < Length(ctx, vb); i++)
   {
      Prop b(ctx, vb, static_cast<uint32_t>(i));
      WGPUVertexBufferLayout l = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
      if (b.Def())
      {
         l.arrayStride = static_cast<uint64_t>(Num(ctx, b, "arrayStride", 0));
         l.stepMode = static_cast<WGPUVertexStepMode>(Enum(ctx, b, "stepMode", kVertexStepMode, WGPUVertexStepMode_Vertex));
         arena.attributes.emplace_back();
         auto& attrs = arena.attributes.back();
         Prop a(ctx, b, "attributes");
         for (int64_t k = 0; k < Length(ctx, a); k++)
         {
            Prop at(ctx, a, static_cast<uint32_t>(k));
            WGPUVertexAttribute va = WGPU_VERTEX_ATTRIBUTE_INIT;
            va.format = static_cast<WGPUVertexFormat>(Enum(ctx, at, "format", kVertexFormat, WGPUVertexFormat_Float32));
            va.offset = static_cast<uint64_t>(Num(ctx, at, "offset", 0));
            va.shaderLocation = static_cast<uint32_t>(Num(ctx, at, "shaderLocation", 0));
            attrs.push_back(va);
         }
         l.attributeCount = attrs.size();
         l.attributes = attrs.data();
      }
      buffers.push_back(l);
   }
   d.vertex.bufferCount = buffers.size();
   d.vertex.buffers = buffers.data();

   Prop prim(ctx, desc, "primitive");
   d.primitive.topology = static_cast<WGPUPrimitiveTopology>(Enum(ctx, prim, "topology", kPrimitiveTopology, WGPUPrimitiveTopology_TriangleList));
   d.primitive.stripIndexFormat = static_cast<WGPUIndexFormat>(Enum(ctx, prim, "stripIndexFormat", kIndexFormat, WGPUIndexFormat_Undefined));
   d.primitive.frontFace = static_cast<WGPUFrontFace>(Enum(ctx, prim, "frontFace", kFrontFace, WGPUFrontFace_CCW));
   d.primitive.cullMode = static_cast<WGPUCullMode>(Enum(ctx, prim, "cullMode", kCullMode, WGPUCullMode_None));
   d.primitive.unclippedDepth = Bool(ctx, prim, "unclippedDepth", false);

   WGPUDepthStencilState ds = WGPU_DEPTH_STENCIL_STATE_INIT;
   Prop dsv(ctx, desc, "depthStencil");
   if (dsv.Def())
   {
      ds.format = static_cast<WGPUTextureFormat>(Enum(ctx, dsv, "format", kTextureFormat, WGPUTextureFormat_Undefined));
      Prop dwe(ctx, dsv, "depthWriteEnabled");
      ds.depthWriteEnabled = dwe.Def() ? (JS_ToBool(ctx, dwe.v) > 0 ? WGPUOptionalBool_True : WGPUOptionalBool_False) : WGPUOptionalBool_Undefined;
      ds.depthCompare = static_cast<WGPUCompareFunction>(Enum(ctx, dsv, "depthCompare", kCompareFunction, WGPUCompareFunction_Undefined));
      ds.stencilFront = StencilFace(ctx, Prop(ctx, dsv, "stencilFront"));
      ds.stencilBack = StencilFace(ctx, Prop(ctx, dsv, "stencilBack"));
      ds.stencilReadMask = static_cast<uint32_t>(Num(ctx, dsv, "stencilReadMask", 0xFFFFFFFF));
      ds.stencilWriteMask = static_cast<uint32_t>(Num(ctx, dsv, "stencilWriteMask", 0xFFFFFFFF));
      ds.depthBias = static_cast<int32_t>(Num(ctx, dsv, "depthBias", 0));
      ds.depthBiasSlopeScale = static_cast<float>(Num(ctx, dsv, "depthBiasSlopeScale", 0));
      ds.depthBiasClamp = static_cast<float>(Num(ctx, dsv, "depthBiasClamp", 0));
      d.depthStencil = &ds;
   }

   Prop ms(ctx, desc, "multisample");
   d.multisample.count = static_cast<uint32_t>(Num(ctx, ms, "count", 1));
   d.multisample.mask = static_cast<uint32_t>(Num(ctx, ms, "mask", 0xFFFFFFFF));
   d.multisample.alphaToCoverageEnabled = Bool(ctx, ms, "alphaToCoverageEnabled", false);

   WGPUFragmentState fs = WGPU_FRAGMENT_STATE_INIT;
   std::vector<WGPUColorTargetState> targets;
   std::deque<WGPUBlendState> blends;
   Prop frag(ctx, desc, "fragment");
   if (frag.Def())
   {
      fs.module = H<WGPUShaderModule>(Prop(ctx, frag, "module"), kShaderModule);
      fs.entryPoint = arena.OptStr(ctx, frag, "entryPoint");
      ReadConstants(ctx, frag, arena, fs.constantCount, fs.constants);
      Prop t(ctx, frag, "targets");
      for (int64_t i = 0; i < Length(ctx, t); i++)
      {
         Prop target(ctx, t, static_cast<uint32_t>(i));
         WGPUColorTargetState cts = WGPU_COLOR_TARGET_STATE_INIT;
         if (target.Def())
         {
            cts.format = static_cast<WGPUTextureFormat>(Enum(ctx, target, "format", kTextureFormat, WGPUTextureFormat_Undefined));
            cts.writeMask = static_cast<WGPUColorWriteMask>(Num(ctx, target, "writeMask", 0xF));
            Prop blend(ctx, target, "blend");
            if (blend.Def())
            {
               WGPUBlendState bs = WGPU_BLEND_STATE_INIT;
               bs.color = BlendComponent(ctx, Prop(ctx, blend, "color"));
               bs.alpha = BlendComponent(ctx, Prop(ctx, blend, "alpha"));
               blends.push_back(bs);
               cts.blend = &blends.back();
            }
         }
         else
         {
            cts.format = WGPUTextureFormat_Undefined;
            cts.writeMask = WGPUColorWriteMask_None;
         }
         targets.push_back(cts);
      }
      fs.targetCount = targets.size();
      fs.targets = targets.data();
      d.fragment = &fs;
   }
   return wgpuDeviceCreateRenderPipeline(device, &d);
}

WGPUComputePipeline CreateComputePipeline(JSContext* ctx, WGPUDevice device, JSValueConst desc)
{
   Arena arena;
   WGPUComputePipelineDescriptor d = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, desc, "label");
   d.layout = H<WGPUPipelineLayout>(Prop(ctx, desc, "layout"), kPipelineLayout);
   Prop compute(ctx, desc, "compute");
   d.compute.module = H<WGPUShaderModule>(Prop(ctx, compute, "module"), kShaderModule);
   d.compute.entryPoint = arena.OptStr(ctx, compute, "entryPoint");
   ReadConstants(ctx, compute, arena, d.compute.constantCount, d.compute.constants);
   return wgpuDeviceCreateComputePipeline(device, &d);
}

METHOD(Device_CreateRenderPipeline)
{
   return Wrap(ctx, kRenderPipeline, CreateRenderPipeline(ctx, DeviceOf(self), ARG(0)));
}

METHOD(Device_CreateRenderPipelineAsync)
{
   WGPURenderPipeline p = CreateRenderPipeline(ctx, DeviceOf(self), ARG(0));
   return p ? Resolved(ctx, Wrap(ctx, kRenderPipeline, p)) : Rejected(ctx, "createRenderPipelineAsync failed");
}

METHOD(Device_CreateComputePipeline)
{
   return Wrap(ctx, kComputePipeline, CreateComputePipeline(ctx, DeviceOf(self), ARG(0)));
}

METHOD(Device_CreateComputePipelineAsync)
{
   WGPUComputePipeline p = CreateComputePipeline(ctx, DeviceOf(self), ARG(0));
   return p ? Resolved(ctx, Wrap(ctx, kComputePipeline, p)) : Rejected(ctx, "createComputePipelineAsync failed");
}

METHOD(Device_CreateCommandEncoder)
{
   Arena arena;
   WGPUCommandEncoderDescriptor d = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   return Wrap(ctx, kCommandEncoder, wgpuDeviceCreateCommandEncoder(DeviceOf(self), &d));
}

METHOD(Device_CreateQuerySet)
{
   WGPUQuerySetDescriptor d = WGPU_QUERY_SET_DESCRIPTOR_INIT;
   d.type = static_cast<WGPUQueryType>(Enum(ctx, ARG(0), "type", kQueryType, WGPUQueryType_Occlusion));
   d.count = static_cast<uint32_t>(Num(ctx, ARG(0), "count", 1));
   return Wrap(ctx, kQuerySet, wgpuDeviceCreateQuerySet(DeviceOf(self), &d));
}

METHOD(Device_Destroy)
{
   if (WGPUDevice d = DeviceOf(self))
   {
      auto& list = GetGpu(ctx).devices;
      if (std::find(list.begin(), list.end(), d) != list.end())
      {
         list.erase(std::remove(list.begin(), list.end(), d), list.end());
         wgpuDeviceRelease(d);
      }
      wgpuDeviceDestroy(d);
   }
   return JS_UNDEFINED;
}

METHOD(Device_PushErrorScope)
{
   wgpuDevicePushErrorScope(DeviceOf(self), static_cast<WGPUErrorFilter>(ParseEnum(kErrorFilter, ToStdString(ctx, ARG(0)), WGPUErrorFilter_Validation)));
   return JS_UNDEFINED;
}

METHOD(Device_PopErrorScope)
{
   JSValue promise;
   Pending* p = NewPending(ctx, promise);
   WGPUPopErrorScopeCallbackInfo cb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
   cb.mode = WGPUCallbackMode_AllowProcessEvents;
   cb.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView message, void* u1, void*) {
      auto* pend = static_cast<Pending*>(u1);
      if (pend->cancelled)
         return;
      if (status != WGPUPopErrorScopeStatus_Success || type == WGPUErrorType_NoError)
         Settle(pend, true, JS_NULL);
      else
         Settle(pend, true, NewError(pend->ctx, SV(message)));
   };
   cb.userdata1 = p;
   wgpuDevicePopErrorScope(DeviceOf(self), cb);
   return promise;
}

METHOD(Buffer_MapAsync)
{
   Obj* o = Get(self, kBuffer);
   if (!o || !o->handle)
      return Rejected(ctx, "Invalid buffer");
   const uint64_t offset = static_cast<uint64_t>(ToNumber(ctx, ARG(1), 0));
   const uint64_t size = Defined(ARG(2)) ? static_cast<uint64_t>(ToNumber(ctx, ARG(2))) : o->size - offset;
   JSValue promise;
   Pending* p = NewPending(ctx, promise);
   p->keep = JS_DupValue(ctx, self);
   o->mapState = 1;
   WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
   cb.mode = WGPUCallbackMode_AllowProcessEvents;
   cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView message, void* u1, void* u2) {
      auto* pend = static_cast<Pending*>(u1);
      if (pend->cancelled)
         return;
      auto* obj = static_cast<Obj*>(u2);
      if (status == WGPUMapAsyncStatus_Success)
      {
         obj->mapState = 2;
         Settle(pend, true, JS_UNDEFINED);
      }
      else
      {
         obj->mapState = 0;
         Settle(pend, false, NewError(pend->ctx, "mapAsync failed: " + SV(message)));
      }
   };
   cb.userdata1 = p;
   cb.userdata2 = o;
   wgpuBufferMapAsync(static_cast<WGPUBuffer>(o->handle), static_cast<WGPUMapMode>(ToNumber(ctx, ARG(0), 1)), static_cast<size_t>(offset), static_cast<size_t>(size), cb);
   return promise;
}

METHOD(Buffer_GetMappedRange)
{
   Obj* o = Get(self, kBuffer);
   if (!o || !o->handle)
      return JS_ThrowTypeError(ctx, "Invalid buffer");
   const size_t offset = static_cast<size_t>(ToNumber(ctx, ARG(0), 0));
   const size_t size = Defined(ARG(1)) ? static_cast<size_t>(ToNumber(ctx, ARG(1))) : static_cast<size_t>(o->size - offset);
   WGPUBuffer b = static_cast<WGPUBuffer>(o->handle);
   void* ptr = wgpuBufferGetMappedRange(b, offset, size);
   if (!ptr)
      ptr = const_cast<void*>(wgpuBufferGetConstMappedRange(b, offset, size));
   if (!ptr)
      return JS_ThrowRangeError(ctx, "getMappedRange failed");
   wgpuBufferAddRef(static_cast<WGPUBuffer>(o->handle));
   JSValue ab = JS_NewArrayBuffer(
      ctx, static_cast<uint8_t*>(ptr), size, 0,
      [](JSRuntime*, void* buffer, void*, size_t newSize) -> void* {
         if (newSize == 0)
            wgpuBufferRelease(static_cast<WGPUBuffer>(buffer));
         return nullptr;
      },
      o->handle, false);
   o->mapped.push_back(JS_DupValue(ctx, ab));
   return ab;
}

void DetachMapped(JSContext* ctx, Obj* o)
{
   for (JSValue ab : o->mapped)
   {
      JS_DetachArrayBuffer(ctx, ab);
      JS_FreeValue(ctx, ab);
   }
   o->mapped.clear();
}

METHOD(Buffer_Unmap)
{
   Obj* o = Get(self, kBuffer);
   if (!o || !o->handle)
      return JS_UNDEFINED;
   DetachMapped(ctx, o);
   wgpuBufferUnmap(static_cast<WGPUBuffer>(o->handle));
   o->mapState = 0;
   return JS_UNDEFINED;
}

METHOD(Buffer_Destroy)
{
   Obj* o = Get(self, kBuffer);
   if (o && o->handle)
   {
      DetachMapped(ctx, o);
      wgpuBufferDestroy(static_cast<WGPUBuffer>(o->handle));
   }
   return JS_UNDEFINED;
}

JSValue Buffer_Size(JSContext* ctx, JSValueConst self)
{
   Obj* o = Get(self, kBuffer);
   return JS_NewFloat64(ctx, o ? static_cast<double>(o->size) : 0);
}

JSValue Buffer_Usage(JSContext* ctx, JSValueConst self)
{
   Obj* o = Get(self, kBuffer);
   return JS_NewInt64(ctx, o ? o->usage : 0);
}

JSValue Buffer_MapState(JSContext* ctx, JSValueConst self)
{
   Obj* o = Get(self, kBuffer);
   static const char* const names[] = { "unmapped", "pending", "mapped" };
   return JS_NewString(ctx, names[o ? o->mapState : 0]);
}

METHOD(Texture_CreateView)
{
   Obj* o = Get(self, kTexture);
   if (!o || !o->handle)
      return JS_NULL;
   JSValueConst desc = ARG(0);
   WGPUTextureViewDescriptor d = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
   Arena arena;
   if (JS_IsObject(desc))
   {
      d.label = arena.OptStr(ctx, desc, "label");
      d.format = static_cast<WGPUTextureFormat>(Enum(ctx, desc, "format", kTextureFormat, WGPUTextureFormat_Undefined));
      d.dimension = static_cast<WGPUTextureViewDimension>(Enum(ctx, desc, "dimension", kTextureViewDimension, WGPUTextureViewDimension_Undefined));
      d.baseMipLevel = static_cast<uint32_t>(Num(ctx, desc, "baseMipLevel", 0));
      d.mipLevelCount = static_cast<uint32_t>(Num(ctx, desc, "mipLevelCount", WGPU_MIP_LEVEL_COUNT_UNDEFINED));
      d.baseArrayLayer = static_cast<uint32_t>(Num(ctx, desc, "baseArrayLayer", 0));
      d.arrayLayerCount = static_cast<uint32_t>(Num(ctx, desc, "arrayLayerCount", WGPU_ARRAY_LAYER_COUNT_UNDEFINED));
      d.aspect = static_cast<WGPUTextureAspect>(Enum(ctx, desc, "aspect", kTextureAspect, WGPUTextureAspect_All));
      d.usage = static_cast<WGPUTextureUsage>(Num(ctx, desc, "usage", 0));
   }
   return Wrap(ctx, kTextureView, wgpuTextureCreateView(static_cast<WGPUTexture>(o->handle), JS_IsObject(desc) ? &d : nullptr));
}

METHOD(Texture_Destroy)
{
   Obj* o = Get(self, kTexture);
   if (o && o->handle)
      wgpuTextureDestroy(static_cast<WGPUTexture>(o->handle));
   return JS_UNDEFINED;
}

template <int Field>
JSValue Texture_Get(JSContext* ctx, JSValueConst self)
{
   Obj* o = Get(self, kTexture);
   if (!o)
      return JS_UNDEFINED;
   switch (Field)
   {
   case 0: return JS_NewInt64(ctx, o->width);
   case 1: return JS_NewInt64(ctx, o->height);
   case 2: return JS_NewInt64(ctx, o->depth);
   case 3: return JS_NewInt64(ctx, o->mips);
   case 4: return JS_NewInt64(ctx, o->samples);
   case 5: return JS_NewString(ctx, EnumName(kTextureDimension, o->dimension));
   case 6: return JS_NewString(ctx, EnumName(kTextureFormat, o->format));
   default: return JS_NewInt64(ctx, o->usage);
   }
}

METHOD(ShaderModule_GetCompilationInfo)
{
   JSValue info = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, info, "messages", JS_NewArray(ctx));
   return Resolved(ctx, info);
}

METHOD(RenderPipeline_GetBindGroupLayout)
{
   return Wrap(ctx, kBindGroupLayout, wgpuRenderPipelineGetBindGroupLayout(H<WGPURenderPipeline>(self, kRenderPipeline), static_cast<uint32_t>(ToNumber(ctx, ARG(0)))));
}

METHOD(ComputePipeline_GetBindGroupLayout)
{
   return Wrap(ctx, kBindGroupLayout, wgpuComputePipelineGetBindGroupLayout(H<WGPUComputePipeline>(self, kComputePipeline), static_cast<uint32_t>(ToNumber(ctx, ARG(0)))));
}

WGPUCommandEncoder EncoderOf(JSValueConst self)
{
   return H<WGPUCommandEncoder>(self, kCommandEncoder);
}

METHOD(Encoder_BeginRenderPass)
{
   Arena arena;
   JSValueConst desc = ARG(0);
   std::vector<WGPURenderPassColorAttachment> colors;
   Prop ca(ctx, desc, "colorAttachments");
   for (int64_t i = 0; i < Length(ctx, ca); i++)
   {
      Prop a(ctx, ca, static_cast<uint32_t>(i));
      WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
      if (a.Def())
      {
         c.view = ViewOf(Prop(ctx, a, "view"), arena);
         Prop rt(ctx, a, "resolveTarget");
         if (rt.Def())
            c.resolveTarget = ViewOf(rt, arena);
         Prop slice(ctx, a, "depthSlice");
         if (slice.Def())
            c.depthSlice = static_cast<uint32_t>(ToNumber(ctx, slice.v));
         c.loadOp = static_cast<WGPULoadOp>(Enum(ctx, a, "loadOp", kLoadOp, WGPULoadOp_Load));
         c.storeOp = static_cast<WGPUStoreOp>(Enum(ctx, a, "storeOp", kStoreOp, WGPUStoreOp_Store));
         c.clearValue = Color(ctx, Prop(ctx, a, "clearValue"));
      }
      colors.push_back(c);
   }
   WGPURenderPassDepthStencilAttachment ds = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
   WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, desc, "label");
   d.colorAttachmentCount = colors.size();
   d.colorAttachments = colors.data();
   Prop dsa(ctx, desc, "depthStencilAttachment");
   if (dsa.Def())
   {
      ds.view = ViewOf(Prop(ctx, dsa, "view"), arena);
      ds.depthLoadOp = static_cast<WGPULoadOp>(Enum(ctx, dsa, "depthLoadOp", kLoadOp, WGPULoadOp_Undefined));
      ds.depthStoreOp = static_cast<WGPUStoreOp>(Enum(ctx, dsa, "depthStoreOp", kStoreOp, WGPUStoreOp_Undefined));
      ds.depthClearValue = static_cast<float>(Num(ctx, dsa, "depthClearValue", 0));
      ds.depthReadOnly = Bool(ctx, dsa, "depthReadOnly", false);
      ds.stencilLoadOp = static_cast<WGPULoadOp>(Enum(ctx, dsa, "stencilLoadOp", kLoadOp, WGPULoadOp_Undefined));
      ds.stencilStoreOp = static_cast<WGPUStoreOp>(Enum(ctx, dsa, "stencilStoreOp", kStoreOp, WGPUStoreOp_Undefined));
      ds.stencilClearValue = static_cast<uint32_t>(Num(ctx, dsa, "stencilClearValue", 0));
      ds.stencilReadOnly = Bool(ctx, dsa, "stencilReadOnly", false);
      d.depthStencilAttachment = &ds;
   }
   d.occlusionQuerySet = H<WGPUQuerySet>(Prop(ctx, desc, "occlusionQuerySet"), kQuerySet);
   return Wrap(ctx, kRenderPass, wgpuCommandEncoderBeginRenderPass(EncoderOf(self), &d));
}

METHOD(Encoder_BeginComputePass)
{
   Arena arena;
   WGPUComputePassDescriptor d = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   return Wrap(ctx, kComputePass, wgpuCommandEncoderBeginComputePass(EncoderOf(self), &d));
}

WGPUTexelCopyTextureInfo TexelTexture(JSContext* ctx, JSValueConst v)
{
   WGPUTexelCopyTextureInfo t = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
   t.texture = H<WGPUTexture>(Prop(ctx, v, "texture"), kTexture);
   t.mipLevel = static_cast<uint32_t>(Num(ctx, v, "mipLevel", 0));
   t.origin = Origin(ctx, Prop(ctx, v, "origin"));
   t.aspect = static_cast<WGPUTextureAspect>(Enum(ctx, v, "aspect", kTextureAspect, WGPUTextureAspect_All));
   return t;
}

WGPUTexelCopyBufferLayout TexelLayout(JSContext* ctx, JSValueConst v)
{
   WGPUTexelCopyBufferLayout l = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
   l.offset = static_cast<uint64_t>(Num(ctx, v, "offset", 0));
   l.bytesPerRow = static_cast<uint32_t>(Num(ctx, v, "bytesPerRow", WGPU_COPY_STRIDE_UNDEFINED));
   l.rowsPerImage = static_cast<uint32_t>(Num(ctx, v, "rowsPerImage", WGPU_COPY_STRIDE_UNDEFINED));
   return l;
}

WGPUTexelCopyBufferInfo TexelBuffer(JSContext* ctx, JSValueConst v)
{
   WGPUTexelCopyBufferInfo b = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
   b.layout = TexelLayout(ctx, v);
   b.buffer = H<WGPUBuffer>(Prop(ctx, v, "buffer"), kBuffer);
   return b;
}

METHOD(Encoder_CopyBufferToBuffer)
{
   if (argc <= 3)
   {
      Obj* src = Get(ARG(0), kBuffer);
      Obj* dst = Get(ARG(1), kBuffer);
      if (src && dst)
      {
         const uint64_t size = Defined(ARG(2)) ? static_cast<uint64_t>(ToNumber(ctx, ARG(2))) : src->size;
         wgpuCommandEncoderCopyBufferToBuffer(EncoderOf(self), static_cast<WGPUBuffer>(src->handle), 0, static_cast<WGPUBuffer>(dst->handle), 0, size);
      }
      return JS_UNDEFINED;
   }
   Obj* src = Get(ARG(0), kBuffer);
   const uint64_t srcOffset = static_cast<uint64_t>(ToNumber(ctx, ARG(1)));
   const uint64_t size = Defined(ARG(4)) ? static_cast<uint64_t>(ToNumber(ctx, ARG(4))) : (src ? src->size - srcOffset : 0);
   wgpuCommandEncoderCopyBufferToBuffer(EncoderOf(self), H<WGPUBuffer>(ARG(0), kBuffer), srcOffset, H<WGPUBuffer>(ARG(2), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(3))), size);
   return JS_UNDEFINED;
}

METHOD(Encoder_CopyBufferToTexture)
{
   const WGPUTexelCopyBufferInfo src = TexelBuffer(ctx, ARG(0));
   const WGPUTexelCopyTextureInfo dst = TexelTexture(ctx, ARG(1));
   const WGPUExtent3D size = Extent(ctx, ARG(2));
   wgpuCommandEncoderCopyBufferToTexture(EncoderOf(self), &src, &dst, &size);
   return JS_UNDEFINED;
}

METHOD(Encoder_CopyTextureToBuffer)
{
   const WGPUTexelCopyTextureInfo src = TexelTexture(ctx, ARG(0));
   const WGPUTexelCopyBufferInfo dst = TexelBuffer(ctx, ARG(1));
   const WGPUExtent3D size = Extent(ctx, ARG(2));
   wgpuCommandEncoderCopyTextureToBuffer(EncoderOf(self), &src, &dst, &size);
   return JS_UNDEFINED;
}

METHOD(Encoder_CopyTextureToTexture)
{
   const WGPUTexelCopyTextureInfo src = TexelTexture(ctx, ARG(0));
   const WGPUTexelCopyTextureInfo dst = TexelTexture(ctx, ARG(1));
   const WGPUExtent3D size = Extent(ctx, ARG(2));
   wgpuCommandEncoderCopyTextureToTexture(EncoderOf(self), &src, &dst, &size);
   return JS_UNDEFINED;
}

METHOD(Encoder_ClearBuffer)
{
   Obj* b = Get(ARG(0), kBuffer);
   if (!b)
      return JS_UNDEFINED;
   const uint64_t offset = static_cast<uint64_t>(ToNumber(ctx, ARG(1), 0));
   const uint64_t size = Defined(ARG(2)) ? static_cast<uint64_t>(ToNumber(ctx, ARG(2))) : b->size - offset;
   wgpuCommandEncoderClearBuffer(EncoderOf(self), static_cast<WGPUBuffer>(b->handle), offset, size);
   return JS_UNDEFINED;
}

METHOD(Encoder_ResolveQuerySet)
{
   wgpuCommandEncoderResolveQuerySet(EncoderOf(self), H<WGPUQuerySet>(ARG(0), kQuerySet), static_cast<uint32_t>(ToNumber(ctx, ARG(1))), static_cast<uint32_t>(ToNumber(ctx, ARG(2))),
      H<WGPUBuffer>(ARG(3), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(4))));
   return JS_UNDEFINED;
}

METHOD(Encoder_Finish)
{
   Arena arena;
   WGPUCommandBufferDescriptor d = WGPU_COMMAND_BUFFER_DESCRIPTOR_INIT;
   d.label = arena.OptStr(ctx, ARG(0), "label");
   return Wrap(ctx, kCommandBuffer, wgpuCommandEncoderFinish(EncoderOf(self), &d));
}

METHOD(Noop)
{
   return JS_UNDEFINED;
}

std::vector<uint32_t> DynamicOffsets(JSContext* ctx, int argc, JSValueConst* argv)
{
   std::vector<uint32_t> out;
   JSValueConst v = ARG(2);
   if (!Defined(v))
      return out;
   if (JS_IsArray(v))
   {
      for (int64_t i = 0; i < Length(ctx, v); i++)
         out.push_back(static_cast<uint32_t>(ToNumber(ctx, Prop(ctx, v, static_cast<uint32_t>(i)))));
      return out;
   }
   uint8_t* data;
   size_t size;
   if (!GetBytes(ctx, v, data, size))
      return out;
   const uint32_t* u = reinterpret_cast<const uint32_t*>(data);
   size_t start = Defined(ARG(3)) ? static_cast<size_t>(ToNumber(ctx, ARG(3))) : 0;
   size_t count = Defined(ARG(4)) ? static_cast<size_t>(ToNumber(ctx, ARG(4))) : size / 4 - start;
   for (size_t i = 0; i < count && start + i < size / 4; i++)
      out.push_back(u[start + i]);
   return out;
}

WGPURenderPassEncoder PassOf(JSValueConst self)
{
   return H<WGPURenderPassEncoder>(self, kRenderPass);
}

METHOD(Pass_SetPipeline)
{
   wgpuRenderPassEncoderSetPipeline(PassOf(self), H<WGPURenderPipeline>(ARG(0), kRenderPipeline));
   return JS_UNDEFINED;
}

METHOD(Pass_SetBindGroup)
{
   const std::vector<uint32_t> offsets = DynamicOffsets(ctx, argc, argv);
   wgpuRenderPassEncoderSetBindGroup(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), H<WGPUBindGroup>(ARG(1), kBindGroup), offsets.size(), offsets.data());
   return JS_UNDEFINED;
}

METHOD(Pass_SetVertexBuffer)
{
   const uint64_t size = Defined(ARG(3)) ? static_cast<uint64_t>(ToNumber(ctx, ARG(3))) : WGPU_WHOLE_SIZE;
   wgpuRenderPassEncoderSetVertexBuffer(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), H<WGPUBuffer>(ARG(1), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(2), 0)), size);
   return JS_UNDEFINED;
}

METHOD(Pass_SetIndexBuffer)
{
   const uint64_t size = Defined(ARG(3)) ? static_cast<uint64_t>(ToNumber(ctx, ARG(3))) : WGPU_WHOLE_SIZE;
   wgpuRenderPassEncoderSetIndexBuffer(PassOf(self), H<WGPUBuffer>(ARG(0), kBuffer), static_cast<WGPUIndexFormat>(ParseEnum(kIndexFormat, ToStdString(ctx, ARG(1)), WGPUIndexFormat_Uint16)),
      static_cast<uint64_t>(ToNumber(ctx, ARG(2), 0)), size);
   return JS_UNDEFINED;
}

METHOD(Pass_Draw)
{
   wgpuRenderPassEncoderDraw(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), static_cast<uint32_t>(ToNumber(ctx, ARG(1), 1)), static_cast<uint32_t>(ToNumber(ctx, ARG(2), 0)),
      static_cast<uint32_t>(ToNumber(ctx, ARG(3), 0)));
   return JS_UNDEFINED;
}

METHOD(Pass_DrawIndexed)
{
   wgpuRenderPassEncoderDrawIndexed(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), static_cast<uint32_t>(ToNumber(ctx, ARG(1), 1)), static_cast<uint32_t>(ToNumber(ctx, ARG(2), 0)),
      static_cast<int32_t>(ToNumber(ctx, ARG(3), 0)), static_cast<uint32_t>(ToNumber(ctx, ARG(4), 0)));
   return JS_UNDEFINED;
}

METHOD(Pass_DrawIndirect)
{
   wgpuRenderPassEncoderDrawIndirect(PassOf(self), H<WGPUBuffer>(ARG(0), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(1))));
   return JS_UNDEFINED;
}

METHOD(Pass_DrawIndexedIndirect)
{
   wgpuRenderPassEncoderDrawIndexedIndirect(PassOf(self), H<WGPUBuffer>(ARG(0), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(1))));
   return JS_UNDEFINED;
}

METHOD(Pass_SetViewport)
{
   wgpuRenderPassEncoderSetViewport(PassOf(self), static_cast<float>(ToNumber(ctx, ARG(0))), static_cast<float>(ToNumber(ctx, ARG(1))), static_cast<float>(ToNumber(ctx, ARG(2))),
      static_cast<float>(ToNumber(ctx, ARG(3))), static_cast<float>(ToNumber(ctx, ARG(4), 0)), static_cast<float>(ToNumber(ctx, ARG(5), 1)));
   return JS_UNDEFINED;
}

METHOD(Pass_SetScissorRect)
{
   wgpuRenderPassEncoderSetScissorRect(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), static_cast<uint32_t>(ToNumber(ctx, ARG(1))), static_cast<uint32_t>(ToNumber(ctx, ARG(2))),
      static_cast<uint32_t>(ToNumber(ctx, ARG(3))));
   return JS_UNDEFINED;
}

METHOD(Pass_SetBlendConstant)
{
   const WGPUColor c = Color(ctx, ARG(0));
   wgpuRenderPassEncoderSetBlendConstant(PassOf(self), &c);
   return JS_UNDEFINED;
}

METHOD(Pass_SetStencilReference)
{
   wgpuRenderPassEncoderSetStencilReference(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))));
   return JS_UNDEFINED;
}

METHOD(Pass_BeginOcclusionQuery)
{
   wgpuRenderPassEncoderBeginOcclusionQuery(PassOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))));
   return JS_UNDEFINED;
}

METHOD(Pass_EndOcclusionQuery)
{
   wgpuRenderPassEncoderEndOcclusionQuery(PassOf(self));
   return JS_UNDEFINED;
}

METHOD(Pass_End)
{
   wgpuRenderPassEncoderEnd(PassOf(self));
   return JS_UNDEFINED;
}

WGPUComputePassEncoder ComputeOf(JSValueConst self)
{
   return H<WGPUComputePassEncoder>(self, kComputePass);
}

METHOD(Compute_SetPipeline)
{
   wgpuComputePassEncoderSetPipeline(ComputeOf(self), H<WGPUComputePipeline>(ARG(0), kComputePipeline));
   return JS_UNDEFINED;
}

METHOD(Compute_SetBindGroup)
{
   const std::vector<uint32_t> offsets = DynamicOffsets(ctx, argc, argv);
   wgpuComputePassEncoderSetBindGroup(ComputeOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), H<WGPUBindGroup>(ARG(1), kBindGroup), offsets.size(), offsets.data());
   return JS_UNDEFINED;
}

METHOD(Compute_Dispatch)
{
   wgpuComputePassEncoderDispatchWorkgroups(ComputeOf(self), static_cast<uint32_t>(ToNumber(ctx, ARG(0))), static_cast<uint32_t>(ToNumber(ctx, ARG(1), 1)), static_cast<uint32_t>(ToNumber(ctx, ARG(2), 1)));
   return JS_UNDEFINED;
}

METHOD(Compute_DispatchIndirect)
{
   wgpuComputePassEncoderDispatchWorkgroupsIndirect(ComputeOf(self), H<WGPUBuffer>(ARG(0), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(1))));
   return JS_UNDEFINED;
}

METHOD(Compute_End)
{
   wgpuComputePassEncoderEnd(ComputeOf(self));
   return JS_UNDEFINED;
}

WGPUQueue QueueOf(JSValueConst self)
{
   return H<WGPUQueue>(self, kQueue);
}

METHOD(Queue_Submit)
{
   std::vector<WGPUCommandBuffer> list;
   for (int64_t i = 0; i < Length(ctx, ARG(0)); i++)
      if (WGPUCommandBuffer cb = H<WGPUCommandBuffer>(Prop(ctx, ARG(0), static_cast<uint32_t>(i)), kCommandBuffer))
         list.push_back(cb);
   wgpuQueueSubmit(QueueOf(self), list.size(), list.data());
   return JS_UNDEFINED;
}

bool DataRange(JSContext* ctx, JSValueConst data, JSValueConst offsetArg, JSValueConst sizeArg, const uint8_t*& ptr, size_t& size)
{
   uint8_t* bytes;
   size_t total;
   if (!GetBytes(ctx, data, bytes, total))
      return false;
   size_t bpe = 1;
   size_t off, len, b;
   JSValue buf = JS_GetTypedArrayBuffer(ctx, data, &off, &len, &b);
   if (JS_IsException(buf))
      JS_FreeValue(ctx, JS_GetException(ctx));
   else
   {
      bpe = b;
      JS_FreeValue(ctx, buf);
   }
   const size_t offset = static_cast<size_t>(ToNumber(ctx, offsetArg, 0)) * bpe;
   if (offset > total)
      return false;
   size = Defined(sizeArg) ? static_cast<size_t>(ToNumber(ctx, sizeArg)) * bpe : total - offset;
   if (offset + size > total)
      return false;
   ptr = bytes + offset;
   return true;
}

METHOD(Queue_WriteBuffer)
{
   const uint8_t* ptr;
   size_t size;
   if (!DataRange(ctx, ARG(2), ARG(3), ARG(4), ptr, size))
      return JS_ThrowRangeError(ctx, "writeBuffer: invalid data range");
   wgpuQueueWriteBuffer(QueueOf(self), H<WGPUBuffer>(ARG(0), kBuffer), static_cast<uint64_t>(ToNumber(ctx, ARG(1), 0)), ptr, size);
   return JS_UNDEFINED;
}

METHOD(Queue_WriteTexture)
{
   uint8_t* bytes;
   size_t total;
   if (!GetBytes(ctx, ARG(1), bytes, total))
      return JS_ThrowTypeError(ctx, "writeTexture: invalid data");
   const WGPUTexelCopyTextureInfo dst = TexelTexture(ctx, ARG(0));
   const WGPUTexelCopyBufferLayout layout = TexelLayout(ctx, ARG(2));
   const WGPUExtent3D size = Extent(ctx, ARG(3));
   wgpuQueueWriteTexture(QueueOf(self), &dst, bytes, total, &layout, &size);
   return JS_UNDEFINED;
}

METHOD(Queue_CopyExternalImageToTexture)
{
   JSValueConst srcDesc = ARG(0);
   Prop source(ctx, srcDesc, "source");
   const bool flipY = Bool(ctx, srcDesc, "flipY", false);
   Prop dstTexture(ctx, ARG(1), "texture");
   Obj* tex = Get(dstTexture, kTexture);
   if (!tex || !tex->handle)
      return JS_UNDEFINED;
   const bool premultiply = Bool(ctx, ARG(1), "premultipliedAlpha", false);
   const WGPUExtent3D size = Extent(ctx, ARG(2));
   const uint8_t* src = nullptr;
   bool srcPremultiplied = false;
   int sw = 0, sh = 0;
   std::vector<uint8_t> holder;
   Prop kind(ctx, source, "_kind");
   Prop mediaHandle(ctx, source, "_h");
   std::shared_ptr<MediaPlayer> player = GetMediaPlayer(mediaHandle);
   if (player && !player->Frame().rgba.empty())
   {
      src = player->Frame().rgba.data();
      sw = static_cast<int>(player->Frame().width);
      sh = static_cast<int>(player->Frame().height);
   }
   else if (kind.Def() && ToStdString(ctx, kind.v) == "2d")
   {
      Prop c2d(ctx, source, "_ctx");
      Prop surf(ctx, c2d, "_s");
      const Surface* s = GetSurface(surf);
      if (s)
      {
         src = s->pixels.data();
         sw = s->width;
         sh = s->height;
         srcPremultiplied = true;
      }
   }
   else
   {
      Prop pixels(ctx, source, "__pixels");
      Prop data(ctx, source, "data");
      uint8_t* bytes;
      size_t total;
      if ((pixels.Def() && GetBytes(ctx, pixels, bytes, total)) || (!pixels.Def() && data.Def() && GetBytes(ctx, data, bytes, total)))
      {
         Prop nw(ctx, source, "naturalWidth");
         Prop nh(ctx, source, "naturalHeight");
         Prop vw(ctx, source, "videoWidth");
         Prop vh(ctx, source, "videoHeight");
         sw = static_cast<int>(ToNumber(ctx, nw.v, 0));
         sh = static_cast<int>(ToNumber(ctx, nh.v, 0));
         if (!sw || !sh)
         {
            sw = static_cast<int>(ToNumber(ctx, vw.v, 0));
            sh = static_cast<int>(ToNumber(ctx, vh.v, 0));
         }
         if (!sw || !sh)
         {
            sw = static_cast<int>(Num(ctx, source, "width", 0));
            sh = static_cast<int>(Num(ctx, source, "height", 0));
         }
         if (total >= static_cast<size_t>(sw) * sh * 4)
            src = bytes;
      }
   }
   if (!src || sw <= 0 || sh <= 0)
      return JS_UNDEFINED;
   const uint32_t w = std::min<uint32_t>(size.width, static_cast<uint32_t>(sw));
   const uint32_t h = std::min<uint32_t>(size.height, static_cast<uint32_t>(sh));
   const bool bgra = tex->format == WGPUTextureFormat_BGRA8Unorm || tex->format == WGPUTextureFormat_BGRA8UnormSrgb;
   const bool rgba = tex->format == WGPUTextureFormat_RGBA8Unorm || tex->format == WGPUTextureFormat_RGBA8UnormSrgb;
   if (!bgra && !rgba)
   {
      GetRuntime(ctx)->Log(JSRT_LOG_WARN, std::string("copyExternalImageToTexture: unsupported format ") + EnumName(kTextureFormat, tex->format));
      return JS_UNDEFINED;
   }
   holder.resize(static_cast<size_t>(w) * h * 4);
   for (uint32_t y = 0; y < h; y++)
   {
      const uint8_t* row = &src[static_cast<size_t>(flipY ? sh - 1 - y : y) * sw * 4];
      uint8_t* out = &holder[static_cast<size_t>(y) * w * 4];
      for (uint32_t x = 0; x < w; x++)
      {
         uint32_t r = row[x * 4], g = row[x * 4 + 1], b = row[x * 4 + 2];
         const uint32_t a = row[x * 4 + 3];
         if (premultiply && !srcPremultiplied)
         {
            r = (r * a + 127) / 255;
            g = (g * a + 127) / 255;
            b = (b * a + 127) / 255;
         }
         else if (!premultiply && srcPremultiplied && a > 0 && a < 255)
         {
            r = std::min(255u, (r * 255 + a / 2) / a);
            g = std::min(255u, (g * 255 + a / 2) / a);
            b = std::min(255u, (b * 255 + a / 2) / a);
         }
         out[x * 4] = static_cast<uint8_t>(bgra ? b : r);
         out[x * 4 + 1] = static_cast<uint8_t>(g);
         out[x * 4 + 2] = static_cast<uint8_t>(bgra ? r : b);
         out[x * 4 + 3] = static_cast<uint8_t>(a);
      }
   }
   WGPUTexelCopyTextureInfo dst = TexelTexture(ctx, ARG(1));
   WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
   layout.bytesPerRow = w * 4;
   layout.rowsPerImage = h;
   const WGPUExtent3D extent { w, h, 1 };
   wgpuQueueWriteTexture(QueueOf(self), &dst, holder.data(), holder.size(), &layout, &extent);
   return JS_UNDEFINED;
}

METHOD(Queue_OnSubmittedWorkDone)
{
   return Resolved(ctx, JS_UNDEFINED);
}

void ReadbackDone(WGPUMapAsyncStatus status, WGPUStringView, void* u1, void*)
{
   auto* rb = static_cast<Readback*>(u1);
   rb->busy = false;
   if (status != WGPUMapAsyncStatus_Success)
      return;
   const auto* src = static_cast<const uint8_t*>(wgpuBufferGetConstMappedRange(rb->buffer, 0, static_cast<size_t>(rb->size)));
   if (src)
   {
      Frame& f = rb->rt->PresentFrame(rb->screen);
      f.width = rb->width;
      f.height = rb->height;
      f.stride = rb->width * 4;
      f.pixels.resize(static_cast<size_t>(f.stride) * f.height);
      for (uint32_t y = 0; y < rb->height; y++)
      {
         const uint8_t* in = src + static_cast<size_t>(y) * rb->stride;
         uint8_t* out = &f.pixels[static_cast<size_t>(y) * f.stride];
         if (!rb->bgra)
         {
            memcpy(out, in, f.stride);
            if (rb->opaque)
            {
               uint32_t* px = reinterpret_cast<uint32_t*>(out);
               for (uint32_t x = 0; x < rb->width; x++)
                  px[x] |= 0xFF000000u;
            }
            continue;
         }
         const uint32_t* inPx = reinterpret_cast<const uint32_t*>(in);
         uint32_t* px = reinterpret_cast<uint32_t*>(out);
         const uint32_t alpha = rb->opaque ? 0xFF000000u : 0u;
         for (uint32_t x = 0; x < rb->width; x++)
         {
            const uint32_t c = inPx[x];
            px[x] = (c & 0xFF00FF00u) | ((c >> 16) & 0xFFu) | ((c & 0xFFu) << 16) | alpha;
         }
      }
   }
   wgpuBufferUnmap(rb->buffer);
}

METHOD(Gpu_Present)
{
   Obj* tex = Get(ARG(0), kTexture);
   if (!tex || !tex->handle || !tex->device)
      return JS_UNDEFINED;
   jsrt* rt = GetRuntime(ctx);
   Gpu& gpu = GetGpu(ctx);
   const bool bgra = tex->format == WGPUTextureFormat_BGRA8Unorm || tex->format == WGPUTextureFormat_BGRA8UnormSrgb;
   if (!bgra && tex->format != WGPUTextureFormat_RGBA8Unorm && tex->format != WGPUTextureFormat_RGBA8UnormSrgb)
   {
      if (!gpu.warnedPresentFormat)
         rt->Log(JSRT_LOG_WARN, "WebGPU: a canvas can only be presented in an 8 bit rgba or bgra format");
      gpu.warnedPresentFormat = true;
      return JS_UNDEFINED;
   }
   const uint32_t stride = (tex->width * 4 + 255) & ~255u;
   const uint64_t size = static_cast<uint64_t>(stride) * tex->height;
   const std::string screen = ToStdString(ctx, ARG(2));
   Readback* slot = nullptr;
   int used = 0;
   for (auto& rb : gpu.readbacks)
   {
      if (rb->screen != screen)
         continue;
      used++;
      if (rb->busy || slot)
         continue;
      if (rb->size != size)
      {
         wgpuBufferRelease(rb->buffer);
         rb->buffer = nullptr;
      }
      slot = rb.get();
   }
   if (!slot)
   {
      if (used >= 3)
         return JS_UNDEFINED;
      gpu.readbacks.push_back(std::make_unique<Readback>());
      slot = gpu.readbacks.back().get();
      slot->screen = screen;
   }
   if (!slot->buffer)
   {
      WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
      bd.size = size;
      bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
      slot->buffer = wgpuDeviceCreateBuffer(tex->device, &bd);
   }
   slot->rt = rt;
   slot->width = tex->width;
   slot->height = tex->height;
   slot->stride = stride;
   slot->size = size;
   slot->bgra = bgra;
   slot->opaque = JS_ToBool(ctx, ARG(1)) > 0;
   WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(tex->device, nullptr);
   WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
   src.texture = static_cast<WGPUTexture>(tex->handle);
   WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
   dst.buffer = slot->buffer;
   dst.layout.bytesPerRow = stride;
   dst.layout.rowsPerImage = tex->height;
   const WGPUExtent3D extent { tex->width, tex->height, 1 };
   wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &extent);
   WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
   WGPUQueue queue = wgpuDeviceGetQueue(tex->device);
   wgpuQueueSubmit(queue, 1, &cmd);
   wgpuQueueRelease(queue);
   wgpuCommandBufferRelease(cmd);
   wgpuCommandEncoderRelease(enc);
   slot->busy = true;
   WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
   cb.mode = WGPUCallbackMode_AllowProcessEvents;
   cb.callback = ReadbackDone;
   cb.userdata1 = slot;
   wgpuBufferMapAsync(slot->buffer, WGPUMapMode_Read, 0, static_cast<size_t>(size), cb);
   return JS_UNDEFINED;
}

void SetupClass(JSContext* ctx, Kind kind, const JSCFunctionListEntry* funcs, size_t count)
{
   EnsureClass(JS_GetRuntime(ctx), gClass[kind], kKindNames[kind], kFinalizers[kind]);
   JSValue proto = JS_NewObject(ctx);
   if (count)
      JS_SetPropertyFunctionList(ctx, proto, funcs, static_cast<int>(count));
   JS_SetClassProto(ctx, gClass[kind], JS_DupValue(ctx, proto));
   JSValue global = JS_GetGlobalObject(ctx);
   JSValue ctor = JS_NewObject(ctx);
   JS_SetPropertyStr(ctx, ctor, "prototype", proto);
   JS_SetPropertyStr(ctx, global, kKindNames[kind], ctor);
   JS_FreeValue(ctx, global);
}

#define FUNCS(name, ...) static const JSCFunctionListEntry name[] = { __VA_ARGS__ }
#define COUNT(a) (sizeof(a) / sizeof(a[0]))

}

void InitGpu(JSContext* ctx, JSValueConst native)
{
   GetRuntime(ctx)->gpu = std::make_unique<Gpu>();

   FUNCS(gpuFuncs, JS_CFUNC_DEF("requestAdapter", 1, Gpu_RequestAdapter), JS_CFUNC_DEF("getPreferredCanvasFormat", 0, Gpu_PreferredFormat), JS_CFUNC_DEF("__present", 3, Gpu_Present));
   FUNCS(adapterFuncs, JS_CFUNC_DEF("requestDevice", 1, Adapter_RequestDevice));
   FUNCS(deviceFuncs, JS_CFUNC_DEF("createBuffer", 1, Device_CreateBuffer), JS_CFUNC_DEF("createTexture", 1, Device_CreateTexture),
      JS_CFUNC_DEF("createSampler", 1, Device_CreateSampler), JS_CFUNC_DEF("createShaderModule", 1, Device_CreateShaderModule),
      JS_CFUNC_DEF("createBindGroupLayout", 1, Device_CreateBindGroupLayout), JS_CFUNC_DEF("createPipelineLayout", 1, Device_CreatePipelineLayout),
      JS_CFUNC_DEF("createBindGroup", 1, Device_CreateBindGroup), JS_CFUNC_DEF("createRenderPipeline", 1, Device_CreateRenderPipeline),
      JS_CFUNC_DEF("createRenderPipelineAsync", 1, Device_CreateRenderPipelineAsync), JS_CFUNC_DEF("createComputePipeline", 1, Device_CreateComputePipeline),
      JS_CFUNC_DEF("createComputePipelineAsync", 1, Device_CreateComputePipelineAsync), JS_CFUNC_DEF("createCommandEncoder", 1, Device_CreateCommandEncoder),
      JS_CFUNC_DEF("createQuerySet", 1, Device_CreateQuerySet), JS_CFUNC_DEF("destroy", 0, Device_Destroy), JS_CFUNC_DEF("pushErrorScope", 1, Device_PushErrorScope),
      JS_CFUNC_DEF("popErrorScope", 0, Device_PopErrorScope), JS_CFUNC_DEF("addEventListener", 2, Noop),
      JS_CFUNC_DEF("removeEventListener", 2, Noop));
   FUNCS(queueFuncs, JS_CFUNC_DEF("submit", 1, Queue_Submit), JS_CFUNC_DEF("writeBuffer", 5, Queue_WriteBuffer), JS_CFUNC_DEF("writeTexture", 4, Queue_WriteTexture),
      JS_CFUNC_DEF("copyExternalImageToTexture", 3, Queue_CopyExternalImageToTexture), JS_CFUNC_DEF("onSubmittedWorkDone", 0, Queue_OnSubmittedWorkDone));
   FUNCS(bufferFuncs, JS_CFUNC_DEF("mapAsync", 3, Buffer_MapAsync), JS_CFUNC_DEF("getMappedRange", 2, Buffer_GetMappedRange), JS_CFUNC_DEF("unmap", 0, Buffer_Unmap),
      JS_CFUNC_DEF("destroy", 0, Buffer_Destroy), JS_CGETSET_DEF("size", Buffer_Size, nullptr), JS_CGETSET_DEF("usage", Buffer_Usage, nullptr),
      JS_CGETSET_DEF("mapState", Buffer_MapState, nullptr));
   FUNCS(textureFuncs, JS_CFUNC_DEF("createView", 1, Texture_CreateView), JS_CFUNC_DEF("destroy", 0, Texture_Destroy), JS_CGETSET_DEF("width", Texture_Get<0>, nullptr),
      JS_CGETSET_DEF("height", Texture_Get<1>, nullptr), JS_CGETSET_DEF("depthOrArrayLayers", Texture_Get<2>, nullptr),
      JS_CGETSET_DEF("mipLevelCount", Texture_Get<3>, nullptr), JS_CGETSET_DEF("sampleCount", Texture_Get<4>, nullptr),
      JS_CGETSET_DEF("dimension", Texture_Get<5>, nullptr), JS_CGETSET_DEF("format", Texture_Get<6>, nullptr), JS_CGETSET_DEF("usage", Texture_Get<7>, nullptr));
   FUNCS(shaderFuncs, JS_CFUNC_DEF("getCompilationInfo", 0, ShaderModule_GetCompilationInfo));
   FUNCS(renderPipelineFuncs, JS_CFUNC_DEF("getBindGroupLayout", 1, RenderPipeline_GetBindGroupLayout));
   FUNCS(computePipelineFuncs, JS_CFUNC_DEF("getBindGroupLayout", 1, ComputePipeline_GetBindGroupLayout));
   FUNCS(encoderFuncs, JS_CFUNC_DEF("beginRenderPass", 1, Encoder_BeginRenderPass), JS_CFUNC_DEF("beginComputePass", 1, Encoder_BeginComputePass),
      JS_CFUNC_DEF("copyBufferToBuffer", 5, Encoder_CopyBufferToBuffer), JS_CFUNC_DEF("copyBufferToTexture", 3, Encoder_CopyBufferToTexture),
      JS_CFUNC_DEF("copyTextureToBuffer", 3, Encoder_CopyTextureToBuffer), JS_CFUNC_DEF("copyTextureToTexture", 3, Encoder_CopyTextureToTexture),
      JS_CFUNC_DEF("clearBuffer", 3, Encoder_ClearBuffer), JS_CFUNC_DEF("resolveQuerySet", 5, Encoder_ResolveQuerySet), JS_CFUNC_DEF("finish", 1, Encoder_Finish),
      JS_CFUNC_DEF("pushDebugGroup", 1, Noop), JS_CFUNC_DEF("popDebugGroup", 0, Noop), JS_CFUNC_DEF("insertDebugMarker", 1, Noop), JS_CFUNC_DEF("writeTimestamp", 2, Noop));
   FUNCS(passFuncs, JS_CFUNC_DEF("setPipeline", 1, Pass_SetPipeline), JS_CFUNC_DEF("setBindGroup", 5, Pass_SetBindGroup),
      JS_CFUNC_DEF("setVertexBuffer", 4, Pass_SetVertexBuffer), JS_CFUNC_DEF("setIndexBuffer", 4, Pass_SetIndexBuffer), JS_CFUNC_DEF("draw", 4, Pass_Draw),
      JS_CFUNC_DEF("drawIndexed", 5, Pass_DrawIndexed), JS_CFUNC_DEF("drawIndirect", 2, Pass_DrawIndirect), JS_CFUNC_DEF("drawIndexedIndirect", 2, Pass_DrawIndexedIndirect),
      JS_CFUNC_DEF("setViewport", 6, Pass_SetViewport), JS_CFUNC_DEF("setScissorRect", 4, Pass_SetScissorRect), JS_CFUNC_DEF("setBlendConstant", 1, Pass_SetBlendConstant),
      JS_CFUNC_DEF("setStencilReference", 1, Pass_SetStencilReference), JS_CFUNC_DEF("beginOcclusionQuery", 1, Pass_BeginOcclusionQuery),
      JS_CFUNC_DEF("endOcclusionQuery", 0, Pass_EndOcclusionQuery), JS_CFUNC_DEF("end", 0, Pass_End), JS_CFUNC_DEF("executeBundles", 1, Noop),
      JS_CFUNC_DEF("pushDebugGroup", 1, Noop), JS_CFUNC_DEF("popDebugGroup", 0, Noop), JS_CFUNC_DEF("insertDebugMarker", 1, Noop));
   FUNCS(computeFuncs, JS_CFUNC_DEF("setPipeline", 1, Compute_SetPipeline), JS_CFUNC_DEF("setBindGroup", 5, Compute_SetBindGroup),
      JS_CFUNC_DEF("dispatchWorkgroups", 3, Compute_Dispatch), JS_CFUNC_DEF("dispatchWorkgroupsIndirect", 2, Compute_DispatchIndirect),
      JS_CFUNC_DEF("end", 0, Compute_End), JS_CFUNC_DEF("pushDebugGroup", 1, Noop), JS_CFUNC_DEF("popDebugGroup", 0, Noop), JS_CFUNC_DEF("insertDebugMarker", 1, Noop));

   SetupClass(ctx, kGpu, gpuFuncs, COUNT(gpuFuncs));
   SetupClass(ctx, kAdapter, adapterFuncs, COUNT(adapterFuncs));
   SetupClass(ctx, kDevice, deviceFuncs, COUNT(deviceFuncs));
   SetupClass(ctx, kQueue, queueFuncs, COUNT(queueFuncs));
   SetupClass(ctx, kBuffer, bufferFuncs, COUNT(bufferFuncs));
   SetupClass(ctx, kTexture, textureFuncs, COUNT(textureFuncs));
   SetupClass(ctx, kTextureView, nullptr, 0);
   SetupClass(ctx, kSampler, nullptr, 0);
   SetupClass(ctx, kShaderModule, shaderFuncs, COUNT(shaderFuncs));
   SetupClass(ctx, kBindGroupLayout, nullptr, 0);
   SetupClass(ctx, kPipelineLayout, nullptr, 0);
   SetupClass(ctx, kBindGroup, nullptr, 0);
   SetupClass(ctx, kRenderPipeline, renderPipelineFuncs, COUNT(renderPipelineFuncs));
   SetupClass(ctx, kComputePipeline, computePipelineFuncs, COUNT(computePipelineFuncs));
   SetupClass(ctx, kCommandEncoder, encoderFuncs, COUNT(encoderFuncs));
   SetupClass(ctx, kCommandBuffer, nullptr, 0);
   SetupClass(ctx, kRenderPass, passFuncs, COUNT(passFuncs));
   SetupClass(ctx, kComputePass, computeFuncs, COUNT(computeFuncs));
   SetupClass(ctx, kQuerySet, nullptr, 0);

   JSValue gpu = JS_NewObjectClass(ctx, static_cast<int>(gClass[kGpu]));
   JS_DefinePropertyValueStr(ctx, gpu, "wgslLanguageFeatures", MakeSet(ctx, {}), JS_PROP_ENUMERABLE);
   JS_SetPropertyStr(ctx, native, "gpu", gpu);
}

void GpuTick(jsrt* rt)
{
   Gpu& gpu = *rt->gpu;
   if (!gpu.instance)
      return;
   std::map<std::string, int> idle;
   for (const auto& rb : gpu.readbacks)
      idle[rb->screen] += rb->busy ? 0 : 1;
   bool saturated = false;
   for (const auto& [screen, count] : idle)
      saturated = saturated || (count == 0 && std::count_if(gpu.readbacks.begin(), gpu.readbacks.end(), [&](const auto& rb) { return rb->screen == screen; }) >= 3);
   for (WGPUDevice d : gpu.devices)
      wgpuDevicePoll(d, saturated, nullptr);
   wgpuInstanceProcessEvents(gpu.instance);
}

void GpuReleaseJsState(jsrt* rt)
{
   Gpu& gpu = *rt->gpu;
   for (auto& p : gpu.pending)
   {
      JS_FreeValue(p->ctx, p->resolve);
      JS_FreeValue(p->ctx, p->reject);
      JS_FreeValue(p->ctx, p->keep);
      p->cancelled = true;
   }
}

void GpuShutdown(jsrt* rt)
{
   Gpu& gpu = *rt->gpu;
   for (WGPUDevice d : gpu.devices)
      wgpuDevicePoll(d, true, nullptr);
   for (auto& rb : gpu.readbacks)
      if (rb->buffer)
         wgpuBufferRelease(rb->buffer);
   if (gpu.instance)
      wgpuInstanceProcessEvents(gpu.instance);
   gpu.readbacks.clear();
   for (WGPUDevice d : gpu.devices)
      wgpuDeviceRelease(d);
   gpu.devices.clear();
   if (gpu.instance)
   {
      wgpuInstanceRelease(gpu.instance);
      wgpuSetLogLevel(WGPULogLevel_Off);
      wgpuSetLogCallback(nullptr, nullptr);
   }
   gpu.instance = nullptr;
   gpu.pending.clear();
}
