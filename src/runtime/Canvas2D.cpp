// license:GPLv3+

#include "Canvas2D.h"
#include "Fonts.h"
#include "Runtime.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{

JSClassID gSurfaceClass = 0;

struct Matrix
{
   float a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;

   void Apply(float x, float y, float& ox, float& oy) const
   {
      ox = a * x + c * y + e;
      oy = b * x + d * y + f;
   }
   bool Invert(Matrix& out) const
   {
      const float det = a * d - b * c;
      if (std::fabs(det) < 1e-12f)
         return false;
      const float id = 1.f / det;
      out.a = d * id;
      out.b = -b * id;
      out.c = -c * id;
      out.d = a * id;
      out.e = (c * f - d * e) * id;
      out.f = (b * e - a * f) * id;
      return true;
   }
   float Scale() const
   {
      const float s = std::sqrt(std::fabs(a * d - b * c));
      return s > 0 ? s : 1.f;
   }
};

Matrix ReadMatrix(JSContext* ctx, JSValueConst v)
{
   Matrix m;
   if (!JS_IsObject(v))
      return m;
   float* fields[6] = { &m.a, &m.b, &m.c, &m.d, &m.e, &m.f };
   for (uint32_t i = 0; i < 6; i++)
      *fields[i] = static_cast<float>(ToNumber(ctx, JS_GetPropertyUint32(ctx, v, i), i == 0 || i == 3 ? 1 : 0));
   return m;
}

std::vector<float> ReadFloats(JSContext* ctx, JSValueConst v)
{
   std::vector<float> out;
   uint8_t* data;
   size_t size;
   if (GetBytes(ctx, v, data, size))
   {
      out.resize(size / sizeof(float));
      memcpy(out.data(), data, out.size() * sizeof(float));
   }
   return out;
}

struct Paint
{
   int type = 0;
   float color[4] = { 0, 0, 0, 1 };
   float g[6] = {};
   float lut[256][4] = {};
   Matrix inv;
   bool invertible = true;

   void Load(JSContext* ctx, JSValueConst v, const Matrix& m, float alpha)
   {
      const std::vector<float> p = ReadFloats(ctx, v);
      type = p.empty() ? 0 : static_cast<int>(p[0]);
      if (type == 0)
      {
         const float a = (p.size() >= 5 ? p[4] : 1.f) * alpha;
         color[0] = (p.size() >= 5 ? p[1] : 0.f) * a;
         color[1] = (p.size() >= 5 ? p[2] : 0.f) * a;
         color[2] = (p.size() >= 5 ? p[3] : 0.f) * a;
         color[3] = a;
         return;
      }
      const size_t head = type == 1 ? 5 : 7;
      for (size_t i = 1; i < head && i < p.size(); i++)
         g[i - 1] = p[i];
      invertible = m.Invert(inv);
      const int n = p.size() > head ? static_cast<int>(p[head]) : 0;
      std::vector<std::array<float, 5>> stops;
      for (int i = 0; i < n && head + 1 + i * 5 + 4 < p.size(); i++)
      {
         const float* s = &p[head + 1 + i * 5];
         stops.push_back({ s[0], s[1], s[2], s[3], s[4] });
      }
      for (int i = 0; i < 256; i++)
      {
         const float t = i / 255.f;
         float c[4] = { 0, 0, 0, 0 };
         if (!stops.empty())
         {
            if (t <= stops.front()[0])
               memcpy(c, &stops.front()[1], sizeof(c));
            else if (t >= stops.back()[0])
               memcpy(c, &stops.back()[1], sizeof(c));
            else
            {
               for (size_t k = 1; k < stops.size(); k++)
               {
                  if (t <= stops[k][0])
                  {
                     const auto& s0 = stops[k - 1];
                     const auto& s1 = stops[k];
                     const float span = s1[0] - s0[0];
                     const float u = span > 0 ? (t - s0[0]) / span : 1.f;
                     for (int ch = 0; ch < 3; ch++)
                        c[ch] = (s0[1 + ch] * s0[4]) * (1 - u) + (s1[1 + ch] * s1[4]) * u;
                     c[3] = s0[4] * (1 - u) + s1[4] * u;
                     if (c[3] > 0)
                        for (int ch = 0; ch < 3; ch++)
                           c[ch] /= c[3];
                     break;
                  }
               }
            }
         }
         const float a = c[3] * alpha;
         lut[i][0] = c[0] * a;
         lut[i][1] = c[1] * a;
         lut[i][2] = c[2] * a;
         lut[i][3] = a;
      }
   }

   const float* At(float px, float py) const
   {
      if (type == 0)
         return color;
      if (!invertible)
         return lut[0];
      float x, y;
      inv.Apply(px + 0.5f, py + 0.5f, x, y);
      float t;
      if (type == 1)
      {
         const float dx = g[2] - g[0], dy = g[3] - g[1];
         const float len = dx * dx + dy * dy;
         t = len > 0 ? ((x - g[0]) * dx + (y - g[1]) * dy) / len : 0.f;
      }
      else
      {
         const float cdx = g[3] - g[0], cdy = g[4] - g[1], dr = g[5] - g[2];
         const float pdx = x - g[0], pdy = y - g[1];
         const float a = cdx * cdx + cdy * cdy - dr * dr;
         const float b = pdx * cdx + pdy * cdy + g[2] * dr;
         const float c = pdx * pdx + pdy * pdy - g[2] * g[2];
         if (std::fabs(a) < 1e-6f)
            t = b != 0 ? c / (2 * b) : 0.f;
         else
         {
            const float disc = b * b - a * c;
            if (disc < 0)
               return lut[0];
            const float sq = std::sqrt(disc);
            t = (b + sq) / a;
            if (g[2] + t * dr < 0)
               t = (b - sq) / a;
         }
      }
      const int i = static_cast<int>(std::clamp(t, 0.f, 1.f) * 255.f + 0.5f);
      return lut[i];
   }
};

