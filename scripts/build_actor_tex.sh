#!/bin/sh
# A1: actors_npc_tex.osk = every texture the skinned NPC meshes (actors_npc.osk, from actors_meshes_needed.txt) reference.
# Root cause of the white NPCs / player FaceGen head (T-A1): actors_npc.osk was converted by hand with osk-skin, whose
# texture list (actors_textures_referenced.txt) was later overwritten by build_data.sh stage 4 (the 49-texture default
# set), so 759 of the 920 NPC textures never reached a pak and the renderer bound its white fallback.
# This script re-derives the list with osk-skin into a scratch dir (the shared actors_textures_referenced.txt is not
# touched) and converts it into its own pak (engine/actor mounts it). Self-contained: it does not depend on which actor
# textures happen to be in textures.osk. Hero class (NPC skin/armour/clothes) capped at 512: NPCs rarely cover more than
# ~300 px on the 960x544 screen and the GPU pools are already near full (HANDOFF 12:40). Player meshes keep their
# 1024 copies in textures.osk (first mount wins).
# Writes temp files next to the destination, then renames (atomic publish). ~1 s.
#   OSK_ACTOR_TEX_HERO_CAP=1024 to keep full-size hero textures.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [ -n "${OSK_DATA_OUT:-}" ]; then OUT="$OSK_DATA_OUT"
elif [ -d "$HOME/OpenSK-Vita-data" ]; then OUT="$HOME/OpenSK-Vita-data"
else OUT="$(cd "$ROOT/.." && pwd)/OpenSK-Vita-data"; fi
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
B="$ROOT/build/host/tools/oskc"
LIST="$OUT/actors_meshes_needed.txt"
[ -f "$LIST" ] || { echo "build_actor_tex: $LIST missing (run osk-records first)" >&2; exit 1; }
SCRATCH="$OUT/.actor_tex.scratch"; rm -rf "$SCRATCH"; mkdir -p "$SCRATCH"
# osk-skin only to collect the texture list (its pak goes to the scratch dir and is deleted)
"$B/osk-skin" --outdir "$SCRATCH" --data "$DATA" --list "$LIST" --variants "$OUT/actors_variants.txt" --anims "$OUT/anims.osk" \
  --out "$SCRATCH/actors_npc.osk" --report "$SCRATCH/actors_npc_report" >/dev/null || true # exits 1: 11 static NIFs
[ -s "$SCRATCH/actors_textures_referenced.txt" ] || { echo "build_actor_tex: osk-skin wrote no texture list" >&2; exit 1; }
cp "$SCRATCH/actors_textures_referenced.txt" "$OUT/actors_npc_textures_referenced.txt"
"$B/osk-tex" --outdir "$SCRATCH" --data "$DATA" --list "$OUT/actors_npc_textures_referenced.txt" \
  --cap "hero=${OSK_ACTOR_TEX_HERO_CAP:-512}" --out "$OUT/actors_npc_tex.osk.tmp" --report "$OUT/actors_npc_tex_report" >/dev/null
mv -f "$OUT/actors_npc_tex.osk.tmp" "$OUT/actors_npc_tex.osk"
rm -rf "$SCRATCH"
head -2 "$OUT/actors_npc_tex_report.txt"
ls -la "$OUT/actors_npc_tex.osk"
