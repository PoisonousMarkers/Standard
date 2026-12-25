"""Plain look at any glb or blend: python look3.py FILE OUTPREFIX VIEWS SIZE SAMPLES [clay]; views name:dx,dy,dz:cx,cy,cz:span"""
import sys, math
sys.path.insert(0, "/tmp/a/src")
import bpy, numpy as np
from mathutils import Vector
import kit
f, out, views, size, sm = sys.argv[1:6]
if f.endswith("glb"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=f)
else:
    bpy.ops.wm.open_mainfile(filepath=f)
if "clay" in sys.argv:
    m = bpy.data.materials.new("clay"); m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.45, .45, .45, 1)
    for o in bpy.data.objects:
        if o.type == "MESH":
            for i in range(len(o.data.materials)): o.data.materials[i] = m
sc = bpy.context.scene
kit._cycles(int(sm)); sc.cycles.use_denoising = True
sc.view_settings.view_transform, sc.view_settings.look = "Standard", "None"
sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True
sc.world.node_tree.nodes["Background"].inputs[0].default_value = (.5, .52, .55, 1)
L = bpy.data.lights.new("k", "SUN"); L.energy, L.angle = 2.6, .2
k = bpy.data.objects.new("k", L); sc.collection.objects.link(k)
c = bpy.data.cameras.new("c"); c.type = "ORTHO"; co = bpy.data.objects.new("c", c); sc.collection.objects.link(co); sc.camera = co
for o in bpy.data.objects:
    if o.type == "MESH": bb = [o.matrix_world @ Vector(q) for q in o.bound_box]; print(o.name, len(o.data.polygons), np.min(bb, 0).round(3), np.max(bb, 0).round(3))
for v in views.split(";"):
    n, d, ce, sp = v.split(":")
    d = Vector([*map(float, d.split(","))]).normalized(); c.ortho_scale = float(sp)
    co.location = Vector([*map(float, ce.split(","))]) + d * 4; co.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    k.rotation_euler = (d + Vector((0, 0, .8)) + d.cross(Vector((0, 0, 1))) * -.7).to_track_quat("Z", "Y").to_euler()
    sc.render.resolution_x = sc.render.resolution_y = int(size); sc.render.image_settings.file_format = "JPEG"; sc.render.image_settings.quality = 90
    sc.render.filepath = f"{out}_{n}.jpg"; bpy.ops.render.render(write_still=True)
