// SPDX-License-Identifier: GPL-3.0-or-later
#include "frontend.hpp"
#include <charconv>
#include <chrono>
#include <thread>
#include <iostream>
#include <ctime>
#include <vector>

namespace player {
struct Options {
    fs::path rom, record, replay, dump;
    g3::Presenter presenter = g3::Presenter::Auto;
    bool timestamps = false, sync = false, takeover = false, fresh = false, vulkan = true, headless = false,
         native = true, unlimited = false, mute = false, interpreter = false;
    bool followMain = false, fastSeek = false;
    std::optional<bool> fullscreen;
    g3::WindowSize size;
    unsigned scale = 1, frames = 0, skip = 0;
    struct Segment {
        unsigned skip, frames;
    };
    std::vector<Segment> segments;
    Options(int argc, char **argv) {
        for (int i = 1; i < argc; ++i) {
            std::string arg = argv[i];
            auto value = [&]() -> std::string {
                check(++i < argc, "Missing value for " + arg);
                return argv[i];
            };
            auto number = [&](unsigned min, unsigned max) {
                auto s = value();
                unsigned v = 0;
                auto end = s.data() + s.size();
                auto result = std::from_chars(s.data(), end, v);
                check(result.ec == std::errc() && result.ptr == end && v >= min && v <= max, "Invalid " + arg);
                return v;
            };
            if (arg == "--rom") {
                rom = value();
            } else if (arg == "--record-input") {
                record = value();
            } else if (arg == "--replay-input") {
                replay = value();
            } else if (arg == "--dump") {
                dump = value();
            } else if (arg == "--segment") {
                Segment next{number(0, 10000000), number(1, 10000000)};
                check(segments.empty() || next.skip >= segments.back().skip + segments.back().frames,
                      "Expected ordered, non-overlapping segments");
                segments.push_back(next);
            } else if (arg == "--frames") {
                frames = number(1, 10000000);
            } else if (arg == "--skip") {
                skip = number(0, 10000000);
            } else if (arg == "--scale") {
                scale = number(1, 16);
            } else if (arg == "--take-over") {
                takeover = true;
            } else if (arg == "--fast-seek") {
                fastSeek = true;
            } else if (arg == "--timestamps") {
                timestamps = true;
            } else if (arg == "--sync") {
                sync = true;
            } else if (arg == "--headless") {
                headless = true;
            } else if (arg == "--unlimited") {
                unlimited = true;
            } else if (arg == "--fresh-save") {
                fresh = true;
            } else if (arg == "--mute") {
                mute = true;
            } else if (arg == "--interpreter") {
                interpreter = true;
            } else if (arg == "--window-height") {
                size = g3::WindowSize::preset(value());
            } else if (arg == "--fullscreen") {
                fullscreen = true;
            } else if (arg == "--window") {
                fullscreen = false;
            } else if (arg == "--mode") {
                auto mode = value();
                check(mode == "native" || mode == "remaster" || mode == "main", "Expected native, remaster or main");
                native = mode == "native";
                followMain = mode == "main";
            } else if (arg == "--present") {
                auto name = value();
                check(name == "vulkan" || name == "sdl" || name == "auto", "Expected auto, vulkan or sdl");
                presenter = name == "vulkan" ? g3::Presenter::Vulkan
                            : name == "sdl"  ? g3::Presenter::SDL
                                             : g3::Presenter::Auto;
            } else if (arg == "--renderer") {
                auto name = value();
                check(name == "vulkan" || name == "software", "Expected vulkan or software");
                vulkan = name == "vulkan";
            } else if (arg == "--help") {
                std::cout
                    << "g3_play --rom GAME.nds [--renderer vulkan|software] [--mode native|remaster|main]\n"
                       "  [--present auto|vulkan|sdl] [--window|--fullscreen] [--window-height 720|1080|1440|2160]\n"
                       "  [--scale 1..16] [--fresh-save] "
                       "[--mute] [--unlimited] "
                       "[--interpreter]\n"
                       "  [--record-input NEW.g3input | --replay-input FILE.g3input [--take-over | --fast-seek]]\n"
                       "  [--headless] [--sync] [--timestamps] [--skip N] [--frames N] [--dump NEW.ppm]\n"
                       "  Headless software replay also accepts repeated --segment SKIP FRAMES\n";
                std::exit(0);
            } else {
                throw std::runtime_error("Unknown option " + arg);
            }
        }
        if (size.height) {
            check(!headless && !fullscreen.value_or(false), "--window-height requires windowed play");
            fullscreen = false;
        }
        check(presenter == g3::Presenter::Auto || !headless, "--present requires a window");
        check(vulkan || presenter != g3::Presenter::Vulkan, "Vulkan presentation requires the Vulkan renderer");
        check(!rom.empty(), "Supply --rom GAME.nds or use --help");
        check(record.empty() || replay.empty(), "Select either recording or replay");
        check(!takeover || (!replay.empty() && !headless && skip),
              "--take-over requires --replay-input, --skip N and a window");
        check(!fastSeek || (!replay.empty() && !headless && skip && !takeover && !unlimited),
              "--fast-seek requires a paced window replay with --skip N and no takeover");
        check(segments.empty() || (headless && !vulkan && !replay.empty() && !skip && !frames && dump.empty()),
              "--segment requires headless software replay without --skip, --frames or --dump");
        check(!headless || frames || !replay.empty(), "Headless runs need --frames or --replay-input");
    }
};

void report(Video &video, const Options &opt, std::vector<double> &times) {
    check(!times.empty(), "No measured frames");
    double total = 0;
    for (auto t : times) {
        total += t;
    }
    std::sort(times.begin(), times.end());
    std::cout << "frames=" << times.size() << " skip=" << opt.skip << " mean_us=" << total / times.size()
              << " p95_us=" << times[(times.size() * 95 - 1) / 100] << " fps=" << times.size() * 1e6 / total
              << " vulkan_frames=" << video.vulkanFrames << " software_frames=" << video.softwareFrames;
    if (!video.captured()) {
        std::cout << "\n";
        return;
    }
    File dump;
    if (!opt.dump.empty()) {
        dump.create(opt.dump);
        auto header = "P6\n" + std::to_string(256 * opt.scale) + " " + std::to_string(384 * opt.scale) + "\n255\n";
        dump.write(header.data(), header.size());
    }
    for (unsigned screen : {0, 1}) {
        auto p = video.pixels(screen);
        std::vector<u8> rgb;
        rgb.reserve(p.size() / 4 * 3);
        for (size_t i = 0; i < p.size(); ++i) {
            if (i % 4 != 3) {
                rgb.push_back(u8(p[i]));
            }
        }
        std::cout << (screen ? " bottom=" : " top=") << std::hex << checksum(rgb) << std::dec;
        if (!opt.dump.empty()) {
            dump.write(rgb.data(), rgb.size());
        }
    }
    dump.close();
    std::cout << "\n";
}
double cpuMicros(clockid_t id) {
    timespec value{};
    if (clock_gettime(id, &value)) {
        throw std::runtime_error("CPU clock unavailable");
    }
    return value.tv_sec * 1e6 + value.tv_nsec / 1000.;
}
int play(Options opt) {
    Session session;
    // Keep the window alive until its Vulkan surface has been released.
    std::unique_ptr<Frontend> ui;
    auto open = [&](g3::Presenter presenter) {
        if (!opt.headless) {
            ui = std::make_unique<Frontend>(opt.native, opt.fullscreen.value_or(!opt.native), opt.scale,
                                            !opt.mute && !opt.unlimited, opt.unlimited, presenter, opt.size);
        }
        return std::make_unique<Video>(opt.vulkan, opt.scale, opt.timestamps, ui ? ui->surface() : nullptr,
                                       opt.sync || !opt.dump.empty());
    };
    std::unique_ptr<Video> backend;
    try {
        backend = open(opt.vulkan ? opt.presenter : g3::Presenter::SDL);
    } catch (const std::runtime_error &e) {
        if (!ui || !ui->surface() || opt.presenter != g3::Presenter::Auto) {
            throw;
        }
        std::cerr << "Selecting SDL presentation (" << e.what() << ").\n";
        ui.reset();
        backend = open(g3::Presenter::SDL);
    }
    auto &video = *backend;
    melonDS::NDSArgs args;
    if (opt.interpreter) {
        args.JIT.reset();
    }
    auto nds = std::make_unique<melonDS::NDS>(std::move(args));
    video.attach(*nds);
    session.boot(*nds, opt.rom, opt.record, opt.replay, opt.headless, opt.fresh);
    if (!opt.segments.empty()) {
        auto last = opt.segments.back();
        check(session.remaining >= last.skip + last.frames, "Recording too short for requested segments");
        opt.skip = opt.segments.front().skip;
        opt.frames = opt.segments.front().frames;
    } else if (!opt.replay.empty()) {
        check(session.remaining >= uint64_t(opt.skip) + (opt.takeover ? 0 : (opt.frames ? opt.frames : 1)),
              "Recording too short for requested frame range");
    }
    if (ui) {
        auto size = ui->drawable();
        std::cout << "drawable=" << size.width << 'x' << size.height << std::endl;
        std::cout << "present=" << (ui->surface() ? "vulkan" : "sdl") << " readback=" << video.captured() << std::endl;
        if (!ui->surface()) {
            std::cout << "sdl_driver=" << ui->driver() << std::endl;
        }
    }
    std::cout << "device=" << video.device() << " scale=" << opt.scale
              << " cpu=" << (nds->IsJITEnabled() ? "jit" : "interpreter") << std::endl;
    using Clock = std::chrono::steady_clock;
    auto deadline = Clock::now();
    auto measuredAt = deadline;
    constexpr auto period = std::chrono::nanoseconds(560190000000000ll / 33513982);
    std::vector<double> times;
    std::array<melonDS::s16, 4096> samples{};
    uint64_t frame = 0;
    unsigned lowerFrames = 0;
    double mainStart = 0, processStart = 0;
    size_t segment = 0;
    auto finishMeasurement = [&](bool final) {
        // Include outstanding GPU work in the measurement.
        auto drainStart = Clock::now();
        double gpuUs = video.drain();
        if (!times.empty()) {
            times.back() += std::chrono::duration<double, std::micro>(Clock::now() - drainStart).count();
        }
        auto mainCpu = cpuMicros(CLOCK_THREAD_CPUTIME_ID) - mainStart;
        auto processCpu = cpuMicros(CLOCK_PROCESS_CPUTIME_ID) - processStart;
        double elapsed = std::chrono::duration<double, std::micro>(Clock::now() - measuredAt).count();
        if (final) {
            session.finish(*nds);
        }
        if (opt.headless) {
            check(!opt.frames || times.size() == opt.frames, "Console stopped before benchmark completed");
        }
        if (ui && times.empty()) {
            return;
        }
        check(!times.empty(), "No measured frames");
        std::cout << "main_cpu_us=" << mainCpu / times.size() << " process_cpu_us=" << processCpu / times.size() << " ";
        if (ui && !opt.unlimited) {
            // The original mean_us only times active frame processing. This
            // wall clock also includes event handling and the pacing sleeps.
            std::cout << "paced_us=" << elapsed / times.size() << " ";
            if (opt.followMain) {
                std::cout << "lower_frames=" << lowerFrames << " ";
            }
        }
        if (opt.timestamps && video.vulkanFrames) {
            std::cout << "gpu_mean_us=" << gpuUs << " ";
        }
        std::cout << "ram=" << std::hex << checksum({nds->MainRAM, nds->MainRAMMask + 1u}) << std::dec << " ";
        report(video, opt, times);
    };
    while (nds->IsRunning() && (!opt.frames || times.size() < opt.frames) &&
           (opt.replay.empty() || session.remaining || opt.takeover)) {
        // Engine A carries the 3D scene. Sample the LCD assignment before
        // RunFrame, since the game can swap displays during VBlank.
        bool mainBottom = opt.followMain && !(nds->PowerControl9 & (1u << 15));
        if (ui && !ui->poll(video, mainBottom)) {
            break;
        }
        if (ui && ui->paused) {
            // Frontend::poll blocks on the next SDL event while suspended.
            deadline = Clock::now();
            continue;
        }
        if (frame == opt.skip) {
            // No pre-roll work may leak into the measured frames.
            video.drain();
            video.vulkanFrames = video.softwareFrames = 0;
            measuredAt = Clock::now();
            if (opt.fastSeek || opt.takeover) {
                deadline = measuredAt;
            }
            mainStart = cpuMicros(CLOCK_THREAD_CPUTIME_ID);
            processStart = cpuMicros(CLOCK_PROCESS_CPUTIME_ID);
        }
        bool seeking = (opt.takeover || opt.fastSeek) && frame < opt.skip;
        auto input = ui ? ui->controls() : Input{};
        if (!opt.takeover || seeking) {
            input = session.next(input);
        }
        if (opt.takeover && frame == opt.skip) {
            std::cout << "Live controls enabled" << std::endl;
        }
        auto start = Clock::now();
        input.apply(*nds);
        video.begin();
        nds->RunFrame();
        video.finish(*nds, opt.headless || opt.sync);
        if (opt.sync) {
            video.pixels(0);
        }
        int count = nds->SPU.ReadOutput(samples.data(), samples.size() / 2);
        // During fast-forward, emulate and render every frame but only refresh
        // the window periodically. FIFO presentation would otherwise pace boot.
        bool fastForward = seeking || (frame < opt.skip && opt.unlimited);
        if (ui && (!fastForward || frame % 30 == 0)) {
            ui->present(video, std::span(samples).first(seeking ? 0 : count * 2));
        }
        auto end = Clock::now();
        if (frame >= opt.skip) {
            lowerFrames += ui && ui->bottom;
            times.push_back(std::chrono::duration<double, std::micro>(end - start).count());
        }
        if (++frame % 60 == 0) {
            session.flush(*nds);
        }
        if (ui && !opt.unlimited && !seeking) {
            deadline += period;
            if (end > deadline + period) {
                deadline = end;
            }
            std::this_thread::sleep_until(deadline);
        }
        if (times.size() == opt.frames && segment + 1 < opt.segments.size()) {
            // Stop both CPU clocks before hashing RAM and both screens.
            // Emulate the intervening map or repeated frame exactly once.
            finishMeasurement(false);
            auto next = opt.segments[++segment];
            opt.skip = next.skip;
            opt.frames = next.frames;
            times.clear();
        }
    }
    check(opt.segments.empty() || segment + 1 == opt.segments.size(), "Console stopped before last segment");
    finishMeasurement(true);
    return 0;
}
} // namespace player
int main(int argc, char **argv) {
    try {
        return player::play(player::Options(argc, argv));
    } catch (const std::exception &e) {
        std::cerr << "g3_play: " << e.what() << '\n';
        return 1;
    }
}
