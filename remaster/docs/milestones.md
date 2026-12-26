# SingleDeck development history

## From launcher to Illustrated · launch–v10.1

SingleDeck began as a Linux launcher for New Super Mario Bros. on Nintendo DS. It used a Qt window to bring both screens together while melonDS DS ran the game. By v2 it had layouts for menus, maps and courses, a live reserve shortcut and three picture modes. V3 added a 4× GPU mode and shared the emulator's OpenGL texture with the display.

V4 replaced the first World 1-1 Goomba's walk and stomp with poses from a locally imported Wii U model. Edge halos in the early overlay led to a scanline hook for the scenery behind the sprite and a separate high-resolution composite in v5–v7. V8 applied the approach to the opening scenery. V9 extended it through 1-1, added walking and turning Koopas, and routed the action to the main view when gameplay moved to the touch LCD.

## From World 1 to selected rooms across the game · v11–v55

V11 moved the import workflow to Wii models and textures, using DS colors and silhouettes to fit the original scene. V12–v16 brought art passes to the underground rooms, 1-3's mushroom platforms and the World 1 tower, including Dry Bones. V17 introduced shared rendering based on the live course header, with a fallback for ambiguous rooms.

V22 added an optional 8× grid for 3D rendering. V23–v32 treated selected desert skies and pyramids, water, poison, forests, snow, cliffs, sky courses and lava. V33–v55 extended the work to menus, touch panels, course counters, coins, pipes, flagpoles and course-clear lettering. By v55 the overworld scenery pass reached all eight world maps. Course coverage varied by room.

## One-screen play and renderer consolidation · v57–v123

V57 drew recognized enemy poses as live meshes and offered a split comparison from one emulation session. V58–v60 joined cave stone and reconstructed independently scrolling cave lighting. V65 made an uncropped 4:3 view the default course layout, with an on-demand lower-screen overlay and live reserve access. Animation revisions revisited the balance between Wii poses and DS timing for turns, shell recovery and musical gestures. V80 made rounded, palette-matched DS bricks the default, and v81 removed the displaced lighting samples that caused halos around high-contrast edges.

The v89 cartridge material catalog gave moving platforms stable identities across memory uploads, then grew to cover blocks and pipes. V101 resolved ten rooms that shared headers. Later passes refined haunted-house exteriors and eight star rooms. V113 cached repeated sprite matches, v116 separated scene lighting from display grading, and v120 shared power-up identities between the world and reserve. The v120 replay matched 1,682 comparison images against v119.

## The v145 emulated reference · v124–v145

V124–v125 tested a Wii player mesh driven by projected DS landmarks. Occluded landmarks and ambiguous idle poses prompted v126 to restore the DS model and animation, including hand and shell placement. Later passes refined grassland foliage and contact shadows. V139 resumed from v137 after the v138 soil experiment was paused. V142 tracked independent scenery planes through the opening zoom, v143 recovered cave facet detail, and v145 corrected inverted Koopa shell placement.

## Native Linux previews · Native 01–12

Native 01 booted a supported US cartridge in a separate 32-bit Linux game process feeding the 64-bit Qt player. Native 02–05 added live scenery, supersampled geometry, sprite ownership, and overlapping game and rendering work. Native 06–09 progressed from GPU presentation to a cropped 8× foreground on large displays and an optional Vulkan compositor with reusable upload buffers. Native 10–11 followed 1-1 through the pipe, reworked 1-2 cave stone and lighting, and checked selected routes and captures.

Native 12 retained the full Wii grassland atlas for local imports, joined turf and soil across neighboring tiles, recovered shading within painted cave facets, and reconstructed both sides of the gallery arch from separate DS light planes. The native preview uses temporary progress. The documented gameplay checks cover selected routes. The 1-2 checks used direct course selection, and the Vulkan timing samples measured application submissions on an isolated desktop.
