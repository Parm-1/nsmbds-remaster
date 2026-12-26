"""Export a local Wii Mario form and animation as a SingleDeck GL pack.

Little-endian format: magic, atlas width, atlas height, vertex count (each u32),
top-first RGBA8 atlas, then 16 poses per clip. The main pack stores
wait/walk/run/jump and the grip pack stores carry_wait/carry_walk/goal_wait/goal_jump.
Each pose stores triangle vertices as XYZ, normal XYZ, atlas UV (all f32).
XYZ uses +Y up, +Z forward, and a unit idle height.
"""

import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile

import numpy as np
from PIL import Image

from wii_goomba.wii_model import polygons, pose, texture_tile


PACK_MAGIC = {"small": 0x31345250, "super": 0x32345250, "fire": 0x33345250}
GRIP_MAGIC = {"small": 0x31345247, "super": 0x32345247, "fire": 0x33345247}
POSES_PER_CLIP = 16
# Frame 1 of the Wii PB_switch and PH_switch patterns changes these sheets.
# Keep the open eye texture used by the other poses.
FIRE_TEXTURES = {"player_body.0": "player_body.1", "player_head.0": "player_head.1"}


def adapt_mario(data):
    """Map the three unused GX texture matrix bytes to reader-supported lanes."""
    if data[:8] != b"bres\xfe\xff\x00\x00" or data[16:20] != b"root":
        raise ValueError("Expected a Wii big-endian BRRES archive")
    output = bytearray(data)

    def signed(offset):
        return struct.unpack_from(">i", data, offset)[0]

    def dictionary(offset):
        count = signed(offset + 4)
        if not 0 <= count <= 256 or offset + 24 + 16 * count > len(data):
            raise ValueError("Invalid BRRES dictionary")
        for entry in range(offset + 24, offset + 24 + 16 * count, 16):
            name = offset + signed(entry + 8)
            target = offset + signed(entry + 12)
            if not 0 <= name < len(data) or not 0 <= target < len(data):
                raise ValueError("Invalid BRRES dictionary offset")
            end = data.find(b"\0", name, name + 128)
            if end < 0:
                raise ValueError("Unterminated BRRES dictionary name")
            yield data[name:end], target

    groups = dict(dictionary(24))
    required = {b"MB_model", b"PLMB_model", b"PMB_model", b"SMB_model"}
    for name, model in dictionary(groups[b"3DModels(NW4R)"]):
        if name not in required:
            continue
        if data[model:model + 4] != b"MDL0" or signed(model + 8) != 11:
            raise ValueError("Expected the Wii Mario MDL0 v11 body")
        meshes = dict(dictionary(model + signed(model + 0x38)))
        if meshes.keys() != {b"polygon0"}:
            raise ValueError("Expected a single Wii Mario body mesh")
        mesh = meshes[b"polygon0"]
        if signed(mesh + 8) != -1 or signed(mesh + 48) != 0x2E1D:
            raise ValueError("Unexpected Wii Mario GX body descriptor")
        # Keep the number and order of direct bytes. The reader reports the
        # position matrix, color and UV at their original attribute locations.
        struct.pack_into(">I", output, mesh + 48, 0x2E0F)
        required.remove(name)
    if required:
        raise ValueError("Missing expected Wii Mario body models")
    return bytes(output)


def read_scene(reader, data, directory, name):
    path = directory / f"{name}.brres"
    path.write_bytes(data)
    subprocess.run([reader, path], check=True, stdout=subprocess.DEVNULL)
    return json.loads(path.with_suffix(".brres.json").read_text())


