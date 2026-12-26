"""The people of High Staithe: python folk.py [name ...]    (NumPy, SciPy, Pillow, and bpy to thin out the meshes)

Writes assets/models/town/folk_<name>.glb: a body, its clothes, a skeleton of 20 joints and the clips the town uses.
The body is MakeHuman's (makehumancommunity.org, CC0): set HUMAN_DATA to its folder data/mpfb2, with 3dobjs, targets and
rigs in it. The clothes are offsets of that body, so they fit whoever wears them; the clips are worked out in code.
folk_finish.py fits the outer kit and hair, and finishes the material sheets after export.
Over them come collars, soles, plates and belts, cast on to what is there; the cloth's seams and panels are drawn. What clothes cover is taken away. Look at the result with folk_look.py: it finds holes and bare skin in every clip.

Here: metres, Z up, facing -Y, their left at +X. In the file: Y up, facing +Z.
Who each of them is: assets/data/townspeople.json, a proposal still (GDD, question H).
"""
from pathlib import Path
import gzip, io, json, math, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import distance_transform_edt, gaussian_filter
from scipy.spatial import cKDTree

HERE = Path(__file__).resolve(); GAME = HERE.parents[2]
DATA = Path(os.environ.get("HUMAN_DATA", str(HERE.parent / "mpfb2")))
FPS = 12                                                   # keys a second
# Our joint: (its parent, the body's bone it stands for). What hangs on other bones goes to the nearest of these above it.
JOINTS = {"hips": (None, "root"), "spine": ("hips", "spine04"), "chest": ("spine", "spine02"), "neck": ("chest", "neck01"), "head": ("neck", "head")}
for _s, _S in (("L", "L"), ("R", "R")):
    JOINTS |= {f"clavicle_{_s}": ("chest", f"clavicle.{_S}"), f"arm_{_s}": (f"clavicle_{_s}", f"upperarm01.{_S}"), f"fore_{_s}": (f"arm_{_s}", f"lowerarm01.{_S}"), f"hand_{_s}": (f"fore_{_s}", f"wrist.{_S}"),
               f"thigh_{_s}": ("hips", f"upperleg01.{_S}"), f"shin_{_s}": (f"thigh_{_s}", f"lowerleg01.{_S}"), f"foot_{_s}": (f"shin_{_s}", f"foot.{_S}")}
NAMES = list(JOINTS); INDEX = {n: i for i, n in enumerate(NAMES)}

lin = lambda h: [((int(h[i:i + 2], 16) / 255 + .055) / 1.055) ** 2.4 for i in (1, 3, 5)]
rgb = lambda h: tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def rot(axis, deg):
    a = np.asarray(axis, float); a = a / np.linalg.norm(a); c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg)); x, y, z = a
    K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]]); return np.eye(3) + s * K + (1 - c) * K @ K


def align(a, b):
    """The shortest turn from direction a to direction b."""
    a, b = unit(np.asarray(a, float)), unit(np.asarray(b, float)); c = np.cross(a, b); n = np.linalg.norm(c)
    return np.eye(3) if n < 1e-9 else rot(c, math.degrees(math.atan2(n, a @ b)))


# ---------------------------------------------------------------------------------------------------------------- the body
class Body:
    _obj = None

    def __init__(s, sex="male", age="young", height=1.76, weight=.5, muscle=.5, extra=(), curl=.85):
        if Body._obj is None:
            v, groups, g = [], {}, None
            for l in open(DATA / "3dobjs/base.obj"):
                q = l.split()
                if not q: continue
                if q[0] == "v": v.append([float(x) for x in q[1:4]])
                elif q[0] == "g": g = groups.setdefault(q[1], [])
                elif q[0] == "f": g.append([int(x.split("/")[0]) - 1 for x in q[1:]])
            Body._obj = np.array(v), groups
        v, s.groups = Body._obj; v = v.copy()

        def add(name, k):
            if k < 1e-4: return
            f = DATA / f"targets/{name}.target.gz"
            for l in gzip.open(f, "rt"):
                if l.strip() and l[0] != "#": a = l.split(); v[int(a[0])] += k * np.array([float(x) for x in a[1:4]])
        for race in ("african", "asian", "caucasian"): add(f"macrodetails/{race}-{sex}-{age}", 1 / 3)
        mus = {"minmuscle": max(0, 1 - 2 * muscle), "averagemuscle": 1 - abs(2 * muscle - 1), "maxmuscle": max(0, 2 * muscle - 1)}
        wei = {"minweight": max(0, 1 - 2 * weight), "averageweight": 1 - abs(2 * weight - 1), "maxweight": max(0, 2 * weight - 1)}
        for m, a in mus.items():
            for w, b in wei.items(): add(f"macrodetails/universal-{sex}-{age}-{m}-{w}", a * b)
        for n, k in extra: add(n, k)
        p = np.stack([v[:, 0], -v[:, 2], v[:, 1]], -1) * .1
        body = sorted({i for f in s.groups["body"] for i in f}); lo, hi = p[body].min(0), p[body].max(0)
        s.v = (p - [0, 0, lo[2]]) * (height / (hi[2] - lo[2])); s.body = np.array(body); s.height = height

        rig = json.load(open(DATA / "rigs/standard/rig.default.json")); rig = rig.get("bones", rig)
        def at(e):
            if e["strategy"] == "CUBE": return s.v[sorted({i for f in s.groups[e["cube_name"]] for i in f})].mean(0)
            return s.v[e["vertex_index"]] if e["strategy"] == "VERTEX" else s.v[e["vertex_indices"]].mean(0)
        s.bone = {n: at(b["head"]) for n, b in rig.items()}; up = {n: b["parent"] or None for n, b in rig.items()}
        ours = {b: n for n, (_, b) in JOINTS.items()}
        def owner(b):
            while b is not None and b not in ours: b = up[b]
            return ours.get(b, "hips")
        s.J = {n: s.bone[b] for n, (_, b) in JOINTS.items()}; s.J["hips"] = np.array([0, s.J["thigh_L"][1], s.J["thigh_L"][2] + .03])
        s.W = np.zeros((len(s.v), len(NAMES)))
        for n, l in json.load(open(DATA / "rigs/standard/weights.default.json"))["weights"].items():
            if n not in rig: continue
            j = INDEX[owner(n)]
            for i, w in l:
                if i < len(s.v): s.W[i, j] += w
        t = s.W.sum(1, keepdims=True); s.W = np.where(t > 0, s.W / np.maximum(t, 1e-9), 0)
        # Fingers a little bent towards the palm, and not spread: nobody goes about with flat hands. Each finger turns about its own knuckles.
        for side, out in (("L", 1), ("R", -1)):
            wrist = s.bone[f"wrist.{side}"]; way = unit(s.bone[f"finger3-1.{side}"] - wrist); across = unit(s.bone[f"finger2-1.{side}"] - s.bone[f"finger5-1.{side}"]); axis = across
            fw = {}
            for n, l in json.load(open(DATA / "rigs/standard/weights.default.json"))["weights"].items():
                if n.startswith("finger") and n.endswith(side): fw[n] = l
            for f in range(1, 6):
                for k in (3, 2, 1):                        # the tip first, so that a knuckle takes what is beyond it along
                    b = f"finger{f}-{k}.{side}"; R = rot(axis, -out * curl * ((6, 10, 14)[k - 1] if f == 1 else (20 + 2 * f, 30, 22)[k - 1])); w = np.zeros(len(s.v))
                    if k == 1 and f != 3: n = unit(np.cross(way, across)); a, c = (u - n * (u @ n) for u in (unit(s.bone[f"finger{f}-2.{side}"] - s.bone[b]), way)); R = R @ rot(n, (.35 if f == 1 else .55) * math.degrees(math.atan2(np.cross(a, c) @ n, a @ c)))
                    for q in range(k, 4):
                        for i, x in fw.get(f"finger{f}-{q}.{side}", []): w[i] += x
                    m = w > 0; w = np.clip(w[m], 0, 1)[:, None]; s.v[m] += w * ((s.v[m] - s.bone[b]) @ R.T + s.bone[b] - s.v[m])
        s.eye = {k: s.bone[f"eye.{k}"] for k in "LR"}; s.face = (s.eye["L"] + s.eye["R"]) / 2; s.k = (height - s.face[2]) / .110      # k: how big this head is, next to a man's
        def moved(name, share): a = np.array([[float(x) for x in l.split()] for l in gzip.open(DATA / f"targets/{name}.target.gz", "rt") if l.strip() and l[0] != "#"]); m = np.linalg.norm(a[:, 1:], axis=1); i = a[m > share * m.max(), 0].astype(int); return i[i < len(s.v)]
        up, low = (s.v[moved(f"mouth/mouth-{n}lip-volume-incr", .35)] - s.face for n in ("upper", "lower")); up, low = up[up[:, 1] < 0], low[low[:, 1] < 0]; mid = lambda q: q[np.abs(q[:, 0]) < .003 * s.k, 2]
        s.lips = dict(wide=np.abs(up[:, 0]).max() * 1.18, top=mid(up).max(), slit=(mid(up).min() + mid(low).max()) / 2, low=mid(low).min()); s.ears = cKDTree(s.v[np.concatenate([moved(f"ears/{k}-ear-wing-incr", .12) for k in "lr"])])
        s.tree = cKDTree(s.v[s.body]); v, t, _ = mesh_of(s.v, s.groups["body"]); s.away = normals(v, t)

    def faces(s, group="body"): return s.groups[group]

    def out(s, p): return unit(s.away[s.tree.query(p, 16)[1]].sum(1))      # which way is out of the body there

    def weights(s, p, among=None):
        """For points near the body: the weights of the nearest skin, evened out over a few corners."""
        d, i = s.tree.query(p, 6); w = 1 / (d + .004); w /= w.sum(1, keepdims=True); W = np.einsum("vk,vkj->vj", w, s.W[s.body][i])
        if among: keep = np.array([n in among for n in NAMES]); X = W * keep; t = X.sum(1, keepdims=True); W = np.where(t > 1e-4, X / np.maximum(t, 1e-9), W)
        return W


# ------------------------------------------------------------------------------------------------------- pieces of clothing
def mesh_of(v, faces):
    """Only the corners that are used, all in triangles."""
    tri = np.array([t for f in faces for t in ([f[0], f[i], f[i + 1]] for i in range(1, len(f) - 1))]); used, new = np.unique(tri, return_inverse=True)
    return v[used].copy(), new.reshape(-1, 3), used


def cut(v, t, f):
    """What is left where f, a number at each corner, is above 0: the triangles across that line are cut along it."""
    V, new, T = list(v), {}, []
    def at(a, b):
        k = (min(a, b), max(a, b))
        if k not in new: new[k] = len(V); V.append(v[a] + (v[b] - v[a]) * f[a] / (f[a] - f[b]))
        return new[k]
    for q in t:
        for i in range(3):                                 # begin with the corner that is alone on its side
            a, b, c = (int(q[(i + k) % 3]) for k in range(3))
            if (f[a] > 0) != (f[b] > 0) and (f[b] > 0) == (f[c] > 0): break
        else:
            if f[q[0]] > 0: T.append(list(map(int, q)))
            continue
        x, y = at(a, b), at(a, c); T += [[a, x, y]] if f[a] > 0 else [[x, b, c], [x, c, y]]
    used, t = np.unique(np.array(T), return_inverse=True); return np.array(V)[used], t.reshape(-1, 3)


def normals(v, t):
    # Corners at the same place share one, so seams don't show.
    _, same = np.unique(np.round(v, 5), axis=0, return_inverse=True); same = same.reshape(-1); n = np.zeros((same.max() + 1, 3)); c = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])
    for k in range(3): np.add.at(n, same[t[:, k]], c)
    return unit(n)[same]


def neighbours(n, t):
    e = np.unique(np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), axis=1), axis=0); return e, np.maximum(np.bincount(e.reshape(-1), minlength=n), 1)


def relax(v, t, times, keep=None, k=.5):
    e, c = neighbours(len(v), t)
    for _ in range(times):
        a = np.zeros_like(v); np.add.at(a, e[:, 0], v[e[:, 1]]); np.add.at(a, e[:, 1], v[e[:, 0]]); d = (a / c[:, None] - v) * k
        v = v + (d if keep is None else d * (1 - keep)[:, None])
    return v


def thin(v, t, count):
    """About `count` triangles of the same shape."""
    if len(t) <= count: return v, t
    import bpy
    me = bpy.data.meshes.new("m"); me.from_pydata(v.tolist(), [], t.tolist()); ob = bpy.data.objects.new("m", me); bpy.context.scene.collection.objects.link(ob)
    d = ob.modifiers.new("d", "DECIMATE"); d.ratio = count / len(t); d.use_collapse_triangulate = True
    done = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); done.calc_loop_triangles()
    V = np.array([x.co[:] for x in done.vertices]); T = np.array([x.vertices[:] for x in done.loop_triangles])
    bpy.data.objects.remove(ob); bpy.data.meshes.remove(me); return V, T


def border(t):
    """The open edges, each the way round its triangle has it."""
    e = np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]); _, i, k = np.unique(np.sort(e, 1), axis=0, return_index=True, return_counts=True); return e[i[k == 1]]


def even(v, t, times):
    """Hems without steps: what is on an open edge is evened out along that edge alone."""
    e = border(t); c = np.maximum(np.bincount(e.reshape(-1), minlength=len(v)), 1); on = np.bincount(e.reshape(-1), minlength=len(v)) > 0
    for _ in range(times): a = np.zeros_like(v); np.add.at(a, e[:, 0], v[e[:, 1]]); np.add.at(a, e[:, 1], v[e[:, 0]]); v = np.where(on[:, None], v * .5 + a / c[:, None] * .5, v)
    return v


def turned_in(v, t, deep, core):
    """Every hem is folded in towards the body, so that nobody looks into a sleeve or a boot and sees nothing."""
    e = border(t); on, k = np.unique(e, return_inverse=True); k = k.reshape(-1, 2) + len(v); n = core(v)
    return np.concatenate([v, v[on] - n[on] * deep]), np.concatenate([t, np.c_[e[:, 1], e[:, 0], k[:, 0]], np.c_[e[:, 1], k[:, 0], k[:, 1]]])


