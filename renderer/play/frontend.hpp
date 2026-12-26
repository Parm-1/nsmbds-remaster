// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "session.hpp"
#include "video.hpp"
#include "presentation.hpp"

namespace player {
class Frontend {
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{nullptr, SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{nullptr, SDL_DestroyRenderer};
    std::unique_ptr<g3::Presentation> display;
    SDL_AudioDeviceID audio = 0;
    bool native;

public:
    bool paused = false, bottom = false;
    Frontend(bool native, bool fullscreen, unsigned scale, bool sound) : native(native) {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO)) {
            throw std::runtime_error(SDL_GetError());
        }
        window.reset(SDL_CreateWindow(
            "G3 Play", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 512, native ? 768 : 384,
            SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0)));
        if (!window) {
            throw std::runtime_error(SDL_GetError());
        }
        renderer.reset(SDL_CreateRenderer(window.get(), -1, 0));
        if (!renderer) {
            throw std::runtime_error(SDL_GetError());
        }
        display = std::make_unique<g3::Presentation>(renderer.get(), native, scale);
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
        display.reset();
        renderer.reset();
        window.reset();
        SDL_Quit();
    }
    bool poll() {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                return false;
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                switch (e.key.keysym.sym) {
                    case SDLK_ESCAPE:
                        return false;
                    case SDLK_SPACE:
                        paused = !paused;
                        break;
                    case SDLK_F11:
                        if (SDL_SetWindowFullscreen(window.get(),
                                                    (SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN)
                                                        ? 0
                                                        : SDL_WINDOW_FULLSCREEN_DESKTOP)) {
                            throw std::runtime_error(SDL_GetError());
                        }
                        break;
                }
            }
        }
        bottom = !native && SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_TAB];
        if (paused) {
            display->redraw();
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
        int x, y, w, h, dw, dh;
        if ((native || bottom) && SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK) {
            SDL_GetWindowSize(window.get(), &w, &h);
            if (w > 0 && h > 0 && !SDL_GetRendererOutputSize(renderer.get(), &dw, &dh)) {
                auto rect = display->firstLCD(dw, dh);
                x = x * dw / w - rect.x;
                y = y * dh / h - rect.y - (native ? rect.h : 0);
                if (x >= 0 && x < rect.w && y >= 0 && y < rect.h) {
                    input.x = x * 256 / rect.w;
                    input.y = y * 192 / rect.h;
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
        display->present(video.pixels(bottom ? 1 : 0), video.pixels(1));
    }
};
} // namespace player
