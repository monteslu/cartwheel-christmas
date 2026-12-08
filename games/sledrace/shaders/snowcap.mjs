// The "snowcap" surface (cartwheel/surface.h): fresh snow lying on whatever faces the sky (the firs' boughs, a roof),
// thickest on the flattest tops, broken up by a noise so it lies in clumps.
//   amount   0 = none, 1 = a good fall
//   scale    noise cells a metre (in the world)
export const name = 'snowcap';
export const params = { amount: 'float', scale: 'float' };

export function surface({ TSL, p, base, caster }) {
  if (caster) return {};
  const { float, vec3, vec4, floor, fract, sin, dot, mix, smoothstep, positionWorld, normalWorld } = TSL;
  const hash = (q) => fract(sin(dot(q, vec3(127.1, 311.7, 74.7))).mul(43758.5453));
  const noise = (q) => {
    const i = floor(q), f = fract(q), w = f.mul(f).mul(float(3).sub(f.mul(2)));
    const c = (x, y, z) => hash(i.add(vec3(x, y, z)));
    return mix(mix(mix(c(0, 0, 0), c(1, 0, 0), w.x), mix(c(0, 1, 0), c(1, 1, 0), w.x), w.y),
      mix(mix(c(0, 0, 1), c(1, 0, 1), w.x), mix(c(0, 1, 1), c(1, 1, 1), w.x), w.y), w.z);
  };
  const n = noise(positionWorld.mul(p.scale));
  const up = smoothstep(0.15, 0.75, normalWorld.y.add(n.sub(0.5).mul(0.5)));
  const cover = up.mul(p.amount).clamp();
  const snow = vec3(0.92, 0.95, 1.0);
  return { color: vec4(mix(base.color.rgb, snow, cover), base.color.a), roughness: mix(base.roughness, float(0.8), cover) };
}
