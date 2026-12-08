# Sled Dash's Blender-built props, exported one .glb each into games/sledrace/assets/models/props:
#
#   games/sledrace/tools/make-blender-props.sh [name ...]
#   (flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#      --python /abs/games/sledrace/tools/blender/props.py -- /abs/games/sledrace/assets/models/props [name ...])
#
# The snowman, the gingerbread house, the log cabin, the two kinds of arch over the lane, the lamp post, the trophy,
# and the saucer and the snow tube. Blender's scripting language is only how Blender is driven headless; nothing in
# the game runs it.
#
# Units are metres. Blender's -Y is the model's front (glTF +Z, where the game turns a prop to face), Z is up. Every
# part carries its colour as a vertex colour on one of a few shared materials (Body: matte; Gloss: candy, ice,
# plastic; Gold: metal), so a whole model is a handful of draws however many colours it has; Glow, Paper* and Bulb*
# are emissive (a colour each); Paint is the colour the game gives each racer's sled. A little noise in every vertex
# colour keeps a big surface from reading flat.
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
OUT = os.path.abspath(argv[0])
ONLY = set(argv[1:])
os.makedirs(OUT, exist_ok=True)


def h01(*k):
    x = 0
    for v in k:
        x = (x * 1103515245 + int(v * 1000) + 12345) & 0x7FFFFFFF
    x ^= x >> 13
    x = (x * 1274126177) & 0x7FFFFFFF
    return (x & 0xFFFF) / 65535.0


def vnoise(x, y, z, s=0):
    """smooth value noise in 3D (deterministic)"""
    xi, yi, zi = math.floor(x), math.floor(y), math.floor(z)
    fx, fy, fz = x - xi, y - yi, z - zi
    fx, fy, fz = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy), fz * fz * (3 - 2 * fz)

    def c(i, j, k):
        return h01(xi + i, yi + j, zi + k, s)
    a = c(0, 0, 0) + (c(1, 0, 0) - c(0, 0, 0)) * fx
    b = c(0, 1, 0) + (c(1, 1, 0) - c(0, 1, 0)) * fx
    d = c(0, 0, 1) + (c(1, 0, 1) - c(0, 0, 1)) * fx
    e = c(0, 1, 1) + (c(1, 1, 1) - c(0, 1, 1)) * fx
    return (a + (b - a) * fy) * (1 - fz) + (d + (e - d) * fy) * fz


def fbm(x, y, z, s=0):
    return vnoise(x, y, z, s) * 0.55 + vnoise(x * 2.1, y * 2.1, z * 2.1, s + 7) * 0.3 + vnoise(x * 4.3, y * 4.3, z * 4.3, s + 13) * 0.15


def srgb(hexv):
    def c(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return (c((hexv >> 16) & 255), c((hexv >> 8) & 255), c(hexv & 255))


MATS = {}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MATS.clear()


def mat(name, rgb=(1, 1, 1), rough=0.8, metal=0.0, emit=None, strength=1.0):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    m.use_backface_culling = True  # exported single-sided: every part is closed
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (emit[0], emit[1], emit[2], 1)
        b.inputs["Emission Strength"].default_value = strength
    MATS[name] = m
    return m


def BODY():
    return mat("Body", (1, 1, 1), 0.82)


def GLOSS():
    return mat("Gloss", (1, 1, 1), 0.32)


def GOLD():
    return mat("Gold", srgb(0xFFC23A), 0.28, 1.0)


def GLOW():
    return mat("Glow", srgb(0xFFD58A), 0.5, 0, srgb(0xFFB860), 3.0)


def PAINT():
    return mat("paint", (1, 1, 1), 0.38)


BULB_COL = [0xFF3A40, 0x40D060, 0xFFC830, 0x4A90FF]


def BULB(i):
    c = BULB_COL[i % 4]
    return mat("Bulb%d" % (i % 4), srgb(c), 0.4, 0, srgb(c), 5.0)


PAPER_COL = [0xFF6FA8, 0xFFC040, 0xFF9060]


def PAPER(i):
    c = PAPER_COL[i % 3]
    return mat("Paper%d" % (i % 3), srgb(c), 0.6, 0, srgb(c), 3.2)


# palette (sRGB hex)
SNOW = 0xF4F8FF
COAL = 0x1C1C22
CARROT = 0xF07A18
RED = 0xD01C28
WHITE = 0xF6F2EA
GREEN = 0x1E7A3C
DKGREEN = 0x0F4A26
GINGER = 0xA8602A
ICING = 0xFBF7F0
CHOC = 0x4A2412
LOG = 0x6A3E1E
LOGEND = 0xC79A62
ROOF = 0x8E1C1C
STONE = 0x8A8680
IRON = 0x1F3A2C
WOOD = 0x6B3A1A


def colorize(o, fn):
    """vertex colours from fn(world position, normal) -> linear rgb"""
    me = o.data
    if "Col" in me.color_attributes:
        attr = me.color_attributes["Col"]
    else:
        attr = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    mw = o.matrix_world
    for v in me.vertices:
        p = mw @ v.co
        c = fn(p, v.normal)
        attr.data[v.index].color = (c[0], c[1], c[2], 1)
    me.color_attributes.active_color = attr
    return o


def solid(o, hexv, var=0.07, scale=4.0, seed=0):
    """one colour with a soft mottle"""
    base = srgb(hexv)

    def f(p, n):
        k = 1 + (fbm(p.x * scale, p.y * scale, p.z * scale, seed) - 0.5) * 2 * var
        return (base[0] * k, base[1] * k, base[2] * k)
    return colorize(o, f)


def finish(o, m, smooth=False):
    o.data.materials.clear()
    o.data.materials.append(m)
    if smooth:
        for p in o.data.polygons:
            p.use_smooth = True
    return o


def obj_from_bm(name, bm, m, smooth=False):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    return finish(o, m, smooth)


def apply_tf(o):
    """bake location / rotation / scale into the vertices (so colours by world position and joins see the real shape)"""
    o.data.transform(o.matrix_basis)
    o.matrix_basis = Matrix.Identity(4)
    return o


def box(name, c, s, m, rot=(0, 0, 0), bevel=0.0, seg=2, col=None):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * s[0], v.co.y * s[1], v.co.z * s[2]))
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.verts) + list(bm.edges), offset=min(bevel, min(s) * 0.45), segments=seg, affect="EDGES", profile=0.5)
    o = obj_from_bm(name, bm, m, bevel > 0)
    o.rotation_euler = rot
    o.location = c
    apply_tf(o)
    if col is not None:
        solid(o, col)
    return o


def cyl(name, c, r, h, m, verts=16, r2=None, rot=(0, 0, 0), smooth=True, col=None):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=verts, radius1=r, radius2=r if r2 is None else r2, depth=h)
    o = obj_from_bm(name, bm, m, smooth)
    o.rotation_euler = rot
    o.location = c
    apply_tf(o)
    if col is not None:
        solid(o, col)
    return o


