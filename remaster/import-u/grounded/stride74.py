"""Fit the supplied Wii walk and beat poses to the DS sprite window."""
import argparse
import json
from pathlib import Path

import numpy as np

from .pose import CROWN, camera, midpoint, smooth
from wii_goomba.wii_model import polygons, pose


BONES = ("skl_root", "arm_l", "arm_r", "head", "leg_l", "foot_l",
         "leg_r", "foot_r", "skl_root_shell")
WALK_FRAMES = 48
FRAME = (-.5106383, 0., 16.5106383, 34.042553)


def rotation(matrix):
    """Find the closest rigid rotation to an averaged bone transform."""
    left, _, right = np.linalg.svd(matrix)
    return left @ right


def axes():
    eye = np.array([.4, .28, 1.])
    eye /= np.linalg.norm(eye)
    right = np.cross([0, 1, 0], eye)
    right /= np.linalg.norm(right)
    return np.array([right, np.cross(eye, right), eye])


def shin_to_ankle(points, normals, hip, ankle, new_ankle):
    """Retarget the original shin to the new ankle, preserving its girth."""
    old_axis = ankle - hip
    new_axis = new_ankle - hip
    old_direction = old_axis / np.linalg.norm(old_axis)
    new_direction = new_axis / np.linalg.norm(new_axis)
    cross = np.cross(old_direction, new_direction)
    sine = np.linalg.norm(cross)
    cosine = old_direction @ new_direction
    if sine < 1.e-8:
        turn = np.eye(3)
    else:
        x, y, z = cross / sine
        skew = np.array([[0., -z, y], [z, 0., -x], [-y, x, 0.]])
        turn = np.eye(3) + sine * skew + (1. - cosine) * (skew @ skew)
    linear = turn @ (np.eye(3) + (np.linalg.norm(new_axis) / np.linalg.norm(old_axis) - 1.)
                     * np.outer(old_direction, old_direction))
    return (points-hip) @ linear.T + hip, normals @ np.linalg.inv(linear)


def mesh_pose(points, normals, ids, transforms, view):
    linear = transforms[ids, :3, :3]
    positions = (linear @ points[..., None])[..., 0] + transforms[ids, :3, 3]
    directions = (np.linalg.inv(linear).transpose(0, 2, 1) @ normals[..., None])[..., 0]
    return positions @ view, directions @ view


def relax_arms(v, n, ids, pivots, stride, weight=1., bias=-.18, amplitude=.72):
    # Each Wii arm is a single rigid part with the bend already modelled.
    # Rotate from the shoulder toward a hanging rest pose in camera space.
    # The near hand swings forward as its shoe passes behind the body.
    for bone, sign in ((1, -1.), (2, 1.)):
        arm = ids == bone
        shoulder = pivots[bone, :2]
        relative = v[arm, :2] - shoulder
        wrist = np.average(relative, axis=0, weights=np.sum(relative**2, axis=1))
        rest = np.arctan2(wrist[0], -wrist[1])
        angle = weight*(bias + sign*amplitude*stride - rest)
        c, s = np.cos(angle), np.sin(angle)
        turn = np.array([[c, s], [-s, c]])
        scale = 1.-.07*weight
        v[arm, :2] = scale * relative @ turn + shoulder
        n[arm, :2] = n[arm, :2] @ turn / scale


