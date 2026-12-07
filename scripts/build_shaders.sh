#!/usr/bin/env bash
# Compiles app/src/main/cpp/shaders/*.sc into GLES 3.0 binaries embedded as C headers.
# usage: scripts/build_shaders.sh /path/to/shaderc [bgfx_src_dir]
set -euo pipefail

SHADERC="${1:?usage: build_shaders.sh /path/to/shaderc [bgfx_src_dir]}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/app/src/main/cpp/shaders"
OUT="$SRC/compiled"
BGFX_SRC="${2:-}"
if [ -z "$BGFX_SRC" ]; then
  HDR="$(find "$ROOT/app/src/main/cpp/third_party" -name bgfx_shader.sh | head -n1)"
  [ -n "$HDR" ] || { echo "bgfx_shader.sh not found under third_party"; exit 1; }
  BGFX_SRC="$(dirname "$HDR")"
fi
echo "shader include dir: $BGFX_SRC"

mkdir -p "$OUT"

compile() {
  local name="$1" type="$2"
  "$SHADERC" -f "$SRC/$name.sc" -o "$OUT/${name}_essl.bin.h" --bin2c "${name}_essl" \
    --type "$type" --platform android -p 300_es -O 3 \
    -i "$BGFX_SRC" --varyingdef "$SRC/varying.def.sc"
  echo "compiled $name"
}

compile vs_lit   vertex
compile fs_lit   fragment
compile vs_flat  vertex
compile fs_flat  fragment
