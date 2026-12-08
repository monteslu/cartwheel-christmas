#!/usr/bin/env bash
# Starlight Sleigh's launcher art, all from the game's own frames: the sleigh_auto CART through romdev
# (scripts/romdev-shot.mjs; no native game runs for the art), inside the GPU suite lock.
#   - the key frame: four sleighs over a lit Town Square, the HUD and the markers hidden (`art 2`), a camera brought in
#     on the flock held in a calm climbing line (`artpose`), 3840x2160: the cover (its middle cropped to 2:3), the background and the title
#   - the icon: the red sleigh and its reindeer, a square frame of its own up close
#   - the screenshots: whole frames as a player sees them, HUD and all, on four streets
#   - the logo: the game's name set in its own font (Fredoka, assets/fonts) with a star
#   - docs/screenshots/sleigh.jpg (1600x900) for the README
#   games/sleigh/tools/make-art.sh [--compose-only]   (--compose-only: the frames already in out/art/sleigh)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/sleigh"; ART="$ROOT/games/sleigh/art"; FONT="$ROOT/games/sleigh/assets/fonts/Fredoka-Bold.ttf"
CART="$ROOT/build/cart-wgpu/carts/sleigh_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { # <frames> <out> [args...]
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"
}
if [ "${1:-}" != --compose-only ]; then
  [ -f "$CART" ] || { echo "no $CART: scripts/build.sh sleigh_auto" >&2; exit 1; }
  if [ -z "${CW_SUITE_LOCK_HELD:-}" ]; then
    exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" sleigh-art "$0" "$@"
  fi
  SEATS=SLEIGH_SEATS=c2,c1,c2,c1
  # the key frame (cover, background, title)
  shot "${SLEIGH_ART_KEY:-1640}" "$OUT/key.png" --size 3840x2160 --cmd "art 2" --cmd "artpose 1" --cmd "artcam ${SLEIGH_ART_CAM:-2.5 8.6 31 3 11.4 0}" \
    $SEATS SLEIGH_SEED=5 SLEIGH_STREET=3
  # the icon: the red sleigh and its reindeer up close, from the same flock
  shot "${SLEIGH_ART_KEY:-1640}" "$OUT/icon-key.png" --size 3840x2160 --cmd "art 2" --cmd "artpose 2" --cmd "artcam ${SLEIGH_ART_ICON_CAM:--12.3 12.7 14.2 -12.3 11.5 0}" \
    $SEATS SLEIGH_SEED=5 SLEIGH_STREET=3
  # screenshots as a player sees them
  shot 1500 "$OUT/shot-1.png" $SEATS SLEIGH_SEED=3 SLEIGH_STREET=0
  shot 2900 "$OUT/shot-2.png" $SEATS SLEIGH_SEED=5 SLEIGH_STREET=3
  shot 1700 "$OUT/shot-3.png" SLEIGH_SEATS=c1,c2 SLEIGH_SEED=9 SLEIGH_STREET=2
  shot 2100 "$OUT/shot-4.png" SLEIGH_SEATS=c2,c0,c1 SLEIGH_SEED=7 SLEIGH_STREET=4 SLEIGH_FRIENDLY=1
fi
# the logo: the name in the game's font, cream with a dark outline in a warm gold glow (a wide soft amber halo under a
# close bright gold one), on a canvas with room for the glow
convert -size 2600x760 xc:none -font "$FONT" -pointsize 300 -gravity center \
  -stroke '#141a3a' -strokewidth 36 -fill '#141a3a' -annotate +0+20 'Starlight Sleigh' \
  -stroke none -fill '#FFE7A0' -annotate +0+20 'Starlight Sleigh' \
  \( +clone -alpha extract -morphology Dilate Disk:14 -blur 0x34 -level 0,70% -background '#FF9E1F' -alpha shape \) \
  \( -clone 0 -alpha extract -morphology Dilate Disk:6 -blur 0x12 -background '#FFD25A' -alpha shape \) \
  -delete 0 -background none -flatten \
  \( -size 2600x760 xc:none -font "$FONT" -pointsize 300 -gravity center \
     -stroke '#141a3a' -strokewidth 36 -fill '#141a3a' -annotate +0+20 'Starlight Sleigh' \
     -stroke none -fill '#FFE7A0' -annotate +0+20 'Starlight Sleigh' \) -composite -trim +repage -depth 8 "$ART/logo.png"
convert "$OUT/key.png" -resize 1920x1080! -quality 90 "$ART/background.jpg"
convert "$OUT/key.png" -resize 1920x1080! \( "$ART/logo.png" -resize 1300x \) -gravity north -geometry +0+70 -composite -quality 90 "$ART/title.jpg"
convert "$OUT/key.png" -crop 1440x2160+${SLEIGH_ART_COVER_X:-1470}+0 +repage -resize 1200x1800! -quality 90 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/icon-key.png" -crop 2160x2160+860+0 +repage -resize 512x512! "$ART/icon.png"
for i in 1 2 3 4; do convert "$OUT/shot-$i.png" -resize 1920x1080! -quality 88 "$ART/shot-$i.jpg"; done
convert "$OUT/shot-2.png" -resize 1600x900! -quality 85 "$ROOT/docs/screenshots/sleigh.jpg"
cat > "$ART/art.json" <<'EOF'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Maple Lane: four sleighs light up the street" },
    { "path": "shot-2.jpg", "label": "Town Square: four sleighs in two rows over the square" },
    { "path": "shot-3.jpg", "label": "Harbor Row: wind off the water bends each fall" },
    { "path": "shot-4.jpg", "label": "Frosty Farm: friendly rivals over the barns" }
  ]
}
EOF
ls -la "$ART"
