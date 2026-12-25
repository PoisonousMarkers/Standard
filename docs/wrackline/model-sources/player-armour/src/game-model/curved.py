"""Curved armour: the same measured control points as armour.py, but carried by a spline surface, with rounded outlines,
rolled rims, raised fields and creases that are part of the surface. Row and column positions (i, j) mean the same as on a flat plate."""
import helmets as HM
import kit
from armour import *  # noqa: F401,F403
from armour import Fig, Plate, _solid, cut, volume  # noqa: F401
from scipy.interpolate import CubicSpline, RectBivariateSpline

EXT = .018


def smooth(x):
    x = np.clip(x, 0, 1)
    return x * x * x * (x * (6 * x - 15) + 10)


def ramp(x, k=.18):
    """Straight slope with just its two corners eased: reads as a cut chamfer, not as a dent."""
    x = np.clip(x, 0, 1)
    m = 1 / (1 - k)
    return np.where(x < k, m * x * x / 2 / k, np.where(x > 1 - k, 1 - m * (1 - x) ** 2 / 2 / k, m * (x - k / 2)))


def arc(a0, a1, n=9, e=2.3):
    """Column places on a rounded box between two angles; 0 is the front, + the wearer's left."""
    out = []
    for a in np.radians(np.linspace(a0, a1, n)):
        s, c = math.sin(a), math.cos(a)
        out.append((math.copysign(abs(s) ** (2 / e), s), math.copysign(abs(c) ** (2 / e), c)))
    return out


# ---------------------------------------------------------------- shapes in the surface: f(P) -> height in metres; P has s, t, h, d, a, b, H, W
def step(d0, up, wid=.004):
    """A field raised (or sunk) inside a border d0 wide."""
    return lambda P: up * ramp((P.d - d0) / wid)


def crease(where, up, half, tip=.004):
    """A long ridge along the plate at the cross position where(a) (0..1), rising `up` over `half` metres each side, with a round tip."""
    def f(P):
        x = (P.t - where(P.a) * P.W)
        r = np.sqrt(x * x + tip * tip) - tip
        return up * np.clip(1 - r / half, 0, 1) ** 1.25
    return f


def field(edge, up, wid=.004):
    """Raised where edge(P) > 0 (metres), with a step wid wide."""
    return lambda P: up * ramp(edge(P) / wid + .5)


def capsule(a, b, hh, hw, up, wid=.004, r=None, turn=0.0):
    """Raised (or sunk) rounded rectangle centred at a, b (0..1), half sizes in metres."""
    k, c, s = r or min(hh, hw), math.cos(math.radians(turn)), math.sin(math.radians(turn))

    def f(P):
        y0, x0 = P.s - a * P.H, P.t - b * P.W
        y, x = y0 * c - x0 * s, y0 * s + x0 * c
        qx, qy = abs(x) - hw + k, abs(y) - hh + k
        sd = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - k
        return up * ramp(-sd / wid + .5)
    return f


class P_:
    pass


MESH = 0          # a finer net for baking, set from outside


