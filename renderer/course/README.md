# Native Linux course runtime

`g3_course` loads and renders a course directly from your cartridge on Linux x86-64. It runs the terrain code on the host and uses one Vulkan compute dispatch per frame. It has no melonDS, ARM interpreter, JIT, firmware or trace dependency.

**Scope** — This is a terrain viewer and benchmark. Arrow keys pan the camera. Player movement, actors, enemies, the lower LCD, HUD, audio and saving still require the [playable runtime](../play/README.md). Course loads cover the 176 main-world areas. The initial view and first background settings are used. Some themes, wrapping, water effects, random tile variants, palette changes, transitions between views and event-driven terrain changes are incomplete.

## Build and run

Use the [renderer dependencies](../README.md), SDL2, Python 3.9+ and OpenSSL development headers (`libssl-dev` on Debian). From the repository root run

```sh
cmake -S renderer -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_COURSE=ON
cmake --build build/linux -j4
ctest --test-dir build/linux --output-on-failure
rom="/path/to/game.nds"
build/linux/course/g3_course --rom "$rom" --course 1-1
```

Use the matching uncompressed USA A2DE dump. The program checks its contents against the project's `nsmb_usa.sha1` before invoking original code that trusts the cartridge's object streams. It reads assets into memory and never writes to the ROM or a save.

`--course W-C-A` selects the world, course slot in the game's table and area, all starting at one. Table slots include special stages and can differ from map labels. Omitting the area selects the first. For example, `--course 1-1-2` loads the second area of the opening course.

- Use the arrow keys to move around the starting view. Hold left Shift to move faster. Home returns to the entrance.
- C toggles a tint for tiles with the base solid flag (`0x10000`). This shows one static tile property. It does not simulate actor collision or power-up rules.
- F11 switches between a window and full-screen with 4:3 framing. Escape quits.

## Measure camera motion

```sh
build/linux/course/g3_course --rom "$rom" --course 1-1 --headless --frames 3000 --timestamps
build/linux/course/g3_course_tests "$rom"
```

Headless mode warms 32 frames and then sweeps the camera horizontally through the starting view at three pixels per frame. Timing includes camera updates, command submission and the final queue drain. It excludes loading, shader creation, presentation and readback. `--dump NEW.ppm` captures the final camera position after timing. `--timestamps` requires device timestamp support.

The report gives elapsed time (`mean_us`), main-thread CPU time (`main_cpu_us`), whole-process CPU time (`process_cpu_us`) and optionally the Vulkan command interval (`device_us`), all per frame. On llvmpipe, process CPU includes the software GPU workers. Use these measurements to compare terrain implementations. Use the player benchmark for gameplay comparisons with melonDS.

The optional test with a local ROM loads all main-world areas, checks the opening view and tests the tile flags. The normal test suite uses synthetic data and needs no cartridge.

## Implementation

At build time, [port.py](port.py) selects the original course index functions, object row and slope writers, tile and palette tables, scroll rules and frame cycles from the matching sources. Native stores replace the original fixed-address page allocator. This keeps the matching project untouched. The loader follows the cartridge FAT and decompresses LZ10 resources into a [resident map](../include/g3/terrain.hpp).

Vulkan receives the complete 512 × 256 metatile grid, tile graphics, animation atlas, flags, backgrounds and palettes once at load. Each frame sends 16 bytes of camera and animation state. [The shader](../shaders/terrain.comp) resolves panels in world coordinates, samples the current animation tiles, applies flips and per-row parallax and stops at the first opaque layer. It writes the single 256 × 192 surface used by the Vulkan window. This avoids emulating per-frame DS VRAM updates and reconstructing the scrolling tilemap on the CPU.
