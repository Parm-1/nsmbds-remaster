#pragma once
#include "wii_surface.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sd::cave_wii {

// Pa1_chika numbers tiles across 32 columns. The original ground objects
// use 02/12/22 for the horizontal courses, 10/11 for the sides and 60/70
// for a rising slope. The other cells in a course are the drawn variations.
inline int tile(unsigned word, bool lower, unsigned above) {
  const int bank = lower ? 0xc0 : 0x100;
  const bool flipped = word & 1024;
  const int id = (word & 1023) - bank - int(flipped);
  if ((word >> 12) == 3 && id >= 0 && id <= 10)
    return 0x12 + id / 2;
  if (id >= 0x0c && id <= 0x12)
    return 0x10 + 0x10 * ((id - 0x0c) / 2) + int(flipped);
  if (id >= 0x18 && id <= 0x1e)
    return 0x02 + (id - 0x18) / 2;
  if (id >= 0x58 && id <= 0x5e)
    return 0x22 + (id - 0x58) / 2;
  switch (id) {
  case 0x14:
    return 0x00;
  case 0x16:
    return 0x01;
  case 0x54:
    return 0x50;
  case 0x56:
    return 0x51;
  case 0x40:
    if (above == (0x2000u + bank + 0x42))
      return 0x70;
    return 0x33;
  case 0x42:
    return flipped ? 0x61 : 0x60;
  case 0x82:
    if (above == (0x2400u + bank + 0x43))
      return 0x71;
    return 0x32;
  case 0x88:
    return 0x32;
  case 0xc0:
    return 0x43;
  case 0xc8:
    return 0x42;
  default:
    return -1;
  }
}

// The Wii paints the top facets with blue light. The DS uses a dark
// blue core, gray sides and warm highlights. Keep the Wii value ordering
// and a portion of its original chroma, with a fixed grade in world space.
inline QRgb grade(QRgb c, int id, int x, int y) {
  if (!qAlpha(c))
    return 0;
  c = qUnpremultiply(c);
  const float r = qRed(c), g = qGreen(c), b = qBlue(c);
  const bool fill = id >= 0x12 && id <= 0x17;
  const bool top = id < 8;
  const bool bottom = (id >= 0x22 && id <= 0x27) || id == 0x50 || id == 0x51;
  const bool side = ((id & 15) < 2 && id >= 0x10 && id <= 0x41);
  const bool ramp = id == 0x60 || id == 0x61 || id == 0x70 || id == 0x71;
  float v = .21f * r + .68f * g + .11f * b;
  auto unit = [](float k) { return std::clamp(k, 0.f, 1.f); };
  auto ch = [](float value) { return std::clamp(qRound(value), 0, 255); };
  if (top || ramp) {
    // Carry the light down the front face. The two halves of a ramp
    // measure depth from the same diagonal, in the same units as a flat.
    float depth = y;
    if (ramp)
      depth =
          .70710678f * (y + (id & 1 ? 23 - x : x) - 23 + (id >= 0x70 ? 24 : 0));
    float light = unit(1 - depth / 24);
    light *= light * (3 - 2 * light);
    // The Wii slope is in shade. Lift its narrow top bevel so a run
    // of steps and flats catches one continuous band of light.
    float bevel = ramp ? 58 * unit((8 - depth) / 5) : 0;
    float tone = 70 + .96f * (v - 76) + 52 * light + bevel;
    if (tone > 164)
      tone = 164 + 70 * (1 - std::exp(-(tone - 164) / 70));
    float silver = unit((tone - 72) / 128);
    return qPremultiply(
        qRgba(ch(tone - 14 + 16 * silver + .12f * (r - g)), ch(tone),
              ch(tone + 23 - 33 * silver + .13f * (b - g)), qAlpha(c)));
  }
  float lip = 0;
  if (bottom)
    lip = .69f * unit((y - 6.f) / 13.f);
  else if (side)
    lip = .44f * unit((16.f - ((id & 1) ? 23 - x : x)) / 14.f);
  const float t =
      fill ? 67.f + 1.02f * (v - 78)
           : 69.f + 1.07f * (v - 74) + lip * (37 + 18 * unit((v - 60) / 55));
  // Shoulder roll-off leaves headroom for the coins and collectibles.
  float tone = std::max(17.f, t);
  if (tone > 195)
    tone = 195 + 49 * (1.f - std::exp(-(tone - 195) / 54));
  float warm = unit((tone - 75) / 111);
  warm = warm * warm * (3 - 2 * warm);
  return qPremultiply(
      qRgba(ch(tone - 12 + 19 * warm + .23f * (r - g)), ch(tone),
            ch(tone + 22 - 47 * warm + .19f * (b - g)), qAlpha(c)));
}

