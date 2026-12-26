#!/usr/bin/env bash
set -eu
base=$(cd -- "$(dirname -- "$0")" && pwd)
player="$base/build/native-linux/current/native-player"
if [[ ! -x "$player" ]]; then
    echo "Build the native preview first. See native/README.md." >&2
    exit 1
fi
echo "Native Linux preview. Progress is temporary. No cartridge saves will be read or written." >&2
ulimit -c 0
exec "$player" "$@"
