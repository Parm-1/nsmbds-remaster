#pragma once
#include <QImage>
#include <algorithm>
#include <array>
#include <cmath>

namespace sd::wii_surface {
// GX stores a four-texel gutter around each 24x24 tile. This buffer
// holds just the playable faces, with holes in the ID range available
// for material-specific variants. The 7-bit map sentinel is 127.
constexpr int N = 24;
struct Cell {
  QRgb color[N][N]{};
};
using Atlas = std::array<Cell, 0x76>;
constexpr quint64 Meadow = quint64(1) << 63;
// A joint has two different problems: the broad difference in light across
// the two faces and the fine edge at the cut. Diffuse just the difference
// into both sides. Keep the original detail, opacity and exterior silhouette.
constexpr int Border = 7, Span = N + 2 * Border;
using Patch = QRgb[Span][Span];
template <bool Vertical> inline void connect(Patch &patch, int cut) {
  auto at = [&](int i, int j) -> QRgb & {
    return Vertical ? patch[j][i] : patch[i][j];
  };
  struct RGB {
    float r = 0, g = 0, b = 0;
  };
  RGB diff[Span]{}, filtered[Span]{};
  for (int j = 0; j < Span; j++) {
    auto a = at(cut - 1, j), b = at(cut, j);
    if (qAlpha(a) < 250 || qAlpha(b) < 250)
      continue;
    diff[j] = {float(qRed(b) - qRed(a)), float(qGreen(b) - qGreen(a)),
               float(qBlue(b) - qBlue(a))};
  }
  constexpr float falloff[] = {.39f, .155f, .035f};
  for (int k = 0; k < int(std::size(falloff)); ++k) {
    for (int j = 0; j < Span; ++j) {
      auto &a = at(cut - 1 - k, j), &b = at(cut + k, j);
      const auto d = diff[j];
      auto adjust = [&](QRgb c, float strength) {
        if (qAlpha(c) != 255)
          return c;
        auto channel = [&](int v, float delta) {
          return std::clamp(qRound(v + strength * delta), 0, 255);
        };
        return qRgb(channel(qRed(c), d.r), channel(qGreen(c), d.g),
                    channel(qBlue(c), d.b));
      };
      a = adjust(a, falloff[k]);
      b = adjust(b, -falloff[k]);
      auto p = diff[std::max(0, j - 1)], q = diff[std::min(Span - 1, j + 1)];
      filtered[j] = {.25f * (p.r + 2 * d.r + q.r), .25f * (p.g + 2 * d.g + q.g),
                     .25f * (p.b + 2 * d.b + q.b)};
    }
    std::copy_n(filtered, Span, diff);
  }
}

// Recover intermediate shades inside a painted face. A 5-bit color step
// in the source can cover seven display pixels. Weight similar taps only,
// leaving holes, the outline and high-contrast seams out of the average.
inline void finishPaint(Patch &out, const Patch &in, bool meadow) {
  const int span = meadow ? 33 : 17;
  for (int y = Border - 2; y < Border + N + 2; ++y)
    for (int x = Border - 2; x < Border + N + 2; ++x) {
      const auto c = in[y][x];
      if (qAlpha(c) != 255) {
        out[y][x] = c;
        continue;
      }
      int sum = 0, r = 0, g = 0, b = 0;
      float slope = 0;
      for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
          const auto p = in[y + j][x + i];
          if (qAlpha(p) != 255)
            continue;
          const int dr = qRed(p) - qRed(c), dg = qGreen(p) - qGreen(c),
                    db = qBlue(p) - qBlue(c);
          const int spatial = (2 - std::abs(i)) * (2 - std::abs(j));
          // Model the darker crevices as recessed, with light from the
          // upper left. Limit steep steps so a white chip casts no halo.
          if (!meadow)
            slope += (j + .55f * i) * spatial * std::clamp(dg, -36, 36);
          const int delta =
              std::max({std::abs(dr), std::abs(dg), std::abs(db)});
          const int w = spatial * std::clamp(span - delta, 0, span / 2);
          sum += w;
          r += w * dr;
          g += w * dg;
          b += w * db;
        }
      const float light = std::clamp(slope * .10f, -12.f, 12.f);
      auto ch = [&](int value, int delta) {
        return std::clamp(qRound(value + float(delta) / sum + light), 0, 255);
      };
      out[y][x] = qRgb(ch(qRed(c), r), ch(qGreen(c), g), ch(qBlue(c), b));
    }
}

