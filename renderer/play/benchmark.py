#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Benchmark the DS graphics backends or run the standalone course with matching inputs."""
import argparse
from pathlib import Path
import statistics
import struct
import subprocess
import tempfile

COURSE_TICKS = {'run': 450, 'hill': 1017, 'damage': 1293, 'triple': 1293, 'pipe': 1932, 'finish': 2725, 'stars': 3116}


def course_inputs(course, route):
    # Active-low DS button masks from the same route function as the timed run.
    output = subprocess.check_output([course.resolve(), '--print-inputs', '--route', route], text=True)
    try:
        masks = [int(key) for key in output.split()]
    except ValueError:
        raise SystemExit('Invalid standalone controller sequence') from None
    if len(masks) != COURSE_TICKS[route] or any(key < 0 or key > 4095 for key in masks):
        raise SystemExit('Invalid standalone controller sequence')
    return masks


def world_one(player, rom, path, inputs=None):
    # Obtain a clean cartridge save from the same core, ignoring user progress.
    subprocess.run([player, '--rom', rom, '--fresh-save', '--renderer', 'software',
                    '--headless', '--frames', '1', '--record-input', path],
                   check=True, stdout=subprocess.DEVNULL)
    header = path.read_bytes()[:-4]
    if struct.unpack_from('<III', header) != (0x31493347, 0xD48F85B5, 8192):
        raise SystemExit('Preset requires the tested USA A2DE dump. Use --input for other versions.')
    keys = [0xfff] * 4200 + (inputs if inputs is not None else [0xfff] * 450)

    def press(frame, mask, duration):
        for i in range(frame, min(len(keys), frame + duration)):
            keys[i] &= ~mask

    press(440, 8, 6)   # Start
    press(570, 1, 6)   # main game
    press(700, 1, 6)   # file 1
    press(3800, 16, 70)  # move to the level
    press(3870, 1, 15)   # enter
    if inputs is None:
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


def compare_course(args, player, movie):
    """Report separate end-to-end costs over the same fixed input ticks."""
    route = args.native_route or 'run'
    ticks = str(COURSE_TICKS[route])
    print(f'World 1-1 {route}, headless, same {ticks} inputs. Workloads differ.')
    print('melonDS 1.1 uses the full DS simulation and both screens with single-threaded software graphics.')
    print('g3_course uses a partial C++ simulation and one Vulkan view. Repeatability is checked within each program.')
    if args.scale != 1:
        print('The software path scales completed screens. Only Vulkan rasterizes actors at the higher resolution.')
    samples = {'melonDS': [], 'g3_course': []}
    expected = {}
    common = ['--rom', args.rom, '--headless', '--frames', ticks, '--scale', str(args.scale)]
    for index in range(args.runs):
        for name in (reversed(samples) if index % 2 else samples):
            print(f'Run {index + 1}/{args.runs} {name}', flush=True)
            if name == 'melonDS':
                cmd = [player, '--renderer', 'software', '--replay-input', movie, '--skip', '4200']
            else:
                # Read the final native image once, after draining the measured queue.
                image = movie.parent / f'course-{index}.ppm'
                cmd = [args.native_course.resolve(), '--course', '1-1', '--play', '--route', route, '--dump', image]
                if args.native_gpu:
                    cmd.extend(['--gpu', args.native_gpu])
                if args.timestamps:
                    cmd.append('--timestamps')
            output = subprocess.check_output([*cmd, *common], text=True)
            print(output, end='', flush=True)
            info = next(line for line in output.splitlines() if line.startswith('device='))
            fields = dict(pair.split('=', 1) for pair in output.strip().splitlines()[-1].split())
            if fields['frames'] != ticks:
                raise SystemExit('Incomplete input sequence')
            if name == 'melonDS':
                if fields['software_frames'] != ticks or fields['skip'] != '4200':
                    raise SystemExit('Unexpected DS frame selection or renderer')
                signature = info, fields['ram'], fields['top'], fields['bottom']
            else:
                if not index and ('llvmpipe' in info.lower() or 'lavapipe' in info.lower()):
                    print('Software Vulkan. Process CPU includes software GPU workers.')
                state = tuple(fields[k] for k in ('player', 'coins', 'deaths', 'form', 'rendered_frames'))
                if route != 'run':
                    state += fields['stomps'], fields['star_mask'], fields['pipes']
                target = {
                    'run': ('958,467', '9', '1', 'small', ticks),
                    'hill': ('2047,480', '16', '0', 'super', ticks, '1', '1', '0'),
                    'damage': ('2372,481', '17', '0', 'small', ticks, '2', '1', '0'),
                    'triple': ('2372,481', '16', '0', 'super', ticks, '1', '1', '0'),
                    'pipe': ('3336,451', '26', '0', 'super', ticks, '2', '1', '2'),
                    'finish': ('4248,480', '29', '0', 'super', ticks, '2', '1', '2'),
                    'stars': ('4248,480', '32', '0', 'super', ticks, '5', '7', '2'),
                }[route]
                if route in ('finish', 'stars'):
                    bonus = '17600' if route == 'stars' else '18050'
                    goal = fields['cleared'], fields['goal_one_up'], fields['time_bonus']
                    if goal != ('1', '1', bonus):
                        raise SystemExit('Unexpected standalone castle result')
                if state != target:
                    raise SystemExit('Unexpected standalone World 1-1 result')
                pixels = image.read_bytes()
                header = f'P6\n{256 * args.scale} {192 * args.scale}\n255\n'.encode()
                if not pixels.startswith(header) or len(pixels) != len(header) + 256 * 192 * 3 * args.scale**2:
                    raise SystemExit('Invalid standalone capture')
                signature = info, state, pixels
            if expected.setdefault(name, signature) != signature:
                raise SystemExit(f'{name} device, state or pixels changed across runs. Discarding timings.')
            samples[name].append(fields)
    for metric in ('main_cpu_us', 'process_cpu_us', 'mean_us'):
        medians = [f'{name} {statistics.median(float(f[metric]) for f in group):.2f}'
                   for name, group in samples.items()]
        print(f'Median {metric} per tick  ' + '  '.join(medians))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', type=Path, default=Path('build/play/g3_play'))
    parser.add_argument('--compare-present', action='store_true',
                        help='compare SDL readback and direct Vulkan in a native window')
    parser.add_argument('--native-gpu', choices=('low-power', 'performance'),
                        help='prefer an integrated or discrete GPU for the standalone course')
    parser.add_argument('--native-route', choices=tuple(COURSE_TICKS),
                        help='replay a verified World 1-1 route, up to 3116 ticks through the castle')
    parser.add_argument('--native-course', type=Path, metavar='PATH',
                        help='run the standalone g3_course and melonDS software on the World 1-1 preset')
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
    if args.native_gpu and not args.native_course:
        parser.error('--native-gpu requires --native-course')
    if args.native_route and not args.native_course:
        parser.error('--native-route requires --native-course')
    if args.native_course and args.scale > 12:
        parser.error('--native-course supports scales from 1 to 12')
    if args.native_course and (not args.world_1_1 or args.play or args.compare_present or args.previous_vulkan
                               or args.sync or args.skip is not None or args.frames is not None):
        parser.error('--native-course needs the fixed --world-1-1 preset with no playback or timing overrides')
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
            # Keep the original 450-tick preset compatible with earlier binaries.
            inputs = course_inputs(args.native_course, args.native_route) if args.native_route else None
            world_one(player, args.rom, movie, inputs)
            if args.native_course:
                return compare_course(args, player, movie)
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
