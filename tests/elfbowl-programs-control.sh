#!/usr/bin/env bash
# The control cart of tests/elfbowl-programs.mjs: Jingle Pins built with one line of its program table left out.
# Copies games/elfbowl/programs/elfbowl.txt to out/programs-control/elfbowl_noprog.txt without the state named below
# (the elves' felt as a cart draws it on High). three.c draws a state with the smallest program that
# covers it, so a line for more lamps would still draw the felt: the line is taken out with its siblings for other
# lamp counts, the one program the felt needs and every program that could stand in for it. Then it regenerates that
# table's C (the SDK's tools/programs.mjs --table, under the GPU lock) and builds
# build/cart-wgpu/carts/elfbowl_noprog.wasc with ELFBOWL_CONTROL_PROGRAMS pointing at it.
#   tests/elfbowl-programs-control.sh [state]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DROP="${1:-physical+fog+sheen+l0181+xgi_gimrt}"
PAT="${ELFBOWL_CONTROL_PAT:-^$(printf %s "$DROP" | sed -e "s/[+.]/\\\\&/g" -e "s/l0[0-9][0-9]1/l0[0-9][0-9]1/")\$}"
OUT="$ROOT/out/programs-control"
mkdir -p "$OUT"
SRC="$ROOT/games/elfbowl/programs/elfbowl.txt"
grep -qx -- "$DROP" "$SRC" || { echo "elfbowl-programs-control: $DROP is not a line of $SRC" >&2; exit 1; }
{ echo '# closure: off'; grep -Ev -- "$PAT" "$SRC"; } > "$OUT/elfbowl_noprog.txt"
echo "elfbowl-programs-control: left out $(grep -Ec -- "$PAT" "$SRC") line(s): $(grep -E -- "$PAT" "$SRC" | tr '\n' ' ')"
rm -f "$OUT"/elfbowl_noprog_gl.c "$OUT"/elfbowl_noprog_wgpu.c
cd "$ROOT/deps/cartwheel-sdk/linux-x64"
node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" elfbowl-noprog-table \
  node tools/programs.mjs --table "$OUT/elfbowl_noprog.txt" --build "$ROOT/build/native"
cd "$ROOT"
cmake -B build/cart-wgpu -DELFBOWL_CONTROL_PROGRAMS="$OUT/elfbowl_noprog.txt" >/dev/null
ninja -C build/cart-wgpu elfbowl_noprog >/dev/null
ls -la build/cart-wgpu/carts/elfbowl_noprog.wasc
