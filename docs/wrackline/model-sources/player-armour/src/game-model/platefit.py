"""Which share and slide lets a sliding plate cover its limb without being pierced: python platefit.py FILE hip|shoulder"""
import sys, itertools; sys.path.insert(0, "/tmp/a/src")
import glbpose as G, rig, numpy as np
from rig import rx
from mathutils import Vector
from mathutils.bvhtree import BVHTree
what = sys.argv[2]; js, pcs, im = G.read(sys.argv[1]); s = "L"
J = f"plate_{what}_{s}"; A, B = (("thigh_L", "shin_L") if what == "hip" else ("arm_L", "fore_L"))
arm, leg, clav = G.arm, G.leg, G.clav
if what == "hip":
    poses = {"sprint_up": {**G.spine(10), **leg("L", 75, 85, 0, 10)}, "sprint_back": leg("L", -25, 70, 0, -30, 30), "walk": leg("L", 30, 30), "crouch": leg("L", 105, 130, 12, 25), "slide": leg("L", 85, 20, 8, -10), "spread": leg("L", 0, 0, 40), "spread_up": leg("L", 70, 60, 30)}
    shares, slides = (.4, .55, .7, .85, 1.), (0, .015, .03)
else:
    poses = {"level": {**clav("L", 5, 10), **arm("L", (.12, -1, 0), 5, pole=(0, 0, 1))}, "rifle": {**clav("L", 5, 22), **arm("L", (.12, -.85, -.45), 48, pole=(-.8, -.3, .5))}, "rifleR": {**clav("L", 5, 5), **arm("L", (.45, -.55, -.75), 112, pole=(-.5, -.6, .7))}, "down": arm("L", (.10, 0, -1), 12), "overhead": {**clav("L", 25), **arm("L", (.2, -.15, 1), 25, pole=(0, -1, 0))}, "side": arm("L", (1, 0, .1), 30), "back": arm("L", (.2, .8, -.6), 80, pole=(0, -.6, -.6))}
    shares, slides = (.35, .5, .6, .7, .8, .9), (0, .012, .025)
i = rig.IX[J]; pl, ot, tor = [], [], []
for n, Po, No, uv, tri, W, mi in pcs:
    big = W[tri[:, 0], i] > .5
    if big.any(): u, ix = np.unique(tri[big], return_inverse=True); pl.append((Po[u], ix.reshape(-1, 3), W[u]))
    r = tri[~big]; mj = W[r[:, 0]].argmax(1); q = np.isin(mj, [rig.IX[k] for k in ("head", "neck", "chest")]) & (n != "body_suit")
    if q.any(): u, ix = np.unique(r[q], return_inverse=True); tor.append((Po[u], ix.reshape(-1, 3), W[u]))
    r = r[~q]; u = np.unique(r); P = Po[u]; near = np.linalg.norm(P - rig.POS[A], axis=1) < .36; near &= P[:, 0] > (.02 if what == "hip" else .08); ot.append((P[near][::2], W[u][near][::2]))
cat = lambda L, k: np.concatenate([x[k] for x in L]) if L else np.zeros((0, 3))
def tris(L):
    o, n = [], 0
    for x in L: o.append(x[1] + n); n += len(x[0])
    return np.concatenate(o)
PP, PT, PW = cat(pl, 0), tris(pl), cat(pl, 2); OP, OW = cat(ot, 0), cat(ot, 1); TP, TT, TW = cat(tor, 0), tris(tor), cat(tor, 2); print("plate", len(PP), "others", len(OP), "body", len(TP))
rule = next(p for p in rig.PLATES if p["joint"] == J); base = dict(rule)
print("share slide most |", *(f"{k:>12s}" for k in poses), "| each: deepest poke mm / share of points poking / mean gap mm" + ("/ in chest,head mm" if what != "hip" else ""))
for sh, sl, mo in itertools.product(shares, slides, (180,) if what == "hip" else (180, 75)):
    rule.clear(); rule.update(base); rule.update(share=sh, most=mo)
    if sl: rule.update(slide=[-sl if what == "hip" else -sl, 0 if what == "hip" else sl * .5, 0], slideAt=70)      # game axes: the left is -x
    row = []
    for T in poses.values():
        po = rig.pose(T); V = rig.skin(PP, PW, po); t = BVHTree.FromPolygons(V.tolist(), PT.tolist()); a = po[A][0] @ rig.POS[A] + po[A][1]; b = po[A][0] @ rig.POS[B] + po[A][1]; ax = rig.unit(b - a)
        Q = rig.skin(OP, OW, po); l = np.clip((Q - a) @ ax, 0, 9); c = a + l[:, None] * ax; d = c - Q; m = np.linalg.norm(d, axis=1); d /= m[:, None]; dep = []
        for q, e, mm in zip(Q, d, m):
            h = t.ray_cast(Vector(q), Vector(e), mm)
            if h[0] is not None: dep.append(h[3])
        dep = np.array(dep or [0]); gap = np.linalg.norm(V - Q[__import__("scipy.spatial", fromlist=["x"]).cKDTree(Q).query(V)[1]], axis=1).mean(); x = ""
        if what != "hip":
            tt = BVHTree.FromPolygons(rig.skin(TP, TW, po).tolist(), TT.tolist()); w = 0
            for v in V[::6]:
                p, no, _, dd = tt.find_nearest(Vector(v))
                if (Vector(v) - p).dot(no) < 0: w = max(w, dd)
            x = f"/{w * 1000:.0f}"
        row.append(f"{dep.max() * 1000:.0f}/{100 * (dep > .002).sum() / len(Q):.1f}/{gap * 1000:.0f}{x}")
    print(f"{sh:.2f} {sl:.3f} {mo:3d} |", *(f"{r:>12s}" for r in row), flush=True)
