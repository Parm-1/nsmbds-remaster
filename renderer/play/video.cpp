#include "video.hpp"
#include "NDS.h"
#include "GPU2D_Soft.h"
#include "GPU3D_Soft.h"
#include "../capture/extract.hpp"
#include <algorithm>
#include <bit>
#include <cstring>

namespace player {
namespace {
// Convert the packed BGR channels once per native pixel. Each larger
// row is expanded horizontally once and copied to its vertical repeats.
void expandLCD(const g3::Word *src, g3::Word *dst, unsigned scale) {
    auto convert = [](g3::Word p) {
        if constexpr (std::endian::native == std::endian::little) {
            return 0xff000000u | (p & 0xff00u) | ((p >> 16) & 255u) | (p << 16);
        } else {
            return (p << 8) | 255u;
        }
    };
    if (scale == 1) {
        std::transform(src, src + 256 * 192, dst, convert);
        return;
    }
    const unsigned pitch = 256 * scale;
    for (unsigned y = 0; y < 192; ++y) {
        auto *row = dst;
        for (unsigned x = 0; x < 256; ++x) {
            dst = std::fill_n(dst, scale, convert(*src++));
        }
        for (unsigned i = 1; i < scale; ++i) {
            std::memcpy(dst, row, pitch * sizeof(*dst));
            dst += pitch;
        }
    }
}

// Keep the core's synchronous software engine available for DS display
// capture (which writes back to VRAM). Ordinary frames skip CPU rasterization.
struct GeometrySource final : melonDS::SoftRenderer {
    bool textureChanged = true, paletteChanged = true;
    void RenderFrame(melonDS::GPU &g) override {
        auto textures = g.VRAMDirty_Texture.DeriveState(g.VRAMMap_Texture, g);
        auto palettes = g.VRAMDirty_TexPal.DeriveState(g.VRAMMap_TexPal, g);
        textureChanged |= g.MakeVRAMFlat_TextureCoherent(textures);
        paletteChanged |= g.MakeVRAMFlat_TexPalCoherent(palettes);
    }
    void rasterize(melonDS::GPU &g) {
        textureChanged = paletteChanged = true;
        auto identical = g.GPU3D.RenderFrameIdentical;
        g.GPU3D.RenderFrameIdentical = false;
        melonDS::SoftRenderer::RenderFrame(g);
        g.GPU3D.RenderFrameIdentical = identical;
    }
};

// Coalesce the core's 512-byte dirty blocks into the same 4 KiB pages
// used by Vulkan. Full refresh on initial use and after software fallback.
void sync2D(melonDS::GPU &g, g3::Display &d, g3::TilePages &pages, bool full) {
    using GPU = melonDS::GPU;
    auto refresh = [&](auto &tracker, const auto *map, auto fn, auto &dst, const auto &src, size_t first) {
        auto dirty = tracker.DeriveState(map, g);
        bool changed = (g.*fn)(dirty);
        if (full) {
            std::memcpy(dst, src, sizeof(dst));
        } else if (changed) {
            static_assert(g3::tilePageSize == 8 * melonDS::VRAMDirtyGranularity);
            unsigned lastPage = ~0u;
            for (auto it = dirty.Begin(); it != dirty.End(); it++) {
                unsigned page = *it / 8;
                if (lastPage != page) {
                    lastPage = page;
                    unsigned offset = page * g3::tilePageSize;
                    std::memcpy(dst + offset, src + offset, g3::tilePageSize);
                    pages[first + page] = true;
                }
            }
        }
    };
    constexpr auto start = offsetof(g3::Display, bgA);
    refresh(g.VRAMDirty_ABG, g.VRAMMap_ABG, &GPU::MakeVRAMFlat_ABGCoherent, d.bgA, g.VRAMFlat_ABG,
            (offsetof(g3::Display, bgA) - start) / g3::tilePageSize);
    refresh(g.VRAMDirty_BBG, g.VRAMMap_BBG, &GPU::MakeVRAMFlat_BBGCoherent, d.bgB, g.VRAMFlat_BBG,
            (offsetof(g3::Display, bgB) - start) / g3::tilePageSize);
    refresh(g.VRAMDirty_AOBJ, g.VRAMMap_AOBJ, &GPU::MakeVRAMFlat_AOBJCoherent, d.objA, g.VRAMFlat_AOBJ,
            (offsetof(g3::Display, objA) - start) / g3::tilePageSize);
    refresh(g.VRAMDirty_BOBJ, g.VRAMMap_BOBJ, &GPU::MakeVRAMFlat_BOBJCoherent, d.objB, g.VRAMFlat_BOBJ,
            (offsetof(g3::Display, objB) - start) / g3::tilePageSize);
    if (full) {
        pages.set();
    }
    auto extended = [&](auto &tracker, const auto *map, auto fn, auto &dst, const auto &src) {
        auto dirty = tracker.DeriveState(map, g);
        if ((g.*fn)(dirty) || full) {
            std::memcpy(dst, src, sizeof(dst));
        }
    };
    extended(g.VRAMDirty_ABGExtPal, g.VRAMMap_ABGExtPal, &GPU::MakeVRAMFlat_ABGExtPalCoherent, d.engine[0].bgExt,
             g.VRAMFlat_ABGExtPal);
    extended(g.VRAMDirty_BBGExtPal, g.VRAMMap_BBGExtPal, &GPU::MakeVRAMFlat_BBGExtPalCoherent, d.engine[1].bgExt,
             g.VRAMFlat_BBGExtPal);
    extended(g.VRAMDirty_AOBJExtPal, &g.VRAMMap_AOBJExtPal, &GPU::MakeVRAMFlat_AOBJExtPalCoherent, d.engine[0].objExt,
             g.VRAMFlat_AOBJExtPal);
    extended(g.VRAMDirty_BOBJExtPal, &g.VRAMMap_BOBJExtPal, &GPU::MakeVRAMFlat_BOBJExtPalCoherent, d.engine[1].objExt,
             g.VRAMFlat_BOBJExtPal);
}

bool requiresSoftware(const melonDS::GPU &g) {
    auto &a = g.GPU2D_A;
    if ((a.CaptureCnt >> 31) || ((a.DispCnt >> 16) & 3) > 1 || (g.GPU3D.RenderDispCnt & 0x4000)) {
        return true;
    }
    for (auto unit : {&g.GPU2D_A, &g.GPU2D_B}) {
        if ((unit->DispCnt & 7) >= 6) {
            return true;
        }
        if (unit->DispCnt & 0x1000) {
            for (unsigned i = 0; i < 128; ++i) {
                auto high = g.OAM[unit->Num * 1024 + 8 * i + 1];
                if ((high & 3) != 2 && (high & 12) == 12) {
                    return true; // Bitmap OBJ
                }
            }
        }
    }
    return false;
}
} // namespace

struct Video::Planes final : melonDS::GPU2D::SoftRenderer {
    Video &video;
    melonDS::GPU &g;
    GeometrySource &source;
    bool software = false, full = true;
    Planes(Video &v, melonDS::GPU &gpu, GeometrySource &s) : SoftRenderer(gpu), video(v), g(gpu), source(s) {}
    void DrawSprites(unsigned y, melonDS::GPU2D::Unit *unit) override {
        // Line zero is prepared once the display mode for this frame is known.
        if (y && software) {
            SoftRenderer::DrawSprites(y, unit);
        }
    }
    void DrawScanline(unsigned y, melonDS::GPU2D::Unit *unit) override {
        if (y == 0 && unit->Num == 0) {
            software = requiresSoftware(g);
            if (software) {
                full = true;
                source.rasterize(g);
                SoftRenderer::DrawSprites(0, &g.GPU2D_A);
                SoftRenderer::DrawSprites(0, &g.GPU2D_B);
            } else {
                sync2D(g, *video.display, video.tiles, full);
                video.display->mainOnTop = (g.NDS.PowerControl9 >> 15) & 1;
                // When no geometry buffer swap occurred, retain the packed
                // polygons, indices and batch boundaries. VRAM can still change.
                if (!full && g.GPU3D.RenderFrameIdentical) {
                    g3::capture::Extract::paletteAndOam(g, *video.display);
                } else {
                    g3::capture::Extract::scene(g, *video.display, video.record.header, video.record.polygons);
                    video.geometryChanged = true;
                }
                full = false;
            }
        }
        if (software) {
            SoftRenderer::DrawScanline(y, unit);
            return;
        }
        auto &line = video.display->engine[unit->Num].line[y];
        g3::capture::Extract::registers(line, *unit);
        if (!unit->Num && (line.control & 8)) {
            line.scroll[0] = g.GPU3D.GetRenderXPos();
        }
        // Advance the affine counters normally maintained by the software renderer.
        unsigned mode = unit->DispCnt & 7;
        for (int i = 0; i < 2; ++i) {
            bool affine = i ? mode != 0 : mode == 2 || mode >= 4;
            if (affine && (unit->DispCnt & (0x400u << i))) {
                unit->BGXRefInternal[i] += unit->BGRotB[i];
                unit->BGYRefInternal[i] += unit->BGRotD[i];
            }
        }
        unit->UpdateMosaicCounters(y);
        if (y == 191 && unit->Num == 1) {
            video.submit(g, source.textureChanged, source.paletteChanged);
            source.textureChanged = source.paletteChanged = false;
            video.tiles.reset();
        }
    }
};

Video::Video(bool vulkan, unsigned scale, bool timestamps, g3::Surface *surface, bool readback)
    : capture(!surface || readback), scale(scale) {
    if (vulkan) {
        gpu = std::make_unique<g3::Vulkan>(scale, timestamps, surface);
        display = std::make_unique<g3::Display>();
        record.polygons.reserve(2048);
    }
}
void Video::attach(melonDS::NDS &nds) {
    if (!gpu) {
        return;
    }
    auto source = std::make_unique<GeometrySource>();
    auto planes = std::make_unique<Planes>(*this, nds.GPU, *source);
    nds.GPU.SetRenderer2D(std::move(planes));
    nds.GPU.SetRenderer3D(std::move(source));
}
// Submit as soon as the last visible scanline is latched, so the GPU
// can run concurrently with the emulated CPUs during vertical blanking.
// The core's event dispatch is noexcept. Report driver errors after RunFrame.
void Video::submit(melonDS::GPU &g, bool textureChanged, bool paletteChanged) noexcept {
    try {
        if (geometryChanged) {
            draws = geometry.decode(record);
            geometryChanged = false;
        }
        if (textureChanged) {
            gpu->writeTexture(0, std::as_bytes(std::span(g.VRAMFlat_Texture)));
        }
        if (paletteChanged) {
            gpu->writePalette(0, std::as_bytes(std::span(g.VRAMFlat_TexPal)).first(96 * 1024));
        }
        gpu->submitScreens(draws, *display, capture, &tiles);
        ready = true;
    } catch (...) {
        renderError = std::current_exception();
    }
}
void Video::finish(melonDS::NDS &nds, bool readBoth) {
    if (renderError) {
        std::rethrow_exception(renderError);
    }
    hasFrame = true;
    if (ready) {
        softwareLCD[0] = softwareLCD[1] = nullptr;
        ++vulkanFrames;
        return;
    }
    ++softwareFrames;
    auto &buffers = nds.GPU.Framebuffer[nds.GPU.FrontBuffer];
    for (unsigned i = 0; i < 2; ++i) {
        softwareLCD[i] = buffers[i].get();
        converted[i] = false;
    }
    // Headless and synchronous tests include both CPU-visible outputs.
    // A window converts only the LCDs it actually needs this frame.
    if (readBoth) {
        pixels(0);
        pixels(1);
    }
}
std::span<const std::byte> Video::pixels(unsigned screen) {
    if (ready) {
        return screen ? gpu->secondaryPixels() : gpu->pixels();
    }
    auto &out = rgba[screen];
    if (!converted[screen]) {
        out.resize(256 * 192 * scale * scale);
        expandLCD(softwareLCD[screen], out.data(), scale);
        converted[screen] = true;
    }
    return std::as_bytes(std::span(out));
}
std::string_view Video::device() const {
    return gpu ? gpu->deviceName() : std::string_view("melonDS software");
}
} // namespace player
