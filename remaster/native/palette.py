"""Compare fixed DS and enhanced 1-1 patches from native-run --enemy-route."""
import argparse
import colorsys
import hashlib
from pathlib import Path

from PIL import Image, ImageStat


# Coordinates are in gameplay pixels, excluding all pillarboxing and UI.
# Bind each crop to the actual RGB image. The item route shares some ticks.
PATCHES = {
    1010: ("79440223ca56850c", {
        "stone": (65, 142, 88, 152),
        "lawn": (107, 158, 158, 172),
        "sky": (8, 52, 90, 87),
        "turf": (74, 177, 150, 189),
    }),
    1160: ("ebce7c421fdeee0e", {
        "fence": (52, 156, 84, 175),
        "block": (160, 113, 175, 127),
        "hedge": (185, 162, 207, 175),
    }),
    2042: ("7449f52902617f29", {
        "gold": (18, 118, 54, 145),
        "peach": (64, 124, 95, 137),
        "brick": (101, 113, 117, 128),
        "bush": (121, 156, 139, 175),
    }),
    2390: ("b0a0c78b0adf434f", {
        "gold": (177, 121, 208, 139),
        "brick": (27, 82, 57, 95),
        "turf": (33, 177, 78, 189),
    }),
}


def compare(folder):
    for tick, (reference, patches) in PATCHES.items():
        ds = Image.open(folder / f"{tick}-ds.png").convert("RGB")
        hd = Image.open(folder / f"{tick}-hd.png").convert("RGB")
        if (ds.size != (256, 192) or hd.size != (1024, 768)
                or hashlib.sha256(ds.tobytes()).hexdigest()[:16] != reference):
            raise ValueError(f"Unexpected reference frame or dimensions at tick {tick}")
        for name, box in patches.items():
            source = ImageStat.Stat(ds.crop(box)).mean
            art = ImageStat.Stat(hd.crop(tuple(i * 4 for i in box))).mean
            # Hue of each mean sRGB triplet, wrapped to the shorter arc.
            h0, h1 = (colorsys.rgb_to_hsv(*(v / 255 for v in rgb))[0]
                      for rgb in (source, art))
            hue = ((h1 - h0) * 360 + 180) % 360 - 180
            delta = [round(b - a, 1) for a, b in zip(source, art)]
            print(f"{tick} {name:6s} RGB delta {delta}  hue {hue:+.1f}°")


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("proof", type=Path)
    compare(cli.parse_args().proof)
