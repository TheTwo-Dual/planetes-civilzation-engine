#!/usr/bin/env bash
# Verify that the bundled example hooks are loadable through CIV_HOOKS_PATH.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APP="$ROOT/build/civsim"
WORLD="$ROOT/worldmap.bin"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

if [ ! -x "$APP" ]; then
    echo "missing $APP; run make -C Civilization app first" >&2
    exit 1
fi
if [ ! -f "$WORLD" ]; then
    MAP_SEED=12345 "$ROOT/tools/gen_worldmap.sh" "$WORLD" >/dev/null
fi

mkdir -p "$TMP/output"
cp "$WORLD" "$TMP/worldmap.bin"
(
    cd "$TMP"
    CIV_HOOKS_PATH="$ROOT/data/scripts/hooks/examples" \
        "$APP" 12345 500 --no-log >/dev/null 2>&1
)

summary="$(grep '期末存活政权' "$TMP/output/world_history.txt" | tail -1)"
survivors="$(printf '%s\n' "$summary" | sed -n 's/.*期末存活政权 \([0-9][0-9]*\).*/\1/p')"
population="$(printf '%s\n' "$summary" | sed -n 's/.*期末总人口 \([0-9][0-9]*\).*/\1/p')"

if [ "$survivors" != "29" ] || [ "$population" != "5159" ]; then
    echo "Hook smoke mismatch: expected 29/5159, got ${survivors:-?}/${population:-?}" >&2
    printf '%s\n' "$summary" >&2
    exit 1
fi
echo "Hook smoke OK: survivors=$survivors population=$population"