def walk_meshes(points, normals, ids, samples, lively=False, compact_gait=False):
    view = camera(.81)
    head = ids == 3
    shell = ids == 8
    root = np.mean(samples[:, 0], axis=0)
    head_orientation = rotation(np.mean(samples[:, 3, :3, :3], axis=0))
    projected = []
    flat_shoes = {5: rotation(samples[0, 5, :3, :3]),
                  7: rotation(samples[14, 7, :3, :3])}
    for frame, transforms in enumerate(samples):
        sample = transforms.copy()
        # Reduce motion of the shared root while leaving its children in
        # their original poses relative to their shoulders and hips.
        current = sample[0].copy()
        steady = current.copy()
        steady[:3, :3] = rotation(.64*root[:3, :3]+.36*current[:3, :3])
        steady[:3, 3] = .75*root[:3, 3]+.25*current[:3, 3]
        sample = (steady @ np.linalg.inv(current)) @ sample
        # The muzzle points where the actor is walking. Limit yaw and roll
        # at the neck and keep some of the clip's actual head swing.
        sample[3, :3, :3] = .94*rotation(.78*head_orientation+.22*sample[3, :3, :3])
        for foot, lead in ((5, 0), (7, 24)):
            progress = ((frame + 12 + lead) % WALK_FRAMES) / WALK_FRAMES
            landing = max(0., -np.sin(2.*np.pi*progress))
            # Keep the sole level in stance. Blend a restrained version
            # of the authored toe roll into the airborne part of the step.
            roll = .40*landing**2
            sample[foot, :3, :3] = rotation(
                (1.-roll)*flat_shoes[foot] + roll*sample[foot, :3, :3])
        v, n = mesh_pose(points, normals, ids, sample, view)
        pivots = sample[:, :3, 3] @ view
        # Ease out the Wii walk's forward lean for a small fixed camera.
        # Rotate the visible pose and joint centers around the same root.
        angle = -.09
        tilt = np.array([[np.cos(angle),np.sin(angle)],
                         [-np.sin(angle),np.cos(angle)]])
        root_xy = pivots[0, :2].copy()
        for group in (v, pivots):
            group[:, :2] = (group[:, :2] - root_xy) @ tilt + root_xy
        n[:, :2] = n[:, :2] @ tilt
        phase = 2.*np.pi*(frame-1)/WALK_FRAMES
        swing = np.sin(phase)
        if lively:
            # Let the shoulder follow the step. The shins are solved
            # below so this weight transfer never shifts a planted boot.
            rise = .37*np.cos(2.*phase)
            v[:, 1] += rise
            pivots[:, 1] += rise
            swing = 1.11*np.sin(phase-.14)
        relax_arms(v, n, ids, pivots, swing)
        # Lower the hip and both shin roots together. Solve the shorter
        # shin axes against the fixed support plane below.
        v[:, 1] -= 1.25
        pivots[:, 1] -= 1.25
        projected.append((v, n, pivots))

    head_x = np.mean([midpoint(v[head])[0] for v, _, _ in projected])
    centre_x = np.mean([midpoint(v[shell])[0] for v, _, _ in projected]) - 3.4
    # Each shoe has its own perspective offset from its hip. Moving both
    # along the same shell-centered track pulls the near ankle forward
    # and stretches the shin under the body. Keep the authored spacing,
    # with a small inward bias so the two shoes still cross in projection.
    shoe_centres = {
        foot: np.mean([midpoint(v[ids == foot])[0] for v, _, _ in projected])
        for foot in (5, 7)
    }
    result = []
    for frame, (v, n, pivots) in enumerate(projected):
        v[head, 0] += .70*(head_x-midpoint(v[head])[0])
        for leg, foot, lead in ((4,5,0), (6,7,24)):
            mask = ids == foot
            # The first foot is usually low through authored frames
            # 28..7. The second foot carries the intervening half-cycle.
            # In projection the actor faces left, so the stationary shoe
            # must travel right relative to the moving sprite origin.
            progress = ((frame + 12 + lead) % WALK_FRAMES) / WALK_FRAMES
            reach = 4.1 if compact_gait else 5.25
            if progress < .5:
                # The DS advances half a pixel per tick. Match that speed
                # through mid-support after projection, then roll off
                # smoothly near the 16-pixel sprite edges.
                x = -reach*np.cos(2.*np.pi*progress)
                lift = 0.
            else:
                swing = 2.*progress - 1.
                x = reach*np.cos(np.pi*swing)
                lift = (1.5 if compact_gait else 2.)*np.sin(np.pi*swing)**2
            old_shoe_x = midpoint(v[mask])[0]
            if compact_gait:
                anchor = shoe_centres[foot] + (-.65 if foot == 5 else .35)
            else:
                anchor = centre_x + (.85 if foot == 5 else -.85)
            delta = np.array([x+anchor-old_shoe_x, lift-v[mask,1].min(), 0.])
            v[mask] += delta
            shin = ids == leg
            v[shin], n[shin] = shin_to_ankle(v[shin], n[shin],
                                           pivots[leg], pivots[foot], pivots[foot]+delta)
        result.append(format_pose(v, n, centre_x, 1.10))
    return result


