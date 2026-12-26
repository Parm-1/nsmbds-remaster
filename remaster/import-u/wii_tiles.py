"""Import tiles from local New Super Mario Bros. Wii grass and common archives."""

import argparse
import struct
from bisect import bisect_right
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter, ImageStat

PITCH = 32
BORDER = 4
TILE = PITCH - 2 * BORDER
ATLAS_WIDTH = 1024
ATLAS_BYTES = ATLAS_WIDTH * 256 * 2
MEADOW_ATLAS = "wii-meadow-tiles"


def read_u8(path: Path) -> dict[str, bytes]:
    if path.stat().st_size > 2 * 1024 * 1024:
        raise ValueError(f"Unexpected archive size for {path}")
    data = path.read_bytes()
    if len(data) < 32 or data[:4] != b"\x55\xaa\x38\x2d":
        raise ValueError(f"Expected a Wii U8 archive in {path}")
    root, table_size, payload = struct.unpack_from(">III", data, 4)
    if not 32 <= root <= root + 12 <= root + table_size <= payload <= len(data):
        raise ValueError("Invalid U8 table bounds")
    kind, _, count = struct.unpack_from(">III", data, root)
    names = root + 12 * count
    if kind != 0x01000000 or count < 1 or names > root + table_size:
        raise ValueError("Invalid U8 root node")
    files = {}
    for i in range(1, count):
        tag, offset, size = struct.unpack_from(">III", data, root + 12 * i)
        if tag >> 24 == 1:
            continue
        name_start = names + (tag & 0xffffff)
        name_end = data.find(b"\0", name_start, root + table_size)
        if tag >> 24 or name_end < 0 or not payload <= offset <= offset + size <= len(data):
            raise ValueError("Invalid U8 file node")
        name = data[name_start:name_end].decode("ascii")
        if name in files:
            raise ValueError(f"Duplicate U8 filename {name}")
        files[name] = data[offset:offset + size]
    return files


def read_atlas_lz11(data: bytes) -> bytes:
    if len(data) < 4 or data[0] != 0x11 or int.from_bytes(data[1:4], "little") != ATLAS_BYTES:
        raise ValueError("Expected a 1024×256 LZ11 tile atlas")
    out = bytearray()
    pos = 4

    def byte() -> int:
        nonlocal pos
        if pos >= len(data):
            raise ValueError("Truncated LZ11 atlas")
        result = data[pos]
        pos += 1
        return result

    while len(out) < ATLAS_BYTES:
        flags = byte()
        for bit in range(7, -1, -1):
            if len(out) == ATLAS_BYTES:
                break
            first = byte()
            if not (flags & (1 << bit)):
                out.append(first)
                continue
            second = byte()
            length = first >> 4
            if length == 0:
                length = ((first & 15) << 4 | second >> 4) + 0x11
                first, second = second, byte()
            elif length == 1:
                third = byte()
                length = ((first & 15) << 12 | second << 4 | third >> 4) + 0x111
                first, second = third, byte()
            else:
                length += 1
            distance = ((first & 15) << 8 | second) + 1
            if distance > len(out) or len(out) + length > ATLAS_BYTES:
                raise ValueError("Invalid LZ11 reference")
            for _ in range(length):
                out.append(out[-distance])
    return bytes(out)


