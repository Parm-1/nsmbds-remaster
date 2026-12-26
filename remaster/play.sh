#!/usr/bin/env bash
set -eu
root="$(cd "$(dirname "$0")" && pwd)"
"$root/get-core.sh"
exec "$root/build/singledeck" "$@"
