#!/usr/bin/env bash
# Twinkle Tree's launcher art (games/ornaments/art/) and README screenshots, all from the game's own frames through
# romdev (tools/art-shot.mjs: the auto cart as a player's host runs it, each frame at its moment): play frames with the HUD at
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
if [ "${1:-}" != --compose-only ]; then
  A() { node "$ROOT/games/ornaments/tools/art-shot.mjs" "$OUT/$1" "${@:2}"; }
  # play, as a player sees it (HUD on), each at its moment: a pop, four trees lighting, the hint, a night's stars
  A play-0.png --size 1920x1080 --env "ORN_PLAYERS=1 ORN_CPU=0 ORN_SEED=3" --until orn.lights:0:4 --after 9
  A play-1.png --size 1920x1080 --env "ORN_PLAYERS=4 ORN_CPU=1 ORN_SEED=2" --until orn.lights:0:5 --after 6
  A play-2.png --size 1920x1080 --env "ORN_PLAYERS=2 ORN_CPU=1 ORN_SEED=6 ORN_NIGHT=1" --until orn.lights:1:6 --after 9
    A play-3.png --size 1920x1080 --env "ORN_PLAYERS=1 ORN_TREES=1 ORN_BOT=1 ORN_SEED=4" --until cue.hint_show:0:1 --after 10
  A play-4.png --size 1920x1080 --env "ORN_PLAYERS=3 ORN_CPU=2 ORN_SEED=5 ORN_NIGHT=2" --until orn.phase::2 --after 100
  # key frames, no HUD: one tree glowing as a line pops (the cover), two trees in the room (the title), a branch close up
  A key-0.png --size 3840x2160 --env "ORN_PLAYERS=1 ORN_TREES=1 ORN_CPU=2 ORN_SEED=4 ORN_NO_HUD=1" --cam "cam 0 1.95 4.9 0 1.92 0.45 52" --until orn.lights:0:8 --after 20
  A key-1.png --size 3840x2160 --env "ORN_PLAYERS=2 ORN_CPU=2 ORN_SEED=7 ORN_NO_HUD=1" --cam "cam 0 1.95 7.4 0 1.98 0.4 40" --until orn.lights:0:8 --after 30
  A key-3.png --size 1920x1080 --env "ORN_PLAYERS=1 ORN_TREES=1 ORN_CPU=2 ORN_SEED=4 ORN_NO_HUD=1" --cam "cam 0 1.9 6.6 0 1.98 0.4 40" --until orn.lights:0:8 --after 14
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
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png" bottom
convert "$OUT/key-1.png" -resize 1920x1080! -brightness-contrast -14x-4 -quality 88 "$ART/background.jpg"
convert "$OUT/key-1.png" -resize 1920x1080! \( -size 1920x420 gradient:"rgba(40,6,10,0)"-"rgba(40,6,10,0.75)" \) -gravity south -composite \
  \( "$ART/logo.png" -resize 1000x \) -gravity south -geometry +0+50 -composite -quality 90 "$ART/title.jpg"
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