class Person:
    def __init__(s, body, look):
        s.b, s.look, s.parts = body, look, []; s.over = []; s.rings = set(); s.rng = np.random.default_rng(look.get("seed", 1))

    def part(s, v, t, material, uv=None, among=None, W=None, n=None):
        W = s.b.weights(v, among) if W is None else W; s.parts.append((v, t, normals(v, t) if n is None else n, np.zeros((len(v), 2)) if uv is None else uv, W, material))

    def onarm(s, p): return s.b.weights(p)[:, [i for i, n in enumerate(NAMES) if n[:-2] in ("arm", "fore", "hand")]].sum(1) > .5

    def cloth_uv(s, v): a = np.arctan2(v[:, 0], -v[:, 1]); return np.c_[a * .28, v[:, 2]] * 2.2

    def shell(s, inside, off, material, count, smooth=6, folds=0.0, among=None, source="helper-tights", hides=True, wedge=0.0):
        """Cloth over that part of the body: inside(points) says where, off(points) how far from the skin. With a wedge inside() is a number, above 0 inside, and the cloth thins out over that far towards its edge."""
        b = s.b; f = b.faces(source)
        if wedge: d = inside(b.v); v, t, used = mesh_of(b.v, [q for q in f if (d[q] > 0).any()]); v, t = cut(v, t, d[used]); far = off(v) * (.2 + .8 * np.sin(np.clip(cKDTree(v[np.unique(border(t))]).query(v)[0] / wedge, 0, 1) * math.pi / 2)); v = v + normals(v, t) * far[:, None]
        else:
            mid = np.array([b.v[q].mean(0) for q in f]); ok = inside(mid); v, t, _ = mesh_of(b.v, [q for q, k in zip(f, ok) if k])
            n = normals(v, t); v = v + n * (off(v) if callable(off) else off)[..., None] if callable(off) else v + n * off
        v = relax(even(v, t, 12), t, smooth)
        if folds:
            n = normals(v, t); a = v * [7, 7, 11]; v = v + n * (folds * np.sin(a[:, 2] + 2.2 * np.sin(a[:, 0] * 1.3 + 1) + 1.7 * np.sin(a[:, 1] + 2)))[:, None]      # few and wide: it is stiff, smooth cloth
        v, t = thin(v, t, count); v = even(v, t, 4); m = len(t); hides and s.over.append((material, v, t)); v, t = turned_in(v, t, .012 + (off(v).max() if callable(off) else off), s.b.out) if source != "body" else turned_in(v, t, .014, lambda p: unit(p - s.b.J["head"] - [0, .01, .06])); s.part(v, t, material, s.cloth_uv(v), among); s.part(v, t[m:, ::-1], material, s.cloth_uv(v), among)

    def tidy(s):
        """What lies under other clothes is taken away, and what is left near their hems is kept inside them."""
        from mathutils.bvhtree import BVHTree
        under = dict(top=("skin",), trousers=("skin",), boots=("skin", "trousers"), vest=("skin", "top"), hair=("skin",), hat=("skin", "hair"))
        if s.look.get("boot", .2) < .08: under |= dict(boots=("skin",), trousers=("skin", "boots"))   # shoes: the trousers fall over them
        for outer, ov, ot in s.over:
            tree = BVHTree.FromPolygons(ov.tolist(), ot.tolist()); hem = cKDTree(ov[np.unique(border(ot))]); margin = dict(boots=.05, vest=.05, hat=.018, hair=.032, trousers=.05).get(outer, .06); gap = .003 if outer == "hair" else .010 if outer == "hat" else .006
            for i, (v, t, n, uv, W, m) in enumerate(s.parts):
                if m not in under[outer] or i in s.rings: continue
                hid = np.zeros(len(v), bool); v = v.copy()
                for k, p in enumerate(v):
                    at, face, _, d = tree.find_nearest(p.tolist(), .07)
                    if at is None: continue
                    deep = float((np.array(at) - p) @ np.array(face))
                    if deep < -.022 or abs(deep) < d * .8: continue                               # outside of it, or beyond its edge
                    if deep < gap and outer != "hair": v[k] = np.array(at) - np.array(face) * gap
                    hid[k] = hem.query(np.array(at))[0] > margin
                t = t[~hid[t].all(1)]; used, new = np.unique(t, return_inverse=True); s.parts[i] = (v[used], new.reshape(-1, 3), n[used], uv[used], W[used], m)

    def profile(s, z, off, around=30, front=None, spread=0.0, narrow=None):
        """Rings round the body at the heights z, never going in between the legs: what hangs from the waist."""
        b = s.b; tight = b.v[sorted({i for f in b.faces("helper-tights") for i in f})]; tight = tight[~s.onarm(tight)]; a0, a1 = (-math.pi, math.pi) if front is None else front; ang = np.linspace(a0, a1, around + 1); rings = []; last = None
        for k, h in enumerate(z):
            q = tight[np.abs(tight[:, 2] - h) < .03]; mid = np.array([0, (q[:, 1].min() + q[:, 1].max()) / 2]); d = np.c_[np.sin(ang), -np.cos(ang)]; r = ((q[:, :2] - mid) @ d.T).max(0)     # the hull's support
            if narrow is not None: turn = ang * narrow[k]; e = np.c_[np.sin(turn), -np.cos(turn)]; r = np.interp(turn, ang, r); d = e
            hull = np.array([min(r[j] / max(d[i] @ d[j], .2) for j in range(len(ang)) if d[i] @ d[j] > .2) for i in range(len(ang))]); hull = hull + off + spread * k / max(len(z) - 1, 1)
            if last is not None: hull = np.maximum(hull, last - .012)                                                                                                                 # it falls, it doesn't cling
            last = hull; rings.append(np.c_[mid + d * hull[:, None], np.full(len(ang), h)])
        P = np.array(rings); m = P.shape[1]; idx = [x for i in range(len(z) - 1) for j in range(m - 1) for x in ((i * m + j, (i + 1) * m + j, (i + 1) * m + j + 1), (i * m + j, (i + 1) * m + j + 1, i * m + j + 1))]
        return P.reshape(-1, 3), np.array(idx), P

    def lined(s):
        """In the crook of an arm and under it cloth folds over itself, and one can look up a sleeve: there it has an inside too, and so have skin and hair along their edges."""
        J = s.b.J; at = cKDTree([J["arm_L"] - [0, 0, .06], J["arm_R"] - [0, 0, .06], J["fore_L"], J["fore_R"], J["hand_L"], J["hand_R"]])
        for v, t, n, uv, W, m in list(s.parts):
            if m not in ("top", "skin", "hair", *(["trousers"] if s.look.get("boot", .2) < .08 else [])): continue
            hem = border(t); d, i = at.query(v); near = (d < (.23 if "sand" in s.look["clips"] else .165 if "sit_work" in s.look["clips"] else .13)) & ((m != "skin") | (i < 4))
            if m == "top": near |= np.linalg.norm(v - J["neck"], axis=1) < .150
            if m != "top" and len(hem): near |= cKDTree(v[np.unique(hem)]).query(v)[0] < (.115 if m == "skin" else .09 if m == "trousers" else .030)
            k = t[near[t].all(1)]
            if len(k): s.part(v, k[:, ::-1], m, uv, W=W, n=-n)

    def round_waist(s, z, ang, off):
        """How far what they have on reaches at height z: a waist goes in where a hull would not."""
        k = s.rng.dirichlet((1, 1, 1), 12); q = np.concatenate([np.einsum("ka,tac->tkc", k, p[0][p[1]]).reshape(-1, 3) for p in s.parts if p[5] in ("top", "vest", "apron", "trousers")]); q = q[np.abs(q[:, 2] - z) < .012]; q = q[~s.onarm(q)]; near = q
        tight = s.b.v[sorted({i for f in s.b.faces("helper-tights") for i in f})]; tight = tight[~s.onarm(tight)]; tight = tight[np.abs(tight[:, 2] - z) < .03]; mid = np.array([0, (tight[:, 1].min() + tight[:, 1].max()) / 2])
        a = np.arctan2(near[:, 0], mid[1] - near[:, 1]); d = np.linalg.norm(near[:, :2] - mid, axis=1); far = np.array([np.max(np.where(np.abs((a - x + math.pi) % math.tau - math.pi) < .16, d, 0)) for x in ang])
        for _ in range(2): far = np.r_[[(far[-2] + 2 * far[0] + far[1]) / 4], (far[:-2] + 2 * far[1:-1] + far[2:]) / 4, [(far[-2] + 2 * far[0] + far[1]) / 4]]
        return np.c_[mid + np.c_[np.sin(ang), -np.cos(ang)] * (far + off)[:, None], np.full(len(ang), z)]

    def skirt(s, top, bottom, off, material, spread=.03, front=None, waves=.006, both=True, narrow=None, rings=7):
        z = np.linspace(top, bottom, rings) if front is not None else np.r_[top, top - .045, np.linspace(top - .045, bottom, rings - 1)[1:]]; v, t, P = s.profile(z, off, front=front, spread=spread, narrow=None if narrow is None else narrow(z)); m = P.shape[1]
        if front is None: v[:m], v[m:2 * m] = (s.round_waist(h, np.linspace(-math.pi, math.pi, m), o) for h, o in ((top, .004), (top - .045, .008)))
        a = np.arctan2(v[:, 0], -v[:, 1]); down = (top - v[:, 2]) / (top - bottom)
        out = unit(v * [1, 1, 0]); v = v + out * (waves * down * np.sin(a * 9 + 1.5 * np.sin(a * 2)))[:, None]
        c = np.cross(v[t[0, 1]] - v[t[0, 0]], v[t[0, 2]] - v[t[0, 0]])
        if c @ v[t[0, 0]] * 1 < 0: t = t[:, ::-1]
        # The hips carry it; down there each thigh pushes its own half.
        W = np.zeros((len(v), len(NAMES))); low = np.clip(down * 1.1 - .1, 0, 1); side = np.clip(.5 + v[:, 0] / .16, 0, 1); W[:, INDEX["thigh_L"]] = low * side * .85; W[:, INDEX["thigh_R"]] = low * (1 - side) * .85; W[:, INDEX["hips"]] = 1 - W.sum(1)
        up = v[:, 2] > (s.b.J["spine"][2] if front is not None else min(s.b.J["spine"][2], top - .05))
        W[up] = s.b.weights(v[up], ("hips", "spine", "chest"))
        if front is not None: v[:, 2] += .07 * np.clip((np.abs(a) / np.abs(a[-m:]).max() - .80) / .20, 0, 1) * np.clip(down * 6 - 5, 0, 1)      # corners cut off
        uv = np.c_[a * .3, v[:, 2]] * 2.2; s.part(v, t, material, uv, W=W)
        if both: n = normals(v, t); s.part(v, t[:, ::-1], material, uv, W=W, n=-n)

    def ring(s, at, R, r, joint, material, squash=1.0, tilt=0.0, sides=18, thick=7):
        a = np.linspace(0, math.tau, sides, endpoint=False); b = np.linspace(0, math.tau, thick, endpoint=False); A, B = np.meshgrid(a, b, indexing="ij")
        v = np.stack([(R + r * np.cos(B)) * np.sin(A), -(R * squash + r * np.cos(B)) * np.cos(A), r * np.sin(B)], -1).reshape(-1, 3) @ rot((1, 0, 0), tilt).T + at
        t = np.array([x for i in range(sides) for j in range(thick) for p, q in [((i + 1) % sides, (j + 1) % thick)] for x in ((i * thick + j, p * thick + j, p * thick + q), (i * thick + j, p * thick + q, i * thick + q))])
        W = np.zeros((len(v), len(NAMES))); W[:, INDEX[joint]] = 1; s.rings.add(len(s.parts)); s.part(v, t, material, s.cloth_uv(v), W=W)

    def ball(s, at, r, joint, material, sides=12, uv=None):
        a = np.linspace(0, math.tau, sides, endpoint=False); b = np.linspace(-math.pi / 2, math.pi / 2, sides // 2 + 1); A, B = np.meshgrid(a, b, indexing="ij"); r = np.broadcast_to(np.asarray(r, float), 3)
        n = np.stack([np.cos(B) * np.sin(A), -np.cos(B) * np.cos(A), np.sin(B)], -1).reshape(-1, 3); v = n * r + at; k = sides // 2 + 1
        t = np.array([x for i in range(sides) for j in range(k - 1) for p in [(i + 1) % sides] for x in ((i * k + j, p * k + j, p * k + j + 1), (i * k + j, p * k + j + 1, i * k + j + 1))])
        W = np.zeros((len(v), len(NAMES))); W[:, INDEX[joint]] = 1; s.part(v, t, material, None if uv is None else uv(n), W=W, n=unit(n / r))

    def lowest(s, p):
        """The height of what they sit on, in the pose p."""
        on = [INDEX[n] for n in ("hips", "thigh_L", "thigh_R")]; low = []
        for v, t, n, uv, W, m in s.parts:
            if m not in ("top", "trousers", "vest"): continue
            q = sum(W[:, INDEX[n], None] * ((v - s.b.J[n]) @ p.R[n].T + p.P[n]) for n in NAMES); low.append(q[(W[:, on].sum(1) > .5) & (np.abs(q[:, 1] - p.P["hips"][1]) < .15), 2])
        return np.quantile(np.concatenate(low), .01)

    # --- What they wear ---
    def dress(s):
        b, L = s.b, s.look; J, hd = b.J, b.J["head"]; top = b.v[b.body][:, 2].max(); eye = (b.eye["L"] + b.eye["R"]) / 2; wrist, ankle = J["hand_L"], J["foot_L"]; hip = J["thigh_L"][2]; waist = J["spine"][2] + .02
        arm = lambda p: np.abs(p[:, 0]) - abs(J["arm_L"][0])
        # how far along the arm from the shoulder (0) to the wrist (1)
        way = lambda p: ((np.abs(p) * [1, 0, 0] + p * [0, 1, 1]) - J["arm_L"]) @ (J["hand_L"] - J["arm_L"]) / ((J["hand_L"] - J["arm_L"]) @ (J["hand_L"] - J["arm_L"]))
        onarm = s.onarm; small = b.height / 1.76 if L.get("age") == "child" else 1; low_shoe = L.get("boot", .2) < .08
        neck = J["neck"][2] + .015

        # Skin: the head and neck, and the hands (and arms with short sleeves). What cloth hides is left out.
        sleeve = L.get("sleeve", .97)
        for sel, count, face in ((lambda p: (p[:, 2] > neck - .07) & (np.abs(p[:, 0]) < np.where(p[:, 2] < neck + .03, L.get("nape", .13), .13)), 3100, True), (lambda p: onarm(p) & (way(p) > sleeve - .05), 1300 if sleeve > .8 else 1700, False)):
            f = b.faces(); mid = np.array([b.v[q].mean(0) for q in f]); v, t, _ = mesh_of(b.v, [q for q, k in zip(f, sel(mid)) if k])
            if face: # nothing of the inside of the mouth
                keep = ~((v[:, 1] > eye[1] + .012) & (np.abs(v[:, 0]) < .035) & (v[:, 2] < eye[2] - .03) & (v[:, 2] > eye[2] - .11) & (v[:, 1] < hd[1] + .02)); t = t[keep[t].all(1)]
            v, t = thin(v, t, count); uv = np.c_[.5 + (v[:, 0] - eye[0]) / .30, .5 - (v[:, 2] - (eye[2] - .03)) / .30] if face else .02 + .09 * np.c_[np.clip(v[:, 1] + .5, 0, 1), np.clip(v[:, 2] - .7, 0, 1)]; uv[:, 1] = np.where(face & (v[:, 1] > eye[1] + .080), .97, uv[:, 1]); s.part(v, t, "skin", uv)      # the nape has no lips
        for k in "LR":
            f = b.faces(f"helper-{k.lower()}-eye"); v, t, _ = mesh_of(b.v, f); c = v.mean(0); r = np.linalg.norm(v - c, axis=1).mean(); W = np.zeros((1, len(NAMES))); W[0, INDEX["head"]] = 1
            s.ball(c, r, "head", "eye", 14, lambda n: np.c_[.5 + n[:, 0] * .5, np.where(n[:, 1] < .1, .5 - n[:, 2] * .5, .02)])

        # Trousers and boots
        boot = ankle[2] + L.get("boot", .16)
        s.shell(lambda p: (p[:, 2] < waist + .05) & (p[:, 2] > (boot - .10 if not low_shoe else ankle[2] - .012)) & (np.abs(p[:, 0]) < .34) & ~onarm(p), lambda v: .010 + (.022 if low_shoe else .016) * np.clip((hip - v[:, 2]) / hip, 0, 1), "trousers", 1300, 12, .0025, ("hips", "spine", "thigh_L", "thigh_R", "shin_L", "shin_R"))
        s.shell(lambda p: (p[:, 2] < boot) & ~onarm(p), lambda v: np.full(len(v), .011) if low_shoe else np.where(v[:, 2] < .05, .012, .022 + .012 * np.clip((v[:, 2] - boot + .09) / .06, 0, 1)), "boots", 640, 3, 0, ("shin_L", "shin_R", "foot_L", "foot_R"))
        # Above: a jumper, or a coat with a skirt to it
        thick = L.get("thick", .016); low = waist - .10
        s.shell(lambda p: ((p[:, 2] > low) & (p[:, 2] < neck + .005) & ~onarm(p)) | (onarm(p) & (way(p) < sleeve + .03)), lambda v: thick + .006 * np.clip(way(v), 0, 1) * onarm(v) * (way(v) < L.get("under", 2)) - .005 * np.clip((way(v) - L.get("under", 2)) * 20, 0, 1) * np.clip((.90 - way(v)) * 12, 0, 1), "top", 1500 if L.get("vest") else 1900, 14, .0025, [n for n in NAMES if not n.startswith("hand")])      # a sleeve stays with its cuff
        size = b.height / 1.76; open_ = not (L.get("scarf") or L.get("tidy")); s.ring(np.array([0, J["neck"][1] - .006, neck]), (.054 if open_ else .064) * size, .009 if open_ else .014, "neck", "under" if open_ else "top", 1.12, -14)
        if not L.get("scarf") and not L.get("tidy"): s.stand_collar(neck, size * (1.10 if L["weight"] > .6 else 1), L.get("collar", .30))
        if open_: s.lathe(np.array([0, J["neck"][1] - .006, neck]), [(size * .061, -.038), (size * .062, -.012), (size * .060, .002), (size * .050, .002)], np.linspace(0, math.tau, 25)[:-1], {"neck": .5, "chest": .5}, "under", 1.04, -14)
        if L.get("hood"): s.hood(neck, size)
        for k, sg in (("L", 1), ("R", -1)):                # cuffs
            up, low1, end = J[f"arm_{k}"], J[f"fore_{k}"], J[f"hand_{k}"]; share = (low1 - up) @ (end - up) / ((end - up) @ (end - up)); at = low1 + (end - low1) * ((sleeve - .015 - share) / (1 - share)); s.cuff(at, unit(J[f"hand_{k}"] - J[f"fore_{k}"]), .034 * small if sleeve > .8 else .050, f"fore_{k}")
            if L.get("under"): at = low1 + (end - low1) * ((L["under"] - share) / (1 - share)); s.cuff(at, unit(J[f"hand_{k}"] - J[f"fore_{k}"]), .044, f"fore_{k}")
        if "coat" in L: s.skirt(waist + .02, hip - L["coat"], thick + .014, "top", .03)
        else: s.skirt(waist - .02, waist - .15, thick + .008, "top", .0, waves=.0015)
        if L.get("vest"): s.shell(lambda p: (p[:, 2] > waist - .035) & (p[:, 2] < neck - .02) & (np.abs(p[:, 0]) < abs(J["arm_L"][0]) * .93) & ~onarm(p), thick + .012, "vest", 900, 9, .001)
        if L.get("skirt"): s.skirt(waist + .03, L["skirt"], .037, "vest", .035, waves=.010)
        if L.get("apron"):
            h = J["chest"][2] + .03; out = thick + (.022 if L.get("vest") else .008)   # a bib that widens to the hips, in one piece
            s.skirt(h, hip - .34, out, "apron", .035, (-1.3, 1.3), .005, narrow=lambda z: .50 + .50 * np.clip((waist + .10 - z) / .12, 0, 1), rings=10); s.band(waist, out - .004, "strap", .03)
        elif L.get("belt", True): s.band(waist - .015, thick + .002, "strap", .045)
        long = 1.15 if small == 1 else 1.32                # a child holds her chin low, over the scarf
        if L.get("scarf"): s.ring(np.array([0, J["neck"][1] - .012, neck + (.022 if small == 1 else -.002)]), .072 * small ** 1.1, .028 * small ** 1.5, "neck", "scarf", long, -16, 20, 9); s.ring(np.array([0, J["neck"][1] - .018, neck - (.004 if small == 1 else .014)]), .082 * small ** 1.1, .026 * small ** 1.5, "neck", "scarf", long, -20, 20, 9)

        # Hair, beard, and what is on the head
        k, lips = b.k, b.lips; above = eye[2] + .058
        def scalp(p, more=0.0):
            front = p[:, 1] < eye[1] + .045; back = p[:, 1] > eye[1] + .088
            return (p[:, 2] > np.where(front, above, np.where(back, eye[2] - .075 - more, eye[2] + .022))) & (p[:, 2] > neck)
        style = L.get("hair_style", "short"); hat = L.get("hat"); inmouth = lambda q: (q[:, 1] > .012) & (np.abs(q[:, 0]) < .035) & (q[:, 2] < -.03) & (q[:, 2] > -.11) & (q[:, 1] < hd[1] + .02 - eye[1])
        def hairline(p, more=0.0):
            """How far inside the hair: it goes round the forehead, down before the ear, round behind that and across the nape."""
            q = (p - eye) / k; burn = -.022 if L["sex"] == "male" else -.004; low = np.interp(q[:, 1], [-.03, .035, .052, .062, .080, .092, .104, .125], [L.get("fringe", .054), L.get("fringe", .054) - .003, .040, burn, burn - .004, -.030, -.060 - more, -.078 - more])
            low = low + .0022 * np.sin(q[:, 0] * 260 + 2 * np.sin(q[:, 0] * 90 + L["seed"])) * (q[:, 1] < .05); return np.minimum.reduce([(q[:, 2] - low) * k, b.ears.query(p)[0] - .0035, p[:, 2] - neck, np.where(inmouth(q * k), -1, 1)])
        if style != "none":
            far = {"short": .009, "full": .020, "long": .020, "bun": .016}[style] * (.55 if hat in ("beanie", "scarf") else 1)
            s.shell(lambda p: np.minimum(hairline(p, .06 if style == "long" else 0), (eye[2] + .062 if hat in ("beanie", "cap") else 9) - p[:, 2]), lambda v: far * np.clip((v[:, 2] - (eye[2] - .10)) / .10, .35, 1), "hair", 560 if L.get("beard") else 760, 1, .0016, ("head", "neck"), "body", wedge=.022 * k)
        if style == "bun" and hat != "scarf": s.ball(np.array([0, hd[1] + .125, top - .055]) if hat != "cap" else np.array([0, hd[1] + .098, eye[2] - .012]), (.036, .032, .034), "head", "hair")
        if L.get("beard"):
            ln = L["beard"]; mouth = eye[2] + lips["slit"]
            def beard(p):                                  # up to the nose and along the jaw to the ears, and the lips stay free
                q = p - eye; up = np.interp(q[:, 1], [0, .045, .070], [lips["top"] + .0075, -.045, -.018]); lip = np.hypot(q[:, 0] / lips["wide"] / 1.04, (q[:, 2] - (lips["top"] + lips["low"]) / 2) / ((lips["top"] - lips["low"]) / 2 + .001)) - 1
                return np.minimum.reduce([up - q[:, 2], q[:, 2] + .150, .078 - q[:, 1], np.where(q[:, 1] < .012, lip * .010, 1), b.ears.query(p)[0] - .0035, np.where(inmouth(q), -1, 1)])
            s.shell(beard, lambda v: .005 + ln * np.clip((mouth - v[:, 2]) / .05, 0, 1), "hair", 320, 1, .0012, ("head",), "body", hides=False, wedge=.016)
        if hat == "beanie":                                # a close cap of stretch cloth with a band
            s.shell(lambda p: scalp(p) & (p[:, 2] > eye[2] + .026), lambda v: np.full(len(v), .013), "hat", 700, 8, 0, ("head",), "body"); s.brim(eye[2] + .052, .007, .005, eye, 2.8)
        if hat == "scarf":
            s.shell(lambda p: np.minimum(hairline(p, .03) - .007, p[:, 2] - eye[2] + .10), lambda v: np.full(len(v), .015), "hat", 900, 3, .002, ("head", "neck"), "body", wedge=.008); s.ball(np.array([0, hd[1] + .095, eye[2] - .075]), (.026, .02, .03), "head", "hat")
        if hat in ("cap", "souwester"):
            s.shell(lambda p: p[:, 2] > eye[2] + .032 - .26 * np.clip(p[:, 1] - eye[1] - .05, 0, 1), lambda v: .017 + .003 * np.clip((v[:, 2] - eye[2] - .06) / .03, 0, 1), "hat", 600, 8, 0, ("head",), "body"); s.brim(eye[2] + .055, .011, .005, eye, 2.8); s.peak(eye, hat)
        if L.get("tidy"): s.collar(neck); s.buttons(neck, hip)
        s.tidy(); s.lined()
        for side in L.get("plaits", ""): s.plait(side, eye, small)
        for joint, way, wide, high, m, shift in L.get("patches", ()): s.patch(J[joint] + np.array(shift), np.array(way, float), wide, high, m)
        if "sit" in L["clips"]: s.mug()
        s.kit(eye, neck, waist, hip, small, low_shoe)


    # --- What makes it the clothing of this world: collars, soles, pieces of shell, belts, things for the head ---
    def rigid(s, joint, n):
        W = np.zeros((n, len(NAMES))); names = joint if isinstance(joint, dict) else {joint: 1}
        for k, w in names.items(): W[:, INDEX[k]] = w
        return W

    def lathe(s, at, rows, ang, joint, material, squash=1.0, tilt=0.0, closed=True):
        """Rows of (how far out, height) carried round at `ang` (0 is in front); each row may give a number for every angle."""
        d = np.c_[np.sin(ang), -np.cos(ang) * squash]; m = len(ang); R = rot((1, 0, 0), tilt); v = np.concatenate([np.c_[d * np.broadcast_to(o, m)[:, None], np.broadcast_to(z, m)] for o, z in rows]) @ R.T + at
        t = np.array([q for i in range(len(rows) - 1) for j in range(m if closed else m - 1) for k in [(j + 1) % m] for q in ((i * m + j, i * m + k, (i + 1) * m + k), (i * m + j, (i + 1) * m + k, (i + 1) * m + j))])
        s.part(v, t, material, W=s.rigid(joint, len(v)))

    def stand_collar(s, neck, size, gap):
        """A short upright collar, open a little in front over the dark layer below."""
        J = s.b.J; a = np.linspace(gap, math.tau - gap, 33); front = np.clip((np.cos(a) - .2) / .8, 0, 1); high = .036 - .022 * front ** 2; end = np.clip(np.minimum(a - gap, math.tau - gap - a) / .10, 0, 1); k = size
        rows = [(k * .080, -.036), (k * (.074 + .004 * end), -.006), (k * (.070 + .003 * end), high - .003), (k * .068, high), (k * .064, high - .001), (k * .063, -.004), (k * .063, -.03)]
        s.lathe(np.array([0, J["neck"][1] - .006, neck - .002]), rows, a, {"neck": .45, "chest": .55}, "top", 1.13, -14, False); s.lathe(np.array([0, J["neck"][1] - .006, neck - .002]), rows[::-1], a, {"neck": .45, "chest": .55}, "top", 1.13, -14, False)

    def hood(s, neck, size):
        """A hood lying down behind the neck."""
        J = s.b.J; a = np.linspace(0, math.tau, 33)[:-1]; back = np.clip((-np.cos(a) + .55) / 1.55, 0, 1) ** 1.3; r = .008 + .024 * back; rows = []
        for q in np.linspace(0, math.tau, 10): rows.append((size * (.082 + .012 * back + r * np.cos(q)), -.022 + .018 * back + r * .95 * np.sin(q)))
        s.lathe(np.array([0, J["neck"][1] - .004, neck]), rows, a, {"neck": .3, "chest": .7}, "top", 1.12, -20)

    def prism(s, P, low, high, joint, material, uv=(.5, .5), chamfer=.004):
        """A flat piece standing on z = low, with P its outline seen from above."""
        P = np.asarray(P); mid = P.mean(0); m = len(P); small = mid + (P - mid) * (1 - chamfer / np.abs(P - mid).max(0).min()); rings = [np.c_[small, np.full(m, low)], np.c_[P, np.full(m, low + chamfer)], np.c_[P, np.full(m, high - chamfer)], np.c_[small, np.full(m, high)]]
        t = [q for i in range(3) for j in range(m) for k in [(j + 1) % m] for q in ((i * m + j, i * m + k, (i + 1) * m + k), (i * m + j, (i + 1) * m + k, (i + 1) * m + j))] + [(3 * m, 3 * m + j, 3 * m + j + 1) for j in range(1, m - 1)] + [(0, j + 1, j) for j in range(1, m - 1)]
        v = np.concatenate(rings); t = np.array(t); v = v[t].reshape(-1, 3); t = np.arange(len(v)).reshape(-1, 3); c = np.cross(v[t[0, 1]] - v[t[0, 0]], v[t[0, 2]] - v[t[0, 0]]); t = t if c @ (v[t[0]].mean(0) - np.r_[mid, (low + high) / 2]) > 0 else t[:, ::-1]
        n = np.repeat(unit(np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]])), 3, 0); v = v[t].reshape(-1, 3); s.part(v, np.arange(len(v)).reshape(-1, 3), material, np.tile(uv, (len(v), 1)), W=s.rigid(joint, len(v)), n=n)

    def soles(s):
        """A thick sole under each boot, cut through in the arch and with a groove round it."""
        from scipy.spatial import ConvexHull
        for k, sg in (("L", 1), ("R", -1)):
            q = np.concatenate([p[0] for p in s.parts if p[5] == "boots"]); q = q[(q[:, 0] * sg > 0) & (q[:, 2] < .055)][:, :2]; h = q[ConvexHull(q).vertices]; g = np.r_[0, np.cumsum(np.linalg.norm(np.roll(h, -1, 0) - h, axis=1))]; e = np.c_[[np.interp(np.linspace(0, g[-1], 23)[:-1], g, np.r_[h[:, i], h[:1, i]]) for i in (0, 1)]].T; mid = (h.min(0) + h.max(0)) / 2; o = np.argsort(np.arctan2(*(e - mid).T)); e = e[o]; e = mid + (e - mid) * 1.035 + unit(e - mid) * .003
            ylo, yhi = h[:, 1].min(), h[:, 1].max(); cut_ = ylo + (yhi - ylo) * .62
            def part(a, b): return e_clip(e_clip(e, a, 1), b, -1)
            s.prism(part(ylo - .02, cut_ - .010), -.014, .012, f"foot_{k}", "sole"); s.prism(part(cut_ + .010, yhi + .02), -.014, .014, f"foot_{k}", "sole"); s.prism(mid + (e - mid) * .985, .004, .026, f"foot_{k}", "tread")

    def cast(s, O, D, on, far=.5):
        """From each of O along D: how far it is to what they have on, and the weights there."""
        from mathutils.bvhtree import BVHTree
        key = (tuple(on), len(s.parts))
        if getattr(s, "_cast", (None,))[0] != key:
            v, t, W, b = [], [], [], 0
            for p in s.parts:
                if p[5] in on: v.append(p[0]); t.append(p[1] + b); W.append(p[4]); b += len(p[0])
            v, t, W = map(np.concatenate, (v, t, W)); s._cast = key, BVHTree.FromPolygons(v.tolist(), t.tolist()), t, W
        _, tree, t, W = s._cast; h = np.full(len(O), np.nan); w = []
        for i, (o, d) in enumerate(zip(O, D)):
            hit = tree.ray_cast(o.tolist(), d.tolist(), far)
            if hit[0] is not None: h[i] = hit[3]; w.append(W[t[hit[2]]].mean(0))
        return h, (np.mean(w, 0) if w else None)

    def slab(s, rays, size, material, on, thick=.009, corner=.022, gap=.003, joint=None, flat=0.0, n=4, uv=None, swell=0.0, reach=.25):
        """A plate over what they have on, its corners cut at 45 degrees. rays(x, y): from where and which way, for x and y in metres from its middle; size: how wide and high."""
        w, h = size[0] / 2, size[1] / 2; c = min(corner, w * .8, h * .8); line = lambda a: np.r_[-a, np.linspace(-(a - c), a - c, n - 1), a]; bev = min(.006, w * .3, h * .3)
        def grid(inset):
            ty = np.repeat(line(h)[:, None], n + 1, 1); side = w - np.clip(np.abs(ty) - (h - c), 0, None); tx = np.tile(line(w) / w, (n + 1, 1)) * side; k = np.array([(w - inset) / w, (h - inset) / h]); return tx * k[0], ty * k[1]
        X, Y = grid(0); O, D = rays(X.ravel(), Y.ravel()); d, W = s.cast(O, D, on)
        if W is None: raise SystemExit(f"a plate of {material} meets nothing of {on}")
        up = reach - d; miss = np.isnan(up)
        if miss.any(): ok = np.c_[X.ravel(), Y.ravel()][~miss]; up[miss] = up[~miss][cKDTree(ok).query(np.c_[X.ravel(), Y.ravel()][miss])[1]] - .004
        up = up.reshape(X.shape); calm = gaussian_filter(up, 1.4, mode="nearest"); calm = calm + np.clip(up - calm, 0, None).max() * .7; calm = calm * (1 - flat) + calm.max() * flat; W = s.rigid(joint, 1) if joint else W[None]
        from scipy.interpolate import RectBivariateSpline
        S = RectBivariateSpline(np.arange(n + 1), np.arange(n + 1), calm, kx=2, ky=2); Xi, Yi = grid(bev); O2, D2 = rays(Xi.ravel(), Yi.ravel()); dome = swell * (1 - (Xi / w) ** 2) * (1 - (Yi / h) ** 2)
        base = np.minimum(up, calm).reshape(-1) - .006; H = calm.reshape(-1); place = lambda O, D, far: O + D * (reach - far)[:, None]
        top = place(O2, D2, H + gap + thick + dome.ravel()); mid = place(O, D, H + gap + thick - bev * .7); low = place(O, D, base); N = n + 1
        q = np.array([x for j in range(n) for i in range(n) for a, b in [(j * N + i, (j + 1) * N + i)] for x in ((a, a + 1, b + 1), (a, b + 1, b))]); c3 = np.cross(top[q[:, 1]] - top[q[:, 0]], top[q[:, 2]] - top[q[:, 0]]); q = q if (c3 * -D2[q[:, 0]]).sum() > 0 else q[:, ::-1]
        T = np.c_[Xi.ravel() / w / 2 + .5, .5 - Yi.ravel() / h / 2] if uv is None else np.tile(uv, (N * N, 1)); s.part(top, q, material, T, W=np.repeat(W, N * N, 0))
        if joint: s.part(low, q[:, ::-1], "tread", np.full((N * N, 2), .5), W=np.repeat(W, N * N, 0))      # one may look behind it when they bend
        e = border(q)
        for a, b, m in ((top, mid, "edge" if material.startswith("shell") else material), (mid, low, "tread")):
            v = np.concatenate([a[e[:, 0]], a[e[:, 1]], b[e[:, 0]], b[e[:, 1]]]); k = len(e); i = np.arange(k); t = np.concatenate([np.c_[i, i + 2 * k, i + 3 * k], np.c_[i, i + 3 * k, i + k]]); s.part(v, t, m, np.full((len(v), 2), .5) if m != material else np.full((len(v), 2), .06), W=np.repeat(W, len(v), 0))

    def plate(s, at, way, size, material="shell", on=("top", "vest"), up=(0, 0, 1.), **k):
        """Straight on to them, from the direction `way`."""
        way = unit(np.array(way, float)); side = unit(np.cross(up, way)); u = np.cross(way, side); at = np.array(at, float); s.slab(lambda x, y: (at + side * x[:, None] + u * y[:, None] + way * .25, np.tile(-way, (len(x), 1))), size, material, on, **k)

    def guard(s, at, axis, way, size, material="shell", on=("top",), r=.06, reach=.16, **k):
        """Bent round a limb: at is on its axis, r about how thick it is."""
        axis = unit(np.array(axis, float)); way = np.array(way, float); way = unit(way - axis * (axis @ way)); side = np.cross(axis, way)
        def rays(x, y): a = x / r; d = way * np.cos(a)[:, None] + side * np.sin(a)[:, None]; return at + axis * y[:, None] + d * reach, -d
        s.slab(rays, size, material, on, reach=reach, **k)

    def kit(s, eye, neck, waist, hip, small, low_shoe):
        L, b = s.look, s.b; J = b.J; has = L.get("kit", ""); has = has.split(); S = b.height / 1.76; body = ("top", "vest", "apron")
        if not low_shoe: s.soles()
        for k, sg in (("L", 1), ("R", -1)):
            arm, fore, hand = J[f"arm_{k}"], J[f"fore_{k}"], J[f"hand_{k}"]; out = np.array([sg, 0, 0.])
            if f"shoulder{k}" in has or "shoulders" in has:      # two lames, as on the suit, and soft enough for work
                way = unit(fore - arm); face = np.array([sg, -.1, .75]); m = "shell_mark" if f"shoulder{k}" in has else "shell_calm"
                s.guard(arm + way * .125 * S, way, face, (.125 * S, .075 * S), "shell_calm", ("top",), .062, joint=f"arm_{k}", gap=.004, corner=.018); s.guard(arm + way * .052 * S, way, face, (.150 * S, .105 * S), m, ("top",), .066, joint=f"arm_{k}", gap=.010, corner=.026)
            if f"fore{k}" in has or "fores" in has:
                way = unit(hand - fore); face = np.array([sg * .75, -.35, .5]); s.guard(fore + (hand - fore) * .56, -way, face, (.105 * S, .150 * S), "shell", ("top",), .045, joint=f"fore_{k}", gap=.003, corner=.02)
            if "knees" in has:
                kn = J[f"shin_{k}"]; s.guard(kn + [0, 0, .005], (0, 0, 1), (sg * .12, -1, 0), (.115 * S, .125 * S), L.get("knee", "shell_calm"), ("trousers",), .062, joint={f"shin_{k}": .6, f"thigh_{k}": .4}, gap=.003, corner=.026)
            if not low_shoe:                                   # a strap over the ankle and a plate up the front of the boot
                an = J[f"foot_{k}"]
                if L.get("boot", .2) > .1: s.guard(an + [0, 0, L.get("boot", .16) * .60], (0, 0, 1), (sg * .1, -1, 0), (.060 * S, .070 * S), "tread", ("boots",), .055, joint=f"shin_{k}", thick=.005, corner=.016, n=4)
        z = J["chest"][2] + .055 * S; up = .045 * S * ("chest" in has)
        if "chest" in has: s.plate((0, 0, z + up), (0, -1, .10), (.250 * S, .150 * S), "shell", body, corner=.04, thick=.012, n=6, joint={"chest": .8, "spine": .2}); s.plate((0, 0, z + up - .125 * S), (0, -1, 0), (.190 * S, .075 * S), "shell_calm", body, corner=.026, joint={"chest": .5, "spine": .5})
        if "tag" in has: s.plate((.082 * S, 0, z + .025), (.15, -1, .1), (.060, .038), "shell_mark", body, thick=.004, corner=.010, n=4)
        if "slate" in has: s.plate((-.080 * S, 0, z + .01), (-.15, -1, .1), (.075, .095), "graphite", body, thick=.007, corner=.012, n=4); s.plate((-.080 * S, 0, z + .01), (-.15, -1, .1), (.060, .076), "glass", (*body, "graphite"), thick=.004, corner=.008, n=4, gap=.001)
        if "back" in has: s.plate((0, 0, z + .02), (0, 1, .05), (.200 * S, .200 * S), "shell_line", body, corner=.04, thick=.016, n=6, joint={"chest": .8, "spine": .2}); s.plate((0, 0, z - .125 * S), (0, 1, 0), (.150 * S, .060 * S), "graphite", body, corner=.018, thick=.012, joint={"chest": .5, "spine": .5}, n=4)
        if "straps" in has:                                    # two webbing straps over the shoulders, down to the belt
            for sg in (1, -1):
                for way, y in (((0, -1, .15), -1), ((0, 1, .15), 1)): s.plate((sg * .085 * S, 0, (neck - .035 * S + waist) / 2), way, (.032, neck - .035 * S - waist), "graphite", body, thick=.004, corner=.004, n=11, gap=.006)
                s.plate((sg * .085 * S, 0, z + .01), (0, -1, .1), (.044, .030), "gunmetal", (*body, "graphite"), thick=.005, corner=.008, n=3)
        belt = waist - .015; on = (*body, "strap", "trousers")
        if L.get("apron") is None and L.get("belt", True): s.plate((0, 0, belt), (0, -1, 0), (.060, .044), "gunmetal", on, thick=.004, corner=.010, n=3, gap=.004)
        for i, a in enumerate(L.get("pouches", ())):         # by degrees round the waist, 90 is their left
            q = math.radians(a); way = np.array([math.sin(q), -math.cos(q), 0]); big = i % 2 == 0; s.plate(np.array([0, J["spine"][1], belt - .030 - .010 * big]) + way * .05, way, (.080 if big else .058, .100 if big else .080), "graphite_line", on, thick=.030 if big else .024, corner=.012, flat=1.0, n=4, joint={"hips": .8, "spine": .2})
        s.headgear(has, eye, S)

    def headgear(s, has, eye, S):
        b = s.b; hd = b.J["head"]; on = ("hair", "hat", "skin"); k = b.k; mid = np.array([0, hd[1] + .015, 0]); ears = b.ears.data; ear = ears[ears[:, 0] > 0].mean(0)
        def hoop(z, tilt, r, material, tall=1.0, ang=(0, math.tau)):
            """Round the head at height z over what is on it, lower at the back by tilt."""
            a = np.linspace(*ang, 41)[: None if ang[1] - ang[0] < 6 else -1]; d = np.c_[np.sin(a), -np.cos(a), np.zeros(len(a))]; at = np.array([0, mid[1], z]) + np.c_[0 * a, 0 * a, -tilt * -np.cos(a) * -1]; at[:, 2] = z + tilt * np.cos(a); far, _ = s.cast(at + d * .25, -d, on); up = .25 - np.where(np.isnan(far), np.nanmedian(far), far); up = np.maximum(gaussian_filter(up, 1.5, mode="wrap"), up) + r * .6
            s.tube(at + d * up[:, None], r, "head", material, 6, None, tall)
        if "visor" in has:                                     # dark glass on a band, pushed up from the eyes
            hoop(eye[2] + .066, .012, .006, "graphite", 2.2); c = np.array([0, mid[1], eye[2] + .100])
            s.guard(c, unit(np.array([0, .30, 1.])), (0, -1, 0), (.180 * k, .068), "graphite", on, .085, joint="head", thick=.014, corner=.020, n=6, gap=.006); s.guard(c + [0, 0, .001], unit(np.array([0, .30, 1.])), (0, -1, 0), (.160 * k, .048), "glass", (*on, "graphite"), .085, joint="head", thick=.004, corner=.014, n=6, gap=.002)
        if "headset" in has or "ears" in has:
            top = max(p[0][:, 2].max() for p in s.parts if p[5] in on); y = ear[1] - .004; q = np.concatenate([p[0] for p in s.parts if p[5] in on]); q = q[np.abs(q[:, 1] - y) < .03]
            a = np.linspace(-math.pi / 2, math.pi / 2, 25); c = np.array([0, y, ear[2]]); d = np.c_[np.sin(a), 0 * a, np.cos(a)]; far = np.array([((q - c) @ e)[np.abs(unit(q - c) @ e) > .97].max() for e in d]); far = np.maximum(gaussian_filter(far, 1.5, mode="nearest"), far) + .004; P = c + d * far[:, None]; w = np.array([0, 1., 0]); e = np.gradient(P, axis=0); n = unit(np.cross(e, w)); n = n * np.sign((n * d).sum(1))[:, None]
            v = np.concatenate([P + w * x + n * o for x, o in ((-.010, 0), (-.010, .005), (.010, .005), (.010, 0))]); m = len(P); t = np.array([x for i in range(4) for j in range(m - 1) for g in [(i + 1) % 4] for x in ((i * m + j, i * m + j + 1, g * m + j + 1), (i * m + j, g * m + j + 1, g * m + j))]); f = np.cross(v[t[m, 1]] - v[t[m, 0]], v[t[m, 2]] - v[t[m, 0]]) * 0; nn = normals(v, t); t = t if (nn[m:3 * m] * np.tile(n, (2, 1))).sum() > 0 else t[:, ::-1]; s.part(v, t, "graphite", W=s.rigid("head", len(v)))
            for sg in (1, -1):
                x = far[-1 if sg > 0 else 0]; a = np.arange(8) * math.tau / 8 + math.tau / 16; ring = lambda r, o: np.array([[sg * (x + o), y + math.cos(g) * r * .85, ear[2] + math.sin(g) * r] for g in a]); rows = [ring(.001, -.016), ring(.030, -.016), ring(.036, -.012), ring(.036, .004), ring(.030, .010), ring(.018, .010), ring(.001, .010)]
                for (p, r), m in zip(zip(rows, rows[1:]), ("tread", "tread", "graphite", "edge", "shell_calm", "graphite")):
                    v = np.concatenate([p, r]); t = np.array([u for j in range(8) for h in [(j + 1) % 8] for u in ((j, h, 8 + h), (j, 8 + h, 8 + j))]); f = np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]]).sum(0); cc = np.array([sg * (x - .003), y, ear[2]]); g = (np.cross(v[t[:, 1]] - v[t[:, 0]], v[t[:, 2]] - v[t[:, 0]]) * (v[t].mean(1) - cc)).sum(); t = t if g > 0 else t[:, ::-1]; s.part(v, t, m, np.full((16, 2), .5), W=s.rigid("head", 16))
            if "headset" in has:                               # and a microphone in front of the mouth
                x = far[0]; P = np.array([[-x - .004, y - .02, ear[2] - .012], [-x + .000, y - .055, ear[2] - .040], [-.050, eye[1] - .012, eye[2] - .078], [-.030, eye[1] - .036, eye[2] - .080]]); g = np.linspace(0, 3, 10); P = np.stack([np.interp(g, range(4), P[:, i]) for i in range(3)], 1); P = gaussian_filter(P, (1, 0), mode="nearest"); d = unit(np.gradient(P, axis=0)); u = unit(np.cross(d, [0, 0, 1.])); w = np.cross(d, u); c = np.linspace(0, math.tau, 7)[:-1]; r = np.r_[np.full(7, .0028), .0075, .0075, .001][:, None, None]
                v = (P[:, None] + (u[:, None] * np.cos(c)[None, :, None] + w[:, None] * np.sin(c)[None, :, None]) * r).reshape(-1, 3); t = np.array([q for i in range(9) for j in range(6) for m in [(j + 1) % 6] for q in ((i * 6 + j, (i + 1) * 6 + j, (i + 1) * 6 + m), (i * 6 + j, (i + 1) * 6 + m, i * 6 + m))]); n = normals(v, t); t = t if (n * (v - np.repeat(P, 6, 0))).sum() > 0 else t[:, ::-1]; s.part(v, t, "tread", W=s.rigid("head", len(v)))

    def on(s, at, way, m):
        """Where a line from outside meets what they have on, which way is out there, and the weights of the cloth."""
        from mathutils.bvhtree import BVHTree
        best = None
        for v, t, n, uv, W, name in s.parts:
            if name != m: continue
            hit, face, i, d = BVHTree.FromPolygons(v.tolist(), t.tolist()).ray_cast((at + way * .3).tolist(), (-way).tolist(), .5)
            if hit is None or (best and d >= best[0]): continue
            q = t[i]; k = 1 / (np.linalg.norm(v[q] - np.array(hit), axis=1) + 1e-4); best = d, np.array(hit), np.array(face) * np.sign(np.array(face) @ way), (W[q] * (k / k.sum())[:, None]).sum(0)
        return best and best[1:]

    def plait(s, side, eye, small):
        """Hair in a plait, from behind the ear over the shoulder and down in front."""
        J = s.b.J; k = 1 if side == "L" else -1; x = k * .074 * small ** .5; mid = np.array([J["neck"][1], J["neck"][2] - .10 * small]); tip = J["chest"][2] + .05 * small; P = [np.array([k * .050, J["head"][1] + .055, eye[2] - .060]), np.array([k * .066, J["head"][1] + .055, eye[2] - .100])]
        q = np.concatenate([p[0] for p in s.parts if p[5] in ("vest", "top", "scarf")]); q = q[(np.abs(q[:, 0] - x) < .022)][:, 1:] - mid; way = np.arctan2(-q[:, 0], q[:, 1]); far = np.linalg.norm(q, axis=1)
        for g in np.linspace(-.25, 2.6, 16):               # round the shoulder, as far out as what lies under it there
            near = np.abs(way - g) < .16; d = (far[near].max() if near.any() else 0) + .006; at = np.array([x, mid[0] - d * math.sin(g), mid[1] + d * math.cos(g)])
            if at[2] < tip: break
            P.append(at)
        if small != 1: y = J["head"][1] + .05; P = [np.array([k * a, y + b, eye[2] - c]) for a, b, c in ((.044, -.030, .045), (.062, -.018, .058), (.076, -.008, .085), (.083, -.008, .115), (.087, -.020, .145), (.088, -.034, .175), (.086, -.046, .200))]      # a child's are short, and hang free
        P = np.array(P); a = np.linspace(0, 1, 27); at = np.arange(len(P)) / (len(P) - 1); P = np.stack([gaussian_filter(np.interp(a, at, P[:, i]), 1.0, mode="nearest") for i in range(3)], 1); r = .0165 * small ** .5 * (1 - .35 * a) * (.82 + .18 * np.abs(np.sin(a * math.pi * 8))); r[0] = r[-1] = .002; r[-4:-1] = .009, .012, .010
        d = unit(np.gradient(P, axis=0)); u = unit(np.cross(d, [0, 1., .3])); w = np.cross(d, u); b = np.linspace(0, math.tau, 9)[:-1]; v = (P[:, None] + (u[:, None] * np.cos(b)[None, :, None] + w[:, None] * np.sin(b)[None, :, None]) * r[:, None, None]).reshape(-1, 3)
        t = np.array([q for i in range(26) for j in range(8) for m in [(j + 1) % 8] for q in ((i * 8 + j, (i + 1) * 8 + j, (i + 1) * 8 + m), (i * 8 + j, (i + 1) * 8 + m, i * 8 + m))]); n = normals(v, t); t = t if (n * (v - np.repeat(P, 8, 0))).sum() > 0 else t[:, ::-1]
        low = np.repeat(np.clip(a * 2.6 - .1, 0, 1) * (small == 1), 8); W = np.zeros((len(v), len(NAMES))); W[:, INDEX["head"]] = (1 - low) ** 2; W[:, INDEX["neck"]] = 2 * low * (1 - low); W[:, INDEX["chest"]] = low ** 2; s.part(v, t, "hair", s.cloth_uv(v), W=W)
        i = 22 * 8; s.tube(P[22] + (u[22] * np.cos(b)[:, None] - w[22] * np.sin(b)[:, None]) * r[22], .005, "chest" if small == 1 else "head", "patch" if small != 1 else "hat")

    def patch(s, at, way, wide, high, m, n=6):
        """A piece of other cloth sewn on where it had worn through, m: on what."""
        way = unit(way); side = unit(np.cross([0, 0, 1.], way)); up = np.cross(way, side); got = [[s.on(at + side * wide * (i / n - .5) + up * high * (j / n - .5), way, m) for i in range(n + 1)] for j in range(n + 1)]
        if any(g is None for row in got for g in row): raise SystemExit(f"a patch hangs over the edge of the {m}")
        v = np.array([g[0] + unit(g[1] + way) * (.0045 if 0 < i < n and 0 < j < n else .0015) for j, row in enumerate(got) for i, g in enumerate(row)]); W = np.array([g[2] for row in got for g in row]); k = n + 1
        t = np.array([q for j in range(n) for i in range(n) for a, b in [(j * k + i, (j + 1) * k + i)] for q in ((a, a + 1, b + 1), (a, b + 1, b))]); s.part(v, t, "patch", np.c_[v @ side, v @ up] * 2.2, W=W); s.part(v, t[:, ::-1], "patch", np.c_[v @ side, v @ up] * 2.2, W=W)

    def collar(s, neck):
        """A shirt collar over the neck of a coat, open in front, and the knot of a tie."""
        J = s.b.J; mid = np.array([0, J["neck"][1] - .008, neck]); a = np.linspace(-math.pi + .16, math.pi - .16, 41); d = np.c_[np.sin(a), np.cos(a)]; point = np.clip((np.abs(a) - 2.0) / .9, 0, 1); rows = []
        for out, z in ((.050, -.006), (.050, .016), (.054, .022), (.062, .014), (.080, -.014)): low = -.014 * point * (z < .01) * (out > .06); rows.append(np.c_[mid[:2] + d * [1, 1.13] * (out * s.b.height / 1.76), neck + z + low + .004 * d[:, 1] + .006])
        v = np.concatenate(rows); m = len(a); t = np.array([q for i in range(4) for j in range(m - 1) for q in ((i * m + j, (i + 1) * m + j, (i + 1) * m + j + 1), (i * m + j, (i + 1) * m + j + 1, i * m + j + 1))]); W = np.zeros((len(v), len(NAMES))); W[:, INDEX["neck"]] = .5; W[:, INDEX["chest"]] = .5
        n = normals(v, t); f = 1 if n[3 * m + 5] @ np.r_[d[5], .4] > 0 else -1; t = t if f > 0 else t[:, ::-1]; s.part(v, t, "collar", s.cloth_uv(v), W=W, n=n * f); s.part(v, t[:, ::-1], "collar", s.cloth_uv(v), W=W, n=-n * f)
        w = len(s.parts); s.ball(mid + [0, -.068, .008], (.013, .012, .017), "neck", "tie"); v, t, n, uv, _, m = s.parts[w]; s.parts[w] = v, t, n, uv, np.tile(W[:1], (len(v), 1)), m

    def buttons(s, neck, hip):
        """A row of them down the front of the coat, a pocket on the breast and a pencil in it."""
        front = np.array([0, -1., 0]); low = s.b.J["spine"][2] + .06
        for z in np.linspace(neck - .075, low, 5):
            at, _, W = s.on(np.array([.012, 0, z]), front, "top"); w = len(s.parts); s.ball(at + front * .001, (.010, .005, .010), "chest", "button", 10); v, t, n, uv, _, m = s.parts[w]; s.parts[w] = v, t, n, uv, np.tile(W, (len(v), 1)), m
        x = np.array([.085, 0, neck - .155]); s.patch(x, front, .085, .075, "top"); s.parts[-2:] = [(*q[:5], "top") for q in s.parts[-2:]]
        at, _, W = s.on(x + [.012, 0, .045], front, "top"); w = len(s.parts); s.ball(at + front * .007, (.004, .004, .042), "chest", "pencil", 8); v, t, n, uv, _, m = s.parts[w]; s.parts[w] = v, t, n, uv, np.tile(W, (len(v), 1)), m

    def outline(s, z, off, n=28):
        q = s.b.v[s.b.body]; q = q[(np.abs(q[:, 2] - z) < .010) & (np.abs(q[:, 0]) < .12)]; mid = (q[:, :2].min(0) + q[:, :2].max(0)) / 2; a = np.linspace(0, math.tau, n, endpoint=False); d = np.c_[np.sin(a), -np.cos(a)]
        r = np.array([np.quantile(((q[:, :2] - mid) @ e)[(unit(q[:, :2] - mid) @ e) > .93], .9) for e in d]); r = (np.roll(r, 1) + r * 2 + np.roll(r, -1)) / 4; return mid, d, r + off

    def tube(s, P, r, joint, material, thick=7, W=None, flat=1.0):
        P = np.asarray(P); n = len(P); mid = P.mean(0); b = np.linspace(0, math.tau, thick, endpoint=False); out = unit((P - mid) * [1, 1, 0]); up = np.array([0, 0, 1.])
        v = np.concatenate([P[i] + np.outer(np.cos(b) * r, out[i]) + np.outer(np.sin(b) * r * flat, up) for i in range(n)]); t = np.array([x for i in range(n) for j in range(thick) for p, q in [((i + 1) % n, (j + 1) % thick)] for x in ((i * thick + j, p * thick + j, p * thick + q), (i * thick + j, p * thick + q, i * thick + q))])
        if W is None: W = np.zeros((len(v), len(NAMES))); W[:, INDEX[joint]] = 1
        else: W = s.b.weights(v, W)
        s.part(v, t, material, s.cloth_uv(v), W=W)

    def brim(s, z, off, r, eye, flat=1.5):
        mid, d, R = s.outline(z, off); P = np.c_[mid + d * R[:, None], z + .014 * d[:, 1] * -1 * -1]; P[:, 2] = z - .018 * d[:, 1] * 1.0
        if flat > 2: e = np.c_[d, 0 * d[:, 0]]; o = np.c_[np.tile(mid, (len(d), 1)), P[:, 2]]; far, _ = s.cast(o + e * .25, -e, ("hat", "hair", "skin")); far = .25 - np.where(np.isnan(far), np.nanmedian(far), far); P[:, :2] = mid + d * (np.maximum(gaussian_filter(far, 1.5, mode="wrap"), far - .002) + .002)[:, None]      # close to the head
        s.tube(P, r, "head", "hat", 7, None, flat)
        if flat > 2: v, t, n, uv, W, m = s.parts[-1]; s.parts[-1] = v, t, unit(n * [1, 1, .15]), uv, W, m      # a flat band: no light from above on its edge

    def band(s, z, off, material, tall):
        P = s.round_waist(z, np.linspace(-math.pi, math.pi, 31), .001); s.tube(P[:-1], .006, "hips", material, 6, ("hips", "spine", "chest"), tall / .012)

    def cuff(s, at, way, R, joint):
        q = np.concatenate([p[0] for p in s.parts if p[5] == "top"]) - at; far = q @ way; d = np.linalg.norm(q - np.outer(far, way), axis=1); d = d[(np.abs(far) < .03) & (d < .10)]; R = max(R, np.quantile(d, .9) + .005) if len(d) else R
        a = np.linspace(0, math.tau, 12, endpoint=False); x = unit(np.cross(way, [0, 0, 1.])); y = np.cross(way, x); rows = [at + way * o + (x * math.cos(q) + y * math.sin(q)) * k for o, k in ((-.018, R * .33), (-.03, R * .86), (-.028, R), (.012, R), (.015, R * .94), (.013, R * .78), (-.004, R * .33)) for q in a]
        v = np.array(rows); t = np.array([w for i in range(6) for j in range(12) for k in [(j + 1) % 12] for w in ((i * 12 + j, i * 12 + k, (i + 1) * 12 + k), (i * 12 + j, (i + 1) * 12 + k, (i + 1) * 12 + j))])
        c = np.cross(v[t[24, 1]] - v[t[24, 0]], v[t[24, 2]] - v[t[24, 0]]);  t = t if c @ (v[t[24, 0]] - at) > 0 else t[:, ::-1]
        W = np.zeros((len(v), len(NAMES))); W[:, INDEX[joint]] = 1; s.part(v, t, "top", s.cloth_uv(v), W=W)

    def mug(s):
        """What they drink from, in the right hand, upright when the thumb is."""
        B = s.b.bone; way = unit(B["finger3-1.R"] - s.b.J["hand_R"]); up = unit(B["finger2-1.R"] - B["finger5-1.R"]); palm = np.cross(way, up); palm = palm if palm[2] < 0 else -palm; up = unit(np.cross(palm, way)) * np.sign(np.cross(palm, way) @ up)
        at = B["finger3-1.R"] + way * .012 + palm * .052; q = s.b.v[s.b.body][:, :] - B["finger3-1.R"]; q = q[(np.linalg.norm(q, axis=1) < .12) & (np.abs(q @ up) < .05)]; q = np.c_[q @ way, q @ palm]      # as near as it can be with no finger far into it
        a_, b_ = np.meshgrid(np.linspace(-.02, .05, 36), np.linspace(.03, .085, 56)); free = np.array([np.linalg.norm(q - c, axis=1).min() for c in zip(a_.ravel(), b_.ravel())]) - .031; i = np.argmin(np.where(free > 0, 0, -free * 9) + .1 * np.hypot(a_.ravel() - .012, b_.ravel() - .045)); at = B["finger3-1.R"] + way * a_.ravel()[i] + palm * b_.ravel()[i]
        s.b.mug = at - s.b.J["hand_R"]; x, y = way, palm; a = np.linspace(0, math.tau, 16, endpoint=False); prof = ((-.042, 0), (-.042, .034), (.044, .037), (.047, .036), (.044, .034), (-.034, .031), (-.034, 0))
        v = np.array([at + up * h + (x * math.cos(q) + y * math.sin(q)) * R for h, R in prof for q in a]); t = np.array([w for i in range(len(prof) - 1) for j in range(16) for k in [(j + 1) % 16] for w in ((i * 16 + j, i * 16 + k, (i + 1) * 16 + k), (i * 16 + j, (i + 1) * 16 + k, (i + 1) * 16 + j))])
        c = np.cross(v[t[34, 1]] - v[t[34, 0]], v[t[34, 2]] - v[t[34, 0]]); t = t if c @ (v[t[34, 0]] - at) > 0 else t[:, ::-1]
        W = np.zeros((len(v), len(NAMES))); W[:, INDEX["hand_R"]] = 1; s.part(v, t, "mug", W=W)

    def peak(s, eye, kind):
        """The part of a hat that stands out: a cap's in front, a sou'wester's all round and longest at the back."""
        mid, d, R = s.outline(eye[2] + .055, .012, 64); full = kind == "souwester"; turn = np.linspace(-math.pi, math.pi, 65) if full else np.linspace(-1.12, 1.12, 25); a = np.linspace(0, math.tau, 65); R = np.interp(turn % math.tau, a, np.r_[R, R[0]]); d = np.c_[np.sin(turn), -np.cos(turn)]; m = len(turn)
        far = .045 + .05 * np.clip(d[:, 1], 0, 1) if full else .058 * np.clip(1 - (turn / 1.12) ** 2, 0, 1) ** .6; rows = []      # a board with a thickness, and it begins inside the band
        for u, z in ((-.2, 0), (.35, 0), (.7, -.001), (.97, -.002), (1, -.004), (.97, -.006), (.7, -.0055), (.35, -.005), (-.2, -.005)): u = np.where(far * u < -.008, -.008, far * u) if u > 0 else np.full(m, -.008); rows.append(np.c_[mid + d * (R + u)[:, None], eye[2] + .049 + z - np.clip(u, 0, 1) * .56 - .018 * d[:, 1]])
        v = np.concatenate(rows); t = np.array([x for i in range(len(rows) - 1) for j in range(m - 1) for x in ((i * m + j, (i + 1) * m + j, (i + 1) * m + j + 1), (i * m + j, (i + 1) * m + j + 1, i * m + j + 1))]); W = np.zeros((len(v), len(NAMES))); W[:, INDEX["head"]] = 1
        c = np.cross(v[t[m, 1]] - v[t[m, 0]], v[t[m, 2]] - v[t[m, 0]]); t = t if c[2] > 0 else t[:, ::-1]; s.part(v, t, "hat", s.cloth_uv(v), W=W)

    # --- The face: a picture laid on from the front, 0.30 m across, its middle 3 cm below the eyes ---
    def face(s):
        L = s.look; b = s.b; N = 384; skin = np.array(rgb(L["skin"]), float); eye = (b.eye["L"] + b.eye["R"]) / 2; img = np.tile(skin, (N, N, 1))
        y, x = np.mgrid[0:N, 0:N] / N; X, Z = (x - .5) * .30, -(y - .5) * .30 - .03          # metres, from between the eyes
        g = lambda cx, cz, rx, rz: np.exp(-((np.abs(X) - cx) / rx) ** 2 - ((Z - cz) / rz) ** 2)
        red = skin * [1.05, .80, .76]; dark = skin * [.62, .55, .55]
        for w, c in ((.45 * g(.042, -.038, .022, .018), red), (.40 * g(0, -.042, .016, .013), red), (.42 * g(.031, .000, .021, .010), dark), (.30 * g(.028, -.014, .017, .006), dark), (.35 * g(.075, -.02, .012, .03), red)): img += w[..., None] * (c - img)
        if L.get("old"): w = .20 * np.clip(np.sin(Z * 900 + 3 * np.sin(X * 60)) - .3, 0, 1) * (Z > .03); img += w[..., None] * (dark - img); w = .35 * g(.040, -.052, .004, .020); img += w[..., None] * (dark - img)
        if L.get("stubble"): w = .30 * np.clip(g(0, -.085, .055, .035) + .6 * g(.055, -.06, .02, .035), 0, 1); img += w[..., None] * (np.array(rgb(L["hair"])) * .5 + skin * .3 - img)
        noise = s.rng.normal(0, 1, (N, N)); noise = gaussian_filter(noise, 2) * 5; img = img + noise[..., None] * [1.0, .8, .7]
        im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im); at = lambda px, pz: ((px / .30 + .5) * N, (-(pz + .03) / .30 + .5) * N); brow = tuple(int(c * .8) for c in rgb(L["hair"]))
        ex = abs(b.eye["L"][0])
        if L.get("old"): brow = tuple(int(c * .62 + q * .30) for c, q in zip(rgb(L["hair"]), rgb(L["skin"])))
        child = L.get("age") == "child"; rise = ((-.013, .000), (-.006, .003), (.005, .004), (.015, .000)) if child else ((-.019, -.001), (-.008, .004), (.006, .006), (.020, .001))      # a child's are short, thin and pale
        if child: brow = tuple(int(c * .5 + q * .38) for c, q in zip(rgb(L["hair"]), rgb(L["skin"])))
        for sg in (-1, 1):                                 # brows and the line of the lashes
            d.line([at(sg * (ex + o), .019 + h) for o, h in rise], brow, 7 if L.get("sex") != "female" else 4, "curve")
            d.line([at(sg * (ex + o), h) for o, h in ((-.014, .003), (-.004, .0085), (.006, .0085), (.015, .002))], tuple(int(c * .35) for c in rgb(L["skin"])), 2 if child else 3, "curve")
        lip = tuple(int(v) for v in skin * ([.90, .68, .64] if child else [.82, .56, .53])); q = b.lips; mz, up, low, w = q["slit"], q["top"] - q["slit"], q["low"] - q["slit"], q["wide"]
        d.polygon([at(px * w, mz + pz) for px, pz in ((-1, 0), (-.42, up), (0, up * .8), (.42, up), (1, 0), (.45, low), (-.45, low))], lip); d.line([at(-w, mz), at(0, mz - .0005), at(w, mz)], tuple(int(v) for v in skin * [.45, .33, .33]), 2)
        if child:                                          # freckles
            for x_, z_, r_ in zip(s.rng.normal(0, .024, 46), s.rng.normal(-.020, .008, 46), s.rng.uniform(.6, 1.2, 46)): u, v_ = at(x_, z_); d.ellipse([u - r_, v_ - r_, u + r_, v_ + r_], tuple(int(c) for c in skin * [.80, .68, .60]))
        im = im.filter(ImageFilter.GaussianBlur(1.1)); corner = Image.new("RGB", (52, 52), rgb(L["skin"])); im.paste(corner, (0, 0)); return im

    def iris(s):
        N = 128; im = Image.new("RGB", (N, N), (204, 196, 186)); d = ImageDraw.Draw(im); c = rgb(s.look.get("eyes", "#5b6f6a" if sum(rgb(s.look["skin"])) > 480 else "#5a3e28")); r = lambda k, f: d.ellipse([N / 2 - N * k, N / 2 - N * k, N / 2 + N * k, N / 2 + N * k], f)
        r(.275, tuple(int(v * .45) for v in c)); r(.245, c); r(.115, (14, 13, 13)); d.ellipse([N * .53, N * .40, N * .58, N * .45], (240, 240, 240)); return im.filter(ImageFilter.GaussianBlur(.8))


