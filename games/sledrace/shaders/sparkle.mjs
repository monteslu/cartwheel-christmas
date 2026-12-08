// The "sparkle" surface (cartwheel/surface.h): snow glints. Each small cell of the snow may hold an ice crystal, a
// point at its middle, facing a direction of its own; it lights where the sun's reflection off that facet reaches the
// eye, so the glints come and go smoothly as the camera moves, and they thin out with distance. Each crystal also
// swells and fades on a slow beat of its own (one to two and a half seconds, a phase of its own), so the groomed lane
// glitters under a steady camera too: never a flicker, each glint a few pixels and its neighbours out of step.
//   amount   glint strength (0 none)
//   density  cells a metre
//   sun      xyz: toward the sun (world, unit)
//   time     seconds (the game sets it once a frame)
export const name = 'sparkle';
export const params = { amount: 'float', density: 'float', sun: 'vec3', time: 'float' };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { float, vec3, floor, fract, sin, dot, normalize, pow, max, smoothstep, length, positionWorld, normalWorld, cameraPosition } = TSL;
  const q = positionWorld.mul(p.density);
  const cell = floor(q);
  const h = (o) => fract(sin(dot(cell, vec3(127.1, 311.7, 74.7).add(o))).mul(43758.5453));
  // the crystal: a point at a random place in its cell
  const at = vec3(h(vec3(9, 1, 3)), h(vec3(2, 8, 5)), h(vec3(4, 6, 7))).mul(0.6).add(0.2);
  const point = smoothstep(0.16, 0.02, length(fract(q).sub(at)));
  // its facet: mostly up, tipped at random
  const facet = normalize(normalWorld.add(vec3(h(vec3(1, 0, 0)).sub(0.5), h(vec3(0, 2, 0)).sub(0.5).mul(0.3), h(vec3(0, 0, 3)).sub(0.5))));
  const view = normalize(cameraPosition.sub(positionWorld));
  const half = normalize(view.add(p.sun));
  const g = pow(max(dot(facet, half), float(0)), float(120));
  const keep = smoothstep(0.7, 0.75, h(vec3(5, 5, 5)));
  const beat = sin(p.time.mul(h(vec3(3, 7, 1)).mul(3.6).add(2.5)).add(h(vec3(8, 2, 6)).mul(6.2832))).mul(0.5).add(0.5);
  const swell = beat.mul(beat).mul(0.85).add(0.15);
  const dist = smoothstep(35, 8, positionWorld.sub(cameraPosition).length());
  return { emissive: base.emissive.add(vec3(1.0, 0.97, 0.9).mul(g.mul(point).mul(keep).mul(swell).mul(dist).mul(p.amount))) };
}
