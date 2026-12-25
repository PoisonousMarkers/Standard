"""shot.py MODEL.glb OUT.jpg view[,view..] [--clay] [--n 32] [--w 900 --h 600] [--cols 3] [--hide barrel,sight] [--add part.glb@x,y,z ...] [--bolt .051] [--blend obj,obj file]
Close-ups in Cycles. Places in the space of the game file (metres, +Y up, front -Z)."""
import sys, math, argparse
import bpy, numpy as np
from mathutils import Vector, Matrix
from PIL import Image
V = {  # target, direction from target to camera, distance
 "L": ((0,.0,0),(-1,.12,-.18),1.75), "R": ((0,.0,0),(1,.12,.18),1.75), "Lf": ((0,0,0),(-1,.35,-.9),1.75), "Rb": ((0,0,0),(.8,.35,1),1.75), "under": ((0,0,0),(-.5,-1,-.35),1.7), "top": ((0,0,0),(.15,1,.12),1.7),
 "buttL": ((0,.03,.40),(-1,.15,.25),.55), "buttR": ((0,.03,.40),(1,.15,.25),.55), "portL": ((-.02,.05,.34),(-1,.25,.2),.26), "portR": ((.02,.05,.34),(1,.25,.2),.26),
 "back": ((0,.02,.45),(.45,.3,1),.5), "cheek": ((0,.08,.3),(-.35,1,.5),.5),
 "midL": ((0,.06,.05),(-1,.2,-.1),.55), "midR": ((0,.06,.05),(1,.2,-.1),.55), "handleL": ((-.03,.06,.09),(-1,.35,.3),.26), "handleR": ((.03,.06,.09),(1,.35,.3),.26),
 "foreL": ((0,.04,-.24),(-1,.2,-.25),.55), "foreR": ((0,.04,-.24),(1,.2,-.25),.55), "seamL": ((-.02,.05,-.36),(-1,.25,-.6),.24), "seamR": ((.02,.05,-.36),(1,.25,-.6),.24),
 "muz": ((0,.05,-.47),(-.7,.3,-1),.36), "muz2": ((0,.05,-.45),(.9,.4,-.3),.36), "bore": ((0,.055,-.5),(-.18,.08,-1),.3),
 "sightF": ((0,.155,-.09),(-.6,.25,-1),.28), "sightB": ((0,.155,.12),(-.5,.35,1),.28), "sightL": ((0,.155,.0),(-1,.15,.1),.42), "sightR": ((0,.155,.0),(1,.15,.1),.42), "aim": ((0,.156,-.1),(0,0,1),.42), "through": ((0,.156,0),(0,0,-1),.6),
 "magL": ((0,-.08,.27),(-1,.05,.1),.45), "magR": ((0,-.08,.27),(1,.05,.1),.45), "window": ((-.02,-.08,.27),(-1,.2,-.3),.2), "well": ((0,-.02,.27),(-.5,-1,.4),.4), "wellin": ((0,.0,.27),(.1,-1,.1),.3),
 "gripL": ((0,-.06,.13),(-1,.0,-.2),.45), "trig": ((0,-.02,.08),(-.8,-.3,-.9),.32), "belly": ((0,-.0,-.2),(-.4,-1,-.2),.5), "belly2": ((0,-.03,.2),(.4,-1,.2),.6), "vents": ((-.02,.01,-.24),(-1,-.1,-.2),.28), "seat": ((0,.05,-.37),(-.45,.25,-1),.2), "hoop": ((0,-.03,.46),(-.8,.1,.8),.26),
 "rail": ((0,.13,.05),(-.5,.6,.8),.4), "handstop": ((0,0,-.28),(-.7,-.5,-.8),.26), "fps": ((0,.07,-.1),(.10,.17,.62),.62),
}
ap = argparse.ArgumentParser()
ap.add_argument("model"); ap.add_argument("out"); ap.add_argument("views")
ap.add_argument("--clay", action="store_true"); ap.add_argument("--n", type=int, default=24); ap.add_argument("--w", type=int, default=750); ap.add_argument("--h", type=int, default=520)
ap.add_argument("--cols", type=int, default=3); ap.add_argument("--hide", default=""); ap.add_argument("--only", default=""); ap.add_argument("--add", nargs="*", default=[]); ap.add_argument("--bolt", type=float, default=0); ap.add_argument("--lens", type=float, default=60)
ap.add_argument("--gloss", action="store_true"); ap.add_argument("--dist", type=float, default=1); ap.add_argument("--flat", action="store_true", help="albedo only")
a = ap.parse_args()
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
def imp(p):
    b = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=p); n = [o for o in bpy.data.objects if o not in b]
    bones = {q.custom_shape for o in n if o.type == "ARMATURE" for q in o.pose.bones if q.custom_shape}
    for o in bones: o.hide_render = True
    return [o for o in n if o.type == "MESH" and o not in bones], n
