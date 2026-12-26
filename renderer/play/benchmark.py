#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Run identical inputs against the two live DS graphics backends."""
import argparse
from pathlib import Path
import statistics
import struct
import subprocess
import tempfile


def world_one(player, rom, path):
    # Obtain a clean cartridge save from the same core, ignoring user progress.
    subprocess.run([player, '--rom', rom, '--fresh-save', '--renderer', 'software',
                    '--headless', '--frames', '1', '--record-input', path],
                   check=True, stdout=subprocess.DEVNULL)
    header = path.read_bytes()[:-4]
    if struct.unpack_from('<III', header) != (0x31493347, 0xD48F85B5, 8192):
        raise SystemExit('Preset requires the tested USA A2DE dump. Use --input for other versions.')
    keys = [0xfff] * 4650

    def press(frame, mask, duration):
        for i in range(frame, min(len(keys), frame + duration)):
            keys[i] &= ~mask

    press(440, 8, 6)   # Start
    press(570, 1, 6)   # main game
    press(700, 1, 6)   # file 1
    press(3800, 16, 70)  # move to the level
    press(3870, 1, 15)   # enter
    press(4200, 2064, 450)  # Right + Y
    for i in range(4235, 4650, 66):
        press(i, 1, 30)  # jump
    path.write_bytes(header + b''.join(struct.pack('<HBB', value, 0, 255) for value in keys))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', type=Path, default=Path('build/play/g3_play'))
    parser.add_argument('--rom', type=Path, required=True)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument('--world-1-1', action='store_true', help='USA release, start with a fresh save')
    source.add_argument('--input', type=Path, help='use your own .g3input recording')
    parser.add_argument('--timestamps', action='store_true', help='report Vulkan command timestamps')
    parser.add_argument('--sync', action='store_true', help='wait for each frame individually')
    parser.add_argument('--play', action='store_true', help='take control after the skipped frames')
    parser.add_argument('--skip', type=int, help='frames before measurement, starting from boot')
    parser.add_argument('--frames', type=int, help='measured frames, default to end of recording')
    parser.add_argument('--runs', type=int, default=1, help='paired repetitions, alternating order')
    args = parser.parse_args()
    if args.runs < 1:
        parser.error('--runs must be positive')
    with tempfile.TemporaryDirectory() as temp:
        movie = args.input
        player = args.player.resolve()
        if args.world_1_1:
            movie = Path(temp) / 'world.g3input'
            world_one(player, args.rom, movie)
        skip = args.skip if args.skip is not None else (4200 if args.world_1_1 else 0)
        common = [player, '--rom', args.rom, '--replay-input', movie, '--skip', str(skip)]
        if args.timestamps:
            common.append('--timestamps')
        if args.sync:
            common.append('--sync')
        if args.frames is not None:
            common += ['--frames', str(args.frames)]
        if args.play:
            if skip <= 0:
                parser.error('--play needs --skip N or --world-1-1')
            subprocess.run(common + ['--take-over'], check=True)
            return
        common.append('--headless')
        samples = {'software': [], 'vulkan': []}
        expected = None
        for n in range(args.runs):
            screens = {}
            for mode in (list(reversed(samples)) if n % 2 else samples):
                print(f'Run {n+1}/{args.runs} {mode}', flush=True)
                dump = Path(temp) / f'{n}-{mode}.ppm'
                output = subprocess.check_output(common + ['--renderer', mode, '--dump', dump], text=True)
                print(output, end='', flush=True)
                if 'llvmpipe' in output.lower() or 'lavapipe' in output.lower():
                    print('Software Vulkan detected. This run does not measure GPU performance.')
                fields = dict(token.split('=', 1) for token in output.strip().splitlines()[-1].split())
                signature = fields['frames'], fields['ram']
                if expected and signature != expected:
                    raise SystemExit('Frame count or final main RAM diverged. Discarding the comparison.')
                expected = signature
                if mode == 'vulkan' and not int(fields['vulkan_frames']):
                    raise SystemExit('All frames used software fallback. No Vulkan result.')
                samples[mode].append(float(fields['mean_us']))
                screens[mode] = dump.read_bytes().split(b'\n', 3)[3]
            if screens['software'] != screens['vulkan']:
                for index, lcd in enumerate(('top', 'bottom')):
                    size = 256 * 192 * 3
                    span = slice(index * size, (index + 1) * size)
                    a, b = screens['software'][span], screens['vulkan'][span]
                    changed = sum(a[i:i+3] != b[i:i+3] for i in range(0, size, 3))
                    mae = sum(abs(x - y) for x, y in zip(a, b)) / size
                    print(f'Final {lcd} LCD: {changed}/49152 pixels differ, mean RGB error {mae:.3f}/255')
        ratio = statistics.median(samples['software']) / statistics.median(samples['vulkan'])
        print(f'Vulkan throughput / melonDS single-threaded software throughput = {ratio:.3f}x')


if __name__ == '__main__':
    main()
