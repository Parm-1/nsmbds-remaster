"""Add a local, opt-in GPU trace hook to a clean melonDS 1.1 source checkout."""
import argparse
import pathlib
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("checkout", type=pathlib.Path)
root = parser.parse_args().checkout.resolve()


def git(*args):
    return subprocess.check_output(["git", "-C", root, *args], text=True).strip()


if git("rev-parse", "HEAD") != "b86390e4428bf38ce4c1ce0e9ca446d6d25955e8":
    raise SystemExit("Expected melonDS 1.1 at b86390e")
if git("status", "--porcelain", "--", "src/GPU.cpp"):
    raise SystemExit("GPU.cpp already modified, use a clean checkout")
path = root / "src/GPU.cpp"
source = path.read_text()
header = pathlib.Path(__file__).resolve().with_name("melonds.hpp")
hooks = [
    ('#include "GPU3D.h"', '', f'#include "GPU3D_Soft.h"\n#include "{header}"'),
    ('GPU3D.VCount215(*this);', 'begin(*this)', 'stop()'),
    ('GPU2D_Renderer->DrawSprites(0, &GPU2D_A);', 'start()', ''),
    ('GPU2D_Renderer->DrawSprites(0, &GPU2D_B);', '', 'stop()'),
    ('GPU2D_Renderer->DrawScanline(line, &GPU2D_A);', 'beforeLine(*this,line)', ''),
    ('GPU2D_Renderer->DrawScanline(line, &GPU2D_B);', '', 'afterLine(*this,line,(NDS.PowerControl9 & 0x8000)!=0)'),
    ('GPU2D_Renderer->DrawSprites(line+1, &GPU2D_A);', 'start()', ''),
    ('GPU2D_Renderer->DrawSprites(line+1, &GPU2D_B);', '', 'stop()'),
]
for match, before, after in hooks:
    if source.count(match) != 1:
        raise SystemExit(f"Unexpected source around {match}")
    lines = [match]
    if before:
        lines.insert(0, f"g3::capture::recorder().{before};")
    if after:
        lines.append(after if after.startswith("#") else f"g3::capture::recorder().{after};")
    source = source.replace(match, "\n".join(lines))
path.write_text(source)
