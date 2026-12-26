# Import Koopa turn poses

Run this after the walk import, using the same local Wii U model and build dependencies. The turn importer also requires GNU patch.

```sh
./import-u/koopa/turn/import.sh "/path/to/NSMBU/content/Common/actor/nokonokoA.szs" local-packs/u
```

This adds `koopa-green-16.png`, `koopa-green-17.png` and the equivalent red poses. Pose 16 faces partially toward the viewer and pose 17 faces forward. The poses use the same source animation and textures as the walk. The importer applies its changes to a temporary copy so the v9 walk import remains reproducible.
