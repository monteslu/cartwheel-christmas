#!/usr/bin/env bash
# The launcher art (art/) and the README's screenshots from the game's own frames, captured through romdev
# (scripts/romdev-shot.mjs, under the GPU lock) from the release cart, then cropped and composited with ImageMagick.
# The cover and the icon are staged frames of the game's own elves and alley (ELFBOWL_COVER places the camera,
# ELFBOWL_NO_HUD hides the HUD); the screenshots are whole frames as a player sees them. The logo is the name set in the
# game's own Atkinson Hyperlegible, in red, gold and snow white.
#   games/elfbowl/tools/make-art.sh [--shots-only | --compose-only]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/elfbowl"; ART="$ROOT/games/elfbowl/art"; FONT="$ROOT/games/elfbowl/assets/fonts/AtkinsonBold.ttf"
CART="$ROOT/build/cart-wgpu/carts/elfbowl.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"; }
# a two-bowler match straight from the title: Red (a person, the helper on) and a Hard computer bowler
MATCH="ELFBOWL_SEATS=c2,c1 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5"
# the rack close and low, from in front and a little to the bowler's left, the tree behind
RACK_CAM="-60,120,3380,0,80,3800,30"
FACE_CAM="-20,100,3560,0,84,3740,24"
if [ "${1:-}" != --compose-only ]; then
  if [ -z "${ELFBOWL_ART_LOCKED:-}" ]; then
    ELFBOWL_ART_LOCKED=1 exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" elfbowl-art "$0" "$@"
  fi
  # play frames (the HUD on): the setup card, the turn card with the elves waving, aiming, the crash, the celebration
  shot "${SHOT_SETUP:-200}" "$OUT/play-setup.png" ELFBOWL_SEATS=p,c0,c2
  shot "${SHOT_TURN:-100}" "$OUT/play-turn.png" $MATCH
  shot "${SHOT_AIM:-300}" "$OUT/play-aim.png" $MATCH
  shot "${SHOT_HIT:-${HIT:-560}}" "$OUT/play-hit.png" $MATCH
  shot "${SHOT_CHEER:-${CHEER:-820}}" "$OUT/play-cheer.png" $MATCH
  # key frames without the HUD, at 4K: the rack waving (the cover and the backgrounds), an elf's face (the icon)
  shot "${SHOT_KEY:-110}" "$OUT/key-rack.png" --size 3840x2160 $MATCH ELFBOWL_NO_HUD=1 "ELFBOWL_COVER=$RACK_CAM"
  shot "${SHOT_KEY:-110}" "$OUT/key-face.png" --size 3840x2160 $MATCH ELFBOWL_NO_HUD=1 "ELFBOWL_COVER=$FACE_CAM"
fi
[ "${1:-}" = --shots-only ] && exit 0
convert -size 3000x760 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#0b1a10" -stroke "#0b1a10" -strokewidth 40 -annotate +10+16 "JINGLE PINS" \
  -fill "#7a0d14" -stroke "#7a0d14" -strokewidth 46 -annotate +0+0 "JINGLE PINS" \
  -fill "#f2c45a" -stroke "#f2c45a" -strokewidth 18 -annotate +0+0 "JINGLE PINS" \
  -fill "#fffaf0" -stroke "#fffaf0" -strokewidth 3 -annotate +0+0 "JINGLE PINS" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
i=1
for f in turn aim hit cheer setup; do convert "$OUT/play-$f.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; i=$((i + 1)); done
# the cover: a tall crop of the rack waving, the name across the top
convert "$OUT/key-rack.png" -gravity center -crop "${COVER_CROP:-1440x2160+0+0}" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-rack.png" -resize 1920x1080! -brightness-contrast -18x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-rack.png" -resize 1920x1080! -brightness-contrast -25x-5 -fill "rgba(0,0,0,0.5)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: one elf's face, close
convert "$OUT/key-face.png" -gravity center -crop "${ICON_CROP:-1600x1600+0+0}" +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-hit.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/elfbowl.jpg"
convert "$OUT/play-cheer.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/elfbowl-2.jpg"
convert "$OUT/play-setup.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/elfbowl-3.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "A bowler's turn: the elves wave hello" },
    { "path": "shot-2.jpg", "label": "Aiming the ornament down the lane" },
    { "path": "shot-3.jpg", "label": "The ornament meets the elves" },
    { "path": "shot-4.jpg", "label": "Elves tumbling, the crowd cheering" },
    { "path": "shot-5.jpg", "label": "Setting up: bumpers and a short or full game" }
  ]
}
JSON
ls -la "$ART"