// Match average colors at load time. These anchors are from the DS cave
// palette by surface, with a little blue retained in the lit Wii facets.
// Weight the middle tones so the brightest chips and darkest cracks keep
// their contrast. Fade the change into the untouched edge at the fill.
inline void matchMean(QRgb (&pixels)[24][24], int id) {
  // A slope spans two cells. Independent gains would add a stripe at
  // the cut, so the entire slope uses the same exposure.
  if (id >= 0x60)
    return;
  const bool fill = id >= 0x12 && id <= 0x17;
  const bool wall = (id & 15) < 2 && id >= 0x10 && id <= 0x41;
  const bool ceiling = (id >= 0x22 && id <= 0x27) || id == 0x50 || id == 0x51;
  const auto target = fill      ? qRgb(51, 67, 97)
                      : id < 8  ? qRgb(124, 132, 139)
                      : wall    ? qRgb(100, 108, 117)
                      : ceiling ? qRgb(101, 110, 119)
                                : qRgb(70, 83, 104);
  float r = 0, g = 0, b = 0, area = 0, total = 0, weights[24][24];
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 24; x++) {
      const auto p = pixels[y][x];
      const float a = qAlpha(p) / 255.f;
      area += a;
      r += qRed(p);
      g += qGreen(p);
      b += qBlue(p);
      float f = qGreen(qUnpremultiply(p)) / 255.f;
      float depth = id < 8    ? y
                    : wall    ? ((id & 1) ? 23 - x : x)
                    : ceiling ? 23 - y
                              : 0;
      float w = std::clamp((24 - depth) / 12.f, 0.f, 1.f) * 4 * f * (1 - f);
      weights[y][x] = w;
      total += a * w;
    }
  if (total <= 0)
    return;
  auto gain = [&](float value) {
    return std::clamp((id < 8 ? .95f : .91f) * value / total, -64.f, 78.f);
  };
  r = gain(area * qRed(target) - r);
  g = gain(area * qGreen(target) - g);
  b = gain(area * qBlue(target) - b);
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 24; x++) {
      auto c = qUnpremultiply(pixels[y][x]);
      auto adjust = [&](int v, float delta) {
        return std::clamp(qRound(v + weights[y][x] * delta), 0, 249);
      };
      pixels[y][x] =
          qPremultiply(qRgba(adjust(qRed(c), r), adjust(qGreen(c), g),
                             adjust(qBlue(c), b), qAlpha(c)));
    }
}

using wii_surface::Atlas;
using wii_surface::Cell;
using wii_surface::N;

inline void load(Cell &cell, const QImage &sheet, int id) {
  auto &color = cell.color;
  auto texel = [&](int x, int y) {
    return sheet.pixel(32 * (id % 32) + 4 + x, 32 * (id / 32) + 4 + y);
  };
  for (int y = 0; y < N; y++) {
    for (int x = 0; x < N; x++) {
      auto c = texel(x, y);
      // Continue the solid facet through the Wii's chipped top two
      // texels to the DS contact line. Preserve open stair corners.
      if (id < 8 && y < 2 && (id != 0 || x >= 4) && (id != 1 || x < N - 4))
        c = (!y && qAlpha(texel(x, 1)) == 255) ? texel(x, 1) : texel(x, 2);
      if (id == 0x60 || id == 0x61) {
        const int u = (id & 1) ? N - 1 - x : x;
        const int d = u + y - (N - 1);
        if (d < 0)
          c = 0;
        else if (d < 3) {
          // At depth 3 the entire authored slope is opaque. Project
          // back to the diagonal, keeping half coverage on its axis.
          int sx = std::clamp(u + (3 - d) / 2, 3, N - 1);
          int sy = N - 1 + 3 - sx;
          c = texel(id & 1 ? N - 1 - sx : sx, sy);
          if (!d)
            c = qPremultiply(qRgba(qRed(c), qGreen(c), qBlue(c), 128));
        }
      }
      color[y][x] = grade(c, id, x, y);
    }
  }
  matchMean(color, id);
}

