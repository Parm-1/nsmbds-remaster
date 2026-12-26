#pragma once
#include <QImage>
#include <algorithm>
#include <array>
#include <iterator>

namespace torch32 {
inline bool interior(int area) {
    // A2DE tower interiors share the BG3 pillar and lamp artwork
    // (course background 39). The last two rooms use castle masonry.
    switch (area) {
    case 171: case 1181: case 1182: case 2181: case 3191:
    case 4191: case 5191: case 5201: case 6201: case 7191: case 7201:
    case 7211: case 7221:
        return true;
    default:
        return false;
    }
}

// Convolve the actual warm BG3 texels. The DS scrolls them independently
// of the platforms. Sprite flames, pickups and polygon lava never emit.
class Light {
    static constexpr int W=128,H=96;
    using Field=std::array<unsigned char,W*H>;
    Field glow{},scratch{};
    struct Bounds {
        int left, top, right, bottom; // Half-open, in the current orientation.
    };
    template<int length,int rows>
    static Bounds pass(const Field &src,Field &dst,Bounds valid) {
        // Transpose each pass. A four-sample halo is the only area that
        // can become nonzero. Treat samples outside the prior bounds as
        // zero, including at LCD edges where averaging still divides by 9.
        constexpr int radius=4;
        const int left=std::max(0,valid.left-radius);
        const int right=std::min(length,valid.right+radius);
        // Each row overwrites the same span and leaves the surrounding
        // samples zero. Padding lets the running sum avoid edge branches.
        std::array<unsigned char,length+2*radius> padded{};
        for(int y=valid.top;y<valid.bottom;++y) {
            const auto line=src.data()+y*length;
            std::copy_n(line+valid.left,valid.right-valid.left,
                        padded.data()+valid.left+radius);
            int sum=0;
            for(int x=left;x<left+2*radius;++x) sum+=padded[x];
            for(int x=left;x<right;++x) {
                sum+=padded[x+2*radius];
                dst[x*rows+y]=(sum+radius)/(radius*2+1);
                sum-=padded[x];
            }
        }
        return {valid.top,left,valid.bottom,right};
    }

public:
    static constexpr int width=W,height=H;
    const unsigned char *build(const QImage &layers) {
        Bounds valid{W,H,0,0};
        for(int y=0;y<H;++y) {
            const auto top=layers.constScanLine(y*2);
            const auto bottom=layers.constScanLine(y*2+1);
            unsigned any=0;
            auto row=glow.data()+y*W;
            for(int x=0;x<W;++x) {
                auto emission=[](const uchar *c){
                    if(c[3]!=72 || c[0]<154 || c[0]-c[1]<=55 || c[0]-c[2]<=40) return 0;
                    return std::min(255,2*(c[0]-80));
                };
                int i=x*8;
                const int value=(emission(top+i)+emission(top+i+4)+
                                 emission(bottom+i)+emission(bottom+i+4)+2)/4;
                row[x]=value;
                any|=value;
            }
            if(any) {
                const auto end=row+W;
                const auto lit=[](unsigned char value) { return value!=0; };
                valid.left=std::min(valid.left,int(std::find_if(row,end,lit)-row));
                const auto right=std::find_if(std::make_reverse_iterator(end),
                                              std::make_reverse_iterator(row),lit);
                valid.right=std::max(valid.right,int(right.base()-row));
                valid.top=std::min(valid.top,y);
                valid.bottom=y+1;
            }
        }
        if(!valid.right) return glow.data();
        // The extraction zeroed all of glow outside the initial bounds.
        // Each successive pass grows those bounds, so pixels outside the
        // final bounds are already zero. Scratch is read within its bounds.
        for(int n=0;n<3;++n) {
            const auto transposed=pass<W,H>(glow,scratch,valid);
            valid=pass<H,W>(scratch,glow,transposed);
        }
        return glow.data();
    }
};
}

namespace torch32 {
// A2DE lava bubbles alternate between round and stretched OBJ poses.
// Reconstruct their heat bands directly from the moving palette colors
// as displayed. Isolated yellow pixels also occur in the coin counter.
inline int heat(const uchar *p) {
    if(p[3]!=16 || p[2]!=0) return -1;
    if(p[0]==211 && !p[1]) return 0;
    if(p[0]!=251) return -1;
    switch(p[1]) {
    case 0: return 1;
    case 40: return 2;
    case 81: return 3;
    case 121: return 4;
    case 170: return 5;
    case 211: return 6;
    case 251: return 7;
    default: return -1;
    }
}
inline void bubble(QImage &art,const QImage &layers) {
    // Centered cubic B-spline at the four display subpixel centers.
    constexpr int w[4][4]={{2,102,142,10},{0,60,167,29},{29,167,60,0},{10,142,102,2}};
    for(int y=0;y<192;++y) {
        auto row=layers.constScanLine(y);
        for(int x=0;x<256;++x) {
            if(heat(row+4*x)<0) continue;
            int green[5][5],red[5][5];
            unsigned colors=0;
            for(int j=0;j<5;++j) {
                auto line=layers.constScanLine(std::clamp(y+j-2,0,191));
                for(int i=0;i<5;++i) {
                    auto p=line+4*std::clamp(x+i-2,0,255);
                    int value=heat(p);
                    if(value>=0) colors|=1u<<value;
                    green[j][i]=value<0 ? -1 : p[1];
                    red[j][i]=p[0];
                }
            }
            // Require a fire-specific intermediate band and at least
            // one other shade. Keep the outline scaler at the perimeter.
            if(!(colors&0x7c) || !(colors&(colors-1))) continue;
            for(int v=0;v<4;++v) {
                auto out=reinterpret_cast<QRgb*>(art.scanLine(y*4+v));
                for(int u=0;u<4;++u) {
                    auto &d=out[x*4+u];
                    if(qBlue(d)>0 || qRed(d)<211) continue;
                    int r=0,g=0,sum=0;
                    for(int j=0;j<4;++j) for(int i=0;i<4;++i) {
                        int a=j+v/2,b=i+u/2;
                        if(green[a][b]<0) continue;
                        int weight=w[v][j]*w[u][i];
                        r+=red[a][b]*weight;
                        g+=green[a][b]*weight;
                        sum+=weight;
                    }
                    d=qRgb((r+sum/2)/sum,(g+sum/2)/sum,0);
                }
            }
        }
    }
}
}
