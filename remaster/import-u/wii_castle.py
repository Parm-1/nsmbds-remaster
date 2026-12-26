"""Render the Peach Castle mesh from a local NSMB Wii bgA_0104 archive.

The importer targets the static castle draw from this one MDL0 model.
References for the vertex buffers and GX display lists:
https://mkwiiki.org/wiki/MDL0
https://mkwiiki.org/wiki/Wii_Graphics_Code
"""

import argparse
import struct
from pathlib import Path

import numpy as np
from PIL import Image

from wii_tiles import decode_rgb5a3, read_u8


def name_at(data: bytes, offset: int) -> str:
    stop = data.find(b"\0", offset, offset + 128)
    if not 0 <= offset < stop:
        raise ValueError("Invalid BRRES string offset")
    return data[offset:stop].decode("ascii")


def castle_texture(data: bytes) -> np.ndarray:
    start = data.find(b"TEX0")
    while start >= 0:
        size, version, outer = struct.unpack_from(">IIi", data, start + 4)
        if outer == -start and version in (1, 3) and size <= len(data) - start:
            pixels, relative_name, _, width, height, fmt = struct.unpack_from(
                ">IIIHHI", data, start + 16
            )
            if name_at(data, start + relative_name) == "B_nohara_PeachCastle":
                if (width, height, fmt) != (128, 512, 5):
                    raise ValueError("Unexpected castle texture layout")
                begin = start + pixels
                texture = decode_rgb5a3(data[begin:begin + width * height * 2], width, height)
                return np.array(texture, dtype=np.float32)[..., :3]
        start = data.find(b"TEX0", start + 4)
    raise ValueError("Missing B_nohara_PeachCastle atlas")


def dictionary(data: bytes, start: int) -> dict[str, int]:
    size, count = struct.unpack_from(">II", data, start)
    if count > 256 or start + 24 + count * 16 > min(len(data), start + size):
        raise ValueError("Invalid MDL0 section dictionary")
    entries = {}
    for i in range(count):
        name, offset = struct.unpack_from(">ii", data, start + 32 + i * 16)
        entries[name_at(data, start + name)] = start + offset
    return entries


def coordinates(data: bytes, start: int, components: int) -> np.ndarray:
    offset = struct.unpack_from(">I", data, start + 8)[0]
    dtype = struct.unpack_from(">I", data, start + 24)[0]
    fraction, stride, count = struct.unpack_from(">BBH", data, start + 28)
    if dtype != 3 or stride != components * 2:
        raise ValueError("Expected signed fixed-point castle coordinates")
    values = np.frombuffer(data, dtype=">i2", offset=start + offset, count=count * components)
    return values.reshape(count, components).astype(np.float32) / (1 << fraction)


def castle_mesh(data: bytes) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    mdl = data.index(b"MDL0")
    _, version, parent = struct.unpack_from(">IIi", data, mdl + 4)
    if data[:4] != b"bres" or parent != -mdl or version != 11:
        raise ValueError("Expected the Wii background MDL0 v11 model")

    def section(index: int) -> dict[str, int]:
        offset = struct.unpack_from(">i", data, mdl + 16 + index * 4)[0]
        return dictionary(data, mdl + offset)

    methods, bones, materials, objects = section(0), section(1), section(8), section(10)
    draw = methods["DrawOpa"]
    bone_names, material_names, object_names = list(bones), list(materials), list(objects)
    obj = None
    for _ in objects:
        if data[draw] != 4:
            break
        material, mesh, bone = struct.unpack_from(">HHH", data, draw + 1)
        draw += 8
        if bone_names[bone] == "PeachCastle" and material_names[material] == "mt_PeachCastle":
            obj = objects[object_names[mesh]]
            break
    if obj is None or object_names[mesh] != "polygon11":
        raise ValueError("Missing expected PeachCastle mesh")
    mat = materials["mt_PeachCastle"]
    first_layer = mat + struct.unpack_from(">i", data, mat + 0x30)[0]
    link = first_layer + struct.unpack_from(">i", data, first_layer)[0]
    if (name_at(data, link) != "B_nohara_PeachCastle"
            or struct.unpack_from(">II", data, first_layer + 0x18) != (2, 2)):
        raise ValueError("Expected mirrored wrapping on the Wii castle atlas")

    # This draw uses 16-bit position, normal and UV indices, and an
    # 8-bit color index. It has a static matrix and one texture coordinate.
    vcd_lo, vcd_hi = struct.unpack_from(">II", data, obj + 0x0c)
    if (vcd_lo, vcd_hi) != (0x5e00, 3):
        raise ValueError("Unexpected castle GX vertex descriptor")
    pos_id, _, color_id, _, uv_id = struct.unpack_from(">5H", data, obj + 0x48)
    positions = coordinates(data, list(section(2).values())[pos_id], 3)
    coords = coordinates(data, list(section(5).values())[uv_id], 2)
    color = list(section(4).values())[color_id]
    color_offset = struct.unpack_from(">I", data, color + 8)[0]
    color_format, stride, count = struct.unpack_from(">IBxH", data, color + 24)
    if (color_format, stride) != (5, 4):
        raise ValueError("Expected RGBA8 vertex colors")
    colors = np.frombuffer(data, dtype=np.uint8, offset=color + color_offset, count=count * 4)
    colors = colors.reshape(count, 4)[:, :3].astype(np.float32) / 255

    size, _, offset = struct.unpack_from(">III", data, obj + 0x24)
    cursor = obj + 0x24 + offset
    end = cursor + size
    tris = []
    vertex = struct.Struct(">HHBH")
    while cursor < end:
        opcode = data[cursor]
        cursor += 1
        if opcode == 0:
            continue
        count = struct.unpack_from(">H", data, cursor)[0]
        cursor += 2
        after = cursor + count * vertex.size
        if after > end:
            raise ValueError("Truncated castle vertex data")
        vertices = list(vertex.iter_unpack(data[cursor:after]))
        cursor = after
        if opcode == 0x90 and count % 3 == 0:
            tris.extend(vertices[i:i + 3] for i in range(0, count, 3))
        elif opcode == 0x98:
            for i in range(count - 2):
                even = i % 2
                tris.append((vertices[i + even], vertices[i + 1 - even], vertices[i + 2]))
        else:
            raise ValueError(f"Unsupported castle GX primitive 0x{opcode:02x}")
    if len(tris) != struct.unpack_from(">I", data, obj + 0x44)[0]:
        raise ValueError("Castle triangle count disagrees with MDL0 header")
    indices = np.array(tris)
    return positions[indices[..., 0]], coords[indices[..., 3]], colors[indices[..., 2]]


