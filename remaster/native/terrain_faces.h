#pragma once
#include "cave_wii.h"
#include "meadow_wii.h"
#include "rows.h"
#include <QHash>
#include <QImage>
#include <QList>
#include <QPoint>
#include <QRegion>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace sd {
// Bake the foreground from the live tile map before objects, sky and coins
// can bleed into it. The Wii sheets share a neighborhood cache. The fallback
// for DS rock has its own three-pixel gutter and palette-based reconstruction.
class TerrainFaces {
  static constexpr int Pad = 3, Side = 16 + 2 * Pad;
  using Grid = std::array<std::array<QRgb, Side>, Side>;
  struct Face {
    QImage color, detail;
    std::array<uint16_t, 16> solid{}, partial{};
  };
  struct Tile {
    QPoint origin;
    Face face;
    int pending = -1;
  };
  struct Job {
    quint64 key;
    Grid source;
    Face result;
    bool wii = false;
  };
  std::vector<Job> jobs;
  QList<Tile> visible;
  QHash<quint64, Face> cache;
  wii_surface::Atlas authored{}, meadow{};
  QHash<quint64, Face> wiiCache;
  bool haveSheet = false, haveMeadow = false;

  // A solid neighbor (brick, block) contributes coverage, never its color.
  // Premultiplication keeps transparent pixels out of the color profile.
  static constexpr QRgb OtherSolid = 1;
  struct Sample {
    float a = 0, r = 0, g = 0, b = 0, ink = 0;
    void add(const Sample &s, float w) {
      a += s.a * w;
      ink += s.ink * w;
      r += s.r * w;
      g += s.g * w;
      b += s.b * w;
    }
  };
  template <int Scale> static auto weights(int n) {
    float v = (((n + Scale / 2) % Scale) + .5f) / Scale, u = 1 - v;
    // Tighten the cubic spline without negative lobes on the bright rim.
    constexpr float k = .76f;
    return std::array<float, 4>{
        k * u * u * u / 6,
        k * (4 - 6 * v * v + 3 * v * v * v) / 6 + (1 - k) * u,
        k * (4 - 6 * u * u + 3 * u * u * u) / 6 + (1 - k) * v,
        k * v * v * v / 6};
  }
  template <int Scale>
  static QRgb shade(Sample c, Sample n, Sample s, Sample e, Sample w) {
    auto channel = [](float v) { return std::clamp(qRound(v), 0, 255); };
    int a = channel(255 * (.5f + (.775f * Scale) * (c.a - .5f)));
    if (!a || !c.ink)
      return 0;
    // The DS palette separates blue shale, gray edges and pale flecks
    // along its green channel. Use the local derivative to keep a change
    // of material about a display pixel wide, even on diagonal surfaces.
    auto green = [&](Sample v) { return v.ink > 0 ? v.g : c.g; };
    float dx = (green(e) - green(w)) * .5f, dy = (green(s) - green(n)) * .5f;
    float contrast = c.g - .25f * (green(n) + green(s) + green(e) + green(w));
    float slope = std::sqrt(dx * dx + dy * dy);
    float tone = c.g + std::clamp(contrast * .43f, -8.f, 8.f);
    auto weight = [&](float level, float width) {
      return std::clamp(.5f + (tone - level) /
                                  ((1.4f + slope * width) * (4.f / Scale)),
                        0.f, 1.f);
    };
    float rim = weight(72, .34f), shale = weight(91, .28f),
          silver = weight(137, .24f), chip = weight(197, .25f),
          spark = weight(227, .27f);
    float light =
        65 + 12 * rim + 29 * shale + 53 * silver + 45 * chip + 23 * spark;
    float top = std::clamp((tone - 122) / 124, 0.f, 1.f);
    float edge = s.a - n.a + .6f * (e.a - w.a);
    float facet = std::clamp((dy + .6f * dx) * .72f, -24.f, 24.f);
    float g = .74f * light + .26f * tone + edge * 25 + facet +
              std::clamp(contrast * .43f, -7.f, 7.f) -
              17 * top * top * (3 - 2 * top);
    float red = -17 + 9 * rim + 5 * shale + 5 * silver;
    float blue =
        32 - 8 * rim - 14 * shale - 25 * silver + 8 * chip + 11 * spark;
    return qPremultiply(
        qRgba(channel(g + .61f * red + .39f * (c.r - c.g)), channel(g),
              channel(g + .61f * blue + .39f * (c.b - c.g)), a));
  }

