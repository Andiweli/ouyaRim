#!/bin/sh
# T-LODRANGE: rebuild only the distant-LOD overlay, in a NEW directory; other paks are read-only symlinks.
# Usage: OSK_DATA_IN=~/OpenSK-Vita-data scripts/build_lodranges.sh ~/OpenSK-Vita-data-lodrange
# Whole game: OSK_DATA_IN=~/OpenSK-Vita-data-full scripts/build_lodranges.sh ~/OpenSK-Vita-data-full-lodrange
# Skyrim data is read-only. Never run build_data.sh on this symlink-backed output directory.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B="$ROOT/build/host/tools/oskc/osk-mesh"
IN="${OSK_DATA_IN:-$HOME/OpenSK-Vita-data}"
OUT="${1:?supply a NEW output directory}"
DATA="${OSK_SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
[ -d "$IN" ] && [ -x "$B" ] || { echo "missing input data directory or host osk-mesh" >&2; exit 2; }
[ ! -e "$OUT" ] || { echo "refusing existing output directory: $OUT" >&2; exit 2; }
mkdir "$OUT"
IN=$(cd "$IN" && pwd -P)
for f in "$IN"/*.osk; do
    [ "$(basename "$f")" = meshes_lodblk.osk ] || ln -s "$f" "$OUT/$(basename "$f")"
done
# Keep the terrain entries/levels in this mixed overlay as well as all object blocks. No other pak is rebuilt.
cat "$IN"/*meshes_needed.txt | grep -E '\.bt[ro]$' | LC_ALL=C sort -u > "$OUT/lodblk_needed.txt"
"$B" --outdir "$OUT" --data "$DATA" --list "$OUT/lodblk_needed.txt" --lod-blocks \
    --threads "${OSK_CONVERT_THREADS:-4}" --out "$OUT/meshes_lodblk.osk.tmp"
mv "$OUT/meshes_lodblk.osk.tmp" "$OUT/meshes_lodblk.osk"
echo "T-LODRANGE: new LOD overlay + existing pak symlinks in $OUT"
