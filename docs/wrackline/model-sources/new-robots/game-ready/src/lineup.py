"""True-scale line-up: the nine new robots, today's five smaller ones and the player, square on from the side. python lineup.py out.png width spp"""
import sys, json
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from rk import *
out, W, spp = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
NEW = "/home/user/w/out/blend/"
OLD = "/mnt/project-files/art/wrackline/codex-night/robots/v02/"
begin(False, 1.)
C.preferences.filepaths.use_load_ui = False if hasattr(C.preferences.filepaths, "use_load_ui") else False


def bring(kind, name):
    """Adds a robot under one empty and returns (empty, size)."""
    before = set(D.objects)
    if kind == "new":
        with D.libraries.load(NEW + name + ".blend") as (src, dst):
            dst.objects = [o for o in src.objects]
        obs = [o for o in dst.objects if o]
        for o in obs:
            C.scene.collection.objects.link(o)
    else:
        bpy.ops.import_scene.gltf(filepath=name)
        for o in [o for o in D.objects if o not in before and o.name.startswith("Icosphere")]:
            D.objects.remove(o)
        obs = [o for o in D.objects if o not in before]
    e = D.objects.new("hold_" + str(len(D.objects)), None)
    C.scene.collection.objects.link(e)
    for o in obs:
        if o.parent is None:
            o.parent = e
    C.view_layer.update()
    return e, obs


# name, kind, yaw, x, height of the lowest point (None = as built), label
PL = "/mnt/project-files/art/wrackline/codex-player/files/wracker.glb"
ROW = json.loads(open(sys.argv[4]).read())
marks = []
for it in ROW:
    path = {"new": it["name"], "old": OLD + it["name"] + ".glb", "player": PL}[it["kind"]]
    e, obs = bring("new" if it["kind"] == "new" else "glb", path)
    e.rotation_euler = (0, 0, RAD(it.get("yaw", -62) + (180 if it["kind"] == "old" else 0)))
    for a in obs:                                       # the player stands with the arms down, not in the modelling pose
        if a.type == "ARMATURE" and it["kind"] == "player":
            for n in ("arm_L", "arm_R"):
                b = a.pose.bones[n]
                ax = (a.pose.bones[n.replace("arm", "fore")].head - b.head).cross(Vector((0, 0, -1)) if abs((a.matrix_world.to_3x3() @ Vector((0, 0, 1))).z) > .9 else a.matrix_world.to_3x3().inverted() @ Vector((0, 0, -1))).normalized()
                b.matrix = Matrix.Translation(b.head) @ Matrix.Rotation(RAD(28), 4, ax) @ Matrix.Translation(-b.head) @ b.matrix
                C.view_layer.update()
    C.view_layer.update()
    p, lo, hi = bounds([o for o in obs if o.type == "MESH" and not o.hide_render])
    e.location = (it["x"] - (lo.x + hi.x) / 2, it.get("y", 0) - (lo.y + hi.y) / 2, it.get("z", 0) - lo.z)
    marks.append(dict(it, w=round(hi.x - lo.x, 2), h=round(hi.z - lo.z, 2), l=round(hi.y - lo.y, 2)))
    print(it["name"], [round(v, 2) for v in hi - lo], flush=True)
C.scene.frame_set(1)
# dark studio: one sheet that curves up behind them
bm = bmesh.new()
prof = [(-14, 0), (3.5, 0)] + [(3.5 + 5 * math.sin(RAD(a)), 5 - 5 * math.cos(RAD(a))) for a in range(6, 91, 6)] + [(8.5, 30)]
vs = [[bm.verts.new((x, y, z)) for y, z in prof] for x in (-60, 60)]
for i in range(len(prof) - 1):
    f = bm.faces.new((vs[0][i], vs[1][i], vs[1][i + 1], vs[0][i + 1])); f.smooth = True
me = D.meshes.new("studio"); bm.to_mesh(me)
ob = D.objects.new("studio", me); C.scene.collection.objects.link(ob)
m = D.materials.new("studio"); m.use_nodes = True
b = m.node_tree.nodes["Principled BSDF"]
b.inputs["Base Color"].default_value = (.16, .175, .19, 1); b.inputs["Roughness"].default_value = .8
me.materials.append(m)
w = D.worlds.new("w"); C.scene.world = w; w.use_nodes = True
bg = w.node_tree.nodes["Background"]; bg.inputs[0].default_value = (.62, .72, .85, 1); bg.inputs[1].default_value = .32
for name, d, e, c, a in (("key", (.55, .62, -.72), 4.6, (1, .95, .88), 6), ("rim", (-.75, -.55, -.45), 2.6, (.80, .90, 1), 10)):
    l = D.lights.new(name, "SUN"); l.energy, l.color, l.angle = e, c, RAD(a)
    o = D.objects.new(name, l); C.scene.collection.objects.link(o)
    o.rotation_euler = Vector(d).to_track_quat("-Z", "Y").to_euler()
x0, x1, z0, z1 = [float(q) for q in sys.argv[5].split(",")]
cam = D.cameras.new("cam"); cam.type = "ORTHO"; cam.ortho_scale = x1 - x0; cam.clip_end = 200
co = D.objects.new("cam", cam); C.scene.collection.objects.link(co); C.scene.camera = co
co.location = ((x0 + x1) / 2, -40, (z0 + z1) / 2 + 40 * math.tan(RAD(5)))
co.rotation_euler = (RAD(85), 0, 0)
sc = C.scene
sc.render.resolution_x = W; sc.render.resolution_y = round(W * (z1 - z0) / (x1 - x0)); sc.render.resolution_percentage = 100
sc.cycles.samples = spp
sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGB"
sc.render.filepath = out
json.dump(dict(x0=x0, x1=x1, z0=z0, z1=z1, marks=marks), open(out + ".json", "w"))
bpy.ops.render.render(write_still=True)
print("ok", sc.render.resolution_x, sc.render.resolution_y)
