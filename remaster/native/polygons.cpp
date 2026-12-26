#include "polygons.h"

#include "hw/gfx3d.h"

namespace {
sd::Polygons *target = nullptr;
}

void sd::capturePolygons(Polygons &out) {
  out.valid = 0;
  for (auto &b : out.empty)
    b = 0;
  target = &out;
}

void sd::stopPolygonCapture() { target = nullptr; }

extern "C" void sd_capture_3d() {
  if (!target)
    return;

  // Use the latched list and live textures at the original render point.
  // Keep the DS view, without interpolation or the extra off-screen list.
  gfx3d_view view{};
  view.scale = sd::PolygonScale;
  view.blend = 1;
  gfx3d_render_view(target->rgba[0], &view);
  target->valid = 1;
  target = nullptr;
}

// Each worker writes its own byte. gfx3d_render_view joins all bands
// before the game thread publishes the result to the front end.
extern "C" bool sd_empty_band(unsigned *out, int band) {
  if (!target || out != target->rgba[0] || unsigned(band) >= 48)
    return false;
  target->empty[band] = 1;
  return true;
}
