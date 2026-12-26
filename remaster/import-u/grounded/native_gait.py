"""Retarget the local Wii Koopa's rigid joints to the DS step and turn."""
import numpy as np

from .pose import camera, midpoint
from .stride74 import (
    WALK_FRAMES, axes, format_pose, mesh_pose, relax_arms, rotation,
    shin_to_ankle,
)
from wii_goomba.wii_model import pose


def eased(t):
    return t * t * (3 - 2 * t)


def step(tick):
    """A half-cycle of support and a half-cycle of recovery."""
    tick %= WALK_FRAMES
    half = WALK_FRAMES // 2
    # Keep 14 steady contact frames per side. Ease over the two
    # boundaries so the sole does not jerk as it leaves the floor.
    middle = half / 2
    straight = 7.
    ramp = middle - straight
    # Account for the horizontal scale of the final projection. The
    # small overshoot compensates its easing at the 16-pixel aperture.
    speed = .52 / .90
    reach = speed * (middle - ramp / 2)
    if tick <= half:
        t = tick - middle
        beyond = max(abs(t) - straight, 0.)
        travel = speed * (t - np.sign(t) * beyond**2 / (2 * ramp))
        return travel, 0.
    t = (tick - half) / half
    return reach * (1 - 2 * eased(t)), 1.9 * np.sin(np.pi * t)**2


def walk(points, normals, ids, samples):
    view = camera(.91)
    root = np.mean(samples[:, 0], axis=0)
    neutral_head = rotation(np.mean(samples[:, 3, :3, :3], axis=0))
    shoes = {5: rotation(samples[0, 5, :3, :3]),
             7: rotation(samples[24, 7, :3, :3])}
    projected = []
    for tick, full_pose in enumerate(samples):
        current_root = full_pose[0]
        steady = root.copy()
        steady[:3, :3] = rotation(.77 * root[:3, :3] + .23 * current_root[:3, :3])
        steady[:3, 3] = .86 * root[:3, 3] + .14 * current_root[:3, 3]
        joints = (steady @ np.linalg.inv(current_root)) @ full_pose
        joints[3, :3, :3] = .94 * rotation(.85 * neutral_head + .15 * joints[3, :3, :3])
        for foot, delay in ((5, 12), (7, 36)):
            _, lift = step(tick + delay)
            weight = .34 * lift / 1.9
            joints[foot, :3, :3] = rotation(
                (1 - weight) * shoes[foot] + weight * joints[foot, :3, :3])
        v, n = mesh_pose(points, normals, ids, joints, view)
        pivots = joints[:, :3, 3] @ view
        angle = -.10
        c, s = np.cos(angle), np.sin(angle)
        lean = np.array([[c, s], [-s, c]])
        centre = pivots[0, :2].copy()
        for group in (v, pivots):
            group[:, :2] = (group[:, :2] - centre) @ lean + centre
        n[:, :2] = n[:, :2] @ lean

        # The hips yield at contact and rise through support with a small
        # shoulder counter-swing. Solve both ankles after the body motion.
        phase = 2 * np.pi * tick / WALK_FRAMES
        rise = .47 * np.cos(2 * phase - .20)
        v[:, 1] += -1.52 + rise
        pivots[:, 1] += -1.52 + rise
        relax_arms(v, n, ids, pivots, .67 * np.sin(phase - .33))
        projected.append((v, n, pivots))

    head = ids == 3
    shell = ids == 8
    def midpoint_at(part):
        return np.mean([midpoint(v[part]) for v, _, _ in projected], axis=0)

    centre_x = midpoint_at(shell)[0] - 3.55
    neck_x = midpoint_at(head)[0]
    # Keep the lateral and depth separation at the hip. The farther ankle
    # does not cross through the near shin when the two shoes overlap in X.
    shoe_anchors = {foot: midpoint_at(ids == foot) for foot in (5, 7)}
    result = []
    for tick, (v, n, pivots) in enumerate(projected):
        v[head, 0] += .68 * (neck_x - midpoint(v[head])[0])
        for leg, foot, delay in ((4, 5, 12), (6, 7, 36)):
            shoe = ids == foot
            travel, lift = step(tick + delay)
            anchor = shoe_anchors[foot]
            shoe_center = midpoint(v[shoe])
            dx = (anchor[0] - centre_x) * .72 + centre_x + travel - shoe_center[0]
            dz = .82 * (anchor[2] - shoe_center[2])
            delta = np.array((dx, lift - v[shoe, 1].min(), dz))
            v[shoe] += delta
            shin = ids == leg
            v[shin], n[shin] = shin_to_ankle(
                v[shin], n[shin], pivots[leg], pivots[foot], pivots[foot] + delta)
        result.append(format_pose(v, n, centre_x, 1.11))
    return result


def music(points, normals, ids, bones, beat, walk_poses):
    basis = axes()
    shell = ids == 8
    shoes = (ids == 5) | (ids == 7)
    # The sampled break entered from cels 13 and 0 and returned to cel 12.
    # All three carry the same shoe. Fit a neutral entrance around that
    # support stance so the planted boot carries over between clips.
    entry, entry_normals = (
        (.40 * walk_poses[39][i] + .30 * walk_poses[0][i] +
         .30 * walk_poses[36][i]) @ basis.T
        for i in range(2)
    )
    shell_anchor = midpoint(entry[shell])[0]
    neutral = np.array(pose(bones, beat, 0.))
    flat_shoes = {foot: rotation(neutral[foot, :3, :3]) for foot in (5, 7)}
    for i in range(7):
        t = i / 6.
        mix = eased(t)
        yaw = .91 * (1 - mix) + .055 * mix
        joints = np.asarray(pose(bones, beat, 11. * mix))
        joints[3, :3, :3] *= .94
        for foot in (5, 7):
            joints[foot, :3, :3] = rotation(
                .69 * flat_shoes[foot] + .31 * joints[foot, :3, :3])
        view = camera(yaw)
        v, n = mesh_pose(points, normals, ids, joints, view)
        relax_arms(v, n, ids, joints[:, :3, 3] @ view, -.25, 1 - mix)
        v[:, 1] -= v[shoes, 1].min()
        anchor = shell_anchor * (1 - mix) + 8.15 * mix
        v, n = format_pose(v, n, midpoint(v[shell])[0] - (anchor - 8.) / .90, 1.055)
        v, n = v @ basis.T, n @ basis.T
        v = (1 - mix) * entry + mix * v
        n = (1 - mix) * entry_normals + mix * n
        v[:, 1] -= v[shoes, 1].min()
        # The native first side cel moves the OBJ three pixels backward.
        # Its quarter and front cels move it two. Keep the shell near its
        # walking anchor and ease just the leading edge inside the OBJ.
        shift = 3. if i < 2 else 2.
        x = np.maximum(v[:, 0], 0.)
        rolloff = np.exp(-x / (shift + .45))
        v[:, 0] -= shift * (1 - rolloff)
        n[:, 0] /= 1 - shift * rolloff / (shift + .45)
        n /= np.linalg.norm(n, axis=1, keepdims=True)
        yield v @ basis, n @ basis
