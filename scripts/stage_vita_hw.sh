#!/usr/bin/env bash
# Stage a HARDWARE benchmark run on a Vita mounted over USB (VitaShell USB mode, ux0 = the mounted volume).
#
#   scripts/stage_vita_hw.sh /Volumes/<vita> [--matrix] [--no-routes] [--paks [--voices]] [--pak NAME]...
#
#   copies build/vita/engine/app/OpenSKVita.vpk -> ux0:/OpenSKVita.vpk (install it from VitaShell)
#   writes ux0:data/opensk/route.txt (all bench/routes/*.route) unless --no-routes
#   --matrix  creates an empty ux0:data/opensk/gpu_matrix.txt (E5 GPU attribution matrix after the routes)
#   --paks    copies converted paks from $OSK_DATA (default /Users/jwalr/OpenSK-Vita-data) whose size differs
#             (temp name + rename; personal-use copy to the user's own device, never redistributed);
#             voices_generic.osk (841 MB) only with --voices; --pak NAME (repeatable) always copies that pak, even at the
#             same size (T-R2 re-laid-out paks keep their size)
#   always removes bench_emulator / bench_predicted markers (they would mislabel a hardware run) and the T-P3 A/B
#   markers log_sync / gfx_gpu_timing_raw; with routes, creates gfx_gpu_timing (30) if missing
# Collect afterwards: copy ux0:data/opensk/{log.txt,bench_*,gpu_matrix*}.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VOL="${1:?usage: stage_vita_hw.sh /Volumes/<vita> [--matrix] [--no-routes] [--paks [--voices]]}"; shift
matrix=0 routes=1 paks=0 voices=0 force=" "
while [ $# -gt 0 ]; do
  case "$1" in --matrix) matrix=1 ;; --no-routes) routes=0 ;; --paks) paks=1 ;; --voices) voices=1 ;;
    --pak) force="$force$2 "; paks=1; shift ;; *) echo "unknown: $1" >&2; exit 2 ;; esac
  shift
done
[ -d "$VOL/data" ] || { echo "no data/ folder on $VOL: is the Vita's ux0 mounted?" >&2; exit 2; }
VPK="$ROOT/build/vita/engine/app/OpenSKVita.vpk"
[ -f "$VPK" ] || { echo "build the VPK first: cmake --build --preset vita" >&2; exit 2; }
D="$VOL/data/opensk"
mkdir -p "$D"
cp "$VPK" "$VOL/OpenSKVita.vpk"
if [ "$routes" = 1 ]; then cat "$ROOT"/bench/routes/*.route > "$D/route.txt"; else rm -f "$D/route.txt"; fi
if [ "$matrix" = 1 ]; then : > "$D/gpu_matrix.txt"; else rm -f "$D/gpu_matrix.txt"; fi
rm -rf "$D/bench_emulator" "$D/bench_predicted"
# T-P3: route GPU timing samples on (period 30, clean method); A/B markers off (async log, clean timing)
if [ "$routes" = 1 ] && [ ! -e "$D/gfx_gpu_timing" ]; then echo 30 > "$D/gfx_gpu_timing"; fi
rm -f "$D/log_sync" "$D/gfx_gpu_timing_raw"
if [ "$paks" = 1 ]; then
  SRC="${OSK_DATA:-/Users/jwalr/OpenSK-Vita-data}"
  for f in "$SRC"/*.osk; do
    b=$(basename "$f"); case "$b" in *batched*) continue ;; voices_generic.osk) [ "$voices" = 1 ] || continue ;; esac
    a=$(stat -Lf %z "$f"); c=$(stat -f %z "$D/$b" 2>/dev/null || echo -1)
    [ "$a" = "$c" ] && case "$force" in *" $b "*) ;; *) continue ;; esac
    echo "copy $b ($a bytes)"
    cp -L "$f" "$D/$b.part" || { echo "copy failed: $b (USB dropped? reconnect and re-run; finished paks are skipped)" >&2; exit 1; }
    mv "$D/$b.part" "$D/$b"
  done
fi
sync
echo "staged: build $(git -C "$ROOT" rev-parse --short HEAD), routes=$routes matrix=$matrix"
df -h "$VOL" | tail -1