def format_pose(vertices, normals, centre_x, vertical_scale):
    v = vertices.copy()
    n = normals.copy()
    # Keep the torso proportion and smooth just the outside of the reach
    # into the 16-column OBJ. The soft knee avoids cropping shoe toes.
    width_scale = .90
    v[:, 0] = (v[:, 0] - centre_x) * width_scale
    outer = np.maximum(abs(v[:, 0]) - 5., 0.) / 3.2
    v[:, 0] = 8.+np.sign(v[:, 0])*(np.minimum(abs(v[:, 0]),5.)+3.2*np.tanh(outer))
    v[:, 1] *= vertical_scale
    v[:, 2] *= .91
    n /= np.array([width_scale, vertical_scale, .91])
    n[:, 0] *= np.cosh(outer)**2
    n /= np.linalg.norm(n, axis=1, keepdims=True)
    if np.any(v.min(0)[:2] < np.array(FRAME[:2]) - 1.e-6) or np.any(
            v.max(0)[:2] > np.array(FRAME[2:])):
        raise ValueError("Koopa extends beyond the DS projection")
    basis = axes()
    return v @ basis, n @ basis


def walk_crown(tick):
    """Smooth the measured DS crown row around each three-tick cel."""
    cel = (tick - 1) / 3
    i = int(np.floor(cel))
    t = cel - i
    before, start, end, after = (CROWN[index % 16] for index in range(i-1, i+3))
    a = .5 * (end - before)
    b = .5 * (after - start)
    return (1 - t)**2 * ((1 + 2*t)*start + t*a) + t**2 * ((3 - 2*t)*end + (t-1)*b)