  template <int Scale> static Face bake(const Grid &ds) {
    constexpr int Size = Scale * 18;
    Sample across[Side][Size]{}, field[Size][Size]{};
    for (int y = 0; y < Side; y++)
      for (int x = 0; x < Size; x++) {
        const auto kernel = weights<Scale>(x);
        for (int i = 0; i < 4; i++) {
          const auto c = ds[y][(x + Scale / 2) / Scale + i];
          if (c == OtherSolid)
            across[y][x].a += kernel[i];
          else if (c)
            across[y][x].add(
                {1.f, float(qRed(c)), float(qGreen(c)), float(qBlue(c)), 1.f},
                kernel[i]);
        }
      }
    for (int y = 0; y < Size; y++) {
      const auto kernel = weights<Scale>(y);
      for (int x = 0; x < Size; x++) {
        auto &s = field[y][x];
        for (int i = 0; i < 4; i++)
          s.add(across[(y + Scale / 2) / Scale + i][x], kernel[i]);
        if (s.ink > 0) {
          s.r /= s.ink;
          s.g /= s.ink;
          s.b /= s.ink;
        }
      }
    }
    Face face;
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 16; x++)
        if (ds[y + Pad][x + Pad])
          face.solid[y] |= 1u << x;
    QImage surface(16 * Scale, 16 * Scale, QImage::Format_ARGB32_Premultiplied);
    if (surface.isNull())
      return {};
    for (int y = 0; y < 16 * Scale; y++) {
      auto *out = reinterpret_cast<QRgb *>(surface.scanLine(y));
      for (int x = 0; x < 16 * Scale; x++) {
        auto *p = &field[y + Scale][x + Scale];
        out[x] =
            shade<Scale>(*p, field[y][x + Scale],
                         field[y + 2 * Scale][x + Scale], p[Scale], p[-Scale]);
        if (qAlpha(out[x]) < 255)
          face.partial[y / Scale] |= 1u << (x / Scale);
      }
    }
    if constexpr (Scale == 8) {
      face.detail = surface;
      face.color = surface.scaled(64, 64, Qt::IgnoreAspectRatio,
                                  Qt::SmoothTransformation);
    } else
      face.color = surface;
    return face;
  }

public:
  void loadMeadow(const QImage &sheet) {
    haveMeadow = sheet.size() == QSize(1024, 256) &&
                 sheet.format() == QImage::Format_ARGB32_Premultiplied;
    wiiCache.clear();
    if (haveMeadow)
      meadow_wii::load(meadow, sheet);
  }
  bool hasMeadow() const { return haveMeadow; }
  bool empty() const { return visible.isEmpty(); }
  QRect bounds(QPoint camera) const {
    QRect box;
    for (const auto &tile : visible)
      box |= QRect(tile.origin - camera, QSize(16, 16));
    return box & QRect(0, 0, 256, 192);
  }
  QRegion cutouts(QPoint camera) const {
    QRegion region;
    for (const auto &tile : visible) {
      const auto &mask = tile.face.partial;
      if (std::any_of(mask.begin(), mask.end(),
                      [](auto row) { return row != 0; }))
        region += QRect(tile.origin - camera, QSize(16, 16));
    }
    return region;
  }
  void loadCave(const QImage &sheet) {
    haveSheet = false;
    if (sheet.size() != QSize(1024, 256) ||
        sheet.format() != QImage::Format_ARGB32_Premultiplied)
      return;
    // Grade each authored surface once. Joins depend on the live map.
    constexpr int ids[] = {0,    1,    2,    3,    4,    5,    6,    7,
                           0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17,
                           0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27,
                           0x30, 0x31, 0x32, 0x33, 0x40, 0x41, 0x42, 0x43,
                           0x50, 0x51, 0x60, 0x61, 0x70, 0x71};
    wiiCache.clear();
    for (int id : ids)
      cave_wii::load(authored[id], sheet, id);
    cave_wii::corners(authored);
    haveSheet = true;
  }

  void observeMeadow(QPoint pos, const uint16_t (&words)[4],
                     const uint8_t *vram, unsigned base, unsigned map,
                     unsigned mask) {
    if (!haveMeadow || meadow_wii::tile(words, pos.x() / 16, pos.y() / 16) < 0)
      return;
    observeAtlas(pos, words, vram, base, map, mask, wii_surface::Meadow,
                 [](const uint16_t (&ids)[4], int x, int y, unsigned) {
                   return meadow_wii::tile(ids, x, y);
                 });
  }
  template <class IsStone>
  bool observeWii(QPoint pos, bool lower, const uint16_t (&words)[4],
                  const uint8_t *vram, unsigned base, unsigned map,
                  unsigned mask, IsStone isStone) {
    if (!haveSheet)
      return false;
    return observeAtlas(
        pos, words, vram, base, map, mask, 0,
        [&](const uint16_t (&ids)[4], int x, int y, unsigned above) {
          if (!isStone(ids))
            return -1;
          return cave_wii::layout(cave_wii::tile(ids[0], lower, above), x, y);
        });
  }

