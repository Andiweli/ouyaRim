#!/bin/sh
# T-D1: distant LOD blocks (.btr terrain, .bto objects) with v1.5 per-mesh LOD levels -> meshes_lodblk.osk, an overlay
# the app mounts after meshes.osk when it is present in its data folder (engine/app/app.c). Same converter options as
# build_data.sh stage 5 plus --lod-blocks, so every payload's base data is byte-identical to meshes.osk (only the LOD
# table and LOD indices are added); the A/B is the level selection (gfx_lodblk_off / matrix variant lodblk_lod_off).
#
#   scripts/build_lodblk.sh [OUT_DIR]      (default ~/OpenSK-Vita-data-td1; never the shared data dir)
#
# Inputs (read only): $OSK_DATA_IN (default ~/OpenSK-Vita-data) *meshes_needed.txt lists, the Skyrim LE Data dir.
# To the Vita (92 MB: USB, see docs/VITA_AUTOMATION.md "Large paks"):
#   OSK_DATA=OUT_DIR scripts/stage_vita_hw.sh /Volumes/<vita> --no-routes --pak meshes_lodblk.osk
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B="$ROOT/build/host/tools/oskc"
IN="${OSK_DATA_IN:-$HOME/OpenSK-Vita-data}"
OUT="${1:-$HOME/OpenSK-Vita-data-td1}"
DATA="${OSK_SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
[ "$(cd "$IN" && pwd -P)" != "$(mkdir -p "$OUT" && cd "$OUT" && pwd -P)" ] || { echo "OUT_DIR must not be the shared data dir" >&2; exit 2; }
[ -x "$B/osk-mesh" ] || { echo "build the host tools first (cmake --build --preset host)" >&2; exit 2; }
LIST="$OUT/lodblk_needed.txt"
cat "$IN"/meshes_needed.txt "$IN"/whiterunworld_meshes_needed.txt 2>/dev/null | grep -E '\.bt[ro]$' | sort -u > "$LIST"
echo "build_lodblk: $(wc -l < "$LIST" | tr -d ' ') LOD blocks -> $OUT/meshes_lodblk.osk"
"$B/osk-mesh" --outdir "$OUT" --data "$DATA" --list "$LIST" --lod-blocks --out "$OUT/meshes_lodblk.osk.tmp" >/dev/null
mv "$OUT/meshes_lodblk.osk.tmp" "$OUT/meshes_lodblk.osk"
grep "v1.5" "$OUT/meshes_report.txt" || true
