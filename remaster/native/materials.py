"""Extend the validated plane probe with mapped tile and HUD inputs."""
from sprite_probe import observe
from instrument import instrument
from pathlib import Path
import sys

source, dest = map(Path, sys.argv[1:])
instrument(source, dest)
code = dest.read_text().replace('#include "planes.h"', '#include "wire.h"')
marker = "            colour_effects(bldcnt, eva, evb, evy, false, bool(bldcnt & 0x3f00));"
if code.count(marker) != 1:
    raise ValueError("Expected one scene pass")
code = code.replace(marker, """
            if (auto *tiles = sd::materials()) {
                // Snapshot mapped BG2 pages before the first terrain row.
                if (!y && record->stepValid && record->cnt[2] == 45057 &&
                    bg[2].pal_mask == 15 && record->step[0] == 256) {
                    static_assert(PAGE * 32 == sizeof tiles->vram);
                    for (int i = 0; i < 32; ++i)
                        memcpy(tiles->vram + i * PAGE, mem.bg[0][i], PAGE);
                    memcpy(tiles->palette, bg[2].pal, sizeof tiles->palette);
                    tiles->base = bg[2].chars;
                    tiles->map = bg[2].map;
                    tiles->valid = 1;
                }
                if (y < 16)
                    for (int x = 0; x < 256; ++x)
                        tiles->under[y][x] = rgb6(sec_c[x]) | (unsigned(sec_a[x]) << 24);
                tiles->blend[y] = bldcnt;
            }
""" + marker)
dest.write_text(observe(code))
