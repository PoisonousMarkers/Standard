"""Armour that is fitted to a real body: every shell is measured from the body it covers, in the body's rest pose, and then
moves with its bone. Metres, Z up, facing -Y, the wearer's left at +x. Built on the kit behind the guns and robots.

    F = Fig(human.load(...)); F.shell("shin.L", ...); mirror(); F.pose(...); F.finish()
"""
import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import human
import kit
import real as R
from real import *  # noqa: F401,F403
from style_c import bellows, bit, hull, led, mirror, pod, screws, slab  # noqa: F401

paint("trim", "#17181A", under="#3A3B3C", rough=.66, wear=.15, dust=.35, streak=.1, grain=.0009, bump=.25, rv=.08)
paint("blue", "#3F6688", under="#3A3B3B", rough=.55, wear=.8, dust=.55, streak=.5, grain=.0012, bump=.03, rv=.12)
paint("olive", "#5E6A55", under="#3A3B3B", rough=.58, wear=.8, dust=.55, streak=.5, grain=.0012, bump=.03, rv=.12)
LIB["slit"] = dict(col="#050607", rough=.38, coat=.15, dust=.10, rv=.05)
paint("darkshell", "#4A4D4E", under="#8A8B88", rough=.52, wear=.45, dust=.5, streak=.45, grain=.0012, bump=.035, rv=.12)
LIB["visor"] = dict(col="#06080B", rough=.07, coat=1.0, dust=.10, rv=.05)
LIB["webbing"] = dict(col="#1C1D1E", rough=.9, dust=.45, grain=.0011, bump=.6, rv=.05)
LIB["led_blue"] = dict(col="#5AB8FF", emit=4)
LIB["glove"] = dict(col="#1A1B1C", rough=.74, dust=.4, grain=.0012, bump=.35, rv=.1)

GROUPS = {
    "torso": ("spine", "pelvis", "clavicle", "breast", "root", "shoulder01"), "neck": ("neck",),
    "upper": ("upperarm",), "fore": ("lowerarm",), "hand": ("wrist", "metacarpal", "finger"), "thigh": ("upperleg",),
    "shin": ("lowerleg",), "foot": ("foot", "toe"),
}


def arr(v):
    return np.array(v, float)


def volume(me):
    bm = bmesh.new()
    bm.from_mesh(me)
    v = bm.calc_volume(signed=True)
    n = sum(1 for e in bm.edges if len(e.link_faces) != 2)
    bm.free()
    return v, n


def _solid(o):
    """Triangles, normals out."""
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bm.calc_volume(signed=True) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bm.to_mesh(o.data)
    bm.free()


def _drop(c):
    for p in S.parts.values():
        if c in p["objs"]:
            p["objs"].remove(c)
    bpy.data.objects.remove(c)


def cut(ob, *cutters, bevel=.003, op="DIFFERENCE"):
    """Boolean cutters out of ob one at a time. A cut that wrecks the piece is tried another way, and reported if it still does."""
    _solid(ob)
    for c in cutters:
        _solid(c)
        v0, _ = volume(ob.data)
        vc, _ = volume(c.data)
        done = False
        for solver in ("MANIFOLD", "EXACT"):
            m = ob.modifiers.new("c", "BOOLEAN")
            m.operation, m.solver, m.object = op, solver, c
            dg = bpy.context.evaluated_depsgraph_get()
            dg.update()
            me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
            ob.modifiers.clear()
            v1, open_ = volume(me)
            fine = v1 > 0 and open_ == 0 and (op != "DIFFERENCE" or v0 - v1 <= vc * 1.02 + 1e-9) and v1 <= v0 * 1.001
            if fine:
                ob.data = me
                done = True
                break
        if not done:
            print("CUT FAILED in", S.current, flush=True)
        _drop(c)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(.6), verts=bm.verts, edges=bm.edges)
    bm.to_mesh(ob.data)
    bm.free()
    for f in ob.data.polygons:
        f.use_smooth = True
    return finish(ob, bevel) if bevel else ob


