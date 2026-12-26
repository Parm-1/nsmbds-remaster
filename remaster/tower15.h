#pragma once
#include "foreground_tile.h"
#include <QImage>
#include <QPoint>
#include <QList>
#include <algorithm>
#include <cstdint>

// Keep the joint pattern and pigment of the cartridge. Use
// luminance relief from the two Wii carved panels in world coordinates.
class TowerStone {
    struct Cell { QPoint world; int panel; int tx=0,ty=0; };
    QList<Cell> cells;
    enum Panel { ArenaWall=4, ArenaLedge, ArenaFloor, ArenaBase, PanelCount };
    QImage relief[PanelCount];

    // Fit the Wii relief to the cartridge joints once at pack load. Center
    // each carving at neutral gray so a repeated stone adds no color cast.
    static QImage carving(const QImage &source,int width,int height) {
        auto face=source.scaled(width,height,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        int sum=0;
        for(int y=0;y<height;++y) for(int x=0;x<width;++x)
            sum+=qRed(face.pixel(x,y));
        const int mean=(sum+width*height/2)/(width*height);
        for(int y=0;y<height;++y) for(int x=0;x<width;++x) {
            int c=128+qRed(face.pixel(x,y))-mean;
            face.setPixel(x,y,qRgb(c,c,c));
        }
        return face;
    }
    void bakeArena(const QImage &panel) {
        // Left and right walls share a 20 + 12 pixel repeat, offset by
        // three DS rows. Bake the wrap so a clipped half keeps its phase.
        auto tall=carving(panel,64,80),shortFace=carving(panel,64,48);
        auto &wall=relief[ArenaWall];
        wall=QImage(64,140,QImage::Format_RGB32);
        for(int y=0;y<140;++y) {
            int row=y%128;
            for(int x=0;x<64;++x)
                wall.setPixel(x,y,row<80?tall.pixel(x,row):shortFace.pixel(x,row-80));
        }
        auto slab=[&](int width,int height) {
            QImage out(width,64,QImage::Format_RGB32);
            out.fill(qRgb(128,128,128));
            auto face=carving(panel,width,height);
            for(int y=0;y<height;++y) for(int x=0;x<width;++x)
                out.setPixel(x,y,face.pixel(x,y));
            return out;
        };
        relief[ArenaLedge]=slab(64,44);
        relief[ArenaFloor]=slab(64,36);
        relief[ArenaBase]=slab(128,52);
    }
    QImage jewel[2];
    bool sampled=false;

    void sampleLedge(const uint8_t *vram,unsigned mask,unsigned base,const uint16_t *palette) {
        // The ledge alternates 8- and 7-pixel-high faces. Pad them
        // independently so interpolation cannot pull in a neighboring tile.
        for(int side=0;side<2;side++) {
            QImage face(8,8,QImage::Format_RGB32);
            int last=7-side;
            unsigned address=base+64*(side?0x21:1);
            for(int j=0;j<8;j++) for(int i=0;i<8;i++) {
                int v=std::min(j,last);
                int u=(v==0 || v==last)?std::clamp(i,1,6):i;
                auto index=vram[(address+v*8+u)&mask];
                if(!index) { jewel[0]={}; jewel[1]={}; return; }
                unsigned c=palette[index];
                auto expand=[](unsigned value){return (value<<3)|(value>>2);};
                face.setPixel(i,j,qRgb(expand(c&31),expand((c>>5)&31),expand((c>>10)&31)));
            }
            jewel[side]=face.scaled(32,32,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        }
    }
public:
    void load(const QImage &sheet) {
        for(auto &panel:relief) panel={};
        if(sheet.size()!=QSize(144,48)) return;
        QImage result(sheet.size(),QImage::Format_RGB32);
        for(int y=0;y<48;++y) for(int x=0;x<144;++x) {
            int sum=0;
            for(int j=-3;j<=3;++j) for(int i=-3;i<=3;++i)
                sum+=qGray(sheet.pixel((x+i+144)%144,(y+j+48)%48));
            int v=qGray(sheet.pixel(x,y));
            int shade=128+std::clamp((v-sum/49)/2+(v-112)/6,-36,32);
            result.setPixel(x,y,qRgb(shade,shade,shade));
        }
        // Fit a complete carving inside each original DS stone. The small
        // mortar groups do not have a continuous face and keep their DS art.
        auto panel=result.copy(72,0,72,48);
        auto smooth=[](QImage i,int w,int h) {
            return i.scaled(w,h,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
        };
        relief[0]=smooth(result.copy(0,0,72,48),128,128);
        relief[1]=smooth(panel,128,64);
        relief[2]=smooth(panel,64,128);
        relief[3]=smooth(panel,64,64);
        bakeArena(panel);
    }
    void begin() { cells.clear(); sampled=false; }
    // Match the artwork and its joint phase together. The tower entrance
    // has its own legacy tile bank and never dispatches through this table.
    void observeArena(int left,int top,const uint16_t (&ids)[4],ForegroundRow &row) {
        if(relief[ArenaWall].isNull() || ids[0]<0x31c2 || ids[0]>0x3248 ||
           ids[1]!=(ids[0]^1) || ids[2]!=ids[0]+32 || ids[3]!=ids[1]+32) return;
        struct Face { uint16_t id; uint64_t pixels; Panel panel; int x,y; };
        static constexpr Face faces[] = {
            {0x3246,0xd471b79ec139e478ULL,ArenaWall,0,12},
            {0x3206,0xe7fcc9ccb3bce6f5ULL,ArenaWall,0,76},
            {0x3208,0x9a9c7a993425aa49ULL,ArenaWall,0,0},
            {0x3248,0x27417a120b8948ceULL,ArenaWall,0,64},
            {0x3200,0xf150131c5b31fc45ULL,ArenaLedge,0,0},
            {0x3202,0x1958883b406f9f5fULL,ArenaLedge,0,0},
            {0x3204,0x7cbb0b8c12c9fab9ULL,ArenaLedge,0,0},
            {0x31c6,0x6f9ce511e5a278feULL,ArenaFloor,0,0},
            {0x31c2,0xd45045914b31cef5ULL,ArenaBase,0,0},
            {0x31c4,0x453597486d623bfdULL,ArenaBase,64,0}
        };
        for(const auto &face:faces)
            if(ids[0]==face.id && row.signature(ids)==face.pixels) {
                cells.append({{left,top},face.panel,face.x,face.y});
                return;
            }
    }
    void observe(int left,int top,const uint16_t (&ids)[4],const uint8_t *vram,
                 unsigned mask,unsigned base,const uint16_t *palette) {
        if(ids[0]==1 && ids[1]==0x21 && !ids[2] && !ids[3]) {
            if(!sampled) { sampleLedge(vram,mask,base,palette); sampled=true; }
            if(!jewel[0].isNull()) cells.append({{left,top},-1});
            return;
        }
        if(relief[0].isNull() || ids[1]!=(ids[0]^1) || ids[2]!=ids[0]+32 || ids[3]!=ids[1]+32) return;
        const auto id=ids[0];
        const QPoint origin(left,top);
        switch(id) {
        case 0x20c8: case 0x20ca: case 0x2108: case 0x210a:
            cells.append({origin,0,(id&2)?64:0,id>=0x2100?64:0}); break;
        case 0x20c4: case 0x20c6: case 0x2182: case 0x2184:
            cells.append({origin,1,(id==0x20c6 || id==0x2184)?64:0}); break;
        case 0x20c0: case 0x2100: case 0x2180: case 0x21c0:
            cells.append({origin,2,0,(id==0x2100 || id==0x21c0)?64:0}); break;
        case 0x2140: case 0x2541:
            cells.append({origin,3}); break;
        }
    }
    void paint(QImage &art,const QImage &layers,QPoint camera) const {
        for(const auto &cell:cells) {
            auto p=cell.world-camera;
            bool ledge=cell.panel<0;
            for(int j=std::max(0,-p.y());j<std::min(ledge?8:16,192-p.y());j++) {
                auto tags=layers.constScanLine(p.y()+j);
                for(int k=0;k<4;k++) {
                    auto dst=reinterpret_cast<QRgb*>(art.scanLine(4*(p.y()+j)+k));
                    auto src=ledge?nullptr:reinterpret_cast<const QRgb*>(
                        relief[cell.panel].constScanLine(cell.ty+4*j+k));
                    for(int i=std::max(0,-p.x());i<std::min(16,256-p.x());i++) {
                        if(tags[(p.x()+i)*4+3]!=68) continue;
                        for(int u=0;u<4;u++) {
                            auto &d=dst[4*(p.x()+i)+u];
                            if(ledge) {
                                auto c=jewel[i/8].pixel(4*(i&7)+u,4*j+k);
                                d=qRgb((qRed(d)+3*qRed(c))/4,(qGreen(d)+3*qGreen(c))/4,
                                       (qBlue(d)+3*qBlue(c))/4);
                            } else {
                                int shade=qRed(src[cell.tx+4*i+u])-128;
                                int offset=cell.panel>=ArenaWall ? shade :
                                    shade*std::clamp(qGray(d)-50,0,80)/112;
                                auto add=[offset](int v){return std::clamp(v+offset,0,255);};
                                d=qRgb(add(qRed(d)),add(qGreen(d)),add(qBlue(d)));
                            }
                        }
                    }
                }
            }
        }
    }
};
