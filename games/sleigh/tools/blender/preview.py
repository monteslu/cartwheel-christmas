# A quick look at each model: one three-quarter front view per .glb, rendered with Cycles on the CPU (off every GPU).
#
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup \
#     --python /abs/games/sleigh/tools/blender/preview.py -- /abs/models_dir /abs/out_dir [name ...]
import math
import os
import sys

import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = os.path.abspath(argv[0]), os.path.abspath(argv[1])
ONLY = set(argv[2:])
os.makedirs(OUT, exist_ok=True)

for f in sorted(os.listdir(SRC)):
    if not f.endswith(".glb") or (ONLY and f[:-4] not in ONLY):
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, f))
    pts = [o.matrix_world @ Vector(c) for o in bpy.context.scene.objects if o.type == "MESH" for c in o.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    c = (lo + hi) / 2
    r = (hi - lo).length / 2
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.render.resolution_x, scene.render.resolution_y = 640, 480
    world = bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.07, 0.16, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    d = r * 2.6
    cam.location = c + Vector((d * 0.55, -d * 0.8, d * 0.35))
    cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (math.radians(50), 0, math.radians(30))
    scene.collection.objects.link(sun)
    scene.render.filepath = os.path.join(OUT, f[:-4] + ".png")
    bpy.ops.render.render(write_still=True)
    print("rendered", scene.render.filepath)