class CPlate(Plate):
    """Spline surface through the control grid with an outline and relief."""

    def __init__(self, g, axis, sign, out=None, relief=(), rim=.003, step=.0014):
        self.g, self.axis, self.sg = g, axis, sign
        self.step, self.rim, self.relief = min(step, MESH or step), rim, relief
        o = dict(r=.012, top=None, bot=None, left=None, right=None)
        o.update(out or {})
        r = o["r"]
        self.r = (r,) * 4 if np.isscalar(r) else tuple(r)         # bottom first column, bottom last, top first, top last
        z = lambda q: np.zeros_like(q)  # noqa: E731
        self.top, self.bot, self.left, self.right = (o[k] or z for k in ("top", "bot", "left", "right"))
        ds = np.linalg.norm(np.diff(g, axis=0), axis=2).mean(1)
        dt = np.linalg.norm(np.diff(g, axis=1), axis=2).mean(0)
        self.si, self.ti = np.concatenate([[0], np.cumsum(ds)]), np.concatenate([[0], np.cumsum(dt)])
        self.H, self.W = self.si[-1], self.ti[-1]
        s = np.linspace(-EXT, self.H + EXT, max(24, int(self.H / .006) + 8))
        t = np.linspace(-EXT, self.W + EXT, max(24, int(self.W / .006) + 8))

        def along(x, y, q, ax):
            y = np.moveaxis(y, ax, 0)
            c = CubicSpline(x, y, bc_type="natural")
            m = c(np.clip(q, x[0], x[-1])) + c(np.clip(q, x[0], x[-1]), 1) * (q - np.clip(q, x[0], x[-1])).reshape(-1, *[1] * (y.ndim - 1))
            return np.moveaxis(m, 0, ax)
        G = along(self.ti, along(self.si, g, s, 0), t, 1)
        self.sp = [RectBivariateSpline(s, t, G[:, :, k], s=0) for k in range(3)]
        du, dv = self._d(self.H / 2, self.W / 2)
        A = np.cross(g[1:, 1:] - g[:-1, :-1], g[:-1, 1:] - g[1:, :-1]).sum((0, 1))
        self.flip = 1 if np.cross(du, dv) @ A * sign > 0 else -1

    def _d(self, s, t):
        return (np.stack([q.ev(s, t, dx=1) for q in self.sp], -1), np.stack([q.ev(s, t, dy=1) for q in self.sp], -1))

    def surf(self, s, t, off=0.0, flat=False):
        s, t = np.asarray(s, float), np.asarray(t, float)
        p = np.stack([q.ev(s, t) for q in self.sp], -1)
        du, dv = self._d(s, t)
        n = np.cross(du, dv) * self.flip
        n /= np.linalg.norm(n, axis=-1, keepdims=True)
        h = (0 if flat else self.height(s, t)) + off
        return p + n * np.asarray(h)[..., None], n, du

    def places(self, s, t):
        P = P_()
        P.H, P.W, P.t, P.s = self.H, self.W, t, s
        P.b = np.clip(2 * t / self.W - 1, -1, 1)
        lo, hi = self.bot(P.b), self.top(P.b)
        P.h = (s - lo) / (1 + (hi - lo) / self.H)
        P.a = np.clip(P.h / self.H, 0, 1)
        l, r = self.left(P.a), self.W + self.right(P.a)
        d = np.minimum(np.minimum(P.h, self.H - P.h), np.minimum(t - l, r - t))
        for k, (y, x) in enumerate(((P.h, t - l), (P.h, r - t), (self.H - P.h, t - l), (self.H - P.h, r - t))):
            q = self.r[k]
            if q > 0:
                m = (y < q) & (x < q)
                d = np.where(m, q - np.hypot(q - y, q - x), d)
        P.d = d
        return P

    def height(self, s, t):
        P = self.places(s, t)
        z = np.zeros_like(P.d)
        for f in self.relief:
            z = z + f(P)
        q = np.clip(self.rim - P.d, 0, self.rim)
        return z - (self.rim - np.sqrt(np.maximum(self.rim ** 2 - q * q, 0)))

    def line(self, L, r):
        """Sample places along a side: dense in the rim, fine in the corners."""
        a = np.concatenate([self.rim * (1 - np.cos(np.linspace(0, math.pi / 2, 6))), []])
        k = max(r, self.rim * 1.6)
        b = np.linspace(a[-1], k, max(2, int((k - a[-1]) / .0014) + 1))[1:]
        a = np.concatenate([a, b])
        a = a[a < L / 2 - 1e-6]
        m = np.linspace(a[-1], L - a[-1], max(3, int((L - 2 * a[-1]) / self.step) + 1))[1:-1]
        return np.concatenate([a, m, L - a[::-1]])

    def mesh_st(self, grow=0.0):
        h = self.line(self.H, max(self.r))
        w = self.line(self.W, max(self.r)) / self.W
        a = h / self.H

        def e(y, q):
            y = np.clip(y, 0, None)
            return np.where(y < q, q - np.sqrt(np.maximum(q * q - (q - y) ** 2, 0)), 0) if q > 0 else np.zeros_like(y)
        lo = self.left(a) + np.maximum(e(h, self.r[0]), e(self.H - h, self.r[2]))
        hi = self.W + self.right(a) - np.maximum(e(h, self.r[1]), e(self.H - h, self.r[3]))
        t = lo[:, None] * (1 - w) + hi[:, None] * w
        b = np.clip(2 * t / self.W - 1, -1, 1)
        s = h[:, None] + self.bot(b) * (1 - a[:, None]) + self.top(b) * a[:, None]
        if grow:
            k = 1 + 2 * grow / self.W, 1 + 2 * grow / self.H
            t = (t - self.W / 2) * k[0] + self.W / 2
            s = (s - self.H / 2) * k[1] + self.H / 2
        return s, t

    def st(self, i, j):
        i, j = np.asarray(i, float), np.asarray(j, float)

        def f(v, x):
            n = len(x) - 1
            q = np.interp(v, np.arange(n + 1), x)
            return q + np.where(v < 0, v * (x[1] - x[0]), 0) + np.where(v > n, (v - n) * (x[-1] - x[-2]), 0)
        return np.clip(f(i, self.si), -EXT, self.H + EXT), np.clip(f(j, self.ti), -EXT, self.W + EXT)

    def at(self, i, j, lift=0.0):
        s, t = self.st(i, j)
        p, n, u = self.surf(s, t, lift)
        u = u - n * (u @ n)
        return Vector(p), Vector(n), Vector(u / np.linalg.norm(u))


