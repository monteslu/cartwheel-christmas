# Tinsel Tracks' Blender-built models, exported one .glb each into games/train/assets/models:
#
#   games/train/tools/make-models.sh [name ...]
#   (flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#      --python /abs/games/train/tools/blender/train.py -- /abs/games/train/assets/models [name ...])
#
# The little Christmas steam engine and its tender, the toy wagons (presents, a teddy bear, a rocking horse, a
# Christmas tree, candy), the caboose, the stations, the North Pole station, the trestle bridge, the tunnel portal,
# the switch stand, the crate of track and the buffer stop. Blender's scripting language is only how Blender is
# driven headless; nothing in the game runs it. The modelling helpers (noise, vertex colour, the shapes, the bow, the
# wreath, the garland, export) come from games/sledrace/tools/blender/props.py (same repository, MIT).
#
# Units are metres. Blender's -Y is a model's front (glTF +Z), Z is up, and a rolling stock model stands with its
# wheels on the rail tops at Z = 0, centred on the track. Wheels are separate nodes named wheel* with their origin on
# the axle (the game turns them about glTF X); the engine's coupling rods are nodes named rod* with their origin at
# their middle (the game moves them round the crank).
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




def IRON():
    return mat("Iron", srgb(0x2A2A30), 0.45, 0.75)


def STEEL():
    return mat("Steel", srgb(0xB8BCC4), 0.3, 1.0)


def ENAMEL():
    return mat("Enamel", (1, 1, 1), 0.28)


def WARM():
    return mat("Warm", srgb(0xFFE2A8), 0.5, 0, srgb(0xFFC070), 2.6)


LOCO_RED = 0xB3121E
LOCO_GREEN = 0x0E5A34
BLACK = 0x18181C
CREAM = 0xF3E6C8
BROWN = 0x7A4A26
PINE = 0x2E7D4A


def export_parts(name, groups):
    """groups: [(node name, [objects], pivot or None)]: each group joined into one node, its origin at the pivot"""
    out = []
    for gname, objs, pivot in groups:
        objs = [o for o in objs if o is not None]
        if not objs:
            continue
        for o in objs:
            if "Col" not in o.data.color_attributes:
                solid(o, 0xFFFFFF, var=0.0)
        bpy.ops.object.select_all(action="DESELECT")
        for o in objs:
            o.select_set(True)
        bpy.context.view_layer.objects.active = objs[0]
        if len(objs) > 1:
            bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active
        o.name = gname
        o.data.name = gname
        if pivot is not None:
            o.data.transform(Matrix.Translation(-Vector(pivot)))
            o.location = pivot
        out.append(o)
    # anything not in a group is a mistake: fail loudly
    stray = [o.name for o in bpy.context.scene.objects if o.type == "MESH" and o not in out]
    if stray:
        raise RuntimeError("%s: parts in no group: %s" % (name, stray[:8]))
    bpy.ops.object.select_all(action="SELECT")
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=False, export_yup=True,
                              export_vertex_color="ACTIVE", export_cameras=False, export_lights=False, export_extras=False)
    tris = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in out)
    lo = [min((o.matrix_world @ v.co)[i] for o in out for v in o.data.vertices) for i in range(3)]
    hi = [max((o.matrix_world @ v.co)[i] for o in out for v in o.data.vertices) for i in range(3)]
    print("wrote", path, "nodes", len(out), "tris", tris, "x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f" % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]))


def scene_meshes():
    return [o for o in bpy.context.scene.objects if o.type == "MESH"]


def collect(fn):
    """run fn() and return the mesh objects it made"""
    before = set(scene_meshes())
    fn()
    return [o for o in scene_meshes() if o not in before]


def wheel(name, c, r, width=0.1, spokes=10, rim=RED, counter=True, side=1):
    """a spoked driving wheel in the YZ plane at c: an iron tyre with its flange inboard, a painted rim, spokes, a hub
    and a crescent counterweight; returns the parts"""
    x, y, z = c
    parts = []
    parts.append(torus("tyre", (x, y, z), r * 0.93, r * 0.07, IRON(), rot=(0, math.pi / 2, 0), seg=32, rseg=6, scale=(1, 1, width / (r * 0.14)), col=0x3A3A40))
    parts.append(torus("flange", (x - side * width * 0.55, y, z), r * 0.98, r * 0.07, IRON(), rot=(0, math.pi / 2, 0), seg=32, rseg=6, scale=(1, 1, 0.35), col=0x303036))
    # the tyre's bright running face
    parts.append(torus("tread", (x, y, z), r * 0.985, 0.012, STEEL(), rot=(0, math.pi / 2, 0), seg=28, rseg=4, scale=(1, 1, width * 0.5 / 0.012)))
    parts.append(torus("rim", (x + side * 0.01, y, z), r * 0.84, r * 0.07, GLOSS(), rot=(0, math.pi / 2, 0), seg=28, rseg=6, col=rim))
    for k in range(spokes):
        a = 2 * math.pi * k / spokes
        parts.append(box("spoke", (x + side * 0.01, y + math.cos(a) * r * 0.47, z + math.sin(a) * r * 0.47), (width * 0.45, r * 0.07, r * 0.8), GLOSS(), rot=(a - math.pi / 2, 0, 0), bevel=0.006, col=rim))
    parts.append(cyl("hub", (x + side * 0.02, y, z), r * 0.2, width * 1.1, GOLD(), 16, rot=(0, math.pi / 2, 0)))
    if counter:
        o = torus("weight", (0, 0, 0), r * 0.6, r * 0.16, GLOSS(), seg=16, rseg=6, arc=0.3, scale=(1, 1, 1.6))
        o.rotation_euler = (0, math.pi / 2, 0)
        apply_tf(o)
        o.rotation_euler = (math.pi * 0.85, 0, 0)
        apply_tf(o)
        o.location = (x + side * 0.015, y, z)
        apply_tf(o)
        solid(o, rim)
        parts.append(o)
    return parts


def small_wheel(c, r, side=1, col=0x3A3A40):
    x, y, z = c
    parts = [cyl("tyre", (x, y, z), r, 0.08, IRON(), 20, rot=(0, math.pi / 2, 0), col=col),
             cyl("flange", (x - side * 0.05, y, z), r * 1.1, 0.02, IRON(), 20, rot=(0, math.pi / 2, 0), col=0x2A2A30),
             cyl("disc", (x + side * 0.03, y, z), r * 0.75, 0.04, GLOSS(), 20, rot=(0, math.pi / 2, 0), col=LOCO_RED),
             cyl("hub", (x + side * 0.05, y, z), r * 0.22, 0.06, GOLD(), 12, rot=(0, math.pi / 2, 0))]
    for k in range(6):
        a = 2 * math.pi * k / 6
        parts.append(sphere("bolt", (x + side * 0.055, y + math.cos(a) * r * 0.5, z + math.sin(a) * r * 0.5), 0.015, GOLD(), seg=6, rings=4))
    return parts


def axle_pair(y, r, gauge=0.5, name="wheel"):
    """two small wheels on an axle at y (one node), returns [(node, parts, pivot)]"""
    parts = small_wheel((gauge, y, r), r, 1) + small_wheel((-gauge, y, r), r, -1)
    parts.append(cyl("axle", (0, y, r), 0.035, gauge * 2, IRON(), 8, rot=(0, math.pi / 2, 0)))
    return (name, parts, (0, y, r))


def coupler(y, z=0.42, face=1):
    """a buffer beam's link: a hook and a chain"""
    return [box("draw", (0, y + face * 0.12, z), (0.12, 0.25, 0.08), IRON(), bevel=0.02, col=0x2A2A30),
            torus("link", (0, y + face * 0.27, z), 0.05, 0.015, IRON(), rot=(0, math.pi / 2, 0), seg=10, rseg=5, col=0x2A2A30)]


def bogie_frame(y0, y1, z=0.32, gauge=0.5):
    out = []
    for sx in (-1, 1):
        out.append(box("side", (sx * (gauge + 0.1), (y0 + y1) / 2, z), (0.05, abs(y1 - y0) + 0.3, 0.12), IRON(), bevel=0.015, col=0x26262C))
        for yy in (y0, y1):
            out.append(box("box", (sx * (gauge + 0.12), yy, z - 0.03), (0.08, 0.14, 0.12), IRON(), bevel=0.02, col=0x2E2E34))
    return out


def snow_on(x0, x1, y0, y1, z, thick=0.06, seed=0):
    return snow_cap("snow", x0, x1, y0, y1, z, thick, drip=0.05, seed=seed)


