#!/bin/sh
# Convert the Riverwood -> Whiterun region of Tamriel into /Users/jwalr/OpenSK-Vita-data (owner: B2).
# Reads the Skyrim LE install read-only. Extra args are passed to osk-world (e.g. --min-x ... --mesh-pak ...).
# Re-run after B1 produced meshes.osk next to the output to refine reference bounding spheres
# (osk-world picks up <out dir>/meshes.osk automatically).
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
OUT_DIR="${OSK_DATA_OUT:-/Users/jwalr/OpenSK-Vita-data}"
BIN="$ROOT/build/host/tools/oskc/osk-world"
if [ ! -x "$BIN" ]; then
  cmake --preset host >/dev/null && cmake --build --preset host --target osk-world
fi
mkdir -p "$OUT_DIR"
"$BIN" --data "$DATA" --world Tamriel --out "$OUT_DIR/world_tamriel.osk.tmp" "$@"
# atomic publish (other agents / Vita3K read the paks concurrently)
if [ -f "$OUT_DIR/world_tamriel.osk.tmp" ]; then mv -f "$OUT_DIR/world_tamriel.osk.tmp" "$OUT_DIR/world_tamriel.osk"; fi
echo "reports: $OUT_DIR/world_tamriel_report.txt $OUT_DIR/world_tamriel_refs.csv"
echo "lists:   $OUT_DIR/meshes_needed.txt $OUT_DIR/textures_needed.txt"
