#!/usr/bin/env bash
# T-INTROVIS: meshes_fix.osk = the meshes whose conversion changed with the T-INTROVIS converter fixes, so the big
# meshes.osk need not be rebuilt (the app mounts meshes_fix.osk after meshes.osk / meshes_lodblk.osk when present):
#   - destructible statics: the first BSDamageStage is drawn (was: every stage hidden -> no geometry), e.g. Helgen's
#     stockade barricade
#   - placeholder texture slots "\x08ERR" / "\x08NOR" are dropped (were the missing keys "textures/err" / "textures/nor")
# The mesh list is found by scanning the given meshes_needed lists (BSDamageStage) plus the known placeholder meshes.
# Writes ONLY $OSK_MESHFIX_OUT/meshes_fix.osk (refuses the base data dir). Textures come from the existing textures.osk.
#
#   OSK_MESHFIX_OUT=~/OpenSK-Vita-data-introvis scripts/build_meshes_fix.sh [~/OpenSK-Vita-data-full/*meshes_needed.txt]
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
BASE="${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data}"
OUT="${OSK_MESHFIX_OUT:?set OSK_MESHFIX_OUT to a new output dir}"
OUT="${OUT%/}"
B="$ROOT/build/host/tools/oskc"
mkdir -p "$OUT"
[ "$(cd "$BASE" && pwd -P)" != "$(cd "$OUT" && pwd -P)" ] || { echo "refusing: output = base data dir" >&2; exit 2; }
cmake --build "$ROOT/build/host" --target osk-mesh osk-nifdump >/dev/null
W="$OUT/.meshfix.scratch"; rm -rf "$W"; mkdir -p "$W"
if [ $# -eq 0 ]; then set -- "$BASE"/meshes_needed.txt "$BASE"/interiors_meshes_needed.txt "$BASE"/whiterunworld_meshes_needed.txt; fi
cat "$@" 2>/dev/null | sort -u | tr '\n' '\0' | xargs -0 "$B/osk-nifdump" --blocks --data "$DATA" 2>/dev/null |
  awk '/^meshes\//{f=$1; sub(/:$/, "", f)} /BSDamageStage/{print f}' | sort -u >"$W/list.txt"
cat >>"$W/list.txt" <<'LIST'
meshes/clutter/blacksmith/blacksmithforge01/blacksmithforge01.nif
meshes/furniture/clutter/leveranimatingmetal.nif
meshes/landscape/grass/ferngrass01.nif
meshes/landscape/grass/tundragrass01.nif
meshes/landscape/grass/tundragrassobj03.nif
meshes/landscape/grass/tundragrassobj04.nif
meshes/landscape/grass/waterkelpshort01.nif
meshes/landscape/grass/waterkelptall01.nif
LIST
sort -u -o "$W/list.txt" "$W/list.txt"
"$B/osk-mesh" --outdir "$W" --data "$DATA" --list "$W/list.txt" --out "$W/meshes_fix.osk" >/dev/null
rm -f "$OUT/meshes_fix.osk"; mv -f "$W/meshes_fix.osk" "$OUT/meshes_fix.osk"
cp "$W/list.txt" "$OUT/meshes_fix_list.txt"
rm -rf "$W"
ls -la "$OUT/meshes_fix.osk"; wc -l <"$OUT/meshes_fix_list.txt"
