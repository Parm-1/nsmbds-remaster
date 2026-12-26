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
damage = route('damage')
triple = route('triple')
assert len(hill) == 1017 and len(damage) == len(triple) == 1293
assert hill == damage[:1017]
assert triple == route('pipe')[:1293] == route('finish')[:1293] == route('stars')[:1293]
assert triple == [key & ~1 if 1012 <= i < 1028 else key for i, key in enumerate(damage)]
# Active-low masks from the input movies used to verify fixed-point player state.
for keys, expected in ((hill, 0x59484a37), (damage, 0xeb2361d5), (triple, 0x03ea2ea5)):
    checksum = 2166136261
    for mask in keys:
        checksum = ((checksum ^ mask) * 16777619) & 0xffffffff
    assert checksum == expected
