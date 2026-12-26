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
    def compare(self, fault=None, route=None):
        hill = route == 'hill'
        ticks = 1017 if hill else 450
        calls = []
        args = SimpleNamespace(scale=1, rom=Path('test'), native_course=Path('course'),
                               native_route=route, runs=2, timestamps=False)

        def run(command, text):
            course = '--dump' in command
            calls.append(course)
            self.assertEqual(command[command.index('--frames') + 1], str(ticks))
            self.assertIn('--headless', command)
            metrics = f'main_cpu_us=50 process_cpu_us=90 mean_us=100 frames={ticks}'
            if course:
                self.assertEqual(command[command.index('--route') + 1], route or 'run')
                image = Path(command[command.index('--dump') + 1])
                color = int(fault == 'pixels' and len(calls) > 2)
                size = 256 * 192 * 3 - int(fault == 'truncated')
                image.write_bytes(b'P6\n256 192\n255\n' + bytes([color]) * size)
                if hill:
                    mask = int(fault != 'star')
                    return (f'device=GPU\n{metrics} player=2047,480 coins=16 deaths=0 form=super '
                            f'stomps=1 star_mask={mask} rendered_frames={ticks}\n')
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

    def test_hill(self):
        self.compare(route='hill')
        with self.assertRaises(SystemExit):
            self.compare('star', 'hill')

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
