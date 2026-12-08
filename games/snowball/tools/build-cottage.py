# Snowpal Scramble's cottage (assets/models/cottage.glb), built in headless Blender:
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#     --python <abs>/games/snowball/tools/build-cottage.py -- <abs>/games/snowball/assets/models/cottage.glb
# A log cabin under a deep, soft blanket of snow: rounded logs with cut ends at the corners, gable ends of logs, a red
# board roof, the snow on it heaped thick and drooping over the eaves with icicles, a stone chimney with a snow cap, a
# red door with a wreath, warm windows with green shutters and snowy sills, a string of lights along the eaves and a
# drift round the foot. Every colour is a material colour or a vertex colour (no image textures), so the file is small
# and the game's renderer draws it as it is. Metres; the front faces -Y in Blender (+Z in glTF), the origin is the
# middle of the floor.
import math
import random
import sys

import bmesh
import bpy
from mathutils import Vector

OUT_PATH = sys.argv[sys.argv.index("--") + 1]
rng = random.Random(7)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene

W, D = 4.5, 3.4          # the log walls' length along x and y (centre lines)
R = 0.15                 # log radius
ROWS = 9
WALL_H = ROWS * 2 * R * 0.96
OVER = 0.28              # how far a log runs past the corner


def mat(name, rgb, rough=0.6, metal=0.0, emit=None, emit_strength=0.0, coat=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    b.inputs["Base Color"].default_value = (*rgb, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if coat:
        b.inputs["Coat Weight"].default_value = coat
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = emit_strength
    return m


M = {
    "log": mat("log", (0.36, 0.19, 0.08), 0.8),
    "logend": mat("logend", (0.78, 0.55, 0.32), 0.85),
    "roof": mat("roof", (0.62, 0.06, 0.05), 0.5),
    "snow": mat("snow", (0.95, 0.97, 1.0), 0.75),
    "ice": mat("ice", (0.75, 0.9, 1.0), 0.05, coat=1.0),
    "stone": mat("stone", (0.55, 0.52, 0.5), 0.9),
    "door": mat("door", (0.68, 0.06, 0.05), 0.45, coat=0.4),
    "frame": mat("frame", (0.96, 0.94, 0.88), 0.5),
    "glass": mat("glass", (1.0, 0.78, 0.4), 0.3, emit=(1.0, 0.62, 0.25), emit_strength=3.0),
    "shutter": mat("shutter", (0.08, 0.36, 0.16), 0.5),
    "wreath": mat("wreath", (0.06, 0.3, 0.1), 0.8),
    "bow": mat("bow", (0.85, 0.05, 0.05), 0.4),
    "gold": mat("gold", (1.0, 0.7, 0.2), 0.25, metal=1.0),
    "wire": mat("wire", (0.05, 0.12, 0.05), 0.6),
}
BULBS = [mat(f"bulb{i}", c, 0.3, emit=c, emit_strength=4.0) for i, c in enumerate(
    [(1, 0.1, 0.06), (0.1, 0.85, 0.2), (1, 0.62, 0.05), (0.15, 0.35, 1), (1, 0.3, 0.7)])]

parts = []


def keep(o, m):
    o.data.materials.append(m)
    parts.append(o)
    return o


def tint(o, lo, hi):
    """a vertex colour of its own for each object (logs differ a little)"""
    k = rng.uniform(lo, hi)
    me = o.data
    attr = me.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    for i in range(len(me.vertices)):
        attr.data[i].color = (k, k * rng.uniform(0.97, 1.0), k * rng.uniform(0.94, 1.0), 1)


def log(x0, x1, y, z, axis):
    """a log along x (axis 'x') or y, from x0 to x1 at (y, z); lumpy bark, its cut ends a separate disc"""
    L = abs(x1 - x0)
    bpy.ops.mesh.primitive_cylinder_add(vertices=14, radius=R, depth=L)
    o = bpy.context.object
    mid = (x0 + x1) / 2
    if axis == "x":
        o.rotation_euler = (0, math.pi / 2, 0)
        o.location = (mid, y, z)
    else:
        o.rotation_euler = (math.pi / 2, 0, 0)
        o.location = (y, mid, z)
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
    me = o.data
    for v in me.vertices:  # a gentle irregular bark
        n = math.sin(v.co.x * 7 + v.co.y * 5 + z * 13) * 0.012 + rng.uniform(-0.006, 0.006)
        r = Vector((0, v.co.y, v.co.z)) if axis == "x" else Vector((v.co.x, 0, v.co.z))
        if r.length > 1e-4:
            v.co += r.normalized() * n
    o.modifiers.new("s", "BEVEL").width = 0.02
    keep(o, M["log"])
    tint(o, 0.8, 1.15)
    # the cut ends: pale discs with growth rings shaded in
    for s in (-1, 1):
        bpy.ops.mesh.primitive_circle_add(vertices=14, radius=R * 0.93, fill_type="TRIFAN")
        e = bpy.context.object
        end = (x1 if s > 0 else x0) + s * 0.003
        if axis == "x":
            e.rotation_euler = (0, math.pi / 2 * s, 0)
            e.location = (end, y, z)
        else:
            e.rotation_euler = (-math.pi / 2 * s, 0, 0)
            e.location = (y, end, z)
        keep(e, M["logend"])
        tint(e, 0.85, 1.05)


# the walls: a log in every row of every wall, the short walls half a log higher, crossing at the corners
for row in range(ROWS):
    z = R + row * 2 * R * 0.96
    for y in (-D / 2, D / 2):
        log(-W / 2 - OVER, W / 2 + OVER, y, z, "x")
    for x in (-W / 2, W / 2):
        log(-D / 2 - OVER, D / 2 + OVER, x, z + R * 0.96, "y")

# the gable ends: shorter and shorter logs up to the ridge
RIDGE = WALL_H + 1.55
for row in range(6):
    z = WALL_H + R + row * 2 * R * 0.96
    half = (D / 2 + 0.05) * (1 - (z - WALL_H) / (RIDGE - WALL_H))
    if half < 0.2:
        break
    for x in (-W / 2, W / 2):
        log(-half, half, x, z, "y")

# the roof: two red board planes, eaves well out past the walls
EAVE_X, EAVE_Y = W / 2 + 0.55, D / 2 + 0.6
slope = math.atan2(RIDGE - WALL_H + 0.25, EAVE_Y)
pitch_len = math.hypot(EAVE_Y, RIDGE - WALL_H + 0.25) + 0.12
for s in (-1, 1):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.object
    o.scale = (EAVE_X * 2, pitch_len, 0.1)
    o.rotation_euler = (-s * slope, 0, 0)
    o.location = (0, s * EAVE_Y / 2, (RIDGE + 0.2 + WALL_H - 0.05) / 2)
    o.modifiers.new("b", "BEVEL").width = 0.03
    keep(o, M["roof"])

# the snow on the roof: a blanket lying on each board, thick in the middle, thinning to soft rounded edges at the gable
# ends, curling over the eave in a fat lip that sags between waves; a rounded roll along the ridge
ROOF_C_Z = (RIDGE + 0.2 + WALL_H - 0.05) / 2
T = 0.3
ridge_top = None
for s in (-1, 1):
    C = Vector((0, s * EAVE_Y / 2, ROOF_C_Z))
    d = Vector((0, s * math.cos(slope), -math.sin(slope)))   # down the slope
    n = Vector((0, s * math.sin(slope), math.cos(slope)))    # off the roof
    top = C - d * (pitch_len / 2) + n * 0.05
    ridge_top = top
    NU, NV = 64, 28
    L = pitch_len + 0.06
    U0 = EAVE_X + 0.06
    bm = bmesh.new()
    rows = []
    for j in range(NV + 1):
        v = L * j / NV
        row = []
        for i in range(NU + 1):
            u = -U0 + 2 * U0 * i / NU
            eu = min(1.0, (U0 - abs(u)) / 0.3)
            eu = eu * eu * (3 - 2 * eu)
            h = T * (0.25 + 0.75 * eu) + math.sin(u * 3.1 + s) * 0.035 + math.sin(u * 7.7 + v * 5.3) * 0.02
            p = top + d * v + n * h + Vector((u, 0, 0))
            # the lip: past the last 0.25 m it rolls over the eave and hangs a little
            over = (v - (L - 0.3)) / 0.3
            if over > 0:
                wave = 0.5 + 0.5 * math.sin(u * 2.4 + s * 1.3)
                p.z -= over * over * (0.18 + 0.12 * wave) * (0.4 + 0.6 * eu)
                p -= n * over * over * h * 0.5
            row.append(bm.verts.new(p))
        rows.append(row)
    for j in range(NV):
        for i in range(NU):
            bm.faces.new((rows[j][i], rows[j][i + 1], rows[j + 1][i + 1], rows[j + 1][i]))
    me = bpy.data.meshes.new("roofsnow")
    bm.to_mesh(me)
    bm.free()
    o = bpy.data.objects.new("roofsnow", me)
    scene.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    for f in me.polygons:
        f.use_smooth = True
    sol = o.modifiers.new("sol", "SOLIDIFY")
    sol.thickness = 0.06
    sol.offset = -1
    keep(o, M["snow"])
bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=0.24, depth=EAVE_X * 2 + 0.14)
o = bpy.context.object
o.rotation_euler = (0, math.pi / 2, 0)
o.location = (0, 0, ridge_top.z + T * 0.7)
o.scale = (1, 1.15, 0.7)
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
o.modifiers.new("sub", "SUBSURF").levels = 2
bpy.ops.object.shade_smooth()
keep(o, M["snow"])

# icicles along both eaves
eave_z = WALL_H - 0.12
for s in (-1, 1):
    x = -EAVE_X + 0.15
    while x < EAVE_X - 0.1:
        L = rng.uniform(0.12, 0.42)
        bpy.ops.mesh.primitive_cone_add(vertices=8, radius1=0.035, radius2=0.0, depth=L)
        o = bpy.context.object
        o.rotation_euler = (math.pi, 0, 0)
        o.location = (x, s * (EAVE_Y - 0.02), eave_z - L / 2 + 0.03)
        bpy.ops.object.shade_smooth()
        keep(o, M["ice"])
        x += rng.uniform(0.16, 0.34)

# the chimney: stones stacked in rows, a snow cap on top
CH = (1.25, 0.55)
z = WALL_H + 0.4
while z < RIDGE + 1.15:
    for i in range(3):
        for j in range(3):
            if 0 < i < 2 and 0 < j < 2:
                continue
            bpy.ops.mesh.primitive_cube_add(size=1)
            o = bpy.context.object
            o.scale = (0.2 + rng.uniform(-0.02, 0.03), 0.2 + rng.uniform(-0.02, 0.03), 0.17)
            o.location = (CH[0] - 0.2 + i * 0.2 + rng.uniform(-0.01, 0.01), CH[1] - 0.2 + j * 0.2, z)
            o.modifiers.new("b", "BEVEL").width = 0.035
            keep(o, M["stone"])
            tint(o, 0.75, 1.2)
    z += 0.18
bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=0.42)
o = bpy.context.object
o.location = (CH[0], CH[1], z + 0.02)
o.scale = (1.0, 1.0, 0.38)
bpy.ops.object.shade_smooth()
keep(o, M["snow"])

