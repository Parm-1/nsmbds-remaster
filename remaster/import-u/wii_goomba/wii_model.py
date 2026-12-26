"""Read the rigid NSMB Wii actor geometry exported by the BRRES reader."""

import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from wii_tiles import decode_rgb5a3


def _sample(keys, frame):
    if frame <= keys[0][0]:
        return keys[0][1]
    for (start, a, da), (end, b, db) in zip(keys, keys[1:]):
        if frame < end:
            span = end - start
            t = (frame - start) / span
            return a + t * (span*da + t * (3*(b-a) - span*(2*da+db) + t*(2*(a-b)+span*(da+db))))
    return keys[-1][1]


def pose(bones, animation, frame):
    """Evaluate CHR0 in XYZ order and return one rigid transform per bone."""
    nodes = {node["name"]: node for node in animation["nodes"]}
    tracks = animation["tracks"]
    matrices, local_scales = [], []
    # Same ordered attributes and omission masks as librii CHR0Flags.
    for i, bone in enumerate(bones):
        scale, rotation, translation = map(list, (bone["scale"], bone["rotate"], bone["translate"]))
        node = nodes.get(bone["name"])
        ssc = bone["ssc"]
        if node is not None and node["flags"] & 1:
            flags = node["flags"]
            ssc = bool(flags & (1 << 10))
            values = iter(_sample(tracks[t], frame) for t in node["tracks"])
            identity = flags & (1 << 1)
            rt_zero = flags & (1 << 2)
            for axis in range(3):
                if identity or flags & (1 << 3):
                    scale[axis] = 1.
                elif not flags & (1 << 7):
                    scale[axis] = scale[0] if axis and flags & (1 << 4) else next(values)
            for base, group, model_bit, zero_bit in ((3, rotation,8,5),(6,translation,9,6)):
                for axis in range(3):
                    if identity or rt_zero or flags & (1 << zero_bit):
                        group[axis] = 0.
                    elif not flags & (1 << model_bit):
                        group[axis] = next(values)
            if next(values, None) is not None:
                raise ValueError("Unused CHR0 channel in " + bone["name"])
        sx, sy, sz = np.sin(np.radians(rotation))
        cx, cy, cz = np.cos(np.radians(rotation))
        rx = np.array([[1,0,0],[0,cx,-sx],[0,sx,cx]])
        ry = np.array([[cy,0,sy],[0,1,0],[-sy,0,cy]])
        rz = np.array([[cz,-sz,0],[sz,cz,0],[0,0,1]])
        parent = bone["parent"]
        matrix = np.eye(4)
        matrix[:3, :3] = rz @ ry @ rx @ np.diag(scale)
        matrix[:3, 3] = translation
        if parent != -1:
            if not 0 <= parent < i:
                raise ValueError("Expected ordered bones")
            if ssc:
                matrix[:3, :3] /= np.asarray(local_scales[parent])[:, None]
            matrix = matrices[parent] @ matrix
        matrices.append(matrix)
        local_scales.append(scale)
    return matrices


def _triangles(kind, count):
    if kind == 2 and count % 3 == 0:
        return [(i, i+1, i+2) for i in range(0, count, 3)]
    if kind == 3 and count >= 3:
        return [(i+1, i, i+2) if i%2 else (i, i+1, i+2) for i in range(count-2)]
    raise ValueError(f"Unexpected GX primitive {kind} with {count} vertices")


