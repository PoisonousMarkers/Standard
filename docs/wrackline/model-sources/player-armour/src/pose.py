"""How a figure stands and holds its gun. Everything is solved from contact: butt to shoulder, palm to grip, fingers to metal."""
import math

import numpy as np
from mathutils import Matrix, Vector

import human
from armour import Solid, _mat, S
from field import Field
from human import rot
from wearer import Hand, close, palm_depth, reach, unit

# gun: butt centre (y, z), grip point (y, z), where the front palm goes along the barrel, how far across it lies
GUNS = {
    "halyard": dict(butt=(.590, .035), front=-.15), "gaff": dict(butt=(.536, .004), front=-.17), "bollard": dict(butt=(.465, .0), front=-.360),
    "donkey": dict(butt=(.60, .01), front=-.20), "longshore": dict(butt=(.60, .01), front=-.20), "keelson": dict(butt=(.60, .01), front=-.2),
    "sprat": dict(butt=(.130, .03), front=-.10), "windlass": dict(butt=(.5, 0), front=-.3), "scupper": dict(butt=(.5, 0), front=-.3),
}


THUMB = [(a, b) for b in (0, -30, 30, -60, 60) for a in (0, -20, 20, -40, 40, -60)]


def gun_matrix(aim, up, anchor_gun, anchor_world):
    a, u = unit(aim), np.asarray(up, float)
    y = -a
    z = unit(u - y * (u @ y))
    x = np.cross(y, z)
    Rm = np.stack([x, y, z], 1)
    return _mat(Rm, np.asarray(anchor_world) - Rm @ np.asarray(anchor_gun, float))


def body(F, lean=3, twist=0, bend=0, head=(0, 0, 0), feet=((.17, -.06, 8), (-.17, .10, -14)), drop=.012, sway=0.0, clav=(0, 0)):
    """lean forward, twist to the wearer's left, side bend, all in degrees; feet: (x, y, turn out) for left and right."""
    h = F.h
    p = human.Pose(h)
    p.shift = np.array([sway, 0, -drop])
    for b, k in (("spine04", .3), ("spine03", .3), ("spine02", .4)):
        p.local_turn(b, rot((0, 0, 1), twist * k) @ rot((1, 0, 0), lean * k) @ rot((0, 1, 0), bend * k))
    yaw, nod, tilt = head
    for b, k in (("neck01", .3), ("neck02", .3), ("head", .4)):
        p.local_turn(b, rot((0, 0, 1), yaw * k) @ rot((1, 0, 0), nod * k) @ rot((0, 1, 0), tilt * k))
    for s, sg, c in ((".L", 1, clav[0]), (".R", -1, clav[1])):
        if c:
            p.local_turn("clavicle" + s, rot((0, -sg, 0), c))
    p.solve()
    for s, (x, y, turn) in ((".L", feet[0]), (".R", feet[1])):
        a = h.J["foot" + s]
        sg = 1 if s == ".L" else -1
        T = np.array([x, y, a[2]])
        hip = p.joint("upperleg01" + s)
        out = rot((0, 0, 1), turn) @ np.array([0, -1.0, 0])
        human.ik(p, "upperleg01" + s, "upperleg02" + s, "lowerleg01" + s, "lowerleg02" + s, "foot" + s, T, (hip + T) / 2 + out * 2 + np.array([sg * .02, 0, 0]))
        p.set_world("foot" + s, rot((0, 0, 1), turn))
        p.solve()
    return p


def settle(p, hand, B, start, n, solid, pole, sel=None, far=.10, tol=.0008):
    """Slide the open hand along -n towards the gun from `far` away until the palm touches."""
    sel = hand.palm if sel is None else sel
    hi = far
    for st in (.004, .001, .00025):
        while hi > -.05:
            reach(p, hand, B, start - n * (hi - st), pole)
            if palm_depth(p, hand, solid, sel) > tol:
                break
            hi -= st
    info = reach(p, hand, B, start - n * hi, pole)
    info["off"] = round(hi, 4)
    info["center"] = start - n * hi
    return info


def frame(f, n):
    f = unit(f)
    n = unit(np.asarray(n) - f * (np.asarray(n) @ f))
    return f, n


