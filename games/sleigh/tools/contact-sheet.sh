#!/usr/bin/env bash
# A contact sheet of the game at its best and at its worst, every frame from the cart through romdev (one GPU lock
# hold): the busiest lit street on High, the same moment on Very Low (the weakest preset), the first second of a street
# (nothing lit yet), four sleighs among geese, a sleigh frosted by a snow cloud, the friendly results with their
# medals, the harbour on GL, the town map and the title with the sleighs flying over it.
# Each frame is kept full size in out/contact/sleigh; the sheet (out/contact/sleigh-sheet.jpg) tiles them.
#   games/sleigh/tools/contact-sheet.sh [--compose-only]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/contact/sleigh"; AUTO="$ROOT/build/cart-wgpu/carts/sleigh_auto.wasc"; GAME="$ROOT/build/cart-wgpu/carts/sleigh.wasc"
mkdir -p "$OUT"
if [ "${1:-}" != --compose-only ]; then
  if [ -z "${CW_SUITE_LOCK_HELD:-}" ]; then exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sleigh-contact "$0" "$@"; fi
  S4="SLEIGH_SEATS=c2,c1,c2,c1"
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 1700 "$OUT/1-best-high.png" $S4 SLEIGH_SEED=5 SLEIGH_STREET=3
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 1700 "$OUT/2-verylow.png" --cmd "quality verylow" $S4 SLEIGH_SEED=5 SLEIGH_STREET=3
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 95 "$OUT/3-street-start.png" SLEIGH_SEATS=c1 SLEIGH_SEED=3 SLEIGH_STREET=1
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 2900 "$OUT/4-geese.png" $S4 SLEIGH_SEED=5 SLEIGH_STREET=3
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 1000 "$OUT/5-frost.png" SLEIGH_SEATS=c0,c0 SLEIGH_SEED=7 SLEIGH_STREET=4
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 4150 "$OUT/6-medals.png" SLEIGH_SEATS=c2,c0,c1 SLEIGH_SEED=7 SLEIGH_STREET=4 SLEIGH_FRIENDLY=1
  node "$ROOT/scripts/romdev-shot.mjs" "$AUTO" 1100 "$OUT/7-harbor-gl.png" --gl SLEIGH_SEATS=c1,c2 SLEIGH_SEED=9 SLEIGH_STREET=2
  node "$ROOT/scripts/romdev-shot.mjs" "$GAME" 240 "$OUT/8-map.png" SLEIGH_SEATS=p
  node "$ROOT/scripts/romdev-shot.mjs" "$GAME" 400 "$OUT/9-title.png"
fi
montage "$OUT"/*.png -tile 3x -geometry 960x540+6+6 -background '#101020' "$ROOT/out/contact/sleigh-sheet.jpg"
ls -la "$OUT" "$ROOT/out/contact/sleigh-sheet.jpg"
