#include "g3/vulkan.hpp"
#include "g3/host.hpp"
#include "replay.hpp"
#include <charconv>
#include <chrono>
#include <iostream>
#include <string>
#ifdef G3_SDL
    #include "presentation.hpp"
#endif

void initScene(g3::Display &);
void drawScene(g3::Display &, unsigned, int, int);

namespace {
using namespace g3;
using Clock = std::chrono::steady_clock;
struct Options {
    unsigned frames = 0, scale = 1;
    bool window = false, fullscreen = false, native = true, verify = false, timestamps = false;
    const char *trace = nullptr;
    Options(int argc, char **argv) {
        bool modeSet = false, windowed = false;
        for (int i = 1; i < argc; ++i) {
            std::string_view key(argv[i]);
            if (key == "--window") {
                windowed = true;
            } else if (key == "--fullscreen") {
                fullscreen = true;
            } else if (key == "--mode" && i + 1 < argc) {
                std::string_view mode(argv[++i]);
                if (mode != "native" && mode != "remaster") {
                    throw std::invalid_argument("expected --mode native or remaster");
                }
                native = mode == "native";
                modeSet = true;
            } else if (key == "--verify") {
                verify = true;
            } else if (key == "--timestamps") {
                timestamps = true;
            } else if (key == "--trace" && i + 1 < argc) {
                trace = argv[++i];
            } else if ((key == "--frames" || key == "--scale") && i + 1 < argc) {
                std::string_view input(argv[++i]);
                unsigned value;
                auto [p, ec] = std::from_chars(input.begin(), input.end(), value);
                if (ec != std::errc{} || p != input.end() || !value || value > 1000000) {
                    throw std::invalid_argument("invalid count");
                }
                if (key == "--scale") {
                    scale = value;
                } else {
                    frames = value;
                }
            } else {
                throw std::invalid_argument(
                    "usage: g3_linux [--trace FILE] [--mode native|remaster] [--window|--fullscreen] [--frames N] "
                    "[--scale N] [--timestamps] [--verify]");
            }
        }
        if (windowed && fullscreen) {
            throw std::invalid_argument("choose either --window or --fullscreen");
        }
        window = modeSet || windowed || fullscreen;
        if (!modeSet) {
            native = !fullscreen;
        }
        if (!windowed && !native) {
            fullscreen = true;
        }
        if (verify && (!trace || scale != 1)) {
            throw std::invalid_argument("verification requires --trace and scale 1");
        }
    }
};

class Window {
#ifdef G3_SDL
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{nullptr, SDL_DestroyWindow};
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{nullptr, SDL_DestroyRenderer};
    std::unique_ptr<Presentation> presentation;
    bool native;
#endif
public:
    int x = 0, y = 0;
    bool paused = false;
    explicit Window(const Options &opts) {
#ifdef G3_SDL
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            throw std::runtime_error(SDL_GetError());
        }
        std::atexit(SDL_Quit);
        native = opts.native;
        int width = native ? 512 : 768, height = native ? 768 : 576;
        SDL_Rect bounds;
        if (SDL_GetDisplayUsableBounds(0, &bounds) == 0) {
            int unit = std::max(1, std::min({width / 4, bounds.w / 4, (bounds.h - 64) / (native ? 6 : 3)}));
            width = unit * 4;
            height = unit * (native ? 6 : 3);
        }
        window.reset(SDL_CreateWindow(native ? "DS graphics runtime - Native" : "DS graphics runtime - Remaster",
                                      SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height,
                                      SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                                          (opts.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0)));
        if (!window) {
            throw std::runtime_error(SDL_GetError());
        }
        renderer.reset(SDL_CreateRenderer(window.get(), -1, 0));
        if (!renderer) {
            throw std::runtime_error(SDL_GetError());
        }
        presentation = std::make_unique<Presentation>(renderer.get(), native, opts.scale);
#else
        (void) opts;
        throw std::runtime_error("rebuild with SDL2 development headers for display modes");
#endif
    }
    bool poll() {
#ifdef G3_SDL
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                return false;
            }
            if (e.type == SDL_WINDOWEVENT &&
                (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_EXPOSED) &&
                paused) {
                presentation->redraw();
            }
            if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                if (e.key.keysym.sym == SDLK_ESCAPE) {
                    return false;
                }
                if (e.key.keysym.sym == SDLK_F11) {
                    bool full = SDL_GetWindowFlags(window.get()) & SDL_WINDOW_FULLSCREEN;
                    if (SDL_SetWindowFullscreen(window.get(), full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
                        throw std::runtime_error(SDL_GetError());
                    }
                }
                if (e.key.keysym.sym == SDLK_SPACE) {
                    paused = !paused;
                }
            }
        }
        auto k = SDL_GetKeyboardState(nullptr);
        x = std::clamp(x + k[SDL_SCANCODE_RIGHT] - k[SDL_SCANCODE_LEFT], -128, 128);
        y = std::clamp(y + k[SDL_SCANCODE_UP] - k[SDL_SCANCODE_DOWN], -96, 96);
        if (paused) {
            SDL_Delay(10);
        }
