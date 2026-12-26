#pragma once
#include "actors.h"
#include "ink.h"

namespace sd {
namespace actor_detail {
// OpenGL linear filtering uses half-integer texel centers. Keep the
// interpolation in premultiplied byte space, as uploaded by v145.
inline QVector4D sample(const QImage &atlas, float x, float y) {
  x = std::clamp(x, .5f, atlas.width() - .5f) - .5f;
  y = std::clamp(y, .5f, atlas.height() - .5f) - .5f;
  const int x0 = int(x), y0 = int(y);
  const int x1 = std::min(x0 + 1, atlas.width() - 1);
  const int y1 = std::min(y0 + 1, atlas.height() - 1);
  auto read = [](const uchar *row, int column) {
    const auto *p = row + 4 * column;
    return QVector4D(p[0], p[1], p[2], p[3]);
  };
  auto row = [&](int line) {
    const auto *p = atlas.constScanLine(line);
    return (1 - (x - x0)) * read(p, x0) + (x - x0) * read(p, x1);
  };
  return (1 - (y - y0)) * row(y0) + (y - y0) * row(y1);
}

inline QVector4D gradeWalk(const QVector4D &pose) {
  const float alpha = pose.w() / 255;
  const float r = std::clamp(pose.x() / alpha, 0.f, 255.f);
  const float g = std::clamp(pose.y() / alpha, 0.f, 255.f);
  const float b = std::clamp(pose.z() / alpha, 0.f, 255.f);
  auto smooth = [](float x) {
    float t = std::clamp((x - 12) / 44, 0.f, 1.f);
    return t * t * (3 - 2 * t);
  };
  const float green = smooth(g - std::max(r, b));
  const float red = smooth(r - 2 * g) * smooth(r - b);
  const float gold =
      smooth(std::min(g, r) - b) * smooth(2 * g - r) * (1 - green);
  const float dr = .108f * green * g - .09f * red * r - .087f * gold * r;
  const float dg = .144f * green * g - .46f * red * g - .108f * gold * g;
  const float db = -.54f * green * b + .077f * red * r + .023f * gold * r;
  return {alpha * std::clamp(r + dr, 0.f, 255.f),
          alpha * std::clamp(g + dg, 0.f, 255.f),
          alpha * std::clamp(b + db, 0.f, 255.f), pose.w()};
}
} // namespace actor_detail

// A top-down sample from the layered, mask-only ActorPack map.
// Before coverage() the blue byte can still hold the Goomba proxy color.
inline QRgb actorInk(const ActorPack &pack, const unsigned char *info, int k,
                     int j, bool daylight, int scale = 4) {
  const int u = info[0], v = info[1], tag = info[3];
  if (!(tag & 128) || pack.atlas.isNull())
    return 0;

  const bool flipX = u & 32, flipY = v & 32;
  const float subX = (k + .5f) / scale, subY = (j + .5f) / scale;
  const float localX = (u & 31) + (flipX ? 1 - subX : subX);
  const float localY = (v & 31) + (flipY ? 1 - subY : subY);
  const bool koopaWalk = tag >= 192 && tag < 230;

  // The regular Goomba grid also contains the packed stomp in row zero.
  float x = (u >> 6) * 256 + localX * 8;
  float y = (v >> 6) * 256 + localY * 8;
  if ((tag >= 129 && tag <= 140) || tag >= 240) {
    const bool turtle = tag >= 240;
    const int id = (tag - (turtle ? 240 : 129)) * 16 + (u >> 6) + 4 * (v >> 6);
    if (turtle) {
      x = (id % 21) * 96 + std::clamp(localX * 6, .5f, 95.5f);
      y = 3328 + (id / 21) * 192 + std::clamp(localY * 6, .5f, 191.5f);
    } else {
      x = (id % 16) * 128 +
          std::clamp((localX - 5) * (128.f / 22), .5f, 127.5f);
      y = 1792 + (id / 16) * 128 +
          std::clamp((localY - 12) * (128.f / 20), .5f, 127.5f);
    }
  } else if (tag >= 144 && tag < 158) {
    // Revival poses and the two regular Goomba pivots share this grid.
    const int id = tag - 144;
    x = 1024 + (id % 4) * 256 + std::clamp(localX * 8, .5f, 255.5f);
    y = (id / 4) * 256 + std::clamp(localY * 8, .5f, 255.5f);
  } else if (tag == 158 || tag == 159) {
    // Mini Goomba affine mapping uses its own center and signed scale.
    const float mx =
        16 + ((u & 31) + subX - 16.5f) * (flipX ? -482 : 481) / 256;
    const float my = 16 + (localY - 16.5f) * 481 / 256;
    if (mx < 0 || mx >= 32 || my < 0 || my >= 32)
      return 0;
    x = (tag == 159 ? 1024 + ((u >> 6) - 1) * 256 : (u >> 6) * 256) +
        std::clamp(mx * 8, .5f, 255.5f);
    y = (tag == 159 ? 768 : (v >> 6) * 256) + std::clamp(my * 8, .5f, 255.5f);
  } else if ((tag & 224) == 160) {
    const int index = tag & 31;
    if (index >= pack.matrixCount)
      return 0;
    const auto &m = pack.shellMatrices[index];
    const int palette = (v >> 6) & 1;
    const float inverted = std::max(0.f, -m.w());
    const float crown = pack.shellTrim[3 + 4 * palette] / 8;
    const float dx = localX - 16.5f;
    const float dy =
        localY - 16.5f - std::max(0.f, crown - 1) * inverted * inverted;
    const float sx = 8.5f + m.x() * dx + m.y() * dy;
    const float sy = 8.5f + m.z() * dx + m.w() * dy;
    if (sx < 0 || sx >= 16 || sy < 0 || sy >= 16)
      return 0;
    const auto origin = ActorPack::koopaOrigin(ActorPack::shellFrame + 3);
    x = origin.x() + std::clamp(sx * 8, .5f, 127.5f);
    y = origin.y() + palette * 128 + std::clamp(sy * 8, .5f, 127.5f);
  } else if (tag & 64) {
    int frame = (tag & 63) | (u & 64);
    float ly = std::clamp(localY * 8, .5f, 255.5f);
    const int tick = v >> 6;
    if (koopaWalk && (u & 128)) {
      frame = 112 + 7 * ((tag - 192) / 19) + tick + ((u & 64) >> 4);
    } else if (frame < 38 && tick > 0) {
      frame = 48 + (tick - 1) * 32 + (frame / 19) * 16 + frame % 19;
    } else if (frame >= int(ActorPack::shellFrame)) {
      const int base = (v & 16) * 8;
      if (frame < int(ActorPack::shellFrame + ActorPack::shellAngles) &&
          flipY) {
        ly += pack.shellTrim[frame - ActorPack::shellFrame + ((v & 16) >> 2)];
        if (ly >= base + 128)
          return 0;
      }
      ly = std::clamp(ly, base + .5f, base + 127.5f);
    }
    const auto origin = ActorPack::koopaOrigin(frame);
    x = origin.x() + std::clamp(localX * 8, .5f, 127.5f);
    y = origin.y() + ly;
  }

  auto pose = actor_detail::sample(pack.atlas, x, y);
  // Use the default v145 scene-light filter inside the Koopa pose.
  if (koopaWalk) {
    const float left = std::floor(x / 128) * 128 + .5f;
    const float top = std::floor(y / 256) * 256 + .5f;
    auto tap = [&](float dx, float dy) {
      return actor_detail::sample(pack.atlas,
                                  std::clamp(x + dx, left, left + 127),
                                  std::clamp(y + dy, top, top + 255));
    };
    pose = .40f * pose + .15f * (tap(.72f, .72f) + tap(-.72f, -.72f) +
                                 tap(.72f, -.72f) + tap(-.72f, .72f));
  }
  if (pose.w() <= 0)
    return 0;
  if (koopaWalk && pack.usesDetailedWalk())
    pose = actor_detail::gradeWalk(pose);
  if (daylight) {
    const float alpha = pose.w() / 255;
    const auto lit =
        meadowInk(qRound(pose.x() / alpha), qRound(pose.y() / alpha),
                  qRound(pose.z() / alpha));
    pose = .55f * pose +
           .45f * alpha * QVector4D(qRed(lit), qGreen(lit), qBlue(lit), 255);
  }
  return qRgba(qRound(pose.x()), qRound(pose.y()), qRound(pose.z()),
               qRound(pose.w()));
}
} // namespace sd
