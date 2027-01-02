#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Benchmark the DS graphics backends or run the standalone course with matching inputs."""
import argparse
import math
from pathlib import Path
import re
import statistics
import struct
import subprocess
import tempfile

COURSE_TICKS = {'run': 450, 'hill': 1017, 'damage': 1293, 'triple': 1293, 'pipe': 1932, 'finish': 2725, 'fire': 3040, 'stars': 3116,
                'relay': 6072, 'relay-secret': 6685, 'canopy': 7873, 'summit': 8445,
                'tower': 10176, 'ascent': 11226, 'vault': 11566, 'spire': 12985, 'duel': 14517, 'ridge': 16553,
                'sky': 19161, 'castle': 21149, 'castle-clear': 23384, 'hall': 1988, 'castle-stars': 3189, 'bridge': 4223,
                'walls': 4540, 'tower-passage': 5601, 'desert': 2357, 'desert-stars': 2381, 'dunes': 25741, 'cloud': 1896, 'cloud-run': 27637,
                'chute': 1007, 'chute-run': 28644, 'sewer': 2110, 'sewer-run': 29747, 'flood': 3424, 'flood-run': 31061,
                'drain': 5305, 'drain-secret': 4335, 'drain-run': 32942, 'oasis': 3382, 'oasis-run': 36324,
                'wheel-bonus': 5466, 'wheels': 4575, 'wheels-run': 40899, 'blocks': 2247, 'blocks-run': 43146, 'drift': 8756, 'drift-run': 51902,
                'iron': 1601, 'iron-run': 53503, 'barrage': 2279, 'barrage-run': 54181, 'tomb': 3638, 'tomb-run': 55540,
                'mummy': 5268, 'mummy-run': 57170,
                'shore': 600, 'shore-run': 57770, 'shoal': 1800, 'shoal-run': 58970, 'jets': 3000, 'jets-run': 60170,
                'coast': 4828, 'coast-run': 61998,
                'treetops': 740, 'treetops-run': 62738,
                'skyway': 2899, 'skyway-secret': 2751, 'skyway-run': 64897,
                'fence': 600, 'fence-run': 65497, 'dodge': 700, 'dodge-run': 65597, 'doorway': 1600, 'doorway-run': 66497,
                'loft': 2240, 'loft-run': 67137, 'tower3': 3957, 'tower3-run': 68854,
                'reef': 600, 'reef-run': 69454,
                'coral': 1760, 'coral-run': 70614,
                'surge': 2304, 'surge-run': 71158,
                'lagoon': 4767, 'lagoon-run': 73621,
                'foyer': 408, 'foyer-run': 74029, 'stairs': 1047, 'stairs-run': 74668, 'parlor': 2080, 'parlor-run': 75701, 'pumpkin': 3300, 'pumpkin-run': 76921,
                'gallery': 4300, 'gallery-run': 77921,
                'stairwell': 5900, 'stairwell-run': 79521,
                'haunt': 7426, 'haunt-run': 81047,
                'shortcut': 6512, 'shortcut-run': 80133}
# Full replay (if one exists), preceding replay and starting course for isolated segments.
ISOLATED = {'hall': ('castle', 'sky', '1-8'), 'castle-stars': (None, 'sky', '1-8'),
            'bridge': ('castle-clear', 'sky', '1-8'),
            'chute': ('chute-run', 'cloud-run', '2-3'),
            'drain-secret': (None, 'cloud-run', '2-3'),
            'drain': ('drain-run', 'cloud-run', '2-3'),
            'shore': ('shore-run', 'mummy-run', '3-1'),
            'fence': ('fence-run', 'skyway-run', '3-8'),
            'dodge': ('dodge-run', 'skyway-run', '3-8'),
            'doorway': ('doorway-run', 'skyway-run', '3-8'),
            'loft': ('loft-run', 'skyway-run', '3-8'),
            'reef': ('reef-run', 'tower3-run', '3-3'),
            'coral': ('coral-run', 'tower3-run', '3-3'),
            'surge': ('surge-run', 'tower3-run', '3-3'),
            'lagoon': ('lagoon-run', 'tower3-run', '3-3'),
            'foyer': ('foyer-run', 'lagoon-run', '3-7'),
            'stairs': ('stairs-run', 'lagoon-run', '3-7'),
            'parlor': ('parlor-run', 'lagoon-run', '3-7'),
            'pumpkin': ('pumpkin-run', 'lagoon-run', '3-7'),
            'gallery': ('gallery-run', 'lagoon-run', '3-7'),
            'stairwell': ('stairwell-run', 'lagoon-run', '3-7'),
            'haunt': ('haunt-run', 'lagoon-run', '3-7'),
            'shortcut': ('shortcut-run', 'lagoon-run', '3-7'),
            'tower3': ('tower3-run', 'skyway-run', '3-8'),
            'skyway': ('skyway-run', 'coast-run', '3-2'),
            'skyway-secret': (None, 'coast-run', '3-2'),
            'treetops': ('treetops-run', 'coast-run', '3-2'),
            'coast': ('coast-run', 'mummy-run', '3-1'),
            'jets': ('jets-run', 'mummy-run', '3-1'),
            'shoal': ('shoal-run', 'mummy-run', '3-1'),
            'mummy': ('mummy-run', 'drift-run', '2-9'),
            'tomb': ('tomb-run', 'drift-run', '2-9'),
            'barrage': ('barrage-run', 'drift-run', '2-9'),
            'iron': ('iron-run', 'drift-run', '2-9'),
            'drift': ('drift-run', 'blocks-run', '2-6'),
            'blocks': ('blocks-run', 'wheels-run', '2-5'),
            'wheel-bonus': (None, 'oasis-run', '2-8'),
            'wheels': ('wheels-run', 'oasis-run', '2-8'),
            'oasis': ('oasis-run', 'drain-run', '2-4'),
            'flood': ('flood-run', 'cloud-run', '2-3'),
            'sewer': ('sewer-run', 'cloud-run', '2-3'),
            'cloud': ('cloud-run', 'dunes', '2-2'),
            'desert': ('dunes', 'castle-clear', '2-1'),
            'desert-stars': (None, 'castle-clear', '2-1'),
            'tower-passage': (None, 'summit', '1-7'),
            'walls': ('spire', 'summit', '1-7')}
# Native tick and number of intervening DS world-map ticks at each exit.
HANDOFFS = ((COURSE_TICKS['stars'], 990), (COURSE_TICKS['relay'], 989),
            (COURSE_TICKS['summit'], 1033), (COURSE_TICKS['duel'], 1526), (COURSE_TICKS['ridge'], 1106),
            (COURSE_TICKS['sky'], 1224), (COURSE_TICKS['castle-clear'], 1659), (COURSE_TICKS['dunes'], 880),
            (COURSE_TICKS['cloud-run'], 898), (COURSE_TICKS['drain-run'], 907), (COURSE_TICKS['oasis-run'], 946),
            (COURSE_TICKS['wheels-run'], 1497), (COURSE_TICKS['blocks-run'], 1139),
            (COURSE_TICKS['drift-run'], 1183), (COURSE_TICKS['mummy-run'], 1948),
            (COURSE_TICKS['coast-run'], 995), (COURSE_TICKS['skyway-run'], 1000),
            (COURSE_TICKS['tower3-run'], 1626), (COURSE_TICKS['lagoon-run'], 952))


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


def course_handoffs(route):
    # An isolated detour can last longer than the normal clear. Never
    # inject the next map's controls into its final room or boss fight.
    if route in ISOLATED:
        prefix = COURSE_TICKS[ISOLATED[route][1]]
        return tuple(pair for pair in HANDOFFS if pair[0] <= prefix)
    return HANDOFFS[:1] if route == 'relay-secret' else HANDOFFS


