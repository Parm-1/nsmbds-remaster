#pragma once
// Optional, external trace producer. Compiled only inside melonDS 1.1.
#include "extract.hpp"
#include <chrono>
#include <cstdlib>

namespace g3::capture {
using Clock = std::chrono::steady_clock;
class Recorder {
    std::FILE *file = nullptr;
    unsigned skip = 0, remaining = 0;
    bool active = false;
    unsigned nextLine = 0;
    Clock::time_point started;
    std::uint64_t ns = 0;
    std::unique_ptr<trace::Writer> writer;
    std::unique_ptr<trace::Memory> memory;
    std::vector<trace::Polygon> polys;
    trace::Header header{};

    static unsigned option(const char *key, unsigned fallback) {
        if (auto value = std::getenv(key)) {
            return unsigned(std::strtoul(value, nullptr, 10));
        }
        return fallback;
    }
    void close() {
        if (file && std::fclose(file) != 0) {
            std::perror("closing G3 trace");
        }
        file = nullptr;
        active = false;
    }

public:
    Recorder() {
        auto path = std::getenv("G3_TRACE");
        if (!path || !*path) {
            return;
        }
        skip = option("G3_SKIP", 0);
        remaining = option("G3_FRAMES", 120);
        if (remaining == 0) {
            return;
        }
        file = std::fopen(path, "wbx");
        if (!file) {
            std::perror("creating G3_TRACE");
            return;
        }
        writer = std::make_unique<trace::Writer>(file);
        memory = std::make_unique<trace::Memory>();
    }
    ~Recorder() {
        close();
    }
    void begin(melonDS::GPU &gpu) {
        if (!file) {
            return;
        }
        active = false;
        if (skip) {
            --skip;
            return;
        }
        auto *soft = dynamic_cast<melonDS::SoftRenderer *>(&gpu.GetRenderer3D());
        if (!soft || soft->IsThreaded()) {
            std::fprintf(stderr, "G3 capture requires the non-threaded software renderer\n");
            close();
            return;
        }
        ns = 0;
        nextLine = 0;
        active = true;
        start();
    }
    void start() {
        if (active) {
            started = Clock::now();
        }
    }
    void stop() {
        if (active) {
            ns += std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started).count();
        }
    }
    void beforeLine(melonDS::GPU &gpu, unsigned line) {
        if (!active) {
            return;
        }
        if (line != nextLine) {
            active = false;
            return;
        }
        ++nextLine;
        auto &a = memory->display.engine[0].line[line];
        Extract::registers(a, gpu.GPU2D_A);
        if (a.control & 8) {
            a.scroll[0] = gpu.GPU3D.GetRenderXPos();
        }
        Extract::registers(memory->display.engine[1].line[line], gpu.GPU2D_B);
        start();
    }
    void afterLine(melonDS::GPU &gpu, unsigned line, bool mainOnTop) {
        if (!active) {
            return;
        }
        stop();
        if (line == 0) {
            memory->display.mainOnTop = mainOnTop;
            Extract::snapshot(gpu, memory.get(), header, polys);
        }
        if (line != 191) {
            return;
        }
        active = false;
        for (unsigned i = 0; i < 2; ++i) {
            std::memcpy(memory->reference[i], gpu.Framebuffer[1 - gpu.FrontBuffer][i].get(),
                        sizeof(memory->reference[i]));
        }
        header.referenceNs = std::min<std::uint64_t>(ns, UINT32_MAX);
        if (!writer->write(header, *memory, polys)) {
            std::perror("G3 trace write");
            close();
            return;
        }
        if (!--remaining) {
            close();
            std::fprintf(stderr, "G3 capture complete\n");
        }
    }
};
inline Recorder &recorder() {
    static thread_local Recorder recorder;
    return recorder;
}
} // namespace g3::capture
