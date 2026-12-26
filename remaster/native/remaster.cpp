#include "remaster.h"
#include "grassland65.h"
#include "ink.h"
#include "items.h"
#include "rows.h"
#include "sky_vine.h"
#include "spawn.h"
#include "wire.h"
#include <QDebug>
#include <QFile>
#include <algorithm>
#include <emmintrin.h>

// Fixed 1-1 palette anchors from matched A2DE opening and scroll frames.
// Correct the materials before filtering, never meter a moving screen.
void Spawn::gradeNativeDaylight() {
  auto tint = [](QImage &image, auto adjust) {
    if (image.isNull())
      return;
    const bool premul = image.format() == QImage::Format_ARGB32_Premultiplied;
    for (int y = 0; y < image.height(); ++y) {
      auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
      for (int x = 0; x < image.width(); ++x) {
        QRgb c = premul ? qUnpremultiply(row[x]) : row[x];
        if (!qAlpha(c))
          continue;
        int r = qRed(c), g = qGreen(c), b = qBlue(c);
        adjust(r, g, b);
        QRgb result = qRgba(qBound(0, r, 255), qBound(0, g, 255),
                            qBound(0, b, 255), qAlpha(c));
        row[x] = premul ? qPremultiply(result) : result;
      }
    }
  };
  tint(panorama.banks, [](int &r, int &g, int &b) {
    // Restore the cyan half-tones, roll off to white on the crown.
    r -= std::min({30, (255 - r) * 2 / 3, r / 3});
    g -= std::min(4, (255 - g) / 2);
  });
  tint(panorama.hills, [](int &r, int &g, int &b) {
    // The DS gold dome averages about (249,210,41). Its cool peach
    // neighbor has three times the blue. Blend at the material boundary
    // and lift the dark stripes more than the sunlit crown.
    float gold = std::clamp((104.f - b) / 44.f, 0.f, 1.f);
    gold *= gold * (3.f - 2.f * gold);
    float shade = std::clamp((246.f - g) / 61.f, 0.f, 1.f);
    r += qRound((.26f + .37f * gold) * (251 - r));
    g += qRound((.12f + .19f * gold) * (244 - g) + 5.f * shade);
    b += qRound(gold * (.48f * (43 - b) + 3.f) -
                (1.f - gold) * (.12f * (b - 122) + 4.f));
  });
  tint(garden.castle, [](int &r, int &g, int &b) {
    float stone = std::clamp((b - r) / 32.f, 0.f, 1.f) *
                  std::clamp((g - r) / 22.f, 0.f, 1.f);
    float roof = std::clamp((r - g) / 70.f, 0.f, 1.f) *
                 std::clamp((b - g + 6) / 20.f, 0.f, 1.f);
    // Castle masonry has distinctly blue shadows on DS. Expand the
    // narrow Wii middle tones while leaving the whitest trim alone.
    float mid = std::clamp((246.f - g) / 42.f, 0.f, 1.f) *
                std::clamp((g - 56.f) / 88.f, 0.f, 1.f);
    r += qRound(roof * (11.f + .14f * (246 - r)) - stone * (17 + 19 * mid));
    g -= qRound(roof * 3 - roof * .09f * (90 - g) + stone * (11 + 27 * mid));
    b += qRound(roof * 5 - stone * (9 + 19 * mid));
  });
  // Compress only the harshest leaf highlights. A little reflected sky
  // keeps the shaded leaves distinct from the deep green turf.
  auto foliage = [](int &r, int &g, int &b) {
    float shade = std::clamp((177.f - g) / 87.f, 0.f, 1.f);
    float gloss = std::clamp((g - 213.f) / 39.f, 0.f, 1.f);
    g += qRound(10 * shade - 8 * gloss) - std::min({6, g / 12, (255 - g) / 3});
    r += qRound(5 * shade - 8 * gloss);
    b += qRound(9 * shade + 3 * gloss);
  };
  for (auto kind :
       {Garden::Plant::Bush, Garden::Plant::TallBush, Garden::Plant::Hedge}) {
    tint(garden.plants[int(kind)], foliage);
    for (auto &pair : garden.joined[int(kind)])
      tint(pair, foliage);
    if (kind != Garden::Plant::Hedge)
      garden.alternate[int(kind)] =
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
          garden.plants[int(kind)].flipped(Qt::Horizontal);
#else
          garden.plants[int(kind)].mirrored(true, false);
#endif
  }
}