def geometry(body, head, textures, skin, capped):
    """Return Mario's mesh with the rigid head attached to its neck bone."""
    neck = next(index for index, bone in enumerate(body["bones"]) if bone["name"] == "face_1")
    tiles, parts = [], []
    atlas_width = 0
    for model in (body, head):
        for bone in model["bones"]:
            for draw in bone["draw_calls"]:
                mesh = model["meshes"][draw["poly"]]
                material = model["materials"][draw["material"]]
                if model is head:
                    # The face already includes the visible sideburns and hairline.
                    # The alternate hair mesh extends beyond the cap.
                    if capped and material["name"] == "mat_player_hair":
                        continue
                    if mesh["vcd"] != 0x2E00 or mesh["matrix"] != 0:
                        raise ValueError("Unexpected Wii Mario head descriptor")
                    mesh = {**mesh, "vcd": 0x2600}  # The preview ignores GX vertex color.
                sampler = material["samplers"][0]
                texture_name = sampler["mTexture"]
                texture = textures[skin.get(texture_name, texture_name)]
                vertices, faces = polygons(model, mesh)
                positions, normals, uvs, bones = map(np.asarray, zip(*vertices))
                if model is head:
                    bones.fill(neck)
                transform = material["texMatrices"][0]
                if transform["rotate"] or any(transform["translate"]):
                    raise ValueError("Unsupported texture transform")
                uvs = uvs * transform["scale"]
                tile, left, top = texture_tile(texture, uvs, sampler["mWrapU"], sampler["mWrapV"])
                # UV zero is the top atlas row. Using edge coordinates keeps
                # the wrapped source texture's texel centers under GL_LINEAR.
                uvs = uvs * [texture["width"], texture["height"]] + [atlas_width - left, -top]
                tiles.append(tile)
                parts.append((positions, normals, uvs, bones, np.asarray(faces).reshape(-1)))
                atlas_width += tile.width
    atlas = Image.new("RGBA", (atlas_width, max(tile.height for tile in tiles)))
    offset = 0
    for tile in tiles:
        atlas.paste(tile, (offset, 0))
        offset += tile.width
    return atlas, parts


def retarget_sample(clip, frame, normal_bones, target_bones):
    """Sample the Wii clip with the selected rig's bind proportions."""
    if [b["name"] for b in normal_bones] != [b["name"] for b in target_bones]:
        raise ValueError("The Wii Mario skeletons differ")
    big = {bone["name"]: bone for bone in normal_bones}
    target = {bone["name"]: bone for bone in target_bones}
    ratio = target["skl_root"]["translate"][1] / big["skl_root"]["translate"][1]
    tracks, nodes = [], []
    for node in clip["nodes"]:
        flags = node["flags"]
        name = node["name"]
        indices = []
        delta = iter(node["tracks"])
        for axis in range(3):
            if (flags & 1 and not flags & (2 | 8 | 128) and
                    (axis == 0 or not flags & 16)):
                indices.append(next(delta))
        if flags & 1 and not flags & (2 | 4 | 32 | 256):
            indices.extend(next(delta) for _ in range(3))
        translations = flags & 1 and not flags & (2 | 4 | 64 | 512)
        base = len(indices)
        if translations:
            indices.extend(next(delta) for _ in range(3))
        if next(delta, None) is not None:
            raise ValueError(f"Unexpected CHR0 flags for {name}")
        for index, track_id in enumerate(indices):
            track = np.asarray(clip["tracks"][track_id], dtype=float)
            # The current reader's JSON omits ChrTrack.quant. A full baked
            # channel has one value per input frame and every key time is zero.
            if len(track) > 1 and np.all(track[:, 0] == 0):
                if len(track) != clip["duration"] + 1 or np.any(track[:, 2]):
                    raise ValueError("Invalid baked animation track")
                sample = np.interp(frame, np.arange(len(track)), track[:, 1])
                track = np.array([[0., sample, 0.]])
            if target_bones is not normal_bones and translations and index >= base and name in target:
                axis = index - base
                track[:, 1] = (
                    target[name]["translate"][axis]
                    + ratio * (track[:, 1] - big[name]["translate"][axis])
                )
                track[:, 2] *= ratio
            tracks.append(track)
        nodes.append({**node, "tracks": list(range(len(tracks) - len(indices), len(tracks)))})
    return np.asarray(pose(target_bones, {**clip, "nodes": nodes, "tracks": tracks}, frame))