# --------------------------------------------------------------------------------------------------------------- the clips
class Pose:
    """A turn in the world for every joint, from the body as it stands with its arms half out."""

    def __init__(s, b): s.b = b; s.R = {n: np.eye(3) for n in NAMES}; s.local = {}; s.shift = np.zeros(3); s.solve()

    def solve(s):
        s.P = {}
        for n in NAMES:
            up = JOINTS[n][0]
            if up is None: s.R[n] = s.local.get(n, np.eye(3)); s.P[n] = s.b.J[n] + s.shift
            else: s.R[n] = s.R[up] @ s.local.get(n, np.eye(3)); s.P[n] = s.P[up] + s.R[up] @ (s.b.J[n] - s.b.J[up])
        return s

    def world(s, n, R): s.local[n] = s.R[JOINTS[n][0]].T @ R; s.solve()

    def limb(s, a, m, e, target, pole):
        """Two bones: the end goes to `target`, the joint in the middle leans to the point `pole`."""
        J = s.b.J; A = s.P[a]; l1, l2 = np.linalg.norm(J[m] - J[a]), np.linalg.norm(J[e] - J[m]); d = np.asarray(target, float) - A; L = min(np.linalg.norm(d), (l1 + l2) * .995); u = unit(d); x = (l1 ** 2 - l2 ** 2 + L ** 2) / (2 * L); y = math.sqrt(max(l1 ** 2 - x ** 2, 0))
        q = np.asarray(pole, float) - A; q = unit(q - u * (q @ u)); mid = A + u * x + q * y; end = A + u * L
        def frame(z, side): z = unit(z); k = unit(side - z * (side @ z)); return np.stack([np.cross(k, z), k, z], 1)
        rest = J[m] - J[a]; whole = unit(J[e] - J[a]); bend = rest - whole * (rest @ whole)
        if "thigh" in a: bend = np.array([0, -1., 0])
        elif np.linalg.norm(bend) < .02: bend = np.array([0, 1., 0])
        s.world(a, frame(mid - A, q) @ frame(J[m] - J[a], bend).T); s.world(m, frame(end - mid, q) @ frame(J[e] - J[m], bend).T)


