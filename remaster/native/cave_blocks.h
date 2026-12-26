#pragma once

#include <xbrz/xbrz.h>
#include <QImage>
#include <QImageReader>
#include <QString>
#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace sd {
namespace cave_blocks {

struct Tone {
    double wiiLight;
    QRgb dsColor;
};

// Each ramp pairs Wii luminance with colors sampled from the corresponding
// DS block. Keep the archive's texel positions, including bevels and ink.
inline constexpr std::array<Tone, 7> brickTones{{
    {24, qRgb(0, 24, 121)}, {39, qRgb(12, 51, 138)}, {48, qRgb(25, 85, 156)},
    {93, qRgb(42, 123, 190)}, {129, qRgb(68, 163, 208)},
    {156, qRgb(81, 180, 222)}, {192, qRgb(170, 251, 251)},
}};
inline constexpr std::array<Tone, 10> questionTones{{
    {16, qRgb(24, 40, 120)}, {44, qRgb(24, 56, 154)}, {78, qRgb(24, 81, 178)},
    {102, qRgb(24, 111, 188)}, {116, qRgb(24, 146, 213)}, {133, qRgb(40, 175, 221)},
    {163, qRgb(65, 178, 227)}, {202, qRgb(135, 209, 239)},
    {229, qRgb(215, 234, 243)}, {255, qRgb(243, 243, 243)},
}};
inline constexpr std::array<Tone, 7> usedTones{{
    {32, qRgb(28, 32, 121)}, {41, qRgb(32, 40, 138)}, {56, qRgb(40, 56, 146)},
    {72, qRgb(61, 104, 188)}, {86, qRgb(69, 118, 196)},
    {107, qRgb(97, 154, 219)}, {130, qRgb(154, 195, 235)},
}};

template <std::size_t N>
inline QImage bake(QImage strip, int phases, int side, const std::array<Tone, N> &tones,
                   bool opaque = false) {
    constexpr int tile = 24;
    if (strip.size() != QSize(tile, phases * tile)) return {};
    strip = strip.convertToFormat(QImage::Format_ARGB32);
    const auto format = opaque ? QImage::Format_RGB32 : QImage::Format_ARGB32_Premultiplied;
    QImage out(side, phases * side, format);
    const int factor = (side + tile - 1) / tile;
    QImage expanded(factor * tile, factor * tile, QImage::Format_ARGB32);
    if (strip.isNull() || out.isNull() || expanded.isNull()) return {};

    for (int phase = 0; phase < phases; ++phase) {
        auto frame = strip.copy(0, phase * tile, tile, tile);
        if (frame.isNull()) return {};
        for (int y = 0; y < tile; ++y) {
            auto *row = reinterpret_cast<QRgb *>(frame.scanLine(y));
            for (int x = 0; x < tile; ++x) {
                const QRgb src = row[x];
                const double light = .299*qRed(src) + .587*qGreen(src) + .114*qBlue(src);
                auto hi = std::lower_bound(tones.begin() + 1, tones.end() - 1, light,
                                           [](const Tone &t, double v) { return t.wiiLight < v; });
                const auto &lo = *(hi - 1);
                const double mix = std::clamp((light - lo.wiiLight) /
                                              (hi->wiiLight - lo.wiiLight), 0., 1.);
                auto blend = [mix](int dark, int bright) {
                    return qRound(dark + (bright - dark) * mix);
                };
                row[x] = qRgba(blend(qRed(lo.dsColor), qRed(hi->dsColor)),
                               blend(qGreen(lo.dsColor), qGreen(hi->dsColor)),
                               blend(qBlue(lo.dsColor), qBlue(hi->dsColor)),
                               opaque ? 255 : qAlpha(src));
                // Brick replacements cover the DS tile. Continue mortar
                // into the few transparent Wii corner texels.
                if (opaque && qAlpha(src) == 0) row[x] = tones.front().dsColor;
            }
        }
        // Scale each pose separately. xBRZ follows the source edges and
        // avoids filtering across either the animation seam or the Wii gutter.
        xbrz::scale(factor, reinterpret_cast<const uint32_t *>(frame.constBits()),
                    reinterpret_cast<uint32_t *>(expanded.bits()), tile, tile,
                    xbrz::ColorFormat::ARGB_UNBUFFERED);
        auto image = expanded.convertToFormat(out.format());
        if (image.width() != side)
            image = image.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (image.isNull()) return {};
        for (int y = 0; y < side; ++y) {
            const auto *src = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            auto *dst = reinterpret_cast<QRgb *>(out.scanLine(phase * side + y));
            std::copy_n(src, side, dst);
        }
    }
    return out;
}

inline QImage read(const QString &path, const QString &name, int phases) {
    QImageReader reader(path + '/' + name + ".png", "png");
    if (reader.size() != QSize(24, 24 * phases)) return {};
    return reader.read();
}

} // namespace cave_blocks

// The caller can supply the existing pack's images as a fallback. Replace
// them together once all three original Wii texture strips have loaded.
inline bool loadCaveBlocks(const QString &packPath, QImage &brick, QImage &question, QImage &used) {
    using namespace cave_blocks;
    auto newBrick = bake(read(packPath, "wii-cave-brick-raw", 4), 4, 64, brickTones, true);
    auto newQuestion = bake(read(packPath, "wii-cave-question", 16), 16, 120, questionTones);
    auto newUsed = bake(read(packPath, "wii-cave-used-raw", 1), 1, 120, usedTones);
    if (newBrick.isNull() || newQuestion.isNull() || newUsed.isNull()) return false;
    brick = std::move(newBrick);
    question = std::move(newQuestion);
    used = std::move(newUsed);
    return true;
}

} // namespace sd
