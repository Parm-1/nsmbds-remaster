"""Import the Wii U World 1-1 flat grass and dirt strip."""

import argparse
from pathlib import Path

from PIL import Image

from gtx import decode_gtx
from unpack import MAX_SIZE, entries, unpack_yaz0

TILESET = "Pa2_1-1_1"
# Wii U flat-ground unit 0 has matching grass and earth rows. Select four
# consecutive interior columns whose outer edges match closely when wrapped.
GRASS_TILES = (6, 7, 8, 9)
EARTH_TILES = (21, 22, 23, 24)
GRID_PITCH = 64
CONTENT_SIZE = 60
GUTTER = (GRID_PITCH - CONTENT_SIZE) // 2


def import_grass(archive: Path, output: Path):
    if archive.stat().st_size > MAX_SIZE:
        raise ValueError("Level archive exceeds the supported size")
    level = entries(unpack_yaz0(archive.read_bytes()))
    tileset = entries(unpack_yaz0(level[TILESET]))
    atlas = decode_gtx(tileset[f"BG_tex/{TILESET}.gtx"])
    if atlas.size != (2048, 512):
        raise ValueError("Unexpected World 1-1 terrain atlas layout")

    # Tile interiors are pasted without filtering or color changes. The 2-pixel
    # duplicated gutters on each edge are only useful within the source atlas.
    strip = Image.new("RGBA", (CONTENT_SIZE * len(GRASS_TILES), CONTENT_SIZE * 2))
    for row, indices in enumerate((GRASS_TILES, EARTH_TILES)):
        for column, i in enumerate(indices):
            x, y = (i % 32) * GRID_PITCH + GUTTER, (i // 32) * GRID_PITCH + GUTTER
            tile = atlas.crop((x, y, x + CONTENT_SIZE, y + CONTENT_SIZE))
            if tile.getchannel("A").getextrema() != (255, 255):
                raise ValueError(f"Expected opaque flat-ground tile {i}")
            strip.paste(tile, (column * CONTENT_SIZE, row * CONTENT_SIZE))
    output.parent.mkdir(parents=True, exist_ok=True)
    strip.save(output, format="PNG")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Local course_res_pack/1-1.szs")
    parser.add_argument("output", type=Path, help="Output path for grass.png")
    args = parser.parse_args()
    import_grass(args.archive, args.output)
