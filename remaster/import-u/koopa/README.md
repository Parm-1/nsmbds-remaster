# Import Koopa walk poses

Use a local Wii U `nokonokoA.szs` archive. The importer uses the same .NET 8, Pillow and pinned BfresLibrary dependencies as the Goomba importer. It also uses a C++17 compiler and Qt 6 Gui development files to run the launcher's CPU model renderer.

```sh
./import-u/import.sh "/path/to/NSMBU/content/Common/actor/nokonokoA.szs" local-packs/u --koopa
```

The import reads the original green and red textures and samples the 40-frame `walkA` clip 16 times. The output is `koopa-green-0.png` through `koopa-green-15.png` and the corresponding red sequence. Each is 256 × 256 RGBA with a shared left-facing orthographic frame. The launcher can mirror the poses for the opposite direction. Keep these generated game assets in the local pack directory.
