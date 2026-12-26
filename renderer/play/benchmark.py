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


def compare_present(player, common, runs):
    # A screenshot would force the very readback this test measures.
    samples = {'sdl': [], 'vulkan': []}
    expected = None
    for n in range(runs):
        for mode in (reversed(samples) if n % 2 else samples):
            print(f'Run {n + 1}/{runs} Vulkan renderer with {mode} presentation', flush=True)
            output = subprocess.check_output([player, *common, '--window', '--unlimited',
                                              '--present', mode], text=True)
            print(output, end='', flush=True)
            if f'present={mode} readback={int(mode == "sdl")}' not in output.splitlines():
                raise SystemExit('Unexpected presentation or capture mode.')
            fields = dict(token.split('=', 1) for token in output.strip().splitlines()[-1].split())
            device = next(line for line in output.splitlines() if line.startswith('device='))
            drawable = next(line for line in output.splitlines() if line.startswith('drawable='))
            signature = device, drawable, fields['frames'], fields['vulkan_frames'], fields['ram']
            if expected and expected != signature:
                raise SystemExit('Device, drawable, CPU mode, frames or final RAM diverged. Discarding the comparison.')
            if not int(fields['vulkan_frames']):
                raise SystemExit('All frames used software fallback.')
            expected = signature
            samples[mode].append(fields)
    if 'llvmpipe' in device.lower() or 'lavapipe' in device.lower():
        print('Software Vulkan. Process CPU includes software GPU work.')
    for field in ('main_cpu_us', 'process_cpu_us', 'mean_us'):
        sdl, direct = (statistics.median(float(s[field]) for s in group) for group in samples.values())
        print(f'Median {field}  SDL {sdl:.2f}  Vulkan {direct:.2f}  change {(direct / sdl - 1):+.1%}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', type=Path, default=Path('build/play/g3_play'))
    parser.add_argument('--compare-present', action='store_true',
                        help='compare SDL readback and direct Vulkan in a native window')
    parser.add_argument('--previous-vulkan', type=Path, help='compare against Vulkan in an older g3_play build')
    parser.add_argument('--window-height', type=int, choices=(720, 1080, 1440, 2160),
                        help='initial 16:9 window for --compare-present or --play')
    parser.add_argument('--scale', type=int, default=1, choices=range(1, 17), metavar='1..16',
                        help='internal resolution multiplier (software uses nearest-neighbor output scaling)')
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
    if args.window_height and not (args.compare_present or args.play):
        parser.error('--window-height needs --compare-present or --play')
    if args.runs < 1:
        parser.error('--runs must be positive')
    if args.compare_present and (args.previous_vulkan or args.play or args.sync):
        parser.error('--compare-present is incompatible with --previous-vulkan, --play and --sync')
    with tempfile.TemporaryDirectory() as temp:
        movie = args.input
        player = args.player.resolve()
        if args.world_1_1:
            movie = Path(temp) / 'world.g3input'
            world_one(player, args.rom, movie)
        skip = args.skip if args.skip is not None else (4200 if args.world_1_1 else 0)
        common = ['--rom', args.rom, '--replay-input', movie, '--skip', str(skip), '--scale', str(args.scale)]
        if args.window_height:
            common += ['--window-height', str(args.window_height)]
        if args.timestamps:
            common.append('--timestamps')
        if args.sync:
            common.append('--sync')
        if args.frames is not None:
            common += ['--frames', str(args.frames)]
        if args.play:
            if skip <= 0:
                parser.error('--play needs --skip N or --world-1-1')
            if args.previous_vulkan:
                parser.error('--previous-vulkan is only valid for benchmarks')
            subprocess.run([player, *common, '--take-over'], check=True)
            return
        print('DS game runtime with the melonDS 1.1 core.')
        if args.compare_present:
            return compare_present(player, common, args.runs)
        common.append('--headless')
        if args.previous_vulkan:
            baseline = 'previous Vulkan'
            reference = (args.previous_vulkan.resolve(), 'vulkan')
        else:
            baseline = 'melonDS single-threaded software'
            reference = (player, 'software')
            if args.scale != 1:
                print('Only Vulkan renders 3D at higher resolution. Software upscales the native LCDs.')
        targets = {baseline: reference, 'Vulkan': (player, 'vulkan')}
        samples = {name: [] for name in targets}
        pixels = 256 * 192 * args.scale ** 2
        expected = None
        for n in range(args.runs):
            screens = {}
            for name in (reversed(targets) if n % 2 else targets):
                executable, mode = targets[name]
                print(f'Run {n+1}/{args.runs} {name}', flush=True)
                dump = Path(temp) / f'{n}-{name}.ppm'
                output = subprocess.check_output([executable, *common, '--renderer', mode, '--dump', dump], text=True)
                print(output, end='', flush=True)
                if 'llvmpipe' in output.lower() or 'lavapipe' in output.lower():
                    print('Software Vulkan detected. This run does not measure GPU performance.')
                fields = dict(token.split('=', 1) for token in output.strip().splitlines()[-1].split())
                info = next(line for line in output.splitlines() if line.startswith('device='))
                device, settings = info.rsplit(' scale=', 1)
                signature = fields['frames'], fields['ram'], settings
                if args.previous_vulkan:
                    signature += device, fields['vulkan_frames']
                if expected and signature != expected:
                    raise SystemExit('Device, CPU settings, frame counts or final main RAM diverged. Discarding the comparison.')
                expected = signature
                if mode == 'vulkan' and not int(fields['vulkan_frames']):
                    raise SystemExit('All frames used software fallback. No Vulkan result.')
                samples[name].append(float(fields['mean_us']))
                screens[name] = dump.read_bytes().split(b'\n', 3)[3]
                if len(screens[name]) != 6 * pixels:
                    raise SystemExit('Unexpected LCD size. Discarding the comparison.')
            if screens[baseline] != screens['Vulkan']:
                for index, lcd in enumerate(('top', 'bottom')):
                    size = pixels * 3
                    span = slice(index * size, (index + 1) * size)
                    a, b = screens[baseline][span], screens['Vulkan'][span]
                    changed = sum(a[i:i+3] != b[i:i+3] for i in range(0, size, 3))
                    mae = sum(abs(x - y) for x, y in zip(a, b)) / size
                    print(f'Final {lcd} LCD has {changed}/{pixels} pixels differing, mean RGB error {mae:.3f}/255')
                if args.previous_vulkan:
                    raise SystemExit('Vulkan output changed. Inspect the images before comparing performance.')
        ratio = statistics.median(samples[baseline]) / statistics.median(samples['Vulkan'])
        print(f'Vulkan throughput / {baseline} throughput = {ratio:.3f}x')


if __name__ == '__main__':
    main()
