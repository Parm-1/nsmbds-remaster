# Prepare local artwork

Use the Wii converters for the native player's Illustrated mode. The source snapshot contains the conversion code. Supply your own local input archives and keep them, the generated pack, extracted BRRES and JSON files, and captures out of commits and release archives. The DS cartridge used at runtime stays private and separate.

Start in the repository root. Run the remaining examples in the same shell. Replace the example input path with your local extracted Wii files directory.

```sh
cd remaster
wii=/path/to/Wii/DATA/files
tiles="$wii/Stage/Texture"
art=local-packs/wii
```

The native player looks in `local-packs/wii` by default and accepts a pack directory through `SINGLEDECK_ART`. It can run with original LCD output when the pack is absent or with `--stock`. The Illustrated loader checks for a readable DS cartridge and the presence of `wii-grass.png`. The terrain loader expects that PNG to be a valid 96 × 48 strip. A missing actor set can leave enemies in their original art while scenery loads. See [the Illustrated loader](../native/remaster.cpp) and [the material sizes](../spawn.cpp).

## Build the Wii pack

Use Python 3.9 or newer with NumPy and a Pillow release that provides `Image.Resampling`. The full builder also needs Rust and Cargo, a host C++ compiler and linker for the reader's native dependency, and access to the locked Cargo dependencies. Cargo will download missing dependencies on the first build. If the locked dependencies are already cached, you can set `CARGO_NET_OFFLINE=true`.

The Wii `DATA/files` directory is the parent of `Object`, `Stage` and `MovieDemo`. The full builder requires these archives at their original relative paths.

| Subdirectory | Required archives |
| --- | --- |
| `Object` | `kuribo.arc`, `nokonokoA.arc`, `bgB_0102.arc`, `bgA_0104.arc` |
| `Stage/Texture` | `Pa1_nohara.arc`, `Pa0_jyotyu.arc`, `Pa1_chika.arc`, `Pa0_jyotyu_chika.arc` |
| `MovieDemo` | `DEMO_field_op.arc` |

```sh
python3 -B import-u/wii_pack.py "$wii" "$art"
```

The builder compiles its locked BRRES reader, extracts and reads actor models in temporary directories, and writes the local pack. Outputs include `wii-grass.png`, the meadow and cave atlases, block strips and pipe materials, cloud and scenery PNGs, and the Goomba and Koopa texture atlases and OBJ poses. Additional object and terrain archives enable optional outputs such as power-ups, regional surfaces and tower stone. The script writes into the destination as it goes. Use a fresh output directory to distinguish the new run from earlier files. See [the pack builder](../import-u/wii_pack.py) and [the optional power-up inputs](../import-u/wii_power.py).

If the optional `Object/I_fireflower.arc` is present, the converter writes the emergence heights into the `SingleDeckRise` text field of the local motion PNG. The emulated player reads them once when loading the atlas. Older packs and stripped metadata fall back to the DS position. Native 12 uses the visible cap and live block edge.

## Refresh terrain

These recipes use Python and Pillow alone. To start a terrain-only pack, supply the two aboveground archives. This writes the required grass strip plus the full meadow atlas, common block images and animated strips, and the green pipe.

```sh
python3 -B import-u/wii_tiles.py \
    "$tiles/Pa1_nohara.arc" "$tiles/Pa0_jyotyu.arc" "$art"
```

To refresh only the cave materials, use the cave pair in the same `Stage/Texture` directory. The output includes `wii-cave-tiles.png`, raw and graded block images, the question strip, a rock strip and `wii-pipe-joint.png`. The destination must exist before calling this helper.

```sh
mkdir -p "$art"
PYTHONPATH=import-u python3 -B - "$tiles" "$art" <<'PY'
from pathlib import Path
import sys
from wii_tiles import import_cave

import_cave(Path(sys.argv[1]), Path(sys.argv[2]))
PY
```

To refresh only the atlas used by the no-dot meadow mapping, use `Pa1_nohara.arc`. This writes the 1024 × 256 `wii-meadow-tiles.png` with the original padding and alpha. The native tile selector chooses soil variants with uninterrupted bands at runtime. Keep the original atlas layout and retain `wii-grass.png` in the pack.

```sh
PYTHONPATH=import-u python3 -B - "$tiles/Pa1_nohara.arc" "$art" <<'PY'
from pathlib import Path
import sys
from wii_tiles import import_meadow_atlas

import_meadow_atlas(Path(sys.argv[1]), Path(sys.argv[2]))
PY
```

See [the terrain entry points](../import-u/wii_tiles.py) and [the native meadow mapping](../native/meadow_wii.h).

## Refresh optional Koopa motion

The full builder writes a compatibility set and additional poses under `grounded/`. The native player can also load a separately generated DS-timed set with 110 OBJ files under `grounded/native10/`. Use an existing Wii pack so the loader has the shared `grounded/koopa.png` atlas. If you already have a private `nokonokoA.brres.json` export, start at the last command. Otherwise use the reader to create it from the local `Object/nokonokoA.arc`.

```sh
cargo build --offline --locked --manifest-path import-u/reader/Cargo.toml \
    --target-dir import-u/reader/target --jobs 4
mkdir -p local-packs/inputs
brres=local-packs/inputs/nokonokoA.brres
PYTHONPATH=import-u python3 -B - "$wii/Object/nokonokoA.arc" "$brres" <<'PY'
from pathlib import Path
import sys
from wii_tiles import read_u8

Path(sys.argv[2]).write_bytes(read_u8(Path(sys.argv[1]))["nokonokoA.brres"])
PY
import-u/reader/target/debug/wii_scene "$brres"
PYTHONPATH=import-u python3 -B -m grounded.stride74 \
    "${brres}.json" "$art/grounded/native10" --ds-cycle
```

The reader appends `.json` to its input filename. The player checks for a complete pose set and also accepts a motion directory through `SINGLEDECK_KOOPA_MOTION`. See [the reader](../import-u/reader/src/main.rs), [the motion converter](../import-u/grounded/stride74.py) and [the actor loader](../actors.cpp).

## Legacy Wii U tools and limits

The Wii U converters are optional legacy tools. `terrain.py` and `blocks.py` read a local `course_res_pack/1-1.szs` with Python and Pillow. Pass a PNG filename to the terrain script for its 240 × 120 grass and dirt strip. Pass an output directory to the block script for `question.png` and `question-used-v2.png`. The actor scripts work with local `.szs` inputs, .NET 8, Pillow, Git and the pinned BfresLibrary source. The Koopa renderer also needs a C++17 compiler, pkg-config and Qt 6 Gui development files. For a local dependency checkout, use the `BFRES_SOURCE` option described in the importer notes. Store legacy outputs separately under `local-packs/u`. See [Wii U import notes](../import-u/README.md) and [Wii U Koopa dependencies](../import-u/koopa/README.md).

These recipes rebuild the outputs of the included converters from matching local archives. The optional Koopa set above and the separately exported player pose banks for the original launcher each have their own converter. The snapshot alone cannot regenerate art that depends on external inputs or establish byte-for-byte equality with another installation's pack. See [the player pose exporter](../import-u/player_rig.py).
