// license:GPLv3+

#include "Plugin.h"

#include <cstring>
#include <vector>

namespace JSMedia {

namespace {

struct Session
{
   Media media = nullptr;
   MediaInfo info {};
   std::vector<uint8_t> pixels;
   std::vector<float> samples;
};

void* Open(void*, const char* path)
{
   if (!mediaApi)
      return nullptr;
   Media media = mediaApi->Open(path, MEDIA_OPEN_DEFAULT);
   if (!media)
      return nullptr;
   auto* s = new Session();
   s->media = media;
   mediaApi->GetInfo(media, &s->info);
   return s;
}

int Info(void* session, jsrt_media_info* info)
{
   const auto* s = static_cast<Session*>(session);
   info->duration = s->info.duration;
   info->width = s->info.videoWidth;
   info->height = s->info.videoHeight;
   info->frame_rate = s->info.frameRate;
   info->sample_rate = s->info.audioSampleRate;
   info->channels = s->info.audioSampleRate ? 2 : 0;
   return 0;
}

int Read(void* session, jsrt_media_unit* unit)
{
   auto* s = static_cast<Session*>(session);
   MediaOutput out {};
   if (mediaApi->Read(s->media, &out) < 0)
   {
      unit->type = JSRT_MEDIA_ERROR;
      return 0;
   }
   unit->pts = out.pts;
   switch (out.type)
   {
   case MEDIA_OUT_VIDEO:
   {
      const uint8_t* data = nullptr;
      unsigned int w = 0, h = 0;
      unit->type = JSRT_MEDIA_NONE;
      if (mediaApi->GetFramePixels(s->media, out.videoFrame, &data, &w, &h) == 0 && data)
      {
         s->pixels.assign(data, data + static_cast<size_t>(w) * h * 4);
         unit->type = JSRT_MEDIA_VIDEO;
         unit->rgba = s->pixels.data();
         unit->width = w;
         unit->height = h;
         unit->stride = w * 4;
      }
      mediaApi->ReleaseFrame(s->media, out.videoFrame);
      break;
   }
   case MEDIA_OUT_AUDIO:
   {
      const uint32_t channels = out.audioChannels ? out.audioChannels : 2;
      if (out.audioSampleFormat == CTLPI_AUDIO_FORMAT_SAMPLE_FLOAT)
      {
         s->samples.resize(out.audioSize / sizeof(float));
         memcpy(s->samples.data(), out.audioData, s->samples.size() * sizeof(float));
      }
      else
      {
         const auto* in = reinterpret_cast<const int16_t*>(out.audioData);
         s->samples.resize(out.audioSize / sizeof(int16_t));
         for (size_t i = 0; i < s->samples.size(); i++)
            s->samples[i] = in[i] * (1.f / 32768.f);
      }
      unit->type = JSRT_MEDIA_AUDIO;
      unit->samples = s->samples.data();
      unit->channels = channels;
      unit->frames = static_cast<uint32_t>(s->samples.size() / channels);
      unit->sample_rate = out.audioSampleRate;
      break;
   }
   case MEDIA_OUT_EOF: unit->type = JSRT_MEDIA_EOF; break;
   case MEDIA_OUT_ERROR: unit->type = JSRT_MEDIA_ERROR; break;
   default: unit->type = JSRT_MEDIA_NONE; break;
   }
   return 0;
}

int Seek(void* session, double position)
{
   return mediaApi->Seek(static_cast<Session*>(session)->media, position);
}

void Close(void* session)
{
   auto* s = static_cast<Session*>(session);
   mediaApi->Close(s->media);
   delete s;
}

const jsrt_media_api kApi = { nullptr, Open, Info, Read, Seek, Close };

}

const jsrt_media_api* VpxMediaApi()
{
   return mediaApi ? &kApi : nullptr;
}

}
