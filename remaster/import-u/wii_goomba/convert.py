"""Convert the local kuribo.brres reader JSON to the SingleDeck Goomba pack."""

import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

if __package__:
    from .wii_model import polygons, pose, texture_tile
else:
    from wii_model import polygons, pose, texture_tile


def shared_pose_frame(positions):
    # Match the orthographic basis in model.cpp after applying the Goomba yaw.
    eye = np.array([.40, .28, 1.])
    eye /= np.linalg.norm(eye)
    right = np.cross([0., 1., 0.], eye)
    right /= np.linalg.norm(right)
    up = np.cross(eye, right)
    projected = np.concatenate(positions) @ np.stack((right, up), axis=1)
    margin = .0001  # Accommodate OBJ decimal and renderer float rounding.
    bounds = np.concatenate((projected.min(axis=0) - margin,
                             projected.max(axis=0) + margin))
    return "# singledeck-frame " + " ".join(f"{bound:.8g}" for bound in bounds)


def export_samples(model, textures, clips, pattern, samples, output, common_frame=False):
    meshes, tiles = [], {}
    for bone in model["bones"]:
        for draw in bone["draw_calls"]:
            mesh = model["meshes"][draw["poly"]]
            material = model["materials"][draw["material"]]
            sampler = material["samplers"][0]
            default = sampler["mTexture"]
            vertices, faces = polygons(model, mesh)
            positions, normals, uvs, bones = zip(*vertices)
            animation = next((s for s in pattern["samplers"] if s["name"] == material["name"]), None)

            def texture_at(clip, frame):
                if clip != "walk" or animation is None:
                    return default
                keyframes = pattern["tracks"][animation["tracks"][0]]["keyframes"]
                key = next((k for k in reversed(keyframes) if k["frame"] <= frame), keyframes[0])
                return pattern["textureNames"][key["texture"]]

            names = [texture_at(clip, frame) for _,clip,frame in samples]
            for name in dict.fromkeys(names):
                key = (mesh["name"],name)
                tiles[key] = texture_tile(textures[name],uvs,sampler["mWrapU"],sampler["mWrapV"])
            meshes.append((mesh["name"],np.array(positions),np.array(normals),uvs,np.array(bones),faces,names))

    atlas = Image.new("RGBA",(sum(im.width for im,_,_ in tiles.values()),
                              max(im.height for im,_,_ in tiles.values())))
    offset = 0
    placements = {}
    for key,(im,left,top) in tiles.items():
        atlas.paste(im,(offset,0))
        placements[key] = (offset-left,top)
        offset += im.width

    # Match the launcher camera to the slightly angled DS Goomba.
    # The existing renderer handles each DS footprint and OAM flip.
    yaw = .12
    c,s = np.cos(yaw),np.sin(yaw)
    facing = np.array([[c,0,-s],[0,1,0],[s,0,c]])
    transforms_by_sample = [np.array(pose(model["bones"], clips[clip], frame))
                            for _, clip, frame in samples]
    positions_by_sample = [
        [(np.einsum("nij,nj->ni", transforms[bones,:3,:3], positions)
          + transforms[bones,:3,3]) @ facing
         for _,positions,_,_,bones,_,_ in meshes]
        for transforms in transforms_by_sample
    ]
    header = ["# Local New Super Mario Bros. Wii Goomba import"]
    if common_frame:
        # One frame for the clip keeps its world-space foot motion and bob.
        header.append(shared_pose_frame([v for pose_meshes in positions_by_sample for v in pose_meshes]))

    output.mkdir(parents=True,exist_ok=True)
    atlas.save(output/"kuribo.png")
    for i, (name, _, _) in enumerate(samples):
        transforms = transforms_by_sample[i]
        normal_matrices = np.linalg.inv(transforms[:,:3,:3]).transpose((0,2,1))
        rows = header.copy()
        index = 1
        for (mesh,_,normals,uvs,bones,faces,names), v in zip(meshes, positions_by_sample[i]):
            texture = textures[names[i]]
            x,y = placements[mesh,names[i]]
            mapped = [((u*texture["width"]+x)/atlas.width,
                       1-(v*texture["height"]-y)/atlas.height) for u,v in uvs]
            n = np.einsum("nij,nj->ni",normal_matrices[bones],normals) @ facing
            n /= np.linalg.norm(n,axis=1)[:,None]
            rows.append(f"g {mesh}")
            for prefix,values in (("v",v),("vt",mapped),("vn",n)):
                rows.extend(prefix+" "+" ".join(f"{i:.7g}" for i in p) for p in values)
            rows.extend("f "+" ".join(f"{x}/{x}/{x}" for x in (index+a,index+b,index+c))
                        for a,b,c in faces)
            index += len(v)
        (output/f"kuribo-{name}.obj").write_text("\n".join(rows)+"\n",encoding="utf-8")
    print(f"{len(samples)} Goomba poses, {sum(len(m[-2]) for m in meshes)} Wii triangles per pose")


def convert(scene, output):
    model = next(m for m in scene["models"] if m["name"] == "kuribo")
    textures = {t["name"]: t for t in scene["textures"]}
    clips = {a["name"]: a for a in scene["animations"]}
    pattern = next(p for p in scene["patterns"] if p["name"] == "walk")
    duration = clips["walk"]["duration"]
    if duration != 180 or pattern["frameDuration"] != duration:
        raise ValueError("Expected matching 180-frame Wii Goomba walk animations")

    # Retain the sparse legacy walk and damage poses for existing packs.
    legacy = [(str(i//2)+("-half" if i%2 else ""), "walk", i*3.75) for i in range(16)]
    legacy.append(("compressed", "damage", 0))
    export_samples(model, textures, clips, pattern, legacy, output)

    walk = [(str(frame), "walk", frame) for frame in range(duration)]
    export_samples(model, textures, clips, pattern, walk, output/"wii-walk", common_frame=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input",type=Path,help="Local kuribo.brres.json")
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    convert(json.loads(args.input.read_text()),args.output)
