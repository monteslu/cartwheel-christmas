#!/usr/bin/env bash
# Elf Toyworks' launcher art (games/workshop/art) and the README's screenshot, from the game's own models: every frame
# is the release or self-playing cart run through romdev (scripts/romdev-shot.mjs, one load and one frame step a
# picture), each in a hold of the GPU lock of its own. Staged pictures use the game's test switches: WS_SHOWCASE lays
# every toy out on the rug, WS_COVER puts the camera close, WS_NO_HUD leaves the HUD out. Screenshots are whole frames
# with the HUD, as a player sees them. The logo is the name in Titan One (the game's title font), made with ImageMagick.
#   games/workshop/tools/make-art.sh [--shots-only | --compose-only]   (build the carts first: RELEASE=1 scripts/build.sh workshop workshop_auto)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
G="$ROOT/games/workshop"; OUT="$ROOT/out/art/workshop"; ART="$G/art"
CARTS="${ART_CARTS:-$ROOT/build/cart-wgpu/carts}"
FONT="$G/assets/fonts/TitanOne-Regular.ttf"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
[ -n "${ROMDEV_URL:-}" ] && export ROMDEV_PORT="${ROMDEV_URL##*:}"  # the romdev server this run was given
shot() { node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" "workshop-art-$(basename "$3" .png)" node "$ROOT/scripts/romdev-shot.mjs" "$@"; }

if [ "${1:-}" != --compose-only ]; then
  AUTO="$CARTS/workshop_auto.wasc"; GAME="$CARTS/workshop.wasc"
  # Every shot waits for its moment on the game's own state (romdev-shot --until), then checks it (--expect) before the
  # picture is taken: game.state is the mode * 10 + the night's state (21 a night in play, 10 the ready card, 32 the
  # results) and game.night the night from 0, so a picture labelled for a night is that night, never the frame count's
  # guess. Re-compose from the frames already in out/art/workshop with --compose-only.
  PLAYING=(--until game.state=21 --expect game.state=21)
  # the cover and the icon: the toys on Sleigh Eve's blue rug, close, an elf among them
  SHOW=(WS_PLAY=3:c1 WS_ALONE=1 WS_SEED=5 WS_SHOWCASE=1 WS_NO_HUD=1 "${PLAYING[@]}" --after 60 --expect game.night=2)
  shot "$AUTO" 2 "$OUT/stage-cover.png" --size 3840x2160 "${SHOW[@]}" "WS_COVER=-2.3,2.6,7.0,-2.1,0.95,2.6,38"
  shot "$AUTO" 2 "$OUT/stage-icon.png" --size 3840x2160 "${SHOW[@]}" "WS_COVER=-2.15,1.55,4.9,-2.35,0.78,2.1,32"
  # the background (Sleigh Eve) and the title (Busy Belts): the whole workshop at work, no HUD
  shot "$AUTO" 2 "$OUT/stage-wide.png" --size 3840x2160 WS_PLAY=3:c1,c2,c1,c0 WS_SEED=7 WS_NO_HUD=1 "${PLAYING[@]}" --after 1400 --expect game.night=2
  shot "$AUTO" 2 "$OUT/stage-title.png" --size 3840x2160 WS_PLAY=2:c1,c2,c1,c0 WS_SEED=7 WS_NO_HUD=1 "WS_COVER=0,9.5,9.6,0,0,0.6,44" "${PLAYING[@]}" --after 1400 --expect game.night=1
  # screenshots: whole frames with the HUD, each the night its label names
  shot "$AUTO" 2 "$OUT/play-1.png" WS_PLAY=1:c1,c2,c1 WS_SEED=7 "${PLAYING[@]}" --after 1400 --expect game.night=0
  shot "$AUTO" 2 "$OUT/play-2.png" WS_PLAY=2:c1,c2,c1,c0 WS_SEED=3 "${PLAYING[@]}" --after 2300 --expect game.night=1
  shot "$AUTO" 2 "$OUT/play-3.png" WS_PLAY=3:c2,c1,c1,c2 WS_SEED=4 "${PLAYING[@]}" --after 2000 --expect game.night=2
  shot "$GAME" 2 "$OUT/play-ready.png" WS_PLAY=1:p,c0 --until game.state=10 --after 200 --expect game.state=10 --expect game.night=0
  shot "$AUTO" 2 "$OUT/play-results.png" WS_PLAY=1:c1,c2,c1,c2 WS_SEED=7 WS_SECS=75 --until game.state=32 --after 90 --expect game.state=32 --expect game.night=0
fi
[ "${1:-}" = --shots-only ] && exit 0

# the logo: the name in cream with a deep red edge, a gold rim and a soft shadow, on two lines
convert -size 2400x1000 xc:none -font "$FONT" -pointsize 300 -gravity center -interline-spacing -60 \
  -fill "#3a0a06" -stroke "#3a0a06" -strokewidth 60 -annotate +12+22 $'Elf\nToyworks' \
  -fill "#b8121c" -stroke "#f2c45a" -strokewidth 44 -annotate +0+0 $'Elf\nToyworks' \
  -fill "#b8121c" -stroke "#b8121c" -strokewidth 26 -annotate +0+0 $'Elf\nToyworks' \
  -fill "#fff6e0" -stroke "#fff6e0" -strokewidth 4 -annotate +0+0 $'Elf\nToyworks' \
  -trim +repage -bordercolor none -border 30 "$ART/logo.png"
convert "$OUT/stage-cover.png" -gravity center -crop 1440x2160+0+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/stage-icon.png" -gravity center -crop 1800x1800+0+0 +repage -resize 512x512 "$ART/icon.png"
convert "$OUT/stage-wide.png" -resize 1920x1080! -quality 92 "$ART/background.jpg"
convert "$OUT/stage-title.png" -resize 1920x1080! \( "$ART/logo.png" -resize 1000x380 \) -gravity north -geometry +0+30 -composite -quality 92 "$ART/title.jpg"
convert "$OUT/play-1.png" -resize 1920x1080! -quality 92 "$ART/shot-1.jpg"
convert "$OUT/play-2.png" -resize 1920x1080! -quality 92 "$ART/shot-2.jpg"
convert "$OUT/play-3.png" -resize 1920x1080! -quality 92 "$ART/shot-3.jpg"
convert "$OUT/play-ready.png" -resize 1920x1080! -quality 92 "$ART/shot-4.jpg"
convert "$OUT/play-results.png" -resize 1920x1080! -quality 92 "$ART/shot-5.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Cosy Start: elves take toy parts off the belt, hammer them together, paint and wrap them for the sleigh" },
    { "path": "shot-2.jpg", "label": "Busy Belts: the long belt turns round now and then, and the chute jams until an elf bangs it loose" },
    { "path": "shot-3.jpg", "label": "Sleigh Eve: two chutes, rockets on the order board, and a paint shop that rolls along its rail" },
    { "path": "shot-4.jpg", "label": "The ready card: the toy's road in pictures, the night picker, each person says ready" },
    { "path": "shot-5.jpg", "label": "The results: stars for the night and an award for every elf" }
  ]
}
JSON
# the README: Busy Belts, four elves at work (shot-2)
convert "$ART/shot-2.jpg" -resize 1600x900! -quality 88 "$ROOT/docs/screenshots/workshop.jpg"
ls -la "$ART"
