#!/usr/bin/env bash
set -euo pipefail
[[ -z ${SINGLEDECK_CORE:-} ]] || exit 0
cd "$(dirname "$0")"
mkdir -p build
target=build/melondsds-1.3.0_libretro.so
[[ $(uname -sm) == 'Linux x86_64' ]] || { echo "Set SINGLEDECK_CORE to a local melonDS DS core."; exit 1; }
digest=d999a21e9906614133cdf5d8c58f820aeb01b400744c0e80bda601dfd14fda15
if [[ -f $target ]]; then
    echo "$digest  $target" | sha256sum --status -c - && exit 0
    echo "Unexpected $target. Move it aside or set SINGLEDECK_CORE to your chosen library."
    exit 1
fi
tmp=$(mktemp -d build/.download.XXXXXXXX)
trap 'rm -rf "$tmp"' EXIT
curl -fLSs https://github.com/JesseTG/melonds-ds/releases/download/v1.3.0/melondsds_libretro-linux-x86_64-Release.zip -o "$tmp/core.zip"
echo "7ee575a8a6932b6877e82437a95d4de90fa1869ce0068750dbceb03351b5a360  $tmp/core.zip" | sha256sum -c -
unzip -p "$tmp/core.zip" '*/cores/melondsds_libretro.so' > "$tmp/core.so"
echo "$digest  $tmp/core.so" | sha256sum -c -
unzip -p "$tmp/core.zip" '*/cores/melondsds-LICENSE.txt' > build/melondsds-1.3.0-LICENSE.txt
mv "$tmp/core.so" "$target"
