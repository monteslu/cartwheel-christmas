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
# a two-bowler match straight from the title: two computer bowlers (Hard, then Normal); and Red, a person with the
# helper on, against a Normal computer bowler (Red's aim from behind); and one Hard computer bowler's whole short game
# (the results)
MATCH="ELFBOWL_SEATS=c2,c1 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5"
PERSON="ELFBOWL_SEATS=p,c1 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5"
SOLO="ELFBOWL_SEATS=c2 ELFBOWL_SKIP_SETUP=1 ELFBOWL_FRAMES=5"
# the rack close and low, from in front and a little to the bowler's left, the tree behind
RACK_CAM="-60,120,3380,0,80,3800,30"
FACE_CAM="-20,100,3560,0,84,3740,24"
# the whole workshop from high behind the bowler: the beams, garlands and lanterns, the windows, the tree, the toy shelf
ROOM_CAM="0,820,-1550,0,380,3600,44"
if [ "${1:-}" != --compose-only ]; then
  if [ -z "${ELFBOWL_ART_LOCKED:-}" ]; then
    ELFBOWL_ART_LOCKED=1 exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" elfbowl-art "$0" "$@"
  fi
  # play frames (the HUD on): Red aiming from behind, the ball's run, a strike meeting the elves, the elves flying, the
  # results with every card, the setup
  shot "${SHOT_AIM:-240}" "$OUT/play-aim.png" $PERSON
  shot "${SHOT_RUN:-200}" "$OUT/play-run.png" $MATCH
  shot "${SHOT_HIT:-278}" "$OUT/play-hit.png" $MATCH
  shot "${SHOT_CHEER:-300}" "$OUT/play-cheer.png" $MATCH
  shot "${SHOT_DONE:-6040}" "$OUT/play-done.png" $SOLO
  shot "${SHOT_SETUP:-200}" "$OUT/play-setup.png" ELFBOWL_SEATS=p,c0,c2
  # key frames without the HUD, at 4K: the rack waving (the cover and the backgrounds), an elf's face (the icon)
  shot "${SHOT_KEY:-110}" "$OUT/key-rack.png" --size 3840x2160 $MATCH ELFBOWL_NO_HUD=1 "ELFBOWL_COVER=$RACK_CAM"
  shot "${SHOT_KEY:-110}" "$OUT/key-face.png" --size 3840x2160 $MATCH ELFBOWL_NO_HUD=1 "ELFBOWL_COVER=$FACE_CAM"
  shot "${SHOT_KEY:-110}" "$OUT/key-room.png" --size 3840x2160 $MATCH ELFBOWL_NO_HUD=1 "ELFBOWL_COVER=$ROOM_CAM"
fi
[ "${1:-}" = --shots-only ] && exit 0
convert -size 3000x760 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#0b1a10" -stroke "#0b1a10" -strokewidth 40 -annotate +10+16 "JINGLE PINS" \
  -fill "#7a0d14" -stroke "#7a0d14" -strokewidth 46 -annotate +0+0 "JINGLE PINS" \
  -fill "#f2c45a" -stroke "#f2c45a" -strokewidth 18 -annotate +0+0 "JINGLE PINS" \
  -fill "#fffaf0" -stroke "#fffaf0" -strokewidth 3 -annotate +0+0 "JINGLE PINS" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
i=1
for f in aim run hit cheer done setup; do convert "$OUT/play-$f.png" -resize 1920x1080! -quality 90 "$ART/shot-$i.jpg"; i=$((i + 1)); done
# the cover: a tall crop of the rack waving, the name across the top
convert "$OUT/key-rack.png" -gravity center -crop "${COVER_CROP:-1440x2160+0+0}" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-room.png" -resize 1920x1080! -brightness-contrast -8x-3 -quality 90 "$ART/background.jpg"
convert "$OUT/key-room.png" -resize 1920x1080! -brightness-contrast -6x-2 -fill "rgba(0,0,0,0.3)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: one elf's face, close
convert "$OUT/key-face.png" -gravity center -crop "${ICON_CROP:-1600x1600+0+0}" +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-aim.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/elfbowl.jpg"
convert "$OUT/play-cheer.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/elfbowl-2.jpg"
convert "$OUT/play-done.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/elfbowl-3.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Aiming the ornament down the lane from behind" },
    { "path": "shot-2.jpg", "label": "The ornament rolls through the workshop" },
    { "path": "shot-3.jpg", "label": "The ornament meets the elves" },
    { "path": "shot-4.jpg", "label": "A strike: elves flying, hats popping off" },
    { "path": "shot-5.jpg", "label": "Every frame of the score cards, and the elves cheering under the winner's ornament" },
    { "path": "shot-6.jpg", "label": "Setting up: bumpers and a short or full game" }
  ]
}
JSON
ls -la "$ART"
