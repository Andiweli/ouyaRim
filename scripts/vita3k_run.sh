#!/usr/bin/env bash
# Install a VPK (or update an eboot) into Vita3K, run it for at most N seconds, collect logs.
#
#   scripts/vita3k_run.sh --vpk build/vita/engine/app/OpenSKVita.vpk [options]
#   scripts/vita3k_run.sh --eboot path/eboot.bin --title-id OSKV00001 [options]
#
# Options:
#   --title-id ID        required with --eboot; read from the VPK otherwise
#   --data SRC[:DEST]    copy a file or directory into ux0:data/opensk/DEST (repeatable;
#                        a trailing / on SRC copies the directory's contents, as in rsync)
#   --temp-data SRC:DEST copy one file to ux0:data/opensk/DEST for this run only: DEST must not exist yet
#                        (the folder is shared), and it is removed again before the lock is released
#                        (e.g. a data_root.txt pointing at a private pak folder; repeatable)
#   --seconds N          maximum run time (default 60)
#   --done-marker REGEX  stop as soon as the log matches; fail if it never does
#   --log NAME           the app's log file in ux0:data/opensk/ (default log.txt)
#   --out DIR            results folder (default build/vita3k_results/<time>-<title>)
#   --lock-wait N        seconds to wait for the emulator to be free (default 900)
#   --window-shot SECS   capture the emulator window (macOS screencapture) SECS after launch;
#                        repeatable, PNGs land in the results folder as window_<SECS>s.png
#   --title-screen       OpenSK: show the title screen at boot (default: write ux0:data/opensk/autostart.txt
#                        for the run so the app boots straight into the game; removed afterwards)
#   --surface-sync       enable surface sync in the run's private config copy, so the app's own
#                        framebuffer dumps (BMP) contain the image (the shared config.yml is untouched)
# Emulator audio is always muted (private config copy with audio-volume 0).
#
# Exit: 0 ok | 1 crash marker or emulator failure | 2 usage/setup | 3 emulator busy |
#       4 the app wrote no log | 5 --done-marker never seen
#
# Env: VITA3K_BIN, VITA3K_FS, OSK_CRASH_RE (extended regex), OSK_VITA3K_LOCK.
#
# Runs serialise on a lock directory and also wait for any Vita3K started by other means.
# Only the emulator process started here is ever killed.
# Vita3K results show correctness only: never quote its speed or memory capacity.
set -u

# Prefer the patched fork build (~/vita3k-fork: a copy of the Vita3K-hwsim app with no portable folder, so it uses the
# shared config and fs). Stock Vita3K aborts on pipelines whose fragment program reads a varying the vertex program
# does not write (MoltenVK); the fork zero-fills them and logs "varying mismatch" naming the program pair.
if [ -z "${VITA3K_BIN:-}" ] && [ -x "$HOME/vita3k-fork/Vita3K.app/Contents/MacOS/Vita3K" ]; then
  VITA3K_BIN=$HOME/vita3k-fork/Vita3K.app/Contents/MacOS/Vita3K
  export SDL_VULKAN_LIBRARY=${SDL_VULKAN_LIBRARY:-libvulkan.1.dylib} # SDL's bundled MoltenVK clashes with vulkan.hpp's loader
fi
VITA3K_BIN=${VITA3K_BIN:-$HOME/vita3k/Vita3K.app/Contents/MacOS/Vita3K}
VITA3K_FS=${VITA3K_FS:-"$HOME/Library/Application Support/Vita3K/Vita3K/fs"}
LOCK=${OSK_VITA3K_LOCK:-/tmp/osk_vita3k.lock}
# Vita3K |C| = critical. The rest are crash words from the emulator or our own log.
CRASH_RE=${OSK_CRASH_RE:-'\|C\||Invalid (read|write|memory)|Unhandled|SIGSEGV|SIGBUS|SIGABRT|Segmentation fault|Access violation|Undefined instruction|(data|prefetch) abort|FATAL|PANIC|ASSERT(ION)? FAIL'}