def _score(r):
    return sum(60 if isinstance(v, str) else sum(min(x, 30) for x in v[1]) for v in r.values())


def grip_right(F, p, G, solid, y=.153, pole=None, slope=.23, zs=(-.084, -.091, -.098), rolls=(12, 22, 32, 44), dys=(-.014, 0, .014), index="frame"):
    """Firing hand round the pistol grip: web behind the backstrap, thumb over to the left side, three fingers round the front,
    first finger straight along the frame above the trigger guard."""
    H = Hand(F.h, ".R")
    Rg = np.array(G.to_3x3())
    pole = p.joint("upperarm01.R") + np.array([-.45, .35, -.55]) if pole is None else pole
    best = None
    y0 = y - .153

    def thumb_wish(c):
        return max(0, .024 - c[2][0]) * 2.5 + max(0, .012 - c[1][0]) * 1.5 + abs(c[2][1] - (y0 + .128)) * .35 + abs(c[2][2] + .068) * .35

    def finger_wish(c):          # round the front, not balled up against the side
        front = y0 + .106 - (c[2][2] + .09) * .2
        return max(0, c[2][1] - front) * 1.2 + max(0, -.010 - c[2][0]) * .6 + max(0, c[1][1] - front - .012) * .5

    def index_wish(c):
        return abs(c[2][2] + .020) * .8 + abs(c[1][2] + .026) * .6 + max(0, c[2][1] - c[0][1] + .045) * 1.0 + max(0, c[2][0] + .020) * 2

    def tryit(z, roll, dy, fine=False):
        for b in list(p.local):
            if b.startswith("finger") and b.endswith(".R"):
                del p.local[b]
        g = unit([0, slope, -1])
        f = unit([0, -1, -slope])
        f = rot(g, roll) @ f if (rot(g, roll) @ f)[0] < 0 else rot(g, -roll) @ f
        n = np.cross(g, f)
        n = n if n[0] > 0 else -n
        B = np.stack([Rg @ f, Rg @ n, Rg @ g], 1)
        c = np.array(G @ Vector((0, y + dy + (z + .087) * -slope, z)))
        info = settle(p, H, B, c, B[:, 1], solid, pole)
        r = close(p, H, solid, (3, 4, 5), step=6 if fine else 14, bias=(.6, finger_wish))
        fw = sum(WISH(p, H, G, finger_wish, i) for i in (3, 4, 5))
        t = close(p, H, solid, (1,), limits=(65, 60), low=(-45, -5), spread={1: THUMB if fine else THUMB[::2]}, bias=(1.1, thumb_wish), **({} if fine else dict(step=18)))
        r.update(t)
        return info, r, B, WISH(p, H, G, thumb_wish) + fw * .6
    for z in zs:
        for roll in rolls:
            for dy in dys:
                info, r, _, w = tryit(z, roll, dy)
                sc = _score({k: v for k, v in r.items() if k != 1}) + w * 2500 + max(0, info["bend"] - 45) * .3 + (z - zs[0]) * -300
                if best is None or sc < best[0]:
                    best = (sc, z, roll, dy)
    info, r, B, w = tryit(*best[1:], fine=True)
    if index == "frame":
        r.update(close(p, H, solid, (2,), limits=(45, 30), low=(-15, -4), spread={2: [(a, 0) for a in (0, 8, 16, 24, -8, -16, -24)]}, bias=(.5, index_wish)))
    else:
        r.update(close(p, H, solid, (2,)))
    F.held[".R"] = (H, B, info.pop("center"), pole)
    return dict(info, z=best[1], roll=best[2], dy=best[3], wish=round(w, 4)), r


def WISH(p, H, G, f, i=1):
    v = p.skin(H.rest, H.W)
    M = np.array(G)
    return f([(v[H.seg[i, j]].mean(0) - M[:3, 3]) @ M[:3, :3] for j in (1, 2, 3)])


