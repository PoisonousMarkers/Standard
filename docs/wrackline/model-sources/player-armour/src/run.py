"""python run.py DESIGN [--fresh] : build, pose, close the hands, check, save /tmp/a/out/DESIGN.blend and draw looks."""
import json
import os
import pickle
import sys
import time

sys.path.insert(0, "/tmp/a/src")
import bpy  # noqa: E402
import human  # noqa: E402
import pose  # noqa: E402
import designs as DS  # noqa: E402
from wearer import *  # noqa: E402,F403

name = sys.argv[1]
views = sys.argv[2] if len(sys.argv) > 2 else "front,back,head"
OUT = os.environ.get("OUT", "/tmp/a/out")
t0 = time.time()
R.begin()
opt = DS.BODY.get(name, {})
h = human.load(**opt)
F = Fig(h)
c = getattr(DS, name)(F)
import shape  # noqa: E402

F.shape = shape.Shape(**DS.SHAPE[name])
F.shape.apply(F)
print("armour", round(time.time() - t0, 1), flush=True)
p = pose.body(F, lean=c["lean"], twist=c["twist"], head=c["head"], feet=c["feet"], bend=c.get("bend", 0), clav=c.get("clav", (0, 0)))
fld = pose.load_gun(c["gun"], gun)
F.bone["gun"] = None
by, bz = pose.GUNS[c["gun"]]["butt"]
F.place(p)
bpy.context.view_layer.update()


def verts(names, step=1):
    out = []
    for n in names:
        for o in S.parts[n]["objs"]:
            v = np.empty(len(o.data.vertices) * 3)
            o.data.vertices.foreach_get("co", v)
            M = np.array(o.matrix_world)
            out.append((v.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3])[::step])
    return np.concatenate(out)


def body_ob(p, keep):
    """The posed body without its arms, as a piece the arms must not enter."""
    ks = set(keep.tolist())
    fs = [f for f in h.groups["body"] if all(i in ks for i in f)]
    me = bpy.data.meshes.new("b")
    me.from_pydata(p.skin().tolist(), [], fs)
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")
    bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary])
    bm.to_mesh(me)
    bm.free()
    return bpy.data.objects.new("b", me)


TORSO = [n for n in F.bone if n.startswith(("chest", "yoke", "belt", "cbelt", "belly", "carrier", "skirt", "gorget", "frame", "hip", "collar", "helmet", "coat"))]
arm = [h.col[n] for n in h.order if any(k in n for k in ("arm", "wrist", "finger", "metacarpal", "shoulder01", "clavicle"))]
bodyv = np.array([i for i in np.unique([i for f in h.groups["body"] for i in f]) if h.W[i, arm].sum() < .1])
tv = np.concatenate([verts(TORSO), p.skin()[bodyv]])
sh = p.joint("upperarm01.R")
off = arr(c["butt"] or (0, 0, 0))


def try_gun(k):
    return pose.gun_matrix(c["aim"], c.get("up", (0, -.35, 1)), (0, by, bz), sh + off + arr([0, -k, 0]))


def hands(G, sol, quick):
    if c.get("right_hold"):
        print(pose.grasp(F, p, G, sol, ".R", c["right_hold"] if c["right_hold"] != "beside" else pose.beside(G, c["right_y"], **c.get("right_way", {})), pole=c.get("right_pole"), quick=bool(quick)), flush=True)
    else:
        print(pose.grip_right(F, p, G, sol, **quick, **c.get("right", {})), flush=True)
    if c.get("free"):
        fr = c["free"]
        T = p.joint("upperarm01.L") + arr(fr["at"])
        q = relax(p, ".L", T, fr["f"], fr["n"], p.joint("upperarm01.L") + arr(fr.get("pole", (.25, .6, -.3))), **fr.get("fingers", {}))
        F.held[".L"] = q[:4]
        print("free hand", q[4], flush=True)
    else:
        print(pose.grasp(F, p, G, sol, ".L", c.get("left_hold") or pose.under(pose.GUNS[c["gun"]]["front"]), pole=c.get("left_pole"), quick=bool(quick)), flush=True)


sl = unit(c.get("slide", (0, -1, 0)))
if c.get("stand"):           # butt on the ground
    G = pose.gun_matrix(c["aim"], c["up"], (0, by, bz), c["stand"])
    low = min((np.array([v.co for v in o.data.vertices]) @ np.array(G)[:3, :3].T + np.array(G)[:3, 3])[:, 2].min() for o in S.parts["gun"]["objs"])
    G = pose.gun_matrix(c["aim"], c["up"], (0, by, bz), arr(c["stand"]) - [0, 0, low + .001])
    fld.M = np.array(G)
    k = -fld.signed(tv).min()
else:
    def try_gun(k):
        return pose.gun_matrix(c["aim"], c.get("up", (0, -.35, 1)), (0, by, bz), sh + off + sl * k)

    k = .24
    while k > -.05:         # bring the gun in until it rests on the armour
        fld.M = np.array(try_gun(k))
        if fld.signed(tv).min() < .0004:
            break
        k -= .002
    G = try_gun(k + .002)
