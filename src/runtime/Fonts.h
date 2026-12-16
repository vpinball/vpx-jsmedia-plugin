// license:GPLv3+

#pragma once

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include <memory>
#include <string>
#include <vector>

struct FontFace
{
   std::string family;
   int weight = 400;
   bool italic = false;
   std::vector<uint8_t> data;
   stbtt_fontinfo info {};
   int ascent = 0;
   int descent = 0;
};

struct FontRegistry
{
   std::vector<std::unique_ptr<FontFace>> faces;
   int defaultId = -1;

   const FontFace* Get(int id) const;
   int Match(const std::string& family, int weight, bool italic) const;
   int Load(const std::string& family, const uint8_t* data, size_t size, int weight, bool italic);
};

struct GlyphRef
{
   const FontFace* face;
   int glyph;
   float scale;
};

GlyphRef ResolveGlyph(const FontRegistry& fonts, int fontId, float size, uint32_t codepoint);
std::vector<uint32_t> DecodeUtf8(const std::string& text);

template <typename Fn> float LayoutText(const FontRegistry& fonts, int fontId, float size, const std::vector<uint32_t>& text, float spacing, float pen, Fn&& each)
{
   GlyphRef prev { nullptr, 0, 0 };
   for (uint32_t cp : text)
   {
      const GlyphRef g = ResolveGlyph(fonts, fontId, size, cp);
      if (!g.face)
         continue;
      if (prev.face == g.face)
         pen += stbtt_GetGlyphKernAdvance(&g.face->info, prev.glyph, g.glyph) * g.scale;
      each(g, pen);
      int advance, lsb;
      stbtt_GetGlyphHMetrics(&g.face->info, g.glyph, &advance, &lsb);
      pen += advance * g.scale + spacing;
      prev = g;
   }
   return pen;
}
