#pragma once
#include <xbrz/xbrz.h>
#include <QImage>
#ifdef SINGLEDECK_NATIVE
#include "rows.h"
#endif
#include <algorithm>
#include <array>

enum class Filter { Illustrated, Crisp, Original };
inline constexpr const char *filterNames[] = {"Illustrated", "Crisp pixels",
                                              "Original"};
inline Filter validFilter(int n) {
  return n >= 0 && n < 3 ? static_cast<Filter>(n) : Filter::Illustrated;
}

// One cache per LCD. No scaling kernel ever crosses the two screen edges.
// Keep classification and stylus coordinates in the original DS grid.
class DisplaySurface {
  QImage source, grid, output, reduced;
  Filter filter = Filter::Original;
  static constexpr int W = 256, H = 192;
  void upscale(int factor) {
    if (output.size() != QSize(W * factor, H * factor) || !output.isDetached())
      output = QImage(W * factor, H * factor, QImage::Format_RGB32);
#ifdef SINGLEDECK_NATIVE
    auto src=reinterpret_cast<const uint32_t *>(grid.constBits());
    auto dst=reinterpret_cast<uint32_t *>(output.bits());
    sd::drawRows(0,H,[=](int a,int b){
      xbrz::scale(factor,src,dst,W,H,xbrz::ColorFormat::ARGB_UNBUFFERED,{},a,b);
    });
#else
    xbrz::scale(factor, reinterpret_cast<const uint32_t *>(grid.constBits()),
                reinterpret_cast<uint32_t *>(output.bits()), W, H,
                xbrz::ColorFormat::ARGB_UNBUFFERED);
#endif
  }
  // OpenGL delivers composed pixels, with no layer IDs. Preserve every
  // nonuniform 3x3 tile verbatim, plus a one-pixel border in DS space.
  // Only areas consistent with nearest-expanded 2D art get reconstructed.
  void hybrid() {
    constexpr int stride = W + 2;
    std::array<unsigned char, stride *(H + 2)> protect{};
    for (int y = 0; y < H; ++y) {
      const auto *row =
          reinterpret_cast<const QRgb *>(source.constScanLine(3 * y));
      for (int x = 0; x < W; ++x) {

        bool flat = true;
        for (int i = 0; i < 3 && flat; ++i) {
          const auto *p = row + 3 * x + i * 3 * W;
          flat = p[0] == row[3 * x] && p[1] == row[3 * x] && p[2] == row[3 * x];
        }
        if (!flat)
          for (int j = 0; j < 3; ++j)
            std::fill_n(protect.data() + (y + j) * stride + x, 3, 1);
      }
    }
    upscale(3);
    for (int y = 0; y < H; ++y) {
      auto *out = reinterpret_cast<QRgb *>(output.scanLine(3 * y));
      auto *in = reinterpret_cast<const QRgb *>(source.constScanLine(3 * y));
      for (int x = 0; x < W; ++x)
        if (protect[(y + 1) * stride + x + 1])
          for (int j = 0; j < 3; ++j)
            std::copy_n(in + j * 3 * W + x * 3, 3, out + j * 3 * W + x * 3);
    }
  }

public:
  const QImage &native() const { return grid; }
  const QImage &image() const { return output; }
  // Qt's bilinear painter only consults four source pixels. Prefilter
  // small panels to keep thin letters and gauges from disappearing.
  const QImage &forWidth(int width) {
    if (filter == Filter::Original || width * 2 >= output.width())
      return output;
    if (reduced.width() != width)
      reduced = output.scaledToWidth(width, Qt::SmoothTransformation);
    return reduced;
  }
  void update(QImage lcd, Filter mode) {
    // GL readback uses RGBA byte order. The filter and tile copier use
    // native QRgb words, so convert before comparing or reading channels.
    if (lcd.format() != QImage::Format_RGB32)
      lcd = std::move(lcd).convertToFormat(QImage::Format_RGB32);
    if (mode == filter && lcd == source)
      return;
    reduced = {};
    source = std::move(lcd);
    filter = mode;
    const bool hd = source.width() == 3 * W;
    grid =
        hd ? source.scaled(W, H, Qt::IgnoreAspectRatio, Qt::FastTransformation)
           : source;
    if (filter == Filter::Illustrated) {
      // libretro XRGB leaves the high byte unspecified. The filter interprets
      // it as alpha, so normalize it before color comparisons and blending.
      auto *px = reinterpret_cast<QRgb *>(grid.bits());
      for (int i = 0; i < W * H; i++)
        px[i] |= 0xff000000;
      if (hd)
        hybrid();
      else
        upscale(4);
    } else if (filter == Filter::Crisp && !hd)
      output = grid.scaled(W * 4, H * 4, Qt::IgnoreAspectRatio,
                           Qt::FastTransformation);
    else
      output = source;
  }
};
