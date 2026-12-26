#include "wire.h"

#include "ext/host/classic_feed.h"
#include "hw/gfx2d.h"
#include "hw/hw.h"
#include "hw/wide.h"

#include <algorithm>
#include <cstring>

// Hardware memory backing for the external graphics modules.
uint8_t hw_io[0x2000], hw_pal[0x800], hw_vram[0x8a4000], hw_oam[0x800];

namespace {

constexpr int OamEntries = 128;
constexpr int OamStride = 8;
constexpr uint32_t Left = 1u << 6;
constexpr uint32_t Right = 1u << 7;

void initialize() {
  // Map VRAM bank A to main OBJ and enable both 2D displays.
  hw_io[0x240] = 0x82;
  hw_io[1] = 0x10;
  hw_io[2] = 1;
  hw_io[0x1002] = 1;
  hw_io[0x304] = 3;
  hw_io[0x305] = 2;

  for (int slot = 0; slot < OamEntries; ++slot)
    hw_oam[OamStride * slot + 1] = 2;

  // A double-size affine box with matrix (1, 0, 0, -1) in signed 8.8.
  // Only the top row of the 8 × 8 source tile is red. The reflection
  // places it on screen line 52, four pixels in from the box edge.
  hw_oam[0] = 40;
  hw_oam[1] = 3;
  hw_oam[7] = 1;
  hw_oam[31] = 255;
  hw_pal[0x202] = 31;
  std::memset(hw_vram + 0x400000, 0x11, 4);
}

} // namespace

bool sd::render(const Input &in, Frame &out) {
  // One fixture session runs in each worker process.
  static int spriteX = 68;
  if (in.tick == 1)
    initialize();

  const int dx = int(bool(in.buttons & Right)) - int(bool(in.buttons & Left));
  spriteX = std::clamp(spriteX + dx, 0, 240);
  hw_oam[2] = uint8_t(spriteX);

  // Use the lower backdrop palette to carry quantized stylus coordinates
  // through the same renderer and frame handoff as the upper picture.
  uint16_t backdrop = 0;
  if (in.x >= 0 && in.y >= 0) {
    const unsigned r = unsigned(std::min(in.x, 255)) >> 3;
    const unsigned g = unsigned(std::min(in.y, 191)) >> 3;
    backdrop = uint16_t((31u << 10) | (g << 5) | r);
  }
  hw_pal[0x400] = uint8_t(backdrop);
  hw_pal[0x401] = uint8_t(backdrop >> 8);

  gfx2d_frame_begin();
  for (int y = 0; y < 192; ++y) {
    hw_io[0x52] = y < 96 ? 3 : 9;
    gfx2d_line(0, y, nullptr, out.pixels[0][y]);
    gfx2d_line(1, y, nullptr, out.pixels[1][y]);
  }
  gfx2d_frame_end();

  WideSide side{};
  side.turn = in.tick;
  side.scene = side.world = side.level = side.area = side.zone = side.tileset =
      -1;
  wide_capture(0, &side, out.pixels[0][0]);
  classic_feed_number(in.tick);
  uint32_t size = 0;
  const void *data = classic_feed(0, &size);
  if (!data || size > sizeof(out.blob))
    return false;
  std::memcpy(out.blob, data, size);
  out.tick = in.tick;
  out.topIsMain = 1;
  out.used = size;
  return true;
}
