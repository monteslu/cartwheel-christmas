#!/usr/bin/env bash
# Builds the houses and the lantern into assets/models (tools/blender/models.py, headless Blender from flatpak).
#   games/sleigh/tools/make-models.sh [model ...]
# BLENDER overrides the command (default: flatpak run --filesystem=home org.blender.Blender).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="$(cd "$HERE/../assets/models" && pwd)"
BLENDER="${BLENDER:-flatpak run --filesystem=home org.blender.Blender}"
$BLENDER --background --factory-startup --python "$HERE/blender/models.py" -- "$OUT" "$@" 2>&1 | grep -E "^wrote|Error|Traceback|models done"
