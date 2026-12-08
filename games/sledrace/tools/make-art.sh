#!/usr/bin/env bash
# sledrace's launcher art (games/sledrace/art/), the hill cards' pictures (assets/textures/hill_*.jpg) and the README
# screenshot, all from the game's own frames through romdev (scripts/romdev-shot.mjs: the release cart as a player's
# host runs it): play frames with the HUD at 1920x1080, clean key frames (SLED_NO_HUD=1, a staged camera from the
# game's `camr` / `cam` requests) at 3840x2160, then cropped and composed with ImageMagick. The logo is the title set
# in Titan One, snow white with a red rim.
#   games/sledrace/tools/make-art.sh [--compose-only]   (--compose-only: the frames already in out/sledrace-art)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/sledrace-art"; ART="$ROOT/games/sledrace/art"; TEXD="$ROOT/games/sledrace/assets/textures"
CART="$ROOT/build/cart-wgpu/carts/sledrace_auto.wasc"
FONT="$ROOT/games/sledrace/assets/fonts/TitanOne-Regular.ttf"
TITLE="SLED DASH"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { # <frames> <out> <size> [args...]
  local f="$1" o="$2" sz="$3"; shift 3
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$f" "$OUT/$o" --size "$sz" "$@"
}
if [ "${1:-}" != --compose-only ]; then
  # play, as a player sees it (HUD on)
  shot 1500 play-0.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=3
  shot 2700 play-1.png 1920x1080 SLED_PLAYERS=2 SLED_HILL=1 SLED_SEED=4
  shot 3000 play-2.png 1920x1080 SLED_PLAYERS=4 SLED_HILL=2 SLED_SEED=2
  shot 4210 play-3.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=2 SLED_SEED=5
  shot 4800 play-4.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=3
  # key frames: the pack mid-race from beside and in front, no HUD
  shot 900 key-0.png 3840x2160 SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=3 SLED_NO_HUD=1 SLED_NO_LOOKBACK=1 --cmd "camr 0 -3.3 1.55 1.3 0 40"
  shot 700 key-1.png 3840x2160 SLED_PLAYERS=1 SLED_HILL=1 SLED_SEED=4 SLED_NO_HUD=1 SLED_NO_LOOKBACK=1 --cmd "camr 0 6 2.4 -2 30 55"
  shot 600 key-2.png 3840x2160 SLED_PLAYERS=1 SLED_HILL=2 SLED_SEED=2 SLED_NO_HUD=1 SLED_NO_LOOKBACK=1 --cmd "camr 0 5 2.0 1.5 30 55"
  shot 560 key-3.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=3 SLED_NO_HUD=1 SLED_NO_LOOKBACK=1 --cmd "camr 0 -2.6 1.0 1.4 0 32"
  # the hill cards: each hill from high over its course
  shot 900 hill-0.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=0 SLED_SEED=1 SLED_NO_HUD=1 --cmd "camr 0 14 9 0 40 55"
  shot 1300 hill-1.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=1 SLED_SEED=1 SLED_NO_HUD=1 --cmd "camr 0 14 9 0 40 55"
  shot 2600 hill-2.png 1920x1080 SLED_PLAYERS=1 SLED_HILL=2 SLED_SEED=1 SLED_NO_HUD=1 --cmd "camr 0 14 9 0 40 55"
fi
# the logo: the title, snow white with a red rim inside a deep blue outline, a soft shadow
convert -size 2600x900 xc:none -font "$FONT" -pointsize 430 -gravity center \
  -fill "#0b1838" -stroke "#0b1838" -strokewidth 50 -annotate 0x-8+16+22 "$TITLE" \
  -fill "#152a5c" -stroke "#152a5c" -strokewidth 60 -annotate 0x-8+0+0 "$TITLE" \
  -fill "#d8202c" -stroke "#d8202c" -strokewidth 30 -annotate 0x-8+0+0 "$TITLE" \
  -fill "#fff6e8" -stroke "#fff6e8" -strokewidth 8 -annotate 0x-8+0+0 "$TITLE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 88 "$ART/shot-$((i + 1)).jpg"; done
convert "$OUT/key-0.png" -gravity center -crop 1440x2160+0+0 +repage -resize 1200x1800! -quality 90 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-1.png" -resize 1920x1080! -brightness-contrast -14x-4 -quality 88 "$ART/background.jpg"
convert "$OUT/key-2.png" -resize 1920x1080! \( -size 1920x420 gradient:"rgba(10,20,60,0.7)"-"rgba(10,20,60,0)" \) -gravity north -composite \
  \( "$ART/logo.png" -resize 1100x \) -gravity north -geometry +0+40 -composite -quality 90 "$ART/title.jpg"
convert "$OUT/key-3.png" -gravity center -crop 820x820+0-40 +repage -resize 512x512! "$ART/icon.png"
for i in 0 1 2; do convert "$OUT/hill-$i.png" -gravity center -crop 1440x1080+0+0 +repage -resize 640x480! -quality 86 "$TEXD/hill_$i.jpg"; done
convert \( "$TEXD/hill_0.jpg" -gravity center -crop 213x480+0+0 +repage \) \( "$TEXD/hill_1.jpg" -gravity center -crop 213x480+0+0 +repage \) \( "$TEXD/hill_2.jpg" -gravity center -crop 214x480+0+0 +repage \) +append -resize 640x480! -quality 86 "$TEXD/hill_cup.jpg"
convert "$OUT/play-2.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/sledrace.jpg"
convert "$OUT/play-4.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/sledrace-2.jpg"
convert "$OUT/play-0.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/sledrace-3.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Cocoa Bend on a bright morning: a red toboggan racing between snowy berms, presents on the course and the computer kids ahead" },
    { "path": "shot-2.jpg", "label": "Pinewood Run in split screen for two, through the snowy firs in the golden afternoon" },
    { "path": "shot-3.jpg", "label": "Four players on Lantern Ridge at sunset, each in a quadrant of the screen" },
    { "path": "shot-4.jpg", "label": "Lantern Ridge at golden hour: lanterns and strings of lights along the course, a jump flag ahead" },
    { "path": "shot-5.jpg", "label": "Every kid celebrated at the podium at the foot of the hill, with an award each" }
  ]
}
JSON
ls -la "$ART"
