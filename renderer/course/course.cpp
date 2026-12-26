#include "course.hpp"
#include "types.h"
#include "main/file_ids.h"
#include <openssl/evp.h>
#include <algorithm>
#include <bit>
#include <charconv>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace native {
namespace {
#include "matching.inc"

static_assert(std::endian::native == std::endian::little);
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}
Bytes slice(Bytes data, size_t pos, size_t size) {
    require(pos <= data.size() && size <= data.size() - pos, "Truncated course resource");
    return data.subspan(pos, size);
}
u16 word(Bytes data, size_t pos) {
    auto p = slice(data, pos, 2);
    return p[0] | (p[1] << 8);
}
u32 dword(Bytes data, size_t pos) {
    return word(data, pos) | (u32(word(data, pos + 2)) << 16);
}
void copy(Bytes data, void *dest, size_t capacity) {
    require(data.size() <= capacity, "Course resource exceeds its destination");
    if (!data.empty()) {
        std::memcpy(dest, data.data(), data.size());
    }
}
// The coin, block and quarter cycles repeat after lcm(32, 68, 36) ticks.
const auto animation = [] {
    FrameCycles timer;
    std::array<u8, 4896> phases{};
    for (auto &p : phases) {
        timer.UpdateFrameCycles();
        p = (timer.gCycleFrameIndex << 1) | (timer.gHoldFrameIndex << 3) | (timer.gQuarterFrameIndex << 5);
    }
    return phases;
}();

constexpr unsigned absent = 0x7a5;
unsigned lookup(const u32 (&table)[76], unsigned index) {
    if (index == 0xffff) {
        return absent;
    }
    require(index < 76, "Invalid tileset index");
    return table[index] & 65535;
}
} // namespace

Address Address::parse(std::string_view value) {
    Address a{0, 0, 1};
    auto take = [&](unsigned &n) {
        auto [end, err] = std::from_chars(value.data(), value.data() + value.size(), n);
        require(err == std::errc{} && n, "Expected WORLD-COURSE[-AREA]");
        value.remove_prefix(end - value.data());
    };
    take(a.world);
    require(value.starts_with('-'), "Expected WORLD-COURSE[-AREA]");
    value.remove_prefix(1);
    take(a.course);
    if (value.starts_with('-')) {
        value.remove_prefix(1);
        take(a.area);
    }
    require(value.empty(), "Expected WORLD-COURSE[-AREA]");
    a.index();
    return a;
}
unsigned Address::index() const {
    require(world >= 1 && world <= 8 && course >= 1 && course <= unsigned(GetSubgroupCount(world - 1)) && area >= 1 &&
                area <= unsigned(GetItemCount(world - 1, course - 1)),
            "No such course area");
    return ComputeFlatItemIndex(world - 1, course - 1, area - 1);
}

Cartridge::Cartridge(const char *path) : rom(32 * 1024 * 1024) {
    std::ifstream input(path, std::ios::binary);
    require(input.read(reinterpret_cast<char *>(rom.data()), rom.size()) && input.peek() == EOF,
            "Expected an uncompressed 32 MiB USA A2DE cartridge");
    // The original row and slope decoders trust the exact retail object streams.
    // Validate the bytes that will actually be read before passing them to those routines.
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned len = 0;
    require(EVP_Digest(rom.data(), rom.size(), hash, &len, EVP_sha1(), nullptr) == 1 && len == 20,
            "Cannot identify cartridge");
    constexpr char digits[] = "0123456789abcdef";
    std::string id;
    for (unsigned i = 0; i < len; ++i) {
        id += digits[hash[i] >> 4];
        id += digits[hash[i] & 15];
    }
    require(id == G3_COURSE_SHA1, "The native course runtime requires the matching USA A2DE dump");
}
Bytes Cartridge::file(unsigned id) const {
    id &= 65535;
    if (id == absent) {
        return {};
    }
    auto fat = slice(rom, dword(rom, 0x48), dword(rom, 0x4c));
    unsigned first = word(rom, dword(rom, 0x40) + 4);
    size_t index = (first + id) * 8;
    u32 begin = dword(fat, index), end = dword(fat, index + 4);
    return slice(rom, begin, end - begin);
}
void decompress(Bytes data, std::span<u8> output) {
    auto header = dword(data, 0);
    require((header & 255) == 16 && (header >> 8) <= output.size(), "Invalid LZ10 image size");
    const size_t size = header >> 8;
    size_t in = 4, out = 0;
    auto next = [&]() {
        require(in < data.size(), "Truncated LZ10 image");
        return data[in++];
    };
    while (out < size) {
        unsigned bits = next();
        for (unsigned mask = 128; mask && out < size; mask >>= 1) {
            if (!(bits & mask)) {
                output[out++] = next();
                continue;
            }
            unsigned pair = next() << 8;
            pair |= next();
            unsigned length = (pair >> 12) + 3, back = (pair & 4095) + 1;
            require(back <= out && length <= size - out, "Invalid LZ10 match");
            while (length--) {
                output[out] = output[out - back];
                ++out;
            }
        }
    }
}