def grasp(F, p, G, solid, side, holds, pole=None, far=.12, quick=False, thumb=None):
    """Close a hand on a part of the gun. holds: (centre, fingers' direction, palm's direction) in the gun's own axes to choose from."""
    H = Hand(F.h, side)
    Rg = np.array(G.to_3x3())
    sg = 1 if side == ".L" else -1
    pole = p.joint("upperarm01" + side) + (np.array([sg * .35, .30, -.7]) if pole is None else np.asarray(pole, float))
    best = None

    def tryit(c, f, n, fine=False):
        for b in list(p.local):
            if b.startswith("finger") and b.endswith(side):
                del p.local[b]
        f, n = frame(np.asarray(f, float), n)
        k = np.cross(f, n)
        B = np.stack([Rg @ f, Rg @ n, Rg @ k], 1)
        if np.linalg.det(B) * np.linalg.det(H.B) < 0:
            B[:, 2] *= -1
        info = settle(p, H, B, np.array(G @ Vector(c)), B[:, 1], solid, pole, far=far)
        r = close(p, H, solid, (2, 3, 4, 5), step=6 if fine else 14)
        return info, r, B
    for h in holds[:1] if quick else holds:
        info, r, _ = tryit(*h)
        sc = _score(r) + sum(max(0, 70 - sum(v[0])) * .35 for v in r.values() if not isinstance(v, str)) + max(0, info["reach"] - .985) * 4000 + max(0, info["bend"] - 40) * .8 + (200 if info["off"] < -.045 or info["off"] > far - .005 else 0)
        if best is None or sc < best[0]:
            best = (sc, h)
    info, r, B = tryit(*best[1], fine=True)
    r.update(close(p, H, solid, (1,), limits=(60, 60), low=(-45, -5), spread={1: thumb or THUMB}))
    F.held[side] = (H, B, info["center"], pole)
    return dict({k: v for k, v in info.items() if k != "center"}, hold=[np.round(q, 2).tolist() for q in best[1]]), r


def under(y, side=".L", z=-.02):
    """Palm under the fore-end, fingers up the far side."""
    s = 1 if side == ".L" else -1
    out = []
    for a in ((.80, .60), (.55, .83), (.95, .3)):
        for x in (.012, .0, .024):
            for roll in (0, -18, 18):
                f, n = frame([-s * a[0], -a[1], 0], (0, 0, 1))
                q = rot(np.cross(f, n), roll)
                out.append(((s * x, y, z), q @ f, q @ n))
    return out


def post(y, z, slope=0.0, side=".L"):
    """Round an upright front grip, palm behind and outside."""
    s = 1 if side == ".L" else -1
    out = []
    g = unit([0, slope, -1])
    for roll in (28, 15, 40):
        for dz in (0, -.008, .008):
            f = rot(g, roll * (1 if (rot(g, 10) @ np.array([0, -1.0, 0]))[0] * s > 0 else -1)) @ unit([0, -1, -slope])
            n = np.cross(g, f)
            n = n if n[0] * s < 0 else -n
            out.append(((0, y, z + dz), f, n))
    return out


def bar(c, side=".L"):
    """Over a carrying handle that runs along the barrel: fingers hook down and under it."""
    s = 1 if side == ".L" else -1
    out = []
    for a in (15, 0, 30, 45, -12):
        t = math.radians(a)
        for y in (0, .015, -.015):
            out.append(((c[0], c[1] + y, c[2]), (-s * math.cos(t), -.15, -math.sin(t)), (-s * math.sin(t), 0, math.cos(t) * -1 if False else -math.cos(t))))
    return out


def staff(y, side=".R"):
    """Round an upright barrel from outside, as on a staff: fingers forward or a little down."""
    s = 1 if side == ".L" else -1
    out = []
    for a in ((1, 0), (.92, -.38), (.80, -.60), (.96, .26)):
        for x in (-.004, .010, .022):
            for roll in (0, 16, -16):
                f, n = frame([-s * a[0], -a[1], 0], (0, 0, 1))
                q = rot(np.cross(f, n), roll)
                out.append(((s * x, y, -.02), q @ f, q @ n))
    return out


