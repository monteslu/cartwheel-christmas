#!/usr/bin/env bash
# Builds Tinsel Tracks' models (tools/blender/train.py, headless Blender from flatpak) into assets/models.
#   games/train/tools/make-models.sh [name ...]      (OUT=<dir> writes them elsewhere, to compare)
# BLENDER overrides the command (default: flatpak run --filesystem=home org.blender.Blender).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${OUT:-$HERE/../assets/models}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
BLENDER="${BLENDER:-flatpak run --filesystem=home org.blender.Blender}"
LOG="$(mktemp -p "$OUT" .blender-log.XXXXXX)"
trap 'rm -f "$LOG"' EXIT
if ! $BLENDER --background --factory-startup --python "$HERE/blender/train.py" -- "$OUT" "$@" > "$LOG" 2>&1 || ! grep -q "^models done" "$LOG"; then
  grep -E "Error|Traceback|line [0-9]+" "$LOG" | tail -20
  echo "make-models: Blender failed" >&2
  exit 1
fi
grep -E "^wrote" "$LOG"
