#pragma once

#include "cartridge_files.h"
#include <QByteArray>
#include <array>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <utility>

// Recognize a loaded A2DE course from the files in the current cartridge.
// Most rooms need only the header and settings. For identical headers,
// compare the original entrances and views. Section 6 changes during play.
class CourseIndex {
public:
    static int courseNumber(int world,int course,int room) {
        if(world<0 || world>9 || course<0 || course>99 || room<1 || room>9)
            return 0;
        if (world==0 && (course==1 || course==2) && room<=3)
            return (course-1)*3+room;
        if (world==0 && course==3 && room==1)
            return 7;
        return 100+world*1000+course*10+room;
    }
    bool load(QByteArrayView cartridge) {
        entries.clear();
        if (cartridge.size()<0x50 || cartridge.sliced(0x0c,4)!="A2DE")
            return false;

        const cartridge_files::Files files(cartridge);
        const int courseDirectory=files.rootDirectory("course");
        if (courseDirectory<0)
            return false;

        Index found;
        std::unordered_set<int> ids;
        const bool valid=files.readDirectory(courseDirectory,
                                       [&](QByteArrayView name, bool directory, unsigned id) {
            if (directory)
                return true;
            const int number=courseNumber(name);
            if (!number)
                return true;
            if (!ids.insert(number).second)
                return false;
            const auto file=files.file(id);
            if (!validCourse(file))
                return false;

            const char *header=file.data();
            auto &bucket=found[fingerprint(header)];
            for (auto &candidate:bucket) {
                if (std::memcmp(candidate.header.data(),header,signatureBytes)==0) {
                    if (candidate.rooms.empty())
                        candidate.rooms.push_back(room(candidate.area,files.file(candidate.id)));
                    candidate.rooms.push_back(room(number,file));
                    return true;
                }
            }
            Entry entry{};
            std::memcpy(entry.header.data(),header,signatureBytes);
            entry.area=number;
            entry.id=id;
            bucket.push_back(std::move(entry));
            return true;
        });
        if (!valid || found.empty())
            return false;
        entries.swap(found);
        return true;
    }

    int area(const uint8_t *ram, size_t size) const {
        // The US DS loader publishes one pointer per section. Anchor the
        // file on section 0 and corroborate with the independent section 7
        // pointer before reading settings from the candidate allocation.
        constexpr uint32_t ramAddress=0x02000000;
        constexpr size_t sectionPointers=0x8b168;
        if (!ram || size!=0x400000)
            return 0;
        const uint32_t first=qFromLittleEndian<uint32_t>(ram+sectionPointers);
        if (first<ramAddress+headerBytes)
            return 0;
        const size_t start=first-ramAddress-headerBytes;
        if (start>size-signatureBytes)
            return 0;
        const auto *header=reinterpret_cast<const char *>(ram+start);
        const auto sectionSeven=qFromLittleEndian<uint32_t>(header+7*8);
        if (sectionSeven>=size-start ||
            qFromLittleEndian<uint32_t>(ram+sectionPointers+7*4)!=ramAddress+start+sectionSeven)
            return 0;

        const auto key=fingerprint(header);
        if (entries.empty())
            return legacyArea(key);
        const auto hit=entries.find(key);
        if (hit!=entries.end())
            for (const auto &candidate:hit->second)
                if (std::memcmp(candidate.header.data(),header,signatureBytes)==0) {
                    if (candidate.rooms.empty())
                        return candidate.area;
                    // Both spans must belong to the same live allocation.
                    // The section 7 pointer was already checked above.
                    const auto five=qFromLittleEndian<uint32_t>(header+5*8);
                    const auto fiveSize=qFromLittleEndian<uint32_t>(header+5*8+4);
                    const auto sevenSize=qFromLittleEndian<uint32_t>(header+7*8+4);
                    const auto available=size-start;
                    if (!fiveSize || !sevenSize || five>=available ||
                        fiveSize>available-five || sevenSize>available-sectionSeven ||
                        qFromLittleEndian<uint32_t>(ram+sectionPointers+5*4)!=ramAddress+start+five)
                        return 0;
                    int match=0;
                    for (const auto &room:candidate.rooms) {
                        if (QByteArrayView(header+five,fiveSize)!=room.entrances ||
                            QByteArrayView(header+sectionSeven,sevenSize)!=room.views)
                            continue;
                        if (match)
                            return 0;
                        match=room.area;
                    }
                    return match;
                }
        return 0;
    }

private:
    static constexpr int headerBytes=14*8;
    static constexpr int settingsBytes=32;
    static constexpr int signatureBytes=headerBytes+settingsBytes;
    struct Room {
        int area;
        QByteArray entrances,views;
    };
    static Room room(int area,QByteArrayView file) {
        // validCourse has checked every section. Own only the two spans
        // for duplicate headers, never a view into the caller's cartridge.
        auto section=[&](int n) {
            return file.sliced(cartridge_files::u32(file,8*n),
                               cartridge_files::u32(file,8*n+4)).toByteArray();
        };
        return {area,section(5),section(7)};
    }
    struct Entry {
        std::array<char,signatureBytes> header;
        int area;
        unsigned id;
        std::vector<Room> rooms;
    };
    using Index=std::unordered_map<uint32_t,std::vector<Entry>>;
    Index entries;

    static int courseNumber(QByteArrayView name) {
        if (name.size()!=9 || name[0]<'A' || name[0]>'J' || name[3]!='_' ||
            name[1]<'0' || name[1]>'9' || name[2]<'0' || name[2]>'9' ||
            name[4]<'1' || name[4]>'9' || name.sliced(5)!=".bin")
            return 0;
        const int world=name[0]-'A';
        const int course=10*(name[1]-'0')+name[2]-'0';
        const int room=name[4]-'0';
        return courseNumber(world,course,room);
    }

    static bool validCourse(QByteArrayView file) {
        using cartridge_files::u32;
        if (file.size()<signatureBytes || u32(file,4)!=settingsBytes)
            return false;
        qsizetype end=headerBytes;
        for (int section=0;section<14;++section) {
            const auto offset=u32(file,section*8);
            const auto length=u32(file,section*8+4);
            if (offset!=end || length>static_cast<uint64_t>(file.size()-end))
                return false;
            end+=length;
        }
        return true;
    }

    static uint32_t fingerprint(const char *header) {
        uint32_t hash=2166136261u;
        for (int i=0;i<signatureBytes;++i)
            hash=(hash^static_cast<uint8_t>(header[i]))*16777619u;
        return hash;
    }

    static int legacyArea(uint32_t hash) {
        switch (hash) {
        case 0x3e932dd4: return 1;
        case 0x3e84928e: return 2;
        case 0xda4550b8: return 3;
        case 0xda1c7f0a: return 4;
        case 0x3b019bf8: return 5;
        case 0xc23fa509: return 6;
        default: return 0;
        }
    }
};
