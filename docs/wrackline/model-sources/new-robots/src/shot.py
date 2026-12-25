"""python shot.py <robot> <tag> [--w 1400] [--h 1050] [--spp 48] [--view x,y,z] [--views a,b] [--no-stage] [--lens 75] [--blend]"""
import importlib, sys, time, argparse
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from rk import *
import rk
ap = argparse.ArgumentParser()
ap.add_argument("robot"); ap.add_argument("tag")
ap.add_argument("--w", type=int, default=1400); ap.add_argument("--h", type=int, default=1050)
ap.add_argument("--spp", type=int, default=40); ap.add_argument("--view", action="append"); ap.add_argument("--lens", type=float, default=75)
ap.add_argument("--clay", action="store_true"); ap.add_argument("--rest", action="store_true"); ap.add_argument("--only"); ap.add_argument("--margin", type=float, default=1.12)
ap.add_argument("--sun"); ap.add_argument("--env", type=float); ap.add_argument("--sune", type=float); ap.add_argument("--save"); ap.add_argument("--poses", default="pose")
a = ap.parse_args()
t = time.time()
mod = importlib.import_module("r_" + a.robot)
sp = mod.SPEC
begin(sp.get("floating", False), sp.get("scale", 1.))
mod.build()
P = assemble()
nt = sum(len(o.data.loop_triangles) if (o.type == "MESH" and (o.data.calc_loop_triangles() or 1)) else 0 for o in P.values())
print("built", a.robot, "tris", nt, f"{time.time()-t:.0f}s", flush=True)
if not a.rest:
    sp[a.poses](P)
meshes = [o for o in P.values() if o.type == "MESH"]
if a.only:
    k = a.only.split(",")
    vis = [o for n, o in P.items() if o.type == "MESH" and any(n.startswith(q) for q in k)]
else:
    vis = meshes
top = stage(sp["size"], ground=sp.get("ground", 0.), contacts=sp.get("contacts_" + a.poses, sp.get("contacts", ())), furrows=sp.get("furrows", ()), seed=sp.get("seed", 5), puddle=1.)
settle(top)
if a.clay:
    m = D.materials.new("clay"); m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.4, .4, .4, 1)
    C.view_layer.material_override = m
if a.save:
    bpy.ops.wm.save_as_mainfile(filepath=a.save)
if a.sun:
    D.objects["sun"].rotation_euler = Vector([float(q) for q in a.sun.split(",")]).to_track_quat("-Z", "Y").to_euler()
if a.env:
    D.worlds["w"].node_tree.nodes["Background"].inputs[1].default_value = a.env
if a.sune:
    D.lights["sun"].energy = a.sune
views = [tuple(float(q) for q in v.split(",")) for v in a.view] if a.view else [sp.get("view_" + a.poses, sp["view"])]
for i, v in enumerate(views):
    t = time.time()
    dims = shoot(f"/home/user/w/out/{a.robot}_{a.tag}_{i}.png", vis, v, (a.w, a.h), a.spp, a.lens, a.margin)
    print(a.robot, a.tag, i, "size", dims, f"{time.time()-t:.0f}s", flush=True)