void Cartridge::load(Address address, Course &c) const {
    const unsigned index = address.index();
    auto area = file(gCourseTableFileIds[index]);
    auto block = [&](unsigned i) { return slice(area, dword(area, i * 8), dword(area, i * 8 + 4)); };
    auto settings = block(0);
    unsigned set = word(settings, 12);
    auto &t = c.terrain;
    std::memset(&t, 0, sizeof(t));
    auto view = block(7);
    auto entries = block(5);
    require(view.size() >= 16 && entries.size() >= 20, "Area lacks a view or entrance");
    for (size_t i = 0; i + 20 <= entries.size(); i += 20) {
        auto entry = entries.subspan(i, 20);
        if (!i || entry[8] == settings[0]) {
            c.spawnX = word(entry, 0);
            c.spawnY = word(entry, 2);
            if (entry[8] == settings[0]) {
                break;
            }
        }
    }
    for (size_t i = 0; i + 16 <= view.size(); i += 16) {
        auto rect = view.subspan(i, 16);
        c.left = word(rect, 0);
        c.top = word(rect, 2);
        c.width = word(rect, 4);
        c.height = word(rect, 6);
        if (c.spawnX >= c.left && c.spawnX < c.left + c.width && c.spawnY >= c.top && c.spawnY < c.top + c.height) {
            break;
        }
    }
    auto actors = block(6);
    c.objects = actors.size() / 12;
    c.walkers.clear();
    for (size_t i = 0; i < c.objects; ++i) {
        auto entry = actors.subspan(i * 12, 12);
        if (word(entry, 0) == 0x94 && !word(entry, 6) && !dword(entry, 8)) {
            c.walkers.push_back({16 * word(entry, 2) + 8, 16 * word(entry, 4) + 16});
        }
    }
    std::sort(c.walkers.begin(), c.walkers.end(), [](auto a, auto b) { return a.x < b.x; });
    auto image = [&](unsigned id, void *dest, size_t capacity) {
        auto bytes = file(id);
        if (!bytes.empty()) {
            decompress(bytes, {static_cast<u8 *>(dest), capacity});
        }
    };
    image(0x68, t.characters, 0x3000);
    image(lookup(gBg2CharFileIds, set), t.characters + 0x3000, 0x7000);
    image(FILE_BG_NCG_D_2D_I_S_TIKEI_NOHARA_NCG_BIN, t.characters + 0xa000, 0x2000);
    image(lookup(gBg3CharFileIds, word(settings, 18)), t.characters + 0xc000, 0x5000);
    image(lookup(gBg1CharFileIds, word(settings, 6)), t.characters + 0x11000, 0x5000);
    // Keep the animation atlas above the three bank ranges. The shader
    // selects frames without rewriting the live tile graphics every tick.
    image(0xce, t.characters + 0x16000, 0x2000);
    image(0x115, t.palette + 0x2000, 0x400);
    image(FILE_BG_NCL_D_2D_A_J_JYOTYU_F_NCL_BIN, t.palette + 0x2f00, 0x200);
    image(FILE_BG_NCL_D_2D_I_S_TIKEI_NOHARA_NCL_BIN, t.palette + 0x2600, 0x400);
    auto layer = [&](unsigned n, unsigned offset) { return block(n).empty() ? 0xffffu : word(block(n), offset); };
    image(lookup(gFirstPaletteFileIds, layer(2, 4)), t.palette + 0x3a00, 0x400);
    image(lookup(gCyclePaletteFileIds, layer(3, 4)), t.palette + 0x2200, 0x800);
    image(lookup(gSecondPaletteFileIds, layer(4, 4)), t.palette + 0x3800, 0x400);
    image(lookup(gBg1ScreenFileIds, layer(2, 2)), t.distant, sizeof(t.distant));
    image(lookup(gBg3ScreenFileIds, layer(4, 2)), t.near, sizeof(t.near));
    copy(file(0x22b), t.panels, 0x800);
    copy(file(lookup(gBg2ScreenFileIds, set)), t.panels + 0x100, 0x1800);
    copy(file(FILE_BG_PNL_D_2D_PA_I_S_NOHARA_BIN), t.panels + 0x400, 0x1000);
    // Bake the original scanline tables into fixed-point rates once. Camera
    // motion and accumulated scroll are evaluated in terrain.comp.
    for (unsigned i = 0; i < 2; ++i) {
        unsigned b = i ? 4 : 2;
        unsigned screen = layer(b, 2);
        if (screen >= 76) {
            continue;
        }
        auto &dst = t.layers[i];
        dst.left = c.left;
        dst.bottomCameraY = c.top + c.height - 192;
        dst.verticalRate = gParallaxFactors[layer(b, 12) & 15];
        dst.offset = 288 + 32 * int(s16(layer(b, 14)));
        int horizontal = gParallaxFactors[layer(b, 10) & 15];
        unsigned kind = (i ? gBg3LineScrollRowListIndices : gBg1LineScrollRowListIndices)[screen];
        auto row = kind ? (i ? gBg3LineScrollRowLists : gBg1LineScrollRowLists)[kind - 1] : nullptr;
        for (unsigned line = 0; line < 512; ++line) {
            while (row && line > row->mEndLineOffset) {
                ++row;
            }
            auto &rates = dst.rows[line];
            rates.horizontalRate = horizontal;
            if (row && row->mMode == 0) {
                rates.horizontalRate = int((int64_t(horizontal) * row->mScrollRate + 2048) >> 12);
            }
            if (row && row->mMode >= 2) {
                rates.velocity = row->mScrollRate;
            }
        }
    }
    std::copy_n(gTileFlagsBelow100, 256, t.flags);
    copy(file(lookup(gTileFlagFileIds, set)), t.flags + 0x100, 0xc00);
    copy(file(FILE_BG_CHK_NOHARASUBUNITCHANGEDATA_BIN), t.flags + 0x400, 0x800);
    auto rectangles = file(gIndexedFileIds[index]);
    const Bytes offsets[] = {file(0x258), file(lookup(gEntryOffsetsFileIds, set)), file(FILE_BG_UNT_I_S_NOHARA_HD_BIN)};
    const Bytes shapes[] = {file(0x257), file(lookup(gEntryDataFileIds, set)), file(FILE_BG_UNT_I_S_NOHARA_BIN)};
    TileMapView writer{t};
    TileRectWriter w{};
    for (size_t pos = 0; word(rectangles, pos) != 0xffff; pos += 10) {
        auto row = slice(rectangles, pos, 10);
        unsigned id = word(row, 0);
        if (id == 0x1fff) {
            continue;
        }
        unsigned bank = id >> 12;
        require(bank < 3, "Unknown terrain bank");
        unsigned start = word(offsets[bank], 4 * (id & 4095));
        require(start < shapes[bank].size(), "Invalid terrain object offset");
        w.mLeft = word(row, 2);
        w.mTop = word(row, 4);
        w.mWidth = word(row, 6);
        w.mHeight = word(row, 8);
        w.mEntries = shapes[bank].data() + start;
        if (w.mEntries[0] & RECT_WRITER_HEADER_FLAG) {
            writer.WriteRectFromBlocks(&w);
        } else {
            writer.WriteRectFromRowEntries(&w);
        }
    }
}

g3::Camera Course::camera(int x, int y, unsigned frame, bool collision) const {
    x = std::clamp(x, left, left + std::max(0, width - 256));
    y = std::clamp(y, top, top + std::max(0, height - 192));
    return {unsigned(x), unsigned(y), frame, animation[frame % animation.size()] | unsigned(collision)};
}
} // namespace native
