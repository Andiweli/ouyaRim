#!/usr/bin/env bash
# Matched-view reference captures (owner: E2). Renders the benchmark viewpoints of
# docs/visual/VALIDATION.md with osk-view (CPU mirror of the Vita shading model) at 960x544 into
# $OSK_DATA/captures/reference/<date>/, one PNG + one .txt log (exact command + osk-view output) each.
# Diff against PC / Vita3K captures with:  build/host/tools/img-diff ref.png other.png --resize --heatmap d.png
#
#   scripts/visual_capture.sh [--hour H] [--weather EDID] [--out DIR] [extra osk-view args...]
# Never commit the outputs (Bethesda-derived images).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DATA="${OSK_DATA:-/Users/jwalr/OpenSK-Vita-data}"
VIEW="$ROOT/build/host/tools/osk-view"
HOUR=12
WEATHER=""
OUT="$DATA/captures/reference/$(date +%Y%m%d)"
EXTRA=()
while [ $# -gt 0 ]; do
  case "$1" in
    --hour) HOUR="$2"; shift 2 ;;
    --weather) WEATHER="$2"; shift 2 ;;
    --out) OUT="$2"; shift 2 ;;
    *) EXTRA+=("$1"); shift ;;
  esac
done
[ -x "$VIEW" ] || { echo "build first: cmake --build --preset host --target osk-view" >&2; exit 1; }
mkdir -p "$OUT"

# name | weather | camera args. Eye height 128 is an ASSUMPTION until measured in-game (VALIDATION.md section 2).
# Locations outside the converted region (Helgen, pine forest (2,-19), Bleak Falls (-1,-11)) are replaced by
# in-region stand-ins until the region grows; the substitutions are noted per line.
VIEWS=(
  "riverwood_centre|SkyrimClearFF|--x 18432 --y -47104 --eye 128 --yaw 30 --pitch 0 --radius 3"
  "riverwood_wide|SkyrimClearFF|--x 17500 --y -50500 --z 1400 --yaw 45 --pitch -9 --radius 3"
  "riverwood_bridge|SkyrimClearFF|--x 22528 --y -38912 --eye 128 --yaw 200 --pitch -4 --radius 3"
  "whiterun_approach|SkyrimClearTU|--x 18432 --y -10240 --eye 128 --yaw 43 --pitch 1 --radius 3"
  "forest_south_riverwood|SkyrimClearFF|--x 22528 --y -51200 --eye 128 --yaw 180 --pitch 0 --radius 3"   # stand-in for #7 pine forest (2,-19)
  "mountain_west|SkyrimClearSN|--x 10240 --y -43008 --eye 128 --yaw 270 --pitch 4 --radius 3"           # stand-in for #8 Bleak Falls (-1,-11): looks at it
)
for v in "${VIEWS[@]}"; do
  IFS='|' read -r name wthr cam <<<"$v"
  [ -n "$WEATHER" ] && wthr="$WEATHER"
  png="$OUT/${name}_h${HOUR}.png"
  # shellcheck disable=SC2086
  cmd=("$VIEW" --data "$DATA" $cam --w 960 --h 544 --weather "$wthr" --hour "$HOUR" --stats --out "$png" ${EXTRA[@]+"${EXTRA[@]}"})
  { echo "# $(cd "$ROOT" && git rev-parse --short HEAD) $(date -u +%FT%TZ)"; echo "${cmd[*]}"; "${cmd[@]}"; } > "${png%.png}.txt" 2>&1
  tail -n 4 "${png%.png}.txt" | head -n 1
done
echo "captures -> $OUT"
