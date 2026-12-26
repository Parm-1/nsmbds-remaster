#pragma once
#include <QImage>
#include <QList>
#include <QPoint>
#include <algorithm>
#include <cstdint>

// The three entrances use one 8 x 11 map of oriented BG2 cell colors.
// Each visible cell must match independently, including its palette.
// Camera clipping or a different tile behind a sprite cannot admit a neighbor.
class HauntedHouse {
    static constexpr uint64_t layout[11][8] = {
        {0x1f1064adb16af535ULL, 0xe2251fe7fa5a0eaeULL, 0x6d59d91740a5ef04ULL, 0xce2abce81cc09b25ULL,
         0x594b448065fca77fULL, 0xca778db4532214e9ULL, 0xab53c1408c7be9d3ULL, 0x865eac75be44e148ULL},
        {0xe3b20eb244045c40ULL, 0xefcfaf3ebb5fc869ULL, 0x732f329542572af1ULL, 0x02b3b58c7c0ab12eULL,
         0x41b8a8cec7d48a63ULL, 0x0c1871951beffc05ULL, 0x5f2dc3c92ddde065ULL, 0x2ac8c5be0c3fa3d7ULL},
        {0xc6fc68417d5fb5c5ULL, 0xe2251fe7fa5a0eaeULL, 0xca778db4532214e9ULL, 0x47349fe64b94f89dULL,
         0xd785f82166e31bd8ULL, 0xca778db4532214e9ULL, 0xab53c1408c7be9d3ULL, 0x865eac75be44e148ULL},
        {0x458b9d1dab92cab2ULL, 0x45cd83f567251d0bULL, 0x74e300c76b2a2794ULL, 0x458b9d1dab92cab2ULL,
         0x658a24bb3e74095eULL, 0xbafe320a5275a811ULL, 0x246ef2ebb7c2eaf3ULL, 0xc5a80b7a26aba1aeULL},
        {0x8ab4c98bd0059b9fULL, 0x45d8361ba7ae5501ULL, 0xbf7f85c35169b590ULL, 0x33939cc29df5b23cULL,
         0xbd39a69ad056f421ULL, 0x9d5257023b8bcc57ULL, 0xa0fa99baafa89642ULL, 0x428b7923a5152f42ULL},
        {0xc6fc68417d5fb5c5ULL, 0xe2251fe7fa5a0eaeULL, 0xca778db4532214e9ULL, 0x47349fe64b94f89dULL,
         0xd785f82166e31bd8ULL, 0xca778db4532214e9ULL, 0xb3f6990b513ed395ULL, 0x2ac8c5be0c3fa3d7ULL},
        {0x42b4eacd374318d7ULL, 0xefcfaf3ebb5fc869ULL, 0x0c1871951beffc05ULL, 0xf1acfcda433cd85cULL,
         0x5fa02d9e6be651d7ULL, 0x0c1871951beffc05ULL, 0xd66a66ae93f77493ULL, 0x865eac75be44e148ULL},
        {0x53b8f9fe2e37cdf2ULL, 0xe69e10aff8538db8ULL, 0xe242ed1e3be23bc2ULL, 0xc3df4aeb5f05d724ULL,
         0x947299cdeadc6870ULL, 0xca778db4532214e9ULL, 0x72c7be1f4e9f4a79ULL, 0x95ada59cb233e9c3ULL},
        {0xe7266d03b29bf18dULL, 0x70d4775d95ad1212ULL, 0xef064131b193e106ULL, 0xcf90fcf4f72ade6aULL,
         0x5a2508cdde5a0b60ULL, 0xe2ea03b8af16528fULL, 0x09a453b58a84e857ULL, 0x56c1ef7838751804ULL},
        {0x9731063ba6905b79ULL, 0x1aeafece198e12d5ULL, 0xdae5044909d85670ULL, 0x5d519bb4207a0bf0ULL,
         0x224c32e3f15f9697ULL, 0x771a70d45fa34403ULL, 0xeef523920e6383d9ULL, 0x5314e28b8d5d1fc4ULL},
        {0xd786f9e8e727c35aULL, 0x6865845b8444658eULL, 0x8f205042fe181c18ULL, 0xb850be56cebd336dULL,
         0x56576a5d967a2bf3ULL, 0x4c2415afef776dc9ULL, 0x0b0e4599348870eaULL, 0x7002aa6da0f61c99ULL},
    };
    // The ground repeats every four cells. The first step and the
    // floating ledge use the same upper-left corner. Bind the atlas phase
    // to the complete oriented pixels so it follows the stone on scroll.
    struct Rock { uint64_t pixels; int u,v; };
    static constexpr Rock rocks[] = {
        {0x834e8a1e4e64ee8dULL,0,0}, {0xaf40b5b5ddf4ae00ULL,1,0},
        {0x757bfb106d59d4deULL,2,0}, {0xa3747807e749ff6dULL,3,0},
        {0x3d550f014ef688d3ULL,0,1}, {0x9da661d671c8e168ULL,1,1},
        {0xae44d92ea576f17cULL,0,2}, {0xb0a2883ffa9b6558ULL,1,2},
    };
    // E08_3 uses a single rock face under seven treads. A step can
    // share a tile with a floating rock, so match its position as well.
    static constexpr uint64_t stairFace[] = {
        0,
        0x650990cc8b9c5929ULL, // 21c0
        0x7bc1b8f9bfdd5340ULL, // 21c2
        0x94a43f3ff1c8e3a0ULL, // 21c4
        0xd0ae1cba35a2cdfdULL, // 21c6
        0x78326b4fdb3e3333ULL, // 21c8
        0x239916f03b3c1f28ULL, // 21ca
        0x3d550f014ef688d3ULL, // 21d4
        0x3c5246355995b6b6ULL, // 21d6
        0x10b2d6555fcf6df1ULL, // 21d8
        0x978a191e3ecd4b3eULL, // 21da
        0x52c40685253b37b1ULL, // 21dc
        0x9da661d671c8e168ULL, // 21de
        0x834e8a1e4e64ee8dULL, // 2200
        0x31654f11bc588b1bULL, // 2214
        0x1efec769a468e7a4ULL, // 2216
    };
    static constexpr unsigned char stairs[8][9] = {
        { 0,  0,  0,  0,  0,  0,  7, 13, 12},
        { 0,  0,  0,  0,  0,  7, 15,  4,  8},
        { 0,  0,  0,  0,  7, 15,  1,  4,  9},
        { 0,  0,  0,  7, 15,  4,  2,  2, 10},
        { 0,  0,  7, 15,  6,  2,  1,  4, 11},
        { 0,  7, 15,  6,  1,  1,  1,  1,  8},
        { 7, 15,  2,  4,  5,  2,  4,  1,  9},
        {15,  5,  2,  1,  6,  2,  3,  6, 14},
    };
    struct Stone { QPoint world; int u,v; };
    QList<Stone> stones;
    QPoint origin;
    bool visible[11][8]{};
    bool active=false;
public:
    QImage art,rock;
    static QPoint anchor(int area) {
        switch(area) {
        case 2173: return {1024,32};
        case 3183: return {1024,48};
        case 4183: return {1280,48};
        default: return {};
        }
    }
    void begin(int area) {
        stones.clear();
        origin=anchor(area);
        active=!origin.isNull() && art.size()==QSize(512,704);
        if(active) for(auto &row:visible) std::fill_n(row,8,false);
    }
    void observe(int left,int top,uint64_t pixels) {
        if(origin.isNull() || (left&15) || (top&15)) return;
        if(rock.size()==QSize(576,704)) {
            int sx=left-origin.x()-208,sy=top-origin.y()-64;
            if(origin==anchor(4183) && sx>=0 && sy>=0 && sx<144 && sy<128) {
                int index=stairs[sy/16][sx/16];
                if(index && stairFace[index]==pixels)
                    stones.append({{left,top},4*sx,192+4*sy});
                return;
            }
            for(const auto &face:rocks) if(pixels==face.pixels) {
                stones.append({{left,top},64*face.u,64*face.v});
                return;
            }
        }
        if(!active) return;
        int x=left-origin.x(),y=top-origin.y();
        if(x<0 || y<0 || x>=128 || y>=176 || (x&15) || (y&15)) return;
        visible[y/16][x/16]=pixels==layout[y/16][x/16];
    }
    void paint(QImage &dst,const QImage &layers,QPoint camera) const {
        for(const auto &stone:stones) {
            const QPoint p=stone.world-camera;
            for(int y=std::max(0,-p.y());y<std::min(16,192-p.y());++y) {
                const auto *tags=layers.constScanLine(p.y()+y);
                for(int j=0;j<4;++j) {
                    auto *out=reinterpret_cast<QRgb*>(dst.scanLine(4*(p.y()+y)+j));
                    auto *src=reinterpret_cast<const QRgb*>(rock.constScanLine(stone.v+4*y+j));
                    for(int x=std::max(0,-p.x());x<std::min(16,256-p.x());++x) {
                        int screen=p.x()+x;
                        if(tags[4*screen+3]!=68) continue;
                        for(int i=0;i<4;++i) {
                            auto &d=out[4*screen+i];
                            int shade=qRed(src[stone.u+4*x+i])-128;
                            // Fade in the pitting on the lit faces. Bound
                            // the shared offset to preserve channel differences.
                            shade=shade*std::clamp(qGreen(d)-24,0,48)/48;
                            int r=qRed(d),g=qGreen(d),b=qBlue(d);
                            shade=std::clamp(shade,-std::min({r,g,b}),255-std::max({r,g,b}));
                            d=qRgb(r+shade,g+shade,b+shade);
                        }
                    }
                }
            }
        }
        if(!active) return;
        const QPoint pos=origin-camera;
        for(int y=std::max(0,-pos.y());y<std::min(176,192-pos.y());++y) {
            const auto *tags=layers.constScanLine(pos.y()+y);
            for(int j=0;j<4;++j) {
                const auto *src=reinterpret_cast<const QRgb*>(art.constScanLine(4*y+j));
                auto *out=reinterpret_cast<QRgb*>(dst.scanLine(4*(pos.y()+y)+j));
                for(int x=std::max(0,-pos.x());x<std::min(128,256-pos.x());++x) {
                    int screen=pos.x()+x;
                    if(!visible[y/16][x/16] || tags[4*screen+3]!=68) continue;
                    for(int i=0;i<4;++i) {
                        QRgb s=src[4*x+i];
                        if(!qAlpha(s)) continue;
                        QRgb &d=out[4*screen+i];
                        int remain=255-qAlpha(s);
                        auto over=[remain](int a,int b){return a+(remain*b+127)/255;};
                        d=qRgb(over(qRed(s),qRed(d)),over(qGreen(s),qGreen(d)),
                               over(qBlue(s),qBlue(d)));
                    }
                }
            }
        }
    }
};
