#!/usr/bin/env bash
# The control cart of tests/elfbowl-programs.mjs: Jingle Pins built with one line of its program table left out.
# Copies games/elfbowl/programs/elfbowl.txt to out/programs-control/elfbowl_noprog.txt without the state named below
# (one every preset draws from the title on), regenerates that table's C (the SDK's tools/programs.mjs --table, under
# the GPU lock), and builds build/cart-wgpu/carts/elfbowl_noprog.wasc with ELFBOWL_CONTROL_PROGRAMS pointing at it.
#   tests/elfbowl-programs-control.sh [state]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DROP="${1:-standard+fog+l0181+xplain}"
OUT="$ROOT/out/programs-control"
mkdir -p "$OUT"
SRC="$ROOT/games/elfbowl/programs/elfbowl.txt"
grep -qx -- "$DROP" "$SRC" || { echo "elfbowl-programs-control: $DROP is not a line of $SRC" >&2; exit 1; }
{ echo '# closure: off'; grep -vx -- "$DROP" "$SRC"; } > "$OUT/elfbowl_noprog.txt"
rm -f "$OUT"/elfbowl_noprog_gl.c "$OUT"/elfbowl_noprog_wgpu.c
cd "$ROOT/deps/cartwheel-sdk/linux-x64"
node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" elfbowl-noprog-table \
  node tools/programs.mjs --table "$OUT/elfbowl_noprog.txt" --build "$ROOT/build/native"
cd "$ROOT"
cmake -B build/cart-wgpu -DELFBOWL_CONTROL_PROGRAMS="$OUT/elfbowl_noprog.txt" >/dev/null
ninja -C build/cart-wgpu elfbowl_noprog >/dev/null
ls -la build/cart-wgpu/carts/elfbowl_noprog.wasc