def polygons(model, mesh):
    """Return unique (position, normal, UV, bone) vertices and triangles."""
    fixed = mesh["vcd"] == 0x2600 and mesh["matrix"] == 0 and len(model["matrices"]) == 1
    if (not fixed and (mesh["vcd"] != 0x2e01 or mesh["matrix"] != -1)) or any(mesh["uv"][1:]):
        raise ValueError("Expected the rigid actor GX vertex layout")
    points = model["positions"][mesh["pos"]]
    normals = model["normals"][mesh["nrm"]]
    uvs = model["texcoords"][mesh["uv"][0]]
    vertices, faces, indices = [], [], {}
    for draw in mesh["draws"]:
        raw = bytes(draw["data"])
        offset = 0
        for _ in range(draw["count"]):
            kind = raw[offset]
            count = int.from_bytes(raw[offset+1:offset+4], "big")
            offset += 4
            emitted = []
            for _ in range(count):
                args = struct.unpack_from("<26H", raw, offset)
                offset += 52
                matrix, p, n, uv = args[0], args[9], args[10], args[13]
                if matrix % 3:
                    raise ValueError("Invalid GX matrix register index")
                # Rigid Wii coins use the mesh's one fixed matrix without
                # a per-vertex GX matrix register or a draw matrix table.
                slot = mesh["matrix"] if fixed else draw["matrices"][matrix//3]
                weights = model["matrices"][slot]["weights"]
                if len(weights) != 1 or weights[0]["weight"] != 1.:
                    raise ValueError("Expected one rigid bone per matrix")
                bone = weights[0]["bone_id"]
                key = (p,n,uv,bone)
                if key not in indices:
                    indices[key] = len(vertices)
                    vertices.append((points[p],normals[n],uvs[uv],bone))
                emitted.append(indices[key])
            for a,b,c in _triangles(kind, count):
                face = (emitted[a],emitted[b],emitted[c])
                if len(set(face)) == 3:
                    faces.append(face)
        if offset != len(raw):
            raise ValueError("Unexpected bytes following actor display list")
    return vertices, faces


def decode_texture(texture):
    """Decode the base-level RGB5A3 or CMPR texture into a PIL RGBA image."""
    width, height = texture["width"], texture["height"]
    if not 0 < width <= 1024 or not 0 < height <= 1024:
        raise ValueError("Unexpected actor texture size")
    raw = bytes(texture["data"])
    if texture["format"] == 5:
        return decode_rgb5a3(raw[:width*height*2], width, height)
    if texture["format"] != 14 or width%8 or height%8 or len(raw) < width*height//2:
        raise ValueError("Expected a tiled CMPR actor texture")

    def rgb565(word):
        r, g, b = word >> 11, (word >> 5) & 63, word & 31
        return (r<<3 | r>>2, g<<2 | g>>4, b<<3 | b>>2, 255)

    image = Image.new("RGBA",(width,height))
    pixels = image.load()
    offset = 0
    for y in range(0,height,8):
        for x in range(0,width,8):
            for dy, dx in ((0,0),(0,4),(4,0),(4,4)):
                a, b, selectors = struct.unpack_from(">HHI",raw,offset)
                offset += 8
                p, q = rgb565(a), rgb565(b)
                if a > b:
                    colors = (p,q,tuple((5*h+3*k)//8 for h,k in zip(p,q)),
                                  tuple((3*h+5*k)//8 for h,k in zip(p,q)))
                else:
                    middle = tuple((h+k)//2 for h,k in zip(p,q))
                    colors = (p,q,middle,(*middle[:3],0))
                for i in range(16):
                    pixels[x+dx+i%4,y+dy+i//4] = colors[(selectors>>(30-2*i))&3]
    return image


def texture_tile(texture, uvs, wrap_u, wrap_v):
    """Sample a wrapped region with a two-texel margin for an OBJ atlas."""
    import math

    image = decode_texture(texture)
    width, height = image.size
    us, vs = zip(*uvs)
    left = math.floor(min(us)*width)-2
    top = math.floor(min(vs)*height)-2
    right = math.ceil(max(us)*width)+2
    bottom = math.ceil(max(vs)*height)+2
    if right-left > 512 or bottom-top > 512:
        raise ValueError("Unexpected Wii texture footprint")

    def wrap(p, size, mode):
        if mode == "Mirror":
            p %= 2*size
            return min(p,2*size-1-p)
        if mode == "Repeat":
            return p%size
        if mode == "Clamp":
            return max(0,min(p,size-1))
        raise ValueError("Unsupported Wii texture wrap mode " + mode)

    xs = [wrap(x,width,wrap_u) for x in range(left,right)]
    ys = [wrap(y,height,wrap_v) for y in range(top,bottom)]
    pixels = np.asarray(image)
    return Image.fromarray(pixels[np.ix_(ys,xs)]), left, top