def beside(G, ys, side=".R", z=.052, dips=(35, 55, 15, 72), yaws=(0, 22, -22, 44)):
    """An arm hanging down takes the upright barrel from outside: palm to the body, fingers forward and down."""
    s = 1 if side == ".L" else -1
    Rg = np.array(G.to_3x3())
    out = []
    for y in ys:
        for yaw in yaws:
            n = rot((0, 0, 1), s * yaw) @ np.array([-s, 0, 0])
            for dip in dips:
                h = np.cross(n, (0, 0, 1))
                h = h if h[1] < 0 else -h
                f = h * math.cos(math.radians(dip)) - np.array([0, 0, math.sin(math.radians(dip))])
                out.append(((0, y, z), Rg.T @ f, Rg.T @ n))
    return out


def place_gun(G):
    for o in S.parts["gun"]["objs"]:
        o.matrix_world = G
    FIELD.M = np.array(G)
    return FIELD


FIELD = None
FIT_START = 0


def load_gun(name, build):
    global FIELD
    objs = build(name)
    FIELD = Field(objs, cache=f"/tmp/a/out/{name}.field.npz")
    return FIELD


def clear_arms(F, p, torso, plates, sides=(".R", ".L")):
    """Swing each elbow about the shoulder-wrist line to where the arm and its armour clear the gun and the body best."""
    h, out = F.h, {}
    for s in sides:
        H, B, cen, pole = F.held[s]
        a = p.joint("upperarm01" + s)
        cols = [h.col[c] for c in h.order if c.endswith(s) and c.startswith(("upperarm", "lowerarm"))]
        ids = np.array([i for i in np.unique([i for f in h.groups["body"] for i in f]) if h.W[i, cols].sum() > .9])
        inner = np.array([i for i in ids if np.linalg.norm(h.v[i] - h.J["upperarm01" + s]) > .13])
        mine = [n for n in plates if n.endswith(s) and n.startswith(("uarm", "elbow", "fore", "cuff", "astrut", "fstrut", "pad"))]
        best = None
        w = p.joint("wrist" + s)
        ax = unit(w - a)
        for ang in range(-136, 137, 8):
            reach(p, H, B, cen, a + rot(ax, ang) @ (np.asarray(pole) - a))
            F.place(p)
            v = p.skin(h.v[inner], h.W[inner])
            pl = [verts_of(n) for n in mine]
            far = [q[np.linalg.norm(q - a, axis=1) > .15] for q in pl]
            g = max([0, -FIELD.signed(v).min() + .004] + [-FIELD.signed(q).min() for q in pl])
            t = max([0, -torso.signed(v).min() + .004] + [-torso.signed(q).min() for q in far if len(q)])
            c = max(0, g - .0005) * 1000 * 3 + max(0, t - .0005) * 1000 * 2 + abs(ang) * .02
            if best is None or c < best[0]:
                best = (c, ang, g, t)
        reach(p, H, B, cen, a + rot(ax, best[1]) @ (np.asarray(pole) - a))
        F.place(p)
        out[s] = f"swing {best[1]} gun {best[2] * 1000:.1f} body {best[3] * 1000:.1f} mm"
    return out


