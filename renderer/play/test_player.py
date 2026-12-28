"""Exercise boot, keys and LCDs with an original, asset-free ARM test program."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def test_cartridge(lower=False, pattern=False):
    code = []
    pool = []

    def literal(reg, value):
        pool.append((len(code), value))
        code.append(0xE59F0000 | reg << 12)  # LDR from PC-relative literal pool

    if lower:
        literal(0, 0x04000304)  # POWCNT1
        literal(1, 0x020F)      # route engine A to the bottom LCD
        code.append(0xE1C010B0)  # STRH r1,[r0]
    if pattern:
        # Direct VRAM display exercises the Vulkan renderer's software
        # fallback. Put distinct colors at row boundaries on LCD A.
        literal(0, 0x04000240)
        literal(1, 0x80)  # VRAM A in LCDC mode
        code.append(0xE5C01000)  # STRB r1,[r0]
        for pixel, colors in [(0, 0x03E0001F), (254, 0x7C0003E0), (256, 0x001F7FFF),
                              (192 * 256 - 2, 0x7FFF7C00)]:
            literal(0, 0x06800000 + 2 * pixel)
            literal(1, colors)
            code.append(0xE5801000)
    for display in (0x04000000, 0x04001000):
        literal(0, display)
        literal(1, 0x20000 if pattern and display == 0x04000000 else 0x10000)
        code.append(0xE5801000)  # STR r1,[r0]
    literal(0, 0x05000400)
    literal(1, 0x3E0)  # green backdrop on engine B
    code.append(0xE5801000)
    literal(0, 0x05000000)
    literal(2, 0x04000130)
    code.extend([
        0xE1D230B0,  # LDRH r3,[r2] (KEYINPUT)
        0xE3130001,  # TST r3,#1
        0x13A0101F,  # MOVNE r1,#31 (red)
        0x03A01000,  # MOVEQ r1,#0  (black while A is down)
        0xE5801000,  # STR r1,[r0]
        0xEAFFFFF9,  # repeat
    ])
    for index, value in pool:
        code[index] |= 4 * (len(code) - index - 2)
        code.append(value)
    image = bytearray(128 * 1024)
    image[:16] = b'G3 TEST     ####'
    for header, offset, address, program in (
        (0x20, 0x8000, 0x02000000, code),
        (0x30, 0x9000, 0x03800000, [0xEAFFFFFE]),
    ):
        struct.pack_into('<4I', image, header, offset, address, address, 4 * len(program))
        struct.pack_into(f'<{len(program)}I', image, offset, *program)
    struct.pack_into('<2I', image, 0x80, len(image), 0x4000)
    return image


def run(*args, fail=False):
    result = subprocess.run([exe, '--rom', 'test.nds', *args], capture_output=True,
                            text=True, timeout=30)
    print(result.stdout, result.stderr)
    assert (result.returncode == 1 if fail else result.returncode == 0)
    return result.stdout


exe = Path(sys.argv[1]).resolve()
window_driver = os.getenv('G3_TEST_WSI')
os.environ.update(SDL_AUDIODRIVER='dummy', SDL_VIDEODRIVER='dummy')
with tempfile.TemporaryDirectory(dir=Path.cwd()) as work:
    os.chdir(work)
    rom = Path('test.nds')
    rom.write_bytes(bytes(0x4000))
    run('--renderer', 'software', '--frames', '1', fail=True)
    rom.write_bytes(test_cartridge())
    recording = Path('keys.g3input')
    run('--frames', '8', '--renderer', 'software', '--record-input', recording, '--dump', 'idle.ppm')
    idle = Path('idle.ppm').read_bytes().split(b'\n', 3)[-1]
    assert idle[:3] == bytes([251, 0, 0]) and idle[-3:] == bytes([0, 251, 0]), (idle[:3], idle[-3:])
    run('--headless', '--frames', '8', '--record-input', recording, fail=True)
    data = recording.read_bytes()
    recording.write_bytes(data[:-16] + struct.pack('<HBB', 0xFFE, 0, 255) * 4)
    replay = ['--headless', '--renderer', 'software', '--replay-input', recording]
    # Compare fresh seeks with adjacent sections and a skipped frame.
    segments = [(0, 2), (2, 1), (4, 4)]
    selected = [s for start, count in segments for s in ('--segment', str(start), str(count))]
    def signatures(text):
        rows = [dict(item.split('=', 1) for item in line.split())
                for line in text.splitlines() if line.startswith('main_cpu_us=')]
        return [tuple(row[k] for k in ('skip', 'frames', 'software_frames', 'ram', 'top', 'bottom')) for row in rows]
    grouped = signatures(run(*replay, *selected))
    separate = [signatures(run(*replay, '--skip', str(start), '--frames', str(count)))[0]
                for start, count in segments]
    assert grouped == separate, (grouped, separate)
    for extra in (['--segment', '7', '2'], ['--segment', '8', '1'], ['--segment', '9', '0'],
                  ['--frames', '8'], ['--skip', '3'], ['--dump', 'invalid.ppm'], ['--renderer', 'vulkan']):
        run(*replay, *selected, *extra, fail=True)
    for mode in ['software', 'vulkan']:
        stats = run('--headless', '--renderer', mode, '--replay-input', recording,
                    '--skip', '4', '--dump', mode + '.ppm')
        assert f'{mode}_frames=4' in stats
        assert 'main_cpu_us=' in stats and 'process_cpu_us=' in stats
        final = Path(mode + '.ppm').read_bytes().split(b'\n', 3)[-1]
        assert final == bytes(256 * 192 * 3) + idle[256 * 192 * 3:]
    run('--replay-input', recording, '--take-over', '--skip', '8', '--frames', '4', '--dump', 'live.ppm')
    assert Path('live.ppm').read_bytes() == Path('idle.ppm').read_bytes()
    stats = run('--replay-input', recording, '--fast-seek', '--skip', '4', '--mode', 'main',
                '--renderer', 'software', '--mute', '--window-height', '720', '--dump', 'paced.ppm')
    assert 'sdl_driver=software' in stats and 'lower_frames=0' in stats and 'software_frames=4' in stats
    fields = dict(item.split('=', 1) for item in stats.splitlines()[-1].split())
    assert float(fields['paced_us']) >= 16000
    assert Path('paced.ppm').read_bytes() == Path('software.ppm').read_bytes()
    for extra in (['--take-over'], ['--headless'], ['--unlimited'], ['--skip', '0']):
        run('--replay-input', recording, '--fast-seek', '--skip', '4', *extra, fail=True)
    run('--fast-seek', '--skip', '4', '--frames', '1', fail=True)
    run('--mode', 'invalid', '--frames', '1', fail=True)
    stats = run('--mode', 'remaster', '--frames', '4', '--unlimited')
    assert 'present=sdl readback=1' in stats
    stats = run('--window-height', '720', '--scale', '2', '--frames', '4', '--dump', 'scaled.ppm')
    assert 'drawable=1280x720' in stats and 'scale=2' in stats
    scaled = Path('scaled.ppm').read_bytes()
    assert scaled.startswith(b'P6\n512 768\n255\n')
    run('--window-height', '999', '--frames', '1', fail=True)
    run('--window-height', '1080', '--fullscreen', '--frames', '1', fail=True)
    run('--window-height', '720', '--headless', '--frames', '1', fail=True)
    run('--headless', '--present', 'vulkan', '--frames', '1', fail=True)
    run('--renderer', 'software', '--present', 'vulkan', '--frames', '1', fail=True)
    run('--headless', '--replay-input', recording, '--frames', '9', fail=True)
    benchmark = Path(__file__).resolve().with_name('benchmark.py')
    for extra in ([], ['--previous-vulkan', exe]):
        output = subprocess.check_output([sys.executable, benchmark, '--player', exe, '--input', recording,
                                          '--rom', rom, '--scale', '2', *extra], text=True, timeout=30)
        assert 'scale=2' in output and 'Vulkan throughput /' in output
    if window_driver:
        os.environ['SDL_VIDEODRIVER'] = window_driver
        stats = run('--present', 'vulkan', '--mode', 'remaster', '--window', '--frames', '8',
                    '--dump', 'direct.ppm')
        assert 'present=vulkan readback=1' in stats
        assert Path('direct.ppm').read_bytes() == Path('idle.ppm').read_bytes()
        stats = run('--present', 'vulkan', '--window-height', '720', '--scale', '2',
                    '--frames', '4', '--dump', 'direct2.ppm')
        assert 'scale=2' in stats and 'present=vulkan readback=1' in stats
        assert Path('direct2.ppm').read_bytes() == scaled
        output = subprocess.check_output([sys.executable, benchmark, '--player', exe, '--input', recording,
                                          '--rom', rom, '--compare-present'], text=True, timeout=30)
        assert 'present=vulkan readback=0' in output and 'Median process_cpu_us' in output
    recording.write_bytes(data[:-1])
    run('--headless', '--replay-input', recording, fail=True)

    # Swap the LCDs after boot. Main mode should follow the red engine
    # while captures continue to contain both planes in physical order.
    rom.write_bytes(test_cartridge(lower=True))
    screen = 256 * 192 * 3
    for mode in ('software', 'vulkan'):
        presenter = 'vulkan' if window_driver and mode == 'vulkan' else 'sdl'
        name = f'swapped-{mode}.ppm'
        stats = run('--mode', 'main', '--renderer', mode, '--present', presenter, '--window-height', '720',
                    '--skip', '4', '--frames', '4', '--dump', name)
        assert 'lower_frames=4' in stats
        assert Path(name).read_bytes().split(b'\n', 3)[-1] == idle[screen:] + idle[:screen]

    rom.write_bytes(test_cartridge(pattern=True))
    run('--headless', '--renderer', 'software', '--frames', '8', '--dump', 'pattern.ppm')
    reference = Path('pattern.ppm').read_bytes().split(b'\n', 3)[-1]
    assert len(set(reference[i:i + 3] for i in range(0, screen, 3))) >= 5
    assert reference[screen:] == idle[screen:]
    for scale, options in [(2, ['--headless', '--renderer', 'software', '--sync']),
                           (3, ['--mode', 'main', '--renderer', 'software', '--unlimited']),
                           (4, ['--mode', 'main', '--renderer', 'vulkan', '--unlimited',
                                '--present', 'vulkan' if window_driver else 'sdl'])]:
        name = f'pattern-{scale}.ppm'
        stats = run(*options, '--skip', '4', '--frames', '4', '--scale', str(scale), '--dump', name)
        assert 'software_frames=4' in stats
        pixels = Path(name).read_bytes().split(b'\n', 3)[-1]
        assert len(pixels) == len(reference) * scale * scale
        for y in range(384):
            row = reference[y * 768:(y + 1) * 768]
            expected = b''.join(row[i:i + 3] * scale for i in range(0, 768, 3)) * scale
            assert pixels[y * len(expected):(y + 1) * len(expected)] == expected
