#pragma once

#include <QImage>
#include <QList>
#include <QPoint>
#include <QRegion>
#include <algorithm>
#include <array>
#include <cmath>

namespace sd {
// A01_1 BG2. These are authored 16x16 tile variants, including concave
// corners and the four quarters of a ramp. The same variant can occur at
// different heights and phases, so a world-X repeat alone isn't sufficient.
class MeadowSurface {
  static constexpr uint16_t ids[] = {
      0x3100, 0x3102, 0x3104, 0x3106, 0x30d4, 0x34d5, 0x3114,
      0x3515, 0x3240, 0x3242, 0x3244, 0x3246, 0x3641, 0x3643,
      0x3645, 0x3647, 0x30c0, 0x30c2, 0x30c4, 0x30c6, 0x30c8,
      0x30ca, 0x30cc, 0x30ce, 0x30d6, 0x30d8, 0x30da, 0x30dc};
  struct Cell {
    QPoint world;
    int index;
  };
  QList<Cell> cells;
  std::array<QImage, std::size(ids)> faces;
  struct Color {
    float r, g, b;
    Color mix(Color other, float t) const {
      t = std::clamp(t, 0.f, 1.f);
      return {r + (other.r - r) * t, g + (other.g - g) * t,
              b + (other.b - b) * t};
    }
    Color shade(float v) const { return {r + v, g + v, b + v}; }
  };
  static float smooth(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
  }
  // Fitted to the four cartridge profiles. The lower edge and the smaller
  // sunlit fold are separate curves, as on the Wii grass strip.
  struct Fold {
    float depth, shine, side;
  };
  static Fold fold(float x, float width, float height, float shine) {
    float t = 2 * x / width - 1;
    float q = std::max(0.f, 1 - t * t);
    float arc = std::sqrt(q);
    return {9.62f + (height - 9.44f) * (.74f * arc + .26f * q),
            2.6f + (shine - 2.6f) * (.52f * arc + .48f * q), t};
  }
  static Fold profile(int kind, float x) {
    switch (kind) {
    case 0:
      return fold(x, 16, 14.1f, 6.6f);
    case 1:
      return x < 5.5f ? fold(x, 5.5f, 12.3f, 5.7f)
                      : fold(x - 5.5f, 10.5f, 13.8f, 7.3f);
    case 2:
      return fold(x, 16, 13.45f, 6.f);
    case 3:
      return x < 10.5f ? fold(x, 10.5f, 14.5f, 7.9f)
                       : fold(x - 10.5f, 5.5f, 12.25f, 5.4f);
    default:
      return x < 9 ? fold(x, 9, 11.2f, 5.15f) : fold(x - 9, 7, 12.5f, 5.8f);
    }
  }
  static Color grass(Fold f, float h, float bevel) {
    // Keep the lime horizontal contact line. Compress the lit surface
    // toward each crease before rolling into the dark green underside.
    float edge = f.depth - h;
    float tuck = smooth(.62f, 1.f, std::abs(f.side));
    float light = smooth(1.65f, 3.25f, h) *
                  (1 - smooth(f.shine - 1.f, f.shine + 1.3f, h));
    Color col = Color{102, 222, 0}.mix({144, 241, 3}, smooth(-.3f, 1.8f, h));
    col = col.mix({12, 251, 0}, smooth(1.9f, 6.9f, h));
    col = col.mix({178, 253, 69}, light * (1 - .34f * tuck - .085f * f.side));
    col = col.mix({0, 220, 0}, 1 - smooth(1.9f, 5.9f, edge));
    col = col.mix({1, 133, 3}, 1 - smooth(.04f, 3.25f, edge));
    float shade = (5.f * f.side + 7.f * tuck) * smooth(1.f, 5.f, h);
    return col.shade(-shade).mix({0, 121, 0}, bevel * .84f);
  }
  static Color soil(float x, float y, float wall, float shadow, float grit,
                    bool stripe) {
    Color color{247, 194, 83};
    // One continuous ochre ribbon across the 16-texel repeat. Keep the
    // width constant on the slopes instead of stretching the row below.
    if (stripe) {
      float d = y - 8.05f + 1.54f * std::cos(x * .392699082f);
      color = color.mix({255, 202, 101},
                        1 - smooth(.15f, .92f, std::abs(d + 2.85f)));
      auto amber =
          Color{255, 106, 45}.mix({246, 77, 39}, smooth(-1.8f, 2.6f, d));
      color = color.mix(amber, 1 - smooth(2.25f, 2.75f, std::abs(d)));
    }
    color = color.shade(grit);
    color = color.mix({color.r * .55f, color.g * .42f, color.b * .24f}, wall);
    return color.mix({189, 92, 16}, shadow * .87f);
  }

