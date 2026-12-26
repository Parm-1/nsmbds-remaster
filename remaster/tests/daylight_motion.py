"""Compare contiguous A01_1 4x illustrated layer captures from a matched replay.

Usage: python tests/daylight_motion.py oldtall smoothtall 5501 5640
Each prefix includes its path. Each frame needs art.png, ds.png and ref.png.
Use the open daytime stretch with the full cloud and gold crown unobscured.
"""
import argparse
from pathlib import Path

import numpy as np
from PIL import Image


def measure(prefixes, first, last):
    # Track horizontal translation via the phase of the first harmonic.
    # A periodic measurement stays continuous as a cloud wraps the screen.
    basis = np.exp(-2j * np.pi * (np.arange(1024) + .5) / 1024)
    samples = []
    for n in range(first, last + 1):
        keys = [f"{prefix}{n}" for prefix in prefixes]
        for suffix in ("ds.png", "ref.png"):
            if Path(keys[0]+suffix).read_bytes() != Path(keys[1]+suffix).read_bytes():
                raise ValueError(f"mismatched native layers at {n} ({suffix})")
        frame = []
        for key in keys:
            with Image.open(key+"art.png") as image:
                if image.size != (1024, 768):
                    raise ValueError(f"expected 4x art at {key}")
                cloud = np.asarray(image.crop((0, 136, 1024, 188)).convert("RGB"), float)
                crown = np.asarray(image.crop((0, 388, 1024, 408)).convert("RGB"), float)
            sky = np.maximum(cloud[:, :, 0] - 24, 0)
            gold = np.maximum(120 - crown[:, :, 2], 0)
            frame.append([sky.sum(0) @ basis, gold.sum(0) @ basis])
        samples.append(frame)
    signal = np.array(samples)
    strength = abs(signal)
    if np.any(strength.min(axis=0) <= .98 * strength.max(axis=0)):
        raise ValueError("Weak or changing silhouette. Choose an unobscured segment.")
    position = np.unwrap(np.angle(signal), axis=0) * (256 / (2 * np.pi))
    velocity = np.diff(position, axis=0)
    acceleration = np.diff(velocity, axis=0)
    for i, name in enumerate(("cloud", "gold")):
        for j, prefix in enumerate(prefixes):
            steps = acceleration[:, j, i]
            print(name, prefix, "travel", round(velocity[:, j, i].sum(), 3),
                  "RMS acceleration", round(np.sqrt(np.mean(steps**2)), 4),
                  "peak", round(abs(steps).max(), 4))
        if abs(velocity[:, 0, i].sum() - velocity[:, 1, i].sum()) > 1:
            raise ValueError(f"{name} net displacement changed by over one DS pixel")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prefixes", nargs=2)
    parser.add_argument("first", type=int)
    parser.add_argument("last", type=int)
    args = parser.parse_args()
    if args.last - args.first < 2:
        parser.error("need at least three consecutive frames")
    measure(args.prefixes, args.first, args.last)
