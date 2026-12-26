#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <stdexcept>
#include <SDL.h>

namespace g3 {
// Presentation alone chooses which physical LCDs to display. Keep the two
// render targets independent so the remaster can use its own overlay.
class Presentation {
    struct FreeTexture {
        void operator()(SDL_Texture *t) const {
            SDL_DestroyTexture(t);
        }
    };
    SDL_Renderer *renderer;
    int count;
    int pitch, rows;
    std::array<std::unique_ptr<SDL_Texture, FreeTexture>, 2> textures;
    bool ready = false;

public:
    Presentation(SDL_Renderer *renderer, bool native, unsigned scale)
        : renderer(renderer), count(native ? 2 : 1), pitch(256 * scale * 4), rows(192 * scale) {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
        for (int i = 0; i < count; ++i) {
            textures[i].reset(
                SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, 256 * scale, rows));
            if (!textures[i]) {
                throw std::runtime_error(SDL_GetError());
            }
        }
    }

    SDL_Rect firstLCD(int width, int height) const {
        int unit = std::min(width / 4, height / (3 * count));
        return {(width - unit * 4) / 2, (height - unit * 3 * count) / 2, unit * 4, unit * 3};
    }

    void redraw() const {
        if (!ready) {
            return;
        }
        int width, height;
        if (SDL_GetRendererOutputSize(renderer, &width, &height) != 0 ||
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) != 0 || SDL_RenderClear(renderer) != 0) {
            throw std::runtime_error(SDL_GetError());
        }

        // Use the largest exact 4:3 rectangle that fits each LCD. Both
        // halves share an integer boundary even at odd window sizes.
        auto dst = firstLCD(width, height);
        for (int i = 0; dst.w > 0 && i < count; ++i) {
            if (SDL_RenderCopy(renderer, textures[i].get(), nullptr, &dst) != 0) {
                throw std::runtime_error(SDL_GetError());
            }
            dst.y += dst.h;
        }
        SDL_RenderPresent(renderer);
    }

    void present(std::span<const std::byte> primary, std::span<const std::byte> secondary = {}) {
        std::array planes{primary, secondary};
        for (int i = 0; i < count; ++i) {
            if (planes[i].size() != std::size_t(pitch) * rows) {
                throw std::invalid_argument("incorrect LCD buffer size");
            }
            if (SDL_UpdateTexture(textures[i].get(), nullptr, planes[i].data(), pitch) != 0) {
                throw std::runtime_error(SDL_GetError());
            }
        }
        ready = true;
        redraw();
    }
};
} // namespace g3
