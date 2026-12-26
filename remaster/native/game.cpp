#include "ext/host/classic_feed.h"
#include "hw/gfx3d.h"
#include "hw/wide.h"
#include "platform.h"
#include "wire.h"
#include <cstdio>
#include <cstring>
#include <openssl/sha.h>

extern "C" void __real_gfx3d_render(uint32_t *, int);
extern "C" void __wrap_gfx3d_render(uint32_t *out, int scale) {
  __real_gfx3d_render(out, scale);
  if (scale == 1)
    sd_capture_3d();
}

static sd::Materials *activeTiles;
sd::Materials *sd::materials() { return activeTiles; }

// CPU-side submission order differs from hardware priority order.
// Bind the fraction to the same six attr bytes uploaded to the LCD.
namespace {
uint16_t pendingX[128]{};
struct Anchor {
  uint8_t attributes[6];
  uint16_t x;
};
Anchor uploaded[128]{};
} // namespace
extern "C" void sd_reset_anchors() { memset(pendingX, 0, sizeof pendingX); }
extern "C" void sd_entries(int first, int end, int second, int last,
                           unsigned x) {
  for (int i = first; i < end && unsigned(i) < 128; ++i)
    pendingX[i] = x;
  for (int i = second; i > last && unsigned(i) < 128; --i)
    pendingX[i] = x;
}
extern "C" void sd_upload_anchor(unsigned src, unsigned dst,
                                 const void *record) {
  if (src >= 128 || dst >= 128)
    return;
  memcpy(uploaded[dst].attributes, record, 6);
  uploaded[dst].x = pendingX[src];
}
uint16_t sd::spriteFraction(int slot, const uint8_t *attr) {
  return memcmp(uploaded[slot].attributes, attr, 6) ? 0 : uploaded[slot].x;
}

const sd::SurfaceInk *sd::surfaceSheet = nullptr;
bool sd::openingRoom = false;
bool sd::pipeRoom = false;
static bool emitClassic = true;
static uint8_t cartridge[32u << 20];

bool sd::start(int argc, char **argv) {
  emitClassic = argc <= 2 || strcmp(argv[argc - 1], "--no-classic") != 0;
  if (!emitClassic)
    --argc;
  if (argc != 2 && !(argc == 3 && !strcmp(argv[2], "--new-game")))
    return false;
  FILE *file = fopen(argv[1], "rb");
  if (!file)
    return false;
  bool full = fread(cartridge, 1, sizeof cartridge, file) == sizeof cartridge &&
              fgetc(file) == EOF && !ferror(file);
  fclose(file);
  unsigned char hash[20];
  if (!full || !SHA1(cartridge, sizeof cartridge, hash) ||
      memcmp(hash,
             "\xa2\x27\x13\x71\x1b\x5c\xd5\x8d\xfb\xaf\xc9\x68\x8d\xad\xea\x66"
             "\xc5\x98\x88\xce",
             20)) {
    fprintf(stderr, "Expected the supported US A2DE dump.\n");
    return false;
  }
  hw_fixed_clock = 1;
  if (hw_boot(cartridge, sizeof cartridge))
    return false;
  if (argc == 3 && core_start(0, 0, CORE_START_NEW))
    return false;
  wide_wanted = 256;
  gfx3d_list_enable(emitClassic);
  return true;
}
void sd::finish() { hw_shutdown(); }

bool sd::render(const Input &in, Frame &f) {
  static constexpr unsigned mapping[] = {
      PADB_B,    PADB_Y,     PADB_SELECT, PADB_START, PADB_UP, PADB_DOWN,
      PADB_LEFT, PADB_RIGHT, PADB_A,      PADB_X,     PADB_L,  PADB_R};
  unsigned bits = 0;
  for (unsigned n = 0; n < 12; n++)
    if (in.buttons & (1u << n))
      bits |= mapping[n];
  const auto *before = wide_frame();
  bool capture = in.captureArt && before && before->scene == 3;
  f.art.world = -1;
  f.art.polygons.valid = 0;
  f.art.tiles.valid = 0;
  sd::openingRoom =
      capture && before->world == 0 && before->level == 1 && before->area == 0;
  sd::pipeRoom =
      capture && before->world == 0 && before->level == 1 && before->area == 2;
  if (capture) {
    activeTiles = &f.art.tiles;
    for (auto &obj : activeTiles->objects.slotsById)
      obj.status = 0;
    capturePlanes(&f.art.planes);
    capturePolygons(f.art.polygons);
  }
  hw_step(bits, in.x, in.y);
  activeTiles = nullptr;
  stopPolygonCapture();
  capturePlanes(nullptr);
  const auto *w = wide_frame();
  if (capture && w && (w->flags & WIDE_LEVEL) && !(w->flags & WIDE_PLAIN) &&
      w->scene == 3) {
    f.art.world = w->world;
    f.art.level = w->level;
    f.art.room = w->area;
    f.art.foot = {};
    for (int i = 0; i < w->object_count; ++i) {
      const auto &o = w->object[i];
      if ((o.flags & WIDE_OBJ_PLAYER) && (o.flags & WIDE_OBJ_VISIBLE) &&
          o.slot == 0) {
        f.art.foot = {o.x, o.y, w->camera.zoom, o.flags};
        break;
      }
    }
  }
  f.tick = hw_frame;
  f.topIsMain = !!hw_top_is_main;
  for (int i = 0; i < 2; i++)
    memcpy(f.pixels[i], hw_screen[f.topIsMain ? i : 1 - i], sizeof f.pixels[i]);
  int frames = snd_ready();
  if (frames < 0 || frames > 1024)
    return false;
  f.audioFrames = frames;
  if (frames)
    snd_mix(f.audio, frames);
  if (snprintf(f.state, sizeof f.state, "%s", hw_state_json()) >=
      int(sizeof f.state))
    return false;
  // Playback consumes captured hardware planes directly. Only diagnostic
  // clients need the extra mesh tracker, tile atlases and serialized list.
  if (!emitClassic)
    return true;
  classic_feed_number(in.tick);
  uint32_t size = 0;
  auto data = classic_feed(0, &size);
  if (!data || size > sizeof f.blob)
    return false;
  memcpy(f.blob, data, size);
  f.used = size;
  return true;
}
