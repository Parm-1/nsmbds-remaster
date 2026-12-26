// Included in gfx3d's raster namespace after setup_precise and wrap_texel.
// The live model has two ten-quad strips that share their outer rail.
static constexpr int SkyRingSectors = 10;
static constexpr int SkyRingFaces = 2 * SkyRingSectors;

static bool skyRingMaterial(u32 attr, u32 tex, u32 pal) {
    return attr == 0x001d00c0 && tex == 0x14030206 && pal == 0xcc2;
}

// The render thread sets this before dispatching the raster bands.
static bool skyRingActive;

static bool skyRingFilter(const RPoly &p) {
    return skyRingActive && skyRingMaterial(p.attr, p.tex_param, p.pal);
}

static u32 sampleSkyRing(const Texture &tex, const RPoly &p, int u, int v, u32 nearest) {
    // Texel centers are halfway through the DS 4-bit UV fraction.
    u = (s16) u - 8;
    v = (s16) v - 8;
    const int x0 = wrap_texel(u >> 4, tex.w, p.wrap_s);
    const int x1 = wrap_texel((u >> 4) + 1, tex.w, p.wrap_s);
    const int y0 = wrap_texel(v >> 4, tex.h, p.wrap_t) << tex.shift;
    const int y1 = wrap_texel((v >> 4) + 1, tex.h, p.wrap_t) << tex.shift;
    const u32 a = tex.px[y0 + x0], b = tex.px[y0 + x1];
    const u32 c = tex.px[y1 + x0], d = tex.px[y1 + x1];
    // A transparent texel in the DS texture still owns its coverage.
    if ((a & b & c & d) >> 24 != 31)
        return nearest;
    const unsigned x = u & 15, y = v & 15;
    const unsigned wa = (16 - x) * (16 - y), wb = x * (16 - y);
    const unsigned wc = (16 - x) * y, wd = x * y;
    auto filter = [&](u32 mask) {
        return (((a & mask) * wa + (b & mask) * wb +
                 (c & mask) * wc + (d & mask) * wd) >> 8) & mask;
    };
    return (nearest & 0xff000000u) | filter(0x003f00u) | filter(0x3f003fu);
}

static int findSkyRing(const List &list, const gfx3d_view &view) {
    if (sc.scale != 8 || sc.extra || sc.clear_image || (sc.clear_color >> 24) ||
        view.blend != 1 || view.shift_x || view.shift_y)
        return -1;
    const auto *room = wide_frame();
    if (!room || room->scene != 3 || room->world != 0 || room->level != 1 || room->area != 1)
        return -1;
    int first = -1, count = 0;
    for (int i = 0; i < list.p.n; ++i) {
        const auto &p = list.p[i];
        if (!skyRingMaterial(p.attr, p.tex, p.pal))
            continue;
        if (!count)
            first = i;
        if (i != first + count || count == SkyRingFaces || p.n != 4 ||
            !(p.flags & PF_SHOWN) || (p.flags & PF_EXTRA))
            return -1;
        for (int v = 0; v < 4; ++v) {
            const auto &xyz = list.v[p.v[v]].pos;
            const int w = xyz[3];
            // Use the original clipping path when the shape reaches a viewport edge.
            if (w <= 0 || xyz[0] <= -w || xyz[0] >= w ||
                xyz[1] <= -w || xyz[1] >= w || xyz[2] <= -w || xyz[2] >= w)
                return -1;
        }
        ++count;
    }
    if (count != SkyRingFaces)
        return -1;
    for (int i = 0; i < SkyRingSectors; ++i) {
        const int next = (i + 1) % SkyRingSectors;
        const auto &a = list.p[first + i];
        const auto &b = list.p[first + i + SkyRingSectors];
        const auto &c = list.p[first + next];
        const auto &d = list.p[first + next + SkyRingSectors];
        auto same = [&](int x, int y) {
            return memcmp(list.v[x].pos, list.v[y].pos, sizeof(Vtx::pos)) == 0;
        };
        if (!same(a.v[3], c.v[0]) || !same(a.v[2], c.v[1]) ||
            !same(b.v[3], d.v[0]) || !same(b.v[2], d.v[1]) ||
            !same(a.v[1], b.v[0]) || !same(a.v[2], b.v[3]) ||
            memcmp(a.vp, list.p[first].vp, sizeof a.vp) ||
            memcmp(b.vp, list.p[first].vp, sizeof b.vp))
            return -1;
    }
    return first;
}

static void subdivideSkyRing(const List &list, int index, int first) {
    constexpr int steps = 4;
    const int sector = (index - first) % SkyRingSectors, strip = index - sector;
    const Poly &p = list.p[index];
    const Poly &prev = list.p[strip + (sector + SkyRingSectors - 1) % SkyRingSectors];
    const Poly &next = list.p[strip + (sector + 1) % SkyRingSectors];
    FVtx rail[2][steps + 1];
    for (int side = 0; side < 2; ++side) {
        const int end = 3 - side;
        const Vtx &a = list.v[prev.v[side]], &b = list.v[p.v[side]];
        const Vtx &c = list.v[p.v[end]], &d = list.v[next.v[end]];
        for (int i = 0; i <= steps; ++i) {
            const double t = double(i) / steps;
            const double s = t * t, q = s * t;
            // Periodic Catmull–Rom in clip space. Shared rail endpoints
            // retain the cartridge projection and produce the same curve on both sides.
            const double wa = -.5 * t + s - .5 * q;
            const double wb = 1 - 2.5 * s + 1.5 * q;
            const double wc = .5 * t + 2 * s - 1.5 * q;
            const double wd = -.5 * s + .5 * q;
            auto &v = rail[side][i];
            for (int axis = 0; axis < 4; ++axis)
                v.pos[axis] = wa * a.pos[axis] + wb * b.pos[axis] +
                              wc * c.pos[axis] + wd * d.pos[axis];
            // The live face owns the UVs, including its texture wrap seam.
            for (int k = 0; k < 3; ++k)
                v.a[k] = b.col[k] + (c.col[k] - b.col[k]) * t;
            for (int k = 0; k < 2; ++k)
                v.a[k + 3] = b.st[k] + (near_st(b.st[k], c.st[k], p.tex, k) - b.st[k]) * t;
        }
    }
    for (int i = 0; i < steps; ++i) {
        const FVtx face[4]{rail[0][i], rail[1][i], rail[1][i + 1], rail[0][i + 1]};
        if (!setup_precise(list, list, p, 1, face))
            continue;
        // Keep the translucent parent's sort key and position in submission order.
        sc.keys.add() = p.key | (1u << 16);
        sc.order.add() = 0;
    }
}
