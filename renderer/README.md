# Linux Vulkan G3 renderer

This C++20 library renders the DS 3D layer into an offscreen RGBA8 target on Linux x86-64. It accepts DS geometry register writes and packed geometry FIFO words. The standalone build uses generated test data and leaves the matching ARM9 build alone.

The Linux integration test compiles [the existing strip drawer](../src/main/textured_strip.cpp) with host register redirects, calls `DrawTexturedStrip` and checks pixels from Vulkan. The repository has no native host game loop. Running the full game would also require a runtime, resource loading, VRAM bank mapping, 2D background and OAM compositing, and presentation.

## Build and check

Use CMake 3.20+, a C++20 compiler, Vulkan headers including Vulkan-Hpp, the Vulkan loader, glslangValidator and a Vulkan 1.1 driver with a graphics queue and D32 depth support. Debian packages include `build-essential cmake ninja-build libvulkan-dev glslang-tools`. Mesa's `mesa-vulkan-drivers` includes a software implementation for headless checks.

From the repository root, run

```sh
cmake -S renderer -B build/renderer -G Ninja -DCMAKE_BUILD_TYPE=Release -DG3_NATIVE=ON
cmake --build build/renderer
ctest --test-dir build/renderer --output-on-failure
build/renderer/g3_bench --frames 1000
```

`G3_NATIVE` enables `-march=native`. Leave it off for a binary that travels between CPUs. For a decoder-only build, set `-DG3_VULKAN=OFF` in a separate build directory. This removes all Vulkan and shader tool dependencies.

With the Khronos validation layer installed, check synchronization and inspect the verbose output for diagnostics.

```sh
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation \
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT \
ctest --test-dir build/renderer -V
```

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
- Frame spans borrow decoder storage. `submit` copies the geometry before returning. Use `submit(frame, true)` followed by `pixels()` for a synchronous capture of the latest frame. The image is tightly packed RGBA8, top row first, at 256 × 192 times the integer scale (1–16). The span expires at the next submission. Normal submissions stay on the device. There is no swapchain or public GPU image export yet.
- The backend-independent [frame layout](include/g3/geometry.hpp) carries DS clip coordinates, texel coordinates, color, packed material state, 16-bit indices and ordered batches. A future Metal encoder can reuse this boundary. The Vulkan vertex shader handles the clip-space conversion. Metal has not been implemented.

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

Use the same Linux machine, physical GPU, driver, resolution, display lists, logical VRAM, camera and output requirements. Record the melonDS revision and renderer. Verify image agreement first. Instrument equivalent renderer boundaries on both sides, including or excluding readback on both. Disable frame caps, VSync and validation for timing. Alternate runs, record warm and cold results separately, and compare median throughput and tail latency. Include moving geometry, palette churn, transparency and multiple scenes. A whole-emulator FPS comparison requires a complete host runtime. The grid comparison alone cannot establish a speedup over melonDS.

## Fidelity boundaries

The decoder supports triangle and quad lists and strips, DS vertex encodings, matrix operations, basic per-vertex lighting, modulation and decal shading, all seven texture formats, wrap/flip, culling, depth and alpha blending. Textures and palettes are sampled from a single snapshot per frame. The cap is 65,535 input vertices per frame.

Transforms, lighting and blending use floating point. The backend uses Z depth and submission order regardless of swap flags. It lacks exact DS rounding, W buffering, polygon-ID rules, automatic translucent sorting, alpha-zero wireframes, toon and shadow modes, fog, edge marking, antialiasing, display control and geometry test/readback registers. Unsupported opcodes raise errors. Unsupported polygon effects are approximated or omitted. Validate representative captures before using results as a fidelity or performance baseline.
