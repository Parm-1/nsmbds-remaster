#include "course.hpp"
#include "g3/vulkan.hpp"
#include "sdl_window.hpp"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <ctime>
#include <iostream>
#include <string>
#include <thread>

namespace {
struct Options {
    const char *rom = nullptr, *dump = nullptr;
    native::Address address{1, 1, 1};
    unsigned frames = 0;
    bool collision = false, fullscreen = false, headless = false, timestamps = false;
    Options(int argc, char **argv) {
        for (int i = 1; i < argc; ++i) {
            std::string_view key = argv[i];
            auto value = [&]() {
                if (++i >= argc) {
                    throw std::invalid_argument("Missing option value");
                }
                return argv[i];
            };
            if (key == "--rom") {
                rom = value();
            } else if (key == "--course") {
                address = native::Address::parse(value());
            } else if (key == "--dump") {
                dump = value();
            } else if (key == "--collision") {
                collision = true;
            } else if (key == "--fullscreen") {
                fullscreen = true;
            } else if (key == "--headless") {
                headless = true;
            } else if (key == "--timestamps") {
                timestamps = true;
            } else if (key == "--frames") {
                std::string_view n = value();
                auto [p, err] = std::from_chars(n.data(), n.data() + n.size(), frames);
                if (err != std::errc{} || p != n.end() || !frames || frames > 10000000) {
                    throw std::invalid_argument("Invalid frame count");
                }
            } else if (key == "--help") {
                std::cout << "g3_course --rom GAME.nds [--course WORLD-COURSE-AREA] [--fullscreen] [--collision]\n"
                             "          [--headless] [--frames N] [--timestamps] [--dump NEW.ppm]\n";
                std::exit(0);
            } else {
                throw std::invalid_argument("Unknown option " + std::string(key));
            }
        }
        if (!rom || (headless && fullscreen)) {
            throw std::invalid_argument("Supply --rom GAME.nds and choose one display mode");
        }
        if (headless && !frames) {
            frames = 600;
        }
    }
};
void save(const char *path, std::span<const std::byte> pixels) {
    auto f = std::fopen(path, "wbx");
    if (!f) {
        throw std::runtime_error("Cannot create new screenshot");
    }
    std::fprintf(f, "P6\n256 192\n255\n");
    for (size_t i = 0; i < pixels.size(); i += 4) {
        std::fwrite(pixels.data() + i, 1, 3, f);
    }
    bool failed = std::ferror(f);
    if (std::fclose(f) || failed) {
        throw std::runtime_error("Failed to write screenshot");
    }
}
double cpuMicros(clockid_t clock) {
    timespec t{};
    if (clock_gettime(clock, &t)) {
        throw std::runtime_error("CPU clock unavailable");
    }
    return 1e6 * t.tv_sec + t.tv_nsec / 1000.;
}
} // namespace

int main(int argc, char **argv) try {
    Options opt(argc, argv);
    auto course = std::make_unique<native::Course>();
    native::Cartridge(opt.rom).load(opt.address, *course);
    std::unique_ptr<g3::SDLWindow> window;
    if (!opt.headless) {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO)) {
            throw std::runtime_error(SDL_GetError());
        }
        std::atexit(SDL_Quit);
        window = std::make_unique<g3::SDLWindow>("Native course terrain", 768, 576, false, opt.fullscreen, 1, false,
                                                 g3::Presenter::Vulkan);
    }
    g3::Vulkan renderer(1, opt.timestamps, window.get());
    renderer.loadTerrain(course->terrain);
    int x = course->spawnX - 32, y = course->spawnY - 160;
    auto camera = course->camera(x, y);
    for (unsigned i = 0; i < (opt.headless ? 32u : 1u); ++i) {
        renderer.submitTerrain(camera);
    }
    renderer.wait();
    std::cout << "device=" << renderer.deviceName() << " source=native-course area=" << opt.address.world << '-'
              << opt.address.course << '-' << opt.address.area << " view=" << course->width << 'x' << course->height
              << " objects=" << course->objects << " camera=" << camera.x << ',' << camera.y << std::endl;
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now(), deadline = start;
    auto cpuStart = cpuMicros(CLOCK_THREAD_CPUTIME_ID);
    auto processStart = cpuMicros(CLOCK_PROCESS_CPUTIME_ID);
    unsigned frames = 0;
    while (!opt.frames || frames < opt.frames) {
        if (window) {
            SDL_Event e;
            bool quit = false;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT) {
                    quit = true;
                }
                if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    if (e.key.keysym.sym == SDLK_ESCAPE) {
                        quit = true;
                    }
                    if (e.key.keysym.sym == SDLK_F11) {
                        window->toggleFullscreen();
                    }
                    if (e.key.keysym.sym == SDLK_c) {
                        opt.collision = !opt.collision;
                    }
                    if (e.key.keysym.sym == SDLK_HOME) {
                        x = course->spawnX - 32;
                        y = course->spawnY - 160;
                    }
                }
            }
            if (quit) {
                break;
            }
            auto keys = SDL_GetKeyboardState(nullptr);
            int step = keys[SDL_SCANCODE_LSHIFT] ? 8 : 2;
            x += (keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]) * step;
            y += (keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]) * step;
        } else {
            unsigned distance = std::max(1, course->width - 256);
            unsigned phase = frames * 3 % (distance * 2);
            x = course->left + std::min(phase, 2 * distance - phase);
        }
        camera = course->camera(x, y, frames, opt.collision);
        x = camera.x;
        y = camera.y;
        renderer.submitTerrain(camera);
        if (window) {
            renderer.present(false, false);
            deadline = std::max(Clock::now(), deadline + std::chrono::nanoseconds(16666667));
            std::this_thread::sleep_until(deadline);
        }
        ++frames;
    }
    auto device = renderer.wait();
    auto cpu = cpuMicros(CLOCK_THREAD_CPUTIME_ID) - cpuStart;
    auto process = cpuMicros(CLOCK_PROCESS_CPUTIME_ID) - processStart;
    double elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
    if (frames) {
        std::cout << "frames=" << frames << " main_cpu_us=" << cpu / frames << " process_cpu_us=" << process / frames
                  << " mean_us=" << elapsed / frames << " fps=" << frames * 1e6 / elapsed;
        if (opt.timestamps) {
            std::cout << " device_us=" << device;
        }
        std::cout << '\n';
    }
    if (opt.dump) {
        // Read back the last camera state outside the timed interval.
        renderer.submitTerrain(camera, true);
        save(opt.dump, renderer.pixels());
    }
} catch (const std::exception &e) {
    std::cerr << "g3_course: " << e.what() << '\n';
    return 1;
}
