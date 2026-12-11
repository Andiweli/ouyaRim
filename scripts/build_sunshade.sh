#!/usr/bin/env bash
# The shade overlay (osk/sunshade.h): meshes_sun.osk = models with an inside, split into what the sun reaches and what it
# does not; sunshade.osk = the placed objects it does not reach; land/ = the world paks once more, the land with its share
# of the sun. Rebuild both together after meshes.osk or a world pak.
#
#   OSK_SUN_OUT=~/OpenSK-Vita-data-sun scripts/build_sunshade.sh BASE_DIR [meshes_fix.osk]
#
# BASE_DIR: a full data folder (world_tamriel.osk, worlds.osk, meshes.osk, *meshes_needed.txt, mesh_variants.txt).
# Whiterun's houses stay whole: the city is short of draws, and their shade is only under the eaves.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
BASE="${1:?BASE_DIR}"; FIX="${2:-}"
OUT="${OSK_SUN_OUT:?set OSK_SUN_OUT to an output dir}"
B="$ROOT/build/host/tools/oskc"
mkdir -p "$OUT/w"
cat "$BASE/meshes_needed.txt" "$BASE/worlds_meshes_needed.txt" | sort -u |
  grep -iE "architecture/|dungeons/|clutter/helgen|clutter/civilwar" |
  grep -viE "dungeons/(caves|mines|ship)|architecture/whiterun/wrbuildings/wrhouse" > "$OUT/w/list.txt"
"$B/osk-mesh" --sun-split --outdir "$OUT/w" --data "$DATA" --variants "$BASE/mesh_variants.txt" --list "$OUT/w/list.txt" \
  --out "$OUT/meshes_sun.osk" | tail -2
mkdir -p "$OUT/land"
"$B/osk-sunshade" --world "$BASE/world_tamriel.osk" --world "$BASE/worlds.osk" --meshes "$BASE/meshes.osk" ${FIX:+--meshes "$FIX"} \
  --meshes "$OUT/meshes_sun.osk" --out "$OUT/sunshade.osk" --land "$OUT/land" --verts "$OUT/sunverts.osk"
