#!/usr/bin/env bash
# A contact sheet of the game at its best and its worst moments, through romdev (tests/sledrace-look.mjs, the release
# cart's _auto build): every hill at the start, mid-race, over a jump and at the podium, two and four players in split
# screen, and close looks at a kid, a sled and the props. Writes out/sledrace-sheet/sheet-*.png (each a grid of full
# frames) to look at full size.
#   games/sledrace/tools/contact-sheet.sh [gl|webgpu]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
GPU="${1:-gl}"
OUT="$ROOT/out/sledrace-sheet"
rm -rf "$OUT" && mkdir -p "$OUT"
look() { node "$ROOT/tests/sledrace-look.mjs" --gpu "$GPU" --out out/sledrace-sheet "$@" > /dev/null; }
for h in 0 1 2; do
  look --env SLED_HILL=$h,SLED_PLAYERS=1,SLED_SEED=3 --shots 330,1300,2600,4000,4800 --tag h$h
done
look --env SLED_HILL=1,SLED_PLAYERS=2,SLED_SEED=4 --shots 60,1500 --tag p2
look --env SLED_HILL=2,SLED_PLAYERS=4,SLED_SEED=2 --shots 1500,3000 --tag p4
look --env SLED_HILL=0,SLED_PLAYERS=1,SLED_SEED=3,SLED_NO_HUD=1 --shots 900,1000 --cmds "@850 camr 0 -2.8 0.9 0.8 0 32" --tag kid
for t in h0 h1 h2; do montage "$OUT"/$t-*.png -tile 3x -geometry 960x540+4+4 -background '#101820' "$OUT/sheet-$t.png"; done
montage "$OUT"/p2-*.png "$OUT"/p4-*.png "$OUT"/kid-*.png -tile 3x -geometry 960x540+4+4 -background '#101820' "$OUT/sheet-split.png"
ls "$OUT"/sheet-*.png
