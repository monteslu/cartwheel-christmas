#!/usr/bin/env bash
# Publish the selected full frames after reviewing tests/holiday-gallery.mjs on both renderers.
set -euo pipefail
cd "$(dirname "$0")/.."
for game in $(scripts/games.sh release); do
  shot=1; offset=12; doc=$game
  case "$game" in
    train|workshop|ornaments) shot=2 ;;
    sledrace) doc=sledrace-3; offset=36 ;;
    snowball) offset=36 ;;
    carols) shot=2; offset=0 ;;
  esac
  frame="out/gate/holiday/gl/$game-$offset.png"
  test "$(identify -format '%wx%h' "$frame")" = 1920x1080
  convert "$frame" -sampling-factor 4:4:4 -quality 93 "games/$game/art/shot-$shot.jpg"
  convert "$frame" -resize 1600x900 -sampling-factor 4:4:4 -quality 90 "docs/screenshots/$doc.jpg"
done