def clips(b, L):
    """name: (seconds, function of the share of it that gives a pose). All of them go round and round."""
    J = b.J; S = b.height / 1.76; leg = J["thigh_L"][2] - J["foot_L"][2]; ankle = J["foot_L"][2]; shoulder = J["arm_L"][2]; w = lambda t, n=1, p=0.0: math.sin(math.tau * (n * t + p)); foot = abs(J["thigh_L"][0]) + .03; seed = L.get("seed", 1) * .37
    small = S if L.get("age") == "child" else 1; gaze = L.get("gaze", (0, 0))      # hands go where a grown-up's would, by their height; gaze: down and to a side, at what is before them

    def hand(p, k, target, elbow=None, palm=None):
        sg = 1 if k == "L" else -1; target = np.asarray(target, float); p.limb(f"arm_{k}", f"fore_{k}", f"hand_{k}", target, p.P[f"arm_{k}"] + (np.array([sg * .30, .30, -.45]) if elbow is None else np.asarray(elbow)))
        if palm is not None:                               # fingers along `way`, the palm facing `palm`
            way, face = (unit(np.asarray(x, float)) for x in palm); rest = unit(b.bone[f"finger3-1.{k}"] - J[f"hand_{k}"]); across = unit(b.bone[f"finger2-1.{k}"] - b.bone[f"finger5-1.{k}"]); flat = unit(np.cross(rest, across)) * sg * -1
            if flat[2] > 0: flat = -flat                   # the palm looks down as the body stands
            f = lambda z, n: np.stack([np.cross(unit(n - z * (n @ z)), z), unit(n - z * (n @ z)), z], 1); p.world(f"hand_{k}", f(way, face) @ f(rest, flat).T)
    def legs(p, spots=None, turn=(12, -12), lift=(0, 0)):
        for i, k in enumerate("LR"):
            sg = 1 if k == "L" else -1; at = np.array([sg * foot, 0.0, ankle]) if spots is None else spots[i]; p.limb(f"thigh_{k}", f"shin_{k}", f"foot_{k}", at, p.P[f"thigh_{k}"] + [sg * .10, -1, -.2]); p.world(f"foot_{k}", rot((0, 0, 1), turn[i]) @ rot((1, 0, 0), lift[i]))
    def trunk(p, lean=0, side=0, twist=0, head=(0, 0, 0), drop=.015, over=0):
        p.shift = np.array([over, 0, -drop]); p.local["hips"] = rot((1, 0, 0), lean * .3) @ rot((0, 1, 0), side * .5); p.local["spine"] = rot((1, 0, 0), lean * .35) @ rot((0, 1, 0), -side * .5) @ rot((0, 0, 1), twist * .4)
        p.local["chest"] = rot((1, 0, 0), lean * .35) @ rot((0, 0, 1), twist * .6); p.local["neck"] = rot((1, 0, 0), head[0] * .4) @ rot((0, 0, 1), head[1] * .4); p.local["head"] = rot((1, 0, 0), head[0] * .6) @ rot((0, 0, 1), head[1] * .6) @ rot((0, 1, 0), head[2]); p.solve()
    down = lambda p, k, t=0.0, fwd=-.06, out=L.get("out", .075): hand(p, k, p.P[f"arm_{k}"] + np.array([(1 if k == "L" else -1) * out, fwd, -.515 * S]), [(1 if k == "L" else -1) * .15, .5, -.25], ((0, -.12, -1), (-1 if k == "L" else 1, .15, 0)))
    ease = lambda x: x * x * (3 - 2 * x); hump = lambda t, a, b1, c, d: ease(min(max((t - a) / (b1 - a), 0), 1)) * (1 - ease(min(max((t - c) / (d - c), 0), 1)))

    def stand(t):
        p = Pose(b); trunk(p, -1 + .8 * w(t, 2), 3 * w(t, 1, seed), 3 * w(t, 1, .3), (3 + 2 * w(t, 1, .1) + gaze[0], (16 if gaze == (0, 0) else 5) * w(t, 1, seed + .2) + gaze[1], 0), .015, .020 * w(t, 1, seed)); legs(p); [down(p, k) for k in "LR"]; return p
    def tend(t):                                           # hands on a counter 0.42 m ahead, and a word with one of them
        p = Pose(b); g = hump(t, .30, .38, .55, .64); trunk(p, 9 + .8 * w(t, 3), 2 * w(t), 3 * w(t, 1, .2) + 5 * g, (-5 + 2 * w(t, 2) - 3 * g, 10 * w(t, 1, .6), 2 * w(t, 1, .3)), .02); legs(p); top = np.array([0, -.40, 1.0])
        hand(p, "L", top + [.27, .0, .0], None, ((-.35, -1, -.05), (0, .05, -1)))
        q = top + [-.27, .0, .0] + g * np.array([-.02, -.03, .20 + .03 * w(t, 9)]); hand(p, "R", q, None, (unit(np.array([.35 - .5 * g, -1, -.05 + .5 * g])), unit(np.array([0, .05, -1]) * (1 - g) + np.array([.6, -.1, .55]) * g))); return p
    def talk(t):
        p = Pose(b); g = hump(t, .05, .14, .40, .5); h = hump(t, .55, .62, .82, .92); trunk(p, 1 + w(t, 2), 3 * w(t), 5 * w(t, 1, .1) + 4 * g, (2 + 5 * hump(t, .42, .46, .48, .54) + 2 * w(t, 3) + gaze[0] * (1 - h), 8 * w(t, 1, .4) + gaze[1] * (1 - h), 3 * w(t, 1, .2)), .015, .018 * w(t)); legs(p)
        for k, a, sg in (("L", h, 1), ("R", max(g, h * .7), -1)):
            low = p.P[f"arm_{k}"] + np.array([sg * L.get("out", .075), -.06, -.515 * S]); high = np.array([sg * (.20 + .04 * w(t, 6)), -.36, 1.12 + .05 * w(t, 7, .1 * sg)]) * small ; hand(p, k, low + (high - low) * a, [sg * .3, .4, -.4], (np.array([0, -.12, -1]) * (1 - a) + np.array([-.2 * sg, -1, .3]) * a, np.array([-sg, .15, 0]) * (1 - a) + np.array([-.4 * sg, 0, .8]) * a))
        return p
    def bench(t):                                          # something small is being put together
        p = Pose(b); trunk(p, 15 + w(t, 2), 0, 3 * w(t, 1, .2), (17 + 2 * w(t, 2, .3), 6 * w(t, 1, .1), 0), .03); legs(p); at = np.array([.02 * w(t), -.44, 1.09]); r = hump(t, .62, .70, .76, .86)
        hand(p, "L", at + [.10, .02, 0], None, ((-.7, -.7, -.05), (-.5, .2, -.8))); hand(p, "R", at + np.array([-.10 + .020 * w(t, 10), .02 * w(t, 10, .25), .03]) + r * np.array([-.26, .02, .0]), None, ((.7, -.7, -.15), (.5, .2, -.8))); return p
    def sitting(p, seat, lean=0, **k):
        trunk(p, lean, 0, k.get("twist", 0), k.get("head", (0, 0, 0)), 0); p.shift = np.array([0, 0, L.get("stool", seat) + L.get("rump", .075) - J["thigh_L"][2]]); p.solve(); f = k.get("far", .40); legs(p, [np.array([sg * (foot + .02), -f, ankle]) for sg in (1, -1)])
    def sit(t):
        p = Pose(b); g = hump(t, .52, .60, .68, .78); sitting(p, .46, 9 + .8 * w(t, 2) - 5 * g, twist=3 * w(t, 1, .3), head=(3 - 9 * g + 2 * w(t, 2), 20 * w(t, 1, seed) * (1 - g), 0)); lips = p.P["head"] + p.R["head"] @ np.array([0, -.160, -.072])
        cup = np.array([.0, -.42, .83]); hand(p, "L", cup + [.118, .088, -.035], None, ((-.35, -1, .05), (-1, .25, .25))); turn = (.6, -.8, .1 + .2 * g), (.8, .5, 0); at = cup + [.02, 0, .01]; at = at + g * (lips - at) + 4 * g * (1 - g) * np.array([0, -.03, 0])
        for held in (0, 1): hand(p, "R", at - held * (p.R["hand_R"] @ b.mug), [-.45, .1, -.35], turn)      # the mug is what goes there
        p.cup = g; return p
    def sit_work(t):                                       # one hand on a dial, the other at the earpiece
        p = Pose(b); g = hump(t, .5, .57, .80, .9); sitting(p, .45, 12 + .8 * w(t, 2), twist=4 * w(t, 1, .2), head=(4 + 2 * w(t, 3), 7 * w(t, 1, .4) - 10 * g, 3 * g), far=.34)
        hand(p, "R", np.array([-.16 + .012 * w(t, 6), -.47, .99]), [-.35, .25, -.4], ((.15, -1, .1), (.4, 0, -.9))); ear = p.P["head"] + p.R["head"] @ np.array([.10, -.01, .03]); low = np.array([.17, -.40, .90]); hand(p, "L", low + g * (ear - low), [.5, .1, -.4], (np.array([-.4, -1, 0]) * (1 - g) + np.array([-.1, .2, 1]) * g, np.array([0, 0, -1]) * (1 - g) + np.array([-1, 0, 0]) * g)); return p
    def sand(t):
        p = Pose(b); k = w(t, 4); trunk(p, 24 + 2 * w(t, 4, .1), 0, 9 * k, (4, -5 * k, 0), .05, .02 * k); legs(p, [np.array([.20, -.10, ankle]), np.array([-.16, .22, ankle])], (10, -28)); at = np.array([.02 + .19 * k, -.52, 1.17 + .02 * w(t, 1)])
        hand(p, "R", at, None, ((.2, -1, .1), (0, -.35, -1))); hand(p, "L", at + [.15, .02, .01], None, ((-.4, -1, .1), (0, -.35, -1))); return p
    STRIDE = 1.05 * 1.10                                   # m for two steps: 1.05 m/s
    def walk(t):
        p = Pose(b); spots, lift = [], []
        for i in range(2):
            u = (t + .5 * i) % 1
            if u < .60: y = -.31 + u / .60 * .60 * STRIDE; z = 0; a = 14 * (1 - min(u / .10, 1)) * -1 + 28 * ease(max((u - .42) / .18, 0)); z = .055 * ease(max((u - .42) / .18, 0))
            else: q = (u - .60) / .40; y = -.31 + .60 * STRIDE * (1 - ease(q)); z = .055 * (1 - q) + .075 * math.sin(math.pi * q); a = 28 * (1 - q) - 14 * q
            spots.append(np.array([(1 if i == 0 else -1) * .085, y, ankle + z])); lift.append(a)
        trunk(p, 3, 2 * w(t), 6 * w(t, 1, .25), (1, -4 * w(t, 1, .25), 0), .035 - .014 * math.cos(math.tau * 2 * (t - .30)), .018 * w(t, 1, .02)); legs(p, spots, (6, -6), lift)
        for k, sg in (("L", 1), ("R", -1)): f = -sg * math.cos(math.tau * (t - .02)); hand(p, k, p.P[f"arm_{k}"] + np.array([sg * .07, -.05 + .20 * f * -1, -.50 * S + .05 * abs(f)]), [sg * .15, .6, -.2], ((0, -.25 + .3 * f * -1, -1), (-sg, .1, 0)))
        return p
    return {"stand": (7.0, stand), "tend": (8.0, tend), "talk": (6.0, talk), "bench": (6.0, bench), "sit": (9.0, sit), "sit_work": (8.0, sit_work), "sand": (5.0, sand), "walk": (1.10, walk)}


