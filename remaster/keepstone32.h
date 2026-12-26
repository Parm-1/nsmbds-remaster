#pragma once

#include <QImage>
#include <QPoint>
#include <algorithm>
#include <array>
#include <cstdint>

namespace keep32 {
enum Face { Unmatched = -1, Carved, Cap, Brick };

inline Face match(int area, uint64_t hash)
{
    if (area == 7191 || area == 7201) {
        switch (hash) {
        case 0xb9c12ada57ca582fULL: // Blue square.
        case 0x0872d7fabd0c3d96ULL: // Violet vertical stone.
        case 0x2efa4eb91ccf53c3ULL:
        case 0x5d76e8e2dffdf08eULL: // Violet horizontal face halves.
        case 0x5763a119ccfae41aULL:
            return Carved;
        }
    }
    if (area == 7211 || area == 7221) {
        switch (hash) {
        case 0x08fedf779497352faULL: case 0x092fb6b885abf2ebdULL:
        case 0xabf79d1d06042e93ULL: case 0x805a0803c62a8712ULL:
        case 0x36b940e59777b4b9ULL: case 0x85e85bd23048e500ULL:
            return Cap;
        case 0xcc88ace46f55e4f5ULL: case 0x58724be2d73e6ac8ULL:
        case 0xfce1fc2919326262ULL: case 0xa4ddfc2b5f96439cULL:
        case 0xef68a17620b8bed9ULL: case 0x7b92eb39acda81c6ULL:
            return Brick;
        }
    }
    return Unmatched;
}

using Relief = std::array<std::array<QImage,4>,2>;

inline Relief load(const QImage &sheet)
{
    Relief surfaces;
    if (sheet.size() != QSize(96,48)) return surfaces;

    // Crop into the middle of the Wii blocks. The DS supplies mortar,
    // carved lines and bevels. The cropped face contributes stone grain.
    for (int row=0; row<2; ++row) for (int phase=0; phase<4; ++phase) {
        constexpr int width=16, height=10;
        const QImage face = sheet.copy(24*phase+4,24*row+4,width,height);
        QImage grain(width,height,QImage::Format_Grayscale8);
        for (int y=0; y<height; ++y) for (int x=0; x<width; ++x) {
            int sum=0;
            for (int dy=-2; dy<=2; ++dy) for (int dx=-2; dx<=2; ++dx)
                sum+=qGray(face.pixel(std::clamp(x+dx,0,width-1),std::clamp(y+dy,0,height-1)));
            int detail=qGray(face.pixel(x,y))-(sum+12)/25;
            grain.scanLine(y)[x]=128+std::clamp(detail,-18,18);
        }
        surfaces[row][phase]=grain.scaled(64,64,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    }
    return surfaces;
}

inline void paint(QImage &art,const QImage &layers,const QImage &grain,QPoint p,Face face)
{
    for (int y=std::max(0,-p.y()); y<std::min(16,192-p.y()); ++y) {
        const auto *tags=layers.constScanLine(p.y()+y);
        for (int j=0; j<4; ++j) {
            int v=4*y+j;
            auto *out=reinterpret_cast<QRgb*>(art.scanLine(4*p.y()+v));
            const auto *sample=grain.constScanLine(v);
            // Protect the bright pavement lip and its recessed bottom.
            // Full-height stones taper at each native cell boundary.
            int vertical=std::clamp(face==Cap ? std::min(v-5,40-v) : std::min(v,63-v),0,8);
            if (!vertical) continue;
            for (int x=std::max(0,-p.x()); x<std::min(16,256-p.x()); ++x) {
                if (tags[4*(p.x()+x)+3]!=68) continue;
                for (int k=0; k<4; ++k) {
                    int u=4*x+k;
                    QRgb &c=out[4*p.x()+u];
                    int edge=std::min({u,63-u,vertical});
                    // Favor exposed faces and preserve the darkest joints.
                    int light=std::clamp(qGray(c)-36,0,48);
                    int delta=(int(sample[u])-128)*edge*light/384;
                    int low=std::min({qRed(c),qGreen(c),qBlue(c)});
                    int high=std::max({qRed(c),qGreen(c),qBlue(c)});
                    delta=std::clamp(delta,-low,255-high);
                    c=qRgb(qRed(c)+delta,qGreen(c)+delta,qBlue(c)+delta);
                }
            }
        }
    }
}
}
