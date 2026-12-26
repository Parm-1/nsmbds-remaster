"""Check the controller masks passed from the standalone port to the DS replay."""
import subprocess
import sys


def route(name, *options):
    data = subprocess.check_output([sys.argv[1], '--print-inputs', '--route', name, *options], text=True)
    return [int(value) for value in data.splitlines()]


run = route('run')
assert run == [2030 if i >= 35 and (i - 35) % 66 < 30 else 2031 for i in range(450)]
assert route('idle', '--frames', '3') == [4095] * 3
hill = route('hill')
assert len(hill) == 1017
assert hill == route('pipe')[:1017] == route('finish')[:1017] == route('stars')[:1017]
# Active-low masks from the input movie used to verify fixed-point player state.
checksum = 2166136261
for mask in hill:
    checksum = ((checksum ^ mask) * 16777619) & 0xffffffff
assert checksum == 0x59484a37
