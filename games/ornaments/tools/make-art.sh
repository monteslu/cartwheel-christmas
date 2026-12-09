#!/usr/bin/env bash
# Twinkle Tree's launcher art (games/ornaments/art/) and README screenshots, all from the game's own frames through
# romdev (scripts/romdev-shot.mjs: the release-built auto cart as a player's host runs it): play frames with the HUD at
# 1920x1080, clean key frames (ORN_NO_HUD=1, a staged camera from the game's `cam` request) at 3840x2160, then cropped
# and composed with ImageMagick. The logo is the title set in Titan One, gold with a deep red rim.
#   games/ornaments/tools/make-art.sh [--compose-only]   (--compose-only: the frames already in out/ornaments-art)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/ornaments-art"; ART="$ROOT/games/ornaments/art"
CART="$ROOT/build/cart-wgpu/carts/ornaments_auto.wasc"
FONT="$ROOT/games/ornaments/assets/fonts/TitanOne-Regular.ttf"
TITLE="Twinkle Tree"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { # <frames> <out> <size> [args...]
  local f="$1" o="$2" sz="$3"; shift 3
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$f" "$OUT/$o" --size "$sz" "$@"
}
if [ "${1:-}" != --compose-only ]; then
  # play, as a player sees it (HUD on)
  shot 2700 play-0.png 1920x1080 ORN_PLAYERS=1 ORN_CPU=0 ORN_SEED=3
  shot 3000 play-1.png 1920x1080 ORN_PLAYERS=4 ORN_CPU=1 ORN_SEED=2
  shot 4300 play-2.png 1920x1080 ORN_PLAYERS=2 ORN_CPU=1 ORN_SEED=6 ORN_NIGHT=1
  shot 2400 play-3.png 1920x1080 ORN_PLAYERS=1 ORN_TREES=1 ORN_CPU=0 ORN_SEED=4
  shot 5400 play-4.png 1920x1080 ORN_PLAYERS=3 ORN_CPU=2 ORN_SEED=5 ORN_NIGHT=2
  # key frames, no HUD: one tree lit and dressed close up; the room with two trees; an elf and the lit boughs
  shot 4200 key-0.png 3840x2160 ORN_PLAYERS=1 ORN_TREES=1 ORN_CPU=2 ORN_SEED=4 ORN_NO_HUD=1 --cmd "cam 0 1.9 6.4 0 1.95 0.6 38"
  shot 4200 key-1.png 3840x2160 ORN_PLAYERS=2 ORN_CPU=2 ORN_SEED=7 ORN_NO_HUD=1 --cmd "cam 0.4 1.7 7.8 0 1.8 0.4 36"
  shot 3000 key-2.png 3840x2160 ORN_PLAYERS=1 ORN_TREES=1 ORN_CPU=2 ORN_SEED=4 ORN_NO_HUD=1 --cmd "cam 0.2 1.0 3.0 0 1.0 0.9 36"
  shot 4200 key-3.png 1920x1080 ORN_PLAYERS=1 ORN_TREES=1 ORN_CPU=2 ORN_SEED=4 ORN_NO_HUD=1 --cmd "cam 0 2.7 2.6 0 2.85 0.4 30"
fi
# the logo: the title in warm gold over a deep red rim and a dark outline, a soft shadow
convert -size 3000x900 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#2a0508" -stroke "#2a0508" -strokewidth 50 -annotate 0x-6+16+22 "$TITLE" \
  -fill "#3d070c" -stroke "#3d070c" -strokewidth 60 -annotate 0x-6+0+0 "$TITLE" \
  -fill "#c8141e" -stroke "#c8141e" -strokewidth 30 -annotate 0x-6+0+0 "$TITLE" \
  -fill "#ffd25a" -stroke "#ffd25a" -strokewidth 6 -annotate 0x-6+0+0 "$TITLE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 88 "$ART/shot-$((i + 1)).jpg"; done
convert "$OUT/key-0.png" -gravity center -crop 1440x2160+0+0 +repage -resize 1200x1800! -quality 90 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-1.png" -resize 1920x1080! -brightness-contrast -14x-4 -quality 88 "$ART/background.jpg"
convert "$OUT/key-1.png" -resize 1920x1080! \( -size 1920x420 gradient:"rgba(40,6,10,0.7)"-"rgba(40,6,10,0)" \) -gravity north -composite \
  \( "$ART/logo.png" -resize 1100x \) -gravity north -geometry +0+40 -composite -quality 90 "$ART/title.jpg"
convert "$OUT/key-3.png" -gravity center -crop 900x900+0+0 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-1.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/ornaments.jpg"
convert "$OUT/play-0.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/ornaments-2.jpg"
convert "$OUT/play-4.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/ornaments-3.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Two trees side by side in a cosy room at night: a player and a computer kid racing to light their trees" },
    { "path": "shot-2.jpg", "label": "Four players, four trees: ornaments hang on every branch and the lights climb down from the stars" },
    { "path": "shot-3.jpg", "label": "Night two: a line of ornaments pops in a burst of glitter and the next branch lights up" },
    { "path": "shot-4.jpg", "label": "One big tree with its elf holding the next ornament, the gold arrow showing a good place to drop" },
    { "path": "shot-5.jpg", "label": "The end of the night: every tree lit and dressed with gold garlands, stars for everyone" }
  ]
}
JSON
ls -la "$ART"
