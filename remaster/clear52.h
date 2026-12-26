#pragma once
#include <QImage>
#include <QRect>
#include <algorithm>
#include <array>
#include <bitset>
#include <cstdint>

namespace clear52 {
// Each 12-pixel step of the DS scroll reveals a prefix or suffix of
// the same sprite. Hash the entire visible rectangle including gaps.
// The table contains only signatures, never banner image data.
constexpr uint64_t enter[] = {
    0x8f057523f17a41fdULL, // 10
    0x9e59995e9e4ed50dULL, // 22
    0x758c4bd54935351dULL, // 34
    0x7081770be3934a2dULL, // 46
    0x2dea323b7ddf603dULL, // 58
    0x30901626f603584dULL, // 70
    0xfe4684b406eb9a5dULL, // 82
    0xaab5238d9abaf86dULL, // 94
    0x8b4170ae00e4e57dULL, // 106
    0x0768467b7b6cd78dULL, // 118
    0x520274bd279def9dULL, // 130
    0xe651a3a565f719adULL, // 142
    0x40af3efb6c7b5ebdULL, // 154
    0x07074e1e41df36cdULL, // 166
    0x6a4206567fdb36ddULL, // 178
    0x608ff4e6ff7d7bedULL, // 190
    0xacf095fa5acd41fdULL, // 202
};
constexpr uint64_t leave[] = {
    0x96cb896d0be8f89dULL, // 2
    0xec43fc082d6bbdadULL, // 14
    0x2b5cac3e0afa13bdULL, // 26
    0x1eb71d0f22cc82cdULL, // 38
    0x33a7eb413762c9ddULL, // 50
    0xfc27bd52cd194bedULL, // 62
    0x22d753ad9181aefdULL, // 74
    0xd04057a6cffb060dULL, // 86
    0xac4c99d1bfefa11dULL, // 98
    0x741d828900292d2dULL, // 110
    0xcbe857ded562923dULL, // 122
    0x2db59f67fecbf94dULL, // 134
    0x14a82152c557785dULL, // 146
    0xade16fe2e925e16dULL, // 158
    0xf5d4ffd2132ee17dULL, // 170
    0x8decc3d1a597368dULL, // 182
    0xbb502d2f0fe5ec9dULL, // 194
};
constexpr uint64_t full=0x8ee260186dda79b5ULL;

// The nine-tick impact uses four enlarged outlines and three palettes.
// Each cache entry corresponds to one complete, measured OBJ rectangle.
struct Pulse { int width,top,height; uint64_t signature; };
constexpr Pulse pulseFrames[] = {
    {204,40,31,0xee9c39def786e8c9ULL},
    {217,39,33,0xc0175c3178f269faULL},
    {229,38,35,0x9d4724efbe8e8919ULL},
    {243,37,37,0x09822450d5421998ULL},
    {245,37,38,0xfca8f3ad51e91b8aULL},
    {243,37,37,0xe3f1d8450908a586ULL},
    {229,38,35,0xaeb083e31e3f8932ULL},
    {217,39,33,0xeebde60a35165effULL}
};
constexpr int whole=34;
constexpr int variants=whole+1+sizeof(pulseFrames)/sizeof(*pulseFrames);

inline QRect recognize(const QImage &layers,const std::array<QRgb,256*192> &under,
                       const std::bitset<192> &aligned,bool leaving,int &key) {
    // Both words cross the middle row, even at the last clipped column.
    auto mid=layers.constScanLine(56);
    int probe=0;
    while(probe<256 && mid[4*probe+3]!=16) ++probe;
    if(probe==256) return {};
    int l=256,r=-1;
    for(int y=37;y<=74;++y) {
        const auto row=layers.constScanLine(y);
        for(int x=0;x<256;++x) {
            if(row[4*x+3]!=16) continue;
            l=std::min(l,x);
            r=std::max(r,x);
        }
    }
    if(r<l) return {};
    // At 106 visible columns the last eight are the inter-word gap.
    if(l==150 && r==247) r=255;
    const int width=r-l+1;
    int top=40,height=31;
    if(width<204 &&
       !((r==255 && width%12==10) || (!l && width%12==2 && (width>2 || leaving))))
        return {};
    if(width>204) {
        bool known=false;
        for(const auto &frame:pulseFrames) if(frame.width==width) {
            top=frame.top;
            height=frame.height;
            known=true;
            break;
        }
        if(!known) return {};
    }
    uint64_t hash=14695981039346656037ULL;
    for(int x=l;x<=r;++x)
        if(layers.constScanLine(top-1)[4*x+3]==16 || layers.constScanLine(top+height)[4*x+3]==16)
            return {};
    for(int y=top;y<top+height;++y) {
        if(!aligned.test(y)) return {};
        const auto row=layers.constScanLine(y);
        for(int x=l;x<=r;++x) {
            const auto p=row+4*x;
            unsigned ink=0x1000000;
            if(p[3]==16 && under[y*256+x])
                ink=(unsigned(p[0])<<16)|(unsigned(p[1])<<8)|p[2];
            else if(p[3]!=66 && p[3]!=68 && p[3]!=72) return {};
            hash=(hash^ink)*1099511628211ULL;
        }
    }
    const QRect bounds(l,top,width,height);
    if(width<204) {
        key=width/12+(l?0:17);
        return hash==(l?enter[width/12]:leave[width/12]) ? bounds : QRect();
    }
    if(width==204 && hash==full) {
        key=whole;
        return bounds;
    }
    key=whole+1;
    for(const auto &frame:pulseFrames) {
        if(frame.width==width && frame.signature==hash) return bounds;
        ++key;
    }
    return {};
}
}
