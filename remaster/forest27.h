#pragma once
#include <QImage>
#include <algorithm>
#include <cstring>

namespace forest27 {
inline bool exterior(int area) {
    return area==3111 || area==3131 || area==3141 || area==3151 || area==3161 || area==3171;
}

// BG3 contains the near canopy, spiral bark, hanging vines and flowers.
// Derive a broad relief from the native painting. Sample only this plane,
// including when a foreground object interrupts a leaf or a trunk.
inline void paint(QImage &art,const QImage &layers,QImage &previous,QImage &shade) {
    if (layers.size()!=QSize(256,192) || layers.format()!=QImage::Format_RGBA8888 ||
        art.size()!=QSize(1024,768) || art.format()!=QImage::Format_RGB32) return;
    // A shade row depends only on its nine source rows. Keep the full
    // RGBA bytes, including visibility changes, across camera stops.
    bool dirty[192]{};
    if(shade.isNull()) shade=QImage(256,192,QImage::Format_RGB32);
    if(shade.isNull()) return;
    for(int y=0;y<192;++y) {
        if(previous.isNull() || std::memcmp(previous.constScanLine(y),layers.constScanLine(y),256*4))
            std::fill(dirty+std::max(0,y-4),dirty+std::min(192,y+5),true);
    }
    previous=layers;
    auto src=[&](int x,int y){return layers.constScanLine(y)+4*x;};
    auto luma=[](const uchar *p){return (p[0]+2*p[1]+p[2]+2)/4;};
    // Extend luminance by four texels for the relief taps. Zero marks
    // an occlusion, so store the valid luminances biased by one.
    unsigned short field[200][264];
    for(int y=-4;y<196;++y) {
        auto row=src(0,std::clamp(y,0,191));
        for(int x=-4;x<260;++x) {
            auto p=row+4*std::clamp(x,0,255);
            field[y+4][x+4]=p[3]==72?luma(p)+1:0;
        }
    }
    for(int y=0;y<192;++y) {
        if(!dirty[y]) continue;
        auto dst=reinterpret_cast<QRgb*>(shade.scanLine(y));
        const uchar *rows[]={src(0,std::max(0,y-1)),src(0,y),src(0,std::min(191,y+1))};
        for(int x=0;x<256;++x) {
            auto p=rows[1]+4*x;
            dst[x]=0;
            if(p[3]!=72) continue;
            int r=0,g=0,b=0,n=0;
            for(int j=-1;j<=1;++j) {
                auto row=rows[j+1];
                for(int i=-1;i<=1;++i) {
                    auto q=row+4*std::clamp(x+i,0,255);
                    if(q[3]!=72) continue;
                    int w=(8-7*std::abs(i))*(8-7*std::abs(j));
                    r+=w*q[0];g+=w*q[1];b+=w*q[2];n+=w;
                }
            }
            const int center=(r+g*2+b+2*n)/(4*n);
            int light=0;
            // Slopes facing the upper left catch light. Limit the response
            // at contours so dark gaps stay clear and petals keep their hue.
            for(int j=-4;j<=4;j+=2) {
                const auto row=field[y+j+4]+x+4;
                for(int i=-4;i<=4;i+=2) {
                    if(!i && !j) continue;
                    int q=row[i];
                    light+=q ? std::clamp(center+1-q,-20,20)*(12-i-j) : 0;
                }
            }
            const int gain=std::clamp(light/146,-16,18);
            auto tone=[&](int v){return std::clamp((v+n/2)/n+gain,0,255);};
            dst[x]=qRgb(tone(r),tone(g),tone(b));
        }
    }
    // Keep xBRZ's cutouts against other layers. Blend the smooth shading
    // with its fine detail only inside the forest.
    // One 16-bit lane per channel. The largest weighted sum is
    // 128*255+64, so the channels cannot carry into each other.
    auto unpack=[](quint64 c) {
        return (c&255) | ((c&0xff00)<<8) | ((c&0xff0000)<<16);
    };
    auto mix=[&](QRgb &base,quint64 value) {
        value=(value+64*unpack(base)+0x004000400040ULL)>>7;
        base=0xff000000u | (value&255) | ((value>>8)&0xff00) | ((value>>16)&0xff0000);
    };
    for(int y=1;y<191;++y) {
        auto row=reinterpret_cast<const QRgb*>(shade.constScanLine(y));
        for(int j=0;j<4;++j) {
            auto other=reinterpret_cast<const QRgb*>(shade.constScanLine(y+(j<2?-1:1)));
            auto out=reinterpret_cast<QRgb*>(art.scanLine(4*y+j));
            int v=j==0||j==3?3:1;
            quint64 prev=0;
            for(int x=0;x<256;++x) {
                if(!row[x] || !other[x]) {prev=0; continue;}
                auto current=(8-v)*unpack(row[x])+v*unpack(other[x]);
                if(x && row[x-1] && other[x-1]) {
                    auto dst=out+4*x;
                    if(x>1) {
                        mix(dst[-2],7*prev+current);
                        mix(dst[-1],5*prev+3*current);
                    }
                    if(x<255) {
                        mix(dst[0],3*prev+5*current);
                        mix(dst[1],prev+7*current);
                    }
                }
                prev=current;
            }
        }
    }
}
}
