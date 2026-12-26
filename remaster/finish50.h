#pragma once
#include <QPainter>
#include <QRegion>
#include <algorithm>
#include <cmath>

namespace finish50 {
// Coordinates are in the original foreground plane, relative to the pole
// centre and the turf line. Bake once, with extra resolution for the zoom.
inline QImage materials() {
    QImage sheet(272*8,160*8,QImage::Format_ARGB32_Premultiplied);
    sheet.fill(Qt::transparent);
    QPainter p(&sheet);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(8,8);
    p.translate(16,160);
    p.setPen(Qt::NoPen);
    auto fill=[&](QRectF r,QBrush brush,double radius=0.) {
        p.setBrush(brush);
        p.drawRoundedRect(r,radius,radius);
    };
    auto cylinder=[&](double w,double top,double h,QColor dark,QColor mid,QColor light) {
        QLinearGradient g(-w,0,w,0);
        g.setStops({{0,dark},{.14,mid},{.46,light},{.54,light},{.86,mid},{1,dark}});
        fill({-w,top,w*2,h},g,.64);
    };
    cylinder(13,-9,9,QColor(100,36,8),QColor(190,86,26),QColor(254,191,100));
    QLinearGradient shade(0,-8,0,0);
    shade.setStops({{0,QColor(68,17,3,205)},{.42,Qt::transparent},{.75,Qt::transparent},{1,QColor(82,32,4,88)}});
    fill({-13,-8,26,8},shade);
    cylinder(15,-16,8.3,QColor(99,36,11),QColor(188,84,24),QColor(255,200,104));
    for(double x:{-11.8,-7.,5.,9.8}) {
        fill({x-.2,-16,2.35,4.9},QColor(255,194,91,150),.3);
        fill({x,-16,2,4.5},QColor(96,32,6,191),.3);
    }
    fill({-15,-9.2,30,1.35},QColor(83,21,6,122),.48);
    fill({-2.5,-16,5,4.7},QColor(118,53,24,163),.75);
    QLinearGradient chrome(-2,0,2,0);
    chrome.setStops({{0,QColor(123,129,211)},{.25,QColor(229,237,255)},{.39,Qt::white},
                     {.64,QColor(181,185,242)},{.88,QColor(78,80,184)},{1,QColor(61,56,144)}});
    fill({-2,-156,4,144},chrome,.45);
    fill({-2,-15.9,4,3.9},QColor(37,35,98,84),.48);
    QRadialGradient bead(0,-156,4.08,-1.45,-157.6);
    bead.setStops({{0,Qt::white},{.14,QColor(206,255,186)},{.4,QColor(92,255,13)},
                   {.65,QColor(0,233,0)},{.9,QColor(0,147,10)},{1,QColor(0,84,22)}});
    p.setBrush(bead);
    p.drawEllipse(QPointF(0,-156),4,4);

    // Retain the asymmetric entrance, staggered courses, deep embrasures
    // and different radii of the two original projecting cornices.
    p.translate(192,-96);
    auto wall=[&](double w,double y,double h,QColor color) {
        fill({-w,y,2*w,h},color);
    };
    auto stone=[&](double l,double r,double y,double h,int tint=0) {
        QRectF face(l+.12,y+.12,r-l-.24,h-.24);
        QLinearGradient g(0,y,0,y+h);
        g.setStops({{0,QColor(249,197,106)},{.11,QColor(221+tint,144+tint,69)},
                    {.42,QColor(203+tint,117+tint,51)},{.82,QColor(201+tint,114+tint,48)},
                    {1,QColor(238,159,73)}});
        fill(face,g,.89);
        fill({l+.35,y+.45,.68,h-1},QColor(255,225,146,79),.31);
        fill({r-.92,y+.43,.72,h-.75},QColor(82,32,11,84),.33);
        fill({l+.45,y+h-.85,r-l-.9,.64},QColor(89,38,17,91),.3);
    };
    auto band=[&](double w,double y,double h) {
        QLinearGradient wrap(-w,0,w,0);
        wrap.setStops({{0,QColor(29,19,13,208)},{.11,QColor(52,29,18,126)},
                       {.26,QColor(75,39,21,46)},{.45,Qt::transparent},
                       {.66,QColor(97,41,15,12)},{.89,QColor(55,34,18,124)},
                       {1,QColor(29,19,13,199)}});
        fill({-w,y,2*w,h},wrap);
    };
    auto ledge=[&](double w,double y,double h,double joint) {
        wall(w,y,h,QColor(99,57,24));
        stone(-w,-joint,y,h-1.4,-4);
        stone(-joint,joint,y,h-1.4,4);
        stone(joint,w,y,h-1.4,-3);
        band(w,y,h);
        QLinearGradient shadow(0,y+h,0,y+h+5);
        shadow.setColorAt(0,QColor(50,14,8,194));
        shadow.setColorAt(1,Qt::transparent);
        fill({-w+4,y+h,2*w-8,5},shadow);
    };
    wall(45,49,47,QColor(92,55,25));
    for(int i=-2;i<2;++i) {
        double x=i*32.;
        stone(std::max(-44.,x),std::min(44.,x+32),50,10,-12);
    }
    stone(-45,-32,60,22);
    stone(-32,-21,60,11,-10);
    stone(-32,-21,71,25,-5);
    stone(-45,-32,82,14,-8);
    stone(0,15,60,10);
    stone(0,15,70,26,8);
    stone(15,44,60,22,6);
    stone(15,45,82,14,-8);
    fill({-25,60,25,36},QColor(24,32,32),.5);
    fill({-25,60,4,36},QColor(67,48,26));
    band(45,49,47);
    wall(32,20,19,QColor(94,64,30));
    stone(-32,0,20,8,-7); stone(0,32,20,8,-6);
    for(int i:{-32,-12,5,23}) stone(i,i+9,28,11,5);
    for(int i:{-20,0,20}) fill({i-4.,29,8,10},QColor(24,32,32),.45);
    band(32,20,19);
    ledge(48,39,11,18);
    wall(39,1,9,QColor(86,73,39));
    for(int i:{-39,-31,-14,3,23,33}) {
        double w=(i==-14 || i==3)?11:7;
        stone(i,std::min(39.,i+w),0,10);
    }
    fill({-1,1,2,9},QColor(42,34,24));
    band(39,0,10);
    ledge(39,10,10,14);
    p.end();
    // Match the DS means across the visible stone and copper separately.
    // Fade the correction out on neutral recesses and chrome. Apply it
    // once in straight RGB so the antialiased border stays premultiplied.
    for(int j=0;j<sheet.height();++j) {
        auto row=reinterpret_cast<QRgb*>(sheet.scanLine(j));
        for(int i=0;i<sheet.width();++i) {
            if(!qAlpha(row[i])) continue;
            const bool base=i<32*8;
            if(base && j<144*8) continue;
            const QRgb c=qUnpremultiply(row[i]);
            const int warm=std::clamp(qRed(c)-qBlue(c),0,45);
            if(!warm) continue;
            auto shift=[&](int v,int amount){
                return std::clamp(v+qRound(warm*amount/45.),0,255);
            };
            row[i]=qPremultiply(qRgba(shift(qRed(c),base?16:3),shift(qGreen(c),base?4:11),
                                      shift(qBlue(c),base?-6:9),qAlpha(c)));
        }
    }
    return sheet;
}

// Each finish has its own BG2 origin and VRAM allocation. Keep the
// texture and palette paired, even where the tower crosses a page bank.
struct TileRun {
    unsigned texture, palette, count;
    bool contains(unsigned tex,unsigned pal) const {
        const unsigned delta=texture-tex;
        return delta<count*32 && delta%32==0 && pal==palette-11*(delta/32);
    }
};
struct Finish {
    int pole,ground,capRow;
    TileRun masonry[3];
    bool tile(unsigned tex,unsigned pal) const {
        for(auto run:masonry) if(run.contains(tex,pal)) return true;
        return false;
    }
};
inline const Finish *lookup(int area) {
    static constexpr Finish plains{4032,480,16,{
        {0x309014a0,0xb22,12},{0x30906096,0xb85,5},{0x30901520,0xb4e,4}}};
    static constexpr Finish exit{528,240,16,{
        {0x309014c0,0xb26,12},{0x309060b6,0xb89,6},{0x30901540,0xb52,4}}};
    static constexpr Finish heights{3984,992,20,{
        {0x30900f20,0xa51,12},{0x30906006,0xab4,1},{0x30901020,0xaa9,8}}};
    switch(area) {
    case 1: return &plains;
    case 5: return &exit;
    case 7: return &heights;
    default: return nullptr;
    }
}

// A second copy of the masonry is drawn on quads in front of BG2.
// Match both VRAM allocations and keep all other polygon coverage,
// including the flag, actors, transitions and their filtered edges.
class Facade {
    QRegion pending,visible;
    QVector<QRect> blockers;
    int area=0;
public:
    void observe(unsigned tex,unsigned pal,unsigned attr,int l,int t,int r,int b) {
        const auto *finish=lookup(area);
        if(!finish || l>=r || t>=b) return;
        QRect box(l,t,r-l,b-t);
        if(attr==0x001f0080 && finish->tile(tex,pal)) pending+=box.adjusted(-1,-1,1,1);
        // The rising castle pennant is behind these quads. Once it
        // emerges above the roof it has no BG2 masonry tag, so the
        // original fabric and mast remain visible there.
        else if(!(tex==0x311f7b20 && pal==0xd81 && attr==0x001f0081))
            blockers.append(box.adjusted(-2,-2,2,2));
    }
    void begin(int next) {
        // Like the pipe pass, polygon observations precede their scanout.
        visible=area==next ? pending : QRegion();
        pending={};
        area=next;
        if(!visible.isEmpty())
            for(const auto &box:blockers) if(visible.intersects(box)) visible-=box;
        blockers.clear();
    }
    bool contains(int x,int y) const { return visible.contains(QPoint(x,y)); }
};

inline bool poleVisible(const QImage &layers,const Finish &finish,int rx,int ry,int stride) {
    if(stride<=0) return false;
    const int cx=finish.pole*256-rx;
    const int ground=finish.ground*256-ry;
    if(cx<0 || cx>271*stride || ground<0 || ground>192*stride) return false;
    // Require the actual four-colour pole in the current BG2 stack. The
    // projected bounds alone are insufficient during wipes or room changes.
    int matches=0;
    for(int y=10;y<160;y+=7) {
        const auto row=layers.constScanLine(y);
        for(int x=std::max(0,cx/stride-4);x<std::min(256,cx/stride+5);++x) {
            const auto c=row+4*x;
            if(c[3]==68 && c[0]==81 && c[1]==81 && c[2]==186) ++matches;
        }
    }
    if(matches<6) return false;
    return true;
}

// The original 8x8 ball clips the round material and shows through its
// transparent corners. Only open the sky behind a verified, unobstructed
// finish. Both painters consume this rectangle in 4x scene coordinates.
inline QRect cap(const QImage &layers,int area,int rx,int ry,int stride) {
    const auto *finish=lookup(area);
    if(!finish || stride!=256 || (rx%256) || (ry%256) ||
       !poleVisible(layers,*finish,rx,ry,stride)) return {};
    const int left=finish->pole-rx/256-4;
    const int top=finish->ground-ry/256-160;
    if(left<0 || left>248 || top!=finish->capRow) return {};
    constexpr int inset[]={2,1,0,0,0,0,1,2};
    for(int y=0;y<8;++y) {
        auto row=layers.constScanLine(top+y)+4*left;
        for(int x=0;x<8;++x) {
            auto c=row+4*x;
            if(x<inset[y] || x>=8-inset[y]) {
                if((c[3]!=66 && c[3]!=72) || c[2]!=251) return {};
            } else if(c[3]!=68 || c[1]<138 || c[1]<c[0] || c[1]<c[2]) return {};
        }
    }
    return QRect(left*4,top*4,32,32);
}

inline void paint(QImage &art,const QImage &layers,int area,int rx,int ry,int stride,
                  const Facade &facade,QImage &reference,const QRect &capSky={}) {
    const auto *finish=lookup(area);
    if(!finish || !poleVisible(layers,*finish,rx,ry,stride)) return;
    const int cx=finish->pole*256-rx;
    const int ground=finish->ground*256-ry;
    const double scale=256./stride;
    const double x=cx/double(stride), y=ground/double(stride);
    QRegion visible(capSky);
    for(int j=0;j<std::min(192,int(std::ceil(y)));++j) {
        const auto row=layers.constScanLine(j);
        auto ref=reference.scanLine(j);
        int start=-1;
        for(int i=0;i<=256;++i) {
            const bool keep=i<256 && row[4*i+3]==68 &&
                (std::abs(i-x)<=16*scale || i>=x+143*scale);
            if(keep && i>=x+144*scale && ref[4*i+3]==255 && facade.contains(i,j))
                ref[4*i+3]=176;
            if(keep && start<0) start=i;
            if(!keep && start>=0) {
                visible+=QRect(4*start,4*j,4*(i-start),4);
                start=-1;
            }
        }
    }
    if(visible.isEmpty()) return;
    static const QImage sheet=materials();
    QPainter p(&art);
    p.setClipRegion(visible);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(4*(x-16*scale),4*(y-160*scale),1088*scale,640*scale),sheet);
}
}
