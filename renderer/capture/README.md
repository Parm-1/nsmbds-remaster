# Capture and replay gameplay graphics

Use this path to test frames from your own local DS session. The optional recorder builds inside a dedicated checkout of [melonDS 1.1](https://github.com/melonDS-emu/melonDS/tree/1.1). The Linux player has no dependency on melonDS. Only the capture build needs the emulator.

## Record

Install the [Linux build dependencies for melonDS 1.1](https://github.com/melonDS-emu/melonDS/blob/1.1/BUILD.md) and [build the Vulkan runtime](../README.md). From this repository's root, run

```sh
mkdir -p build/captures
git clone --branch 1.1 --depth 1 https://github.com/melonDS-emu/melonDS.git build/melon-src
python3 renderer/capture/instrument.py build/melon-src
cmake -S build/melon-src -B build/melon -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/melon --target melonDS
```

The script checks the pinned commit (`b86390e`) and a clean `src/GPU.cpp`, then edits only that file in the local emulator checkout. It inserts an absolute include path. Keep the two source trees in place during builds. The instrumented checkout is for local testing.

First run `build/melon/melonDS` without capture variables. Select the **software** 3D renderer, disable threaded software rendering, save the settings and close the emulator. Then run

```sh
G3_TRACE="$PWD/build/captures/scene.g3trace" G3_SKIP=600 G3_FRAMES=120 build/melon/melonDS
```

Load your own game and play or load a prepared save state. Recording starts after the specified number of emulated frames, counting from when the GPU begins rendering. Adjust the skip for the scene. Use one instance and keep the renderer settings fixed. The recorder prints `G3 capture complete` when finished. Use a new filename for each run. Existing files are never overwritten. Traces include game graphics and reference pixels. Keep them local. This repository ignores `*.g3trace`.

## Inspect and measure

```sh
build/renderer/g3_linux --trace build/captures/scene.g3trace --mode native
build/renderer/g3_linux --trace build/captures/scene.g3trace --mode remaster
build/renderer/g3_linux --trace build/captures/scene.g3trace --verify
build/renderer/g3_linux --trace build/captures/scene.g3trace --frames 1200
build/renderer/g3_linux --trace build/captures/scene.g3trace --frames 1200 --timestamps
```

Native mode stacks both LCDs. Remaster mode displays the primary LCD full-screen. Each LCD keeps its original 4:3 shape. Press F11 to toggle full-screen within either mode. Headless replay defaults to one pass. With a larger frame count the sequence loops from a cleared state. The player loads the trace before timing. Captures are limited to 36,000 frames and about 2 GiB of decoded records. Use shorter runs if memory use is high.

- `--verify` runs a separate untimed pass at native resolution. It compares both output planes against the software renderer. `rgb_mae` is mean absolute channel error on a 0–255 scale. `pixels_over_8_percent` is the percentage of pixels with any channel off by more than eight. Investigate discrepancies before interpreting speed.
- `drained_mean_us` includes replay state updates, polygon conversion, GPU submission, composition and the final drain. Headless mode warms up to 32 frames. No window, readback or verification is included in headless timing. `loop_p95_us` measures submission-loop latency, including waits for frame slots.
- `captured_software_render_mean_us` sums wall time around the non-threaded software 3D render, sprite passes and both engines' scanline draws, averaged over the replayed frames. This includes timer overhead. Writing the capture, emulated CPU execution and frontend presentation fall outside those intervals. Compare on the same machine with validation and frame caps disabled. The reference already writes CPU-visible output while Vulkan keeps its timed output on the device.
- `--timestamps` adds a separate Vulkan timestamp interval. Compare repeated runs with and without timestamp collection. Check the device name. llvmpipe is a CPU implementation.

These measurements describe rendering costs. They cannot establish whole-game FPS, an advantage over other melonDS backends, or native gameplay performance. No gameplay logic runs during replay.

## Capture boundary

The recorder samples per-line display registers, snapshots flattened graphics memory after the first scanline, records the software reference planes at the end of the visible frame and writes changed 4 KiB pages plus the current polygon list. Geometry has already passed through the emulator's transform, clipping, culling and ordering stages. The player reconstructs clip coordinates from final XY, Z and W. This bypasses the raw FIFO decoder in both timing paths. The standalone `g3_bench` measures FIFO work separately.

The format is little-endian and versioned by its header signature. See [trace.hpp](../include/g3/trace.hpp) for bounds and layout. The reader rejects incomplete records, oversized counts, invalid polygon lengths and unordered page indices. A frame snapshot cannot preserve mid-frame memory writes. Other fidelity limits are listed in the [renderer documentation](../README.md).
