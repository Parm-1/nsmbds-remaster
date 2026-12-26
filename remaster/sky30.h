#pragma once
#include <QByteArray>
#include <array>
#include <cstring>
#include <QImage>
#include <QPoint>
#include <algorithm>

namespace sky30 {
// Smooth the light ramps independently of the contour scaler. Work in
// screen space across cell boundaries, from the unchanged native plane.
struct Tone { int r,g,b; };
inline void paint(QImage &art,const QImage &layers,QPoint p) {
    Tone field[18][18]{};
    constexpr int kernel[]={1,4,6,4,1};
    for(int j=0;j<18;++j) for(int i=0;i<18;++i) {
        int x=p.x()+i-1,y=p.y()+j-1;
        if(unsigned(x)>=256 || unsigned(y)>=192) continue;
        auto center=layers.constScanLine(y)+4*x;
        if(center[3]!=68) continue;
        int r=0,g=0,b=0,n=0;
        for(int v=-2;v<=2;++v) {
            if(unsigned(y+v)>=192) continue;
            auto row=layers.constScanLine(y+v);
            for(int u=-2;u<=2;++u) {
                if(unsigned(x+u)>=256) continue;
                auto c=row+4*(x+u);
                if(c[3]!=68 || std::abs(c[0]-center[0])>85 ||
                   std::abs(c[1]-center[1])>75 || std::abs(c[2]-center[2])>85) continue;
                int w=kernel[u+2]*kernel[v+2];
                r+=w*c[0]; g+=w*c[1]; b+=w*c[2]; n+=w;
            }
        }
        field[j][i]={(r+n/2)/n,(g+n/2)/n,(b+n/2)/n};
    }
    for(int j=1;j<=16;++j) for(int i=1;i<=16;++i) {
        auto a=field[j][i];
        if(!(a.r|a.g|a.b)) continue;
        auto neighbor=[a](Tone t) {
            return std::abs(a.r-t.r)>80 || std::abs(a.g-t.g)>75 ||
                   std::abs(a.b-t.b)>80 || !(t.r|t.g|t.b) ? a : t;
        };
        for(int v=0;v<4;++v) {
            auto row=reinterpret_cast<QRgb*>(art.scanLine(4*(p.y()+j-1)+v));
            int y=j+(v<2?-1:1),fy=std::abs(2*v-3);
            auto c=neighbor(field[y][i]);
            for(int u=0;u<4;++u) {
                int x=i+(u<2?-1:1),fx=std::abs(2*u-3);
                auto b=neighbor(field[j][x]),d=neighbor(field[y][x]);
                auto &out=row[4*(p.x()+i-1)+u];
                // Preserve xBRZ's subpixel silhouette and spot boundaries.
                int contrast=std::max({std::abs(qRed(out)-a.r),std::abs(qGreen(out)-a.g),
                                       std::abs(qBlue(out)-a.b)});
                int weight=std::clamp(48-contrast,0,28);
                if(!weight) continue;
                auto mix=[=](int base,int A,int B,int C,int D) {
                    int tone=((8-fx)*A+fx*B)*(8-fy)+((8-fx)*C+fx*D)*fy;
                    return (base*64*(32-weight)+weight*tone+1024)/2048;
                };
                out=qRgb(mix(qRed(out),a.r,b.r,c.r,d.r),mix(qGreen(out),a.g,b.g,c.g,d.g),
                         mix(qBlue(out),a.b,b.b,c.b,d.b));
            }
        }
    }
}

// Match both input planes, including the native support required by the
// chosen filter. The cache key also distinguishes each rock texture phase.
// The world position chooses a slot. Only exact input equality permits reuse.
class Cache {
    struct Entry { QByteArray native,scaled,result; int key=-1; };
    std::array<Entry,17*13> slots_;
    static bool equal(const QImage &src,int x,int y,int side,const QByteArray &bytes) {
        if(bytes.size()!=side*side*4) return false;
        for(int j=0;j<side;++j)
            if(std::memcmp(src.constScanLine(y+j)+4*x,bytes.constData()+4*side*j,4*side))
                return false;
        return true;
    }
    static void store(const QImage &src,int x,int y,int side,QByteArray &bytes) {
        bytes.resize(4*side*side);
        auto dst=bytes.data();
        for(int j=0;j<side;++j)
            std::memcpy(dst+4*side*j,src.constScanLine(y+j)+4*x,4*side);
    }
public:
    void invalidate() {
        for(auto &entry:slots_) entry.key=-1;
    }
    template<int border,typename Render>
    void apply(QImage &art,const QImage &layers,QPoint p,QPoint world,int key,Render render) {
        constexpr int side=16+2*border;
        int x=p.x(),y=p.y();
        if(x<border || y<border || x>256-16-border || y>192-16-border) {
            render();
            return;
        }
        auto &entry=slots_[(unsigned(world.y())/16%13)*17+unsigned(world.x())/16%17];
        if(entry.key==key && equal(layers,x-border,y-border,side,entry.native) && equal(art,x*4,y*4,64,entry.scaled)) {
            for(int j=0;j<64;++j)
                std::memcpy(art.scanLine(4*y+j)+16*x,entry.result.constData()+256*j,256);
            return;
        }
        store(layers,x-border,y-border,side,entry.native);
        store(art,x*4,y*4,64,entry.scaled);
        render();
        store(art,x*4,y*4,64,entry.result);
        entry.key=key;
    }
};
}
