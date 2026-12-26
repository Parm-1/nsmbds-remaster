#pragma once
#include <QImage>
#include <algorithm>

namespace foliage {
// Quadratic B-spline taps at the four subpixel centers. Each row sums
// to 128. Filter coverage and premultiplied leaf color together so the
// original sky never contributes to the outline of the new ridge.
inline constexpr int taps[4][3]={{49,78,1},{25,102,9},{9,102,25},{1,78,49}};

inline QRgb sample(const QRgb *leaves,QRgb background,int x,int y) {
    int sum=0,r=0,g=0,b=0;
    for(int j=0;j<3;++j) for(int i=0;i<3;++i) {
        auto c=leaves[j*3+i];
        if(!c) continue;
        int w=taps[y][j]*taps[x][i];
        sum+=w;
        r+=w*qRed(c); g+=w*qGreen(c); b+=w*qBlue(c);
    }
    // Narrow the transition while keeping single-pixel tips rounded.
    if(sum<=4096) return background;
    float t=std::min(1.f,(sum-4096)/8192.f);
    float a=t*t*(3-2*t);
    auto channel=[&](int value,int base){return qRound(base+a*(float(value)/sum-base));};
    return qRgb(channel(r,qRed(background)),channel(g,qGreen(background)),channel(b,qBlue(background)));
}

inline void paint(QImage &art,const QImage &layers,const QImage &near,const QImage &far,
                  const QImage &ridge,int shift) {
    // Only BG3 leaves cross BG1 here. Recover the full contour before
    // clipping against the sprites, stairs and pipes in the visible scene.
    constexpr int first=96,last=136;
    QRgb field[last-first+2][258];
    for(int j=0;j<last-first+2;++j) {
        int y=first+j-1;
        auto n=reinterpret_cast<const QRgb*>(near.constScanLine(y));
        auto f=reinterpret_cast<const QRgb*>(far.constScanLine(y));
        auto row=field[j];
        for(int x=0;x<256;++x) row[x+1]=n[x]==f[x]?0:n[x];
        row[0]=row[1]; row[257]=row[256];
    }
    for(int y=first;y<last;++y) {
        auto tags=layers.constScanLine(y);
        auto column=[&](int i){
            int j=y-first;
            return int(field[j][i]!=0)+int(field[j+1][i]!=0)+int(field[j+2][i]!=0);
        };
        int left=column(0),center=column(1);
        for(int x=0;x<256;++x) {
            int right=column(x+2),count=left+center+right;
            left=center; center=right;
            int tag=tags[4*x+3];
            if(!count || count==9 || (tag!=66 && tag!=72)) continue;
            QRgb leaves[9];
            for(int j=0;j<3;++j) std::copy_n(&field[y-first+j][x],3,leaves+3*j);
            for(int j=0;j<4;++j) {
                auto dst=reinterpret_cast<QRgb*>(art.scanLine(y*4+j))+x*4;
                auto back=reinterpret_cast<const QRgb*>(ridge.constScanLine((y-72)*4+j))+((x+shift)&255)*4;
                for(int i=0;i<4;++i) dst[i]=sample(leaves,back[i],i,j);
            }
        }
    }
}
}
