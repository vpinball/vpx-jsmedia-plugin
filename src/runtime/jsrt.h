// license:GPLv3+

#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct jsrt jsrt;

#define JSRT_LOG_DEBUG 0
#define JSRT_LOG_INFO 1
#define JSRT_LOG_WARN 2
#define JSRT_LOG_ERROR 3

typedef void (*jsrt_log_fn)(void* user, int level, const char* message);

#define JSRT_MEDIA_NONE 0
#define JSRT_MEDIA_VIDEO 1
#define JSRT_MEDIA_AUDIO 2
#define JSRT_MEDIA_EOF 3
#define JSRT_MEDIA_ERROR 4

typedef struct jsrt_media_info
{
   double duration;
   uint32_t width;
   uint32_t height;
   double frame_rate;
   uint32_t sample_rate;
   uint32_t channels;
} jsrt_media_info;

typedef struct jsrt_media_unit
{
   int type;
   double pts;
   const uint8_t* rgba;
   uint32_t width;
   uint32_t height;
   uint32_t stride;
   const float* samples;
   uint32_t frames;
   uint32_t channels;
   uint32_t sample_rate;
} jsrt_media_unit;

typedef struct jsrt_media_api
{
   void* user;
   void* (*open)(void* user, const char* path);
   int (*info)(void* media, jsrt_media_info* info);
   int (*read)(void* media, jsrt_media_unit* unit);
   int (*seek)(void* media, double position);
   void (*close)(void* media);
} jsrt_media_api;

typedef struct jsrt_config
{
   const char* asset_root;
   const char* default_font;
   uint32_t width;
   uint32_t height;
   jsrt_log_fn log;
   void* log_user;
   const jsrt_media_api* media;
   uint32_t audio_rate;
   const char* library_root;
} jsrt_config;

jsrt* jsrt_create(const jsrt_config* config);
void jsrt_destroy(jsrt* rt);

int jsrt_eval(jsrt* rt, const char* source, size_t length, const char* filename);
int jsrt_eval_file(jsrt* rt, const char* path);

void jsrt_resize(jsrt* rt, uint32_t width, uint32_t height);
int jsrt_tick(jsrt* rt, double now_ms);

int jsrt_frame(jsrt* rt, const uint8_t** rgba, uint32_t* width, uint32_t* height, uint32_t* stride);

typedef struct jsrt_screen
{
   const char* name;
   uint32_t width;
   uint32_t height;
} jsrt_screen;

void jsrt_set_screens(jsrt* rt, const jsrt_screen* screens, uint32_t count);
uint32_t jsrt_screen_frame(jsrt* rt, const char* name, const uint8_t** rgba, uint32_t* width, uint32_t* height, uint32_t* stride);

void jsrt_post_message(jsrt* rt, const char* message);
const char* jsrt_poll_message(jsrt* rt);

void jsrt_dispatch_key(jsrt* rt, const char* type, const char* key, const char* code);

uint32_t jsrt_audio_read(jsrt* rt, float* interleaved_stereo, uint32_t frames);

#ifdef __cplusplus
}
#endif
