# Cartridge materials

SingleDeck keeps the simulation and DS capture intact. The optional enhanced renderer applies art to the presentation draw. The A2DE revision 0 catalog covers two moving mushroom caps, their stem, five resources for the flying question block, ten green pipe pages and the two halves of a pipe fitting.

## From file to frame

1. At cartridge load, [the shared NitroFS reader](../cartridge_files.h) locates file ranges for the course index and [material definitions](../cartridge_materials.h). The loader accepts standalone BTX0 textures and embedded TEX0 sections of BMD0 models. It checks dictionary entries, byte ranges and both payload signatures. For named resources in either container it resolves texture and palette names independently. The enemy and polygon_unit directories are validated separately. The named file identifies the original art. Its live texture page can differ from the dictionary format because the game sets sampler flags.
2. [The backend](../backend.cpp) registers an array once through [the optional ABI](../core-build/MaterialABI.h). The core copies the verified payloads and retains no ROM pointers. A non-null empty array keeps the platform materials native. Block compatibility is described below. Null detaches the frontend on shutdown, restoring compatibility with an older client. An older core without this entry point continues using its own lookup logic.
3. At each graphics upload, [the catalog](../core-build/MaterialCatalog.h) discards the previous bindings. During the existing polygon inspection pass it considers referenced pages with the expected format and polygon attributes. It compares the live palette and image bytes against the cartridge copies. A texture can move between valid mapped banks. An overwrite, ambiguous mapping, split resource or mismatched palette cannot reuse an old binding. Positive and negative results share the same frame lifetime.
4. The renderer keeps the original capture before rendering enhanced polygons. The private vertex stream selects a shader using the verified binding. No material ID is written into DS memory. The method does not intercept the game's file reads or change simulation code.

## Flying block

| Cartridge resource | Presentation |
| --- | --- |
| `pata_block.nsbmd` red face and `I_hatena_pata.nsbmd` impact face | Layer 0, same red artwork across the model change |
| `pata_block.nsbmd` gold face | Layer 1, first frame of the stationary question block |
| `I_hatena_block.nsbmd` spent face | Layer 2, stationary spent artwork |
| `pata_block.nsbmd` wing | Filtered live wing texture |

The game selects the model, pose and timing. There is no impact timer in the frontend. At pack load, `Spawn::blockFaceLayers` assembles three 120 × 120 premultiplied RGBA layers for `singledeck_set_block_faces_v1`. The renderer uploads the array when first needed after a revision change. Separate layers keep wrapped UVs inside each face.

With the array and at least one recognized block resource, the catalog owns the family. Missing entries stay native. With no registered block entries, the renderer retains the older red and wing checks for platform-only clients. Older cores and incomplete arrays use the single-face upload when available.

## Green pipes and fittings

The ten named pages of `polygon_unit/I_dokan.nsbtx` select left and right halves or upper and lower halves of five surfaces. The order is stem, upright rim, ceiling rim, horizontal stem and left-facing rim. All ten require a verified green palette and the Wii sheet. They use the same color grade, reflection and rounded bevel in each orientation. The DS stem mask and mesh lighting remain in charge of the silhouette and shading.

The two `I_do_kanagu` pages use DS colors and can render without the Wii sheet. Their seam filter reads both halves even when only one appears on screen. The lower page must lie 256 image bytes and 32 palette bytes after the upper page. The renderer checks the bytes and bank bounds of both at those relative offsets before accepting either. A moved pair can still match. If only one moves, both stay native.

Clients that register no pipe entries keep the previous matcher. As soon as a pipe entry is accepted, the catalog owns the family. Missing entries then stay native. The renderer rejects unrelated page formats using a bit mask before the full comparison. Sharing a bit never establishes a match.

## Coverage at the display boundary

A white polygon can have exactly the same RGB666 value as a white sprite behind it. In Illustrated mode the nearest compositor carries the background weight in the private framebuffer alpha byte. The display shader consumes this before resolving each sample onto the HD scene.

