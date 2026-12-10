# Builds Lantern Choir's houses and its hand lantern into games/carols/assets/models: sleigh's models.py (the same
# repository, MIT), with each house's door its own object (Door, hinged on its left edge) in front of a warm lit
# doorway (Inside), each window's glass its own material (Glow1, Glow2, ... bottom row first) so the game lights the
# windows one by one, and a carolling lantern on a short pole (hand_lantern).
#
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#     --python /abs/path/games/sleigh/tools/blender/models.py -- /abs/path/games/sleigh/assets/models [name ...]
#
# Blender's own scripting language is the only way to drive it headless; nothing else in the game uses it.
# Units are metres. Blender faces -Y (the front of a house, the camera side), glTF exports that as +Z; Blender +X is
# the game's +X (the way the street runs). Materials the game recolours per instance are named Wall, Roof, Trim2,
# Paint and Wrap; Glow (windows), Bulb* (string lights) and Lamp are emissive and the game sets their strength.
# Empties mark the spots the game reads: ChimneyTop, Doorstep, RoofPeak, EaveL, EaveR, TreeStar.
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

# ── deterministic noise (no random module state) ──


def h01(*k):
    x = 0
    for v in k:
        x = (x * 1103515245 + int(v * 1000) + 12345) & 0x7FFFFFFF
    x ^= x >> 13
    x = (x * 1274126177) & 0x7FFFFFFF
    return (x & 0xFFFF) / 65535.0


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    MATS.clear()
    WIN[0] = 0


WIN = [0]


def M_window():
    WIN[0] += 1
    return mat("Glow%d" % WIN[0], srgb(0xFFD58A), 0.5, 0, srgb(0xFFC872), 2.5)


MATS = {}


def mat(name, rgb, rough=0.85, metal=0.0, emit=None, strength=1.0, alpha=1.0):
    if name in MATS:
        return MATS[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (emit[0], emit[1], emit[2], 1)
        b.inputs["Emission Strength"].default_value = strength
    if alpha < 1:
        b.inputs["Alpha"].default_value = alpha
    MATS[name] = m
    return m


def srgb(hexv):
    def c(v):
        v /= 255.0
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return (c((hexv >> 16) & 255), c((hexv >> 8) & 255), c(hexv & 255))


# shared palette
def M_snow():
    return mat("Snow", srgb(0xF4F8FF), 0.92)


def M_trim():
    return mat("Trim", srgb(0xF6F1E6), 0.8)


def M_brick():
    return mat("Brick", srgb(0x9C4636), 0.95)


def M_wood():
    return mat("Wood", srgb(0x6B4426), 0.9)


def M_dark():
    return mat("Iron", srgb(0x23262E), 0.5, 0.6)


def M_gold():
    return mat("Gold", srgb(0xE8B64A), 0.3, 1.0)


def M_glow():
    return mat("Glow", srgb(0xFFD58A), 0.5, 0, srgb(0xFFC872), 2.5)


def M_green():
    return mat("Pine", srgb(0x1F5A3A), 0.9)


def M_red():
    return mat("Berry", srgb(0xC8202C), 0.6)


BULBS = [("BulbR", 0xFF3B3B), ("BulbG", 0x3BFF6A), ("BulbB", 0x4A8BFF), ("BulbY", 0xFFD23B)]


def M_bulb(i):
    n, c = BULBS[i % 4]
    return mat(n, srgb(c), 0.4, 0, srgb(c), 4.0)


# ── object helpers ──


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


def box(name, c, s, m, rot=(0, 0, 0), bevel=0.0, seg=1):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * s[0], v.co.y * s[1], v.co.z * s[2]))
    o = obj_from_bm(name, bm, m)
    o.rotation_euler = rot
    o.location = c
    if bevel > 0:
        b = o.modifiers.new("bev", "BEVEL")
        b.width = bevel
        b.segments = seg
        b.limit_method = "ANGLE"
    return o


def cyl(name, c, r, h, m, verts=16, r2=None, rot=(0, 0, 0), smooth=True, cap=True):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=cap, cap_tris=False, segments=verts, radius1=r, radius2=r if r2 is None else r2, depth=h)
    o = obj_from_bm(name, bm, m, smooth)
    o.rotation_euler = rot
    o.location = c
    if smooth:
        o.data.shade_auto_smooth(angle=math.radians(50)) if hasattr(o.data, "shade_auto_smooth") else None
    return o


def sphere(name, c, r, m, scale=(1, 1, 1), seg=20, rings=12, rot=(0, 0, 0)):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=r)
    for v in bm.verts:
        v.co = Vector((v.co.x * scale[0], v.co.y * scale[1], v.co.z * scale[2]))
    o = obj_from_bm(name, bm, m, True)
    o.location = c
    o.rotation_euler = rot
    return o


def torus(name, c, R, r, m, scale=(1, 1, 1), rot=(0, 0, 0), seg=24, rseg=8):
    bm = bmesh.new()
    for i in range(seg):
        a = 2 * math.pi * i / seg
        for j in range(rseg):
            b = 2 * math.pi * j / rseg
            x = (R + r * math.cos(b)) * math.cos(a)
            y = (R + r * math.cos(b)) * math.sin(a)
            z = r * math.sin(b)
            bm.verts.new((x * scale[0], y * scale[1], z * scale[2]))
    bm.verts.ensure_lookup_table()
    for i in range(seg):
        for j in range(rseg):
            a = i * rseg + j
            b = ((i + 1) % seg) * rseg + j
            c2 = ((i + 1) % seg) * rseg + (j + 1) % rseg
            d = i * rseg + (j + 1) % rseg
            bm.faces.new((bm.verts[a], bm.verts[b], bm.verts[c2], bm.verts[d]))
    o = obj_from_bm(name, bm, m, True)
    o.location = c
    o.rotation_euler = rot
    return o


def tube(name, pts, r, m, seg=8, r_end=None):
    """A smooth tube along a polyline of points (antlers, runners, ropes, rails)."""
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
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    return obj_from_bm(name, bm, m, True)