# ---------------------------------------------------------------------------------------------------------------- the file
YUP = np.array([[1., 0, 0], [0, 0, 1], [0, -1, 0]])        # x, z, -y


def quat(R):
    from scipy.spatial.transform import Rotation; return Rotation.from_matrix(R).as_quat()


def e_clip(P, y, side):
    """The outline P, only where its second number is above y (side 1) or below it (side -1)."""
    out = []; f = (P[:, 1] - y) * side
    for i in range(len(P)):
        j = (i + 1) % len(P)
        if f[i] >= 0: out.append(P[i])
        if (f[i] > 0) != (f[j] > 0) and f[i] != f[j]: out.append(P[i] + (P[j] - P[i]) * f[i] / (f[i] - f[j]))
    return np.array(out)


# --------------------------------------------------------------------------------------- the two pictures each of them wears
def mix(a, b, k): return np.asarray(a, float) * (1 - k) + np.asarray(b, float) * k
def greyer(h, k=.22): c = np.array(rgb(h), float); return mix(c, [c @ [.3, .6, .1]] * 3, k)


DARK = (31, 34, 37)                                        # the graphite layer under everything
GEAR = dict(shell=0, shell_mark=1, shell_calm=2, shell_line=3, graphite=4, graphite_line=5, gunmetal=6, tread=7, sole=7, boots=8, strap=4, glass=9, edge=10, mark=11, mug=13, button=6, pencil=6)