def stick(objs, o, d, sink=.0008):
    """First point the ray from o along d meets on these pieces, and its outward normal."""
    best = None
    for q in objs:
        t = BVHTree.FromPolygons([v.co for v in q.data.vertices], [tuple(f.vertices) for f in q.data.polygons])
        h = t.ray_cast(Vector(o), Vector(d).normalized())
        if h[0] is not None and (best is None or h[3] < best[2]):
            best = (h[0], h[1] if h[1].dot(Vector(d)) < 0 else -h[1], h[3])
    if best is None:
        raise ValueError(f"nothing there: {o} {d}")
    return best[0] - best[1] * sink, best[1]


def bolts_at(objs, spots, d, r=.0036):
    for o in spots:
        screw(*stick(objs, o, d), r, "anodized")


class Solid:
    """Closed pieces, asked for how deep a point lies inside any of them."""

    def __init__(self, objs):
        self.p = []
        dg = bpy.context.evaluated_depsgraph_get()
        for o in objs:
            me = o.evaluated_get(dg).to_mesh()
            vs = [o.matrix_world @ v.co for v in me.vertices]
            if not vs:
                continue
            fs = [tuple(f.vertices) for f in me.polygons]
            a = np.array(vs)
            n = {}
            for f in fs:
                for x, y in zip(f, f[1:] + f[:1]):
                    n[min(x, y), max(x, y)] = n.get((min(x, y), max(x, y)), 0) + 1
            closed = all(c == 2 for c in n.values())
            self.p.append((a.min(0), a.max(0), BVHTree.FromPolygons(vs, fs), o.name if closed else None))

    def near(self, c, r):
        """Only the pieces within r of point c."""
        n = Solid([])
        c = np.asarray(c, float)
        n.p = [q for q in self.p if np.linalg.norm(np.maximum(np.maximum(np.array(q[0]) - c, c - np.array(q[1])), 0)) < r]
        return n

    def depth(self, q, who=False):
        q = Vector(q)
        best, name = 0.0, None
        for lo, hi, t, n in self.p:
            if any(q[i] < lo[i] or q[i] > hi[i] for i in range(3)):
                continue
            if n is None:
                continue
            odd = 0
            for d in (Vector((.5773, .5771, .5776)), Vector((-.36, .81, .4626)), Vector((.21, -.35, -.9129))):
                hits, o = 0, q.copy()
                while hits < 60:
                    h = t.ray_cast(o, d)
                    if h[0] is None:
                        break
                    hits += 1
                    o = h[0] + d * 2e-6
                odd += hits % 2
                if not odd:
                    break
            if odd >= 2:
                k = t.find_nearest(q)[3]
                if k > best:
                    best, name = k, n
        return (best, name) if who else best

    def dist(self, q, far=.2):
        q, best = Vector(q), far
        for lo, hi, t, n in self.p:
            g = max(max(lo[i] - q[i], q[i] - hi[i], 0) for i in range(3))
            if g < best:
                k = t.find_nearest(q, best)
                if k[0] is not None:
                    best = min(best, k[3])
        return best


class Plate:
    """The outside of a shell as a grid; at(i, j) gives a point on it, its outward normal and the direction up its axis."""

    def __init__(self, g, axis):
        self.g, self.axis = g, axis

    def at(self, i, j, lift=0.0):
        g = self.g
        n, m = g.shape[:2]
        a, b = min(int(i), n - 2), min(int(j), m - 2)
        s, t = i - a, j - b
        p = g[a, b] * (1 - s) * (1 - t) + g[a + 1, b] * s * (1 - t) + g[a, b + 1] * (1 - s) * t + g[a + 1, b + 1] * s * t
        du = (g[a + 1, b] - g[a, b]) * (1 - t) + (g[a + 1, b + 1] - g[a, b + 1]) * t
        dv = (g[a, b + 1] - g[a, b]) * (1 - s) + (g[a + 1, b + 1] - g[a + 1, b]) * s
        k = np.cross(du, dv) * self.sign
        k = k / np.linalg.norm(k)
        up = du - k * (du @ k)
        return Vector(p + k * lift), Vector(k), Vector(up / np.linalg.norm(up))

    def frame(self, i, j, lift=0.0):
        """Matrix with local -Y out of the plate and local Z up it."""
        p, n, u = self.at(i, j, lift)
        x = u.cross(-n) * -1
        x = (-n).cross(u)
        m = Matrix((x, -n, u)).transposed().to_4x4()
        m.translation = p
        return m