def fit_gun(F, p, G0, make, x0, steps, torso, tv, plates, free=False, rounds=3, log=True):
    """Shift and tilt the gun a little, both hands going with it, until neither arm nor the body meets it.
    make(x) gives the gun's matrix for a set of small changes x."""
    h = F.h
    G0 = np.array(G0)
    held0 = dict(F.held)
    sides = (".R",) if free else (".R", ".L")
    data = {}
    for s in sides:
        cols = [h.col[c] for c in h.order if c.endswith(s) and c.startswith(("upperarm", "lowerarm"))]
        ids = np.array([i for i in np.unique([i for f in h.groups["body"] for i in f]) if h.W[i, cols].sum() > .9])
        ids = np.array([i for i in ids if np.linalg.norm(h.v[i] - h.J["upperarm01" + s]) > .13])[::2]
        mine = [n for n in plates if n.endswith(s) and n.startswith(("uarm", "elbow", "fore", "cuff", "astrut", "fstrut", "pad"))]
        data[s] = (ids, mine)
    # armour points in their bones' frames, so nothing has to be moved in the scene
    F.place(p)
    loc = {}
    for s in sides:
        for n in data[s][1]:
            v = np.concatenate([_raw(o) for o in S.parts[n]["objs"]])[::3]
            loc[n] = v
    swing = {s: 0 for s in sides}

    def put(G):
        D = G @ np.linalg.inv(G0)
        for s in sides:
            H, B, cen, pole = held0[s]
            F.held[s] = (H, D[:3, :3] @ B, D[:3, :3] @ np.asarray(cen) + D[:3, 3], pole)

    def cost(x, wide=False):
        G = np.array(make(x))
        FIELD.M = G
        put(G)
        c = 0
        det = []
        q = -FIELD.signed(tv).min()
        c += max(0, q + .001) * 1000 * 6
        det.append(round(q * 1000, 1))
        for s in sides:
            H, B, cen, pole = F.held[s]
            a = p.joint("upperarm01" + s)
            i = reach(p, H, B, cen, pole)
            ax = unit(p.joint("wrist" + s) - a)
            ids, mine = data[s]
            best = None
            for ang in (range(-136, 137, 16) if wide else [swing[s] + d for d in (-16, -8, 0, 8, 16)]):
                if abs(ang) > 140:
                    continue
                i = reach(p, H, B, cen, a + rot(ax, ang) @ (np.asarray(pole) - a))
                v = p.skin(h.v[ids], h.W[ids])
                g = -FIELD.signed(v).min() + .012
                for n in mine:
                    M = np.array(F.matrix(n, p))
                    g = max(g, -FIELD.signed(loc[n] @ M[:3, :3].T + M[:3, 3]).min() + .002)
                t = -torso.signed(v[np.linalg.norm(v - a, axis=1) > .17]).min() + .004
                k = max(0, g) * 1000 * 3 + max(0, t) * 1000 * 1.5 + abs(ang) * .03 + max(0, i["bend"] - 45) * .8 + max(0, i["reach"] - .985) * 2000
                if best is None or k < best[0]:
                    best = (k, ang, round(g * 1000, 1), round(t * 1000, 1), i["bend"], round(float(i["reach"]), 3))
            c += best[0]
            det.append(best[1:])
        c += sum(abs(a) / st for a, st in zip(x, steps)) * .25
        return c, det
    x = list(x0)
    c, det = cost(x, True)
    c0 = max(d[4] for d in det[1:])
    if c > 8 and not free:                 # far from a solution: look round first
        for dx in (0, -.06, .06):
            for dy in (0, -.08):
                for dz in (0, .07, .14):
                    y = [x0[0] + dx, x0[1] + dy, x0[2] + dz, *x0[3:]]
                    cy, dy_ = cost(y, True)
                    if cy < c:
                        x, c, det = y, cy, dy_
    for s, d in zip(sides, det[1:]):
        swing[s] = d[0]
    global FIT_START
    FIT_START = c0
    if log:
        print("fit start", round(c, 1), det, flush=True)
    st = list(steps)
    for r in range(rounds):
        for sweep in range(5):
            moved = False
            for k in range(len(x)):
                for sg in (1, -1):
                    while True:
                        y = list(x)
                        y[k] += sg * st[k]
                        cy, dy = cost(y)
                        if cy < c - .05:
                            x, c, det, moved = y, cy, dy, True
                            for s, d in zip(sides, det[1:]):
                                swing[s] = d[0]
                        else:
                            break
            c2, d2 = cost(x, True)
            if c2 < c - .05:
                c, det, moved = c2, d2, True
                for s, d in zip(sides, det[1:]):
                    swing[s] = d[0]
            if not moved:
                break
        st = [a / 2 for a in st]
    G = np.array(make(x))
    FIELD.M = G
    put(G)
    for o in S.parts["gun"]["objs"]:
        o.matrix_world = Matrix(G.tolist())
    if log:
        print("fit end", round(c, 1), det, np.round(x, 3).tolist(), flush=True)
    return Matrix(G.tolist())


def _raw(o):
    v = np.empty(len(o.data.vertices) * 3)
    o.data.vertices.foreach_get("co", v)
    return v.reshape(-1, 3)


def verts_of(n):
    out = []
    for o in S.parts[n]["objs"]:
        v = np.empty(len(o.data.vertices) * 3)
        o.data.vertices.foreach_get("co", v)
        M = np.array(o.matrix_basis)
        out.append(v.reshape(-1, 3) @ M[:3, :3].T + M[:3, 3])
    return np.concatenate(out)
