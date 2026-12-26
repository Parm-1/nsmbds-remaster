#pragma once
#include "cartridge_files.h"
#include "meadow.h"
#include <QHash>
#include <QList>
#include <QSet>
#include <utility>

namespace meadow {
struct Decoration {
    QRect box;
    Plant kind;
    enum { Left=1, Right=2 };
    int neighbors=0;
    bool shrub() const {
        return kind==Plant::Bush || kind==Plant::TallBush || kind==Plant::Hedge;
    }
};

// Object numbers are local to a tileset. Only accept reviewed A2DE
// grassland layouts, then resolve their positions from the player's ROM.
class Layout {
    QHash<int,QList<Decoration>> rooms;

    // Join only shrubs rooted on the same bank. Resolve neighbors from
    // the complete course, including plants beyond the viewport.
    static void joinShrubs(QList<Decoration> &plants) {
        for(auto &a:plants) if(a.shrub())
            for(const auto &b:std::as_const(plants))
                if(b.shrub() && a.box.bottom()==b.box.bottom()) {
                    if(b.box.right()+1==a.box.left()) a.neighbors|=Decoration::Left;
                    if(a.box.right()+1==b.box.left()) a.neighbors|=Decoration::Right;
                }
    }

    static QSize tileSize(Plant kind) {
        if(kind==Plant::Hedge) return {6,3};
        if(kind==Plant::Mushrooms) return {2,1};
        return {2,2};
    }

    static QList<Decoration> decode(QByteArrayView data) {
        using cartridge_files::u16;
        QList<Decoration> result;
        if(data.size()%10!=2 || u16(data,data.size()-2)!=0xffff) return {};
        for(qsizetype pos=0;pos<data.size()-2;pos+=10) {
            Plant kind;
            switch(u16(data,pos)) {
            case 0x1021: kind=Plant::TallBush; break;
            case 0x1022: kind=Plant::Bush; break;
            case 0x102f: kind=Plant::Fence; break;
            case 0x103b: kind=Plant::Tulip; break;
            case 0x103c: kind=Plant::Bloom; break;
            case 0x103d: kind=Plant::Mushrooms; break;
            case 0x103e: kind=Plant::Snowcap; break;
            case 0x103f: kind=Plant::Hedge; break;
            default: continue;
            }
            const int x=u16(data,pos+2),y=u16(data,pos+4);
            const int w=u16(data,pos+6),h=u16(data,pos+8);
            const int unit=tileSize(kind).width();
            if(h!=tileSize(kind).height() || (w!=unit && w!=2*unit)) return {};
            // Repeated objects are independently clipped and occluded.
            for(int dx=0;dx<w;dx+=unit)
                result.append({QRect((x+dx)*16,y*16,unit*16,h*16),kind});
        }
        joinShrubs(result);
        return result;
    }

public:
    void load(QByteArrayView rom) {
        rooms.clear();
        if(rom.size()<16 || rom.sliced(12,4)!="A2DE") return;
        const cartridge_files::Files files(rom);
        const int dir=files.rootDirectory("course");
        if(dir<0) return;
        struct Binding { const char *file; int area; unsigned size,hash; };
        static constexpr Binding bindings[]={
            {"A01_1_bgdat.bin",1,1972,0x5b352b88},
            {"A04_1_bgdat.bin",141,2842,0xc2626ede},
            {"A06_1_bgdat.bin",161,802,0xf689f8bb},
            {"A07_3_bgdat.bin",173,222,0x47b3f41d},
            {"A09_1_bgdat.bin",191,562,0x6caf4b04},
            {"G05_1_bgdat.bin",6151,3582,0xd78b9764},
            {"G08_1_bgdat.bin",6181,472,0x5f673dee}
        };
        QSet<int> seen;
        const bool valid=files.readDirectory(dir,[&](QByteArrayView name,bool folder,unsigned id) {
            if(folder) return true;
            for(const auto &binding:bindings) {
                if(name!=binding.file) continue;
                if(seen.contains(binding.area)) {
                    rooms.remove(binding.area);
                    break;
                }
                seen.insert(binding.area);
                const auto data=files.file(id);
                if(data.size()!=binding.size) return true;
                unsigned hash=2166136261u;
                for(unsigned char byte:data) hash=(hash^byte)*16777619u;
                if(hash==binding.hash)
                    rooms.insert(binding.area,decode(data));
                break;
            }
            return true;
        });
        if(!valid) rooms.clear();
    }

    const QList<Decoration> *find(int area) const {
        const auto it=rooms.constFind(area);
        return it==rooms.cend() ? nullptr : &it.value();
    }
};
}
