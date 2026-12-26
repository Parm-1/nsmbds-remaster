#pragma once
#include <cstdint>
#include <cstring>

// One synchronous BG2 callback has a fixed tile bank, palette and VRAM.
// Never retain signatures across callbacks, even within the same frame.
class ForegroundRow {
    const uint8_t *vram;
    unsigned mask,base;
    const uint16_t *palette;
    struct Entry { uint64_t key,hash; };
    Entry entries[17]; // 256 pixels plus a clipped cell
    unsigned count=0;
public:
    ForegroundRow(const uint8_t *v,unsigned m,unsigned b,const uint16_t *p)
        :vram(v),mask(m),base(b),palette(p) {}

    uint64_t signature(const uint16_t (&ids)[4]) {
        uint64_t key;
        std::memcpy(&key,ids,sizeof key);
        for(unsigned i=0;i<count;++i)
            if(entries[i].key==key) return entries[i].hash;
        uint64_t hash=14695981039346656037ULL;
        for(int y=0;y<16;y++) for(int x=0;x<16;x++) {
            auto tile=ids[(y/8)*2+x/8];
            int u=(x&7)^((tile&1024)?7:0),v=(y&7)^((tile&2048)?7:0);
            auto index=vram[(base+64*(tile&1023)+8*v+u)&mask];
            unsigned value=index ? 32768u|(palette[(tile>>12)*256+index]&32767u) : 0;
            hash=(hash^value)*1099511628211ULL;
        }
        if(count<17) entries[count++]={key,hash};
        return hash;
    }
};
