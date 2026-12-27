// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "session.hpp"
#include "video.hpp"
#include "sdl_window.hpp"

namespace player {
class Frontend {
    std::unique_ptr<g3::SDLWindow> window;
    SDL_AudioDeviceID audio = 0;
    bool native, manualPause = false;

public:
    bool paused = false, bottom = false;
    g3::Surface *surface() const {
        return window->direct() ? window.get() : nullptr;
    }
    VkExtent2D drawable() const {
        return window->drawable();
    }
    const char *driver() const {
        SDL_RendererInfo info{};
        return SDL_GetRendererInfo(SDL_GetRenderer(window->handle()), &info) == 0 ? info.name : "unknown";
    }
    Frontend(bool native, bool fullscreen, unsigned scale, bool sound, bool unlimited, g3::Presenter presenter,
             g3::WindowSize size)
        : native(native) {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO)) {
            throw std::runtime_error(SDL_GetError());
        }
        size = g3::initialSize(size, native, 512);
        window = std::make_unique<g3::SDLWindow>("G3 Play", size.width, size.height, native, fullscreen, scale,
                                                 unlimited, presenter);
        if (sound) {
            SDL_AudioSpec spec{};
            spec.freq = 48000;
            spec.format = AUDIO_S16SYS;
            spec.channels = 2;
            spec.samples = 1024;
            if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
                audio = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
            }
            if (audio) {
                SDL_PauseAudioDevice(audio, 0);
            } else {
                std::fprintf(stderr, "Audio unavailable: %s\n", SDL_GetError());
            }
        }
    }
    ~Frontend() {
        if (audio) {
            SDL_CloseAudioDevice(audio);
        }
        window.reset();
        SDL_Quit();
    }
    bool poll(Video &video, bool mainBottom) {
        bool exposed = false;
        SDL_Event e;
        bool waiting = paused;
        if (waiting && !SDL_WaitEvent(&e)) {
            throw std::runtime_error(SDL_GetError());
        }
        while (waiting || SDL_PollEvent(&e)) {
            waiting = false;
            if (e.type == SDL_WINDOWEVENT &&
                (e.window.event == SDL_WINDOWEVENT_EXPOSED || e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED)) {
                exposed = true;
            }
            if (e.type == SDL_QUIT) {
                return false;
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                switch (e.key.keysym.sym) {
                    case SDLK_ESCAPE:
                        return false;
                    case SDLK_SPACE:
                        manualPause = !manualPause;
                        break;
                    case SDLK_F11:
                        window->toggleFullscreen();
                        break;
                }
            }
        }
        bool hidden = SDL_GetWindowFlags(window->handle()) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED);
        bool suspended = manualPause || hidden;
        if (audio && suspended != paused) {
            SDL_PauseAudioDevice(audio, suspended);
        }
        paused = suspended;
        bool wasBottom = bottom;
        bottom = !native && (mainBottom != bool(SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB]));
        if (paused && !hidden && (exposed || bottom != wasBottom)) {
            if (surface()) {
                video.present(native, bottom);
            } else if (bottom != wasBottom && video.hasImage()) {
                window->present(video.pixels(bottom ? 1 : 0), {});
            } else {
                window->redraw();
            }
        }
        return true;
    }
    Input controls() {
        Input input;
        auto *keys = SDL_GetKeyboardState(nullptr);
        constexpr SDL_Scancode mapped[] = {SDL_SCANCODE_Z,      SDL_SCANCODE_X,     SDL_SCANCODE_RSHIFT,
                                           SDL_SCANCODE_RETURN, SDL_SCANCODE_RIGHT, SDL_SCANCODE_LEFT,
                                           SDL_SCANCODE_UP,     SDL_SCANCODE_DOWN,  SDL_SCANCODE_W,
                                           SDL_SCANCODE_Q,      SDL_SCANCODE_A,     SDL_SCANCODE_S};
        for (unsigned i = 0; i < 12; ++i) {
            if (keys[mapped[i]]) {
                input.keys &= ~(1u << i);
            }
        }
        int x, y, w, h;
        if ((native || bottom) && SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK) {
            SDL_GetWindowSize(window->handle(), &w, &h);
            if (x >= 0 && x < w && y >= 0 && y < h) {
                auto size = window->drawable();
                int dw = size.width, dh = size.height;
                auto rect = g3::firstLCD(dw, dh, native ? 2 : 1);
                x = g3::lcdCoordinate(x, w, dw) - rect.x;
                y = g3::lcdCoordinate(y, h, dh) - rect.y - (native ? rect.h : 0);
                if (x >= 0 && x < rect.w && y >= 0 && y < rect.h) {
                    input.x = g3::lcdCoordinate(x, rect.w, 256);
                    input.y = g3::lcdCoordinate(y, rect.h, 192);
                }
            }
        }
        return input;
    }
    void present(Video &video, std::span<const melonDS::s16> samples) {
        if (audio && !samples.empty() && SDL_GetQueuedAudioSize(audio) < 4800 * 4 &&
            SDL_QueueAudio(audio, samples.data(), samples.size_bytes())) {
            throw std::runtime_error(SDL_GetError());
        }
        if (surface()) {
            video.present(native, bottom);
        } else if (native) {
            window->present(video.pixels(0), video.pixels(1));
        } else {
            window->present(video.pixels(bottom ? 1 : 0), {});
        }
    }
};
} // namespace player