# the door: red boards in a white frame, a wreath with a red bow, a gold knob, a snowy step
FRONT = -D / 2 - R - 0.02
bpy.ops.mesh.primitive_cube_add(size=1)
o = bpy.context.object
o.scale = (0.9, 0.08, 1.85)
o.location = (0, FRONT, 0.95)
o.modifiers.new("b", "BEVEL").width = 0.03
keep(o, M["door"])
for dx in (-0.5, 0.5):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.object
    o.scale = (0.1, 0.12, 2.0)
    o.location = (dx, FRONT - 0.02, 1.0)
    keep(o, M["frame"])
bpy.ops.mesh.primitive_cube_add(size=1)
o = bpy.context.object
o.scale = (1.1, 0.12, 0.12)
o.location = (0, FRONT - 0.02, 1.98)
keep(o, M["frame"])
bpy.ops.mesh.primitive_torus_add(major_radius=0.22, minor_radius=0.07, major_segments=24, minor_segments=8)
o = bpy.context.object
o.rotation_euler = (math.pi / 2, 0, 0)
o.location = (0, FRONT - 0.07, 1.4)
keep(o, M["wreath"])
for k in range(10):
    a = k / 10 * math.tau
    bpy.ops.mesh.primitive_uv_sphere_add(segments=8, ring_count=6, radius=0.03)
    o = bpy.context.object
    o.location = (math.cos(a) * 0.22, FRONT - 0.13, 1.4 + math.sin(a) * 0.22)
    keep(o, BULBS[0] if k % 2 else M["gold"])
