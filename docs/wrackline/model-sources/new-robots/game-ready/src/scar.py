"""Torn mounts: what the game shows once a piece is off. Small meshes in plain colours, so the damage file needs no pictures.
g_<robot>.py: SCARS = [(piece, joint, middle, outward direction, half width, half height, seed)], in the kit's space. The
width lies level, the height upright (or towards the front on a flat top)."""
import math
import random

import numpy as np
from mathutils import Matrix, Vector

MATERIALS = {
    "Torn shell": dict(doubleSided=True, pbrMetallicRoughness=dict(baseColorFactor=[.105, .098, .086, 1], metallicFactor=.1, roughnessFactor=.8)),
    "Bare metal": dict(doubleSided=True, pbrMetallicRoughness=dict(baseColorFactor=[.23, .225, .215, 1], metallicFactor=.85, roughnessFactor=.45)),
    "Soot": dict(doubleSided=True, pbrMetallicRoughness=dict(baseColorFactor=[.012, .011, .010, 1], metallicFactor=0, roughnessFactor=.95)),
    "Cable": dict(doubleSided=True, pbrMetallicRoughness=dict(baseColorFactor=[.014, .014, .015, 1], metallicFactor=0, roughnessFactor=.6)),
    "Copper": dict(pbrMetallicRoughness=dict(baseColorFactor=[.45, .20, .10, 1], metallicFactor=1, roughnessFactor=.4)),
}


class Mesh:
    def __init__(self):
        self.t = {}

    def tri(self, m, *p):
        self.t.setdefault(m, []).append([tuple(q) for q in p])

    def quad(self, m, a, b, c, d):
        self.tri(m, a, b, c)
        self.tri(m, a, c, d)

    def slab(self, m, rows, t, edge="Bare metal"):
        """A strip through rows of (left, right, normal), t thick, with bright broken edges."""
        top = [(a + n * t / 2, b + n * t / 2) for a, b, n in rows]
        low = [(a - n * t / 2, b - n * t / 2) for a, b, n in rows]
        for i in range(len(rows) - 1):
            self.quad(m, top[i][0], top[i][1], top[i + 1][1], top[i + 1][0])
            self.quad(m, low[i][1], low[i][0], low[i + 1][0], low[i + 1][1])
            for s in (0, 1):
                q = (top[i][s], low[i][s], low[i + 1][s], top[i + 1][s])
                self.quad(edge, *(q if s else q[::-1]))
        self.quad(edge, top[-1][0], top[-1][1], low[-1][1], low[-1][0])

    def tube(self, m, pts, r, k=4, end=None):
        rings = []
        for i, p in enumerate(pts):
            d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
            x = d.orthogonal().normalized()
            y = d.cross(x)
            rings.append([p + (x * math.cos(2 * math.pi * j / k) + y * math.sin(2 * math.pi * j / k)) * r for j in range(k)])
        for a, b in zip(rings, rings[1:]):
            for j in range(k):
                self.quad(m, a[j], a[(j + 1) % k], b[(j + 1) % k], b[j])
        for j in range(1, k - 1):
            self.tri(end or m, rings[-1][0], rings[-1][j], rings[-1][j + 1])


def tear(piece, joint, c, d, w, h, seed):
    r = random.Random(seed)
    c, d = Vector(c), Vector(d).normalized()
    up = Vector((0, 0, 1)) if abs(d.z) < .8 else Vector((0, -1, 0))
    x = up.cross(d).normalized()
    y = d.cross(x).normalized()
    s = min(w, h)
    m = Mesh()
    # a burnt recess, rather than a flat end
    n = 14
    rim = [c + x * math.cos(2 * math.pi * i / n) * w * r.uniform(.84, .97) + y * math.sin(2 * math.pi * i / n) * h * r.uniform(.84, .97) + d * s * .03 for i in range(n)]
    pit = c - d * s * .06
    for i in range(n):
        m.tri("Soot", pit, rim[i], rim[(i + 1) % n])
    # the skin round it, torn into tongues that curl outwards
    k = r.randint(8, 10)
    for i in range(k):
        if r.random() < .14:
            continue
        a0, a1 = 2 * math.pi * (i + r.uniform(.0, .10)) / k, 2 * math.pi * (i + r.uniform(.86, 1.)) / k
        at = lambda a, q: c + x * math.cos(a) * w * q + y * math.sin(a) * h * q  # noqa: E731
        am = (a0 + a1) / 2
        o = (x * math.cos(am) * w + y * math.sin(am) * h).normalized()
        L, bend, tw = s * r.uniform(.22, .75), r.uniform(-.25, 1.15), r.uniform(-.25, .25)
        rows = []
        for j in range(4):
            t = j / 3
            f = (d * math.sin(math.pi / 2 - bend * t) + o * math.cos(math.pi / 2 - bend * t))
            q = 1 - t * r.uniform(.35, .75)
            mid = (at(a0, .98) + at(a1, .98)) / 2 + f * L * t + x * tw * L * t
            half = (at(a1, .98) - at(a0, .98)) / 2 * max(.12, q)
            nn = f.cross(half).normalized()
            rows.append((mid - half - d * (.012 if j == 0 else 0), mid + half - d * (.012 if j == 0 else 0), nn if nn.dot(o) > 0 else nn))
        m.slab("Torn shell", rows, max(.003, s * .045))
    # what carried the piece: a broken strut or two
    for i in range(2):
        o = x * r.uniform(-.45, .45) * w + y * r.uniform(-.35, .35) * h
        L = s * r.uniform(.45, .9)
        f = (d + x * r.uniform(-.25, .25) + y * r.uniform(-.25, .25)).normalized()
        g = f.orthogonal().normalized() * s * r.uniform(.10, .17)
        nn = f.cross(g).normalized()
        p = c + o - d * s * .05
        m.slab("Bare metal", [(p - g, p + g, nn), (p + f * L * .6 - g * .95, p + f * L * .6 + g * .95, nn), (p + f * L + nn * s * r.uniform(-.2, .2) - g * .9, p + f * L * r.uniform(.8, 1.) + g * .5, nn)], s * .09)
    # cables, hanging
    for i in range(r.randint(4, 6)):
        p = c + x * r.uniform(-.5, .5) * w + y * r.uniform(-.5, .4) * h
        L, rr = s * r.uniform(1.0, 2.4), max(.0035, s * r.uniform(.045, .075))
        side = x * r.uniform(-.5, .5)
        pts = [p - d * s * .05]
        for t in (.25, .5, .75, 1.):
            pts.append(p + (d * (1 - .45 * t) + side * t) * L * t + Vector((0, 0, -1)) * L * .62 * t * t)
        m.tube("Cable", pts, rr)
        e = (pts[-1] - pts[-2]).normalized()
        m.tube("Copper", [pts[-1], pts[-1] + e * rr * 5], rr * .55, 3)
    out = []
    for mat, tris in m.t.items():
        p = np.array(tris, np.float32)
        nrm = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
        ln = np.linalg.norm(nrm, axis=1, keepdims=True)
        p, nrm = p[ln[:, 0] > 1e-10], (nrm / np.maximum(ln, 1e-12))[ln[:, 0] > 1e-10]
        out.append(("scar_" + piece, joint, p, np.repeat(nrm[:, None], 3, 1), np.zeros((len(p), 3, 2), np.float32), mat))
    return out
