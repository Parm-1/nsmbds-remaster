#pragma once

#include <QImage>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>

namespace air17 {

// Find broad, flat bands before doing any per-pixel work. The image is
// RGBA8888 and its fourth byte identifies the native compositor layer.
inline quint32 band(const uchar *row) {
    constexpr int width = 256;
    constexpr int minRun = 28;
    int bestLength = minRun - 1;
    quint32 best = 0;
    int x = 0;
    while (x < width) {
        const int start = x++;
        const quint32 rgba = qFromLittleEndian<quint32>(row + 4 * start);
        const auto tag = rgba >> 24;
        while (x < width && qFromLittleEndian<quint32>(row + 4 * x) == rgba)
            ++x;
        if ((tag == 66 || tag == 72) && x - start > bestLength) {
            best = rgba;
            bestLength = x - start;
        }
    }
    return best;
}

// Read the violet sky before the house and foreground trees cover it.
// Tree silhouettes can occupy most of a row, but the sky has the highest
// sustained blue. Ignore isolated bright pixels at the tips of branches.
using Bands = std::array<quint32,192>;
constexpr int duskTop=72, duskBottom=172;
inline bool duskBands(const QImage &far, Bands &bands) {
    if (far.size()!=QSize(256,192) || far.format()!=QImage::Format_RGB32)
        return false;
    for (int y=duskTop; y<=duskBottom; ++y) {
        const auto *row=reinterpret_cast<const QRgb *>(far.constScanLine(y));
        QRgb best=0;
        for (int x=0; x<256;) {
            int start=x++;
            while (x<256 && row[x]==row[start]) ++x;
            if (x-start>=8 && qBlue(row[start])>qBlue(best)) best=row[start];
        }
        if (!best || (y==duskTop && best!=qRgb(48,81,113)) ||
            (y==duskBottom && best!=qRgb(154,138,235))) return false;
        if (y>duskTop) {
            const auto previous=bands[y-1];
            for (int shift : {0,8,16}) {
                int delta=int((best>>shift)&255)-int((previous>>shift)&255);
                if (delta<0 || delta>9) return false;
            }
        }
        bands[y]=best;
    }
    // Convert Qt RGB32 into the little-endian RGBA + layer representation.
    for (int y=duskTop; y<=duskBottom; ++y) {
        auto c=bands[y];
        bands[y]=qRgba(qBlue(c),qGreen(c),qRed(c),66);
    }
    return true;
}

// A symmetric triangular filter spans the longest RGB555 steps. Evaluate
// between row centers at 4x and round only once at the final RGB8 output.
inline QRgb duskColor(const Bands &bands,int y,int subrow) {
    int sum[3]={};
    constexpr int radius=8;
    for (int dy=-radius; dy<=radius; ++dy) {
        int weight=radius*8-std::abs(8*dy-(2*subrow-3));
        if (weight<=0) continue;
        auto c=bands[std::clamp(y+dy,duskTop,duskBottom)];
        for (int k=0;k<3;++k) sum[k]+=weight*((c>>(8*k))&255);
    }
    constexpr int total=8*radius*radius;
    for (auto &c:sum) c=(c+total/2)/total;
    return qRgb(sum[0],sum[1],sum[2]);
}

inline void polish(QImage &art, const QImage &layers, const QImage *dusk=nullptr) {
    constexpr int width = 256;
    constexpr int height = 192;
    constexpr int scale = 4;
    if (art.size() != QSize(width * scale, height * scale) ||
        art.format() != QImage::Format_RGB32 ||
        layers.size() != QSize(width, height) ||
        layers.format() != QImage::Format_RGBA8888)
        return;

    Bands sky{};
    const bool violet=dusk && duskBands(*dusk,sky);
    Bands fallback{};
    for (int y = 0; y < height; ++y)
        fallback[y] = band(layers.constScanLine(y));

    for (int y = 4; y < height - 4; ++y) {
        bool inSky=violet && y>duskTop && y<duskBottom;
        const auto &bands=inSky ? sky : fallback;
        const auto tag = bands[y] >> 24;
        if (tag == 0)
            continue;
        std::array<QRgb, scale> target{};
        if (inSky) {
            for (int j=0; j<scale; ++j) target[j]=duskColor(bands,y,j);
        } else {
            // A ramp needs several small changes over a stable backdrop tag.
            // A reversal rejects alternating stripes, masonry and cloud bands.
            int changes = 0;
            std::array<int, 3> direction{};
            bool valid = true;
            for (int row = y - 4; row <= y + 4 && valid; ++row) {
                if (bands[row] >> 24 != tag) {
                    valid = false;
                    break;
                }
                if (row == y - 4)
                    continue;
                const auto before = bands[row - 1];
                const auto after = bands[row];
                if (before == after)
                    continue;
                ++changes;
                for (int k = 0; k < 3; ++k) {
                    const int delta = int((after >> (8*k)) & 255)
                                    - int((before >> (8*k)) & 255);
                    if (std::abs(delta) > 9 || direction[k] * delta < 0) {
                        valid = false;
                        break;
                    }
                    direction[k] += delta;
                }
            }
            if (!valid || changes < 3 ||
                std::abs(direction[0]) + std::abs(direction[1]) + std::abs(direction[2]) < 24)
                continue;

            // Center a four-row box at each subpixel. The fractional ends
            // share weight so the reconstructed ramp is continuous across rows.
            for (int subrow = 0; subrow < scale; ++subrow) {
                const int firstWeight = 7 - 2*subrow;
                std::array<int, 3> color{};
                for (int k = 0; k < 3; ++k) {
                    const auto component = [&](int row) {
                        return int((bands[row] >> (8*k)) & 255);
                    };
                    int sum = firstWeight * component(y - 2) + (8 - firstWeight) * component(y + 2);
                    for (int dy = -1; dy <= 1; ++dy)
                        sum += 8 * component(y + dy);
                    color[k] = (sum + 16) / 32;
                }
                target[subrow] = qRgb(color[0], color[1], color[2]);
            }
        }

        const auto *above = layers.constScanLine(y - 1);
        const auto *row = layers.constScanLine(y);
        const auto *below = layers.constScanLine(y + 1);
        std::array<QRgb *, scale> output{};
        for (int j = 0; j < scale; ++j)
            output[j] = reinterpret_cast<QRgb *>(art.scanLine(y * scale + j));
        for (int x = inSky ? 0 : 1; x < (inSky ? width : width-1); ++x) {
            // All nine native samples must agree with the detected ramp.
            // Keep the upscale around silhouettes and layer transitions.
            const auto matches = [x](const uchar *line, quint32 value) {
                const auto *p = line + 4*x;
                return qFromLittleEndian<quint32>(p) == value &&
                       (x == 0 || qFromLittleEndian<quint32>(p-4) == value) &&
                       (x == width-1 || qFromLittleEndian<quint32>(p+4) == value);
            };
            if (matches(row, bands[y]) && matches(above, bands[y-1]) &&
                matches(below, bands[y+1])) {
                for (int j = 0; j < scale; ++j)
                    std::fill_n(output[j] + x * scale, scale, target[j]);
            }
        }
    }
}

}
