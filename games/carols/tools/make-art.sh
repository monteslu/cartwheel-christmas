#!/usr/bin/env bash
# Lantern Choir's launcher art, all from the game's own frames: the carols_auto CART through romdev
# (scripts/romdev-shot.mjs; no native game runs for the art), inside the GPU suite lock.
#   - the key frame: the choir singing before a lit house with its door open, the HUD hidden (`art 1`), 3840x2160: the
#     background and the title
#   - the cover: the same moment from further back, so the 2:3 middle holds all four carolers, the house and sky for
#     the name
#   - the icon: a caroler and her lantern up close
#   - the screenshots: whole frames as a player sees them, HUD and all
#   - the logo: the game's name set in its own font (Fredoka, assets/fonts) in a warm lantern glow
#   - docs/screenshots/carols.jpg (1600x900) for the README
#   games/carols/tools/make-art.sh [--compose-only]   (--compose-only: the frames already in out/art/carols)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/carols"; ART="$ROOT/games/carols/art"; FONT="$ROOT/games/carols/assets/fonts/Fredoka-Bold.ttf"
CART="$ROOT/build/cart-wgpu/carts/carols_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"; }
KEY="${CAROLS_ART_KEY:-2130}"          # the first house's door open, the family out
if [ "${1:-}" != --compose-only ]; then
  [ -f "$CART" ] || { echo "no $CART: scripts/build.sh carols_auto" >&2; exit 1; }
  if [ -z "${CW_SUITE_LOCK_HELD:-}" ]; then
    exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" carols-art "$0" "$@"
  fi
  shot "$KEY" "$OUT/key.png" --size 3840x2160 --cmd "art 1" CAROLS_SONG=0 CAROLS_CPU=2
  shot "$KEY" "$OUT/icon-key.png" --size 3840x2160 --cmd "art 1" --cmd "artcam ${CAROLS_ART_ICON_CAM:--1.1 1.02 3.2 -1.25 0.88 1.0 36}" CAROLS_SONG=0 CAROLS_CPU=2
  shot "$KEY" "$OUT/cover-key.png" --size 3840x2160 --cmd "art 1" --cmd "artcam ${CAROLS_ART_COVER_CAM:-0 2.2 14.5 0 3.5 -3 44}" CAROLS_SONG=0 CAROLS_CPU=2
  shot 1500 "$OUT/shot-1.png" CAROLS_SONG=0 CAROLS_PEOPLE=1 CAROLS_CPU=2
  shot 2125 "$OUT/shot-2.png" CAROLS_SONG=0 CAROLS_CPU=2
  shot 1900 "$OUT/shot-3.png" CAROLS_SONG=1 CAROLS_PEOPLE=2 CAROLS_CPU=2 CAROLS_FEW=0
  shot 4560 "$OUT/shot-4.png" CAROLS_SONG=3 CAROLS_CPU=2
  [ -n "${CAROLS_ART_SHOTS_ONLY:-}" ] && exit 0  # (the frames only: composed where ImageMagick is)
fi
convert -size 2600x760 xc:none -font "$FONT" -pointsize 300 -gravity center \
  -stroke '#141a3a' -strokewidth 36 -fill '#141a3a' -annotate +0+20 'Lantern Choir' \
  -stroke none -fill '#FFE7A0' -annotate +0+20 'Lantern Choir' \
  \( +clone -alpha extract -morphology Dilate Disk:14 -blur 0x34 -level 0,70% -background '#FF9E1F' -alpha shape \) \
  \( -clone 0 -alpha extract -morphology Dilate Disk:6 -blur 0x12 -background '#FFD25A' -alpha shape \) \
  -delete 0 -background none -flatten \
  \( -size 2600x760 xc:none -font "$FONT" -pointsize 300 -gravity center \
     -stroke '#141a3a' -strokewidth 36 -fill '#141a3a' -annotate +0+20 'Lantern Choir' \
     -stroke none -fill '#FFE7A0' -annotate +0+20 'Lantern Choir' \) -composite -trim +repage -depth 8 "$ART/logo.png"
convert "$OUT/key.png" -resize 1920x1080! -quality 90 "$ART/background.jpg"
convert "$OUT/key.png" -resize 1920x1080! \( "$ART/logo.png" -resize 1200x \) -gravity north -geometry +0+60 -composite -quality 90 "$ART/title.jpg"
convert "$OUT/cover-key.png" -crop 1440x2160+${CAROLS_ART_COVER_X:-1200}+0 +repage -resize 1200x1800! -quality 90 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/icon-key.png" -crop 2160x2160+840+0 +repage -resize 512x512! "$ART/icon.png"
for i in 1 2 3 4; do convert "$OUT/shot-$i.png" -resize 1920x1080! -quality 88 "$ART/shot-$i.jpg"; done
convert "$OUT/shot-2.png" -resize 1600x900! -quality 85 "$ROOT/docs/screenshots/carols.jpg"
cat > "$ART/art.json" <<'EOF'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Jingle Bells: stars float down to each lantern" },
    { "path": "shot-2.jpg", "label": "Sing together and the door opens" },
    { "path": "shot-3.jpg", "label": "Deck the Halls: ring the handbells" },
    { "path": "shot-4.jpg", "label": "Every caroler gets an award" }
  ]
}
EOF
rm -rf "$OUT"
ls -la "$ART"
