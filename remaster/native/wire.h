#pragma once
#include "planes.h"
#include "surface_ink.h"
#include "polygons.h"
#include "sprites.h"
#include <cstddef>
#include <cstdint>

// Linux, little-endian. Only offsets and fixed-width fields cross the process
// boundary. The control socket transfers ownership of one frame at a time.
namespace sd {
constexpr int Channel = 3, Storage = 4;
// v12 binds the former 32x32 material slot to the pipe joint. An older
// client can put a coin in this slot, despite having the same packet size.
constexpr uint32_t Version = 0x5344000c;
enum class Op : uint32_t { Ready = 1, Step, Done, Stop, Failed };
struct Input {
  uint32_t tick, buttons;
  int32_t x, y;
  uint32_t captureArt;
};
struct Packet {
  uint32_t version;
  Op op;
  Input input;
};
struct Materials {
  SpriteFrame objects;
  uint32_t valid, base, map;
  uint8_t vram[0x80000];
  uint16_t palette[4096];
  uint32_t under[16][256];
  uint16_t blend[192];
};
Materials *materials();
constexpr uint32_t SupportedPlayer = 1u << 16;
struct PlayerFoot {
  int32_t worldX, worldY, zoom; // 20.12 level coordinates, positive Y down.
  uint32_t flags;
};
struct Artwork {
  PlayerFoot foot;
  Materials tiles;
  int32_t world, level, room;
  Planes planes;
  Polygons polygons;
};
struct Frame {
  uint32_t tick, topIsMain, used;
  uint32_t audioFrames;
  int16_t audio[2048];
  char state[4096];
  uint32_t pixels[2][192][256];
  uint8_t blob[8 * 1024 * 1024];
  Artwork art;
};
// While the worker produces tick n, the host can still compose tick n-1.
struct Exchange {
  Frame slotsByTick[2];
  SurfaceInk surfaces;
};
static_assert(sizeof(Packet) == 28 && offsetof(Frame, blob) == 401424 &&
              sizeof(Frame) == 8790032 + sizeof(Materials) +
                                   sizeof(PlayerFoot) + 12 + sizeof(Planes) +
                                   sizeof(Polygons));
bool start(int, char **);
void finish();
bool render(const Input &, Frame &);
} // namespace sd
