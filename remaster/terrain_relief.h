#pragma once

#include <QImage>
#include <algorithm>
#include <array>

// A Wii strip supplies light and shade only. The live DS layer owns pigment,
// coverage and the silhouette. A stored value of 128 leaves its color alone.
namespace terrain {
using Relief = std::array<QImage,2>;

inline Relief makeRelief(const QImage &sheet) {
    constexpr int width=96, height=24, radius=3;
    if(sheet.size()!=QSize(width,2*height)) return {};
    Relief result;
    for(int row=0;row<2;++row) {
        // Wrap along the repeating ledge and clamp within this strip.
        // Prefix sums preserve the exact integer mean over opaque samples,
        // including duplicated edge rows. Never round between axes.
        struct Totals { int light=0, count=0; };
        Totals prefix[height+2*radius+1][width+2*radius+1]{};
        for(int y=0;y<height+2*radius;++y) {
            int sy=row*height+std::clamp(y-radius,0,height-1);
            Totals line;
            for(int x=0;x<width+2*radius;++x) {
                QRgb c=sheet.pixel((x+width-radius)%width,sy);
                if(qAlpha(c)>=224) {
                    line.light+=qGray(c);
                    ++line.count;
                }
                auto above=prefix[y][x+1];
                prefix[y+1][x+1]={above.light+line.light,above.count+line.count};
            }
        }
        QImage detail(width,height,QImage::Format_RGB32);
        for(int y=0;y<height;++y) {
            auto dst=reinterpret_cast<QRgb*>(detail.scanLine(y));
            for(int x=0;x<width;++x) {
                constexpr int span=2*radius+1;
                auto a=prefix[y][x], b=prefix[y][x+span];
                auto c=prefix[y+span][x], d=prefix[y+span][x+span];
                int count=d.count-b.count-c.count+a.count;
                int sum=d.light-b.light-c.light+a.light;
                QRgb center=sheet.pixel(x,row*height+y);
                int delta=qAlpha(center)<224 || !count ? 0 :
                    std::clamp(qGray(center)-sum/count,-32,32);
                int feather=std::min({radius,y,height-1-y});
                int value=128+delta*feather/4;
                dst[x]=qRgb(value,value,value);
            }
        }
        // Keep the calibrated RGB resampler. Only its red channel was read.
        auto scaled=detail.scaled(256,64,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        QImage plane(scaled.size(),QImage::Format_Grayscale8);
        if(plane.isNull()) return {};
        for(int y=0;y<scaled.height();++y) {
            auto src=reinterpret_cast<const QRgb*>(scaled.constScanLine(y));
            auto dst=plane.scanLine(y);
            for(int x=0;x<scaled.width();++x) dst[x]=qRed(src[x]);
        }
        result[row]=plane;
    }
    return result;
}

inline QRgb shade(QRgb color,int offset) {
    auto channel=[offset](int c){ return std::clamp(c+offset,0,255); };
    return qRgb(channel(qRed(color)),channel(qGreen(color)),channel(qBlue(color)));
}
}
