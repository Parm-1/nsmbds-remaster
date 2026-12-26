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
    def compare(self, fault=None, route=None, gpu=None):
        ticks = {'hill': 1017, 'damage': 1293, 'triple': 1293, 'pipe': 1932, 'finish': 2725, 'stars': 3116}.get(route, 450)
        calls = []
        args = SimpleNamespace(scale=1, rom=Path('test'), native_course=Path('course'),
                               native_route=route, native_gpu=gpu, runs=2, timestamps=False)

        def run(command, text):
            course = '--dump' in command
            calls.append(course)
            self.assertEqual(command[command.index('--frames') + 1], str(ticks))
            self.assertIn('--headless', command)
            if course and gpu:
                self.assertEqual(command[command.index('--gpu') + 1], gpu)
            else:
                self.assertNotIn('--gpu', command)
            metrics = f'main_cpu_us=50 process_cpu_us=90 mean_us=100 frames={ticks}'
            if course:
                self.assertEqual(command[command.index('--route') + 1], route or 'run')
                image = Path(command[command.index('--dump') + 1])
                color = int(fault == 'pixels' and len(calls) > 2)
                size = 256 * 192 * 3 - int(fault == 'truncated')
                image.write_bytes(b'P6\n256 192\n255\n' + bytes([color]) * size)
                if route:
                    pos, coins, form, stomps, mask, pipes, bonus = {
                        'hill': ('2047,480', 16, 'super', 1, 1, 0, 0),
                        'triple': ('2372,481', 16, 'super', 1, 1, 0, 0),
                        'damage': ('2372,481', 17, 'small', 2, 1, 0, 0),
                        'pipe': ('3336,451', 26, 'super', 2, 1, 2, 0),
                        'finish': ('4248,480', 29, 'super', 2, 1, 2, 18050),
                        'stars': ('4248,480', 32, 'super', 5, 7, 2, 17600),
                    }[route]
                    coins += int(fault == 'state')
                    if fault == 'star':
                        mask = 0
                    if fault == 'goal':
                        bonus = 0
                    return (f'device=GPU\n{metrics} player={pos} coins={coins} deaths=0 form={form} '
                            f'stomps={stomps} star_mask={mask} pipes={pipes} '
                            f'cleared=1 goal_one_up=1 time_bonus={bonus} rendered_frames={ticks}\n')
                coins = 8 if fault == 'state' else 9
                return (f'device=GPU\n{metrics} player=958,467 coins={coins} deaths=1 '
                        'form=small rendered_frames=450\n')
            self.assertEqual(command[command.index('--skip') + 1], '4200')
            self.assertEqual(command[command.index('--renderer') + 1], 'software')
            ram = int(fault == 'ram' and len(calls) > 2)
            frames = ticks - 1 if fault == 'frames' else ticks
            return f'device=DS\n{metrics} skip=4200 software_frames={frames} ram={ram} top=1 bottom=2\n'

        with TemporaryDirectory() as folder, patch('subprocess.check_output', run), redirect_stdout(StringIO()) as log:
            benchmark.compare_course(args, Path('ds'), Path(folder) / 'inputs')
        self.assertEqual(calls, [False, True, True, False])
        self.assertIn('Median process_cpu_us per tick  melonDS 90.00  g3_course 90.00', log.getvalue())

    def test_alternating_order(self):
        self.compare()

    def test_gpu_preference(self):
        self.compare(route='damage', gpu='low-power')
        self.compare(route='triple', gpu='performance')

    def test_hill(self):
        self.compare(route='hill')
        with self.assertRaises(SystemExit):
            self.compare('star', 'hill')

    def test_contact(self):
        for route in ('damage', 'triple', 'pipe', 'finish', 'stars'):
            with self.subTest(route=route):
                self.compare(route=route)
                with self.assertRaises(SystemExit):
                    self.compare('state', route)

    def test_castle_bonus(self):
        for route in ('finish', 'stars'):
            with self.subTest(route=route), self.assertRaises(SystemExit):
                self.compare('goal', route)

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
