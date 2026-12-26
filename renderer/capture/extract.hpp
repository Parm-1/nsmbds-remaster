#pragma once
#include "../include/g3/trace.hpp"

// Include after the melonDS 1.1 GPU headers. Both the live backend and
// the optional external trace producer consume the same logical GPU state.
namespace g3::capture {
struct Extract {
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
    static void snapshot(melonDS::GPU &gpu, trace::Memory *memory, trace::Header &header,
                         std::vector<trace::Polygon> &polys) {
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
        copy(memory->texture, gpu.VRAMFlat_Texture);
        copy(memory->palette, gpu.VRAMFlat_TexPal);
        scene(gpu, d, header, polys);
    }
    static void paletteAndOam(melonDS::GPU &gpu, Display &d) {
        for (unsigned i = 0; i < 2; ++i) {
            std::memcpy(d.engine[i].palette, gpu.Palette + i * 1024, 1024);
            std::memcpy(d.engine[i].oam, gpu.OAM + i * 1024, 1024);
        }
    }
    static void scene(melonDS::GPU &gpu, Display &d, trace::Header &header, std::vector<trace::Polygon> &polys) {
        paletteAndOam(gpu, d);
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
};
} // namespace g3::capture