def relay_movie(inputs, handoffs=HANDOFFS):
    # Insert map controls back to front so offsets stay in native ticks.
    movie = inputs.copy()
    for tick, length in reversed(handoffs):
        if len(inputs) <= tick:
            continue
        bridge = [4095] * length
        if tick == COURSE_TICKS['tower3-run']:
            # Decline the save prompt and cross the bridge to World 3-3.
            bridge[1000:1015] = [4095 ^ 16] * 15
            bridge[1020:1025] = [4095 ^ 1] * 5
            bridge[1125:1301] = [4095 ^ 16] * 176
            bridge[1301:1305] = [4095 ^ 17] * 4
        elif tick in (COURSE_TICKS['coast-run'], COURSE_TICKS['skyway-run'], COURSE_TICKS['lagoon-run']):
            # Walk right to 3-2, the Tower or the Ghost House. The first
            # Ghost House input moves the player before the clock starts.
            offset = int(tick == COURSE_TICKS['skyway-run'])
            bridge[427 + offset:840 + offset] = [4095 ^ 16] * 413
            for start in range(625 + offset, 836 + offset, 42):
                for i in range(start, start + 5):
                    bridge[i] ^= 1
        elif tick == COURSE_TICKS['mummy-run']:
            # Save after the boss, walk right to the junction and then
            # up to 3-1. Player input resumes on DS frame 79296.
            for i in range(1552):
                bridge[i] ^= int(i % 36 < 7) | (16 if i >= 1296 else 0)
            for i in range(310):
                bridge[1552 + i] ^= 64 | int(i % 36 < 7)
        elif tick == COURSE_TICKS['drift-run']:
            # The first castle input takes effect at frame 72079.
            bridge[560:800] = [4079] * 240
            for start in range(812, 981, 42):
                bridge[start:start + 6] = [4094] * 6
            bridge[-1] = 2031
        elif tick == COURSE_TICKS['blocks-run']:
            # Cross the map to 2-6, confirm entry and release Right before control returns.
            bridge[509:947] = [4079] * 438
            for start in range(815, 935, 42):
                for i in range(start, start + 6):
                    bridge[i] ^= 1
        elif tick == COURSE_TICKS['wheels-run']:
            # Confirm the post-tower prompts, walk to 2-5 and enter.
            # On a clean USA boot the first controllable frame is 58754.
            bridge[958:1250] = [4079] * 292
            for start in (*range(275, 938, 42), *range(1170, 1338, 42)):
                for i in range(start, start + 6):
                    bridge[i] ^= 1
            bridge[-2:] = [2031, 2031]
        elif tick in (COURSE_TICKS['drain-run'], COURSE_TICKS['oasis-run']):
            # Both paths walk right. Resume Right + Y on the last locked
            # frame. The tower allows movement at frame 52682 on a fresh save.
            bridge[395:640] = [4095 ^ 16] * 245
            for start in range(570, 870, 48):
                for i in range(start, start + 6):
                    bridge[i] ^= 1
            bridge[-1] = 2031
        elif tick == COURSE_TICKS['cloud-run']:
            # The first playable tick after the walk to 2-3 is DS frame 42142.
            bridge[410:650] = [4095 ^ 16] * 240
            bridge[-1] = 4095 ^ 16 ^ 2048  # Right + Run during the last locked frame
            for start in range(576, 769, 48):
                for i in range(start, start + 6):
                    bridge[i] ^= 1
        elif tick == COURSE_TICKS['dunes']:
            # After the 2-1 exit, walk right and confirm on the map.
            # The first controllable tick of 2-2 is DS frame 39348.
            bridge[460:620] = [4095 ^ 16] * 160
            for start in range(550, 751, 50):
                for i in range(start, start + 6):
                    bridge[i] ^= 1
        elif tick == COURSE_TICKS['castle-clear']:
            # Advance through the castle exit and the next world's map.
            # A clean boot releases control at DS frame 36111.
            for i in range(1550):
                if i % 36 < 7:
                    bridge[i] ^= 1
                if i >= 1296:
                    bridge[i] ^= 16
        elif tick == COURSE_TICKS['sky']:
            # Move right from 1-5 to the castle and enter after the map scroll.
            bridge[442:522] = [4095 ^ 16] * 80
            bridge[552:558] = [4095 ^ 1] * 6
            bridge[848:858] = [4095 ^ 1] * 10
        elif tick == COURSE_TICKS['ridge']:
            # Right to the junction, Up to 1-5, then enter the course.
            bridge[504:604] = [4095 ^ 16] * 100
            bridge[652:757] = [4095 ^ 64] * 105
            bridge[779:787] = [4095 ^ 1] * 8
        elif tick == COURSE_TICKS['duel']:
            # Decline the tower save prompt, then move to World 1-4.
            bridge[910:918] = [4095 ^ 16] * 8
            bridge[930:936] = [4095 ^ 1] * 6
            bridge[1016:1140] = [4095 ^ 16] * 124
            bridge[1198:1206] = [4095 ^ 1] * 8
        else:
            for i in range(504, 604):
                bridge[i] ^= 16  # Right
            for start in range(660, length, 64):
                for i in range(start, min(length, start + 6)):
                    bridge[i] ^= 1  # A
        movie[tick:tick] = bridge
    return movie


def course_movie(course, route):
    inputs = course_inputs(course, route)
    if route in ISOLATED:
        # A clean DS save must traverse the earlier levels. Verify the
        # isolated replay against its full route before seeking.
        parent, prefix, _ = ISOLATED[route]
        if parent is None:
            # Alternate route from the same entrance, with no combined replay.
            # The prefix can include display holds before this course.
            inputs = course_inputs(course, prefix) + inputs
        else:
            full = course_inputs(course, parent)
            if full[COURSE_TICKS[prefix]:] != inputs:
                raise SystemExit(f'Standalone {route} inputs differ from the {parent} replay')
            inputs = full
    movie = relay_movie(inputs, course_handoffs(route))
    # Keep holding the previous input during display-only frames.
    # Use the same boundaries to select the timed intervals below.
    holds = display_holds(route)
    for tick, count in holds:
        if tick < len(inputs):
            index = ds_start(tick, holds) - 4200 - count
            movie[index:index] = [movie[index - 1]] * count
    return movie


# Native tick following the hold and the number of extra DS frames.
# From a fresh boot the castle drop and the return to the beach each
# repeat one frame. Room loads at the 3-1 pipe, World 3 Tower arena
# and 3-3 pipe also repeat frames. Restoring a DS state can change
# the duration of each transition.
DISPLAY_HOLDS = ((COURSE_TICKS['drift-run'] + 3493, 1),
                 (COURSE_TICKS['mummy-run'] + 219, 2),
                 (COURSE_TICKS['mummy-run'] + 4147, 1),
                 (COURSE_TICKS['skyway-run'] + 2753, 2),
                 (COURSE_TICKS['tower3-run'] + 268, 2))


def display_holds(route):
    # On a fresh A2DE boot the bonus path repeats two display frames
    # at the rail room exit and one before the boss intro drop.
    # The normal Tower route has neither delay.
    if route == 'wheel-bonus':
        start = COURSE_TICKS[ISOLATED[route][1]]
        return tuple(h for h in DISPLAY_HOLDS if h[0] <= start) + ((start + 3639, 2), (start + 4437, 1))
    return DISPLAY_HOLDS


