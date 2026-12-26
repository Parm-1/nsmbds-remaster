// This translation unit uses the project's headers and DS drawing functions.
// Keep the project's placement new separate from standard library definitions.
#include "g3/display.hpp"
#include "main/screen_oam.h"
#include "main/textured_strip.h"

namespace {
OamRecord oam[2][128];
u16 points[8];
u32 uv[4] = {0, 128u << 16, 128u, 128u | (128u << 16)};
} // namespace

void initScene(g3::Display &d) {
    d.mainOnTop = 1;
    gOamBufferFirstScreen = oam[0];
    gOamBufferSecondScreen = oam[1];
    gStripPoints = points;
    gStripPointCount = 4;
    gStripTextureCoords = uv;
    gStripTextureImageParam = 0;
    for (unsigned i = 0; i < 2; ++i) {
        auto &e = d.engine[i];
        for (auto &l : e.line) {
            l.control = 0x11210 | (i ? 0 : 0x108);
            l.bg[1] = 0x102;
        }
        e.palette[1] = i ? 0x4120 : 0x2505;
        e.palette[2] = i ? 0x5163 : 0x3169;
        e.palette[257] = i ? 0x7ff : 0x7fff;
        for (int y = 0; y < 8; ++y) {
            for (int x = 0; x < 4; ++x) {
                (i ? d.bgB : d.bgA)[y * 4 + x] = y == 0 ? 0x22 : (x == 0 ? 0x12 : 0x11);
                (i ? d.objB : d.objA)[y * 4 + x] = y == 0 || y == 7 ? 0x11 : (x == 0 ? 1 : x == 3 ? 0x10 : 0);
            }
        }
    }
    __builtin_memset(oam, 0, sizeof(oam));
    for (auto &list : oam) {
        for (auto &entry : list) {
            entry.mPositionAndFlags = 512;
        }
    }
}

void drawScene(g3::Display &d, unsigned frame, int offsetX, int offsetY) {
    gFirstScreenOamEntryCount = gSecondScreenOamEntryCount = 0;
    for (int i = 0; i < 2; ++i) {
        for (auto &l : d.engine[i].line) {
            l.scroll[1] = (frame * (i + 1)) & 511;
        }
        for (int j = 0; j < 48; ++j) {
            AddCenteredScreenOamEntry(i, (j * 37 + frame * (i + 1)) & 255, 8 + (j * 43) % 176, 0, 0, 0, j % 3);
        }
        __builtin_memcpy(d.engine[i].oam, oam[i], sizeof(oam[i]));
    }
    int x = offsetX * 32, y = offsetY * 42;
    reg_G3_POLYGON_ATTR = 0x1f00c0;
    for (int i = 0; i < 20; ++i) {
        int left = x + int((i * 691 + frame * 24) % 8192) - 4352;
        int top = y + int((i * 1423) % 6144) - 2560;
        points[0] = points[2] = left;
        points[4] = points[6] = left + 512;
        points[1] = points[5] = top;
        points[3] = points[7] = top - 512;
        reg_G3_COLOR = i % 2 ? 0x7e0 : 0x27ff;
        DrawTexturedStripVertices();
    }
    reg_G3_SWAP_BUFFERS = 0;
}
