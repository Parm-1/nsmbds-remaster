#pragma once

#include <xbrz/xbrz.h>
#include <QImage>
#include <algorithm>
#include <array>
#include <vector>

namespace map53 {
namespace detail {

constexpr int scale = 4;

struct Sample {
    float coverage;
    float red;
    float green;
    float blue;
    float weight;
};

struct Taps {
    std::array<float, 4> smooth;
    std::array<float, 4> sharp;
};

inline Taps weights(float position) {
    const float square = position * position;
    const float cube = square * position;
    const float inverse = 1.f - position;
    return {
        {inverse * inverse * inverse / 6.f, (4.f - 6.f * square + 3.f * cube) / 6.f,
         (4.f - 6.f * inverse * inverse + 3.f * inverse * inverse * inverse) / 6.f,
         cube / 6.f},
        {-.5f * position + square - .5f * cube, 1.f - 2.5f * square + 1.5f * cube,
         .5f * position + 2.f * square - 1.5f * cube, -.5f * square + .5f * cube}
    };
}

inline float coverage(float value) {
    const float blend = std::clamp((value - .33f) / .34f, 0.f, 1.f);
    return blend * blend * (3.f - 2.f * blend);
}

inline void accumulate(Sample &sum, Sample tap, float edge, float pigment) {
    sum.coverage += tap.coverage * edge;
    sum.red += tap.red * pigment;
    sum.green += tap.green * pigment;
    sum.blue += tap.blue * pigment;
    sum.weight += tap.weight * pigment;
}

}

// Reconstruct the live HUD pixels in texture space. Spline coverage forms
// one curved silhouette across every palette entry. Sharper pigment taps
// keep the dark outline and pale inlays legible within that silhouette.
inline QImage refine(const QImage &source) {
    using namespace detail;
    if (source.isNull() || source.width() > 256 || source.height() > 192 ||
        source.format() != QImage::Format_ARGB32)
        return {};
    const int width = source.width(), height = source.height();
    const int outputWidth = width * scale;
    QImage output(outputWidth, height * scale, QImage::Format_ARGB32_Premultiplied);
    if (output.isNull())
        return {};
    QImage pigment(output.size(), QImage::Format_ARGB32);
    if (pigment.isNull())
        return {};
    xbrz::scale(scale, reinterpret_cast<const std::uint32_t *>(source.constBits()),
                reinterpret_cast<std::uint32_t *>(pigment.bits()), width, height,
                xbrz::ColorFormat::ARGB_UNBUFFERED);
    const auto taps = [] {
        std::array<Taps, scale> result;
        for (int i = 0; i < scale; ++i)
            result[i] = weights((i + .5f) / scale + .5f - (i >= scale / 2));
        return result;
    }();
    std::vector<Sample> horizontal(outputWidth * height);
    std::vector<Sample> native(width);
    auto pixel = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < width && y < height ? source.pixel(x,y) : QRgb(0);
    };

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const QRgb color = pixel(x,y);
            const float alpha = qAlpha(color) / 255.f;
            float neighbours = 0.f;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i)
                    neighbours += qAlpha(pixel(x+i,y+j)) / 255.f;
            // Boost small strokes and holes without accentuating a run along
            // a diagonal. The normalized color pass cannot tint transparent ink.
            const float minority = alpha > .5f ? 9.f - neighbours : neighbours;
            const float adjust = std::max(0.f, minority - 4.f) * .15625f;
            native[x] = {alpha + (alpha > .5f ? adjust : -adjust),
                         qRed(color)*alpha, qGreen(color)*alpha, qBlue(color)*alpha, alpha};
        }
        for (int x = 0; x < outputWidth; ++x) {
            const int centre = x / scale - (x % scale < scale / 2);
            const auto &weight = taps[x % scale];
            auto &sum = horizontal[y*outputWidth+x];
            for (int i = 0; i < 4; ++i) {
                const int sx = centre + i - 1;
                if (sx < 0 || sx >= width)
                    continue;
                const float colorWeight = .80f * weight.sharp[i] + .20f * weight.smooth[i];
                accumulate(sum, native[sx], weight.smooth[i], colorWeight);
            }
        }
    }
    for (int y = 0; y < output.height(); ++y) {
        auto row = reinterpret_cast<QRgb *>(output.scanLine(y));
        auto pigmentRow = reinterpret_cast<const QRgb *>(pigment.constScanLine(y));
        const int centre = y / scale - (y % scale < scale / 2);
        const auto &weight = taps[y % scale];
        for (int x = 0; x < outputWidth; ++x) {
            Sample sum{};
            for (int i = 0; i < 4; ++i) {
                const int sy = centre + i - 1;
                if (sy < 0 || sy >= height)
                    continue;
                const float colorWeight = .80f * weight.sharp[i] + .20f * weight.smooth[i];
                accumulate(sum, horizontal[sy*outputWidth+x], weight.smooth[i], colorWeight);
            }
            const float alpha = coverage(sum.coverage);
            const QRgb point = pigmentRow[x];
            auto channel = [&](float value, int crisp) {
                const float smooth = std::clamp(value / std::max(sum.weight, .01f), 0.f, 255.f);
                return int(alpha * (qAlpha(point) ? .78f * crisp + .22f * smooth : smooth) + .5f);
            };
            row[x] = qRgba(channel(sum.red,qRed(point)), channel(sum.green,qGreen(point)), channel(sum.blue,qBlue(point)), int(255.f * alpha + .5f));
        }
    }
    return output;
}
}
