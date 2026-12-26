// The live Star Coin has sixteen-sector outer rails. Refine the bevel and
// sidewall before clipping and depth testing, keeping the embossed face live.
static constexpr int StarCoinSectors = 16;
static constexpr int StarCoinMaxFaces = 160;

struct StarCoinArc {
  int face = -1;
  int opposite = -1;
  bool reversed = false;
};

struct StarCoinPatch {
  StarCoinArc outer[2];
};

// Prepared on the render thread, read-only while the bands run.
static int starCoinFirst = -1, starCoinEnd;
static StarCoinPatch starCoinPatches[StarCoinMaxFaces];

static bool starCoinMaterial(u32 attr, u32 tex, u32 pal) {
  // A01_3 relocates the same mesh and its texture into the cave bank.
  return attr == 0x001f0081 &&
         ((sd::openingRoom && tex == 0x94930284 && pal == 0xc5f) ||
          (sd::pipeRoom && tex == 0x94930204 && pal == 0xcc2));
}

static bool filterStarCoin(const RPoly &p) {
  return starCoinFirst >= 0 && starCoinMaterial(p.attr, p.tex_param, p.pal);
}

static void prepareStarCoin(const List &list, const gfx3d_view &view) {
  starCoinFirst = -1;
  if ((!sd::openingRoom && !sd::pipeRoom) || sc.scale != 8 || sc.extra ||
      sc.clear_image ||
      (sc.clear_color >> 24) || !sc.tex_on || view.blend != 1 ||
      view.shift_x || view.shift_y)
    return;

  auto samePosition = [&](int a, int b) {
    return memcmp(list.v[a].pos, list.v[b].pos, sizeof(Vtx::pos)) == 0;
  };
  auto sameUV = [&](int a, int b) {
    return list.v[a].st[0] == list.v[b].st[0] &&
           list.v[a].st[1] == list.v[b].st[1];
  };

  int first = -1, end = -1;
  for (int i = 0; i < list.p.n; ++i) {
    const auto &p = list.p[i];
    if (!starCoinMaterial(p.attr, p.tex, p.pal))
      continue;
    if (first < 0)
      first = end = i;
    if (i != end || i - first == StarCoinMaxFaces ||
        (p.n != 3 && p.n != 4) || !(p.flags & PF_SHOWN) ||
        (p.flags & PF_EXTRA) ||
        memcmp(p.vp, list.p[first].vp, sizeof p.vp))
      return;
    // Partially clipped and unrecognized models keep the cartridge mesh.
    for (int v = 0; v < p.n; ++v) {
      const auto *pos = list.v[p.v[v]].pos;
      const int w = pos[3];
      if (w <= 0 || pos[0] <= -w || pos[0] >= w || pos[1] <= -w ||
          pos[1] >= w || pos[2] <= -w || pos[2] >= w)
        return;
    }
    starCoinPatches[i - first] = {};
    ++end;
  }
  if (first < 0)
    return;

  int rings[2], ringCount = 0;
  for (int i = first; i + StarCoinSectors <= end; ++i) {
    bool closed = true;
    const auto &lead = list.p[i];
    for (int j = 0; j < StarCoinSectors; ++j) {
      const auto &p = list.p[i + j];
      const auto &next = list.p[i + (j + 1) % StarCoinSectors];
      if (p.n != 4 || next.n != 4 ||
          !sameUV(lead.v[0], p.v[0]) || !sameUV(p.v[0], p.v[3]) ||
          !samePosition(p.v[3], next.v[0]) ||
          !samePosition(p.v[2], next.v[1]) ||
          samePosition(p.v[0], p.v[3]) ||
          samePosition(p.v[0], p.v[1])) {
        closed = false;
        break;
      }
    }
    if (!closed)
      continue;
    if (ringCount == 2)
      return;
    rings[ringCount++] = i;
    for (int j = 0; j < StarCoinSectors; ++j) {
      const int opposite = (j + StarCoinSectors / 2) % StarCoinSectors;
      starCoinPatches[i + j - first].outer[0] = {i + j, i + opposite, false};
    }
    i += StarCoinSectors - 1;
  }
  if (!ringCount)
    return;

  int wallCount = 0;
  // The closed bevel strips follow the visible wall quads. The two wall
  // rails have equal UVs across the wall and share the bevel's exact seam.
  for (int i = first; i < rings[0]; ++i) {
    const auto &p = list.p[i];
    if (p.n != 4 || !sameUV(p.v[0], p.v[1]) ||
        !sameUV(p.v[2], p.v[3]) || sameUV(p.v[0], p.v[3]))
      continue;
    StarCoinPatch patch{};
    for (int r = 0; r < ringCount; ++r) {
      for (int j = 0; j < StarCoinSectors; ++j) {
        int face = rings[r] + j;
        const auto &bevel = list.p[face];
        for (int side = 0; side < 2; ++side) {
          const int a = p.v[side], b = p.v[3 - side];
          if (samePosition(a, bevel.v[0]) && samePosition(b, bevel.v[3]))
            patch.outer[side] = starCoinPatches[face - first].outer[0];
          if (samePosition(a, bevel.v[3]) && samePosition(b, bevel.v[0])) {
            patch.outer[side] = starCoinPatches[face - first].outer[0];
            patch.outer[side].reversed = true;
          }
        }
      }
    }
    if (patch.outer[0].face < 0 && patch.outer[1].face < 0)
      continue;
    if (patch.outer[0].face < 0)
      patch.outer[0] = patch.outer[1];
    if (patch.outer[1].face < 0)
      patch.outer[1] = patch.outer[0];
    starCoinPatches[i - first] = patch;
    ++wallCount;
  }
  if (wallCount != 8 && wallCount != 16)
    return;
  starCoinFirst = first;
  starCoinEnd = end;
}

