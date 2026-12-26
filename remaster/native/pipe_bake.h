#pragma once
#include "surface_ink.h"
#include <QImage>
#include <algorithm>
#include <cmath>

namespace sd {
// The visible elbow spans two DS pages vertically. Tint the Wii plate
// toward the reflected green of the DS exit, retaining the rivets.
inline void bakeJoint(SurfaceInk &sheet, const QImage &source) {
  auto img =
      source.scaled(32, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
          .convertToFormat(QImage::Format_RGB32);
  if (img.isNull())
    return;
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 32; ++x) {
      auto c = img.pixel(x, y);
      const int light = qGray(c);
      auto lane = [](int n) { return unsigned(std::clamp(n, 0, 255)) >> 2; };
      sheet.joint[y][x] = 0x1f000000u | lane(light + 12) |
                          (lane(light + 28) << 8) | (lane(light + 14) << 16);
    }
  sheet.jointReady = 1;
}

// Bake the upright PipeColor shader from presentation-v87.patch at the
// display sample centers. The collar covers 11 DS rows, leaving the final
// five rows of each top page for the shadow on the narrower shaft.
inline void bakePipe(SurfaceInk &sheet, const QImage &image) {
  auto smooth = [](float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
  };
  auto mix = [](float a, float b, float f) { return a + (b - a) * f; };
  for (int j = 0; j < 256; j++)
    for (int i = 0; i < 256; i++) {
      float x = (i + .5f) / 8, y = ((j & 127) + .5f) / 8;
      float side = std::min(x, 32 - x);
      bool top = j < 128, rim = top && y < 11;
      float high = 1 - smooth(0, 4.2f, std::abs(x - 10.5f));
      float u = rim ? 3 * x : (x - 1) * 3.2f;
      float v = rim ? std::clamp(y * 48 / 11, .5f, 47.5f) : 72.f;
      u = std::clamp(u - .5f, 0.f, 95.f);
      v -= .5f;
      int ix = int(u), iy = int(v);
      auto sample = [&](int channel) {
        auto line = [&](int row) {
          const auto *p = image.constScanLine(row);
          return mix(p[ix * 4 + channel], p[std::min(ix + 1, 95) * 4 + channel],
                     u - ix);
        };
        return mix(line(iy), line(iy + 1), v - iy) / 255.f;
      };
      float radius = y < 5.5f ? 1.8f : .95f;
      float a = side - radius, b = std::min(y, 11 - y) - radius;
      float inset = radius - std::hypot(std::min(0.f, a), std::min(0.f, b)) +
                    std::max(0.f, std::min(a, b));
      if (rim && inset < 0)
        continue;
      auto shade = [&](int channel, float highlight, float edge, float body) {
        float c = sample(channel);
        if (rim) {
          float band = smooth(.6f, 1.5f, y) * (1 - smooth(9.1f, 10.4f, y));
          c = mix(c, highlight, .44f * band * high);
          float roll = smooth(0, 1.35f, inset);
          float light = .22f * (1 - smooth(0, 1.65f, y)) +
                        .10f * (1 - smooth(0, 1.4f, x));
          c = mix(c, edge, light * roll) * mix(.69f, 1, roll);
        } else {
          c = mix(c, body, .32f * high) * mix(.81f, 1, smooth(1, 2.65f, side));
          if (top)
            c *= mix(.38f, 1, smooth(11, 15.5f, y));
        }
        return unsigned(qRound(255 * c));
      };
      sheet.pixels[j][i] = 0xff000000u | shade(0, 1, .76f, .96f) |
                           (shade(1, 1, 1, 1) << 8) |
                           (shade(2, .92f, .54f, .86f) << 16);
    }
  sheet.ready = 1;
}
} // namespace sd