# ── the engine: a little 0-6-0 tank-and-tender Christmas engine. Red frame and cab, green boiler with gold bands, a
# black smokebox with a wreath on its door, a flared chimney with a gold crown, a gold steam dome and bell, a lamp, a
# cowcatcher, snow on the cab roof, and three spoked drivers a side joined by coupling rods ──
def engine():
    reset()
    body = []
    G = 0.5  # half gauge
    # frame and footplate
    body.append(box("frame", (0, -0.15, 0.5), (1.0, 3.5, 0.2), GLOSS(), bevel=0.03, col=LOCO_RED))
    body.append(box("plate", (0, -0.15, 0.66), (1.5, 3.3, 0.06), GLOSS(), bevel=0.02, col=BLACK))
    for sx in (-1, 1):
        body.append(box("edge", (sx * 0.75, -0.15, 0.66), (0.03, 3.3, 0.08), GOLD(), bevel=0.01))
        # valances between the wheels, red with a gold line
        body.append(box("valance", (sx * 0.72, -0.15, 0.56), (0.04, 3.3, 0.16), GLOSS(), bevel=0.01, col=LOCO_RED))
    # buffer beam, buffers, the coupler and the cowcatcher
    body.append(box("beam", (0, -1.92, 0.56), (1.5, 0.14, 0.32), GLOSS(), bevel=0.03, col=LOCO_RED))
    for sx in (-1, 1):
        body.append(cyl("buffer", (sx * 0.52, -2.06, 0.6), 0.06, 0.18, IRON(), 12, rot=(math.pi / 2, 0, 0), col=0x2A2A30))
        body.append(cyl("bufferhead", (sx * 0.52, -2.16, 0.6), 0.1, 0.03, STEEL(), 16, rot=(math.pi / 2, 0, 0)))
    for k in range(9):
        x = -0.6 + k * 0.15
        top, bot = (x * 0.95, -2.0, 0.44), (x * 0.6, -2.42, 0.06)
        body.append(tube("catcher", [top, bot], 0.025, GLOSS(), seg=6, col=LOCO_RED if k % 2 else 0xE8C040))
    body.append(tube("catchrail", [(-0.62, -2.02, 0.44), (0.62, -2.02, 0.44)], 0.03, GOLD(), seg=8))
    body.append(tube("catchfoot", [(-0.38, -2.42, 0.07), (0.38, -2.42, 0.07)], 0.03, IRON(), seg=6, col=0x2A2A30))
    # smokebox, its door, the wreath on it
    body.append(cyl("smokebox", (0, -1.62, 1.28), 0.6, 0.5, GLOSS(), 32, rot=(math.pi / 2, 0, 0), col=BLACK))
    body.append(box("saddle", (0, -1.62, 0.85), (0.9, 0.48, 0.32), GLOSS(), bevel=0.03, col=BLACK))
    body.append(cyl("door", (0, -1.89, 1.28), 0.52, 0.06, GLOSS(), 32, rot=(math.pi / 2, 0, 0), col=0x222228))
    body.append(torus("doorring", (0, -1.9, 1.28), 0.52, 0.03, GOLD(), rot=(math.pi / 2, 0, 0), seg=32, rseg=6))
    body += wreath((0, -1.97, 1.3), r=0.27)
    # boiler, gold bands, handrails
    body.append(cyl("boiler", (0, -0.55, 1.28), 0.55, 1.7, GLOSS(), 32, rot=(math.pi / 2, 0, 0), col=LOCO_GREEN))
    for y in (-1.3, -0.55, 0.2):
        body.append(torus("band", (0, y, 1.28), 0.56, 0.022, GOLD(), rot=(math.pi / 2, 0, 0), seg=32, rseg=5))
    for sx in (-1, 1):
        body.append(tube("handrail", [(sx * 0.62, -1.55, 1.42), (sx * 0.62, 0.28, 1.42)], 0.015, GOLD(), seg=6))
    # chimney with a flared gold crown
    body.append(lathe("chimney", [(0.0, 0.0), (0.2, 0.0), (0.18, 0.15), (0.16, 0.45), (0.19, 0.58), (0.26, 0.66), (0.27, 0.72), (0.2, 0.72), (0.15, 0.6), (0.0, 0.6)], GLOSS(), seg=28, c=(0, -1.62, 1.72), col=BLACK))
    body.append(torus("crown", (0, -1.62, 2.43), 0.26, 0.03, GOLD(), seg=28, rseg=6))
    # steam dome, sand dome (a bell on top), whistle
    body.append(lathe("dome", [(0.0, 0.42), (0.12, 0.4), (0.2, 0.32), (0.24, 0.18), (0.28, 0.02), (0.36, -0.06), (0.0, -0.06)], GOLD(), seg=28, c=(0, -0.75, 1.78)))
    body.append(lathe("sand", [(0.0, 0.26), (0.14, 0.24), (0.2, 0.12), (0.26, 0.0), (0.32, -0.06), (0.0, -0.06)], GLOSS(), seg=24, c=(0, 0.0, 1.78), col=LOCO_RED))
    body.append(lathe("bell", [(0.0, 0.3), (0.04, 0.3), (0.06, 0.24), (0.08, 0.12), (0.13, 0.02), (0.0, 0.02)], GOLD(), seg=20, c=(0, 0.0, 2.04)))
    body.append(cyl("bellpost", (0, 0.0, 2.08), 0.015, 0.12, IRON(), 6))
    body.append(lathe("whistle", [(0.0, 0.22), (0.035, 0.22), (0.035, 0.05), (0.02, 0.0), (0.0, 0.0)], GOLD(), seg=12, c=(0.2, 0.52, 2.2)))
    # the lamp on the smokebox top, lit
    body.append(box("lampbox", (0, -1.9, 1.98), (0.3, 0.26, 0.26), GLOSS(), bevel=0.03, col=BLACK))
    body.append(cyl("lampglass", (0, -2.03, 1.98), 0.1, 0.02, WARM(), 20, rot=(math.pi / 2, 0, 0)))
    body.append(torus("lampring", (0, -2.04, 1.98), 0.1, 0.018, GOLD(), rot=(math.pi / 2, 0, 0), seg=20, rseg=5))
    body.append(cyl("lamptop", (0, -1.9, 2.14), 0.05, 0.08, GOLD(), 10))
    # cylinders over the front wheels
    for sx in (-1, 1):
        body.append(cyl("cyl", (sx * 0.7, -1.25, 0.66), 0.17, 0.62, GLOSS(), 20, rot=(math.pi / 2, 0, 0), col=LOCO_RED))
        for y in (-1.56, -0.94):
            body.append(torus("cylring", (sx * 0.7, y, 0.66), 0.17, 0.02, GOLD(), rot=(math.pi / 2, 0, 0), seg=20, rseg=4))
        body.append(tube("pipe", [(sx * 0.55, -1.45, 0.95), (sx * 0.66, -1.4, 0.8)], 0.05, GLOSS(), seg=8, col=BLACK))
    # the cab: red walls with windows, a gold lining, an arched roof under a cushion of snow, a warm light inside
    cy0, cy1, cz0, cz1 = 0.32, 1.42, 0.69, 2.08
    for sx in (-1, 1):
        x = sx * 0.74
        body.append(box("cabside_lo", (x, (cy0 + cy1) / 2, 1.05), (0.06, cy1 - cy0, 0.72), GLOSS(), bevel=0.015, col=LOCO_RED))
        body.append(box("cabside_hi", (x, (cy0 + cy1) / 2, 1.97), (0.06, cy1 - cy0, 0.22), GLOSS(), bevel=0.015, col=LOCO_RED))
        body.append(box("cabpost_f", (x, cy0 + 0.1, 1.64), (0.06, 0.2, 0.5), GLOSS(), bevel=0.015, col=LOCO_RED))
        body.append(box("cabpost_b", (x, cy1 - 0.1, 1.64), (0.06, 0.2, 0.5), GLOSS(), bevel=0.015, col=LOCO_RED))
        body.append(box("cabpost_m", (x, (cy0 + cy1) / 2, 1.64), (0.06, 0.08, 0.5), GLOSS(), bevel=0.01, col=LOCO_RED))
        body.append(box("cabline", (x + sx * 0.032, (cy0 + cy1) / 2, 1.0), (0.01, cy1 - cy0 - 0.12, 0.5), GOLD(), bevel=0.003))
        body.append(box("sill", (x + sx * 0.03, (cy0 + cy1) / 2, 1.405), (0.04, cy1 - cy0, 0.035), GOLD(), bevel=0.008))
        body.append(box("glass", (x, (cy0 + cy1) / 2, 1.64), (0.02, cy1 - cy0 - 0.2, 0.5), WARM()))
    body.append(box("cabfront", (0, cy0, 1.45), (1.5, 0.06, 1.5), GLOSS(), bevel=0.015, col=LOCO_RED))
    for sx in (-1, 1):
        body.append(cyl("spectacle", (sx * 0.42, cy0 - 0.01, 1.78), 0.14, 0.04, WARM(), 20, rot=(math.pi / 2, 0, 0)))
        body.append(torus("specring", (sx * 0.42, cy0 - 0.035, 1.78), 0.14, 0.022, GOLD(), rot=(math.pi / 2, 0, 0), seg=20, rseg=5))
    body.append(box("cabback", (0, cy1, 1.2), (1.5, 0.06, 0.95), GLOSS(), bevel=0.015, col=LOCO_RED))
    roof = []
    for k in range(13):
        a = math.pi * (0.12 + 0.76 * k / 12)
        roof.append((math.cos(a) * 0.95, 1.92 + math.sin(a) * 0.36))
    prof = [(x, z) for x, z in roof] + [(x, z + 0.06) for x, z in reversed(roof)]
    o = prism("roof", prof, cy1 - cy0 + 0.36, GLOSS(), y0=cy0 - 0.2, col=LOCO_GREEN)
    body.append(o)
    body.append(snow_on(-0.72, 0.72, cy0 - 0.12, cy1 + 0.08, 2.27, thick=0.1, seed=3))
    # snow on the boiler's top and the running boards, a dusting
    for sx in (-1, 1):
        body.append(snow_on(sx * 0.62 - 0.08, sx * 0.62 + 0.08, -1.4, 0.2, 0.69, thick=0.035, seed=5 + sx))
    # garland along the boiler's sides with little lights
    for sx in (-1, 1):
        pts = [(sx * 0.6, -1.45 + t * 1.65, 1.0 - 0.06 * math.sin(math.pi * ((t * 3) % 1.0))) for t in [i / 12 for i in range(13)]]
        garland(pts, 0.04, tufts=True)
        for i in range(0, 13, 2):
            p = pts[i]
            body.append(sphere("bulb", (p[0] + sx * 0.04, p[1], p[2] - 0.04), 0.03, BULB(i // 2), seg=6, rings=4))
    body += [o for o in scene_meshes() if o.name.startswith("garland") or o.name.startswith("tuft")]
    body += coupler(1.62, 0.5, 1)
    body.append(box("rearbeam", (0, 1.55, 0.52), (1.4, 0.1, 0.26), GLOSS(), bevel=0.02, col=LOCO_RED))
    # wheels: three drivers a side, a pony axle in front
    groups = [("body", list(set(body)), None)]
    R = 0.36
    drivers = (-0.95, -0.15, 0.65)
    for i, y in enumerate(drivers):
        parts = []
        for sx in (-1, 1):
            parts += wheel("w", (sx * G, y, R), R, 0.09, 10, LOCO_RED, True, sx)
        parts.append(cyl("axle", (0, y, R), 0.05, G * 2, IRON(), 8, rot=(0, math.pi / 2, 0)))
        groups.append(("wheel_d%d" % i, parts, (0, y, R)))
    groups.append(axle_pair(-1.62, 0.2, G, "wheel_p"))
    # coupling rods: a bar a side joining the crank pins (drawn at the crank's rest, the game moves them)
    for sx in (-1, 1):
        rod = [box("rod", (sx * (G + 0.1), (drivers[0] + drivers[2]) / 2, R), (0.04, drivers[2] - drivers[0] + 0.16, 0.07), STEEL(), bevel=0.012)]
        for y in drivers:
            rod.append(cyl("pin", (sx * (G + 0.12), y, R), 0.045, 0.06, GOLD(), 12, rot=(0, math.pi / 2, 0)))
        groups.append(("rod_%s" % ("l" if sx < 0 else "r"), rod, (0, (drivers[0] + drivers[2]) / 2, R)))
    export_parts("engine", groups)


# ── the tender: a coal tender with a gold-lined tank, a heap of coal dusted with snow, a garland, two axles ──
def tender():
    reset()
    body = []
    body.append(box("frame", (0, 0, 0.48), (1.1, 2.2, 0.16), GLOSS(), bevel=0.03, col=BLACK))
    body.append(box("tank", (0, 0, 0.98), (1.42, 2.1, 0.86), GLOSS(), bevel=0.05, col=LOCO_RED))
    for sx in (-1, 1):
        body.append(box("line", (sx * 0.715, 0, 0.98), (0.01, 1.9, 0.6), GOLD(), bevel=0.003))
        body.append(box("linein", (sx * 0.716, 0, 0.98), (0.012, 1.8, 0.5), GLOSS(), bevel=0.003, col=LOCO_RED))
    body.append(box("rim", (0, 0, 1.43), (1.5, 2.18, 0.06), GOLD(), bevel=0.02))
    coal = sphere("coal", (0, -0.1, 1.36), 0.75, BODY(), scale=(0.85, 1.25, 0.42), seg=24, rings=12, lump=0.18, lump_scale=5.0, seed=2)
    colorize(coal, lambda p, n: (0.035, 0.035, 0.04) if n.z < 0.75 or fbm(p.x * 4, p.y * 4, 1) < 0.55 else (0.82, 0.88, 0.98))
    body.append(coal)
    body += coupler(-1.08, 0.5, -1) + coupler(1.08, 0.5, 1)
    for sx in (-1, 1):
        pts = [(sx * 0.73, -0.95 + t * 1.9, 1.3 - 0.08 * math.sin(math.pi * ((t * 3) % 1.0))) for t in [i / 12 for i in range(13)]]
        garland(pts, 0.04)
        for i in range(0, 13, 2):
            p = pts[i]
            body.append(sphere("bulb", (p[0] + sx * 0.04, p[1], p[2] - 0.05), 0.03, BULB(i // 2 + 1), seg=6, rings=4))
    body += [o for o in scene_meshes() if o.name.startswith("garland") or o.name.startswith("tuft")]
    body += bogie_frame(-0.65, 0.65)
    groups = [("body", list(set(body)), None), axle_pair(-0.65, 0.26, 0.5, "wheel_a"), axle_pair(0.65, 0.26, 0.5, "wheel_b")]
    export_parts("tender", groups)


# ── a wagon: a flat car with low slatted sides in a colour, gold corners, and its load ──
def wagon_base(col, body):
    body.append(box("frame", (0, 0, 0.48), (1.1, 2.3, 0.16), GLOSS(), bevel=0.03, col=BLACK))
    body.append(box("deck", (0, 0, 0.62), (1.44, 2.4, 0.1), BODY(), bevel=0.02, col=0x8A5A32))
    for sx in (-1, 1):
        for k in range(3):
            body.append(box("slat", (sx * 0.7, 0, 0.72 + k * 0.11), (0.06, 2.36, 0.08), GLOSS(), bevel=0.015, col=col))
    for sy in (-1, 1):
        for k in range(3):
            body.append(box("slat", (0, sy * 1.17, 0.72 + k * 0.11), (1.34, 0.06, 0.08), GLOSS(), bevel=0.015, col=col))
    for sx in (-1, 1):
        for sy in (-1, 1):
            body.append(box("corner", (sx * 0.7, sy * 1.17, 0.83), (0.1, 0.1, 0.4), GOLD(), bevel=0.02))
            body.append(sphere("knob", (sx * 0.7, sy * 1.17, 1.06), 0.06, GOLD(), seg=10, rings=6))
    body += coupler(-1.2, 0.5, -1) + coupler(1.2, 0.5, 1)
    body += bogie_frame(-0.75, 0.75)


def finish_wagon(name, body):
    groups = [("body", list(set(body)), None), axle_pair(-0.75, 0.26, 0.5, "wheel_a"), axle_pair(0.75, 0.26, 0.5, "wheel_b")]
    export_parts(name, groups)


def present(c, s, col, rib, rot=0.0):
    x, y, z = c
    out = [box("gift", (x, y, z + s[2] / 2), s, GLOSS(), rot=(0, 0, rot), bevel=0.02, col=col)]
    ca, sa = math.cos(rot), math.sin(rot)
    out.append(box("rib", (x, y, z + s[2] / 2), (s[0] * 0.18, s[1] + 0.012, s[2] + 0.012), GLOSS(), rot=(0, 0, rot), bevel=0.005, col=rib))
    out.append(box("rib", (x, y, z + s[2] / 2), (s[0] + 0.012, s[1] * 0.18, s[2] + 0.012), GLOSS(), rot=(0, 0, rot), bevel=0.005, col=rib))
    out += bow((x, y, z + s[2] + 0.05), 1.0 * min(s[0], s[1]) / 0.35, col=rib, face=-1)
    return out


def wagon_presents():
    reset()
    body = []
    wagon_base(0x2457C8, body)
    G = [((-0.3, -0.6, 0.67), (0.5, 0.5, 0.42), 0xD8202C, 0xFFD040, 0.1), ((0.3, -0.55, 0.67), (0.45, 0.45, 0.36), 0x1F8A4A, 0xF6F2EA, -0.2),
         ((0.0, 0.05, 0.67), (0.6, 0.55, 0.5), 0xF2C230, 0xD8202C, 0.05), ((-0.32, 0.65, 0.67), (0.42, 0.42, 0.34), 0x7A3AC8, 0xFFD040, 0.3),
         ((0.3, 0.62, 0.67), (0.44, 0.44, 0.44), 0xF6F2EA, 0x1F8A4A, -0.1), ((0.0, 0.08, 1.17), (0.38, 0.38, 0.3), 0x22A0D0, 0xF6F2EA, 0.4),
         ((-0.25, -0.58, 1.09), (0.32, 0.32, 0.26), 0xF08A20, 0x1F8A4A, -0.3)]
    for c, s, col, rib, rot in G:
        body += present(c, s, col, rib, rot)
    finish_wagon("wagon_presents", body)


def teddy(c, s=1.0):
    """a plush bear sat up: matte fur (vertex mottle), a lighter muzzle and paws, a red bow at the neck"""
    x, y, z = c
    fur = 0x9A6236
    out = []
    o = sphere("tbody", (x, y, z + 0.38 * s), 0.34 * s, BODY(), scale=(1, 0.85, 1.1), seg=22, rings=14, lump=0.02, seed=1)
    out.append(solid(o, fur, var=0.12, scale=14))
    o = sphere("thead", (x, y - 0.02 * s, z + 0.88 * s), 0.27 * s, BODY(), scale=(1.05, 0.95, 0.95), seg=22, rings=14, lump=0.02, seed=2)
    out.append(solid(o, fur, var=0.12, scale=14))
    for sx in (-1, 1):
        o = sphere("ear", (x + sx * 0.2 * s, y, z + 1.1 * s), 0.09 * s, BODY(), scale=(1, 0.6, 1), seg=12, rings=8)
        out.append(solid(o, fur, var=0.1, scale=14))
        out.append(sphere("earin", (x + sx * 0.2 * s, y - 0.04 * s, z + 1.1 * s), 0.055 * s, BODY(), scale=(1, 0.4, 1), seg=10, rings=6, col=0xD8A678))
        out.append(sphere("eye", (x + sx * 0.09 * s, y - 0.24 * s, z + 0.93 * s), 0.03 * s, GLOSS(), seg=10, rings=6, col=0x141418))
        # arms forward, legs out front
        o = sphere("arm", (x + sx * 0.33 * s, y - 0.12 * s, z + 0.46 * s), 0.11 * s, BODY(), scale=(0.9, 1.4, 0.9), rot=(0.5, 0, sx * 0.3), seg=14, rings=8)
        out.append(solid(o, fur, var=0.1, scale=14))
        o = sphere("leg", (x + sx * 0.18 * s, y - 0.3 * s, z + 0.13 * s), 0.13 * s, BODY(), scale=(0.9, 1.5, 0.9), seg=14, rings=8)
        out.append(solid(o, fur, var=0.1, scale=14))
        out.append(sphere("pad", (x + sx * 0.18 * s, y - 0.5 * s, z + 0.13 * s), 0.09 * s, BODY(), scale=(1, 0.3, 1), seg=12, rings=6, col=0xD8A678))
    out.append(sphere("muzzle", (x, y - 0.22 * s, z + 0.83 * s), 0.11 * s, BODY(), scale=(1.1, 0.8, 0.85), seg=14, rings=8, col=0xD8A678))
    out.append(sphere("nose", (x, y - 0.31 * s, z + 0.87 * s), 0.04 * s, GLOSS(), scale=(1.2, 0.8, 0.8), seg=10, rings=6, col=0x141418))
    out.append(sphere("belly", (x, y - 0.22 * s, z + 0.36 * s), 0.2 * s, BODY(), scale=(1, 0.5, 1.2), seg=14, rings=8, col=0xC48A58))
    out += bow((x, y - 0.25 * s, z + 0.66 * s), 1.5 * s, col=RED, face=-1)
    return out


def wagon_teddy():
    reset()
    body = []
    wagon_base(0xD8202C, body)
    body += teddy((0, 0.1, 0.67), 1.0)
    body += present((0.42, -0.72, 0.67), (0.32, 0.32, 0.26), 0x1F8A4A, 0xFFD040, 0.2)
    finish_wagon("wagon_teddy", body)


def wagon_horse():
    reset()
    body = []
    wagon_base(0x1F8A4A, body)
    z0 = 0.67
    wood = 0xF2EEE6
    # rockers: two arcs of red wood along Y
    for sx in (-1, 1):
        pts = [(sx * 0.22, 0.95 * math.sin(a), z0 + 0.05 + 0.32 * (1 - math.cos(a))) for a in [(-0.95 + 1.9 * i / 16) for i in range(17)]]
        body.append(tube("rocker", pts, 0.04, GLOSS(), seg=8, col=RED))
    # legs to the rockers, the body, the neck and head (dappled white), a mane and tail of yarn, a red saddle
    for sx in (-1, 1):
        for sy in (-1, 1):
            body.append(tube("leg", [(sx * 0.22, sy * 0.45, z0 + 0.12), (sx * 0.14, sy * 0.32, z0 + 0.62)], 0.045, GLOSS(), seg=8, col=wood))
    o = sphere("hbody", (0, 0, z0 + 0.72), 0.3, GLOSS(), scale=(0.75, 1.55, 0.72), seg=22, rings=12)
    colorize(o, lambda p, n: tuple(v * (0.8 if fbm(p.x * 9, p.y * 9, p.z * 9, 3) > 0.62 else 1.0) for v in srgb(wood)))
    body.append(o)
    body.append(tube("neck", [(0, -0.35, z0 + 0.8), (0, -0.5, z0 + 1.1)], 0.13, GLOSS(), seg=12, r_end=0.1, col=wood))
    o = sphere("hhead", (0, -0.62, z0 + 1.15), 0.14, GLOSS(), scale=(0.75, 1.6, 0.8), rot=(0.5, 0, 0), seg=16, rings=10, col=wood)
    body.append(o)
    for sx in (-1, 1):
        body.append(sphere("heye", (sx * 0.08, -0.66, z0 + 1.2), 0.025, GLOSS(), seg=8, rings=5, col=0x141418))
        body.append(cyl("hear", (sx * 0.06, -0.55, z0 + 1.3), 0.035, 0.12, GLOSS(), 8, r2=0.005, col=wood))
    for k in range(9):
        t = k / 8
        body.append(sphere("mane", (0, -0.36 - 0.24 * t, z0 + 0.98 + 0.28 * t), 0.06, BODY(), scale=(0.7, 1, 1.2), seg=8, rings=5, col=0x6A3A1A))
    body.append(tube("tail", [(0, 0.45, z0 + 0.8), (0, 0.6, z0 + 0.7), (0, 0.66, z0 + 0.45)], 0.06, BODY(), seg=8, r_end=0.03, col=0x6A3A1A))
    body.append(box("saddle", (0, 0.02, z0 + 0.95), (0.42, 0.42, 0.08), GLOSS(), bevel=0.03, col=RED))
    body.append(box("cloth", (0, 0.02, z0 + 0.88), (0.5, 0.5, 0.03), BODY(), bevel=0.01, col=0xFFD040))
    body.append(tube("rein", [(0.09, -0.78, z0 + 1.08), (0.12, -0.4, z0 + 0.98), (0.0, -0.15, z0 + 0.98)], 0.012, BODY(), seg=5, col=RED))
    body.append(tube("rein", [(-0.09, -0.78, z0 + 1.08), (-0.12, -0.4, z0 + 0.98), (0.0, -0.15, z0 + 0.98)], 0.012, BODY(), seg=5, col=RED))
    finish_wagon("wagon_horse", body)


def xmas_tree(c, h=1.3):
    """a small fir in a red pot: tiers of boughs, baubles, a garland of lights and a gold star"""
    x, y, z = c
    out = [cyl("pot", (x, y, z + 0.14), 0.22, 0.28, GLOSS(), 20, r2=0.27, col=RED),
           torus("potrim", (x, y, z + 0.28), 0.27, 0.03, GOLD(), seg=20, rseg=5),
           cyl("trunk", (x, y, z + 0.38), 0.05, 0.25, BODY(), 8, col=0x5A3518)]
    tiers = 4
    for k in range(tiers):
        t = k / tiers
        r = 0.55 * (1 - t * 0.7)
        zz = z + 0.4 + t * h * 0.78
        o = cyl("tier", (x, y, zz + 0.2), r, 0.42, BODY(), 16, r2=0.02)
        for v in o.data.vertices:
            if v.co.z < zz + 0.05:
                a = math.atan2(v.co.y - y, v.co.x - x)
                v.co.z += 0.04 * math.sin(a * 8)
        colorize(o, lambda p, n: tuple(v * (0.7 + 0.55 * fbm(p.x * 14, p.y * 14, p.z * 14, 4)) for v in srgb(PINE)))
        out.append(o)
        for j in range(5 + (tiers - k)):
            a = 2 * math.pi * j / (5 + tiers - k) + k * 0.7
            out.append(sphere("bauble", (x + math.cos(a) * r * 0.82, y + math.sin(a) * r * 0.82, zz + 0.02), 0.045, GLOSS() if j % 2 else GOLD(), seg=10, rings=6, col=[RED, 0x2457C8, 0xFFD040, 0xF6F2EA][(j + k) % 4] if j % 2 else None))
    out.append(star("star", (x, y, z + 0.4 + h * 0.82 + 0.18), 0.13, GOLD(), depth=0.05))
    return out


def wagon_tree():
    reset()
    body = []
    wagon_base(0xF2C230, body)
    body += xmas_tree((0, 0.0, 0.67))
    finish_wagon("wagon_tree", body)


def candy_cane(c, h, rot=0.0, lean=0.0):
    x, y, z = c
    pts = [(0, 0, 0), (0, 0, h * 0.75)]
    for k in range(1, 9):
        a = math.pi * k / 8
        pts.append((0.12 * (1 - math.cos(a)), 0, h * 0.75 + 0.12 * math.sin(a)))
    ca, sa = math.cos(rot), math.sin(rot)
    P = []
    for px, py, pz in pts:
        px2, pz2 = px * math.cos(lean) + pz * math.sin(lean), -px * math.sin(lean) + pz * math.cos(lean)
        P.append((x + px2 * ca, y + px2 * sa, z + pz2))
    o = tube("cane", P, 0.045, GLOSS(), seg=10)
    stripes(o, RED, WHITE, 0.07, lambda p: p.z + 0.5 * math.atan2(p.y - y, p.x - x) / math.pi * 0.07)
    return o


def lollipop(c, r, col, rot=0.0):
    x, y, z = c
    out = [cyl("stick", (x, y, z + 0.35), 0.015, 0.7, BODY(), 6, col=0xF6F2EA)]
    o = cyl("pop", (x, y, z + 0.7 + r), r, 0.06, GLOSS(), 28, rot=(math.pi / 2, 0, rot))
    stripes(o, col, WHITE, 0.6, lambda p: math.atan2(p.z - (z + 0.7 + r), p.x - x) * 3 + ((p.x - x) ** 2 + (p.z - z - 0.7 - r) ** 2) ** 0.5 * 25)
    out.append(o)
    return out


def wagon_candy():
    reset()
    body = []
    wagon_base(0x7A3AC8, body)
    for k in range(5):
        body.append(candy_cane((-0.45 + k * 0.22, 0.6 - (k % 2) * 0.15, 0.67), 0.9 + 0.1 * (k % 3), rot=0.3 * k, lean=0.12 * (k - 2)))
    body += lollipop((0.25, -0.5, 0.67), 0.2, 0xFF5FA0, 0.3)
    body += lollipop((-0.25, -0.62, 0.67), 0.17, 0x22A0D0, -0.2)
    for k in range(6):
        a = k * 1.1
        o = sphere("gumdrop", (0.35 * math.cos(a) * 0.6, -0.05 + 0.3 * math.sin(a), 0.72), 0.09, GLOSS(), scale=(1, 1, 0.8), seg=12, rings=6, col=[0xFF4060, 0x40D060, 0xFFC830, 0x4A90FF, 0xFF8030, 0xC060FF][k])
        body.append(o)
    finish_wagon("wagon_candy", body)


# ── the caboose: a little red van with a cupola, lit windows, a stove pipe, a lantern and a wreath at the back ──
def caboose():
    reset()
    body = []
    body.append(box("frame", (0, 0, 0.48), (1.1, 2.4, 0.16), GLOSS(), bevel=0.03, col=BLACK))
    body.append(box("deck", (0, 0, 0.62), (1.44, 2.6, 0.1), BODY(), bevel=0.02, col=0x6A4024))
    body.append(box("van", (0, 0, 1.22), (1.36, 1.7, 1.1), GLOSS(), bevel=0.04, col=0xB01A22))
    for sx in (-1, 1):
        for y in (-0.45, 0.45):
            body.append(box("win", (sx * 0.685, y, 1.32), (0.02, 0.36, 0.36), WARM()))
            body.append(box("winframe", (sx * 0.69, y, 1.32), (0.02, 0.44, 0.44), GLOSS(), bevel=0.01, col=CREAM))
        body.append(box("stripe", (sx * 0.69, 0, 0.88), (0.015, 1.7, 0.08), GOLD(), bevel=0.005))
    for sy in (-1, 1):
        body.append(box("door", (0, sy * 0.86, 1.15), (0.5, 0.02, 0.85), GLOSS(), bevel=0.01, col=CREAM))
        body.append(box("doorwin", (0, sy * 0.87, 1.35), (0.3, 0.02, 0.28), WARM()))
        for sx in (-1, 1):
            body.append(tube("rail", [(sx * 0.68, sy * 1.25, 0.67), (sx * 0.68, sy * 1.25, 1.12), (sx * 0.68, sy * 0.88, 1.12)], 0.02, GOLD(), seg=6))
        body.append(tube("rail", [(-0.68, sy * 1.25, 1.12), (0.68, sy * 1.25, 1.12)], 0.02, GOLD(), seg=6))
    roof = []
    for k in range(13):
        a = math.pi * (0.15 + 0.7 * k / 12)
        roof.append((math.cos(a) * 0.9, 1.66 + math.sin(a) * 0.22))
    prof = roof + [(x, z + 0.05) for x, z in reversed(roof)]
    body.append(prism("roof", prof, 2.3, GLOSS(), y0=-1.15, col=0x2A2A30))
    body.append(snow_on(-0.62, 0.62, -1.05, 1.05, 1.86, 0.08, seed=8))
    body.append(box("cupola", (0, 0.1, 2.08), (0.9, 0.8, 0.5), GLOSS(), bevel=0.03, col=0xB01A22))
    for sx in (-1, 1):
        body.append(box("cwin", (sx * 0.455, 0.1, 2.1), (0.02, 0.5, 0.22), WARM()))
    body.append(box("croof", (0, 0.1, 2.37), (1.05, 0.95, 0.06), GLOSS(), bevel=0.02, col=0x2A2A30))
    body.append(snow_on(-0.5, 0.5, -0.35, 0.55, 2.4, 0.06, seed=9))
    body.append(cyl("stove", (0.35, -0.6, 2.05), 0.06, 0.6, IRON(), 10, col=0x26262A))
    body.append(cyl("stovecap", (0.35, -0.6, 2.38), 0.1, 0.06, IRON(), 10, col=0x26262A))
    # the lantern on the back, red glass, and a wreath on the back door
    body.append(box("lantern", (0.5, 1.28, 1.3), (0.14, 0.14, 0.2), BULB(0)))
    body.append(box("lantcap", (0.5, 1.28, 1.43), (0.18, 0.18, 0.04), GOLD(), bevel=0.01))
    body += wreath((0, 0.9, 1.58), r=0.16, face=1)
    body += coupler(-1.3, 0.5, -1)
    body += bogie_frame(-0.8, 0.8)
    groups = [("body", list(set(body)), None), axle_pair(-0.8, 0.26, 0.5, "wheel_a"), axle_pair(0.8, 0.26, 0.5, "wheel_b")]
    export_parts("caboose", groups)


# ── a station: a little wooden depot on a snowy platform. The track runs along X at Y = 0 (the platform's -Y edge at
# 1.0 m from it, the building behind); a bench, two lanterns, a clock, a wreath, a snowy roof with a chimney ──
def depot(goal=False):
    reset()
    parts = []
    W = 4.4 if not goal else 4.8
    py0, py1 = 0.95, 2.1  # the platform from the track's side to the back
    parts.append(box("platform", (0, (py0 + py1) / 2, 0.15), (W, py1 - py0, 0.3), BODY(), bevel=0.03, col=0x9A9088))
    parts.append(box("edge", (0, py0 + 0.06, 0.31), (W, 0.12, 0.04), BODY(), bevel=0.01, col=0xF2D040))
    parts.append(snow_on(-W / 2 + 0.05, W / 2 - 0.05, py0 + 0.2, py1 - 0.05, 0.3, 0.05, seed=11))
    bw, by0, by1, bh = (2.8 if not goal else 3.4), 1.55, 2.45, 1.9
    wall = 0x5E8C5A if not goal else 0xB8282E
    # walls: wooden boards (stripes of shade)
    o = box("walls", (0, (by0 + by1) / 2, 0.3 + bh / 2), (bw, by1 - by0, bh), BODY(), bevel=0.03)
    colorize(o, lambda p, n: tuple(v * (0.88 + 0.12 * (math.floor(p.x * 6) % 2) + (fbm(p.x * 3, p.y * 3, p.z * 3, 2) - 0.5) * 0.1) for v in srgb(wall)))
    parts.append(o)
    for sx in (-1, 1):
        parts.append(box("cornerpost", (sx * bw / 2, by0, 0.3 + bh / 2), (0.12, 0.12, bh), BODY(), bevel=0.02, col=CREAM))
    parts.append(box("trim", (0, by0 - 0.01, 0.3 + bh), (bw + 0.1, 0.06, 0.12), BODY(), bevel=0.01, col=CREAM))
    # door and windows facing the track (-Y)
    parts.append(box("door", (0, by0 - 0.02, 0.3 + 0.75), (0.75, 0.04, 1.5), GLOSS(), bevel=0.02, col=0x7A3418))
    parts.append(box("doorframe", (0, by0 - 0.015, 0.3 + 0.8), (0.9, 0.03, 1.62), BODY(), bevel=0.01, col=CREAM))
    parts.append(sphere("knob", (0.25, by0 - 0.06, 0.3 + 0.75), 0.04, GOLD(), seg=8, rings=5))
    parts += wreath((0, by0 - 0.08, 0.3 + 1.32), r=0.18)
    for sx in (-1, 1):
        x = sx * (bw * 0.3)
        parts.append(box("window", (x, by0 - 0.02, 0.3 + 1.05), (0.6, 0.03, 0.7), WARM()))
        parts.append(box("wframe", (x, by0 - 0.015, 0.3 + 1.05), (0.72, 0.025, 0.82), BODY(), bevel=0.01, col=CREAM))
        parts.append(box("mullion", (x, by0 - 0.04, 0.3 + 1.05), (0.04, 0.02, 0.7), BODY(), col=CREAM))
        parts.append(box("mullion", (x, by0 - 0.04, 0.3 + 1.05), (0.6, 0.02, 0.04), BODY(), col=CREAM))
        parts.append(box("sill", (x, by0 - 0.06, 0.3 + 0.66), (0.76, 0.1, 0.05), BODY(), bevel=0.01, col=CREAM))
        parts.append(snow_on(x - 0.36, x + 0.36, by0 - 0.11, by0 - 0.01, 0.3 + 0.69, 0.03, seed=12 + sx))
    # the roof: a deep gable along X overhanging the platform, red shingles under snow, icicles
    rz = 0.3 + bh
    ry0, ry1 = py0 + 0.15, by1 + 0.3
    ridge = rz + 1.0
    prof = [(ry0, rz - 0.05), (ry0, rz + 0.07), ((ry0 + ry1) / 2, ridge + 0.07), (ry1, rz + 0.07), (ry1, rz - 0.05), ((ry0 + ry1) / 2, ridge - 0.05)]
    o = prism("roof", [(y, z) for y, z in prof], bw + 0.7, BODY(), col=0x8E1C1C)
    o.rotation_euler = (0, 0, math.pi / 2)
    apply_tf(o)
    # (the prism is extruded along Y; turned, its profile runs along Y as wanted)
    parts.append(o)
    # snow on both roof slopes
    for side in (0, 1):
        y_a, y_b = (ry0, (ry0 + ry1) / 2) if side == 0 else ((ry0 + ry1) / 2, ry1)
        o = snow_cap("rsnow", -bw / 2 - 0.3, bw / 2 + 0.3, 0, abs(y_b - y_a), 0, 0.12, drip=0.12, seed=20 + side)
        L = math.hypot(y_b - y_a, ridge - rz)
        ang = math.atan2(ridge - rz, (y_b - y_a))
        for v in o.data.vertices:
            v.co.y *= L / abs(y_b - y_a)
        o.rotation_euler = (ang if side == 0 else -ang, 0, 0)
        o.location = (0, y_a if side == 0 else y_b, rz + 0.07 if side == 0 else rz + 0.07)
        if side == 1:
            o.rotation_euler = (math.pi - ang, 0, 0)
            o.location = (0, y_b, rz + 0.07)
            o.scale = (1, 1, -1)
        apply_tf(o)
        bmesh_fix = bmesh.new()
        bmesh_fix.from_mesh(o.data)
        bmesh.ops.recalc_face_normals(bmesh_fix, faces=bmesh_fix.faces)
        bmesh_fix.to_mesh(o.data)
        bmesh_fix.free()
        snowcol(o)
        parts.append(o)
    parts += icicles(-bw / 2 - 0.3, bw / 2 + 0.3, ry0 + 0.02, rz - 0.02, step=0.22)
    parts.append(box("chimney", (bw * 0.3, (ry0 + ry1) / 2 + 0.3, ridge + 0.1), (0.36, 0.36, 0.8), BODY(), bevel=0.02, col=0x9A4A32))
    parts.append(snow_on(bw * 0.3 - 0.2, bw * 0.3 + 0.2, (ry0 + ry1) / 2 + 0.1, (ry0 + ry1) / 2 + 0.5, ridge + 0.5, 0.06, seed=14))
    # posts holding the roof's front edge
    for sx in (-1, 0, 1):
        x = sx * (bw / 2 + 0.2)
        parts.append(cyl("post", (x, ry0 + 0.12, 0.3 + bh / 2), 0.06, bh, GLOSS(), 10, col=CREAM))
        parts.append(tube("bracket", [(x, ry0 + 0.12, 0.3 + bh - 0.4), (x, ry0 + 0.45, rz - 0.02)], 0.03, GLOSS(), seg=6, col=CREAM))
    # the clock over the door, a bench, two lanterns on the platform, lights along the eaves
    parts.append(cyl("clock", (0, ry0 + 0.1, rz - 0.35), 0.2, 0.08, GLOSS(), 24, rot=(math.pi / 2, 0, 0), col=WHITE))
    parts.append(torus("clockrim", (0, ry0 + 0.05, rz - 0.35), 0.2, 0.025, GOLD(), rot=(math.pi / 2, 0, 0), seg=24, rseg=5))
    parts.append(box("hand", (0, ry0 + 0.04, rz - 0.3), (0.02, 0.01, 0.12), BODY(), col=0x141418))
    parts.append(box("hand", (0.04, ry0 + 0.04, rz - 0.35), (0.1, 0.01, 0.02), BODY(), col=0x141418))
    bx = -bw * 0.3 - (0.2 if not goal else 0)
    parts.append(box("bench", (bx + 1.4, by0 - 0.3, 0.55), (1.0, 0.32, 0.06), BODY(), bevel=0.02, col=0x7A4A26))
    parts.append(box("benchback", (bx + 1.4, by0 - 0.15, 0.8), (1.0, 0.05, 0.3), BODY(), bevel=0.02, col=0x7A4A26))
    for sx in (-1, 1):
        parts.append(box("benchleg", (bx + 1.4 + sx * 0.42, by0 - 0.3, 0.42), (0.05, 0.28, 0.24), IRON(), bevel=0.01, col=0x26262A))
    parts.append(snow_on(bx + 0.92, bx + 1.88, by0 - 0.45, by0 - 0.16, 0.58, 0.04, seed=15))
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.3)
        parts.append(cyl("lpost", (x, py0 + 0.35, 0.3 + 0.8), 0.04, 1.6, IRON(), 8, col=0x1E2A24))
        parts.append(box("lamp", (x, py0 + 0.35, 0.3 + 1.7), (0.2, 0.2, 0.26), WARM()))
        parts.append(lathe("lcap", [(0.0, 0.18), (0.05, 0.16), (0.17, 0.02), (0.17, 0.0), (0.0, 0.0)], IRON(), seg=12, c=(x, py0 + 0.35, 0.3 + 1.83), col=0x1E2A24))
        parts.append(snow_on(x - 0.12, x + 0.12, py0 + 0.23, py0 + 0.47, 0.3 + 1.98, 0.04, seed=16 + sx))
    parts += bulbs_line((-bw / 2 - 0.3, ry0 + 0.02, rz - 0.06), (bw / 2 + 0.3, ry0 + 0.02, rz - 0.06), sag=0.08, step=0.3)
    if goal:
        # the goal: a flag pole topped with a gold star and bunting from the roof to the lantern posts
        parts.append(cyl("pole", (-W / 2 - 0.1, py1 - 0.2, 2.2), 0.06, 4.4, GLOSS(), 12))
        stripes(parts[-1], RED, WHITE, 0.25, lambda p: p.z + math.atan2(p.y - (py1 - 0.2), p.x + W / 2 + 0.1) * 0.08)
        parts.append(star("pstar", (-W / 2 - 0.1, py1 - 0.2, 4.6), 0.3, GOLD(), depth=0.1))
        parts.append(box("gsign", (0, ry0 + 0.06, ridge - 0.2), (1.2, 0.06, 0.5), GLOSS(), bevel=0.04, col=0x1E4A9A))
        parts.append(star("gsstar", (0, ry0 + 0.01, ridge - 0.2), 0.18, GOLD(), depth=0.06))
    for o in parts:
        if o.data.color_attributes.get("Col") is None:
            solid(o, 0xFFFFFF, var=0)
    export_parts("goal" if goal else "station", [("body", list(set(parts + scene_meshes())), None)])


def station():
    depot(False)


def goal():
    depot(True)


# ── the North Pole station: the goal of the last stop, bigger and brighter: a red-and-white striped pole with a gold
# globe, a long candy-coloured station with a clock tower, lights everywhere, presents stacked on the platform ──
def northpole():
    reset()
    parts = []
    W = 5.0
    py0, py1 = 0.95, 2.2
    parts.append(box("platform", (0, (py0 + py1) / 2, 0.15), (W, py1 - py0, 0.3), BODY(), bevel=0.03, col=0xB8B0A8))
    parts.append(box("edge", (0, py0 + 0.06, 0.31), (W, 0.12, 0.04), BODY(), bevel=0.01, col=0xF2D040))
    parts.append(snow_on(-W / 2 + 0.05, W / 2 - 0.05, py0 + 0.2, py1 - 0.05, 0.3, 0.05, seed=31))
    bw, by0, by1, bh = 3.8, 1.6, 2.6, 2.2
    o = box("walls", (0, (by0 + by1) / 2, 0.3 + bh / 2), (bw, by1 - by0, bh), BODY(), bevel=0.04)
    stripes(o, 0xF4EEE4, 0xD8202C, 0.3, lambda p: p.x * 1.0)
    parts.append(o)
    parts.append(box("door", (0, by0 - 0.02, 0.3 + 0.8), (0.9, 0.04, 1.6), GLOSS(), bevel=0.03, col=0x1F6A3A))
    parts.append(box("doorframe", (0, by0 - 0.015, 0.3 + 0.85), (1.06, 0.03, 1.74), GOLD(), bevel=0.01))
    parts += wreath((0, by0 - 0.08, 0.3 + 1.4), r=0.2)
    for sx in (-1, 1):
        x = sx * 1.25
        parts.append(cyl("rwin", (x, by0 - 0.02, 0.3 + 1.2), 0.32, 0.04, WARM(), 24, rot=(math.pi / 2, 0, 0)))
        parts.append(torus("rwinring", (x, by0 - 0.04, 0.3 + 1.2), 0.32, 0.04, GOLD(), rot=(math.pi / 2, 0, 0), seg=24, rseg=5))
    rz = 0.3 + bh
    parts.append(box("eave", (0, (by0 + by1) / 2 - 0.2, rz + 0.06), (bw + 0.6, by1 - by0 + 0.9, 0.14), GLOSS(), bevel=0.04, col=0x1F6A3A))
    parts.append(snow_on(-bw / 2 - 0.25, bw / 2 + 0.25, by0 - 0.6, by1 + 0.2, rz + 0.13, 0.14, seed=32))
    parts += icicles(-bw / 2 - 0.3, bw / 2 + 0.3, by0 - 0.62, rz, step=0.2)
    # the clock tower
    parts.append(box("tower", (0, (by0 + by1) / 2, rz + 0.8), (1.2, 0.9, 1.4), BODY(), bevel=0.03, col=0xF4EEE4))
    parts.append(cyl("tclock", (0, by0 + 0.03, rz + 0.95), 0.36, 0.06, GLOSS(), 28, rot=(math.pi / 2, 0, 0), col=WHITE))
    parts.append(torus("tclockrim", (0, by0 - 0.01, rz + 0.95), 0.36, 0.04, GOLD(), rot=(math.pi / 2, 0, 0), seg=28, rseg=5))
    parts.append(box("hand", (0, by0 - 0.01, rz + 1.03), (0.03, 0.01, 0.2), BODY(), col=0x141418))
    parts.append(box("hand", (0.06, by0 - 0.01, rz + 0.95), (0.14, 0.01, 0.03), BODY(), col=0x141418))
    parts.append(lathe("spire", [(0.0, 1.3), (0.1, 1.1), (0.55, 0.15), (0.85, 0.0), (0.0, 0.0)], GLOSS(), seg=4, c=(0, (by0 + by1) / 2, rz + 1.5), col=0xD8202C, smooth=False))
    parts.append(star("tstar", (0, (by0 + by1) / 2, rz + 3.0), 0.28, GOLD(), depth=0.1))
    # the pole: striped, a gold globe on top
    px = W / 2 - 0.35
    o = cyl("pole", (px, py0 + 0.5, 0.3 + 2.0), 0.13, 4.0, GLOSS(), 20)
    stripes(o, RED, WHITE, 0.3, lambda p: p.z * 1.0 + math.atan2(p.y - (py0 + 0.5), p.x - px) / math.pi * 0.3)
    parts.append(o)
    parts.append(sphere("globe", (px, py0 + 0.5, 0.3 + 4.25), 0.3, GOLD(), seg=24, rings=14))
    parts.append(torus("globering", (px, py0 + 0.5, 0.3 + 4.25), 0.36, 0.025, GOLD(), seg=28, rseg=5, rot=(0.4, 0.3, 0)))
    # lights over the front and down the tower
    parts += bulbs_line((-bw / 2 - 0.3, by0 - 0.6, rz - 0.04), (bw / 2 + 0.3, by0 - 0.6, rz - 0.04), sag=0.1, step=0.28)
    parts += bulbs_line((-0.6, by0 - 0.02, rz + 1.5), (0.6, by0 - 0.02, rz + 1.5), sag=0.06, step=0.2)
    # presents stacked on the platform, lanterns
    for k, (x, y, s, col, rib) in enumerate([(-2.0, 1.8, 0.42, 0xD8202C, 0xFFD040), (-1.6, 1.85, 0.34, 0x1F8A4A, 0xF6F2EA), (-1.8, 1.82, 0.28, 0x2457C8, 0xFFD040)]):
        parts += present((x, y, 0.3 + (0.42 if k == 2 else 0)), (s, s, s * 0.85), col, rib, 0.3 * k)
    for sx in (-1, 1):
        x = sx * (W / 2 - 0.9)
        parts.append(cyl("lpost", (x, py0 + 0.3, 0.3 + 0.8), 0.04, 1.6, IRON(), 8, col=0x1E2A24))
        parts.append(box("lamp", (x, py0 + 0.3, 0.3 + 1.7), (0.2, 0.2, 0.26), WARM()))
        parts.append(lathe("lcap", [(0.0, 0.18), (0.05, 0.16), (0.17, 0.02), (0.17, 0.0), (0.0, 0.0)], IRON(), seg=12, c=(x, py0 + 0.3, 0.3 + 1.83), col=0x1E2A24))
    export_parts("northpole", [("body", list(set(parts + scene_meshes())), None)])


# ── the trestle bridge: a tile's span (5 m along X) of deck on timber trestles standing in the river, stone footings,
# a rail on each side with snow on it. The deck's top is at Z = 0 (the track's bed); the river bed far below ──
def bridge():
    reset()
    p = []
    L = 4.0
    p.append(box("deck", (0, 0, -0.12), (L, 2.0, 0.2), BODY(), bevel=0.02, col=0x6A4024))
    for k in range(12):
        x = -L / 2 + 0.17 + k * (L - 0.34) / 11
        p.append(box("plank", (x, 0, -0.01), (0.2, 2.1, 0.03), BODY(), bevel=0.01, col=0x7A5030 if k % 2 else 0x6A4628))
    for sy in (-1, 1):
        p.append(box("beam", (0, sy * 0.9, -0.38), (L, 0.18, 0.34), BODY(), bevel=0.02, col=0x5A3820))
        for x in (-L / 2 + 0.1, 0, L / 2 - 0.1):
            p.append(box("railpost", (x, sy * 1.0, 0.42), (0.1, 0.1, 0.8), BODY(), bevel=0.02, col=0x7A5030))
        p.append(box("handrail", (0, sy * 1.0, 0.82), (L, 0.1, 0.08), BODY(), bevel=0.02, col=0x7A5030))
        p.append(snow_on(-L / 2, L / 2, sy * 1.0 - 0.06, sy * 1.0 + 0.06, 0.86, 0.04, seed=40 + sy))
        p.append(tube("brace", [(-L / 2 + 0.1, sy * 1.0, 0.0), (0, sy * 1.0, 0.75)], 0.035, BODY(), seg=6, col=0x6A4024))
        p.append(tube("brace", [(L / 2 - 0.1, sy * 1.0, 0.0), (0, sy * 1.0, 0.75)], 0.035, BODY(), seg=6, col=0x6A4024))
    # one trestle bent in the middle of the span, its feet in a stone footing under the water
    for sy in (-1, 1):
        p.append(tube("leg", [(0, sy * 0.95, -0.5), (0, sy * 1.15, -2.4)], 0.09, BODY(), seg=8, col=0x5A3820))
    p.append(tube("cross", [(0, -1.05, -0.8), (0, 1.1, -2.0)], 0.05, BODY(), seg=6, col=0x5A3820))
    p.append(tube("cross", [(0, 1.05, -0.8), (0, -1.1, -2.0)], 0.05, BODY(), seg=6, col=0x5A3820))
    p.append(box("cap", (0, 0, -0.55), (0.3, 2.3, 0.2), BODY(), bevel=0.02, col=0x5A3820))
    o = box("footing", (0, 0, -2.4), (0.8, 2.8, 0.5), BODY(), bevel=0.08)
    colorize(o, lambda q, n: tuple(v * (0.75 + 0.45 * fbm(q.x * 6, q.y * 6, q.z * 6, 7)) for v in srgb(STONE)))
    p.append(o)
    # lanterns on the handrail posts in the middle
    for sy in (-1, 1):
        p.append(box("lamp", (0, sy * 1.0, 0.98), (0.14, 0.14, 0.18), WARM()))
        p.append(box("lampcap", (0, sy * 1.0, 1.1), (0.18, 0.18, 0.04), IRON(), bevel=0.01, col=0x1E2A24))
    export_parts("bridge", [("body", list(set(p + scene_meshes())), None)])


def o_is_wall(q):
    return abs(q.x) > 1.65 or q.z > 2.7


# ── the tunnel portal: a stone arch facing -Y, a dark mouth, a keystone, snow on the top, a garland over the arch ──
def portal():
    reset()
    p = []
    stones = []
    W, H, R = 1.15, 1.5, 1.15  # the mouth's half width, its walls' height, the arch's radius
    # the face: blocks round the arch
    n = 11
    for k in range(n):
        a0, a1 = math.pi * k / n, math.pi * (k + 1) / n
        am = (a0 + a1) / 2
        r0, r1 = R, R + 0.45
        prof = [(math.cos(a0) * r0, H + math.sin(a0) * r0), (math.cos(a0) * r1, H + math.sin(a0) * r1), (math.cos(a1) * r1, H + math.sin(a1) * r1), (math.cos(a1) * r0, H + math.sin(a1) * r0)]
        o = prism("vous", prof, 0.5, BODY(), y0=-0.25)
        stones.append(o)
    for sx in (-1, 1):
        for k in range(4):
            o = box("jamb", (sx * (W + 0.24), 0, 0.2 + k * 0.38), (0.46, 0.5, 0.36), BODY(), bevel=0.04)
            stones.append(o)
    stones.append(box("key", (0, -0.05, H + R + 0.22), (0.38, 0.56, 0.5), BODY(), bevel=0.04))
    # the wall the arch is set in, with the arch's hole through it: two piers and a spandrel over the arch
    ro = R + 0.45
    walls = [box("pier", (sx * (2.2 + W + 0.45) / 2, 0.2, 1.6), (2.2 - W - 0.45, 0.4, 3.2), BODY(), bevel=0.04) for sx in (-1, 1)]
    top = [(-2.2, 3.2), (2.2, 3.2), (2.2, H)] + [(math.cos(math.pi * k / 16) * ro, H + math.sin(math.pi * k / 16) * ro) for k in range(0, 17)] + [(-2.2, H)]
    walls.append(prism("spandrel", top, 0.4, BODY(), y0=0.0))
    # each stone its own shade of warm grey, a dark line of mortar round it
    for i, o in enumerate(stones + walls):
        tone = 0.78 + 0.3 * h01(i, 17)
        colorize(o, lambda q, n, tone=tone: tuple(v * tone * (0.82 + 0.3 * fbm(q.x * 4, q.y * 4, q.z * 4, 9)) * (0.72 if (abs(math.sin(q.z * 7.5)) < 0.09 and o_is_wall(q)) else 1.0) for v in srgb(0x9A9086)))
    p += stones + walls
    # the mouth: a dark tube going in
    prof = [(-W, 0), (W, 0)] + [(math.cos(math.pi * k / 16) * R, H + math.sin(math.pi * k / 16) * R) for k in range(17)]
    o = prism("mouth", [(-W, 0), (W, 0), (W, H)] + [(math.cos(math.pi * k / 16) * R, H + math.sin(math.pi * k / 16) * R) for k in range(1, 16)] + [(-W, H)], 0.02, BODY(), y0=1.6)
    solid(o, 0x050506, var=0)
    p.append(o)
    # the lining: the arch's inside carried back into the dark (open at the face)
    ring = [(-W, 0), (-W, H)] + [(math.cos(math.pi * (16 - k) / 16) * R, H + math.sin(math.pi * (16 - k) / 16) * R) for k in range(1, 16)] + [(W, H), (W, 0)]
    bm = bmesh.new()
    a = [bm.verts.new((x, -0.25, z)) for x, z in ring]
    b2 = [bm.verts.new((x, 1.6, z)) for x, z in ring]
    for k in range(len(ring) - 1):
        bm.faces.new((a[k + 1], a[k], b2[k], b2[k + 1]))
    lo = obj_from_bm("lining", bm, BODY())
    colorize(lo, lambda q, n: tuple(v * max(0.05, 1 - (q.y + 0.25) / 1.2) for v in srgb(0x4A4540)))
    p.append(lo)
    p.append(snow_on(-2.2, 2.2, -0.05, 0.4, 3.2, 0.14, seed=50))
    p.append(snow_on(-0.8, 0.8, -0.35, 0.25, H + R + 0.47, 0.1, seed=51))
    arc = [(math.cos(math.pi * k / 14) * (R + 0.5), -0.3, H + math.sin(math.pi * k / 14) * (R + 0.5)) for k in range(15)]
    garland(arc, 0.07)
    for k in range(0, 15, 2):
        q = arc[k]
        p.append(sphere("bulb", (q[0], q[1] - 0.06, q[2] - 0.06), 0.045, BULB(k // 2), seg=6, rings=4))
    export_parts("portal", [("body", list(set(p + scene_meshes())), None)])


# ── the switch stand: a little post beside the track with a lever (its own node, the game throws it) and a round
# target (red one side, green the other) ──
def switchstand():
    reset()
    base = [box("base", (0, 0, 0.08), (0.36, 0.36, 0.16), IRON(), bevel=0.02, col=0x2A2A30),
            cyl("post", (0, 0, 0.55), 0.05, 0.85, IRON(), 10, col=0x2A2A30),
            cyl("target", (0, 0, 1.0), 0.18, 0.04, GLOSS(), 24, rot=(math.pi / 2, 0, 0), col=0xD8202C),
            torus("tring", (0, 0, 1.0), 0.18, 0.02, GOLD(), rot=(math.pi / 2, 0, 0), seg=24, rseg=5),
            cyl("lampx", (0, 0, 1.22), 0.07, 0.12, WARM(), 12),
            cyl("lampcap", (0, 0, 1.31), 0.09, 0.04, GOLD(), 12)]
    lever = [tube("lever", [(0, 0, 0), (0, -0.1, 0.55)], 0.03, GLOSS(), seg=8, col=0xD8202C),
             sphere("grip", (0, -0.1, 0.58), 0.06, GLOSS(), seg=10, rings=6, col=0xF6F2EA)]
    for o in lever:
        o.location.x += 0.22
        o.location.z += 0.16
        apply_tf(o)
    base.append(box("pivot", (0.22, 0, 0.16), (0.08, 0.14, 0.1), IRON(), bevel=0.02, col=0x2A2A30))
    export_parts("switchstand", [("body", base, None), ("lever", lever, (0.22, 0, 0.16))])


# ── the crate of track: a slatted crate of rails and sleepers with a big red bow ──
def crate():
    reset()
    p = []
    for k in range(4):
        z = 0.08 + k * 0.14
        for sy in (-1, 1):
            p.append(box("slat", (0, sy * 0.4, z), (1.1, 0.04, 0.1), BODY(), bevel=0.01, col=0xB07A40))
        for sx in (-1, 1):
            p.append(box("slat", (sx * 0.53, 0, z), (0.04, 0.84, 0.1), BODY(), bevel=0.01, col=0xB07A40))
    for sx in (-1, 1):
        for sy in (-1, 1):
            p.append(box("cpost", (sx * 0.53, sy * 0.4, 0.3), (0.07, 0.07, 0.6), BODY(), bevel=0.01, col=0x8A5A30))
    p.append(box("bottom", (0, 0, 0.03), (1.1, 0.84, 0.06), BODY(), col=0x8A5A30))
    for k in range(5):
        p.append(box("sleeper", (0, -0.3 + k * 0.15, 0.55 + (k % 2) * 0.05), (1.0, 0.12, 0.08), BODY(), bevel=0.01, rot=(0, 0, 0.05 * (k - 2)), col=0x6A4024))
    for sx in (-1, 1):
        p.append(box("rail", (sx * 0.25, 0, 0.68), (0.06, 1.2, 0.08), STEEL(), bevel=0.01))
    p.append(box("ribbon", (0, 0, 0.36), (1.14, 0.12, 0.74), GLOSS(), col=RED))
    p.append(box("ribbon", (0, 0, 0.36), (0.12, 0.88, 0.74), GLOSS(), col=RED))
    p += bow((0, 0, 0.8), 2.2, col=RED)
    p.append(snow_on(-0.5, 0.5, -0.38, 0.38, 0.74, 0.04, seed=60))
    export_parts("crate", [("body", list(set(p + scene_meshes())), None)])


# ── the buffer stop at the end of the goal's line: two posts, a beam with two buffers, a red lamp ──
def bufferstop():
    reset()
    p = []
    for sx in (-1, 1):
        p.append(box("post", (sx * 0.5, 0, 0.45), (0.14, 0.14, 0.9), BODY(), bevel=0.02, col=0x5A3820))
        p.append(tube("strut", [(sx * 0.5, 0.0, 0.85), (sx * 0.5, 0.75, 0.05)], 0.05, IRON(), seg=6, col=0x2A2A30))
        p.append(cyl("buf", (sx * 0.45, -0.14, 0.62), 0.06, 0.16, IRON(), 12, rot=(math.pi / 2, 0, 0), col=0x2A2A30))
        p.append(cyl("bufhead", (sx * 0.45, -0.23, 0.62), 0.1, 0.03, STEEL(), 16, rot=(math.pi / 2, 0, 0)))
    o = box("beam", (0, -0.05, 0.62), (1.4, 0.16, 0.3), GLOSS(), bevel=0.03)
    stripes(o, RED, WHITE, 0.2, lambda q: q.x + q.z)
    p.append(o)
    p.append(box("lamp", (0, -0.05, 0.92), (0.16, 0.16, 0.2), BULB(0)))
    p.append(box("lampcap", (0, -0.05, 1.04), (0.2, 0.2, 0.04), IRON(), bevel=0.01, col=0x2A2A30))
    p.append(snow_on(-0.7, 0.7, -0.13, 0.03, 0.77, 0.04, seed=61))
    export_parts("bufferstop", [("body", list(set(p + scene_meshes())), None)])


# ── rocks: a cluster of lumpy grey boulders, snow lying on their tops ──
def rocks():
    reset()
    p = []
    for k, (x, y, r, sz) in enumerate([(0.0, 0.0, 0.85, 0.75), (0.9, 0.4, 0.55, 0.7), (-0.75, 0.55, 0.5, 0.65), (0.35, -0.8, 0.42, 0.6), (-0.4, -0.6, 0.3, 0.7)]):
        o = sphere("rock", (x, y, r * sz * 0.55), r, BODY(), scale=(1.1, 0.95, sz), seg=18, rings=10, lump=0.22, lump_scale=2.0, seed=k + 3)
        colorize(o, lambda q, n: (0.86, 0.91, 1.0) if n.z > 0.62 + 0.15 * fbm(q.x * 3, q.y * 3, q.z * 3, 2) else tuple(v * (0.7 + 0.5 * fbm(q.x * 5, q.y * 5, q.z * 5, 8)) for v in srgb(0x7E7A76)))
        p.append(o)
    export_parts("rocks", [("body", p, None)])


BUILDERS = {
    "engine": engine, "tender": tender, "wagon_presents": wagon_presents, "wagon_teddy": wagon_teddy, "wagon_horse": wagon_horse,
    "wagon_tree": wagon_tree, "wagon_candy": wagon_candy, "caboose": caboose, "station": station, "goal": goal,
    "northpole": northpole, "bridge": bridge, "portal": portal, "switchstand": switchstand, "crate": crate, "bufferstop": bufferstop, "rocks": rocks,
}
for name, fn in BUILDERS.items():
    if ONLY and name not in ONLY:
        continue
    fn()
print("models done")
