#pragma once
#include <cstring>
#include <QImage>
#include <algorithm>

namespace sd {
// The twisting stalk is BG2. Each segment repeats after 16 scanlines,
// independently of the moving OBJ bud and the player in front of it.
inline void polishClimb(QImage &art, const QImage &layers, int room) {
  if (room != 1 && room != 2)
    return;
  auto vine = [&](int x, int y) {
    const auto *p = layers.constScanLine(y) + 4 * x;
    if (p[3] != 68)
      return false;
    if (p[0] == 0 && p[2] == 0)
      return p[1] == 113 || p[1] == 130 || p[1] == 146 || p[1] == 170 ||
             p[1] == 186 || p[1] == 203 || p[1] == 219 || p[1] == 235 ||
             p[1] == 251;
    return p[1] == 251 &&
           ((p[0] == 65 && p[2] == 65) || (p[0] == 32 && p[2] == 32) ||
            (p[0] == 113 && p[2] == 97));
  };
  // Require a repeating vertical core, so grass and other green sprites
  // cannot start this pass on the main course.
  for (int x = 2; x < 254; ++x) {
    int start = 0;
    for (int y = 0; y <= 192; ++y) {
      if (y < 192 && vine(x, y) && vine(x - 1, y) && vine(x + 1, y))
        continue;
      if (y - start >= 20) {
        int matches = 0;
        for (int j = start; j < y - 16; ++j)
          matches += !memcmp(layers.constScanLine(j) + 4 * (x - 1),
                             layers.constScanLine(j + 16) + 4 * (x - 1), 12);
        if (matches * 2 >= y - start - 16) {
          // Follow the brightness of the actual twisted stem. Filter only
          // its interior, keeping each original leaf boundary and gap.
          for (int j = start; j < y; ++j)
            for (int i = std::max(x - 9, 1); i <= std::min(x + 9, 254); ++i) {
              if (!vine(i, j))
                continue;
              for (int v = j * 4; v < j * 4 + 4; v++) {
                auto *row = reinterpret_cast<QRgb *>(art.scanLine(v));
                for (int u = i * 4; u < i * 4 + 4; u++) {
                  QRgb c = row[u];
                  int g = qGreen(c);
                  if (g < qRed(c) + 45 || g < qBlue(c) + 45)
                    continue;
                  int sum = 0, w = 0;
                  for (int k = -2; k <= 2; ++k)
                    if (vine((u + k) / 4, j)) {
                      int weight = 3 - std::abs(k);
                      sum += weight *
                             layers.constScanLine(j)[4 * ((u + k) / 4) + 1];
                      w += weight;
                    }
                  int tone = (g * 2 + sum / w) / 3;
                  int shine = std::max(0, tone - 192);
                  row[u] = qRgb(
                      std::min(255, qRed(c) + shine / 5), tone,
                      std::min(255, qBlue(c) + (251 - tone) / 12 + shine / 6));
                }
              }
            }
          x += 9;
          break;
        }
      }
      start = y + 1;
    }
  }
}
} // namespace sd