class Gear:
    """Everything hard, in one picture of 4 x 4 squares: shell, graphite, metal, rubber, glass, boots."""
    def uv(uv, cell): u = np.clip(uv, 0, 1) if cell in (0, 1, 2, 3, 5) else np.full((len(uv), 2), .5); return (np.array([cell % 4, cell // 4]) + .06 + .88 * u) / 4

    def pictures(L):
        N = 512; C = N // 4; shell = (214, 211, 202); flat = [shell] * 4 + [(35, 39, 42), (42, 46, 49), (109, 114, 118), (28, 31, 33), rgb(L.get("boots", "#292a2b")), (12, 17, 20), (150, 148, 142), (79, 168, 220), (63, 106, 87), (207, 202, 187), shell, shell]; im = Image.new("RGB", (N * 2, N * 2)); d = ImageDraw.Draw(im)
        def at(c, x, y): return ((c % 4 + .06 + .88 * x) * C * 2, (c // 4 + .06 + .88 * y) * C * 2)
        def line(c, P, w=.02, col=(70, 72, 73)): d.line([at(c, *p) for p in P], fill=col, width=max(int(w * C * 1.76), 1), joint="curve")
        def box(c, x0, y0, x1, y1, col): d.rectangle([*at(c, x0, y0), *at(c, x1, y1)], fill=col)
        for i, c in enumerate(flat): d.rectangle([i % 4 * C * 2, i // 4 * C * 2, (i % 4 + 1) * C * 2, (i // 4 + 1) * C * 2], fill=tuple(c))
        line(0, [(0, .30), (.30, .30), (.40, .20), (1, .20)], .016); [line(0, [(.70 + .06 * k, .80), (.74 + .06 * k, .68)], .026, (48, 50, 52)) for k in range(3)]; [d.ellipse([*at(0, x - .015, y - .015), *at(0, x + .015, y + .015)], fill=(96, 98, 99)) for x, y in ((.13, .46), (.87, .32))]
        line(1, [(0, .74), (1, .74)], .018); box(1, .60, .30, .80, .50, (79, 168, 220)); box(1, .60, .54, .80, .57, (90, 92, 93))
        line(2, [(0, .5), (.30, .5), (.38, .42), (.62, .42), (.70, .5), (1, .5)], .012, (128, 127, 123)); line(3, [(.5, 0), (.5, 1)], .014); line(3, [(0, .62), (1, .62)], .014); [line(3, [(.12, .74 + .06 * k), (.34, .74 + .06 * k)], .022, (48, 50, 52)) for k in range(3)]; box(3, .62, .16, .84, .22, (63, 106, 87))
        line(5, [(0, .34), (1, .34)], .03, (24, 27, 29)); box(5, .42, .26, .58, .46, (109, 114, 118))
        a = np.asarray(im.resize((N, N), Image.LANCZOS), float); r = np.random.default_rng(3); n = gaussian_filter(r.standard_normal((N, N)), 9, mode="wrap"); a = a * (1 + .018 * n / n.std())[..., None]
        rough = [.5] * 4 + [.6, .6, .38, .85, .78, .10, .55, .5, .55, .4, .5, .5]; metal = [0] * 4 + [.2, .2, .85, 0, 0, 0, 0, 0, 0, 0, 0, 0]; mr = np.zeros((4, 4, 3)); mr[..., 0] = 255; mr[..., 1] = np.array(rough).reshape(4, 4) * 255; mr[..., 2] = np.array(metal).reshape(4, 4) * 255
        return Image.fromarray(np.clip(a, 0, 255).astype("u1")), Image.fromarray(np.kron(mr, np.ones((32, 32, 1))).astype("u1"))


class Cloth:
    """All the cloth somebody wears, in one picture: a strip for each piece, once round from left to right (their front in the middle), drawn in metres. Seams, panels, pockets and soft folds are drawn, and the same drawing gives the bumps."""
    W, H = 1024, 1024

    def __init__(s, person):
        s.p = person; L, b = person.look, person.b; J = b.J; got = {m: np.concatenate([p[0] for p in person.parts if p[5] == m]) for m in {p[5] for p in person.parts}}; s.rows = {}; s.J = J; z = lambda ms: np.concatenate([got[m] for m in ms if m in got])[:, 2]
        body = [("top", got["top"][~person.onarm(got["top"])][:, 2], 1.05), ("sleeve", np.array([-1.12, .30]) * np.linalg.norm(J["hand_L"] - J["arm_L"]), .42), ("trousers", z(["trousers"]), .52)]
        for m in ("vest", "apron", "hat", "scarf"):
            if m in got: body.append((m, got[m][:, 2], {"vest": 1.05, "apron": 1.1, "hat": .6, "scarf": .5}[m]))
        s.flat = [m for m in ("collar", "tie", "patch", "under") if m in got]; room = s.H - 40; size = [(np.ptp(q) + .02) for _, q, _ in body]; y = 0
        for (m, q, round_), h in zip(body, size): px = int(room * h / sum(size)); s.rows[m] = dict(y=y, px=px, lo=q.min() - .01, h=h, round=round_); y += px
        for i, m in enumerate(s.flat): s.rows[m] = dict(cell=i)
        s.end = y; s.arm_len = np.linalg.norm(J["hand_L"] - J["arm_L"])

    def chart(s, p, m):
        """Where a point is on its strip: how far round (radians, 0 in front, left or outwards positive) and how high (metres; down the arm for a sleeve)."""
        J = s.J
        if m == "sleeve":
            sg = np.where(p[:, 0] > 0, 1, -1)[:, None]; q = np.c_[np.abs(p[:, 0]), p[:, 1:]]; a, e, w = J["arm_L"], J["fore_L"], J["hand_L"]; d = unit(w - a); y = (q - a) @ d; k = (e - a) @ d; mid = np.where((y < k)[:, None], a + (e - a) * (y / k)[:, None], e + (w - e) * ((y - k) / (s.arm_len - k))[:, None]); r = q - mid; f = np.array([0, -1., 0]); f = unit(f - d * (f @ d)); u = np.cross(d, f); u = u if u[2] + u[0] > 0 else -u; return np.arctan2(r @ u, r @ f), -y
        if m == "trousers":
            q = np.c_[np.abs(p[:, 0]), p[:, 1:]]; P = np.array([J["foot_L"], J["shin_L"], J["thigh_L"]]); c = np.c_[np.interp(q[:, 2], P[:, 2], P[:, 0]), np.interp(q[:, 2], P[:, 2], P[:, 1])]; return np.arctan2(q[:, 0] - c[:, 0], c[:, 1] - q[:, 1]), p[:, 2]
        y = J["head"][1] + .015 if m == "hat" else J["neck"][1] if m == "scarf" else (J["spine"][1] + J["chest"][1]) / 2; return np.arctan2(p[:, 0], y - p[:, 1]), p[:, 2]

    def laid(s, v, t, n, W, m):
        """The same mesh with places on the picture; corners on the line behind them are there twice."""
        if "cell" in s.rows[m]: return v, t, n, np.tile([(s.rows[m]["cell"] + .5) / 8, 1 - 16 / s.H], (len(v), 1)), W
        if m == "top":                                         # the armhole is a clean line: triangles across it are cut
            a = s.J["arm_L"]; f = np.abs(v[:, 0]) - a[0] + .012 + .25 * (a[2] - v[:, 2]).clip(-.1, 0); high = v[:, 2] > a[2] - .10; cross = (high[t].all(1)) & ((f[t] > 0).any(1)) & ((f[t] <= 0).any(1)) & (np.ptp(np.sign(v[t, 0]), 1) == 0); keep = t[~cross]; V, X, new = [np.c_[v, n, W]], [], {}; Q = V[0]; extra = []
            def at(i, j):
                k = (min(i, j), max(i, j))
                if k not in new: new[k] = len(v) + len(extra); extra.append(Q[i] + (Q[j] - Q[i]) * f[i] / (f[i] - f[j]))
                return new[k]
            for q in t[cross]:
                for i in range(3):
                    i, j, k = (int(q[(i + o) % 3]) for o in range(3))
                    if (f[i] > 0) != (f[j] > 0) and (f[j] > 0) == (f[k] > 0): break
                x, y = at(i, j), at(i, k); X += [[i, x, y]] + ([[x, j, k], [x, k, y]] if j < k else [[x, j, y], [y, j, k]])      # the same way for the inside of the cloth
            if X: Q = np.concatenate([Q, extra]); v, n, W = Q[:, :3], Q[:, 3:6], Q[:, 6:]; t = np.concatenate([keep, X]); f = np.r_[f, np.zeros(len(extra))]
        c = v[t].mean(1); kind = np.zeros(len(t), int)
        if m == "top": kind[np.where(c[:, 2] > a[2] - .10, f[t].mean(1) > 0, s.p.onarm(c))] = 1
        got = []
        for k in np.unique(kind):
            name = "sleeve" if k else m; r = s.rows[name]; tt = t[kind == k]; a, z = s.chart(v, name); at = a[tt]; over = (np.ptp(at, 1) > math.pi)[:, None] & (at < 0); used, new = np.unique(tt * 2 + over, return_inverse=True); i = used // 2; u = (a[i] + math.tau * (used % 2)) / math.tau + .5; y = r["y"] + 2 + (r["px"] - 4) * np.clip((r["lo"] + r["h"] - z[i]) / r["h"], 0, 1); got.append((v[i], new.reshape(-1, 3), n[i], np.c_[u, y / s.H], W[i]))
        base = np.cumsum([0] + [len(g[0]) for g in got]); return np.concatenate([g[0] for g in got]), np.concatenate([g[1] + o for g, o in zip(got, base)]), *(np.concatenate([g[q] for g in got]) for q in (2, 3, 4))

    def pictures(s):
        L, J = s.p.look, s.J; Q = 2; W, H = s.W * Q, s.H * Q; im = Image.new("RGB", (W, H), DARK); d = ImageDraw.Draw(im); seam = Image.new("L", (W, H)); e = ImageDraw.Draw(seam); groove = np.zeros((s.H, s.W)); kid = L.get("age") == "child"; old = L.get("old")
        def pen(m):
            r = s.rows[m]; box = (0, r["y"] * Q, W, (r["y"] + r["px"]) * Q)
            def at(a, z): return (a / 360 + .5) * W, (r["y"] + 2 + (r["px"] - 4) * (r["lo"] + r["h"] - z) / r["h"]) * Q
            def clip(P): return [(x, min(max(y, box[1]), box[3] - 1)) for x, y in (at(*p) for p in P)]
            def fill(c): d.rectangle([box[0], box[1], box[2], box[3] - 1], fill=tuple(int(x) for x in c))
            def poly(P, c, line=True, both=True):
                for sg in (1, -1) if both else (1,): q = clip([(a * sg, z) for a, z in P]); d.polygon(q, fill=tuple(int(x) for x in c)); line and e.line(q + q[:1], fill=255, width=3 * Q // 2)
            def sew(P, both=True):
                for sg in (1, -1) if both else (1,): e.line(clip([(a * sg, z) for a, z in P]), fill=255, width=3 * Q // 2)
            return fill, poly, sew
        def two(c, k): return mix(c, DARK, k) if np.mean(c) > 60 else mix(c, (120, 122, 122), k * .5)
        spine, chest, neck, waist = J["spine"][2], J["chest"][2], J["neck"][2], J["spine"][2] + .02
        def torso(m, c, cut_):
            fill, poly, sew = pen(m); lo = s.rows[m]["lo"]; second, dark = two(c, .45), mix(DARK, c, .12); fill(c); y = chest + .085
            if cut_ == "soft": sew([(90, lo), (90, y)]); sew([(0, lo), (0, neck + .1)], False); sew([(12, y - .04), (88, y - .02)]); sew([(180, lo), (180, neck)], False); L.get("skirt") or poly([(28, waist - .03), (62, waist - .03), (62, waist - .15), (28, waist - .15)], mix(c, second, .35)); poly([(-181, lo), (181, lo), (181, lo + .03), (-181, lo + .03)], second, True, False); return
            if cut_ in ("yoke", "work"): poly([(0, y + .010), (26, y + .010), (48, y - .035), (110, y - .035), (130, y - .02), (181, y - .02), (181, neck + .2), (0, neck + .2)], second if cut_ == "work" else dark)
            if cut_ == "split": poly([(0, chest + .02), (34, chest + .02), (50, chest + .06), (181, chest + .06), (181, chest - .04), (60, chest - .04), (42, chest - .07), (0, chest - .07)], second)
            poly([(66, lo), (62, waist + .02), (74, y - .06), (112, y - .06), (124, waist + .02), (118, lo)], dark if cut_ != "work" else second)
            if cut_ == "pad": [poly([(8, z0), (60, z0), (60, z0 + .055), (8, z0 + .055)], mix(c, second, .0)) or poly([(126, z0), (178, z0), (178, z0 + .055), (126, z0 + .055)], c) for z0 in np.arange(waist, y, .062)]
            else: sew([(36, lo), (30, waist), (36, chest), (52, y - .035)]); sew([(150, lo), (156, waist), (146, y - .02)]); poly([(24, waist - .035), (50, waist - .035), (56, waist - .06), (56, waist - .14), (24, waist - .14)], mix(c, second, .5))
            sew([(17, y + .01), (17, y - .07), (22, y - .085), (44, y - .085), (44, y - .02)]) if cut_ != "pad" else None
            poly([(-3.2, lo), (3.2, lo), (3.2, neck + .2), (-3.2, neck + .2)], dark, True, False); d.line([*pen_at(m, 0, lo), *pen_at(m, 0, neck + .2)], fill=(150, 152, 150), width=Q); poly([(-181, lo), (181, lo), (181, lo + .028), (-181, lo + .028)], dark, True, False)
        def pen_at(m, a, z): r = s.rows[m]; return (a / 360 + .5) * W, (r["y"] + 2 + (r["px"] - 4) * min(max((r["lo"] + r["h"] - z) / r["h"], 0), 1)) * Q
        c = greyer(L["top"]); cut_ = L.get("cut", "soft" if old or kid or L.get("tidy") else "yoke"); torso("top", c, cut_)
        fill, poly, sew = pen("sleeve"); fill(c); A = s.arm_len; el = np.linalg.norm(J["fore_L"] - J["arm_L"]); second, dark = two(c, .45), mix(DARK, c, .12); sew([(-60, 0), (-60, -A * 1.1)], False); sew([(-181, -.17 * A), (181, -.17 * A)], False) if cut_ != "soft" else None
        if cut_ != "soft": poly([(115, -el + .055), (150, -el + .075), (181, -el + .075), (181, -el - .075), (150, -el - .075), (115, -el - .055)], dark); poly([(-181, -.86 * A), (181, -.86 * A), (181, -.90 * A), (-181, -.90 * A)], second, True, False)
        poly([(-181, -.93 * A), (181, -.93 * A), (181, -1.2 * A), (-181, -1.2 * A)], dark if cut_ != "soft" else second, True, False)
        if L.get("under"): u = L["under"] + .02; poly([(-181, -u * A), (181, -u * A), (181, -1.2 * A), (-181, -1.2 * A)], DARK, True, False); poly([(-181, -(u - .07) * A), (181, -(u - .07) * A), (181, -u * A), (-181, -u * A)], dark, True, False); sew([(-60, -u * A), (-60, -A * 1.1)], False); sew([(90, -u * A), (90, -A * 1.1)], False)
        c = greyer(L["trousers"]); fill, poly, sew = pen("trousers"); fill(c); second = two(c, .5) if np.mean(c) > 78 else mix(c, (150, 150, 146), .16); knee, hip = J["shin_L"][2], J["thigh_L"][2]; lo = s.rows["trousers"]["lo"]; sew([(90, lo), (90, hip + .3)], False); sew([(-90, lo), (-90, hip - .05)], False); sew([(20, hip + .08), (75, hip - .04)], False)
        if cut_ != "soft": poly([(-48, knee + .10), (-20, knee + .125), (36, knee + .125), (62, knee + .10), (62, knee - .11), (36, knee - .135), (-20, knee - .135), (-48, knee - .11)], second, True, False); poly([(66, hip - .15), (122, hip - .15), (122, hip - .30), (112, hip - .32), (76, hip - .32), (66, hip - .30)], second, True, False); sew([(66, hip - .185), (122, hip - .185)], False); sew([(150, hip), (150, lo)], False)
        for m, col in (("vest", L.get("vest") or L.get("skirt_colour")), ("apron", L.get("apron"))):
            if m not in s.rows: continue
            c = greyer(col)
            if m == "vest" and L.get("vest"): torso(m, c, L.get("vest_cut", "pad")); fill, poly, sew = pen(m)
            else: fill, poly, sew = pen(m); fill(c)
            lo = s.rows[m]["lo"]; second = two(c, .4)
            if m == "apron": sew([(-181, waist + .03), (181, waist + .03)], False); sew([(0, lo), (0, waist - .16)], False); poly([(10, waist - .05), (40, waist - .05), (40, waist - .17), (34, waist - .19), (10, waist - .19)], second); poly([(-181, lo), (181, lo), (181, lo + .035), (-181, lo + .035)], second, True, False); poly([(-14, chest), (14, chest), (14, chest - .075), (-14, chest - .075)], second, True, False)
            if L.get("skirt") and m == "vest": [sew([(a, lo), (a, waist)], a not in (0, 180)) for a in (0, 45, 90, 135, 180)]; poly([(-181, lo), (181, lo), (181, lo + .05), (-181, lo + .05)], second, True, False); poly([(50, waist - .10), (84, waist - .10), (84, waist - .24), (50, waist - .24)], second)
        if "hat" in s.rows: c = greyer(L.get("hat_colour", "#3f6a57")); fill, poly, sew = pen("hat"); fill(c); z = s.p.b.face[2]; [sew([(a, z + .07), (a, z + .3)], a not in (0, 180)) for a in (0, 60, 120, 180)]; poly([(-181, z), (181, z), (181, z + .066), (-181, z + .066)], two(c, .55), True, False) if L.get("hat") != "scarf" else sew([(-181, z + .075), (181, z + .075)], False)
        if "scarf" in s.rows: c = greyer(L["scarf"]); fill, poly, sew = pen("scarf"); fill(c); r = s.rows["scarf"]
        for i, m in enumerate(s.flat): c = dict(collar=(205, 202, 192), tie=(59, 74, 80), under=DARK, patch=greyer(L.get("patch", "#8a7a5e"))).get(m); d.rectangle([i * W // 8, H - 36 * Q, (i + 1) * W // 8, H], fill=tuple(int(x) for x in c))
        a = np.asarray(im.resize((s.W, s.H), Image.BOX), float); m = np.asarray(seam.resize((s.W, s.H), Image.BOX), float) / 255; rng = np.random.default_rng(L["seed"]); pad = np.concatenate([m[:, -32:], m, m[:, :32]], 1); far = distance_transform_edt(pad < .45)[:, 32:-32]
        def cloud(q): n = gaussian_filter(rng.standard_normal((s.H, s.W)), q, mode="wrap"); return n / n.std()
        a = a * (1 - .50 * np.exp(-(far / 1.3) ** 2) + .07 * np.exp(-((far - 5) / 1.2) ** 2) - .05 * np.exp(-far / 9))[..., None] * (1 + .030 * cloud(40) + .015 * cloud((3, 9)) + .02 * rng.standard_normal((s.H, s.W)))[..., None]
        h = 2.6 * (1 - np.exp(-far / 5)) + .55 * cloud((14, 30)) * np.clip(far / 14, .2, 1) - .5 * np.exp(-((far - 5) / 1.0) ** 2); h = h + .03 * rng.standard_normal(h.shape); gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2; gy = np.gradient(h, axis=0); n = np.stack([-gx, gy, np.full(h.shape, 1.6)], -1); n = n / np.linalg.norm(n, axis=-1, keepdims=True)
        n[s.end:] = 0, 0, 1; return Image.fromarray(np.clip(a, 0, 255).astype("u1")), Image.fromarray(((n * .5 + .5) * 255).round().astype("u1"))


def write(path, person, which):
    b, L = person.b, person.look; j = dict(asset=dict(version="2.0", generator="folk.py"), scene=0, scenes=[dict(nodes=[0, len(NAMES)])], nodes=[], meshes=[dict(name="person", primitives=[])], materials=[], textures=[], images=[], samplers=[dict(wrapS=10497, wrapT=10497)], accessors=[], bufferViews=[], skins=[], animations=[]); blob = bytearray()
    def view(data): blob.extend(b"\0" * (-len(blob) % 4)); j["bufferViews"].append(dict(buffer=0, byteOffset=len(blob), byteLength=len(data))); blob.extend(data); return len(j["bufferViews"]) - 1
    def acc(a, kind, ctype, **k): j["accessors"].append(dict(bufferView=view(a.tobytes()), componentType=ctype, count=len(a), type=kind, **k)); return len(j["accessors"]) - 1
    def picture(im=None, uri=None, jpeg=0):
        if uri: j["images"].append(dict(uri=uri)); j["textures"].append(dict(source=len(j["images"]) - 1, sampler=0)); return dict(index=len(j["textures"]) - 1)
        f = io.BytesIO(); im.save(f, "JPEG", quality=jpeg, subsampling=0) if jpeg else im.save(f, "PNG"); j["images"].append(dict(bufferView=view(f.getvalue()), mimeType="image/jpeg" if jpeg else "image/png"))
        j["textures"].append(dict(source=len(j["images"]) - 1, sampler=0)); return dict(index=len(j["textures"]) - 1)
    groups = {}; cloth, gear = Cloth(person), None
    for v, t, n, uv, W, m in person.parts:
        if m in GEAR: uv = Gear.uv(uv, GEAR[m]); m = "gear"
        elif m in cloth.rows: v, t, n, uv, W = cloth.laid(v, t, n, W, m); m = "cloth"
        groups.setdefault(m, []).append((v, t, n, uv, W))
    for m, ps in groups.items():
        base = 0; V, T, N, U, WW = [], [], [], [], []
        for v, t, n, uv, W in ps: V.append(v); T.append(t + base); N.append(n); U.append(uv); WW.append(W); base += len(v)
        V, T, N, U, WW = np.concatenate(V) @ YUP.T, np.concatenate(T), np.concatenate(N) @ YUP.T, np.concatenate(U), np.concatenate(WW)
        top = np.argsort(-WW, 1)[:, :4]; w4 = np.take_along_axis(WW, top, 1); w4 = w4 / np.maximum(w4.sum(1, keepdims=True), 1e-9)
        if m == "skin": pbr = dict(baseColorTexture=picture(person.face()), metallicFactor=0, roughnessFactor=.62); mat = dict(name=m, pbrMetallicRoughness=pbr)
        elif m == "eye": mat = dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=picture(person.iris()), metallicFactor=0, roughnessFactor=.18))
        elif m == "cloth": a, c = cloth.pictures(); mat = dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=picture(a, jpeg=93), metallicFactor=0, roughnessFactor=.82), normalTexture=dict(picture(c, jpeg=88), scale=1.0))
        elif m == "gear": a, c = Gear.pictures(L); mat = dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=picture(a, jpeg=94), metallicRoughnessTexture=picture(c), metallicFactor=1, roughnessFactor=1))
        elif m == "hair": mat = dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=picture(uri="../../textures/town/cloth.jpg"), baseColorFactor=[*[min(c * 1.15, 1) for c in lin(L["hair"])], 1], metallicFactor=0, roughnessFactor=.92), normalTexture=dict(picture(uri="../../textures/town/cloth_n.jpg"), scale=.45))
        else: mat = dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[*lin("#808080"), 1], metallicFactor=0, roughnessFactor=.8))
        j["materials"].append(mat); f = np.float32
        j["meshes"][0]["primitives"].append(dict(attributes=dict(POSITION=acc(V.astype(f), "VEC3", 5126, min=V.min(0).tolist(), max=V.max(0).tolist()), NORMAL=acc(unit(N).astype(f), "VEC3", 5126), TEXCOORD_0=acc(U.astype(f), "VEC2", 5126), JOINTS_0=acc(top.astype(np.uint8), "VEC4", 5121), WEIGHTS_0=acc(w4.astype(f), "VEC4", 5126)), indices=acc(T.reshape(-1).astype(np.uint16), "SCALAR", 5123), material=len(j["materials"]) - 1))
    for n in NAMES: up = JOINTS[n][0]; j["nodes"].append(dict(name=n, translation=(YUP @ (b.J[n] - (b.J[up] if up else 0))).tolist(), rotation=[0, 0, 0, 1], children=[INDEX[c] for c in NAMES if JOINTS[c][0] == n]))
    for n in j["nodes"]:
        if not n["children"]: del n["children"]
    j["nodes"].append(dict(name="person", mesh=0, skin=0)); bind = np.tile(np.eye(4), (len(NAMES), 1, 1))
    for i, n in enumerate(NAMES): bind[i, 3, :3] = -(YUP @ b.J[n])      # by columns
    j["skins"].append(dict(joints=list(range(len(NAMES))), skeleton=0, inverseBindMatrices=acc(bind.astype(np.float32), "MAT4", 5126)))
    for name, (seconds, f) in clips(b, L).items():
        if name not in which: continue
        k = max(int(round(seconds * (FPS if name != "walk" else 20))), 8); at = np.linspace(0, 1, k + 1); times = acc((at * seconds).astype(np.float32), "SCALAR", 5126, min=[0.0], max=[float(seconds)]); an = dict(name=name, samplers=[], channels=[]); q = {n: [] for n in NAMES}; hips = []
        for t in at:
            p = f(t % 1 if t < 1 else 0.0); hips.append(YUP @ p.P["hips"])
            for n in NAMES: up = JOINTS[n][0]; r = quat(YUP @ ((p.R[up].T if up else np.eye(3)) @ p.R[n]) @ YUP.T); q[n].append(-r if q[n] and q[n][-1] @ r < 0 else r)
        def channel(n, path_, data, kind): an["samplers"].append(dict(input=times, output=acc(np.array(data, np.float32), kind, 5126), interpolation="LINEAR")); an["channels"].append(dict(sampler=len(an["samplers"]) - 1, target=dict(node=INDEX[n], path=path_)))
        channel("hips", "translation", hips, "VEC3"); [channel(n, "rotation", q[n], "VEC4") for n in NAMES]; j["animations"].append(an)
    j["buffers"] = [dict(byteLength=len(blob))]; text = json.dumps(j, separators=(",", ":")).encode(); text += b" " * (-len(text) % 4); blob.extend(b"\0" * (-len(blob) % 4))
    path.write_bytes(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))


