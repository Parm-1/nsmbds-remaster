#pragma once

#include <cstdint>

namespace sd {
constexpr int PolygonScale = 8;
constexpr int PolygonWidth = 256 * PolygonScale;
constexpr int PolygonHeight = 192 * PolygonScale;

struct Polygons {
  // Set only after the same frame's 1× main-engine 3D render has run.
  uint32_t valid;
  // An empty band has no valid RGBA storage. Its pixels are transparent.
  uint8_t empty[48];
  // Original 3D raster before BG0 positioning. Little-endian, straight RGBA.
  uint32_t rgba[PolygonHeight][PolygonWidth];
};
static_assert(sizeof(Polygons) == 52 + PolygonWidth * PolygonHeight * 4);

// Arm before hw_step and disarm after it. Both calls use the game thread.
void capturePolygons(Polygons &out);
void stopPolygonCapture();
} // namespace sd

// Call immediately after hw_step's original 1× 3D render, before scanline DMA.
extern "C" void sd_capture_3d();
