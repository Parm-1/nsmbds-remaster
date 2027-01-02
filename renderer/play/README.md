# Linux DS player and gameplay benchmark

`g3_play` boots an uncompressed local Nintendo DS cartridge dump. The Linux x86-64 frontend uses SDL2 and the project's Vulkan renderer. The melonDS 1.1 core runs the ARM programs through its JIT and handles DS timing, cartridge access, geometry processing and audio. The game's main loop still runs as DS code. The player builds independently of the matching decompilation and the graphics trace tool.

Use this player for the original menus, campaign, sound and saves. It also previews the project's native dual-screen and full-screen remaster layouts. The [standalone Linux port](../course/README.md) runs selected courses directly in C++. The [paired benchmark](#world-3-ghost-house) compares both implementations through either World 3 Ghost House exit. Full campaign compatibility remains unverified.

## Build

Use a clean [melonDS 1.1](https://github.com/melonDS-emu/melonDS/tree/1.1) checkout at `b86390e4428bf38ce4c1ce0e9ca446d6d25955e8`. Keep any checkout with the trace hook separate. On Debian, install `build-essential git cmake ninja-build python3 libsdl2-dev libvulkan-dev glslang-tools` and a Vulkan 1.1 driver for your GPU. From the repository root run

```sh
git clone --depth 1 --branch 1.1 https://github.com/melonDS-emu/melonDS.git build/melon-core
cmake -S renderer/play -B build/play -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DMELONDS_SOURCE="$PWD/build/melon-core"
cmake --build build/play -j4
ctest --test-dir build/play --output-on-failure
```

CTest creates a tiny original ARM program in a temporary directory. It checks both LCDs, button presses, input replay, malformed files and the SDL dummy driver. No commercial ROM is required for the tests. The player links the GPL-3.0-or-later melonDS core. Keep its [license](https://github.com/melonDS-emu/melonDS/blob/1.1/LICENSE), notices and corresponding source with redistributed builds.

With a Vulkan-capable X11 display, run `G3_TEST_WSI=x11 ctest --test-dir build/play --output-on-failure` to exercise the swapchain and compare both presenters. Use `wayland` for a Wayland session.

## Play

```sh
rom="/path/to/your game.nds"
build/play/g3_play --rom "$rom"
build/play/g3_play --rom "$rom" --mode remaster
build/play/g3_play --rom "$rom" --mode main --window-height 1080
build/play/g3_play --rom "$rom" --window-height 1080 --scale 2
build/play/g3_play --rom "$rom" --renderer software
```

The player defaults to `--present auto`. It uses the Vulkan swapchain on hardware and SDL presentation when the Vulkan device is a CPU or the surface cannot be initialized. This keeps Vulkan rendering enabled on software drivers while avoiding an extra software fullscreen shader pass. With direct presentation, the log shows `present=vulkan readback=0`. The window shader reads the composited LCDs from device memory. It applies nearest-neighbor scaling and converts the channel order of any software fallback frames. No readback, per-frame host texture upload or CPU wait for the current LCDs is required on the normal Vulkan path. SDL still manages the window, events and audio. Force `--present vulkan` to require a Vulkan swapchain or `--present sdl` to use the SDL streaming textures. The software renderer always uses SDL. Adding `--dump` or `--sync` enables readback and final LCD checksums.

| Mode | Visible image | Default |
| --- | --- | --- |
| `--mode native` | Both LCDs, stacked in physical order | Window |
| `--mode main` | The LCD assigned to engine A. The view follows the 3D scene when the game switches screens, including underground rooms | Full-screen |
| `--mode remaster` | Physical top LCD. The [remaster option](../../README.md#native-ports-and-remaster-options) will add an overlay for second-screen information | Full-screen |

In either single-screen mode, hold Tab to show the other LCD. The bottom LCD accepts stylus input whenever visible. The DS continues to render both displays. Use `--window` or `--fullscreen` to override the default. Use `--window-height 720`, `1080`, `1440` or `2160` for a 16:9 window. Each mode fits the [entire 4:3 image](../README.md#display-modes) with nearest-neighbor sampling and black bars. Full-screen follows the desktop. The default `--scale 1` retains the original 256 × 192 grid and keeps the workload low. `--scale 2` through `16` raise internal resolution and memory use independently of the window size. Vulkan rasterizes 3D geometry at that resolution. The software path enlarges the completed LCDs. Pausing or minimizing the player suspends audio and waits for window events.

| Host control | Action |
|---|---|
| Arrow keys | D-pad |
| Z / X | A / B |
| A / S | X / Y |
| Q / W | L / R |
| Enter / Right Shift | Start / Select |
| Left mouse button on bottom LCD | Stylus |
| Space / F11 / Escape | Pause / toggle full-screen / exit |

To jump into World 1-1 with the USA release, run the following from the repository root. This replays the startup sequence at uncapped speed and hands control to you at frame 4,200. During fast-forward the player renders every frame and refreshes the window once per 30 frames. Your regular save stays untouched.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --play
```

For a custom starting point, use `--input run.g3input --skip N --play` in place of `--world-1-1 --play`. The player enables live controls after the first N recorded frames. To combine this with other display settings, invoke `g3_play` directly with `--replay-input run.g3input --skip N --take-over`.

Normal play writes a separate `<filename>.nds.g3.sav` alongside the ROM after the game saves. Dirty saves flush about once per second and on clean exit. Use `--fresh-save` for a temporary blank save. Recording, replay and headless runs never write progress back. Recordings embed the starting save and four bytes per frame for buttons and stylus. Keep these files private. Output files for recordings and screenshots must be new.

The player uses FreeBIOS, generated firmware and a fixed initial clock for repeatability. Use `--mute` to silence audio, `--unlimited` for uncapped silent playback and `--interpreter` to diagnose JIT issues. Only single-player DS mode is supported. Multiplayer, microphone, DSi, add-ons and host storage for homebrew are unavailable.

### Software display cost

The full ROM player converts each software LCD to RGBA only when SDL or a capture requests it. A single-screen window normally converts one LCD, a dual-screen window converts both, and fast-forward can skip conversion between refreshes. Tab and final screenshots can still read the other LCD. Both screens continue to run in the DS core. Direct Vulkan presentation samples the native software buffers in the window shader.

For software captures above 1×, the player converts each source pixel once and repeats the expanded row vertically. At 4×, a pair of LCDs needs 98,304 color conversions to produce 1,572,864 output pixels. Headless and synchronous runs still prepare both software outputs on every frame. When comparing performance, use the same revision of the player for the software and Vulkan backends.

## Benchmark on a Linux GPU

Run the following with the USA A2DE release listed in the project README. The preset starts a temporary new game, enters World 1-1 and times 450 frames of running and jumping after 4,200 frames of boot, intro and navigation. It only generates controller inputs and uses your own ROM.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --runs 3
```

To run the same 450 input ticks through the standalone port and the melonDS software core, also build [g3_course](../course/README.md) and run

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --native-course build/linux/course/g3_course --runs 3
```

Two longer routes reach the entrance to the underground room. Use `--native-route damage` to take a hit, recover, stomp the next Goomba and collect a hidden coin. Use `--native-route triple` to jump over the Koopa and stay Super. Each route covers 1,293 gameplay ticks starting at input frame 4,200. The script reads active-low masks from `g3_course --print-inputs` and appends them to the DS menu sequence. The timed standalone run uses the same input function.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route damage --runs 3
```

On a multi-GPU machine add `--native-gpu low-power` to prefer integrated graphics or `--native-gpu performance` to prefer discrete graphics for the port. Check the actual device in the output. The melonDS baseline continues to use its software renderer.

The 1,017-tick `hill` preset remains the opening of `damage`. For a longer comparison, `--native-route pipe` runs 1,932 ticks through the underground room and back to the surface. Use `--native-route finish` for the 2,725-tick trip to the castle, including the pole grab and time bonus. Use `--native-route stars` for a 3,116-tick detour through all three Star Coins, a ground pound and five stomps.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route finish --runs 3
```

To play through World 1-2 in the same run, use the relay preset.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route relay --runs 3
```

The relay compares 6,072 gameplay inputs. The DS movie includes 990 extra ticks of course transitions and map navigation between levels. The harness times 3,116 frames from frame 4,200 and 2,956 from frame 8,306. It weights the two means by frame count before computing medians. The headless player keeps the same DS instance running through the map, with timing paused. The native program runs continuously with an automatic course change. Its timing includes the World 1-2 terrain upload.

For the [World 1-2 secret exit](../course/README.md#world-1-2-secret-exit), use `--native-route relay-secret` in the same command. This compares 6,685 gameplay inputs. The 990 map ticks after World 1-1 stay outside the timed sections. World 1-2 runs for 3,569 consecutive frames, including the seesaw jump, the third Star Coin and the red flag. There is no map break at the ordinary exit.

Use the canopy preset to add the moving platforms in World 1-3.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route canopy --runs 3
```

The third segment starts at DS frame 12,251 and runs for 1,801 ticks. It carries the first two clears through another 989 map ticks. The comparison weights all 7,873 gameplay inputs by tick count and excludes the 1,979 map ticks. The native run includes both course changes. Each headless repetition starts from a clean save and visits each frame once. Paced window tests seek separately for each section.

This headless test alternates run order and reports median main-thread CPU, process CPU and elapsed microseconds per tick. Both runs exclude startup, warmup and final file output. The standalone run checks the final position, coin count, form, deaths and frame count. Repeated runs must reproduce the same settings and pixels within each program and the same DS main RAM checksum. The ROM-backed course tests separately check player movement against reference runs from the USA game. The [pipe and castle checks](../course/README.md#compare-with-the-original-game) compare position, velocity, form, both coin counts and the level clock for every tick with a player object. The DS unloads the player for one tick per World 1-1 transfer. The `stars` test also checks for 32 regular coins, three Star Coins and a 17,600-point time bonus.

The programs do different work. The partial port runs a subset of the game and renders one screen. The melonDS 1.1 core runs the DS CPUs, audio and both displays. Start at 1× for the native resolution of both paths. Higher scales enlarge the completed software image while Vulkan renders 3D actors at higher resolution. The regular command above compares the DS renderers with the same game simulation.

To compare the GPU row clear path against melonDS on the short World 1-1 run, use

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route run --native-actor-clears rows \
  --native-gpu low-power --scale 1 --runs 2
```

On a Linux x86-64 VM, two alternating pairs with 450 measured ticks gave median elapsed times of 751 µs per tick for the port on llvmpipe and 6,692 µs for melonDS with the JIT and software graphics. Median process CPU time was 830 µs and 6,694 µs respectively. Each DS run skipped 4,200 startup frames. These times include the simulation and display differences above. Use the [same-player comparison](../course/README.md#compare-actor-clears) to measure the effect of row clears alone.

### Compare the two players in a window

To benchmark the spin launchers, high Star Coin and spring mushroom, use

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route summit --runs 3
```

The high route includes 2,373 ticks in the third segment, for 8,445 measured gameplay ticks. The player reaches the third castle with seven Star Coins, 78 regular coins and zero deaths. The same 1,979 map ticks stay outside the measurement. The comparison checks the standalone result and repeatability of each player. The standalone runtime covers fewer game systems than the emulator.

To include the climb past the tower checkpoint, use

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route ascent --runs 3
```

The fourth segment starts at DS frame 15,657. Its 2,781 ticks include moving walls, a Dry Bones stomp, the checkpoint and two tower Star Coins. The comparison weights the four segments by gameplay length and excludes 3,012 map and entry ticks from the DS measurement. The native run skips the map and finishes the 11,226 inputs with 99 regular coins and nine Star Coins. Use `--native-route tower` to stop after the first 1,731 tower ticks with 96 regular coins and eight Star Coins. See the [state checks](../course/README.md#compare-with-the-original-game) for the one-sample cold-boot discrepancy.

For the alternate tower path through the launch pipe and the two side room doors, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route vault --runs 3
```

This route measures 11,566 gameplay ticks. Its 3,121 tower ticks run from DS frame 15,657 through 18,777. The standalone check requires two doors, the checkpoint, two bonus lives, seven regular coins, nine Star Coins and a return to the main tower room with 437 seconds left. The same 3,012 map and entry ticks stay outside the measurement.

To continue from the return door through the second launch pipe to the boss door, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route spire --runs 3
```

This measures 12,985 gameplay ticks, including 4,540 tower ticks on DS frames 15,657 through 20,196. The port must finish with ten Star Coins, two bonus lives, 17 regular coins, zero deaths and 406 seconds on the clock. The fight is outside this comparison. See the [player state checks](../course/README.md#compare-with-the-original-game) for two samples that differed on a clean boot.

To time only the climb from tower entry to the red door, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route walls --native-gpu low-power --runs 2
```

The benchmark checks that `walls` matches the last 4,540 inputs of `spire`. The DS core replays the first 15,657 frames from a temporary clean save before timing starts. The native player starts directly in slot 1-7 with fresh counters and finishes with 39 regular coins, three Star Coins and no bonus lives. Both runs exclude the boss fight. The DS core simulates both screens and the complete game. The native timing covers the implemented gameplay systems and one 4:3 Vulkan view.

Use `--native-route tower-passage` to compare the [hidden passage and boss clear](../course/README.md#world-1-tower-hidden-passage). The DS movie uses the `summit` route and map inputs to reach the Tower. Timing starts at DS frame 15,657 and covers 5,601 updates. The standalone player starts at the Tower with fresh counters. The test checks the side passage, return pipe, two doors and the bonus after the boss fight.

With the [corrected tower camera](../course/README.md#tower-camera-during-pipe-launches), two alternating headless pairs on the Linux x86-64 VM gave the following median microseconds per tick at 1×. The DS core used the JIT and single-threaded software graphics. The standalone port used Vulkan with Mesa llvmpipe and two graphics workers. Both runs of the DS player ended with matching RAM (`248a9d3f`), top screen (`24ad90df`) and bottom screen (`e703a1d0`) checksums. The native runs matched each other in final state and pixels.

| Metric | melonDS 1.1 | Standalone |
| --- | ---: | ---: |
| Main thread CPU | 9,227.04 | 51.23 |
| Process CPU | 9,227.04 | 1,823.28 |
| Elapsed time | 9,226.68 | 1,846.82 |

These are end-to-end measurements with different simulation and display workloads. The [native texture comparison](../course/README.md#tower-replay-results) isolates the wall rendering change. The DS image at the door still differs from the port.

To include the first tower fight and clear, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route duel --runs 3
```

This compares 14,517 gameplay ticks. The last 6,072 cover the tower from DS frame 15,657 through 21,728. As with `spire`, the benchmark excludes 3,012 ticks of map and entry transitions between courses. The native run must clear the tower with three door transfers, ten Star Coins, 17 regular coins, two bonus lives, no deaths and a time bonus of 19,600. The DS player runs the full simulation and both displays. The standalone player runs the supported gameplay systems and renders one view.

To benchmark the route through the first castle hall, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route castle --runs 1
```

The `castle` route measures 21,149 gameplay ticks in seven segments. It skips 6,868 ticks of map navigation and entry animations in the timing calculation. The last 1,988 ticks cover the castle hall up to the red door. The standalone player must arrive with 57 coins, thirteen Star Coins, two bonus lives, the checkpoint active, 456 seconds remaining and no deaths. This comparison stops before the castle boss. The two players still run different sets of game systems.

To time only the first castle hall, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route hall --native-gpu low-power --runs 2
```

Use `--native-actor-clears bounds` for the default attachment clear, `rows` for one strip per tile row, `spans` for four shorter strips per row, [`rectangles`](../course/README.md#clear-only-occupied-actor-tiles) for occupied tiles only or `retained` to reuse unchanged actors. [`retained-rectangles`](../course/README.md#retain-actors-and-clear-occupied-tiles) can also preserve stationary actors between separate changes. The harness verifies the requested clear mode and leaves the DS run unchanged. To compare the Vulkan modes directly, use [the course benchmark](../course/README.md#compare-actor-clears).

The DS player starts from a temporary clean save and replays the earlier courses on each run. Allow time for the first 30,229 frames before measurement starts. The benchmark measures DS frames 30,229 through 32,216 inclusive and checks that all 1,988 button masks match the standalone hall route. The standalone player starts directly in World 1-8 with fresh counters. It must reach the same door with 16 coins, one Star Coin and no bonus lives. Both tests finish before the boss fight. To include display and pacing costs, add `--window-height 1080`.

To include the bonus room and all three castle Star Coins, use

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route castle-stars --runs 2
```

The clean-save movie takes the same path through World 1-5, then uses the standalone controller sequence for DS frames 30,229 through 33,417 inclusive. Only these 3,189 ticks count toward the timings. Both players reach the closed boss door after two pipe transfers. The standalone run collects 20 regular coins. The original carries another 41 into the hall. The original also simulates both screens and additional systems, so these timings compare two different workloads.

To include the first castle fight, use `--native-route bridge` for the hall and fight together. The benchmark checks that its 4,223 controller masks match the end of `castle-clear`. A clean DS save plays through the earlier levels first. Timing for this segment covers frames 30,229 through 34,451 inclusive. Native play starts with fresh counters, so it finishes with 16 regular coins. Use `castle-clear` for all seven timed segments with carried counters and 23,384 gameplay ticks. It ends with 57 coins and thirteen Star Coins. Both native runs require a clear in area 3, a time bonus of 22,350 and no deaths.

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route bridge --runs 2
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route castle-clear --runs 2
```

#### World 2-1

The `desert` benchmark starts a clean DS save, plays the seven World 1 courses and allows 1,659 more frames for the castle exit, world map and desert entrance. It times DS frames 36,111 through 38,467 inclusive. The native run starts directly in 2-1 with fresh counters. The benchmark checks that its 2,357 controller masks match the end of `dunes`.

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route desert --runs 2
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route dunes --runs 2
```

For the three-Star-Coin route, use `desert-stars`. This benchmark starts at the same DS frame as `desert` and measures 2,381 updates through frame 38,491 inclusive. The extra 24 inputs belong to World 2-1. The movie ends before the walk to World 2-2. The native result must have all three Star Coins, 21 regular coins, 800 flag points and a time bonus of 13,100.

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route desert-stars --runs 2
```

The `dunes` benchmark times all eight segments, excluding 8,527 frames between courses. The native clear requires 81 coins, fourteen Star Coins, two bonus lives and zero deaths. Both native routes finish in area 2 at the end of the flagpole sequence. The original game still runs both DS screens and additional systems. Compare the reported timings as different workloads.

#### World 2-2

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route cloud --runs 2
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route cloud-run --runs 2
```

`cloud` measures 1,896 gameplay ticks starting at DS frame 39,348. A clean DS save reaches this point by clearing the first eight courses and spending another 880 frames exiting World 2-1 and entering World 2-2. The standalone run starts in World 2-2 with an empty coin counter. The measured inputs match the last segment of `cloud-run` exactly.

`cloud-run` measures all 27,637 gameplay ticks in nine segments. It excludes 9,407 DS frames between courses as well as the boot sequence. The native run finishes with 87 coins, fourteen Star Coins, two bonus lives and no deaths. Both routes check the checkpoint, Lakitu stomp, 100 flagpole points and 18,400 time bonus points. The DS runtime also runs the second screen and systems that the standalone port still lacks.

#### World 2-4 main exit

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route oasis --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route oasis-run --runs 2
```

`oasis` measures 3,382 ticks on the World 2-4 main path from DS frame 48,354 through 51,735. The native practice start has zero coins and finishes with two. The clean DS run carries six into the course and finishes with eight.

`oasis-run` measures 36,324 ticks across eleven clears. It excludes 4,200 boot frames and 11,212 map and transition frames, including 907 ticks after the World 2-3 exit. The linked native run finishes with eight coins, fourteen Star Coins and three extra lives. The last course includes the underwater passage, the switch wall jump, the raised sand and the flagpole. See [native coverage and limits](../course/README.md#world-2-4) when interpreting timing differences.

#### World 2 tower

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route wheels --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route wheels-run --runs 2
```

`wheels` measures the 4,575 ticks from DS frame 52,682 through 57,256 inclusive. The standalone practice start collects 23 coins. The DS reaches the tower with eight and ends with 31. The map takes 946 frames after the World 2-4 clear. The last locked frame holds Right and Run.

`wheels-run` times 40,899 gameplay ticks across 12 clears, excluding 4,200 boot frames and 12,158 map and transition frames. The linked native replay carries coins, Star Coins and extra lives through the tower. See [route coverage](../course/README.md#world-2-tower) for the mechanics and remaining differences.

Use `--native-route wheel-bonus` for the [two moving frames and second Star Coin](../course/README.md#world-2-tower-rail-frames). The fresh USA boot takes 5,469 DS frames for 5,466 gameplay inputs. The movie holds the preceding buttons on DS frames 56,321 and 56,322 at the upper door and on frame 57,121 before the boss drop. The ordinary `wheels` route skips these holds.

| First DS frame | Gameplay updates | First native update |
|---:|---:|---:|
| 52,682 | 3,639 | 0 |
| 56,323 | 798 | 3,639 |
| 57,122 | 1,029 | 4,437 |

The timing intervals omit just the three repeated frames. The corresponding player fields and course counters hold still across them. Without the two door holds, the fresh-boot replay misses the ceiling pipe and restarts. Without the final hold, the comparison first differs on update 4,437. Restoring a state partway through the Tower changes the transition timing. Use a fresh boot to reproduce these intervals.

#### World 2-5

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route blocks --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route blocks-run --runs 2
```

`blocks` measures the 2,247 gameplay ticks from DS frame 58,754 through 61,000 inclusive. On a clean USA boot the prompts, map walk and course entrance take 1,497 frames after the tower. The isolated native start collects 17 coins. The DS carries 31 in from the tower and finishes with 48.

`blocks-run` measures 43,146 ticks across 13 clears. The paired run excludes 4,200 boot frames and 13,655 transition frames outside the courses. It includes the in-course pipe waits. See [World 2-5 coverage](../course/README.md#world-2-5) for the upper exit and current limitations.

#### World 2-6

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route drift --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route drift-run --runs 2
```

`drift` measures 8,756 ticks from DS frame 62,140 through 70,895 inclusive. The DS movie inserts 1,139 frames of map navigation and entry after 2-5. The native player starts directly in 2-6. Both routes take the overhead pipe, ride the lifts, pop the cork and enter the exit pipe. The standalone replay finishes with 13 coins.

`drift-run` measures 51,902 gameplay ticks across 14 clears. Its DS run excludes the initial 4,200 frames and 14,794 intervening map and entry frames. The linked native run ends with 61 coins, 14 Star Coins and three extra lives. Both benchmark modes check the final position, view, transfers, 200-point flag grab and 6,200-point time bonus.

#### World 2 castle checkpoint

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route iron --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route iron-run --runs 2
```

`iron` measures 1,601 ticks from DS frame 72,079 through 73,679 inclusive. The movie crosses the map after 2-6 in 1,183 frames. Both paths pass the first castle door, reach the checkpoint in area 2 and finish with 470 seconds left. The isolated native player enters with an empty coin counter and collects 14 coins. The DS run carries 61 coins into the castle.

`iron-run` measures 53,503 gameplay ticks, including 14 complete courses and the same castle segment. It skips the first 4,200 frames and excludes 15,977 frames of map travel and level entry. The castle door transition is part of the measured gameplay. The checkpoint adds no course clear.

#### World 2 castle cannons and sand

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route barrage --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route barrage-run --runs 2
```

`barrage` measures 2,279 ticks from DS frame 72,079 through 74,357 inclusive. It continues the checkpoint input through a projectile stomp and the first sand switch. The isolated native run ends with 14 coins. The DS player carries 61 additional coins from the earlier levels.

`barrage-run` includes 54,181 gameplay ticks across the same 14 clears as `iron-run` and the longer castle segment. Both new workloads finish at (954, 409) in area 2 with 455 seconds left. Use the original `iron` and `iron-run` lengths when comparing against a build that predates these workloads.

#### World 2 castle boss corridor

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route tomb --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route tomb-run --runs 2
```

`tomb` starts at DS frame 72,079. It covers the second chain, the rolling balls, both sand switches and the large door to area 3. The native replay ends at (599, 464) with 17 coins. `tomb-run` reaches the same position with 78 coins after 55,540 gameplay ticks from World 1-1. Neither route includes the boss fight.

The clean DS replay covers frames 72,079–75,571 and 75,573–75,717 inclusive. Frame 75,572 repeats the previous gameplay state after the entrance drop. The recording holds the same button through that frame and the benchmark excludes it from timing. The two measured segments contain 3,493 and 145 frames. The earlier sand switch also repeats one display sample, but the following frame advances twice. Both frames count toward the total. The reference state for that intermediate tick was sampled between display frames.

#### World 2 castle boss and key

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route mummy --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route mummy-run --runs 2
```

The 5,268 updates in `mummy` cover the castle entrance, both switches, the doors, Mummipokey and the key exit. The DS measurements start at frame 72,079 for 3,493 frames and frame 75,573 for 1,775 frames. The standalone run finishes at (1012, 464) with 17 coins and a 21,200-point time bonus.

The [linked route](../course/README.md#world-2-castle-boss-and-key) measures 57,170 gameplay updates across 15 clears. The DS runs 77,348 frames including startup, 15,977 map and entry frames, and one repeated display frame. The headless benchmark passes each interval as `--segment SKIP FRAMES` to one software replay. Each skip is an absolute frame index from boot. The player checks ordered, non-overlapping ranges, restarts both CPU clocks for each range and reports RAM and LCD checksums outside the timed intervals. The harness checks every segment and weights results by measured frame count.

Rebuild `g3_play` with the updated benchmark script. The previous approach restarted the DS for each of the 16 intervals and emulated 664,648 frames per repetition. Both methods exclude the same frames from the timing results. Paced windows retain separate seeks so the display clock starts fresh for each interval.

#### World 3 Ghost House

Use `stairs` for the timed switch, eight jumps, downhill slide and pit crossing. Use `stairs-run` to include the preceding 19 clears. Both stop at the first interior door. The [`parlor` replay](../course/README.md#world-3-ghost-house) continues through the door, picks up the Super Mushroom in the side room and returns to the lower hall. Use `parlor-run` for the linked route. Both routes pass the hall Boos and hit the left block in the side room. The [right-block encounter](../course/README.md#boo-encounters) has separate simulation checks and falls outside these timing windows.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route gallery --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route gallery-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route stairwell --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route stairwell-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route haunt-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route shortcut-run --runs 2
```

After the 3-3 flag, the recording spends 952 untimed frames crossing the map and entering the house. The first playable input is at DS frame 100,327, counting from zero. The two [`pumpkin` routes](../course/README.md#pumpkin-rebounds) generate the same 103,627-frame recording. They time either the last 3,300 inputs or all 25 gameplay intervals. The final interval includes both side rooms, four stomps and the first Ghost House Star Coin.

The [`gallery` routes](../course/README.md#second-star-coin) extend this recording to 104,627 frames. The direct benchmark times the 4,300 inputs from frame 100,327 through 104,626. The linked benchmark measures 77,921 gameplay inputs across 25 intervals. Both finish on the upper landing at (1608, 960) after four door transitions and two Ghost House Star Coins. Neither route clears the house.

The [`stairwell` routes](../course/README.md#timed-door) continue the same recording to 106,227 frames. The standalone benchmark measures 5,900 updates from DS frame 100,327 through 106,226. The linked run measures 79,521 inputs over 25 intervals. Both end at (216, 960) in area 2, view 0 with five doors, two Ghost House Star Coins, 301 seconds remaining and no deaths. The fifth door leads to another room in the same course.

Use [`haunt` or `shortcut`](../course/README.md#ghost-house-exits) to time just the final course. Both recordings begin the house at DS frame 100,327. The normal exit runs through frame 107,752 and ends in area 3, view 0 with six doors, a 1-Up and 14,200 bonus points. The secret exit runs through frame 106,838 and ends in area 3, view 1 with five doors, 200 flagpole points and 14,950 bonus points. Both finish with two Ghost House Star Coins and no deaths. The benchmark checks the final view and rewards so a run to the other flagpole fails validation.

The two `parlor` routes generate the same 102,407-frame recording. Their final interval contains 2,080 inputs, including both door transitions. The `stairs` pair uses the first 1,047 of these. The shorter `foyer` pair uses the first 408 of those inputs and stops at the ledge below the stairs.

| Route | Timed gameplay updates | Intervals | Native coins | Native Star Coins | Native extra lives |
| --- | ---: | ---: | ---: | ---: | ---: |
| `foyer` | 408 | 1 | 0 | 0 | 0 |
| `foyer-run` | 74,029 | 25 | 9 | 16 | 4 |
| `stairs` | 1,047 | 1 | 10 | 0 | 0 |
| `stairs-run` | 74,668 | 25 | 19 | 16 | 4 |
| `parlor` | 2,080 | 1 | 10 | 0 | 0 |
| `parlor-run` | 75,701 | 25 | 19 | 16 | 4 |
| `pumpkin` | 3,300 | 1 | 18 | 1 | 0 |
| `pumpkin-run` | 76,921 | 25 | 27 | 17 | 4 |
| `gallery` | 4,300 | 1 | 18 | 2 | 0 |
| `gallery-run` | 77,921 | 25 | 27 | 18 | 4 |
| `stairwell` | 5,900 | 1 | 18 | 2 | 0 |
| `stairwell-run` | 79,521 | 25 | 27 | 18 | 4 |
| `haunt` | 7,426 | 1 | 18 | 2 | 1 |
| `haunt-run` | 81,047 | 25 | 27 | 18 | 5 |
| `shortcut` | 6,512 | 1 | 18 | 2 | 0 |
| `shortcut-run` | 80,133 | 25 | 27 | 18 | 4 |

A direct native run uses a fresh inventory. The DS reaches the house by playing through the earlier courses. The linked benchmark keeps all 24 intervals from `lagoon-run` and adds one for the Ghost House. Both `stairs` variants end at (1425, 1200) in area 1, view 0 with 377 seconds remaining and no deaths. The final ten coins come from the slide and the pit jump. Both `parlor` variants end as Super Mario at (1814, 1264) in the same hall after two door transfers, with 368 seconds remaining, no deaths and no course clear. The `pumpkin` routes return to (1920, 1264) with 354 seconds remaining, four door transfers and no deaths. The first Star Coin adds one to each total. Only the `haunt` and `shortcut` pairs clear the house.

#### World 3-3 underwater entrance

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route reef --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route reef-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route coral --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route coral-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route surge --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route surge-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route lagoon --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route lagoon-run --runs 2
```

All eight comparisons boot the DS program, clear World 3 Tower and enter the green pipe in World 3-3. The [native runtime](../course/README.md#world-3-3-underwater-entrance) can start at the beach. The direct benchmarks start at DS frame 94,606 from boot, counting from zero. Each times 268 beach and pipe updates, skips two repeated display frames and resumes at frame 94,876. Each longer swim retains the inputs of the previous one.

| Endpoint | Native route from the beach | Updates after the pipe | Native route from World 1-1 | Total linked updates |
| --- | --- | ---: | --- | ---: |
| First sign | `reef` | 332 | `reef-run` | 69,454 |
| First Star Coin and landing | `coral` | 1,492 | `coral-run` | 70,614 |
| Checkpoint and upper currents | `surge` | 2,036 | `surge-run` | 71,158 |
| Return pipe and beach flag | `lagoon` | 4,499 | `lagoon-run` | 73,621 |

The linked replays use 24 timed intervals. Map travel after the boss falls outside these intervals.

The `lagoon` variants share a 99,375-frame DS input recording. The direct benchmark covers 4,767 gameplay updates, including the return pipe and time bonus. The exit pipe needs no additional timing gap. Both end at (760, 224) in area 1, view 1, with two pipe transfers, one Star Coin from this course, 200 flag points, a time bonus of 20,700 and zero deaths.

On the tested USA replay, an instrumented melonDS run supplied 4,766 player samples. All matched the linked native route, including fixed-point position, velocity, form, coins, Star Coin count and timer. The DS unloads the player for one update at the return pipe. Camera origins matched on 4,583 of 4,767 updates. During the 184-update victory zoom, the port keeps the full 4:3 view. The comparison continued from checkpoints of the same boot and input history. These checks do not measure hardware performance or compare final DS pixels.

Both `surge` variants generate the same 96,912-frame DS recording from boot. The direct native run times 2,304 updates. The linked native run carries the earlier coins through the checkpoint and earns an extra life at the hundredth coin. Both end at (1712, 34) with 454 seconds left, the checkpoint active and the course unfinished. The native comparison checks all three conditions separately.

On the tested USA route, all 2,304 player and camera samples matched an instrumented melonDS replay. The underwater comparison from update 600 also matched 1,610 fish and 721 Blooper samples within drawing range. These checks cover a single input history.

The first sign leaves the native player with one coin from a direct start or 94 on the linked replay. The dive ends at (1224, 496) with four coins and one Star Coin from a direct start or 97 coins and 16 Star Coins on the linked replay. Both end in area 2 with zero deaths. The DS program runs both screens. The native player draws one 4:3 view with partial effects. Include those differences when reporting performance or energy measurements.

#### World 3 Tower climbing nets

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route fence --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route fence-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route dodge --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route dodge-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route doorway --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route doorway-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route loft --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route loft-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route tower3 --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route tower3-run --runs 2
```

The [native tower opening](../course/README.md#world-3-tower-climbing-nets) includes the first wide panel, the sparks and the net-climbing Koopas. The DS reference plays through World 3-2 and spends 1,000 frames on the transition to the tower. The first tower input is at frame 89,021 from boot, counting from zero. `fence` times the final 600 updates. `fence-run` times 65,497 updates across 21 gameplay intervals, excluding 4,200 startup frames, 19,920 transition frames and four repeated display frames.

Choose `dodge` to include the jump past the red climber. It times 700 updates starting at the same frame. The linked `dodge-run` measures 65,597 updates across the same 21 intervals. Both replay 89,721 DS frames from a fresh save. The native tests also check the alternate jump that hits the climber.

Choose `doorway` to time the first 1,600 tower updates, including the passage through the upper left door. Both players reach the next net in view 2. The DS reference runs 90,621 frames from boot. The linked `doorway-run` times 66,497 updates across 21 intervals. The door animation counts toward elapsed gameplay even while the level clock is stopped. The native tests also take the door back to the entrance room.

Choose `loft` to include the vertical climbing Koopas and the second door. Both players reach view 3 with 459 seconds left. The DS replay runs 91,261 frames from boot. The isolated route times the final 2,240 updates starting at frame 89,021. The linked `loft-run` measures 67,137 updates across 21 gameplay intervals. The native coverage test checks movement and the course clock against the replay on every tower update.

Choose `tower3` for all 3,957 tower updates, including the third door and the boss fight. The reference replay ends at frame 92,979 from boot, counting from zero. A fresh DS boot holds the arena transition for two extra display frames. The benchmark repeats the previous input for both frames and excludes them from timing so the jump still lands on the boss. The linked `tower3-run` measures 68,854 gameplay updates in 22 intervals. Both routes finish in area 2, view 0 after two hits, with zero deaths and a time bonus of 22,050.

In the USA replay the player record was available on 3,956 tower updates. Position, velocity, form, coins, Star Coin count and remaining time matched on all of them. On update 2,752 the screen is black and the camera has switched to the arena before the new player appears. The [native tests](../course/core_tests.cpp) check the camera and door state at that boundary. The replay also checked 5,449 visible net patrol samples.

The DS software renderer draws both screens. The native Vulkan player draws one 4:3 view. The original zooms out during the pipe launch while the port keeps its normal field of view. Compare timing on the same device, and report the renderer, scale and pacing settings with the results.

#### World 3-2 rocking mushrooms

Use the [native course player](../course/README.md#world-3-2-rocking-mushrooms) for the 2,899-update clear or the full 64,897-update sequence from World 1-1. For a shorter comparison, `treetops` and `treetops-run` still end at the checkpoint.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route skyway --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route skyway-run --runs 2
```

The fresh-save replay clears World 3-1 and enters World 3-2 on DS frame 85,122, counting from zero. The timer starts one update later. The checkpoint test ends on frame 85,861. The longer test reaches the castle on frame 88,020 with two stomps and no deaths. The isolated native run collects 11 coins and one Star Coin. The linked run finishes with 93 coins, 15 Star Coins and three extra lives.

Each linked comparison times 20 gameplay intervals. It excludes 4,200 startup frames, 18,920 world-map and entry frames, and four repeated display frames. Only the last interval contributes to `treetops` and `skyway` timing. The reference still plays through the earlier courses to reach World 3-2.

#### World 3-2 secret exit

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route skyway-secret --runs 2
```

The [native replay](../course/README.md#world-3-2-secret-exit) starts in World 3-2. The DS movie reuses the normal campaign through World 3-1, including four repeated display frames. The timed interval spans DS frames 85,122–87,872 inclusive.

A USA reference replay resumed just before course entry. Both players reached the castle at (5096, 1248) on update 2,751. The clocks and coin pickups agreed after accounting for 82 coins carried into the DS run. Fixed-point position matched on 2,147 updates. The differences cover updates 1,453–1,730 in the cloud chamber and 1,915–2,240 on the rocking mushrooms. The benchmark checks the native result and repeatability. The two players still have different graphics, audio and display workloads.

#### World 3-1 beach and underwater opening

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route shore --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route shore-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route shoal --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route shoal-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route jets --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route jets-run --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route coast --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route coast-run --runs 2
```

The DS boots from a fresh save. Its first movement update on the beach occurs at frame 79,296, counting from zero. The [standalone replays](../course/README.md#world-3-1-beach-and-underwater-opening) use the same gameplay inputs. Starting directly in World 3-1 resets the native counters. Both the DS and the linked native replay carry 78 coins, 14 Star Coins and three extra lives onto the beach.

| Beach route | From World 1-1 | Last location | World 3-1 updates | Linked updates | DS frames from boot |
| --- | --- | --- | ---: | ---: | ---: |
| `shore` | `shore-run` | First swim | 600 | 57,770 | 79,898 |
| `shoal` | `shoal-run` | Underwater checkpoint | 1,800 | 58,970 | 81,098 |
| `jets` | `jets-run` | Beyond the pipe currents | 3,000 | 60,170 | 82,298 |
| `coast` | `coast-run` | Beach flagpole and course clear | 4,828 | 61,998 | 84,127 |

The linked runs through `jets-run` measure 18 gameplay intervals. The full `coast-run` measures 19. Timing excludes 4,200 startup frames, 17,925 map and entry frames, one repeated frame in the World 2 castle and two extra frames while loading the underwater room. The final map transition takes 1,948 frames, including the save prompt and the turn north at the junction. Keep the last neutral frame before starting the beach controls. Starting a frame early changes when the player enters the pipe. After 219 beach updates the replay holds Down for two extra DS frames and resumes timing at frame 79,517. The return pipe adds one more loading frame at 83,445. Timing resumes at frame 83,446 for the last 681 updates through the flagpole. Always compare from a fresh boot because restoring an emulator state can change the loading delay.

#### World 2-3 main exit

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route drain --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route drain-run --runs 2
```

`drain` measures 5,305 gameplay ticks from DS frame 42,142 through 47,446. It covers both switches, the lower loop, the return to the surface and the goal. The standalone replay finishes with 19 coins, 800 flagpole points, 20,200 time bonus points and zero deaths.

`drain-run` measures 32,942 ticks across ten main-path clears, excluding 4,200 boot frames and 10,305 map and transition frames. It carries 87 coins into World 2-3 and finishes with six coins, fourteen Star Coins and three bonus lives. Both modes use the same DS movie. The standalone player renders one gameplay view and retains the full frame during the victory pose. The DS core also runs audio and the second screen.

#### World 2-3 secret exit

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route drain-secret --runs 2
```

The DS replay plays through World 2-2 from a clean save, then measures frames 42,142 through 46,476 inclusive. Both players receive 4,335 identical gameplay inputs for World 2-3. The route takes the high passage to the secret flag and skips the lower loop. The native run starts with fresh counters and finishes with 22 coins in area 1, view 2. The DS enters with 87 coins and rolls over to nine. Compare timings with care. The native player renders one view and implements part of the game. The melonDS software path runs the full DS program.

#### World 2-3 through the flooded passage

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route flood --runs 2
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route flood-run --runs 2
```

`flood` measures 3,424 gameplay ticks from DS frame 42,142 through 45,565. The player passes the checkpoint, presses the switch and swims through the right passage. The native run ends in World 2-3 area 2, view 2 at (1817, 1744) with nine coins, 432 seconds left, one pipe, two side exits and no deaths.

`flood-run` measures the same inputs across all ten gameplay segments, totaling 31,061 ticks. It excludes 4,200 boot frames and 10,305 intervening frames. The combined run carries in 87 coins, fourteen Star Coins and two bonus lives. It finishes with 96 coins. Use `drain-run` to continue to the main exit.

#### World 2-3 through the checkpoint

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route sewer --runs 2
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route sewer-run --runs 2
```

`sewer` measures 2,110 gameplay ticks from DS frame 42,142 through 44,251. Both programs use the same inputs and finish just past the checkpoint. The native benchmark checks the player position (1858, 304), 460 seconds left, one pipe, one side exit and view 1 of area 2. `sewer-run` adds the nine prior clears for 29,747 gameplay ticks, 87 coins, fourteen Star Coins and two bonus lives. The DS timings exclude the boot and map transitions. These are different workloads. The DS program runs both screens and the entire emulated console. The standalone program runs a subset of the game in C++ with a single Vulkan view.

The shorter `chute` replay measures 1,007 gameplay ticks from DS frame 42,142. The DS run boots from a fresh save, plays the nine preceding courses and excludes the 898-frame handoff after World 2-2. The isolated native run starts with fresh counters. Both sequences stop after the first swinging gate, before the checkpoint.

`chute-run` includes all ten gameplay segments (28,644 ticks). It excludes the 4,200 boot frames and 10,305 intervening map and transition frames. The native run ends in World 2-3 area 2 with 87 coins, fourteen Star Coins, two bonus lives, 483 seconds left and no deaths. This is a partial course. See the [standalone controls and verification](../course/README.md#world-2-3) for the supported path.

#### Earlier courses

To stop at World 1-5, run

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route sky --runs 1
```

The `sky` replay measures 19,161 gameplay ticks across six segments. It excludes 5,644 map and entry ticks. The last transition adds 1,106 ticks before World 1-5 begins at DS frame 26,397. The standalone run must finish at the castle with 41 coins, twelve Star Coins, two bonus lives and zero deaths. These checks cover one path through the springs, lifts and timed red coins. See the [ROM trace checks](../course/README.md#compare-with-the-original-game) for what matches the original game.

To stop at World 1-4, use

```sh
python3 renderer/play/benchmark.py --player build/play/g3_play --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --native-route ridge --runs 1
```

The `ridge` route uses 16,553 gameplay ticks. The replay declines the save prompt after the tower and starts the last 2,036 inputs at DS frame 23,255. The benchmark weights all five gameplay segments by length and excludes 4,538 map and entry ticks. The standalone player must reach the World 1-4 castle with 27 coins, ten Star Coins, two bonus lives and zero deaths. The flagpole awards 8,000 points and the timer adds 18,250. See the [ROM trace checks](../course/README.md#compare-with-the-original-game) for the limits of this comparison.

To include presentation in both measurements, add `--window-height` to a standalone comparison. Start with the short run, then add `--native-route relay` for two courses or `--native-route canopy` or `--native-route summit` for three.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 \
  --native-course build/linux/course/g3_course --window-height 1080 --runs 2
```

Both players display a single 4:3 view. The DS baseline uses the software renderer, muted audio output and SDL presentation with `--mode main`. It still emulates the audio hardware. The `--fast-seek` flag runs the unmeasured part of the recording without pacing, then resumes normal timing with the same inputs. The standalone port uses direct Vulkan presentation and reuses the last image on unchanged ticks. Its `rendered_frames` can be lower than the input count.

The benchmark checks the reported drawable sizes across players and both DS segments. Keep each window visible and leave its size and controls alone. The `sdl_driver` line identifies the reference presenter's backend. The `lower_frames` count tracks how often the DS showed the bottom LCD during the measurement. Check the Vulkan device name and the actual resolution if desktop scaling is enabled.

Use `process_cpu_us` to compare total CPU time per tick. The paired summary uses `paced_us` for elapsed time including sleeps and reports the resulting simulation ticks per second. The DS target is approximately 59.83 Hz. The standalone target is 60 Hz. The DS player's individual `fps` and `mean_us` lines exclude the pacing sleep. Use the paired summary for a comparison at gameplay speed. The two players still implement different amounts of the game. Measure energy separately on the target hardware.

### Compare presentation backends in the ROM player

To compare SDL and direct Vulkan presentation with the same DS simulation, keep the window size and display configuration fixed and run

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --compare-present --window-height 720 --runs 3
```

This runs the Vulkan renderer twice per pair, alternating SDL texture upload and direct Vulkan presentation. Every measured frame is presented. The test checks the rendering device, drawable size, frame counts, CPU mode and final RAM. Use the headless tests for image comparisons. The script requests uncapped presentation, although the compositor or driver may still impose a refresh limit.

- `main_cpu_us` measures the player thread's CPU time per measured frame.
- `process_cpu_us` sums CPU time across player and driver threads, including any software GPU workers. Both clocks exclude time asleep or blocked. They include input handling and the final queue drain.
- `mean_us` measures elapsed frame processing time, including waits. The median changes compare direct Vulkan with SDL. Negative values indicate less time per frame.

To compare two Vulkan builds on the same device, keep the older `g3_play` binary and specify it as the baseline. This is especially useful for measuring the cost of scaling. For example, to render each LCD at 512 × 384 run

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --scale 2 \
  --previous-vulkan /path/to/older/g3_play --runs 3
```

Both executables must support the same replay format, benchmark flags and output fields. The comparison requires matching device names, CPU modes, output sizes, final LCD pixels, frame counts, Vulkan frame counts and final main RAM checksums. Higher scales increase the resolution of 3D geometry. Vulkan shares the background and sprite calculations across samples in each DS pixel. The software path scales an already rendered 256 × 192 image, so use scale 1 for a like-for-like comparison with software.

For another level or ROM, record from boot through gameplay and press Escape to stop. Select the same frame range on both backends. For example, a recording of at least 5,100 frames can measure 600 frames after the first 4,500.

```sh
build/play/g3_play --rom "$rom" --record-input run.g3input
python3 renderer/play/benchmark.py --rom "$rom" --input run.g3input --skip 4500 --frames 600
build/play/g3_play --rom "$rom" --replay-input run.g3input --skip 4500 --frames 600 \
  --renderer vulkan --headless --dump vulkan.ppm
```

- Check the printed device name. Mesa llvmpipe uses the CPU. Record your CPU, GPU, driver, build, scale and power mode alongside the output.
- Both paths use the same JIT, audio processing, inputs, initial save and clock. Headless times include game execution, rendering and CPU-visible output for both LCDs. They exclude window presentation, recording I/O, frame pacing and startup. Offscreen Vulkan can queue three frames, with a drain before measurement and a timed drain at the end. Use `--sync` to force each readback to finish before proceeding. The reported p95 measures host frame processing time, including stalls on slot reuse. It is not input-to-display latency. Use `--timestamps` for the mean Vulkan command interval from upload through compositing on devices with timestamp support. Interactive timings include the selected presenter. Vulkan timestamp queries exclude the window pass. Reported FPS measures processing throughput.
- The baseline uses melonDS 1.1's synchronous software rasterizer inside this frontend. The results apply to this backend comparison only. The desktop frontend, threaded software and OpenGL have different costs.
- The script alternates run order and compares median mean frame times. A ratio above 1 favors Vulkan. It checks final main RAM and frame count, reports per-run 95th percentile times and flags final LCD RGB differences. Matching checksums alone cannot establish correctness for an entire run.
- Vulkan submits after the last visible scanline to overlap GPU work with vertical blanking. The player tracks 4 KiB background and sprite pages and reuses unchanged textures. The core supplies clipped, ordered DS polygons. The host batches compatible polygons and retains the previous batches when the geometry is unchanged. The vertex shader reconstructs clip coordinates, texture coordinates, colors and material flags. Headless readback maps the compositor output directly on devices with coherent, cached, host-visible device memory. Other devices use a transfer buffer for readback. Display capture, special display modes and bitmap sprites can trigger software fallback. Check `vulkan_frames` and `software_frames` in the measured interval. VRAM, palettes and sprite state are sampled at the first visible line. Register state is sampled per line. Mid-frame memory changes, mosaic effects, 3D edges, shadows and blending can differ. Use `--renderer software` for comparison if a scene looks wrong.