def grid_solid(out, inn, material, bevel, seg=2, angle=9):
    n, m = out.shape[:2]
    bm = bmesh.new()
    A = [[bm.verts.new(out[i, j]) for j in range(m)] for i in range(n)]
    B = [[bm.verts.new(inn[i, j]) for j in range(m)] for i in range(n)]
    for i in range(n - 1):
        for j in range(m - 1):
            bm.faces.new((A[i][j], A[i][j + 1], A[i + 1][j + 1], A[i + 1][j]))
            bm.faces.new((B[i][j], B[i + 1][j], B[i + 1][j + 1], B[i][j + 1]))
    for i in range(n - 1):
        for j in (0, m - 1):
            bm.faces.new((A[i][j], A[i + 1][j], B[i + 1][j], B[i][j]))
    for j in range(m - 1):
        for i in (0, n - 1):
            bm.faces.new((A[i][j], B[i][j], B[i][j + 1], A[i][j + 1]))
    ob = kit._finish(bm, material)
    return ob if bevel is None else finish(ob, bevel, seg, angle)


def normals(g, sign):
    n, m = g.shape[:2]
    c = np.zeros((n + 1, m + 1, 3))
    d1, d2 = g[1:, 1:] - g[:-1, :-1], g[:-1, 1:] - g[1:, :-1]
    q = np.cross(d1, d2)
    q /= np.maximum(np.linalg.norm(q, axis=2, keepdims=True), 1e-9)
    c[1:n, 1:m] = q
    c[0], c[n] = c[1], c[n - 1]
    c[:, 0], c[:, m] = c[:, 1], c[:, m - 1]
    v = c[:-1, :-1] + c[1:, :-1] + c[:-1, 1:] + c[1:, 1:]
    return sign * v / np.maximum(np.linalg.norm(v, axis=2, keepdims=True), 1e-9)


