#pragma once

#include "rows.h"
#include <QImage>
#include <QPoint>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace sd {
namespace cave_detail {

constexpr int Width = 256, Height = 192, Scale = 4;
constexpr int DisplayWidth = Width * Scale, DisplayHeight = Height * Scale;

// Keep four fractional bits through the filter and both spline passes.
// The packed lanes have space for a normalized kernel with 256 total weight.
using Sample = uint64_t;
constexpr int Shift = 21;
constexpr Sample Lane = 0xfff;
constexpr Sample RgbLanes = Lane | (Lane << Shift) | (Lane << (2 * Shift));
constexpr Sample Round =
    128 * (1 | (Sample{1} << Shift) | (Sample{1} << (2 * Shift)));

inline Sample pack(int r, int g, int b) {
  return Sample(r) | (Sample(g) << Shift) | (Sample(b) << (2 * Shift));
}

inline int contrast(QRgb a, QRgb b) {
  return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                   std::abs(qBlue(a) - qBlue(b))});
}

// Blend the cubic B-spline with linear interpolation for a tighter edge.
// The weights sum to 256 at each output center, preserving flat paint.
inline Sample spline(Sample a, Sample b, Sample c, Sample d, int phase) {
  constexpr int weights[4][4] = {
      {13, 198, 45, 0}, {5, 153, 97, 1}, {1, 97, 153, 5}, {0, 45, 198, 13}};
  const auto &w = weights[phase];
  return ((a * w[0] + b * w[1] + c * w[2] + d * w[3] + Round) >> 8) & RgbLanes;
}

struct Diffuse {
  int r = 0, g = 0, b = 0, total = 0;

  void add(int red, int green, int blue, int weight) {
    r += red * weight;
    g += green * weight;
    b += blue * weight;
    total += weight;
  }

  Sample mean() const {
    return pack((r + total / 2) / total, (g + total / 2) / total,
                (b + total / 2) / total);
  }
};

using Surface = std::array<std::array<Sample, DisplayWidth>, Height>;
struct Scratch {
  QImage previousNear, previousFar;
  std::vector<int> equalNear, previousEqualNear;
  int previousArea = 0;
  std::array<std::array<Sample, Width>, Height> horizontal;
  Surface foreground, distant;
  std::array<std::array<unsigned short, DisplayWidth>, Height> coverage;
  std::array<std::array<unsigned short, Width>, Height> mask, support;
};

inline uint32_t roundingNoise(QPoint origin, int x) {
  uint32_t noise = uint32_t(origin.x() + x) * 0x1f123bb5u ^
                   uint32_t(origin.y()) * 0x05491333u;
  noise = (noise ^ (noise >> 16)) * 0x7feb352du;
  return (noise ^ (noise >> 15)) * 0x846ca68bu;
}

inline QRgb rgb(Sample color, uint32_t noise) {
  const int threshold = int(noise >> 28);
  return qRgb((int(color & Lane) + threshold) >> 4,
              (int((color >> Shift) & Lane) + threshold) >> 4,
              (int((color >> (2 * Shift)) & Lane) + threshold) >> 4);
}

} // namespace cave_detail

