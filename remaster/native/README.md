# SingleDeck Native 12 · Linux preview

[Project guide](../README.md) · [Build instructions](#rebuild-locally) · [Local artwork](../docs/artwork.md) · [Known limits](#current-boundaries)

The 32-bit Linux game process sends the two LCDs, scene observations and PCM audio to a 64-bit Qt player. The player returns pad and touch input. It presents the scene with Vulkan, OpenGL or Qt’s software painter. The game process uses a pinned external port. The player and renderer build from this checkout. Keep the matching DS build, the separate Vulkan graphics experiments and the emulated reference independent of this build.

Run the examples from the `remaster/` directory after building.

**All progress here is temporary.** Closing the window discards the in-memory save. Only the original US A2DE dump with SHA-1 `a22713711b5cd58dfbafc9688dadea66c59888ce` is supported. The worker checks it before boot. Use the first command for a regular title boot or the second for a new session on the world map.

```sh
./play-native.sh "/path/to/game.nds"
./play-native.sh "/path/to/game.nds" --new-game
```

Wait for the map camera to settle, then press Right and X to enter 1-1. Use the arrow keys to move, X to jump, A to run, Tab to peek at the lower display, F11 for fullscreen and Escape to leave fullscreen or close. The title path and world-map shortcut are separate checks. The shortcut bypasses the title, file menu and intro.

## Native scenery

Illustrated mode (F3 cycles pictures) uses the local pack at `local-packs/wii`. Set `SINGLEDECK_ART` to use another pack directory. Pass `--stock` to skip the native art capture and use the regular LCD filters. Missing packs and unsupported display states also use the LCD path.

The 32-bit game rasterizes the same latched geometry at 8× immediately after its original 1× render. It captures the pre-polygon scene, visible ownership, BG2/3 underlays, tile pages and palette, and counter underlays from the scanline renderer. Two shared slots allow the 64-bit player to composite the previous completed tick while the worker writes the next one. An art-enabled session buffers one tick of LCD and audio together across filter changes. Stock playback stays synchronous. Empty transparent bands are skipped only in the 8× view, with edge reach, clear image and fog eligibility considered. At 1080p and in the CPU presenter each 4× artwork pixel resolves four geometry samples from this tick. Uncovered samples pass through the scenery. The DS second-target rule controls opacity independently of sample coverage. The meadow lighting curve from `display_color.h` is applied to covered color before compositing. The native course identifier enters the same terrain and scenery renderer as the reference. The compositor draws the 1024×768 scenery in a centered 4:3 viewport. A 3840×2160 output has 2880×2160 active pixels. No camera extension or interpolation between simulation ticks is used.

For the player shadow, the generated copy of sys_wide.cpp captures the two contact bits together at draw time. The software compositor requires a visible player, nearby visible polygon ink, a 1:1 terrain transform and a matching BG2 receiver. It projects the world foot using the captured BG2 origin. The contact hint alone cannot identify the surface. Unsupported or hidden receivers can omit the shadow.

Scenery color adjustments run at pack load on straight RGB, preserving alpha. The 1-1 anchors are cloud cyan, castle masonry and roofs, leaf greens, and the gold and peach hills. They stay fixed as the camera moves. Sky smoothing uses the tagged DS ramp and backs off at replacement edges. The SDR target uses black sidebars during enhanced play.

To save paired original and enhanced images of the opening, jump and first scroll, run the replay twice. Compare the two printed digests of the original LCDs, PCM and scene state. The art replay checks the draw-side contact at rest, in flight and on either side of landing. The PNGs exclude the separate Qt UI, including the reserve circle.

```sh
proof=$(mktemp -d)
SD_PROOF="$proof" build/native-linux/current/native-run "/path/to/game.nds" 1110 --new-game
build/native-linux/current/native-run "/path/to/game.nds" 1110 --new-game
```

## Performance and animation

The player probes for hardware Vulkan before creating its window when built with Qt’s Vulkan support. Use `--opengl` to select the previous presenter, `--vulkan` to require the hardware probe at startup or `--cpu-display` for software. F4 shows the active presenter and tick rate. The probe respects a valid `QT_VK_PHYSICAL_DEVICE_INDEX`. Automatic selection tries OpenGL if the probe fails. Qt makes the final device selection when it creates the widget. If that selects a software device or Vulkan rendering fails after window creation, the player can continue the temporary session on the software display.

The CPU still runs the game logic, rasterizes DS geometry and builds the high-resolution materials. Vulkan uploads changed images into reusable textures and samples and blends them into the final window. The transfer buffers stay mapped across frames with one buffer per in-flight slot. Qt’s standard texture upload remains available if a mapping or texture layout is unsuitable. The player sends the playfield, foreground and small UI panels separately and keeps the touch geometry in logical window coordinates.

When the physical 4:3 viewport can fit at least 1536×1152 pixels, the GPU presents the scenery and a separate 8× foreground. The player retains the polygon samples, samples the enemy atlas at 8× and paints front items last. The transparent crop follows the occupied area each tick. When detailed cave stone is present, the foreground uses the full 2048×1536 surface (12 MiB). Contact shadows stay on the scenery. Smaller windows and dense transition masks covering at least 8,192 DS cells use the combined 4× frame. Workers process interleaved four-line bands so a pipe and several actors near the floor share the CPU work. Static enemy samples use a bounded cache keyed by atlas revision, pose, orientation, texel, lighting and scale. Per-frame shell matrices bypass the cache. Clipping, priority and subpixel placement stay live.

For the proof commands in this guide, add `SD_DETAIL=1` to force the 8× path for every image in a run, including the smaller exports. Omit the variable for the 4× control. Proofs use Qt’s raster painter. Use a player capture to check GPU filtering.

Normal playback disables the diagnostic Classic draw list and its texture and mesh export. The original hardware capture, input, both LCDs and sound stay live. Run the proof commands with `SD_PLAYBACK=1` to exercise this path. The default replay still requires the Classic payload. Compare the LCD, audio and game-state digests across modes.

Set `SINGLEDECK_TIMINGS=1` to log a rate every 60 ticks. The target is 59.826 game ticks per second. The counter measures completed ticks. Display cadence and physical scanout require separate measurements. The player scales independent groups of rows concurrently and skips hidden touch LCD scaling during enhanced play. An illustrated session trades one tick of latency for parallel simulation and composition.

The generated main OAM code retains the fractional X coordinate of unscaled, scrolled entries before the game rounds to an integer. The hardware upload order and six attribute bytes bind that fraction to the visible slot. Walking enemies use quarter-pixel positions. Other submission paths are outside this correction. The Goomba walk keeps a stable canvas with the first cel's one-pixel OAM offset compensated in local space.

The optional Native 10 Koopa set reads the Wii joint tracks and retimes the walk to the DS footfalls and head movement. Regenerate it from the local extracted archive with the command below.

```sh
PYTHONPATH=import-u python3 -m grounded.stride74 /path/to/nokonokoA.brres.json local-packs/wii/grounded/native10 --ds-cycle
```

The 110 local meshes use separate planted-foot tracks with shorter steps, lower arms and a transition into the music gesture. A scratch-only music pulse verified the left-facing gesture. Natural triggering and the mirrored gesture still need a gameplay check. Set `SINGLEDECK_KOOPA_MOTION` to a directory with a complete set for a local comparison. The default v145 pack stays in place. The native loader falls back to the Native 08 motion set and then the existing pack if the new set is absent or incomplete.

## Native enemy rendering

The scanline renderer records the winning sprite at each opaque write, alongside tile data, effective palettes, transforms and the background under the winner. The player matches these observations against the v145 pose library. It removes recognized original ink before scenery scaling and samples the locally rendered Wii poses at 4× or 8×, respecting polygon priority. The game still chooses movement, collision and animation timing. A fixed color adjustment on detailed Koopa walk poses and the meadow lighting pass keep the grade stable across frames.

The regular Goomba uses the compressed Wii pose for the stomp. Floating points retain their DS artwork. Changed palettes, unstable sprite slots, complex blends and upper sprites whose removal would expose discarded sprite pixels can also retain DS art. Enemy contacts use eligible pose samples before final occlusion, so overlapping actors can still have imperfect shadows. Set `SINGLEDECK_NATIVE_SPRITES=1` to keep DS sprites while viewing the enhanced scenery.

The longer route checks for walking Goomba ink at ticks 1160 and 2042, the compressed pose throughout 2043–2073, its removal at 2074, and walking Koopa ink at 2390. These checks concern paint calls. Inspect the exported PNGs for final visibility. The two digests should match.

```sh
proof=$(mktemp -d)
SD_PROOF="$proof" build/native-linux/current/native-run "/path/to/game.nds" 2400 --enemy-route
build/native-linux/current/native-run "/path/to/game.nds" 2400 --enemy-route
```

Run 1,900 ticks with `--goomba-turn-route` to stop short of the pipe and check both pivot poses and the return to walking. Both routes export the pipe at tick 1640.

After the 2,400-tick enemy route, run `python3 native/palette.py "$proof"` with Pillow installed to compare fixed regions of the original and enhanced frames. It verifies reference frame identity first, then reports the difference in mean encoded RGB channels and the hue of those means. This measures sampled artwork before display scaling. It cannot measure panel response or validate a display profile.

## Underground rooms

The 1-1 pipe room, the 1-2 gallery and the 1-2 bonus room fit the local Wii `Pa1_chika` stone to the live DS foreground. The DS still determines the 16×16 layout, solid cells, camera and object priority. The renderer grades the Wii colors toward the DS palette at pack load. Four corner treatments per direction and six flat faces vary with map position. They stay fixed during scrolling. The horizontal edge reaches the contact line, and both halves of a slope share a single lighting curve measured from the diagonal.

The nine surrounding tile IDs, including the center, identify a cached face. Joining happens before enlargement. Only the color difference at each solid joint is corrected, over three Wii texels per side. The surface filter uses nearby color differences to estimate intermediate tones within a facet. It reduces the contribution from samples across a sharp edge and keeps the original transparency at the silhouette. This keeps chips, shadows and angular breaks distinct. An open corner uses the same nearest source from either side. Faces are prepared in parallel at 128×128 and resolved to 64×64 for the 4× composite. At 4K the separate 8× foreground carries opaque stone. The 4× composite retains partially covered contours, contact shadows and HUD marks.

To refresh just the cave materials in an existing local pack, supply an extracted Wii `Stage/Texture` directory containing `Pa1_chika.arc` and `Pa0_jyotyu_chika.arc`. Run this from the project root with Pillow installed.

```sh
PYTHONPATH=import-u python3 -B -c 'from pathlib import Path; import sys, wii_tiles; wii_tiles.import_cave(Path(sys.argv[1]), Path("local-packs/wii"))' "/path/to/Stage/Texture"
```

If the stone atlas is missing or a mapped cell lacks a Wii equivalent, the player can filter the live DS stone with its neighboring pixels. The four brick poses, sixteen question poses and used block load together from the Wii strips. Incomplete strips keep the prior block set.

The backdrop still comes from the DS. The distant gallery wall uses the pre-BG3 capture. The closer arch uses the pre-BG2 capture. At the arch boundary a seven-tap coverage filter combines the two planes, keeping the distant light visible behind the near stone. The renderer filters the planes independently and keeps four fractional bits until the final, scroll-anchored rounding step. The pipe rooms have one background plane. The foreground mask and depth order remain live even when the camera holds and the lighting fields can be reused.

The two underground bonus rooms use ten live DS texture pages apiece for the pipe shafts, collars and metal joints. Their addresses and palettes differ in 1-2. Eight pages use the Wii pipe material with the ceiling and exit orientations applied in texture space. Two use the Wii joint while retaining the DS corner cutouts. Missing materials fall back to the decoded DS pages. Geometry, lighting, depth testing and draw order remain live. Rebuild both player and game together for exchange version 12, which carries the pipe joint in the shared surface data.

The player follows the main engine when the game routes it to the bottom LCD. The 1-1 controller replay enters the pipe, crosses the underground room and returns above ground. Compare the two digests and inspect ticks 2920, 3000, 3160 and 3400. The 1-2 gallery and its bonus room were also checked with separate test-only course selection.

```sh
proof=$(mktemp -d)
SD_PLAYBACK=1 SD_DETAIL=1 SD_PROOF="$proof" build/native-linux/current/native-run "/path/to/game.nds" 3430 --pipe-route
SD_PLAYBACK=1 build/native-linux/current/native-run "/path/to/game.nds" 3430 --pipe-route
```

## World 1-1 materials

With a full [local meadow atlas](../docs/artwork.md#refresh-terrain), the player reads the four oriented DS tile words in each complete BG2 cell. [The material selector](meadow_wii.h) chooses the matching Wii turf, slope, wall or soil and keeps its variation fixed to the map. The dirt uses four uninterrupted bands to avoid repeated clusters of three pebbles. [The surface filter](wii_surface.h) joins neighboring faces before enlargement. Older packs retain the DS profile with local grass detail.

The 8× meadow pass binds the v145 collar and shaft material to verified upright pipes. Star Coins keep the DS face, reflection, spin and depth. The high-resolution pass subdivides the outer rails and bevel before the depth test. Clipped and unrecognized coins retain the original mesh. Regular BG2 coins interpolate the four verified poses.

The castle image and pennants share a transform anchored at the lawn. The DS removal mask and path remain fixed. The two scrolling sky planes use the same independent filtering as the gallery. In the opening, the full BG1 horizontal scroll register controls cloud placement and variation. The climb filter requires a repeating green BG2 stalk and leaves the moving bud with its original pose. The extended route hits the vine brick, returns to the stalk, climbs, enters the bonus room and walks along the cloud. It checks the room, height and motion across the transition using ordinary controller inputs.

```sh
proof=$(mktemp -d)
SD_PROOF="$proof" SD_PLAYBACK=1 SD_DETAIL=1 build/native-linux/current/native-run "/path/to/game.nds" 3400 --vine-route
SD_PLAYBACK=1 build/native-linux/current/native-run "/path/to/game.nds" 3400 --vine-route
```

Inspect ticks 2600, 2860, 2950, 3130, 3230 and 3370 in the proof directory. The illustrated horizon follows the climb. The sky room retains the live cloud-floor deformation and the timing of the red coin ring. The renderer rounds the ring before rasterization.

## Moving blocks and power-ups

A hit block uses its own winning cells, pose and affine scale. Eligible moving faces restore their underlay before scaling. The emerging Fire Flower anchors the stem and aligns the cap to the first visible DS row. A separate test-only start near the last 1-1 Star Coin checked both the mushroom and the Fire Flower. The background capture reads the scenery under an opaque item before the block covers it, so its hidden pixels cannot enter a filtered ridge. Each power-up is identified from the submitted tiles and effective palette. The renderer restores background samples only under matching winners, then paints the item behind or in front of BG0 according to draw priority. Ambiguous overlaps or mixed priority can keep the DS image. A score update can precede removal of the mushroom by one tick.

```sh
proof=$(mktemp -d)
SD_PROOF="$proof" build/native-linux/current/native-run "/path/to/game.nds" 1390 --item-route
build/native-linux/current/native-run "/path/to/game.nds" 1390 --item-route
```

Compare LCD, PCM and state digests. The route checks the hit face at tick 1207, mushroom samples from 1216 through 1325, their absence at 1326, and the score and power transition. Inspect the image pairs for actual placement.

## Rebuild locally

The Vulkan option requires Vulkan headers and loader, a Vulkan-enabled Qt 6.8+ build with matching GuiPrivate headers, and Qt ShaderTools. Development and hardware checks used Qt 6.12.0. Rebuild after changing Qt because its private rendering interfaces can change. Set `SD_VULKAN=OFF` before running `native/build.sh` for the OpenGL and CPU build. The local artwork library uses `-march=native` with floating-point contraction disabled. Set `SD_TUNE_HOST=OFF` for a generic x86-64 artwork library. These switches leave the separate 32-bit game ABI unchanged.

Requires Linux x86-64 with glibc, 4 KiB pages, SSE4.2, multilib Clang (tested with 23.1.5), i386 C++ runtime and OpenSSL libcrypto, GNU binutils, Qt 6 Widgets/OpenGLWidgets, SDL2, CMake, Ninja, Git, tar and Python 3. Use a separate unmodified [v1.0.3 checkout](https://github.com/seiiimy/VanillaDeluxeGodot/tree/5cafcc009f448f38ead1d0ca6d5fadf8d33cd987). It must contain the pinned source. The shared frontend lives in the parent directory of this guide. No prior SingleDeck checkout is required. CMake fetches the pinned xBRZ source. For offline builds, set `SD_XBRZ_SOURCE` to the absolute path of your [local xbrzscale checkout](../README.md#source-and-local-files).

```sh
native/build.sh /path/to/VanillaDeluxeGodot "/path/to/game.nds"
```

The second argument enables cartridge validation, a 1,500-tick title test and a 1,110-tick new-game replay. Without it the build runs the synthetic test only. A successful build switches the separate `build/native-linux/current` link. You can also rerun the route independently.

```sh
build/native-linux/current/native-run "/path/to/game.nds" 1110 --new-game
```

The object builder compiles 966 game and 18 platform C/C++ units. Its report separately identifies 68 upstream assembly or replaced entries outside that count. The partial linker adds the port's x86 data table, auxiliary objects and hardware modules. It translates COFF aliases and groups initialized storage, zeroed storage and constructors for 93 game groups. It keeps guest C++ lifetime hooks distinct from the host. The separate Linux host uses cooperative contexts with guarded stacks, a fixed test clock and a narrow fallback for the register division fault observed in title particles.

One step owns the shared frame until the reader has copied it. A Unix packet socket carries pad, touch, tick and acknowledgement. A size-sealed anonymous file carries both screens, LCD routing, PCM samples, scene state and, for diagnostic runs, a Classic graphics block with zero added width. No emulator or Godot process is required. The smoke replay checks the scene, timer sequence, player displacement and jump height and that audio contains nonzero samples. The synthetic fixture checks controlled pixel placement and line metadata across restarts.

## Current boundaries

- The native preview covers scenery, static tiles, counters, supersampled original polygons, meadow lighting and player contact on supported surfaces. The 1-1 mushroom and question block have a verified route. Other item types, alternate OAM uploads, music turns and the full v145 GPU effects need more validation or integration. Shell and recovery poses have rendering paths but lack a verified gameplay route. Some translucent overlaps retain original LCD resolution. The terrain snapshot assumes stable BG2 pages across the frame.
- Tested on the first map, the vine and sky room, and the pipe route in 1-1. The elevated fence and course finish still need an uninterrupted gameplay check. The 1-2 checks used direct course selection. No full campaign, controller hardware, speaker output, long-session performance or frame-for-frame simulation parity claim.
- Single-player only. No rollback, save states, network, persistent saves or real-time clock. Unsupported arithmetic or low-memory accesses may still stop the worker. Replaying an input sequence is not proof of identical physics.
- Keep external source, generated objects, binaries and cartridge content private. The upstream [license notes](https://github.com/seiiimy/VanillaDeluxeGodot/blob/5cafcc009f448f38ead1d0ca6d5fadf8d33cd987/README.md#L157-L163) distinguish the port from the decompiled game source. No redistribution rights are assumed.

The next comparison should align the native and v145 opening zoom by simulation events, compare camera and player poses, and check shell handling and item coverage before replacing the reference renderer.
