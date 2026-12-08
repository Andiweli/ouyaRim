#!/bin/bash
# Installs and runs the OSKA00001 GXM bench in Vita3K, then collects its outputs.
#   bench/gxm/run_vita3k.sh [build/vita/bench/gxm/OSKBenchGxm.vpk] [timeout_seconds]
# Serialises on the same lock as scripts/vita3k_run.sh (/tmp/osk_vita3k.lock) and waits for any other
# Vita3K instance to exit. Results: build/vita3k_results/bench_gxm/ (log, csv, bmp->png, emulator output).
# All timings produced under Vita3K are EMULATOR numbers.
set -u
root=$(cd "$(dirname "$0")/../.." && pwd)
vpk=${1:-$root/build/vita/bench/gxm/OSKBenchGxm.vpk}
timeout=${2:-400}
quick=${QUICK:-0}   # QUICK=1: verification scenes only + Vita3K colour-surface dumps
title=OSKA00001
VITA3K_BIN=${VITA3K_BIN:-$HOME/vita3k/Vita3K.app/Contents/MacOS/Vita3K}
UX0="$HOME/Library/Application Support/Vita3K/Vita3K/fs/ux0"
LOCK=${OSK_VITA3K_LOCK:-/tmp/osk_vita3k.lock}
out=$root/build/vita3k_results/bench_gxm
data="$UX0/data/opensk"

have_lock=0
emu_pid=""
cleanup() {
  [ -n "$emu_pid" ] && { kill "$emu_pid" 2>/dev/null; wait "$emu_pid" 2>/dev/null; }
  [ "$have_lock" = 1 ] && rm -rf "$LOCK"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

deadline=$((SECONDS + 900))
while ! mkdir "$LOCK" 2>/dev/null; do
  owner=$(cat "$LOCK/pid" 2>/dev/null)
  if [ -n "$owner" ] && ! kill -0 "$owner" 2>/dev/null; then
    mv "$LOCK" "$LOCK.stale.$$" 2>/dev/null && rm -rf "$LOCK.stale.$$"
    continue
  fi
  [ $SECONDS -lt $deadline ] || { echo "run_vita3k: lock held by ${owner:-?}" >&2; exit 3; }
  sleep 2
done
have_lock=1
echo $$ > "$LOCK/pid"
while pgrep -x Vita3K >/dev/null; do
  [ $SECONDS -lt $deadline ] || { echo "run_vita3k: another Vita3K is running" >&2; exit 3; }
  sleep 2
done

rm -rf "$UX0/app/$title" && mkdir -p "$UX0/app/$title" && unzip -oq "$vpk" -d "$UX0/app/$title" || exit 2
mkdir -p "$data" "$out"
rm -f "$data"/bench_gxm.csv "$data"/bench_gxm_log.txt "$data"/bench_*.bmp
rm -f "$out"/*
extra=""
# Real converted content (never bundled): symlink the converter outputs if present.
conv=${OSK_DATA_DIR:-$HOME/OpenSK-Vita-data}
mkdir -p "$data/bench_gxm"
for f in meshes.osk textures.osk; do
  [ -f "$conv/$f" ] && ln -sf "$conv/$f" "$data/bench_gxm/$f"
done
if [ "$quick" = 1 ]; then : > "$data/bench_gxm_quick"; extra="${V3K_EXTRA:-}"; else rm -f "$data/bench_gxm_quick"; fi

# Private config copy (the shared config.yml is never modified): surface sync ON so rendered frames are
# written back to guest memory and the bench's framebuffer dumps contain the image.
cfg="$out/../bench_gxm_vita3k.yml"
sed -e 's/^disable-surface-sync: .*/disable-surface-sync: false/' "$UX0/../../config.yml" > "$cfg"
"$VITA3K_BIN" -c "$cfg" -w $extra --frontend sdl -r "$title" > "$out/vita3k.out" 2>&1 &
emu_pid=$!
start=$SECONDS
status=timeout
winid_bin="$root/build/vita3k_results/winid"
[ -x "$winid_bin" ] || swiftc -O -o "$winid_bin" "$root/bench/gxm/tools/winid.swift" 2>/dev/null
shots_done=""
while [ $((SECONDS - start)) -lt "$timeout" ]; do
  sleep 1
  # QUICK mode: capture the emulator window while each verification scene is held on screen
  for ph in gallery scene3d real skin skin_pl; do
    case " $shots_done " in *" $ph "*) continue ;; esac
    if grep -aq "SHOW $ph" "$data/bench_gxm_log.txt" 2>/dev/null; then
      sleep 2
      wid=$("$winid_bin" Vita3K 2>/dev/null)
      [ -n "$wid" ] && screencapture -x -o -l "$wid" "$out/window_$ph.png" 2>/dev/null
      shots_done="$shots_done $ph"
    fi
  done
  if ! kill -0 "$emu_pid" 2>/dev/null; then status=emulator-exited; emu_pid=""; break; fi
  if grep -aq "bench complete\|osk_gfx_init FAILED" "$data/bench_gxm_log.txt" 2>/dev/null; then status=done; sleep 2; break; fi
done
echo "run_vita3k: status=$status after $((SECONDS - start)) s"
cp "$data"/bench_gxm.csv "$data"/bench_gxm_log.txt "$out/" 2>/dev/null
for b in "$data"/bench_*.bmp; do
  [ -f "$b" ] && sips -s format png "$b" --out "$out/$(basename "${b%.bmp}").png" >/dev/null 2>&1
done
ls -la "$out"
[ "$status" = done ]
