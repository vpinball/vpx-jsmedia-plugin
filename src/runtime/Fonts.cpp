// license:GPLv3+

#include "Runtime.h"

#include "Fonts.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace
{

std::string Lower(std::string s)
{
   std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
   return s;
}

FontRegistry& Fonts(JSContext* ctx)
{
   return *GetRuntime(ctx)->fonts;
}

JSValue Native_FontLoad(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   uint8_t* data;
   size_t size;
   if (argc < 2 || !GetBytes(ctx, argv[1], data, size))
      return JS_FALSE;
   const int id = Fonts(ctx).Load(ToStdString(ctx, argv[0]), data, size, argc > 2 ? static_cast<int>(ToNumber(ctx, argv[2], 400)) : 400, argc > 3 && JS_ToBool(ctx, argv[3]) > 0);
   return JS_NewBool(ctx, id >= 0);
}

JSValue Native_FontFind(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   const FontRegistry& fonts = Fonts(ctx);
   const std::string list = argc > 0 ? Lower(ToStdString(ctx, argv[0])) : std::string();
   const int weight = argc > 1 ? static_cast<int>(ToNumber(ctx, argv[1], 400)) : 400;
   const bool italic = argc > 2 && JS_ToBool(ctx, argv[2]) > 0;
   size_t start = 0;
   while (start < list.size())
   {
      size_t end = list.find('\n', start);
      if (end == std::string::npos)
         end = list.size();
      const int best = fonts.Match(list.substr(start, end - start), weight, italic);
      if (best >= 0)
         return JS_NewInt32(ctx, best);
      start = end + 1;
   }
   if (fonts.defaultId < 0)
      return JS_NewInt32(ctx, -1);
   return JS_NewInt32(ctx, fonts.Match(fonts.faces[fonts.defaultId]->family, weight, italic));
}

JSValue Native_FontMetrics(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   const FontFace* f = Fonts(ctx).Get(argc > 0 ? static_cast<int>(ToNumber(ctx, argv[0], -1)) : -1);
   const float size = argc > 1 ? static_cast<float>(ToNumber(ctx, argv[1], 10)) : 10.f;
   JSValue result = JS_NewArray(ctx);
   float ascent = size * 0.8f, descent = size * 0.2f;
   if (f)
   {
      const float scale = stbtt_ScaleForMappingEmToPixels(&f->info, size);
      ascent = f->ascent * scale;
      descent = -f->descent * scale;
   }
   JS_SetPropertyUint32(ctx, result, 0, JS_NewFloat64(ctx, ascent));
   JS_SetPropertyUint32(ctx, result, 1, JS_NewFloat64(ctx, descent));
   JS_SetPropertyUint32(ctx, result, 2, JS_NewInt32(ctx, f ? f->weight : 400));
   JS_SetPropertyUint32(ctx, result, 3, JS_NewBool(ctx, f && f->italic));
   return result;
}

JSValue Native_FontMeasure(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   const FontRegistry& fonts = Fonts(ctx);
   const int id = argc > 0 ? static_cast<int>(ToNumber(ctx, argv[0], -1)) : -1;
   const float size = argc > 1 ? static_cast<float>(ToNumber(ctx, argv[1], 10)) : 10.f;
   const std::vector<uint32_t> text = DecodeUtf8(argc > 2 ? ToStdString(ctx, argv[2]) : std::string());
   const float spacing = argc > 3 ? static_cast<float>(ToNumber(ctx, argv[3], 0)) : 0.f;
   float left = 0, right = 0, top = 0, bottom = 0;
   bool any = false;
   const float pen = LayoutText(fonts, id, size, text, spacing, 0.f, [&](const GlyphRef& g, float at) {
      int x0, y0, x1, y1;
      if (!stbtt_GetGlyphBox(&g.face->info, g.glyph, &x0, &y0, &x1, &y1))
         return;
      const float gl = at + x0 * g.scale, gr = at + x1 * g.scale;
      left = any ? std::min(left, gl) : gl;
      right = any ? std::max(right, gr) : gr;
      top = any ? std::max(top, y1 * g.scale) : y1 * g.scale;
      bottom = any ? std::max(bottom, -y0 * g.scale) : -y0 * g.scale;
      any = true;
   });
   JSValue result = JS_NewArray(ctx);
   const float values[5] = { pen, left, right, top, bottom };
   for (uint32_t i = 0; i < 5; i++)
      JS_SetPropertyUint32(ctx, result, i, JS_NewFloat64(ctx, values[i]));
   return result;
}

}

int FontRegistry::Match(const std::string& family, int weight, bool italic) const
{
   int best = -1, bestScore = 0;
   for (size_t i = 0; i < faces.size(); i++)
   {
      const FontFace& f = *faces[i];
      if (f.family != family)
         continue;
      const int score = std::abs(f.weight - weight) + (f.italic != italic ? 1000 : 0);
      if (best < 0 || score < bestScore)
      {
         best = static_cast<int>(i);
         bestScore = score;
      }
   }
   return best;
}

