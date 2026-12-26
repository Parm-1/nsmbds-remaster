"""Render optional power-up artwork from the player's Wii object archives."""

import argparse
import json
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image, PngImagePlugin
from wii_goomba.wii_model import polygons, pose, texture_tile
from wii_tiles import read_u8


ITEMS = {
    "I_kinoko": (("super", "I_kinoko.0"), ("1up", "I_kinoko.1"),
                 ("mini", "I_kinoko.2")),
    "I_fireflower": (("fire", "I_fireflower"),),
    "I_star": (("star", "I_star"),),
}
SIZE = 128
FIRE_CELL = 160
FIRE_COLUMNS = 8
FIRE_ROWS = 14


def render(model, texture, *, flower_matrix=None):
    mesh, = model["meshes"]
    bone, = model["bones"]
    draw, = bone["draw_calls"]
    sampler = model["materials"][draw["material"]]["samplers"][0]
    vertices, faces = polygons(model, mesh)
    positions, normals, uvs, _ = map(np.asarray, zip(*vertices))
    skin, left, top = texture_tile(texture, uvs, sampler["mWrapU"], sampler["mWrapV"])
    skin = np.asarray(skin, dtype=float)
    uvs = uvs * (texture["width"], texture["height"]) - (left + .5, top + .5)
    if flower_matrix is not None:
        # The DS actor supplies translation, including its rise from the
        # block. The Wii clip supplies the rotation and nonuniform scale.
        positions = positions @ flower_matrix.T
        normals = normals @ np.linalg.inv(flower_matrix)

    # Preserve each model's aspect ratio. Zero yaw keeps both eyes visible.
    # Slight downward framing shows the rounded rim of the cap or petal.
    pitch = np.radians(7)
    c, s = np.cos(pitch), np.sin(pitch)
    basis = np.array(((1, 0, 0), (0, -c, s), (0, s, c)))
    points = positions @ basis
    light = np.array((-.36, .59, .72))
    light /= np.linalg.norm(light)

    supersample = 3
    size = SIZE if flower_matrix is None else FIRE_CELL
    dim = size * supersample
    xy = points[:, :2]
    extent = xy.max(0) - xy.min(0)
    if np.any(extent <= 0):
        raise ValueError("Empty Wii power-up bounds")
    if flower_matrix is None:
        center = (xy.max(0) + xy.min(0)) * .5
        xy[:] = (xy - center) * ((SIZE - 12) / max(extent)) * supersample + dim / 2
    else:
        # Use a fixed scale and horizontal pivot. Keep the visible end
        # of the stem on the same baseline through the Wii sway.
        xy *= 6.5
        xy[:, 0] += FIRE_CELL * .5
        xy[:, 1] += 144.0 - xy[:, 1].max()
        if xy.min() < 0 or xy.max() > FIRE_CELL:
            raise ValueError("Wii flower pose exceeds its atlas cell")
        xy *= supersample
    pixels = np.zeros((dim, dim, 4), dtype=np.uint8)
    depth = np.full((dim, dim), -np.inf)
    for face in np.asarray(faces):
        triangle = points[face]
        a, b, c = triangle
        ab, ac = b - a, c - a
        area = ab[0]*ac[1] - ab[1]*ac[0]
        if abs(area) < 1e-8:
            continue
        x0, y0 = np.floor(triangle[:, :2].min(axis=0)).astype(int)
        x1, y1 = np.ceil(triangle[:, :2].max(axis=0)).astype(int)
        y, x = np.mgrid[y0:y1, x0:x1] + .5
        pa, pb = x-a[0], y-a[1]
        u = (pa*ac[1] - pb*ac[0]) / area
        v = (ab[0]*pb - ab[1]*pa) / area
        z = a[2] + u*ab[2] + v*ac[2]
        region = depth[y0:y1, x0:x1]
        visible = (u >= -1e-8) & (v >= -1e-8) & (u+v <= 1+1e-8) & (z > region)
        if not visible.any():
            continue
        weight = np.stack((1-u[visible]-v[visible], u[visible], v[visible]), axis=1)
        coord = weight @ uvs[face]
        lu, lv = np.floor(coord).astype(int).T
        fu, fv = (coord - np.stack((lu, lv), axis=1)).T[:, :, None]
        bottom = skin[lv+1, lu]*(1-fu) + skin[lv+1, lu+1]*fu
        upper = skin[lv, lu]*(1-fu) + skin[lv, lu+1]*fu
        rgba = upper*(1-fv) + bottom*fv

        # Modest diffuse lighting for the one-screen composition.
        normal = weight @ normals[face]
        normal /= np.maximum(1e-6, np.linalg.norm(normal, axis=1, keepdims=True))
        shade = .64 + .36 * np.clip(normal @ light, 0., 1.)
        rgba[:, :3] *= shade[:, None]
        # Alpha in these GX materials drives their reflection stage. Use
        # the visible mesh contour for opacity when exporting the icon.
        rgba[:, 3] = 255
        pixels[y0:y1, x0:x1][visible] = rgba.round().astype(np.uint8)
        region[visible] = z[visible]
    image = Image.fromarray(pixels).resize((size, size), Image.Resampling.BOX)
    if image.getbbox() is None:
        raise ValueError("Empty Wii power-up render")
    return image


