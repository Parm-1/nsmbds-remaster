#include "course.hpp"
#include "background.hpp"
#include "types.h"
#include "main/file_ids.h"
#ifdef __APPLE__
    #include <CommonCrypto/CommonDigest.h>
#else
    #include <openssl/evp.h>
#endif
#include <algorithm>
#include <bit>
#include <bitset>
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
// SDAT sequence 26, track 14 carries the surface song's writes to
// variable 2. Follow the control flow once when loading the validated
// cartridge. No notes, samples or sequence data are needed by the player.
MusicCues readSurfaceCues(Bytes archive) {
    auto info = slice(archive, dword(archive, 24), dword(archive, 28));
    auto fat = slice(archive, dword(archive, 32), dword(archive, 36));
    auto sequences = dword(info, 8);
    auto file = word(info, dword(info, sequences + 4 + 26 * 4));
    auto entry = 12 + file * 16;
    auto sequence = slice(archive, dword(fat, entry), dword(fat, entry + 4));
    auto begin = dword(sequence, 24);
    auto data = slice(sequence, begin, sequence.size() - begin);
    auto byte = [&](unsigned at) {
        require(at < data.size(), "Invalid music cue offset");
        return data[at];
    };
    auto address = [&](unsigned at) { return word(data, at) | (unsigned(byte(at + 2)) << 16); };
    unsigned pos = 3; // Skip the track allocation command.
    unsigned start = 0;
    while (byte(pos) == 0x93) {
        if (byte(pos + 1) == 14) {
            start = address(pos + 2);
        }
        pos += 5;
    }
    require(start && byte(pos + 2) == 0xe1, "Missing surface music track or tempo");
    MusicCues music;
    music.tempo = word(data, pos + 3);
    require(music.tempo, "Invalid surface tempo");
    // This track has nonblocking notes, explicit rests, single-level
    // calls and one backward jump. Only rests consume sequence time.
    auto variable = [&]() {
        unsigned value = 0;
        for (int n = 0; n < 4; ++n) {
            unsigned part = byte(pos++);
            value = (value << 7) | (part & 127);
            if (part < 128) {
                return value;
            }
        }
        throw std::runtime_error("Invalid sequence length");
    };
    unsigned pulse = 0, resume = 0;
    std::vector<std::pair<unsigned, unsigned>> positions;
    pos = start;
    for (unsigned budget = 0; budget < data.size(); ++budget) {
        if (!resume) {
            positions.emplace_back(pos, pulse);
        }
        auto op = byte(pos++);
        if (op < 0x80) {
            ++pos;
            variable();
        } else if (op == 0x80) {
            pulse += variable();
        } else if (op == 0x81) {
            variable();
        } else if (op == 0xb0) {
            if (byte(pos) == 2 && word(data, pos + 1) == 1) {
                music.pulses.push_back(pulse);
            }
            pos += 3;
        } else if (op >= 0xc0 && op <= 0xca) {
            require(op != 0xc7 || !byte(pos), "Blocking note in cue track");
            ++pos;
        } else if (op == 0x95 && !resume) {
            resume = pos + 3;
            pos = address(pos);
        } else if (op == 0xfd && resume) {
            pos = resume;
            resume = 0;
        } else if (op == 0x94 && !resume) {
            auto target = address(pos);
            auto loop = std::ranges::find(positions, target, &std::pair<unsigned, unsigned>::first);
            require(loop != positions.end() && loop->second < pulse, "Invalid surface music loop");
            music.loopStart =
                std::lower_bound(music.pulses.begin(), music.pulses.end(), loop->second) - music.pulses.begin();
            music.loopLength = pulse - loop->second;
            require(music.loopStart < music.pulses.size(), "Missing repeating music cues");
            return music;
        } else {
            throw std::runtime_error("Unsupported surface cue command");
        }
    }
    throw std::runtime_error("Unterminated surface music track");
}

void copy(Bytes data, void *dest, size_t capacity) {
    require(data.size() <= capacity, "Course resource exceeds its destination");
    if (!data.empty()) {
        std::memcpy(dest, data.data(), data.size());
    }
}
constexpr unsigned characters = 0xc000 / 64;
auto usedCharacters(const g3::Terrain &t, const std::bitset<0x600> &panels) {
    std::bitset<characters> used;
    // Reserve every referenced panel and the shared replacement tiles
    // used by coins, switches and bumps. Unused tilesets can alias slots.
    for (unsigned id = 0; id < panels.size(); ++id) {
        if (id >= 0x100 && !panels[id]) {
            continue;
        }
        for (unsigned tile : t.panels[id]) {
            unsigned index = tile & 1023;
            if (index < characters) {
                used.set(index);
            }
        }
    }
    return used;
}

// The first Ghost House relay selects the first group in
// ComputeTileFlagsForListedTiles. Share six characters per fade step
// between the two orientations and both collision states. Only the
// 16-bit map references change during play.
void bakeStairs(Course &room, Bytes image, std::bitset<0x600> &panels) {
    using Stairs = Course::Stairs;
    auto &t = room.terrain;
    auto &stairs = room.stairs;
    require(room.left + room.width <= 8192 && room.top + room.height <= 4096, "Stair view outside tile map");
    static_assert(Stairs::panel(false, 2, Stairs::count - 1) < Course::redPanel);
    static_assert(Stairs::count == std::size(gListedTileFlagValues));
    std::copy_n(gFlagFadeStepFrames, stairs.duration.size(), stairs.duration.begin());
    for (int y = room.top / 16; y < (room.top + room.height) / 16; ++y) {
        for (int x = room.left / 16; x < (room.left + room.width) / 16; ++x) {
            auto id = t.cells[y][x];
            for (unsigned i = 0; i < Stairs::count; ++i) {
                if (id == gListedTileValues[i]) {
                    stairs.cells.push_back({u16(x), u16(y), id, u16(i)});
                }
            }
        }
    }
    auto used = usedCharacters(t, panels);
    unsigned next = 38;
    for (unsigned step = 0; step < 4; ++step) {
        unsigned slots[6];
        for (unsigned i = 0; i < 6; ++i) {
            while (next < characters && used[next]) {
                ++next;
            }
            require(next < characters, "Stair characters exceed BG2 capacity");
            unsigned source = (step * 3 + (i / 3) * 12 + i % 3) * 64;
            slots[i] = next++;
            copy(slice(image, source, 64), t.characters + slots[i] * 64, 64);
        }
        for (unsigned i = 0; i < Stairs::count; ++i) {
            unsigned id = gListedTileValues[i];
            auto raised = Stairs::panel(true, step, i);
            auto lowered = step == 3 ? id : Stairs::panel(false, step, i);
            require(!panels[raised] && (lowered == id || !panels[lowered]), "No free panels for stairs");
            panels.set(raised).set(lowered);
            t.flags[raised] = gListedTileFlagValues[i];
            t.flags[lowered] = t.flags[id];
            for (unsigned q = 0; q < 4; ++q) {
                unsigned tile = t.panels[id][q];
                unsigned offset = (tile & 1023) - gFlagFadeCharOffsets[0] / 64;
                if (offset / 32 < 2 && offset % 32 < 3) {
                    tile = (tile & ~1023u) | slots[(offset / 32) * 3 + offset % 32];
                }
                t.panels[raised][q] = t.panels[lowered][q] = u16(tile);
            }
        }
    }
}

