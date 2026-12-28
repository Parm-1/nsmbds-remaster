# New Super Mario Bros. decompilation

A matching decompilation of *New Super Mario Bros.* for the Nintendo DS. Built with the original compiler, the
source reproduces the game's code and data byte for byte. The source code was written with AI assistance.

**No game content is included.** The repository holds no ROM, no assets and no disassembly. To build, you need your
own dump of the game; see [INSTALL.md](INSTALL.md).

| Version | Game code | SHA-1 |
| --- | --- | --- |
| USA | `A2DE` | `a22713711b5cd58dfbafc9688dadea66c59888ce` |

## Playing on Linux

To play from the title screen with your own DS ROM, [build the Linux player](renderer/play/README.md) and run

```sh
build/play/g3_play --rom "/path/to/game.nds"
```

| Program | What runs |
| --- | --- |
| [g3_play](renderer/play/README.md) | The original game with the melonDS 1.1 core, Vulkan graphics, dual screens, sound and saves. Compatibility across every level is unverified. |
| [g3_course](renderer/course/README.md) | The standalone C++ port with one 4:3 Vulkan view. Play from World 1-1 into the World 2 castle. Press Enter after each clear to skip the map. |
| [g3_linux](renderer/README.md) | Graphics samples and trace replay for renderer development. |

### Standalone port coverage

The [standalone build](renderer/course/port.py) compiles selected routines from the decompilation and reads course data and artwork from your ROM. It runs without an emulator. In `g3_play`, the `native` display option selects the two-screen layout and the melonDS core still runs the game.

The [linked replay](renderer/course/README.md#world-2-castle-boss-corridor) verifies **14 of 86 course slots** through World 2-6, then reaches the corridor before Mummipokey in the World 2 castle. The boss fight and castle exit remain unfinished. All 176 areas load, but each verified clear covers only one path. Alternate exits, enemy behavior, the world map, menus, saves, sound and the second display still need work.

After [building the standalone player](renderer/course/README.md#build-and-run), use your USA ROM to play from the beginning, start at the World 2 castle or watch the linked replay.

```sh
rom="/path/to/game.nds"
build/linux/course/g3_course --rom "$rom" --play --course 1-1
build/linux/course/g3_course --rom "$rom" --play --course 2-9
build/linux/course/g3_course --rom "$rom" --play --route tomb-run
```

Run `build/linux/course/g3_course_core_tests --coverage "$rom"` to reproduce the counts without a GPU. The [gameplay benchmark](renderer/play/README.md#benchmark-on-a-linux-gpu) compares the port and the melonDS software core using the same gameplay inputs.

## Progress

The percentages below measure the matching DS build. They do not measure Linux gameplay coverage.
The section below is recorded from a build (`python3 tools/configure.py`):
`ninja report && python3 tools/progress.py update`.

### USA
<!-- progress:usa:start -->
![USA: function bytes by module](progress/usa/treemap.svg)

| Measure | Progress |
|---|---|
| Matched code | 100.00% (2,894,712 / 2,894,712 bytes) |
| Linked code (complete units) | 100.00% (2,894,670 bytes) |
| Overall accuracy (fuzzy) | 100.00% |
| Matched functions | 15,682 / 15,682 |
| Matched data | 100.00% (926,180 / 926,188 bytes) |
| Linked data (complete units) | 100.00% (926,180 bytes) |

_Last updated 2026-12-15. Over time: [graph](progress/usa/progress.svg), [`progress/usa/history.csv`](progress/usa/history.csv)._
<!-- progress:usa:end -->

## Documentation
- [Native x86-64 course playtest](renderer/course/README.md) with Vulkan terrain and animated 3D actors, movement and collision without ARM emulation
- [Play your own DS ROM on Linux](renderer/play/README.md) and compare the native route with the melonDS software renderer
- [Linux Vulkan runtime](renderer/README.md) for native dual-screen and full-screen remaster layouts, 2D compositing and [melonDS trace replay](renderer/capture/README.md)
- [INSTALL.md](INSTALL.md): setting up and building
- [CONTRIBUTING.md](CONTRIBUTING.md): repository layout, naming and workflow
- [docs/codebase.md](docs/codebase.md): what is where: modules, overlays and the classes in each area
- [docs/compiler.md](docs/compiler.md): how the compiler and flags were identified
- [docs/decompiling.md](docs/decompiling.md): workflow and source patterns that matter for matching
- [docs/matching.md](docs/matching.md): notes on turning compiler output back into source

Built with [ds-decomp](https://github.com/AetiasHax/ds-decomp), Metrowerks CodeWarrior for DS run through
[wibo](https://github.com/decompals/wibo), and [objdiff](https://github.com/encounter/objdiff).