static bool subdivideStarCoin(const List &list, int index) {
  if (starCoinFirst < 0 || index < starCoinFirst || index >= starCoinEnd)
    return false;
  const auto &patch = starCoinPatches[index - starCoinFirst];
  if (patch.outer[0].face < 0)
    return false;

  constexpr int steps = 4;
  // Sine interpolation over one 22.5-degree sector, normalized by sin(22.5).
  constexpr double arcWeights[]{0, .256131130955, .509795579104, .758550417144, 1};
  const auto &p = list.p[index];
  FVtx rail[2][steps + 1];
  for (int side = 0; side < 2; ++side) {
    const auto arc = patch.outer[side];
    const auto &a = list.v[p.v[side]];
    const auto &b = list.v[p.v[3 - side]];
    // A wall rail without a visible bevel is the same arc translated
    // across the thickness. Apply its mate's curve displacement.
    double start[4]{}, finish[4]{};
    if (arc.face >= 0) {
      const auto &ref = list.p[arc.face];
      const auto &opposite = list.p[arc.opposite];
      const int from = arc.reversed ? 3 : 0, to = 3 - from;
      for (int axis = 0; axis < 4; ++axis) {
        const double a = list.v[ref.v[from]].pos[axis];
        const double b = list.v[ref.v[to]].pos[axis];
        const double center = .25 * (a + b + list.v[opposite.v[from]].pos[axis] +
                                     list.v[opposite.v[to]].pos[axis]);
        start[axis] = a - center;
        finish[axis] = b - center;
      }
    }
    for (int i = 0; i <= steps; ++i) {
      double t = double(i) / steps;
      auto &v = rail[side][i];
      for (int axis = 0; axis < 4; ++axis)
        v.pos[axis] = a.pos[axis] + (b.pos[axis] - a.pos[axis]) * t +
                      (arcWeights[steps - i] - (1 - t)) * start[axis] +
                      (arcWeights[i] - t) * finish[axis];
      for (int k = 0; k < 3; ++k)
        v.a[k] = a.col[k] + (b.col[k] - a.col[k]) * t;
      for (int k = 0; k < 2; ++k)
        v.a[k + 3] = a.st[k] + (b.st[k] - a.st[k]) * t;
    }
  }
  for (int i = 0; i < steps; ++i) {
    const FVtx fine[]{rail[0][i], rail[1][i], rail[1][i + 1], rail[0][i + 1]};
    if (!setup_precise(list, list, p, 1, fine))
      continue;
    sc.keys.add() = p.key;
    sc.order.add() = 0;
  }
  return true;
}

static u32 sampleStarCoin(const Texture &tex, const RPoly &p, int u, int v,
                          u32 nearest) {
  // The decoded DS texture owns the gold, the glint, and each sample's alpha.
  u = (s16)u - 8;
  v = (s16)v - 8;
  const int x0 = wrap_texel(u >> 4, tex.w, p.wrap_s);
  const int x1 = wrap_texel((u >> 4) + 1, tex.w, p.wrap_s);
  const int y0 = wrap_texel(v >> 4, tex.h, p.wrap_t) << tex.shift;
  const int y1 = wrap_texel((v >> 4) + 1, tex.h, p.wrap_t) << tex.shift;
  const u32 a = tex.px[y0 + x0], b = tex.px[y0 + x1];
  const u32 c = tex.px[y1 + x0], d = tex.px[y1 + x1];
  if ((a & b & c & d) >> 24 != 31)
    return nearest;
  const unsigned x = u & 15, y = v & 15;
  const unsigned wa = (16 - x) * (16 - y), wb = x * (16 - y);
  const unsigned wc = (16 - x) * y, wd = x * y;
  auto filter = [&](u32 mask) {
    const u32 round = (mask & 0x010101u) << 7;
    return (((a & mask) * wa + (b & mask) * wb +
             (c & mask) * wc + (d & mask) * wd + round) >> 8) & mask;
  };
  return (nearest & 0xff000000u) | filter(0x003f00u) | filter(0x3f003fu);
}
