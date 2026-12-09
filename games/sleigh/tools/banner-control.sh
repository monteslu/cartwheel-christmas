#!/usr/bin/env bash
# The control cart of tests/sleigh-banner.mjs: Starlight Sleigh built with one line taken out of its program table
# (programs/sleigh.txt) with its clustered twin (cluster / clusterns: a town with no shadowed clustered light draws the
# shadowless one), so some of its draws have no program and the engine shows its red "no program" banner, which
# the gate must catch. The table is copied to out/sleigh-banner-control/programs/sleigh.txt without that line,
# regenerated there (tools/programs.mjs --table, under the GPU lock) and built into build/sleigh-banner-control.
#
#   games/sleigh/tools/banner-control.sh [state]    (default: the town's main material, standard+fog+l0001+xcluster_csm)
# Prints the control cart's path.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
STATE="${1:-standard+fog+l0001+xcluster_csm}"
case "$STATE" in *xclusterns*) TWIN="${STATE/xclusterns/xcluster}" ;; *xcluster*) TWIN="${STATE/xcluster/xclusterns}" ;; *) TWIN="$STATE" ;; esac
OUT="$ROOT/out/sleigh-banner-control/programs"
TREE="$ROOT/build/sleigh-banner-control"
SDKS="$ROOT/deps/cartwheel-sdk"
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64) HOST=linux-x64 ;;
  Linux-aarch64) HOST=linux-arm64 ;;
  Darwin-arm64) HOST=macos-arm64 ;;
esac
grep -qx "$STATE" "$ROOT/games/sleigh/programs/sleigh.txt" || { echo "banner-control: $STATE is not a line of programs/sleigh.txt" >&2; exit 1; }
rm -rf "$OUT" && mkdir -p "$OUT"
# the table without the line, with no closure and no clustered twins (either would put the state back)
{ echo "# closure: off"; echo "# twins: off"; grep -vx -e "$STATE" -e "$TWIN" "$ROOT/games/sleigh/programs/sleigh.txt"; } > "$OUT/sleigh.txt"
CW_PROJECT_ROOT="$ROOT" node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sleigh-banner-control \
  node "$SDKS/$HOST/tools/programs.mjs" --table "$OUT/sleigh.txt" --no-wgsl-check >&2
if grep -qx -e "$STATE" -e "$TWIN" "$OUT/sleigh.txt"; then echo "banner-control: the regenerated table has $STATE or $TWIN again" >&2; exit 1; fi
cmake -S "$ROOT" -B "$TREE" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$SDKS/cart-wgpu/cmake/cart.cmake" -DCW_CART_DEV=ON \
  -Dcartwheel_DIR="$SDKS/cart-wgpu/lib/cmake/cartwheel" -DCW_CWPACK="$SDKS/$HOST/bin/cwpack" -DSLEIGH_PROGRAMS_TABLE="$OUT/sleigh.txt" >/dev/null
ninja -C "$TREE" sleigh >&2
echo "$TREE/carts/sleigh.wasc"
