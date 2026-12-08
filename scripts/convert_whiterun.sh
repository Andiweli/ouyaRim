#!/bin/sh
# Convert the Whiterun city worldspace (WhiterunWorld, cells x 4..7, y -3..0) into $OSK_DATA_OUT/world_whiterun.osk
# (owner: B3). Terrain comes from the parent world Tamriel (WhiterunWorld PNAM use-land-data), LOD index from
# Tamriel's LOD blocks (use-LOD-data). Lists: whiterunworld_meshes_needed.txt / whiterunworld_textures_needed.txt.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
OUT_DIR="${OSK_DATA_OUT:-/Users/jwalr/OpenSK-Vita-data}"
BIN="$ROOT/build/host/tools/oskc/osk-world"
if [ ! -x "$BIN" ]; then
  cmake --preset host >/dev/null && cmake --build --preset host --target osk-world
fi
mkdir -p "$OUT_DIR"
"$BIN" --data "$DATA" --world WhiterunWorld --min-x 4 --max-x 7 --min-y -3 --max-y 0 --out "$OUT_DIR/world_whiterun.osk.tmp" "$@"
# atomic publish (other agents / Vita3K read the paks concurrently)
if [ -f "$OUT_DIR/world_whiterun.osk.tmp" ]; then mv -f "$OUT_DIR/world_whiterun.osk.tmp" "$OUT_DIR/world_whiterun.osk"; fi
echo "report: $OUT_DIR/world_whiterunworld_report.txt"