struct Mask
{
   int x0 = 0, y0 = 0, w = 0, h = 0;
   std::vector<float> cov;

   void Init(int x, int y, int width, int height)
   {
      x0 = x;
      y0 = y;
      w = std::max(0, width);
      h = std::max(0, height);
      cov.assign(static_cast<size_t>(w) * h, 0.f);
   }
};

class Rasterizer
{
public:
   void Begin(int x0, int y0, int w, int h)
   {
      m_x0 = x0;
      m_y0 = y0;
      m_w = std::max(0, w);
      m_h = std::max(0, h);
      m_stride = m_w + 2;
      m_acc.assign(static_cast<size_t>(m_stride) * m_h, 0.f);
   }

   void Line(float ax, float ay, float bx, float by)
   {
      ax -= m_x0;
      bx -= m_x0;
      ay -= m_y0;
      by -= m_y0;
      if (ay == by || m_w == 0 || m_h == 0)
         return;
      float dir = 1.f;
      if (ay > by)
      {
         std::swap(ax, bx);
         std::swap(ay, by);
         dir = -1.f;
      }
      if (by <= 0 || ay >= m_h)
         return;
      const float dxdy = (bx - ax) / (by - ay);
      if (ay < 0)
      {
         ax -= ay * dxdy;
         ay = 0;
      }
      if (by > m_h)
      {
         bx -= (by - m_h) * dxdy;
         by = static_cast<float>(m_h);
      }
      float x = ax;
      const int yStart = static_cast<int>(ay);
      const int yEnd = std::min(m_h, static_cast<int>(std::ceil(by)));
      for (int y = yStart; y < yEnd; y++)
      {
         const float dy = std::min(static_cast<float>(y + 1), by) - std::max(static_cast<float>(y), ay);
         const float xnext = x + dxdy * dy;
         const float d = dy * dir;
         float x0 = std::clamp(std::min(x, xnext), 0.f, static_cast<float>(m_w));
         float x1 = std::clamp(std::max(x, xnext), 0.f, static_cast<float>(m_w));
         float* row = &m_acc[static_cast<size_t>(y) * m_stride];
         const float x0floor = std::floor(x0);
         const int x0i = static_cast<int>(x0floor);
         const float x1ceil = std::ceil(x1);
         const int x1i = static_cast<int>(x1ceil);
         if (x1i <= x0i + 1)
         {
            const float xmf = 0.5f * (x0 + x1) - x0floor;
            row[x0i] += d - d * xmf;
            row[x0i + 1] += d * xmf;
         }
         else
         {
            const float s = 1.f / (x1 - x0);
            const float x0f = x0 - x0floor;
            const float a0 = 0.5f * s * (1.f - x0f) * (1.f - x0f);
            const float x1f = x1 - x1ceil + 1.f;
            const float am = 0.5f * s * x1f * x1f;
            row[x0i] += d * a0;
            if (x1i == x0i + 2)
               row[x0i + 1] += d * (1.f - a0 - am);
            else
            {
               const float a1 = s * (1.5f - x0f);
               row[x0i + 1] += d * (a1 - a0);
               for (int xi = x0i + 2; xi < x1i - 1; xi++)
                  row[xi] += d * s;
               const float a2 = a1 + (x1i - x0i - 3) * s;
               row[x1i - 1] += d * (1.f - a2 - am);
            }
            row[x1i] += d * am;
         }
         x = xnext;
      }
   }

   void Resolve(Mask& mask, bool evenOdd) const
   {
      mask.Init(m_x0, m_y0, m_w, m_h);
      for (int y = 0; y < m_h; y++)
      {
         const float* row = &m_acc[static_cast<size_t>(y) * m_stride];
         float* out = &mask.cov[static_cast<size_t>(y) * m_w];
         float sum = 0;
         for (int x = 0; x < m_w; x++)
         {
            sum += row[x];
            float c = std::fabs(sum);
            if (evenOdd)
            {
               c = std::fmod(c, 2.f);
               if (c > 1.f)
                  c = 2.f - c;
            }
            out[x] = c < 0.002f ? 0.f : std::min(1.f, c);
         }
      }
   }

   void Polygons(const std::vector<std::vector<float>>& polys)
   {
      for (const auto& p : polys)
      {
         const size_t n = p.size() / 2;
         for (size_t i = 0; i < n; i++)
         {
            const size_t j = (i + 1) % n;
            Line(p[i * 2], p[i * 2 + 1], p[j * 2], p[j * 2 + 1]);
         }
      }
   }

private:
   int m_x0 = 0, m_y0 = 0, m_w = 0, m_h = 0, m_stride = 0;
   std::vector<float> m_acc;
};

struct Shadow
{
   bool active = false;
   float color[4] = {};
   float blur = 0, dx = 0, dy = 0;

