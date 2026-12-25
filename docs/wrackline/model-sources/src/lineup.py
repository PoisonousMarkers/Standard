"""One picture of the whole set at true scale, loaded from the exported GLBs: python lineup.py OUT_DIR PICTURE.png [samples] [divide]"""
import math
import os
import sys

import bpy
from mathutils import Vector

import kit
import stage

out, pic = sys.argv[1], sys.argv[2]
samples = int(sys.argv[3]) if len(sys.argv) > 3 else 48
div = int(sys.argv[4]) if len(sys.argv) > 4 else 1

# name, x, y (metres, camera looks along -Y from +Y), turn in degrees, lift
SPOTS = [
    ("gantry", 4.2, -20.0, 24, 0), ("bulwark", 6.4, -1.0, 34, 0), ("kiln", 3.3, 0.8, 20, 0), ("plumb", -4.6, -1.2, -18, 0),
    ("drover", 0.9, 1.4, 22, 0), ("wracker", -1.0, 2.2, -20, 0), ("picker", -2.5, 2.8, -40, 0), ("locker", -7.4, 0.4, -34, 0),
    ("lark", -6.1, 1.0, -14, 1.75),
]
kit.reset()
bpy.context.scene.render.engine = "CYCLES"
stage._setup(22.0)
for name, x, y, turn, lift in SPOTS:
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(out, "models", name + ".glb"))
    root = [o for o in bpy.data.objects if o not in before and o.parent is None][0]
    spot = bpy.data.objects.new("spot_" + name, None)
    bpy.context.scene.collection.objects.link(spot)
    root.parent = spot
    spot.location = (-x, y, lift)
    spot.rotation_euler.z = math.radians(turn)
sc = bpy.context.scene
cam = bpy.data.cameras.new("cam")
cam.lens = 32
co = bpy.data.objects.new("cam", cam)
sc.collection.objects.link(co)
co.location = (0, 17.5, 2.2)
co.rotation_euler = (Vector((0, 0, 4.3)) - co.location).to_track_quat("-Z", "Y").to_euler()
cam.clip_end = 2000
sc.camera = co
sc.render.resolution_x, sc.render.resolution_y = 2560 // div, 1440 // div
sc.cycles.samples = samples
sc.render.filepath = os.path.abspath(pic)
bpy.ops.render.render(write_still=True)