def groove(pl, pts, w=.0022, deep=.03):
    """Cutter along a curved line of (i, j) places, straight between them in the plate's own measure unless rounded by the caller."""
    poly = pts[0] == "poly"             # straight runs with small rounded corners, like the gaps in the guns
    st = np.array([np.stack(pl.st(i, j)) for i, j in (pts[1:] if poly else pts)], float)
    if poly:
        q = [st[0]]
        for a, b, c in zip(st, st[1:], st[2:]):
            u, v = a - b, c - b
            r = min(.005, np.linalg.norm(u) * .45, np.linalg.norm(v) * .45)
            u, v = b + u / np.linalg.norm(u) * r, b + v / np.linalg.norm(v) * r
            q += [u * (1 - f) ** 2 + 2 * b * f * (1 - f) + v * f * f for f in (0, .25, .5, .75, 1)]
        st = np.array(q + [st[-1]])
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(st, axis=0), axis=1))])
    n = max(3, int(d[-1] / (.0016 if poly else .0035)))
    x = np.linspace(0, d[-1], n)
    if len(pts) > 2 and not poly:
        st = np.stack([CubicSpline(d, st[:, k], bc_type="natural")(x) for k in (0, 1)], 1)
    else:
        st = np.stack([np.interp(x, d, st[:, k]) for k in (0, 1)], 1)
    p, nn, _ = pl.surf(st[:, 0], st[:, 1], flat=True)
    bm = bmesh.new()
    rings = []
    tg = np.gradient(p, axis=0)
    for k in range(n):
        s = np.cross(nn[k], tg[k])
        s = s / np.linalg.norm(s) * w / 2
        rings.append([bm.verts.new(q) for q in (p[k] + nn[k] * .016 + s, p[k] + nn[k] * .016 - s, p[k] - nn[k] * deep - s, p[k] - nn[k] * deep + s)])
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    for r1, r2 in zip(rings, rings[1:]):
        for i in range(4):
            bm.faces.new((r1[i], r1[(i + 1) % 4], r2[(i + 1) % 4], r2[i]))
    return kit._finish(bm, "shell")


