"""Run paired, alternating draws of the same grid and check rendered output."""
import argparse
import json
import platform
import statistics
import subprocess


def run(executable, frames, scale, split):
    args = [executable, "--frames", str(frames), "--scale", str(scale)]
    if split:
        args.append("--split")
    result = subprocess.run(args, check=True, text=True, stdout=subprocess.PIPE)
    header, checksum, timings = result.stdout.strip().splitlines()
    info = dict(item.split("=") for item in timings.split())
    return {
        "device": header.removeprefix("device=").rsplit(" scale=", 1)[0],
        "draws": int(header.rsplit("draws=", 1)[1]),
        "checksum": checksum.split("=")[1],
        **{k: float(v) for k, v in info.items()},
    }


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("executable")
    cli.add_argument("--runs", type=int, default=5)
    cli.add_argument("--frames", type=int, default=500)
    cli.add_argument("--scale", type=int, default=1)
    args = cli.parse_args()
    if args.runs < 1:
        cli.error("--runs must be positive")
    samples = {"batched": [], "split": []}
    for i in range(args.runs):
        for key in reversed(samples) if i % 2 else samples:
            result = run(args.executable, args.frames, args.scale, key == "split")
            if result["draws"] != (768 if key == "split" else 1):
                raise RuntimeError("unexpected grid draw count")
            samples[key].append(result)
    if len({(s["device"], s["checksum"]) for group in samples.values() for s in group}) != 1:
        raise RuntimeError("device or output changed across runs")
    medians = {k: statistics.median(s["drained_mean_us"] for s in v) for k, v in samples.items()}
    print(json.dumps({
        "host": platform.platform(),
        "frames_per_run": args.frames,
        "scale": args.scale,
        "median_drained_us": medians,
        "batching_speedup": medians["split"] / medians["batched"],
        "samples": samples,
    }, indent=2))


if __name__ == "__main__":
    main()