def castle_image(data: bytes) -> Image.Image:
    positions, uvs, colors = castle_mesh(data)
    texture = castle_texture(data)
    # Front-facing side view with a small downward angle to show the roof.
    pitch = np.radians(2)
    x, y, z = positions.transpose(2, 0, 1)
    camera = np.stack([x, -y * np.cos(pitch) + z * np.sin(pitch),
                       z * np.cos(pitch) + y * np.sin(pitch)], axis=-1)
    density = 8
    lower = camera[..., :2].min(axis=(0, 1))
    upper = camera[..., :2].max(axis=(0, 1))
    width, height = np.ceil((upper - lower) * density + 8).astype(int)
    camera[..., :2] = (camera[..., :2] - lower) * density + 4
    frame = np.zeros((height, width, 4), np.uint8)
    depth = np.full((height, width), -np.inf, np.float32)
    tex_h, tex_w = texture.shape[:2]

    def mirror(index: np.ndarray, size: int) -> np.ndarray:
        repeated = index % (2 * size)
        return np.minimum(repeated, 2 * size - 1 - repeated)

    for triangle, uv, lighting in zip(camera, uvs, colors):
        a, b, c = triangle
        ab, ac = b - a, c - a
        area = ab[0] * ac[1] - ab[1] * ac[0]
        if abs(area) < 1e-4:
            continue
        x0, y0 = np.floor(triangle[:, :2].min(axis=0)).astype(int)
        x1, y1 = np.ceil(triangle[:, :2].max(axis=0)).astype(int)
        yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32) + .5
        px, py = xx - a[0], yy - a[1]
        s = (px * ac[1] - py * ac[0]) / area
        t = (ab[0] * py - ab[1] * px) / area
        z = a[2] + s * ab[2] + t * ac[2]
        depth_patch = depth[y0:y1, x0:x1]
        inside = (s >= 0) & (t >= 0) & (s + t <= 1) & (z > depth_patch)
        if not inside.any():
            continue
        s, t = s[inside, None], t[inside, None]
        source = uv[0] + s * (uv[1] - uv[0]) + t * (uv[2] - uv[0])
        source = source * (tex_w, tex_h) - .5
        u, v = np.floor(source).astype(int).T
        fu, fv = (source - np.stack([u, v], axis=-1)).T[..., None]
        left, right = mirror(u, tex_w), mirror(u + 1, tex_w)
        upper, lower = mirror(v, tex_h), mirror(v + 1, tex_h)
        top = texture[upper, left] * (1 - fu) + texture[upper, right] * fu
        bottom = texture[lower, left] * (1 - fu) + texture[lower, right] * fu
        baked = lighting[0] + s * (lighting[1] - lighting[0]) + t * (lighting[2] - lighting[0])
        rgb = (top * (1 - fv) + bottom * fv) * (.66 + .34 * baked)
        patch = frame[y0:y1, x0:x1]
        patch[inside, :3] = np.rint(rgb).astype(np.uint8)
        # Atlas alpha is used by the Wii material. The static castle's
        # exterior is opaque. The rendered canvas stays transparent.
        patch[inside, 3] = 255
        depth_patch[inside] = z[inside]

    image = Image.fromarray(frame)
    image = image.resize(((width + 1) // 2, (height + 1) // 2), Image.Resampling.LANCZOS)
    return image.crop(image.getbbox())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Local Object/bgA_0104.arc")
    parser.add_argument("output", type=Path, help="Output directory for wii-castle.png")
    args = parser.parse_args()
    image = castle_image(read_u8(args.archive)["bgA_0104.brres"])
    args.output.mkdir(parents=True, exist_ok=True)
    image.save(args.output / "wii-castle.png")
