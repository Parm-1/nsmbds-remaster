#pragma once
#include <cstdint>
namespace sd {
// Observations in scanline order. A slot rewritten mid-display is
// ineligible, even if the same character is selected again later.
struct Sprite {
  uint8_t status, width, height, overlaps;
  int16_t x, matrix[4];
  uint16_t fractionX;
  uint16_t attr[3];
  uint32_t lines[6];
  uint16_t palette[256];
  uint8_t pixels[1024];
};
uint16_t spriteFraction(int slot, const uint8_t *attributes);
struct SpriteRow {
  // Hardware OBJ winner, before BG competition. Lower rank is nearer.
  // 512 means no sprite. The other fields describe the stack with
  // the winning OBJ removed, so a different silhouette can expose it.
  uint16_t rank[256];
  uint8_t limit[256], layer[256];
  uint32_t rgb[256];
};
struct SpriteFrame {
  Sprite slotsById[128];
  SpriteRow rows[192];
};
static_assert(sizeof(Sprite) == 1584 && sizeof(SpriteRow) == 2048);
} // namespace sd