   void Load(JSContext* ctx, JSValueConst v, float alpha)
   {
      const std::vector<float> p = ReadFloats(ctx, v);
      active = p.size() >= 7;
      if (!active)
         return;
      const float a = p[3] * alpha;
      color[0] = p[0] * a;
      color[1] = p[1] * a;
      color[2] = p[2] * a;
      color[3] = a;
      blur = p[4];
      dx = p[5];
      dy = p[6];
   }
   int Pad() const { return active ? static_cast<int>(std::ceil(blur * 1.5f + std::fabs(dx) + std::fabs(dy))) + 2 : 0; }
};

Surface* GetSurfaceArg(JSContext* ctx, JSValueConst v)
{
   return static_cast<Surface*>(JS_GetOpaque(v, gSurfaceClass));
}

void BoxBlur(std::vector<float>& data, int w, int h, int radius)
{
   if (radius <= 0)
      return;
   std::vector<float> tmp(data.size());
   const float inv = 1.f / (2 * radius + 1);
   for (int y = 0; y < h; y++)
   {
      const float* src = &data[static_cast<size_t>(y) * w];
      float* dst = &tmp[static_cast<size_t>(y) * w];
      float sum = 0;
      for (int x = -radius; x <= radius; x++)
         sum += (x >= 0 && x < w) ? src[x] : 0.f;
      for (int x = 0; x < w; x++)
      {
         dst[x] = sum * inv;
         const int add = x + radius + 1, sub = x - radius;
         sum += (add < w ? src[add] : 0.f) - (sub >= 0 ? src[sub] : 0.f);
      }
   }
   for (int x = 0; x < w; x++)
   {
      float sum = 0;
      for (int y = -radius; y <= radius; y++)
         sum += (y >= 0 && y < h) ? tmp[static_cast<size_t>(y) * w + x] : 0.f;
      for (int y = 0; y < h; y++)
      {
         data[static_cast<size_t>(y) * w + x] = sum * inv;
         const int add = y + radius + 1, sub = y - radius;
         sum += (add < h ? tmp[static_cast<size_t>(add) * w + x] : 0.f) - (sub >= 0 ? tmp[static_cast<size_t>(sub) * w + x] : 0.f);
      }
   }
}

inline void Blend(uint8_t* d, const float* s, float cov, int comp)
{
   const float sr = s[0] * cov, sg = s[1] * cov, sb = s[2] * cov, sa = s[3] * cov;
   float dr = d[0] / 255.f, dg = d[1] / 255.f, db = d[2] / 255.f, da = d[3] / 255.f;
   switch (comp)
   {
   case 1:
      dr = dr * (1 - cov) + sr;
      dg = dg * (1 - cov) + sg;
      db = db * (1 - cov) + sb;
      da = da * (1 - cov) + sa;
      break;
   case 2:
      dr *= 1 - sa;
      dg *= 1 - sa;
      db *= 1 - sa;
      da *= 1 - sa;
      break;
   case 3:
      dr = std::min(1.f, dr + sr);
      dg = std::min(1.f, dg + sg);
      db = std::min(1.f, db + sb);
      da = std::min(1.f, da + sa);
      break;
   case 4:
      dr *= sa + (1 - cov);
      dg *= sa + (1 - cov);
      db *= sa + (1 - cov);
      da *= sa + (1 - cov);
      break;
   case 5:
      dr += sr * (1 - da);
      dg += sg * (1 - da);
      db += sb * (1 - da);
      da += sa * (1 - da);
      break;
   default:
      dr = sr + dr * (1 - sa);
      dg = sg + dg * (1 - sa);
      db = sb + db * (1 - sa);
      da = sa + da * (1 - sa);
      break;
   }
   d[0] = static_cast<uint8_t>(std::clamp(dr, 0.f, 1.f) * 255.f + 0.5f);
   d[1] = static_cast<uint8_t>(std::clamp(dg, 0.f, 1.f) * 255.f + 0.5f);
   d[2] = static_cast<uint8_t>(std::clamp(db, 0.f, 1.f) * 255.f + 0.5f);
   d[3] = static_cast<uint8_t>(std::clamp(da, 0.f, 1.f) * 255.f + 0.5f);
}

void CompositeMask(Surface& s, const Mask& m, int ox, int oy, const Paint* paint, const float* solid, int comp)
{
   for (int y = 0; y < m.h; y++)
   {
      const int sy = m.y0 + oy + y;
      if (sy < 0 || sy >= s.height)
         continue;
      const float* row = &m.cov[static_cast<size_t>(y) * m.w];
      for (int x = 0; x < m.w; x++)
      {
         const float c = row[x];
         if (c <= 0.f && comp != 4)
            continue;
         const int sx = m.x0 + ox + x;
         if (sx < 0 || sx >= s.width)
            continue;
         const float* color = paint ? paint->At(static_cast<float>(sx), static_cast<float>(sy)) : solid;
         Blend(&s.pixels[(static_cast<size_t>(sy) * s.width + sx) * 4], color, c, comp);
      }
   }
}

