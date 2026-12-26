#pragma once
#include <QRgb>
#include <algorithm>
#include <cmath>

namespace sd {
// Match display_color.h daylightInk on straight color before resolving
// coverage. Dark cloth picks up sky light, while warm paint retains red.
inline QRgb meadowInk(int r, int g, int b) {
  auto smooth = [](float lo, float hi, float x) {
    float t = std::clamp((x - lo) / (hi - lo), 0.f, 1.f);
    return t * t * (3 - 2 * t);
  };
  float shade =
      1 - smooth(.11f, .78f, (.2126f * r + .7152f * g + .0722f * b) / 255);
  float strength =
      (1 - .36f * smooth(.12f, .55f, (r - std::max(g, b)) / 255.f)) *
      (.36f + .64f * shade);
  auto lit = [&](int v, float warm, float cool, float k) {
    return int(v +
               (255 - v) *
                   ((warm + (cool - warm) * shade) * strength + k * v / 255) +
               .5f);
  };
  return qRgb(lit(r, .12f, .072f, .32f), lit(g, .085f, .104f, .22f),
              lit(b, .045f, .145f, .14f));
}

// One straight polygon sample over premultiplied rear objects.
inline QRgb sampleInk(uint32_t c, QRgb dst, bool blend, bool day) {
  int alpha = c >> 27;
  if (!alpha)
    return dst;
  int weight = blend ? alpha + 1 : 32;
  int r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
  QRgb src = day ? meadowInk(r, g, b) : qRgb(r, g, b);
  if (weight == 32)
    return src;
  auto over = [&](int fg, int bg) {
    return (fg * weight + bg * (32 - weight) + 16) >> 5;
  };
  return qRgba(over(qRed(src), qRed(dst)), over(qGreen(src), qGreen(dst)),
               over(qBlue(src), qBlue(dst)), over(255, qAlpha(dst)));
}

// Resolve 2x2 straight RGBA taps over the same scenery pixel. DS alpha
// applies only to a selected second target. Uncovered taps always pass
// the scenery through, independently of the hardware blend mode.
inline QRgb resolveInk(const uint32_t *a, const uint32_t *b, QRgb bg,
                       bool blend, bool day) {
  int red = 0, green = 0, blue = 0, sum = 0;
  for (auto c : {a[0], a[1], b[0], b[1]}) {
    int alpha = c >> 27;
    if (!alpha)
      continue;
    int weight = blend ? alpha + 1 : 32;
    sum += weight;
    red += (c & 255) * weight;
    green += ((c >> 8) & 255) * weight;
    blue += ((c >> 16) & 255) * weight;
  }
  if (!sum)
    return bg;
  if (day) {
    auto lit = meadowInk((red + sum / 2) / sum, (green + sum / 2) / sum,
                         (blue + sum / 2) / sum);
    red = qRed(lit) * sum;
    green = qGreen(lit) * sum;
    blue = qBlue(lit) * sum;
  }
  auto apply = [&](int fg, int base) {
    return (fg + (128 - sum) * base + 64) >> 7;
  };
  return qRgb(apply(red, qRed(bg)), apply(green, qGreen(bg)),
              apply(blue, qBlue(bg)));
}
} // namespace sd
