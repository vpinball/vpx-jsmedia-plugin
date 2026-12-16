// license:GPLv3+

#include "Plugin.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace JSMedia {

namespace {

struct Display
{
   Display(std::string displayName, uint32_t displayId, uint32_t w, uint32_t h, bool dmd)
      : name(std::move(displayName))
      , id(displayId)
      , width(w)
      , height(h)
      , isDmd(dmd)
   {
      for (auto& b : buffers)
         b.assign(static_cast<size_t>(w) * h * 3, 0);
   }

   void Write(const uint8_t* rgba, uint32_t srcW, uint32_t srcH, uint32_t stride)
   {
      std::vector<uint8_t>& dst = buffers[back];
      for (uint32_t y = 0; y < height; y++)
      {
         const uint32_t sy = srcH == height ? y : static_cast<uint32_t>(static_cast<uint64_t>(y) * srcH / height);
         const uint8_t* row = rgba + static_cast<size_t>(sy) * stride;
         uint8_t* out = &dst[static_cast<size_t>(y) * width * 3];
         if (srcW == width)
         {
            for (uint32_t x = 0; x < width; x++)
            {
               out[x * 3] = row[x * 4];
               out[x * 3 + 1] = row[x * 4 + 1];
               out[x * 3 + 2] = row[x * 4 + 2];
            }
         }
         else
         {
            for (uint32_t x = 0; x < width; x++)
            {
               const uint32_t sx = static_cast<uint32_t>(static_cast<uint64_t>(x) * srcW / width);
               out[x * 3] = row[sx * 4];
               out[x * 3 + 1] = row[sx * 4 + 1];
               out[x * 3 + 2] = row[sx * 4 + 2];
            }
         }
      }
      std::lock_guard lock(mutex);
      std::swap(back, latest);
      latestId = ++counter;
      fresh = true;
      received = true;
   }

   DisplayFrame Read()
   {
      std::lock_guard lock(mutex);
      if (fresh)
      {
         std::swap(front, latest);
         frontId = latestId;
         fresh = false;
      }
      return { frontId, buffers[front].data() };
   }

   const std::string name;
   const uint32_t id;
   const uint32_t width;
   const uint32_t height;
   const bool isDmd;
   std::mutex mutex;
   std::vector<uint8_t> buffers[3];
   int back = 0;
   int latest = 1;
   int front = 2;
   unsigned int counter = 1;
   unsigned int latestId = 1;
   unsigned int frontId = 0;
   bool fresh = true;
   bool received = false;
   uint32_t published = 0;
};

std::mutex displaysMutex;
std::map<std::string, std::shared_ptr<Display>> displays;
std::atomic<uint32_t> displaysVersion { 1 };
std::unique_ptr<PinballPlugin::Controller::CtrlItemProvider<DisplaySrcId>> displayProvider;
unsigned int getAuxRendererMsgId = 0;
unsigned int onAuxRendererChgMsgId = 0;
VPXTexture windowTexture = nullptr;
unsigned int windowFrameId = 0;

std::shared_ptr<Display> Primary()
{
   std::lock_guard lock(displaysMutex);
   std::shared_ptr<Display> best;
   for (auto& [name, d] : displays)
      if (!best || d->id < best->id)
         best = d;
   return best;
}

int MSGPIAPI RenderWindow(VPXRenderContext2D* ctx, void*)
{
   if (ctx->window != VPXWINDOW_ScoreView || !vpxApi)
      return 0;
   std::shared_ptr<Display> display = Primary();
   if (!display)
      return 0;
   {
      std::lock_guard lock(display->mutex);
      if (!display->received)
         return 0;
   }
   const DisplayFrame frame = display->Read();
   if (!windowTexture || windowFrameId != frame.frameId)
   {
      vpxApi->UpdateTexture(&windowTexture, static_cast<int>(display->width), static_cast<int>(display->height), VPXTEXFMT_sRGB8, frame.frame);
      windowFrameId = frame.frameId;
   }
   const auto w = static_cast<float>(display->width);
   const auto h = static_cast<float>(display->height);
   ctx->srcWidth = w;
   ctx->srcHeight = h;
   ctx->DrawImage(ctx, windowTexture, 1.f, 1.f, 1.f, 1.f, 0.f, 0.f, w, h, 0.f, 0.f, 0.f, 0.f, 0.f, w, h);
   return 1;
}

void MSGPIAPI OnGetAuxRenderer(const unsigned int, void*, void* msgData)
{
   static constexpr AncillaryRendererDef entry = { "JSMedia", "JSMedia", "Display of the JavaScript media controller", nullptr, RenderWindow };
   auto* msg = static_cast<GetAncillaryRendererMsg*>(msgData);
   if (msg->window == VPXWINDOW_ScoreView)
   {
      if (msg->count < msg->maxEntryCount)
         msg->entries[msg->count] = entry;
      msg->count++;
   }
}

DisplayFrame MSGPIAPI GetRenderFrame(void* context) { return static_cast<Display*>(context)->Read(); }

void Advertise()
{
   if (!displayProvider)
      return;
   displayProvider->ClearItems();
   std::vector<DisplaySrcId> items;
   {
      std::lock_guard lock(displaysMutex);
      for (auto& [name, display] : displays)
      {
         DisplaySrcId src {};
         src.id = { .endpointId = endpointId, .resId = display->id };
         src.width = display->width;
         src.height = display->height;
         src.hardware = display->isDmd ? CTLPI_DISPLAY_HARDWARE_RGB_LED : CTLPI_DISPLAY_HARDWARE_LCD_DISPLAY;
         src.callContext = display.get();
         src.frameFormat = CTLPI_DISPLAY_FORMAT_SRGB888;
         src.GetRenderFrame = GetRenderFrame;
         items.push_back(src);
      }
   }
   if (!items.empty())
      displayProvider->AddItems(items);
}

}

