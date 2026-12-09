# A look at a model before it goes in the game: each .glb named rendered from the front three-quarters and the side
# (Blender's workbench, vertex colours), one PNG each into the output folder.
#   flatpak run --filesystem=home org.blender.Blender --background --factory-startup --python preview.py -- <out dir> <a.glb> ...
import math
import os
import sys

import bpy
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:]
OUT = argv[0]
for path in argv[1:]:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=path)
    objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    lo = Vector((min((o.matrix_world @ Vector(b))[i] for o in objs for b in o.bound_box) for i in range(3)))
    hi = Vector((max((o.matrix_world @ Vector(b))[i] for o in objs for b in o.bound_box) for i in range(3)))
    c, size = (lo + hi) / 2, (hi - lo).length
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "VERTEX"
    sc.display.shading.show_shadows = True
    sc.display.shading.show_cavity = True
    sc.render.resolution_x, sc.render.resolution_y = 900, 700
    sc.world = bpy.data.worlds.new("w")
    sc.world.color = (0.35, 0.42, 0.5)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.lens = 50
    for tag, (az, el) in (("a", (-0.6, 0.35)), ("b", (math.pi / 2 + 0.05, 0.12))):
        d = size * 1.45
        cam.location = c + Vector((math.sin(az) * math.cos(el) * d, -math.cos(az) * math.cos(el) * d, math.sin(el) * d))
        cam.rotation_euler = (c - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(OUT, os.path.basename(path)[:-4] + "-" + tag + ".png")
        bpy.ops.render.render(write_still=True)
print("preview done")
