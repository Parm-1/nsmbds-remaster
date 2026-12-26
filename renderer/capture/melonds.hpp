#pragma once
// Optional, external trace producer. Compiled only inside melonDS 1.1.
#include "../include/g3/trace.hpp"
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
    static std::uint32_t bytes(const melonDS::u8 *v) {
        return v[0] | (v[1] << 8) | (v[2] << 16) | (std::uint32_t(v[3]) << 24);
    }
    static void registers(Line &out, const melonDS::GPU2D::Unit &in) {
        out.control = in.DispCnt | (in.Num && !in.Enabled ? 128u : 0u);
        for (int i = 0; i < 4; ++i) {
            out.bg[i] = in.BGCnt[i];
            out.scroll[i] = in.BGXPos[i] | (std::uint32_t(in.BGYPos[i]) << 16);
        }
        for (int i = 0; i < 2; ++i) {
            out.affine[i] = {in.BGXRefInternal[i], in.BGYRefInternal[i], in.BGRotA[i], in.BGRotC[i]};
        }
        out.windows[0] = bytes(in.Win0Coords);
        out.windows[1] = bytes(in.Win1Coords);
        out.masks = bytes(in.WinCnt);
        out.blend = in.BlendCnt;
        out.alpha = in.BlendAlpha;
        out.brightness = in.EVY;
        out.master = in.MasterBrightness;
    }
    void snapshot(melonDS::GPU &gpu) {
        auto &d = memory->display;
        auto copy = [](auto &dst, const auto &src) { std::memcpy(&dst, &src, sizeof(dst)); };
        copy(d.bgA, gpu.VRAMFlat_ABG);
        copy(d.bgB, gpu.VRAMFlat_BBG);
        copy(d.objA, gpu.VRAMFlat_AOBJ);
        copy(d.objB, gpu.VRAMFlat_BOBJ);
        copy(d.engine[0].bgExt, gpu.VRAMFlat_ABGExtPal);
        copy(d.engine[1].bgExt, gpu.VRAMFlat_BBGExtPal);
        copy(d.engine[0].objExt, gpu.VRAMFlat_AOBJExtPal);
        copy(d.engine[1].objExt, gpu.VRAMFlat_BOBJExtPal);
        for (unsigned i = 0; i < 2; ++i) {
            std::memcpy(d.engine[i].palette, gpu.Palette + i * 1024, 1024);
            std::memcpy(d.engine[i].oam, gpu.OAM + i * 1024, 1024);
        }
        copy(memory->texture, gpu.VRAMFlat_Texture);
        copy(memory->palette, gpu.VRAMFlat_TexPal);
        auto &g = gpu.GPU3D;
        header.clearColor = g.RenderClearAttr1;
        header.clearDepth = g.RenderClearAttr2 & 32767;
        polys.clear();
        for (unsigned i = 0; i < g.RenderNumPolygons; ++i) {
            const auto &src = *g.RenderPolygonRAM[i];
            if (src.Degenerate || src.NumVertices < 3 || src.NumVertices > 10) {
                continue;
            }
            auto &p = polys.emplace_back();
            p.attr = src.Attr;
            p.texture = (g.RenderDispCnt & 1) ? src.TexParam : 0;
            p.palette = src.TexPalette;
            p.count = src.NumVertices;
            for (unsigned j = 0; j < p.count; ++j) {
                const auto &v = *src.Vertices[j];
                auto channel = [&](int c) { return unsigned(v.FinalColor[c] >> 1) & 255u; };
                p.point[j] = {v.FinalPosition[0],
                              v.FinalPosition[1],
                              src.FinalZ[j],
                              src.FinalW[j],
                              v.TexCoords[0],
                              v.TexCoords[1],
                              channel(0) | (channel(1) << 8) | (channel(2) << 16)};
            }
        }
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
        registers(a, gpu.GPU2D_A);
        if (a.control & 8) {
            a.scroll[0] = gpu.GPU3D.GetRenderXPos();
        }
        registers(memory->display.engine[1].line[line], gpu.GPU2D_B);
        start();
    }
    void afterLine(melonDS::GPU &gpu, unsigned line, bool mainOnTop) {
        if (!active) {
            return;
        }
        stop();
        if (line == 0) {
            memory->display.mainOnTop = mainOnTop;
            snapshot(gpu);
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
