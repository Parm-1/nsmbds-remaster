#pragma once
#include <QImage>
#include <algorithm>
#include <array>

namespace winter28 {
// Scanline offsets relative to the first broad palette transition on
// BG1. Color alone is ambiguous because cloud streaks reuse sky colors.
struct Stop { int row; QRgb rgb; };
inline constexpr Stop day[] = {
    {-1,0x008aeb},    {0,0x008af3},    {2,0x0092f3},    {6,0x009af3},
    {12,0x08a2fb},    {14,0x10a2fb},    {16,0x10aafb},    {18,0x18aafb},
    {20,0x20b2fb},    {22,0x28b2fb},    {24,0x28bafb},    {26,0x30bafb},
    {28,0x38c3fb},    {30,0x41c3fb},    {32,0x49cbfb},    {34,0x59cbfb},
    {36,0x61cbfb},    {38,0x69d3fb},    {40,0x71d3fb},    {42,0x79dbfb},
    {44,0x8adbfb},    {46,0x92dbfb},    {48,0x9ae3fb},    {50,0xa2e3fb},
    {52,0xaaebfb},    {54,0xbaebfb},    {56,0xc3f3fb},    {58,0xcbf3fb},
    {60,0xd3f3fb},
};
inline constexpr Stop dusk[] = {
    {-1,0x3069a2},    {0,0x3069aa},    {3,0x3071aa},    {4,0x3871aa},
    {9,0x3871b2},    {11,0x3879b2},    {12,0x4179b2},    {16,0x4979b2},
    {17,0x4982b2},    {18,0x4982ba},    {21,0x5182ba},    {22,0x518aba},
    {24,0x518ac3},    {26,0x598ac3},    {27,0x5992c3},    {30,0x6192cb},
    {32,0x619acb},    {35,0x699acb},    {36,0x699ad3},    {37,0x69a2d3},
    {39,0x71a2d3},    {41,0x71aad3},    {42,0x71aadb},    {44,0x79aadb},
    {47,0x79b2e3},    {48,0x82b2e3},    {51,0x82bae3},    {53,0x8abae3},
    {54,0x8abaeb},    {57,0x8ac3eb},    {58,0x92c3eb},    {60,0x92c3f3},
    {64,0x9acbf3},
};

inline bool matches(const uchar *p,QRgb c) {
    return p[3]==66 && p[0]==qRed(c) && p[1]==qGreen(c) && p[2]==qBlue(c);
}

template<size_t N>
inline void smooth(QImage &art,const QImage &layers,const Stop (&stops)[N]) {
    int start=-1, best=27;
    for(int y=1;y<192;++y) {
        auto row=layers.constScanLine(y);
        auto prior=layers.constScanLine(y-1);
        int count=0;
        for(int x=0;x<256;++x)
            if(matches(row+4*x,stops[1].rgb) && matches(prior+4*x,stops[0].rgb)) ++count;
        if(count>best) {best=count; start=y;}
    }
    if(start<0) return;
    // Expand the native bands on either side of each row, even where
    // the horizon is hidden by trees. Integrate a tent at 4x precision.
    std::array<QRgb,88> bands;
    size_t k=0;
    for(int y=-10;y<78;++y) {
        if(k+1<N && stops[k+1].row<=y) ++k;
        bands[y+10]=stops[k].rgb;
    }
    for(int y=std::max(-5,-start);y<=std::min(stops[N-1].row+4,191-start);++y) {
        const QRgb native=bands[y+10];
        auto row=layers.constScanLine(start+y);
        for(int j=0;j<4;++j) {
            int r=0,g=0,b=0;
            for(int i=-19;i<=19;++i) {
                QRgb c=bands[y+(i+j+40)/4];
                int w=20-std::abs(i);
                r+=qRed(c)*w; g+=qGreen(c)*w; b+=qBlue(c)*w;
            }
            QRgb tone=qRgb((r+200)/400,(g+200)/400,(b+200)/400);
            auto out=reinterpret_cast<QRgb*>(art.scanLine((start+y)*4+j));
            for(int x=0;x<256;++x) {
                if(!matches(row+4*x,native)) continue;
                for(int u=0;u<4;++u) {
                    auto &v=out[4*x+u];
                    // Leave scaled branch, hill and cloud outlines intact.
                    if(std::abs(qRed(v)-qRed(native))<=9 && std::abs(qGreen(v)-qGreen(native))<=9 &&
                       std::abs(qBlue(v)-qBlue(native))<=9) v=tone;
                }
            }
        }
    }
}

inline void paint(int area,QImage &art,const QImage &layers) {
    if(layers.size()!=QSize(256,192) || layers.format()!=QImage::Format_RGBA8888 ||
       art.size()!=QSize(1024,768) || art.format()!=QImage::Format_RGB32) return;
    switch(area) {
        case 4111: case 4121: case 4131: case 4171: smooth(art,layers,day); break;
        case 4141: case 4151: case 4161: smooth(art,layers,dusk); break;
    }
}
}