# -------------------------------------------------------------------------------------------------------------- who is who
F, M = "female", "male"
FOLK = dict(
    breaker=dict(sex=M, height=1.84, weight=.72, muscle=.8, skin="#b98a6c", hair="#3a2c22", beard=.020, hair_style="short", hat="beanie", hat_colour="#3f6a57", top="#d2c8b0", vest="#54483a", trousers="#3d4a4c", apron="#5f584c", kit="chest visor shoulderL foreR knees", under=.58, cut="work", pouches=(120, -120), clips=["tend"]),
    gunsmith=dict(sex=F, height=1.70, weight=.45, muscle=.55, skin="#8a5f45", hair="#1f1a18", hair_style="bun", top="#3f6a57", trousers="#4a4338", apron="#4a453f", eyes="#4a3626", kit="shoulderR tag", under=.58, pouches=(105, -100), clips=["tend"]),
    chandler=dict(sex=F, age="old", old=1, height=1.60, weight=.62, muscle=.4, skin="#d0a287", hair="#c9c4b8", hair_style="bun", hat="cap", hat_colour="#4b5a5e", top="#5d7f92", vest="#b39c70", skirt=.36, nape=.070, trousers="#54483a", cut="soft", vest_cut="soft", kit="tag", clips=["tend"]),
    smith=dict(sex=M, height=1.78, weight=.45, muscle=.65, skin="#c79a7c", hair="#5b3d27", hair_style="full", stubble=1, top="#8d8672", trousers="#33413f", apron="#4a453f", kit="visor foreL knees", under=.56, cut="work", clips=["bench"]),
    netmaker=dict(sex=F, age="old", old=1, height=1.62, weight=.6, muscle=.4, skin="#caa088", hair="#a8a297", hair_style="bun", hat="scarf", hat_colour="#8d5a48", top="#d8ccb0", skirt=.34, skirt_colour="#4d6a6e", trousers="#3b3a38", scarf="#6f8f55", cut="soft", clips=["bench"]),
    winchman=dict(sex=M, height=1.86, weight=.6, muscle=.85, skin="#6e4a37", hair="#171413", hair_style="short", stubble=1, top="#2f5247", trousers="#59503f", thick=.018, hat="cap", hat_colour="#c9b98f", kit="ears shoulders foreR knees straps", pouches=(75, 115, -100), clips=["stand"]),
    operator=dict(sex=F, height=1.66, weight=.42, muscle=.4, skin="#d6ab90", hair="#7a4c2b", hair_style="long", top="#b39c70", trousers="#3f5358", kit="headset slate", cut="split", clips=["sit_work"]),
    boatman=dict(sex=M, age="old", old=1, height=1.76, weight=.4, muscle=.55, skin="#b78364", hair="#d6d2c8", beard=.030, hair_style="full", hat="beanie", hat_colour="#b7a35e", top="#c8bb98", trousers="#4a5a5a", thick=.02, coat=.10, kit="knees", hood=1, clips=["sand"]),
    sitter=dict(sex=M, height=1.74, weight=.5, muscle=.5, skin="#c08f70", hair="#2c211b", hair_style="full", top="#46646e", trousers="#5b5240", coat=.12, kit="shoulderR", cut="split", pouches=(-80,), clips=["sit"]),
    sitter2=dict(sex=M, height=1.77, weight=.5, muscle=.55, skin="#9a6b4e", hair="#231a16", beard=.014, hair_style="full", top="#6e4034", trousers="#3d4a4c", scarf="#d8ccb0", kit="tag knees", clips=["sit"]),
    mother=dict(sex=F, height=1.65, weight=.55, muscle=.45, skin="#d3a68a", hair="#8a5a33", hair_style="bun", top="#6f8f55", trousers="#4b4338", vest="#d2c8b0", kit="", vest_cut="pad", hood=1, clips=["sit"]),
    lad=dict(sex=M, height=1.70, weight=.3, muscle=.4, skin="#d9b096", hair="#a57a45", hair_style="full", top="#7a4034", trousers="#46545a", kit="shoulderL", cut="split", hood=1, clips=["sit"]),
    cook=dict(sex=F, height=1.64, weight=.75, muscle=.5, skin="#8c5e44", hair="#201a17", hair_style="bun", hat="scarf", hat_colour="#d8ccb0", top="#5d7f92", trousers="#4a4338", apron="#d2c8b0", sleeve=.62, out=.155, kit="tag", clips=["stand"]),
    carrier=dict(sex=M, height=1.80, weight=.5, muscle=.7, skin="#a87859", hair="#2a1f1a", hair_style="short", stubble=1, top="#7a6a4c", trousers="#374543", hat="cap", hat_colour="#5b5240", vest="#3f6a57", vest_cut="work", kit="back shoulderL knees", pouches=(100, -100), clips=["walk", "stand"]),
    sweeper=dict(sex=M, height=1.74, weight=.4, muscle=.5, skin="#c79678", hair="#4a3020", hair_style="full", stubble=1, top="#d8ccb0", trousers="#46646e", hat="beanie", hat_colour="#8d5a48", vest="#4d6a6e", kit="knees foreL", pouches=(110,), clips=["walk", "stand"]),
    girl=dict(sex=F, height=1.72, weight=.4, muscle=.5, skin="#79523d", hair="#191514", hair_style="full", top="#b39c70", trousers="#33413f", coat=.16, scarf="#8d5a48", out=.135, kit="slate shoulderL", pouches=(95,), clips=["talk"]),
    oldman=dict(sex=M, age="old", old=1, height=1.70, weight=.5, muscle=.3, skin="#d2a78d", hair="#dad6cc", hair_style="short", beard=.006, top="#54605c", trousers="#5b5240", coat=.20, hat="cap", hat_colour="#3d4a4c", out=.13, kit="", clips=["talk"]),
    singer=dict(sex=F, height=1.67, weight=.55, muscle=.45, skin="#8f6147", hair="#1c1715", hair_style="long", top="#7c3d33", trousers="#3b4a50", vest="#d8ccb0", thick=.024, coat=.16, belt=False, plaits="L", out=.115, kit="tag", vest_cut="yoke", clips=["talk"]),
    # New ones go below: what they are dealt goes by their place in this list.
    cass=dict(sex=F, age="child", height=1.33, weight=.38, muscle=.45, skin="#d6ab90", hair="#8a5a33", hair_style="long", hat="beanie", hat_colour="#b7a35e", top="#5f7f6a", trousers="#54483a", scarf="#b0765c", boot=.13, thick=.013, fringe=.030, patch="#5d7f92", belt=False, plaits="LR", gaze=(20, 0), clips=["talk", "stand"],
              patches=[("shin_L", (0, -1, 0), .075, .085, "trousers", (0, 0, .0)), ("shin_R", (0, -1, 0), .07, .07, "trousers", (0, 0, -.01))]),
    ames=dict(sex=M, age="old", old=1, height=1.75, weight=.22, muscle=.25, skin="#d3ab94", hair="#c4c1b8", hair_style="short", top="#77797a", trousers="#3f4346", boots="#231f1d", boot=.03, thick=.014, coat=.22, belt=False, tidy=1, stool=.45, clips=["sit"]),
)


