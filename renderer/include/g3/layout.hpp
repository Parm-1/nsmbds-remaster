#pragma once
#include <algorithm>
#include <stdexcept>
#include <string_view>

namespace g3 {
// Initial size of the 16:9 benchmark window. Fullscreen and resize
// always use the actual drawable, including high-DPI scaling.
struct WindowSize {
    int width = 0, height = 0;
    static WindowSize preset(std::string_view lines) {
        if (lines == "720") {
            return {1280, 720};
        }
        if (lines == "1080") {
            return {1920, 1080};
        }
        if (lines == "1440") {
            return {2560, 1440};
        }
        if (lines == "2160") {
            return {3840, 2160};
        }
        throw std::invalid_argument("Expected --window-height 720, 1080, 1440 or 2160");
    }
};

struct LCDRect {
    int x, y, w, h;
};
// Both presenters and stylus input use the same integer LCD boundaries.
inline LCDRect firstLCD(int width, int height, int count) {
    // Fit the full field of view. One unit is a quarter of the LCD
    // width, so the two 4:3 viewports meet on an exact pixel boundary.
    int unit = std::min(width / 4, height / (3 * count));
    int w = 4 * unit, h = 3 * unit;
    return {(width - w) / 2, (height - h * count) / 2, w, h};
}
// Map pixel centers across window, drawable and DS coordinates.
inline int lcdCoordinate(int pixel, int size, int texels) {
    return ((2 * pixel + 1) * texels) / (2 * size);
}
} // namespace g3