die() { echo "vita3k_run: $*" >&2; exit 2; }
usage() { sed -n '2,34p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-2}"; }

title_screen=0 autostart_made=0 surface_sync=0 vpk="" eboot="" title="" seconds=60 marker="" out="" lock_wait=900 log=log.txt
data=()
temp_data=()
temp_made=()
shots=()
while [ $# -gt 0 ]; do
  case "$1" in
    -h|--help) usage 0 ;;
    --surface-sync) surface_sync=1; shift; continue ;;
    --title-screen) title_screen=1; shift; continue ;;
    --vpk|--eboot|--title-id|--data|--temp-data|--seconds|--done-marker|--log|--out|--lock-wait|--window-shot)
      [ $# -ge 2 ] || die "$1 needs a value" ;;
    *) die "unknown argument: $1 (see --help)" ;;
  esac
  case "$1" in
    --vpk) vpk=$2 ;;
    --eboot) eboot=$2 ;;
    --title-id) title=$2 ;;
    --data) data+=("$2") ;;
    --temp-data) temp_data+=("$2") ;;
    --seconds) seconds=$2 ;;
    --done-marker) marker=$2 ;;
    --log) log=$2 ;;
    --out) out=$2 ;;
    --lock-wait) lock_wait=$2 ;;
    --window-shot) shots+=("$2") ;;
  esac
  shift 2
done

