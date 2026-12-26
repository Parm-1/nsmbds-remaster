"""Generate a gfx2d translation unit that exports native layer observations."""

from pathlib import Path

# These insertions run inside gfx2d_line with the live mapped VRAM, windows and
# display priorities. The extra pass only writes renderer scratch buffers.
SCENE = """
        auto *record = !e && display == 1 ? sd::planeLine(y) : nullptr;
        if (record) {
            record->disp = dispcnt;
            record->br = bright;
            for (int n = 0; n < 4; ++n) {
                record->cnt[n] = rd16(io + 8 + n * 2);
                record->x[n] = rd16(io + 0x10 + n * 4) & 511;
                record->y[n] = rd16(io + 0x12 + n * 4) & 511;
            }
            for (int n = 0; n < 2; ++n) {
                record->rx[n] = static_cast<s32>(rd32(io + 0x28 + n * 16) << 4) >> 4;
                record->ry[n] = static_cast<s32>(rd32(io + 0x2c + n * 16) << 4) >> 4;
            }
            if ((show & 4) && bg[2].kind == GFX2D_BG_AFFINE16 && !(record->cnt[2] & 0xc0)) {
                for (int n = 0; n < 4; ++n)
                    record->step[n] = static_cast<s16>(rd16(io + 0x20 + n * 2));
                record->step[4] = rec.bg_x[2];
                record->step[5] = rec.bg_y[2];
                record->stepValid = 1;
            }

            auto legacyLayer = [](unsigned tag, int x) {
                if (!(tag & OBJ_SEMI)) return int(tag & 0x3f);
                const unsigned alpha = (obj_attr[MARGIN + x] >> 2) & 15;
                return alpha ? int(0xc0 | (alpha + 1)) : 0x80;
            };
            auto rgb6 = [](unsigned c) {
                return ((c & 31) << 1) | ((c & 0x3e0) << 4) |
                    ((c & 0x7c00) << 7) | ((c & 0x8000) >> 7);
            };

            // Work back to front just like the display. BG0 is a hypothetical
            // polygon winner for the legacy tags and omitted for scene RGB.
            // This keeps an identical RGB pixel over scenery distinguishable.
            uint8_t polygon[256]{};
            for (int x = 0; x < 256; x += 8) store(top_c + x, back);
            memset(top_a, 0x20, 256);
            memset(sec_c, 0, 512);
            memset(sec_a, 0, 256);
            for (int i = 0; i < layers; ++i) {
                const Pushed &p = order[i];
                if (p.layer == 0 && has3d) {
                    for (int x = 0; x < 256; ++x)
                        if (win_mask[x] & 1) polygon[x] = 0x40 | legacyLayer(top_a[x], x);
                    continue;
                }
                if ((dispcnt & 7) == 5 && (p.layer == 2 || p.layer == 3)) {
                    // Capture the scenery before an opaque item gets covered
                    // by BG2. Once that happens the final winner no longer
                    // identifies the item, but its color can still bleed into
                    // a filtered ridge next to a block. The OBJ plane has one
                    // winner and this replay has SECOND enabled on each push.
                    for (int x = 0; x < 256; ++x) {
                        bool backdrop = top_a[x] == 16 &&
                            (sec_a[x] == 2 || sec_a[x] == 8 || sec_a[x] == 32);
                        unsigned scene = backdrop ? sec_c[x] : top_c[x];
                        record->garden[p.layer - 2][x] = polygon[x] ? 0 : rgb6(scene);
                    }
                    record->gardenMask |= 1u << (p.layer - 2);
                }
                const bool obj = p.layer >= 4;
                const unsigned id = obj ? 16u : 1u << p.layer;
                for (int x = 0; x < 256; ++x) {
                    bool on = obj ? (p.on[x] & (OBJ_ON | 3)) == (OBJ_ON | (p.layer & 3))
                                  : p.on[x] != 0;
                    if (on && (win_mask[x] & id)) polygon[x] = 0;
                }
                if (window) push_layer<true, true>(p);
                else push_layer<false, true>(p);
            }
            colour_effects(bldcnt, eva, evb, evy, false, bool(bldcnt & 0x3f00));
            for (int x = 0; x < 256; ++x) {
                record->layer[x] = polygon[x] ? polygon[x] : legacyLayer(top_a[x], x);
                record->rgb[x] = plane[0][x] | (plane[1][x] << 8) | (plane[2][x] << 16);
            }
        }

"""

OWNERS = """
        if (record) {
            for (int x = 0; x < 256; ++x) {
                const bool frontPolygon = has3d && top_a[x] == 1;
                auto identify = [has3d](unsigned tag) {
                    return tag & 0x10 ? 0x10 : has3d && tag == 1 ? 0x40 : 0;
                };
                unsigned owner = identify(top_a[x]);
                if (blends && (sec_a[x] & (bldcnt >> 8))) {
                    const unsigned objAlpha = (obj_attr[MARGIN + x] >> 2) & 15;
                    const bool semi = top_a[x] & OBJ_SEMI;
                    const int weight = semi && objAlpha ? 15 - objAlpha : evb;
                    const bool normalBlend = mode == 1 && (win_mask[x] & 0x20) &&
                        (top_a[x] & (bldcnt & 0x3f));
                    if (frontPolygon ? plane3d[3][x] < 31 : (semi || normalBlend) && weight)
                        owner |= identify(sec_a[x]);
                }
                record->owner[x] = owner;
            }
            record->valid = 1;
        }

"""


def instrument(source: Path, dest: Path):
    """Write the instrumented copy, preserving the pinned checkout."""
    code = source.read_text()
    insertions = (
        ('#include "gfx2d.h"\n', '#include "gfx2d.h"\n#include "planes.h"\n'),
        (
            '        for (int x = 0; x < 256; x += 8) store(top_c + x, back);\n',
            SCENE + '        for (int x = 0; x < 256; x += 8) store(top_c + x, back);\n',
        ),
        (
            '        if (!has3d && !blends && mode < 2 && !capture && display == 1 && !(bright >> 14)) {\n',
            OWNERS + '        if (!has3d && !blends && mode < 2 && !capture && display == 1 && !(bright >> 14)) {\n',
        ),
    )
    for marker, replacement in insertions:
        if code.count(marker) != 1:
            raise ValueError(f"Unexpected pinned gfx2d source around {marker.strip()}")
        code = code.replace(marker, replacement)
    dest.write_text(code)
