// Synthetic DS graphics registers only. No game code, assets or ROM.
// A pipe carries the frame prefix and a Classic block in place of the Windows
// host protocol.
#include "ext/link.h"
#include "hw/gfx2d.h"
#include "hw/hw.h"
#include <cstddef>
#include <cstdio>
#include <cstring>
#include "ext/host/classic_feed.h"
#include "hw/wide.h"
static LinkFrame frame;

#ifdef PRODUCER
uint8_t hw_io[0x2000], hw_pal[0x800], hw_vram[0x8a4000], hw_oam[0x800];
int main() {
  // Map bank A to OBJ. Hide every sprite except one double-size 8x8 sprite at
  // (68,40). Its first row is red. A vertical reflection puts that row at
  // screen y=52.
  hw_io[0x240] = 0x82;
  hw_io[1] = 0x10;
  hw_io[2] = 1;
  hw_io[0x304] = 3;
  for (int i = 0; i < 128; i++)
    hw_oam[8 * i + 1] = 2;
  hw_oam[0] = 40;
  hw_oam[1] = 3;
  hw_oam[2] = 68;
  hw_oam[7] = 1;
  hw_oam[31] = 255;
  hw_pal[0x202] = 31;
  memset(hw_vram + 0x400000, 0x11, 4);
  gfx2d_frame_begin();
  for (int y = 0; y < 192; y++) {
    hw_io[0x52] = y < 96 ? 3 : 9;
    gfx2d_line(0, y, nullptr, frame.picture[0][y]);
    gfx2d_line(1, y, nullptr, frame.picture[1][y]);
  }
  gfx2d_frame_end();
  wide_capture(0, nullptr, frame.picture[0][0]);
  uint32_t size = 0;
  const void *data = classic_feed(0, &size);
  if (!data || size > LINK_BLOB)
    return 1;
  frame.number = 1;
  frame.blob_used = size;
  memcpy(frame.blob, data, size);
  size_t n = offsetof(LinkFrame, blob) + size;
  return fwrite(&frame, 1, n, stdout) != n;
}
#else
int main() {
  size_t pre = offsetof(LinkFrame, blob);
  if (fread(&frame, 1, pre, stdin) != pre || frame.number != 1 ||
      frame.blob_used > LINK_BLOB || frame.blob_used < sizeof(ClassicHead) ||
      fread(frame.blob, 1, frame.blob_used, stdin) != frame.blob_used)
    return 2;
  ClassicHead h;
  memcpy(&h, frame.blob, sizeof h);
  if (h.magic != CLASSIC_MAGIC || h.version != CLASSIC_VERSION ||
      h.sprite_count != 1 || h.extra != 0 || h.sprite_at < 0 || h.line_at < 0 ||
      h.sprite_at + sizeof(ClassicSprite) > frame.blob_used ||
      h.line_at + 192 * sizeof(ClassicLine) > frame.blob_used)
    return 4;
  ClassicSprite o;
  ClassicLine lines[192];
  memcpy(&o, frame.blob + h.sprite_at, sizeof o);
  memcpy(lines, frame.blob + h.line_at, sizeof lines);
  int count = 0;
  for (int y = 0; y < 192; y++)
    for (int x = 0; x < 256; x++)
      if (frame.picture[0][y][x] != 0xff000000) {
        count++;
        if (frame.picture[0][y][x] != 0xff0000fb || x < 72 || x >= 80 ||
            y != 52)
          return 3;
      }
  printf("sprites=%d red=%d weights=%d,%d\n", h.sprite_count, count,
         (lines[95].weights & 255), (lines[96].weights & 255));
  printf("pa %f pd %f box %d %d\n", o.pa, o.pd, o.box_w, o.box_h);
  return !(h.sprite_count == 1 && o.x == 68 * 4096 && o.y == 40 * 4096 &&
           o.pa == 1 && o.pd == -1 && o.pb == 0 && o.pc == 0 && o.box_w == 16 &&
           o.box_h == 16 && (o.flags & CLASSIC_SPR_AFFINE) && count == 8 &&
           (lines[95].weights & 255) == 3 && (lines[96].weights & 255) == 9);
}
#endif
