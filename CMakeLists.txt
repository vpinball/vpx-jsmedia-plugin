cmake_minimum_required(VERSION 3.26)

set(PLATFORM "" CACHE STRING "Target platform: macos, linux, windows, ios, ios-simulator or android")
set(ARCH "" CACHE STRING "Target architecture: arm64, x64, aarch64 or arm64-v8a")
if(NOT PLATFORM OR NOT ARCH)
	message(FATAL_ERROR "Configure with -DPLATFORM=<macos|linux|windows|ios|ios-simulator|android> -DARCH=<arm64|x64|aarch64|arm64-v8a>")
endif()

if(PLATFORM STREQUAL "ios" OR PLATFORM STREQUAL "ios-simulator")
	set(CMAKE_SYSTEM_NAME iOS)
	if(PLATFORM STREQUAL "ios-simulator")
		set(CMAKE_OSX_SYSROOT iphonesimulator)
	endif()
	set(CMAKE_OSX_DEPLOYMENT_TARGET 18.0)
	set(CMAKE_OSX_ARCHITECTURES arm64)
elseif(PLATFORM STREQUAL "android")
	set(CMAKE_SYSTEM_NAME Android)
	set(CMAKE_SYSTEM_VERSION 30)
	set(CMAKE_ANDROID_ARCH_ABI arm64-v8a)
	set(CMAKE_ANDROID_STL_TYPE c++_static)
elseif(PLATFORM STREQUAL "macos")
	set(CMAKE_OSX_ARCHITECTURES arm64)
	set(CMAKE_OSX_DEPLOYMENT_TARGET 14.0)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

file(READ src/plugin/JSMediaVersion.h version)
string(REGEX MATCH "JSMEDIA_PLUGIN_VERSION_MAJOR[ ]+([0-9]+)" _tmp ${version})
set(VERSION_MAJOR "${CMAKE_MATCH_1}")
string(REGEX MATCH "JSMEDIA_PLUGIN_VERSION_MINOR[ ]+([0-9]+)" _tmp ${version})
set(VERSION_MINOR "${CMAKE_MATCH_1}")
string(REGEX MATCH "JSMEDIA_PLUGIN_VERSION_PATCH[ ]+([0-9]+)" _tmp ${version})
set(VERSION_PATCH "${CMAKE_MATCH_1}")

project(vpx_jsmedia_plugin VERSION "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}" LANGUAGES C CXX)

find_package(Git QUIET)
set(JSMEDIA_PLUGIN_SHA "unknown")
if(GIT_FOUND)
	execute_process(COMMAND "${GIT_EXECUTABLE}" describe --always --dirty --exclude=* --abbrev=7
		WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE GIT_SHA OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE GIT_RESULT)
	if(GIT_RESULT EQUAL 0)
		set(JSMEDIA_PLUGIN_SHA "${GIT_SHA}")
	endif()
endif()
message(STATUS "JS Media plugin ${PROJECT_VERSION} (${JSMEDIA_PLUGIN_SHA})")
if(APPLE)
	enable_language(OBJCXX)
endif()

if(CMAKE_BUILD_TYPE)
	set(EXTERNAL_BUILD_TYPE "${CMAKE_BUILD_TYPE}")
else()
	set(EXTERNAL_BUILD_TYPE "Release")