def ds_cycle_walk(points, normals, ids, samples):
    from .native_gait import step

    view = camera(.91)
    root = np.mean(samples[:, 0], axis=0)
    head = ids == 3
    shell = ids == 8
    legs = (ids >= 4) & (ids <= 7)
    neutral_head = rotation(np.mean(samples[:, 3, :3, :3], axis=0))
    shoes = {5: rotation(samples[0, 5, :3, :3]),
             7: rotation(samples[24, 7, :3, :3])}
    reach, _ = step(24)
    crown_mid = np.mean(CROWN[:16])
    lean = np.array([[np.cos(-.10), np.sin(-.10)], [-np.sin(-.10), np.cos(-.10)]])
    projected = []
    for tick, authored in enumerate(samples):
        current = authored[0]
        steady = root.copy()
        steady[:3, :3] = rotation(.86*root[:3, :3] + .14*current[:3, :3])
        steady[:3, 3] = .94*root[:3, 3] + .06*current[:3, 3]
        joints = (steady @ np.linalg.inv(current)) @ authored
        joints[3, :3, :3] = .94 * rotation(.94*neutral_head + .06*joints[3, :3, :3])
        # Keep a level stance. Toe-off and landing are added in the DS
        # projection below, where the rotation cannot break floor contact.
        for shoe, flat in shoes.items():
            joints[shoe, :3, :3] = flat
        v, n = mesh_pose(points, normals, ids, joints, view)
        pivots = joints[:, :3, 3] @ view
        centre = pivots[0, :2].copy()
        for group in (v, pivots):
            group[:, :2] = (group[:, :2] - centre) @ lean + centre
        n[:, :2] = n[:, :2] @ lean

        # The game cels reach their high point at 4–5 and 11–13.
        # Carry that weight change through hips and shoulders together.
        crown = walk_crown(tick)
        rise = -1.52 + .90 * (crown_mid - crown)
        v[:, 1] += rise
        pivots[:, 1] += rise
        # Let the torso rise above the hips. Pulling the hips to the same
        # crest would stretch the shins against their planted shoes.
        hip_settle = .65 + .47 * (4 - crown)
        v[legs, 1] -= hip_settle
        pivots[4:8, 1] -= hip_settle
        # Use opposite arm/foot swing and keep the wrists low. The rigid
        # Wii forearms already contain their bend.
        near_travel, _ = step(tick + 6)
        relax_arms(v, n, ids, pivots, near_travel/reach, bias=.03, amplitude=.32)
        projected.append((v, n, pivots))

    def centre_of(mask):
        return np.mean([midpoint(v[mask]) for v, _, _ in projected], axis=0)

    centre_x = centre_of(shell)[0] - 3.55
    head_x = centre_of(head)[0]
    anchors = {shoe: centre_of(ids == shoe) for shoe in shoes}
    result = []
    for tick, (v, n, pivots) in enumerate(projected):
        v[head, 0] += .84 * (head_x - midpoint(v[head])[0])
        for leg, shoe, offset in ((4, 5, 6), (6, 7, 30)):
            # The front shoe reaches the floor at cel 6. The opposite
            # heel takes the second step near cel 14, largely occluded.
            track = (tick + offset) % WALK_FRAMES
            travel, _ = step(track)
            recovery = np.clip((track - 24) / 24., 0., 1.)
            float_time = np.clip((track - 26) / 20., 0., 1.)
            lift = (1.75 if shoe == 5 else 1.52) * np.sin(np.pi*float_time)**2
            pitch = .19 * np.sin(2*np.pi*recovery) * np.sin(np.pi*recovery)
            turn = np.array([[np.cos(pitch), np.sin(pitch)],
                             [-np.sin(pitch), np.cos(pitch)]])
            part = ids == shoe
            ankle = pivots[shoe]
            v[part, :2] = (v[part, :2] - ankle[:2]) @ turn + ankle[:2]
            n[part, :2] = n[part, :2] @ turn
            current = midpoint(v[part])
            rest = anchors[shoe]
            # Retain the two ankle depths. The near boot's forward reach
            # in the second split is shorter and passes under the shell.
            inward = .64 if shoe == 5 else .45
            short_step = 1.9 * (max(0., -travel)/reach)**2 if shoe == 5 else 0.
            x = centre_x + inward*(rest[0] - centre_x) + travel + short_step
            delta = np.array([x-current[0], lift-v[part, 1].min(), .82*(rest[2]-current[2])])
            v[part] += delta
            shin = ids == leg
            v[shin], n[shin] = shin_to_ankle(v[shin], n[shin], pivots[leg], ankle, ankle+delta)
        result.append(format_pose(v, n, centre_x, 1.11))
    return result


def turn_meshes(points, normals, ids, bones, beat):
    for sample, angle in ((0., .54), (0., .23), (12., .02)):
        view = camera(angle)
        transforms = np.array(pose(bones, beat, sample))
        v, n = mesh_pose(points, normals, ids, transforms, view)
        if sample == 0.:
            relax_arms(v, n, ids, transforms[:, :3, 3] @ view, -.28)
        v[:, 1] -= v[:, 1].min()
        # The gesture approaches front view on the beat. The fixed projection
        # keeps eye and shell proportions in the same range as the walk.
        yield format_pose(v, n, midpoint(v)[0], 1.0)


def music_meshes(points, normals, ids, bones, beat):
    # Seven samples on the way in, mirrored on the way out. Release
    # the lowered arm constraint as the Wii gesture raises the hands.
    for sample, yaw, rest in ((0.,.70,1.), (1.,.55,.92), (2.,.40,.76),
                              (4.,.26,.53), (5.9,.14,.30), (7.4,.055,.10),
                              (12.,.02,0.)):
        view = camera(yaw)
        transforms = np.array(pose(bones, beat, sample))
        v, n = mesh_pose(points, normals, ids, transforms, view)
        relax_arms(v, n, ids, transforms[:, :3, 3] @ view, -.28, rest)
        v[:, 1] -= v[:, 1].min()
        # The cartridge moves the 16-pixel window back on the first
        # pivot cel. Center the shell closer to its walking position.
        bias = 1.65 if yaw >= .55 else .65 if yaw >= .26 else .25
        yield format_pose(v, n, midpoint(v)[0]+bias, 1.0)


