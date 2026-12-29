# Linux Vulkan graphics runtime

The [native ports and remaster](../README.md#native-ports-and-remaster-options) share a Vulkan renderer on Linux. Vulkan composites DS 3D graphics with tiled backgrounds and sprites. The ROM player and graphics samples support a dual-screen native layout and a full-screen remaster layout. Each LCD keeps its 4:3 aspect ratio. The renderer exposes the second surface for the planned remaster overlay. The standalone course player currently presents one 4:3 view.

For live gameplay, build [g3_play](play/README.md). It boots a local DS ROM using the melonDS 1.1 core and supports real-time Vulkan rendering, keyboard and stylus input, audio, saves and repeatable gameplay benchmarks. For a single view that follows the 3D scene across screen changes, use `--mode main`. The complete campaign has yet to be tested.

The standalone [g3_course](course/README.md) port combines selected decompiled routines with a portable C++ simulation. Start World 1-1 with `--play` and press Enter after each clear to continue. The [continuous replay](course/README.md#world-3-1-beach-and-underwater-opening) verifies 16 consecutive clears across 86 main-world course slots. Use `--play --route coast-run` to replay all 16 courses or `--play --route coast` for World 3-1 alone. Continue to the World 3-2 checkpoint with `--play --route treetops-run`.

| Practice area | Direct start | Replay |
| --- | --- | --- |
| Tower and boss | `--course 1-7` or `--course 1-7-2` | `--route duel` |
| World 1 castle and bridge | `--course 1-8` or `--course 1-8-3` | `--route castle-clear` |
| [World 2-1](course/README.md#world-2-1) | `--course 2-1` | `--route desert` |
| [World 2-2](course/README.md#world-2-2) | `--course 2-2` | `--route cloud` |
| [World 2-3](course/README.md#world-2-3) | `--course 2-3` | `--route drain` |
| [World 2-4](course/README.md#world-2-4) | `--course 2-4` | `--route oasis` |
| [World 2 tower](course/README.md#world-2-tower) | `--course 2-8` | `--route wheels` |
| [World 2-5](course/README.md#world-2-5) | `--course 2-5` | `--route blocks` |
| [World 2-6](course/README.md#world-2-6) | `--course 2-6` | `--route drift` |
| [World 2 castle checkpoint](course/README.md#world-2-castle-checkpoint) | `--course 2-9` | `--route iron` |
| [Castle cannons and sand](course/README.md#world-2-castle-cannons-and-sand) | `--course 2-9` | `--route barrage` |
| [Castle boss corridor](course/README.md#world-2-castle-boss-corridor) | `--course 2-9` | `--route tomb` |
| [Mummipokey and castle exit](course/README.md#world-2-castle-boss-and-key) | `--course 2-9` | `--route mummy` |
| [Beach pipe and first swim](course/README.md#world-3-1-beach-and-underwater-opening) | `--course 3-1` | `--route shore` |
| [Fish schools and checkpoint](course/README.md#world-3-1-beach-and-underwater-opening) | `--course 3-1` | `--route shoal` |
| [Underwater pipe currents](course/README.md#world-3-1-beach-and-underwater-opening) | `--course 3-1` | `--route jets` |
| [Swim, return pipe and flagpole](course/README.md#world-3-1-beach-and-underwater-opening) | `--course 3-1` | `--route coast` |
| [Rocking mushrooms and checkpoint](course/README.md#world-3-2-rocking-mushrooms) | `--course 3-2` | `--route treetops` |

The World 1 tower and castle replays include their preceding courses. Append `-run` to `cloud`, `drain`, `oasis`, `wheels`, `blocks`, `drift`, `iron`, `barrage`, `tomb`, `mummy`, `shore`, `shoal` or `jets` to replay from World 1-1. Use `--route dunes` for the sequence through 2-1. Later levels, alternate routes, enemies, cutscenes, menus, map navigation, audio and saving remain incomplete in the standalone port.

Vulkan shades changed 8 × 8 tiles and composites the original coin and clock graphics over scrolling terrain. During room changes it [rebuilds only affected bands of the terrain atlas](course/README.md#measure-terrain-atlas-updates). The vertex shader rotates platforms, bends stems and ropes and animates the lava surface. The optional [rectangle clears](course/README.md#clear-only-occupied-actor-tiles) let one indirect Vulkan draw initialize the occupied actor tiles. For large windows Vulkan [checks which native pixels changed](course/README.md#reduce-window-shading-during-camera-movement) before scaling the view. The CPU reuses comparison lists when the same tiles need checking. A compute shader groups adjacent tiles, trims unchanged background pixels and builds indirect draws for both the background and detailed characters. An [optional split mode](course/README.md#test-split-background-rectangles) reduces background shading at 1080p and above at the cost of more quads. The [pixel test](course/README.md#verify-incremental-rendering) compares incremental rendering with full redraws, including all 21,149 ticks of the `castle` route. The [paired benchmark](play/README.md#benchmark-on-a-linux-gpu) compares the standalone run with the melonDS software core, either headless or [in matching windows](play/README.md#compare-the-two-players-in-a-window). The standalone Vulkan player also runs on [Linux ARM64](course/README.md#linux-arm64). The [portable core](course/README.md#portable-core) builds without Vulkan or SDL.

The separate `g3_linux` sample compiles the project's [strip drawer](../src/main/textured_strip.cpp) and [OAM builder](../src/main/screen_oam.cpp) against generated data. The sample also plays [graphics traces captured from melonDS](capture/README.md). It does not execute the game's main loop, load a ROM or implement the game's file system, overlays, audio and input logic. The original matching ARM9 build is unchanged.

## Build and check

Use CMake 3.20+, a C++20 compiler, Vulkan headers including Vulkan-Hpp, the Vulkan loader, glslangValidator and a Vulkan 1.1 driver with a combined graphics/compute queue, RGBA8 storage image support and D32 depth support. Debian packages include `build-essential cmake ninja-build libvulkan-dev glslang-tools`. Install `libsdl2-dev` before configuring to enable windowed playback. Mesa's `mesa-vulkan-drivers` includes a software implementation for headless checks.

From the repository root, run

```sh
cmake -S renderer -B build/renderer -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_NATIVE=ON
cmake --build build/renderer
ctest --test-dir build/renderer --output-on-failure
build/renderer/g3_linux --frames 300
build/renderer/g3_linux --mode native    # two stacked screens
build/renderer/g3_linux --mode remaster  # primary screen, borderless full-screen
```

`G3_NATIVE` enables `-march=native`. Leave it off for a binary that travels between CPUs. For a decoder-only build, set `-DG3_VULKAN=OFF` in a separate build directory. This removes all Vulkan and shader tool dependencies.

With the Khronos validation layer installed, check synchronization and inspect the verbose output for diagnostics.

```sh
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation \
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT \
ctest --test-dir build/renderer -V
```

Set `G3_TEST_WSI=x11` or `G3_TEST_WSI=wayland` on a Vulkan-capable display to extend `presentation_pixels` with live swapchain tests. This covers transitions between software frames, layered native gameplay, scaled readback, dual LCDs and individual screens. On devices with timestamp queries, also set `G3_TEST_TIMESTAMPS=1` to test the GPU window tile count across moving and disappearing actors.

### Check shader portability for iPad

On a Linux build machine with the Vulkan dependencies above, install `spirv-tools` and `spirv-cross` for this optional target. From the repository root, run

```sh
cmake -S renderer -B build/shaders -G Ninja -DG3_IOS_SHADERS=ON
cmake --build build/shaders --target g3_ios_shaders
```

The target uses the same GLSL files and preprocessor definitions as the Vulkan library. It validates each SPIR-V module for Vulkan 1.1 and translates it into Metal Shading Language 2.3 for iOS. Look in `build/shaders/ios-shaders/` for the paired `.spv` and `.metal` files. Each entry point has a unique name such as `g3_changes`, `g3_splitChanges` or `g3_changedVertex`.

This checks source translation. A native Metal backend still needs Apple SDK compilation, resource bindings, pipeline setup, presentation and on-device image and energy measurements.

## Display modes

| Option | Layout | Default presentation |
| --- | --- | --- |
| `--mode native` | Top LCD above bottom LCD, 2:3 combined | Resizable window |
| `--mode remaster` | Primary LCD only, 4:3 | Borderless full-screen |

**F11** toggles full-screen without switching layouts. Combine a mode with `--window` or `--fullscreen` to override its default. On their own, `--window` opens native mode and `--fullscreen` opens remaster mode. Omitting all display options runs the headless benchmark.

Both presenters fit each complete 4:3 LCD inside the drawable and leave black bars outside. Nearest-neighbor sampling preserves the original tile colors. A fractional enlargement can give adjacent source pixels different widths by one display pixel. Stylus input uses the same viewport and excludes the bars. In full-screen mode the renderer follows the desktop resolution. Use `--window-height` to request a resizable 16:9 window at one of these sizes.

| Window height | Drawable at 1× display density | Single LCD | Each LCD when stacked |
| --- | --- | --- | --- |
| 720 | 1280 × 720 | 960 × 720 | 480 × 360 |
| 1080 | 1920 × 1080 | 1440 × 1080 | 720 × 540 |
| 1440 | 2560 × 1440 | 1920 × 1440 | 960 × 720 |
| 2160 | 3840 × 2160 | 2880 × 2160 | 1440 × 1080 |

`--scale` controls internal rendering independently of the display size. The default of 1 minimizes GPU work and retains every original LCD pixel at the sizes above. Higher values increase 3D detail and memory use. For example, `--scale 2` selects a 512 × 384 internal grid per LCD. Scaling cannot add source detail to a 2D tile.

`g3_linux` animates a generated tile grid, moving sprites and 3D strips by default. In the SDL2 window, the arrow keys move the strips, Space pauses and Escape exits. The window normally reads both LCDs directly from the Vulkan compositor through a swapchain pass. The SDL dummy driver uses the streaming texture path for tests. Use headless mode for throughput measurements.

For a host integrating the renderer, fill a [Display](include/g3/display.hpp) with logical background, object and palette memory, per-scanline registers and OAM. Allocate it on the heap. Supply an already decoded geometry frame and call

```cpp
renderer.submitScreens(frame, display, true);
auto gameplay = renderer.pixels();
auto secondary = renderer.secondaryPixels();
```

Both spans are independent RGBA8 planes of the same dimensions. The primary follows the physical top LCD through screen swaps. Native mode displays both surfaces in LCD order. Remaster mode displays the primary alone. The remaster can consume the secondary plane or the original display data. Capture is optional. For headless measurements, omit the final `true` and both CPU accessors.

The compositor evaluates 8 × 8 groups of native DS pixels. It intersects two 128-bit coverage masks to find sprite candidates. At higher resolutions, all samples in a DS pixel share the same tile, sprite, window and priority calculations. The shader inserts the 3D layer into the top two candidates separately for each sample so transparency, geometry edges and blending retain the selected resolution.

When the main engine is on top, each frame slot retains the lower LCD and its corresponding sprite attributes. If only sprite attributes change, the compositor refreshes the rectangle enclosing both old and new sprite locations for that slot. Changes to palettes, tile data, scanline state, shared affine matrices or screen routing trigger a full refresh. A lower LCD with 3D geometry always receives a full refresh.

The shader supports regular 4/8-bit text maps, affine and extended tiled backgrounds, indexed and direct-color bitmap backgrounds, regular and affine tiled sprites, extended palettes, window masks, alpha effects and master brightness. It approximates some rounding and 3D alpha operations. Missing cases include bitmap sprites, mosaic, large and special display modes, capture feedback and mid-frame VRAM, OAM or palette changes.

## Feed a frame

```cpp
#include <g3/vulkan.hpp>

void render(g3::Geometry &geometry, g3::Vulkan &renderer,
            std::span<const g3::Word> fifo,
            std::span<const std::byte> changedTexture,
            std::span<const std::byte> changedPalette) {
    renderer.writeTexture(0, changedTexture);
    renderer.writePalette(0, changedPalette);
    geometry.write(0x04000350, 0x001f0000); // opaque black
    geometry.fifo(fifo);
    renderer.submit(geometry.frame());
    geometry.nextFrame();
}
```

- Keep both objects alive across frames. Use a single producer. Supply **logical** texture and palette offsets in bytes. Writes affect the next submission. Only change the ranges that need updating. Empty spans are fine.
- Stream packed FIFO data in chunks, including splits inside a matrix. Direct writes use the full MMIO address. Complete each command before switching ports. End the input at `SWAP_BUFFERS` or an explicit frame boundary. `nextFrame()` retains registers and matrices. Recreate the decoder after a malformed stream.
- For host-compiled C++ draw functions, link `g3_ports`, include the generated `g3_ports.hpp` before project headers and bind a `g3::Capture` for the duration of the call. CMake derives the addresses from [registers.h](../include/registers.h). Only the selected write ports are redirected. SDK reads, DMA and functions taking register addresses need host implementations. See [the integration fixture](tests/strip_source.cpp) and [its caller](tests/strip.cpp).
- Frame spans borrow decoder storage. `submit` copies the geometry before returning. Use `submit(frame, true)` followed by `pixels()` for a synchronous capture of the latest frame. The image is tightly packed RGBA8, top row first, at 256 × 192 times the integer scale (1–16). The span expires at the next submission. Normal submissions stay on the device. With a window, `present` samples the composited LCD image on the GPU. Each slot and swapchain image pair reuses its recorded presentation commands until the layout, source, image or window size changes.
- The backend-independent [frame layout](include/g3/geometry.hpp) carries DS clip coordinates, texel coordinates, color, packed material state, 16-bit indices and ordered batches. A future Metal encoder can reuse this boundary. The Vulkan vertex shader handles the clip-space conversion. Captured and live DS frames use a packed polygon stream with 16-bit polygon and point indices. A separate vertex shader reconstructs the vertex attributes directly from those records. Metal has not been implemented.

## Performance and replay

Adjacent draws with compatible viewport, culling, depth and blending state merge in submission order. Varying texture addresses or palette bases do not force descriptor changes. A single-format batch specializes the shader and a mixed batch uses its generic path. Pipelines are cached per device lifetime and created on first use. Three fence-protected slots reuse mapped geometry buffers and offscreen targets. A single device-local storage buffer holds logical VRAM. Updates coalesce dirty 4 KiB pages and skip transfer barriers on unchanged frames.

```sh
python3 renderer/compare.py build/renderer/g3_bench --runs 5 --frames 600 > build/benchmark.json
build/renderer/g3_bench --scale 4 --frames 1000 --timestamps
build/renderer/g3_bench --replay build/captures/frame --frames 1000
```

The built-in grid has 768 textured tiles with alternating materials, 3,072 vertices and 1,536 triangles. The comparison alternates one batched draw and 768 separate draws of the same decoded geometry. It checks the device, draw counts and captured RGBA checksum before reporting the ratio of median run times. Use Python 3.9+. The comparison isolates Vulkan draw overhead.

Replay consumes one self-contained list in `PREFIX.fifo` (little-endian uint32 packed words, up to 16 MiB) and nonempty raw logical VRAM images `PREFIX.tex` (up to 512 KiB) and `PREFIX.pal` (up to 96 KiB). Short images are zero-filled at the end. Each iteration starts at default decoder state. Put captures under the ignored `build/` directory. Capturing a list from another runtime requires instrumentation there.

The benchmark captures once, warms 32 frames, drains the queue and measures decoding separately. Timed frames include decoding, upload, command recording and submission. They exclude startup, presentation and pixel readback.

| Metric | Interpretation |
| --- | --- |
| `decode_us` | Mean CPU time to prepare the frame without Vulkan |
| `submit_loop_p50_us`, `submit_loop_p95_us` | CPU loop percentiles including waits to reuse slots |
| `drained_mean_us`, `offscreen_fps` | Wall time including the final drain divided by frames, and its reciprocal |
| `device_interval_us` | Optional mean top-to-bottom timestamp interval, including any queue overlap or stalls. Requires timestamp support and can perturb throughput. |

### Comparing against melonDS

See [Capture and replay](capture/README.md) for the instrumented software-renderer baseline. Use the same Linux machine, physical GPU, driver, resolution, display lists, logical VRAM, camera and output requirements. Record the melonDS revision and renderer. Verify image agreement first. Instrument equivalent renderer boundaries on both sides, including or excluding readback on both. Disable frame caps, VSync and validation for timing. Alternate runs, record warm and cold results separately, and compare median throughput and tail latency. Include moving geometry, palette churn, transparency and multiple scenes. A whole-emulator FPS comparison requires a complete host runtime. The grid comparison alone cannot establish a speedup over melonDS.

## Fidelity boundaries

The decoder supports triangle and quad lists and strips, DS vertex encodings, matrix operations, basic per-vertex lighting, modulation and decal shading, all seven texture formats, wrap/flip, culling, depth and alpha blending. Textures and palettes are sampled from a single snapshot per frame. The cap is 65,535 input vertices per frame.

Transforms, lighting and blending use floating point. The backend uses Z depth and submission order regardless of swap flags. It lacks exact DS rounding, W buffering, polygon-ID rules, automatic translucent sorting, alpha-zero wireframes, toon and shadow modes, fog, edge marking, antialiasing, display control and geometry test/readback registers. Unsupported opcodes raise errors. Unsupported polygon effects are approximated or omitted. Validate representative captures before using results as a fidelity or performance baseline.