class Fig:
    def __init__(self, h, suit=.005):
        self.h, self.suit = h, suit
        self.bone, self.held = {}, {}
        dom = {}
        names = h.order
        body = h.groups["body"]
        ids = arr([i for f in body for i in f]).astype(int)
        self.gv, self.gb = {}, {}
        used = np.unique(ids)
        for g, keys in GROUPS.items():
            for s in (".L", ".R", ""):
                cols = [h.col[n] for n in names if any(n.startswith(k) for k in keys) and (s == "" or n.endswith(s))]
                if not cols:
                    continue
                w = h.W[:, cols].sum(1)
                if s == "" and g not in ("torso", "neck"):
                    continue
                keep = w > .45
                if g == "torso":
                    keep &= abs(h.v[:, 0]) < .168
                fs = [f for f in body if all(keep[i] for i in f)]
                ix = used[keep[used]]
                key = g + s
                self.gv[key] = h.v[ix]
                self.gb[key] = BVHTree.FromPolygons([Vector(p) for p in h.v], fs)
        del dom

    def on(self, name, bone=None):
        """Everything built next belongs to this piece, which moves with the bone."""
        kit.part(name)
        self.bone[name] = bone or name
        return self

    # -------------------------------------------------------------------------------------------- fitted shell
    def shell(self, group, a, b, front, cols, rows, material="shell", th=.007, gap=.010, bevel=.0022, liner="trim", lip=.004, seams=(), cuts=(),
              clear=True, lat=None, box=None, seg=2, fair=False):
        """Shell around the line a-b. cols: (u, v) on a box measured from the body, u to the wearer's left, v to the front.
        rows: (t along a-b, width factor, depth factor[, {column: (du, dv, dt)}]) with extra lengths in metres."""
        a, b = arr(a), arr(b)
        L = np.linalg.norm(b - a)
        z = (b - a) / L
        f = arr(front)
        f = f - z * (f @ z)
        f /= np.linalg.norm(f)
        x = np.cross(f, z) if lat is None else arr(lat)
        if lat is None and x[0] < 0:
            x = -x
        x = x - z * (x @ z)
        x /= np.linalg.norm(x)
        P = np.concatenate([self.gv[g] for g in group.split("+")])
        t = (P - a) @ z / L
        n, m = len(rows), len(cols)
        g = np.zeros((n, m, 3))
        for i, r in enumerate(rows):
            tt, sw, sd = r[:3]
            ex = r[3] if len(r) > 3 else {}
            if box:
                w1, w0, d1, d0 = box(tt)
            else:
                tq, win = min(max(tt, t.min() + .02), t.max() - .02), .022 / L
                while (abs(t - tq) < win).sum() < 8:
                    win *= 1.3
                q = P[abs(t - tq) < win] - a
                px, pf = q @ x, q @ f
                w1, w0, d1, d0 = np.percentile(px, 98), -np.percentile(px, 2), np.percentile(pf, 98), -np.percentile(pf, 2)
            e = self.suit + gap
            cx, cf, hw, hd = (w1 - w0) / 2, (d1 - d0) / 2, (w1 + w0) / 2 + e, (d1 + d0) / 2 + e
            for j, (u, v) in enumerate(cols):
                du, dv, dt = ex.get(j, ex.get("all", (0, 0, 0)))
                g[i, j] = a + z * (tt * L + dt) + x * (cx + u * hw * sw + du) + f * (cf + v * hd * sd + dv)
        c0 = a + z * L * .5
        s = np.cross(g[-1, 0] - g[0, 0], g[0, -1] - g[0, 0])
        mid = g[n // 2, m // 2] - c0
        N = np.cross(g[1:, 1:] - g[:-1, :-1], g[:-1, 1:] - g[1:, :-1])
        cen = (g[1:, 1:] + g[:-1, :-1]) / 2
        ax = a + ((cen - a) @ z)[..., None] * z + x * 0
        sign = 1 if (np.einsum("ijk,ijk->ij", N, cen - ax)).sum() > 0 else -1
        del s, mid
        if clear:
            tb = [self.gb[q] for q in group.split("+")]
            need = self.suit + gap * .5 + th
            for _ in range(26 if fair else 14):
                worst = 0
                nn = normals(g, sign)
                push = np.zeros((n, m))
                for i in range(n - 1):
                    for j in range(m - 1):
                        for s_ in (.0, .25, .5, .75, 1):
                            for t_ in (.0, .25, .5, .75, 1):
                                p = g[i, j] * (1 - s_) * (1 - t_) + g[i + 1, j] * s_ * (1 - t_) + g[i, j + 1] * (1 - s_) * t_ + g[i + 1, j + 1] * s_ * t_
                                for k in tb:
                                    q, nq, _, d = k.find_nearest(Vector(p), .08)
                                    if q is None:
                                        continue
                                    sd = d if (Vector(p) - q).dot(nq) > 0 else -d
                                    miss = need - sd
                                    if miss > .0005:
                                        worst = max(worst, miss)
                                        for (I, J, wt) in ((i, j, (1 - s_) * (1 - t_)), (i + 1, j, s_ * (1 - t_)), (i, j + 1, (1 - s_) * t_), (i + 1, j + 1, s_ * t_)):
                                            push[I, J] = max(push[I, J], miss * min(1, wt * 2))
                if worst < .001:
                    break
                if fair:                        # spread the push over the whole neighbourhood so that the plate stays even
                    q = np.pad(push, 1, mode="edge")
                    big = np.max([q[a_:a_ + n, b_:b_ + m] for a_ in range(3) for b_ in range(3)], 0)
                    q = np.pad(np.maximum(push, .45 * big), 1, mode="edge")
                    push = (q[1:-1, 1:-1] * 2 + q[:-2, 1:-1] + q[2:, 1:-1] + q[1:-1, :-2] + q[1:-1, 2:]) / 6
                g += nn * push[..., None] * .7
        return self._skin(g, z, sign, material, th, bevel, liner, lip, seams, cuts, seg)

    def _skin(self, g, z, sign, material, th, bevel, liner, lip, seams, cuts, seg):
        pl = Plate(g, z)
        pl.sign = -1 if np.cross(g[1, 0] - g[0, 0], g[0, 1] - g[0, 0]) @ normals(g, sign)[0, 0] < 0 else 1
        nn = normals(g, sign)
        ob = grid_solid(g, g - nn * th, material, None)
        cs = list(cuts(pl) if callable(cuts) else cuts)
        for s_ in seams:
            cs.append(self._seam(pl, *s_))
        pl.obj = cut(ob, *cs, bevel=0) if cs else ob
        pl.obj = finish(pl.obj, bevel, seg, 9)
        if liner:
            o2 = g - nn * (th - .0012)
            di = np.zeros_like(o2)
            di[0] += self._dir(o2[0] - o2[1]) * lip
            di[-1] += self._dir(o2[-1] - o2[-2]) * lip
            di[:, 0] += self._dir(o2[:, 0] - o2[:, 1]) * lip
            di[:, -1] += self._dir(o2[:, -1] - o2[:, -2]) * lip
            o2 = o2 + di
            grid_solid(o2, o2 - nn * .0045, liner, .0012, 1)
        return pl

    def sheet(self, rows, material="shell", c=(0, 0, 0), th=.008, bevel=.003, liner="trim", lip=.004, seams=(), cuts=(), seg=2, whole=False, up=(0, 0, 1)):
        """Plate through given points, rows from the bottom up. whole: rows hold the x >= 0 half from the middle out and are
        mirrored. c is a point behind the plate, which tells the outside from the inside."""
        if whole:
            rows = [[(-x, y, q) for x, y, q in reversed(r) if x > 1e-6] + list(r) for r in rows]
        g = np.array(rows, float)
        nn = normals(g, 1)
        sign = 1 if np.einsum("ijk,ijk->", nn, g - np.array(c, float)) > 0 else -1
        return self._skin(g, arr(up), sign, material, th, bevel, liner, lip, seams, cuts, seg)

    @staticmethod
    def _dir(v):
        return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)

    def _seam(self, pl, kind, at, w=.0022, lo=None, hi=None, deep=.03):
        """kind 'i': a gap along row position `at`; 'j': along column position `at`; between lo and hi of the other index."""
        n, m = pl.g.shape[:2]
        lo = -.02 if lo is None else lo
        hi = (m - .98 if kind == "i" else n - .98) if hi is None else hi
        ks = sorted({lo, hi, *[k for k in range(int(math.ceil(lo)), int(hi) + 1)]})
        pts = []
        for k in ks:
            q = min(max(k, 0), (m if kind == "i" else n) - 1)
            p, nn, u = pl.at(at, q) if kind == "i" else pl.at(q, at)
            if k != q:
                p2 = pl.at(at, q + (.05 if k < 0 else -.05))[0] if kind == "i" else pl.at(q + (.05 if k < 0 else -.05), at)[0]
                p = p + (p - p2).normalized() * .01
            pts.append((p, nn, u))
        bm = bmesh.new()
        rings = []
        for k, (p, nn, u) in enumerate(pts):
            d = (pts[min(k + 1, len(pts) - 1)][0] - pts[max(k - 1, 0)][0]).normalized()
            s = nn.cross(d).normalized() * w / 2
            rings.append([bm.verts.new(q) for q in (p + nn * .02 + s, p + nn * .02 - s, p - nn * deep - s, p - nn * deep + s)])
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1])
        for r1, r2 in zip(rings, rings[1:]):
            for i in range(4):
                bm.faces.new((r1[i], r1[(i + 1) % 4], r2[(i + 1) % 4], r2[i]))
        return kit._finish(bm, "shell")

    # -------------------------------------------------------------------------------------------- finishing
    def mirrored(self, names):
        """Copy the left pieces to the right."""
        for n in names:
            src = list(S.parts[n]["objs"])
            r = n[:-2] + ".R"
            b = self.bone[n]
            self.on(r, b[:-2] + ".R" if b.endswith(".L") else b)
            for o in src:
                me = o.data.copy()
                me.transform(Matrix.Diagonal((-1, 1, 1, 1)))
                me.flip_normals()
                q = bpy.data.objects.new("o", me)
                bpy.context.scene.collection.objects.link(q)
                S.parts[r]["objs"].append(q)

    def matrix(self, n, p):
        """Where piece n goes when the body stands in pose p."""
        b = self.bone[n]
        if b is None or isinstance(b, Matrix):
            return b
        if b.startswith("elb"):             # rides on the point of the elbow: half way between the two bones
            s = b[-2:]
            q = Matrix(p.M["upperarm02" + s][0].tolist()).to_quaternion().slerp(Matrix(p.M["lowerarm01" + s][0].tolist()).to_quaternion(), .5)
            Rm = arr(q.to_matrix())
            return _mat(Rm, p.joint("lowerarm01" + s) - Rm @ p.h.J["lowerarm01" + s])
        if b.startswith("pad"):
            s = b[-2:]
            R1, _ = p.M["clavicle" + s]
            R2, _ = p.M["upperarm01" + s]
            q = Matrix(R1.tolist()).to_quaternion().slerp(Matrix(R2.tolist()).to_quaternion(), .5)
            Rm = arr(q.to_matrix())
            return _mat(Rm, p.joint("upperarm01" + s) - Rm @ p.h.J["upperarm01" + s])
        return _mat(*p.M[b])

    def place(self, p):
        """Move every piece with its bone."""
        for n in self.bone:
            M = self.matrix(n, p)
            if M is None:
                continue
            for o in S.parts[n]["objs"]:
                o.matrix_world = M


