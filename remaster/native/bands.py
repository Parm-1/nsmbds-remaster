"""Skip empty transparent bands only on the borrowed 8x display pass."""
from pathlib import Path
import sys
hw, dest = map(Path, sys.argv[1:])
cpp = (hw / "gfx3d.cpp").read_text()
raster = (hw / "gfx3d_raster.inl").read_text()
marker = 'void band_job(void *, int band, int thread) {'
include = '#include "gfx3d_raster.inl"'
if cpp.count(include) != 1 or raster.count(marker) != 1:
    raise ValueError("Unexpected raster layout")
# Band lists already include the neighbor reach for edge marking.
# One worker owns each output band. Never skip a clear image, fogged clear plane or a
# visible clear color. The original LCD raster has a different destination.
raster = raster.replace(marker, marker + """
    if (sc.scale == 8 && !sc.extra && !sc.clear_image &&
        !(sc.fog && (sc.clear_attr & 0x8000)) &&
        !(sc.clear_color >> 24) && g_band_lines == 32 &&
        g_band_first[band] == g_band_first[band+1] &&
        sd_empty_band(sc.out,band)) return;""")
# The original LCD and the texture cache stay untouched. Replace only
# the confirmed grassland 16x16 UV pages in the precise display pass.
shade = "        if (p.mode & 1) {\n            if (ta == 31)"
if raster.count(shade) != 1:
    raise ValueError("Unexpected texture sampler")
sampler = "template <bool EX> u32 shade("
span = "!p.wire && g_simd > 1"
if raster.count(sampler) != 1 or raster.count(span) != 1:
    raise ValueError("Unexpected span sampler")
raster = raster.replace(sampler, """
// Only the meadow uses the replacement material. The caves filter
// their own live textures in bindSceneryPages() before the raster jobs.
inline int pipePage(const RPoly &p) {
    if (sc.scale != 8 || p.attr != 0x1f0080 || !sd::surfaceSheet || !sd::surfaceSheet->ready)
        return -1;
    if (sd::openingRoom && p.pal == 0xbf4 &&
        (p.tex_param & 31u) == (0x30906756u & 31u) &&
        p.tex_param >= 0x30906756u && p.tex_param <= 0x309067b6u)
        return (p.tex_param - 0x30906756u) >> 5;
    return -1;
}
#include "sky_ring.inl"
#include "coin_rim.inl"
#include "scenery_pages.inl"
""" + sampler)
# Vector spans fetch directly from the DS cache, bypassing shade().
raster = raster.replace(span, span + " && pipePage(p) < 0 && !skyRingFilter(p) && !filterStarCoin(p)")
raster = raster.replace(shade, """
        if (int page = EX ? -1 : pipePage(p); page >= 0) {
            int pu = imax(0,imin(255,at.value(3))) >> 1;
            int pv = imax(0,imin(255,at.value(4))) >> 1;
            int x = (page & 2 ? 128 : 0) + pu;
            int y = (page & 1 ? 0 : 128) + pv;
            unsigned paint = sd::surfaceSheet->pixels[y][x];
            if (y < 88) ta = paint >> 27;
            tr = (paint >> 2) & 63;
            tg = (paint >> 10) & 63;
            tb = (paint >> 18) & 63;
        }
""" + shade)
# Refine the recognized models before clipping, retaining the normal
# material, order, depth, alpha and visibility processing.
setup = "bool setup_precise(const List &l, const List &last, const Poly &p, double blend) {"
load = "    for (int i = 0; i < p.n; i++) load_precise(c[i], l, last, l.v[p.v[i]], p.v[i], p.tex, blend);"
sample = "        u32 c = t.px[(v << t.shift) + u], tr = c & 63, tg = c >> 8 & 63, tb = c >> 16 & 63, ta = c >> 24;"
submit = """    const List &l = *g_shown;
    for (int i = 0; i < l.p.n; i++) {
        const Poly &p = l.p[i];
        if (sc.exact ?"""
if any(raster.count(marker) != 1 for marker in (setup, load, sample, submit)):
    raise ValueError("Unexpected sky-ring raster layout")
raster = raster.replace(setup, setup.replace("double blend", "double blend, const FVtx *vertices = nullptr"))
raster = raster.replace(load, "    if (vertices) memcpy(c, vertices, sizeof(FVtx) * p.n);\n    else" + load[3:])
raster = raster.replace(sample, """        u32 c = t.px[(v << t.shift) + u];
        if (!EX && skyRingFilter(p))
            c = sampleSkyRing(t, p, at.value(3), at.value(4), c);
        if (!EX && filterStarCoin(p))
            c = sampleStarCoin(t, p, at.value(3), at.value(4), c);
        u32 tr = c & 63, tg = c >> 8 & 63, tb = c >> 16 & 63, ta = c >> 24;""")
raster = raster.replace(submit, """    const List &l = *g_shown;
    prepareStarCoin(l, view);
    const int skyRing = findSkyRing(l, view);
    skyRingActive = skyRing >= 0;
    for (int i = 0; i < l.p.n; i++) {
        const Poly &p = l.p[i];
        if (subdivideStarCoin(l, i)) continue;
        if (skyRing >= 0 && i >= skyRing && i < skyRing + SkyRingFaces) {
            subdivideSkyRing(l, i, skyRing);
            continue;
        }
        if (sc.exact ?""")
bands = "    g_pool.run(band_job, nullptr, bands);"
if raster.count(bands) != 1:
    raise ValueError("Unexpected raster band dispatch")
raster = raster.replace(bands, "    bindSceneryPages();\n" + bands)
dest.write_text('#include "wide.h"\n#include "surface_ink.h"\n' + 'extern "C" bool sd_empty_band(unsigned *,int);\n' +
                cpp.replace(include, raster))