def restore_dense_keys(clip):
    """Restore frame indices omitted by the reader for baked CHR0 tracks."""
    tracks = []
    for keys in clip["tracks"]:
        if len(keys) > 1 and all(time == 0 for time, _, _ in keys):
            if len(keys) != clip["duration"] + 1 or any(tangent for _, _, tangent in keys):
                raise ValueError("Invalid baked Koopa animation channel")
            keys = [(frame, value, 0.) for frame, (_, value, _) in enumerate(keys)]
        tracks.append(keys)
    return {**clip, "tracks": tracks}


def refined_music_meshes(points, normals, ids, bones, beat, walk_poses):
    basis = axes()
    shell = ids == 8
    # Enter from a weighted blend of the observed walk cels at the gesture
    # boundary. Use the support leg from cel 14 and some of cel 0 and 12.
    # The same turn asset is used when the Koopa returns to the walk.
    def entry_channel(index):
        return (.55*walk_poses[44][index] + .30*walk_poses[0][index] +
                .15*walk_poses[38][index]) @ basis.T

    entry, entry_normals = entry_channel(0), entry_channel(1)
    shell_anchor = midpoint(entry[shell])[0]
    neutral = np.array(pose(bones, beat, 0.))
    # The Wii clip torques the airborne foot as the leg lifts. Retain the
    # small lift while keeping the toe legible from the DS side camera.
    flat_shoes = {foot: rotation(neutral[foot, :3, :3]) for foot in (5, 7)}
    # Offset the left-facing authored projection as the DS right-facing cel
    # moves its OBJ origin three pixels left on entry. Its next cel returns
    # one pixel. Horizontal mirroring applies the same correction on the
    # other side.
    for frame, (sample, yaw, rest, blend, offset) in enumerate((
            (0., .78, 1., .16, 2.8),
            (1., .66, .88, .38, 2.6),
            (2.5, .49, .77, .62, 1.7),
            (4., .32, .64, .84, 1.5),
            (6.1, .18, .43, 1., 1.4),
            (7.8, .085, .24, 1., 1.4),
            (9.6, .02, .10, 1., 1.4))):
        view = camera(yaw)
        transforms = np.array(pose(bones, beat, sample))
        transforms[3, :3, :3] *= .94
        for foot in (5, 7):
            transforms[foot, :3, :3] = rotation(
                .70*flat_shoes[foot] + .30*transforms[foot, :3, :3])
        v, n = mesh_pose(points, normals, ids, transforms, view)
        relax_arms(v, n, ids, transforms[:, :3, 3] @ view, -.28, rest)
        # Keep the slight crouch before the accent and the Wii arm raise.
        # Use the standing shoe's height to carry both into the DS frame.
        v[:, 1] -= v[:, 1].min()
        # The gesture swings the arms and muzzle outside the shell. Center
        # at the shell instead of following the full silhouette's midpoint.
        shell_target = (1.-blend)*shell_anchor + blend*(8.45 + 3.5*yaw)
        centre = midpoint(v[shell])[0] - (shell_target-8.)/.90
        tall = 1.08 - .04*frame/6
        v, n = format_pose(v, n, centre, tall)
        v, n = v @ basis.T, n @ basis.T
        v = (1.-blend)*entry + blend*v
        n = (1.-blend)*entry_normals + blend*n
        # Keep the support shoe in contact after interpolation. Apply a
        # bounded horizontal shift inside the original sprite rectangle.
        v[:, 1] -= v[:, 1].min()
        v[:, 0] -= offset * np.clip(v[:, 0]/4., 0., 1.)
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        yield v @ basis, n @ basis


