// The "sparkle" surface (cartwheel/surface.h): snow glints. Each small cell of the snow holds an ice crystal facing a
// direction of its own; it lights where the sun's reflection off that facet reaches the eye, so the glints come and
// go smoothly as the camera moves (never a flicker in place: a still camera sees still glints).
//   amount   glint strength (0 none)
//   density  cells a metre
//   sun      xyz: toward the sun (world, unit)
export const name = 'sparkle';
export const params = { amount: 'float', density: 'float', sun: 'vec3' };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { float, vec3, floor, fract, sin, dot, normalize, pow, max, smoothstep, positionWorld, normalWorld, cameraPosition } = TSL;
  const cell = floor(positionWorld.mul(p.density));
  const h = (o) => fract(sin(dot(cell, vec3(127.1, 311.7, 74.7).add(o))).mul(43758.5453));
  // the crystal's facet: mostly up, tipped at random
  const facet = normalize(normalWorld.add(vec3(h(vec3(1, 0, 0)).sub(0.5), h(vec3(0, 2, 0)).sub(0.5).mul(0.3), h(vec3(0, 0, 3)).sub(0.5))).mul(1.0));
  const view = normalize(cameraPosition.sub(positionWorld));
  const half = normalize(view.add(p.sun));
  const g = pow(max(dot(facet, half), float(0)), float(150));
  // only some cells hold a crystal; far away the glints thin out (no shimmer at a distance)
  const keep = smoothstep(0.82, 0.86, h(vec3(5, 5, 5)));
  const dist = smoothstep(45, 12, positionWorld.sub(cameraPosition).length());
  return { emissive: base.emissive.add(vec3(1.0, 0.97, 0.9).mul(g.mul(keep).mul(dist).mul(p.amount))) };
}
