#!/usr/bin/env bash
# Builds Sled Dash's Blender props (tools/blender/props.py, headless Blender from flatpak) into assets/models/props.
#   games/sledrace/tools/make-blender-props.sh [name ...]      (OUT=<dir> writes them elsewhere, to compare)
# BLENDER overrides the command (default: flatpak run --filesystem=home org.blender.Blender).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${OUT:-$HERE/../assets/models/props}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
BLENDER="${BLENDER:-flatpak run --filesystem=home org.blender.Blender}"
LOG="$(mktemp -p "$OUT" .blender-log.XXXXXX)"
trap 'rm -f "$LOG"' EXIT
if ! $BLENDER --background --factory-startup --python "$HERE/blender/props.py" -- "$OUT" "$@" > "$LOG" 2>&1 || ! grep -q "^props done" "$LOG"; then
  grep -E "Error|Traceback|line [0-9]+" "$LOG" | tail -20
  echo "make-blender-props: Blender failed" >&2
  exit 1
fi
grep -E "^wrote" "$LOG"
