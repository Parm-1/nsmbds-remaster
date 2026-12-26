"""Read local Wii U Yaz0/SARC archives."""
from pathlib import Path
import struct
import sys

MAX_SIZE = 64 * 1024 * 1024


def unpack_yaz0(data: bytes) -> bytes:
    if data[:4] != b"Yaz0":
        return data
    size = struct.unpack_from(">I", data, 4)[0]
    if size > MAX_SIZE:
        raise ValueError("Yaz0 output exceeds 64 MiB")
    out = bytearray()
    pos = 16
    while len(out) < size:
        control = data[pos]
        pos += 1
        for bit in range(7, -1, -1):
            if len(out) == size:
                break
            if control & (1 << bit):
                out.append(data[pos])
                pos += 1
                continue
            first, second = data[pos:pos+2]
            pos += 2
            length = first >> 4
            if length:
                length += 2
            else:
                length = data[pos] + 18
                pos += 1
            distance = ((first & 15) << 8 | second) + 1
            if distance > len(out) or len(out) + length > size:
                raise ValueError("Yaz0 reference exceeds the decoded buffer")
            for _ in range(length):
                out.append(out[-distance])
    return bytes(out)


def entries(data: bytes) -> dict[str, bytes]:
    if data[:4] == b"FRES":
        return {"model.bfres": data}
    if data[:4] != b"SARC" or data[6:8] != b"\xfe\xff":
        raise ValueError("Expected a Wii U big-endian SARC archive")
    header_size = struct.unpack_from(">H", data, 4)[0]
    archive_size, payload = struct.unpack_from(">II", data, 8)
    if archive_size > len(data) or data[header_size:header_size + 4] != b"SFAT":
        raise ValueError("Invalid SARC file table")
    fat_size, count = struct.unpack_from(">HH", data, header_size + 4)
    fat = header_size + fat_size
    names = fat + count * 16
    if data[names:names + 4] != b"SFNT":
        raise ValueError("Invalid SARC name table")
    names += struct.unpack_from(">H", data, names + 4)[0]
    result = {}
    for i in range(count):
        _, attr, start, end = struct.unpack_from(">IIII", data, fat + i * 16)
        offset = names + (attr & 0xffffff) * 4
        stop = data.find(b"\0", offset, payload)
        if stop < 0 or not attr >> 24 or not 0 <= start <= end <= archive_size - payload:
            raise ValueError("Invalid SARC entry")
        name = data[offset:stop].decode("utf-8")
        if name in result:
            raise ValueError("Duplicate SARC entry")
        result[name] = data[payload + start:payload + end]
    return result


if __name__ == "__main__":
    path = Path(sys.argv[1])
    if path.stat().st_size > MAX_SIZE:
        raise ValueError("Input exceeds 64 MiB")
    root = Path(sys.argv[2])
    root.mkdir(parents=True, exist_ok=True)
    for n, data in enumerate(entries(unpack_yaz0(path.read_bytes())).values()):
        if data[:4] == b"FRES":
            (root / f"{n}.bfres").write_bytes(data)
