#pragma once
#include <QImage>
#include <algorithm>
#include <array>

// A01_1 daytime panorama after BG3, before the interactive BG2 tiles.
// The blue channel separates the three warm hill palettes. The pale
// distant ridge sits behind all three and scrolls at a different rate.
namespace hills43 {
inline int band(QRgb c) {
    if(!qAlpha(c)) return 0;
    const int b=qBlue(c),r=qRed(c);
    if(b==251) return 0;
    if(r<162) return -1;
    if(b>=211) return 1;
    if(b>=154 && b<=162) return 2;
    if(b>=113 && b<=130) return 3;
    if(b>=16 && b<=48) return 4;
    return -1;
}

struct Sample {
    float area=0,weight=0,r=0,g=0,b=0;
    void add(QRgb c,float w) {
        weight+=w;
        r+=qRed(c)*w; g+=qGreen(c)*w; b+=qBlue(c)*w;
    }
};

inline void paint(QImage &art,const QImage &plane,bool transparentSky) {
    // Reconstruct one complete plate. The following fractional sampling
    // pass may need a neighbor currently hidden by a block or sprite.
    constexpr int first=94,last=144;
    const int width=plane.width();
    using Row=std::array<signed char,256>;
    std::array<Row,last-first+7> bands;
    for(int y=first-3;y<=last+3;++y) {
        const auto row=reinterpret_cast<const QRgb*>(plane.constScanLine(y));
        for(int x=0;x<width;++x)
            bands[y-first+3][x]=band(row[x]);
    }
    // Adjacent pixels share the same corner integrals, including
    // along the vertical seams between two native scanlines.
    struct Corner {
        int line=-1;
        Sample colors[5];
    };
    Corner cache[2][257];
    auto resolve=[&](int x,int y) -> const Sample* {
        Corner &entry=cache[y&1][x];
        if(entry.line==y) return entry.colors;
        entry.line=y;
        for(auto &c:entry.colors) c={};
        for(int j=-3;j<3;++j) {
            const auto src=reinterpret_cast<const QRgb*>(plane.constScanLine(y+j));
            for(int i=-3;i<3;++i) {
                const int xx=std::clamp(x+i,0,width-1);
                const int id=bands[y+j-first+3][xx];
                if(id<0) continue;
                const float dx=i+.5f,dy=j+.5f;
                const float d=dx*dx+dy*dy;
                auto &s=entry.colors[id];
                const float w=std::max(0.f,12.f-d);
                s.area+=w*w;
                if(d<4) s.add(src[xx],(4-d)*(4-d));
            }
        }
        return entry.colors;
    };
    for(int y=first;y<=last;++y) {
        const int row=y-first+3;
        for(int x=0;x<width;++x) {
            int center=bands[row][x];
            if(center<0) continue;
            int mask=0;
            for(int j=-1;j<=1;++j)
                for(int i=std::max(0,x-1);i<=std::min(width-1,x+1);++i)
                    mask|=1<<(1+bands[row+j][i]);
            if((mask&1) || mask==(2<<center)) continue;
            // Integrate at the four corners of this pixel. Interpolating
            // coverage before thresholding keeps a one-pixel antialias ramp.
            const Sample *corner[2][2]={{resolve(x,y),resolve(x+1,y)},
                                         {resolve(x,y+1),resolve(x+1,y+1)}};
            int ids[5],count=0;
            for(int k=0;k<5;++k) if(mask&(2<<k)) ids[count++]=k;
            for(int j=0;j<4;++j) {
                auto dst=reinterpret_cast<QRgb*>(art.scanLine(y*4+j))+4*x;
                const float v=(j+.5f)/4;
                for(int i=0;i<4;++i) {
                    const float u=(i+.5f)/4;
                    Sample s[5]{};
                    float peak=0;
                    for(int k=0;k<count;++k) {
                        for(int a=0;a<2;++a) for(int b=0;b<2;++b) {
                            const float f=(a?v:1-v)*(b?u:1-u);
                            const auto &c=corner[a][b][ids[k]];
                            s[k].area+=f*c.area;
                            s[k].weight+=f*c.weight;
                            s[k].r+=f*c.r; s[k].g+=f*c.g; s[k].b+=f*c.b;
                        }
                        peak=std::max(peak,s[k].area);
                    }
                    float sum=0,r=0,g=0,b=0,coverage=0;
                    for(int k=0;k<count;++k) {
                        const auto &c=s[k];
                        if(c.weight==0 || c.area<=peak-115) continue;
                        const float w=c.area-peak+115;
                        sum+=w;
                        if(transparentSky && ids[k]==0) continue;
                        coverage+=w;
                        r+=w*c.r/c.weight; g+=w*c.g/c.weight; b+=w*c.b/c.weight;
                    }
                    if(sum>0) dst[i]=qRgba(qRound(r/sum),qRound(g/sum),qRound(b/sum),qRound(255*coverage/sum));
                }
            }
        }
    }
}
}