def carve(ob, cutters, edge=.0007):
    """Boolean without melting the fine mesh, then a small worn edge along the cuts."""
    _solid(ob)
    for c in cutters:
        _solid(c)
        v0, _ = volume(ob.data)
        for solver in ("MANIFOLD", "EXACT"):
            m = ob.modifiers.new("c", "BOOLEAN")
            m.operation, m.solver, m.object = "DIFFERENCE", solver, c
            dg = bpy.context.evaluated_depsgraph_get()
            dg.update()
            me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
            ob.modifiers.clear()
            v1, open_ = volume(me)
            if 0 < v1 <= v0 * 1.001 and open_ == 0:
                ob.data = me
                break
        else:
            print("CARVE FAILED in", S.current, flush=True)
        for p in S.parts.values():
            if c in p["objs"]:
                p["objs"].remove(c)
        bpy.data.objects.remove(c)
    for f in ob.data.polygons:
        f.use_smooth = True
    return finish(ob, edge, 1, 48)


def solid(pl, material, th, cuts=(), grow=0.0, off=0.0, flat=False):
    s, t = pl.mesh_st(grow)
    if flat:
        a, _, _ = pl.surf(s, t, off, flat=True)
        b, _, _ = pl.surf(s, t, off - th, flat=True)
    else:
        a, _, _ = pl.surf(s, t, off)
        b, _, _ = pl.surf(s, t, off - th, flat=True)
    return carve(grid_solid(a, b, material, None), list(cuts))


class CFig(Fig):
    """shell() and sheet() as before, plus out= (r, top, bot, left, right), relief=, rim=, lines= (curved gaps)."""

    def shell(self, *a, out=None, relief=(), rim=.003, lines=(), fair=True, **k):
        self._c = dict(out=out, relief=relief, rim=rim, lines=lines)
        k["fair"] = fair
        return super().shell(*a, **k)

    def sheet(self, *a, out=None, relief=(), rim=.003, lines=(), **k):
        self._c = dict(out=out, relief=relief, rim=rim, lines=lines)
        return super().sheet(*a, **k)

    def _skin(self, g, z, sign, material, th, bevel, liner, lip, seams, cuts, seg):
        c = self._c
        # sheets are often drawn as half and mirrored, so the control points are already where they should be
        pl = CPlate(g, z, sign, c["out"], c["relief"], c["rim"])
        cs = list(cuts(pl) if callable(cuts) else cuts)
        n, m = g.shape[:2]
        for q in seams:
            kind, at, *r = q
            lo, hi = (r[1] if len(r) > 1 else None), (r[2] if len(r) > 2 else None)
            w = r[0] if r else .0022
            lo = -.4 if lo is None else lo
            hi = (m if kind == "i" else n) - .6 if hi is None else hi
            cs.append(groove(pl, [(at, lo), (at, hi)] if kind == "i" else [(lo, at), (hi, at)], w))
        for q in c["lines"]:
            cs.append(groove(pl, q))
        pl.obj = solid(pl, material, th, cs)
        if liner:
            solid(pl, liner, .0040, grow=lip, off=-(th - .0010), flat=True)
        return pl


# ---------------------------------------------------------------- free shapes
def fillet(poly, r, n=8):
    """Closed outline with every corner rounded; r one radius or one per corner."""
    out = []
    m = len(poly)
    for i in range(m):
        p, a, b = arr(poly[i]), arr(poly[i - 1]), arr(poly[(i + 1) % m])
        q = r if np.isscalar(r) else r[i]
        u, v = a - p, b - p
        lu, lv = np.linalg.norm(u), np.linalg.norm(v)
        u, v = u / lu, v / lv
        ang = math.acos(np.clip(u @ v, -1, 1))
        if ang > math.pi - .02 or q <= 0:
            out.append(tuple(p))
            continue
        d = min(q / math.tan(ang / 2), lu * .49, lv * .49)
        q = d * math.tan(ang / 2)
        c = p + (u + v) / np.linalg.norm(u + v) * q / math.sin(ang / 2)
        p0, p1 = p + u * d - c, p + v * d - c
        th = math.acos(np.clip(p0 @ p1 / q / q, -1, 1))
        for k in range(n + 1):
            f = k / n
            out.append(tuple(c + (p0 * math.sin((1 - f) * th) + p1 * math.sin(f * th)) / math.sin(th)))
    return out


