#!/usr/bin/env bash
# Build a clean handoff archive or a temporary full-workspace snapshot.
#
# Usage:
#   tools/package_handoff.sh handoff [output_dir]
#   tools/package_handoff.sh workspace [output_dir]
#
# handoff:
#   git-tracked sources/docs/tests/data/golden + maps + metadata.
#   Excludes .git, build, output, runs.
#
# workspace:
#   Everything except .git and output archives.
#   Includes build, output, runs, maps. Use for local migration, not publication.
set -euo pipefail

MODE="${1:-handoff}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="${2:-$(dirname "$ROOT")/dist}"
VERSION="$(cat "$ROOT/VERSION")"
DATE="${PACKAGE_DATE:-$(date +%Y%m%d)}"
NAME="planetes-civilzation-engine-${VERSION}-${MODE}-${DATE}"

case "$MODE" in
  handoff|workspace) ;;
  *) echo "Usage: $0 [handoff|workspace] [output_dir]" >&2; exit 2 ;;
esac

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
DEST="$STAGE/$NAME"
mkdir -p "$DEST"

if [ "$MODE" = "handoff" ]; then
  git -C "$ROOT" archive --format=tar HEAD | tar -xf - -C "$DEST"
  # Include the current handoff docs even if they are not committed yet.
  if [ -d "$ROOT/docs/handoff" ]; then
    mkdir -p "$DEST/docs/handoff"
    cp -a "$ROOT/docs/handoff/." "$DEST/docs/handoff/"
  fi
  for asset in worldmap.bin worldmap_rivers.bin; do
    if [ -f "$ROOT/Civilization/$asset" ]; then
      cp -f "$ROOT/Civilization/$asset" "$DEST/Civilization/$asset"
    else
      echo "warning: missing Civilization/$asset (recipient can regenerate it)" >&2
    fi
  done
else
  tar -C "$ROOT" \
    --exclude=.git \
    --exclude=dist \
    --exclude='*.tar.gz' \
    --exclude='*.tar.gz.sha256' \
    -cf - . | tar -xf - -C "$DEST"
fi

{
  echo "name: $NAME"
  echo "mode: $MODE"
  echo "version: $VERSION"
  echo "packaged_at: $(date -u '+%Y-%m-%dT%H:%M:%SZ')"
  echo "branch: $(git -C "$ROOT" branch --show-current)"
  echo "commit: $(git -C "$ROOT" rev-parse HEAD)"
  echo "commit_short: $(git -C "$ROOT" rev-parse --short HEAD)"
  echo "source_root: $ROOT"
  echo
  echo "git_status_short:"
  git -C "$ROOT" status --short || true
} > "$DEST/GIT_INFO.txt"

(
  cd "$DEST"
  find . -type f ! -name PACKAGE_MANIFEST.txt ! -name SHA256SUMS -print0 \
    | LC_ALL=C sort -z | xargs -0 sha256sum
) > "$DEST/PACKAGE_MANIFEST.txt"

(
  cd "$DEST"
  find . -type f ! -name SHA256SUMS -print0 \
    | LC_ALL=C sort -z | xargs -0 sha256sum
) > "$DEST/SHA256SUMS"

tar -czf "$OUT/$NAME.tar.gz" -C "$STAGE" "$NAME"
(
  cd "$OUT"
  sha256sum "$NAME.tar.gz" > "$NAME.tar.gz.sha256"
)

echo "Created: $OUT/$NAME.tar.gz"
echo "Checksum: $OUT/$NAME.tar.gz.sha256"
echo "Size: $(du -h "$OUT/$NAME.tar.gz" | cut -f1)"
