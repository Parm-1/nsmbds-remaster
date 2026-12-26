// Reproduce a collision from the local A2DE cartridge without shipping data.
#include "course_index.h"
#include <QFile>
#include <cstdio>

int main(int argc,char **argv) {
    if(argc!=2) return 2;
    QFile file(QString::fromLocal8Bit(argv[1]));
    if(!file.open(QIODevice::ReadOnly)) return 3;
    auto rom=file.readAll();
    CourseIndex index;
    if(!index.load(rom)) return 4;
    cartridge_files::Files files(rom);
    QByteArrayView a,b;
    if(!files.readDirectory(files.rootDirectory("course"),[&](QByteArrayView name,bool folder,unsigned id){
        if(!folder && name=="A07_2.bin") a=files.file(id);
        if(!folder && name=="B08_3.bin") b=files.file(id);
        return true;
    }) || a.size()!=336 || b.size()!=336 || a.first(144)!=b.first(144)) return 5;

    QByteArray ram(0x400000,0);
    auto *data=reinterpret_cast<uint8_t*>(ram.data());
    auto area=[&]{return index.area(data,ram.size());};
    auto stage=[&](QByteArrayView source,int base){
        for(int section:{0,5,7})
            qToLittleEndian<quint32>(0x02000000+base+cartridge_files::u32(source,section*8),
                                    data+0x8b168+section*4);
        std::memcpy(data+base,source.data(),std::min<qsizetype>(source.size(),ram.size()-base));
    };
    constexpr int base=0x300000;
    stage(a,base);
    if(area()!=172) return 6;
    data[base+cartridge_files::u32(a,6*8)+2]^=1; // Live sprite state
    if(area()!=172) return 7;
    stage(b,base);
    if(area()!=1183) return 8;
    data[0x8b168+5*4]^=4;
    if(area()) return 9;
    for(int section:{5,7}) {
        stage(a,base);
        auto offset=cartridge_files::u32(a,section*8);
        std::memcpy(data+base+offset,b.data()+offset,cartridge_files::u32(a,section*8+4));
        if(area()) return 10;
    }
    stage(a,ram.size()-cartridge_files::u32(a,7*8)-1);
    if(area()) return 11;
    std::puts("Distinct rooms, live sprite change, stale pointer, mixed records and truncated view passed");
}
