#!/bin/sh
# Full offline conversion of the vertical-slice region (owner: lead). ~3 s warm on an M-series Mac.
# Reads the user's Skyrim LE install read-only; writes paks to $OSK_DATA_OUT (default ../OpenSK-Vita-data).
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${OSK_DATA_OUT:-$(cd "$ROOT/.." && pwd)/OpenSK-Vita-data}"
B="$ROOT/build/host/tools/oskc"
cmake --preset host >/dev/null && cmake --build --preset host >/dev/null
mkdir -p "$OUT"
# 1) world pass: cells/terrain/LOD index + needed lists (spheres refined if meshes.osk exists)
OSK_DATA_OUT="$OUT" sh "$ROOT/scripts/convert_world.sh"
# 2) meshes + textures for the region
"$B/osk-mesh" --outdir "$OUT" --list "$OUT/meshes_needed.txt" \
  --prefix meshes/architecture/whiterun --prefix meshes/landscape --prefix meshes/clutter \
  --prefix meshes/plants --prefix meshes/terrain/tamriel \
  --textures --tex-list "$OUT/textures_needed.txt"
# 3) weather / climate / imagespace (env.osk)
"$B/osk-env" --data "${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}" --out "$OUT/env.osk"
# 4) audio (sounds/music/voices, ~30 s; skip with OSK_SKIP_AUDIO=1)
if [ "${OSK_SKIP_AUDIO:-0}" != 1 ]; then
  "$B/osk-audio" --data "${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}" --out "$OUT"
  "$B/osk-soundscape" --data "${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}" --out "$OUT" --music "$OUT/music.osk"
fi
# 5) second world pass so reference spheres use the real mesh bounds
OSK_DATA_OUT="$OUT" sh "$ROOT/scripts/convert_world.sh"
ls -la "$OUT"/*.osk