for s in (-1, 1):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=8, radius=0.07)
    o = bpy.context.object
    o.location = (s * 0.07, FRONT - 0.12, 1.2)
    o.scale = (1.2, 0.5, 0.8)
    keep(o, M["bow"])
bpy.ops.mesh.primitive_uv_sphere_add(segments=10, ring_count=8, radius=0.045)
o = bpy.context.object
o.location = (0.3, FRONT - 0.07, 0.95)
keep(o, M["gold"])
bpy.ops.mesh.primitive_cube_add(size=1)
o = bpy.context.object
o.scale = (1.3, 0.55, 0.16)
o.location = (0, FRONT - 0.3, 0.08)
o.modifiers.new("sub", "SUBSURF").levels = 2
keep(o, M["snow"])

# the windows: warm glass, a white cross frame, green shutters, a fat roll of snow on the sill
for wx in (-1.35, 1.35):
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.object
    o.scale = (0.8, 0.05, 0.7)
    o.location = (wx, FRONT + 0.03, 1.5)
    keep(o, M["glass"])
    for (sx, sz, px, pz) in ((0.92, 0.08, 0, 1.15), (0.92, 0.08, 0, 1.85), (0.08, 0.78, -0.42, 1.5), (0.08, 0.78, 0.42, 1.5),
                             (0.05, 0.7, 0, 1.5), (0.8, 0.05, 0, 1.5)):
        bpy.ops.mesh.primitive_cube_add(size=1)
        o = bpy.context.object
        o.scale = (sx, 0.08, sz)
        o.location = (wx + px, FRONT - 0.02, pz)
        keep(o, M["frame"])
    for s in (-1, 1):
        bpy.ops.mesh.primitive_cube_add(size=1)
        o = bpy.context.object
        o.scale = (0.36, 0.05, 0.8)
        o.location = (wx + s * 0.64, FRONT - 0.03, 1.5)
        o.modifiers.new("b", "BEVEL").width = 0.02
        keep(o, M["shutter"])
        for k in range(4):  # the shutter's slats
            bpy.ops.mesh.primitive_cube_add(size=1)
            o = bpy.context.object
            o.scale = (0.3, 0.03, 0.025)
            o.location = (wx + s * 0.64, FRONT - 0.06, 1.25 + k * 0.17)
            keep(o, M["shutter"])
            tint(o, 0.7, 0.8)
    bpy.ops.mesh.primitive_cylinder_add(vertices=14, radius=0.09, depth=0.98)
    o = bpy.context.object
    o.rotation_euler = (0, math.pi / 2, 0)
    o.location = (wx, FRONT - 0.07, 1.14)
    o.scale = (1, 1.3, 0.8)
    o.modifiers.new("sub", "SUBSURF").levels = 1
    bpy.ops.object.shade_smooth()
    keep(o, M["snow"])

