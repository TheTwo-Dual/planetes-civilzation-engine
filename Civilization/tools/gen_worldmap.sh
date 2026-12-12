#!/usr/bin/env bash
# Generate worldmap.bin for the civilization simulator.
#
# The simulator expects WORLD_WIDTH=WORLD_HEIGHT=600 and BUFFER_SIZE=0
# (see Civilization/Constants.h), so the provided Weather-Terrain source is
# compiled with OUT_WIDTH=OUT_HEIGHT=600 and BUFFER=0. The original generator
# source is left untouched; an adapted copy is written under build/.
#
# Usage: tools/gen_worldmap.sh [output_path]
# Env:   MAP_SEED   world generation seed (default 12345)
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SEED="${MAP_SEED:-12345}"
OUT="${1:-$ROOT/worldmap.bin}"
BUILD="$ROOT/build"
WORK="$BUILD/gen_weather.cpp"

GEN_SRC="$ROOT/tools/worldgen/Weather-Terrain.cpp"
if [ ! -f "$GEN_SRC" ]; then
  # Backward-compatible fallback for older workspaces that keep the
  # generator in a sibling directory.
  for f in "$ROOT"/../*/Weather-Terrain.cpp; do
    if [ -f "$f" ]; then
      GEN_SRC="$f"
      break
    fi
  done
fi

if [ ! -f "$GEN_SRC" ]; then
  echo "gen_worldmap: worldgen/Weather-Terrain.cpp not found" >&2
  exit 1
fi

mkdir -p "$BUILD"

# Adapt only the world-size constants; leave the generator algorithms intact.
sed -e 's/^const int OUT_WIDTH   = 1200;/const int OUT_WIDTH   = 600;/' \
    -e 's/^const int OUT_HEIGHT  = 1200;/const int OUT_HEIGHT  = 600;/' \
    -e 's/^const int BUFFER      = 150;/const int BUFFER      = 0;/' \
    "$GEN_SRC" > "$WORK"

if ! grep -q 'const int OUT_WIDTH   = 600;' "$WORK"; then
  echo "gen_worldmap: failed to adapt generator constants" >&2
  exit 1
fi

g++ -std=c++14 -O2 "$WORK" -o "$BUILD/weather_gen"
"$BUILD/weather_gen" --seed "$SEED" --out "$OUT"
echo "gen_worldmap: wrote $OUT (seed $SEED)"