def render_fire_motion(model, texture, animations):
    clips = {clip["name"]: clip for clip in animations}
    emergence, idle = clips.get("out"), clips.get("wait")
    if not emergence or not idle:
        return None
    if emergence["duration"] != 51 or idle["duration"] != 59:
        raise ValueError("Unexpected Wii Fire Flower clip duration")

    atlas = Image.new("RGBA", (FIRE_CELL * FIRE_COLUMNS, FIRE_CELL * FIRE_ROWS))
    bones = model["bones"]
    # The wait endpoint repeats its first pose. Spread the sixty samples
    # across the half-open interval so the loop has no repeated frame.
    frames = [(emergence, index) for index in range(52)]
    frames.extend((idle, index * idle["duration"] / 60) for index in range(60))
    # Keep translation with the locally generated motion atlas. The
    # emulated renderer uses quarter DS pixels, two atlas texels apiece.
    rise = []
    for index, (clip, frame) in enumerate(frames):
        matrix, = pose(bones, clip, frame)
        if clip is emergence:
            rise.append(round(-matrix[1, 3] * 6.5 / 2))
        image = render(model, texture, flower_matrix=matrix[:3, :3])
        y, x = divmod(index, FIRE_COLUMNS)
        atlas.paste(image, (x * FIRE_CELL, y * FIRE_CELL))
    metadata = PngImagePlugin.PngInfo()
    metadata.add_text("SingleDeckRise", " ".join(map(str, rise)))
    return atlas, metadata


def import_powerups(objects, output, reader):
    """Extract only present power-ups from already unpacked Wii Object files."""
    output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as directory:
        for model_name, variants in ITEMS.items():
            arc = objects / (model_name + ".arc")
            if not arc.is_file():
                continue
            brres = Path(directory) / (model_name + ".brres")
            brres.write_bytes(read_u8(arc)[brres.name])
            subprocess.run([reader, brres], check=True)
            scene = json.loads(brres.with_suffix(".brres.json").read_text())
            model = next(m for m in scene["models"] if m["name"] == model_name)
            textures = {t["name"]: t for t in scene["textures"]}
            for item, tex in variants:
                render(model, textures[tex]).save(output / ("wii-power-" + item + ".png"))
                if item == "fire":
                    motion = render_fire_motion(model, textures[tex], scene.get("animations", []))
                    if motion is not None:
                        atlas, metadata = motion
                        atlas.save(output / "wii-fire-motion.png", pnginfo=metadata)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("objects", type=Path, help="Local Wii DATA/files/Object directory")
    parser.add_argument("output", type=Path)
    parser.add_argument("reader", type=Path, help="Path to the compiled wii_scene reader")
    args = parser.parse_args()
    import_powerups(args.objects, args.output, args.reader)
