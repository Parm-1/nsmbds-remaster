#!/usr/bin/env bash
set -eu
root="$(cd "$(dirname "$0")" && pwd)"
export SINGLEDECK_COMPARE=1 SINGLEDECK_CORE="$root/build/singledeck-obj-v1.so"
exec "$root/build/singledeck" --ultra "$@"
