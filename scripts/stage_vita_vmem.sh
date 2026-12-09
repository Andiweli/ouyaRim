#!/usr/bin/env bash
# T-VMEM: one coherent Vita data set for the merged T-FXANIM / T-CHARS / T-CHARS2 / T-SKY / T-GLITCH work, and its
# staging on the Vita.
#
#   scripts/stage_vita_vmem.sh build [DIR]           assemble DIR (default ~/OpenSK-Vita-data-vita2; must not exist,
#                                                    existing data folders are never overwritten)
#   scripts/stage_vita_vmem.sh manifest [DIR]        print / rewrite DIR/MANIFEST.txt (pak, bytes, source, changed?)
#   scripts/stage_vita_vmem.sh usb /Volumes/<vita> [DIR] [stage_vita_hw.sh options]
#                                                    copy the set to ux0:data/opensk over USB (VitaShell USB mode) with
#                                                    scripts/stage_vita_hw.sh --paks, forcing every pak that differs
#                                                    from the slice set (~/OpenSK-Vita-data) even at the same size;
#                                                    "extra" paks (not in the slice folder) only when their size differs
#   scripts/stage_vita_vmem.sh wifi-list [DIR]       the small changed paks (< 64 MB together) as vita_auto.sh --pak
#                                                    arguments, for a run after the big paks went over USB
#
# Contents (build):
#   meshes.osk          regenerated with this checkout's osk-mesh from the slice lists (no-shader-property skip from
#                       T-GLITCH, T-FXANIM v1.7 animation tables, T-CHARS2 v1.8 classes), re-laid out in the slice's
#                       T-R2 access order (~/OpenSK-Vita-data/r2-stage/pak_order.txt)
#   actors.osk actors_npc.osk actors_npc_tex.osk player_skin.osk   T-CHARS2 (~/OpenSK-Vita-data-chars2)
#   actor_records.osk records.osk                                  T-CHARS NPCA look rows (~/OpenSK-Vita-data-chars)
#   textures_tail.osk   rebuilt with osk-textail from the set's own texture paks (must match them)
#   sky.osk (T-SKY), meshes_lodblk.osk (T-D1), hud.osk (T-HUD: the Vita reads it from ux0:data/opensk)
#   everything else     symlinks to the slice paks (~/OpenSK-Vita-data)
# Personal-use conversion of the user's own Skyrim install; never commit or redistribute.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
SLICE=${OSK_SLICE_DATA:-$HOME/OpenSK-Vita-data}
CHARS=${OSK_CHARS_DATA:-$HOME/OpenSK-Vita-data-chars}
CHARS2=${OSK_CHARS2_DATA:-$HOME/OpenSK-Vita-data-chars2}
SKY=${OSK_SKY_DATA:-$HOME/OpenSK-Vita-data-sky}
LODBLK=${OSK_LODBLK_DATA:-$HOME/OpenSK-Vita-data-td1}
HUD=${OSK_HUD_DATA:-$HOME/OpenSK-Vita-data-hud}
SKYRIM=${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}
B="$ROOT/build/host/tools/oskc"
die() { echo "stage_vita_vmem: $*" >&2; exit 2; }
cmd=${1:-}; [ -n "$cmd" ] || { sed -n '2,25p' "$0" | sed 's/^# \{0,1\}//'; exit 2; }
shift

