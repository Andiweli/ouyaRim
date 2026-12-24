#!/bin/sh
# G1: player data paks (only these; nothing else is rewritten).
#   player_anims.osk  1st-person skeleton + clips   (tools/oskc/lists/player_anims_1st.txt)
#   player_skin.osk   1st-person arms + player armour skinned meshes (tools/oskc/lists/player_meshes.txt)
#   player_moves.osk  1st-person clips of two-handed weapons, bows and fists (tools/oskc/lists/player_moves_1st.txt)
#   arrows.osk        arrows in flight, quivers whose arrows run out (tools/oskc/lists/player_arrows.txt, player_quivers.txt)
#   bows.osk          bows that bend: skeletons, clips, skinned meshes (tools/oskc/lists/player_bows*.txt)
#   combatsnd.osk     the sounds of weapons, blows and footsteps
# Their textures are already in textures.osk (actors_textures_referenced.txt covers them).
# Writes temp files next to the destination, then renames (atomic publish). ~0.2 s.
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
if [ -n "${OSK_DATA_OUT:-}" ]; then OUT="$OSK_DATA_OUT"
elif [ -d "$HOME/OpenSK-Vita-data" ]; then OUT="$HOME/OpenSK-Vita-data"
else OUT="$(cd "$ROOT/.." && pwd)/OpenSK-Vita-data"; fi
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
B="$ROOT/build/host/tools/oskc"
SCRATCH="$OUT/.player.scratch"; mkdir -p "$SCRATCH"
"$B/osk-anim" convert "$DATA/Skyrim - Animations.bsa" "$OUT/player_anims.osk.tmp" "$OUT/player_anims_report.md" \
  "$ROOT/tools/oskc/lists/player_anims_1st.txt" >/dev/null
"$B/osk-skin" --outdir "$SCRATCH" --data "$DATA" --list "$ROOT/tools/oskc/lists/player_meshes.txt" \
  --out "$OUT/player_skin.osk.tmp" --report "$OUT/player_skin_report" >/dev/null
"$B/osk-anim" convert "$DATA/Skyrim - Animations.bsa" "$OUT/player_moves.osk.tmp" "$SCRATCH/moves_report.md" \
  "$ROOT/tools/oskc/lists/player_moves_1st.txt" >/dev/null
"$B/osk-mesh" --outdir "$SCRATCH" --data "$DATA" --list "$ROOT/tools/oskc/lists/player_arrows.txt" --out "$SCRATCH/arrows.osk" >/dev/null
"$B/osk-mesh" --outdir "$SCRATCH/quivers" --data "$DATA" --list "$ROOT/tools/oskc/lists/player_quivers.txt" --quivers --out "$SCRATCH/quivers.osk" >/dev/null
python3 "$ROOT/scripts/pak_merge.py" "$OUT/arrows.osk" "$SCRATCH/arrows.osk" "$SCRATCH/quivers.osk" >/dev/null
"$B/osk-anim" convert "$DATA/Skyrim - Animations.bsa" "$SCRATCH/bow_anims.osk" "$SCRATCH/bows_report.md" \
  "$ROOT/tools/oskc/lists/player_bows_anims.txt" >/dev/null
"$B/osk-skin" --outdir "$SCRATCH/bows" --data "$DATA" --list "$ROOT/tools/oskc/lists/player_bows.txt" --bows \
  --out "$SCRATCH/bow_skins.osk" >/dev/null
python3 "$ROOT/scripts/pak_merge.py" "$OUT/bows.osk" "$SCRATCH/bow_anims.osk" "$SCRATCH/bow_skins.osk" >/dev/null
"$B/osk-combatsnd" --data "$DATA" --out "$OUT/combatsnd.osk" >/dev/null # (temp + rename itself)
mv -f "$OUT/player_moves.osk.tmp" "$OUT/player_moves.osk"
mv -f "$OUT/player_anims.osk.tmp" "$OUT/player_anims.osk"
mv -f "$OUT/player_skin.osk.tmp" "$OUT/player_skin.osk"
rm -rf "$SCRATCH"
ls -la "$OUT/player_anims.osk" "$OUT/player_skin.osk" "$OUT/player_moves.osk" "$OUT/arrows.osk"
