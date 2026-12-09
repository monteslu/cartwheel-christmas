#!/usr/bin/env bash
# Tinsel Tracks' launcher art (games/train/art/) and the README screenshots, all from the game's own frames through
# romdev (scripts/romdev-shot.mjs: the release cart's _auto build as a player's host runs it): play frames with the HUD
# at 1920x1080, and clean key frames (TRAIN_NO_HUD=1, a staged camera from the game's `cam` request) at 3840x2160,
# cropped and composed with ImageMagick. The logo is the title set in Titan One, cream with a red rim.
#   games/train/tools/make-art.sh [--compose-only]   (--compose-only: the frames already in out/train-art)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/train-art"; ART="$ROOT/games/train/art"
CART="$ROOT/build/cart-wgpu/carts/train_auto.wasc"
FONT="$ROOT/games/train/assets/fonts/TitanOne-Regular.ttf"
TITLE="TINSEL TRACKS"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { # <frames> <out> <size> [args...]
  local f="$1" o="$2" sz="$3"; shift 3
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$f" "$OUT/$o" --size "$sz" "$@"
}
if [ "${1:-}" != --compose-only ]; then
  # play, as a player sees it (HUD on): the meadow, the river, the mountain, the switch yard, the North Pole, a round's end
  shot "${F0:-1500}" play-0.png 1920x1080 TRAIN_PLAYERS=1 TRAIN_LEVEL=0 TRAIN_SEED=3
  shot "${F1:-2100}" play-1.png 1920x1080 TRAIN_PLAYERS=2 TRAIN_LEVEL=1 TRAIN_SEED=4
  shot "${F2:-2400}" play-2.png 1920x1080 TRAIN_PLAYERS=4 TRAIN_LEVEL=2 TRAIN_SEED=2
  shot "${F3:-2600}" play-3.png 1920x1080 TRAIN_PLAYERS=3 TRAIN_LEVEL=3 TRAIN_SEED=5
  shot "${F4:-2200}" play-4.png 1920x1080 TRAIN_PLAYERS=4 TRAIN_LEVEL=5 TRAIN_SEED=6
  shot "${F5:-4300}" play-5.png 1920x1080 TRAIN_PLAYERS=4 TRAIN_LEVEL=0 TRAIN_SEED=3
  # key frames, no HUD: the engine close from in front and beside (the cover and the icon), the train over the river
  shot "${K0:-1300}" key-0.png 3840x2160 TRAIN_PLAYERS=4 TRAIN_LEVEL=1 TRAIN_SEED=4 TRAIN_NO_HUD=1 --cmd "${C0:-camtrain 7 2.2 3.5 0.5 1.3 32}"
  shot "${K1:-1800}" key-1.png 3840x2160 TRAIN_PLAYERS=4 TRAIN_LEVEL=5 TRAIN_SEED=6 TRAIN_NO_HUD=1 --cmd "${C1:-camtrain 12 7 9 -4 1 40}"
  shot "${K2:-1500}" key-2.png 3840x2160 TRAIN_PLAYERS=4 TRAIN_LEVEL=4 TRAIN_SEED=2 TRAIN_NO_HUD=1 --cmd "${C2:-camtrain 14 9 12 -6 1 40}"
  shot "${K3:-1300}" key-3.png 1920x1080 TRAIN_PLAYERS=4 TRAIN_LEVEL=1 TRAIN_SEED=4 TRAIN_NO_HUD=1 --cmd "${C3:-camtrain 4.5 1.8 2.6 0.5 1.5 30}"
fi
convert -size 2800x900 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#0b1838" -stroke "#0b1838" -strokewidth 50 -annotate 0x-8+16+22 "$TITLE" \
  -fill "#152a5c" -stroke "#152a5c" -strokewidth 60 -annotate 0x-8+0+0 "$TITLE" \
  -fill "#d8202c" -stroke "#d8202c" -strokewidth 30 -annotate 0x-8+0+0 "$TITLE" \
  -fill "#fff3dc" -stroke "#fff3dc" -strokewidth 8 -annotate 0x-8+0+0 "$TITLE" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3 4 5; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 88 "$ART/shot-$((i + 1)).jpg"; done
convert "$OUT/key-0.png" -gravity center -crop 1440x2160+0+0 +repage -resize 1200x1800! -quality 90 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-2.png" -resize 1920x1080! -brightness-contrast -14x-4 -quality 88 "$ART/background.jpg"
convert "$OUT/key-1.png" -resize 1920x1080! \( -size 1920x420 gradient:"rgba(10,20,60,0.7)"-"rgba(10,20,60,0)" \) -gravity north -composite \
  \( "$ART/logo.png" -resize 1100x \) -gravity north -geometry +0+40 -composite -quality 90 "$ART/title.jpg"
convert "$OUT/key-3.png" -gravity center -crop 860x860+0+0 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-1.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/train.jpg"
convert "$OUT/play-3.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/train-2.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "The Snowy Meadow on a blue morning: a kid lays track round the firs ahead of the little steam engine" },
    { "path": "shot-2.jpg", "label": "The Frozen River at noon: two kids build a trestle bridge while the train chuffs up behind them" },
    { "path": "shot-3.jpg", "label": "Mountain Pass in the afternoon: four kids lay the track to a tunnel through the mountain" },
    { "path": "shot-4.jpg", "label": "The Switch Yard: the switch thrown, the train takes the loop past the station to pick up a toy wagon" },
    { "path": "shot-5.jpg", "label": "The North Pole at dusk: the last stop, with its striped pole and lights" },
    { "path": "shot-6.jpg", "label": "All aboard: the train at the station, the stars won and an award for every kid" }
  ]
}
JSON
ls -la "$ART"
