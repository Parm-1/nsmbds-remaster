#pragma once
#include <QImage>
#include <QList>
#include <QPoint>
#include <algorithm>
#include <cmath>
#include <cstdint>

// BG2 floor and wall hazards. These never enter the 3D column renderer.
class TowerPoints {
    struct Cell { QPoint world; int side; };
    QList<Cell> cells;
    QImage faces[4];
    static int sideOf(uint64_t hash) {
        // RegionalTerrain hashes all 256 oriented palette values and coverage.
        switch(hash) {
        case 0xb0e0dc108b1f7bddULL: return 0;
        case 0x773176885665ab9dULL: return 1;
        case 0x2ef89b74b88757f1ULL: return 2;
        case 0xb517686340fb56d1ULL: return 3;
        default: return -1;
        }
    }
    static float inset(int side,float x,float y,float &depth,float &across) {
        float along=side<2?y:x;
        depth=(side&1)?16.f-along:along;
        across=std::fmod((side<2?x:y)+7.5f,8.f)-4.f;
        // The wall version has an eight-pixel mount and a shorter blade.
        float r=side<2?(depth+1.f)/3.f:(depth+.6f)*.68f;
        return std::min(r,4.f)-std::abs(across);
    }
    static QImage face(const QImage &sheet,int side) {
        // The material identity fixes the DS outline and brightest metal.
        // Read Wii luminance in premultiplied space before unpremultiplying.
        QImage out(64,64,QImage::Format_ARGB32_Premultiplied);
        out.fill(0);
        const int height=side<2?24:12;
        auto sample=[&](int x,int y) {
            return sheet.pixel(12*side+std::clamp(x,0,11),std::clamp(y,0,height-1));
        };
        for(int y=0;y<64;++y) for(int x=0;x<64;++x) {
            float d,a;
            float edge=inset(side,(x+.5f)/4,(y+.5f)/4,d,a);
            if(edge<-.25f || (side>=2 && d>=8.f)) continue;
            float t=d/(side<2?16.f:8.f);
            // Follow the centerline of each Wii tooth, narrowing the light
            // near the tip so the source alpha staircase cannot print through.
            float lateral=5.5f+a/(side<2?(d+1.f)/3.f:(d+.6f)*.68f)
                                    *(1.f+4.4f*t);
            float u=side<2 ? lateral : 1.f+(side==2?t:1.f-t)*9.f;
            float v=side<2 ? 1.f+(side==0?t:1-t)*21.f : lateral;
            int i=int(std::floor(u)),j=int(std::floor(v));
            float g=0,alpha=0;
            for(int b=0;b<2;b++) for(int k=0;k<2;k++) {
                auto c=sample(i+k,j+b);
                float w=(k?u-i:1-u+i)*(b?v-j:1-v+j);
                g+=w*qGreen(c);
                alpha+=w*qAlpha(c);
            }
            float light=std::clamp((g/std::max(1.f,alpha)-.25f)*1.35f,0.f,1.f);
            float rim=std::clamp((edge-.18f)*.95f,0.f,1.f);
            light*=rim*rim*(3.f-2.f*rim)*std::clamp((1-t)*9.f,0.f,1.f);
            int coverage=int(255*std::clamp(.5f+edge*3.f,0.f,1.f)+.5f);
            out.setPixel(x,y,qPremultiply(qRgba(int(56+187*light),int(81+170*light),
                                                 int(89+162*light),coverage)));
        }
        return out;
    }
public:
    void load(const QImage &sheet) {
        for(int s=0;s<4;s++) faces[s]=sheet.size()==QSize(48,24)?face(sheet,s):QImage{};
    }
    void begin() { cells.clear(); }
    void observe(int x,int y,uint64_t hash) {
        int side=sideOf(hash);
        if(side>=0 && !faces[side].isNull()) cells.append({{x,y},side});
    }
    void paint(QImage &art,const QImage &layers,const QImage &under,QPoint camera) const {
        for(auto cell:cells) {
            auto p=cell.world-camera;
            const auto &tile=faces[cell.side];
            for(int j=std::max(0,-p.y());j<std::min(16,192-p.y());++j)
            for(int i=std::max(0,-p.x());i<std::min(16,256-p.x());++i) {
                int x=p.x()+i,y=p.y()+j;
                float d,a;
                float edge=inset(cell.side,i+.5f,j+.5f,d,a);
                if(edge< -1.05f || (cell.side>=2 && d>=8.f)) continue;
                auto tag=layers.constScanLine(y)[4*x+3];
                // The backdrop callback records the plane immediately below
                // BG2. Preserve actors, effects and unrelated visible layers.
                if(edge>=0 ? tag!=68 : (tag!=66 && tag!=72)) continue;
                if(edge>=0) {
                    const auto *c=layers.constScanLine(y)+4*x;
                    // Reject covered or color-modified BG2 samples. Both shapes
                    // share the same metal palette, except the extra floor shade.
                    switch((c[0]<<16)|(c[1]<<8)|c[2]) {
                    case 0x385159: case 0x617982: case 0x79929a:
                    case 0x92aaaa: case 0xa2bac3: case 0xcbdbe3:
                    case 0xf3fbfb: break;
                    default: continue;
                    }
                }
                QRgb bg=under.pixel(x,y);
                for(int v=0;v<4;++v) {
                    auto dst=reinterpret_cast<QRgb*>(art.scanLine(4*y+v))+4*x;
                    auto src=reinterpret_cast<const QRgb*>(tile.constScanLine(4*j+v))+4*i;
                    for(int u=0;u<4;++u) {
                        int mix=255-qAlpha(src[u]);
                        // Use the same pre-BG2 sample on both sides of the edge.
                        // The scaled tile has already bled into transparent pixels.
                        auto back=bg;
                        dst[u]=qRgb(qRed(src[u])+mix*qRed(back)/255,
                                    qGreen(src[u])+mix*qGreen(back)/255,
                                    qBlue(src[u])+mix*qBlue(back)/255);
                    }
                }
            }
        }
    }
};
