#pragma once

#include "cartridge_files.h"
#include <array>
#include <cstdint>

namespace cartridge_materials {

enum Style : unsigned {
    RoundedCap=1, Stem=2, FlyingFace=3, FlyingWing=4, FlyingGold=5, SpentFace=6,
    PipeStemLeft=7, PipeStemRight=8, PipeUprightLeft=9, PipeUprightRight=10,
    PipeCeilingLeft=11, PipeCeilingRight=12, PipeHorizontalUpper=13, PipeHorizontalLower=14,
    PipeLeftUpper=15, PipeLeftLower=16, PipeJointUpper=17, PipeJointLower=18,
};

struct Spec {
    const char *name;
    unsigned texturePage;
    unsigned polygon;
    Style style;
    unsigned bytes;
    unsigned paletteBytes;
    uint32_t fileFormat;
    uint64_t textureSignature;
    uint64_t paletteSignature;
    const char *textureName=nullptr;
    const char *paletteName=nullptr;
    bool model=false;
};

namespace detail {

using cartridge_files::span;
using cartridge_files::u16;
using cartridge_files::u32;

inline uint64_t fingerprint(QByteArrayView data) {
    uint64_t hash=14695981039346656037ULL;
    for (unsigned char byte:data)
        hash=(hash^byte)*1099511628211ULL;
    return hash;
}

inline constexpr std::array<Spec,8> enemyAssets={{
    {"I_kinoko_ashiba.nsbtx",0x3135,0x001f0080,RoundedCap,2048,34,0x31300000,
     0x1e601b21190b6970ULL,0xd2ccda5370e259a7ULL},
    {"I_kinoko_ashiba2.nsbtx",0x3135,0x001f0080,RoundedCap,2048,34,0x31300000,
     0x5323b7c095adba48ULL,0x62581d2748003e3cULL},
    {"I_kinoko_kuki_l.nsbtx",0x7120,0x001f0080,Stem,1024,62,0x31200000,
     0x1681d36f569a4a05ULL,0x4b8a9b818485472aULL},
    {"pata_block.nsbmd",0x2c93,0x001f0081,FlyingFace,128,26,0x2c900000,
     0xde38915a26b3c3f7ULL,0x92ef84a296878eb8ULL,"block_tex.2","block_tex.2_pl",true},
    {"pata_block.nsbmd",0x3123,0x001f00c1,FlyingWing,1024,142,0x31200000,
     0x36d1200fa13dc2feULL,0x4fdc697bae8bb2faULL,"wing","wing_pl",true},
    {"pata_block.nsbmd",0x2c93,0x001f0081,FlyingGold,128,26,0x2c900000,
     0xdfca9a413de59d66ULL,0x718990f044f2c059ULL,"block_tex.1","block_tex.1_pl",true},
    {"I_hatena_pata.nsbmd",0x2c93,0x001f0081,FlyingFace,128,26,0x2c900000,
     0xc86e774ccccd369fULL,0xc205619b9b751c2fULL,"I_hatena_pata","I_hatena_pata",true},
    {"I_hatena_block.nsbmd",0x3093,0x001f0081,SpentFace,256,28,0x30900000,
     0xb25ebdccf39ec98bULL,0xaf70397375cbc5d8ULL,"I_hatena_block","I_hatena_block",true},
}};

constexpr Spec pipePage(Style style, const char *name, uint64_t signature) {
    return {"I_dokan.nsbtx",0x3090,0x001f0080,style,256,64,0x30900000,
            signature,0x1b713deeda3131d8ULL,name,"I_dokan"};
}

inline constexpr std::array<Spec,12> pipeAssets={{
    pipePage(PipeStemLeft,"I_do_ld",0xdb22a5f3ccba0580ULL),
    pipePage(PipeStemRight,"I_do_rd",0xf0a618619d32cc85ULL),
    pipePage(PipeUprightLeft,"I_do_lu",0xb3aee10819157c2aULL),
    pipePage(PipeUprightRight,"I_do_ru",0x6acfb92b23e5eba3ULL),
    pipePage(PipeCeilingLeft,"I_do_d_ld",0xd748657959b4384aULL),
    pipePage(PipeCeilingRight,"I_do_d_rd",0xc0b51f135dba87a3ULL),
    pipePage(PipeHorizontalUpper,"I_do_yoko_u",0x57e33651fc458414ULL),
    pipePage(PipeHorizontalLower,"I_do_yoko_d",0xe6f5f35fba14b575ULL),
    pipePage(PipeLeftUpper,"I_do_yoko_lu",0x1b14023ce0303fd6ULL),
    pipePage(PipeLeftLower,"I_do_yoko_ld",0x363e833c6ebdfd59ULL),
    {"I_do_kanagu_lu.nsbtx",0x3090,0x001f0080,PipeJointUpper,256,24,0x30900000,
     0x2a43671b7f4dd220ULL,0xedc5e546ec96d4c0ULL,"I_do_kanagu_lu","I_do_kanagu_lu"},
    {"I_do_kanagu_ld.nsbtx",0x3090,0x001f0080,PipeJointLower,256,26,0x30900000,
     0xf88780e85c743aa5ULL,0xf876698353f6c189ULL,"I_do_kanagu_ld","I_do_kanagu_ld"},
}};

// Nitro dictionaries store fixed-size records followed by 16-byte names.
// Select by name when specified, otherwise require a single record.
inline QByteArrayView record(QByteArrayView block, uint32_t offset, unsigned recordBytes,
                             const char *wanted) {
    const auto header=span(block,offset,8);
    if (header.empty() || header[0]!=0)
        return {};
    const unsigned count=static_cast<unsigned char>(header[1]);
    if (!count || (!wanted && count!=1))
        return {};
    const auto dict=span(block,offset,u16(header,2));
    const unsigned entries=u16(header,6), namesOffset=4+count*recordBytes;
    const unsigned names=entries+namesOffset;
    if (entries<8 || names+count*16>uint64_t(dict.size()) ||
        u16(dict,entries)!=recordBytes || u16(dict,entries+2)!=namesOffset)
        return {};
    if (!wanted)
        return dict.sliced(entries+4,recordBytes);

    QByteArrayView result;
    for (unsigned i=0;i<count;++i) {
        const auto field=dict.sliced(names+16*i,16);
        const auto end=field.indexOf('\0');
        const auto name=end<0 ? field : field.first(end);
        if (name!=wanted)
            continue;
        if (!result.empty())
            return {};
        result=dict.sliced(entries+4+recordBytes*i,recordBytes);
    }
    return result;
}

inline QByteArrayView textureBlock(QByteArrayView file, bool model) {
    const unsigned headerBytes=model ? 24 : 20;
    if (file.size()<headerBytes || file.first(4)!=(model?"BMD0":"BTX0") ||
        u16(file,4)!=0xfeff || u16(file,6)!=(model?2:1) ||
        u32(file,8)!=uint64_t(file.size()) || u16(file,12)!=16 || u16(file,14)!=(model?2:1))
        return {};
    const auto offset=u32(file,model ? 20 : 16);
    if (offset<headerBytes || uint64_t(offset)+60>uint64_t(file.size()))
        return {};
    if (model) {
        const auto modelOffset=u32(file,16);
        if (modelOffset<headerBytes || uint64_t(modelOffset)+8>offset ||
            file.sliced(modelOffset,4)!="MDL0" || u32(file,modelOffset+4)!=offset-modelOffset)
            return {};
    }
    const auto block=file.sliced(offset);
    if (block.first(4)!="TEX0" || u32(block,4)!=uint64_t(block.size()))
        return {};
    return block;
}

struct Material {
    QByteArrayView texture,palette;
};

inline Material decode(QByteArrayView file, const Spec &spec) {
    const bool single=spec.textureName==nullptr;
    const auto block=textureBlock(file,spec.model);
    if (block.empty())
        return {};

    const auto texOffset=u32(block,20),palOffset=u32(block,56);
    const unsigned texBytes=u16(block,12)*8,palBytes=u16(block,48)*8;
    if (texOffset<60 || (single && texBytes!=spec.bytes) || u16(block,28)!=0 ||
        palOffset<uint64_t(texOffset)+texBytes || palBytes<spec.paletteBytes ||
        span(block,palOffset,palBytes).empty())
        return {};
    const auto dictionaries=block.first(texOffset);
    const auto texRecord=record(dictionaries,u16(block,14),8,spec.textureName);
    const auto palRecord=record(dictionaries,u32(block,52),4,spec.paletteName);
    if (texRecord.empty() || palRecord.empty() || (u32(texRecord,0)&0xffff0000)!=spec.fileFormat ||
        (single && (u16(texRecord,0) || u16(palRecord,0))))
        return {};
    // Both stored offsets are in eight-byte units. The texture word's
    // upper half describes the format and its lower half is the offset.
    const auto texture=span(block.sliced(texOffset,texBytes),8u*u16(texRecord,0),spec.bytes);
    const auto palette=span(block.sliced(palOffset,palBytes),8u*u16(palRecord,0),spec.paletteBytes);
    if (texture.empty() || palette.empty() ||
        fingerprint(texture)!=spec.textureSignature || fingerprint(palette)!=spec.paletteSignature)
        return {};
    return {texture,palette};
}

template<size_t Count, class Send>
int loadDirectory(const cartridge_files::Files &files, const char *directory,
                  const std::array<Spec,Count> &assets, Send &send) {
    const int index=files.rootDirectory(directory,true);
    if (index<0)
        return 0;

    std::array<Material,Count> materials{};
    std::array<bool,Count> seen{};
    if (!files.readDirectory(index,[&](QByteArrayView name,bool folder,unsigned id) {
        for (unsigned i=0;i<materials.size();++i) {
            const auto &spec=assets[i];
            if (name==spec.name) {
                if (seen[i] || folder)
                    return false;
                seen[i]=true;
                materials[i]=decode(files.file(id),spec);
            }
        }
        return true;
    }))
        return 0;

    int countSent=0;
    for (unsigned i=0;i<materials.size();++i) {
        const auto &m=materials[i];
        if (m.texture.empty())
            continue;
        send(assets[i],reinterpret_cast<const unsigned char *>(m.texture.data()),assets[i].bytes,
             reinterpret_cast<const unsigned char *>(m.palette.data()),assets[i].paletteBytes);
        ++countSent;
    }
    return countSent;
}

} // namespace detail

// Views are borrowed from the cartridge for the duration of each synchronous call.
template<class Send>
int load(QByteArrayView rom, Send send) {
    using namespace detail;
    if (rom.size()<0x84 || rom.sliced(0x0c,4)!="A2DE" || rom[0x1e]!=0)
        return 0;
    const auto usedBytes=u32(rom,0x80);
    if (usedBytes<0x84 || usedBytes>uint64_t(rom.size()))
        return 0;
    const cartridge_files::Files files(rom.first(usedBytes));
    const int enemyCount=loadDirectory(files,"enemy",enemyAssets,send);
    return enemyCount+loadDirectory(files,"polygon_unit",pipeAssets,send);
}

} // namespace cartridge_materials
