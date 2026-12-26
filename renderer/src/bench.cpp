#include "g3/vulkan.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace g3;
using Clock = std::chrono::steady_clock;

Word xy(int x, int y) {
    return (Word(y) << 16) | (Word(x) & 65535);
}

// 32 x 24 tiles, each with its own BEGIN and alternating texture/palette.
// The entire grid can be issued as a single indexed draw.
std::vector<Word> grid(Vulkan &gpu) {
    std::array<std::uint8_t, 128> textures;
    for (unsigned i = 0; i < textures.size(); ++i) {
        textures[i] = (i + i / 8 + i / 64) % 2;
    }
    std::array<std::uint16_t, 16> palette{};
    palette[0] = 0x7fff;
    palette[1] = 0x7c00;
    palette[8] = 0x3e0;
    palette[9] = 0x1f;
    gpu.writeTexture(0, std::as_bytes(std::span(textures)));
    gpu.writePalette(0, std::as_bytes(std::span(palette)));
    std::vector<Word> fifo{0x2920, 0x7fff, 0x1f00c0};
    for (int y = 0; y < 24; ++y) {
        for (int x = 0; x < 32; ++x) {
            int l = x * 256 - 4096, r = l + 256;
            int t = 4096 - (y * 8192 + 12) / 24, b = 4096 - ((y + 1) * 8192 + 12) / 24;
            fifo.insert(fifo.end(),
                        {0x22402b2a, (4u << 26) + 8 * (x & 1), Word((x + y) & 1), 3, 0, 0x22252223, xy(l, t), 0,
                         xy(0, 128), xy(l, b), xy(128, 0), 0x41252225, xy(r, t), xy(128, 128), xy(r, b)});
        }
    }
    fifo.insert(fifo.end(), {0x50, 3});
    return fifo;
}

template <class T> std::vector<T> load(const std::string &path, unsigned limit) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    auto bytes = stream.tellg();
    if (bytes <= 0 || bytes > limit || bytes % sizeof(T)) {
        throw std::runtime_error("invalid file " + path);
    }
    std::vector<T> values(std::size_t(bytes) / sizeof(T));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char *>(values.data()), bytes)) {
        throw std::runtime_error("read " + path);
    }
    return values;
}

double elapsed(Clock::time_point from) {
    return std::chrono::duration<double, std::micro>(Clock::now() - from).count();
}

unsigned number(const char *value) {
    unsigned n;
    auto end = value + std::char_traits<char>::length(value);
    auto [p, error] = std::from_chars(value, end, n);
    if (error != std::errc{} || p != end || !n || n > 1000000) {
        throw std::invalid_argument("invalid number");
    }
    return n;
}

} // namespace

int main(int argc, char **argv) try {
    unsigned frames = 300, scale = 1;
    bool split = false, timestamps = false;
    std::string replay;
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--frames" && i + 1 < argc) {
            frames = number(argv[++i]);
        } else if (arg == "--scale" && i + 1 < argc) {
            scale = number(argv[++i]);
        } else if (arg == "--timestamps") {
            timestamps = true;
        } else if (arg == "--split") {
            split = true;
        } else if (arg == "--replay" && i + 1 < argc) {
            replay = argv[++i];
        } else {
            throw std::invalid_argument(
                "usage: g3_bench [--frames N] [--scale N] [--timestamps] [--split | --replay PREFIX]");
        }
    }
    if (split && !replay.empty()) {
        throw std::invalid_argument("--split requires the built-in grid");
    }
    Vulkan gpu(scale, timestamps);
    std::vector<Word> fifo;
    if (replay.empty()) {
        fifo = grid(gpu);
    } else {
        fifo = load<Word>(replay + ".fifo", 16 * 1024 * 1024);
        gpu.writeTexture(0, load<std::byte>(replay + ".tex", 512 * 1024));
        gpu.writePalette(0, load<std::byte>(replay + ".pal", 96 * 1024));
    }

    Geometry g;
    g.fifo(fifo);
    auto f = g.frame();
    if (f.indices.empty()) {
        throw std::runtime_error("empty workload");
    }
    std::vector<Batch> tiles;
    if (split) {
        for (Word i = 0; i < f.indices.size(); i += 6) {
            auto b = f.batches.front();
            b.first = i;
            b.count = 6;
            tiles.push_back(b);
        }
        f.batches = tiles;
    }
    std::cout << "device=" << gpu.deviceName() << " scale=" << scale << " frames=" << frames << " words=" << fifo.size()
              << " vertices=" << f.vertices.size() << " triangles=" << f.indices.size() / 3
              << " draws=" << f.batches.size() << '\n';

    // Capture once outside the timed region for cross-run output checks.
    gpu.submit(f, true);
    Word checksum = 2166136261u;
    for (auto b : gpu.pixels()) {
        checksum = (checksum ^ std::to_integer<Word>(b)) * 16777619u;
    }
    std::cout << "rgba_checksum=" << std::hex << checksum << std::dec << '\n';

    const Geometry initial;
    auto decodeFrame = [&] {
        // A captured list may depend on power-on state or leave an unbalanced stack.
        if (replay.empty()) {
            g.nextFrame();
        } else {
            g = initial;
        }
        g.fifo(fifo);
        return g.frame();
    };
    auto run = [&] {
        auto frame = decodeFrame();
        if (split) {
            frame.batches = tiles;
        }
        gpu.submit(frame);
    };
    for (int i = 0; i < 32; ++i) {
        run();
    }
    gpu.wait();

    auto start = Clock::now();
    for (unsigned i = 0; i < frames; ++i) {
        decodeFrame();
    }
    double decode = elapsed(start) / frames;
    std::vector<double> times(frames);
    start = Clock::now();
    for (auto &time : times) {
        auto before = Clock::now();
        run();
        time = elapsed(before);
    }
    double deviceUs = gpu.wait();
    double mean = elapsed(start) / frames;
    std::sort(times.begin(), times.end());
    if (timestamps) {
        std::cout << "device_interval_us=" << deviceUs << ' ';
    }
    std::cout << "decode_us=" << decode << " submit_loop_p50_us=" << times[frames / 2]
              << " submit_loop_p95_us=" << times[frames * 95 / 100] << " drained_mean_us=" << mean
              << " offscreen_fps=" << 1000000 / mean << '\n';
} catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
}
