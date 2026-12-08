#!/usr/bin/env bash
# Several looks through romdev (tools/look.mjs) in ONE hold of the GPU suite lock: each argument is one look's
# arguments as a single string.
#   games/sleigh/tools/looks.sh "--app sleigh_auto --env SLEIGH_STREET=0 --shots 900" "--app sleigh --gpu gl --shots 200"
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; ROOT="$(cd "$HERE/../../.." && pwd)"
if [ -z "${CW_SUITE_LOCK_HELD:-}" ]; then exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sleigh-looks "$0" "$@"; fi
for a in "$@"; do
  echo "== $a"
  # shellcheck disable=SC2086
  (cd "$ROOT" && node "$HERE/look.mjs" $a 2>&1 | grep -v '^\[cart\] \[info\]' | cut -c1-600)
done
