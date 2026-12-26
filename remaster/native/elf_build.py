#!/usr/bin/env python3
"""Compile the pinned external port's game and sys_* sources to i386 ELF objects."""

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import json
from pathlib import Path
import re
import runpy
import shlex
import shutil
import subprocess
import tempfile

UPSTREAM = "5cafcc009f448f38ead1d0ca6d5fadf8d33cd987"
WINDOWS_FLAGS = {"-fno-auto-import", "-mno-stack-arg-probe", "-gcodeview"}
ELF32_LE = b"\x7fELF\x01\x01\x01"
ELF_I386_REL = b"\x01\x00\x03\x00"


@dataclass
class Unit:
    source: Path
    group: str
    flags: list[str]


def upstream(core):
    """Read compile settings from the pinned build script without running its build."""
    revision = subprocess.check_output(
        ["git", "-C", core, "rev-parse", "HEAD"], text=True
    ).strip()
    paths = ["build.py", "compat", "game", "hw", "platform", "coop", "deluxe"]
    changes = subprocess.check_output(
        ["git", "-C", core, "status", "--porcelain", "--untracked-files=all", "--", *paths], text=True
    )
    if revision != UPSTREAM or changes:
        raise ValueError(f"Expected clean tracked core sources at {UPSTREAM}")
    return runpy.run_path(str(core / "build.py"))


def plan(core, baseline):
    game = core / "game"
    includes = [core / name for name in ("compat", "hw", "platform", "coop", "deluxe")]
    includes += [game / "include", *sorted(game.glob("libs/**/include"))]
    flags = [
        "--target=i686-linux-gnu",
        "-O2",
        "-fshort-wchar",  # The Windows build uses 16-bit L literals for DS text.
        "-ffunction-sections",
        "-fdata-sections",
        *(
            flag for flag in baseline["GAME_FLAGS"]
            if not flag.startswith("--target=") and flag not in WINDOWS_FLAGS
        ),
        *(f"-I{path}" for path in includes),
        "-include", "compat.h",
    ]
    compiled, skipped = [], []
    for group, sources in baseline["read_link_order"]():
        for relative in sources:
            if relative.endswith(".s") or relative in baseline["REPLACED"]:
                reason = (
                    "port-specific assembly" if relative.endswith(".s")
                    and (game / (relative[:-2] + "_pc.S")).is_file()
                    else "provided outside this C/C++ build"
                )
                skipped.append({"source": f"game/{relative}", "reason": reason})
                continue
            cpp = relative.endswith(".cpp") or relative in baseline["AS_CPP"]
            language = (
                ["-x", "c++", "-std=c++98", "-fcheck-new",
                 "-Xclang", "-fno-wchar", "-Xclang", "-mno-constructor-aliases"]
                if cpp else ["-x", "c", "-std=c11"]
            )
            overrides = shlex.split(baseline["FILE_FLAGS"].get(relative, ""))
            compiled.append(Unit(game / relative, group, flags + language + overrides))

    for source in sorted((core / "platform").glob("sys_*.cpp")):
        compiled.append(Unit(source, "platform", flags + [
            "-x", "c++", "-std=c++14", "-fno-sized-deallocation"
        ]))
    return compiled, skipped


def elf_aliases(core, out):
    """Convert the pinned COFF aliases into optional ELF symbol definitions."""
    relative = "platform/sys_aliases.cpp"
    source = (core / relative).read_text()
    directives = []
    aliases = re.compile(r'^ALIAS\("_([a-zA-Z_0-9]+)", "_([a-zA-Z_0-9]+)"\);(.*)$', re.M)

    def convert(match):
        # The underscore outside each capture is the i386 COFF prefix.
        # Leave a second underscore intact when it belongs to the symbol.
        name, target, comment = match.groups()
        directives.append(f"PROVIDE({name} = {target});")
        return comment

    converted, count = aliases.subn(convert, source)
    converted, macros = re.subn(r"^#define ALIAS\(.*$", "", converted, flags=re.M)
    if count != 10 or macros != 1 or re.search(r"\bALIAS\s*\(", converted):
        raise ValueError("Unexpected COFF aliases in the pinned source")
    generated = out / "generated"
    generated.mkdir()
    copy = generated / "sys_aliases.cpp"
    copy.write_text(f'#line 1 "{relative}"\n' + converted)
    (generated / "sys_aliases.ld").write_text(
        "/* Include as an ELF linker input. Generated from platform/sys_aliases.cpp. */\n"
        + "\n".join(directives) + "\n"
    )
    return {relative: copy}


