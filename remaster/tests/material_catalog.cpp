// Exercise the upload boundary using the user's own cartridge in memory.
#include "cartridge_materials.h"
#include "core-build/MaterialCatalog.h"
#include <QFile>
#include <array>
#include <cstdio>
#include <cstdlib>

static void require(bool ok,int line) {
    if(!ok) { std::fprintf(stderr,"Failed check on line %d\n",line); std::exit(1); }
}
#define CHECK(expr) require((expr),__LINE__)
int main(int argc,char **argv) {
    if(argc!=2) return 2;
    QFile file(QString::fromLocal8Bit(argv[1]));
    CHECK(file.open(QIODevice::ReadOnly));
    QByteArray rom=file.readAll();
    struct Banks { const unsigned char *images[4]{},*palettes[6]{}; } banks;
    std::array<unsigned char,131072> pixels{};
    std::array<unsigned char,16384> colors{};
    singledeck::MaterialCatalog catalog;
    std::vector<singledeck::MaterialUpload> entries;
    auto collect=[&](const auto &s,const unsigned char *image,unsigned n,const unsigned char *palette,unsigned size){
        entries.push_back({s.style,s.texturePage,s.polygon,image,n,palette,size});
    };
    CHECK(cartridge_materials::load(rom,collect)==20);
    CHECK(!catalog.active());
    CHECK(catalog.replace(entries.data(),0)==0 && catalog.active());
    auto bad=entries[0]; --bad.bytes;
    CHECK(catalog.replace(&bad,1)==0);
    CHECK(catalog.replace(entries.data(),8)==8 && catalog.ownsBlocks() && !catalog.ownsPipes());
    CHECK(catalog.replace(entries.data(),20)==20 && catalog.ownsBlocks() && catalog.ownsPipes());
    auto test=[&](const auto &s,const unsigned char *image,unsigned n,const unsigned char *palette,unsigned size){
        const unsigned attr=s.polygon;
        constexpr unsigned flags[]={0,0x02010000,0x10000,0x40000,0x80000,0x60000,0xc0000};
        if(s.style>=cartridge_materials::PipeJointUpper) return;
        const bool pipe=s.style>=cartridge_materials::PipeStemLeft;
        const unsigned expected=pipe ? (0x020a0000u | ((s.style-7u)<<26)) : flags[s.style];
        const bool block=attr!=0x001f0080;
        for(unsigned slot:{0u,3u}) {
            banks={}; banks.images[slot]=pixels.data(); banks.palettes[slot+2]=colors.data();
            unsigned off=131072-n,pal=16384-((size+15)&~15u);
            unsigned tex=s.texturePage<<16 | ((slot*131072+off)/8);
            unsigned id=((slot+2)*16384+pal)/16;
            std::memcpy(pixels.data()+off,image,n);
            std::memcpy(colors.data()+pal,palette,size);
            auto observe=[&](bool match){
                catalog.beginUpload(!block,block,true);
                CHECK(!catalog.lookup(tex,id,attr));
                CHECK(catalog.bind(banks,tex,id,attr)==(match?expected:0));
                CHECK(catalog.lookup(tex,id,attr)==(match?expected:0));
            };
            catalog.beginUpload(block,!block,true);
            CHECK(!catalog.bind(banks,tex,id,attr));
            if(pipe) {
                catalog.beginUpload(true,false,false);
                CHECK(!catalog.bind(banks,tex,id,attr));
            }
            observe(true);
            CHECK(!catalog.bind(banks,tex+1,id,attr));
            CHECK(!catalog.bind(banks,tex,id+1,attr));
            CHECK(!catalog.bind(banks,tex,id,attr+1));
            CHECK(!catalog.bind(banks,tex,0x2000,attr));
            // VRAM can change between uploads with identical addresses.
            pixels.back()^=1; observe(false); pixels.back()^=1; observe(true);
            colors[pal+size-1]^=1; observe(false); colors[pal+size-1]^=1;
            banks.palettes[slot+2]=nullptr;observe(false);
            banks.palettes[slot+2]=colors.data();banks.images[slot]=nullptr;observe(false);
        }
    };
    CHECK(cartridge_materials::load(rom,test)==20);
    // Bind either visible half only when the shader can read its neighbor.
    const auto &top=entries[18], &bottom=entries[19];
    CHECK(top.style==cartridge_materials::PipeJointUpper && bottom.style==cartridge_materials::PipeJointLower);
    banks={}; banks.images[1]=pixels.data(); banks.palettes[3]=colors.data();
    constexpr unsigned tex=0x30904080, pal=0xc04, attr=0x001f0080;
    std::memcpy(pixels.data()+1024,top.image,256);
    std::memcpy(pixels.data()+1280,bottom.image,256);
    std::memcpy(colors.data()+64,top.palette,top.colors);
    std::memcpy(colors.data()+96,bottom.palette,bottom.colors);
    auto joint=[&](bool ok) {
        catalog.beginUpload(true,false,false);
        CHECK(catalog.bind(banks,tex+32,pal+2,attr)==(ok?0x0e000000u:0));
        CHECK(catalog.bind(banks,tex,pal,attr)==(ok?0x0a000000u:0));
    };
    joint(true);
    pixels[1280]^=1; joint(false); pixels[1280]^=1;
    colors[64]^=1; joint(false); colors[64]^=1; joint(true);
    CHECK(catalog.replace(&top,1)==1 && !catalog.ownsBlocks());
    joint(false);
    CHECK(catalog.replace(nullptr,0)==0 && !catalog.active() && !catalog.ownsBlocks());
    CHECK(!catalog.bind(banks,0x313566e6,0xb9c,0x001f0080));
    std::puts("Twenty materials passed relocation, reuse, palette, mapping and boundary checks");
}