sol = pose.place_gun(G)
key = json.dumps([name, {k: v for k, v in c.items() if k not in ("suit", "coat")}, pose.GUNS[c["gun"]], opt, [list(map(lambda x: round(x, 4), r)) for r in G]], default=str)
cf = f"{OUT}/{name}.hands"
keep = os.environ.get("KEEP")              # look at new armour in an old pose, before the hands are solved again
if keep or os.path.exists(cf) and pickle.load(open(cf, "rb"))[0] == key and "--fresh" not in sys.argv:
    cf = keep or cf
    _, p.local, G = pickle.load(open(cf, "rb"))
    G = Matrix(G.tolist())
    pose.place_gun(G)
    p.solve()
    if keep:                                # an old hold on new armour: only the elbows may swing
        gk, now = pickle.load(open(keep.replace(".hands", ".grasp"), "rb")), p.local
        end = {s_: p.M["wrist" + s_] for s_ in gk[2]}
        p.local = gk[1]
        p.solve()
        for s_, (B_, cen_, pole_) in gk[2].items():     # the hold was carried along with the gun since
            R0, t0_ = p.M["wrist" + s_]
            R1, t1_ = end[s_]
            D_ = np.asarray(R1) @ np.asarray(R0).T
            F.held[s_] = (Hand(h, s_), D_ @ np.asarray(B_), D_ @ (np.asarray(cen_) - t0_) + t1_, D_ @ (np.asarray(pole_) - t0_) + t1_)
        p.local = now
        p.solve()
        was = {s_: p.joint("finger3-3" + s_).copy() for s_ in gk[2]}
        tf = pose.Field([o for n in TORSO for o in S.parts[n]["objs"]] + [body_ob(p, bodyv)], res=.003, pad=.05, band=.009, world=True)
        print(pose.clear_arms(F, p, tf, list(F.bone), (".R",)), flush=True)
        print("fingertips moved (mm)", {s_: round(float(np.linalg.norm(p.joint("finger3-3" + s_) - q_)) * 1000, 2) for s_, q_ in was.items()}, flush=True)
else:
    gf = f"{OUT}/{name}.grasp"
    quick = dict(zs=(-.098,), rolls=(22,), dys=(.004,)) if "--quick" in sys.argv else {}
    if os.path.exists(gf) and pickle.load(open(gf, "rb"))[0] == key and "--regrasp" not in sys.argv:
        _, p.local, held = pickle.load(open(gf, "rb"))
        for s, (B, cen, pole) in held.items():
            F.held[s] = (Hand(h, s), B, cen, pole)
        p.solve()
    else:
        hands(G, sol, quick)
        if not quick:
            pickle.dump((key, p.local, {s: (q[1], np.asarray(q[2]), np.asarray(q[3])) for s, q in F.held.items()}), open(gf, "wb"))
    tf = pose.Field([o for n in TORSO for o in S.parts[n]["objs"]] + [body_ob(p, bodyv)], res=.003, pad=.05, band=.009, world=True)
    G00 = np.array(G)

    def make(x):
        dx, dy, dz, yaw, pitch, roll = x
        A = G00[:3, :3]
        side = A[:, 0]
        if c.get("stand"):
            Rm = rot((0, 0, 1), yaw)
            q = arr(c["stand"])
            t = arr([dx, dy, 0])
        else:
            Rm = rot((0, 0, 1), yaw) @ rot(side, pitch) @ rot(A[:, 1], roll)
            q = np.array(G @ Vector((0, .15, 0)))
            t = arr([dx, dy, dz])
        M = np.eye(4)
        M[:3, :3] = Rm @ A
        M[:3, 3] = Rm @ (G00[:3, 3] - q) + q + t
        return M
    for again in range(3):
        G = pose.fit_gun(F, p, G, make, [0] * 6, (.02, .02, .02, 5, 5, 6), tf, tv[::7], list(F.bone), free=bool(c.get("free")))
        if pose.FIT_START <= .985:
            break
        print("hands again, now within reach", flush=True)       # the first place was out of an arm's reach
        G00 = np.array(G)
        sol = pose.place_gun(G)
        hands(G, sol, quick)
    print(pose.clear_arms(F, p, tf, list(F.bone)), flush=True)
    if not quick:
        pickle.dump((key, p.local, np.array(G)), open(cf, "wb"))
F.place(p)
PL = [o for n in F.bone if n not in ("gun", "helmet") and not n.startswith(("f1", "f2", "f3", "f4", "f5", "hand", "boot")) for o in S.parts[n]["objs"]]
suit(F, p, plates=PL, key=name, **c.get("suit", {}))
print("clothes", round(time.time() - t0, 1), flush=True)
if c.get("coat") is not None:
    coat(F, p, key=name, field=fld, **c["coat"])
import wearer as WR  # noqa: E402

for n in ("gloves", "suit"):               # soft things give way where they touch metal
    for o in S.parts[n]["objs"]:
        o.data.vertices.foreach_set("co", WR._clear(WR._get(o), None, fld, .0004, inward=False).ravel())
        o.data.update()
