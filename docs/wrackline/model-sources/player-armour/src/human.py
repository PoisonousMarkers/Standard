"""A real human body (MakeHuman, CC0) as numbers: vertices in metres, Z up, facing -Y, feet on z = 0, the wearer's left at +x.

    h = human.load(muscle=.7, height=.6)      h.v, h.faces["body"], h.J["upperarm01.L"], h.W
    p = human.Pose(h); p.turn("upperarm01.L", Matrix)...; p.solve(); p.skin()
"""
import gzip
import json
import math
import os

import numpy as np

DATA = os.environ.get("HUMAN_DATA", "/tmp/a/dl/anny/anny/data/mpfb2")


def _obj():
    v, groups, g = [], {}, None
    for l in open(DATA + "/3dobjs/base.obj"):
        t = l.split()
        if not t:
            continue
        if t[0] == "v":
            v.append([float(x) for x in t[1:4]])
        elif t[0] == "g":
            g = groups.setdefault(t[1], [])
        elif t[0] == "f":
            g.append([int(q.split("/")[0]) - 1 for q in t[1:]])
    return np.array(v), groups


def _target(name):
    ix, d = [], []
    for l in gzip.open(f"{DATA}/targets/{name}.target.gz", "rt"):
        if l.strip() and l[0] != "#":
            a = l.split()
            ix.append(int(a[0]))
            d.append([float(x) for x in a[1:4]])
    return np.array(ix, int), np.array(d, float).reshape(-1, 3)


class Human:
    pass


def conv(a):
    return np.stack([a[..., 0], -a[..., 2], a[..., 1]], -1) * .1


def load(muscle=.75, weight=.5, height=1.80, ideal=.6, extra=()):
    """muscle and weight 0..1 (.5 is average), height in metres, extra: [(target, amount)]."""
    v, groups = _obj()

    def add(name, k):
        if k > 1e-4:
            ix, d = _target(name)
            v[ix] += d * k
    for race in ("african", "asian", "caucasian"):
        add(f"macrodetails/{race}-male-young", 1 / 3)
    mus = {"minmuscle": max(0, 1 - 2 * muscle), "averagemuscle": 1 - abs(2 * muscle - 1), "maxmuscle": max(0, 2 * muscle - 1)}
    wei = {"minweight": max(0, 1 - 2 * weight), "averageweight": 1 - abs(2 * weight - 1), "maxweight": max(0, 2 * weight - 1)}
    for m, a in mus.items():
        for w, b in wei.items():
            add(f"macrodetails/universal-male-young-{m}-{w}", a * b)
            add(f"macrodetails/proportions/male-young-{m}-{w}-idealproportions", a * b * ideal)
    for n, k in extra:
        add(n, k)
    h = Human()
    body = sorted({i for f in groups["body"] for i in f})
    s = conv(v)
    lo, hi = s[body].min(0), s[body].max(0)
    k = height / (hi[2] - lo[2])
    s = (s - np.array([0, 0, lo[2]])) * k
    h.v, h.groups, h.k = s, groups, k
    rig = json.load(open(DATA + "/rigs/standard/rig.default.json"))
    rig = rig.get("bones", rig)

    def pos(e):
        if e["strategy"] == "CUBE":
            return s[sorted({i for f in groups[e["cube_name"]] for i in f})].mean(0)
        if e["strategy"] == "VERTEX":
            return s[e["vertex_index"]]
        return s[e["vertex_indices"]].mean(0)
    h.parent = {n: b["parent"] or None for n, b in rig.items()}
    h.J = {n: pos(b["head"]) for n, b in rig.items()}
    h.T = {n: pos(b["tail"]) for n, b in rig.items()}
    h.order = []

    def visit(n):
        h.order.append(n)
        for c in rig:
            if h.parent[c] == n:
                visit(c)
    for n in rig:
        if not h.parent[n]:
            visit(n)
    W = np.zeros((len(s), len(h.order)))
    col = {n: i for i, n in enumerate(h.order)}
    for n, l in json.load(open(DATA + "/rigs/standard/weights.default.json"))["weights"].items():
        for i, w in l:
            if i < len(s):
                W[i, col[n]] = w
    t = W.sum(1, keepdims=True)
    W = np.where(t > 0, W / np.maximum(t, 1e-9), 0)
    W[t[:, 0] == 0, col["root"]] = 1
    h.W, h.col = W, col
    return h


