#!/bin/sh
# Convert the benchmark interiors (Riverwood, Bleak Falls Barrow, Helgen Keep, Dragonsreach/Whiterun) into
# $OSK_DATA_OUT/interiors.osk (owner: B3). Reads the Skyrim LE install read-only.
# Extra args go to osk-world, e.g. --all-interiors, --cells RiverwoodSleepingGiantInn,..., --out other.osk
# Re-run after B1 converted interiors_meshes_needed.txt into meshes.osk to replace placeholder spheres.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
OUT_DIR="${OSK_DATA_OUT:-/Users/jwalr/OpenSK-Vita-data}"
BIN="$ROOT/build/host/tools/oskc/osk-world"
if [ ! -x "$BIN" ]; then
  cmake --preset host >/dev/null && cmake --build --preset host --target osk-world
fi
mkdir -p "$OUT_DIR"
"$BIN" --data "$DATA" --interiors --out "$OUT_DIR/interiors.osk.tmp" "$@"
# atomic publish (other agents / Vita3K read the paks concurrently)
if [ -f "$OUT_DIR/interiors.osk.tmp" ]; then mv -f "$OUT_DIR/interiors.osk.tmp" "$OUT_DIR/interiors.osk"; fi
echo "report: $OUT_DIR/interiors_report.txt  lists: $OUT_DIR/interiors_meshes_needed.txt $OUT_DIR/interiors_textures_needed.txt"
