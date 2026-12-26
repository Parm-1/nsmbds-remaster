# Artwork converters

Start with the [Wii pack guide](../docs/artwork.md) for the current renderer. It covers the input archives, conversions and optional motion sets. The older Wii U experiments have separate outputs. Do not mix the two directories.

## Legacy Wii U Goomba

The converter reads `content/Common/actor/kuribo.szs` from a local New Super Mario Bros. U dump and writes an OBJ sequence and RGBA texture atlas for SingleDeck. It requires .NET 8 SDK, Python 3 with Pillow, and Git.

```bash
import-u/import.sh "/path/to/NSMBU/content/Common/actor/kuribo.szs" local-packs/u
```

The tool fetches and compiles the pinned open-source BfresLibrary at commit `e2c5debca60e9b95e0fd220d32886102d65166bf` in a temporary directory. Set `BFRES_SOURCE` to an existing local BfresLibrary Git checkout containing that commit to build offline. Set `DOTNET` to the SDK executable path when it is outside PATH.

The sixteen walk OBJ files sample one 60-frame period at 3.75-frame intervals. Each numbered pose is followed by its corresponding -half pose. `kuribo-compressed.obj` is sampled at the beginning of the damage animation. Each pose retains both indexed meshes, rigid skinning, the applicable eye texture step, and the original body texture. `kuribo.png` packs the base colors, including mirrored and repeating UV regions. SingleDeck supplies its own lighting. The Wii U shaders and light maps are outside this format.

The exported poses share one orthographic frame. The DS sprite state supplies draw timing and gameplay behavior. The importer reads 743 vertices and 1,194 triangles per pose.

Keep the generated files in `local-packs/u` for this installation.
