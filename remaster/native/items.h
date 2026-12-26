#pragma once
#include "enemies.h"

namespace sd {
// Rejoin the v145 item art and block motion with their actual DS owners.
// A block can cover a lower sprite since its ink stays opaque. Removing
// an item silhouette needs a complete background under every winning cell.
inline void prepareItems(Spawn &s, const Artwork &a, Enemies &scene) {
  if (!Enemies::simpleBlend(a))
    return;
  const auto &objects = a.tiles.objects;
  if (s.blockOwners.isNull())
    s.blockOwners = QImage(256, 192, QImage::Format_Grayscale8);
  bool cleanMover[128]{};
  auto &powers = s.powers;
  for (unsigned id = 0; id < 128; id++) {
    const auto &o = objects.slotsById[id];
    if (o.status != 1 || o.width != o.height ||
        (o.width != 16 && o.width != 32))
      continue;
    int top = o.attr[0] & 255;
    if (top >= 192)
      top -= 256;
    int first = std::max(0, top);
    if (!(o.lines[first / 32] & (1u << (first % 32))))
      continue;
    uint16_t attr[] = {o.attr[0], o.attr[1], uint16_t(o.attr[2] & 0xfc00)};
    auto disp = a.planes.lines[first].disp;
    bool wide = o.width == 32 && (attr[0] & 0xff00) == 0x2300;
    if (o.width == 16 && top >= 0) {
      s.object(top, o.x, attr, o.pixels, 1023, disp, id);
      if (attr[0] & 0x100)
        s.blockScale(top, o.x, attr, o.matrix);
      cleanMover[id] = !o.overlaps && s.enableMovingBlockUnderlay(id);
    }
    if (o.overlaps || (top < 0 && !wide))
      continue;
    int count = powers.items.size();
    powers.observe(id, top, o.x, o.width, attr, o.pixels, 1023, disp, o.palette,
                   wide ? o.matrix : nullptr);
    if (o.width == 16 && (attr[0] & 0x100) && powers.items.size() > count)
      powers.itemScale(top, o.x, attr, o.matrix);
  }

  // Match the source slot before testing colors. A white spot on an
  // unrelated sprite must never be removed with a mushroom or a shell.
  int owner[128];
  std::fill_n(owner, 128, -1);
  for (int i = 0; i < powers.items.size(); ++i)
    owner[powers.items[i].slot] = i;
  bool invalid[128]{};
  unsigned phase[128]{};
  for (int y = 0; y < 192; ++y) {
    auto *slotsOut = s.blockOwners.scanLine(y);
    const auto &row = objects.rows[y];
    const auto &line = a.planes.lines[y];
    for (int x = 0; x < 256; ++x) {
      unsigned rank = row.rank[x];
      int slot = rank % 128;
      unsigned tag = line.layer[x];
      slotsOut[x] = 0;
      if (rank >= 512 || (tag != 16 && tag != 80))
        continue;
      slotsOut[x] = slot + 1;
      unsigned below = row.layer[x] & 63;
      bool cleanBelow = below == 2 || below == 4 || below == 8 || below == 32;
      if (cleanMover[slot] && cleanBelow) {
        // Scenery scaling sees the layer under the block. Its independent
        // winning slot will clip the remastered face back to visible cells.
        // This face occupies the original draw phase. The exposed background
        // may rank behind BG0 even when the moving block itself wins the tie.
        scene.tags[y][x] = below | (tag & 64);
        ++scene.replaced;
      }
      if (owner[slot] < 0)
        continue;
      if (phase[slot] && phase[slot] != tag)
        invalid[slot] = true;
      phase[slot] = tag;
      auto &it = powers.items[owner[slot]];
      auto channel = [&](int shift) {
        int v = (line.rgb[x] >> shift) & 63;
        return (v << 2) | (v >> 4);
      };
      QRgb color = qRgb(channel(0), channel(8), channel(16));
      auto end = it.palette.begin() + it.colors;
      bool matches = it.maskIndex >= 0
                         ? powers.masks[it.maskIndex].matches(
                               x - it.center.x(), y - it.center.y(),
                               it.palette.data(), color)
                         : std::find(it.palette.begin(), end, color) != end;
      if (!matches || !cleanBelow) {
        invalid[slot] = true;
        continue;
      }
      powers.samples.append({x, y, row.rgb[x] | (below << 24), owner[slot]});
    }
  }
  powers.samples.removeIf([&](const PowerItems::Sample &cell) {
    auto &item = powers.items[cell.index];
    if (invalid[item.slot])
      return true;
    int x = cell.x, y = cell.y;
    item.exposed += QRect(x, y, 1, 1);
    item.front |= a.planes.lines[y].layer[x] == 16;
    scene.tags[y][x] = objects.rows[y].layer[x];
    ++scene.replaced;
    return false;
  });
  powers.request();
  for (auto &it : powers.items) {
    if (it.exposed.isEmpty())
      continue;
    auto &o = objects.slotsById[it.slot];
    unsigned priority = (o.attr[2] >> 10) & 3;
    // Constrain the extra outline as well as the original winning cells.
    // A scaled item may be larger than its resting bounds.
    QRect box = it.bounds.united(it.exposed.boundingRect());
    if (it.motion >= 0)
      box |= powers.flowerBox(it);
    box = box.intersected(QRect(0, 0, 256, 192));
    for (int y = box.top(); y <= box.bottom(); ++y) {
      auto &row = objects.rows[y];
      for (int x = box.left(); x <= box.right(); ++x) {
        if (priority >= row.limit[x] ||
            (it.front && (row.layer[x] & 64) &&
             (a.planes.lines[y].cnt[0] & 3) < priority) ||
            (row.rank[x] < 512 && row.rank[x] % 128 != it.slot))
          it.occluded += QRect(x * 4, y * 4, 4, 4);
      }
    }
    for (const auto &stamp : scene.stamps) {
      if (it.front && stamp.rank < priority * 128 + it.slot)
        it.occluded += QRect(4 * stamp.x + stamp.shift, 4 * stamp.y, 4, 4);
    }
  }
}
} // namespace sd
