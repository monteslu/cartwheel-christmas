#!/usr/bin/env bash
# Contact sheets of the game as players see it, through romdev (tests/sledrace-look.mjs, the release cart's _auto
# build): every hill at many moments of a race one player (the start, every 10 s of the race, the podium), two and four
# players in split screen at moments through the race, and close looks at a kid, a sled and the podium. The best and
# the worst moments are both in there: nothing is picked. Writes out/sledrace-sheet/sheet-*.jpg (grids of whole frames)
# and every frame on its own, to look at full size.
#   games/sledrace/tools/contact-sheet.sh [gl|webgpu] [--compose-only]   (--compose-only: the frames already taken)
set -euo pipefail
COMPOSE_ONLY=0
[ "${2:-}" = --compose-only ] && COMPOSE_ONLY=1
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
GPU="${1:-gl}"
OUT="$ROOT/out/sledrace-sheet"
[ $COMPOSE_ONLY = 1 ] || { rm -rf "$OUT" && mkdir -p "$OUT"; }
look() { [ $COMPOSE_ONLY = 1 ] && return 0; node "$ROOT/tests/sledrace-look.mjs" --gpu "$GPU" --out out/sledrace-sheet "$@" > /dev/null; }
# one player, each hill: frames from the countdown to the finish, every ten seconds or so of the race
look --env SLED_HILL=0,SLED_PLAYERS=1,SLED_SEED=3 --shots 330,900,1500,2100,2700,3300,3900,4500,5100 --tag h0
look --env SLED_HILL=1,SLED_PLAYERS=1,SLED_SEED=4 --shots 330,900,1500,2100,2700,3300,3900,4500,5100 --tag h1
look --env SLED_HILL=2,SLED_PLAYERS=1,SLED_SEED=5 --shots 330,900,1500,2100,2700,3300,3900,4500,5100 --tag h2
# split screen: two players side by side, four in quadrants
look --env SLED_HILL=1,SLED_PLAYERS=2,SLED_SEED=4 --shots 900,1800,2700 --tag p2
look --env SLED_HILL=2,SLED_PLAYERS=4,SLED_SEED=2 --shots 900,1800,2700,3600 --tag p4
look --env SLED_HILL=0,SLED_PLAYERS=3,SLED_SEED=6 --shots 1500 --tag p3
# close: a kid on each kind of sled from beside and in front, and the podium
look --env SLED_HILL=0,SLED_PLAYERS=1,SLED_SEED=3,SLED_NO_HUD=1 --shots 900,1000,1100,1200 --cmds "@860 camr 0 -2.6 0.9 0.9 0 34;@960 camr 1 -2.6 0.9 0.9 0 34;@1060 camr 2 -2.6 0.9 0.9 0 34;@1160 camr 3 -2.6 0.9 0.9 0 34" --tag kid
mont() { local out="${@: -1}"; montage "${@:1:$#-1}" -tile 3x -geometry 960x540+4+4 -background '#101820' -quality 88 "$out"; }
for t in h0 h1 h2; do mont $(ls "$OUT"/$t-*.png | sort -t- -k2 -n) "$OUT/sheet-$t.jpg"; done
mont "$OUT"/h0-1500.png "$OUT"/h0-3300.png "$OUT"/h0-4500.png "$OUT"/h1-1500.png "$OUT"/h1-2700.png "$OUT"/h1-3900.png "$OUT"/h2-1500.png "$OUT"/h2-3300.png "$OUT"/h2-4500.png "$OUT/sheet-single.jpg"
mont $(ls "$OUT"/p2-*.png "$OUT"/p3-*.png "$OUT"/p4-*.png | sort) "$OUT/sheet-split.jpg"
mont $(ls "$OUT"/kid-*.png | sort) "$OUT"/h0-5100.png "$OUT/sheet-close.jpg"
ls "$OUT"/sheet-*.jpg
