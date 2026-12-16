// license:GPLv3+

#pragma once

#include "quickjs.h"

#include <atomic>
#include <cstdint>
#include <vector>

struct jsrt;

class AudioRing
{
public:
   explicit AudioRing(size_t frames)
      : m_data(frames * 2)
      , m_capacity(frames)
   {
   }
   size_t Available() const { return m_write.load(std::memory_order_acquire) - m_read.load(std::memory_order_acquire); }
   size_t Space() const { return m_capacity - Available(); }
   size_t Write(const float* in, size_t frames);
   size_t Read(float* out, size_t frames);

private:
   std::vector<float> m_data;
   size_t m_capacity;
   std::atomic<size_t> m_read { 0 };
   std::atomic<size_t> m_write { 0 };
};

void InitAudio(JSContext* ctx, JSValueConst native, uint32_t rate);
void AudioRender(jsrt* rt, double nowMs);
void ReleaseAudioJsState(jsrt* rt);
void DestroyAudio(jsrt* rt);
