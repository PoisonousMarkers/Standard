"""Tripo's fitted surface beside the source, same light: python cmp.py OUT.jpg view[,view] [clay]"""
import sys
sys.path.insert(0, "/tmp/a/src")
import bpy, numpy as np
from mathutils import Vector
import kit
from PIL import Image
out, vs = sys.argv[1], sys.argv[2].split(",")
VW = dict(chest=((-.35, -1, .1), (0, -.1, 1.33), .52), head=((-.6, -1, .05), (0, -.03, 1.68), .36), arm=((.5, -1, .3), (.42, 0, 1.27), .42), hand=((.7, -1, .5), (.70, -.03, 1.02), .28), knee=((.35, -1, .1), (.14, -.06, .5), .45), boot=((.8, -1, .35), (.15, -.06, .1), .40), hip=((-.5, -1, .1), (0, -.05, .93), .50), back=((.3, 1, .1), (0, .1, 1.3), .55), leg=((.6, 1, .1), (.12, 0, .45), .7))
b = np.load("/tmp/a/tripo/body.npz"); s = np.load("/tmp/a/tp/src.npz")
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene; kit._cycles(16); sc.cycles.use_denoising = True
sc.view_settings.view_transform = "Standard"; sc.world = bpy.data.worlds.new("w"); sc.world.use_nodes = True; sc.world.node_tree.nodes["Background"].inputs[0].default_value = (.4, .43, .46, 1)
m = bpy.data.materials.new("c"); m.use_nodes = True; m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.4, .4, .4, 1); m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = .45
L = bpy.data.lights.new("k", "SUN"); L.energy, L.angle = 3, .1; k = bpy.data.objects.new("k", L); sc.collection.objects.link(k)
c = bpy.data.cameras.new("c"); c.type = "ORTHO"; co = bpy.data.objects.new("c", c); sc.collection.objects.link(co); sc.camera = co
sc.render.resolution_x = sc.render.resolution_y = 900; sc.render.image_settings.file_format = "JPEG"
g = Image.new("RGB", (1800, 900 * len(vs)))
def crop(P, F, cen, r):
    q = P[F].mean(1); w = np.linalg.norm(q - cen, axis=1) < r; F = F[w]; u, ix = np.unique(F, return_inverse=True); return P[u], ix.reshape(-1, 3)
for i, v in enumerate(vs):
    d, cen, sp = VW[v]; d = Vector(d).normalized(); c.ortho_scale = sp; co.location = Vector(cen) + d * 3; co.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    k.rotation_euler = (d + Vector((0, 0, .9)) + d.cross(Vector((0, 0, 1))) * -.8).to_track_quat("Z", "Y").to_euler()
    for j, (P, F) in enumerate(((s["V"], s["T"]), (b["P"], b["F"]))):
        P2, F2 = crop(P, F, np.array(cen), sp * .85); me = bpy.data.meshes.new("m"); me.from_pydata(P2, [], F2); me.shade_smooth() if hasattr(me, "shade_smooth") else None
        me.materials.append(m); o = bpy.data.objects.new("m", me); sc.collection.objects.link(o); sc.render.filepath = "/tmp/a/tp/_c.jpg"; bpy.ops.render.render(write_still=True); bpy.data.objects.remove(o); bpy.data.meshes.remove(me)
        g.paste(Image.open("/tmp/a/tp/_c.jpg"), (j * 900, i * 900))
g.save(out, quality=90)