void DrawShadow(Surface& s, const Mask& shape, const Shadow& shadow)
{
   if (!shadow.active)
      return;
   const int radius = static_cast<int>(std::round(shadow.blur / 2.f));
   const int pad = radius * 3;
   Mask m;
   m.Init(shape.x0 - pad, shape.y0 - pad, shape.w + pad * 2, shape.h + pad * 2);
   for (int y = 0; y < shape.h; y++)
      memcpy(&m.cov[static_cast<size_t>(y + pad) * m.w + pad], &shape.cov[static_cast<size_t>(y) * shape.w], sizeof(float) * shape.w);
   for (int i = 0; i < 3; i++)
      BoxBlur(m.cov, m.w, m.h, std::max(1, radius / 2));
   CompositeMask(s, m, static_cast<int>(std::round(shadow.dx)), static_cast<int>(std::round(shadow.dy)), nullptr, shadow.color, 0);
}

struct Bounds
{
   float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
   void Add(float x, float y)
   {
      x0 = std::min(x0, x);
      y0 = std::min(y0, y);
      x1 = std::max(x1, x);
      y1 = std::max(y1, y);
   }
   bool Clip(const Surface& s, int pad, int& ix, int& iy, int& iw, int& ih) const
   {
      if (x1 < x0)
         return false;
      ix = std::max(-pad, static_cast<int>(std::floor(x0)) - 1);
      iy = std::max(-pad, static_cast<int>(std::floor(y0)) - 1);
      const int ex = std::min(s.width + pad, static_cast<int>(std::ceil(x1)) + 1);
      const int ey = std::min(s.height + pad, static_cast<int>(std::ceil(y1)) + 1);
      iw = ex - ix;
      ih = ey - iy;
      return iw > 0 && ih > 0;
   }
};

void FillPolygons(Surface& s, const std::vector<std::vector<float>>& polys, bool evenOdd, const Paint& paint, int comp, const Shadow& shadow)
{
   Bounds b;
   for (const auto& p : polys)
      for (size_t i = 0; i + 1 < p.size(); i += 2)
         b.Add(p[i], p[i + 1]);
   int ix, iy, iw, ih;
   if (!b.Clip(s, shadow.Pad(), ix, iy, iw, ih))
      return;
   Rasterizer r;
   r.Begin(ix, iy, iw, ih);
   r.Polygons(polys);
   Mask m;
   r.Resolve(m, evenOdd);
   DrawShadow(s, m, shadow);
   CompositeMask(s, m, 0, 0, &paint, nullptr, comp);
}

constexpr int kMaxSurfaceSide = 16384;
constexpr size_t kMaxSurfacePixels = static_cast<size_t>(1) << 26;

void Allocate(JSContext* ctx, Surface& s, double width, double height)
{
   s.width = width > 0 ? static_cast<int>(std::min(width, static_cast<double>(kMaxSurfaceSide))) : 0;
   s.height = height > 0 ? static_cast<int>(std::min(height, static_cast<double>(kMaxSurfaceSide))) : 0;
   if (static_cast<size_t>(s.width) * s.height > kMaxSurfacePixels)
   {
      GetRuntime(ctx)->Log(JSRT_LOG_WARN, "Canvas 2D: a " + std::to_string(s.width) + "x" + std::to_string(s.height) + " canvas is too large, it is left empty");
      s.width = s.height = 0;
   }
   s.pixels.assign(static_cast<size_t>(s.width) * s.height * 4, 0);
}

JSValue Surface_Create(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   auto* s = new Surface();
   Allocate(ctx, *s, argc > 0 ? ToNumber(ctx, argv[0]) : 0, argc > 1 ? ToNumber(ctx, argv[1]) : 0);
   JSValue obj = JS_NewObjectClass(ctx, static_cast<int>(gSurfaceClass));
   JS_SetOpaque(obj, s);
   return obj;
}

JSValue Surface_Resize(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 2 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s)
      return JS_UNDEFINED;
   Allocate(ctx, *s, ToNumber(ctx, argv[1]), ToNumber(ctx, argv[2]));
   s->version++;
   return JS_UNDEFINED;
}

JSValue Surface_Clear(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 0 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (s)
   {
      std::fill(s->pixels.begin(), s->pixels.end(), 0);
      s->version++;
   }
   return JS_UNDEFINED;
}

std::vector<std::vector<float>> RectPolygon(const Matrix& m, float x, float y, float w, float h)
{
   std::vector<float> p(8);
   m.Apply(x, y, p[0], p[1]);
   m.Apply(x + w, y, p[2], p[3]);
   m.Apply(x + w, y + h, p[4], p[5]);
   m.Apply(x, y + h, p[6], p[7]);
   return { p };
}

JSValue Surface_ClearRect(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 5 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s)
      return JS_UNDEFINED;
   const Matrix m = ReadMatrix(ctx, argv[5]);
   const float x = static_cast<float>(ToNumber(ctx, argv[1])), y = static_cast<float>(ToNumber(ctx, argv[2]));
   const float w = static_cast<float>(ToNumber(ctx, argv[3])), h = static_cast<float>(ToNumber(ctx, argv[4]));
   if (m.b == 0 && m.c == 0)
   {
      float ax, ay, bx, by;
      m.Apply(x, y, ax, ay);
      m.Apply(x + w, y + h, bx, by);
      const int x0 = std::max(0, static_cast<int>(std::round(std::min(ax, bx))));
      const int x1 = std::min(s->width, static_cast<int>(std::round(std::max(ax, bx))));
      const int y0 = std::max(0, static_cast<int>(std::round(std::min(ay, by))));
      const int y1 = std::min(s->height, static_cast<int>(std::round(std::max(ay, by))));
      for (int yy = y0; yy < y1; yy++)
         if (x1 > x0)
            memset(&s->pixels[(static_cast<size_t>(yy) * s->width + x0) * 4], 0, static_cast<size_t>(x1 - x0) * 4);
   }
   else
   {
      Paint p;
      p.color[0] = p.color[1] = p.color[2] = 0;
      p.color[3] = 1;
      FillPolygons(*s, RectPolygon(m, x, y, w, h), false, p, 2, Shadow());
   }
   s->version++;
   return JS_UNDEFINED;
}