def ds_start(tick, holds=DISPLAY_HOLDS):
    return (4200 + tick + sum(n for at, n in HANDOFFS if at <= tick)
            + sum(n for at, n in holds if at <= tick))


def gameplay_segments(route):
    holds = display_holds(route)
    for skip, length in course_segments(route):
        for tick, count in holds:
            resume = ds_start(tick, holds)
            before = resume - count - skip
            if 0 < before < length:
                yield skip, before
                skip = resume
                length -= before
        yield skip, length


def course_segments(route):
    if route in ISOLATED:
        # Enter after the complete prefix and its last map transition.
        prefix_ticks = COURSE_TICKS[ISOLATED[route][1]]
        yield ds_start(prefix_ticks), COURSE_TICKS[route]
        return
    start = 0
    for tick, _ in course_handoffs(route):
        if tick >= COURSE_TICKS[route]:
            break
        yield ds_start(start), tick - start
        start = tick
    yield ds_start(start), COURSE_TICKS[route] - start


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


def drawable(output):
    match = re.search(r'(?:^|\s)drawable=([1-9]\d*x[1-9]\d*)(?:\s|$)', output)
    if not match:
        raise SystemExit('Missing window dimensions')
    return match[1]


def ds_reports(player, movie, common, route, window):
    # A headless replay runs all measured sections in one boot. Paced
    # windows still seek separately so each section starts a new deadline.
    segments = list(gameplay_segments(route))
    jobs = [[segment] for segment in segments] if window else [segments]
    for sections in jobs:
        cmd = [player, '--renderer', 'software', '--replay-input', movie]
        if len(sections) > 1:
            for skip, length in sections:
                cmd.extend(['--segment', str(skip), str(length)])
        else:
            skip, length = sections[0]
            cmd.extend(['--skip', str(skip), '--frames', str(length)])
        if window:
            cmd.extend(['--mode', 'main', '--mute', '--fast-seek'])
        output = subprocess.check_output([*cmd, *common], text=True)
        print(output, end='', flush=True)
        info = next(line for line in output.splitlines() if line.startswith('device='))
        lines = [line for line in output.splitlines() if line.startswith('main_cpu_us=')]
        if len(lines) != len(sections):
            raise SystemExit('Unexpected number of DS measurements')
        for (skip, length), line in zip(sections, lines):
            yield skip, length, output, info, dict(pair.split('=', 1) for pair in line.split())


def measure_ds(player, movie, common, route, window):
    signatures = []
    size = None
    totals = dict.fromkeys(('main_cpu_us', 'process_cpu_us', 'mean_us'), 0.)
    for skip, length, output, info, fields in ds_reports(player, movie, common, route, window):
        if (fields['software_frames'] != str(length) or fields['frames'] != str(length)
                or fields['skip'] != str(skip)):
            raise SystemExit('Unexpected DS frame selection or renderer')
        display = None
        if window:
            current = drawable(output)
            if size and size != current:
                raise SystemExit('DS window changed between course segments')
            size = current
            driver = next((s for s in output.splitlines() if s.startswith('sdl_driver=')), None)
            if (not driver or 'present=sdl readback=1' not in output.splitlines()
                    or not 0 <= int(fields.get('lower_frames', -1)) <= length or 'paced_us' not in fields):
                raise SystemExit('Expected paced playback of the main DS engine with SDL presentation')
            display = driver, fields['lower_frames']
        signatures.append((info, fields['ram'], fields['top'], fields['bottom'], display))
        for key in totals:
            # DS mean_us stops before the pacing sleep. Only paced_us
            # covers the same interval as the windowed standalone mean.
            source = 'paced_us' if window and key == 'mean_us' else key
            totals[key] += float(fields[source]) * length
    return signatures, {k: v / COURSE_TICKS[route] for k, v in totals.items()}, size


