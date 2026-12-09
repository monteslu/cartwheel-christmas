// A small glTF 2.0 binary writer for the generated models: named nodes in a tree (each a pivot with a translation, and
// a mesh or not), one primitive a mesh with positions, normals and vertex colours, a plain PBR material each.
import { writeFileSync } from 'node:fs';

export class Glb {
  constructor() { this.nodes = []; this.meshes = []; this.materials = []; this.accessors = []; this.views = []; this.chunks = []; this.size = 0; this.roots = []; }
  acc(arr, type, ctype, target, minmax) {
    const bytes = new Uint8Array(arr.buffer, arr.byteOffset, arr.byteLength);
    const pad = (4 - (this.size % 4)) % 4;
    if (pad) { this.chunks.push(new Uint8Array(pad)); this.size += pad; }
    const view = { buffer: 0, byteOffset: this.size, byteLength: bytes.length };
    if (target) view.target = target;
    this.views.push(view);
    this.chunks.push(bytes); this.size += bytes.length;
    const n = { VEC3: 3, VEC2: 2, SCALAR: 1, VEC4: 4 }[type];
    const a = { bufferView: this.views.length - 1, componentType: ctype, count: arr.length / n, type };
    if (minmax) {
      const lo = new Array(n).fill(Infinity), hi = new Array(n).fill(-Infinity);
      for (let i = 0; i < arr.length; i++) { lo[i % n] = Math.min(lo[i % n], arr[i]); hi[i % n] = Math.max(hi[i % n], arr[i]); }
      a.min = lo; a.max = hi;
    }
    this.accessors.push(a);
    return this.accessors.length - 1;
  }
  material(name, color, rough = 0.8, metal = 0) {
    this.materials.push({ name, pbrMetallicRoughness: { baseColorFactor: [...color, 1], roughnessFactor: rough, metallicFactor: metal } });
    return this.materials.length - 1;
  }
  mesh(name, g, material) {
    if (!g.idx.length) throw new Error(`glb: mesh ${name} is empty`);
    const attributes = {
      POSITION: this.acc(new Float32Array(g.pos), 'VEC3', 5126, 34962, true),
      NORMAL: this.acc(new Float32Array(g.nrm), 'VEC3', 5126, 34962),
      COLOR_0: this.acc(new Float32Array(g.col), 'VEC3', 5126, 34962),
    };
    const big = g.pos.length / 3 > 65535;
    const indices = this.acc(big ? new Uint32Array(g.idx) : new Uint16Array(g.idx), 'SCALAR', big ? 5125 : 5123, 34963);
    this.meshes.push({ name, primitives: [{ attributes, indices, material }] });
    return this.meshes.length - 1;
  }
  /** a node: {name, translation?, rotation?, mesh?}; parent: a node index or -1 (a root) */
  node(n, parent = -1) {
    this.nodes.push(n);
    const i = this.nodes.length - 1;
    if (parent < 0) this.roots.push(i);
    else (this.nodes[parent].children ||= []).push(i);
    return i;
  }
  write(path) {
    const total = this.size + ((4 - (this.size % 4)) % 4);
    const json = {
      asset: { version: '2.0', generator: 'elfbowl tools' }, scene: 0, scenes: [{ nodes: this.roots }], nodes: this.nodes,
      meshes: this.meshes, materials: this.materials, accessors: this.accessors, bufferViews: this.views, buffers: [{ byteLength: total }],
    };
    let js = Buffer.from(JSON.stringify(json));
    js = Buffer.concat([js, Buffer.alloc((4 - (js.length % 4)) % 4, 0x20)]);
    const bin = Buffer.alloc(total);
    let o = 0;
    for (const c of this.chunks) { bin.set(c, o); o += c.length; }
    const head = Buffer.alloc(12);
    head.write('glTF', 0); head.writeUInt32LE(2, 4); head.writeUInt32LE(12 + 8 + js.length + 8 + bin.length, 8);
    const jh = Buffer.alloc(8); jh.writeUInt32LE(js.length, 0); jh.write('JSON', 4);
    const bh = Buffer.alloc(8); bh.writeUInt32LE(bin.length, 0); bh.write('BIN\0', 4);
    writeFileSync(path, Buffer.concat([head, jh, js, bh, bin]));
  }
}
