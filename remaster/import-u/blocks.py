#!/usr/bin/env python3
"""Export question-block art from a local Wii U World 1-1 course pack."""

import argparse
from pathlib import Path

from PIL import Image

from gtx import decode_gtx
from unpack import MAX_SIZE, entries, unpack_yaz0


def export_blocks(course: Path, output: Path) -> None:
    if course.stat().st_size > MAX_SIZE:
        raise ValueError("Course archive exceeds 64 MiB")

    members = entries(unpack_yaz0(course.read_bytes()))
    primary = entries(unpack_yaz0(members["Pa0_jyotyu"]))
    animation = decode_gtx(primary["BG_tex/hatena_anime_L.gtx"])
    tiles = decode_gtx(primary["BG_tex/Pa0_jyotyu.gtx"])
    if animation.size != (128, 2048) or tiles.size != (2048, 512):
        raise ValueError("Unexpected question-block texture dimensions")

    # Trim the four-texel extrusion on each side of each 128px tile.
    size = 120
    sheet = Image.new("RGBA", (size, 16 * size))
    for frame in range(16):
        top = frame * 128 + 4
        sheet.paste(animation.crop((4, top, 124, top + size)), (0, frame * size))

    # The large static tiles wrap between two atlas rows. Join the two
    # 128 × 64 strips before trimming the four-texel outer extrusion.
    used = Image.new("RGBA", (128, 128))
    used.paste(tiles.crop((1280, 192, 1408, 256)), (0, 0))
    used.paste(tiles.crop((256, 256, 384, 320)), (0, 64))
    used = used.crop((4, 4, 124, 124))

    output.mkdir(parents=True, exist_ok=True)
    sheet.save(output / "question.png")
    used.save(output / "question-used-v2.png")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("course", type=Path, help="path to course_res_pack/1-1.szs")
    parser.add_argument("output", type=Path, help="destination folder for PNGs")
    args = parser.parse_args()
    export_blocks(args.course, args.output)


if __name__ == "__main__":
    main()