#endif
        return true;
    }
    void present(Vulkan &gpu) {
#ifdef G3_SDL
        if (native) {
            presentation->present(gpu.pixels(), gpu.secondaryPixels());
        } else {
            presentation->present(gpu.pixels());
        }
#else
        (void) gpu;
#endif
    }
};

struct Session {
    std::vector<trace::Record> data;
    std::unique_ptr<trace::Memory> state = std::make_unique<trace::Memory>();
    Geometry geometry;
    Replay replay;
    Vulkan gpu;
    explicit Session(const Options &opts) : gpu(opts.scale, opts.timestamps) {
        if (opts.trace) {
            std::unique_ptr<FILE, int (*)(FILE *)> file(std::fopen(opts.trace, "rb"), std::fclose);
            if (!file) {
                throw std::runtime_error("cannot open trace");
            }
            data = trace::read(file.get());
        } else {
            initScene(state->display);
        }
    }
    void submit(unsigned i, bool readback, Window *window = nullptr) {
        Frame f;
        if (data.empty()) {
            Capture capture(geometry);
            geometry.nextFrame();
            drawScene(state->display, i, window ? window->x : 0, window ? window->y : 0);
            f = geometry.frame();
        } else {
            auto index = i % data.size();
            if (!index) {
                std::memset(state.get(), 0, sizeof(*state));
            }
            auto &record = data[index];
            record.apply(*state, readback && !window);
            gpu.writeTexture(0, std::as_bytes(std::span(state->texture)));
            gpu.writePalette(0, std::as_bytes(std::span(state->palette)));
            f = replay.decode(record);
        }
        gpu.submitScreens(f, state->display, readback);
    }
    void verify() {
        std::uint64_t error = 0, different = 0;
        for (unsigned i = 0; i < data.size(); ++i) {
            submit(i, true);
            std::array surfaces{gpu.pixels(), gpu.secondaryPixels()};
            for (unsigned plane = 0; plane < 2; ++plane) {
                auto out = surfaces[plane];
                for (unsigned j = 0; j < 256 * 192; ++j) {
                    Word ref = state->reference[plane][j / 256][j % 256];
                    int worst = 0;
                    for (int c = 0; c < 3; ++c) {
                        int delta = std::abs(int(out[4 * j + c]) - int((ref >> (16 - 8 * c)) & 255));
                        error += delta;
                        worst = std::max(worst, delta);
                    }
                    different += worst > 8;
                }
            }
        }
        double total = double(data.size()) * 256 * 384;
        std::cout << "verified_frames=" << data.size() << " rgb_mae=" << error / (3 * total)
                  << " pixels_over_8_percent=" << 100 * different / total << '\n';
    }
};
} // namespace

int main(int argc, char **argv) try {
    Options opts(argc, argv);
    Session session(opts);
    std::unique_ptr<Window> window;
    if (opts.window) {
        window = std::make_unique<Window>(opts);
    }
    auto count = session.data.size();
    std::cout << "device=" << session.gpu.deviceName() << " source=" << (count ? "trace" : "synthetic")
              << " layout=" << (window ? (opts.native ? "native" : "remaster") : "headless")
              << " trace_frames=" << count << " scale=" << opts.scale << std::endl;
    if (opts.verify) {
        session.verify();
    }
    unsigned limit = opts.frames ? opts.frames : (window ? 0 : count ? count : 300);
    if (!window) {
        unsigned warm = count ? std::min<std::size_t>(count, 32) : 32;
        for (unsigned i = 0; i < warm; ++i) {
            session.submit(i, false);
        }
        session.gpu.wait();
    }
    auto start = Clock::now();
    unsigned frames = 0;
    double reference = 0;
    std::vector<double> times;
    if (limit) {
        times.reserve(limit);
    }
    while (!limit || frames < limit) {
        if (window && !window->poll()) {
            break;
        }
        if (window && window->paused) {
            continue;
        }
        auto before = Clock::now();
        session.submit(frames, !!window, window.get());
        if (window) {
            window->present(session.gpu);
        }
        if (count) {
            reference += session.data[frames % count].header.referenceNs / 1000.;
        }
        ++frames;
        if (!window) {
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - before).count());
        }
    }
    auto device = session.gpu.wait();
    double us = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    if (!frames) {
        return 0;
    }
    std::cout << "frames=" << frames << " mode=" << (window ? "presented" : "offscreen")
              << " drained_mean_us=" << us / frames << " fps=" << 1e6 * frames / us;
    if (!window) {
        std::sort(times.begin(), times.end());
        std::cout << " loop_p95_us=" << times[frames * 95 / 100];
    }
    if (opts.timestamps) {
        std::cout << " device_interval_us=" << device;
    }
    if (reference) {
        std::cout << " captured_software_render_mean_us=" << reference / frames;
    }
    std::cout << '\n';
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
