#include "../src/presentation.hpp"
#include "check.hpp"
#include <vector>

namespace {
using Color = std::array<unsigned char, 4>;
constexpr Color top{255, 0, 0, 255}, bottom{0, 255, 0, 255}, bars{0, 0, 0, 255};

void checkLayout(bool native, int width, int height, SDL_Rect lcd, unsigned scale = 1) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> target(
        SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32), SDL_FreeSurface);
    CHECK(target);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(SDL_CreateSoftwareRenderer(target.get()),
                                                                           SDL_DestroyRenderer);
    CHECK(renderer);
    g3::Presentation view(renderer.get(), native, scale);
    std::vector<Color> first(256 * 192 * scale * scale, top), second(first.size(), bottom);
    // A nonuniform source catches stretched columns, interpolation and
    // one-pixel sampling errors that a pair of solid planes would hide.
    if (scale == 1) {
        for (unsigned i = 0; i < first.size(); ++i) {
            first[i] = {255, static_cast<unsigned char>(i % 256), static_cast<unsigned char>(i / 256), 255};
        }
    }
    view.present(std::as_bytes(std::span(first)), std::as_bytes(std::span(second)));
    std::vector<Color> output(width * height);
    CHECK(SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_RGBA32, output.data(), width * 4) == 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Color expected = bars;
            if (x >= lcd.x && x < lcd.x + lcd.w && y >= lcd.y) {
                if (y < lcd.y + lcd.h) {
                    if (scale == 1) {
                        int zoom = lcd.w / 256;
                        expected = first[((y - lcd.y) / zoom) * 256 + (x - lcd.x) / zoom];
                    } else {
                        expected = top;
                    }
                } else if (native && y < lcd.y + 2 * lcd.h) {
                    expected = bottom;
                }
            }
            CHECK(output[y * width + x] == expected);
        }
    }
}
} // namespace

int main() {
    CHECK(SDL_Init(SDL_INIT_VIDEO) == 0);
    checkLayout(true, 512, 768, {0, 0, 512, 384});
    checkLayout(true, 1280, 720, {512, 168, 256, 192}, 2);
    checkLayout(true, 401, 815, {72, 215, 256, 192});
    checkLayout(false, 1920, 1080, {320, 60, 1280, 960});
    checkLayout(false, 768, 1024, {0, 224, 768, 576}, 2);
    checkLayout(false, 1025, 769, {0, 0, 1024, 768});
    checkLayout(true, 1024, 900, {256, 66, 512, 384});
    checkLayout(false, 256, 192, {0, 0, 256, 192});
    checkLayout(false, 767, 575, {127, 95, 512, 384});
    SDL_Quit();
}
