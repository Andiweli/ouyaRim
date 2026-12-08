#!/bin/sh
# Convert gameplay records (GMST, MOVT, RACE, NPC_, items, CONT, OTFT, LVLI/LVLN, FACT, CLAS, KYWD) into
# $OSK_DATA_OUT/records.osk + records_report.txt (owner: B3). Reads the Skyrim LE install read-only.
# Inspect: build/host/tools/oskc/osk-records dump --edid IronSword | --form 0x00012EB7 | --table NPC_ | --gmst fJumpHeightMin
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
OUT_DIR="${OSK_DATA_OUT:-/Users/jwalr/OpenSK-Vita-data}"
BIN="$ROOT/build/host/tools/oskc/osk-records"
if [ ! -x "$BIN" ]; then
  cmake --preset host >/dev/null && cmake --build --preset host --target osk-records
fi
mkdir -p "$OUT_DIR"
"$BIN" --data "$DATA" --out "$OUT_DIR/records.osk.tmp" "$@"
# atomic publish (other agents / Vita3K read the paks concurrently)
if [ -f "$OUT_DIR/records.osk.tmp" ]; then mv -f "$OUT_DIR/records.osk.tmp" "$OUT_DIR/records.osk"; fi
