"""The approved armour in a plain standing pose without gun, for Tripo: python tpose.py [--nopack] ; saves /tmp/a/tp/tpose.blend and tpose.pkl"""
import pickle
import sys
import time

sys.path.insert(0, "/tmp/a/src")
import bpy  # noqa: E402
import human  # noqa: E402
import designs as DS  # noqa: E402
import regular2 as R2  # noqa: E402
import curved  # noqa: E402
import shape  # noqa: E402
from wearer import *  # noqa: E402,F403

t0 = time.time()
R2.label = lambda *a, **k: None          # no words
curved.stencil = lambda *a, **k: None
if "--nopack" in sys.argv:
    R2.pack = lambda *a, **k: None
import os  # noqa: E402
PLAIN = "--plain" in sys.argv                  # smooth bodies without gaps, slots and hatches: the light version is made from these
TAG = os.environ.get("TAG") or ("plain" if PLAIN else "tpose")
STEP = float(os.environ.get("STEP", 0))
if PLAIN:
    _carve = curved.carve

    def carve(ob, cutters, edge=.0007):
        keep = []
        for c in cutters:
            me = c.data
            a = sum(f.area for f in me.polygons) / 2
            bm = bmesh.new()
            bm.from_mesh(me)
            v = abs(bm.calc_volume())
            bm.free()
            if v / max(a, 1e-12) > .016:
                keep.append(c)
            else:
                for q in S.parts.values():
                    if c in q["objs"]:
                        q["objs"].remove(c)
                bpy.data.objects.remove(c)
        return _carve(ob, keep, edge)
    curved.carve = carve
    R2.carve = carve
if STEP:
    curved.MESH = STEP
R.begin()
h = human.load(**DS.BODY.get("regular2", {}))
F = Fig(h)
DS.regular2(F) if hasattr(DS, "regular2") else R2.regular2(F)
F.shape = shape.Shape(head=.91, legs=.963, thigh=1.065, shoulder=.002, arms=(1.165, 1.126))   # the lengths the game's animations use
F.shape.apply(F)
print("armour", round(time.time() - t0, 1), flush=True)
p = human.Pose(h)
p.solve()
J = {n: h.J[n].copy() for n in h.order}
# legs straight down, a hand's width apart; feet straight ahead
for s, sg in ((".L", 1), (".R", -1)):
    hip = p.joint("upperleg01" + s)
    T = np.array([sg * .145, .012, h.J["foot" + s][2]])
    human.ik(p, "upperleg01" + s, "upperleg02" + s, "lowerleg01" + s, "lowerleg02" + s, "foot" + s, T, (hip + T) / 2 + np.array([sg * .10, -2.0, 0]))
    p.set_world("foot" + s, rot((0, 0, 1), sg * 3))
    p.solve()
    sh = p.joint("upperarm01" + s)
    f = unit(arr([sg * .74, -.04, -.67]))
    n = unit(arr([-sg * .62, -.18, -.76]))
    L = np.linalg.norm(h.J["lowerarm01" + s] - h.J["upperarm01" + s]) + np.linalg.norm(h.J["wrist" + s] - h.J["lowerarm01" + s])
    hd = Hand(h, s)
    palm = np.linalg.norm(hd.center - hd.w)
    q = relax(p, s, sh + f * (L * .990 + palm), f, n, sh + f * L * .5 + arr([0, 1.0, -.25]), curl=(6, 12, 8), thumb=(2, 4, 4))
    print(s, "leg", hip.round(3), T.round(3), "arm", sh.round(3), q[4], flush=True)
F.place(p)
bpy.context.view_layer.update()
PL = [o for n in F.bone if n != "helmet" and not n.startswith(("f1", "f2", "f3", "f4", "f5", "hand", "boot")) for o in S.parts[n]["objs"]]
suit(F, p, plates=PL, key="tpose")
for n in h.order:
    J[n] = p.joint(n)
pickle.dump(dict(bone=dict(F.bone), J=J, M={k: (np.asarray(a), np.asarray(b)) for k, (a, b) in p.M.items()}, rest={n: h.J[n] for n in h.order}, parent=dict(h.parent), order=list(h.order),
                 parts={n: [o.name for o in S.parts[n]["objs"]] for n in F.bone if n in S.parts}, local=p.local), open(f"/tmp/a/tp/{TAG}.pkl", "wb"))
lo = min((o.matrix_world @ v.co).z for n in F.bone if n.startswith("boot") for o in S.parts[n]["objs"] for v in o.data.vertices)
hi = max((o.matrix_world @ v.co).z for o in S.parts["helmet"]["objs"] for v in o.data.vertices)
print("sole", lo, "top", hi, flush=True)
bpy.ops.wm.save_as_mainfile(filepath=f"/tmp/a/tp/{TAG}.blend")
print("saved", round(time.time() - t0, 1))