JSValue Surface_FillRect(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 9 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s)
      return JS_UNDEFINED;
   const Matrix m = ReadMatrix(ctx, argv[5]);
   const float alpha = static_cast<float>(ToNumber(ctx, argv[7], 1));
   Paint paint;
   paint.Load(ctx, argv[6], m, alpha);
   Shadow shadow;
   shadow.Load(ctx, argv[9], alpha);
   FillPolygons(*s, RectPolygon(m, static_cast<float>(ToNumber(ctx, argv[1])), static_cast<float>(ToNumber(ctx, argv[2])), static_cast<float>(ToNumber(ctx, argv[3])), static_cast<float>(ToNumber(ctx, argv[4]))),
      false, paint, static_cast<int>(ToNumber(ctx, argv[8])), shadow);
   s->version++;
   return JS_UNDEFINED;
}

JSValue Surface_FillPath(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 8 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s)
      return JS_UNDEFINED;
   const std::vector<float> pts = ReadFloats(ctx, argv[1]);
   uint8_t* countBytes;
   size_t countSize;
   if (!GetBytes(ctx, argv[2], countBytes, countSize))
      return JS_UNDEFINED;
   const int32_t* counts = reinterpret_cast<const int32_t*>(countBytes);
   std::vector<std::vector<float>> polys;
   size_t o = 0;
   for (size_t i = 0; i < countSize / 4; i++)
   {
      const size_t n = static_cast<size_t>(counts[i]) * 2;
      if (o + n > pts.size())
         break;
      polys.emplace_back(pts.begin() + o, pts.begin() + o + n);
      o += n;
   }
   const Matrix m = ReadMatrix(ctx, argv[3]);
   const float alpha = static_cast<float>(ToNumber(ctx, argv[5], 1));
   Paint paint;
   paint.Load(ctx, argv[4], m, alpha);
   Shadow shadow;
   shadow.Load(ctx, argv[7], alpha);
   FillPolygons(*s, polys, argc > 8 && JS_ToBool(ctx, argv[8]) > 0, paint, static_cast<int>(ToNumber(ctx, argv[6])), shadow);
   s->version++;
   return JS_UNDEFINED;
}

void GlyphOutline(const GlyphRef& g, const Matrix& m, float penX, float baseY, std::vector<std::vector<float>>& polys, Bounds& b)
{
   stbtt_vertex* verts = nullptr;
   const int n = stbtt_GetGlyphShape(&g.face->info, g.glyph, &verts);
   std::vector<float>* cur = nullptr;
   float lx = 0, ly = 0;
   const float sc = g.scale * m.Scale();
   auto emit = [&](float fx, float fy) {
      float x, y;
      m.Apply(penX + fx * g.scale, baseY - fy * g.scale, x, y);
      cur->push_back(x);
      cur->push_back(y);
      b.Add(x, y);
   };
   for (int i = 0; i < n; i++)
   {
      const stbtt_vertex& v = verts[i];
      if (v.type == STBTT_vmove)
      {
         polys.emplace_back();
         cur = &polys.back();
         emit(v.x, v.y);
      }
      else if (!cur)
         continue;
      else if (v.type == STBTT_vline)
         emit(v.x, v.y);
      else if (v.type == STBTT_vcurve)
      {
         const float len = (std::fabs(v.cx - lx) + std::fabs(v.cy - ly) + std::fabs(v.x - v.cx) + std::fabs(v.y - v.cy)) * sc;
         const int steps = std::clamp(static_cast<int>(len / 3.f), 2, 24);
         for (int k = 1; k <= steps; k++)
         {
            const float t = static_cast<float>(k) / steps, u = 1 - t;
            emit(u * u * lx + 2 * u * t * v.cx + t * t * v.x, u * u * ly + 2 * u * t * v.cy + t * t * v.y);
         }
      }
      else if (v.type == STBTT_vcubic)
      {
         const float len = (std::fabs(v.cx - lx) + std::fabs(v.cy - ly) + std::fabs(v.cx1 - v.cx) + std::fabs(v.cy1 - v.cy) + std::fabs(v.x - v.cx1) + std::fabs(v.y - v.cy1)) * sc;
         const int steps = std::clamp(static_cast<int>(len / 3.f), 2, 32);
         for (int k = 1; k <= steps; k++)
         {
            const float t = static_cast<float>(k) / steps, u = 1 - t;
            emit(u * u * u * lx + 3 * u * u * t * v.cx + 3 * u * t * t * v.cx1 + t * t * t * v.x, u * u * u * ly + 3 * u * u * t * v.cy + 3 * u * t * t * v.cy1 + t * t * t * v.y);
         }
      }
      lx = v.x;
      ly = v.y;
   }
   stbtt_FreeShape(&g.face->info, verts);
}