def compare_course(args, player, movie):
    """Report separate end-to-end costs over the same fixed input ticks."""
    route = args.native_route or 'run'
    ticks = str(COURSE_TICKS[route])
    levels = {'relay': 'World 1-1 and 1-2', 'relay-secret': 'World 1-1 to the 1-2 secret flag', 'canopy': 'World 1-1 through 1-3',
              'summit': 'World 1-1 through 1-3 (high route)', 'tower': 'World 1-1 to the first tower Star Coin',
              'ridge': 'World 1-1 through the World 1-4 flagpole',
              'sky': 'World 1-1 through the World 1-5 flagpole',
              'castle': 'World 1-1 to the first castle boss door',
              'castle-clear': 'World 1-1 through the first castle exit',
              'hall': 'First castle hall to the boss door',
              'desert': 'World 2-1 through the flagpole exit',
              'desert-stars': 'World 2-1 with all three Star Coins',
              'dunes': 'World 1-1 through World 2-1',
              'drain-secret': 'World 2-3 through the upper sewer and secret flag',
              'drain': 'World 2-3 through the flagpole exit',
              'drain-run': 'World 1-1 through World 2-3',
              'fence': 'World 3 Tower to the first rotating net',
              'fence-run': 'World 1-1 through the first rotating net in World 3 Tower',
              'dodge': 'World 3 Tower past the red climbing Koopa',
              'dodge-run': 'World 1-1 past the red climbing Koopa in World 3 Tower',
              'doorway': 'World 3 Tower through the left door to the second room',
              'doorway-run': 'World 1-1 to the second room in World 3 Tower',
              'loft': 'World 3 Tower past the vertical climbers to the third room',
              'loft-run': 'World 1-1 to the third room in World 3 Tower',
              'reef': 'World 3-3 through the first underwater sign',
              'reef-run': 'World 1-1 through the first swim in World 3-3',
              'coral': 'World 3-3 through the first Star Coin',
              'surge': 'World 3-3 through the upper currents',
              'lagoon': 'World 3-3 through the beach flag',
              'foyer': 'World 3 Ghost House entrance and timed switch',
              'stairs': 'World 3 Ghost House staircase, slide and first door',
              'parlor': 'World 3 Ghost House side room and mushroom pickup',
              'pumpkin': 'World 3 Ghost House pumpkin rebounds and Star Coin',
              'gallery': 'World 3 Ghost House lift and second Star Coin',
              'stairwell': 'World 3 Ghost House timed door and stairwell',
              'haunt': 'World 3 Ghost House normal exit and flagpole 1-Up',
              'shortcut': 'World 3 Ghost House secret exit and red flagpole',
              'coral-run': 'World 1-1 through the first Star Coin in World 3-3',
              'surge-run': 'World 1-1 through the upper currents in World 3-3',
              'lagoon-run': 'World 1-1 through the World 3-3 clear',
              'foyer-run': 'World 1-1 to the first World 3 Ghost House switch',
              'stairs-run': 'World 1-1 to the first World 3 Ghost House door',
              'parlor-run': 'World 1-1 through the Ghost House side room and back',
              'pumpkin-run': 'World 1-1 through the first Ghost House Star Coin and back',
              'gallery-run': 'World 1-1 through the second Ghost House Star Coin',
              'stairwell-run': 'World 1-1 through the Ghost House timed door',
              'haunt-run': 'World 1-1 through the Ghost House normal exit',
              'shortcut-run': 'World 1-1 through the Ghost House secret exit',
              'tower3': 'World 3 Tower through all three doors and the boss fight',
              'tower3-run': 'World 1-1 through the World 3 Tower clear',
              'skyway': 'World 3-2 through the flagpole',
              'skyway-secret': 'World 3-2 through the ceiling pipe and secret flag',
              'skyway-run': 'World 1-1 through the World 3-2 flagpole',
              'treetops': 'World 3-2 to the checkpoint',
              'treetops-run': 'World 1-1 through the World 3-2 checkpoint',
              'coast': 'World 3-1 through the flagpole',
              'coast-run': 'World 1-1 through the World 3-1 flagpole',
              'jets': 'World 3-1 swim through the pipe currents',
              'shoal': 'World 3-1 fish schools through the underwater checkpoint',
              'jets-run': 'World 1-1 through the World 3-1 pipe currents',
              'shoal-run': 'World 1-1 through the World 3-1 underwater checkpoint',
              'shore': 'World 3-1 beach pipe and first underwater swim',
              'shore-run': 'World 1-1 through the opening swim in World 3-1',
              'mummy': 'World 2 castle through Mummipokey and the key exit',
              'mummy-run': 'World 1-1 through the World 2 castle clear',
              'tomb': 'World 2 castle through the second door and corridor',
              'tomb-run': 'World 1-1 to the World 2 boss corridor',
              'barrage': 'World 2 castle through the first sand switch',
              'barrage-run': 'World 1-1 to the World 2 castle sand switch',
              'iron': 'World 2 castle to the checkpoint in the second room',
              'iron-run': 'World 1-1 to the World 2 castle checkpoint',
              'drift': 'World 2-6 through the moving lifts and bellows pipe',
              'drift-run': 'World 1-1 through World 2-6',
              'blocks': 'World 2-5 through the upper pipe and flag',
              'blocks-run': 'World 1-1 through World 2-5',
              'wheel-bonus': 'World 2 tower via the rail frames and second Star Coin',
              'wheels': 'World 2 tower through the boss exit',
              'wheels-run': 'World 1-1 through the World 2 tower',
              'oasis': 'World 2-4 through the flagpole exit',
              'oasis-run': 'World 1-1 through World 2-4',
              'flood': 'World 2-3 through the flooded passage',
              'sewer': 'World 2-3 through the checkpoint',
              'flood-run': 'World 1-1 through the flooded passage in World 2-3',
              'sewer-run': 'World 1-1 through the checkpoint in World 2-3',
              'chute': 'World 2-3 through the first one-way gate',
              'chute-run': 'World 1-1 through the first gate of World 2-3',
              'cloud': 'World 2-2 through the flagpole exit',
              'cloud-run': 'World 1-1 through World 2-2',
              'bridge': 'First castle through the bridge switch and exit',
              'castle-stars': 'First castle via all three Star Coins to the boss door',
              'duel': 'World 1-1 through the first tower fight',
              'spire': 'World 1-1 to the first tower boss door',
              'tower-passage': 'First tower via the hidden passage and ceiling pipe',
              'walls': 'First tower entrance to the boss door',
              'vault': 'World 1-1 through both tower doors',
              'ascent': 'World 1-1 past the tower checkpoint'}.get(route, 'World 1-1')
    window = args.window_height
    mode = f'paced {window}p window' if window else 'headless'
    print(f'{levels} ({route}), {mode}, same {ticks} inputs. Workloads differ.')
    excluded = sum(length for tick, length in course_handoffs(route) if tick < int(ticks))
    if route in ISOLATED:
        skip, _ = next(gameplay_segments(route))
        print(f'DS timing excludes the first {skip} frames. The standalone route starts with fresh counters.')
    elif excluded:
        print(f'DS timings weight gameplay segments by length and exclude {excluded} map ticks.')
    if route == 'wheel-bonus':
        print('DS timings exclude two display frames at the bonus door and one before the boss drop.')
    if route.startswith(('tomb', 'mummy')) or route in ('shore-run', 'shoal-run', 'jets-run', 'coast-run', 'treetops-run', 'skyway-run', 'fence-run', 'dodge-run', 'doorway-run', 'loft-run', 'tower3-run', 'reef-run', 'coral-run', 'surge-run', 'lagoon-run', 'foyer-run', 'stairs-run'):
        print('DS timings exclude the repeated display frame after the castle drop.')
    if route in ('treetops-run', 'skyway-run', 'fence-run', 'dodge-run', 'doorway-run', 'loft-run', 'tower3-run', 'reef-run', 'coral-run', 'surge-run', 'lagoon-run', 'foyer-run', 'stairs-run', 'parlor-run', 'pumpkin-run', 'gallery-run', 'stairwell-run', 'haunt-run', 'shortcut-run') or route.split('-')[0] in ('shore', 'shoal', 'jets', 'coast'):
        print('DS timings exclude two extra display frames during the beach pipe transition.')
    if route in ('treetops-run', 'skyway-run', 'fence-run', 'dodge-run', 'doorway-run', 'loft-run', 'tower3-run', 'reef-run', 'coral-run', 'surge-run', 'lagoon-run', 'foyer-run', 'stairs-run') or route.startswith('coast'):
        print('DS timings exclude one extra display frame on the return to the beach.')
    if route in ('tower3', 'tower3-run', 'reef-run', 'coral-run', 'surge-run', 'lagoon-run', 'foyer-run', 'stairs-run', 'parlor-run', 'pumpkin-run', 'gallery-run', 'stairwell-run', 'haunt-run', 'shortcut-run'):
        print('DS timings exclude two extra display frames at the World 3 Tower arena door.')
    if route in ('reef', 'reef-run', 'coral', 'coral-run', 'surge', 'surge-run', 'lagoon', 'lagoon-run', 'foyer-run', 'stairs-run', 'parlor-run', 'pumpkin-run', 'gallery-run', 'stairwell-run', 'haunt-run', 'shortcut-run'):
        print('DS timings exclude 2 extra display frames at the World 3-3 pipe.')
    print('melonDS 1.1 uses the full DS simulation and both screens with single-threaded software graphics.')
    print('g3_course uses a partial C++ simulation and one Vulkan view. Repeatability is checked within each program.')
    if window:
        print('Both display one 4:3 view. SDL follows engine A. Elapsed time includes frame pacing.')
    if args.scale != 1:
        print('The software path scales completed screens. Only Vulkan rasterizes actors at the higher resolution.')
    samples = {'melonDS': [], 'g3_course': []}
    expected = {}
    common = ['--rom', args.rom, '--scale', str(args.scale)]
    common += ['--window-height', str(window)] if window else ['--headless']
    for index in range(args.runs):
        for name in (reversed(samples) if index % 2 else samples):
            print(f'Run {index + 1}/{args.runs} {name}', flush=True)
            if name == 'melonDS':
                signature, fields, size = measure_ds(player, movie, common, route, window)
            else:
                # Read the final native image once, after draining the measured queue.
                image = movie.parent / f'course-{index}.ppm'
                start = ISOLATED[route][2] if route in ISOLATED else '1-1'
                cmd = [args.native_course.resolve(), '--course', start, '--play', '--route', route, '--dump', image]
                if args.native_gpu:
                    cmd.extend(['--gpu', args.native_gpu])
                if args.native_actor_clears:
                    cmd.extend(['--actor-clears', args.native_actor_clears])
                if args.timestamps:
                    cmd.append('--timestamps')
                output = subprocess.check_output([*cmd, '--frames', ticks, *common], text=True)
                print(output, end='', flush=True)
                info = next(line for line in output.splitlines() if line.startswith('device='))
                fields = dict(pair.split('=', 1) for pair in output.strip().splitlines()[-1].split())
                if fields['frames'] != ticks:
                    raise SystemExit('Incomplete input sequence')
                if args.native_actor_clears:
                    passes = int(fields.get('actor_passes', 0))
                    retained = args.native_actor_clears in ('retained', 'retained-rectangles')
                    rectangles = args.native_actor_clears in ('rectangles', 'retained-rectangles')
                    spans = {'rows': '1', 'spans': '4'}.get(args.native_actor_clears, '0')
                    rows = passes if rectangles or spans != '0' else 0
                    reported = fields.get('clear_spans_per_row')
                    if (passes <= 0 or fields.get('row_clears') != str(rows)
                            or fields.get('actor_retention', '0') != str(int(retained))
                            or ((reported is not None or spans == '4' or rectangles) and reported != spans)
                            or (rectangles and not passes <= int(fields.get('clear_instances', 0)) <= 384 * passes)):
                        raise SystemExit('Standalone player did not use the requested actor clears')
                if not index and ('llvmpipe' in info.lower() or 'lavapipe' in info.lower()):
                    print('Software Vulkan. Process CPU includes software GPU workers.')
                size = drawable(info) if window else None
                rendered = int(fields['rendered_frames'])
                if window:
                    if not 0 < rendered <= int(ticks) or rendered != int(fields.get('batched_presents', -1)):
                        raise SystemExit('Incomplete standalone window presentation')
                elif rendered != int(ticks):
                    raise SystemExit('Incomplete headless rendering')
                state = tuple(fields[k] for k in ('player', 'coins', 'deaths', 'form'))
                if route != 'run':
                    state += fields['stomps'], fields['star_mask'], fields['pipes']
                # Door counts and exit views are checked separately below.
                # The Ghost House routes keep four stomps after the pumpkin room.
                target = {
                    'run': ('958,467', '9', '1', 'small'),
                    'hill': ('2047,480', '16', '0', 'super', '1', '1', '0'),
                    'damage': ('2372,481', '17', '0', 'small', '2', '1', '0'),
                    'triple': ('2372,481', '16', '0', 'super', '1', '1', '0'),
                    'pipe': ('3336,451', '26', '0', 'super', '2', '1', '2'),
                    'finish': ('4248,480', '29', '0', 'super', '2', '1', '2'),
                    'fire': ('4248,480', '29', '0', 'fire', '2', '0', '2'),
                    'stars': ('4248,480', '32', '0', 'super', '5', '7', '2'),
                    'relay-secret': ('1560,240', '49', '0', 'small', '0', '5', '1'),
                    'relay': ('744,240', '54', '0', 'small', '0', '1', '1'),
                    'canopy': ('4200,992', '64', '0', 'small', '1', '0', '0'),
                    'ridge': ('3816,480', '27', '0', 'small', '2', '0', '0'),
                    'sky': ('6376,752', '41', '0', 'small', '4', '3', '0'),
                    'castle': ('4280,432', '57', '0', 'small', '2', '2', '0'),
                    'hall': ('4280,432', '16', '0', 'small', '2', '2', '0'),
                    'castle-clear': ('1288,464', '57', '0', 'small', '2', '2', '0'),
                    'desert-stars': ('1016,496', '21', '0', 'small', '0', '7', '1'),
                    'desert': ('1016,496', '24', '0', 'small', '0', '1', '1'),
                    'fence': ('1360,2248', '0', '0', 'small', '0', '0', '0'),
                    'dodge': ('1382,2088', '0', '0', 'small', '0', '0', '0'),
                    'doorway': ('49,1864', '0', '0', 'small', '0', '0', '0'),
                    'loft': ('1064,1120', '0', '0', 'small', '0', '0', '0'),
                    'reef': ('298,170', '1', '0', 'small', '0', '0', '1'),
                    'reef-run': ('298,170', '94', '0', 'small', '0', '0', '1'),
                    'coral': ('1224,496', '4', '0', 'small', '0', '1', '1'),
                    'surge': ('1712,34', '7', '0', 'small', '0', '1', '1'),
                    'lagoon': ('760,224', '16', '0', 'small', '0', '1', '2'),
                    'foyer': ('412,1216', '0', '0', 'small', '0', '0', '0'),
                    'stairs': ('1425,1200', '10', '0', 'small', '0', '0', '0'),
                    'parlor': ('1814,1264', '10', '0', 'super', '0', '0', '0'),
                    'pumpkin': ('1920,1264', '18', '0', 'super', '4', '1', '0'),
                    'gallery': ('1608,960', '18', '0', 'super', '4', '3', '0'),
                    'stairwell': ('216,960', '18', '0', 'super', '4', '3', '0'),
                    'haunt': ('1672,208', '18', '0', 'super', '4', '3', '0'),
                    'shortcut': ('744,224', '18', '0', 'super', '4', '3', '0'),
                    'coral-run': ('1224,496', '97', '0', 'small', '0', '1', '1'),
                    'surge-run': ('1712,34', '0', '0', 'small', '0', '1', '1'),
                    'lagoon-run': ('760,224', '9', '0', 'small', '0', '1', '2'),
                    'foyer-run': ('412,1216', '9', '0', 'small', '0', '0', '0'),
                    'stairs-run': ('1425,1200', '19', '0', 'small', '0', '0', '0'),
                    'parlor-run': ('1814,1264', '19', '0', 'super', '0', '0', '0'),
                    'pumpkin-run': ('1920,1264', '27', '0', 'super', '4', '1', '0'),
                    'gallery-run': ('1608,960', '27', '0', 'super', '4', '3', '0'),
                    'stairwell-run': ('216,960', '27', '0', 'super', '4', '3', '0'),
                    'haunt-run': ('1672,208', '27', '0', 'super', '4', '3', '0'),
                    'shortcut-run': ('744,224', '27', '0', 'super', '4', '3', '0'),
                    'tower3': ('385,448', '0', '0', 'small', '2', '0', '0'),
                    'fence-run': ('1360,2248', '93', '0', 'small', '0', '0', '0'),
                    'dodge-run': ('1382,2088', '93', '0', 'small', '0', '0', '0'),
                    'doorway-run': ('49,1864', '93', '0', 'small', '0', '0', '0'),
                    'loft-run': ('1064,1120', '93', '0', 'small', '0', '0', '0'),
                    'tower3-run': ('385,448', '93', '0', 'small', '2', '0', '0'),
                    'skyway-secret': ('5096,1248', '7', '0', 'small', '2', '2', '2'),
                    'skyway': ('5320,480', '11', '0', 'small', '2', '2', '0'),
                    'skyway-run': ('5320,480', '93', '0', 'small', '2', '2', '0'),
                    'treetops': ('1892,480', '3', '0', 'small', '1', '0', '0'),
                    'treetops-run': ('1892,480', '85', '0', 'small', '1', '0', '0'),
                    'coast': ('488,224', '4', '0', 'small', '0', '0', '2'),
                    'coast-run': ('488,224', '82', '0', 'small', '0', '0', '2'),
                    'jets': ('2632,490', '2', '0', 'small', '0', '0', '1'),
                    'shoal': ('1320,392', '1', '0', 'small', '0', '0', '1'),
                    'jets-run': ('2632,490', '80', '0', 'small', '0', '0', '1'),
                    'shoal-run': ('1320,392', '79', '0', 'small', '0', '0', '1'),
                    'shore': ('328,440', '0', '0', 'small', '0', '0', '1'),
                    'shore-run': ('328,440', '78', '0', 'small', '0', '0', '1'),
                    'mummy': ('1012,464', '17', '0', 'small', '2', '0', '0'),
                    'mummy-run': ('1012,464', '78', '0', 'small', '2', '0', '0'),
                    'tomb': ('599,464', '17', '0', 'small', '1', '0', '0'),
                    'tomb-run': ('599,464', '78', '0', 'small', '1', '0', '0'),
                    'barrage': ('954,409', '14', '0', 'small', '1', '0', '0'),
                    'barrage-run': ('954,409', '75', '0', 'small', '1', '0', '0'),
                    'iron': ('64,384', '14', '0', 'small', '0', '0', '0'),
                    'iron-run': ('64,384', '75', '0', 'small', '0', '0', '0'),
                    'drift': ('1768,496', '13', '0', 'small', '0', '0', '2'),
                    'drift-run': ('1768,496', '61', '0', 'small', '0', '0', '2'),
                    'blocks': ('1256,480', '17', '0', 'small', '0', '0', '1'),
                    'blocks-run': ('1256,480', '48', '0', 'small', '0', '0', '1'),
                    'wheel-bonus': ('353,448', '20', '0', 'small', '3', '2', '1'),
                    'wheels': ('353,448', '23', '0', 'small', '2', '0', '2'),
                    'wheels-run': ('353,448', '31', '0', 'small', '2', '0', '2'),
                    'oasis': ('4696,480', '2', '0', 'small', '5', '0', '0'),
                    'oasis-run': ('4696,480', '8', '0', 'small', '5', '0', '0'),
                    'drain-secret': ('1672,240', '22', '0', 'small', '0', '0', '1'),
                    'drain': ('936,240', '19', '0', 'small', '0', '0', '1'),
                    'drain-run': ('936,240', '6', '0', 'small', '0', '0', '1'),
                    'flood': ('1817,1744', '9', '0', 'small', '0', '0', '1'),
                    'sewer': ('1858,304', '0', '0', 'small', '0', '0', '1'),
                    'flood-run': ('1817,1744', '96', '0', 'small', '0', '0', '1'),
                    'sewer-run': ('1858,304', '87', '0', 'small', '0', '0', '1'),
                    'chute': ('692,928', '0', '0', 'small', '0', '0', '1'),
                    'chute-run': ('692,928', '87', '0', 'small', '0', '0', '1'),
                    'cloud': ('5048,944', '6', '0', 'small', '1', '0', '0'),
                    'cloud-run': ('5048,944', '87', '0', 'small', '1', '0', '0'),
                    'dunes': ('1016,496', '81', '0', 'small', '0', '1', '1'),
                    'bridge': ('1288,464', '16', '0', 'small', '2', '2', '0'),
                    'castle-stars': ('4278,432', '20', '0', 'small', '2', '7', '2'),
                    'duel': ('353,496', '17', '0', 'small', '4', '7', '0'),
                    'spire': ('327,224', '17', '0', 'small', '1', '7', '0'),
                    'tower-passage': ('353,496', '29', '0', 'small', '4', '3', '1'),
                    'walls': ('327,224', '39', '0', 'small', '1', '7', '0'),
                    'vault': ('472,1344', '7', '0', 'small', '1', '3', '0'),
                    'ascent': ('430,1040', '99', '0', 'small', '1', '5', '0'),
                    'tower': ('488,1632', '96', '0', 'small', '1', '1', '0'),
                    'summit': ('4200,992', '78', '0', 'small', '0', '7', '0'),
                }[route]
                if route in ('finish', 'fire', 'stars'):
                    bonus = {'finish': '18050', 'fire': '17700', 'stars': '17600'}[route]
                    goal = fields['cleared'], fields['goal_one_up'], fields['time_bonus']
                    if goal != ('1', '1', bonus):
                        raise SystemExit('Unexpected standalone castle result')
                if route in ISOLATED or COURSE_TICKS[route] > HANDOFFS[0][0]:
                    goal = tuple(fields[k] for k in ('cleared', 'final_course', 'final_area', 'total_star_coins',
                                                     'bonus_lives', 'time_bonus', 'goal_points', 'goal_one_up', 'seconds'))
                    castle = {
                        'relay-secret': ('1', '1-2', '2', '5', '1', '16800', '200', '0', '0'),
                        'relay': ('1', '1-2', '2', '4', '1', '17450', '200', '0', '0'),
                        'canopy': ('1', '1-3', '1', '4', '1', '18500', '400', '0', '0'),
                        'duel': ('1', '1-7', '2', '10', '2', '19600', '0', '0', '0'),
                        'ridge': ('1', '1-4', '1', '10', '2', '18250', '8000', '0', '0'),
                        'sky': ('1', '1-5', '1', '12', '2', '17600', '1000', '0', '0'),
                        'castle': ('0', '1-8', '1', '13', '2', '0', '0', '0', '456'),
                        'hall': ('0', '1-8', '1', '1', '0', '0', '0', '0', '456'),
                        'castle-clear': ('1', '1-8', '3', '13', '2', '22350', '0', '0', '0'),
                        'desert-stars': ('1', '2-1', '2', '3', '0', '13100', '800', '0', '0'),
                        'desert': ('1', '2-1', '2', '1', '0', '13100', '800', '0', '0'),
                        'fence': ('0', '3-8', '1', '0', '0', '0', '0', '0', '487'),
                        'dodge': ('0', '3-8', '1', '0', '0', '0', '0', '0', '485'),
                        'doorway': ('0', '3-8', '1', '0', '0', '0', '0', '0', '470'),
                        'loft': ('0', '3-8', '1', '0', '0', '0', '0', '0', '459'),
                        'reef': ('0', '3-3', '2', '0', '0', '0', '0', '0', '492'),
                        'reef-run': ('0', '3-3', '2', '15', '3', '0', '0', '0', '492'),
                        'coral': ('0', '3-3', '2', '1', '0', '0', '0', '0', '466'),
                        'surge': ('0', '3-3', '2', '1', '0', '0', '0', '0', '454'),
                        'lagoon': ('1', '3-3', '1', '1', '0', '20700', '200', '0', '0'),
                        'foyer': ('0', '3-7', '1', '0', '0', '0', '0', '0', '391'),
                        'stairs': ('0', '3-7', '1', '0', '0', '0', '0', '0', '377'),
                        'parlor': ('0', '3-7', '1', '0', '0', '0', '0', '0', '368'),
                        'pumpkin': ('0', '3-7', '1', '1', '0', '0', '0', '0', '354'),
                        'gallery': ('0', '3-7', '1', '2', '0', '0', '0', '0', '331'),
                        'stairwell': ('0', '3-7', '2', '2', '0', '0', '0', '0', '301'),
                        'haunt': ('1', '3-7', '3', '2', '1', '14200', '0', '1', '0'),
                        'shortcut': ('1', '3-7', '3', '2', '0', '14950', '200', '0', '0'),
                        'coral-run': ('0', '3-3', '2', '16', '3', '0', '0', '0', '466'),
                        'surge-run': ('0', '3-3', '2', '16', '4', '0', '0', '0', '454'),
                        'lagoon-run': ('1', '3-3', '1', '16', '4', '20700', '200', '0', '0'),
                        'foyer-run': ('0', '3-7', '1', '16', '4', '0', '0', '0', '391'),
                        'stairs-run': ('0', '3-7', '1', '16', '4', '0', '0', '0', '377'),
                        'parlor-run': ('0', '3-7', '1', '16', '4', '0', '0', '0', '368'),
                        'pumpkin-run': ('0', '3-7', '1', '17', '4', '0', '0', '0', '354'),
                        'gallery-run': ('0', '3-7', '1', '18', '4', '0', '0', '0', '331'),
                        'stairwell-run': ('0', '3-7', '2', '18', '4', '0', '0', '0', '301'),
                        'haunt-run': ('1', '3-7', '3', '18', '5', '14200', '0', '1', '0'),
                        'shortcut-run': ('1', '3-7', '3', '18', '4', '14950', '200', '0', '0'),
                        'tower3': ('1', '3-8', '2', '0', '0', '22050', '0', '0', '0'),
                        'fence-run': ('0', '3-8', '1', '15', '3', '0', '0', '0', '487'),
                        'dodge-run': ('0', '3-8', '1', '15', '3', '0', '0', '0', '485'),
                        'doorway-run': ('0', '3-8', '1', '15', '3', '0', '0', '0', '470'),
                        'loft-run': ('0', '3-8', '1', '15', '3', '0', '0', '0', '459'),
                        'tower3-run': ('1', '3-8', '2', '15', '3', '22050', '0', '0', '0'),
                        'skyway-secret': ('1', '3-2', '1', '1', '0', '17950', '400', '0', '0'),
                        'skyway': ('1', '3-2', '1', '1', '0', '17250', '800', '0', '0'),
                        'skyway-run': ('1', '3-2', '1', '15', '3', '17250', '800', '0', '0'),
                        'treetops': ('0', '3-2', '1', '0', '0', '0', '0', '0', '384'),
                        'treetops-run': ('0', '3-2', '1', '14', '3', '0', '0', '0', '384'),
                        'coast': ('1', '3-1', '1', '0', '0', '10650', '400', '0', '0'),
                        'coast-run': ('1', '3-1', '1', '14', '3', '10650', '400', '0', '0'),
                        'jets': ('0', '3-1', '2', '0', '0', '0', '0', '0', '239'),
                        'shoal': ('0', '3-1', '2', '0', '0', '0', '0', '0', '266'),
                        'jets-run': ('0', '3-1', '2', '14', '3', '0', '0', '0', '239'),
                        'shoal-run': ('0', '3-1', '2', '14', '3', '0', '0', '0', '266'),
                        'shore': ('0', '3-1', '2', '0', '0', '0', '0', '0', '293'),
                        'shore-run': ('0', '3-1', '2', '14', '3', '0', '0', '0', '293'),
                        'mummy': ('1', '2-9', '3', '0', '0', '21200', '0', '0', '0'),
                        'mummy-run': ('1', '2-9', '3', '14', '3', '21200', '0', '0', '0'),
                        'tomb': ('0', '2-9', '3', '0', '0', '0', '0', '0', '430'),
                        'tomb-run': ('0', '2-9', '3', '14', '3', '0', '0', '0', '430'),
                        'barrage': ('0', '2-9', '2', '0', '0', '0', '0', '0', '455'),
                        'barrage-run': ('0', '2-9', '2', '14', '3', '0', '0', '0', '455'),
                        'iron': ('0', '2-9', '2', '0', '0', '0', '0', '0', '470'),
                        'iron-run': ('0', '2-9', '2', '14', '3', '0', '0', '0', '470'),
                        'drift': ('1', '2-6', '1', '0', '0', '6200', '200', '0', '0'),
                        'drift-run': ('1', '2-6', '1', '14', '3', '6200', '200', '0', '0'),
                        'blocks': ('1', '2-5', '2', '0', '0', '18200', '100', '0', '0'),
                        'blocks-run': ('1', '2-5', '2', '14', '3', '18200', '100', '0', '0'),
                        'wheel-bonus': ('1', '2-8', '3', '1', '0', '10650', '0', '0', '0'),
                        'wheels': ('1', '2-8', '3', '0', '0', '11200', '0', '0', '0'),
                        'wheels-run': ('1', '2-8', '3', '14', '3', '11200', '0', '0', '0'),
                        'oasis': ('1', '2-4', '1', '0', '0', '16750', '400', '0', '0'),
                        'oasis-run': ('1', '2-4', '1', '14', '3', '16750', '400', '0', '0'),
                        'drain-secret': ('1', '2-3', '1', '0', '0', '21200', '800', '0', '0'),
                        'drain': ('1', '2-3', '1', '0', '0', '20200', '800', '0', '0'),
                        'drain-run': ('1', '2-3', '1', '14', '3', '20200', '800', '0', '0'),
                        'flood': ('0', '2-3', '2', '0', '0', '0', '0', '0', '432'),
                        'sewer': ('0', '2-3', '2', '0', '0', '0', '0', '0', '460'),
                        'flood-run': ('0', '2-3', '2', '14', '2', '0', '0', '0', '432'),
                        'sewer-run': ('0', '2-3', '2', '14', '2', '0', '0', '0', '460'),
                        'chute': ('0', '2-3', '2', '0', '0', '0', '0', '0', '483'),
                        'chute-run': ('0', '2-3', '2', '14', '2', '0', '0', '0', '483'),
                        'cloud': ('1', '2-2', '1', '0', '0', '18400', '100', '0', '0'),
                        'cloud-run': ('1', '2-2', '1', '14', '2', '18400', '100', '0', '0'),
                        'dunes': ('1', '2-1', '2', '14', '2', '13100', '800', '0', '0'),
                        'bridge': ('1', '1-8', '3', '1', '0', '22350', '0', '0', '0'),
                        'castle-stars': ('0', '1-8', '1', '3', '0', '0', '0', '0', '438'),
                        'spire': ('0', '1-7', '1', '10', '2', '0', '0', '0', '406'),
                        'tower-passage': ('1', '1-7', '2', '2', '0', '20200', '0', '0', '0'),
                        'walls': ('0', '1-7', '1', '3', '0', '0', '0', '0', '406'),
                        'vault': ('0', '1-7', '1', '9', '2', '0', '0', '0', '437'),
                        'ascent': ('0', '1-7', '1', '9', '1', '0', '0', '0', '438'),
                        'tower': ('0', '1-7', '1', '8', '1', '0', '0', '0', '462'),
                        'summit': ('1', '1-3', '1', '7', '1', '17900', '4000', '0', '0'),
                    }[route]
                    if goal != castle:
                        raise SystemExit(f'Unexpected standalone World {castle[1]} result')
                if route == 'tower-passage':
                    room = tuple(fields.get(k) for k in ('checkpoint', 'doors', 'side_exits', 'final_view'))
                    if room != ('1', '2', '1', '0'):
                        raise SystemExit('Unexpected Tower passage or boss room')
                if route == 'relay-secret' and fields.get('final_view') != '1':
                    raise SystemExit('Expected the secret flag in World 1-2')
                if state != target:
                    raise SystemExit(f'Unexpected standalone {levels} result')
                if route in ('chute', 'chute-run', 'sewer', 'sewer-run', 'flood', 'flood-run', 'drain', 'drain-secret', 'drain-run', 'oasis', 'oasis-run', 'wheel-bonus', 'wheels', 'wheels-run', 'blocks', 'blocks-run', 'drift', 'drift-run', 'iron', 'iron-run', 'barrage', 'barrage-run', 'tomb', 'tomb-run', 'mummy', 'mummy-run', 'shore', 'shore-run', 'shoal', 'shoal-run', 'jets', 'jets-run', 'coast', 'coast-run', 'treetops', 'treetops-run', 'skyway', 'skyway-secret', 'skyway-run', 'fence', 'fence-run', 'dodge', 'dodge-run', 'doorway', 'doorway-run', 'loft', 'loft-run', 'tower3', 'tower3-run', 'reef', 'reef-run', 'coral', 'coral-run', 'surge', 'surge-run', 'lagoon', 'lagoon-run', 'foyer', 'foyer-run', 'stairs', 'stairs-run', 'parlor', 'parlor-run', 'pumpkin', 'pumpkin-run', 'gallery', 'gallery-run', 'stairwell', 'stairwell-run', 'haunt', 'haunt-run', 'shortcut', 'shortcut-run'):
                    room = tuple(fields.get(k) for k in ('checkpoint', 'doors', 'final_view'))
                    room += (fields.get('side_exits', '0'),)
                    expected_room = (('0', '5', '1', '0') if route.startswith('shortcut') else
                                     ('0', '6', '0', '0') if route.startswith('haunt') else
                                     ('0', '5', '0', '0') if route.startswith('stairwell') else
                                     ('0', '4', '0', '0') if route.startswith(('pumpkin', 'gallery')) else
                                     ('0', '2', '0', '0') if route.startswith('parlor') else
                                     ('0', '0', '0', '0') if route.startswith(('foyer', 'stairs')) else
                                     ('1', '0', '1', '0') if route.startswith('lagoon') else
                                     ('1', '0', '0', '0') if route.startswith('surge') else
                                     ('0', '3', '0', '0') if route.startswith('tower3') else
                                     ('0', '2', '3', '0') if route.startswith('loft') else
                                     ('0', '1', '2', '0') if route.startswith('doorway') else
                                     ('1', '2', '0', '0') if route.startswith(('tomb', 'mummy')) else
                                     ('1', '1', '0', '0') if route.startswith(('iron', 'barrage')) else
                                     ('0', '0', '2', '0') if route.startswith('drift') else
                                     ('0', '3', '0', '0') if route == 'wheel-bonus' else
                                     ('1', '1', '0', '0') if route.startswith('wheels') else
                                     ('1', '0', '1', '0') if route.startswith(('blocks', 'coast')) else
                                     ('1', '0', '2', '0') if route == 'skyway-secret' else
                                     ('1', '0', '0', '0') if route.startswith(('oasis', 'shoal', 'jets', 'treetops', 'skyway')) else
                                     ('1', '0', '1', '3') if route in ('drain', 'drain-run') else
                                     ('1', '0', '2', '2') if route in ('flood', 'flood-run', 'drain-secret') else
                                     ('1', '0', '1', '1') if route.startswith('sewer') else ('0', '0', '0', '0'))
                    if room != expected_room:
                        raise SystemExit('Unexpected checkpoint, door, exit or view')
                if route in ('ascent', 'vault', 'spire', 'walls', 'duel', 'ridge', 'sky', 'castle', 'hall', 'castle-stars', 'bridge', 'castle-clear', 'desert', 'desert-stars', 'dunes', 'cloud', 'cloud-run') and fields.get('checkpoint') != '1':
                    raise SystemExit('Missing course checkpoint')
                if route in ('vault', 'spire', 'walls', 'duel', 'ridge', 'sky', 'castle', 'hall', 'castle-stars', 'bridge', 'castle-clear', 'desert', 'desert-stars', 'dunes', 'cloud', 'cloud-run'):
                    doors = {'duel': '3', 'ridge': '0', 'sky': '0', 'castle': '0', 'hall': '0', 'castle-stars': '0', 'bridge': '1', 'castle-clear': '1', 'desert': '0', 'desert-stars': '0', 'dunes': '0', 'cloud': '0', 'cloud-run': '0'}.get(route, '2')
                    if (fields.get('doors'), fields.get('final_view')) != (doors, '0'):
                        raise SystemExit('Unexpected final room or door count')
                pixels = image.read_bytes()
                header = f'P6\n{256 * args.scale} {192 * args.scale}\n255\n'.encode()
                if not pixels.startswith(header) or len(pixels) != len(header) + 256 * 192 * 3 * args.scale**2:
                    raise SystemExit('Invalid standalone capture')
                signature = info, state, rendered, pixels
            if window and expected.setdefault('drawable', size) != size:
                raise SystemExit('Different physical window sizes. Discarding timings.')
            if expected.setdefault(name, signature) != signature:
                raise SystemExit(f'{name} device, state or pixels changed across runs. Discarding timings.')
            samples[name].append(fields)
    report_course(samples, window)


