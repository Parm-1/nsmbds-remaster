#include "models.hpp"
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
    std::string_view route;
    native::Address address{1, 1, 1};
    unsigned frames = 0, scale = 1;
    bool play = false, collision = false, fullscreen = false, headless = false, timestamps = false;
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
            } else if (key == "--route") {
                route = value();
                if (route != "run" && route != "mushroom") {
                    throw std::invalid_argument("Expected --route run or mushroom");
                }
            } else if (key == "--play") {
                play = true;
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
            } else if (key == "--scale") {
                std::string_view n = value();
                auto [p, err] = std::from_chars(n.data(), n.data() + n.size(), scale);
                if (err != std::errc{} || p != n.end() || !scale || scale > 8) {
                    throw std::invalid_argument("Scale must be 1..8");
                }
            } else if (key == "--frames") {
                std::string_view n = value();
                auto [p, err] = std::from_chars(n.data(), n.data() + n.size(), frames);
                if (err != std::errc{} || p != n.end() || !frames || frames > 10000000) {
                    throw std::invalid_argument("Invalid frame count");
                }
            } else if (key == "--help") {
                std::cout
                    << "g3_course --rom GAME.nds [--play] [--scale N] [--course WORLD-COURSE-AREA] "
                       "[--fullscreen] [--collision]\n"
                       "          [--headless] [--route run|mushroom] [--frames N] [--timestamps] [--dump NEW.ppm]\n";
                std::exit(0);
            } else {
                throw std::invalid_argument("Unknown option " + std::string(key));
            }
        }
        if (!rom || (headless && fullscreen)) {
            throw std::invalid_argument("Supply --rom GAME.nds and choose one display mode");
        }
        if (!route.empty() && (!play || !headless)) {
            throw std::invalid_argument("--route requires --play --headless");
        }
        if (headless && !frames) {
            frames = play ? 450 : 600;
        }
    }
};
void save(const char *path, std::span<const std::byte> pixels, unsigned scale) {
    auto f = std::fopen(path, "wbx");
    if (!f) {
        throw std::runtime_error("Cannot create new screenshot");
    }
    std::fprintf(f, "P6\n%u %u\n255\n", 256 * scale, 192 * scale);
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
    auto cart = std::make_unique<native::Cartridge>(opt.rom);
    cart->load(opt.address, *course);
    std::unique_ptr<g3::SDLWindow> window;
    if (!opt.headless) {
        SDL_SetMainReady();
        if (SDL_Init(SDL_INIT_VIDEO)) {
            throw std::runtime_error(SDL_GetError());
        }
        std::atexit(SDL_Quit);
        window = std::make_unique<g3::SDLWindow>(opt.play ? "Native course" : "Native course terrain", 768, 576, false,
                                                 opt.fullscreen, opt.scale, false, g3::Presenter::Vulkan);
    }
    g3::Vulkan renderer(opt.scale, opt.timestamps, window.get());
    renderer.loadTerrain(course->terrain);
    std::unique_ptr<native::Stage> stage;
    std::unique_ptr<native::Models> models;
    if (opt.play) {
        stage = std::make_unique<native::Stage>(*course);
        models = std::make_unique<native::Models>(*cart, renderer, *course);
    }
    cart.reset();
    int x = course->spawnX - 32, y = course->spawnY - 160;
    auto camera = course->camera(x, y);
    std::span<const g3::Actor> actors;
    if (stage) {
        actors = models->draw(*stage, camera);
    }
    for (unsigned i = 0; i < (opt.headless ? 32u : 1u); ++i) {
        renderer.submitTerrain(camera, false, actors);
    }
    renderer.wait();
    std::cout << "device=" << renderer.deviceName() << " source=native-course area=" << opt.address.world << '-'
              << opt.address.course << '-' << opt.address.area << " view=" << course->width << 'x' << course->height
              << " scale=" << opt.scale << " play=" << opt.play << " objects=" << course->objects
              << " camera=" << camera.x << ',' << camera.y << std::endl;
    using Clock = std::chrono::steady_clock;
    auto warmupReuses = renderer.terrainCommandReuses();
    auto start = Clock::now(), deadline = start;
    auto cpuStart = cpuMicros(CLOCK_THREAD_CPUTIME_ID);
    auto processStart = cpuMicros(CLOCK_PROCESS_CPUTIME_ID);
    bool mushroom = opt.route == "mushroom";
    unsigned frames = 0;
    while (!opt.frames || frames < opt.frames) {
        auto input = mushroom ? native::Controls::mushroom(frames) : native::Controls::benchmark(frames);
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
                        if (stage) {
                            stage->restart();
                        }
                        x = course->spawnX - 32;
                        y = course->spawnY - 160;
                    }
                }
            }
            if (quit) {
                break;
            }
            auto keys = SDL_GetKeyboardState(nullptr);
            input = {keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT],
                     bool(keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_X]),
                     bool(keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_Z])};
            int step = input.run ? 8 : 2;
            x += (keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT]) * step;
            y += (keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP]) * step;
        } else if (!stage) {
            unsigned distance = std::max(1, course->width - 256);
            unsigned phase = frames * 3 % (distance * 2);
            x = course->left + std::min(phase, 2 * distance - phase);
        }
        if (stage) {
            stage->step(input);
            for (auto cell : stage->dirty) {
                renderer.updateCell(cell.x, cell.y, course->terrain.cells[cell.y][cell.x]);
            }
            stage->dirty.clear();
            camera = stage->camera(opt.collision);
            actors = models->draw(*stage, camera);
        } else {
            camera = course->camera(x, y, frames, opt.collision);
        }
        x = camera.x;
        y = camera.y;
        renderer.submitTerrain(camera, false, actors);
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
                  << " mean_us=" << elapsed / frames << " fps=" << frames * 1e6 / elapsed
                  << " reused_commands=" << renderer.terrainCommandReuses() - warmupReuses;
        if (stage) {
            auto form = stage->form == native::Form::Fire    ? "fire"
                        : stage->form == native::Form::Super ? "super"
                                                             : "small";
            std::cout << " player=" << stage->player.column() << ',' << stage->player.row() << " coins=" << stage->coins
                      << " stomps=" << stage->stomps << " deaths=" << stage->deaths << " form=" << form
                      << " bonus_lives=" << stage->extraLives;
        }
        if (opt.timestamps) {
            std::cout << " device_us=" << device;
        }
        std::cout << '\n';
    }
    if (opt.dump) {
        // Read back the last camera state outside the timed interval.
        renderer.submitTerrain(camera, true, actors);
        save(opt.dump, renderer.pixels(), opt.scale);
    }
} catch (const std::exception &e) {
    std::cerr << "g3_course: " << e.what() << '\n';
    return 1;
}
