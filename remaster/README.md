# SingleDeck

A Linux player and rendering project for *New Super Mario Bros.* on Nintendo DS. The game chooses the camera, movement, object states and timing. The renderer uses that frame’s tile, sprite and polygon data to place higher-resolution artwork. The visible playfield stays 4∶3. Menus and maps can use both screens.

**[Build Native 12](#native-linux-preview)** · [Emulated reference](#emulated-reference) · [Prepare artwork](docs/artwork.md) · [Development milestones](docs/milestones.md)

## Choose a build

| Path | Best use | Important limit |
| --- | --- | --- |
| [Native 12](native/README.md) | Testing the Linux x86 game process, terrain, actors and layer composition | Saves last only for the current session. The renderer still does substantial work on the CPU. |
| [Emulated reference](#emulated-reference) | Comparing the enhanced melonDS DS route with the stock core | The enhanced path requires a custom core and a local pack. This snapshot shares code with Native 12. |
| [Vulkan graphics development](https://github.com/Parm-1/nsmbds-remaster/tree/ff49c106dab5feae75001fda22c6abf57f670154/renderer) | Running [g3_play](https://github.com/Parm-1/nsmbds-remaster/tree/ff49c106dab5feae75001fda22c6abf57f670154/renderer/play), benchmarks and graphics traces | This independent branch runs the game through the melonDS 1.1 JIT. SingleDeck artwork is separate. |
| [Matching DS build](../INSTALL.md) | Rebuilding the original ARM9 program and checking matching progress | Uses its own tools and build directory outside SingleDeck. |

All commands below start in this directory. From the root of the repository, run `cd remaster` first. Use a local US cartridge dump with game code `A2DE` and SHA-1 `a22713711b5cd58dfbafc9688dadea66c59888ce`. Store it outside the checkout.

## Native Linux preview

Read [the toolchain requirements](native/README.md#rebuild-locally) before building. The game worker needs Linux x86-64 with multilib Clang, 32-bit C++ and libcrypto. The player needs Qt 6 and SDL2. Use a separate, clean checkout of the supported external port. The script checks the revision and compiles the game locally.

```sh
rom="/path/to/game.nds"
port="/path/to/VanillaDeluxeGodot"
git clone https://github.com/seiiimy/VanillaDeluxeGodot.git "$port"
git -C "$port" switch --detach 5cafcc009f448f38ead1d0ca6d5fadf8d33cd987
./native/build.sh "$port" "$rom"
./play-native.sh "$rom" --stock
```

The cartridge argument enables the title and new-game smoke replays during the build. After preparing the [Illustrated pack](docs/artwork.md), start a temporary session on the world map.

```sh
./play-native.sh "$rom" --new-game
```

Wait for the camera to settle. Press Right and then X to enter 1-1. Use F4 to check the presenter and tick rate. Vulkan can present and blend the layers. Game logic, DS geometry rasterization and most material processing still run on the CPU. OpenGL and software presentation are also available.

## Emulated reference

The launcher builds on Linux with Git, CMake 3.18+, a C++17 compiler, Qt 6.2+ Widgets, OpenGL and OpenGLWidgets, SDL2 and a build tool. For a first boot, use the stock path. The helper uses curl, unzip and sha256sum to fetch and check a pinned Linux x86-64 melonDS DS release. Set `SINGLEDECK_CORE` to use an existing compatible core.

```sh
rom="/path/to/game.nds"
./run.sh --stock "$rom"
```

For the v145-style enhanced path, prepare [the Wii pack](docs/artwork.md) under `local-packs/wii`. Build the [patched renderer](core-build/README.md) and put its library next to the frontend. These commands also work if you skipped the stock launch.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 4 --target singledeck
./core-build/build-current.sh build/core
cp build/core/build/src/libretro/melondsds_libretro.so build/singledeck-obj-v1.so
./play-player.sh "$rom"
```

Use `./compare.sh "$rom"` with that same build to split the emulated view between the original and enhanced artwork. The reference script requests the high-resolution mode and keeps the DS player model. The historical v145 build was a separate reference. The shared source here includes later integration work and loads the 1-1 plant positions from the supplied cartridge.

## Controls

| Action | Input |
| --- | --- |
| Move, jump, run | Arrow keys, X, A |
| Show the touch panel while playing | Hold Tab or L2 |
| Use the reserve item | Space or right trigger |
| Change screen layout | F2 or right stick click |
| Change picture mode | F3 |
| Toggle fullscreen | F11 |
| Leave fullscreen or close | Escape |

## Coverage

World 1-1 is the main comparison course. The native replays cover the start, enemy and item encounters, the vine route and the underground detour. Some sequences, including shell recovery and the course finish, still need live review. The 1-2 gallery and bonus room were checked using direct room selection. Other worlds have partial coverage from the emulated renderer. Unsupported scenes and missing materials can fall back to original artwork.

The art direction combines the original DS view and colors with selected Wii surfaces, poses and scenery. The current meadow uses the full grassland atlas. The underground pass joins stone faces and preserves the independently scrolling DS arch and light planes. See [the milestones](docs/milestones.md) for the evolution of the visual work.

## Find the implementation

| Area | Entry points |
| --- | --- |
| Window, input, layouts and reserve | [Player](main.cpp), [layout](layout.h), [reserve sampling](reserve_sample.h) |
| Course recognition and material binding | [Course index](course_index.h), [material guide](docs/materials.md), [power-up guide](docs/power-art.md) |
| Native game exchange and presentation | [Shared structures](native/wire.h), [game worker](native/worker.cpp), [backend](native/backend.cpp), [Vulkan view](native/vulkan_view.cpp) |
| Art and scene assembly | [Actors](actors.cpp), [scenery](spawn.cpp), [native composition](native/remaster.cpp), [surface sampling](native/wii_surface.h) |
| Local artwork inputs | [Archive guide](docs/artwork.md), [Wii pack builder](import-u/wii_pack.py), [legacy converters](import-u/README.md) |

## Verify a change

The [native replay guide](native/README.md#underground-rooms) describes input routes, captures and the LCD, audio and state digest. Compare matched ticks before judging a visual change. The digest checks the game output. Check the enhanced images separately for edge continuity, occlusion and placement.

For the frontend, run the two cartridge checks after configuring `build` above.

```sh
cmake --build build --target course_index_test material_catalog_test
./build/course_index_test "$rom"
./build/material_catalog_test "$rom"
```

## Source and local files

This directory contains source, compatibility fingerprints, rendering parameters, documentation and conversion tools. Keep cartridge dumps, disc archives, extracted models and textures, generated packs, saves, replay captures and compiled objects local. The ignore file covers the usual output paths. Check staged files before publishing.

The launcher includes [libretro's API header](third_party/libretro.h). Both builds use [xBRZ 1.8](https://github.com/atheros/xbrzscale/tree/a2d8dce723e8fab548bf8460b46eeebfc64abca6/xbrz) under its [GPLv3 license](https://github.com/atheros/xbrzscale/blob/a2d8dce723e8fab548bf8460b46eeebfc64abca6/xbrz/License.txt). [CMake](xbrz.cmake) fetches that revision into the local build directory. To build offline with a checkout of that revision, pass `-DFETCHCONTENT_SOURCE_DIR_SD_XBRZ=/path/to/xbrzscale` to the frontend CMake command or set `SD_XBRZ_SOURCE=/path/to/xbrzscale` for the native build.

This source snapshot includes no linked binaries. It leaves project licensing decisions with the authors and makes no grant for combined binaries or game data. The [core patches](core-build/README.md) target melonDS DS and melonDS. The native worker builds against [VanillaDeluxeGodot](https://github.com/seiiimy/VanillaDeluxeGodot/tree/5cafcc009f448f38ead1d0ca6d5fadf8d33cd987) in a separate directory. See each upstream project for its terms.
