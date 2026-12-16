// license:GPLv3+

#include "Plugin.h"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace JSMedia {

namespace {

constexpr int kSilenceTailMs = 250;
constexpr int kMaxPull = 1024;

std::unique_ptr<PinballPlugin::Controller::CtrlItemProvider<AudioSrcId>> audioProvider;
unsigned int onAudioUpdateMsgId = 0;
unsigned int getAudioOutputMsgId = 0;

std::mutex sinkMutex;
bool sinkOpen = false;

struct Pump
{
   std::thread thread;
   std::mutex mutex;
   std::condition_variable wake;
   bool stop = false;
   int rate = 48000;
   jsrt* rt = nullptr;
};

Pump pump;

CtlResId SourceId() { return { .endpointId = endpointId, .resId = 0 }; }
CtlResId StreamId() { return { .endpointId = endpointId, .resId = 1 }; }

void MSGPIAPI PostAudio(void* userData)
{
   auto* msg = static_cast<AudioUpdateMsg*>(userData);
   if (msgApi)
      msgApi->BroadcastMsg(endpointId, onAudioUpdateMsgId, msg);
   delete[] msg->buffer;
   delete msg;
}

void Forward(const float* mixed, int frames, int rate)
{
   std::lock_guard lock(sinkMutex);
   if (!sinkOpen || !msgApi)
      return;
   const size_t size = static_cast<size_t>(frames) * 2 * sizeof(float);
   auto* msg = new AudioUpdateMsg {};
   msg->sourceId = SourceId();
   msg->streamId = StreamId();
   msg->channelFormat = CTLPI_AUDIO_FORMAT_CHANNEL_STEREO;
   msg->sampleFormat = CTLPI_AUDIO_FORMAT_SAMPLE_FLOAT;
   msg->sampleRate = static_cast<unsigned int>(rate);
   msg->volume = 1.f;
   msg->bufferSize = static_cast<unsigned int>(size);
   msg->buffer = new uint8_t[size];
   memcpy(msg->buffer, mixed, size);
   msgApi->RunOnMainThread(endpointId, kQueued, PostAudio, msg);
}

void EndStream()
{
   std::lock_guard lock(sinkMutex);
   if (!sinkOpen || !msgApi)
      return;
   auto* msg = new AudioUpdateMsg {};
   msg->sourceId = SourceId();
   msg->streamId = StreamId();
   msgApi->RunOnMainThread(endpointId, kQueued, PostAudio, msg);
}

void RunPump()
{
   std::vector<float> mixed(kMaxPull * 2);
   bool playing = false;
   int silentFrames = 0;
   int64_t produced = 0;
   const auto start = std::chrono::steady_clock::now();
   while (true)
   {
      if (IsRuntimeIdle())
      {
         if (playing)
            EndStream();
         playing = false;
         silentFrames = 0;
         std::unique_lock lock(pump.mutex);
         if (pump.wake.wait_for(lock, std::chrono::milliseconds(20), [] { return pump.stop; }))
            break;
         continue;
      }
      const int rate = pump.rate;
      const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
      int64_t due = static_cast<int64_t>(elapsed * rate) - produced;
      if (due > rate / 5)
      {
         produced += due - rate / 50;
         due = rate / 50;
      }
      while (due > 0)
      {
         const int frames = static_cast<int>(std::min<int64_t>(due, kMaxPull));
         jsrt_audio_read(pump.rt, mixed.data(), static_cast<uint32_t>(frames));
         produced += frames;
         due -= frames;
         bool silent = true;
         for (int i = 0; i < frames * 2 && silent; i++)
            silent = mixed[i] == 0.f;
         if (silent)
         {
            if (!playing)
               continue;
            silentFrames += frames;
            if (silentFrames >= rate * kSilenceTailMs / 1000)
            {
               playing = false;
               continue;
            }
         }
         else
         {
            playing = true;
            silentFrames = 0;
         }
         Forward(mixed.data(), frames, rate);
      }
      std::unique_lock lock(pump.mutex);
      if (pump.wake.wait_for(lock, std::chrono::milliseconds(5), [] { return pump.stop; }))
         break;
   }
}

}

void RegisterAudio()
{
   onAudioUpdateMsgId = msgApi->GetMsgID(CTLPI_NAMESPACE, CTLPI_AUDIO_ON_UPDATE_MSG);
   getAudioOutputMsgId = msgApi->GetMsgID(CTLPI_NAMESPACE, CTLPI_AUDIO_GET_OUTPUT_MSG);
   audioProvider = std::make_unique<PinballPlugin::Controller::CtrlItemProvider<AudioSrcId>>(msgApi, endpointId, CTLPI_AUDIO_GET_SRC_MSG, CTLPI_AUDIO_ON_SRC_CHG_MSG);
   audioProvider->SetItem({ .id = SourceId(), .overrideId = {}, .name = "JSMedia", .desc = "Audio of the JavaScript media controller", .target = CTLPI_AUDIO_TARGET_BACKGLASS });
   std::lock_guard lock(sinkMutex);
   sinkOpen = true;
}

void UnregisterAudio()
{
   {
      std::lock_guard lock(sinkMutex);
      sinkOpen = false;
   }
   audioProvider.reset();
   msgApi->ReleaseMsgID(onAudioUpdateMsgId);
   msgApi->ReleaseMsgID(getAudioOutputMsgId);
}

int AudioOutputRate()
{
   GetAudioOutputMsg msg { CTLPI_AUDIO_TARGET_BACKGLASS, 0 };
   msgApi->BroadcastMsg(endpointId, getAudioOutputMsgId, &msg);
   return msg.sampleRate ? static_cast<int>(msg.sampleRate) : 48000;
}

void StartAudioPump(jsrt* rt, int rate)
{
   if (pump.thread.joinable())
      return;
   pump.rate = rate;
   pump.rt = rt;
   pump.stop = false;
   pump.thread = std::thread(RunPump);
}

void StopAudioPump()
{
   if (!pump.thread.joinable())
      return;
   {
      std::lock_guard lock(pump.mutex);
      pump.stop = true;
   }
   pump.wake.notify_all();
   pump.thread.join();
   pump.rt = nullptr;
   EndStream();
}

}
