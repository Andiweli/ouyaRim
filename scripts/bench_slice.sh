#!/usr/bin/env bash
# Run benchmark routes ($RD/*.route) on the real Riverwood slice and summarise/compare.
#
#   scripts/bench_slice.sh host   [ROUTE...] [options]   osk-sim (mock GPU), label HOST
#   scripts/bench_slice.sh vita3k [ROUTE...] [options]   OpenSKVita.vpk in Vita3K, label EMULATOR
#   scripts/bench_slice.sh hwsim  [ROUTE...] [options]   Agent V's hwsim fork (hwsim-run), label PREDICTED
#   scripts/bench_slice.sh import DIR [options]          summarise files copied off a real Vita (HARDWARE)
#
# ROUTE: a name in bench/routes (default: all). Options:
#   --out DIR            results folder (default build/bench/<time>-<target>)
#   --compare            compare each route against bench/baselines/<route>.<host|emulator>.json
#   --update-baseline    write this run as the new baseline (HOST / EMULATOR only; never hardware)
#   --thresholds FILE    compare thresholds (default bench/baselines/thresholds_<host|emulator>.json)
#   --no-build           do not (re)build osk-sim / the VPK
#   --fast               host: do not pace to 30 Hz (frame times become CPU times; IO gets less time)
#   --data DIR/          paks folder for host runs (default $OSK_DATA_DIR or ~/OpenSK-Vita-data/)
#   --emu-file N=TEXT    vita3k: also stage ux0:data/opensk/N containing TEXT for the run (repeatable; A/B
#                        trigger files such as gfx_v3b.txt=0); removed again when the run ends
#   --emu-shot SECS      vita3k: capture the emulator window SECS after launch (repeatable; PNGs in OUT/raw)
# Route folder: $OSK_ROUTES_DIR (default bench/routes; T-WORLD whole-map routes: bench/routes_full + --data
# ~/OpenSK-Vita-data-full/).
#
# Result folder: <out>/<route>/{frames.csv,summary.json,meta.json}, <out>/summary.md.
# Exit: 0 ok | 1 regression or failed run | 2 usage | 3 target unavailable (no paks / no hwsim-run).
# Vita3K / hwsim numbers are never hardware performance. How to run on a real Vita: PERFORMANCE_BASELINE.md.
set -u -o pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 2

die() { echo "bench_slice: $*" >&2; exit 2; }
usage() { sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-2}"; }

[ $# -ge 1 ] || usage
target=$1; shift
case "$target" in host|vita3k|hwsim|import) ;; -h|--help) usage 0 ;; *) die "unknown target $target" ;; esac

routes=() out="" compare=0 update=0 thresholds="" build=1 fast=0 import_dir="" emu_files=() emu_shots=()
data_dir=${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data/}
while [ $# -gt 0 ]; do
  case "$1" in
    --out) out=$2; shift ;;
    --compare) compare=1 ;;
    --update-baseline) update=1 ;;
    --thresholds) thresholds=$2; shift ;;
    --no-build) build=0 ;;
    --fast) fast=1 ;;
    --data) data_dir=$2; shift ;;
    --emu-file) case "$2" in *=*) emu_files+=("$2") ;; *) die "--emu-file needs NAME=TEXT" ;; esac; shift ;;
    --emu-shot) emu_shots+=(--window-shot "$2"); shift ;;
    -h|--help) usage 0 ;;
    -*) die "unknown option $1" ;;
    *) if [ "$target" = import ] && [ -z "$import_dir" ]; then import_dir=$1; else routes+=("$1"); fi ;;
  esac
  shift
done
case "$data_dir" in */) ;; *) data_dir="$data_dir/" ;; esac
RD=${OSK_ROUTES_DIR:-bench/routes}

