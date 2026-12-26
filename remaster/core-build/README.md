# Enhanced emulation core

The [emulated reference](../README.md#emulated-reference) uses a custom melonDS DS library for sprite ownership, underlays, polygon observations and verified materials. The stock core remains usable for ordinary emulation. Native 12 has a separate worker and does not load this library.

Run `./core-build/build-current.sh build/core` from `remaster/` using Git, Bash, CMake, Ninja, a C++ compiler and the upstream Linux build dependencies. The script fetches pinned sources and dependencies into the work directory. Use a dedicated build directory. The resulting shared object belongs beside the frontend as `build/singledeck-obj-v1.so`.

The [build script](build-current.sh) selects [melonDS DS](https://github.com/JesseTG/melonds-ds/tree/8bf1c9e9f9d04f06dd362250a2381ce66279ce7c) and [melonDS](https://github.com/melonDS-emu/melonDS/tree/7117178c2dd56df32b6534ba6a54ad1f8547e693). The [preparation script](prepare-renderer.sh) stages the six renderer files from the pinned revision, applies the patches in order and adds the shared headers. It checks for conflicting edits before replacing files in the build directory. The libretro wrapper uses a separate blend patch. See the upstream repositories for their licenses and notices.

The [material catalog](MaterialCatalog.h) resolves materials from the running game using [the shared interface](MaterialABI.h). See [the file-to-frame guide](../docs/materials.md) before changing recognition rules.
