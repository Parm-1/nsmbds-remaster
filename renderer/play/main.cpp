// SPDX-License-Identifier: GPL-3.0-or-later
#include "frontend.hpp"
#include <charconv>
#include <chrono>
#include <thread>
#include <iostream>

namespace player {
struct Options {
    fs::path rom, record, replay, dump;
    bool timestamps = false, sync = false, takeover = false, fresh = false, vulkan = true, headless = false,
         native = true, unlimited = false, mute = false, interpreter = false;
    std::optional<bool> fullscreen;
    unsigned scale = 1, frames = 0, skip = 0;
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
            } else if (arg == "--frames") {
                frames = number(1, 10000000);
            } else if (arg == "--skip") {
                skip = number(0, 10000000);
            } else if (arg == "--scale") {
                scale = number(1, 16);
            } else if (arg == "--take-over") {
                takeover = true;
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
            } else if (arg == "--fullscreen") {
                fullscreen = true;
            } else if (arg == "--window") {
                fullscreen = false;
            } else if (arg == "--mode") {
                auto mode = value();
                check(mode == "native" || mode == "remaster", "Expected native or remaster");
                native = mode == "native";
            } else if (arg == "--renderer") {
                auto name = value();
                check(name == "vulkan" || name == "software", "Expected vulkan or software");
                vulkan = name == "vulkan";
            } else if (arg == "--help") {
                std::cout << "g3_play --rom GAME.nds [--renderer vulkan|software] [--mode native|remaster]\n"
                             "  [--window|--fullscreen] [--scale 1..16] [--fresh-save] [--mute] [--unlimited] "
                             "[--interpreter]\n"
                             "  [--record-input NEW.g3input | --replay-input FILE.g3input [--take-over]]\n"
                             "  [--headless] [--sync] [--timestamps] [--skip N] [--frames N] [--dump NEW.ppm]\n";
                std::exit(0);
            } else {
                throw std::runtime_error("Unknown option " + arg);
            }
        }
        check(!rom.empty(), "Supply --rom GAME.nds or use --help");
        check(record.empty() || replay.empty(), "Select either recording or replay");
        check(!takeover || (!replay.empty() && !headless && skip),
              "--take-over requires --replay-input, --skip N and a window");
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
int play(const Options &opt) {
    Session session;
    Video video(opt.vulkan, opt.scale, opt.timestamps);
    melonDS::NDSArgs args;
    if (opt.interpreter) {
        args.JIT.reset();
    }
    auto nds = std::make_unique<melonDS::NDS>(std::move(args));
    video.attach(*nds);
    session.boot(*nds, opt.rom, opt.record, opt.replay, opt.headless, opt.fresh);
    if (!opt.replay.empty()) {
        check(session.remaining >= uint64_t(opt.skip) + (opt.takeover ? 0 : (opt.frames ? opt.frames : 1)),
              "Recording too short for requested frame range");
    }
    std::unique_ptr<Frontend> ui;
    if (!opt.headless) {
        ui = std::make_unique<Frontend>(opt.native, opt.fullscreen.value_or(!opt.native), opt.scale,
                                        !opt.mute && !opt.unlimited);
    }
    std::cout << "device=" << video.device() << " scale=" << opt.scale
              << " cpu=" << (nds->IsJITEnabled() ? "jit" : "interpreter") << std::endl;
    using Clock = std::chrono::steady_clock;
    auto deadline = Clock::now();
    constexpr auto period = std::chrono::nanoseconds(560190000000000ll / 33513982);
    std::vector<double> times;
    std::array<melonDS::s16, 4096> samples{};
    uint64_t frame = 0;
    while (nds->IsRunning() && (!opt.frames || times.size() < opt.frames) &&
           (opt.replay.empty() || session.remaining || opt.takeover)) {
        if (ui && !ui->poll()) {
            break;
        }
        if (ui && ui->paused) {
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
            deadline = Clock::now();
            continue;
        }
        if (frame == opt.skip) {
            // No pre-roll work may leak into the measured frames.
            video.drain();
            video.vulkanFrames = video.softwareFrames = 0;
        }
        bool seeking = opt.takeover && frame < opt.skip;
        auto input = ui ? ui->controls() : Input{};
        if (!opt.takeover || seeking) {
            input = session.next(input);
        }
        if (opt.takeover && frame == opt.skip) {
            std::cout << "Live controls enabled" << std::endl;
            deadline = Clock::now();
        }
        auto start = Clock::now();
        input.apply(*nds);
        video.begin();
        nds->RunFrame();
        video.finish(*nds);
        if (opt.sync) {
            video.pixels(0);
        }
        int count = nds->SPU.ReadOutput(samples.data(), samples.size() / 2);
        if (ui) {
            ui->present(video, std::span(samples).first(seeking ? 0 : count * 2));
        }
        auto end = Clock::now();
        if (frame >= opt.skip) {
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
    }
    // Charge the tail of the queue to this interval. Every submitted frame
    // includes readback, even when no window consumes its pixels.
    auto drainStart = Clock::now();
    double gpuUs = video.drain();
    if (!times.empty()) {
        times.back() += std::chrono::duration<double, std::micro>(Clock::now() - drainStart).count();
    }
    session.finish(*nds);
    if (opt.headless) {
        check(!opt.frames || times.size() == opt.frames, "Console stopped before benchmark completed");
    }
    if (ui && times.empty()) {
        return 0;
    }
    if (opt.timestamps && video.vulkanFrames) {
        std::cout << "gpu_mean_us=" << gpuUs << " ";
    }
    std::cout << "ram=" << std::hex << checksum({nds->MainRAM, nds->MainRAMMask + 1u}) << std::dec << " ";
    report(video, opt, times);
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