sd::Remaster::Remaster() = default;
sd::Remaster::~Remaster() = default;
bool sd::Remaster::load(const QString &rom) {
  QString path = qEnvironmentVariable("SINGLEDECK_ART", SD_PACK);
  QFile file(rom);
  if (!QFile::exists(path + "/wii-grass.png") ||
      !file.open(QIODevice::ReadOnly))
    return false;
  scene = std::make_unique<ActorPack>();
  enemies = std::make_unique<Enemies>();
  QString error;
  useEnemies = !qEnvironmentVariableIsSet("SINGLEDECK_NATIVE_SPRITES") &&
               scene->load(path, error);
  if (!error.isEmpty())
    qWarning().noquote() << error;
  scene->maskOnly = scene->layered = true;
  scene->spawn.load(path);
  scene->spawn.gradeNativeDaylight();
  scene->spawn.indexCartridge(file.readAll());
  return true;
}

namespace sd {
static_assert(PolygonScale == 8);
static bool covered(const Polygons &poly, int x, int y) {
  auto taps = _mm_setzero_si128();
  for (int j = 0; j < 8; ++j) {
    auto *row = reinterpret_cast<const __m128i *>(&poly.rgba[y + j][x]);
    taps = _mm_or_si128(
        taps, _mm_or_si128(_mm_loadu_si128(row), _mm_loadu_si128(row + 1)));
  }
  return _mm_movemask_epi8(_mm_cmpeq_epi32(_mm_srli_epi32(taps, 27),
                                           _mm_setzero_si128())) != 65535;
}

// Clip a stable contact ellipse to the exposed front edge of BG2.
// Never derive its size or position from the changing stride silhouette.
static void contactShadow(const Artwork &a, Spawn &s) {
  const auto &p = a.foot;
  if (!(p.flags & SupportedPlayer) || p.zoom != 4096 || s.stepRows != 192 ||
      s.sceneStride != 256)
    return;
  // The camera has fractions even when the BG2 register write floors
  // its origin. Use the observed 8.8 transform for the receiving surface.
  float cx = p.worldX / 4096.f - s.sceneX / 256.f;
  float cy = p.worldY / 4096.f - s.sceneY / 256.f;
  if (cx < 0 || cx >= 256 || cy < 2 || cy >= 192)
    return;
  int x0 = qRound(cx), y0 = qRound(cy);
  bool body = false;
  for (int y = std::max(0, y0 - 7); y < y0; ++y)
    for (int x = std::max(0, x0 - 5); x <= std::min(255, x0 + 5); ++x)
      body |= bool(a.planes.lines[y].owner[x] & 0x40);
  if (!body)
    return;
  auto ground = [&](int x, int y) {
    return y >= 0 && y < 192 && a.planes.lines[y].layer[x] == 68;
  };
  const float radius = 6.5f;
  for (int x = std::max(0, x0 - 8); x <= std::min(255, x0 + 8); ++x) {
    int surface = y0;
    auto ramp = s.area == 1
                    ? grassland::rampLip(s.layerImage(), x, x + s.scroll + 48,
                                         s.sceneY / 256)
                    : grassland::RampLip{};
    if (ramp.y && std::abs(ramp.y - cy) <= 2 + std::abs(x - cx) * .5f)
      surface = ramp.y;
    else {
      if (!ground(x, surface))
        continue;
      // A bush can occupy BG2 immediately above a flat grass lip.
      // Require the turf color and tile boundary in that case.
      if (ground(x, surface - 1) &&
          (s.area != 1 || ((surface + s.sceneY / 256) & 15) ||
           !isTerrain9Green(s.layerImage().constScanLine(surface) + 4 * x)))
        continue;
    }
    for (int k = 0; k < 4; ++k) {
      int u = 4 * x + k;
      float dx = ((u + .5f) / 4 - cx) / radius;
      float lip = surface * 4 + (ramp.y == surface ? ramp.edge(k) * .5f : 0.f);
      for (int v = std::max(0, int(lip)); v < std::min(768, int(lip) + 13);
           ++v) {
        float dy = (v + .5f - lip) / 10.f - .16f;
        if (v + .5f < lip ||
            (!ground(x, v / 4) && !(ramp.y == surface && v / 4 == surface - 1)))
          continue;
        float f = std::max(0.f, 1 - dx * dx - dy * dy);
        float core = std::max(0.f, 1.f - 2.4f * (dx * dx + dy * dy));
        float amount = .18f * f * f + .105f * core * core;
        auto &c = reinterpret_cast<QRgb *>(s.art.scanLine(v))[u];
        c = qRgb(qRound(qRed(c) * (1 - amount)),
                 qRound(qGreen(c) * (1 - .91f * amount)),
                 qRound(qBlue(c) * (1 - .76f * amount)));
      }
    }
  }
}
} // namespace sd

