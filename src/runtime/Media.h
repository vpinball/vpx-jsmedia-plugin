// license:GPLv3+

#pragma once

#include "jsrt.h"
#include "quickjs.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct jsrt;

struct VideoFrame
{
   double pts = 0;
   uint32_t width = 0;
   uint32_t height = 0;
   std::vector<uint8_t> rgba;
};

class MediaPlayer
{
public:
   MediaPlayer(const jsrt_media_api* api, std::string path, uint32_t audioRate);
   ~MediaPlayer();

   void Play(double now);
   void Pause(double now);
   void Seek(double position, double now);
   void SetLoop(bool loop);
   void Update(double now);

   bool HasMetadata() const { return m_metadata; }
   bool HasError() const { return m_error; }
   bool IsPaused() const { return !m_playing; }
   void Stop() { m_playing = false; }
   float Gain() const { return muted ? 0.f : volume.load(); }
   bool IsEnded() const { return m_ended; }
   bool HasAudio() const { return m_hasAudio; }
   double Duration() const { return m_duration; }
   double CurrentTime() const;
   uint32_t Width() const { return m_width; }
   uint32_t Height() const { return m_height; }
   const VideoFrame& Frame() const { return m_current; }
   uint64_t FrameSerial() const { return m_serial; }

   size_t ReadAudio(float* out, size_t frames);

   bool captured = false;
   std::atomic<float> volume { 1.f };
   std::atomic<bool> muted { false };

private:
   void Run();
   void PushAudio(const jsrt_media_unit& unit);

   const jsrt_media_api* m_api;
   std::string m_path;
   uint32_t m_audioRate;
   std::thread m_thread;
   std::mutex m_mutex;
   std::condition_variable m_cv;
   bool m_quit = false;
   double m_seekRequest = -1;
   std::atomic<bool> m_loop { false };
   std::deque<VideoFrame> m_queue;
   std::vector<float> m_audio;
   size_t m_audioRead = 0;
   size_t m_audioCount = 0;
   double m_ptsOffset = 0;
   double m_resamplePos = 0;
   float m_lastSample[2] = {};
   bool m_eof = false;
   std::atomic<bool> m_metadata { false };
   std::atomic<bool> m_error { false };
   std::atomic<bool> m_hasAudio { false };
   std::atomic<double> m_duration { 0 };
   std::atomic<uint32_t> m_width { 0 };
   std::atomic<uint32_t> m_height { 0 };

   std::atomic<bool> m_playing { false };
   bool m_ended = false;
   double m_clockBase = 0;
   double m_wallStart = 0;
   double m_position = 0;
   VideoFrame m_current;
   uint64_t m_serial = 0;
};

struct MediaRegistry
{
   std::mutex mutex;
   std::vector<std::weak_ptr<MediaPlayer>> players;
   std::vector<std::shared_ptr<MediaPlayer>> retired;

   void Retire(std::shared_ptr<MediaPlayer> player);
};

void InitMedia(JSContext* ctx, JSValueConst native);
void MediaUpdate(jsrt* rt, double nowMs);
std::shared_ptr<MediaPlayer> GetMediaPlayer(JSValueConst value);
