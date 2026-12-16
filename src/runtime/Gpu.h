// license:GPLv3+

#pragma once

#include "Runtime.h"

#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <list>
#include <memory>
#include <vector>

struct Pending
{
   JSContext* ctx = nullptr;
   JSValue resolve = JS_UNDEFINED;
   JSValue reject = JS_UNDEFINED;
   JSValue keep = JS_UNDEFINED;
   bool cancelled = false;
};

struct Readback
{
   jsrt* rt = nullptr;
   WGPUBuffer buffer = nullptr;
   uint32_t width = 0;
   uint32_t height = 0;
   uint32_t stride = 0;
   uint64_t size = 0;
   bool busy = false;
   bool opaque = true;
   bool bgra = false;
   std::string screen;
};

struct Gpu
{
   WGPUInstance instance = nullptr;
   std::vector<WGPUDevice> devices;
   std::list<std::unique_ptr<Pending>> pending;
   std::vector<std::unique_ptr<Readback>> readbacks;
   uint32_t errorCount = 0;
   std::vector<WGPUDevice> noViewFormats;
   bool warnedPresentFormat = false;
};

void GpuReleaseJsState(jsrt* rt);