def _mat(Rm, t):
    M = Matrix(np.asarray(Rm).tolist()).to_4x4()
    M.translation = Vector(np.asarray(t).tolist())
    return M


# ------------------------------------------------------------------------------------------------ details on a plate
def on_plate(pl, i, j, make, lift=0.0, turn=0.0):
    """Build in a flat local space (x right, z up the plate, -y out) and move it onto the plate."""
    before = len(S.parts[S.current]["objs"])
    make()
    M = pl.frame(i, j, lift) @ Matrix.Rotation(math.radians(turn), 4, "Y")
    for o in S.parts[S.current]["objs"][before:]:
        o.data.transform(M)


def hole(pl, i, j, outline, deep=.012, turn=0.0):
    """Cutter with this (x, z) outline, going into the plate at (i, j)."""
    o = kit.prism(outline, deep * 2 + .01, "shell", axis="y", bevel=0)
    o.data.transform(pl.frame(i, j) @ Matrix.Rotation(math.radians(turn), 4, "Y"))
    return o


def rect(w, h, c=.3):
    k = min(w, h) * c
    w, h = w / 2, h / 2
    return [(-w + k, -h), (w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k)]


def bolts_on(pl, spots, r=.0042):
    for i, j in spots:
        p, n, u = pl.at(i, j, -.0008)
        screw(p, n, r, "anodized")


