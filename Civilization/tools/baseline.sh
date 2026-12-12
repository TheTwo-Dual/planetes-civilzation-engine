#!/usr/bin/env bash
# Golden Baseline capture / compare for the civilization simulator.
#
# A run is fully defined by (map seed, simulation seed, turn count). The map is
# generated on demand by tools/gen_worldmap.sh when worldmap.bin is missing.
#
# Usage:
#   tools/baseline.sh capture   store current outputs as the golden baseline
#   tools/baseline.sh check     run the simulation and diff against golden
#
# Env:
#   BASELINE_TURNS     turn count for the run   (default 500)
#   BASELINE_SIM_SEED  simulation RNG seed      (default 12345)
#   MAP_SEED           world generation seed    (default 12345)
#   BASELINE_DIR       golden output directory  (default tools/baseline/golden)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOLS="$ROOT/tools"
APP="$ROOT/build/civsim"
WORLD="$ROOT/worldmap.bin"
TURNS="${BASELINE_TURNS:-500}"
SIM_SEED="${BASELINE_SIM_SEED:-12345}"
MAP_SEED="${MAP_SEED:-12345}"
GOLDEN="${BASELINE_DIR:-$TOOLS/baseline/golden}"

prepare() {
  make -C "$ROOT" app >/dev/null
  if [ ! -f "$WORLD" ]; then
    MAP_SEED="$MAP_SEED" "$TOOLS/gen_worldmap.sh" "$WORLD" >/dev/null
  fi
}

run_sim() {
  local dir="$1"
  mkdir -p "$dir/output"
  cp -f "$WORLD" "$dir/worldmap.bin"
  (
    cd "$dir"
    "$APP" "$SIM_SEED" "$TURNS" --no-log >/dev/null 2>&1
  )
}

# Stable content fingerprint of a run directory. `find | LC_ALL=C sort`
# makes the file order locale-independent, and `xargs -r` tolerates an
# empty output dir (no cat invocation, no non-zero exit under set -e).
fingerprint() {
  local dir="$1"
  local files hash
  files="$(find "$dir/output" -maxdepth 1 -type f 2>/dev/null | wc -l)"
  hash="$(
    cd "$dir/output" 2>/dev/null &&
    find . -maxdepth 1 -type f 2>/dev/null | LC_ALL=C sort | xargs -r cat
  )"
  hash="$(printf '%s' "$hash" | sha256sum | cut -c1-16)"
  printf 'turns=%s sim_seed=%s map_seed=%s files=%s hash=%s\n' \
         "${TURNS}" "${SIM_SEED}" "${MAP_SEED}" "${files}" "${hash}"
}

compare() {
  local run="$1"
  local failed=0
  echo "Baseline check: turns=$TURNS sim_seed=$SIM_SEED map_seed=$MAP_SEED"

  if [ ! -d "$GOLDEN" ] || [ -z "$(ls -A "$GOLDEN" 2>/dev/null)" ]; then
    echo "No golden baseline at $GOLDEN; run 'tools/baseline.sh capture' first" >&2
    return 1
  fi

  for g in "$GOLDEN"/*; do
    [ -f "$g" ] || continue
    local name
    name="$(basename "$g")"
    local r="$run/output/$name"
    if [ ! -f "$r" ]; then
      echo "MISSING  $name"
      failed=1
    elif cmp -s "$g" "$r"; then
      echo "SAME     $name"
    else
      # cmp -l exits non-zero whenever the files differ. Tolerate that under
      # `set -e`/`pipefail` so every differing file is reported instead of
      # aborting at the first one.
      local n
      n="$(cmp -l "$g" "$r" 2>/dev/null | wc -l || true)"
      if [ "$n" -eq 0 ]; then
        # No differing common bytes: the files differ only by length.
        local gs rs
        gs="$(wc -c < "$g")"
        rs="$(wc -c < "$r")"
        echo "DIFF     $name  length_only=true golden_bytes=$gs run_bytes=$rs"
      else
        echo "DIFF     $name  differing_bytes=$n"
      fi
      failed=1
    fi
  done

  if [ -d "$run/output" ]; then
    for r in "$run"/output/*; do
      [ -f "$r" ] || continue
      local name
      name="$(basename "$r")"
      if [ ! -f "$GOLDEN/$name" ]; then
        echo "EXTRA    $name"
        failed=1
      fi
    done
  fi

  if [ "$failed" -eq 0 ]; then
    echo "Baseline OK: all output files match golden"
  else
    echo "Baseline MISMATCH: see entries above"
  fi
  return "$failed"
}

case "${1:-check}" in
  capture|update)
    prepare
    tmp="$(mktemp -d)"
    run_sim "$tmp"
    mkdir -p "$GOLDEN"
    # Remove stale snapshots from a previous run before installing the new set.
    find "$GOLDEN" -maxdepth 1 -type f -delete
    cp -f "$tmp"/output/* "$GOLDEN"/
    echo "Captured golden baseline from $tmp into $GOLDEN"
    ls -l "$GOLDEN"
    echo "fingerprint: $(fingerprint "$tmp")"
    ;;
  check)
    prepare
    tmp="$(mktemp -d)"
    run_sim "$tmp"
    compare "$tmp"
    echo "fingerprint: $(fingerprint "$tmp")"
    ;;
  *)
    echo "Usage: $0 [capture|update|check]" >&2
    exit 2
    ;;
esac