void Edt1D(const float* f, int n, int stride, float* out, std::vector<int>& v, std::vector<float>& z)
{
   int k = 0;
   v[0] = 0;
   z[0] = -1e20f;
   z[1] = 1e20f;
   for (int q = 1; q < n; q++)
   {
      const float fq = f[q * stride] + static_cast<float>(q) * q;
      float sv = (fq - (f[v[k] * stride] + static_cast<float>(v[k]) * v[k])) / (2.f * q - 2.f * v[k]);
      while (sv <= z[k])
      {
         k--;
         sv = (fq - (f[v[k] * stride] + static_cast<float>(v[k]) * v[k])) / (2.f * q - 2.f * v[k]);
      }
      k++;
      v[k] = q;
      z[k] = sv;
      z[k + 1] = 1e20f;
   }
   k = 0;
   for (int q = 0; q < n; q++)
   {
      while (z[k + 1] < q)
         k++;
      const float d = static_cast<float>(q - v[k]);
      out[q] = d * d + f[v[k] * stride];
   }
}

void SquaredDistance(std::vector<float>& grid, int w, int h)
{
   const int n = std::max(w, h);
   std::vector<int> v(n + 1);
   std::vector<float> z(n + 2), tmp(n);
   for (int x = 0; x < w; x++)
   {
      Edt1D(&grid[x], h, w, tmp.data(), v, z);
      for (int y = 0; y < h; y++)
         grid[static_cast<size_t>(y) * w + x] = tmp[y];
   }
   for (int y = 0; y < h; y++)
   {
      float* row = &grid[static_cast<size_t>(y) * w];
      Edt1D(row, w, 1, tmp.data(), v, z);
      memcpy(row, tmp.data(), sizeof(float) * w);
   }
}

void StrokeFromFill(Mask& mask, float halfWidth)
{
   const size_t n = mask.cov.size();
   const float far = static_cast<float>(mask.w + mask.h) * static_cast<float>(mask.w + mask.h) + 1.f;
   std::vector<float> outside(n), inside(n);
   for (size_t i = 0; i < n; i++)
   {
      const bool in = mask.cov[i] >= 0.5f;
      outside[i] = in ? 0.f : far;
      inside[i] = in ? far : 0.f;
   }
   SquaredDistance(outside, mask.w, mask.h);
   SquaredDistance(inside, mask.w, mask.h);
   for (size_t i = 0; i < n; i++)
   {
      const float c = mask.cov[i];
      float dist;
      if (c > 0.004f && c < 0.996f)
         dist = std::fabs(0.5f - c);
      else
         dist = (c >= 0.5f ? std::sqrt(inside[i]) : std::sqrt(outside[i])) - 0.5f;
      mask.cov[i] = std::clamp(halfWidth - dist + 0.5f, 0.f, 1.f);
   }
}

JSValue Surface_Text(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 12 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s)
      return JS_UNDEFINED;
   const FontRegistry& fonts = *GetRuntime(ctx)->fonts;
   const std::vector<uint32_t> text = DecodeUtf8(ToStdString(ctx, argv[1]));
   const float x = static_cast<float>(ToNumber(ctx, argv[2])), y = static_cast<float>(ToNumber(ctx, argv[3]));
   const int fontId = static_cast<int>(ToNumber(ctx, argv[4], -1));
   const float size = static_cast<float>(ToNumber(ctx, argv[5], 10));
   const Matrix m = ReadMatrix(ctx, argv[6]);
   const float alpha = static_cast<float>(ToNumber(ctx, argv[8], 1));
   Paint paint;
   paint.Load(ctx, argv[7], m, alpha);
   const int comp = static_cast<int>(ToNumber(ctx, argv[9]));
   Shadow shadow;
   shadow.Load(ctx, argv[10], alpha);
   const float lineWidth = static_cast<float>(ToNumber(ctx, argv[11]));
   const float spacing = static_cast<float>(ToNumber(ctx, argv[12]));
   const float embolden = argc > 13 ? static_cast<float>(ToNumber(ctx, argv[13])) : 0.f;

   std::vector<std::pair<GlyphRef, float>> glyphs;
   LayoutText(fonts, fontId, size, text, spacing, x, [&](const GlyphRef& g, float at) { glyphs.emplace_back(g, at); });

   const float halfWidth = lineWidth > 0 ? lineWidth * m.Scale() / 2.f : 0.f;
   std::vector<std::vector<float>> polys;
   Bounds b;
   for (const auto& [g, gx] : glyphs)
      GlyphOutline(g, m, gx, y, polys, b);
   const float grow = halfWidth + embolden * m.Scale();
   if (grow > 0)
   {
      b.Add(b.x0 - grow - 2, b.y0 - grow - 2);
      b.Add(b.x1 + grow + 2, b.y1 + grow + 2);
   }
   int ix, iy, iw, ih;
   if (b.Clip(*s, shadow.Pad() + static_cast<int>(std::ceil(grow)) + 2, ix, iy, iw, ih))
   {
      Rasterizer r;
      r.Begin(ix, iy, iw, ih);
      r.Polygons(polys);
      Mask mask;
      r.Resolve(mask, false);
      if (embolden > 0)
      {
         Mask fill = mask;
         StrokeFromFill(mask, embolden * m.Scale());
         for (size_t i = 0; i < mask.cov.size(); i++)
            mask.cov[i] = std::max(mask.cov[i], fill.cov[i]);
      }
      if (halfWidth > 0)
         StrokeFromFill(mask, halfWidth + (embolden > 0 ? embolden * m.Scale() : 0.f));
      DrawShadow(*s, mask, shadow);
      CompositeMask(*s, mask, 0, 0, &paint, nullptr, comp);
   }
   s->version++;
   return JS_UNDEFINED;
}

