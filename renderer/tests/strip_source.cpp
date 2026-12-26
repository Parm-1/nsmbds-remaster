// Keep the project headers (which define placement new) separate from the C++ standard library.
#include "main/textured_strip.h"
#include "main/file_slot.h"
#include "autoload_3/transition_view_and_toon_state.h"
#include "background_pointer_getters.h"
#include "geometry_flush_and_node_opcodes.h"

MtxFx43 gViewMatrix{};
// Host writes reach the decoder immediately, so no deferred SDK buffer needs flushing.
void NNS_G3dGeFlushBuffer() {}
void G3_LoadMtx43(const void *matrix) {
    u32 words[12];
    __builtin_memcpy(words, matrix, sizeof(words));
    reg_G3X_GXFIFO = 0x17;
    for (u32 word : words) {
        reg_G3X_GXFIFO = word;
    }
}

void drawStrip() {
    for (int i = 0; i < 3; ++i) {
        gViewMatrix.mAxes.mElements[i * 3 + i] = 4096;
    }
    u16 points[] = {0xf000, 4096, 0xf000, 0xf000, 0, 4096, 0, 0xf000, 4096, 4096, 4096, 0xf000};
    u32 uv[] = {0, 128u << 16, 64, 64 | (128u << 16), 128, 128 | (128u << 16)};
    gStripPoints = points;
    gStripTextureCoords = uv;
    gStripTextureImageParam = 7u << 26;
    gStripPointCount = 6;
    gStripScale.SetComponents(2048, 2048, 4096);
    Vector offset(1024, 0, 0);
    DrawTexturedStrip(&offset);
}
