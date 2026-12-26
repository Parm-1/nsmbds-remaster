// Local to the borrowed 8x pass. Decode has completed, no raster bands
// have started, and setup_precise has given every face its own UVs.
template <int N> struct SceneryPage {
  static constexpr int Scale = 8, Size = Scale * N;
  u32 original[N * N]{}, pixels[Size * Size]{};
  Texture view{};

  void bind(RPoly &p, int pipe = -1) {
    const auto *src = p.tex;
    if (!src || !src->px || src->w != N || src->h != N)
      return;
    // The same VRAM address can be reloaded after a room transition.
    // Compare decoded colors, including palette and transparency.
    if (!view.px || memcmp(original, src->px, sizeof original)) {
      memcpy(original, src->px, sizeof original);
      const auto *sheet = sd::surfaceSheet;
      const bool joint = pipe >= 8 && pipe <= 9 && sheet && sheet->jointReady;
      view.w = view.h = Size;
      view.shift = src->shift + 3;
      view.px = pixels;
      for (int y = 0; y < Size; ++y)
        for (int x = 0; x < Size; ++x) {
          if (pipe >= 0 && pipe < 8 && sheet && sheet->ready) {
            // The ceiling reverses V. The exit exchanges U and V.
            // Transform the texture only, preserving the submitted depth.
            const int u = (pipe & 1) * Size + (pipe >= 4 ? y : x);
            const int v =
                (pipe & 2 ? 0 : Size) + (pipe >= 4 ? x : Size - 1 - y);
            u32 paint = sheet->pixels[v][u];
            u32 alpha = v < 88 ? paint >> 27
                               : original[(y / Scale) * N + x / Scale] >> 24;
            pixels[y * Size + x] = (alpha << 24) | ((paint >> 2) & 0x003f3f3fu);
            continue;
          }
          // The two exposed bolt-plate corners on the exit are clear
          // in the DS cutout. A bright metal sample cannot win depth there.
          if (joint && !(original[(y / Scale) * N + x / Scale] >> 24)) {
            pixels[y * Size + x] = 0;
            continue;
          }
          // Quadratic B-spline at output centers. Normalize by covered
          // weight, keeping the original cutout in the opaque pass.
          auto weights = [](int d, int *w) {
            int t = 2 * (d % Scale) + 1;
            w[0] = (16 - t) * (16 - t);
            w[2] = t * t;
            w[1] = 512 - w[0] - w[2];
          };
          int wx[3], wy[3], r = 0, g = 0, b = 0, a = 0;
          weights(x, wx);
          weights(y, wy);
          for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) {
              int u = wrap_texel(x / Scale + j - 1, N, p.wrap_s);
              int v = wrap_texel(y / Scale + i - 1, N, p.wrap_t);
              if (joint && !(original[v * N + u] >> 24))
                continue;
              u32 c = joint ? sheet->joint[16 * (pipe - 8) + v][u]
                            : original[v * N + u];
              if (!(c >> 24))
                continue;
              int w = wx[j] * wy[i];
              r += (c & 63) * w;
              g += ((c >> 8) & 63) * w;
              b += ((c >> 16) & 63) * w;
              a += w;
            }
          auto channel = [&](int v) { return (v + a / 2) / a; };
          pixels[y * Size + x] = a < 512 * 256 ? 0
                                               : 0x1f000000u | channel(r) |
                                                     (channel(g) << 8) |
                                                     (channel(b) << 16);
        }
    }
    p.tex = &view;
    for (int i = 0; i < p.count; ++i) {
      auto &v = sc.v[p.vert + i];
      v.fa[3] *= Scale;
      v.fa[4] *= Scale;
    }
  }
};

// The two side exits have the same page layout, at different offsets.
// Keep an independent cache for each half, including the metal joint.
static void bindCavePipe(RPoly &p, bool second) {
  if (p.wrap_s || p.wrap_t)
    return;
  static SceneryPage<16> pipes[10];
  const u32 page = p.tex_param - (second ? 0x20 : 0);
  if (p.pal == (second ? 0xc5b : 0xc57)) {
    switch (page) {
    case 0x309067b6:
      return pipes[0].bind(p, 0);
    case 0x309067f6:
      return pipes[1].bind(p, 1);
    case 0x309065f6:
      return pipes[2].bind(p, 2);
    case 0x30906616:
      return pipes[3].bind(p, 3);
    case 0x309068d6:
      return pipes[4].bind(p, 4);
    case 0x30906836:
      return pipes[5].bind(p, 5);
    case 0x30906876:
      return pipes[6].bind(p, 6);
    case 0x30906856:
      return pipes[7].bind(p, 7);
    }
  } else if (page == 0x30906426 && p.pal == (second ? 0xc36 : 0xc32))
    pipes[8].bind(p, 8);
  else if (page == 0x30906446 && p.pal == (second ? 0xc38 : 0xc34))
    pipes[9].bind(p, 9);
}
static void bindSceneryPages() {
  if (sc.scale != 8 || sc.exact || sc.extra || !sc.tex_on)
    return;
  const auto *room = wide_frame();
  if (!room || room->scene != 3 || room->world != 0)
    return;
  bool sky = room->level == 1 && room->area == 1;
  bool cave = (room->level == 1 || room->level == 2) && room->area == 2;
  if (!sky && !cave)
    return;
  static SceneryPage<32> cloud;
  for (int i = 0; i < sc.p.n; ++i) {
    auto &p = sc.p[i];
    if (p.attr != 0x001f0080)
      continue;
    if (sky) {
      // The cloud floor deforms in narrow strips. Keep every live
      // vertex and wrap across the repeating lateral seam.
      if (p.tex_param == 0x31216816 && p.pal == 0xcaf)
        cloud.bind(p);
    } else
      bindCavePipe(p, room->level == 2);
  }
}
