#!/usr/bin/env bash
# Snowpal Scramble's launcher art (games/snowball/art) and the README's screenshot, from the game's own models: every
# frame is the release cart run through romdev (scripts/romdev-shot.mjs, one load and one frame step a picture), each
# in a hold of the GPU lock of its own. Staged pictures use the game's test switches: a fixed round (seats, seed, length) at its awards,
# SNOWBALL_COVER puts the camera close, SNOWBALL_NO_HUD leaves the HUD out. Screenshots are whole frames with the HUD,
# as a player sees them. The logo is the name in Titan One (the game's title font), composed with ImageMagick.
#   games/snowball/tools/make-art.sh [--shots-only | --compose-only]   (build the carts first: RELEASE=1 scripts/build.sh snowball snowball_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
G="$ROOT/games/snowball"; OUT="$ROOT/out/art/snowball"; ART="$G/art"
CARTS="$ROOT/build/cart-wgpu/carts"
FONT="$G/assets/fonts/TitanOne-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
# one hold of the GPU lock a picture (a long run at 4K would outlast the lock's time limit)
shot() { node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" "snowball-art-$(basename "$3" .png)" node "$ROOT/scripts/romdev-shot.mjs" "$@"; }

if [ "${1:-}" != --compose-only ]; then
  AUTO="$CARTS/snowball_auto.wasc"; GAME="$CARTS/snowball.wasc"
  # the cover, the icon and the title (sky above them for the name): the awards, four snowmen cheering on the podium of snow (this round's winner in the middle)
  PODIUM=(SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21 SNOWBALL_ROUND=40 SNOWBALL_NO_HUD=1)
  shot "$AUTO" 2990 "$OUT/stage-cover.png" --size 3840x2160 "${PODIUM[@]}" "SNOWBALL_COVER=0,2.45,9.85,0,2.2,3.95,40"
  shot "$AUTO" 2990 "$OUT/stage-icon.png" --size 3840x2160 "${PODIUM[@]}" "SNOWBALL_COVER=-0.75,2.75,6.45,-0.75,2.65,3.95,40"
  shot "$AUTO" 2990 "$OUT/stage-four.png" --size 3840x2160 "${PODIUM[@]}" "SNOWBALL_COVER=0,2.8,12.45,0,2.5,3.95,40"
  # the background and the title: the whole yard, no HUD
  shot "$AUTO" 900 "$OUT/stage-wide.png" --size 3840x2160 SNOWBALL_SEATS=c1,c1,c1,c1 SNOWBALL_SEED=9 SNOWBALL_NO_HUD=1
  # screenshots: whole frames with the HUD
  shot "$GAME" 240 "$OUT/play-ready.png" SNOWBALL_SEATS=p,c0,c0,c0 SNOWBALL_SEED=4
  shot "$AUTO" 1500 "$OUT/play-mid.png" SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21
  shot "$AUTO" 2250 "$OUT/play-storm.png" SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21 SNOWBALL_ROUND=40
  shot "$AUTO" 2990 "$OUT/play-awards.png" SNOWBALL_SEATS=c1,c2,c1,c0 SNOWBALL_SEED=21 SNOWBALL_ROUND=40
fi
[ "${1:-}" = --shots-only ] && exit 0

# the logo: the name in snowy white with a deep blue edge and a soft shadow, on two lines
convert -size 2400x1000 xc:none -font "$FONT" -pointsize 300 -gravity center -interline-spacing -60 \
  -fill "#0a2a66" -stroke "#0a2a66" -strokewidth 60 -annotate +12+22 $'Snowpal\nScramble' \
  -fill "#1f5fd1" -stroke "#1f5fd1" -strokewidth 44 -annotate +0+0 $'Snowpal\nScramble' \
  -fill "#ffffff" -stroke "#dff0ff" -strokewidth 6 -annotate +0+0 $'Snowpal\nScramble' \
  -trim +repage -bordercolor none -border 30 "$ART/logo.png"
# the cover: a 2:3 slice of the close group, the name across the top
convert "$OUT/stage-cover.png" -gravity center -crop 1440x2160+0+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
# the icon: one snowman's face and hat
convert "$OUT/stage-icon.png" -gravity center -crop 2000x2000+0+0 +repage -resize 512x512 "$ART/icon.png"
# the background: the yard; the title: the yard with the name over it
convert "$OUT/stage-wide.png" -resize 1920x1080! -quality 92 "$ART/background.jpg"
convert "$OUT/stage-four.png" -resize 1920x1080! \( "$ART/logo.png" -resize 1000x380 \) -gravity north -geometry +0+30 -composite -quality 92 "$ART/title.jpg"
convert "$OUT/play-mid.png" -sampling-factor 4:4:4 -quality 94 "$ART/shot-1.jpg"
convert "$OUT/play-ready.png" -sampling-factor 4:4:4 -quality 94 "$ART/shot-2.jpg"
convert "$OUT/play-storm.png" -sampling-factor 4:4:4 -quality 94 "$ART/shot-3.jpg"
convert "$OUT/play-awards.png" -sampling-factor 4:4:4 -quality 94 "$ART/shot-4.jpg"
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
# Keep the full 1080p HUD and avoid a second JPEG encode in the gallery.
cp "$ART/shot-1.jpg" "$ROOT/docs/screenshots/snowball.jpg"
ls -la "$ART"
