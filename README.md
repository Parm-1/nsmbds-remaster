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
| [g3_course](renderer/course/README.md) | A partial standalone port. Play World 1-1 through the underground room, collect all three Star Coins and reach the castle with the original coin and time counters. Many enemies, progression, audio and saves are still missing. |
| [g3_linux](renderer/README.md) | Graphics samples and trace replay for renderer development. |

The [standalone build](renderer/course/port.py) compiles selected DS routines into a portable C++ library with a Linux Vulkan player. It reads course data and artwork from your ROM and runs without an emulator. The [World 1-1 comparison](renderer/play/README.md#benchmark-on-a-linux-gpu) replays up to 3,116 controller inputs in the port and the melonDS software core. The `finish` route travels through both pipes, handles the flagpole and reaches the castle. The `stars` detour collects all three Star Coins on the way. The rest of the campaign still needs the ROM player. In `g3_play`, the `native` display mode selects the two-screen layout. The melonDS core still runs the game.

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
- [Play your own DS ROM on Linux](renderer/play/README.md) and benchmark World 1-1 against the melonDS software renderer
- [Linux Vulkan runtime](renderer/README.md) for native dual-screen and full-screen remaster layouts, 2D compositing and [melonDS trace replay](renderer/capture/README.md)
- [INSTALL.md](INSTALL.md): setting up and building
- [CONTRIBUTING.md](CONTRIBUTING.md): repository layout, naming and workflow
- [docs/codebase.md](docs/codebase.md): what is where: modules, overlays and the classes in each area
- [docs/compiler.md](docs/compiler.md): how the compiler and flags were identified
- [docs/decompiling.md](docs/decompiling.md): workflow and source patterns that matter for matching
- [docs/matching.md](docs/matching.md): notes on turning compiler output back into source

Built with [ds-decomp](https://github.com/AetiasHax/ds-decomp), Metrowerks CodeWarrior for DS run through
[wibo](https://github.com/decompals/wibo), and [objdiff](https://github.com/encounter/objdiff).