def decode_rgb5a3(data: bytes, width: int, height: int) -> Image.Image:
    if len(data) != width * height * 2 or width % 4 or height % 4:
        raise ValueError("Unexpected RGB5A3 texture dimensions")
    image = Image.new("RGBA", (width, height))
    pixels = image.load()
    # Wii GX arranges RGB5A3 in 4×4 texel blocks.
    for i, (value,) in enumerate(struct.iter_unpack(">H", data)):
        block, cell = divmod(i, 16)
        y, x = divmod(block, width // 4)
        if value & 0x8000:
            rgb = tuple(((value >> shift) & 31) * 255 // 31 for shift in (10, 5, 0))
            alpha = 255
        else:
            rgb = tuple(((value >> shift) & 15) * 17 for shift in (8, 4, 0))
            alpha = (value >> 12) * 255 // 7
        pixels[x * 4 + cell % 4, y * 4 + cell // 4] = rgb + (alpha,)
    return image


def tile(image: Image.Image, column: int, row: int) -> Image.Image:
    x, y = column * PITCH + BORDER, row * PITCH + BORDER
    return image.crop((x, y, x + TILE, y + TILE))


def atlas(files: dict[str, bytes], name: str) -> Image.Image:
    data = read_atlas_lz11(files[f"{name}_tex.bin.LZ"])
    return decode_rgb5a3(data, ATLAS_WIDTH, 256)


def animation(data: bytes, count: int) -> Image.Image:
    source = decode_rgb5a3(data, PITCH, count * PITCH)
    strip = Image.new("RGBA", (TILE, count * TILE))
    for frame in range(count):
        strip.paste(tile(source, 0, frame), (0, frame * TILE))
    return strip


def graded_tile(source, levels, colors):
    """Map Wii shading onto a ramp of DS colors."""
    table = []
    for v in range(256):
        i = max(0, min(len(levels) - 2, bisect_right(levels, v) - 1))
        t = max(0., min(1., (v - levels[i]) / (levels[i+1] - levels[i])))
        table.append(tuple(round(a + t*(b-a)) for a, b in zip(colors[i], colors[i+1])))
    result = Image.new("RGB", source.size)
    result.putdata([table[v] for v in source.convert("L").tobytes()])
    result.putalpha(source.getchannel("A"))
    return result


def green_pipe(blocks: Image.Image) -> Image.Image:
    """Extract the vertical green Wii pipe for the DS pipe polygons."""
    rim = Image.new("RGBA", (2 * TILE, 16))
    stem = Image.new("RGBA", (2 * TILE, TILE))
    for x in range(2):
        rim.paste(tile(blocks, x, 3).crop((0, 0, TILE, 16)), (x * TILE, 0))
        stem.paste(tile(blocks, x + 2, 5), (x * TILE, 0))
    # The DS mesh covers the rounded Wii corner texels. Extend the adjacent
    # edge color into those four texels and keep the narrow stem's solid face.
    for y in (0, rim.height - 1):
        rim.putpixel((0, y), rim.getpixel((1, y)))
        rim.putpixel((rim.width - 1, y), rim.getpixel((rim.width - 2, y)))
    stem = stem.crop((2, 0, stem.width - 2, stem.height))

    pipe = Image.new("RGBA", (96, 96))
    levels = (25, 70, 100, 145, 185, 210, 228, 251)
    colors = ((4, 52, 0), (9, 81, 0), (20, 108, 0), (44, 158, 0),
              (64, 204, 6), (132, 232, 84), (229, 252, 209), (255, 255, 245))
    for y, face in ((0, rim), (48, stem)):
        if face.getchannel("A").getextrema() != (255, 255):
            raise ValueError("Expected an opaque green pipe face")
        # Interpolate each face independently to keep the rim edge sharp.
        face = face.resize((96, 48), Image.Resampling.BICUBIC)
        face = face.filter(ImageFilter.GaussianBlur(0.75))
        pipe.paste(graded_tile(face, levels, colors), (0, y))
    return pipe


def import_meadow_atlas(grass_archive: Path, output: Path) -> None:
    """Export the full grassland atlas with GX padding and alpha intact."""
    terrain = atlas(read_u8(grass_archive), "Pa1_nohara")
    output.mkdir(parents=True, exist_ok=True)
    terrain.save(output / f"{MEADOW_ATLAS}.png", format="PNG")


def import_tiles(grass_archive: Path, common_archive: Path, output: Path) -> None:
    terrain = atlas(read_u8(grass_archive), "Pa1_nohara")
    common = read_u8(common_archive)
    blocks = atlas(common, "Pa0_jyotyu")

    # Four contiguous interior columns wrap with the least edge mismatch.
    # Columns 4–7 on row 1 are bottom edges with a dark outline.
    # Use the repeating soil from the middle of the grassland instead.
    grass = Image.new("RGBA", (4 * TILE, 2 * TILE))
    for row in range(2):
        for column in range(4):
            sample = tile(terrain, column + (20 if row else 4), 0)
            if sample.getchannel("A").getextrema() != (255, 255):
                raise ValueError("Expected an opaque interior grassland tile")
            grass.paste(sample, (column * TILE, row * TILE))
    images = {
        "wii-grass": grass,
        "wii-question": animation(common["hatena_anime.bin"], 16),
        "wii-brick": tile(blocks, 16, 1),
        "wii-steel": tile(blocks, 22, 1),
        "wii-step": graded_tile(tile(blocks, 19, 1), (73, 154, 241),
                                ((113, 73, 40), (186, 146, 65), (245, 216, 144))),
        "wii-used": tile(blocks, 18, 1),
        "wii-brick-anim": animation(common["block_anime.bin"], 4),
        "wii-pipe": green_pipe(blocks),
        MEADOW_ATLAS: terrain,
    }
    output.mkdir(parents=True, exist_ok=True)
    for name, image in images.items():
        image.save(output / f"{name}.png", format="PNG")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("grass", type=Path, help="Local Stage/Texture/Pa1_nohara.arc")
    parser.add_argument("common", type=Path, help="Local Stage/Texture/Pa0_jyotyu.arc")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    import_tiles(args.grass, args.common, args.output)


def import_cave_sources(tiles: Path, output: Path):
    """Retain the authored corners, slopes, GX padding and original palette."""
    rock = atlas(read_u8(tiles / "Pa1_chika.arc"), "Pa1_chika")
    common = read_u8(tiles / "Pa0_jyotyu_chika.arc")
    atlas_common = atlas(common, "Pa0_jyotyu_chika")
    spent = tile(atlas_common, 18, 1)
    tile(atlas_common, 9, 4).save(output / "wii-pipe-joint.png")
    strip = animation(common["block_anime.bin"], 4)
    rock.save(output / "wii-cave-tiles.png")
    spent.save(output / "wii-cave-used-raw.png")
    strip.save(output / "wii-cave-brick-raw.png")
    return rock, common, spent, strip


def import_cave(tiles: Path, output: Path) -> None:
    rock, common, spent, strip = import_cave_sources(tiles, output)
    graded_tile(spent, (32, 72, 131), ((32, 40, 138), (56, 97, 186),
                                       (154, 195, 235))).save(output / "wii-cave-used.png")
    animation(common["hatena_anime.bin"], 16).save(output / "wii-cave-question.png")
    # Retain the original blue brick ramp in place of the Wii turquoise.
    for y in range(strip.height):
        for x in range(strip.width):
            r, g, b, a = strip.getpixel((x, y))
            strip.putpixel((x, y), (min(255, r + g // 4), g * 4 // 5, min(255, b * 5 // 4), a))
    field = Image.new("RGB", (96, 48))
    for j in range(2):
        for i in range(4):
            field.paste(tile(rock, 18 + i, j), (24 * i, 24 * j))
    strip.save(output / "wii-cave-brick.png")
    field.save(output / "wii-cave-rock.png")


def import_tower(tiles: Path, output: Path) -> None:
    """Export tower stone panels and spike textures without GX gutters."""
    source = atlas(read_u8(tiles / "Pa1_toride.arc"), "Pa1_toride")
    stone = Image.new("RGB", (144, 48))
    for row in range(2):
        for col, x in enumerate(range(22, 28)):
            cell = tile(source, x, row+2)
            stone.paste(cell.convert("RGB"), (24*col, 24*row))
    stone.save(output / "wii-tower.png")
    # The two outward-facing points have different highlights. The
    # adjacent half of each tile contains the mounting block.
    teeth = Image.new("RGBA", (24, 12))
    teeth.paste(tile(source, 22, 0).crop((0, 0, 12, 12)), (0, 0))
    teeth.paste(tile(source, 23, 0).crop((12, 0, 24, 12)), (12, 0))
    teeth.save(output / "wii-spike.png")

    # BG2 spikes use full-height vertical points and two horizontal
    # points per tile. Keep their alpha and native directions.
    points = Image.new("RGBA", (48, 24))
    for column, (tile_x, left) in enumerate(((6, 0), (7, 0), (22, 0), (23, 12))):
        side = tile(source, tile_x, 0).crop((left, 0, left+12, 24))
        points.paste(side, (12*column, 0))
    points.save(output / "wii-tower-points.png")


def import_regions(tiles: Path, output: Path) -> None:
    """Export continuous four-tile surface and interior strips without gutters."""
    for source, target in (("sabaku", "sand"), ("setsugen", "snow"),
                           ("gake", "cliff"), ("kaigan", "coast"), ("shiro", "castle-stone"),
                           ("nohara2", "highland"), ("koopa_out", "volcanic")):
        name = "Pa1_" + source
        path = tiles / (name + ".arc")
        if not path.is_file():
            continue
        image = atlas(read_u8(path), name)
        strip = Image.new("RGBA", (96, 48))
        for row in range(2):
            for x in range(4):
                strip.paste(tile(image, x + 3, row), (24*x, 24*row))
        strip.save(output / ("wii-" + target + ".png"))
        if source == "koopa_out":
            # Full run of six opaque exterior columns. Keep the cap and
            # scorched underside separate from the repeating rock field.
            face = Image.new("RGBA", (144, 48))
            for y in range(2):
                for x in range(6):
                    face.paste(tile(image, x + 2, y), (24*x, 24*y))
            face.save(output / "wii-volcanic-face.png")
        if source == "gake":
            # Two strips of solid rock without the upper lip or GX gutters.
            body = Image.new("RGBA", (144, 48))
            for y, row in enumerate((0, 6)):
                for x in range(6):
                    body.paste(tile(image, x + 18, row), (24*x, 24*y))
            body.save(output / "wii-cliff-body.png")


def import_haunted(tiles: Path, output: Path) -> None:
    """Lay the two local Wii materials over the DS facade's original joints."""
    interior, exterior = "Pa1_obake", "Pa1_obake_soto"
    paths = [tiles / (name + ".arc") for name in (interior, exterior)]
    if not all(p.is_file() for p in paths):
        return
    wood, stone = [atlas(read_u8(path), path.stem) for path in paths]
    facade = Image.new("RGBA", (512, 704))

    def surface(texture, box, size, pigment, strength, opacity):
        # Take luminance from the donor. Match the mean RGB of the native
        # material independently of the amount of Wii grain in the blend.
        face = texture.crop(box).convert("L").resize(size, Image.Resampling.BICUBIC)
        face = face.filter(ImageFilter.UnsharpMask(radius=2, percent=58, threshold=2))
        mean = ImageStat.Stat(face).mean[0]
        rgb = [face.point([round(base + gain * (v - mean)) for v in range(256)])
               for base, gain in zip(pigment, strength)]
        return Image.merge("RGBA", (*rgb, Image.new("L", size, opacity)))

    # Tile (1,1) has the same pointed grain as the cartridge. Retain the
    # blue-gray siding and separate brown braces. The Wii trim has a deep
    # black underside, so only its upper bevel belongs on these boards.
    grain = tile(wood, 1, 1)
    def timber(length, height, beam=False):
        board = surface(grain, (0, 1, 24, 21), (48, 4*height),
                        (74, 70, 64) if beam else (82, 94, 109),
                        (.40, .44, .48) if beam else (.50, .64, .84),
                        160 if beam else 194)
        strip = Image.new("RGBA", (length*4, height*4))
        for x in range(0, strip.width, board.width):
            strip.paste(board, (x, 0))
        return strip

    plank = timber(102, 16)
    for y in range(-8, 136, 16):
        facade.paste(plank, (0, y*4))
    facade.paste(timber(120, 16, True), (0, 56*4))
    facade.paste(timber(104, 8, True), (0, 136*4))
    upright = timber(144, 15, True).transpose(Image.Transpose.ROTATE_270)
    facade.paste(upright, (105*4, 0))
    # Masonry joints occur every 32 donor pixels, crossing the 24-pixel
    # tile boundaries. Remove GX gutters before fitting individual blocks.
    course = Image.new("RGBA", (120, 24))
    for x in range(5):
        course.paste(tile(stone, x, 3), (24*x, 0))
    for start, left, width in ((24,0,24), (56,72,24), (88,96,27)):
        block = surface(course, (start,0,start+32,24), (width*4,30*4),
                        (81,91,117), (.82,1.03,1.30), 174)
        facade.paste(block, (left*4, 146*4))

    # Retain the cartridge's window casings, lintel and door. Ease the
    # material out on the wood side of the trim, leaving the openings clear.
    mask = Image.new("L", facade.size, 255)
    for left, top, right, bottom in ((0,0,10,25), (36,0,76,26), (23,112,73,176)):
        mask.paste(0, (left*4, top*4, right*4, bottom*4))
    fade = mask.filter(ImageFilter.MinFilter(9)).filter(ImageFilter.GaussianBlur(5))
    facade.putalpha(ImageChops.multiply(facade.getchannel("A"), ImageChops.multiply(mask,fade)))
    facade.save(output / "wii-haunted.png")


def import_haunted_rock(tiles: Path, output: Path) -> None:
    """Bake neutral Wii relief for the DS violet rock, ledges and stairs."""
    name = "Pa1_obake_soto"
    path = tiles / (name + ".arc")
    if not path.is_file():
        return
    sheet = atlas(read_u8(path), name)
    result = Image.new("L", (576, 704), 128)

    def piece(x, y, cols, rows):
        strip = Image.new("RGBA", (24 * cols, 24 * rows))
        for j in range(rows):
            for i in range(cols):
                strip.paste(tile(sheet, x+i, y+j), (i*24, j*24))
        return strip

    def relief(source, size, rim=False, repeat=False):
        # Filter across the intact source, including both wrap neighbors of
        # the floor. Do not let transparent gutters turn into dark fringes.
        width, height = size
        if repeat:
            triple = Image.new("RGBA", (3*source.width, source.height))
            for i in range(3):
                triple.paste(source, (source.width*i, 0))
            source = triple
        face = source.resize((3*width if repeat else width, height), Image.Resampling.BICUBIC)
        light, alpha = face.convert("L"), face.getchannel("A")
        blur = ImageFilter.GaussianBlur(7)
        broad = ImageChops.multiply(light, alpha).filter(blur)
        support = alpha.filter(blur)
        # Divide by the visible support of each blurred neighborhood.
        # Only the DS silhouette may determine a stone's outside edge.
        shift = width if repeat else 0
        weights, values = [], []
        for j in range(height):
            for i in range(width):
                if rim == "stairs":
                    top = max(0, 6-i//64)*64
                else:
                    top = 0 if rim else -64
                gain = min(1., max(0., (j-top-8)/8))
                xy = (i+shift, j)
                w = gain * alpha.getpixel(xy) / 255.
                mean = 255. * broad.getpixel(xy) / max(1, support.getpixel(xy))
                weights.append(w)
                values.append(w * max(-24., min(24., .35*(light.getpixel(xy)-mean))))
        bias = sum(values)/sum(weights) if sum(weights) else 0.
        out = Image.new("L", size)
        out.putdata([round(128+v-bias*w) for v,w in zip(values,weights)])
        return out

    result.paste(relief(piece(11,0,4,1), (256,64), rim=True, repeat=True), (0,0))
    result.paste(relief(piece(14,2,2,3), (128,128), rim=True), (0,64))
    # Unfold the Wii rock field across the whole nine-column staircase.
    # No independent per-tile stretches at the joins between steps.
    field = piece(26,0,4,3)
    stairs = Image.new("RGBA", (216,192))
    for y in range(3):
        row = field if y%2 == 0 else field.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        for x in range(3):
            part = row if x%2 == 0 else row.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            stairs.paste(part, (x*field.width, y*field.height))
    result.paste(relief(stairs, (576,512), rim="stairs"), (0,192))
    result.save(output / "wii-haunted-rock.png")
