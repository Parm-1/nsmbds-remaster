#!/usr/bin/env bash
# Build in a fresh directory, then switch only the native preview after tests.
set -euo pipefail
base=$(cd -- "$(dirname -- "$0")/.." && pwd)
checkout=$(realpath "${1:?usage: native/build.sh /path/to/VanillaDeluxeGodot [US.nds]}")
root="$base/build/native-linux"
mkdir -p "$root"
work=$(mktemp -d "$root/build.XXXXXXXX")
echo "Build directory: $work"
python3 -B "$base/native/elf_build.py" "$checkout" --out "$work/obj"
python3 -B "$base/native/partial_link.py" "$checkout" "$work/obj" "$work/link"
cmake -S "$base/native" -B "$work/bin" -G Ninja -DCMAKE_CXX_COMPILER=clang++ \
    -DCMAKE_BUILD_TYPE=Release -DSD_VULKAN="${SD_VULKAN:-ON}" -DSD_TUNE_HOST="${SD_TUNE_HOST:-ON}" \
    ${SD_XBRZ_SOURCE:+"-DFETCHCONTENT_SOURCE_DIR_SD_XBRZ=$SD_XBRZ_SOURCE"} \
    -DVD_CORE="$checkout/core" -DSD_LINK="$work/link"
cmake --build "$work/bin" -j 5
ctest --test-dir "$work/bin" --output-on-failure
if [[ $# -ge 2 ]]; then
    python3 -B "$base/native/check_cartridge.py" "$checkout" "$2"
    (
        ulimit -c 0
        unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS XAUTHORITY
        export QT_FORCE_STDERR_LOGGING=1 QT_LOGGING_TO_CONSOLE=1
        timeout 45 "$work/bin/native-run" "$2" 1500
        timeout 45 "$work/bin/native-run" "$2" 1110 --new-game
    )
fi
ln -s "$work/bin" "$work/current"
mv -Tf "$work/current" "$root/current"
echo "Native preview ready at $root/current"
