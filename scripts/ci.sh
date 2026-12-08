#!/usr/bin/env bash
# Full local check: host build + tests, Vita build, no-GL guard, artefact sizes.
#   scripts/ci.sh [--clean] [--require-vpk] [--host-only] [--bench]
# --bench (optional, ~2.5 min, needs the converted paks): runs the benchmark routes on the host
# (scripts/bench_slice.sh host) and fails on a regression against bench/baselines/*.host.json.
# Every stage runs even if an earlier one failed; exit is non-zero if any stage failed.
set -u -o pipefail
cd "$(dirname "$0")/.." || exit 2

clean=0 require_vpk=0 host_only=0 bench=0
for a in "$@"; do
  case "$a" in
    --clean) clean=1 ;;
    --require-vpk) require_vpk=1 ;;
    --host-only) host_only=1 ;;
    --bench) bench=1 ;;
    *) echo "usage: scripts/ci.sh [--clean] [--require-vpk] [--host-only] [--bench]" >&2; exit 2 ;;
  esac
done
export VITASDK="${VITASDK:-$HOME/vitasdk}"

failed=()
stage() { # name command...
  local name=$1
  shift
  echo
  echo "=== $name"
  if ! "$@"; then
    failed+=("$name")
    echo "=== $name FAILED" >&2
    return 1
  fi
}

host() {
  cmake --preset host && cmake --build --preset host && ctest --preset host --no-tests=error
}
vita() {
  [ -f "$VITASDK/share/vita.toolchain.cmake" ] || { echo "no VitaSDK at $VITASDK" >&2; return 1; }
  cmake --preset vita && cmake --build --preset vita
}
sizes() {
  local found=0 vpks=0 f
  while IFS= read -r f; do
    file -b "$f" | grep -q '^ELF 32-bit.*executable.*ARM' || continue
    "$VITASDK/bin/arm-vita-eabi-size" "$f" || return 1
    found=1
  done < <(find build/vita -type f -perm -u+x ! -path '*/CMakeFiles/*' ! -name '*.velf' ! -name '*.bin' | sort)
  while IFS= read -r f; do
    printf '%10d bytes  %s\n' "$(wc -c < "$f")" "$f"
    vpks=1
  done < <(find build/vita -type f \( -name '*.vpk' -o -name eboot.bin \) | sort)
  [ $found = 1 ] || echo "no Vita executables built yet"
  if [ $require_vpk = 1 ] && [ $vpks = 0 ]; then
    echo "--require-vpk: no VPK produced" >&2
    return 1
  fi
}

bench_host() {
  rm -rf build/bench/ci
  scripts/bench_slice.sh host --no-build --compare --out build/bench/ci
  local rc=$?
  [ $rc = 3 ] && { echo "bench: skipped (no converted paks)"; return 0; }
  return $rc
}

[ $clean = 1 ] && rm -rf build/host build/vita
stage "no-GL guard" sh scripts/check_no_gl.sh .
stage "host build + tests" host && [ $bench = 1 ] && stage "bench routes (host vs baseline)" bench_host
if [ $host_only = 0 ]; then
  if stage "Vita build" vita; then
    stage "artefact sizes" sizes
  fi
fi

echo
if [ ${#failed[@]} -gt 0 ]; then
  printf 'ci: FAILED: %s\n' "$(IFS=,; echo "${failed[*]}")" >&2
  exit 1
fi
echo "ci: OK"
