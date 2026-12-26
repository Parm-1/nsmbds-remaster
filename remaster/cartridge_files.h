#pragma once

#include <QByteArrayView>
#include <QtEndian>
#include <cstdint>

namespace cartridge_files {

inline uint16_t u16(QByteArrayView data, qsizetype offset) {
    return qFromLittleEndian<uint16_t>(data.data()+offset);
}

inline uint32_t u32(QByteArrayView data, qsizetype offset) {
    return qFromLittleEndian<uint32_t>(data.data()+offset);
}

inline QByteArrayView span(QByteArrayView data, uint32_t offset, uint32_t bytes) {
    if (offset>uint64_t(data.size()) || bytes>uint64_t(data.size())-offset)
        return {};
    return data.sliced(offset,bytes);
}

// A borrowed view of the NitroFS filename and file allocation tables.
class Files {
public:
    explicit Files(QByteArrayView cartridge): rom(cartridge) {
        if (rom.size()<0x50)
            return;
        names=span(rom,u32(rom,0x40),u32(rom,0x44));
        files=span(rom,u32(rom,0x48),u32(rom,0x4c));
        if (names.size()<8 || files.empty() || files.size()%8)
            return;
        const unsigned count=u16(names,6);
        if (count && count<=4096 && count*8<=uint64_t(names.size()))
            directoryCount=count;
    }

    // Visit each entry with its name, whether it is a directory and its NitroFS ID.
    template<class Visit>
    bool readDirectory(unsigned index, Visit visit) const {
        if (index>=directoryCount)
            return false;
        const unsigned entry=index*8;
        unsigned fileId=u16(names,entry+4);
        qsizetype pos=u32(names,entry);
        if (pos<qsizetype(directoryCount*8) || pos>=names.size())
            return false;
        while (pos<names.size()) {
            const uint8_t tag=names[pos++];
            if (!tag)
                return true;
            const bool folder=tag&0x80;
            const unsigned length=tag&0x7f;
            if (!length || qsizetype(length+(folder ? 2 : 0))>names.size()-pos)
                return false;
            const auto name=names.sliced(pos,length);
            pos+=length;
            const unsigned id=folder ? u16(names,pos) : fileId++;
            if (folder)
                pos+=2;
            if (!visit(name,folder,id))
                return false;
        }
        return false;
    }

    int rootDirectory(QByteArrayView wanted, bool rejectFile=false) const {
        int found=-1;
        const bool valid=readDirectory(0,[&](QByteArrayView name,bool folder,unsigned id) {
            if (name!=wanted || (!folder && !rejectFile))
                return true;
            if (!folder || found!=-1 || id<0xf001 || id>=0xf000+directoryCount)
                return false;
            found=id-0xf000;
            return true;
        });
        return valid ? found : -1;
    }

    QByteArrayView file(unsigned id) const {
        if (!directoryCount || id>=uint64_t(files.size()/8))
            return {};
        const auto first=u32(files,id*8),end=u32(files,id*8+4);
        return end>=first ? span(rom,first,end-first) : QByteArrayView{};
    }

private:
    QByteArrayView rom,names,files;
    unsigned directoryCount=0;
};

} // namespace cartridge_files
