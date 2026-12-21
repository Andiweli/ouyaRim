#!/usr/bin/env bash
# C6: the models with Skyrim's multi-layer parallax (shader type 11: ice cave walls, glaciers, frozen ground, Windhelm and
# Riften windows) with their inner layer (mesh.h v1.11). Opt-in, like the engine side: the converter writes it only with
# osk-mesh --layer-parallax, and the game draws it only with ux0:data/opensk/gfx_mlp_on (it cost +5.7-6.0 ms GPU in
# Alftand on hardware and came out darker than Skyrim there). Without gfx_mlp_on these models draw as before.
#
# Writes into OUT (never into the data folder):
#   meshes_fix.osk   BASE's meshes_fix.osk (or the one given as FIX) + those models + the inner-layer textures BASE's
#                    textures.osk lacks (the game mounts meshes_fix.osk after meshes.osk)
#   meshes_mlp_list.txt  the models
# Then copy meshes_fix.osk over the card's (back the card's copy up first, and pass it as FIX: the card's meshes_fix.osk
# may differ from BASE's).
#
#   OSK_FIX_OUT=~/somewhere scripts/build_mlp_fix.sh [BASE=~/OpenSK-Vita-data] [FIX=BASE/meshes_fix.osk]
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${SKYRIM_DATA:-$HOME/Library/Application Support/Steam/steamapps/common/Skyrim/Data}"
BASE="${1:-${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data}}"
BASE="${BASE%/}"
FIX="${2:-$BASE/meshes_fix.osk}"
OUT="${OSK_FIX_OUT:?set OSK_FIX_OUT to a new output dir}"
OUT="${OUT%/}"
B="$ROOT/build/host/tools/oskc"
mkdir -p "$OUT"
[ "$(cd "$BASE" && pwd -P)" != "$(cd "$OUT" && pwd -P)" ] || { echo "refusing: output = base data dir" >&2; exit 2; }
cmake --build "$ROOT/build/host" --target osk-mesh osk-tex osk-nifdump >/dev/null
W="$OUT/.mlpfix.scratch"; rm -rf "$W"; mkdir -p "$W"
# the models of BASE's meshes.osk with a type-11 shape, and their inner layers (slot 6)
python3 - "$BASE/meshes.osk" "$BASE/textures.osk" "$W" "$B/osk-nifdump" "$DATA" <<'PY'
import struct, subprocess, sys
mesh_pak, tex_pak, w, nifdump, data = sys.argv[1:]

def keys(path):
    with open(path, "rb") as f:
        _, _, _, n, _, toc, _, _, _ = struct.unpack_from("<IHHIIQQQI", f.read(64), 0)
        f.seek(toc)
        t = f.read(n * 32)
    return {struct.unpack_from("<Q", t, i * 32)[0] for i in range(n)}

def path_key(p):  # osk/hash.h osk_path_key
    p = p.lower().replace("\\", "/")
    if p.startswith("data/"):
        p = p[5:]
    h = 0xcbf29ce484222325
    for c in p.lstrip("/").encode():
        h = ((h ^ c) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h & 0x7FFFFFFFFFFFFFFF

import glob
listing = subprocess.run([nifdump.replace("osk-nifdump", "osk-bsa"), "list", "--prefix", "meshes/"] +
                         sorted(glob.glob(data + "/*.bsa")), capture_output=True, text=True).stdout
nifs = sorted({l.split()[-1] for l in listing.splitlines() if l.strip().endswith(".nif")})
have = keys(mesh_pak)
nifs = [n for n in nifs if path_key(n) in have]
models, inner = set(), set()
for i in range(0, len(nifs), 400):
    out = subprocess.run([nifdump, "--data", data] + nifs[i:i + 400], capture_output=True, text=True).stdout
    cur, t11 = None, False
    for line in out.splitlines():
        if line.startswith("meshes/"):
            cur = line.split(":")[0]
        elif " shader BSLightingShaderProperty type 11 " in line:
            t11 = True
            models.add(cur)
        elif t11 and line.strip().startswith("tex6 "):
            inner.add(line.split(None, 1)[1].strip().lower().replace("\\", "/"))
        elif line.strip().startswith("shape "):
            t11 = False
tex_have = keys(tex_pak)
open(w + "/list.txt", "w").write("".join(m + "\n" for m in sorted(models)))
open(w + "/tex.txt", "w").write("".join(t + "\n" for t in sorted(inner) if path_key(t) not in tex_have))
print(f"{len(models)} models, {len(inner)} inner layers ({sum(path_key(t) not in tex_have for t in inner)} new)")
PY
"$B/osk-mesh" --layer-parallax --outdir "$W" --data "$DATA" --list "$W/list.txt" --out "$W/mlp_meshes.osk" --report "$W/mesh_report" >/dev/null
grep "multi-layer parallax" "$W/mesh_report.txt"
PAKS=()
[ -f "$FIX" ] && PAKS+=("$FIX")
PAKS+=("$W/mlp_meshes.osk")
if [ -s "$W/tex.txt" ]; then
  "$B/osk-tex" --data "$DATA" --outdir "$W" --list "$W/tex.txt" --out "$W/mlp_tex.osk" >/dev/null
  [ -f "$W/mlp_tex.osk" ] && PAKS+=("$W/mlp_tex.osk")
fi
python3 "$ROOT/scripts/pak_merge.py" "$W/meshes_fix.osk" "${PAKS[@]}"
rm -f "$OUT/meshes_fix.osk"; mv -f "$W/meshes_fix.osk" "$OUT/meshes_fix.osk"
cp "$W/list.txt" "$OUT/meshes_mlp_list.txt"
rm -rf "$W"
ls -la "$OUT/meshes_fix.osk"; wc -l <"$OUT/meshes_mlp_list.txt"
