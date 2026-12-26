#pragma once
#include "actor_ink.h"
#include "wire.h"
#include <array>
#include <vector>

namespace sd {
// ActorPack already encodes a complete static atlas address in U, V and
// the pose tag. Cache just the color samples inside that cell. Position,
// fractional shift, priority, coverage and the surface underneath are live.
class PoseSamples {
  static constexpr unsigned Bits = 14;
  struct Cell {
    QRgb pixels[8 * 8];
  };
  std::array<unsigned, 1 << Bits> keys{};
  std::array<Cell, 1 << Bits> cells;
  qint64 atlas = 0;

public:
  void begin(const ActorPack &pack) {
    // The fallback Koopa artist can repaint its atlas on a palette change.
    const auto id = pack.atlas.cacheKey();
    if (atlas != id) {
      keys.fill(0);
      atlas = id;
    }
  }

  const QRgb *get(const ActorPack &pack, const uint8_t *info, bool daylight,
                  int scale) {
    // Affine shell tags refer to a per-frame matrix, not a fixed pose.
    if ((info[3] & 224) == 160)
      return nullptr;
    const unsigned key = info[0] | (info[1] << 8) | (info[3] << 16) |
                         (daylight << 24) | (scale << 25);
    const unsigned slot = (key * 2654435769u) >> (32 - Bits);
    auto *dst = cells[slot].pixels;
    if (keys[slot] != key) {
      for (int j = 0; j < scale; ++j)
        for (int k = 0; k < scale; ++k)
          dst[j * scale + k] = actorInk(pack, info, k, j, daylight, scale);
      keys[slot] = key;
    }
    return dst;
  }
};

struct Enemies {
  // Keep the original Goomba family bit and expose individual poses to
  // the route probe. An emitted bit requires at least one painted sample.
  static constexpr unsigned Goomba = 1, Koopa = 2, Other = 4;
  static constexpr unsigned FlattenedCel = 8;
  static constexpr unsigned StompInk = 1u << 3;
  static constexpr unsigned UnknownGoomba = GoombaFrames::unknown;
  struct Stamp {
    uint8_t x, y;
    uint16_t rank;
    uint8_t info[4], shift, goombaCel;
  };
  std::vector<Stamp> stamps;
  PoseSamples samples;
  GoombaFrames paletteCheck;
  uint8_t tags[192][256];
  unsigned replaced = 0;
  unsigned covered = 0, types = 0;

  static bool simpleBlend(const Artwork &a) {
    // The clean stack lacks the third source needed by alternate
    // color effects. Keep those frames on their original sprite path.
    for (auto b : a.tiles.blend) {
      const int second = b & 0x3e00;
      if (((b & 0xc0) && (b & 0x3e)) || (second && second != 0x3e00))
        return false;
    }
    return true;
  }

  unsigned goombaCel(const Sprite &o, const uint16_t *attr, unsigned disp) {
    const auto key = paletteCheck.lookup(attr, o.pixels, 1023, disp, o.palette);
    if (key != FlattenedCel)
      return key;
    // The shared lookup leaves the flattened cel's palette unchecked.
    // Match only its effective colors from the native DS stomp.
    uint64_t ink = 14695981039346656037ULL;
    for (auto i : o.pixels)
      ink = (ink ^ (i ? o.palette[i] : 0)) * 1099511628211ULL;
    return ink == 0x1fc0831940eef178ULL ? key : UnknownGoomba;
  }

  void prepare(ActorPack &pack, const Artwork &a, bool enabled) {
    pack.beginFrame();
    replaced = covered = 0;
    stamps.clear();
    enabled &= simpleBlend(a);
    const auto &objects = a.tiles.objects;
    // The producer marks attributes, pixels and palette unstable if any of
    // them change during display. Cache classification for stable slots.
    int goombaCels[128];
    std::fill_n(goombaCels, 128, -1);
    // Replay the original back-to-front sprite order. A row method
    // accepts a cel only by its content, never by its address or slot.
    for (int y = 0; y < 192; ++y) {
      const auto &line = a.planes.lines[y];
      const auto start = stamps.size();
      if (!line.valid)
        continue;
      std::copy_n(line.layer, 256, tags[y]);
      if (!enabled || !y)
        continue;
      bool matched[128]{};
      for (int priority = 3; priority >= 0; --priority)
        for (int id = 127; id >= 0; --id) {
          const auto &o = objects.slotsById[id];
          if (o.status != 1 || o.overlaps ||
              !(o.lines[y / 32] & (1u << (y % 32))) ||
              ((o.attr[2] >> 10) & 3) != priority)
            continue;
          // Pixels were copied in OBJ tile order from the mapped base.
          // Rebase the tile index while retaining palette and priority.
          uint16_t attr[] = {o.attr[0], o.attr[1],
                             uint16_t(o.attr[2] & 0xfc00)};
          uint16_t mask[65]{};
          int w = o.width, h = o.height;
          unsigned cel = UnknownGoomba;
          if (attr[0] & 0x100) {
            if (w == 16 && h == 16)
              pack.affineShell(y, o.x, attr, o.pixels, 1023, line.disp,
                               o.palette, o.matrix, mask);
            if (w == 32 && h == 32)
              pack.miniRow(y, o.x, attr, o.pixels, 1023, line.disp, o.palette,
                           o.matrix, mask);
          } else {
            if (w == 32 && h == 32) {
              if (goombaCels[id] < 0)
                goombaCels[id] = goombaCel(o, attr, line.disp);
              cel = goombaCels[id];
              if (cel < UnknownGoomba)
                pack.row(y, id, o.x, attr, o.pixels, 1023, line.disp, mask);
            } else if (w == 16 && h == 32)
              pack.koopaRow(y, id, o.x, attr, o.pixels, 1023, line.disp,
                            o.palette, mask);
            else if (w == 16 && h == 16)
              pack.shellRow(y, o.x, attr, o.pixels, 1023, line.disp, o.palette,
                            mask);
            if (!mask[64])
              pack.revivalRow(y, o.x, w, h, attr, o.pixels, 1023, line.disp,
                              o.palette, mask);
          }
          if (mask[64] != 2)
            continue;
          matched[id] = true;
          for (int k = 0; k < 32; ++k)
            if (mask[k] && unsigned(o.x + k) < 256) {
              int x = o.x + k;
              Stamp stamp{uint8_t(x), uint8_t(y), uint16_t(128 * priority + id),
                          {},         0,          uint8_t(cel)};
              std::copy_n(pack.map.constScanLine(y) + 4 * x, 4, stamp.info);
              unsigned tag = stamp.info[3];
              if (cel < UnknownGoomba || (tag >= 192 && tag < 230))
                stamp.shift = o.fractionX >> 10;
              stamps.push_back(stamp);
            }
        }
      const auto &row = objects.rows[y];
      for (int x = 0; x < 256; ++x) {
        int winner = row.rank[x];
        bool removed = winner < 512 && matched[winner % 128] &&
                       (line.layer[x] == 16 || line.layer[x] == 80);
        if (removed) {
          tags[y][x] = row.layer[x];
          ++replaced;
        }
      }
      // Keep each contributing mask, so a transparent edge of one HD
      // silhouette still exposes the next actor at the finer resolution.
      auto end = std::remove_if(
          stamps.begin() + start, stamps.end(), [&](const Stamp &stamp) {
            int x = stamp.x;
            auto blocked = [&](int dest) {
              return dest >= 256 || stamp.rank / 128 >= row.limit[dest] ||
                     (tags[y][dest] == line.layer[dest] &&
                      row.rank[dest] < stamp.rank);
            };
            return blocked(x) && (!stamp.shift || blocked(x + 1));
          });
      stamps.erase(end, stamps.end());
    }
    covered = unsigned(stamps.size());
  }