def dome(outline, d, material, edge=.004, crown=.003, base=0.0, chamfer=0.0):
    """Pillow: an (x, z) outline rising d out of the plane (local -y out) with a rolled edge and a crowned face."""
    P = arr(outline)
    P = resample(P, .0022)
    c = P.mean(0)
    R0 = np.linalg.norm(P - c, axis=1).min()
    rr = [(1.0, base)]
    if chamfer:                 # a firm slanted edge between two small roundings
        q = [arr([0, d - crown - chamfer - edge * 2]), arr([0, d - crown - chamfer]), arr([chamfer * 1.15, d - crown]), arr([chamfer * 1.15 + edge * 2, d - crown + .0002])]
        for a, b, c_ in zip(q, q[1:], q[2:]):
            u, v = b + (a - b) / np.linalg.norm(a - b) * edge * .7, b + (c_ - b) / np.linalg.norm(c_ - b) * edge * .7
            rr += [(1 - w[0] / R0, w[1]) for w in (u * (1 - f) ** 2 + 2 * b * f * (1 - f) + v * f * f for f in (0, .25, .5, .75, 1))]
    else:
        for k in range(7):
            a = math.pi / 2 * k / 6
            rr.append((1 - edge * (1 - math.cos(a)) / R0, d - crown - edge + edge * math.sin(a)))
    k0, yk = rr[-1]
    for q in np.linspace(0, 1, 9)[1:-1]:
        rr.append((k0 * (1 - q), yk + (d - yk) * (1 - (1 - q) ** 2)))
    bm = bmesh.new()
    vs = [[bm.verts.new((c[0] + (x - c[0]) * k, -y, c[1] + (z - c[1]) * k)) for x, z in P] for k, y in rr]
    n = len(P)
    bm.faces.new(vs[0])
    top = bm.verts.new((c[0], -d, c[1]))
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    for i in range(n):
        bm.faces.new((vs[-1][i], vs[-1][(i + 1) % n], top))
    return kit._finish(bm, material, angle=50)


def resample(P, step):
    Q = np.vstack([P, P[:1]])
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(Q, axis=0), axis=1))])
    x = np.linspace(0, d[-1], max(12, int(d[-1] / step)) + 1)[:-1]
    return np.stack([np.interp(x, d, Q[:, k]) for k in (0, 1)], 1)


def shull(rings, material, sub=5, ends=.0025, bevel=None):
    """Rings of points turned into one flowing body with rolled ends."""
    g = np.array([[tuple(p) for p in r] for r in rings], float)
    n = g.shape[1]
    q = np.concatenate([g, g[:, :1]], 1)
    x = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q, axis=1), axis=2).mean(0))])
    t = np.concatenate([np.linspace(x[i], x[i + 1], sub + 1)[:-1] for i in range(n)])
    f = CubicSpline(x, q, axis=1, bc_type="periodic")(t)
    if len(g) > 2:
        y = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(g, axis=0), axis=2).mean(1))])
        s = np.concatenate([np.linspace(y[i], y[i + 1], sub + 1)[:-1] for i in range(len(y) - 1)] + [y[-1:]])
        f = CubicSpline(y, f, axis=0, bc_type="natural")(s)
    out = []

    def cap(r, r2):
        c = r.mean(0)
        nn = c - r2.mean(0)
        nn /= np.linalg.norm(nn)
        R0 = np.linalg.norm(r - c, axis=1).min()
        return [c + (r - c) * (1 - ends * (1 - math.cos(a)) / R0) + nn * ends * math.sin(a) for a in np.linspace(0, math.pi / 2, 5)[1:]]
    out = cap(f[0], f[1])[::-1] + list(f) + cap(f[-1], f[-2])
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in r] for r in out]
    m = len(vs[0])
    for a, b in zip(vs, vs[1:]):
        for i in range(m):
            bm.faces.new((a[i], a[(i + 1) % m], b[(i + 1) % m], b[i]))
    for r in (vs[0], vs[-1]):
        c = bm.verts.new(sum((v.co for v in r), Vector()) / m)
        for i in range(m):
            bm.faces.new((r[i], r[(i + 1) % m], c))
    return kit._finish(bm, material, angle=60)


