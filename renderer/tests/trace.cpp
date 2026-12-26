#include "g3/trace.hpp"
#include "check.hpp"

using namespace g3;

int main(int argc, char **argv) {
    CHECK(argc == 2);
    auto state = std::make_unique<trace::Memory>();
    state->display.mainOnTop = 1;
    for (auto &l : state->display.engine[0].line) {
        l.control = 0x10108;
    }
    for (auto &l : state->display.engine[1].line) {
        l.control = 0x10000;
    }
    state->display.engine[1].palette[0] = 0x7c00;
    trace::Header header{};
    header.clearDepth = 32767;
    std::vector<trace::Polygon> polygons(1);
    auto &p = polygons[0];
    p.count = 4;
    p.attr = 0x1f00c0;
    auto file = std::fopen(argv[1], "w+b");
    CHECK(file);
    trace::Writer writer(file);
    for (int frame = 0; frame < 5; ++frame) {
        int left = 32 + frame * 16, right = left + 64;
        for (int i = 0; i < 4; ++i) {
            p.point[i] = {(i == 1 || i == 2) ? right : left, i < 2 ? 16 : 80, 32768, 4096, 0, 0, 0xff};
        }
        for (int y = 0; y < 192; ++y) {
            for (int x = 0; x < 256; ++x) {
                state->reference[0][y][x] = x >= left && x < right && y >= 16 && y < 80 ? 0xffff0000 : 0xff000000;
                state->reference[1][y][x] = 0xff0000fb;
            }
        }
        CHECK(writer.write(header, *state, polygons));
    }
    std::rewind(file);
    auto records = trace::read(file);
    CHECK(records.size() == 5 && records[1].pages.size() < records[0].pages.size());
    auto restored = std::make_unique<trace::Memory>();
    for (auto &r : records) {
        r.apply(*restored);
    }
    CHECK(std::memcmp(restored.get(), state.get(), sizeof(*state)) == 0);
    CHECK(std::fclose(file) == 0);

    // Reject malformed lengths before allocating or passing work to Vulkan.
    auto malformed = std::tmpfile();
    CHECK(malformed);
    header.signature = trace::magic;
    header.polygons = 2049;
    CHECK(std::fwrite(&header, sizeof(header), 1, malformed) == 1);
    std::rewind(malformed);
    expectError<std::runtime_error>([&] { trace::read(malformed); });
    std::fclose(malformed);
}
