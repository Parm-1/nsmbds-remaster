#pragma once
#include <algorithm>

namespace g3 {
struct LCDRect {
    int x, y, w, h;
};
// Both presenters and stylus input use the same integer LCD boundaries.
inline LCDRect firstLCD(int width, int height, int count) {
    int unit = std::min(width / 4, height / (3 * count));
    return {(width - unit * 4) / 2, (height - unit * 3 * count) / 2, unit * 4, unit * 3};
}
} // namespace g3