def rot(axis, deg):
    a = np.asarray(axis, float)
    a = a / np.linalg.norm(a)
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    x, y, z = a
    K = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + s * K + (1 - c) * K @ K


def align(a, b):
    """Shortest rotation taking direction a to direction b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    c = np.cross(a, b)
    n = np.linalg.norm(c)
    if n < 1e-9:
        return np.eye(3)
    return rot(c, math.degrees(math.atan2(n, a @ b)))


class Pose:
    """World rotations per bone; children follow their parent unless given their own."""

    def __init__(self, h):
        self.h, self.R, self.local, self.shift = h, {}, {}, np.zeros(3)

    def local_turn(self, n, R):
        """R in world axes of the rest pose, applied at the bone's head, on top of its parent."""
        self.local[n] = R @ self.local.get(n, np.eye(3))

    def solve(self):
        h = self.h
        self.M = {}
        for n in h.order:
            p = h.parent[n]
            Rp, tp = self.M[p] if p else (np.eye(3), self.shift)
            R = Rp @ self.local.get(n, np.eye(3))
            j = Rp @ h.J[n] + tp
            self.M[n] = (R, j - R @ h.J[n])
        return self

    def at(self, n, p):
        R, t = self.M[n]
        return R @ np.asarray(p, float) + t

    def joint(self, n):
        return self.at(n, self.h.J[n])

    def tail(self, n):
        return self.at(n, self.h.T[n])

    def set_world(self, n, Rw):
        """Give bone n this world rotation (relative to rest). Needs its parent solved."""
        p = self.h.parent[n]
        self.local[n] = self.M[p][0].T @ Rw

    def skin(self, v=None, W=None):
        h = self.h
        v = h.v if v is None else v
        W = h.W if W is None else W
        R = np.stack([self.M[n][0] for n in h.order])
        t = np.stack([self.M[n][1] for n in h.order])
        A = np.einsum("vb,bij->vij", W, R)
        return np.einsum("vij,vj->vi", A, v) + W @ t


def ik(p, up, up2, low, low2, hand, target, pole):
    """Two-bone arm or leg: `hand`'s head goes to target, the middle joint leans towards the point `pole`."""
    p.solve()
    h = p.h
    a = p.joint(up)
    l1, l2 = np.linalg.norm(h.J[low] - h.J[up]), np.linalg.norm(h.J[hand] - h.J[low])
    d = target - a
    L = np.linalg.norm(d)
    reach = L / (l1 + l2)
    L = min(L, (l1 + l2) * .999)
    u = d / np.linalg.norm(d)
    x = (l1 ** 2 - l2 ** 2 + L ** 2) / (2 * L)
    y = math.sqrt(max(l1 ** 2 - x ** 2, 0))
    q = pole - a
    q = q - u * (q @ u)
    q = q / np.linalg.norm(q)
    mid = a + u * x + q * y

    def basis(z, side):
        z = z / np.linalg.norm(z)
        s = side - z * (side @ z)
        s = s / np.linalg.norm(s)
        return np.stack([np.cross(s, z), s, z], 1)
    # rest: the elbow points back (+y) and the knee forward (-y); keep that hinge side through the pose
    if "arm" in up:
        u0 = h.J[hand] - h.J[up]
        back = h.J[low] - h.J[up]
        back = back - u0 * (back @ u0) / (u0 @ u0)
    else:
        back = np.array([0, -1.0, 0])
    p.set_world(up, basis(mid - a, q) @ basis(h.J[low] - h.J[up], back).T)
    p.solve()
    side = q
    p.set_world(low, basis(a + u * L - mid, side) @ basis(h.J[hand] - h.J[low], back).T)
    p.solve()
    return mid, reach