private:
  template <class Select>
  bool observeAtlas(QPoint pos, const uint16_t (&words)[4], const uint8_t *vram,
                    unsigned base, unsigned map, unsigned mask, quint64 key,
                    Select select) {
    auto read = [&](int x, int y) {
      const int index =
          64 * ((pos.y() / 8 + y) & 63) + ((pos.x() / 8 + x) & 63);
      return qFromLittleEndian<quint16>(vram + ((map + 2 * index) & mask));
    };
    // Nine 7-bit indices and one atlas selector fill the key. Index
    // 127 stands for an unrelated cell, such as a coin or brick.
    for (int y = -1; y <= 1; y++)
      for (int x = -1; x <= 1; x++) {
        uint16_t ids[4];
        for (int i = 0; i < 4; i++)
          ids[i] = read(2 * x + i % 2, 2 * y + i / 2);
        int id = select(ids, (pos.x() / 16 + x) & 31, (pos.y() / 16 + y) & 31,
                        read(2 * x, 2 * y - 2));
        if (id < 0 || id >= int(authored.size())) {
          if (x == 0 && y == 0)
            return false;
          id = 127;
        }
        key |= quint64(id) << (7 * (3 * (y + 1) + x + 1));
      }
    Face face;
    int pending = -1;
    auto hit = wiiCache.constFind(key);
    if (hit != wiiCache.cend())
      face = *hit;
    else {
      pending = 0;
      while (pending < int(jobs.size()) &&
             (!jobs[pending].wii || jobs[pending].key != key))
        ++pending;
      if (pending == int(jobs.size()))
        jobs.push_back({key, {}, {}, true});
    }
    // The underlying DS cell still owns the depth test. Record its cutout
    // independently from the coverage of the replacement artwork.
    for (int y = 0; y < 16; ++y)
      for (int x = 0; x < 16; ++x) {
        const auto w = words[2 * (y / 8) + x / 8];
        int u = (x & 7) ^ ((w & 1024) ? 7 : 0),
            v = (y & 7) ^ ((w & 2048) ? 7 : 0);
        if (vram[(base + 64 * (w & 1023) + 8 * v + u) & mask])
          face.solid[y] |= 1u << x;
      }
    visible.append({pos, face, pending});
    return true;
  }

