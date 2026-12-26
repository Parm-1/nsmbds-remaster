#pragma once

#include <cstdint>

namespace sd {

struct PlaneLine {
  uint32_t disp;
  uint16_t br, cnt[4], x[4], y[4];
  uint8_t valid, stepValid, gardenMask, reserved;
  // Raw BG2/3 reference registers, and the effective BG2 affine map.
  int32_t rx[2], ry[2], step[6];
  // Layer includes the v145 potential BG0 polygon marker. Owner describes
  // the actual visible native OBJ (0x10) and 3D (0x40) contributions.
  uint8_t layer[256], owner[256];
  // RGB666 with byte-wide channels in red, green, blue order. The scene
  // pass excludes polygons. Garden rows are before BG2 and BG3 respectively.
  uint32_t rgb[256], garden[2][256];
};

struct Planes {
  PlaneLine lines[192];
};

static_assert(sizeof(PlaneLine) == 3660 && sizeof(Planes) == 702720);

// Call between hardware steps on the game thread. Null detaches the writer.
void capturePlanes(Planes *planes);
PlaneLine *planeLine(int line);

} // namespace sd
