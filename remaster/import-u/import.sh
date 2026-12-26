#!/usr/bin/env bash
set -euo pipefail
if [ "$#" != 2 ] && { [ "$#" != 3 ] || [ "$3" != "--koopa" ]; }; then
    echo "Usage: $0 path/to/kuribo.szs local/output/folder" >&2
    echo "       $0 path/to/nokonokoA.szs local/output/folder --koopa" >&2
    exit 2
fi
source_archive="$(realpath -- "$1")"
output_dir="$(realpath -m -- "$2")"
script_dir="$(cd -- "$(dirname -- "$0")" && pwd)"
koopa=${3:-}
program="$script_dir/Program.cs"
if [ "$koopa" = --koopa ]; then
    program="$script_dir/koopa/Program.cs"
fi
dotnet_cmd="${DOTNET:-dotnet}"
"$dotnet_cmd" --version >/dev/null
python3 -c 'from PIL import Image'
temp_dir="$(mktemp -d)"
trap 'rm -rf -- "$temp_dir"' EXIT

if [ -n "${BFRES_SOURCE:-}" ]; then
    git -C "$BFRES_SOURCE" archive e2c5debca60e9b95e0fd220d32886102d65166bf | tar -x -C "$temp_dir"
else
    git -C "$temp_dir" init -q
    git -C "$temp_dir" fetch -q --depth 1 https://github.com/KillzXGaming/BfresLibrary.git e2c5debca60e9b95e0fd220d32886102d65166bf
    git -C "$temp_dir" checkout -q --detach FETCH_HEAD
fi

# Compile the pinned upstream source against .NET 8 using its bundled Json DLL.
# Rename the older endian-aware helper before the platform's ReadHalf can shadow it.
python3 - "$temp_dir" <<'PY'
import sys
from pathlib import Path

root = Path(sys.argv[1]) / "BfresLibrary"
project = root / "BfresLibrary.csproj"
text = project.read_text(encoding="utf-8-sig")
text = text.replace("<TargetFrameworks>net48;netstandard2.0</TargetFrameworks>",
                    "<TargetFramework>net8.0</TargetFramework>")
text = text.replace('<PackageReference Include="Newtonsoft.Json" Version="13.0.3" />',
                    '<Reference Include="Newtonsoft.Json">'
                    '<HintPath>../packages/Newtonsoft.Json.12.0.3/lib/netstandard2.0/Newtonsoft.Json.dll</HintPath>'
                    '</Reference>')
project.write_text(text)
extensions = root / "Shared/Core/Extensions/BinaryDataReaderExtensions.cs"
text = extensions.read_text(encoding="utf-8-sig")
extensions.write_text(text.replace("ReadHalf(", "ReadBfresHalf("))
PY

mkdir "$temp_dir/Converter"
cp -- "$script_dir/Import.csproj" "$temp_dir/Converter"
cp -- "$program" "$temp_dir/Converter/Program.cs"
python3 "$script_dir/unpack.py" "$source_archive" "$temp_dir/Input"
"$dotnet_cmd" build "$temp_dir/Converter/Import.csproj" -c Release -p:BfresSource="$temp_dir" -v quiet     >"$temp_dir/build.log" 2>&1 || { cat "$temp_dir/build.log" >&2; exit 1; }
"$dotnet_cmd" "$temp_dir/Converter/bin/Release/net8.0/Import.dll" "$temp_dir/Input" "$temp_dir/mesh.json"
if [ "$koopa" = --koopa ]; then
    # Render the converted local meshes using the launcher's CPU renderer.
    # No Qt window or display connection is needed.
    read -r -a qt_flags <<< "$(pkg-config --cflags --libs Qt6Gui)"
    "${CXX:-c++}" -std=c++17 -O2 -fPIC -I"$script_dir/.." \
        "$script_dir/koopa/render.cpp" "$script_dir/../model.cpp" \
        "${qt_flags[@]}" -o "$temp_dir/render"
    python3 "$script_dir/pack.py" "$temp_dir/mesh.json" "$temp_dir/PoseModels"
    mkdir "$temp_dir/PoseImages"
    "$temp_dir/render" "$temp_dir/PoseModels" "$temp_dir/PoseImages"
    mkdir -p -- "$output_dir"
    cp -- "$temp_dir"/PoseImages/koopa-*.png "$output_dir/"
else
    python3 "$script_dir/pack.py" "$temp_dir/mesh.json" "$output_dir"
fi
