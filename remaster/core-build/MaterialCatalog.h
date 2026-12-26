#pragma once

#include "MaterialABI.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace singledeck {

// Owned cartridge bytes outlive the registration call. A binding is valid
// only during the presentation draw following one DS texture upload.
class MaterialCatalog {
    using Byte=unsigned char;
    struct Style { unsigned page,polygon,imageSize,paletteSize,flags; };
    struct Asset {
        Style style;
        std::vector<Byte> image,palette;
    };
    struct Binding { unsigned texture,palette,polygon,flags; };
    std::vector<Asset> assets;
    std::vector<Binding> bindings;
    bool trace=false;
    bool registered=false;
    bool platformEnabled=false, flyingEnabled=false;
    bool hasBlocks=false, hasPipes=false, pipeArt=false;
    unsigned long long pages=0;
    static constexpr unsigned long long pageBit(unsigned page) {
        return 1ULL << (page & 63);
    }
    static constexpr unsigned jointTop=0x0a000000, jointBottom=0x0e000000;
    static constexpr Style pipe(unsigned index) {
        return {0x3090,0x001f0080,256,64,0x020a0000u | (index<<26)};
    }

    // Shader routing remains private to the renderer.
    bool install(const MaterialUpload &entry) {
        const auto &[style,page,polygon,image,bytes,palette,colors]=entry;
        constexpr Style styles[]={
            {0x3135,0x001f0080,2048,34,0x02010000}, // rounded I8 cap
            {0x7120,0x001f0080,1024,62,0x00010000}, // filtered I8 stem
            {0x2c93,0x001f0081,128,26,0x00040000},  // crimson question face
            {0x3123,0x001f00c1,1024,142,0x00080000},// wing
            {0x2c93,0x001f0081,128,26,0x00060000},  // gold question face
            {0x3093,0x001f0081,256,28,0x000c0000},  // spent face
            // Art pack order: stem, upright, ceiling, sideways, left lip.
            pipe(0),pipe(1),pipe(2),pipe(3),pipe(4),
            pipe(5),pipe(6),pipe(7),pipe(8),pipe(9),
            {0x3090,0x001f0080,256,24,jointTop},
            {0x3090,0x001f0080,256,26,jointBottom}
        };
        if (!style || style>sizeof(styles)/sizeof(*styles) || !image || !palette)
            return false;
        const auto &s=styles[style-1];
        if (page!=s.page || polygon!=s.polygon || bytes!=s.imageSize || colors!=s.paletteSize)
            return false;
        hasBlocks |= style>=3 && style<=6;
        hasPipes |= s.page==0x3090;
        pages |= pageBit(page);
        assets.push_back({s,{image,image+bytes},{palette,palette+colors}});
        return true;
    }

    // Each resource must fit a single unambiguous bank. VRAM and
    // palette offsets use eight- and sixteen-byte address units.
    template<class Banks>
    static bool matches(const Banks &banks,const Asset &a,unsigned address,unsigned palette) {
        constexpr unsigned imageBank=131072, paletteBank=16384;
        if (address>=65536 || palette>=6*paletteBank/16) return false;
        const unsigned img=address*8, pal=palette*16;
        auto pixels=banks.images[img/imageBank];
        auto rgb=banks.palettes[pal/paletteBank];
        return pixels && rgb && img%imageBank+a.image.size()<=imageBank &&
            pal%paletteBank+a.palette.size()<=paletteBank &&
            !std::memcmp(pixels+img%imageBank,a.image.data(),a.image.size()) &&
            !std::memcmp(rgb+pal%paletteBank,a.palette.data(),a.palette.size());
    }

    // PipeJointColor spans two pages, even when only one is visible.
    // Verify the other half at the exact relative address the shader uses.
    template<class Banks>
    bool paired(const Banks &banks,unsigned flags,unsigned address,unsigned palette) const {
        if (flags!=jointTop && flags!=jointBottom) return true;
        const bool upper=flags==jointTop;
        const unsigned other=upper ? jointBottom : jointTop;
        if (!upper && (address<32 || palette<2)) return false;
        for (const auto &a:assets)
            if (a.style.flags==other && matches(banks,a,upper ? address+32 : address-32,
                                                      upper ? palette+2 : palette-2)) return true;
        return false;
    }

public:
    unsigned replace(const MaterialUpload *source,unsigned count) {
        assets.clear();
        hasBlocks=hasPipes=false;
        pages=0;
        bindings.clear();
        registered=source!=nullptr;
        trace=std::getenv("SINGLEDECK_TRACE_MATERIALS")!=nullptr;
        if (registered)
            for (unsigned i=0;i<count;++i) install(source[i]);
        return unsigned(assets.size());
    }

    bool active() const { return registered; }
    bool ownsBlocks() const { return hasBlocks; }
    bool ownsPipes() const { return hasPipes; }
    static bool needsPipeArt(unsigned flags) { return (flags & 0x03ffffff)==0x020a0000; }
    void beginUpload(bool platforms,bool flying,bool pipeReady) {
        pipeArt=pipeReady;
        bindings.clear();
        platformEnabled=platforms;
        flyingEnabled=flying;
    }

    // Inspect only pages referenced by this draw. Cache misses as well as
    // matches so a mesh split into triangles pays one comparison per page.
    template<class Banks>
    unsigned bind(const Banks &banks,unsigned texture,unsigned palette,unsigned polygon) {
        if (!(polygon==0x001f0080 ? platformEnabled : flyingEnabled)) return 0;
        const unsigned page=texture>>16;
        // Cheap rejection before the full page and polygon check.
        if (!(pages & pageBit(page))) return 0;
        for (const auto &b:bindings)
            if (texture==b.texture && palette==b.palette && polygon==b.polygon)
                return b.flags;
        unsigned flags=0;
        const unsigned address=texture&65535;
        bool candidate=false;
        for (const auto &a:assets) {
            if (a.style.page!=page || a.style.polygon!=polygon ||
                (!pipeArt && needsPipeArt(a.style.flags))) continue;
            candidate=true;
            if (matches(banks,a,address,palette) && paired(banks,a.style.flags,address,palette)) {
                flags=a.style.flags;
                break;
            }
        }
        if (!candidate) return 0;
        bindings.push_back({texture,palette,polygon,flags});
        if (trace) std::fprintf(stderr,"MATERIAL %08x %04x %08x %08x\n",texture,palette,polygon,flags);
        return flags;
    }

    unsigned lookup(unsigned texture,unsigned palette,unsigned polygon) const {
        for (const auto &b:bindings)
            if (texture==b.texture && palette==b.palette && polygon==b.polygon)
                return b.flags;
        return 0;
    }
};
}
