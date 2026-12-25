"""Tries all 19 parts on the gun.  parts19.py gun.glb out.jpg"""
import bpy, sys, glob, math, os
from mathutils import Matrix, Vector
from PIL import Image, ImageDraw
gun, out = sys.argv[1:3]; G = "/mnt/project-files/art/wrackline/halyard-claude/from-gun-mods/"
AT = dict(barrel=(0,.052,-.414), magazine=(0,-.045,.266), sight=(0,.137,.05))
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
def imp(p):
    b = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=p); n = [o for o in bpy.data.objects if o not in b]
    bones = {q.custom_shape for o in n if o.type == "ARMATURE" for q in o.pose.bones if q.custom_shape}
    for o in bones: o.hide_render = True
    return n, [o for o in n if o.type == "MESH" and o not in bones]
_, ms = imp(gun); O = {o.name.split(".")[0]: o for o in ms}
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; b = w.node_tree.nodes["Background"]; b.inputs[0].default_value = (.55,.58,.62,1); b.inputs[1].default_value = .8
L = bpy.data.lights.new("s","SUN"); L.energy = 2.6; L.angle = .07; so = bpy.data.objects.new("s", L); so.rotation_euler = (.7,.35,2.2); sc.collection.objects.link(so)
cam = bpy.data.cameras.new("c"); cam.lens = 50; cam.clip_start = .005; co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
sc.render.engine = "CYCLES"; sc.cycles.samples = 10; sc.cycles.use_denoising = True; sc.render.resolution_x, sc.render.resolution_y = 480, 330; sc.view_settings.view_transform = "AgX"; sc.view_settings.exposure = .3
V = lambda p: Vector((p[0], -p[2], p[1]))
VIEW = dict(barrel=((0,.05,-.45),(-.75,.35,-.55),.62), magazine=((0,-.09,.25),(-.9,-.25,-.35),.62), sight=((0,.14,.04),(-.75,.45,.5),.55))
F = sorted(glob.glob(G + "halyard_*.glb")); I = []
for f in F:
    k = os.path.basename(f)[8:-4]; slot = k.split("_")[0]
    n, m = imp(f); r = bpy.data.objects.new("slot", None); sc.collection.objects.link(r)
    for o in n:
        if o.parent is None: mw = o.matrix_world.copy(); o.parent = r; o.matrix_parent_inverse.identity(); o.matrix_basis = mw
    r.matrix_world = Matrix.Translation(V(AT[slot])); bpy.context.view_layer.update(); O[slot].hide_render = True
    at, d, dist = VIEW[slot]; at, d = V(at), V(d).normalized(); co.location = at + d * dist; co.rotation_euler = (-d).to_track_quat("-Z","Y").to_euler()
    lo = [min((o.matrix_world @ v.co)[i] for o in m for v in o.data.vertices) for i in range(3)]; hi = [max((o.matrix_world @ v.co)[i] for o in m for v in o.data.vertices) for i in range(3)]
    print("X", k, "x", [round(lo[0],3), round(hi[0],3)], "y", [round(lo[2],3), round(hi[2],3)], "z", [round(-hi[1],3), round(-lo[1],3)])
    p = f"/tmp/p19_{k}.png"; sc.render.filepath = p; bpy.ops.render.render(write_still=True); im = Image.open(p).convert("RGB"); ImageDraw.Draw(im).text((6,4), k, fill=(0,0,0)); I.append(im)
    O[slot].hide_render = False
    for o in n + [r]: bpy.data.objects.remove(o)
S = Image.new("RGB", (480*4, 330*5))
for i, im in enumerate(I): S.paste(im, (i % 4 * 480, i // 4 * 330))
S.save(out, quality=90)
