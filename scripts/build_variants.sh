#!/usr/bin/env bash
# variants.osk: a small overlay pak that brings an existing whole-game data set up to date, so the 2 GB of world paks need
# not be rebuilt and uploaded:
#   - the mesh variants osk-world finds today (texture swaps on skinned meshes: the holds', guilds' and temples' banners;
#     water activators' WATR types: Whiterun's channels), and the cells whose refs use them;
#   - the banners that hang straight now;
#   - the textures the data set lacks, and the water tables with the extra types.
# The app mounts it after the world and mesh paks when present.
#
#   OSK_VARIANTS_OUT=~/OpenSK-Vita-data-variants OSK_DATA_DIR=~/OpenSK-Vita-data-full4 scripts/build_variants.sh
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
BASE="${OSK_DATA_DIR:?set OSK_DATA_DIR to the data set the overlay is for}"
OUT="${OSK_VARIANTS_OUT:?set OSK_VARIANTS_OUT to a new output dir}"
OUT="${OUT%/}"
B="$ROOT/build/host/tools/oskc"
mkdir -p "$OUT"
[ "$(cd "$BASE" && pwd -P)" != "$(cd "$OUT" && pwd -P)" ] || { echo "refusing: output = base data dir" >&2; exit 2; }
cmake --build "$ROOT/build/host" --target osk-world osk-mesh osk-tex >/dev/null
W="$OUT/work"; mkdir -p "$W"
V="$OUT/mesh_variants.txt"
PAKS="$BASE/world_tamriel.osk,$BASE/worlds.osk,$BASE/interiors.osk"
"$B/osk-world" --data "$DATA" --mesh-variants "$V" | tail -1
"$B/osk-world" --data "$DATA" --variant-overlay "$W/cells.osk" --variants "$V" --paks "$PAKS" | tail -1
# plain banners and flags whose baked pose the converter changed (hanging straight, not slanted): the report names them
cat "$BASE"/*meshes_needed.txt | grep -E 'banner|wholdflag' | grep -v '@' | sort -u >"$W/banners.txt"
"$B/osk-mesh" --outdir "$W" --data "$DATA" --list "$W/banners.txt" --out "$W/banners.osk" >/dev/null
grep -oE '^  meshes/[^ ]*\.nif \(' "$W/meshes_report.txt" | tr -d ' (' | grep -xFf - "$W/banners.txt" >"$W/banners_posed.txt"
cat "$W/cells.osk.meshes.txt" "$W/banners_posed.txt" >"$W/meshes.txt"
rm -f "$W/banners.osk"
"$B/osk-mesh" --outdir "$W" --data "$DATA" --variants "$V" --list "$W/meshes.txt" --out "$W/meshes.osk" >/dev/null
# textures the data set does not have yet
python3 -I - "$W/textures_referenced.txt" "$BASE"/textures.osk "$BASE"/chargen_tex.osk >"$W/tex_missing.txt" <<'PY'
import os, struct, sys
have = set()
for p in sys.argv[2:]:
    if not os.path.exists(p): continue
    with open(p, 'rb') as f:
        h = f.read(64)
        n, t = struct.unpack_from('<I', h, 8)[0], struct.unpack_from('<Q', h, 16)[0]
        f.seek(t)
        b = f.read(n * 32)
    have |= {struct.unpack_from('<Q', b, i * 32)[0] for i in range(n)}
for l in open(sys.argv[1]):
    l = l.strip()
    k = 0xcbf29ce484222325
    for c in l.encode(): k = ((k ^ c) * 0x100000001b3) & (2**64 - 1)
    if l and (k & (2**63 - 1)) not in have: print(l) # osk_path_key
PY
"$B/osk-tex" --outdir "$W" --data "$DATA" --list "$W/tex_missing.txt" --out "$W/tex.osk" >/dev/null
"$B/osk-world" --data "$DATA" --variant-overlay "$OUT/variants.osk" --variants "$V" --paks "$PAKS" --add "$W/meshes.osk" --add "$W/tex.osk" | tail -1
rm -f "$W"/cells.osk*
ls -la "$OUT/variants.osk"