# lights along the front eave on a sagging wire
pts = []
for k in range(5):
    pts.append((-EAVE_X + 0.1 + k * (2 * EAVE_X - 0.2) / 4, -(EAVE_Y - 0.05), eave_z - 0.05))
n = 0
for a, b in zip(pts, pts[1:]):
    for t in range(9):
        f = t / 9
        p = Vector(a).lerp(Vector(b), f) - Vector((0, 0, math.sin(f * math.pi) * 0.18))
        bpy.ops.mesh.primitive_uv_sphere_add(segments=8, ring_count=6, radius=0.045)
        o = bpy.context.object
        o.location = p - Vector((0, 0, 0.05))
        o.scale = (0.8, 0.8, 1.2)
        keep(o, BULBS[n % 5])
        n += 1
curve = bpy.data.curves.new("wire", "CURVE")
curve.dimensions = "3D"
curve.bevel_depth = 0.008
sp = curve.splines.new("POLY")
wire = []
for a, b in zip(pts, pts[1:]):
    for t in range(9):
        f = t / 9
        wire.append(Vector(a).lerp(Vector(b), f) - Vector((0, 0, math.sin(f * math.pi) * 0.18)))
wire.append(Vector(pts[-1]))
sp.points.add(len(wire) - 1)
for i, p in enumerate(wire):
    sp.points[i].co = (*p, 1)