| Byte | Meaning |
| --- | --- |
| 96 | The 3D sample fully covers an underlying OBJ sprite in a normal or fade draw, or in mode 4 with no background contribution. Preserve it even when its color matches the fallback. |
| 97–126 | The original background supplied (byte − 96) / 32 of the mixed color. Subtract that contribution before filtering. |
| 255 | No explicit coverage information. Use the existing color comparison for compatibility. |

The original scene and HUD exclusions still apply. The lifted player and actor tests have separate ownership logic. Keep coverage decisions with the compositor that knows the layer order. Never infer a material from these bytes.

## Adding art

For an asset that uses an existing style, add a verified entry to the cartridge table. Keep filenames and signatures in the frontend. Keep shader flags and sampler constraints in the renderer. Several assets can share one style. The red and green caps share their geometry and reflection model while sampling different live palettes.

Use the DS silhouette, registration point, material boundaries, motion and palette as references. Use Wii assets for surface detail where available. Compare the mean hue and RGB over equivalent visible areas before display grading. Inspect edges and highlights separately, including clipped poses. Apply common lighting and CRT at the display stage to avoid baking display effects into individual textures.

The current catalog handles the measured I4 and I8 pages. Compressed pages, animated palettes, sprites and background tiles still use their existing paths. Extending a format requires checking the producer's addressing and palette rules before adding a decoder.

## Verification

Build the optional target from the configured frontend build and give it your own compatible cartridge.

```sh
cmake --build build --target material_catalog_test
./build/material_catalog_test "/path/to/game.nds"
```

The test uses all twenty cartridge resources with simulated VRAM mappings. To examine live bindings set `SINGLEDECK_TRACE_MATERIALS=1` before launching the enhanced core. Each MATERIAL record reports the texture word, palette address, polygon attributes and selected flags in hexadecimal. A zero flag means the catalog declined the candidate. Other renderer paths may still inspect it. Tracing is off by default.

## Foreground stone and grass

The frontend receives the BG2 tile map before sprite compositing. [ForegroundRow](../foreground_tile.h) belongs to one synchronous call to `Spawn::tiles`. Its key contains all four oriented tile entries. It reads through the current VRAM mask and resolves transparency and palette colors in display order. Two identical keys can share a signature inside this call. A later call must read fresh data, even on the same frame.

[Grass](../grass13.h) and [regional terrain](../regional17.h) share that lookup. [TowerStone](../tower15.h) can claim an otherwise unassigned arena cell when both its tile layout and pixel signature match. Add a verified face and its offset to the table when the artwork repeats across a cell boundary. Match the original mortar spacing before scaling the relief. Bake at pack load and paint through the live foreground mask. Keep the independent center-only check for struck blocks, whose transparent corners can change.

## Regional terrain

[RegionalTerrain](../regional17.h) owns the regional pack entries, tile recognition and paint order. Its strip table maps seven materials to 96 × 48 sheets. [The relief builder](../terrain_relief.h) takes two independent 96 × 24 strips per sheet. It subtracts the local 7 × 7 opaque mean, limits contrast and tapers the edges before scaling. Horizontal neighbors wrap. Vertical neighbors stop at the strip boundary so a different row of artwork cannot tint the rim. Alpha below 224 contributes no light or weight.

The result is one byte per sample, centered at 128. Apply its signed offset equally to red, green and blue on visible BG2 pixels. Keep the DS hue, camera phase and occlusion. Highland checks and cliff faces adjust the strength before that shared step. A missing sheet leaves its strips empty on reload.

For another surface with the same dimensions and lighting rules, add its material within the contiguous strip range, extend the table and bind verified oriented tile signatures in `observe`. Keep special layouts such as the cliff body separate. Compare both strip rows and replay the same ordered saves and inputs with the same core. Check the full RAM and audio streams alongside output images. Starting midway through a replay can change RAM after the first simulated frame even when the loaded bytes agree.