# ---------------------------------------------------------------- helmets
class Skull:
    """Smooth closed head shape from levels (z, half width, front y, back y); the last level closes on the crown."""

    def __init__(self, levels, e=2.25, k=.46):
        L = arr(levels)
        last = L[-1]
        m = L[-2].copy()                                # carried over the crown, so that it closes round and not to a point
        mirror = arr([m[0], -m[1], m[3], m[2]])
        q = np.vstack([L, mirror])
        d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(q[:, [0, 1]], axis=0), axis=1))])
        self.f, self.end = CubicSpline(d, q, bc_type="natural"), d[len(L) - 1]
        self.e, self.k, self.top = e, k, last

    def mesh(self, material, off=0.0, relief=None, nz=130, na=220):
        s = np.linspace(0, self.end, nz + 1)
        q = self.f(s)
        a = np.linspace(0, 2 * math.pi, na, endpoint=False)
        S_, C_ = np.sin(a), np.cos(a)
        x = np.sign(S_) * abs(S_) ** (2 / self.e)
        y = np.sign(C_) * abs(C_) ** (2 / self.e)
        g = np.zeros((nz + 1, na, 3))
        for i, (z, w, yf, yb) in enumerate(q):
            cy = yb + (yf - yb) * self.k
            g[i, :, 0] = w * x
            g[i, :, 1] = np.where(y > 0, cy + (yf - cy) * y, cy - (yb - cy) * y)
            g[i, :, 2] = z
        g = g[:-1]
        n = self._n(g)
        h = np.full(g.shape[:2], float(off))
        if relief:
            h = h + relief(g[..., 0], g[..., 1], g[..., 2])
        g = g + n * h[..., None]
        bm = bmesh.new()
        vs = [[bm.verts.new(p) for p in r] for r in g]
        for r1, r2 in zip(vs, vs[1:]):
            for i in range(na):
                bm.faces.new((r1[i], r1[(i + 1) % na], r2[(i + 1) % na], r2[i]))
        top = bm.verts.new((0, g[-1, :, 1].mean(), self.top[0] + float(np.mean(h[-1]))))
        for i in range(na):
            bm.faces.new((vs[-1][i], vs[-1][(i + 1) % na], top))
        bm.faces.new(vs[0])
        return kit._finish(bm, material, angle=50)

    @staticmethod
    def _n(g):
        du = np.gradient(g, axis=0)
        dv = (np.roll(g, -1, 1) - np.roll(g, 1, 1))
        n = np.cross(dv, du)
        n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
        c = g.mean(1, keepdims=True)
        return n if np.einsum("ijk,ijk->", n, g - c) > 0 else -n