def sphere(name, c, r, m, scale=(1, 1, 1), seg=20, rings=12, rot=(0, 0, 0), col=None, lump=0.0, lump_scale=3.0, seed=0):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=r)
    for v in bm.verts:
        p = v.co.copy()
        if lump:
            k = 1 + (fbm(p.x * lump_scale / r + seed, p.y * lump_scale / r, p.z * lump_scale / r, seed) - 0.5) * 2 * lump
            p = p * k
        v.co = Vector((p.x * scale[0], p.y * scale[1], p.z * scale[2]))
    o = obj_from_bm(name, bm, m, True)
    o.location = c
    o.rotation_euler = rot
    apply_tf(o)
    if col is not None:
        solid(o, col)
    return o


def torus(name, c, R, r, m, scale=(1, 1, 1), rot=(0, 0, 0), seg=24, rseg=8, col=None, arc=1.0):
    bm = bmesh.new()
    n_i = seg if arc >= 1.0 else seg + 1
    for i in range(n_i):
        a = 2 * math.pi * arc * i / seg
        for j in range(rseg):
            b = 2 * math.pi * j / rseg
            x = (R + r * math.cos(b)) * math.cos(a)
            y = (R + r * math.cos(b)) * math.sin(a)
            z = r * math.sin(b)
            bm.verts.new((x * scale[0], y * scale[1], z * scale[2]))
    bm.verts.ensure_lookup_table()
    for i in range(seg if arc >= 1.0 else seg):
        for j in range(rseg):
            i1 = (i + 1) % n_i
            a = i * rseg + j
            b = i1 * rseg + j
            c2 = i1 * rseg + (j + 1) % rseg
            d = i * rseg + (j + 1) % rseg
            bm.faces.new((bm.verts[a], bm.verts[b], bm.verts[c2], bm.verts[d]))
    o = obj_from_bm(name, bm, m, True)
    o.location = c
    o.rotation_euler = rot
    apply_tf(o)
    if col is not None:
        solid(o, col)
    return o


def tube(name, pts, r, m, seg=8, r_end=None, col=None, caps=True):
    """a smooth tube along a polyline"""
    bm = bmesh.new()
    n = len(pts)
    rings = []
    for i, p in enumerate(pts):
        p = Vector(p)
        t = (Vector(pts[min(i + 1, n - 1)]) - Vector(pts[max(i - 1, 0)])).normalized()
        up = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
        a = t.cross(up).normalized()
        b = t.cross(a).normalized()
        rr = r if r_end is None else r + (r_end - r) * i / (n - 1)
        ring = []
        for j in range(seg):
            ang = 2 * math.pi * j / seg
            ring.append(bm.verts.new(p + (a * math.cos(ang) + b * math.sin(ang)) * rr))
        rings.append(ring)
    for i in range(n - 1):
        for j in range(seg):
            bm.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][(j + 1) % seg], rings[i][(j + 1) % seg]))
    if caps:
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])
    o = obj_from_bm(name, bm, m, True)
    if col is not None:
        solid(o, col)
    return o


def lathe(name, prof, m, seg=32, c=(0, 0, 0), col=None, smooth=True):
    """a surface of revolution about Z from a profile of (radius, z), first to last"""
    bm = bmesh.new()
    rings = []
    for r, z in prof:
        ring = []
        for j in range(seg):
            a = 2 * math.pi * j / seg
            ring.append(bm.verts.new((c[0] + r * math.cos(a), c[1] + r * math.sin(a), c[2] + z)))
        rings.append(ring)
    for i in range(len(rings) - 1):
        for j in range(seg):
            bm.faces.new((rings[i][j], rings[i][(j + 1) % seg], rings[i + 1][(j + 1) % seg], rings[i + 1][j]))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    o = obj_from_bm(name, bm, m, smooth)
    if col is not None:
        solid(o, col)
    return o