def make(name):
    L = dict(FOLK[name], seed=1 + list(FOLK).index(name)); r = np.random.default_rng(L["seed"]); sexed = dict(sex=L["sex"], age=L.get("age", "young"))
    extra = [(n, float(k)) for n, k in zip(("head/head-oval", "head/head-square", "nose/nose-hump-incr", "nose/nose-point-width-incr", "chin/chin-width-incr" if (DATA / "targets/chin/chin-width-incr.target.gz").exists() else "head/head-round"), r.uniform(0, [.8, .5, .6, .6, .5]))]
    p = Person(Body(height=L["height"], weight=L["weight"], muscle=L["muscle"], extra=extra, curl=.18 if L["clips"][0] in ("tend", "sand") else .85, **sexed), L)      # hands that lie on something are flat
    p.dress()
    if L["clips"][0].startswith("sit"): L["rump"] = 0; L["rump"] = L.get("stool", .46 if L["clips"][0] == "sit" else .45) - p.lowest(clips(p.b, L)[L["clips"][0]][1](0.0)) - .012      # clothes and all they rest on the seat, and a little in it
    if "-v" in sys.argv: import collections; k = collections.Counter(); [k.update({q[5]: len(q[1])}) for q in p.parts]; print(k)
    from folk_finish import finish
    from tempfile import TemporaryDirectory
    out = GAME / f"assets/models/town/folk_{name}.glb"
    with TemporaryDirectory() as folder:
        base = Path(folder) / out.name
        write(base, p, L["clips"])
        triangles = finish(base, out, name)
    return f"{name:10s} {triangles:6d} triangles  {out.stat().st_size // 1024:5d} KB"


if __name__ == "__main__":
    for n in [a for a in sys.argv[1:] if a != "-v"] or FOLK: print(make(n))
