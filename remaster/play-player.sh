#!/usr/bin/env bash
# Keep the DS player and all cartridge poses, including during throws.
set -eu
root="$(cd -- "$(dirname -- "$0")" && pwd)"
bin="$root/build-v145"
if [[ ! -x "$bin/singledeck" || ! -f "$bin/singledeck-obj-v1.so" ]]; then
    bin="$root/build"
fi
if [[ ! -x "$bin/singledeck" || ! -f "$bin/singledeck-obj-v1.so" ]]; then
    echo 'Enhanced emulation needs the frontend and enhanced core. See README.md.' >&2
    exit 1
fi
unset SINGLEDECK_PLAYER_PACK SINGLEDECK_SUPER_PACK SINGLEDECK_FIRE_PACK
unset SINGLEDECK_SMALL_GRIP SINGLEDECK_SUPER_GRIP SINGLEDECK_FIRE_GRIP
export SINGLEDECK_CORE="$bin/singledeck-obj-v1.so"
exec "$bin/singledeck" --ultra "$@"