inline void SampleBilinear(const uint8_t* src, int sw, int sh, bool premultiplied, float u, float v, float out[4])
{
   u -= 0.5f;
   v -= 0.5f;
   const int x0 = static_cast<int>(std::floor(u)), y0 = static_cast<int>(std::floor(v));
   const float fx = u - x0, fy = v - y0;
   out[0] = out[1] = out[2] = out[3] = 0;
   for (int k = 0; k < 4; k++)
   {
      const int x = std::clamp(x0 + (k & 1), 0, sw - 1);
      const int y = std::clamp(y0 + (k >> 1), 0, sh - 1);
      const float wgt = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy);
      const uint8_t* p = &src[(static_cast<size_t>(y) * sw + x) * 4];
      const float a = p[3] / 255.f;
      const float pm = premultiplied ? 1.f / 255.f : a / 255.f;
      out[0] += p[0] * pm * wgt;
      out[1] += p[1] * pm * wgt;
      out[2] += p[2] * pm * wgt;
      out[3] += a * wgt;
   }
}

JSValue Surface_DrawImage(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 17 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s)
      return JS_UNDEFINED;
   const uint8_t* src = nullptr;
   bool premultiplied = false;
   const Surface* srcSurface = GetSurfaceArg(ctx, argv[1]);
   int iw = static_cast<int>(ToNumber(ctx, argv[3])), ih = static_cast<int>(ToNumber(ctx, argv[4]));
   if (srcSurface)
   {
      src = srcSurface->pixels.data();
      premultiplied = true;
      iw = srcSurface->width;
      ih = srcSurface->height;
   }
   else
   {
      uint8_t* data;
      size_t size;
      if (!GetBytes(ctx, argv[2], data, size) || size < static_cast<size_t>(iw) * ih * 4)
         return JS_UNDEFINED;
      src = data;
   }
   if (!src || iw <= 0 || ih <= 0)
      return JS_UNDEFINED;
   float a[8];
   for (int i = 0; i < 8; i++)
      a[i] = static_cast<float>(ToNumber(ctx, argv[5 + i]));
   const float sx = a[0], sy = a[1], sw = a[2], sh = a[3], dx = a[4], dy = a[5], dw = a[6], dh = a[7];
   const Matrix m = ReadMatrix(ctx, argv[13]);
   const float alpha = static_cast<float>(ToNumber(ctx, argv[14], 1));
   const int comp = static_cast<int>(ToNumber(ctx, argv[15]));
   const bool smooth = JS_ToBool(ctx, argv[16]) > 0;
   Matrix inv;
   if (!m.Invert(inv) || dw == 0 || dh == 0)
      return JS_UNDEFINED;
   Bounds b;
   for (const auto& [px, py] : { std::pair { dx, dy }, std::pair { dx + dw, dy }, std::pair { dx, dy + dh }, std::pair { dx + dw, dy + dh } })
   {
      float ox, oy;
      m.Apply(px, py, ox, oy);
      b.Add(ox, oy);
   }
   int ix, iy, iw2, ih2;
   if (!b.Clip(*s, 0, ix, iy, iw2, ih2))
      return JS_UNDEFINED;
   const int xStart = std::max(0, ix), yStart = std::max(0, iy);
   const int xEnd = std::min(s->width, ix + iw2), yEnd = std::min(s->height, iy + ih2);
   const float minX = std::min(dx, dx + dw), maxX = std::max(dx, dx + dw), minY = std::min(dy, dy + dh), maxY = std::max(dy, dy + dh);
   for (int y = yStart; y < yEnd; y++)
   {
      for (int x = xStart; x < xEnd; x++)
      {
         float ux, uy;
         inv.Apply(x + 0.5f, y + 0.5f, ux, uy);
         if (ux < minX || ux >= maxX || uy < minY || uy >= maxY)
            continue;
         const float u = sx + (ux - dx) / dw * sw, v = sy + (uy - dy) / dh * sh;
         float c[4];
         if (smooth)
            SampleBilinear(src, iw, ih, premultiplied, u, v, c);
         else
         {
            const int px = std::clamp(static_cast<int>(u), 0, iw - 1), py = std::clamp(static_cast<int>(v), 0, ih - 1);
            const uint8_t* p = &src[(static_cast<size_t>(py) * iw + px) * 4];
            const float pa = p[3] / 255.f;
            const float pm = premultiplied ? 1.f / 255.f : pa / 255.f;
            c[0] = p[0] * pm;
            c[1] = p[1] * pm;
            c[2] = p[2] * pm;
            c[3] = pa;
         }
         for (float& ch : c)
            ch *= alpha;
         Blend(&s->pixels[(static_cast<size_t>(y) * s->width + x) * 4], c, 1.f, comp);
      }
   }
   s->version++;
   return JS_UNDEFINED;
}