inline void sceneryLight(QImage &art, const QImage &layers,
                         const QImage &nearPlane, const QImage &farPlane,
                         int area, QPoint nearOrigin,
                         const std::array<QPoint, 192> &bonusOrigin) {
  using namespace cave_detail;
  const bool sky = area == 2;
  const bool gallery = area == 4;
  const bool twoPlanes = sky || gallery;
  if ((!twoPlanes && area != 3 && area != 6) ||
      art.size() != QSize(DisplayWidth, DisplayHeight) ||
      art.format() != QImage::Format_RGB32 ||
      layers.size() != QSize(Width, Height) ||
      layers.format() != QImage::Format_RGBA8888 ||
      nearPlane.size() != layers.size() ||
      nearPlane.format() != QImage::Format_RGB32 ||
      (twoPlanes && (farPlane.size() != layers.size() ||
                     farPlane.format() != QImage::Format_RGB32)))
    return;

  // The pre-BG2 capture includes opaque BG3 marks over BG1. The pre-BG3
  // capture has BG1 alone. The bonus rooms only use the pre-BG2 capture.

  // Resolve distant colors from BG1 alone even when a nearby arch
  // moves into the interpolation neighborhood. For the arch, filter
  // only its own samples. Empty space has zero contribution and the
  // coverage is reconstructed separately from the light.
  static thread_local Scratch scratch;
  auto &horizontal = scratch.horizontal;
  auto &mask = scratch.mask;
  auto &coverage = scratch.coverage;
  auto &wide = scratch.foreground;
  auto &back = scratch.distant;
  constexpr int radius = 3;
  constexpr int spatial[radius + 1] = {16, 12, 6, 2};

  // Camera holds are frequent. Retain only the intermediate fields and
  // compare the actual planes, since equal scroll registers can show a
  // different animation. Visibility and quantization remain live.
  const bool modeChanged = scratch.previousArea != area;
  const bool farChanged =
      twoPlanes && (modeChanged || scratch.previousFar != farPlane);

  // The pre-BG2 and pre-BG3 colors can coincide on an opaque BG3
  // sample. A visible tag 72 confirms that sample's coverage even
  // when the colors agree. Keep these exceptions in the cache key.
  auto &equalNear = scratch.equalNear;
  equalNear.clear();
  if (gallery) {
    for (int y = 0; y < Height; ++y) {
      const auto *tags = layers.constScanLine(y);
      const auto *near = reinterpret_cast<const QRgb *>(nearPlane.constScanLine(y));
      const auto *far = reinterpret_cast<const QRgb *>(farPlane.constScanLine(y));
      for (int x = 0; x < Width; ++x)
        if (tags[4 * x + 3] == 72 && near[x] == far[x])
          equalNear.push_back(y * Width + x);
    }
  }

  const bool nearChanged = modeChanged || farChanged ||
                           scratch.previousNear != nearPlane ||
                           equalNear != scratch.previousEqualNear;
  auto &support = scratch.support;
  if (nearChanged) {
    for (int y = 0; y < Height; y++) {
      auto *a = reinterpret_cast<const QRgb *>(nearPlane.constScanLine(y));
      auto *b = twoPlanes
                    ? reinterpret_cast<const QRgb *>(farPlane.constScanLine(y))
                    : nullptr;
      for (int x = 0; x < Width; x++)
        mask[y][x] = a[x] != (b ? b[x] : qRgb(0, 0, 0)) ? 256 : 0;
    }

    for (int index : equalNear)
      mask[index / Width][index % Width] = 256;
  }
  if (gallery && nearChanged) {
    // Estimate the continuous arch contour from the binary coverage
    // alone. The wider binomial kernel smooths the contour before
    // thresholding it back to a narrow transition. RGB stays separate.
    constexpr int kernel[] = {1, 6, 15, 20, 15, 6, 1};
    std::array<unsigned short, Width + 6> padded;
    for (int y = 0; y < Height; ++y) {
      const auto &row = mask[y];
      std::fill_n(padded.begin(), 3, row.front());
      std::copy(row.begin(), row.end(), padded.begin() + 3);
      std::fill_n(padded.end() - 3, 3, row.back());
      for (int x = 0; x < Width; ++x) {
        int sum = 0;
        for (int j = 0; j < 7; ++j)
          sum += padded[x + j] * kernel[j];
        horizontal[y][x] = sum >> 8;
      }
    }
    for (int y = 0; y < Height; ++y) {
      const Sample *rows[7];
      for (int j = -3; j <= 3; ++j)
        rows[j + 3] = horizontal[std::clamp(y + j, 0, Height - 1)].data();
      for (int x = 0; x < Width; ++x) {
        int sum = 0;
        for (int j = 0; j < 7; ++j)
          sum += int(rows[j][x]) * kernel[j];
        support[y][x] = (sum + 8) >> 4;
      }
    }
  } else if (!sky && nearChanged) {
    // The spline reads at most two native samples to either side.
    // Classify uniform neighborhoods once so held frames can skip
    // reconstructing their coverage. Reuse the filter's scratch.
    for (int y = 0; y < Height; ++y) {
      const auto &row = mask[y];
      int sum = 3 * row[0] + row[1] + row[2];
      for (int x = 0; x < Width; ++x) {
        horizontal[y][x] = sum;
        sum += row[std::min(x + 3, Width - 1)] - row[std::max(x - 2, 0)];
      }
    }
    for (int y = 0; y < Height; ++y) {
      const auto &a = horizontal[std::max(0, y - 2)];
      const auto &b = horizontal[std::max(0, y - 1)];
      const auto &c = horizontal[y];
      const auto &d = horizontal[std::min(Height - 1, y + 1)];
      const auto &e = horizontal[std::min(Height - 1, y + 2)];
      for (int x = 0; x < Width; ++x) {
        const auto sum = a[x] + b[x] + c[x] + d[x] + e[x];
        support[y][x] = sum == 0 ? 0 : sum == 25 * 256 ? 256 : 128;
      }
    }
  } else if (nearChanged) {
    // Preserve the coverage profile used for the outdoor clouds.
    for (int y = 0; y < Height; y++)
      for (int x = 0; x < Width; x++) {
        auto at = [&](int dx, int dy) -> int {
          return mask[std::clamp(y + dy, 0, Height - 1)]
                     [std::clamp(x + dx, 0, Width - 1)];
        };
        auto line = [&](int dy) {
          return at(-2, dy) + at(2, dy) + 4 * (at(-1, dy) + at(1, dy)) +
                 6 * at(0, dy);
        };
        support[y][x] =
            (line(-2) + line(2) + 4 * (line(-1) + line(1)) + 6 * line(0)) >> 8;
      }
  }
  auto filter = [&](const QImage &plane, Surface &output, bool masked) {
    // Spread nearby palette steps while keeping small rock facets and
    // their highlights. The painted gallery light has wider ramps.
    const int taps = sky ? radius : gallery ? 2 : 1;
    const int range = !twoPlanes ? 18 : (gallery && masked ? 27 : 35);
    auto color = [&](int y) {
      return reinterpret_cast<const QRgb *>(plane.constScanLine(y));
    };
    drawRows(0, Height, [&](int begin, int end) {
      for (int y = begin; y < end; ++y) {
        const QRgb *source = color(y);
        for (int x = 0; x < Width; ++x) {
          if (masked && !mask[y][x]) {
            horizontal[y][x] = 0;
            continue;
          }
          const QRgb center = source[x];
          Diffuse sum;
          for (int j = -taps; j <= taps; ++j) {
            const int nx = std::clamp(x + j, 0, Width - 1);
            if (masked && !mask[y][nx])
              continue;
            const QRgb tap = source[nx];
            const int weight = spatial[std::abs(j)] *
                               std::max(0, range - contrast(center, tap));
            sum.add(qRed(tap) << 4, qGreen(tap) << 4, qBlue(tap) << 4, weight);
          }
          horizontal[y][x] = sum.mean();
        }
      }
    });
    drawRows(0, Height, [&](int begin, int end) {
      for (int y = begin; y < end; ++y) {
        const QRgb *source[2 * radius + 1];
        const Sample *soft[2 * radius + 1];
        for (int j = -taps; j <= taps; ++j) {
          const int ny = std::clamp(y + j, 0, Height - 1);
          source[j + radius] = color(ny);
          soft[j + radius] = horizontal[ny].data();
        }
        std::array<Sample, Width> diffuse;
        for (int x = 0; x < Width; ++x) {
          if (masked && !mask[y][x]) {
            diffuse[x] = 0;
            continue;
          }
          const QRgb center = source[radius][x];
          Diffuse sum;
          for (int j = radius - taps; j <= radius + taps; ++j) {
            const Sample c = soft[j][x];
            if (masked && !mask[std::clamp(y + j - radius, 0, Height - 1)][x])
              continue;
            const QRgb tap = source[j][x];
            const int weight = spatial[std::abs(j - radius)] *
                               std::max(0, range - contrast(center, tap));
            sum.add(int(c & Lane), int((c >> Shift) & Lane),
                    int((c >> (2 * Shift)) & Lane), weight);
          }
          diffuse[x] = sum.mean();
        }
        for (int x = 0; x < DisplayWidth; ++x) {
          const int base = (x + 2) / 4 - 2;
          const int a = std::max(0, base),
                    b = std::clamp(base + 1, 0, Width - 1),
                    c = std::min(base + 2, Width - 1),
                    d = std::min(base + 3, Width - 1);
          int phase = (x + 2) & 3;
          output[y][x] =
              spline(diffuse[a], diffuse[b], diffuse[c], diffuse[d], phase);
          if (masked)
            coverage[y][x] =
                spline(mask[y][a], mask[y][b], mask[y][c], mask[y][d], phase);
        }
      }
    });
  };
  if (farChanged) {
    filter(farPlane, back, false);
    scratch.previousFar = farPlane.copy();
  } else if (modeChanged && !twoPlanes) {
    scratch.previousFar = {};
  }
  if (nearChanged) {
    filter(nearPlane, wide, true);
    scratch.previousNear = nearPlane.copy();
    scratch.previousEqualNear.swap(equalNear);
  }
  scratch.previousArea = area;
  auto *pixels = reinterpret_cast<QRgb *>(art.bits());
  const int stride = art.bytesPerLine() / sizeof(QRgb);
  drawRows(0, DisplayHeight, [&](int begin, int end) {
    for (int y = begin; y < end; ++y) {
      const int base = (y + 2) / 4 - 2;
      const int a = std::max(0, base), b = std::clamp(base + 1, 0, Height - 1),
                c = std::min(base + 2, Height - 1),
                d = std::min(base + 3, Height - 1);
      const int phase = (y + 2) & 3;
      const int oy = y / 4;
      const int dy = 2 * (y & 3) - 3;
      const int yy = std::clamp(oy + (dy > 0 ? 1 : -1), 0, Height - 1);
      const auto *tags = layers.constScanLine(oy);
      const QPoint bg1 = bonusOrigin[oy] * 4 + QPoint(0, y & 3);
      const QPoint bg3 = nearOrigin * 4 + QPoint(0, y);
      auto *row = pixels + stride * y;
      for (int x = 0; x < DisplayWidth; x += 4) {
        const int tag = tags[x + 3];
        if (tag != 66 && (!twoPlanes || tag != 72))
          continue;
        const QPoint anchor = tag == 66 ? bg1 : bg3;
        const int ox = x / 4;
        const int inside = support[oy][ox];
        // This kernel changes by at most 80 per native sample along
        // either axis. Interpolating up to 3/8 of each can move the
        // center by at most 60, so skip the settled ends of the ramp.
        const bool galleryEdge = gallery && inside > 48 && inside < 208;
        int left = 0, center = 0, right = 0;
        if (galleryEdge) {
          const int wy = std::abs(dy);
          auto vertical = [&](int nx) {
            return support[oy][nx] * (8 - wy) + support[yy][nx] * wy;
          };
          left = vertical(std::max(0, ox - 1));
          center = vertical(ox);
          right = vertical(std::min(Width - 1, ox + 1));
        }
        const bool mixed = gallery ? inside > 48 && inside != 256 : inside == 128;
        for (int i = x; i < x + 4; ++i) {
          auto sample = [&](const auto &field) {
            return spline(field[a][i], field[b][i], field[c][i], field[d][i],
                          phase);
          };
          if (!sky) {
            const int alpha = mixed ? int(sample(coverage)) : inside;
            int weight = std::clamp((alpha - 64) * 2, 0, 256);
            if (galleryEdge) {
              const int dx = 2 * (i & 3) - 3, wx = std::abs(dx);
              const int contour = center * (8 - wx) + (dx < 0 ? left : right) * wx;
              weight = std::clamp((contour - 128 * 64 + 4) / 8 + 128, 0, 256);
            } else if (gallery) {
              weight = inside >= 208 ? 256 : 0;
            }
            if (!weight || !alpha) {
              row[i] = gallery ? rgb(sample(back), roundingNoise(bg1, i))
                               : qRgb(0, 0, 0);
              continue;
            }
            const Sample front = sample(wide);
            const QPoint frontOrigin = gallery ? bg3 : bg1;
            if (alpha == 256 && weight == 256) {
              row[i] = rgb(front, roundingNoise(frontOrigin, i));
              continue;
            }
            const Sample under = gallery && weight < 256 ? sample(back) : 0;
            const int gain = (weight * 256 + alpha / 2) / alpha;
            auto mix = [&](int shift) {
              const int v = int((front >> shift) & Lane) * gain +
                            int((under >> shift) & Lane) * (256 - weight);
              return std::min(4080, (v + 128) >> 8);
            };
            const QPoint origin = weight >= 128 ? frontOrigin : bg1;
            row[i] = rgb(pack(mix(0), mix(Shift), mix(2 * Shift)),
                         roundingNoise(origin, i));
            continue;
          }
          // Deterministic sub-LSB stochastic rounding in the native
          // plane's own coordinates. Integer channels stay exact.
          const uint32_t noise = roundingNoise(anchor, i);
          if (tag == 66) {
            row[i] = rgb(sample(back), noise);
            continue;
          }
          if (!inside) {
            row[i] = rgb(sample(back), noise);
            continue;
          }
          Sample front = sample(wide);
          if (inside == 256) {
            row[i] = rgb(front, noise);
            continue;
          }
          // Bilinear subpixel support on the smoothed edge.
          const int dx = 2 * (i & 3) - 3;
          const int xx = std::clamp(ox + (dx > 0 ? 1 : -1), 0, Width - 1);
          const int wx = std::abs(dx), wy = std::abs(dy);
          int k =
              (((8 - wx) * inside + wx * support[oy][xx]) * (8 - wy) +
               ((8 - wx) * support[yy][ox] + wx * support[yy][xx]) * wy + 32) >>
              6;
          int alpha = int(sample(coverage));
          // Keep the cloud profile inside the confirmed BG3 edge.
          int weight = std::clamp((k - 126) * 4, 0, 256);
          Sample under = sample(back);
          if (!weight || !alpha) {
            row[i] = rgb(under, noise);
            continue;
          }
          int gain = (weight * 256 + alpha / 2) / alpha;
          auto mix = [&](int shift) {
            int v = int((front >> shift) & Lane) * gain +
                    int((under >> shift) & Lane) * (256 - weight);
            return std::min(4080, (v + 128) >> 8);
          };
          row[i] = rgb(pack(mix(0), mix(Shift), mix(2 * Shift)), noise);
        }
      }
    }
  });
}
} // namespace sd
