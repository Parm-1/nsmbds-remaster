#pragma once
#include <cstdint>
namespace sd {
// Static host artwork uploaded before the worker starts. The field remains
// zero for missing packs and the synthetic fixture.
struct SurfaceInk {
  uint32_t ready;
  // Previously reserved. The pipe sheet retains its v11 exchange offset.
  uint32_t jointReady;
  uint32_t joint[32][32];
  uint32_t pixels[256][256];
};
extern const SurfaceInk *surfaceSheet;
extern bool openingRoom, pipeRoom;
} // namespace sd