ms, _ = imp(a.model)
for o in ms:
    k = o.name.split(".")[0]
    if k in a.hide.split(",") or (a.only and k not in a.only.split(",")): o.hide_render = True
    if a.bolt and k == "bolt": o.matrix_world = Matrix.Translation((0, -a.bolt, 0)) @ o.matrix_world
for s in a.add:
    p, at = s.split("@"); x, y, z = map(float, at.split(","))
    m2, n2 = imp(p); r = bpy.data.objects.new("slot", None); sc.collection.objects.link(r)
    for o in n2:
        if o.parent is None: 
            mw = o.matrix_world.copy(); o.parent = r; o.matrix_parent_inverse.identity(); o.matrix_basis = mw
    r.matrix_world = Matrix.Translation((x, -z, y)); ms += m2
if a.clay or a.gloss:
    c = bpy.data.materials.new("clay"); c.use_nodes = True; b = c.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (.35,.35,.35,1); b.inputs["Roughness"].default_value = .25 if a.gloss else .6
    for o in ms:
        for i in range(len(o.material_slots)): o.material_slots[i].material = c
if a.flat:
    for m in bpy.data.materials:
        if m.node_tree:
            t = [n for n in m.node_tree.nodes if n.type == "TEX_IMAGE" and n.image.colorspace_settings.name == "sRGB"]; out = [n for n in m.node_tree.nodes if n.type == "OUTPUT_MATERIAL"]
            if t and out: e = m.node_tree.nodes.new("ShaderNodeEmission"); m.node_tree.links.new(t[0].outputs[0], e.inputs[0]); m.node_tree.links.new(e.outputs[0], out[0].inputs[0])
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; nt = w.node_tree
bg = nt.nodes["Background"]; tc = nt.nodes.new("ShaderNodeTexCoord"); sp = nt.nodes.new("ShaderNodeSeparateXYZ"); rp = nt.nodes.new("ShaderNodeValToRGB"); mp = nt.nodes.new("ShaderNodeMapRange")
nt.links.new(tc.outputs["Generated"], sp.inputs[0]); mp.inputs[1].default_value = -1; nt.links.new(sp.outputs[2], mp.inputs[0]); nt.links.new(mp.outputs[0], rp.inputs[0]); nt.links.new(rp.outputs[0], bg.inputs[0])
e = rp.color_ramp.elements; e[0].position, e[0].color = .40, (.16,.145,.13,1); e[1].position, e[1].color = .62, (.62,.66,.70,1); bg.inputs[1].default_value = .75
L = bpy.data.lights.new("sun", "SUN"); L.energy = 2.6; L.angle = math.radians(4); L.color = (1,.94,.86); so = bpy.data.objects.new("sun", L); sc.collection.objects.link(so)
cam = bpy.data.cameras.new("c"); cam.lens = a.lens; cam.clip_start = .005; co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
sc.render.engine = "CYCLES"; sc.cycles.samples = 2 if a.flat else a.n; sc.cycles.use_denoising = not a.flat; sc.cycles.max_bounces = 4; sc.render.resolution_x, sc.render.resolution_y = a.w, a.h
sc.view_settings.view_transform = "Standard" if a.flat else "AgX"; sc.view_settings.exposure = 0 if a.flat else .3
if not a.flat: sc.view_settings.look = "AgX - Medium High Contrast"
ims = []
for i, v in enumerate(a.views.split(",")):
    t, d, dist = V[v]; g = lambda p: Vector((p[0], -p[2], p[1]))
    d = g(d).normalized(); co.location = g(t) + d * dist * a.dist
    co.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    q = d.to_track_quat("Z", "Y"); sun = (d * .55 + q @ Vector((-.8, .75, 0))).normalized(); so.rotation_euler = sun.to_track_quat("Z", "Y").to_euler()
    sc.render.filepath = f"/root/work/halyard/r/_{abs(hash(a.out))}_{i}.png"; bpy.ops.render.render(write_still=True); ims.append(Image.open(sc.render.filepath).convert("RGB"))
c = min(a.cols, len(ims)); S = Image.new("RGB", (a.w * c, a.h * -(-len(ims) // c)))
for i, m in enumerate(ims): S.paste(m, (i % c * a.w, i // c * a.h))
S.save(a.out, quality=93)