public:
  bool highDetail = false;
  bool hasDetail() const { return highDetail && !visible.isEmpty(); }
  void begin() {
    visible.clear();
    jobs.clear();
  }
  template <class IsStone>
  void observe(QPoint pos, const uint8_t *vram, unsigned base, unsigned map,
               unsigned mask, const uint16_t *palette, IsStone isStone) {
    Grid grid{};
    for (int by = -1; by <= 1; by++)
      for (int bx = -1; bx <= 1; bx++) {
        uint16_t words[4];
        for (int k = 0; k < 4; k++) {
          unsigned y = (pos.y() / 8 + 2 * by + k / 2) & 63,
                   x = (pos.x() / 8 + 2 * bx + k % 2) & 63;
          words[k] = qFromLittleEndian<quint16>(
              vram + ((map + 2 * (64 * y + x)) & mask));
        }
        const bool stone = isStone(words);
        for (int j = std::max(-Pad, by * 16);
             j < std::min(16 + Pad, by * 16 + 16); j++)
          for (int i = std::max(-Pad, bx * 16);
               i < std::min(16 + Pad, bx * 16 + 16); i++) {
            auto w = words[2 * ((j & 15) / 8) + (i & 15) / 8];
            int x = (i & 7) ^ ((w & 1024) ? 7 : 0),
                y = (j & 7) ^ ((w & 2048) ? 7 : 0);
            unsigned idx = vram[(base + 64 * (w & 1023) + 8 * y + x) & mask];
            if (!idx)
              continue;
            if (!stone) {
              grid[j + Pad][i + Pad] = OtherSolid;
              continue;
            }
            unsigned c = palette[(w >> 12) * 256 + idx];
            auto expand = [](int n) {
              n &= 31;
              return (n << 3) | (n >> 3);
            };
            grid[j + Pad][i + Pad] =
                qRgb(expand(c), expand(c >> 5), expand(c >> 10));
          }
      }
    // Hash the actual oriented pixels and their neighbors. Map addresses
    // and tile numbers alone are reused between the three cave rooms.
    quint64 key = 14695981039346656037ULL;
    for (const auto &row : grid)
      for (auto c : row)
        key = (key ^ c) * 1099511628211ULL;
    key = key * 2 + highDetail;
    auto entry = cache.constFind(key);
    if (entry != cache.cend()) {
      visible.append({pos, *entry});
      return;
    }
    int index = 0;
    while (index < int(jobs.size()) &&
           (jobs[index].wii || jobs[index].key != key))
      ++index;
    if (index == int(jobs.size()))
      jobs.push_back({key, grid, {}});
    visible.append({pos, {}, index});
  }

  // Room entry discovers many distinct tiles at once. Finish gathering
  // before starting work, then publish to the cache only after joining.
  // Each task owns a separate result and reads an immutable source grid.
  void prepare() {
    if (jobs.empty())
      return;
    auto *batch = jobs.data();
    drawRows(
        0, int(jobs.size()),
        [this, batch, full = highDetail](int start, int end) {
          for (int i = start; i < end; ++i) {
            auto &job = batch[i];
            if (!job.wii) {
              job.result = full ? bake<8>(job.source) : bake<4>(job.source);
              continue;
            }
            auto &face = job.result;
            face.detail = wii_surface::bake(
                (job.key & wii_surface::Meadow) ? meadow : authored, job.key);
            if (face.detail.isNull())
              continue;
            face.color = face.detail.scaled(64, 64, Qt::IgnoreAspectRatio,
                                            Qt::SmoothTransformation);
            for (int y = 0; y < 128; y++) {
              auto *row =
                  reinterpret_cast<const QRgb *>(face.detail.constScanLine(y));
              for (int x = 0; x < 128; x++)
                if (qAlpha(row[x]) < 255)
                  face.partial[y / 8] |= 1u << (x / 8);
            }
          }
        },
        5);
    for (const auto &job : jobs) {
      if (job.result.color.isNull())
        continue;
      auto &entries = job.wii ? wiiCache : cache;
      if (entries.size() >= 384)
        entries.clear();
      entries.insert(job.key, job.result);
    }
    for (auto &tile : visible)
      if (tile.pending >= 0) {
        const auto &job = jobs[tile.pending];
        if (job.wii) {
          // DS ownership remains specific to the live tile, even when
          // multiple tiles share a single joined Wii texture.
          tile.face.color = job.result.color;
          tile.face.detail = job.result.detail;
          tile.face.partial = job.result.partial;
        } else
          tile.face = job.result;
        tile.pending = -1;
      }
    // If the bake or its downscale failed, leave the original scaled
    // artwork in place. In particular, do not expose its underlay.
    visible.removeIf([](const Tile &tile) { return tile.face.color.isNull(); });
    jobs.clear();
  }

  // Only bare background and the confirmed foreground can meet at a
  // filtered silhouette. Keep the actual DS sprite and window winners.
  template <class Visit> void edges(QPoint camera, Visit visit) const {
    for (const auto &tile : visible) {
      auto pt = tile.origin - camera;
      for (int j = std::max(0, -pt.y()); j < std::min(16, 192 - pt.y()); j++) {
        auto bits = tile.face.partial[j] & tile.face.solid[j];
        if (!bits)
          continue;
        for (int i = std::max(0, -pt.x()); i < std::min(16, 256 - pt.x()); i++)
          if (bits & (1 << i))
            visit(pt.x() + i, pt.y() + j);
      }
    }
  }
  void paint(QImage &art, const QImage &layers, QPoint camera) const {
    for (const auto &tile : visible) {
      auto pt = tile.origin - camera;
      int first = std::max(0, -pt.x()), last = std::min(16, 256 - pt.x());
      for (int j = std::max(0, -pt.y()); j < std::min(16, 192 - pt.y()); j++) {
        int y = pt.y() + j;
        auto tags = layers.constScanLine(y);
        for (int k = 0; k < 4; k++) {
          auto *dst = reinterpret_cast<QRgb *>(art.scanLine(4 * y + k));
          auto *src = reinterpret_cast<const QRgb *>(
              tile.face.color.constScanLine(4 * j + k));
          for (int i = first; i < last; i++) {
            int x = pt.x() + i, tag = tags[4 * x + 3];
            if (tile.face.solid[j] & (1u << i) ? tag != 68
                                               : tag != 66 && tag != 72)
              continue;
            for (int u = 0; u < 4; u++) {
              auto c = src[i * 4 + u];
              auto &out = dst[x * 4 + u];
              if (qAlpha(c) == 255) {
                out = c;
                continue;
              }
              if (!c)
                continue;
              auto blend = [&](int v, int b) {
                return v + (b * (255 - qAlpha(c)) + 127) / 255;
              };
              out =
                  qRgb(blend(qRed(c), qRed(out)), blend(qGreen(c), qGreen(out)),
                       blend(qBlue(c), qBlue(out)));
            }
          }
        }
      }
    }
  }
  // Place opaque terrain samples under the actors in the existing 8x pass.
  // A HUD mark, moving face or contact shadow can have modified the 4x
  // plate since paint(). Keep that result whenever its samples differ.
  // The fractional outer contour is already composited over live light.
  void detail(QImage &ink, const QImage &base, const QImage &layers,
              QPoint camera, QPoint crop) const {
    const QRect target = QRect(crop, ink.size() / 8) & QRect(0, 0, 256, 192);
    auto *pixels = ink.bits();
    for (const auto &tile : visible) {
      auto pos = tile.origin - camera;
      const auto region = target.translated(-pos) & QRect(0, 0, 16, 16);
      const auto &face = tile.face;
      if (region.isEmpty() || face.detail.isNull())
        continue;
      for (int j = region.top(); j <= region.bottom(); ++j) {
        int y = pos.y() + j;
        auto *tags = layers.constScanLine(y);
        int available = face.solid[j] & ~face.partial[j];
        for (int i = region.left(); i <= region.right(); ++i) {
          int x = pos.x() + i;
          if (!(available & (1 << i)) || tags[4 * x + 3] != 68)
            continue;
          for (int k = 0; k < 4; ++k) {
            auto *art = base.constScanLine(4 * y + k) + 16 * x;
            if (std::memcmp(art, face.color.constScanLine(4 * j + k) + 16 * i,
                            16)) {
              available &= ~(1 << i);
              break;
            }
          }
          if (!(available & (1 << i)))
            continue;
          for (int k = 0; k < 8; ++k)
            std::memcpy(pixels + (8 * (y - crop.y()) + k) * ink.bytesPerLine() +
                            32 * (x - crop.x()),
                        face.detail.constScanLine(8 * j + k) + 32 * i, 32);
        }
      }
    }
  }
};
} // namespace sd