// Static QuadGrid pipes have collision cells but no BG2 panels. Decode the
// shared IDokan tiles into unused character slots once. They then participate
// in the ordinary terrain bake, scroll and damage masks with no actor draws.
void bakePipes(g3::Terrain &t, const auto &read, const std::bitset<0x600> &panels) {
    auto bank = read(0x6f9);
    auto used = usedCharacters(t, panels);
    // IDokan contains 28 contiguous 16x16 indexed textures and three
    // palettes. Colour variants share the same four 8x8 characters.
    auto header = slice(bank, dword(bank, 16), 60);
    auto pixels = slice(bank, dword(bank, 16) + dword(header, 20), 28 * 256);
    auto colors = slice(bank, dword(bank, 16) + dword(header, 56), 3 * 512);
    // The normal layer palettes occupy banks 0..5. BG2 banks 10..12
    // are free across all four shared palette sets.
    copy(colors, t.palette + 0x2a00, 3 * 512);
    std::array<std::array<unsigned, 4>, 32> atlas{};
    unsigned next = 38; // skip animated characters, including blank phases
    for (unsigned i = 0; i < std::size(gQuadGridValuesTile70); ++i) {
        auto id = gQuadGridValuesTile70[i];
        if (!id || !panels[0x70 + i]) {
            continue;
        }
        const auto &src = gTextureSourceTable[id - 1];
        auto file = src.file & 0xffff;
        auto image = pixels;
        unsigned slot = src.texture, palette = 10 + src.palette / 0x20, bias = 0;
        if (file == 0x6f9) {
            require(slot < 28 && src.palette <= 0x40, "Unknown static pipe tile");
            image = pixels.subspan(slot * 256, 256);
        } else if (file >= 0x6f5 && file <= 0x6f8) {
            // Metal joints have collision cells too. Each quadrant
            // owns a sixteen-color palette. Pack all four into BG2
            // bank 13, preserving transparent index zero.
            auto piece = read(file);
            auto start = dword(piece, 16);
            auto tex = slice(piece, start, piece.size() - start);
            image = slice(tex, dword(tex, 20), 256);
            slot = 28 + file - 0x6f5;
            palette = 13;
            bias = (file - 0x6f5) * 16;
            copy(slice(tex, dword(tex, 56), 32), t.palette + 0x2d00 + bias, 32);
        } else {
            continue;
        }
        auto &tiles = atlas[slot];
        for (unsigned q = 0; q < 4; ++q) {
            if (!tiles[q]) {
                while (next < characters && used[next]) {
                    ++next;
                }
                require(next < characters, "Static pipe characters exceed BG2 capacity");
                unsigned offset = (q / 2) * 128 + (q % 2) * 8;
                for (unsigned y = 0; y < 8; ++y) {
                    auto row = image.subspan(offset + 16 * y, 8);
                    std::transform(row.begin(), row.end(), t.characters + next * 64 + y * 8,
                                   [bias](auto index) { return index ? index + bias : 0; });
                }
                tiles[q] = next++;
            }
            t.panels[0x70 + i][q] = u16(tiles[q] | (palette << 12));
        }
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
unsigned Address::areaCount(unsigned world, unsigned course) {
    if (world < 1 || world > 8 || course < 1 || course > unsigned(GetSubgroupCount(world - 1))) {
        return 0;
    }
    return GetItemCount(world - 1, course - 1);
}
unsigned Address::index() const {
    require(area >= 1 && area <= areaCount(world, course), "No such course area");
    return ComputeFlatItemIndex(world - 1, course - 1, area - 1);
}

Cartridge::Cartridge(const char *path) : rom(32 * 1024 * 1024) {
    std::ifstream input(path, std::ios::binary);
    require(input.read(reinterpret_cast<char *>(rom.data()), rom.size()) && input.peek() == EOF,
            "Expected an uncompressed 32 MiB USA A2DE cartridge");
    // The original row and slope decoders trust the exact retail object streams.
    // Validate the bytes that will actually be read before passing them to those routines.
#ifdef __APPLE__
    unsigned char hash[CC_SHA1_DIGEST_LENGTH];
    constexpr unsigned len = sizeof(hash);
    require(CC_SHA1(rom.data(), static_cast<CC_LONG>(rom.size()), hash) != nullptr, "Cannot identify cartridge");
#else
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned len = 0;
    require(EVP_Digest(rom.data(), rom.size(), hash, &len, EVP_sha1(), nullptr) == 1 && len == 20,
            "Cannot identify cartridge");
#endif
    constexpr char digits[] = "0123456789abcdef";
    std::string id;
    for (unsigned i = 0; i < len; ++i) {
        id += digits[hash[i] >> 4];
        id += digits[hash[i] & 15];
    }
    require(id == G3_COURSE_SHA1, "The native course runtime requires the matching USA A2DE dump");
    readWipe();
    readPlayerMotion();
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

Pipe Course::Entrance::pipe() const {
    switch (type) {
        case 3:
        case 16:
            return Pipe::Up;
        case 4:
        case 17:
            return Pipe::Down;
        case 5:
        case 18:
            return Pipe::Left;
        case 6:
        case 19:
            return Pipe::Right;
        default:
            return Pipe::None;
    }
}

Course::Spawn Course::Entrance::position() const {
    // ComputeEntryPositionAndSetSlotBit uses positive Y up. Our course
    // coordinates are positive down and all entry offsets are whole pixels.
    auto &offset = gEntranceTypeOffsets[type < 22 ? type : 0];
    return {x + ((offset[0] + ((flags & 0x40) ? 0 : offset[2])) >> 12), y - (offset[1] >> 12)};
}

const Course::Entrance *Course::find(unsigned id) const {
    for (const auto &entry : entrances) {
        if (entry.id == id) {
            return &entry;
        }
    }
    return nullptr;
}

void Cartridge::load(Address address, Course &c, std::optional<unsigned> entrance) const {
    const unsigned index = address.index();
    auto area = file(gCourseTableFileIds[index]);
    auto block = [&](unsigned i) { return slice(area, dword(area, i * 8), dword(area, i * 8 + 4)); };
    auto settings = block(0);
    c.startTime = word(settings, 4);
    unsigned set = word(settings, 12);
    auto &t = c.terrain;
    std::memset(&t, 0, sizeof(t));
    // Seeded coins and terrain rectangles share the same indexed store.
    std::copy_n(gTileFlagsBelow100, 256, t.flags);
    copy(file(lookup(gTileFlagFileIds, set)), t.flags + 0x100, 0xc00);
    copy(file(FILE_BG_CHK_NOHARASUBUNITCHANGEDATA_BIN), t.flags + 0x400, 0x800);
    static_assert(gTileFlagsBelow100[0] == 0);
    c.pickups.beginDecode();
    std::memcpy(t.wipe, wipe.data(), sizeof(t.wipe));
    std::memcpy(t.iris, iris.data(), sizeof(t.iris));
    auto view = block(7);
    auto entries = block(5);
    require(view.size() >= 16 && entries.size() >= 20, "Area lacks a view or entrance");
    c.address = address;
    c.music = c.openingCourse() && address.area == 1 ? readSurfaceCues(file(3)) : MusicCues{};
    c.entrances.clear();
    for (size_t i = 0; i + 20 <= entries.size(); i += 20) {
        auto e = entries.subspan(i, 20);
        // ResolveEntryAtPositionForSlot with the single-player slot. Leave
        // path pipes, stored entries and level changes to their own handlers.
        bool direct = !(e[15] & (0x80 | 8 | 4)) && !e[17] && !e[19] &&
                      (!e[9] || ((!e[10] || e[10] == address.course) && (!e[11] || e[11] == address.world)));
        unsigned dest = direct ? (e[9] ? e[9] : address.area) : 0;
        c.entrances.push_back(
            {word(e, 0), word(e, 2), e[8], e[18], e[14], e[15], dest, e[12], {word(e, 4), word(e, 6)}});
    }
    // Some ghost house doors use standing entries. The floor tile
    // still accepts Up, including behind the World 5 breakable wall.
    bool backtrack = c.fingerHouse() && address.area == 2;
    bool manor = c.winterHouse() && address.area == 1;
    if (backtrack || manor) {
        for (auto &e : c.entrances) {
            bool door = backtrack ? e.id == 4 || e.id == 5 : e.targetArea == 2 && e.targetId == 1;
            if (door && !e.type && e.targetArea) {
                e.type = 2;
            }
        }
    }
    // The floor at the castle exit accepts Up even though its
    // destination uses a standing entrance.
    if (c.swingHall()) {
        for (auto &e : c.entrances) {
            if (!e.type && e.targetArea == 2 && !e.targetId) {
                e.type = 2;
            }
        }
    }
    c.pipePoints.clear();
    if ((c.skyPipes() && address.area == 2) || (c.turntableHouse() && address.area <= 2)) {
        // Path entrances repurpose the area and course bytes for direction
        // and path ID. Keep the two ends on one copy of the point list.
        auto paths = block(10);
        for (size_t j = 0; j + 8 <= paths.size(); j += 8) {
            auto id = word(paths, j);
            Course::Entrance *ends[2]{};
            for (size_t k = 0; k < c.entrances.size(); ++k) {
                auto e = entries.subspan(k * 20, 20);
                if ((e[15] & 8) && e[10] == id && e[9] <= 1 && c.entrances[k].pipe() != Pipe::None) {
                    // The one-way turntable pipe marks the far end as
                    // exit-only and leaves its direction byte at zero.
                    unsigned end = c.turntableHouse() && (e[15] & 0x80) ? 1 : e[9];
                    ends[end] = &c.entrances[k];
                }
            }
            if (!ends[0] || !ends[1]) {
                continue; // Not a pair of pipe endpoints.
            }
            int count = word(paths, j + 4);
            require(count >= 2, "Missing pipe path endpoint");
            auto points = slice(block(12), word(paths, j + 2) * 16, count * 16);
            int first = int(c.pipePoints.size());
            for (int i = 0; i < count; ++i) {
                Course::Spawn p{word(points, i * 16), word(points, i * 16 + 2)};
                if (i) {
                    auto prev = c.pipePoints.back();
                    require(prev.x == p.x || prev.y == p.y, "Expected straight pipe segments");
                }
                c.pipePoints.push_back(p);
            }
            for (int i : {0, 1}) {
                auto &e = *ends[i];
                // StartExitPipeByCode uses the endpoint bits. Path 12's
                // side opening faces right despite its left-entry type.
                constexpr unsigned exitTypes[]{4, 6, 3, 5};
                auto code = word(points, i * (count - 1) * 16 + 14);
                require(code < 4, "Unknown pipe exit direction");
                // A one-way path starts inside the mouth. Keep the
                // authored side entrance for collision in that case.
                bool oneWay = c.turntableHouse() && (ends[1 - i]->flags & 0x80);
                if (!oneWay) {
                    // Keep the narrow mouth for the contact probe. Path
                    // exits use the long animation even at a Mini pipe.
                    constexpr unsigned shortTypes[]{17, 19, 16, 18};
                    e.type = e.shortPipe() ? shortTypes[code] : exitTypes[code];
                }
                auto p = c.pipePoints[first + i * (count - 1)];
                auto at = e.position();
                // Upward path exits begin 32 pixels below the rim.
                if (e.shortPipe() && e.pipe() == Pipe::Up) {
                    at.y += 16;
                }
                require(((at.x == p.x && at.y == p.y) || (oneWay && at.x == p.x && at.y == p.y + 16)) &&
                            ends[1 - i]->view == e.view,
                        "Invalid pipe endpoints");
                if (!(e.flags & 0x80)) {
                    e.targetArea = address.area;
                    e.targetId = ends[1 - i]->id;
                    e.pathStart = first + i * (count - 1);
                    e.pathSteps = i ? 1 - count : count - 1;
                }
            }
        }
    }
    auto start = c.find(entrance.value_or(settings[0]));
    require(start || !entrance, "No such entrance in this area");
    if (!start) {
        start = &c.entrances.front();
    }
    // The same view also has a standing entrance for backtracking.
    c.slideChute = start->slideEntry() || (c.sewerCourse() && std::ranges::any_of(c.entrances, [&](const auto &e) {
                                               return e.view == start->view && e.slideEntry();
                                           }));
    c.spawnId = start->id;
    c.spawnX = start->x;
    c.spawnY = start->y;
    auto rect = view.first(16);
    for (size_t i = 0; i + 16 <= view.size(); i += 16) {
        if (view[i + 8] == start->view) {
            rect = view.subspan(i, 16);
            break;
        }
    }
    c.left = word(rect, 0);
    c.top = word(rect, 2);
    c.width = word(rect, 4);
    c.wrapMask = (word(settings, 2) & 0x20) && !c.left && c.width == 256 ? 0xfffff : -1;
    c.height = word(rect, 6);
    c.viewId = rect[8];
    // ResolveEntryAtPositionForSlot probes the mouth's coordinates. The
    // view byte selects an arrival camera, which may be in a different
    // room (the 3-2 ceiling pipe points to the secret flag's view).
    c.passages.clear();
    for (unsigned i = 0; i < c.entrances.size(); ++i) {
        const auto &e = c.entrances[i];
        if (!e.targetArea) {
            continue;
        }
        // A mouth may straddle the top of the view (World 1 Castle).
        bool local = (e.door() || e.pipe() != Pipe::None)
                         ? e.x >= c.left && e.x < c.left + c.width && e.y + 16 > c.top && e.y < c.top + c.height
                         : e.view == c.viewId && c.brickCourse() && !e.type && e.targetArea == 2;
        if (local) {
            c.passages.push_back(i);
        }
    }
    auto actors = block(6);
    c.objects = actors.size() / 12;
    c.walkers.clear();
    c.ceilingPipes.clear();
    c.walkerPipe.reset();
    c.seesaws.clear();
    c.swings.clear();
    c.wheelTracks.clear();
    c.liftTracks.clear();
    c.cloudSpans.clear();
    c.mushrooms.clear();
    c.heightMushrooms.clear();
    c.pulses.clear();
    c.posts.clear();
    c.launchers.clear();
    c.springs.clear();
    c.pulleys.clear();
    c.platforms.clear();
    c.cloudZones.clear();
    c.tornadoes.clear();
    c.batteries.clear();
    c.bulletZones.clear();
    c.pipePlants.clear();
    c.arrows.clear();
    c.manholes.clear();
    c.beetles.clear();
    c.snails.clear();
    c.swoopers.clear();
    c.currents.clear();
    c.angledCoins.clear();
    c.fish.clear();
    c.fishZones.clear();
    c.bobOmbs.clear();
    c.bombPipes.clear();
    c.ceilingSpinies.clear();
    c.drawbridges.clear();
    c.wigglers.clear();
    c.webs.reset();
    c.swamp.reset();
    std::shared_ptr<Course::WebRoom> webs;
    if (c.scuttleCourse() || c.swampCourse()) {
        webs = std::make_shared<Course::WebRoom>();
    }
    c.bumpers.clear();
    c.sharkZones.clear();
    c.sharkAmbushes.clear();
    c.morays.reset();
    std::shared_ptr<Course::MorayRoom> morays;
    c.chaseZones.clear();
    c.whirlpools.clear();
    c.drain.reset();
    c.striders.clear();
    c.surfaceJumpers.clear();
    c.spinyFishZones.clear();
    c.chomps.clear();
    c.bloopers.clear();
    c.boos.clear();
    c.balloons.clear();
    c.turntables.clear();
    c.pumpkins.clear();
    c.crows.clear();
    c.broozers.clear();
    c.kelp.clear();
    c.bitePath.clear();
    c.rightSigns.clear();
    c.groundPlants.clear();
    c.plantHeads.clear();
    c.shootingPoses.clear();
    c.gates.clear();
    c.sideExits.clear();
    c.entranceZones.clear();
    c.upperStop.reset();
    c.chuteCorner.reset();
    c.scrollLimits.clear();
    c.redSwitch.reset();
    c.redTiles.clear();
    c.lifts.clear();
    c.scrollPath.clear();
    c.snake = {};
    c.retrySegment = 0;
    c.bellows.reset();
    c.ironBalls.clear();
    c.skewers.clear();
    c.regions.clear();
    c.spikeBalls.clear();
    c.burners.clear();
    c.firebars.clear();
    c.pendulum.reset();
    c.vines.clear();
    auto rails = c.dryHall() ? std::make_shared<Course::RailHall>() : nullptr;
    if (rails) {
        rails->initialFlags = word(settings, 0x18) & 7;
    }
    c.rails = rails;
    c.leadRamp.reset();
    c.wheels.clear();
    c.squares.clear();
    c.shaftLift.reset();
    c.wavePath.clear();
    c.shiftingLifts = {};
    c.toggles.clear();
    c.roulette.reset();
    c.jumpBoard.reset();
    c.hoppers.clear();
    c.boomerangBro.reset();
    c.brothers.clear();
    c.kabombs.clear();
    c.spiked.clear();
    c.ropes.clear();
    c.lava.reset();
    c.lavaSpeed = 0;
    c.poison.reset();
    c.rollingLogs.clear();
    c.shootingPipes = false;
    c.decks.clear();
    c.thwomps.clear();

    c.bubbles.clear();
    c.ring.reset();
    c.stones.clear();
    c.dryBones.clear();
    c.cannons.clear();
    c.netPanels.clear();
    c.smallNet = false;
    c.netKoopas.clear();
    c.sparks.clear();
    c.playerHands = playerHands;
    c.koopas.clear();
    c.goal.reset();
    c.towerBoss.reset();
    c.islets.clear();
    c.tiltPlatform.reset();
    c.bridge.reset();
    c.warp.reset();
    auto spawnZone = [&](unsigned id, int altitude) -> std::optional<Course::SpawnZone> {
        auto zones = block(8);
        for (size_t i = 0; i + 12 <= zones.size(); i += 12) {
            if (zones[i + 8] == id) {
                int left = word(zones, i), top = word(zones, i + 2);
                return Course::SpawnZone{left, top, left + word(zones, i + 4), top + word(zones, i + 6), altitude};
            }
        }
        return {};
    };
    c.snow.reset();
    if (c.snowCourse()) {
        readSnowSpike(c.snow.emplace());
    }
    // Match the boss flag to KoopaJrDemo before the visibility filter.
    auto castle = [&](Course::CastleArena &arena, unsigned kind, unsigned demo, int offset) {
        unsigned signal = 0, listener = 0;
        for (size_t i = 0; i < c.objects; ++i) {
            auto entry = actors.subspan(i * 12, 12);
            int x = 16 * word(entry, 2), y = 16 * word(entry, 4);
            if (word(entry, 0) == kind) {
                arena.home = {x + offset, y + (kind == 0xe5 || kind == 0x15 ? 16 : 0)};
                listener = word(entry, 6);
            } else if (word(entry, 0) == 0x27) {
                require((dword(entry, 8) & 15) == demo, "Unsupported castle demo");
                if (auto zone = spawnZone((dword(entry, 8) >> 20) & 255, 0)) {
                    require(zone->right - zone->left == (demo == 1   ? 432
                                                         : demo == 3 ? 384
                                                                     : 288),
                            "Invalid castle width");
                    arena.left = zone->left + (demo == 1 ? 48 : 16);
                }
                arena.trigger = x -
                                (demo == 1   ? 0x110
                                 : demo == 2 ? 0x60
                                 : demo == 3 ? 0xc0
                                 : demo == 5 ? 0x80
                                             : 0x70) +
                                1;
                signal = word(entry, 6);
            } else if (word(entry, 0) == 0x81) {
                arena.marker = {x - 8, y + 16};
            }
        }
        // The tank has no fixed arena. Its door demo moves the tank back
        // 0x160 pixels and the scroll limit then follows the chassis.
        if (demo == 5) {
            arena.home.x -= 0x160;
            arena.left = arena.marker.x - 232;
        }
        require(signal && signal == listener && arena.left &&
                    arena.marker.x == arena.left + (demo == 1   ? 344
                                                    : demo == 3 ? 328
                                                                : 232),
                "Missing castle actors");
    };
    c.hangTracks.reset();
    if (c.cliffCourse() || c.brothersCourse() || (c.firebarCourse() && c.viewId != 2)) {
        auto tracks = std::make_shared<Course::HangTracks>();
        readHangTracks(*tracks);
        c.hangTracks = std::move(tracks);
    }
    c.thunderArena.reset();
    if (c.thunderRoom()) {
        auto arena = std::make_shared<Course::ThunderArena>();
        castle(*arena, 0x2f, 1, 0);
        readThunder(*arena);
        c.thunderArena = std::move(arena);
    }
    std::shared_ptr<Course::KuriboArena> kuribo;
    if (c.kuriboRoom()) {
        kuribo = std::make_shared<Course::KuriboArena>();
        castle(*kuribo, 0x15, 3, 8);
        kuribo->right = kuribo->left + 352;
        readKuribo(*kuribo);
    }
    c.kuriboArena = kuribo;
    c.peteyArena.reset();
    if (c.peteyRoom()) {
        auto arena = std::make_shared<Course::PeteyArena>();
        castle(*arena, 0xe5, 2, 0);
        readPetey(*arena);
        c.peteyArena = std::move(arena);
    }
    c.tankArena.reset();
    if (c.tankRoom()) {
        castle(c.tankArena.emplace(), 0x1e, 5, 0);
    }
    c.skipperArena.reset();
    if (c.skipperRoom()) {
        auto &arena = c.skipperArena.emplace();
        castle(arena, 0x41, 4, 48);
        readSkipper(arena);
    }
    c.sandArena.reset();
    if (c.mummyRoom()) {
        auto &arena = c.sandArena.emplace();
        unsigned signal = 0, listener = 0;
        for (size_t i = 0; i < c.objects; ++i) {
            auto entry = actors.subspan(i * 12, 12);
            int x = 16 * word(entry, 2), y = 16 * word(entry, 4);
            switch (word(entry, 0)) {
                case 0x127:
                    arena.trigger = x + 56;
                    arena.home = {x, y + 8};
                    signal = word(entry, 6);
                    break;
                case 0x27:
                    listener = word(entry, 6);
                    break;
                case 0x81:
                    arena.marker = {x - 8, y + 16};
                    break;
            }
        }
        require(signal && signal == listener && arena.marker.x, "Missing sand arena actors");
        readSandWorm(arena);
    }
    // In the bridge rooms the boss and some triggers originate
    // outside the visible rectangle. Resolve their event links at load.
    if ((address.world == 1 && address.course == 8 && address.area == 3) || c.dryBridge()) {
        Course::Bridge bridge{};
        bridge.dry = c.dryBridge();
        unsigned event = 0, button = 0, visitor = 0, release = 0;
        for (size_t i = 0; i < c.objects; ++i) {
            auto entry = actors.subspan(12 * i, 12);
            int x = 16 * word(entry, 2), y = 16 * word(entry, 4);
            unsigned link = word(entry, 6), settings = dword(entry, 8);
            switch (word(entry, 0)) {
                case 0xea:
                    if (!link && settings == 0x1f0000) {
                        c.lava = y;
                    }
                    break;
                case 0x27:
                    if (bridge.dry && settings == 7) {
                        visitor = link;
                        bridge.floor = y + 16;
                        if (auto zone = spawnZone(0, 0)) {
                            bridge.trigger = zone->left + 104;
                        }
                    }
                    break;
                case 0x3f:
                case 0x3a:
                    if (!settings && (word(entry, 0) == 0x3f) == bridge.dry) {
                        release = link & 255;
                        bridge.boss = {x + 8, y + 16};
                        event = link >> 8;
                    }
                    break;
                case 0x29:
                    if (settings == 0x100010) {
                        bridge.button = {x + 16, y + 16};
                        button = link;
                    }
                    break;
                case 0x44:
                    bridge.floor = y + 16;
                    bridge.trigger = x + 56;
                    break;
            }
        }
        require(button && event == button && bridge.floor && bridge.trigger &&
                    (bridge.dry ? (visitor && visitor == release) : c.lava.has_value()),
                "Missing castle bridge actors");
        c.bridge = bridge;
    }
    if (c.finalArena()) {
        Course::Bridge bridge{};
        for (size_t i = 0; i < c.objects; ++i) {
            auto entry = actors.subspan(12 * i, 12);
            int x = 16 * word(entry, 2), y = 16 * word(entry, 4);
            switch (word(entry, 0)) {
                case 0x23: // PotKoopaJr releases KoopaNewThird at its own position.
                    bridge.boss = {x + 8, y + 16};
                    bridge.trigger = bridge.boss.x - 160;
                    break;
                case 0x29: // TileClearSwitch, leftward row at the switch height.
                    require(word(entry, 6) && dword(entry, 8) == 1, "Unexpected final bridge switch");
                    bridge.button = {x + 16, y + 16};
                    bridge.floor = bridge.button.y;
                    break;
                case 0x1d:
                    bridge.captive = {x + 16, y + 16};
                    break;
            }
        }
        auto zone = spawnZone(0, 0);
        require(zone && zone->left > c.left && zone->left < bridge.trigger && zone->right == bridge.button.x + 8 &&
                    bridge.boss.y == bridge.floor && bridge.boss.x < bridge.button.x && bridge.captive.y > c.top &&
                    bridge.captive.x > bridge.boss.x,
                "Invalid final bridge layout");
        bridge.arenaLeft = zone->left;
        c.bridge = bridge;
    }
    c.checkpoint.reset();
    c.starCoins.clear();
    c.placedCoins.clear();
    c.cameraFence.reset();
    c.leftStops.clear();
    c.water.reset();
    c.barrelCenters.clear();
    c.growingBlocks.clear();
    c.underwater = false;
    c.waterSwitch.reset();
    c.upperWaterSwitch.reset();
    c.dunes.clear();
    c.sandSwitches.clear();
    c.stripBlocks.clear();
    c.bricks = {};
    c.blueTiles.clear();
    c.stairs = {};
    c.doorBackgrounds.clear();
    c.fingers.clear();
    c.dippingSurface.reset();
    c.waveFloor.reset();
    c.fingerTarget.reset();
    c.flyingCoin.reset();
    c.flyingRow.clear();
    unsigned doorEvent = 0;
    unsigned placed = 0;
    for (size_t i = 0; i < c.objects; ++i) {
        auto entry = actors.subspan(i * 12, 12);
        int x = 16 * word(entry, 2), y = 16 * word(entry, 4);
        if (c.shiftingShaft() && word(entry, 0) == 0x114 && !word(entry, 6) && dword(entry, 8) == 0x20000000) {
            // ScrollEdgeMarker records a bottom edge one tile below the sprite.
            c.cameraFence = {x, y + 16};
        }
        if ((c.wheelRoom() || c.ghostHouse() || rails) && word(entry, 0) == 0x114 && !word(entry, 6) &&
            !(dword(entry, 8) & 1)) {
            // ScrollEdgeMarker ends at y. In the single-height hall its
            // top coincides with the viewport top. Keep the lower edge
            // for the passage underneath it. The shafts use the top.
            c.cameraFence = {x + 16, rails ? y : y - int(dword(entry, 8) & 0xff0)};
        } else if (c.ghostHouse() && word(entry, 0) == 0x114 && !word(entry, 6) && dword(entry, 8) == 0x101) {
            // The upper landing has a left stop, ending at this marker.
            c.leftStops.push_back({x - 1, c.top, y});
        }
        // Sliding walls often start outside the room and enter it later.
        if (word(entry, 0) == 0x12a && !word(entry, 6)) {
            Course::Stone stone(x, y, dword(entry, 8));
            if (stone.intersects(c.left, c.top, c.left + c.width, c.top + c.height)) {
                c.stones.push_back(stone);
            }
        }
        if ((webs || c.tankHall() || c.crusherTower() || c.crusherArena()) && !word(entry, 6)) {
            auto kind = word(entry, 0);
            if (kind == 0x47 || kind == 0x48 || kind == 0x129) {
                auto settings = dword(entry, 8);
                require(!(settings & 0x10000000), "Unexpected gated castle platform");
                Course::Stone mover(x, y, settings, kind == 0x47);
                if (mover.intersects(c.left, c.top, c.left + c.width, c.top + c.height)) {
                    c.stones.push_back(mover);
                }
            }
        }
        bool flying = c.duneCourse() && word(entry, 0) == 0xba;
        if ((word(entry, 0) == 0x94 || flying) && !word(entry, 6) && !dword(entry, 8)) {
            c.walkers.push_back({x + 8, y + 16, flying});
        }
        // Coin::TryInitOnCreate and StarCoin::TryInitOnCreate use different depth fields.
        // Only placed coins with depth index one belong to the far side.
        // In 6-4 the aligned coins use the tile path below. Only offset
        // coins need their own pickup state across pipe transfers.
        if (word(entry, 0) == 0x39 && !word(entry, 6) &&
            (((c.sewerRoom() || c.climbingTower() || c.iceCave() || c.deepSwamp()) &&
              (!dword(entry, 8) || (c.climbingTower() && dword(entry, 8) == 0x100))) ||
             ((c.firebarCourse() || c.spinCliffs() || c.swampCourse() || c.wheelBonus()) && dword(entry, 8) &&
              !(dword(entry, 8) & ~0x1100000u)))) {
            require(placed < Course::placedCapacity, "Too many placed coins in area");
            require(x < 8192 && y < 4096, "Placed coin outside tile map");
            if (x >= c.left && y >= c.top && x < c.left + c.width && y < c.top + c.height) {
                auto param = dword(entry, 8);
                c.placeCoin(x / 16, y / 16, placed, param == 0x100, param & 0x1000000, param & 0x100000);
            }
            ++placed;
            continue;
        }
        // Overhead, return and quicksand EntranceColliders
        // sit outside the actor filter. Width and height are stored minus one.
        // The hidden vine in 1-1 enables climbing only after the block
        // is hit. Its overhead destination still needs to load at startup.
        if (((address.world == 8 && address.course == 1) || c.volcanoShaft() || c.hasVine() || c.tornadoCourse() ||
             c.springBonus() || (c.openingCourse() && address.area == 1) || c.tideClouds() ||
             (c.tideCourse() && c.viewId == 1)) &&
            word(entry, 0) == 0x9b && !word(entry, 6)) {
            auto param = dword(entry, 8);
            unsigned target = (param >> 20) & 15;
            int right = x + 16 * (1 + int((param >> 8) & 15));
            int bottom = y + 16 * (1 + int((param >> 4) & 15));
            // The sand pit at the bottom of 6-A leads to a normal spawn
            // above the bonus room, unlike the overhead vine and pipe exits.
            bool drop = c.tornadoCourse() && target == 2 && y + 16 == c.top + c.height;
            // Only 6-2 currently models the launch hold. The wrapping
            // shaft in 8-6 still uses its existing side-exit timing.
            if (drop || (address.area == 1 && target == 2 && bottom <= c.top) ||
                (address.area == 2 && target == 1 && y >= c.top + c.height)) {
                c.entranceZones.push_back({x, y, right, bottom, target, param & 15, bool(param & 0xf000000),
                                           ((param >> 16) & 3) == 1, drop || target == 1,
                                           c.tideCourse() && ((param >> 16) & 3) == 3});
            }
            continue;
        }
        // Side exits are placed one tile outside the view. Read these
        // before filtering ordinary in-view actors. The upper field
        // selects the destination area for a return through a pipe.
        if (word(entry, 0) == 0x9b && !word(entry, 6) &&
            (x + 16 == c.left || x == c.left + c.width) && y >= c.top && y + 32 <= c.top + c.height) {
            unsigned param = dword(entry, 8), id = param & 15;
            auto exit = c.find(id);
            // Same-area walking exits encode height minus one in tiles.
            // The Tower opening is three tiles tall, the sewer links two.
            if (((param >> 4) == 1 || (param >> 4) == 2) && exit && exit->type == 0 && exit->view != c.viewId) {
                auto height = std::uint8_t(16 * (1 + (param >> 4)));
                if (y + height <= c.top + c.height) {
                    c.sideExits.push_back({y, id, x < c.left, address.area, false, height});
                }
            } else if (c.blockCourse() && (param >> 4) == 0x20001) {
                // The path under the pipe opens onto a standing entrance
                // in a different area, without a pipe traversal.
                c.sideExits.push_back({y, id, x < c.left, param >> 20});
            } else if (c.sewerRoom() && ((param >> 4) == 0x10002 || (param >> 4) == 0x10001)) {
                // The upper sewer exit is two tiles high. Its destination
                // is a pipe in area 1, just like the three-tile lower exit.
                c.sideExits.push_back({y, id, x < c.left, param >> 20, true});
            }
        }
        unsigned kind = word(entry, 0);
        // FlyingBlock::TryInitOnCreate mode 2 keeps the horizontal
        // position fixed. The vertical wave still runs in this mode.
        if (kind == 0x122 && c.skySpin() && !word(entry, 6) && dword(entry, 8) == 0x2000 &&
            x >= c.left && x < c.left + c.width && y >= c.top && y < c.top + c.height) {
            c.flyingCoin = {{x + 8, y + 16}, true};
        }
        if (kind == 0x122 && c.tideClouds() && !word(entry, 6) && (dword(entry, 8) == 0 || dword(entry, 8) == 3)) {
            // FlyingBlock kind 0 gives a coin, kind 3 gives a 1-Up.
            c.flyingRow.push_back({{x + 8, y + 16}, dword(entry, 8) == 3});
            continue;
        }
        if (c.turntableHouse()) {
            if (x < c.left || x >= c.left + c.width || y < c.top || y >= c.top + c.height) {
                continue;
            }
            auto event = word(entry, 6);
            auto param = dword(entry, 8);
            if (kind == 0x100 && !event && param == 0x10010) {
                c.turntables.push_back({x + 8, y});
            } else if (kind == 0xf8 && !event && (param & 0xffff00ffu) == 0x10000) {
                auto zones = block(8);
                auto count = c.balloons.size();
                for (size_t offset = 0; offset + 12 <= zones.size(); offset += 12) {
                    auto rect = zones.subspan(offset, 12);
                    if (rect[8] == ((param >> 8) & 255)) {
                        int l = word(rect, 0), t = word(rect, 2);
                        c.balloons.push_back({{x + 8, y + 8}, l, t, l + word(rect, 4), t + word(rect, 6)});
                        break;
                    }
                }
                require(c.balloons.size() > count, "Missing Balloon Boo zone");
            } else if (kind == 0x42 && event == 1 && param == 0x100) {
                c.sandSwitches.push_back({{x, y, 0}, false, false, false, true});
            } else if (kind == 0x6b && event == 11 && !param) {
                // One-shot floor switch in the lower door room.
                c.sandSwitches.push_back({{x, y, event}, false, false, true});
            } else if (kind == 0xe8 && event == 11 && (param & ~1u) == 0x1000040) {
                c.stripBlocks.push_back({{x + 8, y - 120}, bool(param & 1)});
            } else if (kind == 0x6c && ((event == 2 && param == 0x1000100) || (event == 3 && param == 0x1030100))) {
                c.redSwitch = {x, y};
            }
        }
        if (c.fingerHouse()) {
            if (x < c.left || x >= c.left + c.width || y < c.top || y >= c.top + c.height) {
                continue;
            }
            unsigned event = word(entry, 6), param = dword(entry, 8);
            if (kind == 0x124 && event && event <= 255 && param < 256) {
                // FlagEntrance stores an entry ID in its settings. All
                // five hub destinations use standing starts in this area.
                require(c.find(param) && (!doorEvent || doorEvent == event), "Unknown Ghost House door");
                doorEvent = event;
                auto index = unsigned(c.entrances.size());
                c.entrances.push_back({x, y, 256 + index, c.viewId, 2, 0, address.area, param, {}, true});
                c.passages.push_back(index);
            } else if (kind == 0x123 && param == 0x100000 && event) {
                c.sandSwitches.push_back({{x, y - 16, event}, false, true, false, false, true});
            } else if (kind == 0x6b && param == 0x100 && event) {
                c.sandSwitches.push_back({{x, y, event}, false});
            } else if (kind == 0x42 && !event && param == 0x100) {
                c.sandSwitches.push_back({{x, y, 0}, false, false, false, true});
            } else if (kind == 0x122 && event == 1 && param == 0x10110004) {
                c.fingerTarget = {{x + 8, y + 16}, false};
                c.sandSwitches.push_back({{x, y - 16, event}, false, true});
            } else if (kind == 0x122 && param == 0x10120001 && !event) {
                // The second group of hands tracks a hidden power-up.
                c.fingerTarget = {{x + 8, y + 16}, true};
            } else if (kind == 0xce && !event && !param) {
                // gProcessKindsByKindIndex maps 0xce to SineWaveSurface.
                // gKindIndexRows offsets the bottom of its strip by one tile.
                c.waveFloor = {x, y + 16};
            } else if (kind == 0x116 && !event && param < 256) {
                // DippingSurface::TryInitOnCreate packs dimensions minus one.
                c.dippingSurface = {x, y, (param & 15) + 1, ((param >> 4) + 1) * 16};
            } else if (kind == 0x109 && (param == 1 || param == 2) && !event) {
                c.fingers.push_back({x + 16, y + 16});
            } else if (kind == 0x44 && event == 1 && param == 0x10000602) {
                c.lifts.push_back({Course::Lift::Vertical, x, y, 48, 96, -1, 0x1000});
            }
        }
        // CloudPlatform's first control point lies eight pixels left of
        // the sprite. The wide landing cloud begins outside the view.
        if (kind == 0x143 && (c.vineRoom() || c.railClouds() || c.switchbackCourse() || c.treetopBonus() || c.tideClouds()) &&
            !word(entry, 6) && dword(entry, 8) <= 15) {
            unsigned spans = 4 + 2 * dword(entry, 8);
            if (y >= c.top && y < c.top + c.height && x - 8 < c.left + c.width && x + int(spans) * 16 + 4 > c.left) {
                c.cloudSpans.push_back({x, y, spans});
            }
            continue;
        }
        // EntranceCollider sits below the submerged view. A type 10
        // arrival drops directly into the lower chamber without a pipe.
        if (kind == 0x9b && c.whirlpoolCourse() && y == c.top + c.height + 16 && x >= c.left && x < c.left + c.width &&
            !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            auto target = c.find(param & 15);
            if ((param & ~0xf0fu) == 0x10080000 && target && target->type == 10) {
                c.drain = {x, x + 16 * (1 + int((param >> 8) & 15)), y, target->id};
            }
        }
        if ((c.volcanoShaft() || c.swingCourse()) && kind == 0x11f && !word(entry, 6) && dword(entry, 8) == 2) {
            c.walkerPipe = Course::Spawn{x, y};
            continue;
        }
        // The controller is on the lower edge, outside the actor filter.
        // Surface::InitSurface encodes the rise in sixteenths of a
        // pixel. Exclude flag-controlled and oscillating variants.
        if (c.volcanoShaft() && kind == 0xea && y == c.top + c.height && !word(entry, 6)) {
            auto settings = dword(entry, 8);
            if ((settings & ~0x7fu) == 0x10f000 && (settings & 0x7f)) {
                c.lava = y;
                c.lavaSpeed = (settings & 0x7f) << 8;
            }
            continue;
        }
        // Sky plants can start above the view and drop onto a lift.
        int margin = c.skyLiftCourse() && (kind == 0x78 || kind == 0x7b) ? 48 : 0;
        if (kind == 0x31 && c.whirlpoolCourse()) {
            margin = 16; // Downward jet outlets extend into the view.
        }
        // The castle water controller sits two tiles left of its
        // viewport. Its height describes the entire hall.
        bool waterLine = kind == 0xe7 && c.skewerHall();
        // The shaft has launch channels outside both view edges. Only
        // iron balls start there, on ledges up to two tiles away.
        bool channel = c.liftTower() && (kind == 0x66 || kind == 0x73);
        // The last RectLift rotates up from a pivot below the viewport.
        int bottomMargin = rails && kind == 0x52 ? 32 : 0;
        if ((!waterLine && x < c.left - (channel ? 32 : 0)) || y < c.top - margin ||
            x >= c.left + c.width + (channel ? 48 : 0) || y >= c.top + c.height + bottomMargin) {
            continue;
        }
        if (kind == 0xe4) {
            auto row = dword(entry, 8);
            require(!c.roulette && !word(entry, 6) && row <= 1, "Unknown roulette block");
            c.roulette = {x + 8, y + 16, row == 1};
            continue;
        }
        if (c.snakeTower() && kind == 0x2e && !word(entry, 6)) {
            auto group = dword(entry, 8) & 15;
            require(group && group <= c.snake.starters.size(), "Unknown IronBallStarter group");
            c.snake.starters[group - 1] = {x + 8, y + 8};
        }
        if ((c.snakeTower() || c.snakeHall()) && kind == 0x12b && !word(entry, 6)) {
            // PathTileChain::TryInitOnCreate includes two moving ends.
            // The tower restarts one chain at the checkpoint. World 7
            // starts two independent chains on paths 0 and 2.
            unsigned param = dword(entry, 8);
            require(c.snakeHall() ? param == 0x10007000 || param == 0x10007020
                                  : param == 0x10005000 || (param & 0xff00ffffu) == 0x10005100,
                    "Unsupported Snake Block motion");
            auto paths = block(10);
            unsigned id = (param >> 4) & 15;
            while (paths.size() >= 8 && paths[0] != id) {
                paths = paths.subspan(8);
            }
            require(paths.size() >= 8, "Missing Snake Block path");
            auto points = slice(block(12), word(paths, 2) * 16, word(paths, 4) * 16);
            static_assert(gTileValueTable[13] == Course::SnakePath::tile);
            auto extra = id ? std::make_shared<Course::SnakePath>() : nullptr;
            auto &path = extra ? *extra : c.snake;
            path.length = ((param >> 12) & 15) + 3;
            unsigned start = (param >> 16) & 255;
            if (path.cells.empty()) {
                // InitDirectionCodes expands straight runs to one step
                // per tile. All segments in this path are axis aligned.
                for (size_t j = 0; j < points.size(); j += 16) {
                    Course::Spawn to{word(points, j), word(points, j + 2)};
                    require(!(to.x % 16 || to.y % 16) && to.x >= c.left && to.x + 16 <= c.left + c.width &&
                                to.y >= c.top && to.y + 16 <= c.top + c.height,
                            "Invalid Snake Block point");
                    if (path.cells.empty()) {
                        path.cells.push_back(to);
                    } else {
                        auto from = path.cells.back();
                        require(from.x == to.x || from.y == to.y, "Unexpected diagonal Snake Block path");
                        while (from.x != to.x || from.y != to.y) {
                            from.x += std::clamp(to.x - from.x, -16, 16);
                            from.y += std::clamp(to.y - from.y, -16, 16);
                            path.cells.push_back(from);
                        }
                    }
                }
            }
            require(start < points.size() / 16 && word(points, 16 * start) == x && word(points, 16 * start + 2) == y,
                    "Snake Block spawn off path");
            unsigned index = 0;
            for (unsigned j = 0; j < start; ++j) {
                int dx = int(word(points, 16 * j)) - int(word(points, 16 * j + 16));
                int dy = int(word(points, 16 * j + 2)) - int(word(points, 16 * j + 18));
                index += (std::abs(dx) + std::abs(dy)) / 16;
            }
            require(index + path.length <= path.cells.size(), "Incomplete Snake Block");
            for (unsigned j = 0; j < path.length; ++j) {
                const auto &at = path.cells[index + j];
                require(at.x == x + 16 * int(j) && at.y == y, "Expected horizontal Snake Block");
            }
            if (param & 0x100) {
                path.checkpoint = index;
            }
            if (extra) {
                c.snake.second = std::move(extra);
            }
        }
        // WCannon reads its destination from the actor even in the spare
        // 6-12 room. Loading that room directly does not add a map node.
        if (kind == 0x80) {
            unsigned target = dword(entry, 8) >> 28;
            require(target >= 5 && target <= 8 && !c.warp, "Unexpected world cannon");
            c.warp = Course::Warp{x + 24, y, target};
        }
        if (c.finalMaze() && (kind == 0x131 || kind == 0x132)) {
            // RegionPartMarker and its entries have a +8 Y spawn offset.
            // Each entry marks a wrong lane, one tile wide.
            unsigned param = dword(entry, 8), index = param & 15;
            require(index < 2 && !word(entry, 6), "Unknown final castle region");
            if (c.regions.size() <= index) {
                c.regions.resize(index + 1);
            }
            auto &part = c.regions[index];
            int bottom = y + 8;
            if (kind == 0x131) {
                require(!(param & 0x800) && !part.right, "Unexpected region direction or duplicate");
                part.left = x;
                part.right = x + int(param & 0xff0);
                part.top = bottom - int((param & 0xff000) >> 8);
                part.bottom = bottom;
            } else {
                part.gates.push_back({x, bottom - int(param & 0xf0), bottom});
            }
        }
        if (c.firebarCourse() || c.snakeTower() || c.finalMaze()) {
            unsigned param = dword(entry, 8);
            if (kind == 0x38 && !word(entry, 6) && !(param & ~0x111fu) && (param & 15)) {
                // Firebar1 uses a pivot eight pixels above its origin.
                int speed = param & 0x100 ? 0x100 : 0xc0;
                c.firebars.push_back({x + 8, y + 8, std::int16_t(param & 0x1000 ? -speed : speed),
                                      std::uint8_t(param & 15), bool(param & 16)});
            } else if (kind == 0x6c && word(entry, 6) == 1 && param == 0x1000100) {
                c.redSwitch = {x, y};
            }
        }
        if ((c.spikeTower() || c.snakeTower() || c.sewerRoom() || c.wheelBonus()) && kind == 0x114 && !word(entry, 6) &&
            (dword(entry, 8) & ~0xff0u) == 1) {
            // ScrollEdgeMarker limits the left edge only across its own rows.
            c.leftStops.push_back({x - 1, std::max(c.top, y - int(dword(entry, 8) & 0xff0)), y});
        }
        if (c.wigglerRide() && kind == 0x11f && !word(entry, 6) && dword(entry, 8) == 1) {
            c.ceilingPipes.push_back({x + 16, y + 32});
        }
        if (c.wigglerRide() && kind == 0x10d && !word(entry, 6) && !dword(entry, 8)) {
            // PathWiggler follows path zero along the bottom edge of the view.
            auto paths = block(10);
            require(paths.size() == 8 && !word(paths, 0) && !word(paths, 6) && word(paths, 4) >= 2,
                    "Unsupported Wiggler path");
            auto points = slice(block(12), word(paths, 2) * 16, word(paths, 4) * 16);
            for (size_t j = 0; j < points.size(); j += 16) {
                int px = word(points, j), speed = int(dword(points, j + 4)), step = int(dword(points, j + 8));
                auto bits = word(points, j + 14);
                require((c.wavePath.empty() || px > c.wavePath.back().x / 4096) &&
                            word(points, j + 2) == c.top + c.height && speed > 0 && step > 0 &&
                            (j + 16 == points.size() ? bits == 1 : bits == 0 || bits == 0x400),
                        "Unsupported Wiggler point");
                c.wavePath.push_back({px * 4096, speed, step, word(points, j + 12), bits == 0x400});
            }
        }
        if (c.shiftingShaft() && kind == 0xbb && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            require((param & ~0x100000u) == 2, "Unsupported shifting lift");
            c.shiftingLifts[param >> 20] = {x + 56, y + 8};
        }
        if (c.winterHouse() && kind == 0x12c && !word(entry, 6)) {
            // Kind 300 has zero placement offsets. SavageLift applies
            // the low nibble to the owner before creating its floor.
            c.shaftLift = {x, y + int(dword(entry, 8) & 15)};
        }
        if (c.snow && !word(entry, 6)) {
            auto &field = *c.snow;
            unsigned param = dword(entry, 8);
            switch (kind) {
                case 0x110:
                    field.branches.push_back({x + 8, y + 8, (param & 1) ? -1 : 1});
                    break;
                case 0x111:
                    field.spikes.push_back({x + 16, y + 32});
                    break;
                case 0x112:
                    // The owner is 128 px right of the first rendered
                    // midpoint. The two control points straddle it.
                    field.drifts.push_back({x, y + 16, 2 * ((param & 15) + 1)});
                    break;
                case 0x16:
                    // main/course_table.cpp selects the row with bit 4
                    // set only for a remembered (checkpoint) start.
                    field.hammerStarts[(param >> 4) & 1] = {x + 8, y + 16};
                    break;
                case 0x121:
                    if (!param) {
                        field.growing = {x + 8, y + 16};
                    }
                    break;
                case 0x122:
                    // FlyingBlock with a coin and hold selector 2.
                    // 0x75 is a map-dependent FlyingRandomBlock instead.
                    if (param == 0x200000) {
                        c.flyingCoin = {{x + 8, y + 16}, false};
                    }
                    break;
            }
        }
        if (webs && !word(entry, 6)) {
            unsigned settings = dword(entry, 8);
            if (kind == 0xe2) {
                require(settings == 1 || settings == 0x40 ||
                            (c.swampCourse() && (settings == 0x20 || settings == 0x30)),
                        "Unsupported Scuttlebug");
                int reach = settings == 1 ? 0 : (5 + int(settings >> 4)) * 16;
                webs->nests.push_back({x + 8, y, reach});
            } else if (kind == 0x11d) {
                auto zone = spawnZone(settings >> 8, 0);
                require(zone.has_value(), "Missing Scuttlebug zone");
                webs->zones.push_back(*zone);
            }
        }
        if ((c.sharkCourse() || c.morayCourse()) && address.area == 2 && kind == 0x10c && !word(entry, 6)) {
            require(!dword(entry, 8), "Unsupported bubble bumper");
            c.bumpers.push_back({x, y});
        }
        if (c.sharkCourse() && address.area == 2 && !word(entry, 6)) {
            auto param = dword(entry, 8);
            if (kind == 0xf7) {
                auto zone = spawnZone(param >> 8, 0);
                require(zone.has_value(), "Missing shark zone");
                c.sharkZones.push_back(*zone);
            } else if (kind == 0x43 && param == 3) {
                c.sharkAmbushes.push_back(x);
            }
        }
        if ((c.morayCourse() || c.eelCourse()) && address.area == 2 && !word(entry, 6) &&
            (kind == 0xfb || kind == 0x5c)) {
            if (!morays) {
                morays = std::make_shared<Course::MorayRoom>();
            }
            unsigned flags = dword(entry, 8);
            if (kind == 0xfb && c.eelCourse()) {
                // Unbound giants swim left at constant speed. Unlike
                // the World 8-3 pursuer, several can be alive at once.
                require(flags == 0x10, "Unsupported crossing moray");
                morays->eels.push_back({x, y + 32, false, true, false, true});
            } else if (kind == 0xfb) {
                require(flags == 0x10000, "Unsupported giant moray");
                auto zone = spawnZone((flags >> 8) & 255, 0);
                require(zone.has_value(), "Missing moray trigger");
                morays->zone = *zone;
                morays->home = {x, y + 32};
            } else {
                require(flags == 0 || flags == 0x10 || flags == 0x10000 || flags == 1 || flags == 0x11,
                        "Unsupported moray");
                morays->eels.push_back({x + 16, y + 16, bool(flags & 1), bool(flags & 16), bool(flags >> 16)});
            }
        }
        if (c.beachCourse() && kind == 0x5d && !word(entry, 6)) {
            // Unrotated Yajirusi. The small sign shares the same base and model.
            auto settings = dword(entry, 8);
            if (settings == 1 || settings == 0x10001) {
                c.rightSigns.push_back({x + 8, y + 16, settings == 0x10001});
            }
        }
        if (c.striderCourse() && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            if (kind == 0x4f && param == 0x1010000) {
                // WheelLift size zero, half speed, clockwise.
                c.wheels.push_back({x + 8, y + 8, -0x80, true});
            } else if (kind == 0x74 && param <= 1) {
                c.striders.push_back({x + 8, param == 1});
            } else if (kind == 0x6c && param == 0x1000101) {
                c.redSwitch = {x, y, true};
            } else if (kind == 0xf6 && !param) {
                c.barrelCenters.push_back(x + 8);
            }
        }
        if ((c.jumpingFishCourse() || c.spinRiver()) && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            if (kind == 0x82 && !param) {
                c.surfaceJumpers.push_back({x + 8, y - 16});
            } else if (kind == 0x11b && !(param & ~0xff00u)) {
                if (auto zone = spawnZone(param >> 8, y + 16)) {
                    c.spinyFishZones.push_back(*zone);
                }
            }
        }
        if (c.coastCourse() && address.area == 2 && kind == 0x71 && !word(entry, 6) && !dword(entry, 8)) {
            c.chomps.push_back({x + 8, y + 16});
        }
        if (kind == 0x4d && c.whirlpoolCourse() && !word(entry, 6) && dword(entry, 8) <= 3) {
            int width = (1 + int(dword(entry, 8))) * 32;
            c.lifts.push_back({Course::Lift::Fall, x + 8 - width / 2, y, width, c.top + c.height + 32 - y, 1, 0});
        }
        if (kind == 0x69 && c.whirlpoolCourse() && !word(entry, 6) && dword(entry, 8) <= 1) {
            c.whirlpools.push_back({x + 8, y + 16, bool(dword(entry, 8))});
        }
        // ObjWakame uses an anchor four pixels below the tile.
        if ((c.sharkCourse() || c.coastCourse() || c.reefCourse() || c.whirlpoolCourse() || c.morayCourse() ||
             c.eelCourse()) &&
            address.area == 2 && kind == 0x60 && !word(entry, 6) && !dword(entry, 8)) {
            c.kelp.push_back({x + 8, y + 20});
        }
        if ((c.ghostHouse() || c.ghostSideRoom() || c.turntableHouse() || c.ghostStairwell() || c.winterHouse() ||
             c.fingerHouse() || c.graveyard()) &&
            kind == 0x11c && !word(entry, 6) && !dword(entry, 8)) {
            c.pumpkins.push_back({x + 8, y + 16});
        }
        if ((c.winterHouse() || c.brickCourse()) && kind == 0xed && !word(entry, 6) && !dword(entry, 8)) {
            c.broozers.push_back({x + 8, y + 16});
        }
        // Image-based BalloonTeresa. The large model and scripted
        // variants have separate movement, collision and resource rules.
        if ((c.ghostHouse() || c.ghostSideRoom() || c.turntableHouse() || c.ghostStairwell() || c.winterHouse() ||
             c.fingerHouse() || c.graveyard()) &&
            kind == 0x26 && !word(entry, 6) && !dword(entry, 8)) {
            c.boos.push_back({x + 8, y + 16});
        }
        // Single, initially visible Gesso. Flag-triggered groups and
        // the two segmented variants use different creation rules.
        if (c.reefCourse() && kind == 0xd3 && !word(entry, 6) && dword(entry, 8) <= 1) {
            c.bloopers.push_back({x + 8, y + 8, bool(dword(entry, 8))});
        }
        // Placed Pukupuku and BigPukupuku. Chasers, trail fish
        // and schools have different creation parameters.
        if (((c.beachCourse() && address.area == 2) || c.striderCourse()) && (kind == 0x1f || kind == 0xcf) &&
            !word(entry, 6)) {
            auto settings = dword(entry, 8);
            if (settings <= 1) {
                c.fish.push_back({x + 8, y + 16, kind == 0xcf, 0x800, settings == 1});
            } else if (kind == 0x1f && settings == 0x1000) {
                // Bob kind 1 selects the slower horizontal speed. The
                // plain palette suppresses vertical motion without a trail.
                c.fish.push_back({x + 8, y + 16, false, 0x400});
            }
        }
        if ((c.cliffCourse() || c.bombBattery()) && kind == 0xf1 && !word(entry, 6)) {
            // ObjRotCannon::TryInitOnCreate, fixed shot timing.
            auto param = dword(entry, 8);
            if (!(param & 0x10000000u)) {
                c.batteries.push_back({x + 8, y + 16, 0, uint8_t(1 + ((param >> 16) & 7)), uint8_t(param >> 8),
                                       uint8_t(param), uint8_t(param >> 20)});
                // Supports follow the next barrel above, falling back to
                // the nearest one below. Resolve this once at load time.
                auto &column = c.batteries.back();
                for (int i = 0; i < column.segments; ++i) {
                    int j = i;
                    while (j < column.segments && ((column.followers >> j) & 1)) {
                        ++j;
                    }
                    if (j == column.segments) {
                        j = i;
                        while (j > 0 && ((column.followers >> j) & 1)) {
                            --j;
                        }
                    }
                    column.leader[i] = j;
                }
            }
        }
        if ((c.batteryHall() || c.graveyard() || c.bombBattery()) && kind == 0x1b && !word(entry, 6)) {
            // KillerCannon::TryInitOnCreate reads the extension count
            // and direction as separate nibbles. The 0x2020 stands
            // in 7-5 have two extensions and still aim at the player.
            auto settings = dword(entry, 8);
            if (settings == 0 || settings == 0x10 || settings == 0x20 ||
                (c.bombBattery() && (settings == 0x100 || settings == 0x200 || settings == 0x2020))) {
                auto &mount = c.batteries.emplace_back(Course::Battery{x + 8, y + 17, int((settings >> 4) & 15)});
                unsigned direction = (settings >> 8) & 15;
                mount.fixedDirection = !direction ? 0 : direction == 1 ? -1 : 1;
            }
        }
        if ((c.graveyard() || c.bombBattery()) && !word(entry, 6) && !dword(entry, 8)) {
            if (kind == 0xfa && c.graveyard()) {
                c.crows.push_back({x + 8, y + 8});
            } else if (kind == 0xfc) {
                // The Magnum battery shifts its base half a tile to the left.
                c.batteries.push_back({x, y + 17, 0});
                c.batteries.back().magnum = true;
            }
        }
        if (c.skewerHall() && kind == 0x40 && !word(entry, 6)) {
            auto param = dword(entry, 8);
            if (param == 0x10) {
                c.whomps.push_back({x + 8, y + 16});
            } else if (param == 1) {
                require(!c.whompPatrol, "Multiple patrolling Whomps");
                c.whompPatrol = Course::Spawn{x + 8, y + 16};
            }
        }
        // gKindIndexRows maps the compact and full-count variants to the
        // same four directions. Compact records reuse the high delay nibble.
        bool compact = kind >= 0x104 && kind <= 0x107;
        if ((c.skewerHall() && (kind == 0x130 || kind == 0x133)) ||
            (c.spikeTower() && (compact || kind == 0x134 || kind == 0x135))) {
            auto param = dword(entry, 8);
            constexpr unsigned lengths[]{16, 7, 14, 10};
            unsigned length = compact ? (param >> 20) & 15 : 0;
            require(!word(entry, 6) && !(param & 0xe7000000) && length < std::size(lengths),
                    "Unsupported skewer group");
            bool horizontal = kind == 0x106 || kind == 0x107 || kind == 0x134 || kind == 0x135;
            bool negative = horizontal ? !(kind & 1) : kind & 1;
            unsigned mask = compact ? 255 : 4095;
            c.skewers.push_back({(horizontal ? y : x) + 32, (horizontal ? x : y) + (negative ? 0 : 16),
                                 (param >> 12) & mask, param & mask, negative, bool(param & 0x8000000), horizontal,
                                 bool(param & 0x10000000), lengths[length]});
        }
        if ((c.ironHall() || c.pipeMaze() || c.swingHall()) && kind == 0x118 && !word(entry, 6)) {
            auto settings = dword(entry, 8);
            if (settings == 0x00c0c006 || settings == 0x00c0ff18 || (c.swingHall() && settings == 0xf0ff20)) {
                c.leadRamp = {x, int(settings >> 16), int(settings & 0xff)};
            }
        }
        if ((c.ironHall() || c.batteryHall() || c.skewerHall() || rails) && kind == 0xad && !word(entry, 6)) {
            auto settings = dword(entry, 8);
            // PendulumChain ignores the starting amplitude and phase
            // when driven by a rider, including 3-Castle's amplitude 6.
            if ((settings & ~0xfffu) == 0x01000000) {
                Course::Pendulum line{x, y, 4 + std::min(4, int(settings & 15))};
                if (rails && c.pendulum) {
                    rails->second = line;
                    if (line.x < c.pendulum->x) {
                        std::swap(*c.pendulum, rails->second);
                    }
                } else {
                    c.pendulum = line;
                }
            }
        }
        if ((c.ironHall() || c.batteryHall() || c.liftTower() || c.snakeTower()) && (kind == 0x66 || kind == 0x73)) {
            auto event = word(entry, 6);
            auto settings = dword(entry, 8);
            bool large = kind == 0x73;
            // These event-linked actors start enabled. The later
            // switches can retire them after they enter the view.
            bool enabled =
                !event || (large ? event == 9
                                 : event == 10 || event == 12 || (c.batteryHall() && event == 24 && settings == 0x101));
            if (enabled && ((settings & 3) || (c.batteryHall() && !settings)) &&
                !(settings & ~(c.snakeTower() ? 0x31013u : 0x113u))) {
                c.ironBalls.push_back({x + (large ? 8 : 16), y + (large ? 16 : 32), settings & 3, large,
                                       bool(settings & 0x10), bool(settings & 0x1000),
                                       std::uint8_t((settings >> 16) & 3)});
            }
        }
        if (rails) {
            unsigned link = word(entry, 6), param = dword(entry, 8);
            if (kind == 0x5b && link >= 1 && link <= 3 && (param & 0x10000000)) {
                constexpr int speeds[] = {4096, 6144, 8192, 12288};
                int speed = speeds[(param >> 24) & 3];
                rails->starts.push_back(
                    {x + 32, y + 16, param & 0x10000 ? -speed : speed, 1u << (link - 1), bool(param & 0x100000)});
            } else if (kind == 0xa8 && link == 3 && param == 0xff0010) {
                auto zone = spawnZone(0, 0);
                require(zone.has_value(), "Missing platform activation zone");
                rails->switchZone = *zone;
            } else if ((kind == 0x56 || kind == 0x52) && !link && (param & ~0x10000u) == 0x100) {
                c.squares.push_back({x + 8, y + 8, gLiftStepAnglePerCall[0][(param >> 16) & 1],
                                     gLiftPauseFrameCounts[0], 0,
                                     kind == 0x56 ? Course::Square::Triangle : Course::Square::Rectangle});
            }
        }
        if ((c.squareRoom() || rails) && kind == 0x98 && word(entry, 6) >= 1 && word(entry, 6) <= 3 &&
            !dword(entry, 8)) {
            c.toggles.push_back({x + 8, y + 16, 1u << (word(entry, 6) - 1)});
        }
        if (c.squareRoom() && kind == 0xec && word(entry, 6) <= 3) {
            auto param = dword(entry, 8);
            // SquareLift uses stop lines at quarter turns. The lower
            // and upper pairs use the same delay and opposite signs.
            if ((param & ~0x1010000u) == 0x100) {
                unsigned speed = (param >> 24) & 1, direction = (param >> 16) & 1;
                c.squares.push_back({x + 8, y + 8, gLiftStepAnglePerCall[speed][direction],
                                     gLiftPauseFrameCounts[speed], word(entry, 6) ? 1u << (word(entry, 6) - 1) : 0});
            }
        }
        if ((c.iceFields() || c.iceHills()) && kind == 0x59 && !word(entry, 6) && !dword(entry, 8)) {
            c.snails.push_back({x + 8, y + 16});
        }
        if ((c.iceCave() || c.lavaTower() || c.crusherTower()) && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            if (kind == 0xdb && !(param & ~0x31u)) {
                // Store the contact on the tile boundary. The DS places
                // underside and left-edge probes one pixel inside the cell.
                int side = (param >> 4) & 3;
                constexpr int dx[]{8, 16, 8, 0}, dy[]{16, 8, 0, 8};
                c.beetles.push_back({x + dx[side], y + dy[side], side, (param & 1) ? -1 : 1});
            } else if (kind == 0x21 && param == 0x10) {
                c.jumpBoard = {x + 16, y + 16};
            }
        }
        if ((c.wheelRoom() || c.iceCastleHall() || c.spikeTower() || c.crusherTower()) && kind == 0x21 &&
            !word(entry, 6) && !dword(entry, 8)) {
            c.jumpBoard = {x + 8, y + 16};
        }
        if (c.wheelRoom() && kind == 0x7f && !word(entry, 6)) {
            unsigned settings = dword(entry, 8);
            if (!(settings & ~0x10000u)) {
                c.wheels.push_back({x, y, gAJikuAnglesPerCall[settings >> 16]});
            }
        }
        if (kind == 0xc6 && !word(entry, 6)) {
            auto settings = dword(entry, 8);
            if (((c.duneCourse() || c.iceHills() || c.spinCliffs()) && !settings) ||
                (c.blockCourse() && (settings == 0x1100 || settings == 0x1010)) ||
                (c.sewerRoom() && (settings == 0x10001000u || settings == 0x1000)) ||
                ((c.ironHall() || c.iceFields() || c.pulseCourse()) &&
                 (settings == 0x10000000 || settings == 0x10001000)) ||
                ((c.balanceHall() || c.vineSwamp()) && settings == 0x10000000u) ||
                (c.deepSwamp() && settings == 0x10000004u) ||
                ((c.squareRoom() || c.reefCourse() || c.whirlpoolCourse() || c.morayCourse()) &&
                 (settings == 0 || settings == 0x10000000u)) ||
                (c.railClouds() && (settings == 0 || settings == 0x10000000u || settings == 0x10000100u)) ||
                (c.wheelRoom() && (settings == 0x10001000u || settings == 0x10000100u || settings == 0x10000008u))) {
                // Pair the start marker with the next matching end on
                // its row. A gap between pairs lets the camera climb.
                int right = c.left + c.width;
                int stop = y;
                for (size_t j = 0; j < c.objects; ++j) {
                    auto end = actors.subspan(j * 12, 12);
                    if (word(end, 0) == 0xc7 && !word(end, 6) && dword(end, 8) == settings) {
                        int edge = 16 * word(end, 2), row = 16 * word(end, 4);
                        // The staircase starts above its partner marker.
                        if (edge > x && edge < right && (row == y || c.ironHall())) {
                            right = edge + 16;
                            stop = row;
                        }
                    }
                }
                // The reef's upper marker has no matching end. Extending
                // it to the room edge traps the camera below the return route.
                if (c.reefCourse() && right == c.left + c.width && settings == 0x10000000u) {
                    continue;
                }
                bool floor = settings == 0 || settings == 0x1000 || c.blockCourse();
                // The second desert exit uses stepped markers. The lower
                // edge of the view sits one or two tiles below the marker.
                int bottom = y + (settings == 0x1010 ? 32 : 16);
                int line = floor ? bottom - 192 : stop - int(settings & 15);
                c.scrollLimits.push_back({x, right, line, floor});
            }
        }
        if (c.skyLiftCourse() && kind == 0xf5 && !word(entry, 6)) {
            // BellowsCorkParent stores two signed five-bit tile offsets
            // and an exit reference independent of the terrain pipes.
            auto settings = dword(entry, 8);
            auto tiles = [](unsigned value) { return int((value & 31) ^ 16) - 16; };
            int dx = tiles(settings >> 4), dy = tiles(settings >> 12);
            Course::Spawn base{x + 16, y + 16};
            Course::Spawn pump{base.x + (dx + (dx < 0 ? -2 : 3)) * 16, base.y - dy * 16};
            c.bellows = {base, pump, (settings >> 20) & 15, settings & 15};
        }
        if (c.liftTower() && kind == 0x4e && !word(entry, 6) && dword(entry, 8) == 0x110000d) {
            // RiderStartedQuad bit 20 stops the origin at y=296.
            // The collision line sits eight pixels above the origin.
            unsigned param = dword(entry, 8);
            int width = ((param & 15) + 1) * 16;
            c.lifts.push_back({Course::Lift::Climb, x - width / 2, y, width, y - 288, -1, 0x1000 >> (param >> 24)});
        }
        // The remembered-start marker selects a later point on the
        // same path. Keep one copy even if the markers are out of order.
        if (kind == 0xda && !word(entry, 6) &&
            ((c.mushroomRun() && dword(entry, 8) == 0x1020101) ||
             (c.switchbackCourse() && dword(entry, 8) == 0x4000001) ||
             (c.eelCourse() && dword(entry, 8) == 0x1000000))) {
            c.retrySegment = entry[11];
        }
        if (kind == 0xda && !word(entry, 6) &&
            (((c.skyLiftCourse() || c.mushroomRun() || c.switchbackCourse() || c.tideClouds()) &&
              dword(entry, 8) == 0x20101) ||
             (c.liftTower() && dword(entry, 8) == 0x20000) || (c.eelCourse() && dword(entry, 8) == 0x20100))) {
            // StartPathScroll selects a path by ID. Block 9 contains
            // progress markers, while blocks 10 and 12 drive the camera.
            auto paths = block(10);
            for (size_t j = 0; j + 8 <= paths.size(); j += 8) {
                if (paths[j] != (entry[8] & 15)) {
                    continue;
                }
                auto points = slice(block(12), word(paths, j + 2) * 16, word(paths, j + 4) * 16);
                for (size_t k = 0; k < points.size(); k += 16) {
                    Course::ScrollPoint node{word(points, k), word(points, k + 2), int(dword(points, k + 4)),
                                             int(dword(points, k + 8))};
                    if (k) {
                        const auto &prev = c.scrollPath.back();
                        bool valid = node.x > prev.x && node.y >= prev.y;
                        if (c.liftTower()) {
                            valid = node.x == prev.x && node.y < prev.y;
                        } else if (c.switchbackCourse()) {
                            valid = node.x != prev.x || node.y != prev.y;
                        }
                        require(valid, "Unsupported camera path segment");
                    }
                    require(node.speed >= 0 && node.speed <= 0x10000 && node.acceleration >= 0 &&
                                node.acceleration <= 0x10000,
                            "Unsupported camera path rate");
                    c.scrollPath.push_back(node);
                }
                break;
            }
            require(c.scrollPath.size() >= 2, "Missing scrolling camera path");
        }
        // The stairwell switch drives flag 14 directly. The upper byte
        // specifies the same 54 ten-tick intervals as the hall relays.
        if (c.ghostStairwell() && kind == 0x6b && word(entry, 6) == 14 && dword(entry, 8) == 0x36000100) {
            c.stairs.event = word(entry, 6);
            c.sandSwitches.push_back({{x, y, c.stairs.event}, false, false});
        }
        if (c.snakeHall() && kind == 0x12f && !word(entry, 6)) {
            auto param = dword(entry, 8);
            c.spikeBalls.push_back({x, y, std::uint16_t((param & 3) * 0x4000), param & 16 ? -0x80 : 0x80});
        }
        if (c.burnerHall() || c.snakeHall()) {
            unsigned event = word(entry, 6), param = dword(entry, 8);
            if ((kind == 0x72 || kind == 0x76) && !event && param < 4) {
                // Both kind rows place the cannon at the center of a solid cell.
                constexpr std::int8_t dx[] = {1, -1, 0, 0}, dy[] = {0, 0, -1, 1};
                c.burners.push_back({x + 8, y + 8, dx[param], dy[param], kind == 0x76});
            } else if (event == 1 && kind == 0x44 && param == 0x10000503) {
                c.lifts.push_back({Course::Lift::Vertical, x, y, 64, 80, -1, 0x1000});
            } else if (event == 1 && kind == 0x123 && param == 0x10100000) {
                c.sandSwitches.push_back({{x, y - 16, event}, false, true});
            }
        }
        // A permanent TileBlock releases the switch above the spent brick.
        // StartMirrorTransitionIfChanged tracks flags starting at 36.
        if (c.mirrorChamber() && kind == 0x123 && dword(entry, 8) == 0x10100000) {
            unsigned event = word(entry, 6);
            require(event == (c.viewId == 1 ? 36u : 33u + c.viewId), "Unexpected mirror switch");
            c.sandSwitches.push_back({{x, y - 16, event}, false, true});
        }
        if (c.duneCourse() || c.batteryHall() || c.ghostHouse()) {
            unsigned event = word(entry, 6), settings = dword(entry, 8);
            // Both relays drive the same stairs. Only the switch hidden
            // in the upper hall's brick also opens the timed doors.
            if (c.ghostHouse() && kind == 0xa7 && (event & 255) == 14 && settings == 0x36100010) {
                if ((event >> 8) == 2) {
                    c.stairs.event = event >> 8;
                } else if ((event >> 8) == 1) {
                    doorEvent = event >> 8;
                }
            }
            if (c.ghostHouse() && kind == 0x124 && event == 1 && (settings == 0x200 || settings == 0x301)) {
                // These destinations are in actor settings, not the
                // entrance table. Keep their IDs outside the byte range.
                auto index = unsigned(c.entrances.size());
                c.entrances.push_back({x, y, 256 + index, c.viewId, 2, 0, settings >> 8, settings & 255, {}, true});
                c.passages.push_back(index);
            }
            if (kind == 0x8d && settings == (c.batteryHall() ? 0x11000000u : 0x10000000u) && event && event < 256) {
                c.dunes.push_back({x, y, event});
            } else if (kind == 0x6b && event && event < 256 &&
                       ((settings & ~1u) == 0x100 || (c.batteryHall() && settings == 0x100000))) {
                c.sandSwitches.push_back({{x, y, event}, bool(settings & 1), false, settings == 0x100000});
            } else if (kind == 0x123 && settings == 0x10000100 && event && event < 256) {
                c.sandSwitches.push_back({{x, y - 16, event}, false, true});
            }
        }
        if (c.brickCave()) {
            auto &seq = c.bricks;
            unsigned handles = word(entry, 6), settings = dword(entry, 8);
            if (kind == 0x6b && handles && handles <= 64 && settings == 0x100000) {
                c.sandSwitches.push_back({{x, y, handles}, false, false, true});
            } else if (kind == 0x11e && !(settings & 0xffffff)) {
                // FlagGate::TryInitOnCreate uses the high handle as
                // the trigger and the low handle as the inclusive end.
                seq.first = handles >> 8;
                seq.last = handles & 255;
                seq.period = (settings >> 24) * 10;
            } else if (kind == 0xc5 && (settings & ~255u) == 0x10000100) {
                // FlagTileRect fills the inverted, one-shot rectangles.
                // Zero dimensions mean one cell. Only tile index 0 is used.
                unsigned w = std::max(1u, (settings >> 4) & 15), h = std::max(1u, settings & 15);
                require(handles && handles <= 64 && x / 16 + w <= std::size(t.cells[0]) &&
                            y / 16 + h <= std::size(t.cells),
                        "Invalid flag tile rectangle");
                seq.steps.push_back({u16(x / 16), u16(y / 16), u8(w), u8(h), u8(handles)});
            }
        }
        if (c.vineSwamp() && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            // WTuta uses the rider-driven PendulumChain handler. The
            // fixed amplitude and phase nibbles are ignored in this mode.
            if (kind == 0x11a && (param & 0xf000000)) {
                c.vines.push_back({x, y, 4 + std::min(4, int(param & 15))});
            } else if (kind == 0x63 && !param) {
                c.wheels.push_back({x + 8, y + 8, 0, false, true});
            }
        }
        if ((c.swampCourse() || c.deepSwamp() || c.vineSwamp()) && !word(entry, 6)) {
            if (kind == 0x103 && dword(entry, 8) == 0x190000) {
                c.poison = y;
            } else if (kind == 0x6c && dword(entry, 8) == 0x101) {
                c.redSwitch = {x, y, true};
            } else if (kind == 0x67 && !c.swamp) {
                // Dossy::TryInitOnCreate selects one of two actors on
                // the same path according to remembered checkpoint state.
                // An unrestricted 0xff starts at point zero in either case.
                unsigned retry = 0, size = (dword(entry, 8) >> 20) & 3;
                for (size_t k = 0; k < c.objects; ++k) {
                    auto spawn = actors.subspan(12 * k, 12);
                    if (word(spawn, 0) != 0x67 || word(spawn, 6)) {
                        continue;
                    }
                    auto param = dword(spawn, 8);
                    require((param >> 8) == size << 12, "Unsupported Dorrie path or facing");
                    unsigned start = param & 0xff;
                    if (start && start != 0xff) {
                        retry = start;
                    }
                }
                auto paths = block(10);
                require(paths.size() == 8 && !paths[0] && !word(paths, 6), "Invalid swamp path");
                auto points = slice(block(12), word(paths, 2) * 16, word(paths, 4) * 16);
                require(points.size() / 16 > retry + 1, "Missing swamp points");
                auto path = std::make_shared<Course::SwampPath>();
                path->scale = gDossyScaleBySize[size];
                path->retryIndex = retry;
                path->points.reserve(points.size() / 16);
                for (size_t j = 0; j < points.size(); j += 16) {
                    int px = word(points, j), py = word(points, j + 2);
                    auto speed = dword(points, j + 4), acceleration = dword(points, j + 8);
                    bool last = j + 16 == points.size();
                    // When Dorrie dives, the origin can be below the view.
                    unsigned cue = word(points, j + 14);
                    require(px < c.width && py <= c.top + c.height + 64 && speed <= 4096 && acceleration <= 4096 &&
                                (last || speed) && !word(points, j + 12) &&
                                (last ? cue == 1 : (cue == 0 || cue == 0x100 || cue == 0x200)),
                            "Unsupported swamp waypoint");
                    path->points.push_back({px << 12, py << 12, int(speed), int(acceleration), cue >> 8});
                }
                sampleSwimmer(*path);
                c.swamp = std::move(path);
            }
        }
        if (c.pipeForest() && !word(entry, 6)) {
            if (kind == 0x103 && dword(entry, 8) == 0xf0000) {
                c.poison = y;
            } else if (kind == 0x6f && dword(entry, 8) == 0x50000000) {
                c.rollingLogs.push_back({x, y});
            }
        }
        if ((c.swingCourse() || c.duneCourse() || c.skyLiftCourse() || c.sewerRoom() || c.iceCave() ||
             c.iceCastleHall() || c.pipeForest() || c.pipeMaze() || c.deepSwamp() || c.vineSwamp() || c.skyVine() ||
             c.skyPipes() || (c.tornadoBonus() && kind == 0x7a)) &&
            !word(entry, 6) &&
            (!dword(entry, 8) || (dword(entry, 8) == 1 && ((c.pipeForest() && kind == 0x17) ||
                                                           (c.pipeMaze() && (kind == 0x17 || kind == 0x18)))))) {
            if (kind == 0x78 || kind == 0x7a || (kind == 0x7b && (c.skyLiftCourse() || c.iceCastleHall()))) {
                bool giant = kind == 0x7a;
                c.groundPlants.push_back({x + (giant ? 8 : 16), y + (giant ? 16 : 32), giant, kind == 0x7b});
            } else if (!c.sewerRoom() && kind >= 0x17 && kind <= 0x1a) {
                // VPakkun starts one pipe-width behind the rim. Store
                // the opening itself in course coordinates.
                constexpr Pipe directions[]{Pipe::Up, Pipe::Down, Pipe::Right, Pipe::Left};
                auto direction = directions[kind - 0x17];
                constexpr int dx[]{16, 16, 32, 0};
                constexpr int dy[]{0, 32, 16, 16};
                c.pipePlants.push_back({x + dx[kind - 0x17], y + dy[kind - 0x17], direction, bool(dword(entry, 8))});
                c.shootingPipes |= c.pipePlants.back().shooting;
            }
        }
        // World 8-2 uses repeatable flag switches. Decode orientation and
        // the delay before the button can be pressed again once per view.
        const bool cistern = address.world == 8 && address.course == 2 && address.area == 2;
        if ((cistern || c.skyPipes()) && kind == 0x121 && !word(entry, 6) && !dword(entry, 8)) {
            c.growingBlocks.push_back({x + 8, y + 16});
        }
        if (cistern && kind == 0xf6 && !word(entry, 6) && dword(entry, 8) == 1) {
            // Barrel::TryInitOnCreate keeps all five barrels active offscreen.
            c.barrelCenters.push_back(x + 8);
        }
        if (cistern && kind == 0x6b && word(entry, 6) && word(entry, 6) <= 64) {
            auto param = dword(entry, 8);
            if ((param & ~0x07000001u) == 0x100) {
                c.waterSwitch = {{x, y, word(entry, 6)}, gHoldTimerStartValues[param >> 24], bool(param & 1)};
            }
        }
        // Block stores the flag it writes first and the enabling flag second.
        // In the sewer the ceiling cap is visible only while the floor flag is set.
        if (c.sewerRoom() && kind == 0x6b && (dword(entry, 8) & ~1u) == 0x2f000200) {
            unsigned event = entry[6], required = entry[7];
            bool inverted = entry[8] & 1;
            require(event && event <= 64 && (inverted ? required && required + 1 == event : !required),
                    "Invalid sewer water switch flags");
            auto &button = inverted ? c.upperWaterSwitch : c.waterSwitch;
            button = {{x, y, event}, gHoldTimerStartValues[entry[11] & 7], inverted};
        }
        // Both switches clear an initially set current flag for the
        // standard timed interval. Bit zero mounts the cap upside down.
        if (address.area == 2 && kind == 0x6b && word(entry, 6) && word(entry, 6) <= 16 &&
            ((c.reefCourse() && dword(entry, 8) == 0x1100) || (c.eelCourse() && dword(entry, 8) == 0x1101))) {
            c.waterSwitch = {{x, y, word(entry, 6)}, 0, bool(entry[8] & 1)};
        }
        // ScrollingQuadGrid sets both surface heights to zero on
        // creation of either sea layer. Resolve it once per view.
        if (kind == 0x13c || kind == 0x13d) {
            c.underwater = true;
        }
        if (kind == 0xe7 && (cistern || c.tideCourse() || c.sewerRoom() || c.duneCourse() || c.netArena() ||
                             c.skewerHall() || c.skipperRoom() || c.striderCourse() || c.spinRiver() ||
                             c.jumpingFishCourse() || (c.beachCourse() && address.area == 1))) {
            auto param = dword(entry, 8);
            c.water = {y,
                       int((param >> 8) & 255) * 16,
                       int(param & 127) << 8,
                       word(entry, 6),
                       (param >> 16) & 31,
                       c.tideCourse() ? param >> 24 : 0u};
        }
        if ((c.sewerRoom() || c.iceCave()) && !word(entry, 6)) {
            unsigned settings = dword(entry, 8);
            if (kind == 0x75 && settings == 0x1010) {
                c.cameraFence = {x, y};
            } else if (kind == 0x5e && !settings) {
                c.swoopers.push_back({x + 8, y + 16});
            } else if (kind == 0x6c && settings == 0x100) {
                c.redSwitch = {x, y};
            } else if (kind == 0x92 && !settings) {
                c.manholes.push_back({x + 16, y + 1});
            } else if (kind == 0x115 && (settings & 0xf8ffffffu) == 0x10000000u) {
                c.arrows.push_back({x + 16, y + 16, settings >> 24 & 7});
            } else if (kind == 0x117 && settings < 8) {
                // WBen::TryInitOnCreate offsets the pivot to fit the tile seam.
                constexpr int dx[] = {8, 7, 8, 8, 8, 8, 7, 8};
                constexpr int dy[] = {8, 8, 7, 7, 8, 7, 8, 6};
                c.gates.push_back({x + dx[settings], y + dy[settings], settings});
            } else if (kind == 0xc6 && settings == 0x10000000u && (!c.chuteCorner || y > c.chuteCorner->y)) {
                c.chuteCorner = {x, y};
            } else if (kind == 0xc7 && settings == 0x10000000u && (!c.upperStop || y < c.upperStop->y)) {
                c.upperStop = {x + 32, y};
            }
        }
        // PukupukuCreator, rectangular mode. A missing zone (including
        // zone 2 in World 3-1) has no usable activation bounds.
        if (kind == 0xb9 && c.whirlpoolCourse() && !word(entry, 6) && (dword(entry, 8) & 255) == 0x11) {
            if (auto zone = spawnZone((dword(entry, 8) >> 8) & 255, 0)) {
                c.chaseZones.push_back(*zone);
            }
        }
        if (c.coastCourse() && address.area == 2 && kind == 0xb9 && !word(entry, 6) && !(dword(entry, 8) & 0xf0)) {
            if (auto zone = spawnZone((dword(entry, 8) >> 8) & 255, 0)) {
                c.fishZones.push_back(*zone);
            }
        }
        if (kind == 0x37 && !word(entry, 6)) {
            // KillerCreator selects the rectangle by ID, independently
            // of actor order. The castle's one-pixel spread rounds to zero.
            unsigned param = dword(entry, 8);
            bool aimed = c.mushroomRun() && (param & ~0xff00u) == 1;
            if (aimed || (c.batteryHall() && (param & 255) == 2)) {
                auto zone = spawnZone((param >> 8) & 255, y + 8);
                require(zone.has_value(), "Missing barrage zone");
                c.bulletZones.push_back({*zone, aimed});
            }
        }
        if ((c.cloudCourse() || c.tornadoCourse() || (c.volcanoShaft() && kind == 0x93)) && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            if (kind == 0x93) {
                c.platforms.push_back({x, y, (int(param & 15) + 1) * 8});
            } else if (kind == 0x17 && !param) {
                c.pipePlants.push_back({x + 16, y});
            } else if (kind == 0xb7) {
                // JugemCreator uses the referenced zone, including its vertical
                // extent, independently of the creator's own draw position.
                auto zone = spawnZone((param >> 8) & 255, y);
                require(zone.has_value(), "Missing cloud spawn zone");
                c.cloudZones.push_back(*zone);
            } else if (kind == 0x68 && !param) {
                c.tornadoes.push_back({x, y});
            }
        }
        // Reuse the unlinked vertical lift in the Ghost House. Other
        // variants of these objects can be event-controlled.
        if (c.eruptionCourse() && kind == 0xfe && !word(entry, 6) && dword(entry, 8) == 1) {
            c.kabombs.push_back({x + 8, y + 16});
            continue;
        }
        if ((c.brothersCourse() || c.wigglerRide()) && !word(entry, 6)) {
            auto param = dword(entry, 8);
            if (!param && (kind == 0xd1 || kind == 0x9d || kind == 0x9e)) {
                using B = Course::BrotherSpawn;
                c.brothers.push_back({{x + 8, y + 16},
                                      kind == 0xd1   ? B::Sledge
                                      : kind == 0x9d ? B::Fire
                                                     : B::Boomerang});
                continue;
            }
            // These two hidden coin blocks monitor empty cells. The
            // second also requires the adjacent cell to be empty.
            if (kind == 0x2d && (param == 0 || param == 0x1000) && !t.cells[y / 16][x / 16] &&
                (!param || (x >= 16 && !t.cells[y / 16][x / 16 - 1]))) {
                static_assert(gTileFlagsBelow100[0xb3] == 0x20040033);
                c.storeTile(x / 16, y / 16, 0xb3);
                continue;
            }
        }
        if (c.wheelBonus() && kind == 0xf9 && !word(entry, 6) && dword(entry, 8) == 0x103001) {
            // WNegi uses a five-tile crossbar and two six-tile sides.
            // Both frames wait for contact, then move one pixel per update.
            c.liftTracks.push_back({{{x + 8, y + 16}, {}}, true, true});
            c.lifts.push_back({Course::Lift::Frame, x - 32, y + 24, 80, 96, 1, 0x1000});
        }
        if (c.switchbackCourse() && kind == 0x63 && !word(entry, 6) && dword(entry, 8) == 0x100000) {
            c.wheels.push_back({x, y + 16, 0, false, true});
            c.wheelTracks.push_back({{x, y + 16}, {}});
        }
        if ((c.switchbackCourse() || c.railClouds()) && kind == 0x5b && !word(entry, 6) &&
            !(dword(entry, 8) & ~0x3110000u)) {
            // TileFollowerPlatform selects speed, polarity and rider gating independently.
            constexpr int speeds[] = {0x1000, 0x1800, 0x2000, 0x3000};
            unsigned param = dword(entry, 8);
            int line = c.switchbackCourse() ? y : y + 16;
            c.liftTracks.push_back({{{x + 32, line}, {}}, bool(param & 0x100000), c.railClouds()});
            c.lifts.push_back({Course::Lift::Track, x, line - 8, 64, 0, param & 0x10000 ? -1 : 1, speeds[param >> 24]});
        }
        bool hallLift =
            kind == 0x44 && ((c.brothersCourse() && (dword(entry, 8) == 0x802 || dword(entry, 8) == 0x804)) ||
                             (c.ghostHouse() && dword(entry, 8) == 0xc03) ||
                             (c.firebarCourse() && (dword(entry, 8) & ~0x10f00u) == 0x1000003));
        if ((c.firstDesertCourse() || c.blockCourse() || c.skyLiftCourse() || c.switchbackCourse() || c.tideClouds() ||
             ((c.tideCourse() || c.volcanoShaft() || c.tornadoBonus()) && kind == 0x25) || hallLift) &&
            !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            using L = Course::Lift;
            if (kind == 0x113 && c.blockCourse() && !(param & ~0x30fu) && (param & 15) <= 4) {
                c.hoppers.push_back({x + 8, y + 16, std::max(1, int(param & 15))});
            } else if (kind == 0x9e && c.blockCourse() && !param) {
                c.boomerangBro = {x + 8, y + 16};
            } else if (kind == 0x88 || (kind == 0x25 && !param)) {
                c.spiked.push_back({x + 8, y + 16, kind == 0x25 ? 1 : int(param & 7) + 2});
            } else if (kind == 0x4e && (c.skyLiftCourse() || c.tideClouds()) && (param & ~0x300000fu) == 0x20000) {
                // RiderStartedQuad is placed at its centre, unlike the reciprocating lifts.
                int width = std::max(2, int(param & 15) + 1) * 16;
                int speed = 0x1000 >> std::min(2u, param >> 24);
                c.lifts.push_back({L::Rider, x - width / 2, y, width, 0, 1, speed});
            } else if (kind == 0x44 || kind == 0x45) {
                bool horizontal = kind == 0x45;
                int width = std::max(2, int(param & 15) + 1) * 16;
                int travel = int((param >> 8) & 15) * 16;
                int sign = (param & 0x10000) ? -1 : 1;
                c.lifts.push_back({horizontal ? L::Horizontal : L::Vertical, x, y, width, travel,
                                   horizontal ? sign : -sign, param & 0x1000000 ? 0x800 : 0x1000});
            } else if (kind == 0x50) {
                c.lifts.push_back({L::Stream, x, y, 64, 128, param & 0x10000 ? 1 : -1, 0x1000});
            }
        }
        if (c.snakeHall() && kind == 0x6d && !word(entry, 6) && !dword(entry, 8)) {
            c.sparks.push_back({x + 8, y});
        }
        if ((c.swingHall() || c.snakeHall()) && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            if (kind == 0x77 && !(param & 0xffff)) {
                // Swing::TryInitOnCreate scales the +/-64 line and its
                // 112 pixel drop together, in half-size increments.
                int size = std::max(1, int(param >> 28));
                c.decks.push_back({x, y, 32 * size, 56 * size, int(param >> 24 & 15) << 10, int(param >> 20 & 15) << 6,
                                   int(param >> 16 & 15) << 12});
            } else if ((kind == 0x24 || kind == 0xc2) && !param) {
                bool big = kind == 0xc2;
                c.thwomps.push_back({x + (big ? 32 : 16), y + (big ? 68 : 36), big});
            }
        }
        if (c.kuriboArena && word(entry, 6) == 50) {
            if (kind == 0x6b && dword(entry, 8) == 0x110) {
                kuribo->button = {x + 16, y + 16};
            }
            if (kind == 0x138 && dword(entry, 8) == 0x1611) {
                c.heightMushrooms.push_back({x + 8, y, 0x1611});
            }
        }
        // The first castle has a fixed surface and unlinked ropes.
        // Other worlds can move the surface with events and switches.
        if (((address.world == 1 && address.course == 8) || c.lavaArena() || c.snakeArena() || c.tankHall() || rails ||
             c.swingHall() || c.kuriboRoom() || c.balanceHall() || c.finalMaze() || (c.finalHall() && !c.viewId)) &&
            !word(entry, 6)) {
            unsigned settings = dword(entry, 8);
            if (kind == 0xea && settings == ((c.lavaArena() || c.snakeArena() || c.tankHall()) ? 0u : 0x1f0000u)) {
                c.lava = y;
            } else if (kind == 0x36 && !settings) {
                c.bubbles.push_back({x + 8, y + 16});
            } else if (kind == 0x8e && !(settings & 0xffffff)) {
                int length = settings >> 28;
                int rise = int((settings >> 24) & 15);
                c.ropes.push_back({x, y, (length ? length : 16) * 16, (rise < 8 ? rise : rise - 16) * 16});
            }
        }
        // A regular timed ring and its eight coins share a flag handle.
        // Resolve the group now so play never needs to scan actor records.
        if (kind == 0x22 && word(entry, 6) && !dword(entry, 8) && !c.ring) {
            Course::RedRing ring{{x + 8, y - 8}, {}};
            size_t n = 0;
            for (size_t j = 0; j < c.objects; ++j) {
                auto coin = actors.subspan(j * 12, 12);
                // RedCoin's low nibble selects the shared counter. The one
                // sets on the cloud rails and giant Wiggler use counter one.
                if (word(coin, 0) == 0x6a && word(coin, 6) == word(entry, 6) &&
                    dword(coin, 8) == unsigned(c.railClouds() || c.wigglerRide())) {
                    if (n < ring.coins.size()) {
                        ring.coins[n] = {16 * word(coin, 2) + 8, 16 * word(coin, 4) + 16};
                    }
                    ++n;
                }
            }
            if (n == ring.coins.size()) {
                c.ring = ring;
            }
        }
        bool tiltArena = address.world == 6 && address.course == 9 && address.area == 2;
        // WRift and BalanceA use different model origins and rider lines.
        if (c.balanceHall() && (kind == 0x49 || kind == 0x4a) && !word(entry, 6) && !dword(entry, 8)) {
            bool wide = kind == 0x49;
            c.islets.push_back({x + (wide ? 96 : 32), y + (wide ? 0 : 32), wide});
        }
        if ((tiltArena || c.lavaArena()) && kind == 0x49 && !word(entry, 6) && dword(entry, 8) == 2) {
            c.tiltPlatform = Course::Spawn{x + 96, y};
        }
        // Match the full settings so a masked boss never falls back to the unmasked AI.
        if (kind == 0xdc && !word(entry, 6)) {
            auto settings = dword(entry, 8);
            bool fast = (settings == 0x211 && c.netArena()) || (settings == 0x210 && c.liftArena());
            if ((c.maskedArena() && settings == (c.stoneArena() ? 0u : 0x31u)) || fast ||
                (settings == 0x111 && tiltArena) || (settings == 1 && (c.lavaArena() || c.frameArena())) ||
                (settings == 0x20 && address.world == 1 && address.course == 7 && address.area == 2) ||
                (settings == 0x10 && c.secondTower() && address.area == 3)) {
                c.towerBoss = Course::TowerSpawn{x + 8, y + 16, (settings >> 8) & 15};
            }
        }
        if (kind == 0xbd && !word(entry, 6)) {
            auto variant = dword(entry, 8);
            if (variant == 4 || (c.brothersCourse() && variant == 5) ||
                ((c.tideCourse() || c.spinCliffs() || c.tornadoCourse() || c.swingCourse()) && variant < 4) ||
                (c.netTower() && (variant == 0 || variant == 3)) ||
                ((c.lavaTower() || c.volcanoShaft()) && variant == 3)) {
                c.cannons.push_back({x + 16, y - 48, variant});
            }
        }
        if (c.climbingTower() && x >= c.left && x < c.left + c.width && y >= c.top && y < c.top + c.height &&
            !word(entry, 6)) {
            auto param = dword(entry, 8);
            if (kind == 0xb4 && ((param & ~0x110u) == 0 || (param & ~0x110u) == 0x1001)) {
                c.netKoopas.push_back({x + 8, y + 16, 0, 0, bool(param & 1), bool(param & 0x100), bool(param & 0x10)});
            } else if ((kind == 0xdf || kind == 0xe0) && !param) {
                bool small = kind == 0xdf;
                require(c.netPanels.empty() || c.smallNet == small, "Mixed rotating nets in one view");
                require(c.netPanels.size() < 32, "Too many rotating nets");
                c.smallNet = small;
                c.netPanels.push_back(small ? Course::Spawn{x + 16, y + 16} : Course::Spawn{x + 96, y + 32});
            } else if (kind == 0x6c && param == 0x1000100) {
                c.redSwitch = {x, y};
            } else if (kind == 0x6d && !(param & ~0x30u)) {
                c.sparks.push_back({x + 8 + (param & 16 ? 8 : 0), y + (param & 32 ? 8 : 0)});
            }
        }
        if (!word(entry, 6) &&
            ((c.railClouds() && kind == 0xe9) || (c.swingCourse() && (kind == 0xe9 || kind == 0xee)) ||
             (c.seesawCourse() && kind == 0xee && !(dword(entry, 8) & ~0x31u)))) {
            c.swings.push_back({{{x, y}, {}}, dword(entry, 8), kind == 0xee});
        }
        // A checkpoint detects a change in sign along its selected axis.
        if ((kind == 0x83 || kind == 0x84) && !word(entry, 6) && dword(entry, 8) <= 1) {
            auto retry = c.find(settings[1]);
            if (retry && retry->view == c.viewId &&
                (retry->type == 0 || ((c.squareRoom() || c.railClouds()) && retry->pipe() == Pipe::Up))) {
                c.checkpoint = Course::Checkpoint{kind == 0x83 ? y : x, retry->id, kind == 0x83};
            }
        }
        // Kind 0x4b maps to process 0xab. The object row places the
        // pivot eight tiles to the right. Flag-gated boards start hidden.
        if (word(entry, 0) == 0x4b && !(dword(entry, 8) & 0x10000000)) {
            c.seesaws.push_back({x + 128, y});
        }
        if (kind == 0x4c && !word(entry, 6)) {
            unsigned param = dword(entry, 8);
            int left = int((param >> 4) & 0xf0) - 8, right = int(param & 0xf0) - 8;
            if (!(param & ~0xfffu) && (param & 15) && left > 0 && right > 0) {
                c.pulleys.push_back({x, y, int(param & 15) * 16, left, right});
            }
        }
        if (c.pulseCourse() && !word(entry, 6)) {
            const unsigned settings = dword(entry, 8);
            // Both cap sizes and both half-cycle offsets use a nine-tile stem here.
            if (kind == 0xf2 && (settings & ~0x110u) == 7) {
                c.pulses.push_back({x + 8, y, settings});
            } else if (kind == 0x6c && settings == 0x20101) {
                c.redSwitch = {x, y, true};
            }
        }
        // Only the reversible, unflagged RideHeightMushroom variant.
        if (c.mushroomRun() && kind == 0xef && !word(entry, 6) && (dword(entry, 8) & ~0xfffu) == 0x1000) {
            c.heightMushrooms.push_back({x + 8, y, dword(entry, 8)});
        }
        // Kind 0xa2 maps to RockingMushroom. The spawn offset is
        // (16,12) and the walkable edge is twelve pixels above it.
        // The treetops and its bonus rooms share a course file. Keep
        // only this view's platforms in the simulation and pose list.
        // TravelingRockingMushroom shares the crown and stem. The
        // moving caps here are wall-driven, without a tile follower.
        bool capRoom = c.treetopsCourse() || c.skyVine() || c.springBonus();
        bool travel = kind == 0xae && capRoom && !(dword(entry, 8) & 0x10000000u);
        if ((kind == 0xa2 || travel) &&
            (!capRoom || (x + 16 >= c.left && x + 16 < c.left + c.width && y >= c.top && y < c.top + c.height))) {
            c.mushrooms.push_back({x + 16, y, dword(entry, 8), travel});
        }
        // Both use the top surface as their origin in course space.
        // RotatingPlatform::TryInitOnCreate uses the flag handles.
        // The submerged room's 0x1800 pad has no enabling flag.
        if (kind == 0x5f && !word(entry, 6) &&
            (!dword(entry, 8) || ((c.spinRiver() || c.skySpin()) && dword(entry, 8) == 0x1800))) {
            c.launchers.push_back({x + 8, y});
        }
        // The upright P Switches in these rooms are single-use. Both the brick
        // conversion and the switch timer use the shared blue event.
        if ((c.iceFields() || c.vineRoom() || c.deepSwamp() || c.vineSwamp() || c.treetopBonus()) &&
            kind == 0x42 && !word(entry, 6) && !dword(entry, 8)) {
            c.sandSwitches.push_back({{x, y, 0}, false, false, true, true});
        }
        // The underwater caps and the ceiling switch above the 7-4
        // bonus shaft are inverted, single-use P Switches.
        if (((c.sharkCourse() && address.area == 2) || c.skySpin()) && kind == 0x42 && !word(entry, 6) &&
            dword(entry, 8) == 1) {
            c.sandSwitches.push_back({{x, y, 0}, true, false, true, true});
        }
        // BlueTileSwitch with default settings hides a single-use P Switch
        // in a brick. Both 1-4 and 6-6 use the same global timer.
        if (kind == 0x58 && !word(entry, 6) && !dword(entry, 8)) {
            c.sandSwitches.push_back({{x, y - 16, 0}, false, true, true, true});
        }
        if (c.spinCliffs() && kind == 0x42 && !word(entry, 6) && dword(entry, 8) == 0x101) {
            c.sandSwitches.push_back({{x, y, 0}, true, false, false, true});
        }
        if (c.spinCliffs() && kind == 0x2a && !word(entry, 6) && dword(entry, 8) == 1) {
            c.posts.push_back({x, y});
        }
        if (kind == 0xf4 && !word(entry, 6) && !(dword(entry, 8) & ~0x1137u)) {
            unsigned param = dword(entry, 8);
            unsigned side = (param >> 4) & 3;
            c.springs.push_back({x + (side == 1 ? 0 : side == 2 ? 16 : 8), y, param});
        }
        // WaterCurrent starts at the centre of a two-tile pipe rim.
        if (((c.beachCourse() && address.area == 2 && kind >= 0x30 &&
              kind <= ((c.reefCourse() || c.morayCourse() || c.eelCourse()) ? 0x33 : 0x31)) ||
             (cistern && kind == 0x32)) &&
            !dword(entry, 8)) {
            // CourseTableRecord::mCourseFlags enables the first group
            // of pipe jets on entry to the reef. Later switches are separate.
            unsigned event = word(entry, 6);
            if (!event || (cistern && event == 48) ||
                ((c.reefCourse() || c.eelCourse()) && event <= 16 && (word(settings, 0x18) & (1u << (event - 1))))) {
                static constexpr int dx[] = {16, 16, 32, 0}, dy[] = {0, 32, 16, 16};
                auto direction = static_cast<Course::Current::Direction>(kind - 0x30);
                c.currents.push_back({x + dx[direction], y + dy[direction], direction, std::uint8_t(event)});
            }
        }
        // Coin::AdvanceAngledMoveWithTrail. The low nibble selects
        // individual coins (1) or a trail creator (2). Both creators
        // in the underwater passage start at 45 degrees.
        if (c.beachCourse() && address.area == 2 && kind == 0x39 && !word(entry, 6)) {
            auto param = dword(entry, 8);
            bool trail = param == 0x102 || param == 0x202;
            if (param == 0x101 || param == 0x201 || trail) {
                // Half a pixel per update at 22.5 or 45 degrees, rounded
                // from the original fixed12 sine and cosine tables.
                bool steep = trail || param == 0x201;
                c.angledCoins.push_back({x + 8, y + 16, steep ? 1448 : 1892, steep ? 1448 : 784, trail});
            }
        }
        // Plain, grid-aligned placed coins can share the animated
        // panel and the tile pickup/restore path. A later terrain
        // rectangle takes precedence over the seeded cell.
        if (word(entry, 0) == 0x39 && !word(entry, 6) && !dword(entry, 8) && x < 8192 && y < 4096) {
            static_assert(gTileFlagsBelow100[0x22] == 0x20000);
            c.storeTile(x / 16, y / 16, 0x22);
        }
        if (kind == 0x34 && c.lavaTower() && !word(entry, 6) && dword(entry, 8) == 3) {
            // Met starts upside down in its shell on the tower ledge.
            c.koopas.push_back({x + 8, y + 16, false, false, false, false, Course::KoopaSpawn::Shell});
        }
        if (kind == 0x34 && c.brickCave() && !word(entry, 6) && dword(entry, 8) <= 1) {
            // Met::TryInitOnCreate moves ceiling bodies four pixels up.
            bool ceiling = entry[8];
            c.koopas.push_back({x + 8, y + (ceiling ? 12 : 16), false, false, false, false,
                                ceiling ? Course::KoopaSpawn::Ceiling : Course::KoopaSpawn::Floor});
        }
        if ((kind == 0x35 || (kind == 0xc1 && (c.iceCastleHall() || c.spikeTower() || c.lavaTower()))) &&
            !word(entry, 6) && !dword(entry, 8)) {
            // Both Karon entries use the same origin in gKindIndexRows.
            c.dryBones.push_back({x + 8, y + 16, kind == 0xc1});
        }
        if ((c.bombCave() || c.bombBattery()) && !word(entry, 6)) {
            if (kind == 0x1c && !dword(entry, 8)) {
                c.bobOmbs.push_back({x + 8, y + 16});
            } else if (kind == 0x11f && dword(entry, 8) == 0x11) {
                // GoombaOrBombheiCreator, kind 1 facing down.
                c.bombPipes.push_back({x, y});
            } else if (kind == 0xf3 && !dword(entry, 8)) {
                c.ceilingSpinies.push_back({x + 8, y});
            } else if (kind == 0x7e && dword(entry, 8) == 0x91133000) {
                c.drawbridges.push_back({x, y});
            }
        }
        if (kind == 0x5a && (c.wigglerCourse() || c.wigglerRide()) && !word(entry, 6)) {
            auto param = dword(entry, 8);
            require(!(param & ~0x10000000u), "Unsupported Wiggler variant");
            c.wigglers.push_back({{x + 8, y + 16}, bool(param)});
        }
        // KoopaTroopa::TryInitOnCreate selects motion and direction
        // from separate fields. Bit 8 affects only speed-cycle starts.
        if ((kind == 0x95 || kind == 0x96) && !word(entry, 6)) {
            using Spawn = Course::KoopaSpawn;
            unsigned param = dword(entry, 8);
            unsigned flight = (param >> 4) & 3, direction = (param >> 12) & 3;
            bool wings = kind == 0x96;
            if (wings ? !(param & ~0x3131u) && flight < 3 && direction < 3 : !(param & ~0x101u)) {
                c.koopas.push_back({x + 8, y + 16, bool(param & 1), wings, flight == 2, flight == 1, Spawn::None,
                                    Spawn::Direction(direction), bool(param & 0x100)});
            }
        }
        // StarCoin::TryInitOnCreate adds one tile and optional half-tile
        // offsets. The three low bits of the course state span all rooms.
        if (word(entry, 0) == 0xeb) {
            unsigned param = dword(entry, 8);
            unsigned index = (param >> 8) & 15;
            if (index < 3) {
                c.starCoins.push_back({x + 16 + ((param & 0xf0) ? 8 : 0), y + 16 + ((param & 15) ? 8 : 0), index,
                                       bool(param & 0xf0000), (param & 0xf000) == 0x1000});
            }
        }
        // Object kind 0x20 has zero spawn offsets. An area can contain
        // two goals, one in the regular view and one in the secret view.
        if (word(entry, 0) == 0x20) {
            c.goal = Course::Goal{x, y, (entry[11] >> 4) != 0};
        }
    }
    require(!c.upperWaterSwitch || (c.water && c.waterSwitch && c.water->event == c.waterSwitch->event &&
                                    c.upperWaterSwitch->event == c.water->event + 1),
            "Missing lower sewer switch or water surface");
    require(!c.striderCourse() || c.water || (c.wheels.empty() && c.striders.empty() && c.barrelCenters.empty()),
            "Missing river surface");
    require(c.striderCourse() || c.barrelCenters.empty() ||
                (c.water && c.waterSwitch && c.waterSwitch->event == c.water->event),
            "Missing barrel surface or switch");
    if (c.stoneArena()) {
        // The first horizontal mover is the arena floor. The three
        // shorter blocks below it form the sliding support.
        require(c.towerBoss && !c.stones.empty() && c.stones.front().dx && c.stones.front().y == c.towerBoss->y,
                "Missing tower arena floor");
    }
    require(!c.skipperArena || c.water.has_value(), "Missing water castle surface");
    require(!c.retrySegment || c.retrySegment + 1 < c.scrollPath.size(), "Missing retry camera segment");
    std::ranges::sort(c.islets, {}, &Course::Islet::x);
    std::ranges::sort(c.pulses, {}, &Course::Mushroom::x);
    if (c.kuriboArena) {
        require(c.heightMushrooms.size() == 2 && c.kuriboArena->button.x, "Missing castle switch or lifts");
    }
    std::ranges::sort(c.heightMushrooms, {}, &Course::Mushroom::x);
    if (c.forwardLifts()) {
        // A forward-only camera crosses each activation edge once.
        std::ranges::sort(c.lifts, {}, &Course::Lift::activationX);
    }
    std::ranges::sort(c.beetles, {}, &Course::BeetleSpawn::x);
    std::ranges::sort(c.skewers, {}, &Course::Skewer::axis);
    c.mixedSkewers = std::ranges::any_of(
        c.skewers, [&](const auto &spawn) { return spawn.horizontal != c.skewers.front().horizontal; });
    require(!c.mixedSkewers || (c.width <= 256 && c.height <= 256 && c.skewers.size() <= 12),
            "Mixed skewer room exceeds the active window");
    if (c.liftTower() || c.snakeTower()) {
        std::ranges::stable_sort(c.ironBalls, std::greater{}, &Course::IronBall::y);
    } else {
        std::ranges::sort(c.ironBalls, {}, &Course::IronBall::activationX);
    }
    if (!c.groundPlants.empty()) {
        readPlantHeads(c);
    }

    if (c.placedCoins.size() > 32) {
        std::sort(c.placedCoins.begin(), c.placedCoins.end(), [](auto a, auto b) { return a.row < b.row; });
    }
    // KaitenAmi carries only fully enclosed Bilikyu colliders. Both
    // anchors are stationary, so resolve attachments once at load.
    for (auto &spark : c.sparks) {
        for (unsigned i = 0; i < c.netPanels.size(); ++i) {
            auto pivot = c.netPanels[i];
            auto box = c.panelBounds();
            if (std::abs(spark.x - pivot.x) <= box.halfWidth - 10 &&
                std::abs(spark.y - pivot.y - box.offsetY) <= box.halfHeight - 10) {
                spark.panel = 1u << i;
                break;
            }
        }
    }
    if (!c.stripBlocks.empty()) {
        require(c.sandSwitches.size() == 1 && c.sandSwitches.front().event == 11, "Missing hanging block switch");
    }
    // FindFollowRecordOrFirst uses the low byte of the record ID.
    // AdvanceVerticalFollowScroll adds offsets to two reference lines.
    if (c.snakeHall()) {
        require(!c.snake.cells.empty() && c.snake.second, "Missing Snake Block chain");
    }
    if (c.towerShaft() || c.swingHall() || c.climbingTower() || c.wheelRoom() || c.wheelBonus() || c.squareRoom() || c.cloudCourse() ||
        c.tornadoCourse() || c.swingCourse() || c.duneCourse() || c.blockCourse() || c.skyLiftCourse() ||
        c.sewerRoom() || c.ironHall() || c.batteryHall() || c.beachCourse() || c.ghostHouse() || c.turntableHouse() ||
        c.ghostStairwell() || c.shaftLift || c.iceHills() || c.hasVine() || c.bombBattery() || c.skySpin() ||
        c.railClouds() || c.skyVine() || c.iceFields() || c.brickCourse() || c.cliffCourse() || c.tideCourse() ||
        c.spikeTower() || c.lavaTower() || c.stoneTower() || c.pipeForest() || c.pipeMaze() || c.firebarCourse() ||
        c.spinCliffs() || c.spinRiver() || c.tankHall() || c.tankRoom() || c.graveyard() || c.crusherTower() ||
        c.snakeTower() || webs || c.vineSwamp() || c.treetopBonus() || !c.ropes.empty()) {
        auto table = block(1);
        auto follow = slice(table, 0, 24);
        for (size_t i = 0; i + 24 <= table.size(); i += 24) {
            if (table[i + 16] == rect[9]) {
                follow = table.subspan(i, 24);
                break;
            }
        }
        auto lines = [&](unsigned offset) {
            auto upper = 64LL + std::int32_t(dword(follow, offset));
            auto lower = 128LL + std::int32_t(dword(follow, offset + 4));
            require(0 <= upper && upper <= lower && lower <= 192, "Invalid vertical follow lines");
            return Course::Follow{int(upper), int(lower)};
        };
        c.walking = lines(0);
        c.launching = lines(8);
    }
    // A chute reveals a column of enemies from top to bottom. Keep
    // the same single-cursor activation cost as a horizontal course.
    if (c.wigglerRide() && c.address.area == 2) {
        require(!c.wavePath.empty() && c.ceilingPipes.size() == 2, "Missing Wiggler ride");
    }
    if (c.shiftingShaft()) {
        require(c.wrapMask == 0xfffff && c.shiftingLifts[0].y && c.shiftingLifts[1].y && c.checkpoint && c.cameraFence,
                "Missing shifting lift shaft");
        // Equal-height patrols retain object order on every host.
        std::stable_sort(c.koopas.begin(), c.koopas.end(), [](const auto &a, const auto &b) { return a.y > b.y; });
    } else if (c.volcanoShaft()) {
        std::ranges::sort(c.koopas, std::greater{}, &Course::KoopaSpawn::y);
    } else {
        std::ranges::sort(c.koopas, {}, c.slideChute ? &Course::KoopaSpawn::y : &Course::KoopaSpawn::x);
    }
    // Several jets can share a column. Give simultaneous emissions a
    // deterministic order across standard library implementations.
    std::ranges::sort(c.currents, {}, [](const auto &p) { return std::pair{p.x, p.y}; });
    std::ranges::sort(c.angledCoins, {}, &Course::AngledCoin::x);
    if (webs) {
        require(webs->zones.size() <= 3 && webs->nests.size() <= 32, "Too many Scuttlebug records");
        std::ranges::sort(webs->nests, {}, &Course::WebRoom::Nest::x);
        c.webs = std::move(webs);
    }
    std::ranges::sort(c.bumpers, {}, &Course::Spawn::x);
    std::ranges::sort(c.sharkAmbushes);
    require(c.bobOmbs.size() <= 32 && c.bombPipes.size() <= 2, "Too many Bob-omb sources");
    require(c.wigglers.size() <= 32, "Too many Wigglers");
    if (morays) {
        require((c.eelCourse() || morays->zone.right > morays->zone.left) && morays->eels.size() <= 32,
                "Invalid moray room");
        sampleMorays(*morays);
        c.morays = std::move(morays);
    }
    std::ranges::sort(c.whirlpools, {}, &Course::WhirlpoolSpawn::x);
    std::ranges::sort(c.fish, {}, &Course::FishSpawn::x);
    std::ranges::sort(c.bloopers, {}, &Course::BlooperSpawn::x);
    std::ranges::sort(c.kelp, {}, &Course::Spawn::x);
    if (!c.chomps.empty()) {
        std::ranges::sort(c.chomps, {}, &Course::Spawn::x);
        readBitePath(c);
    }
    std::ranges::sort(c.springs, {}, &Course::Mushroom::x);
    if (c.volcanoShaft()) {
        std::ranges::sort(c.walkers, std::greater{}, &Course::WalkerSpawn::y);
    } else {
        std::sort(c.walkers.begin(), c.walkers.end(), [](auto a, auto b) { return a.x < b.x; });
    }
    auto image = [&](unsigned id, void *dest, size_t capacity) {
        auto bytes = file(id);
        if (!bytes.empty()) {
            decompress(bytes, {static_cast<u8 *>(dest), capacity});
        }
    };
    // File-table slot 7. Keep the coin and clock sprites resident.
    // Decode the layout anchors and matching OAM entries only on load.
    auto &hud = t.counters;
    std::array<u8, 0x2a80> glyphs{};
    image(0x789, glyphs.data(), glyphs.size());
    std::memcpy(hud.characters, glyphs.data(), sizeof(hud.characters));
    copy(slice(file(0x787), 0, sizeof(hud.palette)), hud.palette, sizeof(hud.palette));
    auto layout = file(0x788);
    auto counter = [&](unsigned slot, const CounterEntry(&entries)[4], unsigned digits, unsigned first) {
        int anchor = word(layout, 8 + slot * 8) & 4095;
        int top = word(layout, 10 + slot * 8) & 4095;
        for (unsigned i = 0; i < 4; ++i) {
            auto [xy, tile] = entries[i];
            int start = anchor + int(((xy >> 16) & 511) ^ 256) - 256;
            unsigned width = 8u << (xy >> 30);
            unsigned kind = i < digits ? first + i : tile & 1023;
            unsigned palette = (tile >> 12) & 15;
            require(start >= 0 && start + width <= 256 && top + int(xy & 255) == 256 &&
                        width == (i < digits ? 8u : 16u) && kind <= 12 && palette < 7,
                    "Unexpected counter layout");
            // Bit 15 enables a column. Pack palette, digit slot or fixed
            // character, and local X into the remaining three nibbles.
            for (unsigned x = 0; x < width; ++x) {
                hud.columns[start + x] = 0x8000 | (palette << 8) | (kind << 4) | x;
            }
        }
    };
    counter(0, gCoinDigitEntries, 2, 0);
    counter(1, gSecondsDigitEntries, 3, 2);
    image(0x68, t.characters, 0x3000);
    image(lookup(gBg2CharFileIds, set), t.characters + 0x3000, 0x7000);
    image(FILE_BG_NCG_D_2D_I_S_TIKEI_NOHARA_NCG_BIN, t.characters + 0xa000, 0x2000);
    image(lookup(gBg3CharFileIds, word(settings, 18)), t.characters + 0xc000, 0x5000);
    image(lookup(gBg1CharFileIds, word(settings, 6)), t.characters + 0x11000, 0x5000);
    // Keep the animation atlas above the three bank ranges. The shader
    // selects frames without rewriting the live tile graphics every tick.
    image(0xce, t.characters + 0x16000, 0x2000);
    image(FILE_BG_NCL_D_2D_A_J_JYOTYU_F_NCL_BIN, t.palette + 0x2f00, 0x200);
    image(FILE_BG_NCL_D_2D_I_S_TIKEI_NOHARA_NCL_BIN, t.palette + 0x2600, 0x400);
    // Each view selects a background record by ID, with the original
    // fallback to the first record when the ID isn't present.
    std::array<Bytes, 3> backgrounds;
    for (unsigned n = 0; n < 3; ++n) {
        auto table = block(n + 2);
        backgrounds[n] = table;
        for (size_t j = 0; j + 20 <= table.size(); j += 20) {
            if (word(table, j) == rect[11 + n]) {
                backgrounds[n] = table.subspan(j, 20);
                break;
            }
        }
    }
    auto layer = [&](unsigned n, unsigned offset) {
        auto record = backgrounds[n - 2];
        return record.empty() ? 0xffffu : word(record, offset);
    };
    // GetRectPaletteIndex uses BG1's screen, including the fallback
    // for an absent layer. Shared panels and OBJ use the same bank.
    unsigned screen = layer(2, 2);
    c.paletteIndex = gBg1ScreenPaletteIndices[screen < std::size(gBg1ScreenPaletteIndices) ? screen : 0];
    c.enemyPalette = gExtendedPaletteFileIds[1][c.paletteIndex] & 0xffff;
    image(gExtendedPaletteFileIds[0][c.paletteIndex] & 0xffff, t.palette + 0x2000, 0x400);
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
        // Mode 5 follows the top of the view. The descent to the
        // pool stays within the two map halves, so the GPU and pan
        // damage tracker can use the same precomputed origin.
        unsigned mode = layer(b, 12);
        bool fromTop = (mode >> 4) == 5;
        dst.bottomCameraY = fromTop ? c.top : c.top + c.height - 192;
        dst.verticalRate = gParallaxFactors[mode & 15];
        dst.offset = (fromTop ? 0 : 288) + 32 * int(s16(layer(b, 14)));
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
        // The tall cliff views use one sky band from the top through
        // line 328. Negative scroll continues that band's HBlank rate,
        // sampling the first 256 lines again above the physical map.
        if (i && (mode >> 4) == 4 && screen == 25 && dst.offset == 288 &&
            std::int64_t(c.height - 192) * dst.verticalRate > 288 * 4096) {
            dst.offset += repeatUpperPage;
        }
    }
    auto rectangles = file(gIndexedFileIds[index]);
    const Bytes offsets[] = {file(0x258), file(lookup(gEntryOffsetsFileIds, set)), file(FILE_BG_UNT_I_S_NOHARA_HD_BIN)};
    const Bytes shapes[] = {file(0x257), file(lookup(gEntryDataFileIds, set)), file(FILE_BG_UNT_I_S_NOHARA_BIN)};
    TileMapView writer{c};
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
    // Question, brick and hidden blocks that dispatch CONTENT_GROW_TILE_TRAIL.
    // Reuse the tile writer's panel set to prepare the climbing poses before
    // a strike, even when no vine exists at the entrance.
    static_assert(gTileFlagsBelow100[0x48] == 0x50008 && gTileFlagsBelow100[0x56] == 0x100006 &&
                  gTileFlagsBelow100[0xb4] == 0x20040034);
    if (!c.flyingRow.empty()) {
        std::ranges::sort(c.flyingRow, {}, &Course::FlyingBlock::x);
    }
    // The Mini maze tileset stores four independent 8 px contacts
    // per cell. Other tilesets reuse these IDs with different flags.
    c.miniMaze = false;
    for (unsigned id = 0x1c1; id <= 0x1cf; ++id) {
        if (writer.used[id] && (t.flags[id] & ~15u) == 0x08000000u) {
            c.miniMaze = true;
            break;
        }
    }
    c.vineBlock = !c.climbingTower() && (writer.used[0x48] || writer.used[0x56] || writer.used[0xb4]);
    // ContentBlock::CreateTripleEmittersAndObject creates a JumpStep
    // above the spent block. Reserve its model before the first hit.
    if (c.graveyard()) {
        unsigned xmax = std::min(unsigned(std::size(t.cells[0])), unsigned(c.left + c.width) / 16);
        unsigned ymax = std::min(unsigned(std::size(t.cells)), unsigned(c.top + c.height) / 16);
        for (unsigned y = c.top / 16; y < ymax; ++y) {
            for (unsigned x = c.left / 16; x < xmax; ++x) {
                if (t.cells[y][x] == 0x44) {
                    c.jumpBoard = {int(x * 16 + 8), int(y * 16)};
                }
            }
        }
    }
    if (c.brickCave()) {
        auto &seq = c.bricks;
        static_assert(gTileValueTable[0x84] == Course::BrickSequence::tile);
        require(seq.first && seq.last >= seq.first && seq.period && seq.steps.size() == seq.last - seq.first + 1 &&
                    c.sandSwitches.size() == 1 && c.sandSwitches.front().event == seq.first,
                "Invalid brick sequence");
        std::ranges::sort(seq.steps, {}, &Course::BrickSequence::Rect::event);
        for (unsigned i = 0; i < seq.steps.size(); ++i) {
            require(seq.steps[i].event == seq.first + i, "Missing brick event");
        }
        writer.used.set(Course::BrickSequence::tile);
    }
    // Switch blocks are actor records. Their brick is absent from the
    // tile layer until the actor is instantiated.
    for (auto &button : c.sandSwitches) {
        if (button.hidden && !c.fingerTarget) {
            auto row = (button.y + 16) / 16, col = button.x / 16;
            require(unsigned(row) < std::size(t.cells) && unsigned(col) < std::size(t.cells[0]),
                    "Switch block outside tile map");
            c.storeTile(col, row, 0x50);
            writer.used.set(0x50);
        }
    }
    if (std::ranges::any_of(c.sandSwitches, &Course::SandSwitch::blue)) {
        // TileMapView::ComputeRemappedTileFlags. Record only the cells
        // affected by the P Switch, once, outside the simulation loop.
        unsigned xmax = std::min(unsigned(std::size(t.cells[0])), unsigned(c.left + c.width) / 16);
        unsigned ymax = std::min(unsigned(std::size(t.cells)), unsigned(c.top + c.height) / 16);
        for (unsigned y = c.top / 16; y < ymax; ++y) {
            for (unsigned x = c.left / 16; x < xmax; ++x) {
                auto id = t.cells[y][x];
                if (!id || id >= std::size(t.flags)) {
                    continue;
                }
                auto f = t.flags[id];
                std::uint16_t active = f == Course::coinFlags ? 0x50
                                       : f == 0x100000        ? 0x22
                                       : id == 0x24           ? 0x29
                                       : id == 0x25           ? 0x21
                                                              : 0;
                if (active) {
                    c.blueTiles.push_back({std::uint16_t(x), std::uint16_t(y), id, active});
                }
            }
        }
    }
    c.balloonHeights.clear();
    if (!c.balloons.empty()) {
        sampleBalloonHeights(c);
    }
    if (c.redSwitch) {
        // RefreshAlternatePair copies the four characters at 0x1e80.
        // Keep both images resident and only invalidate changed cells.
        require(c.left + c.width <= 16 * int(std::size(t.cells[0])) && c.top + c.height <= 16 * int(std::size(t.cells)),
                "Red switch view outside tile map");
        constexpr auto panel = Course::redPanel;
        require(!writer.used[panel], "No free panel for red switch");
        writer.used.set(panel);
        t.flags[panel] = 0x80000;
        for (unsigned i = 0; i < 4; ++i) {
            t.panels[panel][i] = 0x7a + i;
        }
        for (int y = c.top / 16; y < (c.top + c.height) / 16; ++y) {
            for (int x = c.left / 16; x < (c.left + c.width) / 16; ++x) {
                auto cell = t.cells[y][x];
                if (cell == 0x1d || cell == 0x1e) {
                    c.redTiles.push_back({x, y, cell});
                }
            }
        }
    }
    if (doorEvent) {
        auto it = std::ranges::find(c.sandSwitches, doorEvent, &Course::Switch::event);
        require(it != c.sandSwitches.end(), "Missing timed door switch");
        c.stairs.doorSwitch = it - c.sandSwitches.begin();
        // Some panels cover decorative posts. Restore the original
        // tile IDs when the flag expires or the player leaves the room.
        for (auto index : c.passages) {
            const auto &entry = c.entrances[index];
            if (!entry.timed) {
                continue;
            }
            require(c.stairs.doorSwitch && entry.x >= c.left && entry.x + 32 <= c.left + c.width &&
                        entry.y >= c.top + 32 && entry.y + 16 <= c.top + c.height,
                    "Invalid timed door");
            auto &background = c.doorBackgrounds.emplace_back();
            for (int i = 0; i < 6; ++i) {
                background[i] = t.cells[entry.y / 16 - 2 + i / 2][entry.x / 16 + i % 2];
                require(!t.flags[background[i]], "Occupied timed door");
                writer.used.set(0x3a + i);
            }
        }
    }
    if (c.stairs.event) {
        require(set == 0x17, "Unknown stair tileset");
        std::array<u8, 0x3400> images{};
        image(lookup(gTileImageFileIds, set), images.data(), images.size());
        bakeStairs(c, images, writer.used);
    }
    if (c.finalMaze()) {
        // A wrong choice redirects the columns beyond the right edge to
        // the beginning of this corridor. Bake only the visible differences.
        require(c.regions.size() == 2 && c.firebars.size() == 2 && c.firebars.back().x == 2168,
                "Missing maze markers or firebars");
        for (auto &part : c.regions) {
            require(part.left >= c.left && part.right > part.left && part.right + 256 <= c.left + c.width &&
                        part.top < part.bottom && !part.gates.empty() && part.gates.size() <= 8,
                    "Invalid maze bounds");
            for (int y = c.top / 16; y < (c.top + c.height) / 16; ++y) {
                for (int i = 1; i < 16; ++i) {
                    int x = part.right / 16 + i;
                    auto normal = t.cells[y][x], loop = t.cells[y][part.left / 16 + i];
                    if (normal != loop) {
                        part.panels.push_back({x, y, normal, loop});
                    }
                }
            }
        }
    }
    if (c.burnerHall()) {
        require(c.sandSwitches.size() == 1 && c.lifts.size() == 1, "Missing burner hall switch or lift");
        auto &button = c.sandSwitches.front();
        t.cells[(button.y + 16) / 16][button.x / 16] = 0x50;
        // The 16x16 BoundsRecord is fixed. Reuse the ordinary wall and
        // floor probes and let the cannon mesh cover the collision cell.
    }
    if (!c.burners.empty()) {
        static_assert(gTileFlagsBelow100[0x28] == 0x10000);
        for (auto &jet : c.burners) {
            t.cells[jet.y / 16][jet.x / 16] = 0x28;
        }
    }
    if (c.mirrorChamber()) {
        require(c.width == 512 && c.height == (c.viewId == 5 ? 512 : 192) && c.left + 2 * c.width <= 8192 &&
                    c.top + c.height <= 4096 && c.sandSwitches.size() == 1,
                "Invalid mirror room");
        // The previous flip leaves the second chamber on its right-hand
        // map. Always keep the destination half immediately after the source.
        if (c.viewId == 4) {
            for (int y = c.top / 16; y < (c.top + c.height) / 16; ++y) {
                auto row = t.cells[y] + c.left / 16;
                std::swap_ranges(row, row + 32, row + 32);
            }
        }
        auto &button = c.sandSwitches.front();
        t.cells[(button.y + 16) / 16][button.x / 16] = 0x50;
        if (c.viewId == 1) {
            // The first chamber alone has two ScrollEdgeMarker stops.
            c.left += 128;
            c.width = 256;
        }
    }
    bakePipes(t, [this](unsigned id) { return file(id); }, writer.used);

    if ((c.swingCourse() && !c.swings.empty()) || c.switchbackCourse() || c.railClouds() || c.wheelBonus()) {
        c.prepareTileTracks();
        // Even the fastest lift must cross at most one end per step.
        require(std::ranges::all_of(c.liftTracks, [](const auto &track) { return track.path.size() > 6; }),
                "Missing or short lift rail");
    }
    if (c.switchbackCourse()) {
        require(c.liftTracks.size() == 1 && c.wheelTracks.size() == 2 &&
                    std::ranges::all_of(c.wheelTracks, [](const auto &track) { return !track.path.empty(); }),
                "Missing platform rail");
    }
    // Each patrol follows one fixed strip. Resolve both probes once
    // after building the cell map, including nets behind a moving panel.
    for (auto &k : c.netKoopas) {
        unsigned row = (k.y - 7) / 16, column = k.x / 16;
        auto mesh = [&](unsigned pos) {
            unsigned y = k.vertical ? pos : row, x = k.vertical ? column : pos;
            if (y >= std::size(t.cells) || x >= std::size(t.cells[0])) {
                return false;
            }
            auto id = t.cells[y][x];
            return id < std::size(t.flags) && Course::isNet(t.flags[id]);
        };
        unsigned first = k.vertical ? row : column, end = first + 1;
        require(mesh(first), "Missing climbing net");
        while (first && mesh(first - 1)) {
            --first;
        }
        while (mesh(end)) {
            ++end;
        }
        // Side probes reach three pixels behind the centre, with an
        // extra pixel subtracted on the left. Vertical probes sample
        // the feet and twelve pixels above them.
        k.low = int(first) * 16 + (k.vertical ? 12 : -2);
        k.high = int(end) * 16 + (k.vertical ? 0 : 3);
    }
}

std::span<const MapCourse> normalCourseOrder() {
    return gNormalCourseOrder;
}

std::optional<Address> mapDestination(Address from, bool secret) {
    if (from.world - 1 >= std::size(gCourseExits) || from.course - 1 >= std::size(gCourseExits[0])) {
        return {};
    }
    unsigned target = gCourseExits[from.world - 1][from.course - 1][secret];
    if (!target) {
        return {};
    }
    return Address{target >> 4, target & 15, 1};
}

void Level::preloadNext(const Cartridge &cart, unsigned count) {
    if (!count) {
        return;
    }
    if (auto gate = start().warp) {
        if (!following) {
            following = std::make_unique<Level>(cart, Address{gate->world, 1, 1});
        }
        following->preloadNext(cart, count - 1);
        return;
    }
    const auto address = start().address;
    auto order = normalCourseOrder();
    auto it = std::ranges::find_if(
        order, [&](MapCourse stop) { return stop.world == address.world && stop.course == address.course; });
    if (it == order.end()) {
        return;
    }
    Level *level = this;
    while (count && ++it != order.end()) {
        if (!level->following) {
            level->following = std::make_unique<Level>(cart, Address{it->world, it->course, 1});
        }
        level = level->following.get();
        --count;
    }
}

// A return pipe can lead to a free drop above the view. Keep
// ordinary standing entrances unavailable to unrelated pipe pairs.
static bool plainPipeExit(const Course &room, const Course::Entrance &entry) {
    return !entry.type && (room.brickCave() || (room.seesawCourse() && entry.y < room.top));
}

Course *Level::destination(unsigned area, unsigned id, bool door) const {
    for (auto &room : rooms) {
        if (room->address.area == area) {
            auto entry = room->find(id);
            if (entry && entry->view == room->viewId &&
                (entry->acceptsPassage(door) || (door && room->dropArrival(*entry)) ||
                 (!door && plainPipeExit(*room, *entry)) ||
                 (!door && entry->type == 21 && room->vineRoom() && !room->entranceZones.empty()) ||
                 (!door && entry->type == 20 &&
                  (!room->entranceZones.empty() ||
                   (room->address.world == 8 && room->address.course == 6 && room->address.area == 2))))) {
                return room.get();
            }
        }
    }
    return nullptr;
}

Level::Level(const Cartridge &cart, Address address, std::optional<unsigned> entrance, bool followPipes) {
    rooms.push_back(std::make_unique<Course>());
    cart.load(address, *rooms.front(), entrance);
    if (!followPipes) {
        return;
    }
    for (size_t i = 0; i < rooms.size(); ++i) {
        auto &room = *rooms[i];
        if (room.bellows) {
            auto &pipe = *room.bellows;
            if (!destination(pipe.area, pipe.entry)) {
                auto target = std::make_unique<Course>();
                cart.load({address.world, address.course, pipe.area}, *target, pipe.entry);
                auto exit = target->find(pipe.entry);
                require(exit && exit->view == target->viewId && exit->acceptsPassage(false),
                        "Invalid bellows pipe exit");
                rooms.push_back(std::move(target));
            }
        }
        if (room.drain && !destination(room.address.area, room.drain->entry)) {
            auto target = std::make_unique<Course>();
            cart.load(room.address, *target, room.drain->entry);
            rooms.push_back(std::move(target));
        }
        for (auto &zone : room.entranceZones) {
            if (!destination(zone.area, zone.entry, zone.standing)) {
                auto target = std::make_unique<Course>();
                cart.load({address.world, address.course, zone.area}, *target, zone.entry);
                auto exit = target->find(zone.entry);
                require(exit && exit->view == target->viewId, "Missing entrance zone destination");
                require(zone.standing ? !exit->type || target->dropArrival(*exit)
                                      : exit->type == (target->vineRoom() ? 21u : 20u),
                        "Invalid entrance zone destination");
                rooms.push_back(std::move(target));
            }
        }
        for (auto &link : room.sideExits) {
            auto outgoing = room.address;
            outgoing.area = link.area;
            if (!destination(outgoing.area, link.entry, !link.pipe)) {
                auto target = std::make_unique<Course>();
                cart.load(outgoing, *target, link.entry);
                auto exit = target->find(link.entry);
                require(exit && exit->acceptsPassage(!link.pipe), "Invalid side exit");
                rooms.push_back(std::move(target));
            }
        }
        for (auto index : room.passages) {
            const auto &e = room.entrances[index];
            bool arena =
                e.door() && ((room.finalMaze() && e.targetArea == 3 && !e.targetId) ||
                             (room.address.area == 1 &&
                              ((room.address.world == 1 && ((room.address.course == 7 && e.targetArea == 2) ||
                                                            (room.address.course == 8 && e.targetArea == 3))) ||
                               (room.secondTower() && e.targetArea == 3) ||
                               ((room.climbingTower() || room.liftTower() || room.spikeTower() || room.lavaTower() ||
                                 room.stoneTower() || room.crusherTower() || room.snakeTower() || room.dryHall()) &&
                                e.targetArea == 2))));
            bool passage =
                e.door() && (((room.ironHall() || room.skewerHall() || room.snakeHall() || room.swingHall() ||
                               room.iceCastleHall() || room.tankHall()) &&
                              e.targetArea == 2) ||
                             (room.batteryHall() && e.targetArea == 3) ||
                             (room.finalHall() && (room.viewId == 6 || room.viewId == 7) && e.targetArea == 2));
            // The side rooms share an area but use separate views. Match
            // the return link before making a cross-area door traversable.
            bool stairwell =
                (room.winterHouse() && room.address.area == 1 && e.door() && e.targetArea == 2 && e.targetId == 1) ||
                (room.turntableHouse() && room.address.area == 1 && e.door() && e.targetArea == 2 && e.targetId == 4) ||
                (room.ghostHouse() && e.timed && e.targetArea == 2 && e.targetId == 0) ||
                (room.fingerHouse() && ((room.address.area == 1 && e.targetArea == 2 && e.targetId == 0) ||
                                        (room.address.area == 2 && e.targetArea == 1 && !e.targetId)));
            // Two one-way doors lead to different views of the last area.
            // Each arrival has its own goal and no return passage.
            bool outside = e.door() && e.targetArea == 3 &&
                           ((room.winterHouse() && ((room.address.area == 1 && e.targetId == 0) ||
                                                    (room.address.area == 2 && room.viewId == 1 && e.targetId == 1))) ||
                            room.fingerHouse() || room.turntableHouse() || (room.ghostStairwell() && e.targetId == 0) ||
                            (room.ghostHouse() && e.timed && e.targetId == 1));
            bool house = e.door() && !e.timed &&
                         ((room.turntableHouse() && !stairwell && !outside && e.targetArea != room.address.area) ||
                          (room.ghostHouse() && e.targetArea == 2) || (room.ghostSideRoom() && e.targetArea == 1) ||
                          (room.winterHouse() && !stairwell &&
                           ((room.address.area == 1 && e.targetArea == 2) ||
                            (room.address.area == 2 && e.targetArea == 1))));
            bool door =
                e.door() && (arena || passage || house || stairwell || outside || room.wheelBonusDoor(e) ||
                             e.targetArea == room.address.area);
            if ((e.door() && !door) || destination(e.targetArea, e.targetId, door)) {
                continue;
            }
            if (door && !arena && !passage && !house && !stairwell && !outside && !room.wheelBonusDoor(e)) {
                auto exit = room.find(e.targetId);
                // The two burner halls are linked by reciprocal puzzle doors.
                bool pair = exit && room.finalHall() && exit->door() && exit->targetArea == room.address.area &&
                            exit->targetId == e.id;
                if (!exit || (exit->type != 0 && !pair && !(room.netTower() && exit->door()))) {
                    continue;
                }
            }
            auto target = std::make_unique<Course>();
            cart.load({address.world, address.course, e.targetArea}, *target, e.targetId);
            auto exit = target->find(e.targetId);
            if (exit && exit->view == target->viewId &&
                (exit->acceptsPassage(door) || (!door && plainPipeExit(*target, *exit))) &&
                (!arena || target->towerBoss || target->bridge) &&
                (!stairwell ||
                 ((target->ghostStairwell() || target->fingerHouse() || target->turntableHouse() ||
                   (target->winterHouse() && target->shaftLift)) && !exit->type)) &&
                (!outside || (target->ghostExit() && exit->door() && target->viewId == e.targetId && target->goal &&
                              target->goal->secret == (e.targetId == 1))) &&
                (!house || (exit->door() && exit->targetArea == room.address.area && exit->targetId == e.id &&
                            (target->ghostHouse() || target->ghostSideRoom() || target->winterHouse() ||
                             target->turntableHouse())))) {
                rooms.push_back(std::move(target));
            }
        }
    }
}

g3::Camera Course::camera(int x, int y, unsigned frame, bool collision) const {
    auto origin = viewOrigin(x, y);
    return {unsigned(origin.x), unsigned(origin.y), frame, animation[frame % animation.size()] | unsigned(collision)};
}
} // namespace native
