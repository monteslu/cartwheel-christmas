#!/usr/bin/env bash
# Snowpal Scramble's launcher art (games/snowball/art) and the README's screenshot, from the game's own models: every
# frame is the release cart run through romdev (scripts/romdev-shot.mjs, one load and one frame step a picture), under
# the GPU lock. Staged pictures use the game's test switches: SNOWBALL_POSE=1 holds the snowmen in a group mid-fight,
# SNOWBALL_COVER puts the camera close, SNOWBALL_NO_HUD leaves the HUD out. Screenshots are whole frames with the HUD,
# as a player sees them. The logo is the name in Titan One (the game's title font), composed with ImageMagick.
#   games/snowball/tools/make-art.sh [--shots-only | --compose-only]   (build the carts first: RELEASE=1 scripts/build.sh snowball snowball_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
G="$ROOT/games/snowball"; OUT="$ROOT/out/art/snowball"; ART="$G/art"
CARTS="$ROOT/build/cart-wgpu/carts"
FONT="$G/assets/fonts/TitanOne-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }

if [ "${1:-}" = --shots-inner ] || { [ "${1:-}" != --compose-only ] && [ -n "${CW_GPU_SUITE_INNER:-}" ]; }; then
  AUTO="$CARTS/snowball_auto.wasc"; GAME="$CARTS/snowball.wasc"
  POSE=(SNOWBALL_SEATS=c1,c1,c1,c1 SNOWBALL_SEED=5 SNOWBALL_POSE=1)
  # the cover and the icon: a close camera on the group, at 4K
  shot "$AUTO" 560 "$OUT/stage-cover.png" --size 3840x2160 "${POSE[@]}" SNOWBALL_NO_HUD=1 "SNOWBALL_COVER=0.2,3.6,7.6,0.1,0.9,-0.1,34"
  shot "$AUTO" 560 "$OUT/stage-icon.png" --size 3840x2160 "${POSE[@]}" SNOWBALL_NO_HUD=1 "SNOWBALL_COVER=1.5,2.0,4.0,2.4,1.9,2.0,36"
  shot "$AUTO" 560 "$OUT/stage-four.png" --size 3840x2160 "${POSE[@]}" SNOWBALL_NO_HUD=1 "SNOWBALL_COVER=0.0,3.2,7.0,0.0,1.5,1.0,40"
  # the background and the title: the whole yard, no HUD
  shot "$AUTO" 900 "$OUT/stage-wide.png" --size 3840x2160 SNOWBALL_SEATS=c1,c1,c1,c1 SNOWBALL_SEED=9 SNOWBALL_NO_HUD=1
  # screenshots: whole frames with the HUD
  shot "$GAME" 240 "$OUT/play-ready.png" SNOWBALL_SEATS=p,c0,c0,c0 SNOWBALL_SEED=4
  shot "$AUTO" 1500 "$OUT/play-mid.png" SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21
  shot "$AUTO" 2250 "$OUT/play-storm.png" SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21 SNOWBALL_ROUND=40
  shot "$AUTO" 3060 "$OUT/play-awards.png" SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21 SNOWBALL_ROUND=40
  [ "${1:-}" = --shots-inner ] && exit 0
elif [ "${1:-}" != --compose-only ]; then
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" snowball-art bash "${BASH_SOURCE[0]}" --shots-inner
fi
[ "${1:-}" = --shots-only ] && exit 0

# the logo: the name in snowy white with a deep blue edge and a soft shadow, on two lines
convert -size 2400x1000 xc:none -font "$FONT" -pointsize 300 -gravity center -interline-spacing -60 \
  -fill "#0a2a66" -stroke "#0a2a66" -strokewidth 60 -annotate +12+22 $'Snowpal\nScramble' \
  -fill "#1f5fd1" -stroke "#1f5fd1" -strokewidth 44 -annotate +0+0 $'Snowpal\nScramble' \
  -fill "#ffffff" -stroke "#dff0ff" -strokewidth 6 -annotate +0+0 $'Snowpal\nScramble' \
  -trim +repage -bordercolor none -border 30 "$ART/logo.png"
# the cover: a 2:3 slice of the close group, the name across the top
convert "$OUT/stage-cover.png" -gravity east -crop 1440x2160+40+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
# the icon: one snowman's face and hat
convert "$OUT/stage-icon.png" -gravity center -crop 1560x1560+0+240 +repage -resize 512x512 "$ART/icon.png"
# the background: the yard; the title: the yard with the name over it
convert "$OUT/stage-wide.png" -resize 1920x1080! -quality 92 "$ART/background.jpg"
convert "$OUT/stage-four.png" -resize 1920x1080! \( "$ART/logo.png" -resize 1000x380 \) -gravity north -geometry +0+30 -composite -quality 92 "$ART/title.jpg"
convert "$OUT/play-mid.png" -resize 1920x1080! -quality 92 "$ART/shot-1.jpg"
convert "$OUT/play-ready.png" -resize 1920x1080! -quality 92 "$ART/shot-2.jpg"
convert "$OUT/play-storm.png" -resize 1920x1080! -quality 92 "$ART/shot-3.jpg"
convert "$OUT/play-awards.png" -resize 1920x1080! -quality 92 "$ART/shot-4.jpg"
cat > "$ART/art.json" <<'EOF'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Four snowmen in a snowball fight in the yard, between snow walls and little decorated firs" },
    { "path": "shot-2.jpg", "label": "The ready card: each person says ready and picks big or small aim help" },
    { "path": "shot-3.jpg", "label": "The snow storm at the end of a round, when stars are worth double" },
    { "path": "shot-4.jpg", "label": "The awards: the snowmen cheer on a podium of snow, each with its stars and an award" }
  ]
}
EOF
convert "$ART/shot-1.jpg" -resize 1600x900! -quality 88 "$ROOT/docs/screenshots/snowball.jpg"
ls -la "$ART"
