# Read by VPX's build to add this plugin where VPX cannot load plugins when it runs (iOS, Android):
#   cmake -DVPX_EXTRA_STATIC_PLUGIN_DIRS=<this folder> ...

if(PLATFORM STREQUAL "android")
   set(JSMEDIA_PLUGIN_LIBRARY "${CMAKE_CURRENT_LIST_DIR}/libJSMediaPlugin.so")
   list(APPEND VPX_EXTRA_STATIC_PLUGIN_LIBS "${JSMEDIA_PLUGIN_LIBRARY}")
elseif(PLATFORM STREQUAL "ios" OR PLATFORM STREQUAL "ios-simulator")
   set(JSMEDIA_PLUGIN_LIBRARY "${CMAKE_CURRENT_LIST_DIR}/JSMediaPlugin.framework")
   list(APPEND VPX_EXTRA_STATIC_PLUGIN_LIBS "${JSMEDIA_PLUGIN_LIBRARY}/JSMediaPlugin")
else()
   message(FATAL_ERROR "The JS Media plugin is not available for ${PLATFORM} this way")
endif()
if(NOT EXISTS "${JSMEDIA_PLUGIN_LIBRARY}")
   message(FATAL_ERROR "${CMAKE_CURRENT_LIST_DIR} holds no JS Media plugin built for ${PLATFORM}")
endif()

list(APPEND VPX_EXTRA_STATIC_PLUGINS JSMedia)
list(APPEND VPX_EXTRA_STATIC_PLUGIN_RUNTIME_FILES "${JSMEDIA_PLUGIN_LIBRARY}")
list(APPEND VPX_EXTRA_STATIC_PLUGIN_ASSETS "jsmedia=${CMAKE_CURRENT_LIST_DIR}/assets")
