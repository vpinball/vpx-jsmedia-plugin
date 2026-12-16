// license:GPLv3+

#pragma once

#include "quickjs.h"

#include <array>
#include <cstdint>
#include <vector>

struct Surface
{
   int width = 0;
   int height = 0;
   uint64_t version = 0;
   std::vector<uint8_t> pixels;
};

const Surface* GetSurface(JSValueConst value);
