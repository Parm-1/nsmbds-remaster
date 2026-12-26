"""Run only the pinned core's program-data initialization in a Linux i386 process."""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

from elf_build import plan, upstream

here = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("checkout", type=Path)
parser.add_argument("cartridge", type=Path)
args = parser.parse_args()
core = (args.checkout / "core").resolve()
if args.cartridge.stat().st_size != 32 << 20:
    parser.error("Expected a 32 MiB US cartridge")
rom = args.cartridge.read_bytes()
if hashlib.sha1(rom).hexdigest() != "a22713711b5cd58dfbafc9688dadea66c59888ce":
    parser.error("Unsupported cartridge revision")
units, _ = plan(core, upstream(core))
with tempfile.TemporaryDirectory(prefix="sd-cartridge-") as output:
    folder = Path(output)
    objects = []
    for name in ("sys_boot", "sys_memory", "sys_romdata"):
        unit = next(u for u in units if u.source == core / "platform" / (name + ".cpp"))
        source = here / "load_stage.cpp" if name == "sys_boot" else unit.source
        obj = folder / (name + ".o")
        subprocess.run(["clang++", *unit.flags, "-ffunction-sections", "-fdata-sections",
                        "-c", source, "-o", obj], cwd=core, check=True)
        objects.append(obj)
    exe = folder / "native-cartridge"
    subprocess.run(["clang++", "-m32", "-std=c++17", "-Wl,--gc-sections",
                    here / "load_check.cpp", *objects, "-o", exe], check=True)
    subprocess.run([exe], input=rom, check=True, timeout=15)
