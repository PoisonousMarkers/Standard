"""Plain pictures of the standing figure for Tripo: python tshot.py VIEWS SIZE SAMPLES [OUT]. Same distance, light and scale in every view."""
import sys
sys.path.insert(0, "/tmp/a/src")
import bpy
import kit
from wearer import *  # noqa
import wearer
from armour import LIB
import regular2  # noqa
import numpy as np
from mathutils import Vector
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/tpose.blend")
ONLY = sys.argv[4] if len(sys.argv) > 4 else None
views, size, sm = sys.argv[1].split(","), int(sys.argv[2]), int(sys.argv[3])
LIB["visor"] = dict(col="#06080B", rough=.16)
if ONLY:                       # one piece alone
    import pickle
    keep = {o for n, q in pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))["parts"].items() if n in ONLY.split("+") for o in q}
    for o in bpy.data.objects:
        o.hide_render = o.type == "MESH" and o.name not in keep
for m in bpy.data.materials:
    if m.name.split(".")[0] in LIB:
        q = LIB[m.name.split(".")[0]]
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        b, o = nt.nodes.new("ShaderNodeBsdfPrincipled"), nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(b.outputs[0], o.inputs[0])
        b.inputs["Base Color"].default_value = (*kit.lin(q["col"]), 1)
        b.inputs["Roughness"].default_value = max(.45, q.get("rough", .6)) if not m.name.startswith("visor") else .22
        b.inputs["Metallic"].default_value = 0
    elif m.name.startswith("suit") and m.use_nodes:        # clean cloth: no mud on the legs
        for n in m.node_tree.nodes:
            if n.type == "MAP_RANGE" and abs(n.inputs[1].default_value - .15) < 1e-4:
                n.inputs[3].default_value = n.inputs[4].default_value = 0
sc = bpy.context.scene
kit._cycles(sm)
sc.cycles.use_denoising = True
sc.view_settings.view_transform = "Standard"
sc.view_settings.look = "None"
sc.render.film_transparent = True
sc.world = bpy.data.worlds.new("even")
sc.world.use_nodes = True
bg = sc.world.node_tree.nodes["Background"]
bg.inputs[0].default_value, bg.inputs[1].default_value = (1, 1, 1, 1), .85
sun = bpy.data.lights.new("key", "SUN")
sun.energy, sun.angle = 1.25, math.radians(25)
so = bpy.data.objects.new("key", sun)
sc.collection.objects.link(so)
cam = bpy.data.cameras.new("c")
cam.type, cam.ortho_scale = "ORTHO", 2.0
co = bpy.data.objects.new("c", cam)
sc.collection.objects.link(co)
sc.camera = co
V = dict(front=((0, -1, 0), (0, 0, .910), 1.96), back=((0, 1, 0), (0, 0, .910), 1.96), left=((1, 0, 0), (0, 0, .910), 1.96), right=((-1, 0, 0), (0, 0, .910), 1.96),
         hfront=((0, -1, 0), (0, -.02, 1.690), .37), hback=((0, 1, 0), (0, -.02, 1.690), .37), hleft=((1, 0, 0), (0, -.02, 1.690), .37), hright=((-1, 0, 0), (0, -.02, 1.690), .37))
for v in views:
    d, c, sp = V[v]
    d = Vector(d).normalized()
    cam.ortho_scale = sp
    co.location = Vector(c) + d * 4
    co.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    so.rotation_euler = (d + Vector((0, 0, .9)) + d.cross(Vector((0, 0, 1))) * -.35).to_track_quat("Z", "Y").to_euler()
    sc.render.resolution_x = sc.render.resolution_y = size
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGBA"
    sc.render.filepath = f"/tmp/a/tp/{v}.png"
    bpy.ops.render.render(write_still=True)
    from PIL import Image
    a = Image.open(f"/tmp/a/tp/{v}.png").convert("RGBA")
    g = Image.new("RGBA", a.size, (128, 130, 132, 255))
    Image.alpha_composite(g, a).convert("RGB").save(f"/tmp/a/tp/{v}.png")