print("gun slid to", round(k, 3), "posed", round(time.time() - t0, 1), flush=True)
# what goes through what: every armour piece and the body against the gun
bpy.context.view_layer.update()
bad = {}
for n in F.bone:
    if n != "gun":
        v_ = verts([n])
        q_ = -fld.signed(v_)
        d = q_.max()
        if d > .001:
            bad[n] = round(float(d) * 1000, 1)
            if n in ("gloves", "suit", "coat"):
                M_ = np.array(G)
                e_ = (v_[q_ > .002] - M_[:3, 3]) @ M_[:3, :3]
                if len(e_):
                    print(n, len(e_), "points deeper than 2 mm, between", e_.min(0).round(3), "and", e_.max(0).round(3), flush=True)
print("inside the gun (mm):", bad, flush=True)
lim = Solid([o for n in TORSO for o in S.parts[n]["objs"]] + [body_ob(p, bodyv)])
print("arms inside the trunk (mm):", {n: round(m * 1000, 1) for n in F.bone if n.startswith(("fore", "uarm", "elbow", "hand", "f1", "f2", "f3", "f4", "f5")) for m in [max(lim.depth(q) for q in verts([n])[::max(1, len(verts([n])) // 500)])] if m > .001}, flush=True)
if "--save" in sys.argv:
    bpy.ops.wm.save_as_mainfile(filepath=f"{OUT}/{name}.blend")
if "--save" not in sys.argv or "--draw" in sys.argv:
    stage()
W = dict(front=((-.28, -1, .10), (660, 880), (0.05, 0, .94), 2.08), back=((.45, 1, .12), (660, 880), (0, 0, .94), 2.08), side=((-1, -.12, .08), (620, 880), (0, 0, .93), 2.05),
         other=((.75, -1, .10), (620, 880), (0.04, 0, .93), 2.05), left=((1, -.1, .08), (620, 880), (0, 0, .93), 2.05))
hd = p.at("head", (0, -.05, 1.69))
ch = p.at("spine01", (0, -.05, 1.33))
W["head"] = ((-.55, -1, .05), (620, 520), hd, .42)
W["headb"] = ((.7, 1, .15), (620, 520), hd, .42)
up, wide = {"breacher": (.045, .47), "longcoat": (.055, .45), "runner": (-.01, .40)}.get(name, (.01, .42))
W["heads"] = ((1, -.45, .02), (620, 520), (hd[0], hd[1], hd[2] + up), wide)
W["chest"] = ((-.2, -1, .12), (620, 620), ch, .72)
W["hands"] = ((-.6, -1, .0), (620, 520), np.array(G @ Vector((0, .02, -.04))), .50)
W["handl"] = ((.9, -.8, -.1), (620, 520), np.array(G @ Vector((0, .02, -.04))), .55)
W["handr"] = ((.5, .9, .25), (620, 520), np.array(G @ Vector((0, .10, -.06))), .42)
W["grip"] = ((-.75, -.7, .15), (620, 520), p.joint("wrist.R") * .5 + p.joint("finger3-1.R") * .5, .36)
W["hold"] = ((.35, -1, .10), (620, 520), p.joint("wrist.L") * .4 + p.joint("finger3-1.L") * .6, .36)
W["legs"] = ((-.4, -1, .15), (620, 620), (0, 0, .45), .98)
W["upback"] = ((.4, 1, .15), (620, 620), ch, .80)
W["hipl"] = ((-.5, -1, .1), (620, 520), p.at("root", (0, -.05, .98)), .50)
W["butt"] = ((-1, -.5, .5), (620, 520), np.array(G @ Vector((0, by - .1, 0))), .50)
SZ = 1.075        # one frame for all, so that their sizes compare
W = {k: (d, s, tuple(arr(c_) * SZ) if k in ("front", "back", "side", "other", "left") else c_, sp * (SZ if sp > 1.5 else 1)) for k, (d, s, c_, sp) in W.items()}
sm = int(os.environ.get("SAMPLES", 14))
MUL = float(os.environ.get("MUL", 1))
if "--save" in sys.argv:
    pickle.dump({k: (tuple(map(float, d)), s, tuple(map(float, c_)), float(sp)) for k, (d, s, c_, sp) in W.items()}, open(f"{OUT}/{name}.views", "wb"))
    views = views if "--draw" in sys.argv else ""
for v in filter(None, views.split(",")):
    d, sz, cen, sp = W[v]
    k_ = -1 if d[1] > 0 else 1           # seen from behind, the light comes from behind the camera too
    for nm_, q_ in (("sun", (.80, .42, -.62)), ("fill", (-.7, .5, -.3)), ("rim", (-.45, -.80, -.35))):
        bpy.data.objects[nm_].rotation_euler = Vector((q_[0] * k_, q_[1] * k_, q_[2])).to_track_quat("-Z", "Y").to_euler()
    if os.environ.get("SKIP") and os.path.exists(f"{OUT}/{name}_{v}.png"):
        continue
    shot(f"{OUT}/{name}_{v}.png", d, tuple(round(q * (MUL if sp > 1.5 else min(MUL, 1.15))) for q in sz), sm if sp > 1.5 else max(12, sm * 2 // 3), cen, sp)
print("done", round(time.time() - t0, 1))
