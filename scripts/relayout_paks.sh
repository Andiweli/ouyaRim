#!/usr/bin/env bash
# T-R2: re-lay out the streamed paks in world first-use order (osk-pakorder), so the stream thread can coalesce reads.
# The OSKP format does not change (TOC lookup unchanged; only payload offsets move); every payload is verified
# byte-identical against its source.
#
#   scripts/relayout_paks.sh [--data DIR/] [--stage DIR/] [--publish] [--no-build]
#
#   default    build the order + re-laid-out paks + a rebuilt textures_tail.osk into STAGE (default DATA/r2-stage/),
#              and a VIEW folder STAGE/view/ (symlinks: every live pak, the staged ones replacing theirs) for
#              `osk-sim --data STAGE/view/` or `OSK_DATA_DIR=STAGE/view/ scripts/bench_slice.sh host`.
#   --publish  after staging: move each live pak to NAME.pre-r2 (kept; never overwritten if it exists) and the
#              staged pak into place. Only after measurements show a win (BENCHMARK_RESULTS.md T-R2).
#
# Paks: world_tamriel.osk world_whiterun.osk (slice only) interiors.osk meshes.osk textures.osk collision.osk, plus
# textures_tail.osk (its entries record source offsets: rebuilt from the staged textures.osk) and atsolid.osk (the same
# for meshes.osk + meshes_lodblk.osk: T-ACORE; a table from before a relayout is ignored entry by entry on the Vita).
# Rerun after any converter stage that rewrites one of these paks (build_data.sh stage 10 calls this script with
# --publish when OSK_RELAYOUT=1).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DATA=${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data/}
STAGE="" publish=0 build=1
while [ $# -gt 0 ]; do
  case "$1" in
    --data) DATA=$2; shift ;;
    --stage) STAGE=$2; shift ;;
    --publish) publish=1 ;;
    --no-build) build=0 ;;
    -h|--help) sed -n '2,20p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "relayout_paks: unknown option $1" >&2; exit 2 ;;
  esac
  shift
done
case "$DATA" in */) ;; *) DATA="$DATA/" ;; esac
STAGE=${STAGE:-${DATA}r2-stage/}
case "$STAGE" in */) ;; *) STAGE="$STAGE/" ;; esac
B="$ROOT/build/host/tools/oskc"
if [ $build = 1 ]; then
  (cd "$ROOT" && cmake --preset host >/dev/null && cmake --build build/host --target osk-pakorder osk-textail osk-view >/dev/null)
fi
PAKS="world_tamriel.osk interiors.osk meshes.osk textures.osk collision.osk"
for p in $PAKS; do [ -f "$DATA$p" ] || { echo "relayout_paks: missing $DATA$p" >&2; exit 3; }; done
# world_whiterun.osk exists only in the slice data set (the whole-game set has Whiterun in worlds.osk)
[ -f "${DATA}world_whiterun.osk" ] && PAKS="world_tamriel.osk world_whiterun.osk interiors.osk meshes.osk textures.osk collision.osk"
mkdir -p "$STAGE"
T0=$(date +%s)
"$B/osk-pakorder" order --data "$DATA" --out "${STAGE}pak_order.txt"
for p in $PAKS; do
  "$B/osk-pakorder" apply "$DATA$p" "${STAGE}pak_order.txt" "$STAGE$p"
  "$B/osk-pakorder" verify "$DATA$p" "$STAGE$p"
  "$B/osk-pakorder" stats "$STAGE$p" "${STAGE}pak_order.txt"
done
# texture tails: same inputs as build_data.sh stage 9 (newest-mounted first), textures.osk from the stage
tex_in=()
for p in actors_static_tex.osk actors_npc_tex.osk; do [ -f "$DATA$p" ] && tex_in+=("$DATA$p"); done
"$B/osk-textail" --out "${STAGE}textures_tail.osk" "${tex_in[@]}" "${STAGE}textures.osk" >/dev/null
# view folder for HOST runs
mkdir -p "${STAGE}view"
for f in "$DATA"*.osk; do ln -sf "$f" "${STAGE}view/$(basename "$f")"; done
for p in $PAKS textures_tail.osk; do ln -sf "$STAGE$p" "${STAGE}view/$p"; done
# alpha-test never-discards table (osk/atsolid.h), from the staged meshes.osk + the LOD block overlay the engine mounts
AT_OVL=()
[ -f "${DATA}meshes_lodblk.osk" ] && AT_OVL=(--mesh-overlay "${DATA}meshes_lodblk.osk")
rm -f "${STAGE}view/atsolid.osk"
"$ROOT/build/host/tools/osk-view" --data "${STAGE}view" ${AT_OVL[@]+"${AT_OVL[@]}"} --atsolid-scan "${STAGE}atsolid.osk" | tail -1
ln -sf "${STAGE}atsolid.osk" "${STAGE}view/atsolid.osk"
echo "relayout_paks: staged in $STAGE ($(( $(date +%s) - T0 )) s); view folder ${STAGE}view/"
[ $publish = 1 ] || exit 0
for p in $PAKS textures_tail.osk atsolid.osk; do
  if [ -e "$DATA$p.pre-r2" ]; then
    echo "relayout_paks: $DATA$p.pre-r2 exists: keeping it, replacing $p only" >&2
    rm -f "$DATA$p"
  elif [ -e "$DATA$p" ]; then
    mv "$DATA$p" "$DATA$p.pre-r2"
  fi
  mv "$STAGE$p" "$DATA$p"
  ln -sf "$DATA$p" "${STAGE}view/$p"
done
echo "relayout_paks: published; previous paks kept as *.pre-r2 in $DATA"
