# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the benchmark's order and rejection paths without game data."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import struct
import unittest
from unittest.mock import patch

import benchmark


class CourseBenchmark(unittest.TestCase):
    def compare(self, fault=None, route=None, gpu=None, window=None, clears=None):
        ticks = {
            'hill': 1017, 'damage': 1293, 'triple': 1293, 'pipe': 1932, 'finish': 2725, 'fire': 3040, 'stars': 3116,
            'relay': 6072, 'relay-secret': 6685, 'canopy': 7873, 'summit': 8445,
            'tower': 10176, 'ascent': 11226, 'vault': 11566, 'spire': 12985, 'duel': 14517, 'ridge': 16553,
            'sky': 19161,
            'castle': 21149,
            'castle-clear': 23384,
            'hall': 1988,
            'castle-stars': 3189,
            'bridge': 4223,
            'desert': 2357,
            'desert-stars': 2381,
            'dunes': 25741,
            'chute': 1007,
            'chute-run': 28644,
            'drain': 5305,
            'drain-secret': 4335,
            'drain-run': 32942,
            'oasis': 3382,
            'oasis-run': 36324,
            'blocks': 2247,
            'blocks-run': 43146,
            'drift': 8756,
            'drift-run': 51902,
            'mummy': 5268,
            'mummy-run': 57170,
            'shore': 600,
            'shore-run': 57770,
            'jets': 3000,
            'shoal': 1800,
            'jets-run': 60170,
            'coast': 4828,
            'coast-run': 61998,
            'fence': 600,
            'dodge': 700,
            'doorway': 1600,
            'loft': 2240,
            'tower3': 3957,
            'fence-run': 65497,
            'dodge-run': 65597,
            'doorway-run': 66497,
            'loft-run': 67137,
            'tower3-run': 68854,
            'reef': 600,
            'reef-run': 69454,
            'coral': 1760,
            'surge': 2304,
            'lagoon': 4767,
            'foyer': 408,
            'stairs': 1047,
            'parlor': 2080,
            'pumpkin': 3300,
            'gallery': 4300,
            'stairwell': 5900,
            'haunt': 7426,
            'shortcut': 6512,
            'coral-run': 70614,
            'surge-run': 71158,
            'lagoon-run': 73621,
            'foyer-run': 74029,
            'stairs-run': 74668,
            'parlor-run': 75701,
            'pumpkin-run': 76921,
            'gallery-run': 77921,
            'stairwell-run': 79521,
            'haunt-run': 81047,
            'shortcut-run': 80133,
            'skyway': 2899,
            'skyway-secret': 2751,
            'skyway-run': 64897,
            'treetops': 740,
            'treetops-run': 62738,
            'shoal-run': 58970,
            'tomb': 3638,
            'tomb-run': 55540,
            'barrage': 2279,
            'barrage-run': 54181,
            'iron': 1601,
            'iron-run': 53503,
            'wheel-bonus': 5466, 'wheels': 4575,
            'wheels-run': 40899,
            'flood': 3424,
            'sewer': 2110,
            'flood-run': 31061,
            'sewer-run': 29747,
            'cloud': 1896,
            'cloud-run': 27637,
            'walls': 4540, 'tower-passage': 5601,
        }.get(route, 450)
        # Seconds left, Star Coins, bonus lives, doors reached.
        tower_results = {
            'tower': (462, 8, 1, 0),
            'ascent': (438, 9, 1, 0),
            'vault': (437, 9, 2, 2),
            'duel': (0, 10, 2, 3),
            'ridge': (0, 10, 2, 0),
            'sky': (0, 12, 2, 0),
            'castle': (456, 13, 2, 0),
            'castle-clear': (0, 13, 2, 1),
            'hall': (456, 1, 0, 0),
            'castle-stars': (438, 3, 0, 0),
            'bridge': (0, 1, 0, 1),
            'desert': (0, 1, 0, 0),
            'desert-stars': (0, 3, 0, 0),
            'dunes': (0, 14, 2, 0),
            'chute': (483, 0, 0, 0),
            'chute-run': (483, 14, 2, 0),
            'drain': (0, 0, 0, 0),
            'drain-secret': (0, 0, 0, 0),
            'drain-run': (0, 14, 3, 0),
            'oasis': (0, 0, 0, 0),
            'oasis-run': (0, 14, 3, 0),
            'blocks': (0, 0, 0, 0),
            'blocks-run': (0, 14, 3, 0),
            'drift': (0, 0, 0, 0),
            'drift-run': (0, 14, 3, 0),
            'mummy': (0, 0, 0, 2),
            'mummy-run': (0, 14, 3, 2),
            'shore': (293, 0, 0, 0),
            'shore-run': (293, 14, 3, 0),
            'coast': (0, 0, 0, 0),
            'coast-run': (0, 14, 3, 0),
            'fence': (487, 0, 0, 0),
            'dodge': (485, 0, 0, 0),
            'doorway': (470, 0, 0, 1),
            'loft': (459, 0, 0, 2),
            'tower3': (0, 0, 0, 3),
            'fence-run': (487, 15, 3, 0),
            'dodge-run': (485, 15, 3, 0),
            'doorway-run': (470, 15, 3, 1),
            'loft-run': (459, 15, 3, 2),
            'tower3-run': (0, 15, 3, 3),
            'reef': (492, 0, 0, 0),
            'reef-run': (492, 15, 3, 0),
            'coral': (466, 1, 0, 0),
            'surge': (454, 1, 0, 0),
            'lagoon': (0, 1, 0, 0),
            'foyer': (391, 0, 0, 0),
            'stairs': (377, 0, 0, 0),
            'parlor': (368, 0, 0, 2),
            'pumpkin': (354, 1, 0, 4),
            'gallery': (331, 2, 0, 4),
            'stairwell': (301, 2, 0, 5),
            'haunt': (0, 2, 1, 6),
            'shortcut': (0, 2, 0, 5),
            'coral-run': (466, 16, 3, 0),
            'surge-run': (454, 16, 4, 0),
            'lagoon-run': (0, 16, 4, 0),
            'foyer-run': (391, 16, 4, 0),
            'stairs-run': (377, 16, 4, 0),
            'parlor-run': (368, 16, 4, 2),
            'pumpkin-run': (354, 17, 4, 4),
            'gallery-run': (331, 18, 4, 4),
            'stairwell-run': (301, 18, 4, 5),
            'haunt-run': (0, 18, 5, 6),
            'shortcut-run': (0, 18, 4, 5),
            'skyway': (0, 1, 0, 0),
            'skyway-secret': (0, 1, 0, 0),
            'skyway-run': (0, 15, 3, 0),
            'treetops': (384, 0, 0, 0),
            'treetops-run': (384, 14, 3, 0),
            'jets': (239, 0, 0, 0),
            'shoal': (266, 0, 0, 0),
            'jets-run': (239, 14, 3, 0),
            'shoal-run': (266, 14, 3, 0),
            'tomb': (430, 0, 0, 2),
            'tomb-run': (430, 14, 3, 2),
            'barrage': (455, 0, 0, 1),
            'barrage-run': (455, 14, 3, 1),
            'iron': (470, 0, 0, 1),
            'iron-run': (470, 14, 3, 1),
            'wheel-bonus': (0, 1, 0, 3),
            'wheels': (0, 0, 0, 1),
            'wheels-run': (0, 14, 3, 1),
            'flood': (432, 0, 0, 0),
            'sewer': (460, 0, 0, 0),
            'flood-run': (432, 14, 2, 0),
            'sewer-run': (460, 14, 2, 0),
            'cloud': (0, 0, 0, 0),
            'cloud-run': (0, 14, 2, 0),
            'spire': (406, 10, 2, 2),
            'tower-passage': (0, 2, 0, 2),
            'walls': (406, 3, 0, 2),
        }
        tower = route in tower_results
        segments = [(4200, ticks)]
        if route in ('hall', 'castle-stars', 'bridge'):
            segments = [(30229, ticks)]
        elif route in ('chute', 'sewer', 'flood', 'drain', 'drain-secret'):
            segments = [(42142, ticks)]
        elif route in ('iron', 'barrage', 'tomb', 'mummy'):
            segments = [(72079, ticks)]
        elif route in ('shore', 'shoal', 'jets', 'coast'):
            segments = [(79296, ticks)]
        elif route in ('foyer', 'stairs', 'parlor', 'pumpkin', 'gallery', 'stairwell', 'haunt', 'shortcut'):
            segments = [(100327, ticks)]
        elif route in ('reef', 'coral', 'surge', 'lagoon'):
            segments = [(94606, 268), (94876, ticks - 268)]
        elif route == 'tower3':
            segments = [(89021, 2753), (91776, 1204)]
        elif route in ('fence', 'dodge', 'doorway', 'loft'):
            segments = [(89021, ticks)]
        elif route in ('treetops', 'skyway', 'skyway-secret'):
            segments = [(85122, ticks)]
        elif route == 'drift':
            segments = [(62140, ticks)]
        elif route == 'blocks':
            segments = [(58754, ticks)]
        elif route == 'wheel-bonus':
            segments = [(52682, 3639), (56323, 798), (57122, 1029)]
        elif route == 'wheels':
            segments = [(52682, ticks)]
        elif route == 'oasis':
            segments = [(48354, ticks)]
        elif route == 'cloud':
            segments = [(39348, ticks)]
        elif route in ('desert', 'desert-stars'):
            segments = [(36111, ticks)]
        elif route == 'relay-secret':
            segments = [(4200, 3116), (8306, 3569)]
        elif route in ('walls', 'tower-passage'):
            segments = [(15657, ticks)]
        elif tower or route in ('relay', 'canopy', 'summit'):
            # Absolute DS start frames and lengths from the reference
            # movie. Shorter routes can end partway through a course.
            prefix = [(4200, 3116), (8306, 2956), (12251, 2373), (15657, 6072), (23255, 2036),
                      (26397, 2608), (30229, 4223), (36111, 2357), (39348, 1896), (42142, 5305),
                      (48354, 3382), (52682, 4575), (58754, 2247), (62140, 8756), (72079, 5268), (79296, 4828), (85122, 2899),
                      (89021, 2753), (91776, 1204), (94606, 268), (94876, 4499), (100327, 7426)]
            remaining = ticks
            segments = []
            for start, count in prefix:
                length = min(remaining, count)
                segments.append((start, length))
                remaining -= length
                if not remaining:
                    break
            self.assertEqual(remaining, 0)
        if route in ('treetops-run', 'skyway-run', 'fence-run', 'dodge-run', 'doorway-run', 'loft-run', 'tower3-run', 'reef-run', 'coral-run', 'surge-run', 'lagoon-run', 'foyer-run', 'stairs-run', 'parlor-run', 'pumpkin-run', 'gallery-run', 'stairwell-run', 'haunt-run', 'shortcut-run'):
            segments[14:16] = [(72079, 3493), (75573, 1775), (79296, 219), (79517, 3928), (83446, 681)]
        if route in ('shore-run', 'shoal-run', 'jets-run', 'coast-run'):
            segments[-2:-1] = [(72079, 3493), (75573, 1775)]
        if segments[-1][0] == 79296:
            segments[-1:] = [(79296, 219), (79517, segments[-1][1] - 219)]
            if route.startswith('coast'):
                segments[-1:] = [(79517, 3928), (83446, 681)]
        if route in ('mummy', 'mummy-run'):
            segments[-1:] = [(72079, 3493), (75573, 1775)]
        if route in ('tomb', 'tomb-run'):
            segments[-1:] = [(72079, 3493), (75573, 145)]
        calls = []
        args = SimpleNamespace(scale=1, rom=Path('test'), native_course=Path('course'),
                               native_route=route, native_gpu=gpu, native_actor_clears=clears,
                               runs=2, timestamps=False, window_height=window)

        def run(command, text):
            course = '--dump' in command
            calls.append(course)
            if not course and not window and len(segments) > 1:
                expected = [arg for start, count in segments for arg in ('--segment', str(start), str(count))]
                self.assertEqual(command[command.index('--segment'):command.index('--rom')], expected)
                self.assertEqual(command[command.index('--renderer') + 1], 'software')
                self.assertIn('--headless', command)
                self.assertNotIn('--frames', command)
                self.assertNotIn('--skip', command)
                rows = ['device=DS']
                for i, (start, count) in enumerate(segments):
                    cpu = 180 if start == 8306 else 90
                    ram = int(fault == 'ram' and i == 0 and len(calls) > 2)
                    measured = count - int(fault == 'frames')
                    rows.append(f'main_cpu_us=50 process_cpu_us={cpu} mean_us=100 frames={count} '
                                f'skip={start} software_frames={measured} ram={ram} top=1 bottom=2')
                if fault == 'missing':
                    rows.pop()
                if fault == 'order':
                    rows[1], rows[2] = rows[2], rows[1]
                return '\n'.join(rows) + '\n'
            length = ticks
            skip = 4200
            if not course:
                skip, length = segments[(calls.count(False) - 1) % len(segments)]
            self.assertEqual(command[command.index('--frames') + 1], str(length))
            if window:
                self.assertNotIn('--headless', command)
                self.assertEqual(command[command.index('--window-height') + 1], str(window))
            else:
                self.assertIn('--headless', command)
            if course and gpu:
                self.assertEqual(command[command.index('--gpu') + 1], gpu)
            else:
                self.assertNotIn('--gpu', command)
            if course and clears:
                self.assertEqual(command[command.index('--actor-clears') + 1], clears)
            else:
                self.assertNotIn('--actor-clears', command)
            cpu = 180 if skip == 8306 else 90
            metrics = f'main_cpu_us=50 process_cpu_us={cpu} mean_us=100 frames={length}'
            if course:
                self.assertEqual(command[command.index('--route') + 1], route or 'run')
                start = {'hall': '1-8', 'castle-stars': '1-8', 'bridge': '1-8', 'walls': '1-7', 'tower-passage': '1-7', 'desert': '2-1', 'desert-stars': '2-1', 'cloud': '2-2', 'chute': '2-3', 'sewer': '2-3', 'flood': '2-3', 'drain': '2-3', 'drain-secret': '2-3', 'oasis': '2-4', 'wheel-bonus': '2-8', 'wheels': '2-8', 'blocks': '2-5', 'drift': '2-6', 'iron': '2-9', 'barrage': '2-9', 'tomb': '2-9', 'mummy': '2-9', 'shore': '3-1', 'shoal': '3-1', 'jets': '3-1', 'coast': '3-1', 'treetops': '3-2', 'skyway': '3-2', 'skyway-secret': '3-2', 'fence': '3-8', 'dodge': '3-8', 'doorway': '3-8', 'loft': '3-8', 'tower3': '3-8', 'reef': '3-3', 'coral': '3-3', 'surge': '3-3', 'lagoon': '3-3', 'foyer': '3-7', 'stairs': '3-7', 'parlor': '3-7', 'pumpkin': '3-7', 'gallery': '3-7', 'stairwell': '3-7', 'haunt': '3-7', 'shortcut': '3-7'}.get(route, '1-1')
                self.assertEqual(command[command.index('--course') + 1], start)
                self.assertNotIn('--fast-seek', command)
                rendered = ticks - int(bool(window) or fault == 'dropped')
                info = 'device=GPU'
                if window:
                    info += ' drawable=1920x1080' if fault == 'size' else ' drawable=1280x720'
                    metrics += f' batched_presents={rendered - int(fault == "missed")}'
                metrics += f' rendered_frames={rendered}'
                if clears and fault != 'missing_clears':
                    rows = rendered if clears in ('rows', 'spans', 'rectangles', 'retained-rectangles') else 0
                    if fault != 'missing_retention':
                        retained = clears in ('retained', 'retained-rectangles')
                        metrics += f' actor_retention={int(retained != (fault == "wrong_retention"))}'
                    metrics += f' actor_passes={rendered} row_clears={rows + int(fault == "wrong_clears")}'
                    if clears in ('rectangles', 'retained-rectangles') and fault != 'missing_spans':
                        metrics += ' clear_spans_per_row=' + ('4' if fault == 'wrong_spans' else '0')
                        if fault != 'missing_instances':
                            metrics += f' clear_instances={rendered * (385 if fault == "many_instances" else 2)}'
                    if clears == 'spans' and fault != 'missing_spans':
                        metrics += ' clear_spans_per_row=' + ('1' if fault == 'wrong_spans' else '4')
                image = Path(command[command.index('--dump') + 1])
                color = int(fault == 'pixels' and calls.count(True) > 1)
                size = 256 * 192 * 3 - int(fault == 'truncated')
                image.write_bytes(b'P6\n256 192\n255\n' + bytes([color]) * size)
                if route:
                    pos, coins, form, stomps, mask, pipes, bonus = {
                        'hill': ('2047,480', 16, 'super', 1, 1, 0, 0),
                        'triple': ('2372,481', 16, 'super', 1, 1, 0, 0),
                        'damage': ('2372,481', 17, 'small', 2, 1, 0, 0),
                        'pipe': ('3336,451', 26, 'super', 2, 1, 2, 0),
                        'finish': ('4248,480', 29, 'super', 2, 1, 2, 18050),
                        'fire': ('4248,480', 29, 'fire', 2, 0, 2, 17700),
                        'stars': ('4248,480', 32, 'super', 5, 7, 2, 17600),
                        'relay-secret': ('1560,240', 49, 'small', 0, 5, 1, 16800),
                        'relay': ('744,240', 54, 'small', 0, 1, 1, 17450),
                        'canopy': ('4200,992', 64, 'small', 1, 0, 0, 18500),
                        'duel': ('353,496', 17, 'small', 4, 7, 0, 19600),
                        'ridge': ('3816,480', 27, 'small', 2, 0, 0, 18250),
                        'sky': ('6376,752', 41, 'small', 4, 3, 0, 17600),
                        'castle': ('4280,432', 57, 'small', 2, 2, 0, 0),
                        'hall': ('4280,432', 16, 'small', 2, 2, 0, 0),
                        'castle-stars': ('4278,432', 20, 'small', 2, 7, 2, 0),
                        'castle-clear': ('1288,464', 57, 'small', 2, 2, 0, 22350),
                        'desert-stars': ('1016,496', 21, 'small', 0, 7, 1, 13100),
                        'desert': ('1016,496', 24, 'small', 0, 1, 1, 13100),
                        'fence': ('1360,2248', 0, 'small', 0, 0, 0, 0),
                        'dodge': ('1382,2088', 0, 'small', 0, 0, 0, 0),
                        'doorway': ('49,1864', 0, 'small', 0, 0, 0, 0),
                        'loft': ('1064,1120', 0, 'small', 0, 0, 0, 0),
                        'reef': ('298,170', 1, 'small', 0, 0, 1, 0),
                        'reef-run': ('298,170', 94, 'small', 0, 0, 1, 0),
                        'coral': ('1224,496', 4, 'small', 0, 1, 1, 0),
                        'surge': ('1712,34', 7, 'small', 0, 1, 1, 0),
                        'lagoon': ('760,224', 16, 'small', 0, 1, 2, 20700),
                        'foyer': ('412,1216', 0, 'small', 0, 0, 0, 0),
                        'stairs': ('1425,1200', 10, 'small', 0, 0, 0, 0),
                        'parlor': ('1814,1264', 10, 'super', 0, 0, 0, 0),
                        'pumpkin': ('1920,1264', 18, 'super', 4, 1, 0, 0),
                        'gallery': ('1608,960', 18, 'super', 4, 3, 0, 0),
                        'stairwell': ('216,960', 18, 'super', 4, 3, 0, 0),
                        'haunt': ('1672,208', 18, 'super', 4, 3, 0, 14200),
                        'shortcut': ('744,224', 18, 'super', 4, 3, 0, 14950),
                        'coral-run': ('1224,496', 97, 'small', 0, 1, 1, 0),
                        'surge-run': ('1712,34', 0, 'small', 0, 1, 1, 0),
                        'lagoon-run': ('760,224', 9, 'small', 0, 1, 2, 20700),
                        'foyer-run': ('412,1216', 9, 'small', 0, 0, 0, 0),
                        'stairs-run': ('1425,1200', 19, 'small', 0, 0, 0, 0),
                        'parlor-run': ('1814,1264', 19, 'super', 0, 0, 0, 0),
                        'pumpkin-run': ('1920,1264', 27, 'super', 4, 1, 0, 0),
                        'gallery-run': ('1608,960', 27, 'super', 4, 3, 0, 0),
                        'stairwell-run': ('216,960', 27, 'super', 4, 3, 0, 0),
                        'haunt-run': ('1672,208', 27, 'super', 4, 3, 0, 14200),
                        'shortcut-run': ('744,224', 27, 'super', 4, 3, 0, 14950),
                        'tower3': ('385,448', 0, 'small', 2, 0, 0, 22050),
                        'fence-run': ('1360,2248', 93, 'small', 0, 0, 0, 0),
                        'dodge-run': ('1382,2088', 93, 'small', 0, 0, 0, 0),
                        'doorway-run': ('49,1864', 93, 'small', 0, 0, 0, 0),
                        'loft-run': ('1064,1120', 93, 'small', 0, 0, 0, 0),
                        'tower3-run': ('385,448', 93, 'small', 2, 0, 0, 22050),
                        'skyway-secret': ('5096,1248', 7, 'small', 2, 2, 2, 17950),
                        'skyway': ('5320,480', 11, 'small', 2, 2, 0, 17250),
                        'skyway-run': ('5320,480', 93, 'small', 2, 2, 0, 17250),
                        'treetops': ('1892,480', 3, 'small', 1, 0, 0, 0),
                        'treetops-run': ('1892,480', 85, 'small', 1, 0, 0, 0),
                        'coast': ('488,224', 4, 'small', 0, 0, 2, 10650),
                        'coast-run': ('488,224', 82, 'small', 0, 0, 2, 10650),
                        'jets': ('2632,490', 2, 'small', 0, 0, 1, 0),
                        'shoal': ('1320,392', 1, 'small', 0, 0, 1, 0),
                        'jets-run': ('2632,490', 80, 'small', 0, 0, 1, 0),
                        'shoal-run': ('1320,392', 79, 'small', 0, 0, 1, 0),
                        'shore': ('328,440', 0, 'small', 0, 0, 1, 0),
                        'shore-run': ('328,440', 78, 'small', 0, 0, 1, 0),
                        'mummy': ('1012,464', 17, 'small', 2, 0, 0, 21200),
                        'mummy-run': ('1012,464', 78, 'small', 2, 0, 0, 21200),
                        'tomb': ('599,464', 17, 'small', 1, 0, 0, 0),
                        'tomb-run': ('599,464', 78, 'small', 1, 0, 0, 0),
                        'barrage': ('954,409', 14, 'small', 1, 0, 0, 0),
                        'barrage-run': ('954,409', 75, 'small', 1, 0, 0, 0),
                        'iron': ('64,384', 14, 'small', 0, 0, 0, 0),
                        'iron-run': ('64,384', 75, 'small', 0, 0, 0, 0),
                        'drift': ('1768,496', 13, 'small', 0, 0, 2, 6200),
                        'drift-run': ('1768,496', 61, 'small', 0, 0, 2, 6200),
                        'blocks': ('1256,480', 17, 'small', 0, 0, 1, 18200),
                        'blocks-run': ('1256,480', 48, 'small', 0, 0, 1, 18200),
                        'wheel-bonus': ('353,448', 20, 'small', 3, 2, 1, 10650),
                        'wheels': ('353,448', 23, 'small', 2, 0, 2, 11200),
                        'wheels-run': ('353,448', 31, 'small', 2, 0, 2, 11200),
                        'oasis': ('4696,480', 2, 'small', 5, 0, 0, 16750),
                        'oasis-run': ('4696,480', 8, 'small', 5, 0, 0, 16750),
                        'drain-secret': ('1672,240', 22, 'small', 0, 0, 1, 21200),
                        'drain': ('936,240', 19, 'small', 0, 0, 1, 20200),
                        'drain-run': ('936,240', 6, 'small', 0, 0, 1, 20200),
                        'flood': ('1817,1744', 9, 'small', 0, 0, 1, 0),
                        'sewer': ('1858,304', 0, 'small', 0, 0, 1, 0),
                        'flood-run': ('1817,1744', 96, 'small', 0, 0, 1, 0),
                        'sewer-run': ('1858,304', 87, 'small', 0, 0, 1, 0),
                        'chute': ('692,928', 0, 'small', 0, 0, 1, 0),
                        'chute-run': ('692,928', 87, 'small', 0, 0, 1, 0),
                        'cloud': ('5048,944', 6, 'small', 1, 0, 0, 18400),
                        'cloud-run': ('5048,944', 87, 'small', 1, 0, 0, 18400),
                        'dunes': ('1016,496', 81, 'small', 0, 1, 1, 13100),
                        'bridge': ('1288,464', 16, 'small', 2, 2, 0, 22350),
                        'spire': ('327,224', 17, 'small', 1, 7, 0, 0),
                        'tower-passage': ('353,496', 29, 'small', 4, 3, 1, 20200),
                        'walls': ('327,224', 39, 'small', 1, 7, 0, 0),
                        'vault': ('472,1344', 7, 'small', 1, 3, 0, 0),
                        'ascent': ('430,1040', 99, 'small', 1, 5, 0, 0),
                        'tower': ('488,1632', 96, 'small', 1, 1, 0, 0),
                        'summit': ('4200,992', 78, 'small', 0, 7, 0, 17900),
                    }[route]
                    coins += int(fault == 'state')
                    if fault == 'star':
                        mask = 0
                    if fault == 'goal':
                        bonus = 0
                    one_up = int((route in ('finish', 'fire', 'stars', 'haunt', 'haunt-run')) != (fault == 'one_up'))
                    checkpoint = (tower and route not in ('wheel-bonus', 'tower', 'chute', 'chute-run', 'drift', 'drift-run', 'shore', 'shore-run', 'fence', 'fence-run', 'dodge', 'dodge-run', 'doorway', 'doorway-run', 'loft', 'loft-run', 'tower3', 'tower3-run', 'reef', 'reef-run', 'coral', 'coral-run', 'foyer', 'foyer-run', 'stairs', 'stairs-run', 'parlor', 'parlor-run', 'pumpkin', 'pumpkin-run', 'gallery', 'gallery-run', 'stairwell', 'stairwell-run', 'haunt', 'haunt-run', 'shortcut', 'shortcut-run')) != (fault == 'checkpoint')
                    seconds, stars, lives, doors = tower_results.get(route, (0, 7 if route == 'summit' else 5 if route == 'relay-secret' else 4, 1, 0))
                    if fault == 'stomps':
                        stomps = doors if doors != stomps else stomps + 1
                    if fault == 'doors':
                        doors = int(not doors)
                    sewer = 2 if route.startswith('flood') else int(route.startswith('sewer'))
                    exits = (1 if route == 'tower-passage' else 2 if route == 'drain-secret' else
                             3 if route.startswith('drain') else sewer)
                    view = 3 if route.startswith('loft') else 2 if route.startswith(('drift', 'doorway', 'drain-secret', 'skyway-secret')) else 1 if route.startswith(('drain', 'blocks', 'coast', 'lagoon', 'shortcut', 'relay-secret')) else sewer
                    end = ('final_course=3-7 final_area=3 goal_points=200' if route.startswith('shortcut') else
                           'final_course=3-7 final_area=3 goal_points=0' if route.startswith('haunt') else
                           'final_course=3-7 final_area=2 goal_points=0' if route.startswith('stairwell') else
                           'final_course=3-7 final_area=1 goal_points=0' if route.startswith(('foyer', 'stairs', 'parlor', 'pumpkin', 'gallery')) else
                           'final_course=3-3 final_area=1 goal_points=200' if route.startswith('lagoon') else
                           'final_course=3-3 final_area=2 goal_points=0' if route.startswith(('reef', 'coral', 'surge')) else
                           'final_course=3-8 final_area=2 goal_points=0' if route.startswith('tower3') else
                           'final_course=3-8 final_area=1 goal_points=0' if route.startswith(('fence', 'dodge', 'doorway', 'loft')) else
                           'final_course=3-2 final_area=1 goal_points=400' if route == 'skyway-secret' else
                           'final_course=3-2 final_area=1 goal_points=800' if route.startswith('skyway') else
                           'final_course=3-2 final_area=1 goal_points=0' if route.startswith('treetops') else
                           'final_course=3-1 final_area=1 goal_points=400' if route.startswith('coast') else
                           'final_course=3-1 final_area=2 goal_points=0' if route.startswith(('shore', 'shoal', 'jets')) else
                           'final_course=2-9 final_area=3 goal_points=0' if route.startswith(('tomb', 'mummy')) else
                           'final_course=2-9 final_area=2 goal_points=0' if route.startswith(('iron', 'barrage')) else
                           'final_course=2-6 final_area=1 goal_points=200' if route.startswith('drift') else
                           'final_course=2-5 final_area=2 goal_points=100' if route.startswith('blocks') else
                           'final_course=2-8 final_area=3 goal_points=0' if route in ('wheel-bonus', 'wheels', 'wheels-run') else
                           'final_course=2-4 final_area=1 goal_points=400' if route.startswith('oasis') else
                           'final_course=2-3 final_area=1 goal_points=800' if route.startswith('drain') else
                           'final_course=2-3 final_area=2 goal_points=0' if sewer or route in ('chute', 'chute-run') else
                           'final_course=2-2 final_area=1 goal_points=100' if route in ('cloud', 'cloud-run') else
                           'final_course=2-1 final_area=2 goal_points=800' if route in ('desert', 'desert-stars', 'dunes') else
                           'final_course=1-8 final_area=3 goal_points=0' if route in ('bridge', 'castle-clear') else
                           'final_course=1-8 final_area=1 goal_points=0' if route in ('castle', 'hall', 'castle-stars') else
                           'final_course=1-5 final_area=1 goal_points=1000' if route == 'sky' else
                           'final_course=1-4 final_area=1 goal_points=8000' if route == 'ridge' else
                           'final_course=1-7 final_area=2 goal_points=0' if route in ('duel', 'tower-passage') else
                           'final_course=1-7 final_area=1 goal_points=0' if tower else
                           'final_course=1-3 final_area=1 goal_points=4000' if route == 'summit' else
                           'final_course=1-3 final_area=1 goal_points=400' if route == 'canopy' else
                           'final_course=1-2 final_area=2 goal_points=200')
                    return (f'{info}\n{metrics} player={pos} coins={coins} deaths=0 form={form} '
                            f'stomps={stomps} star_mask={mask} pipes={pipes} '
                            f'cleared={int(not tower or route in ("duel", "tower-passage", "ridge", "sky", "bridge", "castle-clear", "desert", "desert-stars", "dunes", "cloud", "cloud-run", "drain", "drain-secret", "drain-run", "oasis", "oasis-run", "wheel-bonus", "wheels", "wheels-run", "blocks", "blocks-run", "drift", "drift-run", "mummy", "mummy-run", "coast", "coast-run", "skyway", "skyway-secret", "skyway-run", "tower3", "tower3-run", "lagoon", "lagoon-run", "haunt", "haunt-run", "shortcut", "shortcut-run"))} goal_one_up={one_up} checkpoint={int(checkpoint)} '
                            f'seconds={seconds} time_bonus={bonus} '
                            f'{end} total_star_coins={stars} bonus_lives={lives} '
                            f'final_view={view ^ (fault == "view")} doors={doors} '
                            f'side_exits={exits ^ (fault == "exit")}\n')
                coins = 8 if fault == 'state' else 9
                return f'{info}\n{metrics} player=958,467 coins={coins} deaths=1 form=small\n'
            self.assertEqual(command[command.index('--skip') + 1], str(skip))
            self.assertEqual(command[command.index('--renderer') + 1], 'software')
            ram = int(fault == 'ram' and len(calls) > 2)
            frames = length - 1 if fault == 'frames' else length
            display = ''
            if window:
                self.assertEqual(command[command.index('--mode') + 1], 'main')
                self.assertIn('--mute', command)
                self.assertIn('--fast-seek', command)
                self.assertNotIn('--unlimited', command)
                size = '1920x1080' if fault == 'segment' and skip == 8306 else '1280x720'
                display = f'drawable={size}\npresent=sdl readback=1\nsdl_driver=software\n'
                metrics += ' lower_frames=3'
                if fault != 'pacing':
                    metrics += ' paced_us=20000'
            return f'{display}device=DS\n{metrics} skip={skip} software_frames={frames} ram={ram} top=1 bottom=2\n'

        with TemporaryDirectory() as folder, patch('subprocess.check_output', run), redirect_stdout(StringIO()) as log:
            benchmark.compare_course(args, Path('ds'), Path(folder) / 'inputs')
        ds = [False] * (len(segments) if window else 1)
        self.assertEqual(calls, ds + [True, True] + ds)
        cpu = sum((180 if skip == 8306 else 90) * n for skip, n in segments) / ticks
        self.assertIn(f'Median process_cpu_us per tick  melonDS {cpu:.2f}  g3_course 90.00', log.getvalue())
        self.assertIn(f'Native process CPU time per tick vs melonDS  {90 / cpu - 1:+.1%}', log.getvalue())
        if window:
            self.assertNotIn('headless throughput', log.getvalue())
            self.assertIn('Median paced_us per tick  melonDS 20000.00  g3_course 100.00', log.getvalue())
            self.assertIn('Median ticks/s  melonDS 50.00', log.getvalue())

    def test_course_report(self):
        def row(us, cpu):
            return dict(main_cpu_us=1, process_cpu_us=cpu, mean_us=us)

        samples = {'melonDS': [row(6000, 5000), row(10000, 7000)],
                   'g3_course': [row(500, 800), row(1500, 1000)]}
        with redirect_stdout(StringIO()) as log:
            benchmark.report_course(samples, None)
        self.assertIn('Native headless throughput vs melonDS  8.00x', log.getvalue())
        self.assertIn('Observed range over 2 pairs  6.67x to 12.00x', log.getvalue())
        self.assertIn('Native process CPU time per tick vs melonDS  -85.0%', log.getvalue())
        self.assertIn('melonDS 125.0  g3_course 1000.0', log.getvalue())
        for invalid in (0, -1, float('nan'), float('inf')):
            samples['g3_course'][0] = row(invalid, 1)
            with self.assertRaises(SystemExit), redirect_stdout(StringIO()):
                benchmark.report_course(samples, None)

    def test_alternating_order(self):
        self.compare()
        with self.assertRaises(SystemExit):
            self.compare('dropped')

    def test_relay_secret(self):
        self.compare(route='relay-secret')
        self.compare(route='relay-secret', window=720)
        for fault in ('star', 'goal', 'view', 'frames'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'relay-secret')
        keys = list(range(6685))
        with patch.object(benchmark, 'course_inputs', return_value=keys):
            movie = benchmark.course_movie('course', 'relay-secret')
        self.assertEqual(len(movie), 6685 + 990)
        self.assertEqual(movie[3116 + 990:], keys[3116:])
        self.assertEqual(list(benchmark.gameplay_segments('relay-secret')), [(4200, 3116), (8306, 3569)])

    def test_window(self):
        self.compare(window=720)
        self.compare(route='relay', window=720)
        self.compare(route='canopy', window=1080)
        self.compare(route='summit', window=2160)
        self.compare(route='ridge')
        self.compare(route='ridge', window=1080)
        self.compare(route='sky')
        self.compare(route='sky', window=2160)
        self.compare(route='castle')
        self.compare(route='castle', window=720)
        for fault in ('goal', 'view', 'checkpoint', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'ridge')
            with self.assertRaises(SystemExit):
                self.compare(fault, 'sky')
        self.compare(route='duel')
        self.compare(route='duel', window=1080)
        for fault in ('goal', 'doors', 'checkpoint', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'duel')
        self.compare(route='spire')
        self.compare(route='spire', window=1080)
        with self.assertRaisesRegex(SystemExit, 'door'):
            self.compare('doors', 'spire')
        self.compare(route='vault')
        self.compare(route='vault', window=720)
        for fault in ('doors', 'view'):
            with self.assertRaisesRegex(SystemExit, 'door'):
                self.compare(fault, 'vault')
        self.compare(route='ascent')
        self.compare(route='ascent', window=1080)
        with self.assertRaisesRegex(SystemExit, 'checkpoint'):
            self.compare('checkpoint', 'ascent')
        self.compare(route='tower')
        self.compare(route='tower', window=1080)
        with self.assertRaises(SystemExit):
            self.compare('star', 'tower')
        with self.assertRaises(SystemExit):
            self.compare('star', 'summit')
        for fault in ('size', 'segment', 'missed', 'pacing', 'ram', 'pixels'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'relay', window=720)

    def test_gpu_preference(self):
        self.compare(route='damage', gpu='low-power')
        self.compare(route='triple', gpu='performance')

    def test_actor_clears(self):
        for clears in ('bounds', 'rows', 'spans', 'retained', 'rectangles', 'retained-rectangles'):
            self.compare(route='hall', clears=clears, gpu='low-power', window=720)
            for fault in ('missing_clears', 'wrong_clears', 'wrong_retention'):
                with self.subTest(fault=fault, clears=clears), self.assertRaisesRegex(SystemExit, 'actor clears'):
                    self.compare(fault, clears=clears)
        with self.assertRaisesRegex(SystemExit, 'actor clears'):
            self.compare('missing_retention', route='desert', clears='retained')
        for clears in ('rectangles', 'retained-rectangles'):
            for fault in ('missing_spans', 'wrong_spans', 'missing_instances', 'many_instances'):
                with self.subTest(fault=fault, clears=clears), self.assertRaisesRegex(SystemExit, 'actor clears'):
                    self.compare(fault, clears=clears)
        for fault in ('missing_spans', 'wrong_spans'):
            with self.subTest(fault=fault), self.assertRaisesRegex(SystemExit, 'actor clears'):
                self.compare(fault, clears='spans')

    def test_hill(self):
        self.compare(route='hill')
        with self.assertRaises(SystemExit):
            self.compare('star', 'hill')

    def test_contact(self):
        for route in ('damage', 'triple', 'pipe', 'finish', 'fire', 'stars', 'relay', 'canopy', 'summit'):
            with self.subTest(route=route):
                self.compare(route=route)
                with self.assertRaises(SystemExit):
                    self.compare('state', route)

    def test_tower_passage(self):
        self.compare(route='tower-passage')
        self.compare(route='tower-passage', window=720)
        for fault in ('checkpoint', 'view', 'exit', 'doors', 'goal', 'star', 'stomps'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'tower-passage')
        keys = [2030, 2031] * 2800 + [4095]
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, [4095] * 8445]):
            movie = benchmark.course_movie('course', 'tower-passage')
        self.assertEqual(movie[15657 - 4200:], keys)
        self.assertEqual(list(benchmark.gameplay_segments('tower-passage')), [(15657, 5601)])

    def test_walls(self):
        self.compare(route='walls')
        self.compare(route='walls', window=1080)
        for fault in ('checkpoint', 'doors', 'view', 'state', 'star', 'one_up'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'walls')

        walls = [2030, 2031] * 2270
        spire = [4095] * 8445 + walls
        with patch.object(benchmark, 'course_inputs', side_effect=[walls, spire]):
            movie = benchmark.course_movie('course', 'walls')
        self.assertEqual(movie, benchmark.relay_movie(spire))
        self.assertEqual(movie[15657 - 4200:], walls)
        spire[-1] ^= 1
        with patch.object(benchmark, 'course_inputs', side_effect=[walls, spire]):
            with self.assertRaisesRegex(SystemExit, 'walls inputs'):
                benchmark.course_movie('course', 'walls')

    def test_hall(self):
        self.compare(route='hall')
        self.compare(route='hall', window=1080)
        for fault in ('checkpoint', 'view', 'state', 'star', 'one_up'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'hall')

        hall = [2030, 2031] * 994
        castle = [4095] * 19161 + hall
        with patch.object(benchmark, 'course_inputs', side_effect=[hall, castle]):
            movie = benchmark.course_movie('course', 'hall')
        self.assertEqual(movie, benchmark.relay_movie(castle))
        self.assertEqual(movie[30229 - 4200:], hall)
        castle[-1] ^= 1
        with patch.object(benchmark, 'course_inputs', side_effect=[hall, castle]):
            with self.assertRaisesRegex(SystemExit, 'hall inputs'):
                benchmark.course_movie('course', 'hall')

    def test_castle_stars(self):
        self.compare(route='castle-stars')
        self.compare(route='castle-stars', window=720)
        for fault in ('checkpoint', 'view', 'state', 'star', 'one_up'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'castle-stars')

        stars = [2030, 2031, 2047] * 1063
        sky = [4095] * 19161
        with patch.object(benchmark, 'course_inputs', side_effect=[stars, sky]) as inputs:
            movie = benchmark.course_movie('course', 'castle-stars')
            inputs.assert_called_with('course', 'sky')
        self.assertEqual(movie, benchmark.relay_movie(sky + stars))
        self.assertEqual(movie[30229 - 4200:], stars)

    def test_single_boot_sections(self):
        for fault in ('missing', 'order', 'frames', 'ram'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'mummy-run')

    def test_treetops_handoff(self):
        self.compare(route='treetops')
        self.compare(route='treetops-run')
        full = [4095 - i % 4096 for i in range(62738)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-740:], full, full]):
            movie = benchmark.course_movie('course', 'treetops')
            self.assertEqual(movie, benchmark.course_movie('course', 'treetops-run'))
        self.assertEqual(len(movie), 81662)
        self.assertEqual(movie[79927 + 625], 4095 ^ 16 ^ 1)
        self.assertEqual(movie[80921], 4095)
        self.assertEqual(movie[80922:], full[-740:])
        self.assertEqual(list(benchmark.gameplay_segments('treetops')), [(85122, 740)])
        segments = list(benchmark.gameplay_segments('treetops-run'))
        self.assertEqual(len(segments), 20)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'treetops')

    def test_reef_handoff(self):
        self.compare(route='reef')
        self.compare(route='reef-run')
        full = [4095 - i % 4096 for i in range(69454)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-600:], full, full]):
            movie = benchmark.course_movie('course', 'reef')
            self.assertEqual(movie, benchmark.course_movie('course', 'reef-run'))
        self.assertEqual(len(movie), 91008)
        self.assertEqual(movie[88780 + 1301:88780 + 1305], [4078] * 4)
        self.assertEqual(movie[90405], 4095)
        self.assertEqual(movie[90406:90674], full[-600:-332])
        self.assertEqual(movie[90674:90676], [full[-333]] * 2)
        self.assertEqual(movie[90676:], full[-332:])
        self.assertEqual(list(benchmark.gameplay_segments('reef')), [(94606, 268), (94876, 332)])
        segments = list(benchmark.gameplay_segments('reef-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('tower3-run')) + [(94606, 268), (94876, 332)])
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'reef')

    def test_coral_dive(self):
        self.compare(route='coral')
        self.compare(route='coral-run')
        full = [4095 - i % 4096 for i in range(70614)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-1760:], full, full]):
            movie = benchmark.course_movie('course', 'coral')
            self.assertEqual(movie, benchmark.course_movie('course', 'coral-run'))
        self.assertEqual(len(movie), 92168)
        dive = [(94606, 268), (94876, 1492)]
        self.assertEqual(list(benchmark.gameplay_segments('coral')), dive)
        segments = list(benchmark.gameplay_segments('coral-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('tower3-run')) + dive)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('star', 'state', 'view', 'checkpoint'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'coral')

    def test_checkpoint_currents(self):
        self.compare(route='surge')
        self.compare(route='surge-run')
        full = [4095 - i % 4096 for i in range(71158)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-2304:], full, full]):
            movie = benchmark.course_movie('course', 'surge')
            self.assertEqual(movie, benchmark.course_movie('course', 'surge-run'))
        self.assertEqual(len(movie), 92712)
        swim = [(94606, 268), (94876, 2036)]
        self.assertEqual(list(benchmark.gameplay_segments('surge')), swim)
        segments = list(benchmark.gameplay_segments('surge-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('tower3-run')) + swim)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('star', 'state', 'view', 'checkpoint'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'surge')

    def test_lagoon_clear(self):
        self.compare(route='lagoon')
        self.compare(route='lagoon-run')
        full = [4095 - i % 4096 for i in range(73621)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-4767:], full, full]):
            movie = benchmark.course_movie('course', 'lagoon')
            self.assertEqual(movie, benchmark.course_movie('course', 'lagoon-run'))
        self.assertEqual(len(movie), 95175)
        swim = [(94606, 268), (94876, 4499)]
        self.assertEqual(list(benchmark.gameplay_segments('lagoon')), swim)
        segments = list(benchmark.gameplay_segments('lagoon-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('tower3-run')) + swim)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('star', 'state', 'view', 'checkpoint', 'goal', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'lagoon')

    def test_foyer_switch(self):
        self.compare(route='foyer')
        self.compare(route='foyer-run')
        full = [4095 - i % 4096 for i in range(74029)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-408:], full, full]):
            movie = benchmark.course_movie('course', 'foyer')
            self.assertEqual(movie, benchmark.course_movie('course', 'foyer-run'))
        self.assertEqual(len(movie), 96535)
        entrance = [(100327, 408)]
        self.assertEqual(list(benchmark.gameplay_segments('foyer')), entrance)
        segments = list(benchmark.gameplay_segments('foyer-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'foyer')

    def test_timed_stairs(self):
        self.compare(route='stairs')
        self.compare(route='stairs-run')
        full = [4095 - i % 4096 for i in range(74668)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-1047:], full, full]):
            movie = benchmark.course_movie('course', 'stairs')
            self.assertEqual(movie, benchmark.course_movie('course', 'stairs-run'))
        self.assertEqual(len(movie), 97174)
        entrance = [(100327, 1047)]
        self.assertEqual(list(benchmark.gameplay_segments('stairs')), entrance)
        segments = list(benchmark.gameplay_segments('stairs-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'stairs')

    def test_parlor_round_trip(self):
        self.compare(route='parlor')
        self.compare(route='parlor-run')
        full = [4095 - i % 4096 for i in range(75701)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-2080:], full, full]):
            movie = benchmark.course_movie('course', 'parlor')
            self.assertEqual(movie, benchmark.course_movie('course', 'parlor-run'))
        self.assertEqual(len(movie), 98207)
        entrance = [(100327, 2080)]
        self.assertEqual(list(benchmark.gameplay_segments('parlor')), entrance)
        segments = list(benchmark.gameplay_segments('parlor-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'parlor')

    def test_pumpkin_round_trip(self):
        self.compare(route='pumpkin')
        self.compare(route='pumpkin-run')
        full = [4095 - i % 4096 for i in range(76921)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-3300:], full, full]):
            movie = benchmark.course_movie('course', 'pumpkin')
            self.assertEqual(movie, benchmark.course_movie('course', 'pumpkin-run'))
        self.assertEqual(len(movie), 99427)
        entrance = [(100327, 3300)]
        self.assertEqual(list(benchmark.gameplay_segments('pumpkin')), entrance)
        segments = list(benchmark.gameplay_segments('pumpkin-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up', 'doors', 'star'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'pumpkin')

    def test_gallery_round_trip(self):
        self.compare(route='gallery')
        self.compare(route='gallery-run')
        full = [4095 - i % 4096 for i in range(77921)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-4300:], full, full]):
            movie = benchmark.course_movie('course', 'gallery')
            self.assertEqual(movie, benchmark.course_movie('course', 'gallery-run'))
        self.assertEqual(len(movie), 100427)
        entrance = [(100327, 4300)]
        self.assertEqual(list(benchmark.gameplay_segments('gallery')), entrance)
        segments = list(benchmark.gameplay_segments('gallery-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up', 'doors', 'star'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'gallery')

    def test_stairwell_round_trip(self):
        self.compare(route='stairwell')
        self.compare(route='stairwell-run')
        full = [4095 - i % 4096 for i in range(79521)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-5900:], full, full]):
            movie = benchmark.course_movie('course', 'stairwell')
            self.assertEqual(movie, benchmark.course_movie('course', 'stairwell-run'))
        self.assertEqual(len(movie), 102027)
        entrance = [(100327, 5900)]
        self.assertEqual(list(benchmark.gameplay_segments('stairwell')), entrance)
        segments = list(benchmark.gameplay_segments('stairwell-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up', 'doors', 'star'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'stairwell')

    def test_ghost_house_stomps_and_doors(self):
        # All four stomps happen in the pumpkin room. Room transfers
        # increase the door count independently, even on linked runs.
        for course in ('stairwell', 'haunt', 'shortcut'):
            for route in (course, course + '-run'):
                for fault in ('stomps', 'doors'):
                    with self.subTest(route=route, fault=fault), self.assertRaises(SystemExit):
                        self.compare(fault, route)

    def test_haunt_round_trip(self):
        self.compare(route='haunt')
        self.compare(route='haunt-run')
        full = [4095 - i % 4096 for i in range(81047)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-7426:], full, full]):
            movie = benchmark.course_movie('course', 'haunt')
            self.assertEqual(movie, benchmark.course_movie('course', 'haunt-run'))
        self.assertEqual(len(movie), 103553)
        entrance = [(100327, 7426)]
        self.assertEqual(list(benchmark.gameplay_segments('haunt')), entrance)
        segments = list(benchmark.gameplay_segments('haunt-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up', 'goal', 'doors', 'star'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'haunt')

    def test_shortcut_round_trip(self):
        self.compare(route='shortcut')
        self.compare(route='shortcut-run')
        full = [4095 - i % 4096 for i in range(80133)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-6512:], full, full]):
            movie = benchmark.course_movie('course', 'shortcut')
            self.assertEqual(movie, benchmark.course_movie('course', 'shortcut-run'))
        self.assertEqual(len(movie), 102639)
        entrance = [(100327, 6512)]
        self.assertEqual(list(benchmark.gameplay_segments('shortcut')), entrance)
        segments = list(benchmark.gameplay_segments('shortcut-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('lagoon-run')) + entrance)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('state', 'view', 'checkpoint', 'one_up', 'goal', 'doors', 'star'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'shortcut')

    def test_tower3_handoff(self):
        self.compare(route='tower3')
        self.compare(route='tower3-run')
        full = [4095 - i % 4096 for i in range(68854)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-3957:], full, full]):
            movie = benchmark.course_movie('course', 'tower3')
            self.assertEqual(movie, benchmark.course_movie('course', 'tower3-run'))
        self.assertEqual(len(movie), 88780)
        # The DS holds the last input of the third room for two
        # extra display frames at the arena door.
        self.assertEqual(movie[84821:87574], full[-3957:-1204])
        self.assertEqual(movie[87574:87576], [full[-1205]] * 2)
        self.assertEqual(movie[87576:], full[-1204:])
        self.assertEqual(list(benchmark.gameplay_segments('tower3')), [(89021, 2753), (91776, 1204)])
        segments = list(benchmark.gameplay_segments('tower3-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('loft-run'))[:-1] + [(89021, 2753), (91776, 1204)])
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view', 'goal'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'tower3')

    def test_loft_handoff(self):
        self.compare(route='loft')
        self.compare(route='loft-run')
        full = [4095 - i % 4096 for i in range(67137)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-2240:], full, full]):
            movie = benchmark.course_movie('course', 'loft')
            self.assertEqual(movie, benchmark.course_movie('course', 'loft-run'))
        self.assertEqual(len(movie), 87061)
        self.assertEqual(movie[84821:], full[-2240:])
        self.assertEqual(list(benchmark.gameplay_segments('loft')), [(89021, 2240)])
        segments = list(benchmark.gameplay_segments('loft-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('doorway-run'))[:-1] + [(89021, 2240)])
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'loft')

    def test_doorway_handoff(self):
        self.compare(route='doorway')
        self.compare(route='doorway-run')
        full = [4095 - i % 4096 for i in range(66497)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-1600:], full, full]):
            movie = benchmark.course_movie('course', 'doorway')
            self.assertEqual(movie, benchmark.course_movie('course', 'doorway-run'))
        self.assertEqual(len(movie), 86421)
        self.assertEqual(movie[84821:], full[-1600:])
        self.assertEqual(list(benchmark.gameplay_segments('doorway')), [(89021, 1600)])
        segments = list(benchmark.gameplay_segments('doorway-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('dodge-run'))[:-1] + [(89021, 1600)])
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'doorway')

    def test_dodge_handoff(self):
        self.compare(route='dodge')
        self.compare(route='dodge-run')
        full = [4095 - i % 4096 for i in range(65597)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-700:], full, full]):
            movie = benchmark.course_movie('course', 'dodge')
            self.assertEqual(movie, benchmark.course_movie('course', 'dodge-run'))
        self.assertEqual(len(movie), 85521)
        self.assertEqual(movie[84821:], full[-700:])
        self.assertEqual(list(benchmark.gameplay_segments('dodge')), [(89021, 700)])
        segments = list(benchmark.gameplay_segments('dodge-run'))
        self.assertEqual(segments, list(benchmark.gameplay_segments('fence-run'))[:-1] + [(89021, 700)])
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)

    def test_fence_handoff(self):
        self.compare(route='fence')
        self.compare(route='fence-run')
        full = [4095 - i % 4096 for i in range(65497)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-600:], full, full]):
            movie = benchmark.course_movie('course', 'fence')
            self.assertEqual(movie, benchmark.course_movie('course', 'fence-run'))
        self.assertEqual(len(movie), 85421)
        self.assertEqual(movie[83821 + 626], 4095 ^ 16 ^ 1)
        self.assertEqual(movie[83821 + 427], 4095)
        self.assertEqual(movie[84820], 4095)
        self.assertEqual(movie[84821:], full[-600:])
        self.assertEqual(list(benchmark.gameplay_segments('fence')), [(89021, 600)])
        segments = list(benchmark.gameplay_segments('fence-run'))
        self.assertEqual(segments[-2:], [(85122, 2899), (89021, 600)])
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'fence')

    def test_skyway_secret_handoff(self):
        self.compare(route='skyway-secret')
        self.compare(route='skyway-secret', window=720)
        for fault in ('view', 'exit', 'checkpoint', 'state', 'star', 'goal'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'skyway-secret')
        secret = [2031] * 2751
        prefix = [4095 - i % 4096 for i in range(61998)]
        with patch.object(benchmark, 'course_inputs', side_effect=[secret, prefix, prefix + [4095] * 2899]):
            movie = benchmark.course_movie('course', 'skyway-secret')
            standard = benchmark.course_movie('course', 'skyway-run')
        self.assertEqual(list(benchmark.gameplay_segments('skyway-secret')), [(85122, 2751)])
        self.assertEqual(movie, standard[:85122 - 4200] + secret)

    def test_skyway_handoff(self):
        self.compare(route='skyway')
        self.compare(route='skyway-run')
        full = [4095 - i % 4096 for i in range(64897)]
        with patch.object(benchmark, 'course_inputs', side_effect=[full[-2899:], full, full]):
            movie = benchmark.course_movie('course', 'skyway')
            self.assertEqual(movie, benchmark.course_movie('course', 'skyway-run'))
        self.assertEqual(len(movie), 83821)
        self.assertEqual(movie[79927 + 625], 4095 ^ 16 ^ 1)
        self.assertEqual(movie[80921], 4095)
        self.assertEqual(movie[80922:], full[-2899:])
        self.assertEqual(list(benchmark.gameplay_segments('skyway')), [(85122, 2899)])
        segments = list(benchmark.gameplay_segments('skyway-run'))
        self.assertEqual(len(segments), 20)
        self.assertEqual([k for start, n in segments for k in movie[start-4200:start-4200+n]], full)
        for fault in ('doors', 'checkpoint', 'state', 'view', 'one_up', 'star', 'goal'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'skyway')

    def test_world_three_handoff(self):
        for route, length in (('shore', 600), ('shoal', 1800), ('jets', 3000), ('coast', 4828)):
            linked = route + '-run'
            self.compare(route=route)
            self.compare(route=linked)
            full = [4095 - i % 4096 for i in range(57170 + length)]
            with patch.object(benchmark, 'course_inputs', side_effect=[full[-length:], full, full]):
                movie = benchmark.course_movie('course', route)
                self.assertEqual(movie, benchmark.course_movie('course', linked))
            self.assertEqual(len(movie), 75098 + length + int(route == 'coast'))
            self.assertEqual(movie[75095], 4095)
            self.assertEqual(movie[74700], 4095 ^ 64 ^ 1)
            beach = full[-length:]
            segments = [(79296, 219), (79517, length - 219)]
            if route == 'coast':
                beach.insert(4147, beach[4146])
                segments[-1:] = [(79517, 3928), (83446, 681)]
            self.assertEqual(movie[75096:], beach[:219] + [beach[218]] * 2 + beach[219:])
            self.assertEqual(list(benchmark.gameplay_segments(route)), segments)
            self.assertEqual(len(list(benchmark.gameplay_segments(linked))), 16 + len(segments))
            replay = [k for start, count in benchmark.gameplay_segments(linked)
                      for k in movie[start - 4200:start - 4200 + count]]
            self.assertEqual(replay, full)
            for fault in ('doors', 'checkpoint', 'state', 'view', 'one_up'):
                with self.assertRaises(SystemExit):
                    self.compare(fault, route)

    def test_mummy_handoff(self):
        self.compare(route='mummy')
        self.compare(route='mummy-run')
        keys = [2031] * 3493 + [2047] * 1775
        full = [4095] * 51902 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'mummy')
        self.assertEqual(len(movie), 73148)
        replay = [k for start, count in benchmark.gameplay_segments('mummy')
                  for k in movie[start - 4200:start - 4200 + count]]
        self.assertEqual(replay, keys)
        for fault in ('goal', 'doors', 'checkpoint', 'state', 'view', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'mummy')

    def test_tomb_handoff(self):
        self.compare(route='tomb')
        self.compare(route='tomb-run')
        keys = [2031] * 3493 + [2047] * 145
        full = [4095] * 51902 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'tomb')
        self.assertEqual(movie[72079 - 4200:], [2031] * 3494 + [2047] * 145)
        replay = [k for start, count in benchmark.gameplay_segments('tomb')
                  for k in movie[start - 4200:start - 4200 + count]]
        self.assertEqual(replay, keys)
        for fault in ('doors', 'checkpoint', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'tomb')

    def test_barrage_handoff(self):
        self.compare(route='barrage')
        self.compare(route='barrage-run')
        for fault in ('doors', 'checkpoint', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'barrage')

    def test_iron_handoff(self):
        self.compare(route='iron')
        self.compare(route='iron-run')
        for fault in ('doors', 'checkpoint', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'iron')
        keys = [2031] * 1601
        full = [4095] * 51902 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'iron')
        first = 72079 - 4200
        self.assertEqual(movie[first:], keys)
        bridge = movie[first - 1183:first]
        self.assertEqual(bridge[560:800], [4079] * 240)
        self.assertEqual(bridge[812:818], [4094] * 6)
        self.assertEqual(bridge[-2:], [4095, 2031])

    def test_drift_handoff(self):
        self.compare(route='drift')
        self.compare(route='drift-run')
        for fault in ('doors', 'checkpoint', 'goal', 'state', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'drift')
        keys = [2031] * 8756
        full = [4095] * 43146 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'drift')
        first = 62140 - 4200
        self.assertEqual(movie[first:], keys)
        bridge = movie[first - 1139:first]
        self.assertEqual(bridge[509:815], [4079] * 306)
        self.assertEqual(bridge[815:821], [4078] * 6)
        self.assertEqual(bridge[947:], [4095] * 192)

    def test_blocks_handoff(self):
        self.compare(route='blocks')
        self.compare(route='blocks-run')
        for fault in ('doors', 'checkpoint', 'goal', 'state'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'blocks')
        keys = [2031] * 2247
        full = [4095] * 40899 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'blocks')
        first = 58754 - 4200
        self.assertEqual(movie[first:], keys)
        bridge = movie[first - 1497:first]
        self.assertEqual(bridge[275:281], [4094] * 6)
        self.assertEqual(bridge[958:1170], [4079] * 212)
        self.assertEqual(bridge[1170:1176], [4078] * 6)
        self.assertEqual(bridge[1250:1254], [4095] * 4)
        self.assertEqual(bridge[-3:], [4095, 2031, 2031])

    def test_wheel_bonus(self):
        self.compare(route='wheel-bonus')
        self.compare(route='wheel-bonus', window=720)
        for fault in ('checkpoint', 'doors', 'goal', 'star', 'stomps'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'wheel-bonus')
        keys = [2031] * 3639 + [2047] * 798 + [4095] * 1029
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, [4095] * 36324]):
            movie = benchmark.course_movie('course', 'wheel-bonus')
        self.assertEqual(movie[52682 - 4200:], keys[:3639] + [2031, 2031] + keys[3639:4437] + [2047] + keys[4437:])
        segments = list(benchmark.gameplay_segments('wheel-bonus'))
        self.assertEqual(segments, [(52682, 3639), (56323, 798), (57122, 1029)])
        replay = [key for start, length in segments
                  for key in movie[start - 4200:start - 4200 + length]]
        self.assertEqual(replay, keys)
        self.assertEqual(list(benchmark.gameplay_segments('wheels')), [(52682, 4575)])

    def test_wheels_handoff(self):
        self.compare(route='wheels')
        self.compare(route='wheels-run')
        for fault in ('doors', 'checkpoint', 'goal', 'state'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'wheels')
        keys = [2031] * 4575
        full = [4095] * 36324 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'wheels')
        first = 52682 - 4200
        self.assertEqual(movie[first:], keys)
        bridge = movie[first - 946:first]
        self.assertEqual(bridge[395:570], [4079] * 175)
        self.assertEqual(bridge[570:576], [4078] * 6)
        self.assertEqual(bridge[858:864], [4094] * 6)
        self.assertEqual(bridge[-1], 2031)

    def test_oasis_handoff(self):
        self.compare(route='oasis')
        self.compare(route='oasis-run')
        for fault in ('doors', 'checkpoint', 'goal'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'oasis')
        keys = [2031] * 3382
        full = [4095] * 32942 + keys
        with patch.object(benchmark, 'course_inputs', side_effect=[keys, full]):
            movie = benchmark.course_movie('course', 'oasis')
        first = 48354 - 4200
        self.assertEqual(movie[first:], keys)
        bridge = movie[first - 907:first]
        self.assertEqual(bridge[395:570], [4079] * 175)
        self.assertEqual(bridge[570:576], [4078] * 6)
        self.assertEqual(bridge[858:864], [4094] * 6)
        self.assertEqual(bridge[-1], 2031)

    def test_drain_secret_handoff(self):
        self.compare(route='drain-secret')
        self.compare(route='drain-secret', window=720)
        for fault in ('view', 'exit', 'checkpoint', 'state', 'goal'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'drain-secret')
        secret = [2031] * 4335
        with patch.object(benchmark, 'course_inputs', side_effect=[secret, [4095] * 27637]):
            movie = benchmark.course_movie('course', 'drain-secret')
        self.assertEqual(movie[42142 - 4200:], secret)

    def test_drain_handoff(self):
        self.compare(route='drain')
        self.compare(route='drain-run')
        self.compare(route='drain', window=720)
        for fault in ('view', 'exit', 'checkpoint', 'state', 'goal'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'drain')

    def test_flood_handoff(self):
        self.compare(route='flood')
        self.compare(route='flood-run')
        self.compare(route='flood', window=720)
        for fault in ('view', 'exit', 'checkpoint', 'state'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'flood')
        flood = [2031] * 3424
        full = [4095] * 27637 + flood
        with patch.object(benchmark, 'course_inputs', side_effect=[flood, full]):
            movie = benchmark.course_movie('course', 'flood')
        self.assertEqual(movie[42142 - 4200:], flood)

    def test_sewer_handoff(self):
        self.compare(route='sewer')
        self.compare(route='sewer-run')
        self.compare(route='sewer', window=720)
        for fault in ('state', 'checkpoint', 'one_up', 'view', 'exit', 'doors'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'sewer')
        sewer = [2031] * 2110
        full = [4095] * 27637 + sewer
        with patch.object(benchmark, 'course_inputs', side_effect=[sewer, full]):
            movie = benchmark.course_movie('course', 'sewer')
        self.assertEqual(movie[42142 - 4200:], sewer)
        self.assertEqual(len(movie), 44252 - 4200)

    def test_chute_handoff(self):
        self.compare(route='chute')
        self.compare(route='chute-run')
        self.compare(route='chute', window=720)
        for fault in ('state', 'checkpoint', 'one_up', 'view'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'chute')
        chute = [2031] * 1007
        full = [4095] * 27637 + chute
        with patch.object(benchmark, 'course_inputs', side_effect=[chute, full]):
            movie = benchmark.course_movie('course', 'chute')
        start = 42142 - 4200
        self.assertEqual(movie[start:], chute)
        self.assertEqual(movie[start - 322:start - 316], [4095 ^ 16 ^ 1] * 6)
        self.assertEqual(len(benchmark.relay_movie(full[:27637])), 41244 - 4200)

    def test_cloud_handoff(self):
        self.compare(route='cloud')
        self.compare(route='cloud-run')
        self.compare(route='cloud', window=720)
        for fault in ('state', 'goal', 'checkpoint', 'one_up'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'cloud')
        cloud = [2031] * 1896
        full = [4095] * 25741 + cloud
        with patch.object(benchmark, 'course_inputs', side_effect=[cloud, full]):
            movie = benchmark.course_movie('course', 'cloud')
        start = 39348 - 4200
        self.assertEqual(movie[start:], cloud)
        self.assertEqual(movie[start - 330:start - 324], [4095 ^ 16 ^ 1] * 6)
        self.assertEqual(len(benchmark.relay_movie(full[:25741])), 38468 - 4200)

    def test_desert_stars(self):
        self.compare(route='desert-stars')
        self.compare(route='desert-stars', window=720)
        for fault in ('state', 'goal', 'view', 'checkpoint', 'star', 'doors'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'desert-stars')
        # The extra 24 inputs extend past the usual exit. No map
        # controls for World 2-2 may interrupt the flag sequence.
        inputs = [2031] * 2381
        prefix = [4095] * 23384
        with patch.object(benchmark, 'course_inputs', side_effect=[inputs, prefix]):
            movie = benchmark.course_movie('course', 'desert-stars')
        self.assertEqual(movie[36111 - 4200:], inputs)
        self.assertEqual(list(benchmark.gameplay_segments('desert-stars')), [(36111, 2381)])

    def test_desert_handoff(self):
        self.compare(route='desert')
        self.compare(route='dunes')
        self.compare(route='desert', window=720)
        for fault in ('state', 'goal', 'view', 'checkpoint', 'star'):
            with self.assertRaises(SystemExit):
                self.compare(fault, 'desert')
        desert = [2031] * 2357
        full = [4095] * 23384 + desert
        with patch.object(benchmark, 'course_inputs', side_effect=[desert, full]):
            movie = benchmark.course_movie('course', 'desert')
        self.assertEqual(movie, benchmark.relay_movie(full))
        self.assertEqual(movie[36111 - 4200:], desert)
        self.assertEqual(len(benchmark.relay_movie(full[:23384])), 34452 - 4200)
        with patch.object(benchmark, 'course_inputs', side_effect=[desert, full[:-1] + [0]]):
            with self.assertRaises(SystemExit):
                benchmark.course_movie('course', 'desert')

    def test_castle_bridge(self):
        self.compare(route='castle-clear')
        self.compare(route='bridge')
        self.compare(route='bridge', window=720)
        for fault in ('checkpoint', 'view', 'state', 'star', 'doors', 'goal', 'one_up'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault, 'bridge')

        hall = [2031] * 1988
        bridge = hall + [4095 ^ 64] * 60 + [2031] * 2175
        sky = [4095] * 19161
        with patch.object(benchmark, 'course_inputs', side_effect=[bridge, sky + bridge]) as inputs:
            movie = benchmark.course_movie('course', 'bridge')
            inputs.assert_called_with('course', 'castle-clear')
        self.assertEqual(movie, benchmark.relay_movie(sky + bridge))
        self.assertEqual(movie[30229 - 4200:], bridge)

    def test_castle_bonus(self):
        for route in ('finish', 'fire', 'stars', 'relay', 'canopy', 'summit'):
            with self.subTest(route=route), self.assertRaises(SystemExit):
                self.compare('goal', route)
        with self.assertRaises(SystemExit):
            self.compare('one_up', 'relay')

    def test_map_navigation(self):
        keys = [2031] * 3116 + [2047] * 2956
        movie = benchmark.relay_movie(keys)
        self.assertEqual(len(movie), 7062)
        self.assertEqual(movie[:3116], keys[:3116])
        self.assertEqual(movie[4106:], keys[3116:])
        self.assertEqual(movie[3620:3720], [4095 ^ 16] * 100)
        self.assertEqual(movie[3776:3782], [4095 ^ 1] * 6)
        self.assertEqual(movie[4102:4106], [4095] * 4)
        third = [2030] * 1801
        extended = benchmark.relay_movie(keys + third)
        self.assertEqual(extended[:7062], movie)
        self.assertEqual(extended[7062:8051], movie[3116:4105])
        self.assertEqual(extended[8051:], third)
        tower = benchmark.relay_movie(keys + [2030] * 2373 + [2047] * 1731)
        self.assertEqual(tower[8051:10424], [2030] * 2373)
        self.assertEqual(tower[10424:11414], movie[3116:4106])
        self.assertEqual(tower[11457:], [2047] * 1731)
        self.assertEqual(list(benchmark.gameplay_segments('tower'))[-1], (15657, 1731))
        self.assertEqual(list(benchmark.gameplay_segments('duel'))[-1], (15657, 6072))
        self.assertEqual(list(benchmark.gameplay_segments('ridge'))[-2:], [(15657, 6072), (23255, 2036)])
        self.assertEqual(list(benchmark.gameplay_segments('sky'))[-2:], [(23255, 2036), (26397, 2608)])
        sky = benchmark.relay_movie([2031] * 16553 + [2030] * 2608)
        self.assertEqual(sky[21091:22197], [4095] * 504 + [4079] * 100 + [4095] * 48 + [4031] * 105 +
                         [4095] * 22 + [4094] * 8 + [4095] * 319)
        self.assertEqual(sky[22197:], [2030] * 2608)
        self.assertEqual(list(benchmark.gameplay_segments('castle'))[-2:], [(26397, 2608), (30229, 1988)])
        castle = benchmark.relay_movie([2031] * 19161 + [2030] * 1988)
        self.assertEqual(castle[24805:26029], [4095] * 442 + [4079] * 80 + [4095] * 30 + [4094] * 6 +
                         [4095] * 290 + [4094] * 10 + [4095] * 366)
        self.assertEqual(castle[26029:], [2030] * 1988)
        linked = benchmark.relay_movie([2031] * 14517 + [2030] * 2036)
        self.assertEqual(linked[17529:19055], [4095] * 910 + [4079] * 8 + [4095] * 12 + [4094] * 6 +
                         [4095] * 80 + [4079] * 124 + [4095] * 58 + [4094] * 8 + [4095] * 320)
        self.assertEqual(linked[19055:], [2030] * 2036)
        self.assertEqual(list(benchmark.gameplay_segments('spire'))[-1], (15657, 4540))
        self.assertEqual(list(benchmark.gameplay_segments('vault'))[-1], (15657, 3121))
        self.assertEqual(list(benchmark.gameplay_segments('ascent'))[-1], (15657, 2781))

    def test_controller_sequence(self):
        keys = [2031, 2030, 4095] * 339
        with patch('subprocess.check_output', return_value='\n'.join(map(str, keys))):
            self.assertEqual(benchmark.course_inputs(Path('course'), 'hill'), keys)
        for bad in ([4095] * 450, [4096] * 1017, [-1] * 1017, ['bad']):
            with patch('subprocess.check_output', return_value='\n'.join(map(str, bad))), self.assertRaises(SystemExit):
                benchmark.course_inputs(Path('course'), 'hill')
        with TemporaryDirectory() as folder:
            path = Path(folder) / 'inputs'
            header = struct.pack('<III', 0x31493347, 0xD48F85B5, 8192) + bytes(8192)
            path.write_bytes(header + bytes(4))
            with patch('subprocess.run'):
                benchmark.world_one('ds', 'rom', path, keys)
            data = path.read_bytes()
            self.assertTrue(data.startswith(header))
            frames = list(struct.iter_unpack('<HBB', data[len(header):]))
            self.assertEqual(frames[440][0], 4095 ^ 8)
            self.assertEqual(frames[4200:], [(mask, 0, 255) for mask in keys])

    def test_invalid_runs(self):
        for fault in ('frames', 'ram', 'truncated', 'pixels', 'state'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault)


if __name__ == '__main__':
    unittest.main()
