#!/bin/bash

set -e

source ./platforms/config.sh

echo "Building external libraries..."
echo "  VPINBALL_SHA: ${VPINBALL_SHA}"
echo "  QUICKJS_SHA: ${QUICKJS_SHA}"
echo "  STB_SHA: ${STB_SHA}"
echo "  WGPU_VERSION: ${WGPU_VERSION}"
echo ""

mkdir -p "external/ios-simulator-arm64/${BUILD_TYPE}"
cd "external/ios-simulator-arm64/${BUILD_TYPE}"

#
# VPX plugin SDK headers
#

if [ -n "${VPINBALL_SOURCE_DIR}" ]; then
   echo "Using local vpinball source: ${VPINBALL_SOURCE_DIR} (unpinned)"
   VPINBALL_PLUGINS="${VPINBALL_SOURCE_DIR}/plugins/plugins"
else
   VPINBALL_FOUND_SHA="$([ -f vpinball/cache.txt ] && cat vpinball/cache.txt || echo "")"

   if [ "${VPINBALL_SHA}" != "${VPINBALL_FOUND_SHA}" ]; then
      echo "Downloading vpinball plugin SDK. Expected: ${VPINBALL_SHA}, Found: ${VPINBALL_FOUND_SHA}"

      rm -rf vpinball
      mkdir vpinball
      cd vpinball
      curl -sfL https://github.com/vpinball/vpinball/archive/${VPINBALL_SHA}.tar.gz -o vpinball-${VPINBALL_SHA}.tar.gz
      tar xzf vpinball-${VPINBALL_SHA}.tar.gz "vpinball-${VPINBALL_SHA}/plugins/plugins"
      rm vpinball-${VPINBALL_SHA}.tar.gz
      echo "${VPINBALL_SHA}" > cache.txt
      cd ..
   fi
   VPINBALL_PLUGINS="vpinball/vpinball-${VPINBALL_SHA}/plugins/plugins"
fi

rm -rf ../../../third-party/include/plugins
mkdir -p ../../../third-party/include/plugins
cp "${VPINBALL_PLUGINS}"/*.h ../../../third-party/include/plugins/

#
# quickjs-ng
#

QUICKJS_FOUND_SHA="$([ -f quickjs/cache.txt ] && cat quickjs/cache.txt || echo "")"

if [ "${QUICKJS_SHA}" != "${QUICKJS_FOUND_SHA}" ]; then
   echo "Downloading QuickJS. Expected: ${QUICKJS_SHA}, Found: ${QUICKJS_FOUND_SHA}"

   rm -rf quickjs
   mkdir quickjs
   cd quickjs
   curl -sfL https://github.com/quickjs-ng/quickjs/archive/${QUICKJS_SHA}.tar.gz -o quickjs-${QUICKJS_SHA}.tar.gz
   tar xzf quickjs-${QUICKJS_SHA}.tar.gz
   rm quickjs-${QUICKJS_SHA}.tar.gz
   mv quickjs-${QUICKJS_SHA} quickjs
   echo "${QUICKJS_SHA}" > cache.txt
   cd ..
fi

#
# stb
#

STB_FOUND_SHA="$([ -f stb/cache.txt ] && cat stb/cache.txt || echo "")"

if [ "${STB_SHA}" != "${STB_FOUND_SHA}" ]; then
   echo "Downloading stb. Expected: ${STB_SHA}, Found: ${STB_FOUND_SHA}"

   rm -rf stb
   mkdir stb
   cd stb
   curl -sfL https://github.com/nothings/stb/archive/${STB_SHA}.tar.gz -o stb-${STB_SHA}.tar.gz
   tar xzf stb-${STB_SHA}.tar.gz
   rm stb-${STB_SHA}.tar.gz
   mv stb-${STB_SHA} stb
   echo "${STB_SHA}" > cache.txt
   cd ..
fi

#
# wgpu-native
#

WGPU_FOUND_VERSION="$([ -f wgpu/cache.txt ] && cat wgpu/cache.txt || echo "")"

if [ "${WGPU_VERSION}" != "${WGPU_FOUND_VERSION}" ] || [ ! -f wgpu/LICENSE.MIT ]; then
   echo "Downloading wgpu-native. Expected: ${WGPU_VERSION}, Found: ${WGPU_FOUND_VERSION}"

   rm -rf wgpu
   mkdir wgpu
   cd wgpu
   curl -sfL https://github.com/gfx-rs/wgpu-native/releases/download/${WGPU_VERSION}/wgpu-ios-aarch64-simulator-release.zip -o wgpu-ios-aarch64-simulator-release.zip
   unzip -q wgpu-ios-aarch64-simulator-release.zip
   rm -f wgpu-ios-aarch64-simulator-release.zip lib/*.dylib lib/*.so lib/*.dll
   curl -sfL https://raw.githubusercontent.com/gfx-rs/wgpu-native/${WGPU_VERSION}/LICENSE.MIT -o LICENSE.MIT
   echo "${WGPU_VERSION}" > cache.txt
   cd ..
fi

#
# PixiJS and pixi-filters, shipped with the plugin for media controllers to import
#

PIXI_FOUND_VERSION="$([ -f pixi/cache.txt ] && cat pixi/cache.txt || echo "")"

if [ "${PIXI_VERSION}-${PIXI_FILTERS_VERSION}" != "${PIXI_FOUND_VERSION}" ]; then
   echo "Downloading PixiJS. Expected: ${PIXI_VERSION}-${PIXI_FILTERS_VERSION}, Found: ${PIXI_FOUND_VERSION}"

   rm -rf pixi
   mkdir pixi
   cd pixi
   curl -sfL https://registry.npmjs.org/pixi.js/-/pixi.js-${PIXI_VERSION}.tgz -o pixi.tgz
   tar xzf pixi.tgz package/dist/pixi.min.mjs package/LICENSE
   mv package/dist/pixi.min.mjs pixi.js
   mv package/LICENSE pixi-license.txt
   rm -rf package pixi.tgz
   curl -sfL https://registry.npmjs.org/pixi-filters/-/pixi-filters-${PIXI_FILTERS_VERSION}.tgz -o pixi-filters.tgz
   tar xzf pixi-filters.tgz package/dist/pixi-filters.mjs package/LICENSE
   mv package/dist/pixi-filters.mjs pixi-filters.js
   mv package/LICENSE pixi-filters-license.txt
   rm -rf package pixi-filters.tgz
   echo "${PIXI_VERSION}-${PIXI_FILTERS_VERSION}" > cache.txt
   cd ..
fi