def lamp(pl, i, j, w=.045, h=.007, turn=0.0, m="led_blue"):
    def f():
        prism(rect(w + .008, h + .008), .004, "graphite", axis="y", bevel=.001)
        prism(rect(w, h), .0055, m, axis="y", bevel=.0006)
    on_plate(pl, i, j, f, turn=turn)


def ribbon(pts, w, t, material="webbing", face=None, bevel=.0012):
    """Strap through points; face(point) gives its outward direction."""
    pts = [Vector(p) for p in pts]
    rr = []
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        n = Vector(face(p) if callable(face) else face)
        n = (n - d * n.dot(d)).normalized()
        s = d.cross(n) * w / 2
        rr.append([p - s, p + s, p + s + n * t, p - s + n * t])
    return hull(rr, material, bevel=bevel)


def pouch(M, w=.075, h=.095, d=.034, material="webbing", flap="graphite", lamp_=False):
    """Hard-lidded pouch: local -y is outwards, z up, its back on y = 0."""
    n = len(S.parts[S.current]["objs"])
    ob = kit.prism([(-w / 2, -h / 2 + .010), (-w / 2 + .010, -h / 2), (w / 2 - .010, -h / 2), (w / 2, -h / 2 + .010), (w / 2, h / 2), (-w / 2, h / 2)], d, material, axis="y", at=-d / 2, bevel=0)
    finish(ob, .005, 3, 20)
    prism([(-w / 2 - .002, h * .16), (-w * .22, h * .06), (w * .22, h * .06), (w / 2 + .002, h * .16), (w / 2 + .002, h / 2 + .003), (-w / 2 - .002, h / 2 + .003)], d + .008, flap, axis="y", at=-d / 2 - .001, bevel=.003)
    box((w * .24, .006, h * .16), (0, -d - .006, h * .10), "polymer", bevel=.0015)
    for s in (-1, 1):
        box((.012, .003, h * .9), (s * w * .28, -d - .0006, -h * .06), "webbing", bevel=.0008)
    for o in S.parts[S.current]["objs"][n:]:
        o.data.transform(M)


