#pragma once
#include "presentation.hpp"
#include "g3/surface.hpp"
#include <SDL_vulkan.h>

namespace g3 {
// Automatic presentation lets the player retry with SDL on CPU Vulkan.
// The standalone trace viewer prefers Vulkan on all devices.
enum class Presenter { Auto, PreferVulkan, Vulkan, SDL };

// Leave room for window decorations on shorter desktops. In particular,
// the usual 512x768 dual-screen window is taller than a 720p display.
inline WindowSize initialSize(WindowSize requested, bool native, int preferredWidth) {
    if (requested.height) {
        return requested;
    }
    int rows = native ? 6 : 3;
    int unit = preferredWidth / 4;
    SDL_Rect bounds;
    if (SDL_GetDisplayUsableBounds(0, &bounds) == 0) {
        unit = std::max(64, std::min({unit, bounds.w / 4, (bounds.h - 64) / rows}));
    }
    return {unit * 4, unit * rows};
}

class SDLWindow final : public Surface {
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{nullptr, SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{nullptr, SDL_DestroyRenderer};
    std::unique_ptr<g3::Presentation> display;
    bool unlimited, allowCpu;

public:
    bool direct() const {
        return !renderer;
    }
    bool allowCpuPresentation() const override {
        return allowCpu;
    }
    bool uncapped() const override {
        return unlimited;
    }
    std::vector<const char *> extensions() const override {
        unsigned count = 0;
        if (!SDL_Vulkan_GetInstanceExtensions(window.get(), &count, nullptr)) {
            throw std::runtime_error(SDL_GetError());
        }
        std::vector<const char *> names(count);
        if (!SDL_Vulkan_GetInstanceExtensions(window.get(), &count, names.data())) {
            throw std::runtime_error(SDL_GetError());
        }
        return names;
    }
    VkSurfaceKHR create(VkInstance instance) const override {
        VkSurfaceKHR result{};
        if (!SDL_Vulkan_CreateSurface(window.get(), instance, &result)) {
            throw std::runtime_error(SDL_GetError());
        }
        return result;
    }
    VkExtent2D drawable() const override {
        int w = 0, h = 0;
        if (direct()) {
            SDL_Vulkan_GetDrawableSize(window.get(), &w, &h);
        } else if (SDL_GetRendererOutputSize(renderer.get(), &w, &h)) {
            throw std::runtime_error(SDL_GetError());
        }
        return {unsigned(w), unsigned(h)};
    }
    SDLWindow(const char *title, int width, int height, bool native, bool fullscreen, unsigned scale, bool unlimited,
              Presenter presenter)
        : unlimited(unlimited), allowCpu(presenter != Presenter::Auto) {
        unsigned flags =
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        auto open = [&](unsigned extra) {
            window.reset(
                SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags | extra));
        };
        if (presenter != Presenter::SDL) {
            open(SDL_WINDOW_VULKAN);
        }
        if (!window && presenter != Presenter::Vulkan) {
            open(0);
            if (!window) {
                throw std::runtime_error(SDL_GetError());
            }
            renderer.reset(SDL_CreateRenderer(window.get(), -1, 0));
            if (!renderer) {
                throw std::runtime_error(SDL_GetError());
            }
            display = std::make_unique<g3::Presentation>(renderer.get(), native, scale);
        }
        if (!window) {
            throw std::runtime_error(SDL_GetError());
        }
        SDL_SetWindowMinimumSize(window.get(), 256, native ? 384 : 192);
    }
    SDL_Window *handle() const {
        return window.get();
    }
    void toggleFullscreen() {
        bool full = SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN;
        if (SDL_SetWindowFullscreen(window.get(), full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP)) {
            throw std::runtime_error(SDL_GetError());
        }
    }
    void redraw() const {
        display->redraw();
    }
    void present(std::span<const std::byte> top, std::span<const std::byte> bottom) {
        display->present(top, bottom);
    }
};
} // namespace g3