if [ ${#routes[@]} -eq 0 ] || [ "${routes[0]}" = all ]; then
  routes=()
  for f in $RD/*.route; do routes+=("$(basename "$f" .route)"); done
fi
for r in "${routes[@]}"; do [ -f "$RD/$r.route" ] || die "no route $RD/$r.route"; done

out=${out:-build/bench/$(date +%Y%m%d-%H%M%S)-$target}
mkdir -p "$out" || die "cannot create $out"
git_rev=$(git rev-parse --short HEAD 2>/dev/null || echo unknown)
git diff --quiet HEAD 2>/dev/null || git_rev="$git_rev-dirty"
rc=0

# Seconds a playlist needs: warm-up + approach + duration per route, from the route files.
route_seconds() {
  local total=0 r
  for r in "$@"; do
    total=$(awk -v t="$total" '$1=="warmup"{w=$2} $1=="duration"{d=$2} $1=="mode"&&$2=="free"{f=12}
      END{printf "%d", t + (w==""?5:w) + (d==""?30:d) * 1.6 + 12 + f}' "$RD/$r.route")
  done
  echo "$total"
}

# Move bench_<route>_{frames.csv,summary.json} from SRC into <out>/<route>/ and add meta.json.
collect() { # src_dir label_expected
  local src=$1 want=$2 r
  for r in "${routes[@]}"; do
    mkdir -p "$out/$r"
    [ -f "$src/bench_${r}_summary.json" ] || { echo "bench_slice: $r: no results" >&2; rc=1; continue; }
    mv "$src/bench_${r}_summary.json" "$out/$r/summary.json"
    [ -f "$src/bench_${r}_frames.csv" ] && mv "$src/bench_${r}_frames.csv" "$out/$r/frames.csv"
    python3 -I - "$out/$r/summary.json" "$want" "$target" "$git_rev" "$fast" > "$out/$r/meta.json" <<'PY' || rc=1
import json, platform, sys, time
path, want, target, rev, fast = sys.argv[1:]
doc = json.load(open(path))
label = doc.get("label")
if label != want:
    # The runner knows where it ran: never let a mislabelled file through.
    sys.stderr.write(f"bench_slice: {path}: label {label} but this was a {want} run; relabelled\n")
    doc["label_reported"] = label
    doc["label"] = want
    json.dump(doc, open(path, "w"), indent=1)
meta = {"label": doc["label"], "target": target, "build": rev, "date": time.strftime("%Y-%m-%dT%H:%M:%S"),
        "machine": platform.machine() + " " + platform.system() + " " + platform.release(),
        "paced_30hz": target != "host" or fast != "1"}
if target == "host":
    meta["note"] = "HOST: mock GPU on the development Mac; CPU zones and counters only, not Vita performance"
elif target == "vita3k":
    meta["note"] = "EMULATOR: Vita3K on the development Mac; correctness and counters only, never hardware performance"
elif target == "hwsim":
    meta["note"] = "PREDICTED: hwsim fork with provisional coefficients; not hardware data"
    meta["provisional"] = True
else:
    meta["note"] = "HARDWARE run imported from a Vita; check summary 'label' and the device model"
json.dump(meta, sys.stdout, indent=1)
PY
  done
}

case "$target" in
host)
  [ -f "${data_dir}world_tamriel.osk" ] || { echo "bench_slice: no paks in $data_dir (set OSK_DATA_DIR)" >&2; exit 3; }
  if [ $build = 1 ]; then
    { cmake --preset host >/dev/null && cmake --build --preset host --target osk-sim >/dev/null; } || die "host build failed"
  fi
  sim=build/host/engine/app/osk-sim
  [ -x "$sim" ] || die "no $sim (build first)"
  extra=()
  [ $fast = 1 ] && extra+=(--fast)
  for r in "${routes[@]}"; do
    echo "--- host: $r"
    # One process per route: every route starts from a cold, identical state.
    OSK_ROUTE="$RD/$r.route" OSK_ROUTE_OUT="$out" "$sim" --data "$data_dir" --frames 1 \
      ${extra[@]+"${extra[@]}"} > "$out/$r.log" 2>&1 || { echo "bench_slice: $r: osk-sim failed (see $out/$r.log)" >&2; rc=1; }
    grep -E "route: (skip|$r \[)|W route" "$out/$r.log" | sed 's/^\[[ 0-9.]*\] //'
  done
  collect "$out" HOST
  ;;
vita3k|hwsim)
  vpk=build/vita/engine/app/OpenSKVita.vpk
  if [ $build = 1 ]; then
    export VITASDK="${VITASDK:-$HOME/vitasdk}"
    { cmake --preset vita >/dev/null && cmake --build --preset vita >/dev/null; } || die "Vita build failed"
  fi
  [ -f "$vpk" ] || die "no $vpk (build first)"
  stage="$out/stage"
  mkdir -p "$stage"
  for r in "${routes[@]}"; do cat "$RD/$r.route"; echo; done > "$stage/route.txt"
  emu_data=() emu_names=()
  for ef in ${emu_files[@]+"${emu_files[@]}"}; do
    n=${ef%%=*}
    case "$n" in ""|*/*|*..*) die "bad --emu-file name '$n'" ;; esac
    printf '%s' "${ef#*=}" > "$stage/$n"
    emu_data+=(--data "$stage/$n:$n")
    emu_names+=("$n")
  done
  secs=$(( $(route_seconds "${routes[@]}") + 60 ))
  if [ "$target" = vita3k ]; then
    echo "EMULATOR run by scripts/bench_slice.sh" > "$stage/bench_emulator"
    VITA3K_FS=${VITA3K_FS:-"$HOME/Library/Application Support/Vita3K/Vita3K/fs"}
    datadir="$VITA3K_FS/ux0/data/opensk"
    # route.txt must not outlive this run: other agents launch the same VPK in the shared Vita3K.
    cleanup_emu() {
      rm -f "$datadir/route.txt" "$datadir/bench_emulator" "$datadir"/bench_*_frames.csv "$datadir"/bench_*_summary.json
      for n in ${emu_names[@]+"${emu_names[@]}"}; do rm -f "$datadir/$n"; done
    }
    trap cleanup_emu EXIT
    [ ${#emu_names[@]} -gt 0 ] && echo "--- vita3k: staged ${emu_names[*]}"
    echo "--- vita3k: ${routes[*]} (up to ${secs}s)"
    scripts/vita3k_run.sh --vpk "$vpk" --data "$stage/route.txt:route.txt" --data "$stage/bench_emulator:bench_emulator" \
      ${emu_data[@]+"${emu_data[@]}"} ${emu_shots[@]+"${emu_shots[@]}"} \
      --done-marker 'route: all done' --seconds "$secs" --out "$out/raw"
    vrc=$?
    if [ $vrc != 0 ]; then
      # Vita3K logs |C| "write protected region" access violations at app start in every slice run
      # (also before routes existed); they are not fatal. Fail only if the routes did not finish.
      if [ $vrc = 1 ] && grep -q 'status=done-marker' "$out/raw/summary.txt" 2>/dev/null; then
        echo "bench_slice: warning: vita3k_run reported crash markers but the routes finished (see $out/raw/summary.txt)" >&2
      else
        echo "bench_slice: vita3k_run exit $vrc (see $out/raw/summary.txt)" >&2; rc=1
      fi
    fi
    grep -aE "route: " "$out/raw/log.txt" 2>/dev/null | sed 's/^\[[ 0-9.]*\] //'
    collect "$out/raw" EMULATOR
  else
    hw=${HWSIM_RUN:-}
    for c in "$hw" /Users/jwalr/Vita3K-hwsim/hwsim/tools/hwsim-run; do
      [ -n "$c" ] && [ -x "$c" ] && { hw=$c; break; }
      hw=""
    done
    if [ -z "$hw" ]; then
      echo "bench_slice: hwsim-run not found (Agent V's Vita3K-hwsim; set HWSIM_RUN=path)" >&2
      exit 3
    fi
    # hwsim-run (hwsim/tools/hwsim_run.py) installs into the fork's PORTABLE file system and has no
    # --data option: the paks must already be there (we never copy GBs into another repo's tree).
    port=${HWSIM_PORTABLE_UX0:-$(cd "$(dirname "$hw")/../.." && pwd)/build-release/bin/portable/fs/ux0}
    pdata="$port/data/opensk"
    if [ ! -e "$pdata/world_tamriel.osk" ]; then
      echo "bench_slice: no paks in $pdata; link them there first (ln -s ~/OpenSK-Vita-data/*.osk \"$pdata/\")" >&2
      exit 3
    fi
    echo "PREDICTED run by scripts/bench_slice.sh (provisional hwsim coefficients)" > "$stage/bench_predicted"
    cp "$stage/route.txt" "$stage/bench_predicted" "$pdata/" || die "cannot stage route.txt in $pdata"
    # hwsim-run's --done-files check reads data/opensk/log.txt: a previous run's log (which ends with
    # "route: all done") would end this run within seconds, before the app rewrites the file (T-P2).
    rm -f "$pdata/log.txt"
    trap 'rm -f "$pdata/route.txt" "$pdata/bench_predicted"' EXIT
    mkdir -p "$out/raw"
    echo "--- hwsim: ${routes[*]} (timeout ${secs}s)"
    "$hw" "$vpk" --mode analysis --timeout "$secs" --out "$out/hwsim" \
      --done-re 'route: all done' --done-files data/opensk/log.txt || { echo "bench_slice: hwsim-run failed" >&2; rc=1; }
    mv "$pdata"/bench_*_frames.csv "$pdata"/bench_*_summary.json "$out/raw/" 2>/dev/null
    cp "$pdata/log.txt" "$out/raw/log.txt" 2>/dev/null
    grep -aE "route: " "$out/raw/log.txt" 2>/dev/null | sed 's/^\[[ 0-9.]*\] //'
    collect "$out/raw" PREDICTED
  fi
  ;;
import)
  [ -n "$import_dir" ] && [ -d "$import_dir" ] || die "import needs the folder copied from ux0:data/opensk/"
  label=$(python3 -I -c 'import json,sys,glob; print(json.load(open(sorted(glob.glob(sys.argv[1]+"/bench_*_summary.json"))[0])).get("label",""))' "$import_dir" 2>/dev/null)
  [ -n "$label" ] || die "no bench_*_summary.json in $import_dir"
  [ "$label" = HARDWARE ] || echo "bench_slice: warning: device labelled the run '$label', not HARDWARE" >&2
  cp "$import_dir"/bench_*_summary.json "$import_dir"/bench_*_frames.csv "$out/" 2>/dev/null
  routes=()
  for f in "$out"/bench_*_summary.json; do r=${f##*/bench_}; routes+=("${r%_summary.json}"); done
  collect "$out" "$label"
  ;;
esac

# --- summary table -------------------------------------------------------------------------
python3 -I - "$out" "${routes[@]}" <<'PY' | tee "$out/summary.md"
import json, os, sys
out, routes = sys.argv[1], sys.argv[2:]
print(f"# Benchmark summary ({out})\n")
print("| route | label | frames | avg ms | p50 | p95 | p99 | 1% low | 0.1% low | cpu avg | cpu p95 | draws | tris | prog | tex chg | mesh/tex/terr MB | late req | alloc fail | hitches | unsampled avg / p99 / max | unsampled hitches |")
print("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
for r in routes:
    p = os.path.join(out, r, "summary.json")
    if not os.path.exists(p):
        print(f"| {r} | - | no result |" + " |" * 16)
        continue
    d = json.load(open(p))
    if "skipped" in d:
        print(f"| {r} | {d['label']} | skipped: {d['skipped']} |" + " |" * 16)
        continue
    w, c, k = d["window"], d["cpu"], d["counters"]
    m = d["resident_peak_kb"]
    print(f"| {r} | {d['label']} | {w['frames']} | {w['avg_ms']:.2f} | {w['p50_ms']:.2f} | {w['p95_ms']:.2f} | "
          f"{w['p99_ms']:.2f} | {w['low1_ms']:.2f} | {w['low01_ms']:.2f} | {c['avg_ms']:.3f} | {c['p95_ms']:.3f} | "
          f"{k['draw_calls']['avg']:.0f} | {k['triangles']['avg']:.0f} | {k['program_changes']['avg']:.0f} | "
          f"{k['texture_changes']['avg']:.0f} | {m['mesh']/1024:.1f}/{m['texture']/1024:.1f}/{m['terrain']/1024:.1f} | "
          f"{d['stream']['late_requests']} | {d['alloc_failures']} | {w['hitches']} | "
          + (f"{u['avg_ms']:.2f} / {u['p99_ms']:.2f} / {u['max_ms']:.2f} | {u['hitches']} |"
             if (u := d.get("hitch_attribution", {}).get("window_unsampled")) else "- | - |"))
print("\nUnsampled = without the GPU timing sample frames (gfx_gpu_timing drains the GPU: ~130 ms each on HARDWARE). "
      "Use the unsampled columns for frame pacing on runs with GPU timing on.")
print("\nHOST = mock GPU on the dev Mac (CPU zones/counters only). EMULATOR = Vita3K (correctness/counters only). "
      "PREDICTED = hwsim, provisional. Only HARDWARE rows are Vita performance.")
PY

# --- baselines -----------------------------------------------------------------------------
kind=""
case "$target" in host) kind=host ;; vita3k) kind=emulator ;; esac
if [ $update = 1 ]; then
  [ -n "$kind" ] || die "--update-baseline: only HOST and EMULATOR baselines are stored"
  for r in "${routes[@]}"; do
    s="$out/$r/summary.json"
    [ -f "$s" ] || continue
    grep -q '"skipped"' "$s" && continue
    python3 -I - "$s" "$out/$r/meta.json" "bench/baselines/$r.$kind.json" <<'PY' || rc=1
import json, sys
s, m, dst = sys.argv[1:]
doc, meta = json.load(open(s)), json.load(open(m))
assert doc["label"] in ("HOST", "EMULATOR"), doc["label"]
doc["baseline_meta"] = meta
json.dump(doc, open(dst, "w"), indent=1)
print(f"baseline written: {dst} ({doc['label']}, build {meta['build']})")
PY
  done
fi
if [ $compare = 1 ]; then
  [ -n "$kind" ] || die "--compare: baselines exist for host and vita3k only"
  th=${thresholds:-bench/baselines/thresholds_$kind.json}
  for r in "${routes[@]}"; do
    b="bench/baselines/$r.$kind.json" c="$out/$r/summary.json"
    [ -f "$c" ] && ! grep -q '"skipped"' "$c" || continue
    if [ ! -f "$b" ]; then echo "bench_slice: $r: no baseline $b (run with --update-baseline)"; continue; fi
    echo; echo "=== compare $r ($kind)"
    python3 -I bench/host/bench_compare.py "$b" "$c" ${th:+--thresholds "$th"} | tee "$out/$r/compare.txt"
    [ "${PIPESTATUS[0]}" = 0 ] || rc=1
  done
fi
echo; echo "results: $out"
exit $rc