def prism(name, profile, depth, m, y0=None, col=None):
    """a shape in the XZ plane (list of (x, z)) extruded along Y"""
    bm = bmesh.new()
    a = y0 if y0 is not None else -depth / 2
    front = [bm.verts.new((x, a, z)) for x, z in profile]
    back = [bm.verts.new((x, a + depth, z)) for x, z in profile]
    bm.faces.new(front)
    bm.faces.new(list(reversed(back)))
    k = len(profile)
    for i in range(k):
        bm.faces.new((front[i], front[(i + 1) % k], back[(i + 1) % k], back[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    o = obj_from_bm(name, bm, m)
    if col is not None:
        solid(o, col)
    return o


def star(name, c, r, m, depth=0.1, rot=(0, 0, 0), col=None, points=5, inner=0.45):
    """a puffy star in the XZ plane, facing -Y"""
    bm = bmesh.new()
    rim_f, rim_b = [], []
    for i in range(points * 2):
        a = math.pi / 2 + math.pi * i / points
        rr = r if i % 2 == 0 else r * inner
        rim_f.append(bm.verts.new((rr * math.cos(a), -depth / 2, rr * math.sin(a))))
        rim_b.append(bm.verts.new((rr * math.cos(a), depth / 2, rr * math.sin(a))))
    cf = bm.verts.new((0, -depth, 0))
    cb = bm.verts.new((0, depth, 0))
    n = len(rim_f)
    for i in range(n):
        bm.faces.new((cf, rim_f[(i + 1) % n], rim_f[i]))
        bm.faces.new((cb, rim_b[i], rim_b[(i + 1) % n]))
        bm.faces.new((rim_f[i], rim_f[(i + 1) % n], rim_b[(i + 1) % n], rim_b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    o = obj_from_bm(name, bm, m)
    o.rotation_euler = rot
    o.location = c
    apply_tf(o)
    if col is not None:
        solid(o, col, var=0.02)
    return o


def stripes(o, a_hex, b_hex, period, axis_fn, var=0.04):
    """two colours in bands by a function of position (a spiral, rings)"""
    a, b = srgb(a_hex), srgb(b_hex)

    def f(p, n):
        t = axis_fn(p) / period
        k = 1 + (fbm(p.x * 6, p.y * 6, p.z * 6) - 0.5) * 2 * var
        c = a if (math.floor(t) % 2 == 0) else b
        return (c[0] * k, c[1] * k, c[2] * k)
    return colorize(o, f)


def snow_cap(name, x0, x1, y0, y1, z, thick, drip=0.1, seed=0):
    """a soft lumpy pillow of snow over a rectangle, drooping over its edges"""
    bm = bmesh.new()
    nx, ny = max(4, int((x1 - x0) / 0.12)), max(3, int((y1 - y0) / 0.12))
    top, bot = [], []
    for j in range(ny + 1):
        rt, rb = [], []
        for i in range(nx + 1):
            u, v = i / nx, j / ny
            x, y = x0 + (x1 - x0) * u, y0 + (y1 - y0) * v
            e = min(u, 1 - u, v, 1 - v) * 2
            dome = math.sqrt(max(0.0, min(1.0, e * 3.0)))
            lump = 0.8 + 0.4 * fbm(x * 3, y * 3, seed, seed)
            rt.append(bm.verts.new((x, y, z + thick * dome * lump)))
            d = 0.0
            if (i == 0 or i == nx or j == 0 or j == ny):
                d = drip * max(0.0, fbm(x * 5, y * 5, 3, seed) - 0.45) * 2.5
            rb.append(bm.verts.new((x, y, z - 0.015 - d)))
        top.append(rt)
        bot.append(rb)
    for j in range(ny):
        for i in range(nx):
            bm.faces.new((top[j][i], top[j][i + 1], top[j + 1][i + 1], top[j + 1][i]))
            bm.faces.new((bot[j][i], bot[j + 1][i], bot[j + 1][i + 1], bot[j][i + 1]))
    for i in range(nx):
        bm.faces.new((bot[0][i], bot[0][i + 1], top[0][i + 1], top[0][i]))
        bm.faces.new((top[ny][i], top[ny][i + 1], bot[ny][i + 1], bot[ny][i]))
    for j in range(ny):
        bm.faces.new((top[j][0], top[j + 1][0], bot[j + 1][0], bot[j][0]))
        bm.faces.new((bot[j][nx], bot[j + 1][nx], top[j + 1][nx], top[j][nx]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    o = obj_from_bm(name, bm, BODY(), True)
    return snowcol(o)


def snowcol(o):
    """snow: white in the open, a cool blue in the creases (by the normal's tilt) and a sparkle of noise"""
    def f(p, n):
        up = max(0.0, n.z)
        k = 0.9 + 0.1 * up + (fbm(p.x * 9, p.y * 9, p.z * 9, 5) - 0.5) * 0.06
        return (0.86 * k, 0.92 * k, 1.0 * k)
    return colorize(o, f)


def icicles(x0, x1, y, z, step=0.2, name="ice"):
    objs = []
    n = max(2, int((x1 - x0) / step))
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n + (h01(i, x0) - 0.5) * 0.06
        L = 0.1 + 0.32 * h01(i, z, 7) ** 2
        objs.append(cyl(name, (x, y, z - L / 2), 0.03 + 0.015 * h01(i, 3), L, GLOSS(), 6, r2=0.003, col=0xD8ECFF))
    return objs


def bulbs_line(p0, p1, sag=0.1, step=0.3, name="bulb", r=0.06):
    objs = []
    L = (Vector(p1) - Vector(p0)).length
    n = max(2, int(L / step))
    wire = []
    for i in range(n + 1):
        t = i / n
        p = Vector(p0).lerp(Vector(p1), t)
        p.z -= sag * math.sin(math.pi * ((t * 6) % 1.0))
        wire.append(tuple(p))
        objs.append(sphere(name, (p.x, p.y, p.z - r * 1.2), r, BULB(i), scale=(1, 1, 1.35), seg=6, rings=4))
    objs.append(tube("wire", wire, 0.01, BODY(), seg=4, col=0x1A2A1A))
    return objs


def bow(c, s=1.0, col=RED, face=-1):
    """a ribbon bow: two loops, a knot and two tails, facing -Y (face=-1) or +Y"""
    x, y, z = c
    objs = []
    for sx in (-1, 1):
        objs.append(torus("loop", (x + sx * 0.085 * s, y, z + 0.01 * s), 0.07 * s, 0.022 * s, GLOSS(), scale=(1.25, 0.45, 0.8), rot=(math.pi / 2, sx * 0.4, 0), seg=14, rseg=6, col=col))
        objs.append(box("tail", (x + sx * 0.05 * s, y, z - 0.11 * s), (0.045 * s, 0.018 * s, 0.17 * s), GLOSS(), rot=(0, sx * 0.35, 0), bevel=0.006 * s, col=col))
    objs.append(sphere("knot", (x, y + face * 0.012 * s, z), 0.035 * s, GLOSS(), scale=(1, 0.7, 1), seg=10, rings=6, col=col))
    return objs


def wreath(c, r=0.3, face=-1):
    x, y, z = c
    objs = [torus("wreath", (x, y, z), r, 0.085, BODY(), rot=(math.pi / 2, 0, 0), seg=22, rseg=8)]
    colorize(objs[0], lambda p, n: tuple(v * (0.75 + 0.5 * fbm(p.x * 20, p.y * 20, p.z * 20, 2)) for v in srgb(GREEN)))
    for k in range(12):
        a = 2 * math.pi * k / 12 + 0.2
        rr = r + (0.05 if k % 2 else -0.04)
        objs.append(sphere("berry", (x + rr * math.cos(a), y + face * 0.07, z + rr * math.sin(a)), 0.035, GLOSS(), seg=8, rings=5, col=RED if k % 3 else 0xFFC830))
    objs += bow((x, y + face * 0.08, z - r + 0.02), 1.2)
    return objs


def export(name):
    """join the parts by material (one draw a material) and write <name>.glb"""
    bpy.ops.object.select_all(action="DESELECT")
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in meshes:
        if "Col" not in o.data.color_attributes:
            solid(o, 0xFFFFFF, var=0.0)
    if len(meshes) > 1:
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    o.name = name
    bpy.ops.object.select_all(action="SELECT")
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
                              export_vertex_color="ACTIVE", export_cameras=False, export_lights=False, export_extras=False)
    tris = sum(len(p.vertices) - 2 for p in o.data.polygons)
    lo = [min(v.co[i] for v in o.data.vertices) for i in range(3)]
    hi = [max(v.co[i] for v in o.data.vertices) for i in range(3)]
    print("wrote", path, "tris", tris, "materials", len(o.data.materials), "x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f" % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))


# ── the snowman: three lumpy balls rolled from the snow, coal eyes, smile and buttons, a carrot nose, a striped knit
# scarf with a tail, a black top hat with a red band and holly, stick arms (one up in a wave, a red mitten on it) ──
def snowman():
    reset()
    balls = [(0.0, 0.43, 0.5), (0.0, 1.06, 0.36), (0.0, 1.52, 0.255)]
    for i, (x, z, r) in enumerate(balls):
        o = sphere("ball%d" % i, (x, 0.0, z), r, BODY(), scale=(1, 1, 0.94), seg=24, rings=14, lump=0.035, lump_scale=2.2, seed=i)
        snowcol(o)
    hz, hr = balls[2][1], balls[2][2]
    # coal eyes, a smile of coal and buttons
    for sx in (-1, 1):
        sphere("eye", (sx * 0.085, -hr * 0.86, hz + 0.06), 0.032, GLOSS(), scale=(1, 0.6, 1.15), seg=10, rings=6, col=COAL)
    for k in range(5):
        a = math.radians(-50 + k * 25)
        sphere("smile", (math.sin(a) * 0.12, -hr * 0.9 + abs(math.sin(a)) * 0.04, hz - 0.08 - math.cos(a) * 0.035 + 0.02), 0.02, GLOSS(), seg=8, rings=5, col=COAL)
    for k in range(3):
        z = 1.2 - k * 0.15
        sphere("btn", (0, -math.sqrt(max(0.0, 0.36 ** 2 - (z - 1.06) ** 2)) - 0.005, z), 0.035, GLOSS(), scale=(1, 0.6, 1), seg=10, rings=6, col=COAL)
    # the carrot nose: a cone pointing out of the face, rings scored round it
    o = cyl("nose", (0, -hr - 0.1, hz), 0.04, 0.24, BODY(), 12, r2=0.006, rot=(math.pi / 2, 0, 0))
    colorize(o, lambda p, n: tuple(v * (0.85 + 0.15 * (math.sin(p.y * 120) * 0.5 + 0.5)) for v in srgb(CARROT)))
    # the scarf: a ring round the neck, red with white stripes, and a tail down the front
    o = torus("scarf", (0, 0, hz - hr * 0.88), 0.2, 0.06, BODY(), scale=(1, 1, 0.8), seg=28, rseg=8)
    stripes(o, RED, WHITE, 0.25, lambda p: (math.atan2(p.y, p.x) + math.pi) / (2 * math.pi) * 8 / 0.25 * 0.25 * 4)
    tail = [(0.12, -0.17, hz - hr * 0.9), (0.15, -0.3, hz - 0.32), (0.17, -0.33, hz - 0.5), (0.2, -0.31, hz - 0.62)]
    o = tube("tail", tail, 0.055, BODY(), seg=8)
    o.scale = (1.4, 0.55, 1)
    apply_tf(o)
    stripes(o, RED, WHITE, 0.07, lambda p: -p.z)
    for k in range(5):
        cyl("fringe", (0.2 + (k - 2) * 0.022, -0.31, hz - 0.68), 0.008, 0.08, BODY(), 4, col=WHITE)
    # the top hat: brim, crown, a red band and a sprig of holly
    cyl("brim", (0, 0, hz + hr * 0.82), 0.25, 0.025, GLOSS(), 28, col=0x18181E)
    cyl("crown", (0, 0, hz + hr * 0.82 + 0.15), 0.155, 0.28, GLOSS(), 24, r2=0.165, col=0x18181E)
    cyl("band", (0, 0, hz + hr * 0.82 + 0.05), 0.162, 0.06, BODY(), 24, col=RED)
    for k, a in enumerate((-0.5, 0.0, 0.5)):
        o = sphere("holly", (-0.1 + a * 0.08, -0.13, hz + hr * 0.82 + 0.06), 0.055, BODY(), scale=(1.6, 0.3, 0.7), rot=(0, a, 0), seg=10, rings=6, col=GREEN)
    for k in range(3):
        sphere("berry", (-0.1 + (k - 1) * 0.025, -0.165, hz + hr * 0.82 + 0.075 + (k % 2) * 0.02), 0.022, GLOSS(), seg=8, rings=5, col=RED)
    # stick arms with forked twigs; the left one raised in a wave with a mitten
    for sx, up in ((-1, 0.75), (1, 0.15)):
        a0 = Vector((sx * 0.3, 0, 1.12))
        d = Vector((sx * 1.0, -0.15, up)).normalized()
        pts = [tuple(a0 + d * t + Vector((0, 0, 0.03 * math.sin(t * 9)))) for t in (0, 0.15, 0.3, 0.45, 0.58)]
        tube("arm", pts, 0.022, BODY(), seg=6, r_end=0.012, col=0x5A3518)
        tip = Vector(pts[-1])
        for f in (-1, 1):
            fd = (d + Vector((0, 0, f * 0.6))).normalized()
            tube("twig", [tuple(tip - d * 0.05), tuple(tip + fd * 0.1)], 0.01, BODY(), seg=5, r_end=0.005, col=0x5A3518)
        if sx < 0:
            sphere("mitten", tuple(tip + d * 0.03), 0.06, BODY(), scale=(0.8, 0.6, 1.1), seg=12, rings=8, col=RED)
            sphere("cuff", tuple(tip - d * 0.03), 0.045, BODY(), scale=(1, 1, 0.6), seg=10, rings=6, col=WHITE)
    # a little drift round the foot
    o = sphere("drift", (0, 0, 0.0), 0.62, BODY(), scale=(1.1, 1.0, 0.18), seg=20, rings=6, lump=0.08, lump_scale=2.5, seed=4)
    snowcol(o)
    export("snowman")


# ── the gingerbread house: baked walls (freckled), gables, a roof thick with icing that drips over the eaves,
# gumdrops along the ridge and the eaves, peppermints, glowing windows framed in piped icing, a chocolate door between
# two candy canes, a gingerbread chimney with a cap of icing ──
def gingerbread():
    reset()
    W, D, H, R = 4.2, 3.4, 2.1, 1.45
    gb = srgb(GINGER)

    def ginger(p, n):
        k = 0.86 + 0.28 * fbm(p.x * 5, p.y * 5, p.z * 5, 1)
        fr = h01(round(p.x * 30), round(p.y * 30), round(p.z * 30))
        if fr > 0.93:
            k *= 0.7
        return (gb[0] * k, gb[1] * k, gb[2] * k)
    # walls and gable ends (one prism along X, the gables at the ends)
    o = prism("walls", [(-D / 2, 0), (D / 2, 0), (D / 2, H), (0, H + R), (-D / 2, H)], W, BODY(), y0=-W / 2)
    o.rotation_euler = (0, 0, math.radians(90))
    apply_tf(o)
    # (the prism's profile is in the XZ plane, extruded along Y; turned, it runs along X with the gables at x = +-W/2)
    o.data.transform(Matrix.Rotation(0, 4, "Z"))
    colorize(o, ginger)
    # a plinth of gingerbread, bevelled
    o = box("plinth", (0, 0, 0.1), (W + 0.25, D + 0.25, 0.22), BODY(), bevel=0.05)
    colorize(o, ginger)
    # the roof: two thick slabs of icing, scalloped drips over the eaves, a ridge roll
    ang = math.atan2(R, D / 2)
    L = math.hypot(D / 2, R) + 0.45
    for side in (-1, 1):
        cx = side * (D / 4 + 0.12)
        slab = box("roof", (0, 0, 0), (W + 0.6, L, 0.2), BODY(), bevel=0.08, seg=3)
        slab.data.transform(Matrix.Rotation(side * ang, 4, "X"))
        slab.data.transform(Matrix.Translation((0, cx, H + R / 2 + 0.06)))
        snowcol(slab)
        colorize(slab, lambda p, n: (0.97, 0.95, 0.93))
        # drips along the eave
        ey = side * (D / 2 + 0.36)
        ez = H - 0.1
        for k in range(20):
            x = -W / 2 - 0.25 + (W + 0.5) * k / 19
            dl = 0.08 + 0.16 * h01(k, side)
            sphere("drip", (x, ey, ez - dl * 0.5), 0.07, BODY(), scale=(1, 1, 1 + dl * 6), seg=8, rings=5, col=ICING)
        # gumdrops along the eave and candies on the slope
        for k in range(9):
            x = -W / 2 + 0.1 + (W - 0.2) * k / 8
            c = [0xE8283A, 0x28B04A, 0xFFC020, 0x3A7AF0, 0xF060B0][k % 5]
            sphere("gum", (x, side * (D / 2 + 0.2), H + 0.22), 0.1, GLOSS(), scale=(1, 1, 0.85), seg=12, rings=8, col=c)
        for k in range(3):
            x = -1.2 + k * 1.2
            t = 0.45
            pz = H + R * t + 0.2
            py = side * (D / 2) * (1 - t)
            o = cyl("mint", (x, py, pz), 0.17, 0.05, GLOSS(), 24, rot=(side * ang, 0, 0))
            colorize(o, lambda p, n, x=x, py=py, pz=pz: srgb(RED) if (math.floor((math.atan2(p.z - pz, p.x - x) + math.pi) / (2 * math.pi) * 8) % 2 == 0 and ((p.x - x) ** 2 + (p.z - pz) ** 2) > 0.002) else srgb(WHITE))
    o = cyl("ridge", (0, 0, H + R + 0.18), 0.14, W + 0.7, BODY(), 14, rot=(0, math.pi / 2, 0), col=ICING)
    for k in range(7):
        x = -W / 2 + W * k / 6
        sphere("rgum", (x, 0, H + R + 0.33), 0.12, GLOSS(), scale=(1, 1, 0.85), seg=12, rings=8, col=[0xE8283A, 0xFFC020, 0x28B04A][k % 3])
    # piped icing: zigzags round the walls under the eaves and along the corners
    for side in (-1, 1):
        pts = [(-W / 2 + W * k / 40, side * (D / 2 + 0.02), H - 0.12 - 0.06 * (k % 2)) for k in range(41)]
        tube("pipe", pts, 0.03, BODY(), seg=6, col=ICING)
        pts = [(-W / 2 + W * k / 40, side * (D / 2 + 0.02), 0.35 + 0.05 * (k % 2)) for k in range(41)]
        tube("pipe", pts, 0.03, BODY(), seg=6, col=ICING)
    for sx in (-1, 1):
        for sy in (-1, 1):
            tube("corner", [(sx * (W / 2 + 0.02), sy * (D / 2 + 0.02), 0.2), (sx * (W / 2 + 0.02), sy * (D / 2 + 0.02), H)], 0.045, BODY(), seg=8, col=ICING)
    # windows: warm glass in an icing frame with a cross, a gumdrop over each (front and back), a round one in each gable
    for side in (-1, 1):
        for x in (-1.3, 1.3):
            fy = side * (D / 2 + 0.03)
            box("glass", (x, fy, 1.15), (0.62, 0.04, 0.7), GLOW())
            for z in (1.15 - 0.37, 1.15 + 0.37):
                tube("wf", [(x - 0.36, fy + side * 0.02, z), (x + 0.36, fy + side * 0.02, z)], 0.04, BODY(), seg=6, col=ICING)
            for xx in (x - 0.33, x + 0.33):
                tube("wf", [(xx, fy + side * 0.02, 1.15 - 0.37), (xx, fy + side * 0.02, 1.15 + 0.37)], 0.04, BODY(), seg=6, col=ICING)
            tube("wx", [(x, fy + side * 0.03, 0.8), (x, fy + side * 0.03, 1.5)], 0.025, BODY(), seg=6, col=ICING)
            tube("wx", [(x - 0.31, fy + side * 0.03, 1.15), (x + 0.31, fy + side * 0.03, 1.15)], 0.025, BODY(), seg=6, col=ICING)
            sphere("wgum", (x, fy + side * 0.05, 1.68), 0.09, GLOSS(), scale=(1, 0.8, 0.8), seg=12, rings=8, col=0x28B04A if x < 0 else 0xE8283A)
    for gx in (-1, 1):
        o = cyl("gwin", (gx * (W / 2 + 0.02), 0, H + 0.55), 0.3, 0.05, GLOW(), 24, rot=(0, math.pi / 2, 0))
        torus("gring", (gx * (W / 2 + 0.05), 0, H + 0.55), 0.31, 0.04, BODY(), rot=(0, math.pi / 2, 0), seg=24, rseg=6, col=ICING)
    # the door: chocolate, arched, framed in icing, a gold knob; candy canes either side
    fy = -(D / 2 + 0.04)
    door_prof = [(-0.42, 0.22), (0.42, 0.22), (0.42, 1.35)] + [(0.42 * math.cos(a), 1.35 + 0.42 * math.sin(a)) for a in [math.pi * k / 10 for k in range(1, 10)]] + [(-0.42, 1.35)]
    o = prism("door", door_prof, 0.08, BODY(), y0=fy - 0.04)
    colorize(o, lambda p, n: tuple(v * (0.85 + 0.3 * fbm(p.x * 8, 0, p.z * 8, 3)) for v in srgb(CHOC)))
    tube("dframe", [(0.46 * math.cos(a), fy - 0.05, (1.35 + 0.46 * math.sin(a)) if a <= math.pi else 0) for a in [0] + [math.pi * k / 12 for k in range(1, 12)] + [math.pi]], 0.045, BODY(), seg=6, col=ICING)
    for sx in (-1, 1):
        tube("dside", [(sx * 0.46, fy - 0.05, 0.22), (sx * 0.46, fy - 0.05, 1.35)], 0.045, BODY(), seg=6, col=ICING)
    sphere("knob", (0.26, fy - 0.1, 0.85), 0.045, GOLD(), seg=10, rings=6)
    for sx in (-1, 1):
        pts = [(sx * 0.72, fy - 0.1, z) for z in (0.0, 0.5, 1.0, 1.5)] + [(sx * (0.72 - 0.12 + 0.12 * math.cos(a)), fy - 0.1, 1.5 + 0.12 * math.sin(a)) for a in [math.pi * k / 6 for k in range(1, 7)]]
        o = tube("cane", pts, 0.045, GLOSS(), seg=10)
        stripes(o, RED, WHITE, 0.07, lambda p: p.z + 0.5 * math.atan2(p.y - fy + 0.1, p.x) / math.pi * 0.07 * 2)
    # the chimney with a cap of icing
    o = box("chim", (1.2, 0.5, H + R * 0.75), (0.5, 0.5, 1.1), BODY(), bevel=0.04)
    colorize(o, ginger)
    o = sphere("chimcap", (1.2, 0.5, H + R * 0.75 + 0.58), 0.33, BODY(), scale=(1, 1, 0.35), seg=16, rings=8, lump=0.06, seed=2)
    snowcol(o)
    # a drift of snow round the foot
    o = box("drift", (0, 0, 0.02), (W + 0.9, D + 0.9, 0.16), BODY(), bevel=0.07)
    snowcol(o)
    export("gingerbread")


# ── the log cabin: round logs crossing at the corners, a red roof under a deep blanket of snow with icicles, a stone
# chimney, warm windows with green shutters, a red door with a wreath, coloured lights along the front eave ──
def cabin():
    reset()
    W, D, RL, NR = 5.0, 3.8, 0.15, 8
    WH = NR * 2 * RL * 0.95
    lc = srgb(LOG)

    def logcol(p, n):
        k = 0.8 + 0.4 * fbm(p.x * 2.5, p.y * 2.5, p.z * 14, 2)
        return (lc[0] * k, lc[1] * k, lc[2] * k)
    for i in range(NR):
        z = RL + i * 2 * RL * 0.95
        off = RL if i % 2 else 0
        for sy in (-1, 1):
            o = cyl("logx", (0, sy * D / 2, z + off * 0), RL, W + 0.6, BODY(), 12, rot=(0, math.pi / 2, 0))
            colorize(o, logcol)
        for sx in (-1, 1):
            o = cyl("logy", (sx * W / 2, 0, z + RL * 0.95), RL, D + 0.6, BODY(), 12, rot=(math.pi / 2, 0, 0))
            colorize(o, logcol)
    # log ends: lighter rings
    for i in range(NR):
        z = RL + i * 2 * RL * 0.95
        for sx in (-1, 1):
            for sy in (-1, 1):
                cyl("endx", (sx * (W / 2 + 0.3), sy * D / 2, z), RL * 0.92, 0.02, BODY(), 12, rot=(0, math.pi / 2, 0), col=LOGEND)
                cyl("endy", (sx * W / 2, sy * (D / 2 + 0.3), z + RL * 0.95), RL * 0.92, 0.02, BODY(), 12, rot=(math.pi / 2, 0, 0), col=LOGEND)
    # gables: log-coloured triangles
    RISE = 1.5
    for sx in (-1, 1):
        o = prism("gable", [(-D / 2, 0), (D / 2, 0), (0, RISE)], 0.3, BODY(), y0=-0.15)
        o.data.transform(Matrix.Rotation(math.pi / 2, 4, "Z"))
        o.data.transform(Matrix.Translation((sx * W / 2, 0, WH)))
        colorize(o, logcol)
    # roof: red boards, then a deep pillow of snow on each slope with icicles under the eaves
    ang = math.atan2(RISE, D / 2)
    L = math.hypot(D / 2, RISE) + 0.55
    for side in (-1, 1):
        cy = side * (D / 4 + 0.14)
        o = box("roof", (0, 0, 0), (W + 1.0, L, 0.12), BODY(), bevel=0.03)
        o.data.transform(Matrix.Rotation(side * ang, 4, "X"))
        o.data.transform(Matrix.Translation((0, cy, WH + RISE / 2 + 0.04)))
        colorize(o, lambda p, n: tuple(v * (0.85 + 0.2 * (math.floor(p.x * 3.3) % 2)) for v in srgb(ROOF)))
        sn = snow_cap("snow", -W / 2 - 0.55, W / 2 + 0.55, -L / 2 - 0.02, L / 2 + 0.06, 0.05, 0.28, drip=0.16, seed=side + 3)
        sn.data.transform(Matrix.Rotation(side * ang, 4, "X"))
        sn.data.transform(Matrix.Translation((0, cy, WH + RISE / 2 + 0.04)))
        snowcol(sn)
        icicles(-W / 2 - 0.4, W / 2 + 0.4, side * (D / 2 + 0.62), WH - 0.32, 0.22)
    # chimney: stones
    for k in range(10):
        z = 0.2 + k * 0.42
        for j in range(2):
            o = box("stone", (-W / 2 - 0.35, -0.3 + j * 0.42, z), (0.5, 0.4, 0.38), BODY(), bevel=0.06)
            solid(o, STONE, var=0.15, scale=3, seed=k * 2 + j)
    o = sphere("chimsnow", (-W / 2 - 0.35, -0.1, 0.2 + 10 * 0.42), 0.42, BODY(), scale=(0.9, 1.3, 0.35), seg=14, rings=8, lump=0.08)
    snowcol(o)
    # windows and the door on the front (-Y)
    fy = -D / 2 - RL - 0.02
    for x in (-1.45, 1.45):
        box("wframe", (x, fy, 1.25), (1.0, 0.1, 1.0), BODY(), bevel=0.02, col=WHITE)
        box("glass", (x, fy - 0.04, 1.25), (0.82, 0.04, 0.82), GLOW())
        box("mx", (x, fy - 0.07, 1.25), (0.05, 0.03, 0.82), BODY(), col=WHITE)
        box("my", (x, fy - 0.07, 1.25), (0.82, 0.03, 0.05), BODY(), col=WHITE)
        for sx in (-1, 1):
            box("shutter", (x + sx * 0.66, fy - 0.02, 1.25), (0.3, 0.05, 0.98), BODY(), bevel=0.015, col=0x1E6A44)
        sn = snow_cap("sill", x - 0.6, x + 0.6, fy - 0.2, fy + 0.05, 0.7, 0.08, drip=0.05, seed=int(x * 10))
        box("box", (x, fy - 0.1, 0.62), (1.1, 0.22, 0.16), BODY(), col=WOOD)
        for k in range(5):
            sphere("holly", (x - 0.4 + k * 0.2, fy - 0.15, 0.76), 0.08, BODY(), seg=8, rings=6, col=GREEN)
            sphere("hb", (x - 0.36 + k * 0.2, fy - 0.22, 0.8), 0.03, GLOSS(), seg=6, rings=4, col=RED)
    box("doorframe", (0, fy, 1.05), (1.15, 0.1, 2.1), BODY(), bevel=0.02, col=WHITE)
    o = box("door", (0, fy - 0.05, 1.0), (0.95, 0.08, 1.95), BODY(), bevel=0.02)
    colorize(o, lambda p, n: tuple(v * (0.85 + 0.15 * (math.floor(p.x * 10) % 2)) for v in srgb(0xB01820)))
    sphere("knob", (0.33, fy - 0.11, 1.0), 0.04, GOLD(), seg=8, rings=6)
    wreath((0, fy - 0.1, 1.5), 0.27)
    # a step and a lantern by the door
    box("step", (0, fy - 0.35, 0.08), (1.4, 0.6, 0.16), BODY(), bevel=0.03, col=STONE)
    # coloured lights along the front eave
    bulbs_line((-W / 2 - 0.4, -D / 2 - 0.66, WH - 0.12), (W / 2 + 0.4, -D / 2 - 0.66, WH - 0.12), sag=0.1, step=0.3, r=0.055)
    # drift round the foot
    o = box("drift", (0, 0, 0.0), (W + 1.4, D + 1.4, 0.2), BODY(), bevel=0.09)
    snowcol(o)
    export("cabin")


# ── an arch of lights over the lane: candy-striped posts 20 m apart (the game stretches it across), a fat evergreen
# garland arching between them hung with coloured bulbs and glass baubles, a gold star at the top, red bows and gold
# finials on the posts ──
def garland(pts, r, name="garland", tufts=True):
    o = tube(name, pts, r, BODY(), seg=8)
    colorize(o, lambda p, n: tuple(v * (0.65 + 0.7 * fbm(p.x * 9, p.y * 9, p.z * 9, 4)) for v in srgb(GREEN)))
    if tufts:
        for i in range(0, len(pts) - 1):
            a, b = Vector(pts[i]), Vector(pts[i + 1])
            for k in range(1):
                t = (k + h01(i, k)) / 1
                p = a.lerp(b, t)
                off = Vector(((h01(i, k, 1) - 0.5), (h01(i, k, 2) - 0.5), (h01(i, k, 3) - 0.5))) * r * 1.2
                o2 = sphere("tuft", tuple(p + off), r * 0.85, BODY(), scale=(1.2, 1.0, 0.8), seg=6, rings=4)
                colorize(o2, lambda pp, n: tuple(v * (0.6 + 0.6 * fbm(pp.x * 11, pp.y * 11, pp.z * 11, 6)) for v in srgb(0x2A8A46)))


def arch_lights():
    reset()
    HP = 4.4
    for sx in (-1, 1):
        o = cyl("post", (sx * 10, 0, HP / 2 - 0.2), 0.16, HP + 0.4, GLOSS(), 20)
        stripes(o, RED, WHITE, 0.16, lambda p: p.z + math.atan2(p.y, p.x - sx * 10) / (2 * math.pi) * 0.64)
        sphere("finial", (sx * 10, 0, HP + 0.12), 0.2, GOLD(), seg=16, rings=10)
        cyl("collar", (sx * 10, 0, HP - 0.05), 0.2, 0.1, GOLD(), 16)
        bow((sx * 10, -0.17, HP - 0.5), 2.2)
        # a little snow on the finial
        o = sphere("cap", (sx * 10, 0, HP + 0.26), 0.13, BODY(), scale=(1, 1, 0.45), seg=12, rings=6, lump=0.1)
        snowcol(o)
    # the arch: a curve from post top to post top, up to 6.4 m in the middle
    pts = []
    N = 30
    for i in range(N + 1):
        t = i / N
        x = -10 + 20 * t
        z = HP - 0.1 + 2.1 * math.sin(math.pi * t) ** 0.8
        pts.append((x, 0, z))
    garland(pts, 0.2)
    # bulbs and baubles hung along it
    for i in range(1, N):
        x, y, z = pts[i]
        sphere("bulb", (x, -0.16, z - 0.16), 0.08, BULB(i), scale=(1, 1, 1.35), seg=6, rings=4)
        if i % 2:
            sphere("bulb", (x + 0.25, 0.16, z - 0.14), 0.08, BULB(i + 2), scale=(1, 1, 1.35), seg=6, rings=4)
        if i % 3 == 0:
            L = 0.25 + 0.2 * h01(i)
            cyl("string", (x, -0.05, z - 0.2 - L / 2), 0.006, L, BODY(), 4, col=0xE0C060)
            sphere("bauble", (x, -0.05, z - 0.3 - L), 0.13, GLOSS(), seg=10, rings=6, col=[RED, 0xFFC020, 0x2860E0, 0xC0C8D8][i // 3 % 4])
    # the star at the top, a bow under it
    zt = pts[N // 2][2]
    star("star", (0, -0.05, zt + 0.55), 0.55, GOLD(), depth=0.14)
    bow((0, -0.25, zt - 0.05), 2.4)
    export("arch_lights")


# ── a lantern arch: two posts of dark timber with snow caps and wreaths, a rope swagging between them hung with round
# paper lanterns glowing pink, gold and peach, and little warm bulbs along the rope ──
def arch_lanterns():
    reset()
    HP = 4.6
    for sx in (-1, 1):
        o = box("post", (sx * 10, 0, HP / 2 - 0.2), (0.32, 0.32, HP + 0.4), BODY(), bevel=0.04)
        colorize(o, lambda p, n: tuple(v * (0.75 + 0.5 * fbm(p.x * 3, p.y * 3, p.z * 12, 8)) for v in srgb(0x5A3418)))
        box("cap", (sx * 10, 0, HP + 0.05), (0.46, 0.46, 0.12), BODY(), bevel=0.03, col=0x3A2210)
        o = sphere("capsnow", (sx * 10, 0, HP + 0.14), 0.3, BODY(), scale=(1, 1, 0.4), seg=14, rings=7, lump=0.12)
        snowcol(o)
        wreath((sx * 10, -0.2, HP - 0.9), 0.3)
        box("arm", (sx * 9.65, 0, HP - 0.2), (0.75, 0.12, 0.12), BODY(), bevel=0.02, col=0x3A2210)
    # the rope (two swags, a lantern hanging from every point between)
    pts = []
    N = 44
    for i in range(N + 1):
        t = i / N
        pts.append((-9.3 + 18.6 * t, 0, HP - 0.25 - 1.0 * math.sin(math.pi * t)))
    tube("rope", pts, 0.025, BODY(), seg=6, col=0xC8A070)
    for i in range(1, N):
        x, y, z = pts[i]
        if i % 4 == 2:
            L = 0.18 + 0.35 * h01(i, 5)
            cyl("cord", (x, 0, z - L / 2), 0.008, L, BODY(), 4, col=0x2A1A10)
            cz = z - L - 0.3
            o = lathe("lantern", [(0.0, -0.28), (0.12, -0.27), (0.24, -0.18), (0.3, 0.0), (0.24, 0.18), (0.12, 0.27), (0.0, 0.28)], PAPER(i // 4), seg=14, c=(x, 0, cz))
            colorize(o, lambda p, n, cz=cz: tuple([0.7 + 0.3 * abs(math.cos(math.atan2(p.y, p.x - x) * 6))] * 3))
            for zz in (-0.27, 0.27):
                cyl("rim", (x, 0, cz + zz), 0.13, 0.05, BODY(), 14, col=0x1A1A1A)
            cyl("tassel", (x, 0, cz - 0.42), 0.03, 0.18, BODY(), 6, r2=0.01, col=RED)
        else:
            sphere("bulb", (x, 0, z - 0.07), 0.05, GLOW(), scale=(1, 1, 1.3), seg=6, rings=4)
    export("arch_lanterns")


# ── the lamp post: a fluted dark green iron post on a plinth, a scrolled arm, a four-paned lantern glowing warm under a
# snowy roof, a red bow with long tails and a sprig of holly, a ring at the top for the strings of lights ──
def lantern():
    reset()
    lathe("base", [(0.0, -0.35), (0.17, -0.35), (0.17, 0.05), (0.14, 0.1), (0.14, 0.18), (0.09, 0.26), (0.0, 0.26)], BODY(), seg=16, col=IRON)
    o = lathe("post", [(0.0, 0.2), (0.06, 0.2), (0.055, 2.05), (0.075, 2.08), (0.075, 2.12), (0.0, 2.13)], BODY(), seg=16)
    colorize(o, lambda p, n: tuple(v * (0.8 + 0.25 * (math.cos(math.atan2(p.y, p.x) * 8) * 0.5 + 0.5)) for v in srgb(IRON)))
    # the lantern on top
    lathe("lbase", [(0.0, 2.1), (0.15, 2.12), (0.15, 2.18), (0.0, 2.19)], BODY(), seg=4, col=IRON)
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2
        cyl("bar", (0.13 * math.cos(a), 0.13 * math.sin(a), 2.38), 0.015, 0.42, BODY(), 6, col=IRON)
    cyl("glass", (0, 0, 2.38), 0.125, 0.38, GLOW(), 4, rot=(0, 0, math.pi / 4), smooth=False)
    cyl("flame", (0, 0, 2.36), 0.03, 0.08, GLOW(), 8)
    lathe("roof", [(0.0, 2.58), (0.2, 2.58), (0.2, 2.61), (0.06, 2.74), (0.03, 2.8), (0.0, 2.8)], BODY(), seg=4, col=IRON)
    o = sphere("snow", (0, 0, 2.66), 0.16, BODY(), scale=(1.15, 1.15, 0.45), seg=12, rings=6, lump=0.12)
    snowcol(o)
    torus("ring", (0, 0, 2.86), 0.05, 0.012, BODY(), rot=(math.pi / 2, 0, 0), seg=12, rseg=5, col=IRON)
    # scrolls under the lantern
    for sx in (-1, 1):
        pts = [(sx * (0.05 + 0.1 * t), 0, 1.92 + 0.18 * t + 0.05 * math.sin(t * math.pi * 2.2)) for t in [k / 8 for k in range(9)]]
        tube("scroll", pts, 0.014, BODY(), seg=5, col=IRON)
    # the bow and a sprig of holly
    bow((0, -0.07, 1.65), 1.7)
    for k, a in enumerate((-0.6, 0.0, 0.6)):
        sphere("holly", (0.07 * math.sin(a), -0.09, 1.78 + 0.03 * k), 0.055, BODY(), scale=(1.5, 0.3, 0.6), rot=(0, a, 0), seg=8, rings=5, col=GREEN)
    export("lantern")


# ── the trophy: a gold cup with handles and a star on a lid, a red ribbon round its stem, on a two-step wooden base
# with a gold plaque ──
def trophy():
    reset()
    box("base1", (0, 0, 0.07), (0.46, 0.46, 0.14), BODY(), bevel=0.02, col=0x4A2412)
    box("base2", (0, 0, 0.2), (0.34, 0.34, 0.12), BODY(), bevel=0.02, col=0x5A2E16)
    box("plaque", (0, -0.235, 0.075), (0.26, 0.01, 0.08), GOLD())
    lathe("cup", [(0.0, 0.26), (0.13, 0.27), (0.1, 0.31), (0.045, 0.36), (0.04, 0.48), (0.09, 0.52), (0.17, 0.58), (0.23, 0.72), (0.25, 0.86), (0.27, 0.88), (0.24, 0.885), (0.21, 0.86), (0.0, 0.82)], GOLD(), seg=36)
    for sx in (-1, 1):
        pts = [(sx * (0.21 + 0.13 * math.sin(t * math.pi)), 0, 0.82 - 0.24 * t) for t in [k / 10 for k in range(11)]]
        tube("handle", pts, 0.025, GOLD(), seg=8)
    lathe("lid", [(0.0, 0.88), (0.2, 0.885), (0.12, 0.95), (0.03, 0.98), (0.0, 0.99)], GOLD(), seg=28)
    star("star", (0, 0, 1.16), 0.17, GOLD(), depth=0.06)
    torus("ribbon", (0, 0, 0.43), 0.048, 0.022, GLOSS(), seg=16, rseg=6, col=RED)
    bow((0, -0.06, 0.43), 1.0)
    export("trophy")


# ── the saucer: a round plastic dish with a rolled rim and a raised middle ring, two rope-and-grip handles (sized for a
# kid four heads tall sitting knees up) ──
def saucer():
    reset()
    R = 0.5
    prof = [(0.0, 0.035), (0.18, 0.04), (0.34, 0.056), (0.43, 0.085), (0.48, 0.115), (0.505, 0.14), (0.5, 0.158), (0.485, 0.152), (0.468, 0.128), (0.42, 0.093), (0.3, 0.066), (0.12, 0.055), (0.0, 0.053)]
    lathe("dish", list(reversed(prof)), PAINT(), seg=48)
    # a white rim stripe and the base's skid ring
    torus("rim", (0, 0, 0.148), 0.496, 0.012, GLOSS(), seg=48, rseg=6, col=WHITE)
    torus("skid", (0, 0, 0.048), 0.3, 0.008, GLOSS(), seg=40, rseg=5, col=WHITE)
    for sx in (-1, 1):
        pts = [(sx * math.cos(a) * (R + 0.015), math.sin(a) * (R + 0.015), 0.15 + math.sin((a + 0.3) / 0.6 * math.pi) * 0.055) for a in [(k / 12 - 0.5) * 0.6 for k in range(13)]]
        tube("handle", pts, 0.016, BODY(), seg=8, col=0x202028)
    export("sled_saucer")


# ── the snow tube: a plump inflated ring (the racer's colour) with a white racing stripe round its top, a canvas floor,
# two handles and a valve ──
def tube_sled():
    reset()
    R, r = 0.44, 0.19
    bm_o = torus("ring", (0, 0, r * 0.95), R, r, PAINT(), scale=(1, 1, 0.92), seg=48, rseg=20)
    torus("stripe", (0, 0, r * 0.95 + r * 0.92 * 0.72), R, r * 0.71, GLOSS(), scale=(1, 1, 0.92), seg=48, rseg=12, col=WHITE).scale = (1, 1, 1)
    lathe("floor", [(0.0, 0.05), (R * 0.72, 0.06), (R - r * 0.4, 0.11)], BODY(), seg=32, col=0x404858)
    for sx in (-1, 1):
        pts = [(sx * math.cos(a) * R, math.sin(a) * R, r * 1.9 + 0.03 + math.sin((a + 0.25) / 0.5 * math.pi) * 0.065) for a in [(k / 10 - 0.5) * 0.5 for k in range(11)]]
        tube("handle", pts, 0.018, BODY(), seg=8, col=0x202028)
    cyl("valve", (0, R + r * 0.6, r * 1.5), 0.02, 0.05, BODY(), 8, rot=(-0.8, 0, 0), col=0x202028)
    export("sled_tube")


BUILDERS = {
    "snowman": snowman, "gingerbread": gingerbread, "cabin": cabin, "arch_lights": arch_lights,
    "arch_lanterns": arch_lanterns, "lantern": lantern, "trophy": trophy, "sled_saucer": saucer, "sled_tube": tube_sled,
}
for name, fn in BUILDERS.items():
    if ONLY and name not in ONLY:
        continue
    fn()
print("props done")