def bent_tube(name, p0, p1, p2, r, m, seg=12, steps=14, r_end=None):
    """A tube along a smooth bend (a quadratic curve from p0 toward p1 to p2: an arm at the elbow), its rings carried
    along the curve without twisting (parallel transport), so the bend is round with no kink."""
    p0, p1, p2 = Vector(p0), Vector(p1), Vector(p2)
    pts, tans = [], []
    for i in range(steps + 1):
        u = i / steps
        pts.append(p0 * (1 - u) ** 2 + p1 * 2 * u * (1 - u) + p2 * u * u)
        tans.append(((p1 - p0) * 2 * (1 - u) + (p2 - p1) * 2 * u).normalized())
    up = Vector((0, 0, 1)) if abs(tans[0].z) < 0.9 else Vector((1, 0, 0))
    a = tans[0].cross(up).normalized()
    bm = bmesh.new()
    rings = []
    for i, p in enumerate(pts):
        t = tans[i]
        if i:
            a = (a - t * a.dot(t)).normalized()  # carry the frame on: no twist from ring to ring
        b = t.cross(a).normalized()
        rr = r if r_end is None else r + (r_end - r) * i / steps
        rings.append([bm.verts.new(p + (a * math.cos(2 * math.pi * j / seg) + b * math.sin(2 * math.pi * j / seg)) * rr) for j in range(seg)])
    for i in range(steps):
        for j in range(seg):
            bm.faces.new((rings[i][j], rings[i + 1][j], rings[i + 1][(j + 1) % seg], rings[i][(j + 1) % seg]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    return obj_from_bm(name, bm, m, True)


def prism(name, profile, depth, m, y0=None, bevel=0.0):
    """A shape in the XZ plane (list of (x, z)) extruded along Y, centred on y = 0 (or from y0)."""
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
    if bevel > 0:
        b = o.modifiers.new("bev", "BEVEL")
        b.width = bevel
        b.segments = 2
        b.limit_method = "ANGLE"
    return o


def metaballs(name, elems, m, res=0.06, thresh=0.6):
    """Organic shapes: a metaball cluster converted to a mesh. elems: (pos, radius, (sx, sy, sz))."""
    mb = bpy.data.metaballs.new(name)
    mb.resolution = res
    mb.render_resolution = res
    mb.threshold = thresh
    for e in elems:
        el = mb.elements.new()
        el.co = e[0]
        el.radius = e[1]
        if len(e) > 2:
            el.type = "ELLIPSOID"
            el.size_x, el.size_y, el.size_z = e[2]
    o = bpy.data.objects.new(name, mb)
    bpy.context.collection.objects.link(o)
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.convert(target="MESH")
    o = bpy.context.view_layer.objects.active
    o.name = name
    dec = o.modifiers.new("dec", "DECIMATE")
    dec.ratio = 0.5
    bpy.ops.object.modifier_apply(modifier="dec")
    return finish(o, m, True)


def snow_slab(name, x0, x1, y0, y1, z, thick, m=None, drip=0.12, slope=None):
    """A soft, lumpy snow layer over a rectangle (with drips over its long front and back edges). slope: (axis, dz per m)."""
    bm = bmesh.new()
    nx, ny = max(4, int((x1 - x0) / 0.25)), max(3, int((y1 - y0) / 0.25))
    grid = []
    for j in range(ny + 1):
        row = []
        for i in range(nx + 1):
            x = x0 + (x1 - x0) * i / nx
            y = y0 + (y1 - y0) * j / ny
            edge = min(i, nx - i, j, ny - j)
            lump = 0.35 + 0.65 * h01(i, j, 7)
            top = z + thick * (1.0 if edge > 1 else (0.55 if edge == 1 else 0.15)) * (0.75 + 0.25 * lump)
            row.append(bm.verts.new((x, y, top)))
        grid.append(row)
    under = []
    for j in range(ny + 1):
        row = []
        for i in range(nx + 1):
            x = x0 + (x1 - x0) * i / nx
            y = y0 + (y1 - y0) * j / ny
            d = 0
            if (j == 0 or j == ny) and h01(i, j, 3) > 0.45:
                d = drip * (0.4 + h01(i, 9, j))
            row.append(bm.verts.new((x, y, z - 0.02 - d)))
        under.append(row)
    for j in range(ny):
        for i in range(nx):
            bm.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
            bm.faces.new((under[j][i], under[j + 1][i], under[j + 1][i + 1], under[j][i + 1]))
    for i in range(nx):
        bm.faces.new((under[0][i], under[0][i + 1], grid[0][i + 1], grid[0][i]))
        bm.faces.new((grid[ny][i], grid[ny][i + 1], under[ny][i + 1], under[ny][i]))
    for j in range(ny):
        bm.faces.new((grid[j][0], grid[j + 1][0], under[j + 1][0], under[j][0]))
        bm.faces.new((under[j][nx], under[j + 1][nx], grid[j + 1][nx], grid[j][nx]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    o = obj_from_bm(name, bm, m or M_snow(), True)
    if slope:
        pass
    return o


def empty(name, loc):
    e = bpy.data.objects.new(name, None)
    e.location = loc
    bpy.context.collection.objects.link(e)
    return e


def transform(o, mtx):
    o.matrix_world = mtx @ o.matrix_world


def group_apply(objs, mtx):
    for o in objs:
        transform(o, mtx)


def export(name, join=True, keep=()):
    """Join every mesh not named in keep into one object (one draw a material), then write <name>.glb."""
    bpy.ops.object.select_all(action="DESELECT")
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.name not in keep and not o.parent]
    for o in bpy.context.scene.objects:
        if o.type == "MESH":
            bpy.context.view_layer.objects.active = o
            for mod in list(o.modifiers):
                o.select_set(True)
                bpy.ops.object.modifier_apply(modifier=mod.name)
                o.select_set(False)
    if join and len(meshes) > 1:
        bpy.ops.object.select_all(action="DESELECT")
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        bpy.ops.object.join()
        bpy.context.view_layer.objects.active.name = name
    bpy.ops.object.select_all(action="SELECT")
    path = os.path.join(OUT, name + ".glb")
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
                              export_extras=False, export_cameras=False, export_lights=False)
    tris = sum(len(p.vertices) - 2 for o in bpy.context.scene.objects if o.type == "MESH" for p in o.data.polygons)
    print("wrote", path, "tris", tris)


# ── house parts ──


def gable_roof(w, d, wall_h, rise, over=0.45, over_d=0.35, m=None, snow=True, prefix="r"):
    """A gabled roof running along X (ridge along X, slopes front and back), with fascia trim, snow and drips."""
    m = m or mat("Roof", srgb(0x4E5A78), 0.8)
    hw, hd = w / 2 + over, d / 2 + over_d
    t = 0.16
    # two sloped slabs
    objs = []
    slope_len = math.hypot(hd, rise)
    ang = math.atan2(rise, hd)
    for side in (-1, 1):
        s = box(prefix + "slab%d" % side, (0, side * hd / 2, wall_h + rise / 2), (2 * hw, slope_len + 0.08, t), m, rot=(-side * ang, 0, 0), bevel=0.03)
        objs.append(s)
        if snow:
            sn = snow_slab(prefix + "snow%d" % side, -hw + 0.05, hw - 0.05, -slope_len / 2 + 0.02, slope_len / 2 + 0.1, t / 2, 0.16, drip=0.18)
            # orient: local y runs down the slope (front side = -y in Blender is the camera side)
            sn.rotation_euler = (-side * ang, 0, 0)
            sn.location = (0, side * hd / 2, wall_h + rise / 2)
            objs.append(sn)
    # gable trim boards along the roof edges (fascia) at both ends
    for ex in (-hw, hw):
        for side in (-1, 1):
            f = box(prefix + "fascia", (ex, side * hd / 2, wall_h + rise / 2 + 0.02), (0.1, slope_len + 0.1, 0.24), M_trim(), rot=(-side * ang, 0, 0))
            objs.append(f)
    # eave boards (front and back)
    for side in (-1, 1):
        objs.append(box(prefix + "eave", (0, side * (hd - 0.02), wall_h - 0.02), (2 * hw, 0.1, 0.22), M_trim()))
    # ridge cap of snow
    objs.append(cyl(prefix + "ridge", (0, 0, wall_h + rise + 0.08), 0.2, 2 * hw - 0.1, M_snow(), 12, rot=(0, math.pi / 2, 0)))
    return objs, hw, hd


def gable_wall(w, d, wall_h, rise, m):
    """The house body: walls plus the triangular gable ends (one prism)."""
    prof = [(-w / 2, 0), (w / 2, 0), (w / 2, wall_h), (0.0, wall_h + rise), (-w / 2, wall_h)]
    # profile is in XZ: rotate so the gable faces the ends (X): build along Y instead
    return prism("walls", [(-d / 2, 0), (d / 2, 0), (d / 2, wall_h), (0, wall_h + rise), (-d / 2, wall_h)], w, m)


def walls_with_gable_ends(w, d, wall_h, rise, m):
    o = prism("walls", [(-d / 2, 0), (d / 2, 0), (d / 2, wall_h), (0, wall_h + rise), (-d / 2, wall_h)], w, m, y0=-w / 2)
    # prism built in XZ extruded along Y; turn it so X is the street: rotate -90 about Z
    o.rotation_euler = (0, 0, math.radians(90))
    return o


def window(x, z, front_y, ww=0.9, wh=1.2, shutters=True, flower=False, name="win"):
    objs = []
    fy = front_y - 0.02
    objs.append(box(name + "frame", (x, fy, z), (ww + 0.18, 0.12, wh + 0.18), M_trim(), bevel=0.02))
    objs.append(box(name + "glass", (x, fy - 0.07, z), (ww, 0.02, wh), M_window()))
    objs.append(box(name + "mv", (x, fy - 0.09, z), (0.06, 0.04, wh), M_trim()))
    objs.append(box(name + "mh", (x, fy - 0.09, z + wh * 0.1), (ww, 0.04, 0.06), M_trim()))
    objs.append(box(name + "sill", (x, fy - 0.12, z - wh / 2 - 0.1), (ww + 0.34, 0.26, 0.08), M_trim()))
    objs.append(snow_slab(name + "sillsnow", x - ww / 2 - 0.12, x + ww / 2 + 0.12, fy - 0.24, fy - 0.02, z - wh / 2 - 0.06, 0.08, drip=0.05))
    objs.append(snow_slab(name + "topsnow", x - ww / 2 - 0.1, x + ww / 2 + 0.1, fy - 0.12, fy + 0.02, z + wh / 2 + 0.09, 0.07, drip=0.04))
    if shutters:
        for s in (-1, 1):
            objs.append(box(name + "shut", (x + s * (ww / 2 + 0.24), fy - 0.03, z), (0.3, 0.06, wh + 0.1), mat("Trim2", srgb(0x2E6B57), 0.8), bevel=0.015))
            for k in range(4):
                objs.append(box(name + "slat", (x + s * (ww / 2 + 0.24), fy - 0.07, z - wh / 2 + 0.2 + k * (wh - 0.3) / 3), (0.24, 0.03, 0.05), mat("Trim2", srgb(0x2E6B57), 0.8)))
    if flower:
        objs.append(box(name + "box", (x, fy - 0.22, z - wh / 2 - 0.24), (ww + 0.2, 0.26, 0.22), M_wood()))
        objs.append(snow_slab(name + "boxsnow", x - ww / 2 - 0.1, x + ww / 2 + 0.1, fy - 0.35, fy - 0.09, z - wh / 2 - 0.13, 0.1, drip=0.03))
        for k in range(5):
            objs.append(sphere(name + "holly", (x - ww / 2 + k * ww / 4, fy - 0.22, z - wh / 2 - 0.08), 0.09, M_green(), seg=8, rings=6))
            objs.append(sphere(name + "berry", (x - ww / 2 + k * ww / 4 + 0.05, fy - 0.3, z - wh / 2 - 0.05), 0.035, M_red(), seg=6, rings=4))
    return objs


def wreath(x, z, y, r=0.32):
    # k scales the trim with the wreath: a small wreath (a lamp post's) keeps a small bow
    k = r / 0.32
    objs = [torus("wreath", (x, y, z), r, 0.1 * max(k, 0.6), M_green(), rot=(math.pi / 2, 0, 0), seg=20, rseg=8)]
    for i in range(10):
        a = 2 * math.pi * i / 10
        objs.append(sphere("wberry", (x + r * math.cos(a), y - 0.08 * max(k, 0.6), z + r * math.sin(a)), 0.045 * max(k, 0.6), M_red() if i % 2 else M_gold(), seg=6, rings=4))
    bow = mat("Bow", srgb(0xD8202E), 0.55)
    bz = z - r + 0.02 * k
    by = y - 0.1 * max(k, 0.6)
    for s in (-1, 1):
        # loops tip up and out from the knot; tails hang down and splay out (an upright bow, not a V)
        objs.append(sphere("bowl", (x + s * 0.1 * k, by, bz + 0.025 * k), 0.08 * k, bow, scale=(1.25, 0.5, 0.75), seg=10, rings=6, rot=(0, -s * 0.35, 0)))
        objs.append(box("bowtail", (x + s * 0.05 * k, by, bz - 0.13 * k), (0.06 * k, 0.025 * k, 0.2 * k), bow, rot=(0, -s * 0.3, 0)))
    objs.append(sphere("bowk", (x, by - 0.02 * k, bz), 0.05 * k, bow, seg=8, rings=6))
    return objs


def door(x, front_y, wreathed=True, color=0x8E2230):
    objs = []
    fy = front_y - 0.02
    dm = mat("Door", srgb(color), 0.6)
    # the frame round a recess, the warm room seen through it when the door opens
    for s in (-1, 1):
        objs.append(box("doorjamb", (x + s * 0.59, fy - 0.03, 1.15), (0.12, 0.2, 2.35), M_trim(), bevel=0.02))
    objs.append(box("doorhead", (x, fy - 0.03, 2.27), (1.3, 0.2, 0.12), M_trim(), bevel=0.02))
    objs.append(box("Inside", (x, fy + 0.02, 1.08), (1.08, 0.02, 2.16), mat("Inside", srgb(0xFFC27A), 0.5, 0, srgb(0xFFB060), 3.0)))
    objs.append(box("hallrug", (x, fy + 0.01, 0.06), (0.9, 0.02, 0.05), mat("Rug", srgb(0xA03030), 0.9)))
    objs.append(box("transom", (x, fy - 0.08, 2.42), (0.9, 0.02, 0.14), mat("Transom", srgb(0xFFD58A), 0.5, 0, srgb(0xFFC872), 2.5)))
    # the door: its parts joined into one object, its origin on the hinge (its left edge, seen from the street)
    parts = [box("door", (x, fy - 0.12, 1.08), (1.0, 0.08, 2.12), dm, bevel=0.02)]
    for k in range(2):
        for s in (-1, 1):
            parts.append(box("panel", (x + s * 0.22, fy - 0.17, 0.55 + k * 0.95), (0.36, 0.03, 0.7), dm, bevel=0.015))
    parts.append(sphere("knob", (x + 0.38, fy - 0.2, 1.05), 0.05, M_gold(), seg=8, rings=6))
    if wreathed:
        parts += wreath(x, 1.45, fy - 0.18)
    for o in parts:
        bpy.context.view_layer.objects.active = o
        for mod in list(o.modifiers):
            bpy.ops.object.select_all(action="DESELECT")
            o.select_set(True)
            bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.ops.object.select_all(action="DESELECT")
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    d = bpy.context.view_layer.objects.active
    d.name = "Door"
    bpy.context.scene.cursor.location = (x - 0.5, fy - 0.12, 0.0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    return objs


def porch(x, front_y, wall_h_hint=2.6):
    """Steps, a deck, two posts and a little gabled roof with snow, and a lantern either side of the door."""
    objs = []
    fy = front_y
    objs.append(box("deck", (x, fy - 0.7, 0.18), (2.4, 1.4, 0.36), M_wood(), bevel=0.02))
    objs.append(snow_slab("decksnow", x - 1.2, x - 0.6, fy - 1.4, fy - 0.1, 0.36, 0.05, drip=0.03))
    for k in range(2):
        objs.append(box("step", (x, fy - 1.55 - k * 0.32, 0.12 - k * 0.0), (1.4, 0.34, 0.24 - k * 0.12 + 0.12), M_wood(), bevel=0.02))
    for s in (-1, 1):
        objs.append(cyl("post", (x + s * 1.05, fy - 1.25, 1.35), 0.07, 2.0, M_trim(), 10))
        objs.append(box("lampbox", (x + s * 0.75, fy - 0.1, 1.85), (0.2, 0.2, 0.3), M_dark(), bevel=0.01))
        objs.append(box("lampglass", (x + s * 0.75, fy - 0.12, 1.85), (0.16, 0.22, 0.24), mat("Lamp", srgb(0xFFE2A0), 0.4, 0, srgb(0xFFC36B), 4.0)))
    # porch roof: a shed roof from the wall down over the posts, with snow and drips along its front
    a = math.atan2(0.35, 1.6)
    L = math.hypot(1.6, 0.35)
    objs.append(box("porchroof", (x, fy - 0.8, 2.6), (2.7, L + 0.1, 0.12), mat("Roof", srgb(0x4E5A78), 0.8), rot=(a, 0, 0), bevel=0.02))
    objs.append(box("porchbeam", (x, fy - 1.3, 2.32), (2.4, 0.14, 0.14), M_trim()))
    objs.append(box("porchfascia", (x, fy - 1.62, 2.43), (2.72, 0.08, 0.18), M_trim()))
    sl = snow_slab("porchsnow", -1.3, 1.3, -L / 2 - 0.02, L / 2, 0.05, 0.14, drip=0.14)
    sl.rotation_euler = (a, 0, 0)
    sl.location = (x, fy - 0.8, 2.6)
    objs.append(sl)
    return objs


def icicles(x0, x1, z, y, step=0.22, prefix="ice"):
    """Icicles hanging along an eave, each its own length (deterministic)."""
    objs = []
    ice = mat("Ice", srgb(0xDDEBFF), 0.15, 0.0)
    n = max(2, int((x1 - x0) / step))
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n + (h01(i, x0) - 0.5) * 0.08
        L = 0.12 + 0.38 * h01(i, z, 7) ** 2
        objs.append(cyl(prefix, (x, y, z - L / 2), 0.035 + 0.02 * h01(i, 3), L, ice, 6, r2=0.004))
    return objs


def bulbs_line(x0, x1, z, y, sag=0.12, step=0.34, prefix="bulb"):
    objs = []
    n = max(2, int((x1 - x0) / step))
    wire = []
    for i in range(n + 1):
        t = i / n
        x = x0 + (x1 - x0) * t
        zz = z - sag * math.sin(math.pi * (t * 4 % 1))
        wire.append((x, y, zz))
        if 0 < i < n or True:
            objs.append(sphere(prefix, (x, y - 0.04, zz - 0.09), 0.085, M_bulb(i), scale=(1, 1, 1.35), seg=10, rings=8))
    objs.append(tube("wire", wire, 0.012, M_dark(), seg=4))
    return objs


def chimney(x, y, base_z, top_z, w=0.75):
    objs = []
    h = top_z - base_z
    objs.append(box("chim", (x, y, base_z + h / 2), (w, w, h), M_brick(), bevel=0.02))
    # brick courses: thin mortar lines as slightly inset darker bands
    for k in range(int(h / 0.25)):
        objs.append(box("mortar", (x, y, base_z + 0.12 + k * 0.25), (w + 0.012, w + 0.012, 0.025), mat("Mortar", srgb(0xC9B8A6), 0.95)))
    objs.append(box("crown", (x, y, top_z + 0.06), (w + 0.2, w + 0.2, 0.14), mat("Stone", srgb(0x8A8F99), 0.9), bevel=0.02))
    # snow ring on the crown, leaving the flue open
    for s in (-1, 1):
        objs.append(snow_slab("chsnow", x - w / 2 - 0.1, x + w / 2 + 0.1, y + s * (w / 2 - 0.05) - 0.1, y + s * (w / 2 - 0.05) + 0.1, top_z + 0.12, 0.1, drip=0.06))
    objs.append(box("flue", (x, y, top_z + 0.1), (w - 0.25, w - 0.25, 0.06), mat("Soot", srgb(0x1A1414), 0.95)))
    empty("ChimneyTop", (x, y, top_z + 0.14))
    return objs


def fence(x0, x1, y, h=0.9):
    objs = []
    n = int((x1 - x0) / 0.32)
    fm = mat("Picket", srgb(0xF2EEE4), 0.8)
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        hh = h + 0.08 * math.sin(i * 1.3)
        objs.append(prism("picket", [(-0.06, 0), (0.06, 0), (0.06, hh), (0, hh + 0.1), (-0.06, hh)], 0.05, fm, y0=y))
        objs[-1].location = (x, 0, 0)
        objs.append(sphere("ptop", (x, y + 0.03, hh + 0.12), 0.06, M_snow(), scale=(1.1, 1, 0.6), seg=8, rings=5))
    for z in (0.3, h - 0.15):
        objs.append(box("rail", ((x0 + x1) / 2, y + 0.08, z), (x1 - x0, 0.05, 0.08), fm))
    objs.append(snow_slab("railsnow", x0, x1, y + 0.05, y + 0.12, h - 0.1, 0.05, drip=0.03))
    return objs


def ground_drift(x0, x1, y0, y1, hgt=0.22):
    return [snow_slab("drift", x0, x1, y0, y1, 0.0, hgt, drip=0.0)]


def house(name, w=6.0, d=5.0, wall_h=3.2, rise=2.4, floors=1, chim_x=1.4, wall=0x2F8F9D, roof=0x50608A, door_x=0.0,
          porch_on=True, door_color=0x8E2230, shop=False, dormer=False):
    reset()
    wm = mat("Wall", srgb(wall), 0.85)
    rm = mat("Roof", srgb(roof), 0.8)
    fy = -d / 2
    objs = []
    body = walls_with_gable_ends(w, d, wall_h, rise, wm)
    # siding: horizontal boards drawn as thin raised strips across the front
    for k in range(int(wall_h / 0.32)):
        objs.append(box("board", (0, fy - 0.006, 0.3 + k * 0.32), (w - 0.1, 0.02, 0.04), wm))
    # corner boards and a stone foundation
    for s in (-1, 1):
        objs.append(box("corner", (s * (w / 2 - 0.02), fy + 0.02, wall_h / 2), (0.16, 0.16, wall_h), M_trim()))
        objs.append(box("cornerb", (s * (w / 2 - 0.02), -fy - 0.02, wall_h / 2), (0.16, 0.16, wall_h), M_trim()))
    objs.append(box("found", (0, 0, 0.15), (w + 0.16, d + 0.16, 0.34), mat("Stone", srgb(0x8A8F99), 0.9), bevel=0.03))
    r_objs, hw, hd = gable_roof(w, d, wall_h, rise, m=rm)
    objs += r_objs
    # windows: ground floor either side of the door, upper floors in a row
    if shop:
        sw = w - 2.4
        objs.append(box("shopwin", (door_x + (1.6 if door_x < 0 else -1.6), fy - 0.02, 1.4), (sw * 0.55, 0.06, 1.6), M_glow()))
        objs.append(box("shopframe", (door_x + (1.6 if door_x < 0 else -1.6), fy, 1.4), (sw * 0.55 + 0.2, 0.08, 1.8), M_trim()))
        # striped awning
        ax = door_x + (1.6 if door_x < 0 else -1.6)
        for k in range(8):
            c = mat("Awning%d" % (k % 2), srgb(0xE23A44 if k % 2 == 0 else 0xF7F3EA), 0.85)
            aw = sw * 0.62 / 8
            a = box("awn", (ax - sw * 0.31 + aw * (k + 0.5), fy - 0.45, 2.55), (aw, 0.95, 0.06), c, rot=(-0.45, 0, 0))
            objs.append(a)
        objs.append(snow_slab("awnsnow", ax - sw * 0.31, ax + sw * 0.31, fy - 0.85, fy - 0.1, 2.6, 0.09, drip=0.08))
    else:
        for s in (-1, 1):
            wx = door_x + s * (w * 0.33)
            if abs(wx) < w / 2 - 0.7:
                objs += window(wx, 1.6, fy, 0.95, 1.25, True, flower=(s < 0))
    for f in range(1, floors):
        for wx in ([-w * 0.28, w * 0.28] if w < 6.5 else [-w * 0.32, 0, w * 0.32]):
            objs += window(wx, 1.6 + f * (wall_h / floors), fy, 0.85, 1.1, True)
    # a round attic window in the gable end is not seen from the street; a dormer is
    if dormer:
        # a dormer standing on the front slope: its face halfway down, a little gable roof with a snow cap
        dx = -chim_x * 0.7
        yf = -hd * 0.5                       # its front face (the camera side)
        zb = wall_h + rise * 0.5 - 0.15      # the slope's height there
        objs.append(box("dormer", (dx, yf * 0.5, zb + 0.55), (1.3, -yf + 0.05, 1.1), wm))
        objs += window(dx, zb + 0.6, yf + 0.02, 0.6, 0.65, False, name="dwin")
        dr = prism("dormerroof", [(-0.85, 0), (0.85, 0), (0, 0.6)], -yf + 0.25, rm, y0=yf - 0.2)
        dr.location = (dx, 0, zb + 1.1)
        objs.append(dr)
        cap = prism("dormercap", [(-0.9, 0.0), (0.9, 0.0), (0, 0.64)], -yf + 0.3, M_snow(), y0=yf - 0.24)
        cap.location = (dx, 0, zb + 1.16)
        objs.append(cap)
    objs += door(door_x, fy, True, door_color)
    if porch_on:
        objs += porch(door_x, fy)
    # string lights along the front eave
    objs += bulbs_line(-hw + 0.2, hw - 0.2, wall_h - 0.16, -hd - 0.06)
    objs += icicles(-hw + 0.1, hw - 0.1, wall_h - 0.22, -hd - 0.02)
    # chimney rises through the back slope, its top well above the ridge
    top = wall_h + rise + 1.0
    base = wall_h + rise * 0.2
    objs += chimney(chim_x, hd * 0.2, base, top)
    # snow banks along the front of the house
    objs += ground_drift(-w / 2 - 0.3, w / 2 + 0.3, fy - 0.6, fy + 0.05, 0.25)
    empty("Doorstep", (door_x, fy - 1.9, 0.3))
    empty("RoofPeak", (0, 0, wall_h + rise + 0.25))
    empty("EaveL", (-hw, 0, wall_h + 0.1))
    empty("EaveR", (hw, 0, wall_h + 0.1))
    export(name, keep=("Door",))


def townhouse(name, w=5.0, d=5.0, h=8.0, wall=0xC95B4B, chim_x=1.3):
    """A tall row house with a flat roof behind a cornice and a chimney stack."""
    reset()
    wm = mat("Wall", srgb(wall), 0.9)
    fy = -d / 2
    objs = [box("body", (0, 0, h / 2), (w, d, h), wm)]
    objs.append(box("found", (0, 0, 0.2), (w + 0.16, d + 0.16, 0.4), mat("Stone", srgb(0x8A8F99), 0.9), bevel=0.03))
    objs.append(box("cornice", (0, fy + d / 2 - 0.0, h + 0.12), (w + 0.5, d + 0.5, 0.3), M_trim(), bevel=0.04))
    objs.append(box("corbel", (0, fy - 0.15, h - 0.2), (w + 0.3, 0.3, 0.25), M_trim()))
    objs.append(snow_slab("roofsnow", -w / 2 - 0.25, w / 2 + 0.25, -d / 2 - 0.25, d / 2 + 0.25, h + 0.27, 0.28, drip=0.04))
    objs.append(box("roof", (0, 0, h + 0.1), (w, d, 0.2), mat("Roof", srgb(0x3D4660), 0.8)))
    floors = int(h / 2.6)
    for f in range(floors):
        z = 1.7 + f * 2.5
        for wx in (-w * 0.27, w * 0.27):
            if f == 0 and wx > 0:
                continue
            objs += window(wx, z, fy, 0.9, 1.3, f > 0, flower=(f == 1))
    objs += door(w * 0.27, fy, True, 0x1F4E7A)
    for k in range(3):
        objs.append(box("stoop", (w * 0.27, fy - 0.3 - k * 0.3, 0.1 + k * 0.0), (1.4, 0.3, 0.2 + (2 - k) * 0.18), mat("Stone", srgb(0x8A8F99), 0.9), bevel=0.02))
    objs += bulbs_line(-w / 2, w / 2, h - 0.45, fy - 0.33, sag=0.15)
    objs += icicles(-w / 2 - 0.2, w / 2 + 0.2, h - 0.04, fy - 0.38)
    objs += chimney(chim_x, 0.6, h, h + 1.3, 0.8)
    objs += ground_drift(-w / 2 - 0.2, w / 2 + 0.2, fy - 0.5, fy + 0.05, 0.22)
    empty("Doorstep", (w * 0.27, fy - 1.3, 0.4))
    empty("RoofPeak", (0, 0, h + 0.55))
    empty("EaveL", (-w / 2 - 0.25, 0, h + 0.55))
    empty("EaveR", (w / 2 + 0.25, 0, h + 0.55))
    export(name, keep=("Door",))


def barn(name):
    reset()
    w, d, wall_h = 8.0, 6.0, 3.6
    wm = mat("Wall", srgb(0xB3322E), 0.9)
    rm = mat("Roof", srgb(0x5A5F6E), 0.75)
    fy = -d / 2
    # gambrel profile (in YZ), extruded along X
    prof = [(-d / 2, 0), (d / 2, 0), (d / 2, wall_h), (d * 0.3, wall_h + 1.6), (0, wall_h + 2.4), (-d * 0.3, wall_h + 1.6), (-d / 2, wall_h)]
    body = prism("barn", prof, w, wm, y0=-w / 2)
    body.rotation_euler = (0, 0, math.radians(90))
    objs = [body]
    # roof slabs over the gambrel
    pts = [(-d / 2 - 0.4, wall_h - 0.2), (-d * 0.3, wall_h + 1.6), (0, wall_h + 2.4), (d * 0.3, wall_h + 1.6), (d / 2 + 0.4, wall_h - 0.2)]
    for i in range(4):
        (y0, z0), (y1, z1) = pts[i], pts[i + 1]
        L = math.hypot(y1 - y0, z1 - z0)
        a = math.atan2(z1 - z0, y1 - y0)
        objs.append(box("bslab", (0, (y0 + y1) / 2, (z0 + z1) / 2 + 0.08), (w + 0.8, L + 0.1, 0.16), rm, rot=(a, 0, 0)))
        sn = snow_slab("bsnow", -w / 2 - 0.4, w / 2 + 0.4, -L / 2, L / 2, 0.08, 0.16, drip=0.16)
        sn.rotation_euler = (a, 0, 0)
        sn.location = (0, (y0 + y1) / 2, (z0 + z1) / 2 + 0.08)
        objs.append(sn)
    # big doors with the white X braces
    for s in (-1, 1):
        objs.append(box("bdoor", (s * 0.9, fy - 0.04, 1.4), (1.7, 0.08, 2.8), wm, bevel=0.02))
        objs.append(box("bdframe", (s * 0.9, fy - 0.09, 1.4), (1.75, 0.04, 2.85), M_trim()))
        objs.append(box("bdinner", (s * 0.9, fy - 0.1, 1.4), (1.5, 0.05, 2.6), wm))
        for r in (-1, 1):
            objs.append(box("bx", (s * 0.9, fy - 0.13, 1.4), (0.12, 0.04, 2.95), M_trim(), rot=(0, r * math.atan2(1.5, 2.6), 0)))
    objs += window(0, wall_h + 1.0, fy, 1.0, 1.0, False)
    objs += bulbs_line(-w / 2 - 0.3, w / 2 + 0.3, wall_h - 0.3, fy - 0.45)
    objs += wreath(0, wall_h + 2.0 - 0.1, fy - 0.08, 0.4) if False else []
    objs += chimney(2.4, 0.6, wall_h + 1.0, wall_h + 3.0, 0.7)
    objs += ground_drift(-w / 2 - 0.4, w / 2 + 0.4, fy - 0.6, fy + 0.05, 0.3)
    empty("Doorstep", (0, fy - 1.4, 0.3))
    empty("RoofPeak", (0, 0, wall_h + 2.6))
    empty("EaveL", (-w / 2 - 0.4, 0, wall_h + 0.6))
    empty("EaveR", (w / 2 + 0.4, 0, wall_h + 0.6))
    export(name)


# ── trees and street things ──


def pine_tiers(r0, h, tiers, cx=0, cy=0, base=0.6, bulbs=False, name="pine"):
    objs = []
    objs.append(cyl(name + "trunk", (cx, cy, base / 2 + 0.1), 0.18 * r0 / 1.4, base + 0.3, M_wood(), 8))
    green = mat("Needles", srgb(0x1D5A3C), 0.9)
    for t in range(tiers):
        f = t / tiers
        r = r0 * (1 - f * 0.78)
        z = base + h * f * 0.88
        th = h * 0.36 * (1 - f * 0.35)
        bm = bmesh.new()
        seg = 18
        apex = bm.verts.new((cx, cy, z + th))
        rim = []
        for i in range(seg):
            a = 2 * math.pi * i / seg
            rr = r * (1.0 if i % 2 == 0 else 0.82)
            dz = -0.12 * r if i % 2 == 0 else 0.05
            rim.append(bm.verts.new((cx + rr * math.cos(a), cy + rr * math.sin(a), z + dz)))
        inner = bm.verts.new((cx, cy, z + th * 0.25))
        for i in range(seg):
            bm.faces.new((apex, rim[i], rim[(i + 1) % seg]))
            bm.faces.new((inner, rim[(i + 1) % seg], rim[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        objs.append(obj_from_bm(name + "tier", bm, green, True))
        # snow resting on the upper part of the tier (none on the top tier of a decorated tree: its star sits there)
        if bulbs and t == tiers - 1:
            continue
        bm = bmesh.new()
        sa = bm.verts.new((cx, cy, z + th + 0.04))
        srim = []
        for i in range(seg):
            a = 2 * math.pi * i / seg + 0.1
            rr = r * (0.62 + 0.2 * h01(t, i, 5))
            srim.append(bm.verts.new((cx + rr * math.cos(a), cy + rr * math.sin(a), z + th * (1 - rr / r) + 0.06)))
        sin_ = bm.verts.new((cx, cy, z + th * 0.4))
        for i in range(seg):
            bm.faces.new((sa, srim[i], srim[(i + 1) % seg]))
            bm.faces.new((sin_, srim[(i + 1) % seg], srim[i]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        objs.append(obj_from_bm(name + "tsnow", bm, M_snow(), True))
        if bulbs:
            for i in range(14):
                a = 2 * math.pi * i / 14 + t * 0.7
                rr = r * 0.93
                objs.append(sphere("tbulb", (cx + rr * math.cos(a), cy + rr * math.sin(a), z - 0.06 * r), 0.08 * max(1, r0 / 2.5), M_bulb(i + t), seg=8, rings=6))
            for i in range(7):
                a = 2 * math.pi * i / 7 + t * 1.3
                rr = r * 0.8
                orn = mat("Orn%d" % (i % 3), srgb([0xD32F3A, 0xE8B64A, 0x3F6FD8][i % 3]), 0.25, 0.6)
                objs.append(sphere("orn", (cx + rr * math.cos(a), cy + rr * math.sin(a), z + th * 0.18), 0.12 * max(1, r0 / 2.5), orn, seg=10, rings=8))
    f = (tiers - 1) / tiers  # the top tier's apex
    return objs, base + h * f * 0.88 + h * 0.36 * (1 - f * 0.35)


def star_mesh(name, c, r, m, depth=0.12, rot=(0, 0, 0)):
    pts = []
    for i in range(10):
        a = math.pi / 2 + i * math.pi / 5
        rr = r if i % 2 == 0 else r * 0.45
        pts.append((rr * math.cos(a), rr * math.sin(a)))
    o = prism(name, pts, depth, m)
    o.rotation_euler = rot
    o.location = c
    return o


def pine(name, r0=1.4, h=4.5, tiers=5):
    reset()
    objs, top = pine_tiers(r0, h, tiers)
    export(name)


def big_tree(name):
    reset()
    objs, top = pine_tiers(3.4, 11.0, 7, bulbs=True)
    star = star_mesh("star", (0, 0, top + 0.7), 0.8, mat("StarGold", srgb(0xFFD86B), 0.3, 0.5, srgb(0xFFC94A), 3.0), 0.25)
    empty("TreeStar", (0, 0, top + 0.7))
    # a ring of presents around the foot and a low fence
    for i in range(6):
        a = 2 * math.pi * i / 6 + 0.3
        s = 0.5 + 0.2 * h01(i, 1)
        objs += present_parts((2.6 * math.cos(a), 2.6 * math.sin(a), s / 2), s, [0xD32F3A, 0x2E8B57, 0x3F6FD8, 0xE8B64A][i % 4], i)
    export(name)


def present_parts(c, s, wrap, k=0, prefix="p"):
    x, y, z = c
    wm = mat("Wrap" if k < 0 else "Wrap%d" % (k % 4), srgb(wrap), 0.6)
    rb = mat("Ribbon", srgb(0xF7F3EA if wrap != 0xF7F3EA else 0xD32F3A), 0.4, 0.2)
    o = [box(prefix + "box", (x, y, z), (s, s, s * 0.85), wm, bevel=s * 0.04)]
    o.append(box(prefix + "rb1", (x, y, z), (s * 0.18, s + 0.02, s * 0.85 + 0.02), rb))
    o.append(box(prefix + "rb2", (x, y, z), (s + 0.02, s * 0.18, s * 0.85 + 0.02), rb))
    for a in (0.6, -0.6):
        o.append(torus(prefix + "bow", (x + 0.13 * s * (1 if a > 0 else -1), y, z + s * 0.48), s * 0.13, s * 0.05, rb, scale=(1, 0.6, 1), rot=(math.pi / 2, a, 0), seg=14, rseg=6))
    o.append(sphere(prefix + "knot", (x, y, z + s * 0.45), s * 0.07, rb, seg=8, rings=6))
    return o


def present(name):
    reset()
    present_parts((0, 0, 0), 0.7, 0xD32F3A, -1)
    export(name)


def lamp_post(name):
    reset()
    iron = M_dark()
    cyl("base", (0, 0, 0.25), 0.22, 0.5, iron, 12, r2=0.15)
    cyl("col", (0, 0, 2.0), 0.08, 3.2, iron, 10, r2=0.06)
    for k in range(3):
        torus("ring", (0, 0, 0.6 + k * 1.2), 0.1, 0.025, iron, seg=12, rseg=6)
    box("cap0", (0, 0, 3.62), (0.36, 0.36, 0.06), iron)
    for s in ((1, 1), (1, -1), (-1, 1), (-1, -1)):
        cyl("bar", (s[0] * 0.15, s[1] * 0.15, 3.95), 0.015, 0.62, iron, 4)
    box("glass", (0, 0, 3.95), (0.3, 0.3, 0.6), mat("Lamp", srgb(0xFFE2A0), 0.4, 0, srgb(0xFFC36B), 5.0))
    cyl("hood", (0, 0, 4.35), 0.32, 0.25, iron, 4, r2=0.04, rot=(0, 0, math.pi / 4))
    snow_slab("hoodsnow", -0.2, 0.2, -0.2, 0.2, 4.4, 0.08, drip=0.03)
    # a garland swag and a bow
    wreath(0, 3.0, -0.12, 0.16)
    export(name)


def snowman(name):
    reset()
    s = M_snow()
    sphere("b0", (0, 0, 0.55), 0.6, s, seg=20, rings=14)
    sphere("b1", (0, 0, 1.38), 0.42, s, seg=18, rings=12)
    sphere("b2", (0, 0, 1.98), 0.3, s, seg=16, rings=12)
    cyl("nose", (0, -0.4, 1.98), 0.05, 0.25, mat("Carrot", srgb(0xF07A1E), 0.7), 8, r2=0.0, rot=(math.pi / 2, 0, 0))
    for sx in (-1, 1):
        sphere("eye", (sx * 0.1, -0.27, 2.06), 0.035, M_dark(), seg=8, rings=6)
        tube("arm", [(sx * 0.38, 0, 1.45), (sx * 0.75, 0, 1.75), (sx * 0.95, 0, 1.9)], 0.025, M_wood(), seg=5)
    for k in range(3):
        sphere("coal", (0, -0.41, 1.25 + k * 0.17), 0.04, M_dark(), seg=6, rings=4)
    hat = mat("Hat", srgb(0x2A2E3A), 0.7)
    cyl("brim", (0, 0, 2.25), 0.32, 0.04, hat, 16)
    cyl("hat", (0, 0, 2.45), 0.2, 0.4, hat, 16)
    cyl("hatband", (0, 0, 2.3), 0.205, 0.08, M_red(), 16)
    torus("scarf", (0, 0, 1.72), 0.3, 0.07, mat("Scarf", srgb(0x2E8B57), 0.9), seg=18, rseg=6)
    box("scarft", (0.15, -0.3, 1.5), (0.12, 0.05, 0.4), mat("Scarf", srgb(0x2E8B57), 0.9), rot=(0.2, 0.2, 0))
    export(name)


def stocking(name):
    reset()
    wm = mat("Wrap", srgb(0xD32F3A), 0.85)
    metaballs("sock", [((0, 0, 0.35), 0.28, (0.9, 0.9, 2.2)), ((0.12, 0, -0.18), 0.26, (1.6, 0.9, 0.9)), ((0.28, 0, -0.2), 0.22, (1.2, 0.85, 0.8))], wm, res=0.04)
    metaballs("cuff", [((0, 0, 0.78), 0.24, (1.25, 1.2, 0.7))], mat("Fur", srgb(0xF8F6F0), 1.0), res=0.04)
    torus("loop", (0, 0, 0.98), 0.07, 0.015, M_gold(), rot=(math.pi / 2, 0, 0), seg=10, rseg=5)
    export(name)


def line_post(name):
    reset()
    cyl("post", (0, 0, 2.6), 0.09, 5.2, M_wood(), 8)
    box("arm", (0, 0, 5.0), (0.12, 0.7, 0.12), M_wood())
    sphere("cap", (0, 0, 5.24), 0.13, M_snow(), scale=(1.2, 1.2, 0.6), seg=10, rings=6)
    export(name)


def cloud(name):
    reset()
    elems = []
    for i in range(9):
        a = i / 8.0
        x = -3.2 + 6.4 * a
        z = 0.5 * math.sin(a * math.pi) + 0.3 * h01(i, 2)
        r = 1.0 + 0.9 * math.sin(a * math.pi) + 0.3 * h01(i, 4)
        elems.append(((x, 0.3 * (h01(i, 8) - 0.5), z), r, (1.0, 0.8, 0.75)))
    metaballs("cloud", elems, mat("Cloud", srgb(0xB8C2DE), 1.0), res=0.22)
    export(name)


def shooting_star(name):
    reset()
    star_mesh("star", (0, 0, 0), 0.6, mat("StarGold", srgb(0xFFE07A), 0.3, 0.3, srgb(0xFFD24A), 4.0), 0.22)
    export(name)


def boat(name):
    reset()
    hull = mat("Wall", srgb(0x2F6FA8), 0.7)
    # hull: lofted sections
    bm = bmesh.new()
    secs = []
    L = 6.0
    for i in range(9):
        t = i / 8
        x = -L / 2 + L * t
        wdt = 1.1 * math.sin(math.pi * min(1, t * 1.15)) + 0.15
        ring = []
        for zz, ww in ((0.0, 0.3), (0.6, 0.8), (1.2, 1.0)):
            ring.append((x, -wdt * ww, zz + (0.3 * t * t if zz > 1 else 0)))
        sec = [bm.verts.new(p) for p in ring] + [bm.verts.new((p[0], -p[1], p[2])) for p in reversed(ring)]
        secs.append(sec)
    for i in range(8):
        for j in range(5):
            bm.faces.new((secs[i][j], secs[i + 1][j], secs[i + 1][j + 1], secs[i][j + 1]))
        bm.faces.new((secs[i][5], secs[i + 1][5], secs[i + 1][0], secs[i][0]))
    bm.faces.new(list(reversed(secs[0])))
    bm.faces.new(secs[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    obj_from_bm("hull", bm, hull, True)
    box("deck", (0, 0, 1.18), (L - 0.4, 1.8, 0.06), M_wood())
    box("stripe", (0, 0, 1.05), (L - 0.2, 2.25, 0.1), M_trim())
    box("cabin", (-0.6, 0, 1.9), (2.0, 1.4, 1.4), M_trim(), bevel=0.04)
    box("cabroof", (-0.6, 0, 2.66), (2.3, 1.7, 0.12), mat("Roof", srgb(0x8E2230), 0.7))
    snow_slab("cabsnow", -1.75, 0.55, -0.85, 0.85, 2.72, 0.14, drip=0.08)
    for s in (-0.6, 0.0):
        box("cabwin", (-0.6 + s + 0.3, -0.71, 2.0), (0.45, 0.04, 0.45), M_glow())
    cyl("mast", (1.2, 0, 3.4), 0.06, 4.4, M_wood(), 8)
    pts = [(1.2, 0, 5.5), (2.9, 0, 1.3)]
    tube("stay", pts, 0.012, M_dark(), seg=4)
    for i in range(9):
        t = i / 8
        sphere("bbulb", (1.2 + 1.7 * t, 0, 5.5 - 4.2 * t), 0.07, M_bulb(i), seg=8, rings=6)
    pts = [(1.2, 0, 5.5), (-2.9, 0, 1.3)]
    tube("stay2", pts, 0.012, M_dark(), seg=4)
    for i in range(9):
        t = i / 8
        sphere("bbulb", (1.2 - 4.1 * t, 0, 5.5 - 4.2 * t), 0.07, M_bulb(i + 1), seg=8, rings=6)
    tree, _ = pine_tiers(0.45, 1.3, 3, cx=2.0, cy=0, base=1.2, bulbs=False, name="btree")
    export(name)


def lighthouse(name):
    reset()
    white = M_trim()
    red = mat("Wall", srgb(0xC8303A), 0.8)
    for k in range(5):
        r0 = 2.0 - k * 0.22
        cyl("band", (0, 0, 1.4 + k * 2.6), r0, 2.6, red if k % 2 == 0 else white, 24, r2=r0 - 0.22)
    cyl("gallery", (0, 0, 13.25), 1.6, 0.25, M_dark(), 24)
    for i in range(20):
        a = 2 * math.pi * i / 20
        cyl("rail", (1.5 * math.cos(a), 1.5 * math.sin(a), 13.7), 0.03, 0.7, M_dark(), 4)
    torus("railtop", (0, 0, 14.05), 1.5, 0.04, M_dark(), seg=24, rseg=5)
    cyl("lamproom", (0, 0, 14.3), 0.95, 1.6, mat("Lamp", srgb(0xFFE2A0), 0.3, 0, srgb(0xFFD58A), 6.0), 16)
    cyl("cap", (0, 0, 15.5), 1.25, 0.9, red, 16, r2=0.15)
    sphere("ball", (0, 0, 16.05), 0.2, M_dark(), seg=10, rings=6)
    snow_slab("galsnow", -1.5, 1.5, -1.5, -1.0, 13.38, 0.1, drip=0.08)
    door(0, -1.95, True, 0x1F4E7A)
    for k in range(3):
        objs = window(0, 4.0 + k * 3.0, -1.75 + k * 0.33, 0.6, 0.9, False)
    cyl("base", (0, 0, 0.3), 2.6, 0.6, mat("Stone", srgb(0x8A8F99), 0.9), 24)
    export(name)


def dock(name):
    reset()
    box("planks", (0, 0, 0.9), (12.0, 3.0, 0.2), M_wood())
    for i in range(7):
        for s in (-1, 1):
            cyl("pile", (-6 + i * 2, s * 1.4, 0.2), 0.15, 1.8, M_wood(), 8)
            sphere("pilecap", (-6 + i * 2, s * 1.4, 1.15), 0.17, M_snow(), scale=(1, 1, 0.5), seg=8, rings=5)
    snow_slab("docksnow", -6.0, 6.0, -1.5, -0.3, 1.0, 0.08, drip=0.06)
    export(name)


# ── the sleigh, its driver and the reindeer ──


def sleigh(name):
    """The sleigh faces +X (the way it flies). Paint is recoloured per player; the driver wears the Paint colour hat."""
    reset()
    paint = mat("Paint", srgb(0xC8202C), 0.6, 0.0)
    gold = M_gold()
    # body side profile in XZ: a tub with a high curled front and a raised back
    prof = []
    for i in range(13):
        t = i / 12.0
        prof.append((-1.25 + 2.3 * t, 0.35 + 0.08 * math.sin(t * math.pi)))
    curl = [(1.15, 0.5), (1.35, 0.8), (1.45, 1.1), (1.38, 1.38), (1.2, 1.48), (1.05, 1.38), (1.08, 1.2), (1.0, 1.0), (0.75, 0.95)]
    top = [(0.4, 0.98), (-0.2, 0.95), (-0.7, 1.05), (-1.05, 1.45), (-1.3, 1.55), (-1.42, 1.4), (-1.35, 0.8)]
    prof = prof + curl + top
    side = prism("body", prof, 1.25, paint, bevel=0.04)
    side.rotation_euler = (0, 0, 0)
    # the hollow: a dark cushion seat and a back cushion
    cush = mat("Cushion", srgb(0x5A1E3A), 0.9)
    box("seat", (-0.55, 0, 1.0), (0.85, 1.05, 0.2), cush, bevel=0.06, seg=3)
    box("backc", (-1.05, 0, 1.25), (0.2, 1.05, 0.5), cush, rot=(0, -0.25, 0), bevel=0.06, seg=3)
    # gold trim along the rim and a scroll on the side
    rim = [(x, -0.64, z + 0.03) for x, z in curl[3:8]]
    for s in (-1, 1):
        tube("trim", [(x, s * 0.64, z + 0.02) for x, z in (prof[0:13:2] + curl + top)], 0.03, gold, seg=6)
        torus("scroll", (0.1, s * 0.64, 0.68), 0.16, 0.025, gold, rot=(math.pi / 2, 0, 0), seg=16, rseg=5)
        torus("scroll2", (-0.75, s * 0.64, 0.75), 0.12, 0.025, gold, rot=(math.pi / 2, 0, 0), seg=16, rseg=5)
    # runners: a gold rail under each side curling up at the front
    for s in (-1, 1):
        pts = [(-1.5, s * 0.55, 0.05), (-0.5, s * 0.55, 0.0), (0.6, s * 0.55, 0.0), (1.3, s * 0.55, 0.12), (1.65, s * 0.55, 0.38), (1.7, s * 0.55, 0.62), (1.55, s * 0.55, 0.75), (1.42, s * 0.55, 0.62), (1.5, s * 0.55, 0.5)]
        tube("runner", pts, 0.045, gold, seg=8)
        for x in (-0.9, 0.0, 0.85):
            tube("strut", [(x, s * 0.55, 0.0), (x, s * 0.58, 0.38)], 0.035, gold, seg=6)
    # the sack of presents behind the seat
    sack = mat("Sack", srgb(0x9B6B3E), 0.95)
    metaballs("sack", [((-1.0, 0, 1.6), 0.55, (1.0, 1.1, 1.0)), ((-1.05, 0, 2.05), 0.35, (0.9, 1.0, 0.9))], sack, res=0.07)
    torus("tie", (-1.05, 0, 2.2), 0.18, 0.04, M_gold(), seg=12, rseg=5)
    present_parts((-0.85, -0.35, 2.15), 0.32, 0x3F6FD8, 1, "sp1")
    present_parts((-1.1, 0.3, 2.25), 0.28, 0x2E8B57, 2, "sp2")
    present_parts((-0.95, 0.0, 2.45), 0.24, 0xE8B64A, 3, "sp3")
    # a lantern on a curled hook at the front
    tube("hook", [(1.2, -0.0, 1.45), (1.45, 0, 1.8), (1.65, 0, 1.8), (1.7, 0, 1.6)], 0.025, gold, seg=6)
    box("lanternf", (1.7, 0, 1.45), (0.16, 0.16, 0.24), M_dark(), bevel=0.01)
    box("lanterng", (1.7, 0, 1.45), (0.18, 0.12, 0.18), mat("Lamp", srgb(0xFFE2A0), 0.3, 0, srgb(0xFFC36B), 5.0))
    # the driver: a kid in a puffy coat, knit hat with a pompom and a scarf, holding the reins
    coat = mat("Coat", srgb(0x2E4F8A), 0.9)
    skin = mat("Skin", srgb(0xE6B494), 0.6)
    metaballs("torso", [((-0.35, 0, 1.45), 0.36, (0.9, 1.0, 1.2)), ((-0.3, 0, 1.75), 0.3, (0.9, 1.05, 0.9))], coat, res=0.045)
    for s in (-1, 1):
        tube("arm", [(-0.3, s * 0.3, 1.75), (-0.05, s * 0.33, 1.5), (0.25, s * 0.22, 1.45)], 0.1, coat, seg=8, r_end=0.085)
        sphere("mitt", (0.3, s * 0.2, 1.45), 0.09, paint, seg=10, rings=8)
        tube("leg", [(-0.3, s * 0.17, 1.15), (0.2, s * 0.18, 1.15), (0.35, s * 0.18, 0.75)], 0.11, mat("Pants", srgb(0x3A3F4B), 0.95), seg=8)
        sphere("boot", (0.42, s * 0.18, 0.68), 0.11, M_dark(), scale=(1.5, 1, 0.8), seg=10, rings=6)
    sphere("head", (-0.28, 0, 2.15), 0.24, skin, scale=(1.0, 1.0, 1.08), seg=20, rings=14)
    for s in (-1, 1):
        sphere("eye", (-0.07, s * 0.09, 2.19), 0.03, M_dark(), seg=8, rings=6)
        sphere("cheek", (-0.08, s * 0.14, 2.09), 0.05, mat("Cheek", srgb(0xF08C8C), 0.7), scale=(0.6, 1, 0.7), seg=8, rings=6)
    sphere("nose", (-0.04, 0, 2.13), 0.04, skin, seg=8, rings=6)
    # hair peeking out under the hat
    metaballs("hair", [((-0.38, 0, 2.18), 0.2, (1.0, 1.2, 0.7))], mat("Hair", srgb(0x5A3A22), 0.9), res=0.04)
    hat = paint
    metaballs("hat", [((-0.3, 0, 2.33), 0.27, (1.0, 1.0, 0.8)), ((-0.36, 0, 2.5), 0.16, (1, 1, 1))], hat, res=0.04)
    torus("hatcuff", (-0.29, 0, 2.27), 0.24, 0.06, mat("Fur", srgb(0xF8F6F0), 1.0), seg=20, rseg=6)
    sphere("pompom", (-0.42, 0, 2.66), 0.1, mat("Fur", srgb(0xF8F6F0), 1.0), seg=12, rings=8)
    scarf = mat("Scarf", srgb(0xF2C14E), 0.95)
    torus("scarf", (-0.3, 0, 1.95), 0.2, 0.07, scarf, seg=16, rseg=6)
    tube("scarftail", [(-0.45, 0.1, 1.95), (-0.7, 0.15, 1.85), (-0.9, 0.2, 1.8)], 0.06, scarf, seg=6)
    # reins run forward to the reindeer (the game hangs the reindeer ahead of the sleigh)
    for s in (-1, 1):
        tube("rein", [(0.3, s * 0.2, 1.45), (1.2, s * 0.25, 1.35), (2.4, s * 0.25, 1.3)], 0.015, M_dark(), seg=4)
    export(name)


def surf(o, origin, direction, out=0.0):
    """The point where a ray from origin along direction meets o's surface (o at the identity), pushed out by out."""
    d = Vector(direction).normalized()
    bpy.context.view_layer.update()
    ok, loc, nor, _ = o.ray_cast(Vector(origin), d)
    if not ok:
        raise RuntimeError("surf: missed %s from %s" % (o.name, origin))
    return loc + nor * out


def band(o, centre, axis, name, m, r=0.03, out=0.02, n=20):
    """A strap round o: rays in from all round the axis through centre, joined as a closed tube."""
    axis = Vector(axis).normalized()
    a = axis.orthogonal().normalized()
    b = axis.cross(a)
    pts = []
    for i in range(n + 1):
        t = 2 * math.pi * i / n
        dirv = a * math.cos(t) + b * math.sin(t)
        pts.append(tuple(surf(o, Vector(centre) + dirv * 3.0, -dirv, out)))
    return tube(name, pts, r, m, seg=6), pts


def reindeer(name):
    """A reindeer facing +X. Body, neck, head and antlers are one mesh; each leg (LegFL, LegFR, LegBL, LegBR) is its own
    object hinged at the hip so the game can gallop it. Features sit on the body's surface (found by rays)."""
    reset()
    fur = mat("Fur2", srgb(0x8A5A3A), 0.95)
    pale = mat("FurPale", srgb(0xE9DCC6), 0.95)
    dark = mat("Hoof", srgb(0x2A1E18), 0.7)
    antler = mat("Antler", srgb(0xD9C49A), 0.8)
    paint = mat("Paint", srgb(0xC8202C), 0.6, 0.0)
    E = [((-0.7, 0, 1.25), 0.62, (1.0, 0.75, 0.8)), ((-0.25, 0, 1.24), 0.62, (1.0, 0.72, 0.78)), ((0.25, 0, 1.26), 0.62, (1.0, 0.74, 0.8)),
         ((0.62, 0, 1.32), 0.6, (0.9, 0.78, 0.9)),
         ((0.85, 0, 1.6), 0.4, (0.8, 0.62, 1.0)), ((1.0, 0, 1.85), 0.36, (0.8, 0.6, 1.0)), ((1.12, 0, 2.05), 0.34, (0.8, 0.6, 0.9)),
         ((1.25, 0, 2.2), 0.38, (1.0, 0.72, 0.8)), ((1.5, 0, 2.12), 0.28, (1.1, 0.62, 0.7)), ((1.68, 0, 2.06), 0.2, (1.0, 0.6, 0.65)),
         ((-0.75, 0.2, 1.05), 0.34, (1.0, 0.8, 1.0)), ((-0.75, -0.2, 1.05), 0.34, (1.0, 0.8, 1.0)),
         ((0.62, 0.18, 1.02), 0.3, (0.9, 0.8, 1.0)), ((0.62, -0.18, 1.02), 0.3, (0.9, 0.8, 1.0)),
         ((-1.15, 0, 1.45), 0.2, (1.0, 0.7, 1.0))]
    body = metaballs("body", E, fur, res=0.045, thresh=0.6)
    metaballs("chest", [((0.78, 0, 1.3), 0.34, (1.0, 0.7, 1.1)), ((0.1, 0, 0.98), 0.4, (2.2, 0.62, 0.42))], pale, res=0.045)
    nose = surf(body, (3, 0, 2.06), (-1, 0, 0))
    sphere("nose", tuple(nose), 0.075, mat("Muzzle", srgb(0x3A2620), 0.5), seg=10, rings=8)
    tip = surf(body, (1.3, 0, 4), (0, 0, -1))
    for s in (-1, 1):
        eye = surf(body, (1.45, s * 3, 2.3), (1.3 - 1.45, -s * 3, 2.2 - 2.3))
        sphere("eye", tuple(eye), 0.045, M_dark(), seg=8, rings=6)
        sphere("glint", tuple(eye + Vector((0.02, s * 0.03, 0.02))), 0.012, M_trim(), seg=6, rings=4)
        ear = surf(body, (1.12, s * 3, 2.4), (1.22 - 1.12, -s * 3, 2.2 - 2.4))
        sphere("ear", tuple(ear + Vector((-0.04, s * 0.08, 0.04))), 0.09, fur, scale=(0.55, 1.7, 0.45), seg=10, rings=6, rot=(s * 0.45, 0, 0))
        base = surf(body, (1.2, s * 0.13, 4), (0, 0, -1)) - Vector((0, 0, 0.03))
        beam = [tuple(base), tuple(base + Vector((-0.03, s * 0.08, 0.18))), tuple(base + Vector((-0.12, s * 0.16, 0.36))),
                tuple(base + Vector((-0.26, s * 0.2, 0.5))), tuple(base + Vector((-0.42, s * 0.22, 0.58)))]
        tube("antler", beam, 0.04, antler, seg=6, r_end=0.02)
        for i in (1, 2, 3):
            bx = Vector(beam[i])
            tube("tine", [tuple(bx), tuple(bx + Vector((0.12, s * 0.015, 0.17 - i * 0.02)))], 0.026, antler, seg=5, r_end=0.012)
    # a collar of bells round the neck and a harness band round the belly, both in the player colour
    _, pts = band(body, (0.95, 0, 1.7), (0.55, 0, 0.83), "collar", paint, r=0.045, out=0.015)
    for i in range(3, 18, 3):
        p = Vector(pts[i])
        if p.z < 1.75:
            sphere("bell", tuple(p + Vector((0.03, 0, -0.06))), 0.06, M_gold(), seg=8, rings=6)
    band(body, (0.25, 0, 1.25), (1, 0, 0.12), "harness", paint, r=0.05, out=0.012)
    sphere("tail", tuple(surf(body, (-3, 0, 1.5), (1, 0, 0)) + Vector((-0.04, 0, 0.04))), 0.12, pale, scale=(0.9, 0.8, 1.3), seg=8, rings=6)
    for nm, x, s in (("LegFL", 0.62, 1), ("LegFR", 0.62, -1), ("LegBL", -0.75, 1), ("LegBR", -0.75, -1)):
        hip = (x, s * 0.2, 1.1)
        knee = (x + (0.04 if x > 0 else -0.1), s * 0.2, 0.6)
        ank = (x + 0.02, s * 0.2, 0.17)
        leg = tube(nm, [hip, knee, ank], 0.14 if x < 0 else 0.12, fur, seg=10, r_end=0.065)
        hoof = sphere(nm + "hoof", (ank[0] + 0.03, ank[1], 0.08), 0.085, dark, scale=(1.3, 1, 0.9), seg=8, rings=6)
        bpy.ops.object.select_all(action="DESELECT")
        leg.select_set(True)
        hoof.select_set(True)
        bpy.context.view_layer.objects.active = leg
        bpy.ops.object.join()
        bpy.context.scene.cursor.location = hip
        bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
        leg.name = nm
    export(name, keep=("LegFL", "LegFR", "LegBL", "LegBR"))


def goose(name):
    """Body, neck and head as one; two wings the game flaps (WingL, WingR, hinged at the shoulder)."""
    reset()
    body = mat("Feather", srgb(0xF2F0EA), 0.95)
    white = mat("Belly", srgb(0xEDEAE2), 0.95)
    blk = mat("GooseBlack", srgb(0xF6F4EE), 0.9)
    E = [((-0.8, 0, 0.05), 0.4, (1.0, 0.6, 0.5)), ((-0.4, 0, 0.0), 0.55, (1.0, 0.8, 0.7)), ((0.0, 0, 0.0), 0.6, (1.0, 0.8, 0.72)),
         ((0.45, 0, 0.08), 0.5, (1.0, 0.75, 0.75))]
    g = metaballs("goose", E, body, res=0.04)
    neck = [(0.7, 0, 0.15), (0.95, 0, 0.22), (1.2, 0, 0.3), (1.42, 0, 0.38)]
    tube("neck", neck, 0.12, blk, seg=10, r_end=0.1)
    sphere("head", (1.52, 0, 0.42), 0.15, blk, scale=(1.3, 0.9, 0.95), seg=14, rings=10)
    sphere("chin", (1.46, 0, 0.36), 0.1, M_trim(), scale=(1.0, 0.95, 0.6), seg=10, rings=6)
    cyl("beak", (1.76, 0, 0.42), 0.06, 0.22, mat("Beak", srgb(0xE89A2E), 0.6), 8, r2=0.015, rot=(0, math.pi / 2, 0))
    metaballs("belly", [((0.0, 0, -0.18), 0.5, (1.6, 0.75, 0.45))], white, res=0.04)
    for s in (-1, 1):
        sphere("geye", (1.6, s * 0.11, 0.48), 0.032, M_dark(), seg=6, rings=4)
    for s, nm in ((1, "WingL"), (-1, "WingR")):
        w = metaballs(nm, [((0.0, s * 0.45, 0.05), 0.45, (1.1, 1.4, 0.22)), ((-0.15, s * 0.85, 0.05), 0.4, (1.0, 1.4, 0.2)),
                           ((-0.3, s * 1.2, 0.05), 0.32, (1.0, 1.2, 0.18))], body, res=0.04)
        tip = metaballs(nm + "tip", [((-0.42, s * 1.42, 0.05), 0.24, (1.1, 0.9, 0.16))], mat("WingTip", srgb(0x26262C), 0.8), res=0.04)
        bpy.ops.object.select_all(action="DESELECT")
        w.select_set(True)
        tip.select_set(True)
        bpy.context.view_layer.objects.active = w
        bpy.ops.object.join()
        w.name = nm
        bpy.context.scene.cursor.location = (0.0, s * 0.3, 0.12)
        bpy.ops.object.select_all(action="DESELECT")
        w.select_set(True)
        bpy.context.view_layer.objects.active = w
        bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    export(name, keep=("WingL", "WingR"))


def street_bits(name):
    """A bench with snow and a mailbox, for dressing yards."""
    reset()
    box("seat", (0, 0, 0.45), (1.6, 0.45, 0.06), M_wood())
    box("back", (0, 0.2, 0.75), (1.6, 0.06, 0.4), M_wood())
    for s in (-1, 1):
        box("leg", (s * 0.7, 0, 0.22), (0.06, 0.45, 0.45), M_dark())
    snow_slab("bsnow", -0.8, 0.8, -0.22, 0.22, 0.48, 0.08, drip=0.04)
    export(name)


# ── people and things in the yards and the street ──


def figure(px, py, h=1.0, coat=0x2E4F8A, hat=0xC8202C, scarf=0xF2C14E, skin=0xE6B494, hair=0x5A3A22, wave=False, book=False,
           prefix="f", coat_name="Coat", hat_name="Paint"):
    """A child (h 1.0, about 1.25 m) or a grown-up (h 1.35) bundled up for snow, facing the street (-Y). wave: the right
    arm is its own object, ArmWave, hinged at the shoulder so the game can wave it. book: both hands hold an open
    songbook at the chest. Returns the objects made (the waving arm not among them)."""
    s = h
    cm = mat(coat_name, srgb(coat), 0.95)
    hm = mat(hat_name, srgb(hat), 0.9)
    sm = mat("Scarf%06X" % scarf, srgb(scarf), 0.95)
    km = mat("Skin%06X" % skin, srgb(skin), 0.6)
    pants = mat("Pants", srgb(0x3A3F4B), 0.95)
    objs = []
    for k in (-1, 1):
        objs.append(tube(prefix + "leg", [(px + k * 0.11 * s, py, 0.12 * s), (px + k * 0.12 * s, py, 0.55 * s)], 0.1 * s, pants, seg=8))
        objs.append(sphere(prefix + "boot", (px + k * 0.12 * s, py - 0.05 * s, 0.09 * s), 0.11 * s, M_dark(), scale=(0.9, 1.4, 0.75), seg=10, rings=6))
    objs.append(metaballs(prefix + "coat", [((px, py, 0.74 * s), 0.46 * s, (1.0, 0.85, 1.25)), ((px, py, 1.0 * s), 0.4 * s, (1.1, 0.95, 0.85))], cm, res=0.035 * s))
    for k in range(5):  # toggles down the front
        objs.append(box(prefix + "toggle", (px, py - 0.3 * s, (0.62 + k * 0.1) * s), (0.08 * s, 0.03 * s, 0.025 * s), M_wood()))
    # the left arm hangs (or holds the book); the right waves or holds the book too
    if book:
        for k in (-1, 1):
            objs.append(tube(prefix + "arm", [(px + k * 0.28 * s, py, 1.05 * s), (px + k * 0.3 * s, py - 0.15 * s, 0.85 * s), (px + k * 0.12 * s, py - 0.32 * s, 0.9 * s)], 0.085 * s, cm, seg=8))
            objs.append(sphere(prefix + "mitt", (px + k * 0.1 * s, py - 0.36 * s, 0.92 * s), 0.07 * s, hm, seg=8, rings=6))
        objs.append(box(prefix + "book", (px, py - 0.42 * s, 1.0 * s), (0.42 * s, 0.04 * s, 0.3 * s), mat("BookRed", srgb(0xA0242E), 0.7), rot=(-0.5, 0, 0)))
        objs.append(box(prefix + "pages", (px, py - 0.45 * s, 1.01 * s), (0.38 * s, 0.02 * s, 0.26 * s), mat("Paper", srgb(0xF6EEDC), 0.9), rot=(-0.5, 0, 0)))
    else:
        objs.append(tube(prefix + "arm", [(px - 0.28 * s, py, 1.05 * s), (px - 0.36 * s, py, 0.82 * s), (px - 0.38 * s, py - 0.05 * s, 0.62 * s)], 0.085 * s, cm, seg=8))
        objs.append(sphere(prefix + "mitt", (px - 0.38 * s, py - 0.05 * s, 0.58 * s), 0.07 * s, hm, seg=8, rings=6))
        if wave:
            # the arm raised in one smooth bend from the shoulder out and up to the mitt (no elbow kink)
            a = bent_tube("ArmWave", (px + 0.27 * s, py, 1.05 * s), (px + 0.52 * s, py - 0.06 * s, 1.18 * s), (px + 0.5 * s, py - 0.08 * s, 1.58 * s), 0.085 * s, cm, r_end=0.078 * s)
            m2 = sphere("ArmWaveMitt", (px + 0.5 * s, py - 0.08 * s, 1.66 * s), 0.08 * s, hm, seg=8, rings=6)
            sh = sphere("ArmWaveShoulder", (px + 0.27 * s, py, 1.05 * s), 0.11 * s, cm, seg=10, rings=8)
            bpy.ops.object.select_all(action="DESELECT")
            a.select_set(True)
            m2.select_set(True)
            sh.select_set(True)
            bpy.context.view_layer.objects.active = a
            bpy.ops.object.join()
            a.name = "ArmWave"
            bpy.context.scene.cursor.location = (px + 0.27 * s, py, 1.05 * s)
            bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
        else:
            objs.append(tube(prefix + "arm", [(px + 0.28 * s, py, 1.05 * s), (px + 0.36 * s, py, 0.82 * s), (px + 0.38 * s, py - 0.05 * s, 0.62 * s)], 0.085 * s, cm, seg=8))
            objs.append(sphere(prefix + "mitt", (px + 0.38 * s, py - 0.05 * s, 0.58 * s), 0.07 * s, hm, seg=8, rings=6))
    hz = 1.33 * s
    objs.append(sphere(prefix + "head", (px, py, hz), 0.21 * s, km, scale=(1.0, 0.95, 1.05), seg=18, rings=12))
    for k in (-1, 1):
        objs.append(sphere(prefix + "eye", (px + k * 0.075 * s, py - 0.19 * s, hz + 0.03 * s), 0.026 * s, M_dark(), seg=8, rings=6))
        objs.append(sphere(prefix + "cheek", (px + k * 0.12 * s, py - 0.16 * s, hz - 0.05 * s), 0.045 * s, mat("Cheek", srgb(0xF08C8C), 0.7), scale=(1, 0.6, 0.7), seg=8, rings=6))
    # a mouth: a little open "o" when singing, a small smile otherwise
    objs.append(sphere(prefix + "mouth", (px, py - 0.195 * s, hz - 0.08 * s), 0.03 * s, mat("Mouth", srgb(0x6A2A2A), 0.7), scale=((0.9, 0.5, 1.1) if book else (1.6, 0.5, 0.55)), seg=10, rings=6))
    objs.append(sphere(prefix + "nose", (px, py - 0.21 * s, hz - 0.01 * s), 0.03 * s, km, seg=8, rings=6))
    objs.append(metaballs(prefix + "hair", [((px, py + 0.05 * s, hz + 0.02 * s), 0.2 * s, (1.15, 1.0, 0.9))], mat("Hair%06X" % hair, srgb(hair), 0.9), res=0.035 * s))
    objs.append(metaballs(prefix + "hat", [((px, py, hz + 0.12 * s), 0.24 * s, (1.0, 1.0, 0.75)), ((px, py + 0.02 * s, hz + 0.27 * s), 0.14 * s, (1, 1, 1))], hm, res=0.035 * s))
    objs.append(torus(prefix + "hatcuff", (px, py, hz + 0.07 * s), 0.21 * s, 0.05 * s, mat("Fur", srgb(0xF8F6F0), 1.0), seg=18, rseg=6))
    objs.append(sphere(prefix + "pompom", (px, py + 0.02 * s, hz + 0.42 * s), 0.08 * s, mat("Fur", srgb(0xF8F6F0), 1.0), seg=10, rings=8))
    objs.append(torus(prefix + "scarf", (px, py, 1.12 * s), 0.17 * s, 0.06 * s, sm, seg=16, rseg=6))
    objs.append(tube(prefix + "scarft", [(px + 0.1 * s, py - 0.15 * s, 1.1 * s), (px + 0.14 * s, py - 0.2 * s, 0.85 * s)], 0.05 * s, sm, seg=6))
    return objs


def kid(name, coat, hat, scarf, skin, hair, h=1.0):
    reset()
    figure(0, 0, h, coat, hat, scarf, skin, hair, wave=True)
    export(name, keep=("ArmWave",))


def carolers(name):
    """Three carollers in a row with open songbooks and a lantern on a pole."""
    reset()
    figure(-0.75, 0.1, 1.35, 0x7A2E3A, 0x2E6B57, 0xF2EEE4, 0xC68E6A, 0x2A1E18, book=True, prefix="a", coat_name="CoatA", hat_name="HatA")
    figure(0.0, -0.05, 1.0, 0x2E6B8A, 0xE0A93B, 0xC8303A, 0xF0C8A8, 0xC88A3A, book=True, prefix="b", coat_name="CoatB", hat_name="HatB")
    figure(0.72, 0.1, 1.28, 0x4A3B6E, 0xC8303A, 0x6FBF8E, 0x8E5A3E, 0x1A1410, book=True, prefix="c", coat_name="CoatC", hat_name="HatC")
    # the lantern on a pole, held up behind them
    cyl("pole", (1.15, 0.2, 1.1), 0.025, 2.2, M_wood(), 6)
    box("lframe", (1.15, 0.2, 2.25), (0.22, 0.22, 0.3), M_dark(), bevel=0.01)
    box("lglass", (1.15, 0.2, 2.25), (0.24, 0.18, 0.24), mat("Lamp", srgb(0xFFE2A0), 0.4, 0, srgb(0xFFC36B), 5.0))
    cyl("lcap", (1.15, 0.2, 2.45), 0.16, 0.12, M_dark(), 4, r2=0.02, rot=(0, 0, math.pi / 4))
    export(name)


def sled(name):
    """A wooden sled with red runners curling up at the front and a towing rope."""
    reset()
    run = mat("Paint", srgb(0xC8202C), 0.5, 0.2)
    for s in (-1, 1):
        tube("runner", [(-0.6, s * 0.22, 0.04), (0.5, s * 0.22, 0.04), (0.68, s * 0.22, 0.12), (0.66, s * 0.22, 0.26), (0.56, s * 0.22, 0.24)], 0.025, run, seg=6)
        for x in (-0.4, 0.0, 0.4):
            cyl("strut", (x, s * 0.22, 0.12), 0.02, 0.16, run, 6)
    for k in range(5):
        box("slat", (-0.5 + k * 0.24, 0, 0.22), (0.18, 0.56, 0.04), M_wood(), bevel=0.01)
    box("rail", (0, 0, 0.23), (1.2, 0.08, 0.05), M_wood())
    snow_slab("sledsnow", -0.5, 0.2, -0.22, 0.2, 0.24, 0.05, drip=0.02)
    tube("rope", [(0.6, 0.0, 0.2), (0.85, -0.15, 0.05), (1.1, -0.35, 0.02), (1.25, -0.2, 0.02)], 0.015, mat("Rope", srgb(0xD9C9A8), 0.9), seg=4)
    export(name)


def bush_lights(name):
    """A round snowy shrub wound with coloured lights (always lit: a garden's lights)."""
    reset()
    g = mat("Shrub", srgb(0x24603E), 0.95)
    body = metaballs("bush", [((0, 0, 0.5), 0.85, (1.25, 0.95, 0.9)), ((-0.45, 0.0, 0.38), 0.6, (1, 1, 1)), ((0.45, 0.0, 0.38), 0.6, (1, 1, 1))], g, res=0.05)
    metaballs("bushsnow", [((0, 0, 0.86), 0.6, (1.3, 1.0, 0.38)), ((-0.42, 0.05, 0.68), 0.38, (1.2, 1.0, 0.42))], M_snow(), res=0.04)
    i = 0
    for ring in range(3):
        z = 0.3 + ring * 0.28
        rr = 1.02 - ring * 0.16
        for k in range(9):
            a = math.pi * (0.1 + 0.8 * k / 8) + ring * 0.2
            d = Vector((math.cos(a), -math.sin(a) * 0.8, 0.0))
            p = surf(body, tuple(Vector((0, 0, z + 0.05 * math.sin(k * 2.0))) + d * 3), tuple(-d), 0.02)
            sphere("gbulb", tuple(p), 0.06, M_bulb(i), scale=(1, 1, 1.3), seg=8, rings=6)
            i += 1
    export(name)


def hand_lantern(name):
    """A carolling lantern on a short pole: the pole held at its foot (the origin, in the hand), a curved iron hook at
    its top and the lantern hanging from it: a pierced tin cap, four glass panes round a candle (LanternGlow), a
    brass base. About 0.75 m from the hand to the cap. The pole runs along +Z (glTF +Y)."""
    reset()
    iron = mat("Iron", srgb(0x2A2A30), 0.5, 0.6)
    brass = mat("Brass", srgb(0xC89B3C), 0.35, 0.8)
    wood = mat("PoleWood", srgb(0x6A4424), 0.8)
    glow = mat("LanternGlow", srgb(0xFFD58A), 0.4, 0, srgb(0xFFB850), 3.0)
    flame = mat("Flame", srgb(0xFFE6A0), 0.4, 0, srgb(0xFFD070), 6.0)
    cyl("pole", (0, 0, 0.3), 0.016, 0.66, wood, 10)
    sphere("knob", (0, 0, -0.03), 0.024, brass, seg=10, rings=6)
    bent_tube("hook", (0, 0, 0.62), (0, -0.06, 0.72), (0, -0.16, 0.68), 0.01, iron, steps=10)
    lx, ly, ltop = 0.0, -0.16, 0.66
    cyl("chain", (lx, ly, ltop - 0.02), 0.004, 0.05, iron, 6)
    torus("bail", (lx, ly, ltop - 0.05), 0.03, 0.005, iron, rot=(math.pi / 2, 0, 0), seg=12, rseg=4)
    # the cap: a little pierced dome
    o = sphere("cap", (lx, ly, ltop - 0.1), 0.06, iron, scale=(1, 1, 0.7), seg=14, rings=8)
    cyl("capring", (lx, ly, ltop - 0.12), 0.064, 0.012, brass, 16)
    # the panes and the frame
    h0, h1 = ltop - 0.25, ltop - 0.125
    cyl("glass", (lx, ly, (h0 + h1) / 2), 0.05, h1 - h0, glow, 4, rot=(0, 0, math.pi / 4), smooth=False)
    for k in range(4):
        a = k * math.pi / 2
        cyl("rib", (lx + 0.052 * math.cos(a), ly + 0.052 * math.sin(a), (h0 + h1) / 2), 0.005, h1 - h0, iron, 5)
    cyl("candle", (lx, ly, h0 + 0.03), 0.014, 0.045, mat("Wax", srgb(0xF4EEDC), 0.7), 10)
    cyl("flame", (lx, ly, h0 + 0.065), 0.008, 0.025, flame, 8, r2=0.002)
    cyl("base", (lx, ly, h0 - 0.01), 0.064, 0.022, brass, 16)
    sphere("foot", (lx, ly, h0 - 0.03), 0.03, brass, scale=(1, 1, 0.5), seg=10, rings=5)
    # a sprig of holly and a red bow on the pole
    bow = mat("Bow", srgb(0xD8202E), 0.55)
    for s in (-1, 1):
        sphere("bowl", (s * 0.03, -0.02, 0.5), 0.028, bow, scale=(1.3, 0.5, 0.8), seg=10, rings=6)
    sphere("bowk", (0, -0.025, 0.5), 0.016, bow, seg=8, rings=6)
    for k, a in enumerate((-0.6, 0.0, 0.6)):
        sphere("holly", (0.03 * math.sin(a), -0.03, 0.53 + 0.012 * k), 0.022, M_green(), scale=(1.5, 0.3, 0.6), rot=(0, a, 0), seg=8, rings=5)
    export(name)


JOBS = {
    "house_cottage": lambda: house("house_cottage", 6.0, 5.0, 3.0, 2.4, 1, 1.5, 0x2F8F9D, 0x50608A),
    "house_twostory": lambda: house("house_twostory", 7.0, 5.5, 5.4, 2.6, 2, -1.8, 0xE0A93B, 0x6A3B3B, door_x=0.0, dormer=False),
    "house_dormer": lambda: house("house_dormer", 6.6, 5.4, 3.2, 3.2, 1, 1.9, 0x5E9F5A, 0x7A3240, door_x=0.0, dormer=True),
    "townhouse": lambda: townhouse("townhouse"),
    "hand_lantern": lambda: hand_lantern("hand_lantern"),
    "lamp_post": lambda: lamp_post("lamp_post"),
}

for k, fn in JOBS.items():
    if ONLY and k not in ONLY:
        continue
    fn()
print("models done")
