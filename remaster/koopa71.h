#pragma once

#include <QImage>
#include <algorithm>
#include <array>
#include <cmath>

namespace koopa71 {

namespace detail {

template <std::size_t Size>
std::array<int, Size> gaussianWeights(double sigma) {
    std::array<int, Size> weights{};
    for (std::size_t distance = 0; distance < Size; ++distance) {
        const auto offset = static_cast<double>(distance) / sigma;
        weights[distance] = qRound(256.0 * std::exp(-0.5 * offset * offset));
    }
    return weights;
}

inline QImage smoothAxis(const QImage &guide, const QImage &input, bool horizontal) {
    // Eight output texels represent one source texel. The luma range
    // averages the low-precision shading ramps while the opponent-color
    // range protects the boundary of the eyes, shell and shoes.
    static const auto spatial = gaussianWeights<13>(7.0);
    static const auto luminance = gaussianWeights<256>(56.0);
    static const auto chroma = gaussianWeights<511>(29.0);

    QImage result(input.size(), QImage::Format_ARGB32);
    const auto *guidePixels = reinterpret_cast<const QRgb *>(guide.constBits());
    const auto *inputPixels = reinterpret_cast<const QRgb *>(input.constBits());
    auto *output = reinterpret_cast<QRgb *>(result.bits());
    const int width = guide.width(), height = guide.height();
    const int stride = horizontal ? 1 : width;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int index = y * width + x;
            const QRgb center = guidePixels[index];
            if (!qAlpha(center)) {
                output[index] = 0;
                continue;
            }
            const int position = horizontal ? x : y;
            const int length = horizontal ? width : height;
            const int centerLuma = qGray(center);
            const int centerWarmth = qRed(center) - qGreen(center);
            const int centerGreen = qGreen(center) - qBlue(center);
            int norm = 0, red = 0, green = 0, blue = 0;
            for (int offset = -12; offset <= 12; offset += 2) {
                const int sampleIndex =
                    index + stride * (std::clamp(position + offset, 0, length - 1) - position);
                const QRgb neighbor = guidePixels[sampleIndex];
                const int alpha = qAlpha(neighbor);
                if (!alpha) continue;

                const int warmth = qRed(neighbor) - qGreen(neighbor);
                const int greenness = qGreen(neighbor) - qBlue(neighbor);
                int weight = spatial[std::abs(offset)] * luminance[std::abs(qGray(neighbor) - centerLuma)];
                weight = (weight * chroma[std::abs(warmth - centerWarmth)] + 128) >> 8;
                weight = (weight * chroma[std::abs(greenness - centerGreen)] + 128) >> 8;
                weight = (weight * alpha + 128) >> 8;

                const QRgb sample = inputPixels[sampleIndex];
                norm += weight;
                red += weight * qRed(sample);
                green += weight * qGreen(sample);
                blue += weight * qBlue(sample);
            }
            const int half = norm / 2;
            // The center tap has nonzero alpha and always contributes.
            output[index] = qRgba((red + half) / norm, (green + half) / norm,
                                  (blue + half) / norm, qAlpha(center));
        }
    }
    return result;
}

} // namespace detail

// Smooth the original sprite's baked shading at pose creation. Preserve
// every coverage byte so the compositor retains its existing footprint.
inline void refine(QImage &image) {
    const auto original = image.convertToFormat(QImage::Format_ARGB32);
    const auto horizontal = detail::smoothAxis(original, original, true);
    image = detail::smoothAxis(original, horizontal, false)
                .convertToFormat(QImage::Format_RGBA8888_Premultiplied);
}

} // namespace koopa71