  void contacts(ActorPack &pack, const Artwork &a) const {
    bool used[128]{};
    for (const auto &stamp : stamps) {
      const int id = stamp.rank % 128;
      if (used[id])
        continue;
      auto &row = a.planes.lines[stamp.y];
      if ((row.owner[stamp.x] & 64) && stamp.rank / 128 > (row.cnt[0] & 3))
        continue;
      if (qAlpha(actorInk(pack, stamp.info, 2, 2, false)) < 128)
        continue;
      used[id] = true;
      const auto &o = a.tiles.objects.slotsById[id];
      int tag = stamp.info[3];
      if (o.attr[0] & 0x100)
        continue;
      int foot = (o.attr[0] & 255) + o.height;
      if (stamp.goombaCel != UnknownGoomba)
        pack.spawn.contact(o.x + 16, foot, 8, true);
      else if (tag >= 192 && tag < 230 && !(o.attr[1] & 0x2000))
        pack.spawn.contact(o.x + 8, foot, 6.5f, true);
      else if (tag >= 232 && tag <= 235)
        pack.spawn.contact(o.x + 8, foot, 7, true);
    }
  }

  void background(const Artwork &a, int y, uint32_t *rgb) const {
    auto &row = a.planes.lines[y];
    std::copy_n(row.rgb, 256, rgb);
    if (replaced)
      for (int x = 0; x < 256; ++x)
        if (tags[y][x] != row.layer[x])
          rgb[x] = a.tiles.objects.rows[y].rgb[x];
  }

  void paint(ActorPack &pack, const Artwork &a, bool front, bool daylight,
             QImage &canvas, QRect bounds) {
    const int scale = canvas.width() / bounds.width();
    if (!covered)
      return;
    samples.begin(pack);
    for (const auto &stamp : stamps) {
      int x = stamp.x, y = stamp.y;
      if ((stamp.rank / 128 <= (a.planes.lines[y].cnt[0] & 3)) != front)
        continue;
      const int shift = stamp.shift * (scale / 4);
      const auto *cached = samples.get(pack, stamp.info, daylight, scale);
      for (int j = 0; j < scale; ++j) {
        auto *dst = reinterpret_cast<QRgb *>(
                        canvas.scanLine((y - bounds.y()) * scale + j)) +
                    scale * (x - bounds.x());
        for (int k = 0; k < scale; ++k) {
          int dest = x + (k + shift) / scale;
          const auto &row = a.tiles.objects.rows[y];
          if (dest >= 256 || stamp.rank / 128 >= row.limit[dest] ||
              (tags[y][dest] == a.planes.lines[y].layer[dest] &&
               row.rank[dest] < stamp.rank))
            continue;
          QRgb c = cached ? cached[j * scale + k]
                          : actorInk(pack, stamp.info, k, j, daylight, scale);
          if (!qAlpha(c))
            continue;
          int tag = stamp.info[3];
          if (stamp.goombaCel < UnknownGoomba) {
            types |= Goomba;
            if (stamp.goombaCel >= FlattenedCel)
              types |= StompInk << (stamp.goombaCel - FlattenedCel);
          } else
            types |= (tag >= 192 && tag < 230) ? Koopa : Other;
          auto over = [&](int fg, int bg) {
            return std::min(255, fg + (bg * (255 - qAlpha(c)) + 127) / 255);
          };
          QRgb &pixel = dst[k + shift];
          pixel = qRgba(
              over(qRed(c), qRed(pixel)), over(qGreen(c), qGreen(pixel)),
              over(qBlue(c), qBlue(pixel)), over(qAlpha(c), qAlpha(pixel)));
        }
      }
    }
  }
};
} // namespace sd
