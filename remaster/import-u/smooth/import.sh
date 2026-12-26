#!/usr/bin/env bash
set -euo pipefail
if [ "$#" != 2 ]; then
    echo "Usage: $0 path/to/nokonokoA.szs local/output/folder" >&2
    exit 2
fi
script_dir="$(cd -- "$(dirname -- "$0")" && pwd)"
source_dir="$(cd -- "$script_dir/../.." && pwd)"
temp_dir="$(mktemp -d)"
trap 'rm -rf -- "$temp_dir"' EXIT
mkdir -p "$temp_dir/import-u/koopa"
cp -- "$source_dir"/model.{h,cpp} "$temp_dir/"
cp -- "$source_dir"/import-u/{import.sh,Import.csproj,unpack.py,pack.py} "$temp_dir/import-u/"
cp -- "$source_dir"/import-u/koopa/{Program.cs,render.cpp} "$temp_dir/import-u/koopa/"
patch --batch --forward --fuzz=0 -s -p0 -d "$temp_dir" <"$script_dir/stride.patch"
mkdir "$temp_dir/stride"
bash "$temp_dir/import-u/import.sh" "$1" "$temp_dir/stride" --koopa
mkdir -p -- "$2"
for image in "$temp_dir"/stride/koopa-*.png; do
    name=${image##*/}
    cp -- "$image" "$2/stride-${name#koopa-}"
done