def facing(o, out, up=(0, 0, 1)):
    """Matrix at o with local -y along `out` and z near `up`."""
    y = -Vector(out).normalized()
    z = Vector(up)
    z = (z - y * z.dot(y)).normalized()
    m = Matrix((y.cross(z), y, z)).transposed().to_4x4()
    m.translation = Vector(o)
    return m


def louvre(pl, i, j, w, h, n=4, turn=0.0):
    def f():
        prism(rect(w, h, .15), .003, "polymer", axis="y", bevel=.0006)
        for k in range(n):
            z = -h / 2 + (k + .5) * h / n
            box((w * .92, .0035, h / n * .45), (0, -.0022, z), "graphite", rot=(35, 0, 0), bevel=.0006)
    on_plate(pl, i, j, f, lift=-.0045, turn=turn)


def label(pl, i, j, s, size=.009, turn=0.0, m="mark"):
    on_plate(pl, i, j, lambda: stencil(s, (0, -.0002, 0), size, m), turn=turn)


def slots(pl, i, j, n=4, w=.007, h=.034, pitch=.016, turn=0.0, lean=0.0):
    """Cutters for a row of round-ended slots."""
    out = []
    for k in range(n):
        x = (k - (n - 1) / 2) * pitch
        o = []
        for q in range(9):
            a = math.pi * q / 8
            o.append((x + w / 2 * math.cos(a) + lean * h / 2, h / 2 - w / 2 + w / 2 * math.sin(a)))
        for q in range(9):
            a = math.pi + math.pi * q / 8
            o.append((x + w / 2 * math.cos(a) - lean * h / 2, -h / 2 + w / 2 + w / 2 * math.sin(a)))
        out.append(hole(pl, i, j, o, .014, turn))
    return out


class Hatch:
    """A cover let into a plate: cutter() makes the opening, fill() the cover with a gap round it and its two bolts."""

    def __init__(self, i, j, w, h, m="shell", turn=0.0, c=.18, bolts=True, slits=0, sink=.0008):
        self.a = (i, j, w, h, m, turn, c, bolts, slits, sink)

    def cutter(self, pl):
        i, j, w, h, m, turn, c, *_ = self.a
        return hole(pl, i, j, rect(w, h, c), .014, turn)

    def fill(self, pl):
        i, j, w, h, m, turn, c, bolts, slits, sink = self.a

        def f():
            o = kit.prism(rect(w - .0034, h - .0034, c), .006, m, axis="y", at=.003, bevel=0)
            if slits:
                o = cut(o, *[bit((w * .62, .02, .0030), (0, 0, (k - (slits - 1) / 2) * .0085)) for k in range(slits)], bevel=0)
            finish(o, .0012, 2, 12)
            if bolts:
                for s in (-1, 1):
                    q = (0, s * (h / 2 - .011)) if h > w else (s * (w / 2 - .011), 0)
                    screw((q[0], -.0002, q[1]), (0, -1, 0), .0030, "anodized")
        on_plate(pl, i, j, f, lift=-sink, turn=turn)


def paint_on(pl, i0, i1, j0, j1, m="blue", lift=.0005):
    """A painted field: a skin half a millimetre thick over part of a plate, breaking where the plate breaks."""
    n, k = pl.g.shape[:2]
    a = sorted({i0, i1, *[q for q in range(n) if i0 < q < i1]})
    b = sorted({j0, j1, *[q for q in range(k) if j0 < q < j1]})
    g = np.array([[pl.at(i, j, lift)[0] for j in b] for i in a])
    nn = np.array([[pl.at(i, j)[1] for j in b] for i in a])
    ob = grid_solid(g, g - nn * .0015, m, None)
    for f in ob.data.polygons:
        f.use_smooth = False
    return ob
