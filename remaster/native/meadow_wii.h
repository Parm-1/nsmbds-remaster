#pragma once
#include "wii_surface.h"
#include <cstdint>

namespace sd::meadow_wii {
// A01_1 uses four oriented BG2 words per cell. Pa1_nohara contains a
// separate left and right ramp, each with two 24x24 faces on both rows.
// Their companion row already includes the earth band and turf shadow.
inline int tile(const uint16_t (&w)[4], int x, int y) {
  if (w[1] != (w[0] ^ 1) || w[2] != w[0] + 32 || w[3] != w[1] + 32)
    return -1;
  const int id = w[0];
  if (id >= 0x3100 && id <= 0x3106 && !(id & 1)) {
    // A fixed 16-column run wraps with the 32-cell DS map.
    constexpr int tops[] = {2, 4, 3, 7, 5, 6, 3, 2, 7, 4, 6, 5, 2, 3, 5, 7};
    return tops[(x + 3 * y) & 15];
  }
  if (id >= 0x30c0 && id <= 0x30ca && !(id & 1)) {
    // The DS reuses its earth indices in clusters. Wii 13 and 16
    // place conspicuous orange pebbles in the same narrow yellow band.
    // Use the four painted variations with uninterrupted bands.
    constexpr int earth[] = {0x12, 0x15, 0x14, 0x15, 0x12, 0x17};
    return earth[(id - 0x30c0) / 2];
  }
  switch (id) {
  case 0x30d4:
    return 0;
  case 0x34d5:
    return 1;
  case 0x3114:
    return 0x32;
  case 0x3515:
    return 0x33;
  case 0x30cc:
  case 0x30ce:
  case 0x30d0:
  case 0x30d2:
    return 0x10;
  case 0x30d6:
  case 0x30d8:
  case 0x30da:
  case 0x30dc:
    return 0x11;
  case 0x3240:
    return 0x62;
  case 0x3242:
    return 0x63;
  case 0x3244:
    return 0x72;
  case 0x3246:
    return 0x73;
  case 0x3643:
    return 0x64;
  case 0x3641:
    return 0x65;
  case 0x3647:
    return 0x74;
  case 0x3645:
    return 0x75;
  default:
    return -1;
  }
}

// The DS opening turf averages (74,224,17), the stripe-bearing earth
// (245,163,70). Use lighter leaf midtones and warmer ochres, preserving
// the Wii's darker cut ends, painted fold shadows and highlight range.
inline QRgb grade(QRgb c) {
  if (!qAlpha(c))
    return 0;
  auto ink = qUnpremultiply(c);
  float r = qRed(ink), g = qGreen(ink), b = qBlue(ink);
  float leaf = std::clamp((g - r + 16) / 52, 0.f, 1.f);
  float sun = std::clamp((r - 45) / 100, 0.f, 1.f);
  auto mix = [&](float soil, float grass) {
    return std::clamp(qRound(soil + (grass - soil) * leaf), 0, 253);
  };
  const float clay = sun * std::clamp((151 - g) / 36, 0.f, 1.f);
  int red = mix(.86f * r + (.14f * r + 45) * sun + 34 * clay, 1.18f * r - 23);
  int green = mix(g + .18f * (g - 146) + 16 * sun - 8 * clay,
                  .84f * g + 73 - .36f * std::max(0.f, g - 201));
  int blue = mix(b * .96f, .77f * b - 14);
  return qPremultiply(qRgba(red, green, blue, qAlpha(c)));
}

inline void load(wii_surface::Atlas &atlas, const QImage &sheet) {
  constexpr int ids[] = {0,    1,    2,    3,    4,    5,    6,    7,
                         0x10, 0x11, 0x12, 0x14, 0x15, 0x17, 0x32, 0x33,
                         0x62, 0x63, 0x64, 0x65, 0x72, 0x73, 0x74, 0x75};
  for (int id : ids) {
    for (int y = 0; y < wii_surface::N; y++)
      for (int x = 0; x < wii_surface::N; x++)
        atlas[id].color[y][x] =
            grade(sheet.pixel((id % 32) * 32 + 4 + x, (id / 32) * 32 + 4 + y));
  }
}
} // namespace sd::meadow_wii