// A stair is still one DS cell high. Vary the lit slab and its return
// independently, using the same material on both sides of a bake boundary.
// The DS map wraps every 32 cells, so all variation repeats at that period.
inline int layout(int id, int x, int y) {
  int phase = (x + 2 * y) & 3;
  if ((id == 0 || id == 1) && phase)
    return 8 + 2 * (phase - 1) + id;
  if (id == 0x32 || id == 0x33) {
    int corner = (x - 2 * y + 1) & 3;
    if (corner)
      return 0x38 + 2 * (corner - 1) + (id & 1);
  }
  if (id >= 2 && id <= 5) {
    constexpr int lips[] = {2, 3, 6, 4, 5, 2, 7, 3, 4, 6, 5, 7, 2, 4, 3, 5};
    return lips[(x + 3 * y) & 15];
  }
  if (id >= 0x22 && id <= 0x25) {
    constexpr int bottoms[] = {0, 1, 4, 2, 5, 3, 0, 4, 1, 2, 3, 5, 1, 3, 2, 4};
    return 0x22 + bottoms[(x + 3 * y) & 15];
  }
  return id;
}

// Project different Wii cap and wall faces onto the authored corner
// silhouette. Keep every edge alpha from the corner so Mario meets the
// same ledge in all poses. Never mirror the direction of the cave light.
inline Cell variant(const Cell &shape, const Cell &slab, const Cell &side,
                    bool right, bool inside) {
  Cell out;
  for (int y = 0; y < N; ++y)
    for (int x = 0; x < N; ++x) {
      int edge = right ? N - 1 - x : x;
      auto base = shape.color[y][x];
      auto layer = slab.color[y][x];
      auto wall = side.color[y][x];
      const int a = qAlpha(base);
      if (!a)
        continue;
      if (qAlpha(layer) < 60)
        layer = slab.color[std::clamp(y, 2, N - 3)][std::clamp(x, 2, N - 3)];
      if (qAlpha(wall) < 60)
        wall = base;
      if (!qAlpha(layer))
        layer = base;
      auto f = qUnpremultiply(layer), g = qUnpremultiply(wall);
      float t = inside ? std::clamp((float(6 - edge) - .34f * y) / 2, 0.f, 1.f)
                       : std::clamp((float(7 - edge) + .27f * (y - 14)) / 2,
                                    0.f, 1.f) *
                             std::clamp((y - 5.f) / 2, 0.f, 1.f);
      t = t * t * (3 - 2 * t);
      auto ch = [&](int u, int v) { return qRound(u + (v - u) * t); };
      out.color[y][x] =
          qPremultiply(qRgba(ch(qRed(f), qRed(g)), ch(qGreen(f), qGreen(g)),
                             ch(qBlue(f), qBlue(g)), a));
    }
  return out;
}
inline void corners(Atlas &atlas) {
  constexpr int caps[][2] = {{0x03, 0x06}, {0x04, 0x02}, {0x07, 0x05}};
  constexpr int inset[][2] = {{0x42, 0x43}, {0x16, 0x14}, {0x15, 0x13}};
  for (int v = 0; v < 3; v++)
    for (int right = 0; right <= 1; right++) {
      const int offset = v * 2 + right;
      const auto &wall = atlas[0x10 * (v + 1) + right];
      atlas[8 + offset] =
          variant(atlas[right], atlas[caps[v][right]], wall, right, false);
      // The inside turns point the other way.
      atlas[0x38 + offset] =
          variant(atlas[0x32 + right], atlas[inset[v][right]],
                  atlas[0x32 + right], !right, true);
    }
}
} // namespace sd::cave_wii