  static QRgb sample(int id, float u, float v, float grit) {
    const bool reverse = id & 0x400;
    const int code = reverse ? id - 0x401 : id;
    float x = reverse ? 16 - u : u;
    const bool cap = code == 0x30d4, inset = code == 0x3114;
    const bool ramp = code >= 0x3240 && code <= 0x3246;
    const bool flat = code >= 0x3100 && code <= 0x3106;
    float h = v, wall = 0, bevel = 0;
    Fold f{};
    bool stripe = !(cap || flat);
    if (ramp) {
      float t = x + (code & 2 ? 16 : 0);
      h = v + (code & 4 ? 16 : 0) - (16 - t * .5f);
      if (h < 0)
        return 0;
      // Three broad lobes follow the diagonal. Endpoints meet the
      // horizontal tiles with the same lip and lighting.
      f = t < 8    ? fold(t, 8, 12.7f, 6.1f)
          : t < 22 ? fold(t - 8, 14, 14.0f, 6.6f)
                   : fold(t - 22, 10, 13.5f, 6.7f);
      stripe = code & 4;
    } else if (cap || inset) {
      float side = x - (inset ? 4.f : 0.f);
      float dx = std::max(0.f, 4 - side);
      float arc = std::sqrt(std::max(0.f, 16 - dx * dx));
      if (cap && (h < 4 - arc || (x < 2 && h >= 7 + arc)))
        return 0;
      if (inset && (side < 0 || h < 4 - arc))
        f = {-10, 0, 0};
      else {
        f = profile(4, std::max(0.f, side) * (inset ? 4.f / 3 : 1.f));
        f.depth += (7 + arc - f.depth) * (1 - smooth(3, 6, side));
        bevel = 1 - smooth(-.8f, 5, side);
      }
      // Convex ends cast onto the vertical dirt face. The inside corner
      // receives the wall above from the opposite side and loses it under
      // the short turf lip, reaching the neighboring soil without a seam.
      wall = inset ? smooth(6, 14, x) * (1 - smooth(1, 15, h))
                   : 1 - smooth(2, 10, x);
    } else if (flat) {
      f = profile((code - 0x3100) / 2, x);
    } else {
      f = {-10, 0, 0};
      if (code == 0x30cc || code == 0x30ce || code == 0x30d6 ||
          code == 0x30d8) {
        float side = code == 0x30cc || code == 0x30ce ? x : 16 - x;
        if (side < 2)
          return 0;
        wall = 1 - smooth(2, 10, side);
      }
    }
    auto color = h < f.depth ? grass(f, h, bevel)
                             : soil(x, v, wall,
                                    (1 - smooth(-.35f, 3.45f, h - f.depth)) *
                                        (ramp ? 1.f : 1 - smooth(14, 16, h)),
                                    grit, stripe);
    auto channel = [](float c) { return std::clamp(qRound(c), 0, 255); };
    return qRgb(channel(color.r), channel(color.g), channel(color.b));
  }

public:
  void load(const QImage &wii) {
    if (wii.size() != QSize(256, 128))
      return;
    // Bake once at artwork resolution with sub-texel coverage. The grain
    // comes from the supplied Wii soil, isolated from its own baked stripe.
    for (int i = 0; i < int(faces.size()); ++i) {
      auto &tile = faces[i];
      tile = QImage(64, 64, QImage::Format_ARGB32_Premultiplied);
      for (int y = 0; y < 64; ++y) {
        auto *dst = reinterpret_cast<QRgb *>(tile.scanLine(y));
        const auto *row =
            reinterpret_cast<const QRgb *>(wii.constScanLine(96 + y % 24));
        for (int x = 0; x < 64; ++x) {
          int k = (x + 64 * i) & 255;
          float grit = (2 * qGreen(row[k]) - qGreen(row[(k + 4) & 255]) -
                        qGreen(row[(k + 252) & 255])) *
                       .21f;
          grit *= smooth(0, 6, std::min(x, 63 - x));
          int r = 0, g = 0, b = 0, a = 0;
          for (float dy : {.25f, .75f})
            for (float dx : {.25f, .75f}) {
              QRgb c = sample(ids[i], (x + dx) * .25f, (y + dy) * .25f, grit);
              r += qRed(c);
              g += qGreen(c);
              b += qBlue(c);
              a += qAlpha(c);
            }
          dst[x] = qRgba((r + 2) / 4, (g + 2) / 4, (b + 2) / 4, (a + 2) / 4);
        }
      }
    }
  }
  void begin() { cells.clear(); }
  void observe(int x, int y, const uint16_t *words) {
    if (faces[0].isNull() ||
        words[1] != words[0] + ((words[0] & 1024) ? -1 : 1) ||
        words[2] != words[0] + 32 || words[3] != words[1] + 32)
      return;
    auto p = std::find(std::begin(ids), std::end(ids), words[0]);
    if (p != std::end(ids))
      cells.append({{x, y}, int(p - ids)});
  }
  bool empty() const { return cells.isEmpty(); }
  QRegion cutouts(QPoint camera) const {
    QRegion visible;
    for (const auto &tile : cells)
      if (tile.index >= 4 && tile.index < 16)
        visible += QRect(tile.world - camera, QSize(16, 16));
    return visible;
  }
  void paint(QImage &art, const QImage &layers, QPoint camera) const {
    for (const auto &cell : cells) {
      auto p = cell.world - camera;
      const auto &tile = faces[cell.index];
      int first = std::max(0, -p.x()), last = std::min(16, 256 - p.x());
      for (int y = std::max(0, -p.y()); y < std::min(16, 192 - p.y()); ++y) {
        const auto *tags = layers.constScanLine(p.y() + y);
        for (int j = 0; j < 4; ++j) {
          auto *out =
              reinterpret_cast<QRgb *>(art.scanLine(4 * (p.y() + y) + j));
          auto *src =
              reinterpret_cast<const QRgb *>(tile.constScanLine(4 * y + j));
          for (int x = first; x < last; ++x) {
            int tag = tags[4 * (p.x() + x) + 3];
            if (tag != 68 && tag != 66 && tag != 72)
              continue;
            for (int k = 4 * x; k < 4 * x + 4; ++k) {
              QRgb c = src[k];
              if (qAlpha(c) == 255)
                out[4 * p.x() + k] = c;
              else if (qAlpha(c)) {
                QRgb &d = out[4 * p.x() + k];
                int a = 255 - qAlpha(c);
                d = qRgb(qRed(c) + (a * qRed(d) + 127) / 255,
                         qGreen(c) + (a * qGreen(d) + 127) / 255,
                         qBlue(c) + (a * qBlue(d) + 127) / 255);
              }
            }
          }
        }
      }
    }
  }
};
} // namespace sd