wo = bpy.data.objects.new("wire", curve)
scene.collection.objects.link(wo)
bpy.context.view_layer.objects.active = wo
wo.select_set(True)
bpy.ops.object.convert(target="MESH")
keep(bpy.context.object, M["wire"])

# a drift of snow round the foot of the walls
for side in range(4):
    along = W if side < 2 else D
    for k in range(7):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=14, ring_count=8, radius=1)
        o = bpy.context.object
        f = (k + 0.5) / 7 - 0.5
        if side < 2:
            o.location = (f * along, (D / 2 + 0.3) * (1 if side else -1), 0)
        else:
            o.location = ((W / 2 + 0.3) * (1 if side == 3 else -1), f * along, 0)
        if side == 0 and abs(f * along) < 0.8:  # clear of the door
            bpy.data.objects.remove(o)
            continue
        o.scale = (along / 7 * 0.85 if side < 2 else 0.5, along / 7 * 0.85 if side >= 2 else 0.5, rng.uniform(0.18, 0.3))
        bpy.ops.object.shade_smooth()
        keep(o, M["snow"])

# one object a material (fewer draws), modifiers applied, origin at the floor
bpy.ops.object.select_all(action="DESELECT")
for o in parts:
    o.select_set(True)
bpy.context.view_layer.objects.active = parts[0]
bpy.ops.object.convert(target="MESH")
for m in list(M.values()) + BULBS:
    group = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.data.materials and o.data.materials[0] == m]
    if len(group) < 2:
        continue
    bpy.ops.object.select_all(action="DESELECT")
    for o in group:
        o.select_set(True)
    bpy.context.view_layer.objects.active = group[0]
    bpy.ops.object.join()
for o in bpy.context.scene.objects:
    if o.type == "MESH" and not o.data.color_attributes:
        attr = o.data.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
        for i in range(len(o.data.vertices)):
            attr.data[i].color = (1, 1, 1, 1)
bpy.ops.export_scene.gltf(filepath=OUT_PATH, export_format="GLB", export_apply=True, export_yup=True,
                          export_vertex_color="ACTIVE", export_all_vertex_colors=False)
tris = sum(len(o.data.polygons) for o in bpy.context.scene.objects if o.type == "MESH")
print(f"cottage: {len(bpy.context.scene.objects)} objects, {tris} faces -> {OUT_PATH}")