def sample_poses(normal_bones, target_bones, animations, atlas, parts, grip=False):
    def draw_pose(clip, frame):
        transforms = retarget_sample(clip, frame, normal_bones, target_bones)
        rotations = transforms[:, :3, :3]
        normal_transforms = np.transpose(np.linalg.inv(rotations), (0, 2, 1))
        draws = []
        for positions, normals, uvs, bones, faces in parts:
            points = (
                np.einsum("nij,nj->ni", rotations[bones], positions)
                + transforms[bones, :3, 3]
            )
            directions = np.einsum("nij,nj->ni", normal_transforms[bones], normals)
            draws.append(np.concatenate((points, directions, uvs / atlas.size), axis=1)[faces])
        return np.concatenate(draws)

    loops = ("carry_wait", "carry_walk", "goal_wait") if grip else ("wait", "walk", "run")
    frames = [
        draw_pose(animations[name], animations[name]["duration"] * i / POSES_PER_CLIP)
        for name in loops for i in range(POSES_PER_CLIP)
    ]
    if grip:
        # Include the last key for the one-shot dismount. The other clips loop.
        dismount = animations["goal_jump"]
        frames.extend(draw_pose(dismount, time)
                      for time in np.linspace(0, dismount["duration"], POSES_PER_CLIP))
    else:
        rise, fall = animations["jump"], animations["jump2"]
        frames.extend(draw_pose(rise, time) for time in np.linspace(0, rise["duration"] - 1, 11))
        # Fade the arm and torso across the apex where the Wii clips join.
        apex = frames[-1]
        for index in range(1, 6):
            phase = index / 5
            amount = phase * phase * (3 - 2 * phase)
            descending = draw_pose(fall, fall["duration"] * phase)
            frames.append(apex * (1 - amount) + descending * amount)

    poses = np.asarray(frames)
    directions = poses[..., 3:6]
    directions /= np.linalg.norm(directions, axis=-1, keepdims=True)
    # Share the main pack's standing origin and height across both packs.
    idle = draw_pose(animations["wait"], 0) if grip else poses[0]
    baseline = idle[:, 1].min()
    height = idle[:, 1].max() - baseline
    if not 10 < height < 40:
        raise ValueError("Unexpected Wii Mario height")
    poses[..., 1] -= baseline
    poses[..., :3] /= height
    if not np.all(np.isfinite(poses)):
        raise ValueError("Invalid pose coordinates")
    return poses.astype("<f4")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reader", required=True, type=Path, help="Path to wii_scene")
    parser.add_argument("--form", choices=PACK_MAGIC, default="small", help="Mario form (default: small)")
    parser.add_argument("--capped", action="store_true", help="Hide the alternate Small Mario hair mesh")
    parser.add_argument("--grip", action="store_true", help="Export the carry and flagpole companion poses")
    parser.add_argument("model", type=Path, help="Local Mario model BRRES")
    parser.add_argument("motion", type=Path, help="Local player motion BRRES")
    parser.add_argument("output", type=Path, help="Output GL player pack")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="player-", dir=args.output.parent) as work:
        directory = Path(work)
        reader = args.reader.resolve()
        model_scene = read_scene(reader, adapt_mario(args.model.read_bytes()), directory, "model")
        motion_scene = read_scene(reader, args.motion.read_bytes(), directory, "motion")
        models = {model["name"]: model for model in model_scene["models"]}
        textures = {texture["name"]: texture for texture in model_scene["textures"]}
        animations = {animation["name"]: animation for animation in motion_scene["animations"]}
        prefix = "S" if args.form == "small" else ""
        body, head = models[f"{prefix}MB_model"], models[f"{prefix}MH_model"]
        skin = FIRE_TEXTURES if args.form == "fire" else {}
        # Preserve the byte-exact v124 pack for existing Small Mario callers.
        atlas, parts = geometry(body, head, textures, skin, capped=args.capped or args.form != "small")
        poses = sample_poses(models["MB_model"]["bones"], body["bones"], animations, atlas, parts,
                             grip=args.grip)
        magic = GRIP_MAGIC if args.grip else PACK_MAGIC
        result = directory / "player.bin"
        with result.open("wb") as stream:
            stream.write(struct.pack("<4I", magic[args.form], *atlas.size, poses.shape[1]))
            stream.write(atlas.tobytes())
            stream.write(poses.tobytes())
        result.replace(args.output)
        print(f"{len(poses)} poses, {poses.shape[1]} vertices per pose, {atlas.width}x{atlas.height} atlas")


if __name__ == "__main__":
    main()