def report_course(samples, window):
    """Compare whole players over the same inputs, after repeatability checks."""
    medians = {}
    for metric in ('main_cpu_us', 'process_cpu_us', 'mean_us'):
        values = {}
        for name, group in samples.items():
            times = [float(f[metric]) for f in group]
            if any(not math.isfinite(t) or t < 0 or (metric == 'mean_us' and t == 0) for t in times):
                raise SystemExit(f'Invalid {name} {metric}. Discarding timings.')
            values[name] = statistics.median(times)
        medians[metric] = values
        label = 'paced_us' if window and metric == 'mean_us' else metric
        print(f'Median {label} per tick  ' + '  '.join(f'{k} {v:.2f}' for k, v in values.items()))
    cpu = medians['process_cpu_us']
    if cpu['melonDS']:
        change = cpu['g3_course'] / cpu['melonDS'] - 1
        print(f'Native process CPU time per tick vs melonDS  {change:+.1%}')
    if window:
        # Pacing intentionally limits both players. It cannot measure headroom.
        print('Median ticks/s  ' + '  '.join(
            f'{name} {statistics.median(1e6 / float(f["mean_us"]) for f in group):.2f}'
            for name, group in samples.items()))
        return
    elapsed = medians['mean_us']
    print('Ticks/s from median elapsed time  ' + '  '.join(f'{k} {1e6 / v:.1f}' for k, v in elapsed.items()))
    ratio = elapsed['melonDS'] / elapsed['g3_course']
    print(f'Native headless throughput vs melonDS  {ratio:.2f}x')
    if len(samples['melonDS']) > 1:
        pairs = [float(ds['mean_us']) / float(native['mean_us'])
                 for ds, native in zip(samples['melonDS'], samples['g3_course'])]
        print(f'Observed range over {len(pairs)} pairs  {min(pairs):.2f}x to {max(pairs):.2f}x')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--player', type=Path, default=Path('build/play/g3_play'))
    parser.add_argument('--compare-present', action='store_true',
                        help='compare SDL readback and direct Vulkan in a native window')
    parser.add_argument('--native-gpu', choices=('low-power', 'performance'),
                        help='prefer an integrated or discrete GPU for the standalone course')
    parser.add_argument('--native-actor-clears',
                        choices=('bounds', 'rows', 'spans', 'retained', 'rectangles', 'retained-rectangles'),
                        help='select how the standalone player clears its actor layer')
    parser.add_argument('--native-route', choices=tuple(COURSE_TICKS),
                        help=f'replay up to {max(COURSE_TICKS.values())} ticks or isolate one of the later courses')
    parser.add_argument('--native-course', type=Path, metavar='PATH',
                        help='run the standalone g3_course and melonDS software on the World 1-1 preset')
    parser.add_argument('--previous-vulkan', type=Path, help='compare against Vulkan in an older g3_play build')
    parser.add_argument('--window-height', type=int, choices=(720, 1080, 1440, 2160),
                        help='16:9 window for --native-course, --compare-present or --play')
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
    if args.native_actor_clears and not args.native_course:
        parser.error('--native-actor-clears requires --native-course')
    if args.native_route and not args.native_course:
        parser.error('--native-route requires --native-course')
    if args.native_course and args.scale > 12:
        parser.error('--native-course supports scales from 1 to 12')
    if args.native_course and (not args.world_1_1 or args.play or args.compare_present or args.previous_vulkan
                               or args.sync or args.skip is not None or args.frames is not None):
        parser.error('--native-course needs the fixed --world-1-1 preset with no playback or timing overrides')
    if args.window_height and not (args.compare_present or args.play or args.native_course):
        parser.error('--window-height needs --native-course, --compare-present or --play')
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
            inputs = course_movie(args.native_course, args.native_route) if args.native_route else None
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
