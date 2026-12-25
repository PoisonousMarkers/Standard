"""python anim.py <robot> <tag> --t0 0 --t1 3 --step 1 --w --h --spp [--part i/n]: frames of a robot's move() at 24 fps, camera travelling with it."""
import importlib, sys, time, argparse
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from rk import *
import rk
ap = argparse.ArgumentParser()
ap.add_argument("robot"); ap.add_argument("tag")
ap.add_argument("--t0", type=float, default=0.); ap.add_argument("--t1", type=float, default=3.); ap.add_argument("--step", type=int, default=1)
ap.add_argument("--w", type=int, default=480); ap.add_argument("--h", type=int, default=300); ap.add_argument("--spp", type=int, default=6)
ap.add_argument("--part", default="0/1"); ap.add_argument("--view"); ap.add_argument("--margin", type=float, default=1.1); ap.add_argument("--threads", type=int, default=0)
a = ap.parse_args()
mod = importlib.import_module("r_" + a.robot)
sp = mod.SPEC
begin(sp.get("floating", False), sp.get("scale", 1.))
mod.build()
P = assemble()
an = sp.get("anim", {})
move, go = sp["move"], an.get("go", lambda t: V(0, 0, 0))
PAR = {n: o.parent for n, o in P.items()}
meshes = [o for o in P.values() if o.type == "MESH"]
size = (a.w, a.h)
view = tuple(float(q) for q in a.view.split(",")) if a.view else an.get("view", sp["view"])
# frame the whole move, measured in a frame that travels with the robot
drop = {o for n in P if any(n.startswith(q) for q in an.get("skip", ())) for o in tree(P[n])}
keep = [o for o in P.values() if o.type == "MESH" and o not in drop]
pts = []
n = 9
for i in range(n):
    t = 3. * i / (n - 1)
    if an.get("until") is not None and t > an["until"]:
        break
    move(P, t)
    p, lo, hi = bounds(keep)
    pts.append(p[::23] - np.array(go(t)))
cen, ds, u = framing(np.concatenate(pts), view, size, 75, a.margin)
for name, o in P.items():                                                      # undo what tossing did while measuring
    for key in ("toss", "low", "drop"):
        if key in o:
            del o[key]
            o.parent = PAR[name]
            o.matrix_parent_inverse = Matrix()
            o.rotation_mode = "XYZ"
            pose(P, name)
stage(sp["size"], ground=sp.get("ground", 0.), contacts=(), seed=sp.get("seed", 5), puddle=1., extent=an.get("extent"))
sc = C.scene
sc.render.use_persistent_data = True
sc.cycles.max_bounces, sc.cycles.diffuse_bounces, sc.cycles.glossy_bounces = 4, 2, 3
for m in D.materials:                              # worn edges and cavity dirt are a pixel wide here: one ray each is enough
    if m.use_nodes:
        for q in m.node_tree.nodes:
            if q.type == "BEVEL":
                q.samples = 2
            elif q.type == "AMBIENT_OCCLUSION":
                q.samples = 1
            elif q.type == "TEX_NOISE":
                q.inputs["Detail"].default_value = min(4, q.inputs["Detail"].default_value)
if a.threads:
    sc.render.threads_mode = "FIXED"; sc.render.threads = a.threads
sc.cycles.use_animated_seed = True
cam = D.cameras.new("cam"); cam.lens = 75
co = D.objects.new("cam", cam); sc.collection.objects.link(co); sc.camera = co
d = Vector(view).normalized()
co.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
cam.clip_start, cam.clip_end = ds * .01, 900
sc.render.resolution_x, sc.render.resolution_y = size
sc.cycles.samples = a.spp
sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGB"
k, m = (int(q) for q in a.part.split("/"))
# parts of a clip replay the events before their first frame, so tossed plates and burns are where they belong
first, last = round(a.t0 * 24), round(a.t1 * 24)
fr = list(range(first, last, a.step))
fr = fr[len(fr) * k // m: len(fr) * (k + 1) // m]
os.makedirs(f"/home/user/w/out/anim/{a.robot}_{a.tag}", exist_ok=True)
t0 = time.time()
for f in range(0, fr[-1] + 1):
    if f not in fr:
        if f < fr[0] and an.get("replay"):
            move(P, f / 24)
        continue
    move(P, f / 24)
    co.location = cen + d * ds + go(f / 24)
    sc.cycles.seed = f
    sc.render.filepath = f"/home/user/w/out/anim/{a.robot}_{a.tag}/{f:04d}.png"
    t1 = time.time()
    bpy.ops.render.render(write_still=True)
    print("frame", f, f"{time.time()-t1:.1f}s", flush=True)
print("done", a.robot, a.part, len(fr), f"{time.time()-t0:.0f}s", flush=True)
