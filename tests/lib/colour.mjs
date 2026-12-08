// The table's colour: how lit, how colourful and how spread out in lightness a frame is (tests/colour.mjs).
//
//   lightness   mean CIE L* of every pixel, as 0..1 (L* / 100: 0 black, 1 white)
//   saturation  mean chroma of every pixel: max - min of its sRGB channels, 0..1 (0 grey .. 1 a pure, full colour).
//               Chroma, not HSV or HSL saturation: those ratios rise as a pixel darkens (a dim brown reads as
//               "saturated"), so a darker table would score as more colourful; chroma rises only with real colour
//   spread      p90 - p10 of L* / 100: how far the light parts of the table sit from the dark ones
//
// A table that reads as lit and colourful reaches every floor in COLOUR; a spotlight in a dark room (near-black
// ground, a dim fill, a desaturating tone curve) does not.
const lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
const LIN = Array.from({ length: 256 }, (_, i) => lin(i / 255));
const lstar = (y) => (y > 216 / 24389 ? 116 * Math.cbrt(y) - 16 : (24389 / 27) * y);

export const COLOUR = { lightness: 0.4, saturation: 0.19, spread: 0.15 };

export function measureColour(img, floors = COLOUR) {
  const { w: W, h: H, rgba: d } = img, n = W * H;
  const L = new Float32Array(n);
  let sumL = 0, sumS = 0;
  for (let i = 0; i < n; i++) {
    const r = d[i * 4], g = d[i * 4 + 1], b = d[i * 4 + 2];
    const y = 0.2126 * LIN[r] + 0.7152 * LIN[g] + 0.0722 * LIN[b];
    L[i] = lstar(y) / 100;
    sumL += L[i];
    sumS += (Math.max(r, g, b) - Math.min(r, g, b)) / 255;
  }
  L.sort();
  const q = (p) => L[Math.floor(p * (n - 1))];
  const m = { lightness: sumL / n, saturation: sumS / n, spread: q(0.9) - q(0.1) };
  const fails = Object.keys(floors).filter((k) => m[k] < floors[k]).map((k) => `${k} ${m[k].toFixed(3)} < ${floors[k]}`);
  return { ...m, ok: !fails.length, fails };
}

// a drawn table for the self-test: a board on a ground with four seat pieces on it; `dark` draws the old look (a
// near-black ground, a dim board, greyed pieces under one pool of light)
export function drawnTable(dark) {
  const W = 480, H = 270, rgba = new Uint8Array(W * H * 4);
  const seats = [[220, 40, 35], [35, 95, 225], [40, 175, 70], [240, 195, 30]];
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const onBoard = x > 60 && x < 420 && y > 30 && y < 240;
    let c = onBoard ? [180, 120, 60] : [228, 234, 244];
    const px = x % 60, py = y % 54, k = ((x / 60) | 0) + ((y / 54) | 0) * 8;
    if (onBoard && (px - 30) ** 2 + (py - 27) ** 2 < 14 ** 2) c = seats[k % 4];
    if (onBoard && (px - 30) ** 2 + (py - 27) ** 2 < 4 ** 2) c = [250, 248, 240];
    if (dark) {
      const pool = Math.max(0.15, 1 - Math.hypot(x - 240, y - 135) / 200);
      const grey = (c[0] + c[1] + c[2]) / 3;
      c = onBoard ? c.map((v) => (v * 0.5 + grey * 0.5) * pool * 0.8) : [12, 9, 7];
    }
    rgba.set([...c.map((v) => Math.max(0, Math.min(255, Math.round(v)))), 255], (y * W + x) * 4);
  }
  return { w: W, h: H, rgba };
}

// where the scene file's nodes sit in the running tree: the prefix that finds its WorldEnvironment (`Env`)
export async function scenePrefix(h, env = 'Env') {
  for (const p of ['', 'World/', '/root/', '/root/World/', 'Main/', '/root/Main/']) {
    try { await h.command(`get ${p}${env} ambient_energy`, 1); return p; } catch { /* the next */ }
  }
  const t = await h.command('tree . 2', 1).catch((e) => e.message);
  throw new Error(`no ${env} node in the running tree: ${JSON.stringify(t).slice(0, 600)}`);
}
