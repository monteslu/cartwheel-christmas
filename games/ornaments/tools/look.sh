#!/usr/bin/env bash
# A look at Twinkle Tree through romdev on a session of its own: loads the auto cart with test switches, steps to the
# given frames and saves a screenshot at each (out/look/<tag>-<frame>.png).
#   games/ornaments/tools/look.sh <gl|webgpu> '<env switches>' <tag> <frame> [frame ...]
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
gpu="$1" env="$2" tag="$3"; shift 3
S="orn-look-$tag-$$"
OUT="$HERE/../out/look"; mkdir -p "$OUT"
W=false; [ "$gpu" = webgpu ] && W=true
node "$HERE/rd.mjs" "$S" loadMedia "{\"platform\":\"wasmcart\",\"path\":\"$ROOT/build/cart-wgpu/carts/ornaments_auto.wasc\",\"deterministicSeed\":1,\"gpuPower\":\"low-power\",\"wgpu\":$W,\"firstCommand\":\"env $env\"}" > /dev/null
looks=""; last=0
for f in "$@"; do looks="$looks{\"frame\":$f,\"shot\":\"$OUT/$tag-$f.png\",\"fields\":[\"orn.bursts\",\"orn.lights\",\"orn.hooks_off\",\"orn.phase\",\"cw.three.missing_states\"]},"; last=$f; done
RD_MAX=3000 node "$HERE/rd.mjs" "$S" frame "{\"op\":\"step\",\"frames\":$last,\"looks\":[${looks%,}]}" | grep -E '"orn|missing' | tr -s ' ' | head -40
node "$HERE/rd.mjs" "$S" host '{"op":"shutdown"}' > /dev/null
