#!/usr/bin/env bash
# T-WORLD: HOST validation of the whole-game data set at locations spread over the map (osk-sim --pose, mock GPU,
# card storage model). Prints one markdown row per location: draws / tris (second-half average), peak resident
# mesh / texture / terrain, cell heap, missing payloads, time to first complete scene and the longest incomplete
# streak (streaming stalls).
#
#   scripts/world_full_sweep.sh [--data DIR/] [--frames N] [--only NAME[,NAME]] [--jobs N] [--out DIR]
#
# Defaults: --data ~/OpenSK-Vita-data-full/, 450 frames (15 s real time), OSK_STREAM_SIM=card, the Vita residency
# budgets OSK_BUDGETS="31 52 5" (MB mesh / texture / terrain, osk_gfx_suggest_budgets with the 80 MB CDRAM pool),
# 3 runs in parallel.
# Logs per location in --out (default: a temp dir, printed). HOST numbers only (Mac), never Vita timings.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DATA=$HOME/OpenSK-Vita-data-full/
FRAMES=450 ONLY="" JOBS=3 OUT=""
while [ $# -gt 0 ]; do
  case "$1" in
    --data) DATA=$2; shift ;;
    --frames) FRAMES=$2; shift ;;
    --only) ONLY=$2; shift ;;
    --jobs) JOBS=$2; shift ;;
    --out) OUT=$2; shift ;;
    -h|--help) sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "world_full_sweep: unknown option $1" >&2; exit 2 ;;
  esac
  shift
done
case "$DATA" in */) ;; *) DATA="$DATA/" ;; esac
OUT=${OUT:-$(mktemp -d "${TMPDIR:-/tmp}/osk_world_sweep.XXXXXX")}
mkdir -p "$OUT"
SIM="$ROOT/build/host/engine/app/osk-sim"
[ -x "$SIM" ] || { echo "world_full_sweep: build osk-sim first (cmake --build --preset host)" >&2; exit 2; }

# name | world form (0 = Tamriel) | eye x y z | yaw pitch (deg; yaw 0 = north, 90 = east) | hour
# Eyes: converted map markers (world_tamriel_report.txt / world_worlds_report.txt) + ~250 units.
LOCATIONS="
riverwood_bridge        0        21600   -45600    -3     20   0 12
bleak_falls_ext         0         1482   -41162  5976     90  -5 12
helgen                  0        18350   -79481  9454      0  -5 12
falkreath               0       -30296   -86284  -857      0  -5 12
high_hrothgar           0        52071   -36267 22819    160  -5 12
throat_of_the_world     0        56368   -48511 36779      0 -10 12
whiterun_ext            0        18313   -10666 -4340     20  -3 12
solitude_ext            0       -78244    91173 -13457    45  -3 12
morthal                 0       -38640    66734 -12994     0  -5 12
dawnstar                0        30808   106138 -13671     0  -5 12
winterhold              0       109208   102864  -8762    39  -5 12
windhelm_ext            0       135886    26101 -12098   355  -3 12
riften_ext              0       173137   -90912  11352   177  -3 12
markarth_ext            0      -171097     6922  -3687   240  -3 12
solitude_city     0x37EDF       -64943   104648  -8176   300  -3 12
windhelm_city     0x1691D       135026    35597 -12220    90  -3 12
riften_city       0x16BB4       173415   -96600  11354   180  -3 12
markarth_city     0x16D71      -174024     5256  -3072   240  -3 12
whiterun_city     0x1A26F        19855    -7423 -3333     20  -3 12
blackreach        0x1EE62         2048    10240  2000      0  -5 12
sovngarde         0x2EE41        63488    71680  8200      0  -5 12
"

run_one() {
  local name=$1 world=$2 x=$3 y=$4 z=$5 yaw=$6 pitch=$7 hour=$8
  local wargs=()
  [ "$world" != 0 ] && wargs=(--world "$world")
  OSK_BUDGETS=${OSK_BUDGETS:-31 52 5} OSK_STREAM_SIM=${OSK_STREAM_SIM:-card} "$SIM" --data "$DATA" ${wargs[@]+"${wargs[@]}"} --pose "$x" "$y" "$z" "$yaw" "$pitch" "$hour" 0 \
    --frames "$FRAMES" > "$OUT/$name.log" 2>&1 || echo "EXIT $?" >> "$OUT/$name.log"
}

n=0
while read -r name world x y z yaw pitch hour; do
  [ -z "$name" ] && continue
  if [ -n "$ONLY" ] && ! echo ",$ONLY," | grep -q ",$name,"; then continue; fi
  run_one "$name" "$world" "$x" "$y" "$z" "$yaw" "$pitch" "$hour" &
  n=$((n + 1))
  if [ $((n % JOBS)) = 0 ]; then wait; fi
done <<< "$LOCATIONS"
wait

echo "| location | world | draws | tris | lod draws / tris | peak mesh / tex / terrain MB | cell heap KB | missing payloads | first complete ms | longest incomplete ms | late cells (max ms) | budget-stall frames |"
echo "|---|---|---|---|---|---|---|---|---|---|---|---|"
while read -r name world x y z yaw pitch hour; do
  [ -z "$name" ] && continue
  f="$OUT/$name.log"
  [ -f "$f" ] || continue
  python3 - "$f" "$name" "$world" <<'EOF'
import re, sys
f, name, world = sys.argv[1:4]
t = open(f, errors='replace').read()
def g(p, d='?'):
    m = re.search(p, t)
    return m.groups() if m else None
avg = g(r'HOST mock submit avg \(last \d+ frames\): draws (\d+) tris (\d+)')
lod = re.findall(r'lod draws (\d+) tris (\d+)', t)
s = g(r'T-WORLD summary: .*peak resident mesh (\d+) KB tex (\d+) KB terrain (\d+) KB \| cell heap peak (\d+) KB.*res failures (\d+) gpu alloc failures (\d+) budget-stall frames (\d+) borrows \d+ \| first scene complete (\d+) ms, longest incomplete streak (\d+) ms, cell late events (\d+) \(max (\d+) ms\)')
missing = len(set(re.findall(r'res: ([0-9a-f]+) \(type \d\) failed: not found', t)))
if not avg or not s:
    print(f"| {name} | {world} | FAILED (see {f}) ||||||||||"); sys.exit()
mb = lambda k: f"{int(k)/1024:.1f}"
print(f"| {name} | {world} | {avg[0]} | {avg[1]} | {lod[-1][0]} / {lod[-1][1]} | {mb(s[0])} / {mb(s[1])} / {mb(s[2])} | {s[3]} | {missing} | {s[7]} | {s[8]} | {s[9]} ({s[10]}) | {s[6]} |")
EOF
done <<< "$LOCATIONS"
echo
echo "logs: $OUT"
