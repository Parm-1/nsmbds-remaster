#!/usr/bin/env bash
set -euo pipefail

source_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
work_dir=${1:?Usage: build-current.sh WORK_DIRECTORY}
mkdir -p -- "$work_dir"
work_dir="$(cd -- "$work_dir" && pwd)"
retro_rev=8bf1c9e9f9d04f06dd362250a2381ce66279ce7c
emulator_rev=7117178c2dd56df32b6534ba6a54ad1f8547e693

checkout() {
    local target=$1 remote=$2 revision=$3
    if [[ ! -d "$target/.git" ]]; then
        git init -q "$target"
        git -C "$target" remote add origin "$remote"
        git -C "$target" fetch --depth 1 origin "$revision"
        git -C "$target" checkout --detach "$revision"
    fi
    if [[ $(git -C "$target" rev-parse HEAD) != "$revision" ]]; then
        printf 'Expected revision %s in %s\n' "$revision" "$target" >&2
        exit 1
    fi
}

checkout "$work_dir/libretro" https://github.com/JesseTG/melonds-ds.git "$retro_rev"
checkout "$work_dir/melonds" https://github.com/melonDS-emu/melonDS.git "$emulator_rev"

"$source_dir/prepare-renderer.sh" "$work_dir/melonds" "$emulator_rev"

patch="$source_dir/blend-v25.patch"
if git -C "$work_dir/libretro" apply --check "$patch"; then
    git -C "$work_dir/libretro" apply "$patch"
elif ! git -C "$work_dir/libretro" apply --reverse --check "$patch"; then
    printf 'Could not apply %s to %s\n' "$patch" "$work_dir/libretro" >&2
    exit 1
fi

cmake -S "$work_dir/libretro" -B "$work_dir/build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DFETCHCONTENT_SOURCE_DIR_MELONDS="$work_dir/melonds" \
    -DMELONDS_REPOSITORY_TAG="$emulator_rev" \
    -DLIBRETRO_COMMON_REPOSITORY_TAG=ad9124f1ecc5d0092fd285cbf9c4ffac317b1a65 \
    -DEMBED_BINARIES_REPOSITORY_TAG=078b62beba97e8192c99bfb16d5e17220cfc7598 \
    -DGLM_REPOSITORY_TAG=e7970a8b26732f1b0df9690f7180546f8c30e48e \
    -DLIBSLIRP_REPOSITORY_TAG=e61dbd459c8c06607b3a84694489427e8ec60f17 \
    -DPNTR_REPOSITORY_TAG=922aed03c4c53803466100596211da7549945da7 \
    -DFMT_REPOSITORY_TAG=40626af88bd7df9a5fb80be7b25ac85b122d6c21 \
    -DYAMC_REPOSITORY_TAG=4e015a7e8eb0d61c34e6928676c8c78881a72d73 \
    -DSPAN_LITE_REPOSITORY_TAG=00afc281a8c3c7657bb9c5b000d6e7082c1bbc7f \
    -DDATE_REPOSITORY_TAG=1ead6715dec030d340a316c927c877a3c4e5a00c \
    -DZLIB_REPOSITORY_TAG=51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf \
    -DENABLE_LTO_RELEASE=OFF \
    -DBUILD_TESTING=OFF
cmake --build "$work_dir/build" --parallel 5 --target melondsds_libretro
printf '%s\n' "$work_dir/build/src/libretro/melondsds_libretro.so"
