#!/usr/bin/env bash
# T-INTROVIS: NPC outfit fix without rebuilding the 190 MB actors_npc.osk.
#   actor_records.osk      NPC looks with the outfit equip-slot fix (osk-records, ARMO slots decide conflicts)
#   actors_npc_fix.osk     skinned meshes the new looks need that the base actors_npc.osk lacks (osk-skin)
#   actors_npc_fix_tex.osk their textures not already in actors_npc_tex.osk (osk-tex)
# The actor module mounts the two overlays after actors_npc*.osk when present (engine/actor/actor.c mount_opt).
# Writes ONLY to $OSK_NPCFIX_OUT (a new dir; refuses the shared data dir). The base dir ($OSK_DATA_DIR, default
# ~/OpenSK-Vita-data) is only read.
#
#   OSK_NPCFIX_OUT=~/OpenSK-Vita-data-introvis scripts/build_npc_fix.sh
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
BASE="${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data}"
BASE="${BASE%/}"
OUT="${OSK_NPCFIX_OUT:?set OSK_NPCFIX_OUT to a new output dir}"
OUT="${OUT%/}"
B="$ROOT/build/host/tools/oskc"
mkdir -p "$OUT"
[ "$(cd "$BASE" && pwd -P)" != "$(cd "$OUT" && pwd -P)" ] || { echo "refusing: output = base data dir" >&2; exit 2; }
cmake --build "$ROOT/build/host" --target osk-records osk-skin osk-tex >/dev/null
W="$OUT/.npcfix.scratch"; rm -rf "$W"; mkdir -p "$W"
"$B/osk-records" --data "$DATA" --out "$W/records.osk" --no-keep-existing >/dev/null
comm -13 <(sort "$BASE/actors_meshes_needed.txt") <(sort "$W/actors_meshes_needed.txt") >"$W/npc_fix_needed.txt"
"$B/osk-skin" --outdir "$W" --data "$DATA" --list "$W/npc_fix_needed.txt" --anims "$BASE/anims.osk" \
  --out "$W/actors_npc_fix.osk" --report "$W/actors_npc_fix_report" >/dev/null || true # static NIFs exit 1
comm -13 <(sort -u "$BASE/actors_npc_textures_referenced.txt") <(sort -u "$W/actors_textures_referenced.txt") \
  >"$W/tex_new.txt"
"$B/osk-tex" --outdir "$W" --data "$DATA" --list "$W/tex_new.txt" --cap "hero=${OSK_ACTOR_TEX_HERO_CAP:-512}" \
  --out "$W/actors_npc_fix_tex.osk" --report "$W/actors_npc_fix_tex_report" >/dev/null
for p in actor_records.osk actors_npc_fix.osk actors_npc_fix_tex.osk; do rm -f "$OUT/$p"; mv -f "$W/$p" "$OUT/$p"; done
mv -f "$W/actors_meshes_needed.txt" "$OUT/actors_meshes_needed.txt"
mv -f "$W/actors_npc_fix_report.txt" "$W/actors_npc_fix_tex_report.txt" "$OUT/"
rm -rf "$W"
ls -la "$OUT/actor_records.osk" "$OUT/actors_npc_fix.osk" "$OUT/actors_npc_fix_tex.osk"
