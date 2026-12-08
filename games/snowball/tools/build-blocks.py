# Snowpal Scramble's packed-snow blocks (assets/models/blocks.glb), built in headless Blender:
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#     --python <abs>/games/snowball/tools/build-blocks.py -- <abs>/games/snowball/assets/models/blocks.glb
# The bricks of the snow walls and the blocks of the awards' podium: snow packed hard in a mould and tipped out, so
# flat faces and crisp but softened edges, a little bulge where the mould gave, mitten pats pressed into the faces,
# corners knocked off here and there, a crumbly lip where the edges broke, a fine grain all over and a skirt of loose
# snow at the foot of the podium blocks. The hollows carry a cool blue shade in the vertex colours (the game draws
# them with its own snow material, normal map and glints; src/models.c model_brick). Four bricks (brick0..brick3,
# half sizes 0.23 x 0.17 x 0.3 m: the game stretches their length to fit each wall) and one podium block (podium,
# half sizes 0.66 x 0.5 x 0.58 m). Metres; Blender's z up is the game's y up, its -y the game's +z (toward the
# camera); each block's origin is its middle.
import math
import random
import sys

import bmesh
import bpy
from mathutils import Vector, noise

OUT_PATH = sys.argv[sys.argv.index("--") + 1]

bpy.ops.wm.read_factory_settings(use_empty=True)
SHADE = (0.80, 0.87, 1.0)  # the colour the hollows go (multiplied with the snow)


def cluster(t, k=0.55):
    """a grid coordinate in -1..1, its rows packed toward the edges so the rounded edges get the detail"""
    return math.copysign(abs(t) ** k, t) if k != 1 else t


def block(name, hx, hy, hz, rad, cuts, seed, pats, chips, skirt=0.0):
    rng = random.Random(seed)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=cuts, use_grid_fill=True)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    half = Vector((hx, hz, hy))  # Blender axes: x, y (depth), z (up)
    core = Vector((hx - rad, hz - rad, hy - rad))
    # the pats: dimples on the faces a person sees (front, top, the ends), each a centre on the surface, a radius, a depth
    pat = []
    for _ in range(pats):
        face = rng.choice(["front", "front", "top", "back", "end"])
        u, v = rng.uniform(-0.75, 0.75), rng.uniform(-0.7, 0.7)
        if face == "front":
            c = Vector((u * hx, -hz, v * hy))
        elif face == "back":
            c = Vector((u * hx, hz, v * hy))
        elif face == "top":
            c = Vector((u * hx, v * hz, hy))
        else:
            c = Vector((math.copysign(hx, u), u * hz, v * hy))
        pat.append((c, rng.uniform(0.045, 0.075) * (hy / 0.17) ** 0.5, rng.uniform(0.010, 0.016) * (hy / 0.17) ** 0.5))
    # the chips: chunks knocked off at corners and edges (a sphere cut away)
    chip = []
    for _ in range(chips):
        sx, sy, sz = rng.choice((-1, 1)), rng.choice((-1, -1, 1)), rng.choice((1, 1, -1))
        along = rng.choice(("corner", "x", "z"))
        c = Vector((sx * hx, sy * hz, sz * hy))
        if along == "x":
            c.x = rng.uniform(-0.6, 0.6) * hx
        elif along == "z":
            c.z = rng.uniform(-0.5, 0.5) * hy
        chip.append((c, rng.uniform(0.06, 0.09) * (hy / 0.17) ** 0.6))
    shade = {}
    off = Vector((seed * 3.1, seed * 1.7, seed * 2.3))
    for v in bm.verts:
        p = v.co.copy()  # on the cube of side 2
        q = Vector((cluster(p.x), cluster(p.y), cluster(p.z)))
        q = Vector((q.x * half.x, q.y * half.y, q.z * half.z))
        # the rounded box: the nearest point of the inner box, pushed out by the edge radius
        inner = Vector((max(-core.x, min(core.x, q.x)), max(-core.y, min(core.y, q.y)), max(-core.z, min(core.z, q.z))))
        d = q - inner
        n = d.normalized() if d.length > 1e-6 else Vector((0, 0, 1))
        pos = inner + n * rad
        # how near an edge or a corner it is (0 on a flat face, 1 on the rounding)
        edge = sum(1 for a in range(3) if abs(q[a]) > core[a] + 1e-5)
        edge_k = 1.0 if edge >= 2 else 0.0
        dent = 0.0
        # the mould gave a little: the faces bulge gently, more in the middle
        b = (1 - (pos.x / hx) ** 2) * (1 - (pos.z / hy) ** 2) * (1 - (pos.y / hz) ** 2)
        pos += n * (0.006 * (hy / 0.17) * b)
        # a fine grain and broad soft waves
        g = noise.noise(pos * 9.0 + off) * 0.0035 + noise.noise(pos * 3.0 + off) * 0.004
        # the edges crumble: rougher on the rounding
        g += edge_k * noise.noise(pos * 22.0 + off) * 0.007
        for c, r, depth in pat:
            t = (pos - c).length / r
            if t < 1:
                k = (1 - t * t) ** 2
                dent += depth * k
        for c, r in chip:
            t = (pos - c).length
            if t < r:
                cut = (r - t) * 0.9 * (0.8 + 0.4 * noise.noise(pos * 30 + off))
                dent += cut
        pos += n * (g - dent)
        # the skirt: loose snow banked round the foot, spreading out and down onto the ground
        if skirt > 0 and pos.z < -hy + 0.18:
            k = (1 - (pos.z + hy) / 0.18) ** 2
            flat = Vector((n.x, n.y, 0))
            if flat.length > 1e-4:
                pos += flat.normalized() * skirt * k * (0.8 + 0.4 * noise.noise(pos * 4 + off))
        v.co = pos
        shade[v.index] = min(1.0, dent * 55 + max(0.0, -g) * 25 + (0.25 if pos.z < -hy + 0.04 else 0.0))
    bm.normal_update()
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    for poly in me.polygons:
        poly.use_smooth = True
    # the hollows and the foot go a cool blue; the top catches a little more light
    col = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    for v in me.vertices:
        s = shade[v.index]
        top = 0.04 * max(0.0, v.co.z / hy)
        k = 0.97 + top - 0.12 * s
        col.data[v.index].color = (min(1, k * (1 - s * (1 - SHADE[0]))), min(1, k * (1 - s * (1 - SHADE[1]))), min(1, k), 1)
    # box-projected uvs (two repeats a metre), for the snow's normal map
    uv = me.uv_layers.new(name="UVMap")
    for poly in me.polygons:
        a = max(range(3), key=lambda i: abs(poly.normal[i]))
        for li in poly.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            u, w = [co[i] for i in range(3) if i != a]
            uv.data[li].uv = (u * 2.0, w * 2.0)
    return o


for i in range(4):
    block(f"brick{i}", 0.23, 0.17, 0.3, 0.035, 18, 11 + i * 17, pats=3 + i % 2, chips=1 + (i % 3))
block("podium", 0.66, 0.5, 0.58, 0.07, 30, 401, pats=7, chips=3, skirt=0.07)

bpy.ops.export_scene.gltf(filepath=OUT_PATH, export_format="GLB", export_apply=True, export_yup=True,
                          export_vertex_color="ACTIVE", export_all_vertex_colors=False, export_materials="NONE")
for o in bpy.context.scene.objects:
    print(f"blocks: {o.name} {len(o.data.vertices)} vertices, {len(o.data.polygons)} faces")
print(f"blocks -> {OUT_PATH}")
