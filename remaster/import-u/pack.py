"""Build the SingleDeck OBJ and PNG pack from decoded mesh data."""
from __future__ import annotations

import base64
from io import BytesIO
import json
import math
from pathlib import Path
import struct
import sys

from PIL import Image


def decode_bc3(texture):
    width, height = texture["Width"], texture["Height"]
    data = base64.b64decode(texture["bc3"], validate=True)
    size = (width + 3) // 4 * ((height + 3) // 4) * 16
    if len(data) != size:
        raise ValueError(f"Unexpected BC3 payload in {texture['Name']}")
    # DDS provides a standard container for Pillow's BC3 decoder.
    header = struct.pack("<7I", 124, 0x81007, height, width, size, 0, 0)
    header += bytes(44)
    header += struct.pack("<2I4s5I", 32, 4, b"DXT5", 0, 0, 0, 0, 0)
    header += struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    with Image.open(BytesIO(b"DDS " + header + data)) as image:
        return image.convert("RGBA")


def wrapped_at(coord, size, mode):
    if mode == "Mirror":
        coord %= 2 * size
        return min(coord, 2 * size - 1 - coord)
    if mode == "Wrap":
        return coord % size
    if mode in ("Clamp", "ClampToEdge"):
        return max(0, min(coord, size - 1))
    raise ValueError(f"Unsupported Wii U sampler addressing mode {mode}")


def padded_texture(texture, uv):
    image = decode_bc3(texture)
    width, height = image.size
    u, v = zip(*uv)
    x_start, x_end = math.floor(min(u) * width) - 2, math.ceil(max(u) * width) + 2
    y_start, y_end = math.floor(min(v) * height) - 2, math.ceil(max(v) * height) + 2
    if x_end - x_start > 512 or y_end - y_start > 512:
        raise ValueError("Tiled material exceeds the supported atlas region size")
    source = image.load()
    tile = Image.new("RGBA", (x_end - x_start, y_end - y_start))
    pixels = tile.load()
    xs = [wrapped_at(x, width, texture["wrapX"]) for x in range(x_start, x_end)]
    for y in range(y_start, y_end):
        row = wrapped_at(y, height, texture["wrapY"])
        for tx, x in enumerate(xs):
            pixels[tx, y - y_start] = source[x, row]
    return tile, x_start, y_start


def unit(vector):
    norm = math.hypot(*vector)
    return tuple(x / norm for x in vector)


def cross(a, b):
    return a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def convert(source: Path, output: Path):
    meshes = json.loads(source.read_text())
    tiles = [
        (mesh, texture, *padded_texture(texture, mesh["uv"]))
        for mesh in meshes
        for texture in mesh["textures"]
    ]
    atlas = Image.new("RGBA", (sum(t[2].width for t in tiles), max(t[2].height for t in tiles)))
    x_base = 0
    for mesh, texture, tile, x_start, y_start in tiles:
        atlas.paste(tile, (x_base, 0))
        width, height = texture["Width"], texture["Height"]
        mesh.setdefault("atlas_uv", {})[texture["Name"]] = [
            ((u * width - x_start + x_base) / atlas.width, 1 - (v * height - y_start) / atlas.height)
            for u, v in mesh["uv"]
        ]
        x_base += tile.width

    eye = unit((0.40, 0.28, 1))
    right = unit(cross((0, 1, 0), eye))
    up = cross(eye, right)
    positions = [p for m in meshes for pose in m["poses"] for p in pose["positions"]]
    x, y = zip(*[(dot(p, right), dot(p, up)) for p in positions])
    bounds = (min(x) - 0.02, min(y) - 0.02, max(x) + 0.02, max(y) + 0.02)
    out_files = {}
    for i, pose in enumerate(meshes[0]["poses"]):
        rows = ["# Local Wii U export", "# singledeck-frame " + " ".join(f"{v:.7g}" for v in bounds)]
        vertex_offset = 1
        for mesh in meshes:
            p = mesh["poses"][i]
            rows.append(f"g {mesh['name']}")
            for title, rows_data in (("v", p["positions"]), ("vt", mesh["atlas_uv"][p["texture"]]), ("vn", p["normals"])):
                rows.extend(title + " " + " ".join(f"{v:.7g}" for v in data) for data in rows_data)
            indices = mesh["indices"]
            for start in range(0, len(indices), 3):
                face = [x + vertex_offset for x in indices[start:start + 3]]
                rows.append("f " + " ".join(f"{p}/{p}/{p}" for p in face))
            vertex_offset += len(p["positions"])
        out_files[pose["name"]] = "\n".join(rows) + "\n"
    output.mkdir(parents=True, exist_ok=True)
    atlas.save(output / "kuribo.png")
    for name, mesh in out_files.items():
        (output / f"kuribo-{name}.obj").write_text(mesh, encoding="utf-8")
    print(f"{len(positions) // len(out_files)} vertices per pose, "
          f"{sum(len(m['indices']) // 3 for m in meshes)} triangles, "
          f"{atlas.width} × {atlas.height} RGBA atlas")


if __name__ == "__main__":
    convert(Path(sys.argv[1]), Path(sys.argv[2]))
