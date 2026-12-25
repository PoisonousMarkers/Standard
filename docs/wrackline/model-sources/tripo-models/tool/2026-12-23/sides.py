"""Six views of a finished file.  sides.py GLB OUT [w h samples]"""
import bpy, sys, math
from mathutils import Vector
from PIL import Image, ImageDraw, ImageFont
glb, out = sys.argv[1:3]; W, H, N = [int(x) for x in sys.argv[3:6]] or (1400, 900, 48)
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=glb); sc = bpy.context.scene
bones = {q.custom_shape for o in sc.objects if o.type == "ARMATURE" for q in o.pose.bones if q.custom_shape}
ms = [o for o in sc.objects if o.type == "MESH" and o not in bones]
for o in bones: o.hide_render = True
P = [o.matrix_world @ v.co for o in ms for v in o.data.vertices]; lo = Vector([min(p[i] for p in P) for i in range(3)]); hi = Vector([max(p[i] for p in P) for i in range(3)]); mid = (lo + hi) / 2
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; nt = w.node_tree; bg = nt.nodes["Background"]; bg.inputs[0].default_value = (.60, .64, .69, 1); bg.inputs[1].default_value = .75
L = bpy.data.lights.new("s", "SUN"); L.energy = 2.6; L.angle = .06; L.color = (1, .95, .88); so = bpy.data.objects.new("s", L); sc.collection.objects.link(so)
cam = bpy.data.cameras.new("c"); cam.lens = 85; cam.clip_start = .01; co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
sc.render.engine = "CYCLES"; sc.cycles.samples = N; sc.cycles.use_denoising = True; sc.cycles.max_bounces = 5; sc.render.resolution_x, sc.render.resolution_y = W, H; sc.view_settings.view_transform = "AgX"; sc.view_settings.look = "AgX - Medium High Contrast"; sc.view_settings.exposure = .35
# in Blender after import: the nose points to +Y, the model's right side is +X
V = {"left": (-1, 0, .05), "right": (1, 0, .05), "front left": (-.75, 1, .35), "back right": (.75, -1, .45), "from above": (-.35, .25, 1), "from below": (-.45, .65, -.8)}
I = []; f = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", W // 45) if __import__("os").path.exists("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf") else None
for k, d in V.items():
    d = Vector(d).normalized(); r = d.to_track_quat("Z", "Y"); R = r.to_matrix().inverted(); q = [R @ (p - mid) for p in P[::7]]
    t = math.tan(cam.angle_x / 2); dist = max(max(abs(p.x) / t + p.z, abs(p.y) / (t * H / W) + p.z) for p in q) * 1.07
    co.location = mid + d * dist; co.rotation_euler = r.to_euler(); s = r @ Vector((-.5, .75, .75)); so.rotation_euler = s.to_track_quat("Z", "Y").to_euler()
    p = f"/tmp/side_{k.replace(' ', '')}.png"; sc.render.filepath = p; bpy.ops.render.render(write_still=True); im = Image.open(p).convert("RGB"); ImageDraw.Draw(im).text((W // 60, W // 80), k, fill=(20, 22, 24), font=f); I.append(im)
S = Image.new("RGB", (W * 2, H * 3))
for i, im in enumerate(I): S.paste(im, (i % 2 * W, i // 2 * H))
S.save(out, quality=91)
