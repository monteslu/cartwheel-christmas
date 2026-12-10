#!/usr/bin/env bash
# gingerbread's launcher art (games/gingerbread/art/) and the README screenshots, all from the game's own frames through
# romdev (scripts/romdev-shot.mjs: the cart as a player's host runs it): play frames with the HUD at 1920x1080, and
# clean key frames (GB_NO_HUD=1, a staged camera from the game's `cam` request) at 3840x2160 of a house built on the
# game's own stage (GB_STAGE=house: two storeys, a roof and candy, set down by the physics), cropped and composed with
# ImageMagick. The logo is the title set in Titan One, iced white with a candy-red rim inside a chocolate outline.
#   games/gingerbread/tools/make-art.sh [--compose-only]   (--compose-only: the frames already in out/gingerbread-art)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/gingerbread-art"; ART="$ROOT/games/gingerbread/art"
CART="$ROOT/build/cart-wgpu/carts/gingerbread_auto.wasc"
FONT="$ROOT/games/gingerbread/assets/fonts/TitanOne-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { # <frames> <out> <size> [args...]
  local f="$1" o="$2" sz="$3"; shift 3
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$f" "$OUT/$o" --size "$sz" "$@"
}
if [ "${1:-}" != --compose-only ]; then
  # play, as a player sees it (HUD on): four bakers mid-round, one with the help, the judges, Together, the podium
  shot 3000 play-0.png 1920x1080 GB_PLAYERS=4 GB_MODE=0 GB_SEED=3 GB_ROUND=1
  shot 2400 play-1.png 1920x1080 GB_PLAYERS=1 GB_MODE=0 GB_SEED=3
  shot "${GB_JUDGE_FRAME:-4825}" play-2.png 1920x1080 GB_PLAYERS=1 GB_MODE=0 GB_SEED=3 GB_ROUNDS=1
  shot 1800 play-3.png 1920x1080 GB_PLAYERS=3 GB_MODE=1 GB_SEED=6
  shot "${GB_PODIUM_FRAME:-5650}" play-4.png 1920x1080 GB_PLAYERS=1 GB_MODE=0 GB_SEED=3 GB_ROUNDS=1
  # key frames, no HUD: the staged house close, and wider; the counter mid-round
  shot 300 key-0.png 3840x2160 GB_PLAYERS=1 GB_MODE=0 GB_STAGE=house GB_NO_HUD=1 --cmd "cam 1.3 3.9 12.6 0.25 3.6 0 42"
  shot 300 key-2.png 3840x2160 GB_PLAYERS=1 GB_MODE=0 GB_STAGE=house GB_NO_HUD=1 --cmd "cam 3.6 3.7 11.6 1.0 3.3 0 42"
  shot 3600 key-1.png 3840x2160 GB_PLAYERS=4 GB_MODE=0 GB_SEED=3 GB_ROUND=1 GB_NO_HUD=1 --cmd "cam 0 4.6 13.0 0 2.8 0 42"
fi
# the logo: two lines, iced white with a candy-red rim inside a chocolate outline
logo_line() { # <text> <out>
  convert -size 2800x560 xc:none -font "$FONT" -pointsize 330 -gravity center \
    -fill "#2a1206" -stroke "#2a1206" -strokewidth 54 -annotate +14+18 "$1" \
    -fill "#5a2a10" -stroke "#5a2a10" -strokewidth 58 -annotate +0+0 "$1" \
    -fill "#d8202c" -stroke "#d8202c" -strokewidth 28 -annotate +0+0 "$1" \
    -fill "#fff6e8" -stroke "#fff6e8" -strokewidth 6 -annotate +0+0 "$1" -trim +repage "$2"
}
logo_line "GINGERBREAD" "$OUT/l1.png"; logo_line "BUILDERS" "$OUT/l2.png"
convert "$OUT/l1.png" \( "$OUT/l2.png" -resize 80% \) -background none -gravity center -append -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3 4; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 88 "$ART/shot-$((i + 1)).jpg"; done
convert "$OUT/key-0.png" -gravity center -crop 1440x2160-60+0 +repage -resize 1200x1800! -quality 90 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-1.png" -resize 1920x1080! -brightness-contrast -14x-4 -quality 88 "$ART/background.jpg"
convert "$OUT/key-2.png" -resize 1920x1080! \( -size 1920x460 gradient:"rgba(30,12,4,0.75)"-"rgba(30,12,4,0)" \) -gravity north -composite \
  \( "$ART/logo.png" -resize 900x \) -gravity north -geometry +0+30 -composite -quality 90 "$ART/title.jpg"
convert "$OUT/key-0.png" -gravity center -crop 1900x1900-60+60 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-0.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/gingerbread.jpg"
convert "$OUT/play-2.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/gingerbread-2.jpg"
convert "$OUT/play-3.png" -resize 1600x900! -quality 86 "$ROOT/docs/screenshots/gingerbread-3.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Four elf bakers stacking gingerbread houses on the kitchen counter, pieces dropping from above" },
    { "path": "shot-2.jpg", "label": "One baker and three computer elves: the see-through piece shows where it lands, a gold twinkle a good spot" },
    { "path": "shot-3.jpg", "label": "The elf judges hold up their cards: stars for height, candy and style" },
    { "path": "shot-4.jpg", "label": "Together: everyone builds one big house on the wide board" },
    { "path": "shot-5.jpg", "label": "The cake podium at the end, an award for every baker" }
  ]
}
JSON
rm -rf "$OUT"
ls -la "$ART"