manifest() { # DIR: one line per pak: name bytes changed|slice|extra source (extra = not in the slice folder: copied only
             # when its size differs from the Vita's copy, e.g. sky.osk / meshes_lodblk.osk / hud.osk already staged)
  local d=$1 f b src sz ch
  for f in "$d"/*.osk; do
    b=$(basename "$f")
    if [ -L "$f" ]; then src=$(readlink "$f"); else src="(built: $d/build)"; fi
    sz=$(stat -Lf %z "$f")
    ch=changed
    if [ ! -f "$SLICE/$b" ]; then ch=extra
    elif [ "$(stat -Lf %z "$SLICE/$b")" = "$sz" ] && cmp -s "$f" "$SLICE/$b"; then ch=slice; fi
    printf '%-24s %11s %-8s %s\n' "$b" "$sz" "$ch" "$src"
  done
}

case "$cmd" in
build)
  D=${1:-$HOME/OpenSK-Vita-data-vita2}
  [ -e "$D" ] && die "$D exists: converted data only goes into NEW folders (pick another name)"
  for p in "$SLICE/world_tamriel.osk" "$CHARS2/actors_npc_tex.osk" "$CHARS/actor_records.osk" "$SKY/sky.osk" \
           "$SLICE/r2-stage/pak_order.txt"; do [ -f "$p" ] || die "missing $p"; done
  (cd "$ROOT" && cmake --preset host >/dev/null && cmake --build --preset host --target osk-mesh osk-pakorder osk-textail >/dev/null)
  mkdir -p "$D/build"
  lists=()
  for l in meshes_needed.txt interiors_meshes_needed.txt whiterunworld_meshes_needed.txt; do
    [ -f "$SLICE/$l" ] && lists+=(--list "$SLICE/$l")
  done
  # same lists and prefixes as build_data.sh stage 5 (meshes only: textures.osk stays the slice's)
  "$B/osk-mesh" --outdir "$D/build" --data "$SKYRIM" "${lists[@]}" \
    --prefix meshes/architecture/whiterun --prefix meshes/landscape --prefix meshes/clutter \
    --prefix meshes/plants --prefix meshes/terrain/tamriel --prefix meshes/sky \
    --out "$D/build/meshes_unordered.osk" > "$D/build/osk-mesh.log" 2>&1
  "$B/osk-pakorder" apply "$D/build/meshes_unordered.osk" "$SLICE/r2-stage/pak_order.txt" "$D/build/meshes.osk.tmp"
  "$B/osk-pakorder" verify "$D/build/meshes_unordered.osk" "$D/build/meshes.osk.tmp"
  mv "$D/build/meshes.osk.tmp" "$D/meshes.osk"
  rm -f "$D/build/meshes_unordered.osk"
  for f in "$SLICE"/*.osk; do
    b=$(basename "$f")
    case "$b" in meshes.osk|actors.osk|actors_npc.osk|actors_npc_tex.osk|player_skin.osk|actor_records.osk|records.osk|\
textures_tail.osk|*batched*) continue ;; esac
    ln -s "$f" "$D/$b"
  done
  for b in actors.osk actors_npc.osk actors_npc_tex.osk player_skin.osk; do ln -s "$CHARS2/$b" "$D/$b"; done
  for b in actor_records.osk records.osk; do ln -s "$CHARS/$b" "$D/$b"; done
  ln -s "$SKY/sky.osk" "$D/sky.osk"
  [ -f "$LODBLK/meshes_lodblk.osk" ] && ln -s "$LODBLK/meshes_lodblk.osk" "$D/meshes_lodblk.osk"
  [ -f "$HUD/hud.osk" ] && ln -s "$HUD/hud.osk" "$D/hud.osk"
  "$B/osk-textail" --out "$D/build/textures_tail.osk.tmp" "$D/actors_static_tex.osk" "$D/actors_npc_tex.osk" \
    "$D/textures.osk" > "$D/build/osk-textail.log"
  mv "$D/build/textures_tail.osk.tmp" "$D/textures_tail.osk"
  manifest "$D" > "$D/MANIFEST.txt"
  cat "$D/MANIFEST.txt"
  echo "stage_vita_vmem: built $D (osk-mesh $(git -C "$ROOT" rev-parse --short HEAD))"
  ;;
manifest)
  D=${1:-$HOME/OpenSK-Vita-data-vita2}
  manifest "$D" | tee "$D/MANIFEST.txt"
  ;;
usb)
  VOL=${1:?usage: stage_vita_vmem.sh usb /Volumes/<vita> [DIR] [stage_vita_hw.sh options]}; shift
  D=$HOME/OpenSK-Vita-data-vita2
  if [ $# -gt 0 ] && [ -d "$1" ]; then D=$1; shift; fi
  [ -f "$D/MANIFEST.txt" ] || manifest "$D" > "$D/MANIFEST.txt"
  force=()
  while read -r b sz ch _; do
    [ "$ch" = changed ] && force+=(--pak "$b")
  done < "$D/MANIFEST.txt"
  total=0
  while read -r b sz ch _; do [ "$ch" = changed ] && total=$((total + sz)); done < "$D/MANIFEST.txt"
  echo "stage_vita_vmem: $D -> $VOL/data/opensk, forcing ${#force[@]} changed paks ($((total / 1048576)) MB) + any size mismatch"
  OSK_DATA="$D" "$ROOT/scripts/stage_vita_hw.sh" "$VOL" --paks "${force[@]}" "$@"
  ;;
wifi-list)
  D=${1:-$HOME/OpenSK-Vita-data-vita2}
  [ -f "$D/MANIFEST.txt" ] || manifest "$D" > "$D/MANIFEST.txt"
  out="" total=0
  while read -r b sz ch _; do
    [ "$ch" = changed ] && [ "$sz" -lt $((64 * 1048576)) ] && { out="$out --pak $b"; total=$((total + sz)); }
  done < "$D/MANIFEST.txt"
  echo "OSK_DATA=$D scripts/vita_auto.sh$out    # $((total / 1048576)) MB over WiFi (limit 64 MB)"
  ;;
*) die "unknown command $cmd" ;;
esac
