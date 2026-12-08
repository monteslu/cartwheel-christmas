// The "sparkle" surface (cartwheel/surface.h): glints in the snow. A few small cells of the snow's surface (about 1.5 %
// of 6 cm cells, picked by a hash of the world position) each hold a facet of ice; each one swells and fades on its
// own slow clock, brightest where the sun reaches it, so the yard glitters gently. Small and out of step with each
// other: nothing flashes across the screen.
//   time   seconds
//   sun    xyz: the unit direction to the sun (world), w: strength (0 = off)
export const name = 'sparkle';
export const params = { time: 'float', sun: 'vec4' };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { vec3, float, floor, fract, sin, dot, max, pow, smoothstep, length, normalize, positionWorld, normalWorld } = TSL;
  const hash = (q, k) => fract(sin(dot(q, vec3(127.1 + k, 311.7 - k, 74.7 + k * 3.1))).mul(43758.5453));
  const q = positionWorld.mul(16.0);
  const cell = floor(q);
  const pick = hash(cell, 0.0);
  const f = fract(q).sub(0.5);
  const dotShape = smoothstep(0.32, 0.05, length(f.sub(normalWorld.mul(dot(f, normalWorld)))));
  const speed = hash(cell, 7.0).mul(1.4).add(0.5);
  const phase = hash(cell, 13.0).mul(6.2832);
  const swell = pow(sin(p.time.mul(speed).add(phase)).mul(0.5).add(0.5), float(8.0));
  const lit = smoothstep(0.05, 0.6, max(dot(normalize(normalWorld), p.sun.xyz), 0.0));
  const on = smoothstep(0.984, 0.987, pick);
  const g = on.mul(dotShape).mul(swell).mul(lit).mul(p.sun.w);
  return { emissive: base.emissive.add(vec3(1.0, 0.97, 0.9).mul(g)) };
}