def compile_unit(compiler, core, out, unit, generated):
    relative = str(unit.source.relative_to(core))
    target_rel = f"objects/{relative}.o"
    target = out / target_rel
    target.parent.mkdir(parents=True, exist_ok=True)
    source = generated.get(relative)
    quote_path = ["-iquote", str(unit.source.parent)] if source else []
    command = [
        compiler, *unit.flags, *quote_path, "-c", str(source or relative), "-o", str(target)
    ]
    result = subprocess.run(command, cwd=core, text=True, errors="replace", capture_output=True)
    diagnostic = result.stderr + result.stdout
    if result.returncode == 0:
        with target.open("rb") as obj:
            header = obj.read(20)
        if not (header.startswith(ELF32_LE) and header[16:20] == ELF_I386_REL):
            diagnostic = "error: compiler output is not an i386 ELF relocatable object"
    if diagnostic:
        log = out / f"logs/{relative}.log"
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(diagnostic)
    # Some clang warnings occur even with -w. Only errors or a failing compiler
    # status make the unit incomplete.
    failure = re.search(r"(?m)^(?:.*?: )?(?:fatal )?error: (.*)$", diagnostic)
    status = result.returncode != 0 or failure is not None
    if status:
        target.unlink(missing_ok=True)
    return {
        "source": relative, "group": unit.group, "command": command,
        "object": None if status else target_rel,
        "error": (failure[1] if failure else f"clang exit {result.returncode}") if status else None,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("checkout", type=Path, help="Path to external VanillaDeluxeGodot v1.0.3")
    parser.add_argument("--out", type=Path, help="New or empty report directory (default is a fresh temporary directory)")
    parser.add_argument("--jobs", type=int, choices=range(1, 6), default=5)
    args = parser.parse_args()
    compiler = shutil.which("clang++")
    if compiler is None:
        parser.error("clang++ is required")
    core = (args.checkout / "core").resolve()
    try:
        units, skipped = plan(core, upstream(core))
    except (OSError, subprocess.CalledProcessError, ValueError) as exc:
        parser.error(str(exc))
    out = args.out.resolve() if args.out else Path(tempfile.mkdtemp(prefix="singledeck-elf-"))
    if out.is_relative_to(core.parent):
        parser.error("Place output outside the external source checkout")
    out.mkdir(parents=True, exist_ok=True)
    if any(out.iterdir()):
        parser.error("Output directory must be empty to avoid mixing compilation results")
    try:
        generated = elf_aliases(core, out)
    except ValueError as exc:
        parser.error(str(exc))
    print(f"Building {len(units)} units in {out}", flush=True)
    with ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results = list(pool.map(
            lambda unit: compile_unit(compiler, core, out, unit, generated), units
        ))
    counts = Counter(unit["error"] for unit in results if unit["error"])
    report = {
        "upstream": UPSTREAM,
        "compiler": subprocess.check_output([compiler, "--version"], text=True),
        "compiled": len(results) - sum(counts.values()),
        "failed": sum(counts.values()),
        "elf_aliases": "generated/sys_aliases.ld",
        "skipped": skipped,
        "units": results,
    }
    (out / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f'{report["compiled"]}/{len(results)} ELF32 objects validated, '
          f'{report["failed"]} failed, {len(skipped)} outside this compile-only build')
    for reason, count in counts.most_common():
        print(f"{count:3} {reason}")
    return 1 if counts else 0


if __name__ == "__main__":
    raise SystemExit(main())
