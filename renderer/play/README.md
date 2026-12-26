# Linux DS player and gameplay benchmark

`g3_play` boots an uncompressed local Nintendo DS cartridge dump. The Linux x86-64 frontend uses SDL2 and the project's Vulkan renderer. The melonDS 1.1 core runs the ARM programs through its JIT and handles DS timing, cartridge access, geometry processing and audio. The game's main loop still runs as DS code. The player builds independently of the matching decompilation and the graphics trace tool.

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

## Play

```sh
rom="/path/to/your game.nds"
build/play/g3_play --rom "$rom"
build/play/g3_play --rom "$rom" --mode remaster --scale 2
build/play/g3_play --rom "$rom" --renderer software
```

Native mode stacks two 4:3 LCDs. Remaster mode shows the top LCD full-screen at 4:3, leaving the overlay to the separate project. Hold Tab to view and use the lower LCD in remaster mode. Both surfaces continue to render. Use `--window` or `--fullscreen` to override either default. `--scale` changes internal resolution. Start at 1 for comparisons.

| Host control | Action |
|---|---|
| Arrow keys | D-pad |
| Z / X | A / B |
| A / S | X / Y |
| Q / W | L / R |
| Enter / Right Shift | Start / Select |
| Left mouse button on bottom LCD | Stylus |
| Space / F11 / Escape | Pause / toggle full-screen / exit |

To jump into World 1-1 with the USA release, run the following from the repository root. This replays the startup sequence at uncapped speed and hands control to you at frame 4,200. Your regular save stays untouched.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --play
```

For a custom starting point, use `--input run.g3input --skip N --play` in place of `--world-1-1 --play`. The player enables live controls after the first N recorded frames. To combine this with other display settings, invoke `g3_play` directly with `--replay-input run.g3input --skip N --take-over`.

Normal play writes a separate `<filename>.nds.g3.sav` alongside the ROM after the game saves. Dirty saves flush about once per second and on clean exit. Use `--fresh-save` for a temporary blank save. Recording, replay and headless runs never write progress back. Recordings embed the starting save and four bytes per frame for buttons and stylus. Keep these files private. Output files for recordings and screenshots must be new.

The player uses FreeBIOS, generated firmware and a fixed initial clock for repeatability. Use `--mute` to silence audio, `--unlimited` for uncapped silent playback and `--interpreter` to diagnose JIT issues. Only single-player DS mode is supported. Multiplayer, microphone, DSi, add-ons and host storage for homebrew are unavailable.

## Benchmark on a Linux GPU

Run the following with the USA A2DE release listed in the project README. The preset starts a temporary new game, enters World 1-1 and times 450 frames of running and jumping after 4,200 frames of boot, intro and navigation. It only generates controller inputs and uses your own ROM.

```sh
python3 renderer/play/benchmark.py --rom "$rom" --world-1-1 --runs 3
```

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
- Both paths use the same JIT, audio processing, inputs, initial save and clock. Headless times include game execution, rendering and CPU-visible output for both LCDs. They exclude window presentation, recording I/O, frame pacing and startup. Offscreen Vulkan can queue three frames, with a drain before measurement and a timed drain at the end. Use `--sync` to force each readback to finish before proceeding. The reported p95 measures host frame processing time, including stalls on slot reuse. It is not input-to-display latency. Use `--timestamps` for the mean Vulkan command interval from upload through compositing on devices with timestamp support. Interactive timings include SDL presentation. Reported FPS measures processing throughput.
- The baseline uses melonDS 1.1's synchronous software rasterizer inside this frontend. The results apply to this backend comparison only. The desktop frontend, threaded software and OpenGL have different costs.
- The script alternates run order and compares median mean frame times. A ratio above 1 favors Vulkan. It checks final main RAM and frame count, reports per-run 95th percentile times and flags final LCD RGB differences. Matching checksums alone cannot establish correctness for an entire run.
- Vulkan submits after the last visible scanline to overlap GPU work with vertical blanking. The live player tracks 4 KiB background and sprite pages, reuses unchanged textures and maps the compositor output directly on devices with coherent, cached, host-visible device memory. Other devices use a transfer buffer. Display capture, special display modes and bitmap sprites can trigger software fallback. Check `vulkan_frames` and `software_frames` in the measured interval. VRAM, palettes and sprite state are sampled at the first visible line. Register state is sampled per line. Mid-frame memory changes, mosaic effects, 3D edges, shadows and blending can differ. Use `--renderer software` for comparison if a scene looks wrong.
