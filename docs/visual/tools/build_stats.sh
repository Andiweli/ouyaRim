#!/bin/sh
# Compile every engine/shaders/<name>_{v,f}.cg (except bringup_*) into a scratch dir with the
# same flags as SHADER_STATS.md and print the stats tables. GXPs are never written into the repo.
#   OUT=<dir> (default: $TMPDIR/osk_gxp)   EXTRA="<psp2cgc flags>"
set -e
R=$(cd "$(dirname "$0")/../../.." && pwd)
OUT=${OUT:-${TMPDIR:-/tmp}/osk_gxp}
mkdir -p "$OUT"
cd "$R/engine/shaders"
for f in *_v.cg *_f.cg; do
  case $f in bringup_*) continue;; esac
  n=${f%.cg}
  case $n in *_v) pr=sce_vp_psp2;; *) pr=sce_fp_psp2;; esac
  sh "$R/scripts/psp2cgc.sh" -profile $pr -W4 -Wperf $EXTRA "$f" -o "$OUT/$n.gxp" 2>&1 | grep -v wineserver || true
  [ -f "$OUT/$n.gxp" ] || { echo "FAILED: $n"; exit 1; }
done
python3 -I "$R/docs/visual/tools/gxpstat.py" --md "$OUT"/*_f.gxp
python3 -I "$R/docs/visual/tools/gxpstat.py" --md "$OUT"/*_v.gxp