int sd::Remaster::blockCount() const { return scene->spawn.movingBlocksDrawn; }
int sd::Remaster::itemCells() const {
  return scene->spawn.powers.samples.size();
}

unsigned sd::Remaster::enemyTypes() const {
  return enemies ? enemies->types : 0;
}

void sd::Remaster::paint(QPainter &p, QRect target, const QImage &base) const {
  p.drawImage(target, base);
  if (cells.isEmpty())
    return;
  p.save();
  p.translate(target.topLeft());
  p.scale(target.width() / 256., target.height() / 192.);
  p.drawImage(QRectF(cells), ink);
  p.restore();
}

QImage sd::Remaster::compose(const Artwork &a, const QImage &lcd,
                             bool topIsMain) {
  cells = {};
  if (enemies)
    enemies->types = 0;
  if (!scene || a.world < 0 || !a.polygons.valid || a.room < 0 || a.room > 8 ||
      lcd.format() != QImage::Format_RGBA8888 || lcd.size() != QSize(256, 384))
    return {};
  int id = CourseIndex::courseNumber(a.world, a.level, a.room + 1);
  if (!id)
    return {};
  auto &s = scene->spawn;
  s.beginCourse(id);
  s.setTerrainDetail(highDetail);
  s.onBottom = !topIsMain;
  if (!s.loadedArea)
    return {};
  for (int y = 0; y < 192; ++y) {
    const auto &r = a.planes.lines[y];
    // Brightness fades and wipes need both native blend stages.
    if (!r.valid || ((a.tiles.blend[y] & 0x80) && (a.tiles.blend[y] & 1)))
      return {};
  }
  enemies->prepare(*scene, a, useEnemies);
  prepareItems(s, a, *enemies);
  uint32_t rgb[768]{};
  for (int y = 0; y < 192; ++y) {
    auto &r = a.planes.lines[y];
    if (r.stepValid)
      s.captureStep(y, r.step[0], r.step[1], r.step[2], r.step[3], r.step[4],
                    r.step[5]);
    for (int i = 0; i < 2; i++)
      if (r.gardenMask & (1 << i))
        s.garden.capture(y, i + 2, r.garden[i]);
    if (a.tiles.valid && r.stepValid && r.step[0] == 256 && !r.step[1] &&
        !r.step[2] && r.step[3] == 256 && (!y || !((r.step[5] >> 8) & 15)))
      s.tiles(y, r.step[4] >> 8, r.step[5] >> 8, a.tiles.vram, 0x7ffff,
              a.tiles.base, a.tiles.map, a.tiles.palette);
    if (y < 16) {
      for (int x = 0; x < 256; x++)
        rgb[x] = uint32_t(r.layer[x]) << 24;
      std::copy_n(a.tiles.under[y], 256, rgb + 256);
      s.counters.capture(y, rgb, r.x[0], a.tiles.blend[y]);
    }
    // Keep floating scores in the original stack until their third
    // layer (polygons under the glyph) can be restored per sample.
    enemies->background(a, y, rgb + 256);
    s.scan(y, r.disp, r.br, r.cnt, r.x, r.y, enemies->tags[y], rgb, r.rx, r.ry);
  }
  s.finishCourse(id, true, enemies->covered ? &scene->map : nullptr);
  if (!s.opacity)
    return {};
  polishClimb(s.art, s.layerImage(), id);
  if (s.contactLight) {
    if (enemies->covered)
      enemies->contacts(*scene, a);
    contactShadow(a, s);
  }
  const bool daylight = s.meadowDay();
  const float rampOrigin = s.skyRampOrigin();

  // Cache coverage at native cell granularity. Most of a level is clear
  // BG0. Empty cells need no color fetch, resolve or blend.
  bool occupied[192][256];
  // Nearby actors and pipe surfaces occupy the same few bottom bands.
  // Interleave four-line bands across workers for both passes. The join
  // before resolve is required for the adjacent-cell silhouette check.
  constexpr int slices = 3;
  int counts[slices]{};
  QRect crops[slices];
  drawRows(0, slices, [&](int first, int last) {
    for (int i = first; i < last; ++i) {
      int n = 0, left = 256, right = -1, top = 192, bottom = -1;
      for (int band = i; band < 48; band += slices) {
        if (a.polygons.empty[band]) {
          for (int y = band * 4; y < band * 4 + 4; ++y)
            std::fill_n(occupied[y], 256, false);
          continue;
        }
        for (int y = band * 4; y < band * 4 + 4; ++y) {
          const auto &r = a.planes.lines[y];
          for (int x = 0; x < 256; ++x) {
            const int sx = ((x + r.x[0]) & 511) * PolygonScale;
            occupied[y][x] =
                sx < PolygonWidth && covered(a.polygons, sx, y * PolygonScale);
            if (!occupied[y][x])
              continue;
            ++n;
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = y;
          }
        }
      }
      counts[i] = n;
      if (n)
        crops[i] = QRect(QPoint(left, top), QPoint(right, bottom));
    }
  });
  int filled = 0;
  for (int i = 0; i < slices; ++i) {
    filled += counts[i];
    if (highDetail)
      cells |= crops[i];
  }
  const QRect screen(0, 0, 256, 192);
  // Full-screen wipes have up to three million identical samples.
  // Resolve these dense overlays directly to the scenery, avoiding a
  // second full-size texture upload for a temporary transition.
  const auto terrain = s.terrainDetail();
  if (filled >= 8192)
    cells = {};
  else if (highDetail) {
    cells |= terrain;
    cells |= s.powers.foreground;
    for (const auto &stamp : enemies->stamps)
      cells |= QRect(stamp.x, stamp.y, stamp.shift ? 2 : 1, 1);
    if (!cells.isEmpty()) {
      // Include a transparent gutter for bilinear filtering at the crop edge.
      cells = cells.adjusted(-1, -1, 1, 1) & screen;
      if (ink.size() != cells.size() * 8)
        ink = QImage(cells.size() * 8, QImage::Format_ARGB32_Premultiplied);
      if (ink.isNull())
        cells = {};
      else
        ink.fill(Qt::transparent);
    }
  }
  bool detail = !cells.isEmpty();
  QImage &canvas = detail ? ink : s.art;
  const QRect bounds = detail ? cells : screen;
  if (detail && !terrain.isEmpty())
    s.paintTerrainDetail(ink, bounds.topLeft());
  enemies->paint(*scene, a, false, daylight, canvas, bounds);
  auto *base = s.art.bits();
  const auto pitch = s.art.bytesPerLine();
  auto *inkData = detail ? ink.bits() : nullptr;
  const auto inkPitch = ink.bytesPerLine();
  auto inkRow = [&](int line) { return inkData + line * inkPitch; };
  // Only raw, disjoint output spans are writable while rows are running.
  const int mainY = topIsMain ? 0 : 192;
  auto resolveRows = [&](int first, int stop) {
    for (int y = first; y < stop; ++y) {
      const auto &row = a.planes.lines[y];
      auto ref = s.reference.constScanLine(y);
      QRgb *lines[4];
      for (int j = 0; j < 4; ++j)
        lines[j] = reinterpret_cast<QRgb *>(base + (4 * y + j) * pitch);
      for (int x = 0; x < 256; ++x) {
        const unsigned tag = enemies->tags[y][x];
        const bool visible = row.owner[x] & 0x40;
        const bool front = (tag & 0x40) && tag < 128;
        // The exact fill rule can hit an isolated polygon missed at 8x.
        // Preserve that native cell, but never leave a fringe next to a
        // shifted silhouette. Also keep the LCD's mixed BG0/OBJ result
        // when BG0 contributed behind another layer.
        if (visible && (!front || !occupied[y][x])) {
          bool near = false;
          if (front)
            for (int j = std::max(0, y - 1); j <= std::min(191, y + 1); ++j)
              for (int i = std::max(0, x - 1); i <= std::min(255, x + 1); ++i)
                near |= occupied[j][i];
          if (!near) {
            if (cells.contains(x, y))
              for (int j = 0; j < 8; ++j)
                std::fill_n(inkRow((y - cells.y()) * 8 + j) +
                                (x - cells.x()) * 32,
                            32, 0);
            for (auto *line : lines)
              std::fill_n(line + 4 * x, 4,
                          lcd.pixel(x, mainY + y) | 0xff000000u);
            continue;
          }
        }
        auto *p = ref + 4 * x;
        if (p[3] == 192) {
          for (int j = 0; j < 4; ++j) {
            const float t = std::max(0.f, y + (j + .5f) / 4 - rampOrigin);
            for (int k = 0; k < 4; ++k) {
              QRgb &c = lines[j][4 * x + k];
              int dr = qRed(c) - p[0], dg = qGreen(c) - p[1],
                  db = qBlue(c) - p[2];
              float weight = std::clamp(
                  (196 - dr * dr - dg * dg - db * db) / 187.f, 0.f, 1.f);
              auto lerp = [&](int v, float ramp) {
                return qRound(v + weight * (ramp - v));
              };
              c = qRgb(lerp(qRed(c), 24 + 3.99f * t),
                       lerp(qGreen(c), 146 + 1.93f * t), lerp(qBlue(c), 251));
            }
          }
        }
        if (!front || !occupied[y][x])
          continue;
        int sx = ((x + row.x[0]) & 511) * PolygonScale;
        bool blend = a.tiles.blend[y] & ((tag & 63) << 8);
        if (detail) {
          for (int j = 0; j < 8; ++j) {
            auto *dst =
                reinterpret_cast<QRgb *>(inkRow((y - cells.y()) * 8 + j)) +
                (x - cells.x()) * 8;
            for (int k = 0; k < 8; ++k)
              dst[k] = sampleInk(a.polygons.rgba[8 * y + j][sx + k], dst[k],
                                 blend, daylight);
          }
          continue;
        }
        for (int j = 0; j < 4; ++j)
          for (int k = 0; k < 4; ++k) {
            auto *top = &a.polygons.rgba[8 * y + 2 * j][sx + 2 * k];
            auto *bottom = &a.polygons.rgba[8 * y + 2 * j + 1][sx + 2 * k];
            QRgb &dst = lines[j][4 * x + k];
            dst = resolveInk(top, bottom, dst, blend, daylight);
          }
      }
    }
  };
  drawRows(0, slices, [&](int first, int last) {
    for (int i = first; i < last; ++i)
      for (int y = i * 4; y < 192; y += 4 * slices)
        resolveRows(y, y + 4);
  });
  enemies->paint(*scene, a, true, daylight, canvas, bounds);
  if (!s.powers.foreground.isEmpty()) {
    QPainter painter(&canvas);
    if (detail) {
      painter.translate(-cells.x() * 8, -cells.y() * 8);
      painter.scale(2, 2);
    }
    s.powers.paint(painter, s.layerImage(), true);
  }
  return s.art;
}