// Read a complete 3x3 neighborhood in Wii source space. Empty slots are
// transparent, then extended from touching faces at the outer boundary.
// Only sample the painted surface and its continuation at open edges.
inline QImage bake(const Atlas &atlas, quint64 key) {
  constexpr int Size = 128;
  QImage image(Size, Size, QImage::Format_ARGB32_Premultiplied);
  if (image.isNull())
    return {};
  const bool meadow = key & Meadow;
  int ids[3][3];
  for (auto &row : ids)
    for (auto &id : row) {
      id = int(key & 127);
      key >>= 7;
    }
  Patch raw;
  for (int y = 0; y < Span; y++)
    for (int x = 0; x < Span; x++) {
      const int ix = x + N - Border, iy = y + N - Border;
      int tx = ix / N, ty = iy / N;
      int id = ids[ty][tx];
      raw[y][x] = id < 127 ? atlas[id].color[iy % N][ix % N] : 0;
    }
  for (int edge : {Border, Border + N})
    connect<true>(raw, edge);
  for (int edge : {Border, Border + N})
    connect<false>(raw, edge);
  // Clamp only the absent exterior gutter, after joining both axes.
  for (int y = Border - 3; y < Border + N + 3; y++)
    for (int x = Border - 3; x < Border + N + 3; x++) {
      int tx = (x + N - Border) / N, ty = (y + N - Border) / N;
      if (ids[ty][tx] != 127)
        continue;
      // All touching tiles must agree on an absent diagonal tap. Find
      // the nearest source in map order, preferring greater coverage on
      // ties. Never sample a previously extrapolated texel.
      int best = 19;
      QRgb chosen = 0;
      for (int j = y - 3; j <= y + 3; j++)
        for (int i = x - 3; i <= x + 3; i++) {
          if (ids[(j + N - Border) / N][(i + N - Border) / N] == 127)
            continue;
          const int distance = (j - y) * (j - y) + (i - x) * (i - x);
          if (distance < best ||
              (distance == best && qAlpha(raw[j][i]) > qAlpha(chosen))) {
            chosen = raw[j][i];
            best = distance;
          }
        }
      raw[y][x] = chosen;
    }
  Patch surface;
  finishPaint(surface, raw, meadow);

  // Estimate the two colors at a painted edge from the first three
  // moments of the local values. With dark and light in proportions
  // 1-p and p, variance is p(1-p) times the squared interval and
  // skew / variance is (1-2p) times the interval. Tighten p around
  // the midpoint. Low variance leaves the original gradient intact.
  struct Paint {
    float r, g, b, a, lr, lg, lb, cube;
    void add(const Paint &p, float w) {
      r += w * p.r;
      g += w * p.g;
      b += w * p.b;
      a += w * p.a;
      lr += w * p.lr;
      lg += w * p.lg;
      lb += w * p.lb;
      cube += w * p.cube;
    }
  };
  struct Kernel {
    int start;
    float w[4];
  };
  static constexpr auto taps = [] {
    std::array<Kernel, Size> list{};
    for (int i = 0; i < Size; ++i) {
      const float p = Border + (i + .5f) * N / Size - .5f;
      const float v = p - int(p), u = 1 - v;
      constexpr float k = .79f;
      list[i] = {int(p) - 1,
                 {k * u * u * u / 6,
                  (1 - k) * u + k * (4 - 6 * v * v + 3 * v * v * v) / 6,
                  (1 - k) * v + k * (4 - 6 * u * u + 3 * u * u * u) / 6,
                  k * v * v * v / 6}};
    }
    return list;
  }();

  const float red = meadow ? .50f : 0.f;
  // Subtract the local midtone for precision. On turf the red channel
  // separates grass and ochre even when both have the same brightness.
  auto guide = [red](float r, float g) { return g - red * r; };
  Paint field[Span][Span];
  for (int y = Border - 2; y < Border + N + 2; ++y)
    for (int x = Border - 2; x < Border + N + 2; ++x) {
      const auto c = surface[y][x];
      const float r = qRed(c), g = qGreen(c), b = qBlue(c), a = qAlpha(c);
      const float l = guide(r, g) - 80;
      field[y][x] = {r, g, b, a, l * r, l * g, l * b, l * l * l};
    }
  Paint strip[Span][Size];
  for (int y = Border - 2; y < Border + N + 2; ++y)
    for (int x = 0; x < Size; ++x) {
      Paint p{};
      for (int i = 0; i < 4; ++i)
        p.add(field[y][taps[x].start + i], taps[x].w[i]);
      strip[y][x] = p;
    }
  for (int y = 0; y < Size; ++y) {
    auto *dest = reinterpret_cast<QRgb *>(image.scanLine(y));
    const auto &ky = taps[y];
    for (int x = 0; x < Size; ++x) {
      Paint p{};
      for (int j = 0; j < 4; ++j)
        p.add(strip[ky.start + j][x], ky.w[j]);
      const int alpha = std::clamp(qRound(127.5f + 5 * (p.a - 127.5f)), 0, 255);
      if (!alpha) {
        dest[x] = 0;
        continue;
      }
      const float mean = guide(p.r, p.g) - 80;
      const float second = guide(p.lr, p.lg) - 80 * mean;
      const float v = std::max(0.f, second - mean * mean);
      const float inv = 1 / (v + 20);
      const float asymmetry =
          (p.cube - mean * (3 * second - 2 * mean * mean)) * inv;
      constexpr float gain = 5.8f;
      const float stretch =
          gain * std::sqrt((asymmetry * asymmetry + 4 * v + 1) /
                           (gain * gain * asymmetry * asymmetry + 4 * v + 1));
      const float amount =
          p.a < 254.9f ? 0.f : -.5f * asymmetry * (stretch - 1) * inv;
      const float scale = alpha / p.a;
      auto ch = [&](float value, float cross) {
        return std::clamp(
            qRound((value + amount * (cross - mean * value)) * scale), 0,
            alpha);
      };
      dest[x] = qRgba(ch(p.r, p.lr), ch(p.g, p.lg), ch(p.b, p.lb), alpha);
    }
  }
  return image;
}
} // namespace sd::wii_surface
