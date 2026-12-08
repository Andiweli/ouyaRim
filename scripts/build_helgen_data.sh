#!/bin/sh
# T-NEWGAME: a data dir for the intro (MQ101 cart road -> Helgen -> Riverwood) built with the existing converters.
# Tamriel x 0..11, y -25..0 (the shared data dir stops at y -13: Riverwood/Whiterun), Helgen Keep interiors are in the
# default interior set already. Writes ONLY to $OSK_HELGEN_OUT (default ~/OpenSK-Vita-data-helgen); every pak this
# script does not rebuild stays a symlink to the shared data dir ($OSK_DATA_DIR, default ~/OpenSK-Vita-data), which is
# only read. Run quest_ai.osk (osk-questai) separately, see docs/quest/README.md.
#
#   scripts/build_helgen_data.sh            # ~10 min HOST; then  osk-sim --data ~/OpenSK-Vita-data-helgen/ --new-game
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
MAIN="${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data}"
MAIN="${MAIN%/}"
OUT="${OSK_HELGEN_OUT:-$HOME/OpenSK-Vita-data-helgen}"
OUT="${OUT%/}"
MINX=0 MAXX=11 MINY=${OSK_HELGEN_MIN_Y:--25} MAXY=0
B="$ROOT/build/host/tools/oskc"
[ "$(cd "$MAIN" && pwd -P)" != "$(mkdir -p "$OUT" && cd "$OUT" && pwd -P)" ] || { echo "refusing: output = shared data dir" >&2; exit 2; }
cmake --build "$ROOT/build/host" --target osk-world osk-mesh osk-collision osk-navmesh osk-textail >/dev/null
T0=$(date +%s)
stage() { echo "== [$(( $(date +%s) - T0 ))s] $*"; }
# link every shared pak we do not rebuild (never write through a link: rebuilt paks replace their link)
for f in "$MAIN"/*.osk; do n=$(basename "$f"); [ -e "$OUT/$n" ] || [ -L "$OUT/$n" ] || ln -s "$f" "$OUT/$n"; done
publish() { rm -f "$OUT/$1"; mv -f "$OUT/$1.tmp" "$OUT/$1"; }

world() { # $1 = mesh pak for reference bounds
  "$B/osk-world" --data "$DATA" --world Tamriel --min-x $MINX --max-x $MAXX --min-y "$MINY" --max-y $MAXY \
    --mesh-pak "$1" --out "$OUT/world_tamriel.osk.tmp" >/dev/null
  publish world_tamriel.osk
}
stage "1/5 world pass (Tamriel $MINX..$MAXX x $MINY..$MAXY, lists)"
world "$MAIN/meshes.osk"

LISTS="--list $OUT/meshes_needed.txt --list $MAIN/interiors_meshes_needed.txt --list $MAIN/whiterunworld_meshes_needed.txt"
TLISTS="--tex-list $OUT/textures_needed.txt"
for l in interiors_textures_needed.txt whiterunworld_textures_needed.txt env_textures_needed.txt actors_textures_referenced.txt; do
  [ -f "$MAIN/$l" ] && TLISTS="$TLISTS --tex-list $MAIN/$l"
done
stage "2/5 meshes + textures"
# shellcheck disable=SC2086
"$B/osk-mesh" --outdir "$OUT" --data "$DATA" $LISTS \
  --prefix meshes/architecture/whiterun --prefix meshes/landscape --prefix meshes/clutter \
  --prefix meshes/plants --prefix meshes/terrain/tamriel --prefix meshes/sky \
  --out "$OUT/meshes.osk.tmp" --textures --tex-out "$OUT/textures.osk.tmp" $TLISTS >/dev/null
publish meshes.osk
publish textures.osk

stage "3/5 world pass (real bounds)"
world "$OUT/meshes.osk"

stage "4/5 collision"
# shellcheck disable=SC2086
"$B/osk-collision" --outdir "$OUT" --data "$DATA" $LISTS --prefix meshes/architecture/whiterun \
  --prefix meshes/landscape --out "$OUT/collision.osk.tmp" >/dev/null
publish collision.osk

stage "5/5 navmesh + texture tails"
"$B/osk-navmesh" --data "$DATA" --interiors-pak "$OUT/interiors.osk" --world "Tamriel:$MINX:$MAXX:$MINY:$MAXY" \
  --world WhiterunWorld:4:7:-3:0 --out "$OUT/navmesh.osk.tmp" >/dev/null
publish navmesh.osk
rm -f "$OUT/textures_tail.osk"
"$B/osk-textail" --out "$OUT/textures_tail.osk" "$OUT/actors_static_tex.osk" "$OUT/actors_npc_tex.osk" "$OUT/textures.osk" >/dev/null
rm -f "$OUT/world_tamriel_batched.osk" # O1 overlay (if linked) matches the shared world pak only
stage "done"
ls -laL "$OUT"/world_tamriel.osk "$OUT"/meshes.osk "$OUT"/textures.osk "$OUT"/collision.osk "$OUT"/navmesh.osk