def shared_uv(uv, color):
    low = np.floor(uv.min(0)).astype(int)
    high = np.ceil(uv.max(0)).astype(int)
    width, height = (high-low)*128
    offset = width if color == "red" else 0
    xy = (uv - low)*128
    xy[:, 0] = (xy[:, 0]+offset-.5)/(2*width-1)
    xy[:, 1] = 1.-(xy[:, 1]-.5)/(height-1)
    return xy


def convert(archive, output, lively=False, refined=False, compact_gait=False,
            native_gait=False, ds_cycle=False):
    """Export the walk and turns to a grounded directory with the Wii atlas."""
    model = next(m for m in archive["models"] if m["name"] == "nokonokoA")
    bones = model["bones"]
    if tuple(b["name"] for b in bones) != BONES:
        raise ValueError("Unexpected Wii Koopa skeleton")
    animations = {clip["name"]: clip for clip in archive["animations"]}
    walk, beat = animations["walkA"], animations["BGM_anim"]
    if walk["duration"] != 40 or beat["duration"] != 52:
        raise ValueError("Unexpected Wii Koopa clip durations")
    points, faces = smooth(*polygons(model, model["meshes"][0]))
    positions, normals, uv, ids = map(np.array, zip(*points))
    if refined or native_gait or ds_cycle:
        lively = True
        walk, beat = restore_dense_keys(walk), restore_dense_keys(beat)
    samples = np.asarray([pose(bones, walk, i*walk["duration"]/WALK_FRAMES)
                         for i in range(WALK_FRAMES)])
    if native_gait or ds_cycle:
        from . import native_gait as gait
        make_walk = ds_cycle_walk if ds_cycle else gait.walk
        walk_poses = make_walk(positions, normals, ids, samples)
        turns = list(gait.music(positions, normals, ids, bones, beat, walk_poses))
    else:
        walk_poses = walk_meshes(positions, normals, ids, samples, lively, compact_gait)
        turns = list(refined_music_meshes(positions, normals, ids, bones, beat, walk_poses)
                     if refined else
                     (music_meshes if lively else turn_meshes)(positions, normals, ids, bones, beat))
    prefix = "rhythm" if lively else "stride"
    output = Path(output)
    output.mkdir(parents=True, exist_ok=True)
    face_text = ["f " + " ".join(f"{i+1}/{i+1}/{i+1}" for i in face) for face in faces]
    frame_text = "# singledeck-frame " + " ".join(str(x) for x in FRAME)
    for color in ("green", "red"):
        uv_text = ["vt " + " ".join(f"{v:.8g}" for v in xy) for xy in shared_uv(uv,color)]
        for i, (v, n) in enumerate(walk_poses + turns):
            name = str(i) if i < WALK_FRAMES else f"turn-{i-WALK_FRAMES}"
            rows = [frame_text]
            for tag, data in (("v",v), ("vn",n)):
                rows.extend(tag+" "+" ".join(f"{x:.8g}" for x in row) for row in data)
            rows.extend(uv_text)
            rows.extend(face_text)
            (output/f"koopa-{prefix}-{color}-{name}.obj").write_text("\n".join(rows)+"\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path, help="Local Wii BRRES JSON export")
    parser.add_argument("output", type=Path, help="Directory containing the Wii texture atlas")
    parser.add_argument("--refined", action="store_true", help="Export the refined Wii rhythm set")
    parser.add_argument("--compact-gait", action="store_true",
                        help="Keep each walk track under its own hip with a shorter step")
    parser.add_argument("--native-gait", action="store_true", help="Export the native walk and beat")
    parser.add_argument("--ds-cycle", action="store_true", help="Retarget the Wii walk to the DS footfalls")
    args = parser.parse_args()
    convert(json.loads(args.archive.read_text()), args.output,
            refined=args.refined, compact_gait=args.compact_gait,
            native_gait=args.native_gait, ds_cycle=args.ds_cycle)
