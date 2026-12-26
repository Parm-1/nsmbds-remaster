// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "NDS.h"
#include "NDSCart.h"
#include "Args.h"
#include <filesystem>
#include <fstream>
#include <span>
#include <cstdio>
#include <cstring>

namespace player {
namespace fs = std::filesystem;
using melonDS::u32;
using melonDS::u8;
inline void check(bool ok, const std::string &error) {
    if (!ok) {
        throw std::runtime_error(error);
    }
}
inline u32 checksum(std::span<const u8> bytes) {
    u32 sum = 2166136261u;
    for (auto b : bytes) {
        sum = (sum ^ b) * 16777619u;
    }
    return sum;
}
struct Input {
    uint16_t keys = 0xfff;
    u8 x = 0, y = 255; // y=255 releases the stylus
    void apply(melonDS::NDS &nds) const {
        nds.SetKeyMask(keys);
        if (y < 192) {
            nds.TouchScreen(x, y);
        } else {
            nds.ReleaseScreen();
        }
    }
};
static_assert(sizeof(Input) == 4);

class File {
    std::unique_ptr<FILE, int (*)(FILE *)> file{nullptr, fclose};

public:
    void create(const fs::path &path) {
        file.reset(std::fopen(path.c_str(), "wbx"));
        check(bool(file), "Cannot create new file (already exists or unwritable): " + path.string());
    }
    void write(const void *data, size_t n) {
        if (n && fwrite(data, 1, n, file.get()) != n) {
            throw std::runtime_error("Write failed");
        }
    }
    void close() {
        if (file) {
            check(fclose(file.release()) == 0, "Could not finalize output");
        }
    }
};

// Little-endian Linux. The movie starts at cold boot with the exact initial
// save, followed by one four-byte input per emulated frame. No ROM data.
class Session {
    fs::path save;
    bool dirty = false, persistent = false;
    std::ifstream movie;
    File recording;
    bool writing = false;
    u32 romID = 0;

public:
    uint64_t remaining = 0;
    void boot(melonDS::NDS &nds, const fs::path &rom, const fs::path &record, const fs::path &replay, bool headless,
              bool fresh) {
        auto length = fs::file_size(rom);
        check(length >= 0x4000 && length <= 512 * 1024 * 1024, "Expected an uncompressed DS ROM (16 KiB to 512 MiB)");
        auto bytes = std::make_unique_for_overwrite<u8[]>(length);
        check(bool(std::ifstream(rom, std::ios::binary).read(reinterpret_cast<char *>(bytes.get()), length)),
              "ROM read failed");
        auto word = [&](unsigned offset) {
            u32 value;
            std::memcpy(&value, bytes.get() + offset, 4);
            return value;
        };
        for (unsigned offset : {0x20, 0x30}) {
            uint64_t start = word(offset), size = word(offset + 12);
            check(start >= 0x200 && size && !(start & 3) && start + ((size + 3) & ~3ull) <= length,
                  "Invalid DS ARM program range. Supply an uncompressed .nds file");
        }
        romID = checksum({bytes.get(), length});
        auto cart = melonDS::NDSCart::ParseROM(std::move(bytes), length, &dirty);
        check(bool(cart), "melonDS could not parse the DS cartridge");
        nds.SetNDSCart(std::move(cart));
        nds.Reset();
        save = rom.string() + ".g3.sav";
        auto len = nds.GetNDSSaveLength();
        persistent = !fresh && !headless && replay.empty() && record.empty();
        writing = !record.empty();
        std::array<u32, 3> header{0x31493347, romID, len}; // G3I1
        std::vector<u8> data(len);
        if (!replay.empty()) {
            auto size = fs::file_size(replay);
            auto prefix = sizeof(header) + len;
            check(size > prefix && (size - prefix) % sizeof(Input) == 0, "Invalid input recording length");
            remaining = (size - prefix) / sizeof(Input);
            movie.open(replay, std::ios::binary);
            decltype(header) found{};
            check(bool(movie.read(reinterpret_cast<char *>(found.data()), sizeof(found))) && header == found,
                  "Input recording version, ROM or save size mismatch");
            check(bool(movie.read(reinterpret_cast<char *>(data.data()), len)), "Truncated initial save");
            nds.SetNDSSave(data.data(), len);
        } else if (!fresh && fs::exists(save)) {
            check(len && fs::file_size(save) == len, "Incorrect save size: " + save.string());
            check(bool(std::ifstream(save, std::ios::binary).read(reinterpret_cast<char *>(data.data()), len)),
                  "Save read failed");
            nds.SetNDSSave(data.data(), len);
        }
        dirty = false;
        if (writing) {
            recording.create(record);
            recording.write(header.data(), sizeof(header));
            recording.write(nds.GetNDSSave(), len);
        }
        nds.RTC.SetDateTime(2026, 1, 1, 12, 0, 0);
        nds.SetupDirectBoot(rom.filename().string());
        nds.Start();
    }
    Input next(Input input) {
        if (movie.is_open()) {
            check(remaining && bool(movie.read(reinterpret_cast<char *>(&input), sizeof(input))),
                  "Missing input frame");
            check(input.keys <= 4095 && (input.y < 192 || input.y == 255), "Invalid input frame");
            --remaining;
        }
        if (writing) {
            recording.write(&input, sizeof(input));
        }
        return input;
    }
    void flush(melonDS::NDS &nds) {
        if (!persistent || !dirty || !nds.GetNDSSaveLength()) {
            return;
        }
        File file;
        auto temp = save.string() + ".tmp";
        file.create(temp);
        file.write(nds.GetNDSSave(), nds.GetNDSSaveLength());
        file.close();
        fs::rename(temp, save);
        dirty = false;
    }
    void finish(melonDS::NDS &nds) {
        flush(nds);
        recording.close();
    }
};
} // namespace player
