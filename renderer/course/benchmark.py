#!/usr/bin/env python3
"""Compare native World 1-1 runs on the same Vulkan device."""
import argparse
from pathlib import Path
import statistics
import subprocess
import tempfile


def measure(executable, rom, route, scale):
    # g3_course takes the capture after the measured queue drain.
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / 'end.ppm'
        output = subprocess.check_output([
            executable, '--rom', rom, '--course', '1-1', '--play', '--headless',
            '--route', route, '--frames', '450', '--scale', str(scale), '--dump', path,
        ], text=True)
        pixels = path.read_bytes()
    info = next(line for line in output.splitlines() if line.startswith('device='))
    fields = dict(token.split('=', 1) for token in output.splitlines()[-1].split())
    state = tuple(fields[k] for k in ('player', 'coins', 'stomps', 'deaths', 'form', 'bonus_lives'))
    header = f'P6\n{256 * scale} {192 * scale}\n255\n'.encode()
    if (not pixels.startswith(header) or len(pixels) != len(header) + 256 * 192 * 3 * scale**2
            or fields['frames'] != '450'):
        raise SystemExit('Incomplete native run')
    return (info, state, pixels), fields


def compare(args, route):
    targets = {'current': args.player.resolve()}
    if args.previous:
        targets = {'previous': args.previous.resolve(), **targets}
    samples = {name: [] for name in targets}
    expected = None
    for run in range(args.runs):
        for name in (reversed(targets) if run % 2 else targets):
            result, fields = measure(targets[name], args.rom, route, args.scale)
            if expected is None:
                expected = result
                print(result[0])
                if 'llvmpipe' in result[0].lower() or 'lavapipe' in result[0].lower():
                    print('Software Vulkan. Process CPU includes the graphics driver workers.')
            elif result != expected:
                raise SystemExit('Device, settings, final player state or final pixels differ. Discarding timing.')
            samples[name].append(fields)
            print(f'{route} {run+1}/{args.runs} {name}  {fields["fps"]} fps', flush=True)
    if 'reused_commands' in samples['current'][0]:
        reused = statistics.median(int(row['reused_commands']) for row in samples['current'])
        print(f'{route} current median command buffer reuse  {reused:g}/450 frames')
    for key in ('main_cpu_us', 'process_cpu_us', 'mean_us', 'fps'):
        values = [statistics.median(float(row[key]) for row in group) for group in samples.values()]
        line = '  '.join(f'{name} {value:.2f}' for name, value in zip(samples, values))
        change = f'  change {values[1] / values[0] - 1:+.1%}' if len(values) > 1 else ''
        print(f'{route} median {key}  {line}{change}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', type=Path, default=Path('build/linux/course/g3_course'))
    parser.add_argument('--previous', type=Path, help='optional previous g3_course executable')
    parser.add_argument('--rom', type=Path, required=True)
    parser.add_argument('--scale', type=int, default=1, choices=range(1, 9))
    parser.add_argument('--route', choices=['run', 'mushroom'], help='default runs both routes')
    parser.add_argument('--runs', type=int, default=5)
    args = parser.parse_args()
    if args.runs < 1:
        parser.error('--runs must be positive')
    for route in [args.route] if args.route else ['run', 'mushroom']:
        compare(args, route)


if __name__ == '__main__':
    main()
