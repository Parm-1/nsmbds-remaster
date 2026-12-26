"""Decode base-level, non-MSAA color textures from Wii U GTX containers.

Supports the 2D Thin1 layout of the World 1-1 Wii U assets. Addressing
follows the corresponding single-slice color case in BfresLibrary's GX2.cs.
"""
import base64
import struct

from PIL import Image

from pack import decode_bc3


def _base_level(blob):
    if len(blob) < 32 or blob[:4] != b"Gfx2":
        raise ValueError("Expected a Wii U GTX texture")
    position = struct.unpack_from(">I", blob, 4)[0]
    if position != 32:
        raise ValueError("Unexpected GTX header size")
    surface = None
    data = None
    while position < len(blob):
        if len(blob) - position < 32:
            raise ValueError("Truncated GTX block header")
        tag, header_size, _, _, kind, size, _, _ = struct.unpack_from(
            ">4s7I", blob, position)
        start = position + header_size
        end = start + size
        if tag != b"BLK{" or header_size != 32 or end > len(blob):
            raise ValueError("Invalid GTX block size or signature")
        if kind == 11:
            if surface is not None or size < 136:
                raise ValueError("Expected one GTX surface")
            surface = struct.unpack_from(">16I", blob, start)
            if blob[start + 132:start + 136] != bytes(range(4)):
                raise ValueError("Unsupported GTX channel selectors")
        elif kind == 12:
            if data is not None:
                raise ValueError("Expected one GTX image block")
            data = memoryview(blob)[start:end]
        position = end
    if surface is None or data is None:
        raise ValueError("GTX base texture is missing")
    return surface, data


def decode_gtx(blob: bytes) -> Image.Image:
    surface, data = _base_level(blob)
    dim, width, height, depth, _, fmt, aa, use, size, _, _, _, mode, swizzle, _, pitch = surface
    if ((dim, depth, aa, use, mode) != (1, 1, 0, 1, 4)
            or fmt not in (0x1A, 0x33)
            or not 0 < width <= 2048 or not 0 < height <= 2048
            or size != len(data)):
        raise ValueError("Unsupported GX2 color surface layout")
    unit = 4 if fmt == 0x33 else 1
    stride = 16 if fmt == 0x33 else 4
    cols = (width + unit - 1) // unit
    rows = (height + unit - 1) // unit
    if pitch < cols or pitch % 32 or pitch * ((rows + 15) // 16) * 16 * stride != size:
        raise ValueError("GTX payload does not match its padded pitch")

    linear = bytearray(cols * rows * stride)
    bank_pipe_swizzle = (swizzle >> 8) & 7
    for y in range(rows):
        for x in range(cols):
            # A microtile holds 8x8 pixels, or 8x8 BC3 blocks. RGBA8 and
            # BC3 arrange the three low X/Y bits in different orders.
            if fmt == 0x33:
                within_microtile = (x & 7) * 2 + (y & 1) + (y & 6) * 8
            else:
                within_microtile = (x & 3) + (y & 1) * 4 + (x & 4) * 2 + (y & 6) * 8
            macro_index = (y // 16) * (pitch // 32) + x // 32
            in_lane = (within_microtile + macro_index * 64) * stride
            pipe = ((y >> 3) ^ (x >> 3)) & 1
            bank_low = ((y >> 5) ^ (x >> 3)) & 1
            bank_high = ((y >> 4) ^ (x >> 4)) & 1
            lane = (pipe | bank_low << 1 | bank_high << 2) ^ bank_pipe_swizzle
            address = ((in_lane & ~255) << 3) | (lane << 8) | (in_lane & 255)
            index = (y * cols + x) * stride
            linear[index:index + stride] = data[address:address + stride]

    if fmt == 0x1A:
        return Image.frombytes("RGBA", (width, height), bytes(linear))
    return decode_bc3({"Width": width, "Height": height, "Name": "GTX base level",
                       "bc3": base64.b64encode(linear)})
