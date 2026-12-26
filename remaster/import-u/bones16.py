"""Register matching Wii diffuse regions on the DS model's mirrored UVs."""
from PIL import Image
from wii_goomba.wii_model import decode_texture


def convert(scene, output):
    body = next(t for t in scene["textures"] if t["name"] == "karon_body")
    if (body["width"], body["height"], body["format"]) != (256, 128, 5):
        raise ValueError("Unexpected karon_body diffuse texture")
    source = decode_texture(body)
    # Unmapped areas, including the DS-only segmented shell, use the live
    # DS texture. Store straight RGB and a feathered blend weight.
    overlay = Image.new("RGBA", (256, 256))

    def region(rect, slot, strength, flip=False):
        x, y, right, bottom = (round(4*v) for v in slot)
        w, h = right-x, bottom-y
        patch = source.crop(rect).resize((w, h), Image.Resampling.LANCZOS)
        if flip:
            patch = patch.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        for j in range(h):
            for i in range(w):
                r, g, b, a = patch.getpixel((i, j))
                edge = min(1, (min(i, j, w-i-1, h-j-1)+0.5)/3)
                overlay.putpixel((x+i, y+j), (r, g, b, round(a*strength*edge)))

    # The pupil lives on a separate quad. The black socket is part of the
    # cranium. Keep each side of the pupil's tiny mirrored island padded.
    region((113, 80, 137, 115), (60, 10, 63, 14), 1)
    region((112, 5, 156, 54), (53, 25, 61, 31), .85)
    region((0, 65, 101, 125), (36, 0, 60, 14), .62)
    region((32, 0, 101, 63), (34, 16, 41, 30), .55)
    region((192, 0, 256, 23), (9, 32, 32, 39.5), .73)
    region((192, 26, 256, 50), (9, 39.5, 32, 49.5), .70)
    region((192, 52, 256, 79), (12, 50, 32, 59), .67)
    region((192, 80, 256, 100), (7, 60, 32, 64), .50)
    overlay.save(output / "wii-bones.png")
