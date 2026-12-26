# Import Koopa stride poses

Use the local Wii U `nokonokoA.szs` archive with the [same dependencies as the Koopa importer](../koopa/README.md) and GNU patch.

```sh
./import-u/smooth/import.sh "/path/to/NSMBU/content/Common/actor/nokonokoA.szs" local-packs/u
```

The output contains frames 0 to 47 for each color in `stride-green-*.png` and `stride-red-*.png`. Each frame samples the supplied 40-frame `walkA` clip in a common 256 × 256 RGBA camera view. The head retains 45% of the original local rotation relative to its cycle mean. Root motion, leg motion, and camera placement derive from the supplied mesh and animation. The earlier walk and turn packs can coexist.
