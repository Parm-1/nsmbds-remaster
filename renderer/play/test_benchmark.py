# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the benchmark's order and rejection paths without game data."""
from contextlib import redirect_stdout
from io import StringIO
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import benchmark


class CourseBenchmark(unittest.TestCase):
    def compare(self, fault=None):
        calls = []
        args = SimpleNamespace(scale=1, rom=Path('test'), native_course=Path('course'), runs=2, timestamps=False)

        def run(command, text):
            course = '--dump' in command
            calls.append(course)
            self.assertEqual(command[command.index('--frames') + 1], '450')
            self.assertIn('--headless', command)
            metrics = 'main_cpu_us=50 process_cpu_us=90 mean_us=100 frames=450'
            if course:
                self.assertEqual(command[command.index('--route') + 1], 'run')
                image = Path(command[command.index('--dump') + 1])
                color = int(fault == 'pixels' and len(calls) > 2)
                size = 256 * 192 * 3 - int(fault == 'truncated')
                image.write_bytes(b'P6\n256 192\n255\n' + bytes([color]) * size)
                coins = 8 if fault == 'state' else 9
                return (f'device=GPU\n{metrics} player=958,467 coins={coins} deaths=1 '
                        'form=small rendered_frames=450\n')
            self.assertEqual(command[command.index('--skip') + 1], '4200')
            self.assertEqual(command[command.index('--renderer') + 1], 'software')
            ram = int(fault == 'ram' and len(calls) > 2)
            frames = 449 if fault == 'frames' else 450
            return f'device=DS\n{metrics} skip=4200 software_frames={frames} ram={ram} top=1 bottom=2\n'

        with TemporaryDirectory() as folder, patch('subprocess.check_output', run), redirect_stdout(StringIO()) as log:
            benchmark.compare_course(args, Path('ds'), Path(folder) / 'inputs')
        self.assertEqual(calls, [False, True, True, False])
        self.assertIn('Median process_cpu_us per tick  melonDS 90.00  g3_course 90.00', log.getvalue())

    def test_alternating_order(self):
        self.compare()

    def test_invalid_runs(self):
        for fault in ('frames', 'ram', 'truncated', 'pixels', 'state'):
            with self.subTest(fault=fault), self.assertRaises(SystemExit):
                self.compare(fault)


if __name__ == '__main__':
    unittest.main()
