#!/usr/bin/env bash
# Assemble the pinned renderer and maintained overlays without rewriting
# previously published patches or stacking the same changes on a rebuild.
set -euo pipefail
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
tree=${1:?Expected pinned melonDS checkout}
revision=${2:?Expected melonDS revision}
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
files=(src/GPU2D_Soft.cpp src/GPU3D_OpenGL.cpp src/GPU3D_OpenGL.h src/GPU3D_OpenGL_shaders.h src/GPU_OpenGL.cpp src/GPU_OpenGL_shaders.h)
git -C "$tree" archive "$revision" "${files[@]}" | tar -x -C "$stage"
git init -q "$stage"
git -C "$stage" apply "$here/presentation-v87.patch"
git -C "$stage" apply "$here/catalog.patch"
git -C "$stage" apply "$here/square-lift.patch"
git -C "$stage" apply "$here/affine32.patch"
git -C "$stage" apply "$here/wide-observer.patch"
git -C "$stage" apply "$here/player-rig.patch"
git -C "$stage" apply "$here/native-player.patch"
git -C "$stage" apply "$here/fire-impact.patch"
cp "$here/PlayerRig.h" "$stage/src/"
files+=(src/PlayerRig.h)
cp "$here/MaterialCatalog.h" "$here/MaterialABI.h" "$stage/src/"
files+=(src/MaterialCatalog.h src/MaterialABI.h)
for f in "${files[@]}"; do
    if [[ -e "$tree/$f" ]] && ! cmp -s "$tree/$f" "$stage/$f"; then
        if ! git -C "$tree" show "$revision:$f" 2>/dev/null | cmp -s - "$tree/$f"; then
            echo "Local changes in $tree/$f. Use a fresh build directory." >&2
            exit 1
        fi
    fi
done
for f in "${files[@]}"; do
    cmp -s "$tree/$f" "$stage/$f" || cp "$stage/$f" "$tree/$f"
done
