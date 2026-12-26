#!/usr/bin/env bash
# Run with a clean external VanillaDeluxeGodot v1.0.3 checkout and multilib Clang.
set -euo pipefail
root=$(realpath "${1:?provide path to external VanillaDeluxeGodot checkout}")
expected=5cafcc009f448f38ead1d0ca6d5fadf8d33cd987
if [[ $(git -C "$root" rev-parse HEAD) != "$expected" || -n $(git -C "$root" status --porcelain -- core/hw core/ext core/platform) ]]; then
    echo "Expected clean v1.0.3 core sources ($expected)" >&2
    exit 1
fi
probe=$(realpath "$(dirname "$0")/bridge.cpp")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$root/core"
# Only the frame wrapper needs the cross-process alignment. Keep the
# graphics modules on the platform ABI (including libc long double).
for src in hw/gfx2d.cpp hw/gfx3d.cpp hw/wide.cpp ext/host/classic_feed.cpp; do
    clang++ -std=c++17 -m32 -msse4.2 -O1 -Ihw -Iplatform -c "$src" -o "$work/${src##*/}.o"
done
clang++ -std=c++17 -m32 -malign-double -O1 -I. -DPRODUCER "$probe" "$work"/*.o -pthread -o "$work/write"
clang++ -std=c++17 -O1 -m64 -I. "$probe" -o "$work/read"
"$work/write" | "$work/read"
