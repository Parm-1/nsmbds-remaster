"""Read the grassland cloud from a local Wii bgB_0102.arc export."""
from pathlib import Path
import argparse
import re
import struct
from PIL import Image


def cloud(path):
    if path.stat().st_size > 8 * 1024 * 1024:
        raise ValueError("Unexpected background archive size")
    data = path.read_bytes()
    for match in re.finditer(b"TEX0", data):
        i = match.start()
        off, name, _, w, h, fmt = struct.unpack_from(">IIIHHI", data, i + 16)
        if not data.startswith(b"B_nohara_kumo2\0", i + name):
            continue
        if (w, h, fmt) != (256, 128, 5):
            raise ValueError("Expected 256x128 RGB5A3 texture")
        texture = Image.new("RGBA", (w, h))
        # RGB5A3 stores 4x4 tiles with two different channel layouts.
        for j, value in enumerate(struct.unpack_from(f">{w*h}H", data, i + off)):
            x = (j // 16 % (w // 4)) * 4 + j % 4
            y = j // (w * 4) * 4 + j // 4 % 4
            if value & 32768:
                rgb = tuple(((value >> shift) & 31) * 255 // 31 for shift in (10, 5, 0))
                a = 255
            else:
                rgb = tuple(((value >> shift) & 15) * 17 for shift in (8, 4, 0))
                a = (value >> 12) * 255 // 7
            texture.putpixel((x, y), rgb + (a,))
        return texture
    raise ValueError("Missing B_nohara_kumo2")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    image = cloud(args.archive)
    args.output.mkdir(parents=True, exist_ok=True)
    image.save(args.output / "cloud.png")
