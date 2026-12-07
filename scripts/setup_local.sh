#!/usr/bin/env bash
# One-time local setup (Linux/macOS) for building from Android Studio:
# fetches bgfx, builds shaderc for your PC and compiles the shaders.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TP="$ROOT/app/src/main/cpp/third_party"
mkdir -p "$TP"

if [ ! -d "$TP/bgfx.cmake" ]; then
  git clone --depth 1 --branch v1.136.9114-505 --recurse-submodules --shallow-submodules \
    https://github.com/bkaradzic/bgfx.cmake.git "$TP/bgfx.cmake"
fi

cmake -S "$TP/bgfx.cmake" -B "$ROOT/build-host" -DCMAKE_BUILD_TYPE=Release \
  -DBGFX_BUILD_TOOLS=ON -DBGFX_BUILD_TOOLS_TEXTURE=OFF -DBGFX_BUILD_TOOLS_GEOMETRY=OFF \
  -DBGFX_BUILD_EXAMPLES=OFF -DBGFX_INSTALL=OFF
cmake --build "$ROOT/build-host" --target shaderc -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu)"

SHADERC="$(find "$ROOT/build-host" -type f -name shaderc -perm -u+x | head -n1)"
bash "$ROOT/scripts/build_shaders.sh" "$SHADERC"
echo "Done. Open the project in Android Studio."