case "$log" in */*|'') die "--log takes a file name" ;; esac
[ -x "$VITA3K_BIN" ] || die "Vita3K not found at $VITA3K_BIN"
[ -d "$VITA3K_FS/ux0" ] || die "no ux0 under $VITA3K_FS"
[ -n "$vpk" ] || [ -n "$eboot" ] || usage
[ -z "$vpk" ] || [ -f "$vpk" ] || die "no such VPK: $vpk"
[ -z "$eboot" ] || [ -f "$eboot" ] || die "no such eboot: $eboot"

if [ -n "$vpk" ] && [ -z "$title" ]; then
  title=$(python3 -I - "$vpk" <<'PY'
import struct, sys, zipfile
sfo = zipfile.ZipFile(sys.argv[1]).read("sce_sys/param.sfo")
_, _, keys, vals, n = struct.unpack_from("<4sIIII", sfo)
for i in range(n):
    key_off, _, length, _, val_off = struct.unpack_from("<HHIII", sfo, 20 + 16 * i)
    key = sfo[keys + key_off:sfo.index(b"\0", keys + key_off)]
    if key == b"TITLE_ID":
        print(sfo[vals + val_off:vals + val_off + length].rstrip(b"\0").decode())
PY
  ) || die "cannot read TITLE_ID from $vpk"
fi
[[ "$title" =~ ^[A-Z0-9]{9}$ ]] || die "bad or missing title id: '$title'"

out=${out:-build/vita3k_results/$(date +%Y%m%d-%H%M%S)-$title}
mkdir -p "$out" || die "cannot create $out"
rm -f "$out/$log" "$out/vita3k.out" "$out/summary.txt"

emu_pid=""
have_lock=0
# SIGTERM alone is not enough: with a hung guest Vita3K never finishes shutting down.
kill_emu() {
  [ -n "$emu_pid" ] || return 0
  kill "$emu_pid" 2>/dev/null
  for _ in 1 2 3 4 5; do kill -0 "$emu_pid" 2>/dev/null || break; sleep 1; done
  kill -9 "$emu_pid" 2>/dev/null
  wait "$emu_pid" 2>/dev/null
  emu_pid=""
}
cleanup() {
  kill_emu
  [ "$autostart_made" = 1 ] && rm -f "$datadir/autostart.txt"
  for f in ${temp_made[@]+"${temp_made[@]}"}; do rm -f "$f"; done
  [ "$have_lock" = 1 ] && rm -rf "$LOCK"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

# --- serialise ---------------------------------------------------------------------------
deadline=$((SECONDS + lock_wait))
while ! mkdir "$LOCK" 2>/dev/null; do
  owner=$(cat "$LOCK/pid" 2>/dev/null)
  if [ -n "$owner" ] && ! kill -0 "$owner" 2>/dev/null; then
    mv "$LOCK" "$LOCK.stale.$$" 2>/dev/null && rm -rf "$LOCK.stale.$$"
    continue
  fi
  [ $SECONDS -lt $deadline ] || { echo "vita3k_run: lock $LOCK held by ${owner:-?}" >&2; exit 3; }
  sleep 2
done
have_lock=1
echo $$ > "$LOCK/pid"
while pgrep -x Vita3K >/dev/null; do
  [ $SECONDS -lt $deadline ] || { echo "vita3k_run: another Vita3K is still running" >&2; exit 3; }
  sleep 2
done

# --- install -----------------------------------------------------------------------------
app="$VITA3K_FS/ux0/app/$title"
datadir="$VITA3K_FS/ux0/data/opensk"
if [ -n "$vpk" ]; then
  # Clean reinstall for our own title ids only; leave anything else in place.
  case "$title" in OSK*) rm -rf "$app" ;; esac
  mkdir -p "$app" && unzip -oq "$vpk" -d "$app" || die "install failed"
fi
if [ -n "$eboot" ]; then
  mkdir -p "$app/sce_sys" && cp "$eboot" "$app/eboot.bin" || die "eboot copy failed"
  if [ ! -f "$app/sce_sys/param.sfo" ]; then
    "${VITASDK:-$HOME/vitasdk}/bin/vita-mksfoex" -s TITLE_ID="$title" "OSK $title" \
      "$app/sce_sys/param.sfo" >/dev/null || die "cannot create param.sfo"
  fi
fi

# Move the previous log aside so a stale line cannot satisfy --done-marker or be reported as
# this run's. Other files in the folder belong to other tools: leave them. Only files written
# during this run are collected below.
mkdir -p "$datadir"
[ -f "$datadir/$log" ] && mv "$datadir/$log" "$out/previous-$log"

for spec in ${data[@]+"${data[@]}"}; do
  src=${spec%%:*}
  dest=""
  [ "$src" != "$spec" ] && dest=${spec#*:}
  [ -e "$src" ] || die "no such data: $src"
  case "$dest" in /*|*..*) die "bad data destination: $dest" ;; esac
  mkdir -p "$(dirname "$datadir/${dest:-x}")"
  rsync -a "$src" "$datadir/$dest" || die "data copy failed: $src"
done
for spec in ${temp_data[@]+"${temp_data[@]}"}; do
  src=${spec%%:*}
  dest=${spec#*:}
  [ "$src" != "$spec" ] && [ -n "$dest" ] || die "--temp-data needs SRC:DEST"
  [ -f "$src" ] || die "no such file: $src"
  case "$dest" in /*|*..*|*/*) die "bad temp data destination: $dest" ;; esac
  [ ! -e "$datadir/$dest" ] || die "--temp-data: $dest already exists in the shared folder (not ours to replace)"
  cp "$src" "$datadir/$dest" || die "temp data copy failed: $src"
  temp_made+=("$datadir/$dest")
done
if [ "$title_screen" = 0 ] && [ ! -e "$datadir/autostart.txt" ]; then
  echo "vita3k_run" > "$datadir/autostart.txt" && autostart_made=1
fi
touch "$out/.start"

# --- run ---------------------------------------------------------------------------------
# Always run from a private config copy with emulator audio muted (audio-volume 0: the user works next to these runs;
# the app's audio code still runs, only the emulator output is silent). The shared config.yml is never modified here.
ss_expr='s/^audio-volume: .*/audio-volume: 0/'
[ "$surface_sync" = 1 ] && ss_expr='s/^disable-surface-sync: .*/disable-surface-sync: false/'
sed -e "$ss_expr" -e 's/^audio-volume: .*/audio-volume: 0/' \
  "$(dirname "$VITA3K_FS")/config.yml" > "$out/vita3k_config.yml" || die "cannot write private config"
