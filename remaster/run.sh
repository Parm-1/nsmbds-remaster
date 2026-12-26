#!/usr/bin/env bash
set -eu
root="$(cd "$(dirname "$0")" && pwd)"
build="$root/build"
cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$build" --parallel 2
"$root/get-core.sh"
exec "$build/singledeck" "$@"
