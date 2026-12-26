#include "planes.h"

namespace sd {
namespace {
Planes *capture = nullptr;
}

void capturePlanes(Planes *planes) {
  capture = planes;
  if (capture) {
    for (PlaneLine &row : capture->lines) {
      row.valid = 0;
      row.stepValid = 0;
      row.gardenMask = 0;
    }
  }
}

PlaneLine *planeLine(int line) {
  return capture && line >= 0 && line < 192 ? &capture->lines[line] : nullptr;
}

} // namespace sd