const FontFace* FontRegistry::Get(int id) const
{
   if (id >= 0 && id < static_cast<int>(faces.size()))
      return faces[id].get();
   if (defaultId >= 0)
      return faces[defaultId].get();
   return nullptr;
}

int FontRegistry::Load(const std::string& family, const uint8_t* data, size_t size, int weight, bool italic)
{
   auto f = std::make_unique<FontFace>();
   f->family = Lower(family);
   f->weight = weight;
   f->italic = italic;
   f->data.assign(data, data + size);
   const int offset = stbtt_GetFontOffsetForIndex(f->data.data(), 0);
   if (offset < 0 || !stbtt_InitFont(&f->info, f->data.data(), offset))
      return -1;
   stbtt_GetFontVMetrics(&f->info, &f->ascent, &f->descent, nullptr);
   faces.push_back(std::move(f));
   return static_cast<int>(faces.size() - 1);
}

GlyphRef ResolveGlyph(const FontRegistry& fonts, int fontId, float size, uint32_t codepoint)
{
   const FontFace* face = fonts.Get(fontId);
   if (face)
   {
      const int glyph = stbtt_FindGlyphIndex(&face->info, static_cast<int>(codepoint));
      if (glyph || fonts.defaultId < 0 || face == fonts.faces[fonts.defaultId].get())
         return { face, glyph, stbtt_ScaleForMappingEmToPixels(&face->info, size) };
   }
   if (fonts.defaultId >= 0)
   {
      const FontFace* def = fonts.faces[fonts.defaultId].get();
      return { def, stbtt_FindGlyphIndex(&def->info, static_cast<int>(codepoint)), stbtt_ScaleForMappingEmToPixels(&def->info, size) };
   }
   return { nullptr, 0, 0 };
}

std::vector<uint32_t> DecodeUtf8(const std::string& text)
{
   std::vector<uint32_t> out;
   out.reserve(text.size());
   for (size_t i = 0; i < text.size();)
   {
      const unsigned char c = static_cast<unsigned char>(text[i]);
      uint32_t cp;
      int n;
      if (c < 0x80) { cp = c; n = 1; }
      else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; }
      else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; }
      else if ((c >> 3) == 30) { cp = c & 0x07; n = 4; }
      else { i++; continue; }
      if (i + n > text.size())
         break;
      for (int k = 1; k < n; k++)
         cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
      out.push_back(cp);
      i += n;
   }
   return out;
}

void InitFonts(JSContext* ctx, JSValueConst native, const char* defaultFont)
{
   jsrt* r = GetRuntime(ctx);
   r->fonts = std::make_unique<FontRegistry>();
   std::vector<std::string> candidates;
   if (defaultFont && *defaultFont)
      candidates.emplace_back(defaultFont);
   for (const char* p : { "/System/Library/Fonts/Supplemental/Arial.ttf", "/System/Library/Fonts/Helvetica.ttc", "/System/Library/Fonts/Core/Helvetica.ttc",
           "/System/Library/Fonts/CoreUI/SFUI.ttf", "/system/fonts/Roboto-Regular.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "C:\\Windows\\Fonts\\arial.ttf" })
      candidates.emplace_back(p);
   for (const std::string& path : candidates)
   {
      std::vector<uint8_t> data;
      if (!ReadFileBytes(path, data))
         continue;
      const int id = r->fonts->Load("sans-serif", data.data(), data.size(), 400, false);
      if (id >= 0)
      {
         r->fonts->defaultId = id;
         break;
      }
   }
   for (const char* p : { "/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "C:\\Windows\\Fonts\\arialbd.ttf" })
   {
      std::vector<uint8_t> data;
      if (r->fonts->defaultId >= 0 && ReadFileBytes(p, data) && r->fonts->Load("sans-serif", data.data(), data.size(), 700, false) >= 0)
         break;
   }
   if (r->fonts->defaultId < 0)
      r->Log(JSRT_LOG_WARN, "No default font found, text will not render until a FontFace is loaded");
   static const JSCFunctionListEntry kFunctions[] = {
      JS_CFUNC_DEF("fontLoad", 4, Native_FontLoad),
      JS_CFUNC_DEF("fontFind", 3, Native_FontFind),
      JS_CFUNC_DEF("fontMetrics", 2, Native_FontMetrics),
      JS_CFUNC_DEF("fontMeasure", 4, Native_FontMeasure),
   };
   JS_SetPropertyFunctionList(ctx, native, kFunctions, sizeof(kFunctions) / sizeof(kFunctions[0]));
}

void DestroyFonts(jsrt* r)
{
   r->fonts.reset();
}
