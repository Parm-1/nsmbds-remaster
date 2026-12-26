#pragma once

#include <QImage>
#include <xbrz/xbrz.h>
#include <algorithm>
#include <cmath>

namespace cave58 {
// Pa1_chika columns 18..21 have repeating interior rock in row zero.
// Row one contains exposed edges. Never mirror those through solid ground.
// Crossfade six source rows between staggered courses, anchored in BG2 space.
inline QImage interior(const QImage &source) {
    if(source.size()!=QSize(96,48)) return {};
    QImage field(256,512,QImage::Format_Grayscale8);
    constexpr int shift[]={0,37,73,15,60,28,84,48};
    int total=0;
    for(int y=0;y<24;++y)
        for(int x=0;x<96;++x) total+=qGray(source.pixel(x,y));
    const double mean=total/(96.*24);
    auto sample=[&](int x,int y) {
        const int row=(y+144)%144;
        const int band=row/18, v=row%18;
        auto rock=[&](int n,int j) {
            return qGray(source.pixel((x+shift[n]+96)%96,j))-mean;
        };
        const double a=rock(band,v);
        if(v>=6) return a;
        double t=(v+.5)/6.;
        t=t*t*(3.-2.*t);
        return a*t+rock((band+7)%8,v+18)*(1.-t);
    };
    // Bilinear filtering also wraps the outermost samples. Neutral gray
    // leaves the DS palette unchanged, including camera wrap at 512 pixels.
    for(int y=0;y<field.height();++y) {
        auto dst=field.scanLine(y);
        const double v=(y+.5)*144/field.height()-.5;
        const int j=int(std::floor(v));
        for(int x=0;x<field.width();++x) {
            const double u=(x+.5)*96/field.width()-.5;
            const int i=int(std::floor(u));
            auto row=[&](int k) {
                return sample(i,k)*(1-(u-i))+sample(i+1,k)*(u-i);
            };
            dst[x]=std::clamp(128+qRound(row(j)*(1-(v-j))+row(j+1)*(v-j)),0,255);
        }
    }
    return field;
}

// Bake relief once in world coordinates. Both samples come from the
// same Wii interior, at different scales. Wrap the taps so scrolling
// through the tile boundary doesn't introduce bright seams.
inline QImage relief(const QImage &field) {
    if(field.size()!=QSize(256,512)) return {};
    // Rebuild the 96 x 144 staggered repeat with a two-texel guard.
    // Scale the facet contours before baking the lighting detail.
    QImage base(100,148,QImage::Format_RGB32);
    for(int y=0;y<148;++y) {
        auto row=reinterpret_cast<QRgb*>(base.scanLine(y));
        for(int x=0;x<100;++x) {
            int v=field.constScanLine(((y+142)%144*512+256)/144)[((x+94)%96*256+128)/96];
            int l=std::clamp(128+3*(v-128),0,255);
            row[x]=qRgb(l,l,l);
        }
    }
    QImage scaled(400,592,QImage::Format_RGB32);
    xbrz::scale(4,reinterpret_cast<const uint32_t*>(base.constBits()),
                reinterpret_cast<uint32_t*>(scaled.bits()),100,148,xbrz::ColorFormat::RGB);
    QImage facets=scaled.copy(8,8,384,576).scaled(256,512,Qt::IgnoreAspectRatio,Qt::SmoothTransformation)
                         .convertToFormat(QImage::Format_Grayscale8);
    QImage out(field.size(),QImage::Format_Grayscale8);
    auto value=[&](int x,int y){return (int(facets.constScanLine(y&511)[x&255])-128)/3;};
    for(int y=0;y<512;++y) {
        auto row=out.scanLine(y);
        for(int x=0;x<256;++x) {
            int center=value(x,y);
            int local=value(x-3,y)+value(x+3,y)+value(x,y-3)+value(x,y+3);
            int facet=4*center-local;
            int u=2*x+73,v=2*y+131;
            int grain=4*value(u,v)-value(u-3,v)-value(u+3,v)-value(u,v-3)-value(u,v+3);
            row[x]=std::clamp(128+center+facet/5+grain/12,0,255);
        }
    }
    return out;
}

}
