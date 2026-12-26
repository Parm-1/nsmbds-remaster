"""Convert a local Wii nokonokoA shell model and its two skins to OBJ and PNG."""
import argparse
import json
from pathlib import Path
import sys

import numpy as np
from PIL import Image

if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from grounded.pose import camera
from wii_goomba.wii_model import polygons, texture_tile


def convert(archive, output):
    """Write the 16 shared projections of each shell color to a grounded pack."""
    model = next(m for m in archive["models"] if m["name"] == "nokonoko_shell")
    if len(model["meshes"]) != 1 or len(model["bones"]) != 1:
        raise ValueError("Expected a single Wii shell mesh and bone")
    mesh = model["meshes"][0]
    if mesh["vcd"] != 0x2e00:
        raise ValueError("Unexpected Wii shell vertex layout")
    # The fixed-matrix reader already parses the expanded array offsets.
    # With the vertex color unused by the launcher, its projection uses
    # the same position, normal and UV fields as the fixed-matrix coins.
    vertices, triangles = polygons(model, {**mesh, "vcd": 0x2600})
    points, normals, uv, _ = map(np.array, zip(*vertices))

    sampler = model["materials"][0]["samplers"][0]
    if sampler["mTexture"] != "nokonoko_shell.1":
        raise ValueError("Unexpected Wii shell material")
    textures = {texture["name"]: texture for texture in archive["textures"]}
    skins = {}
    for number, color in enumerate(("green", "red"), 1):
        texture = textures[f"nokonoko_shell.{number}"]
        if (texture["width"], texture["height"], texture["format"]) != (64, 64, 5):
            raise ValueError("Unexpected Wii shell texture layout")
        skins[color] = texture_tile(texture, uv, sampler["mWrapU"], sampler["mWrapV"])
    atlas = Image.new("RGBA", (sum(tile.width for tile, _, _ in skins.values()),
                               max(tile.height for tile, _, _ in skins.values())))
    coordinates = {}
    offset = 0
    for color, (tile, left, top) in skins.items():
        atlas.paste(tile, (offset, 0))
        # The launcher samples normalized coordinates at the source texel
        # centers. Keep the wrapped guard texels around each skin.
        coordinates[color] = np.column_stack((
            (uv[:, 0] * 64 + offset - left - .5) / (atlas.width - 1),
            1 - (uv[:, 1] * 64 - top - .5) / (atlas.height - 1),
        ))
        offset += tile.width

    eye = np.array([.40, .28, 1.])
    eye /= np.linalg.norm(eye)
    right = np.cross([0., 1., 0.], eye)
    right /= np.linalg.norm(right)
    basis = np.array([right, np.cross(eye, right), eye])

    # Settle the visible contact on the same scanline through the spin,
    # with one scale measured over its full rotation.
    pitch = np.arctan(.28 / np.hypot(.40, 1.))
    c, s = np.cos(pitch), np.sin(pitch)
    tilt = np.array([[1., 0., 0.], [0., c, s], [0., -s, c]])
    poses = []
    used_vertices = np.unique(triangles)
    for phase in range(16):
        rotation = camera(phase * np.pi / 8) @ tilt
        visible = points @ rotation
        visible[:, 1] -= visible[used_vertices, 1].min()
        poses.append((visible, normals @ rotation))
    width = 2 * max(abs(points[used_vertices, 0]).max() for points, _ in poses)
    height = max(points[used_vertices, 1].max() for points, _ in poses)
    frame = f"# singledeck-frame {-width/2:.8g} 0 {width/2:.8g} {height:.8g}"

    output.mkdir(parents=True, exist_ok=True)
    atlas.save(output / "shell.png")
    face_rows = ["f " + " ".join(f"{i+1}/{i+1}/{i+1}" for i in face) for face in triangles]
    for phase, (positions, directions) in enumerate(poses):
        shape_rows = []
        for tag, values in (("v", positions @ basis), ("vn", directions @ basis)):
            shape_rows.extend(tag + " " + " ".join(f"{x:.8g}" for x in value) for value in values)
        for color, texture_coordinates in coordinates.items():
            uv_rows = ["vt " + " ".join(f"{x:.8g}" for x in coordinate)
                       for coordinate in texture_coordinates]
            rows = [frame, *shape_rows, *uv_rows, *face_rows]
            (output / f"shell-{color}-{phase}.obj").write_text("\n".join(rows) + "\n",
                                                             encoding="utf-8")
    print(f"16 Wii shell angles per color, {len(triangles)} triangles per pose")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path, help="Local nokonokoA.brres.json")
    parser.add_argument("output", type=Path, help="Pack root")
    args = parser.parse_args()
    convert(json.loads(args.input.read_text()), args.output / "grounded")
