#pragma once
#include <algorithm>

namespace g3 {
struct LCDRect {
    int x, y, w, h;
};
// Both presenters and stylus input use the same integer LCD boundaries.
inline LCDRect firstLCD(int width, int height, int count) {
    // Whole LCD pixels in physical drawable coordinates. SDL enforces
    // a one-LCD minimum per screen. A zero extent suspends presentation.
    int scale = std::min(width / 256, height / (192 * count));
    int w = 256 * scale, h = 192 * scale;
    return {(width - w) / 2, (height - h * count) / 2, w, h};
}
} // namespace g3