endif()
set(EXTERNAL_DIR "${CMAKE_SOURCE_DIR}/external/${PLATFORM}-${ARCH}/${EXTERNAL_BUILD_TYPE}")
set(WGPU_DIR "${EXTERNAL_DIR}/wgpu")
set(QUICKJS_DIR "${EXTERNAL_DIR}/quickjs/quickjs")
set(PIXI_DIR "${EXTERNAL_DIR}/pixi")
set(STB_DIR "${EXTERNAL_DIR}/stb/stb")
if(NOT EXISTS "${WGPU_DIR}/include/webgpu/webgpu.h" OR NOT EXISTS "${QUICKJS_DIR}/quickjs.h" OR NOT EXISTS "${STB_DIR}/stb_truetype.h" OR NOT EXISTS "${PIXI_DIR}/pixi.js")
	message(FATAL_ERROR "External dependencies not found, run platforms/${PLATFORM}-${ARCH}/external.sh first")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(WIN32)
	add_compile_definitions(_USE_MATH_DEFINES NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

set(GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
add_custom_command(
	OUTPUT "${GENERATED_DIR}/Prelude.h"
	COMMAND ${CMAKE_COMMAND} -DINPUT=${CMAKE_SOURCE_DIR}/src/runtime/prelude.js -DOUTPUT=${GENERATED_DIR}/Prelude.h -DNAME=kPrelude -P ${CMAKE_SOURCE_DIR}/src/runtime/Embed.cmake
	DEPENDS "${CMAKE_SOURCE_DIR}/src/runtime/prelude.js" "${CMAKE_SOURCE_DIR}/src/runtime/Embed.cmake")

add_library(quickjs OBJECT
	${QUICKJS_DIR}/dtoa.c
	${QUICKJS_DIR}/libregexp.c
	${QUICKJS_DIR}/libunicode.c
	${QUICKJS_DIR}/quickjs.c)
target_compile_definitions(quickjs PRIVATE _GNU_SOURCE QUICKJS_NG_BUILD)
target_include_directories(quickjs PUBLIC "${QUICKJS_DIR}")
if(MSVC)
	target_compile_options(quickjs PRIVATE /experimental:c11atomics /w)
else()
	target_compile_options(quickjs PRIVATE -w)
endif()

add_library(jsrt STATIC
	src/runtime/Audio.cpp
	src/runtime/Canvas2D.cpp
	src/runtime/Fonts.cpp
	src/runtime/Gpu.cpp
	src/runtime/Media.cpp
	src/runtime/Runtime.cpp
	"${GENERATED_DIR}/Prelude.h"
	$<TARGET_OBJECTS:quickjs>)
target_include_directories(jsrt
	PUBLIC "${CMAKE_SOURCE_DIR}/src/runtime"
	PRIVATE "${GENERATED_DIR}" "${QUICKJS_DIR}" "${STB_DIR}" "${WGPU_DIR}/include")

if(MSVC)
	set(JSRT_LINK_LIBS "${WGPU_DIR}/lib/wgpu_native.lib")
else()
	set(JSRT_LINK_LIBS "${WGPU_DIR}/lib/libwgpu_native.a")
endif()
if(APPLE)
	list(APPEND JSRT_LINK_LIBS "-framework Metal" "-framework QuartzCore" "-framework Foundation" "-framework CoreGraphics" "-framework IOSurface")
	if(PLATFORM STREQUAL "macos")
		list(APPEND JSRT_LINK_LIBS "-framework AppKit")
	else()
		list(APPEND JSRT_LINK_LIBS "-framework UIKit")
	endif()
elseif(ANDROID)
	list(APPEND JSRT_LINK_LIBS android log dl m)
elseif(PLATFORM STREQUAL "linux")
	list(APPEND JSRT_LINK_LIBS dl pthread m)
elseif(WIN32)
	list(APPEND JSRT_LINK_LIBS d3dcompiler d3d12 dxgi opengl32 ws2_32 userenv bcrypt ntdll ole32 oleaut32 propsys runtimeobject user32 gdi32 shell32 advapi32 kernel32)
endif()
target_link_libraries(jsrt INTERFACE ${JSRT_LINK_LIBS})

set(JSRT_DESKTOP OFF)
if(PLATFORM STREQUAL "macos" OR PLATFORM STREQUAL "windows" OR PLATFORM STREQUAL "linux")
	set(JSRT_DESKTOP ON)
endif()

include("${CMAKE_SOURCE_DIR}/tools/jsrt_run/jsrt_run.cmake" OPTIONAL)

set(JSMEDIA_PLUGIN_SOURCES
	src/plugin/Audio.cpp
	src/plugin/Controller.cpp
	src/plugin/Displays.cpp
	src/plugin/JSMediaPlugin.cpp
	src/plugin/MediaBridge.cpp)
set(JSMEDIA_STAGE_DIR "${CMAKE_BINARY_DIR}/jsmedia")
if(JSRT_DESKTOP)
	add_library(JSMediaPlugin MODULE ${JSMEDIA_PLUGIN_SOURCES})
	set_target_properties(JSMediaPlugin PROPERTIES PREFIX "" OUTPUT_NAME "plugin-jsmedia")
	if(APPLE)
		set_target_properties(JSMediaPlugin PROPERTIES SUFFIX ".dylib")
	elseif(WIN32)
		enable_language(RC)
		target_sources(JSMediaPlugin PRIVATE src/plugin/JSMediaPlugin.rc)
	endif()
else()
	# One library that holds the plugin, its JavaScript runtime and wgpu, which VPX's library links and its application
	# packages: libJSMediaPlugin.so on Android, JSMediaPlugin.framework on iOS. It exports the plugin's two entry points and
	# nothing else, so what it bundles stays apart from what VPX links.
	add_library(JSMediaPlugin SHARED ${JSMEDIA_PLUGIN_SOURCES})
	set_target_properties(JSMediaPlugin PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
	target_compile_definitions(JSMediaPlugin PRIVATE JSMEDIA_STATIC_PLUGIN)
	if(ANDROID)
		file(WRITE "${CMAKE_BINARY_DIR}/exports.txt" "{ global: JSMediaPluginLoad; JSMediaPluginUnload; local: *; };\n")
		target_link_options(JSMediaPlugin PRIVATE "-Wl,--version-script=${CMAKE_BINARY_DIR}/exports.txt" -Wl,--gc-sections -Wl,--no-undefined -s)
	else()
		file(WRITE "${CMAKE_BINARY_DIR}/exports.txt" "_JSMediaPluginLoad\n_JSMediaPluginUnload\n")
		target_link_options(JSMediaPlugin PRIVATE "-Wl,-exported_symbols_list,${CMAKE_BINARY_DIR}/exports.txt" -Wl,-dead_strip)
		set_target_properties(JSMediaPlugin PROPERTIES
			FRAMEWORK TRUE
			MACOSX_FRAMEWORK_IDENTIFIER "org.vpinball.jsmediaplugin"
			MACOSX_FRAMEWORK_BUNDLE_VERSION "${PROJECT_VERSION}"
			MACOSX_FRAMEWORK_SHORT_VERSION_STRING "${PROJECT_VERSION}"
			XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)
	endif()
endif()
target_compile_definitions(JSMediaPlugin PRIVATE JSMEDIA_PLUGIN_SHA="${JSMEDIA_PLUGIN_SHA}")
target_include_directories(JSMediaPlugin PRIVATE "${CMAKE_SOURCE_DIR}/src/plugin" "${CMAKE_SOURCE_DIR}/third-party/include")
target_link_libraries(JSMediaPlugin PRIVATE jsrt)

configure_file(src/plugin/plugin.cfg.in "${CMAKE_BINARY_DIR}/plugin.cfg" @ONLY)
if(JSRT_DESKTOP)
	set(PLUGIN_STAGE_COMMAND copy "${CMAKE_BINARY_DIR}/plugin.cfg" "$<TARGET_FILE:JSMediaPlugin>" "${JSMEDIA_STAGE_DIR}/")
elseif(ANDROID)
	set(PLUGIN_STAGE_COMMAND copy "$<TARGET_FILE:JSMediaPlugin>" "${CMAKE_SOURCE_DIR}/src/plugin/vpx-static-plugin.cmake" "${JSMEDIA_STAGE_DIR}/")
else()
	set(PLUGIN_STAGE_COMMAND copy_directory "$<TARGET_BUNDLE_DIR:JSMediaPlugin>" "${JSMEDIA_STAGE_DIR}/JSMediaPlugin.framework"
		COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/src/plugin/vpx-static-plugin.cmake" "${JSMEDIA_STAGE_DIR}/")
endif()
file(GLOB JSMEDIA_KIT CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/src/kit/*.js")
add_custom_target(jsmedia ALL
	COMMAND "${CMAKE_COMMAND}" -E rm -rf "${JSMEDIA_STAGE_DIR}"
	COMMAND "${CMAKE_COMMAND}" -E make_directory "${JSMEDIA_STAGE_DIR}/licenses"
	COMMAND "${CMAKE_COMMAND}" -E ${PLUGIN_STAGE_COMMAND}
	COMMAND "${CMAKE_COMMAND}" -E make_directory "${JSMEDIA_STAGE_DIR}/assets/lib/jsmedia"
	COMMAND "${CMAKE_COMMAND}" -E copy "${PIXI_DIR}/pixi.js" "${PIXI_DIR}/pixi-filters.js" "${JSMEDIA_STAGE_DIR}/assets/lib/"
	COMMAND "${CMAKE_COMMAND}" -E copy ${JSMEDIA_KIT} "${JSMEDIA_STAGE_DIR}/assets/lib/jsmedia/"
	COMMAND "${CMAKE_COMMAND}" -E copy "${PIXI_DIR}/pixi-license.txt" "${PIXI_DIR}/pixi-filters-license.txt" "${JSMEDIA_STAGE_DIR}/licenses/"
	COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_SOURCE_DIR}/LICENSE" "${JSMEDIA_STAGE_DIR}/licenses/license.txt"
	COMMAND "${CMAKE_COMMAND}" -E copy "${QUICKJS_DIR}/LICENSE" "${JSMEDIA_STAGE_DIR}/licenses/quickjs-license.txt"
	COMMAND "${CMAKE_COMMAND}" -E copy "${STB_DIR}/LICENSE" "${JSMEDIA_STAGE_DIR}/licenses/stb-license.txt"
	COMMAND "${CMAKE_COMMAND}" -E copy "${WGPU_DIR}/LICENSE.MIT" "${JSMEDIA_STAGE_DIR}/licenses/wgpu-native-license.txt"
	DEPENDS ${JSMEDIA_KIT}
	COMMENT "Staging the jsmedia plugin at ${JSMEDIA_STAGE_DIR}"
	VERBATIM)
add_dependencies(jsmedia JSMediaPlugin)