def helmet_regular():
    """1, curved: a round skull with a raised brow and crown band, one wrap-round glass with a swept lower edge, dark breathing piece."""
    K = Skull([(1.548, .058, -.128, .034), (1.580, .083, -.172, .058), (1.630, .104, -.191, .078), (1.690, .1145, -.189, .090), (1.745, .1125, -.172, .089), (1.792, .094, -.138, .072), (1.822, .062, -.092, .044), (1.836, 0, -.022, -.022)])
    vis = [(0, 1.655), (.040, 1.657), (.078, 1.672), (.128, 1.690), (.150, 1.712), (.150, 1.716), (.128, 1.744), (.090, 1.752), (0, 1.758)]
    vis = vis + [(-x, z) for x, z in reversed(vis[1:-1])]
    VR = [.05, .05, .06, .03, .003, .003, .03, .10, .2, .10, .03, .003, .003, .03, .06, .05]
    V = fillet(vis, VR, 8)
    mouth = fillet(HM.sym([(.040, 1.50), (.0455, 1.594), (.034, 1.648)]), [.001, .03, .014, .014, .03, .001], 10)

    def rel(x, y, z):
        f = smooth((-.02 - y) / .05)                                                       # only on the front half
        zz = 1.756 - .014 * np.clip(abs(x) / .11, 0, 1) ** 2
        brow = .0050 * ramp((z - zz + .004) / .003) * (1 - smooth((z - zz - .006) / .030)) * f
        band = .0036 * ramp((.027 + .10 * (z - 1.80) - abs(x)) / .0030 + .5) * ramp((z - 1.774) / .0030)
        cz = 1.628 + .30 * np.clip(-y - .02, -.05, .20) * -.25
        cheek = -.0034 * ramp((cz - z) / .0030 + .5) * (abs(x) > .02) * smooth((-y + .040) / .02)
        return brow + band + cheek
    top = K.mesh("shell", 0, rel, nz=300, na=560)
    split = [(-.0480, 1.50), (-.0458, 1.50), (-.0040, 1.676), (-.0062, 1.676)]
    def eye(z, half, y1, r):
        """The glass opening: its outline from the front, ended at the sides by a swept, rounded point instead of a square corner."""
        o = HM.front(fillet([(x, z + (q - z) * half) for x, q in vis], VR, 8), -.40, .02)
        return cut(o, HM.sideways(fillet([(-.5, 1.45), (-.115, 1.655), (y1 - .012, 1.694), (y1, 1.724), (y1 - .020, 1.757), (-.115, 1.80), (-.5, 1.95)], [0, .05, .012, .012, .012, .05, 0], 8)), bevel=0, op="INTERSECT")
    carve(top, [eye(1.706, 1, -.016, 0), HM.front(mouth, -.40, -.092), HM.sideways([(.030, 1.50), (.0322, 1.50), (.0322, 1.86), (.030, 1.86)]), HM.sideways(split)], .0011)
    carve(K.mesh("trim", -.0050), [eye(1.706, .90, -.022, 0)], .0010)
    K.mesh("visor", -.0095)
    # breathing piece, one soft wedge with slots let in
    M = Skull([(1.553, .020, -.150, -.06), (1.575, .033, -.182, -.06), (1.604, .040, -.199, -.06), (1.630, .034, -.200, -.06), (1.646, .022, -.190, -.06), (1.651, 0, -.13, -.13)], e=2.8, k=.8)
    m = M.mesh("graphite", 0, lambda x, y, z: .0030 * ramp((.0235 - .10 * (z - 1.612) - abs(x)) / .003 + .5) * ramp((z - 1.588) / .003) * ramp((1.640 - z) / .003) * (y < -.12), nz=110, na=300)
    carve(m, [kit.prism(fillet([(-.017 + k * .0006, 1.5975 + k * .0095), (.017 - k * .0006, 1.5975 + k * .0095), (.017 - k * .0006, 1.6015 + k * .0095), (-.017 + k * .0006, 1.6015 + k * .0095)], .0018, 5), .016, "trim", axis="y", at=-.203, bevel=0) for k in range(4)], .0006)
    HM.ears(.1125, .002, 1.678, .031, .018)
    # crown inlay and rear housing
    for s in (-1, 1):
        HM.light(top, (s * .3, -.052, 1.768), (-s, 0, 0), .044, .0075)
        [screw(*stick([top], (s * .3, y, z), (-s, 0, 0), .0020), .0032, "anodized") for y, z in ((.054, 1.728), (.050, 1.645), (-.085, 1.632))]
    o = dome(fillet([(-.033, -.023), (.033, -.023), (.033, .023), (-.033, .023)], .011), .012, "graphite", .004, .002)
    o.data.transform(facing((0, .086, 1.690), (0, 1, 0)))
    d, n = stick([top], (.5, .050, 1.785), (-1, 0, 0), -.0004)
    stencil("07", tuple(d), .016, "mark", normal=tuple(n))
    return top