JSValue Surface_GetImageData(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 4 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   const int x = argc > 4 ? static_cast<int>(ToNumber(ctx, argv[1])) : 0, y = argc > 4 ? static_cast<int>(ToNumber(ctx, argv[2])) : 0;
   const int w = argc > 4 ? std::max(0, static_cast<int>(ToNumber(ctx, argv[3]))) : 0, h = argc > 4 ? std::max(0, static_cast<int>(ToNumber(ctx, argv[4]))) : 0;
   std::vector<uint8_t> out(static_cast<size_t>(w) * h * 4, 0);
   if (s)
   {
      for (int yy = 0; yy < h; yy++)
      {
         const int sy = y + yy;
         if (sy < 0 || sy >= s->height)
            continue;
         for (int xx = 0; xx < w; xx++)
         {
            const int sx = x + xx;
            if (sx < 0 || sx >= s->width)
               continue;
            const uint8_t* p = &s->pixels[(static_cast<size_t>(sy) * s->width + sx) * 4];
            uint8_t* d = &out[(static_cast<size_t>(yy) * w + xx) * 4];
            const int a = p[3];
            if (a == 0)
               continue;
            d[0] = static_cast<uint8_t>(std::min(255, (p[0] * 255 + a / 2) / a));
            d[1] = static_cast<uint8_t>(std::min(255, (p[1] * 255 + a / 2) / a));
            d[2] = static_cast<uint8_t>(std::min(255, (p[2] * 255 + a / 2) / a));
            d[3] = static_cast<uint8_t>(a);
         }
      }
   }
   return JS_NewArrayBufferCopy(ctx, out.data(), out.size());
}

JSValue Surface_PutImageData(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 5 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   uint8_t* data;
   size_t size;
   if (!s || !GetBytes(ctx, argv[1], data, size))
      return JS_UNDEFINED;
   const int w = static_cast<int>(ToNumber(ctx, argv[2])), h = static_cast<int>(ToNumber(ctx, argv[3]));
   const int x = static_cast<int>(ToNumber(ctx, argv[4])), y = static_cast<int>(ToNumber(ctx, argv[5]));
   if (size < static_cast<size_t>(w) * h * 4)
      return JS_UNDEFINED;
   for (int yy = 0; yy < h; yy++)
   {
      const int dy = y + yy;
      if (dy < 0 || dy >= s->height)
         continue;
      for (int xx = 0; xx < w; xx++)
      {
         const int dx = x + xx;
         if (dx < 0 || dx >= s->width)
            continue;
         const uint8_t* p = &data[(static_cast<size_t>(yy) * w + xx) * 4];
         uint8_t* d = &s->pixels[(static_cast<size_t>(dy) * s->width + dx) * 4];
         d[0] = static_cast<uint8_t>((p[0] * p[3] + 127) / 255);
         d[1] = static_cast<uint8_t>((p[1] * p[3] + 127) / 255);
         d[2] = static_cast<uint8_t>((p[2] * p[3] + 127) / 255);
         d[3] = p[3];
      }
   }
   s->version++;
   return JS_UNDEFINED;
}

JSValue Surface_Present(JSContext* ctx, JSValueConst, int argc, JSValueConst* argv)
{
   Surface* s = argc > 0 ? GetSurfaceArg(ctx, argv[0]) : nullptr;
   if (!s || s->width <= 0 || s->height <= 0)
      return JS_UNDEFINED;
   Frame& f = GetRuntime(ctx)->PresentFrame(argc > 2 ? ToStdString(ctx, argv[2]) : "");
   f.width = static_cast<uint32_t>(s->width);
   f.height = static_cast<uint32_t>(s->height);
   f.stride = f.width * 4;
   f.pixels = s->pixels;
   if (argc > 1 && JS_ToBool(ctx, argv[1]) > 0)
      for (size_t i = 3; i < f.pixels.size(); i += 4)
         f.pixels[i] = 255;
   return JS_UNDEFINED;
}

void Surface_Finalizer(JSRuntime*, JSValue v)
{
   delete static_cast<Surface*>(JS_GetOpaque(v, gSurfaceClass));
}

}

const Surface* GetSurface(JSValueConst value)
{
   return static_cast<const Surface*>(JS_GetOpaque(value, gSurfaceClass));
}

void InitCanvas2D(JSContext* ctx, JSValueConst native)
{
   EnsureClass(JS_GetRuntime(ctx), gSurfaceClass, "Surface", Surface_Finalizer);
   static const JSCFunctionListEntry kFunctions[] = {
      JS_CFUNC_DEF("surfaceCreate", 2, Surface_Create),
      JS_CFUNC_DEF("surfaceResize", 3, Surface_Resize),
      JS_CFUNC_DEF("surfaceClear", 1, Surface_Clear),
      JS_CFUNC_DEF("surfaceClearRect", 6, Surface_ClearRect),
      JS_CFUNC_DEF("surfaceFillRect", 10, Surface_FillRect),
      JS_CFUNC_DEF("surfaceFillPath", 9, Surface_FillPath),
      JS_CFUNC_DEF("surfaceText", 14, Surface_Text),
      JS_CFUNC_DEF("surfaceDrawImage", 17, Surface_DrawImage),
      JS_CFUNC_DEF("surfaceGetImageData", 5, Surface_GetImageData),
      JS_CFUNC_DEF("surfacePutImageData", 6, Surface_PutImageData),
      JS_CFUNC_DEF("surfacePresent", 3, Surface_Present),
   };
   JS_SetPropertyFunctionList(ctx, native, kFunctions, sizeof(kFunctions) / sizeof(kFunctions[0]));
}
