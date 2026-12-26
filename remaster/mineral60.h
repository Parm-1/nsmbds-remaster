#pragma once
#include <QImage>
#include <QList>
#include <QPoint>
#include <algorithm>
#include <array>

namespace mineral60 {
// The native blue shale turns neutral well before the pale limestone lip.
// Index by the undetailed diffuse level so Wii grain changes brightness
// without flickering between the cool and warm parts of the ramp.
inline constexpr auto stonePalette=[] {
    struct Stop { int level,r,g,b; };
    constexpr Stop stops[]={
        {0,0,0,0},{65,48,63,89},{81,66,80,97},{105,103,106,106},
        {130,134,134,120},{162,170,169,138},{211,217,215,189},
        {251,240,240,234},{255,244,244,239}
    };
    std::array<std::array<int,3>,256> ramp{};
    for(int i=0,j=1;i<256;++i) {
        while(i>stops[j].level) ++j;
        auto a=stops[j-1],b=stops[j];
        int span=b.level-a.level, t=i-a.level;
        auto lerp=[=](int x,int y){ return ((span-t)*x+t*y+span/2)/span; };
        ramp[i]={lerp(a.r,b.r),lerp(a.g,b.g),lerp(a.b,b.b)};
    }
    return ramp;
}();

// A single continuous stone material, from the light-catching mineral seam
// through its broken facets and into the blue matrix beneath it.
inline void paint(QImage &art,const QImage &layers,const QImage &field,
                  const QList<QPoint> &rocks,QPoint camera,QImage *display=nullptr) {
    if(rocks.isEmpty() || field.isNull()) return;
    constexpr int stride=258;
    std::array<unsigned char,stride*194> light{};
    for(auto origin:rocks) {
        const QPoint p=origin-camera;
        for(int y=std::max(0,p.y());y<std::min(192,p.y()+16);++y) {
            const auto src=layers.constScanLine(y);
            for(int x=std::max(0,p.x());x<std::min(256,p.x()+16);++x) {
                const auto c=src+4*x;
                if(c[3]==68) light[(y+1)*stride+x+1]=c[1];
            }
        }
    }
    // Mark only confirmed rock on the temporary cave plane. Interior
    // texels can skip the contour pass. The DS layer map stays intact.
    if(display && display->size()==layers.size()) {
        for(int y=0;y<192;y++) {
            auto *row=display->scanLine(y);
            for(int x=0;x<256;x++) {
                const int i=(y+1)*stride+x+1;
                if(!light[i]) continue;
                bool rim=false;
                for(int dy=-1;dy<=1;dy++) for(int dx=-1;dx<=1;dx++)
                    if(!light[i+dy*stride+dx]) rim=true;
                row[4*x+3]=rim?253:252;
            }
        }
    }
    // A normalized local light field lets the rim shade the wall below it.
    // Never borrow blue from a brick or light from an actor or the gallery.
    auto soft=light;
    for(int y=1;y<=192;++y) for(int x=1;x<=256;++x) {
        int i=y*stride+x;
        if(!light[i]) continue;
        int sum=0,weight=0;
        for(int j=-1;j<=1;++j) for(int k=-1;k<=1;++k) {
            int value=light[i+j*stride+k];
            if(value) {
                int w=(k?1:2)*(j?1:2);
                sum+=value*w;
                weight+=w;
            }
        }
        soft[i]=(sum+weight/2)/weight;
    }
    for(int y=0;y<768;++y) {
        auto pixels=reinterpret_cast<QRgb*>(art.scanLine(y));
        const auto texture=field.constScanLine((camera.y()*4+y)&511);
        const int iy=(y/4+1)*stride+1;
        int offY=y%4<2?-stride:stride;
        int fy=(y%4==0||y%4==3)?3:1;
        for(int x=0;x<256;++x) {
            int i=iy+x;
            if(!light[i]) continue;
            for(int j=0;j<4;++j) {
                int sx=4*x+j, offX=j<2?-1:1, fx=(j==0||j==3)?3:1;
                const int center=soft[i];
                auto tap=[&](int o){return soft[i+o]?int(soft[i+o]):center;};
                int a=(8-fx)*center+fx*tap(offX);
                int b=(8-fx)*tap(offY)+fx*tap(offY+offX);
                int diffuse=((8-fy)*a+fy*b+32)/64;
                QRgb c=pixels[sx];
                int grain=int(texture[(4*camera.x()+sx)&255])-128;
                int g=qGreen(c);
                // Compress the white plateau, retain a warm high edge and
                // carry the same rock facets uninterrupted across the join.
                int value=(g*7+diffuse+4)/8;
                int exposure=std::clamp(value-65,0,186);
                int detail=grain*(106+std::min(52,exposure))/200;
                const auto &tone=stonePalette[value];
                auto channel=[&](int i){return std::clamp(tone[i]+detail,0,255);};
                pixels[sx]=qRgb(channel(0),channel(1),channel(2));
            }
        }
    }
}
}
