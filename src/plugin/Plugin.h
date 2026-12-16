// license:GPLv3+
#pragma once

#include "plugins/ControllerPlugin.h"
#include "plugins/LoggingPlugin.h"
#include "plugins/MediaPlugin.h"
#include "plugins/MsgPlugin.h"
#include "plugins/PluginStrings.h"
#include "plugins/ScriptablePlugin.h"
#include "plugins/VPXPlugin.h"

#include "jsrt.h"
#include "JSMediaVersion.h"

#include <cstdint>
#include <filesystem>
#include <string>

using namespace std::string_literals;

namespace JSMedia {

LPI_USE_CPP();

extern const MsgPluginAPI* msgApi;
extern VPXPluginAPI* vpxApi;
extern ScriptablePluginAPI* scriptApi;
extern MediaAPI* mediaApi;
extern uint32_t endpointId;

constexpr double kQueued = 0.0001;

std::filesystem::path TableDirectory();
std::filesystem::path AssetsDirectory();
std::filesystem::path FindApp(const std::string& hint);
void StartRuntime(const std::filesystem::path& app);
void StopRuntime();
bool IsRuntimeRunning();
bool IsRuntimeIdle();
void SetTimeFence(double seconds);
void PostToRuntime(std::string message);
void RecordBcp(const char* direction, const std::string& line);
bool PopFromRuntime(std::string& message);
void ResizeRuntime(uint32_t width, uint32_t height);
void FlushRuntimeLog();

void RegisterDisplays();
void UnregisterDisplays();
bool AddDisplay(const std::string& name, int width, int height, int id, bool isDmd, std::string& error);
void ClearDisplays();
void PublishFrames(jsrt* rt);
uint32_t DisplaysVersion();
void SendScreens(jsrt* rt);
bool FirstDisplaySize(uint32_t& width, uint32_t& height);

void RegisterAudio();
void UnregisterAudio();
int AudioOutputRate();
void StartAudioPump(jsrt* rt, int rate);
void StopAudioPump();

void RegisterScriptClasses();
void UnregisterScriptClasses();
void DisconnectControllers();

const jsrt_media_api* VpxMediaApi();

}

#define LOGD JSMedia::LPI_LOGD_CPP
#define LOGI JSMedia::LPI_LOGI_CPP
#define LOGW JSMedia::LPI_LOGW_CPP
#define LOGE JSMedia::LPI_LOGE_CPP