grep -q '^audio-volume: 0$' "$out/vita3k_config.yml" || echo 'audio-volume: 0' >> "$out/vita3k_config.yml"
cfg_args=(-c "$out/vita3k_config.yml")
"$VITA3K_BIN" ${cfg_args[@]+"${cfg_args[@]}"} --frontend sdl -r "$title" > "$out/vita3k.out" 2>&1 &
emu_pid=$!
start=$SECONDS
status=timeout
emu_rc=""
shots_done=" "
ROOT_DIR=$(cd "$(dirname "$0")/.." && pwd)
winid_bin="$ROOT_DIR/build/vita3k_results/winid"
if [ ${#shots[@]} -gt 0 ] && { [ ! -x "$winid_bin" ] || [ "$ROOT_DIR/bench/gxm/tools/winid.swift" -nt "$winid_bin" ]; }; then
  mkdir -p "$(dirname "$winid_bin")" && swiftc -O -o "$winid_bin" "$ROOT_DIR/bench/gxm/tools/winid.swift" 2>/dev/null
fi
while [ $((SECONDS - start)) -lt "$seconds" ]; do
  sleep 1
  for t in ${shots[@]+"${shots[@]}"}; do
    case "$shots_done" in *" $t "*) continue ;; esac
    if [ $((SECONDS - start)) -ge "$t" ]; then
      wid=$("$winid_bin" Vita3K "$title" 2>/dev/null)
      [ -n "$wid" ] && screencapture -x -o -l "$wid" "$out/window_${t}s.png" 2>/dev/null
      shots_done="$shots_done$t "
    fi
  done
  if ! kill -0 "$emu_pid" 2>/dev/null; then
    wait "$emu_pid"; emu_rc=$?
    status=emulator-exited
    break
  fi
  if [ -n "$marker" ] && grep -aqE -- "$marker" "$datadir/$log" 2>/dev/null; then
    status=done-marker
    break
  fi
  # Vita3K keeps running after the app exits; it tears the Vulkan device down first.
  if awk '/Created [0-9]+ swapchain images/{s=1} s && /Destroying VkInstance/{f=1} END{exit !f}' \
      "$out/vita3k.out"; then
    status=app-exited
    break
  fi
done
ran=$((SECONDS - start))
sleep 1
kill_emu

# --- collect -----------------------------------------------------------------------------
find "$datadir" -maxdepth 2 -type f \( -name "$log" -o -name '*.log' -o -name '*log.txt' \
    -o -name '*.csv' -o -name '*.json' -o -name '*.bmp' \) \
  -newer "$out/.start" -exec cp {} "$out/" \;
rm -f "$out/.start"

crashes=$( { grep -aHnE -- "$CRASH_RE" "$out/vita3k.out"; grep -aHnE -- "$CRASH_RE" "$out/$log"; } 2>/dev/null )
rc=0
[ -n "$marker" ] && ! grep -aqE -- "$marker" "$out/$log" 2>/dev/null && rc=5
[ -f "$out/$log" ] || rc=4
[ -n "$emu_rc" ] && [ "$emu_rc" != 0 ] && rc=1
[ -n "$crashes" ] && rc=1

{
  echo "title=$title status=$status seconds=$ran emulator_rc=${emu_rc:-killed-by-runner} exit=$rc"
  echo "note: Vita3K run - correctness only, not performance"
  if [ -n "$crashes" ]; then
    echo "--- crash markers (first 20)"
    printf '%s\n' "$crashes" | head -20
  fi
  # guest shader bug: a fragment program reading varyings its vertex program never writes (patched fork only)
  if grep -q "varying mismatch" "$out/vita3k.out" 2>/dev/null; then
    echo "--- varying mismatches (fragment reads what the vertex program does not write: undefined on the Vita)"
    grep "varying mismatch" "$out/vita3k.out" | sed 's/.*varying mismatch: //' | head -20
  fi
  echo "--- files"
  ls "$out"
} | tee "$out/summary.txt"
exit $rc
