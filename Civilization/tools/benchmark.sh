#!/usr/bin/env bash
# Run a fixed 1000-turn simulation and print wall time / peak RSS.
#
# Usage: tools/benchmark.sh [turns] [sim_seed] [map_seed]
# Env:   BENCHMARK_TURNS, BENCHMARK_SIM_SEED, MAP_SEED
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TURNS="${1:-${BENCHMARK_TURNS:-1000}}"
SIM_SEED="${2:-${BENCHMARK_SIM_SEED:-12345}}"
MAP_SEED="${3:-${MAP_SEED:-12345}}"
WORLD="$ROOT/worldmap.bin"
APP="$ROOT/build/civsim"

make -C "$ROOT" app >/dev/null

if [ ! -f "$WORLD" ]; then
  MAP_SEED="$MAP_SEED" "$ROOT/tools/gen_worldmap.sh" "$WORLD" >/dev/null
fi

RUN_DIR="$(mktemp -d)"
trap 'rm -rf "$RUN_DIR"' EXIT
mkdir -p "$RUN_DIR/output"
cp -f "$WORLD" "$RUN_DIR/worldmap.bin"

python3 - "$APP" "$SIM_SEED" "$TURNS" "$RUN_DIR" <<'PY'
import resource
import subprocess
import sys
import time

app, sim_seed, turns, run_dir = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
start = time.perf_counter()
proc = subprocess.run([app, sim_seed, turns, "--no-log"],
                      cwd=run_dir, stdout=subprocess.DEVNULL,
                      stderr=subprocess.DEVNULL)
elapsed = time.perf_counter() - start
peak_kb = resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss
print("benchmark: turns=%s sim_seed=%s elapsed_sec=%.3f peak_rss_mb=%.1f rc=%d"
      % (turns, sim_seed, elapsed, peak_kb / 1024.0, proc.returncode))
sys.exit(proc.returncode)
PY