void RegisterDisplays()
{
   displayProvider = std::make_unique<PinballPlugin::Controller::CtrlItemProvider<DisplaySrcId>>(msgApi, endpointId, CTLPI_DISPLAY_GET_SRC_MSG, CTLPI_DISPLAY_ON_SRC_CHG_MSG);
   msgApi->SubscribeMsg(endpointId, getAuxRendererMsgId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_MSG_GET_AUX_RENDERER), OnGetAuxRenderer, nullptr);
   msgApi->BroadcastMsg(endpointId, onAuxRendererChgMsgId = msgApi->GetMsgID(VPXPI_NAMESPACE, VPXPI_EVT_AUX_RENDERER_CHG), nullptr);
}

void UnregisterDisplays()
{
   msgApi->UnsubscribeMsg(getAuxRendererMsgId, OnGetAuxRenderer, nullptr);
   msgApi->BroadcastMsg(endpointId, onAuxRendererChgMsgId, nullptr);
   msgApi->ReleaseMsgID(getAuxRendererMsgId);
   msgApi->ReleaseMsgID(onAuxRendererChgMsgId);
   if (windowTexture && vpxApi)
      vpxApi->DeleteTexture(windowTexture);
   windowTexture = nullptr;
   displayProvider.reset();
   std::lock_guard lock(displaysMutex);
   displays.clear();
}

bool AddDisplay(const std::string& name, int width, int height, int id, bool isDmd, std::string& error)
{
   if (name.empty() || width < 1 || height < 1 || width > 8192 || height > 8192 || id < 0)
   {
      error = "Invalid display " + name + " " + std::to_string(width) + "x" + std::to_string(height) + " id " + std::to_string(id);
      return false;
   }
   std::shared_ptr<Display> replaced = std::make_shared<Display>(name, static_cast<uint32_t>(id), static_cast<uint32_t>(width), static_cast<uint32_t>(height), isDmd);
   {
      std::lock_guard lock(displaysMutex);
      for (auto& [otherName, other] : displays)
      {
         if (otherName != name && other->id == static_cast<uint32_t>(id))
         {
            error = "Display id " + std::to_string(id) + " is already used by " + otherName;
            return false;
         }
      }
      std::swap(displays[name], replaced);
   }
   displaysVersion++;
   Advertise();
   LOGI("Display " + name + " " + std::to_string(width) + "x" + std::to_string(height) + " published as ctrl://jsmedia/display?id=" + std::to_string(id));
   return true;
}

void ClearDisplays()
{
   if (displayProvider)
      displayProvider->ClearItems();
   std::lock_guard lock(displaysMutex);
   displays.clear();
   displaysVersion++;
}

void PublishFrames(jsrt* rt)
{
   const std::shared_ptr<Display> primary = Primary();
   std::vector<std::shared_ptr<Display>> list;
   {
      std::lock_guard lock(displaysMutex);
      for (auto& [name, display] : displays)
         list.push_back(display);
   }
   for (const auto& display : list)
   {
      const uint8_t* px;
      uint32_t w, h, stride;
      uint32_t serial = jsrt_screen_frame(rt, display->name.c_str(), &px, &w, &h, &stride);
      if (!serial && display == primary)
         serial = jsrt_screen_frame(rt, "", &px, &w, &h, &stride);
      if (!serial || serial == display->published)
         continue;
      display->published = serial;
      display->Write(px, w, h, stride);
   }
}

uint32_t DisplaysVersion() { return displaysVersion; }

void SendScreens(jsrt* rt)
{
   std::vector<std::shared_ptr<Display>> list;
   {
      std::lock_guard lock(displaysMutex);
      for (auto& [name, display] : displays)
         list.push_back(display);
   }
   std::ranges::sort(list, [](const auto& a, const auto& b) { return a->id < b->id; });
   std::vector<jsrt_screen> screens;
   for (const auto& display : list)
      screens.push_back({ display->name.c_str(), display->width, display->height });
   jsrt_set_screens(rt, screens.data(), static_cast<uint32_t>(screens.size()));
}

bool FirstDisplaySize(uint32_t& width, uint32_t& height)
{
   std::shared_ptr<Display> display = Primary();
   if (!display)
      return false;
   width = display->width;
   height = display->height;
   return true;
}

}
