"""Group the pinned port's i386 objects by lifetime, before adding the Linux host."""
import argparse
import json
from pathlib import Path
import re
import subprocess

from anchors import observe_anchors
from elf_build import UPSTREAM, plan, upstream

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("checkout", type=Path)
parser.add_argument("objects", type=Path, help="Successful elf_build.py output")
parser.add_argument("destination", type=Path, help="New output directory")
args = parser.parse_args()
core = (args.checkout / "core").resolve()
objdir = args.objects.resolve()
dest = args.destination.resolve()
baseline = upstream(core)
units, skipped = plan(core, baseline)
report = json.loads((objdir / "report.json").read_text())
if report["upstream"] != UPSTREAM or report["failed"] or report["skipped"] != skipped:
    parser.error("Expected the complete pinned compile report")
paths = {row["source"]: objdir / row["object"] for row in report["units"]}
if set(paths) != {str(u.source.relative_to(core)) for u in units}:
    parser.error("Unexpected source set")
if dest.is_relative_to(core.parent) or dest.is_relative_to(objdir):
    parser.error("Keep partial link separate from inputs")
dest.mkdir(parents=True, exist_ok=False)


def run(*cmd):
    subprocess.run(cmd, cwd=dest, check=True)


# Re-express the port's one x86 COFF data table for ELF. No DS assembly is used.
def table(source):
    text = source.read_text().replace('.section .data,"dw"', '.section .data,"aw"')
    text = re.sub(r'(?m)^(\s*(?:\.globl |\.long )?)_(?=\w)', r'\1', text)
    (dest / "table.S").write_text(text + '\n.section .note.GNU-stack,"",@progbits\n')
    run("clang", "-m32", "-c", "table.S", "-o", "table.o")
    return "table.o"


# Collect initializers separately. ELF startup must not eagerly run every
# overlay's constructors. sys_overlay controls when to call these arrays.
def group(name, files):
    script = ["SECTIONS {"]
    for kind, inputs in (("data", ".data .data.*"), ("bss", ".bss .bss.* COMMON"),
                         ("ctors", ".init_array .init_array.* .ctors .ctors.*")):
        script += [f" .sd_{kind}_{name} : ALIGN(32) {{",
                   f"  hw_begin_{kind}_{name} = .;", f"  *({inputs})",
                   f"  hw_end_{kind}_{name} = .;", " }"]
    script.append("}")
    (dest / "layout.ld").write_text("\n".join(script))
    run("ld", "-m", "elf_i386", "-r", "-T", "layout.ld", "-o", name + ".o", *files)
    return name + ".o"


# Recompile only the observed translation unit, leaving input objects intact.
oam = next(u for u in units if u.source.name == "main_oam_entries.cpp")
(dest / "anchors.cpp").write_text(observe_anchors(oam.source.read_text()))
run("clang++", *oam.flags, "-c", "anchors.cpp", "-o", "anchors.o")
paths[str(oam.source.relative_to(core))] = dest / "anchors.o"

groups = {"main": []}
for name, files in baseline["read_link_order"]():
    key = "main" if name in ("main", "itcm", "dtcm", "autoload_2", "autoload_3") else name
    for path in files:
        source = "game/" + path
        if source in paths:
            groups.setdefault(key, []).append(paths[source])
        elif path.endswith(".s") and (pc := core / "game" / (path[:-2]+"_pc.S")).exists():
            groups.setdefault(key, []).append(table(pc))

parts = [group(key, files) for key, files in groups.items()]
host = ["clang++", "-m32", "-O2", "-msse4.2", "-std=c++17", "-I"+str(core/"hw"),
        "-I"+str(core/"platform"), "-ffunction-sections", "-fdata-sections", "-c"]
write_groups = baseline["write_groups"]
write_groups.__globals__["BUILD"] = dest
write_groups(list(groups))
run(*host, "groups.cpp", "-o", "groups.o")
parts.append("groups.o")

saved = []
for unit in units:
    if unit.group == "platform":
        target = parts if unit.source.stem in baseline["NOT_STATE"] else saved
        if unit.source.name == "sys_wide.cpp":
            # Snapshot support on the draw-side object. The live SlotPlayer
            # after hw_step already describes a different simulation tick.
            source = unit.source.read_text()
            marker = "        o->flags |= WIDE_OBJ_PLAYER;"
            if source.count(marker) != 1:
                raise ValueError("Unexpected player observation site")
            source = source.replace(marker, marker + """
        const u32 support = SLOT_PLAYER_CONTACT_TOP | SLOT_PLAYER_CONTACT_NEGATIVE_Y_BLOCKED;
        if ((p->mContactFlags & support) == support)
            o->flags |= 1u << 16; // sd::SupportedPlayer
""")
            (dest / "sys_wide.cpp").write_text(source)
            run("clang++", *unit.flags, "-c", "sys_wide.cpp", "-o", "sys_wide.o")
            target.append("sys_wide.o")
        else:
            target.append(paths[str(unit.source.relative_to(core))])
platform_flags = next(unit.flags for unit in units if unit.group == "platform")
for folder in ("coop", "deluxe"):
    for src in sorted((core/folder).glob(folder+"_*.cpp")):
        run("clang++", *platform_flags, "-c", src, "-o", src.stem+".o")
        saved.append(src.stem+".o")
for name in ("snd", "snd_spu", "wide"):
    run(*host, core/"hw"/(name+".cpp"), "-o", name+".o")
    (saved if name.startswith("snd") else parts).append(name+".o")
parts.append(group("own", saved))
run("ld", "-m", "elf_i386", "-r", "-o", "core.o", *parts, objdir/"generated/sys_aliases.ld")
undefined = subprocess.check_output(["nm", "-u", "core.o"], cwd=dest, text=True)
(dest/"undefined.txt").write_text(undefined)
print(f"{len(groups)} game groups, {len(undefined.splitlines())} unresolved entries")
print(undefined)
