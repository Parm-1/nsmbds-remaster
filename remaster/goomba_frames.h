#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>

// Each scanline sees live OBJ memory. An address selects a slot, never
// the result. Exact comparisons also cover rewrites between adjacent rows.
class GoombaFrames {
    struct Entry {
        std::array<uint8_t,1024> pixels{};
        std::array<uint16_t,256> palette{};
        unsigned key=0;
        bool valid=false, colored=false;
    };
    std::array<Entry,16> entries{};

    static unsigned identify(const Entry &entry) {
        constexpr uint64_t hashes[] = {
            0x0dc005d5aed72642ULL, 0x93e4f6394968f2ccULL, 0xf11fed2913f96612ULL,
            0x748b2e4eaa76ef57ULL, 0xb6540df7b471bd9bULL, 0xc074b5f581e99102ULL,
            0x62ac8c13415cbfd8ULL, 0x43a0f3933a72e285ULL, 0x1f8b01b22e06b5faULL,
            0x7556598918fb9460ULL, 0x8b655d083e718620ULL
        };
        uint64_t hash=14695981039346656037ULL;
        for(auto index:entry.pixels) hash=(hash^index)*1099511628211ULL;
        const unsigned key=std::find(std::begin(hashes),std::end(hashes),hash)-hashes;
        if(!entry.colored || key==8 || key>=std::size(hashes)) return key;

        // A second signature includes the effective extended palette, while
        // ignoring unused entries and the transparent index.
        constexpr uint64_t ink[]={
            0x3821c1dd512430bcULL,0xd2f321cc3956c925ULL,0x54068f99e34f95f6ULL,0x5d7aaeb80c2cff97ULL,
            0x9f6345887bd8d752ULL,0x5fd8f8a72371bac8ULL,0x2d6d10e5754c25e4ULL,0x979f1f653e238b02ULL,
            0,0x7317fc91a12c890fULL,0x16ca90a31a506e3dULL
        };
        static_assert(std::size(ink)==std::size(hashes));
        static_assert(std::size(hashes)==unknown);
        hash=14695981039346656037ULL;
        for(auto index:entry.pixels)
            hash=(hash^(index?entry.palette[index]:0))*1099511628211ULL;
        return hash==ink[key] ? key : unknown;
    }

public:
    static constexpr unsigned unknown=11;

    unsigned lookup(const uint16_t *attr,const uint8_t *vram,unsigned mask,
                    unsigned disp,const uint16_t *colors=nullptr) {
        const unsigned base=((attr[2]&1023)<<(5+((disp>>20)&3)))&mask;
        auto &entry=entries[(base>>10)%entries.size()];
        const bool contiguous=(mask&(mask+1))==0 && mask-base>=entry.pixels.size()-1;
        if(contiguous && entry.valid && entry.colored==(colors!=nullptr) &&
           std::memcmp(entry.pixels.data(),vram+base,entry.pixels.size())==0 &&
           (!colors || std::memcmp(entry.palette.data(),colors,entry.palette.size()*sizeof(*colors))==0))
            return entry.key;

        if(contiguous) std::memcpy(entry.pixels.data(),vram+base,entry.pixels.size());
        else for(unsigned i=0;i<entry.pixels.size();++i) entry.pixels[i]=vram[(base+i)&mask];
        entry.colored=colors!=nullptr;
        if(colors) std::copy_n(colors,entry.palette.size(),entry.palette.begin());
        entry.key=identify(entry);
        entry.valid=true;
        return entry.key;
    }
};
