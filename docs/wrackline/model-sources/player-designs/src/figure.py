"""Figure kit for the WRACKLINE player designs: one 1.80 m body, simulated cloth, and gear that follows the body.

Builds on real.py (same primitives and materials). Metres, Z up, the figure faces Blender -Y, so its left is +X.

    begin(); suit = Suit(...); suit.simulate(...); plate(...); strap(...); render_sheet(...)
"""
import math
import os
import random

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree

import kit
import real as R
from real import *  # noqa: F401,F403
from real import C, D, LIB, S, V

SIDES = (1, -1)

# joints of the left side (x is mirrored for the right)
J = {
    "neck": V(0, .004, 1.50), "head": V(0, -.004, 1.655), "shoulder": V(.186, .004, 1.425), "elbow": V(.318, .012, 1.165),
    "wrist": V(.408, -.034, .925), "hip": V(.090, 0, .905), "knee": V(.118, -.006, .495), "ankle": V(.138, .014, .095),
}


def j(name, s=1):
    p = J[name]
    return V(p.x * s, p.y, p.z)


# ------------------------------------------------------------------------------------------------ meshes
def _take(ob):
    """Remove ob from the current part and return a bmesh of it."""
    for p in S.parts.values():
        if ob in p["objs"]:
            p["objs"].remove(ob)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    D.objects.remove(ob)
    return bm


def _object(bm, material, smooth=180):
    me = D.meshes.new("m")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(kit.mat(material))
    for p in me.polygons:
        p.use_smooth = True
    if smooth < 180:
        me.set_sharp_from_angle(angle=math.radians(smooth))
    ob = D.objects.new("o", me)
    C.scene.collection.objects.link(ob)
    S.parts[S.current]["objs"].append(ob)
    return ob


def fuse(obs, voxel, material, smooth=3, factor=.5):
    """Melt overlapping solids into one skin."""
    bm = bmesh.new()
    for o in obs:
        b = _take(o)
        me = D.meshes.new("t")
        b.to_mesh(me)
        b.free()
        bm.from_mesh(me)
        D.meshes.remove(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = _object(bm, material)
    m = ob.modifiers.new("r", "REMESH")
    m.mode, m.voxel_size, m.use_smooth_shade = "VOXEL", voxel, True
    if smooth:
        q = ob.modifiers.new("s", "SMOOTH")
        q.factor, q.iterations = factor, smooth
    R._apply(ob)
    if not ob.data.materials:
        ob.data.materials.append(kit.mat(material))
    return ob


def drop(*obs):
    """Delete helper objects."""
    for o in obs:
        for p in S.parts.values():
            if o in p["objs"]:
                p["objs"].remove(o)
        D.objects.remove(o)


def refine(ob, levels=1):
    m = ob.modifiers.new("d", "SUBSURF")
    m.levels = m.render_levels = levels
    return R._apply(ob)


def tree(*obs):
    """Ray-casting surface of one or more objects."""
    vs, fs = [], []
    for o in obs:
        n = len(vs)
        vs += [v.co.copy() for v in o.data.vertices]
        fs += [tuple(n + i for i in p.vertices) for p in o.data.polygons]
    return BVHTree.FromPolygons(vs, fs)


def star(c, fn, material, nu=96, nv=56):
    """Closed shape around c whose radius is fn(unit direction)."""
    c = Vector(c)
    bm = bmesh.new()
    rows = []
    for i in range(1, nv):
        a = math.pi * i / nv
        row = []
        for k in range(nu):
            b = 2 * math.pi * k / nu
            d = V(math.sin(a) * math.sin(b), -math.sin(a) * math.cos(b), math.cos(a))
            row.append(bm.verts.new(c + d * fn(d)))
        rows.append(row)
    top, bot = bm.verts.new(c + V(0, 0, 1) * fn(V(0, 0, 1))), bm.verts.new(c - V(0, 0, 1) * fn(V(0, 0, -1)))
    for r0, r1 in zip(rows, rows[1:]):
        for k in range(nu):
            q = (k + 1) % nu
            bm.faces.new((r0[k], r0[q], r1[q], r1[k]))
    for k in range(nu):
        q = (k + 1) % nu
        bm.faces.new((top, rows[0][q], rows[0][k]))
        bm.faces.new((bot, rows[-1][k], rows[-1][q]))
    return kit._finish(bm, material, angle=50)


def ellipsoid(rx, ry, rz, p=2.0):
    """Radius function of a super-ellipsoid; p > 2 squares it off."""
    return lambda d: (abs(d.x / rx) ** p + abs(d.y / ry) ** p + abs(d.z / rz) ** p) ** (-1 / p)


# ------------------------------------------------------------------------------------------------ body and cloth
def body(b=None, material="_skin", voxel=.0085):
    """Neck to ankles in one skin. b scales the girth per region: chest waist hip thigh calf uarm farm shoulder all."""
    g = dict(chest=1, waist=1, hip=1, thigh=1, calf=1, uarm=1, farm=1, shoulder=1, all=1)
    g.update(b or {})
    g = {k: v * (g["all"] if k != "all" else 1) for k, v in g.items()}
    LIB.setdefault("_skin", dict(col="#777777", rough=.6))
    t = [((0, .002, .80), .125, .095, "hip"), ((0, .006, .86), .160, .115, "hip"), ((0, .008, .93), .166, .118, "hip"), ((0, .004, 1.01), .152, .106, "waist"),
         ((0, 0, 1.09), .140, .098, "waist"), ((0, -.002, 1.19), .153, .109, "chest"), ((0, -.003, 1.29), .169, .120, "chest"),
         ((0, 0, 1.37), .172, .118, "chest"), ((0, .006, 1.44), .140, .096, "chest"), ((0, .008, 1.485), .088, .074, "chest"), ((0, .004, 1.55), .060, .062, "none")]
    g["none"] = 1
    obs = [loft([(c, rx * g[k], ry * g[k]) for c, rx, ry, k in t], material, seg=40, power=2.3)]
    for s in SIDES:
        sh, el, wr, hp, kn, an = (j(n, s) for n in ("shoulder", "elbow", "wrist", "hip", "knee", "ankle"))
        a = [(V(s * .080, .004, 1.405), .076, "shoulder"), (V(s * .145, .004, 1.425), .076, "shoulder"), (sh + V(s * .004, 0, -.012), .070, "shoulder"),
             (sh.lerp(el, .30), .059, "uarm"), (sh.lerp(el, .65), .052, "uarm"), (el, .046, "uarm"), (el.lerp(wr, .28), .048, "farm"),
             (el.lerp(wr, .65), .040, "farm"), (wr, .031, "farm"), (wr.lerp(el, -.10), .029, "farm")]
        obs.append(loft([(c, r * g[k], r * g[k]) for c, r, k in a], material, seg=28))
        obs.append(loft([(V(s * .020, .014, 1.515), .048, .050), (V(s * .085, .010, 1.468), .046 * g["shoulder"], .052), (V(s * .165, .006, 1.440), .050 * g["shoulder"], .056)], material, seg=20))
        a = [(hp + V(-s * .012, .004, .02), .098, "thigh"), (hp.lerp(kn, .20), .094, "thigh"), (hp.lerp(kn, .55), .079, "thigh"), (hp.lerp(kn, .85), .063, "thigh"),
             (kn, .059, "calf"), (kn.lerp(an, .28) + V(0, .008, 0), .060, "calf"), (kn.lerp(an, .60) + V(0, .004, 0), .049, "calf"), (an + V(0, 0, .03), .040, "calf"), (an, .040, "calf")]
        obs.append(loft([(c, r * g[k], r * g[k]) for c, r, k in a], material, seg=32))
    return fuse(obs, voxel, material, smooth=6)


def region(p):
    """Which limb a point belongs to, and how far along it (0..1): ("arm"|"leg"|"torso", side, t)."""
    s = 1 if p.x >= 0 else -1
    q = V(abs(p.x), p.y, p.z)
    sh, el, wr = J["shoulder"], J["elbow"], J["wrist"]
    d = (wr - sh).normalized()
    t = (q - sh).dot(d) / (wr - sh).length
    off = (q - (sh + d * t * (wr - sh).length)).length
    if t > .06 and off < .13 and q.x > .17 + max(0, 1.25 - q.z) * .25:
        return "arm", s, t
    if q.z < .84:
        return "leg", s, (J["hip"].z - q.z) / (J["hip"].z - J["ankle"].z)
    return "torso", s, (q.z - .84) / .66


CACHE = os.environ.get("FIGURE_CACHE", "")


def drape(cloth, colliders, pins, key=None, **kw):
    """_drape, kept on disk under `key` so that a second run is quick."""
    p = os.path.join(CACHE, key + ".npz") if CACHE and key else None
    if p and os.path.exists(p):
        co = np.load(p)["co"]
        if len(co) == len(cloth.data.vertices):
            cloth.data.vertices.foreach_set("co", co.ravel())
            cloth.data.update()
            return cloth
    _drape(cloth, colliders, pins, **kw)
    if p:
        co = np.empty(len(cloth.data.vertices) * 3, np.float32)
        cloth.data.vertices.foreach_get("co", co)
        np.savez(p, co=co.reshape(-1, 3))
    return cloth


def _drape(cloth, colliders, pins, grow=.07, frames=45, stiff=12.0, bend=.4, mass=.35, gravity=1.0, gap=.003, quality=6, selfcol=False):
    """Let cloth hang and fold over the colliders. pins: fn(point) -> 0..1. grow is how much too large the fabric is."""
    sc = C.scene
    for o in colliders:
        m = o.modifiers.new("col", "COLLISION")
        o.collision.thickness_outer = gap
        o.collision.cloth_friction = 12
    vg = cloth.vertex_groups.new(name="pin")
    for v in cloth.data.vertices:
        w = pins(v.co)
        if w > 0:
            vg.add([v.index], min(1, w), "REPLACE")
    m = cloth.modifiers.new("cloth", "CLOTH")
    st = m.settings
    st.quality, st.mass = quality, mass
    st.tension_stiffness = st.compression_stiffness = stiff
    st.shear_stiffness, st.bending_stiffness = stiff * .5, bend
    st.tension_damping = st.compression_damping = st.shear_damping = 10
    st.bending_damping = 1.5
    st.air_damping = 4
    st.shrink_min = -grow
    st.vertex_group_mass = "pin"
    st.effector_weights.gravity = gravity
    m.collision_settings.distance_min = gap
    m.collision_settings.collision_quality = 3
    m.collision_settings.use_self_collision = selfcol
    m.collision_settings.self_distance_min = .003
    m.point_cache.frame_start, m.point_cache.frame_end = 1, frames
    sc.frame_start, sc.frame_end = 1, frames
    for f in range(1, frames + 1):
        sc.frame_set(f)
        C.view_layer.update()
    R._apply(cloth)
    cloth.vertex_groups.clear()
    sc.frame_set(1)
    for o in colliders:
        o.modifiers.clear()
    return cloth


def swell(ob, fn):
    """Move every vertex out along its normal by fn(point)."""
    ob.data.update()
    ns = [v.normal.copy() for v in ob.data.vertices]
    for v, n in zip(ob.data.vertices, ns):
        v.co += n * fn(v.co)
    ob.data.update()
    return ob


def soften(ob, n=2, factor=.5):
    q = ob.modifiers.new("s", "SMOOTH")
    q.factor, q.iterations = factor, n
    return R._apply(ob)


def ramp(x, a, b):
    t = min(1, max(0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def pin_bands(belt=1.03, neck=1.50, wrist=.93, ankle=.86, extra=None, half=.022):
    """The usual places a suit is held: collar, belt, glove cuffs and boot tops."""
    def f(p):
        k, _, t = region(p)
        w = 0
        if k == "torso":
            w = max(ramp(p.z, neck - .05, neck - .02), (1 - ramp(abs(p.z - belt), half * .6, half * 1.6)) if belt else 0)
        elif k == "arm":
            w = ramp(t, wrist - .05, wrist)
        elif k == "leg":
            w = ramp(t, ankle - .06, ankle)
        return max(w, extra(p) if extra else 0)
    return f


def tint(ob, fn, names):
    """Give faces materials: fn(face centre) -> index into names."""
    ob.data.materials.clear()
    for n in names:
        ob.data.materials.append(kit.mat(n))
    for p in ob.data.polygons:
        p.material_index = fn(p.center)
    return ob


# ------------------------------------------------------------------------------------------------ gear on the body
class Limb:
    """Round-the-limb coordinates: angle 0 points along `front` (forward by default), 90 to the figure's left, t runs a to b."""

    def __init__(self, a, b, surf, front=(0, -1, 0), reach=.30, nt=40, na=72, smooth=2, t0=-.25, t1=1.25, first=False):
        self.a, self.b = Vector(a), Vector(b)
        z = (self.b - self.a).normalized()
        f = Vector(front)
        self.f = (f - z * f.dot(z)).normalized()
        self.z = z
        up = z if z.z >= 0 else -z
        self.l = self.f.cross(up).normalized() * -1
        self.L = (self.b - self.a).length
        self.t0, self.t1 = t0, t1
        self.nt, self.na = nt, na
        g = np.full((nt, na), np.nan)
        for i in range(nt):
            c = self.a.lerp(self.b, t0 + (t1 - t0) * i / (nt - 1))
            for k in range(na):
                d = self.dir(360 * k / na)
                o, r = c, 0.0
                best = np.nan
                for _ in range(6):
                    h = surf.ray_cast(o, d, reach - r)
                    if h[0] is None:
                        break
                    r = (h[0] - c).length
                    best = r
                    o = h[0] + d * 1e-4
                    if first:
                        break
                g[i, k] = best
        bad = np.isnan(g)
        if bad.all():
            raise ValueError("nothing to follow")
        g[bad] = np.nanmedian(g)
        for _ in range(smooth):
            e = np.pad(g, ((1, 1), (0, 0)), mode="edge")
            g = (e[:-2] + e[2:] + 2 * g + np.roll(g, 1, 1) + np.roll(g, -1, 1)) / 6
        self.g = g

    def dir(self, deg):
        a = math.radians(deg)
        return self.f * math.cos(a) + self.l * math.sin(a)

    def r(self, deg, t):
        x = (t - self.t0) / (self.t1 - self.t0) * (self.nt - 1)
        x = min(self.nt - 1.001, max(0, x))
        y = (deg % 360) / 360 * self.na
        i, k = int(x), int(y) % self.na
        fx, fy = x - i, y - int(y)
        g, k2 = self.g, (k + 1) % self.na
        return float((g[i, k] * (1 - fy) + g[i, k2] * fy) * (1 - fx) + (g[i + 1, k] * (1 - fy) + g[i + 1, k2] * fy) * fx)

    def at(self, deg, t, h=0.0):
        return self.a.lerp(self.b, t) + self.dir(deg) * (self.r(deg, t) + h)

    def normal(self, deg, t):
        e = 4
        u = self.at(deg + e, t) - self.at(deg - e, t)
        v = self.at(deg, t + .03) - self.at(deg, t - .03)
        n = u.cross(v).normalized()
        return n if n.dot(self.dir(deg)) > 0 else -n


def rounded(poly, k=3):
    """Corner cutting: soft outline through the polygon's edges."""
    P = [Vector((*p, 0)) for p in poly]
    for i in range(k):
        q = .18 if i == 0 else .25
        P = [x for a, b in zip(P, P[1:] + P[:1]) for x in (a.lerp(b, q), a.lerp(b, 1 - q))]
    return [(p.x, p.y) for p in P]


def dense(poly, step):
    out = []
    for a, b in zip(poly, poly[1:] + poly[:1]):
        n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / step))
        out += [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n)]
    return out


class Plate:
    """Shell lying on a limb. outline: (angle, t) corners. gap lifts it off the cloth, thick is its rim, crown bulges the middle."""

    def __init__(self, limb, outline, material, gap=.004, thick=.007, crown=0.0, soft=3, edge=None, ridge=0.0, lift=None):
        self.limb, self.lift = limb, lift
        ds = [d for d, _ in outline]
        ts = [t for _, t in outline]
        self.rm = np.mean([limb.r(d, t) for d, t in outline])
        kx = math.radians(1) * self.rm
        self.kx, self.L = kx, limb.L
        P = rounded([(d * kx, t * limb.L) for d, t in outline], soft) if soft else [(d * kx, t * limb.L) for d, t in outline]
        P = dense(P, .007)
        self.P = P
        self.c = c = (np.mean([p[0] for p in P]), np.mean([p[1] for p in P]))
        self.gap, self.thick, self.crown, self.ridge = gap, thick, crown, ridge
        e = edge or thick * .8
        self.mid = (max(ds) + min(ds)) / 2 * kx
        self.half = (max(ds) - min(ds)) / 2 * kx
        rings = [(0, -gap - .004), (0, thick * .45), (e * .30, thick * .85), (e, thick)]
        bm = bmesh.new()
        rows = []
        for d, h in rings:
            rows.append([bm.verts.new(self._pt(self._in(p, d), h, 1)) for p in P])
        n = 9
        for i in range(1, n):
            k = 1 - i / n
            rows.append([bm.verts.new(self._pt((c[0] + (q[0] - c[0]) * k, c[1] + (q[1] - c[1]) * k), thick, k)) for q in (self._in(p, e) for p in P)])
        mid = bm.verts.new(self._pt(c, thick, 0))
        for a, b in zip(rows, rows[1:]):
            for i in range(len(P)):
                q = (i + 1) % len(P)
                bm.faces.new((a[i], a[q], b[q], b[i]))
        for i in range(len(P)):
            bm.faces.new((rows[-1][i], rows[-1][(i + 1) % len(P)], mid))
        self.ob = kit._finish(bm, material, angle=42)
        # recalc may flip an open shell: make it face outward
        f = self.ob.data.polygons
        big = max(f, key=lambda p: p.area)
        m = Vector(big.center)
        ax = limb.a + limb.z * (m - limb.a).dot(limb.z)
        if big.normal.dot(m - ax) < 0:
            self.ob.data.flip_normals()

    def _in(self, p, d):
        c = self.c
        x, y = p[0] - c[0], p[1] - c[1]
        L = math.hypot(x, y) or 1e-6
        k = max(.05, 1 - d / L)
        return c[0] + x * k, c[1] + y * k

    def _pt(self, q, h, k):
        d, t = q[0] / self.kx, q[1] / self.L
        up = self.gap + h + self.crown * (1 - k * k)
        if self.ridge:
            up += self.ridge * max(0, 1 - abs(q[0] - self.mid) / max(self.half, 1e-6))
        if self.lift:
            up += self.lift(d, t)
        return self.limb.at(d, t, up)

    def pt(self, d, t, h=0.0):
        q = (d * self.kx, t * self.L)
        c = self.c
        k = 0
        for a, b in zip(self.P, self.P[1:] + self.P[:1]):       # how far out towards the rim this point is
            pass
        far = max(math.hypot(p[0] - c[0], p[1] - c[1]) for p in self.P)
        k = min(1, math.hypot(q[0] - c[0], q[1] - c[1]) / far)
        return self._pt(q, self.thick + h, k)

    def screws(self, pts, r=.0045, material="gunmetal"):
        for d, t in pts:
            screw(self.pt(d, t, -.0005), self.limb.normal(d, t), r, material)

    def rim(self, r, material, inset=0.0, h=None):
        pts = [self._pt(self._in(p, inset), self.thick * .5 if h is None else h, 1) for p in self.P[::2]]
        tube(pts, r, material, closed=True)


def tube(pts, r, material, closed=False, seg=8, squash=1.0):
    P = [Vector(p) for p in pts]
    n = len(P)
    bm = bmesh.new()
    rings = []
    prev = None
    for i, p in enumerate(P):
        d = (P[(i + 1) % n] - P[i - 1]) if closed else (P[min(i + 1, n - 1)] - P[max(i - 1, 0)])
        d.normalize()
        u = prev - d * prev.dot(d) if prev else d.orthogonal()
        u.normalize()
        prev = u
        w = d.cross(u)
        rr = r(i / (n - 1)) if callable(r) else r
        rings.append([bm.verts.new(p + (u * math.cos(a) + w * math.sin(a) * squash) * rr) for a in (2 * math.pi * k / seg for k in range(seg))])
    for i in range(n if closed else n - 1):
        a, b = rings[i], rings[(i + 1) % n]
        o = 0
        if closed and i == n - 1:
            o = min(range(seg), key=lambda o: (a[0].co - b[o].co).length)
        for k in range(seg):
            bm.faces.new((a[k], a[(k + 1) % seg], b[(k + 1 + o) % seg], b[(k + o) % seg]))
    if not closed:
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1])
    return kit._finish(bm, material, angle=70)


def ribbon(frames, w, t, material, closed=False, bevel=.0012):
    """Flat strap through (point, normal) pairs."""
    n = len(frames)
    bm = bmesh.new()
    rings = []
    for i, (p, nn) in enumerate(frames):
        d = (frames[(i + 1) % n][0] - frames[i - 1][0]) if closed else (frames[min(i + 1, n - 1)][0] - frames[max(i - 1, 0)][0])
        d.normalize()
        nn = (nn - d * nn.dot(d)).normalized()
        x = d.cross(nn)
        ww = w(i / (n - 1)) if callable(w) else w
        b = min(bevel, t * .4)
        prof = [(-ww / 2, -t * .3), (-ww / 2, t - b), (-ww / 2 + b, t), (ww / 2 - b, t), (ww / 2, t - b), (ww / 2, -t * .3)]
        rings.append([bm.verts.new(p + x * a + nn * h) for a, h in prof])
    m = len(rings[0])
    for i in range(n if closed else n - 1):
        a, b = rings[i], rings[(i + 1) % n]
        for k in range(m):
            bm.faces.new((a[k], a[(k + 1) % m], b[(k + 1) % m], b[k]))
    if not closed:
        bm.faces.new(rings[0])
        bm.faces.new(rings[-1])
    return kit._finish(bm, material, angle=40)


def smooth_path(pts, res=12, closed=False):
    P = [Vector(p) for p in pts]
    n = len(P)
    Q = (lambda i: P[i % n]) if closed else (lambda i: P[i] if 0 <= i < n else (P[0] * 2 - P[1] if i < 0 else P[-1] * 2 - P[-2]))
    out = []
    for i in range(n if closed else n - 1):
        a, b, c, d = Q(i - 1), Q(i), Q(i + 1), Q(i + 2)
        for k in range(res):
            t = k / res
            out.append(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    if not closed:
        out.append(P[-1])
    return out


class Strap:
    """Webbing over the body: pts are (angle, t) on a Limb. It bridges the hollows of the cloth."""

    def __init__(self, limb, pts, w, material, t=.003, gap=.002, closed=False, res=10):
        path = smooth_path([V(a, b, 0) for a, b in pts], res, closed)
        rs = np.array([limb.r(p.x, p.y) for p in path])
        for _ in range(6):                                    # taut: never below the cloth, flat between high points
            e = np.pad(rs, 1, mode="wrap" if closed else "edge")
            rs = np.maximum(rs, (e[:-2] + e[2:]) / 2)
        self.fr = []
        for p, r in zip(path, rs):
            self.fr.append((limb.a.lerp(limb.b, p.y) + limb.dir(p.x) * (r + gap), limb.normal(p.x, p.y)))
        self.w, self.t = w, t
        ribbon(self.fr, w, t, material, closed)

    def spot(self, f):
        i = min(len(self.fr) - 2, max(1, int(f * (len(self.fr) - 1))))
        p, n = self.fr[i]
        d = (self.fr[i + 1][0] - self.fr[i - 1][0]).normalized()
        n = (n - d * n.dot(d)).normalized()
        return p, n, d

    def matrix(self, f, h=0.0):
        """Local X across the strap, Y along it, Z outwards."""
        p, n, d = self.spot(f)
        m = Matrix((d.cross(n), d, n)).transposed().to_4x4()
        m.translation = p + n * (self.t + h)
        return m

    def buckle(self, f, material="gunmetal", k=1.0):
        m, w = self.matrix(f), self.w
        for y in (-1, 1):
            obox(m, (0, y * .013 * k, .002), (w * 1.28, .005, .005), material, .0012)
        for x in (-1, 1):
            obox(m, (x * w * .60, 0, .002), (.005, .031 * k, .005), material, .0012)
        obox(m, (0, 0, .0015), (w * 1.1, .004, .004), material, .001)

    def loop(self, f, material, L=.012):
        obox(self.matrix(f), (0, 0, .001), (self.w * 1.18, L, .004), material, .0015)


def obox(m, loc, size, material, bevel=.002):
    """Box in the local space of matrix m."""
    e = m.to_3x3().to_euler()
    return box(size, m @ Vector(loc), material, rot=[math.degrees(a) for a in e], bevel=bevel)


def band(limb, t, w, material, thick=.004, gap=.001, tilt=0.0, n=72):
    """Closed ring round a limb at t; tilt moves the front up."""
    return Strap(limb, [(a, t + tilt * math.cos(math.radians(a)) / limb.L) for a in range(0, 360, 20)], w, material, thick, gap, closed=True, res=max(3, n // 18))


def sit(limb, deg, t, h=0.0):
    """Matrix on the surface: X round the limb, Y up along it, Z outwards."""
    n = limb.normal(deg, t)
    y = limb.z if limb.z.z >= 0 else -limb.z
    y = (y - n * y.dot(n)).normalized()
    m = Matrix((y.cross(n), y, n)).transposed().to_4x4()
    m.translation = limb.at(deg, t, h)
    return m


def pouch(m, size, material, trim=None, flap=True, bulge=.006):
    """Soft pocket standing on matrix m (Z outwards)."""
    w, h, d = size
    rows = []
    for z, k in ((-.004, .97), (d * .25, 1.0), (d * .75, .99), (d, .90), (d + bulge * .6, .60), (d + bulge * .7, .15)):
        ring = []
        for i in range(32):
            a = 2 * math.pi * i / 32
            ca, sa = math.cos(a), math.sin(a)
            e = 2 / 7
            ring.append(m @ V(math.copysign(abs(ca) ** e, ca) * w / 2 * k, math.copysign(abs(sa) ** e, sa) * h / 2 * k, z))
        rows.append(ring)
    bm = bmesh.new()
    vs = [[bm.verts.new(p) for p in r] for r in rows]
    for a, b in zip(vs, vs[1:]):
        for i in range(32):
            q = (i + 1) % 32
            bm.faces.new((a[i], a[q], b[q], b[i]))
    bm.faces.new(vs[0])
    bm.faces.new(vs[-1])
    kit._finish(bm, material, angle=60)
    if flap:
        obox(m, (0, h * .26, d * .56), (w * 1.05, h * .52, d * 1.02 + bulge * 1.6), trim or material, .006)
        obox(m, (0, h * .02, d + bulge * 1.4), (w * .24, h * .26, .003), "polymer", .001)
        obox(m, (0, -h * .06, d + bulge * 1.9), (w * .34, .008, .004), "gunmetal", .001)


def seam(limb, pts, material, r=.0016, off=.0035):
    """Double-stitched seam."""
    path = smooth_path([V(a, b, 0) for a, b in pts], 14)
    P = [limb.at(p.x, p.y, .0002) for p in path]
    N = [limb.normal(p.x, p.y) for p in path]
    for s in (-1, 1):
        Q = []
        for i, p in enumerate(P):
            d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
            Q.append(p + d.cross(N[i]) * s * off)
        tube(Q, r, material, seg=6)


# ------------------------------------------------------------------------------------------------ hands, feet, lamp, hose
def glove(s, material, girth=1.0, cuff=None, curl=1.0, pad=None, cuff_len=.10, cuff_r=.046):
    """Relaxed hand. Returns a matrix at the wrist: X outward (back of the hand), Y towards the thumb, Z to the fingers."""
    wr, el = j("wrist", s), j("elbow", s)
    z = (wr - el).normalized()
    z = (z + V(0, 0, -.35)).normalized()
    y = V(0, -1, 0)
    y = (y - z * y.dot(z)).normalized()
    x = y.cross(z) * s
    x = x if x.x * s > 0 else -x
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = wr
    g = girth
    P = lambda a, b, c: m @ V(a, b, c)  # noqa: E731
    obs = [loft([(P(0, 0, -.045), .030 * g, .030 * g), (P(0, 0, 0), .024 * g, .031 * g), (P(.001, -.002, .040), .019 * g, .042 * g), (P(0, -.002, .078), .017 * g, .045 * g),
                 (P(-.003, -.002, .096), .013 * g, .040 * g)], material, seg=24, axis_up=tuple(x), power=2.4)]
    # loft's local Y follows axis_up, so the second radius is the thickness: swap by building with y as up
    for o in obs:
        S.parts[S.current]["objs"].remove(o)
        D.objects.remove(o)
    obs = [loft([(P(0, 0, -.045), .031 * g, .030 * g), (P(0, 0, 0), .031 * g, .024 * g), (P(.001, -.002, .040), .042 * g, .019 * g), (P(0, -.002, .078), .045 * g, .0175 * g),
                 (P(-.003, -.002, .098), .040 * g, .013 * g)], material, seg=24, axis_up=tuple(x), power=2.4)]
    for i, (yy, L, r) in enumerate(((.031, .070, .0105), (.010, .078, .0108), (-.012, .073, .0104), (-.032, .058, .0092))):
        c = curl * (.30 + .10 * i)
        p = V(-.001, yy, .088)
        pts = [(p, r * 1.05)]
        a = .12
        for k, f in enumerate((.42, .32, .26)):
            a += c * (.55 if k == 0 else 1.0)
            p = p + V(-math.sin(a), 0, math.cos(a)) * L * f * 1.05
            pts.append((p, r * (1 - .06 * (k + 1))))
        obs.append(loft([(m @ q, w * g, w * g) for q, w in pts], material, seg=14, axis_up=(.1, 1, .1)))
        obs.append(ball(m @ pts[-1][0], pts[-1][1] * g, material, seg=14))
    t = [(V(-.004, .022, .018), .0145), (V(-.012, .046, .044), .0135), (V(-.020, .056, .072), .0118), (V(-.026, .056, .096), .0104)]
    obs.append(loft([(m @ q, w * g, w * g) for q, w in t], material, seg=14, axis_up=(.1, 1, .1)))
    obs.append(ball(m @ t[-1][0], t[-1][1] * g, material, seg=14))
    ob = refine(fuse(obs, .0036, material, smooth=3))
    if pad:                                                    # knuckle and finger guards
        for i, yy in enumerate((.031, .010, -.012, -.032)):
            q = Matrix.Translation(P(.0125 * g, yy * g, .090)) @ m.to_3x3().to_4x4()
            obox(q, (0, 0, 0), (.010, .017 * g, .024), pad, .004)
            q = Matrix.Translation(P(.006 * g, yy * g, .120)) @ m.to_3x3().to_4x4() @ Matrix.Rotation(-.35 * curl, 4, "Y")
            obox(q, (0.003, 0, 0), (.007, .015 * g, .020), pad, .003)
        obox(m, (.021 * g, -.001, .048), (.008, .058 * g, .046), pad, .005)
    if cuff:
        d = (el - wr).normalized()
        a = wr - d * .012
        lathe([(cuff_r * .74, 0), (cuff_r * .80, -.004), (cuff_r * .84, .006), (cuff_r * .92, cuff_len * .5), (cuff_r, cuff_len * .92), (cuff_r * 1.03, cuff_len), (cuff_r * .98, cuff_len + .003),
               (cuff_r * .90, cuff_len - .004)], a, d, cuff, seg=48, angle=40)
    return m, ob


def boot(s, material, sole="rubber", top=.30, girth=1.0, toe=None, length=.292, width=1.0, chunk=1.0, voxel=.0052, shaft=None):
    """Boot with a lugged sole. Returns its surface as a Limb from the ankle upward."""
    an, kn = j("ankle", s), j("knee", s)
    ax = an.x
    out = s * .012
    y0 = an.y + .072                                         # heel
    g = girth
    H = .030 * chunk
    ys = [(0, .030, .040, .050), (.10, .037, .052, .056), (.30, .038, .058, .064), (.52, .041, .054, .054), (.72, .047, .046, .040), (.88, .043, .040, .032), (.97, .030, .034, .024), (1.0, .015, .030, .014)]
    f = []
    for t, w, zc, h in ys:
        y = y0 - t * length
        f.append((V(ax + out * t * 2.2, y, H + zc * .92), w * g * width, h * (.92 + .08 * g)))
    obs = [loft(f, material, seg=32, axis_up=(0, 0, 1), power=2.5)]
    k = lambda z: an.lerp(kn, (z - an.z) / (kn.z - an.z))  # noqa: E731
    sh = [(V(ax, an.y + .004, .055 + H * .3), .044 * g, .052 * g), (V(ax, an.y + .004, .105), .043 * g, .050 * g), (V(ax, an.y + .004, .15), .045 * g, .050 * g)]
    z = .20
    while z < top:
        sh.append((k(z) + V(0, .006, 0), .050 * g * (1 + (z - .2) * .55), .054 * g * (1 + (z - .2) * .55)))
        z += .05
    sh.append((k(top) + V(0, .006, 0), .051 * g * (1 + (top - .2) * .55), .055 * g * (1 + (top - .2) * .55)))
    if shaft:
        sh = [(c, a * shaft(c.z), b * shaft(c.z)) for c, a, b in sh]
    obs.append(loft(sh, material, seg=32))
    ob = refine(fuse(obs, voxel, material, smooth=4))
    # sole: outline from the foot, with lugs
    side = [(w * g * width + .006, y0 + .006 - t * (length + .012), out * t * 2.2) for t, w, _, _ in ys]
    L = [(ax + o - w, y) for w, y, o in side] + [(ax + o + w, y) for w, y, o in reversed(side)]
    L = rounded(L, 2)
    prism(L, H * .62, sole, axis="z", at=H * .69, bevel=.003)
    prism([(ax + (x - ax) * 1.02, y) for x, y in L], .005, sole, axis="z", at=H * .98, bevel=.0015)
    n = 9
    for i in range(n):
        t = (i + .5) / n
        if .40 < t < .50:
            continue
        w = np.interp(t, [q[0] for q in ys], [q[1] for q in ys]) * g * width + .008
        y, o = y0 - t * length, out * t * 2.2
        for e in SIDES:
            box((w * .86, length / n * .62, H * .50), (ax + o + e * w * .56, y, H * .25), sole, bevel=.003)
    if toe:
        lim = Limb(V(ax + out * 1.3, y0 - .52 * length, H + .026), V(ax + out * 2.2, y0 - 1.0 * length, H + .026), tree(ob), front=(0, 0, 1), reach=.09, nt=24, na=48, t0=-.1, t1=.96)
        Plate(lim, [(-128, .28), (-128, .86), (-60, .95), (60, .95), (128, .86), (128, .28), (0, .12)], toe, gap=.001, thick=.004, soft=2)
    return Limb(an + V(0, .004, 0), kn, tree(ob), reach=.13, t0=0, t1=(top - an.z) / (kn.z - an.z) * .985), ob


def lamp(m, k=1.0):
    """The player's small blue shoulder light."""
    obox(m, (0, 0, .006 * k), (.046 * k, .060 * k, .012 * k), "gunmetal", .003)
    obox(m, (0, 0, .015 * k), (.034 * k, .046 * k, .012 * k), "led_blue", .005)
    for x in (-1, 1):
        obox(m, (x * .0205 * k, 0, .016 * k), (.004, .052 * k, .012 * k), "gunmetal", .001)


def ribbed_hose(pts, r, material="rubber", ring=None, res=14, pitch=.011):
    path = smooth_path(pts, res)
    tube(path, r * .86, material, seg=16)
    L, acc = 0, 0
    for a, b in zip(path, path[1:]):
        d = (b - a).length
        while acc <= L + d:
            p = a.lerp(b, (acc - L) / d)
            torus(p, b - a, r * .84, r * .20, ring or material, seg=18, rseg=6)
            acc += pitch
        L += d


# ------------------------------------------------------------------------------------------------ studio
def begin():
    R.begin()
    LIB["led_blue"] = dict(col="#2E8BFF", emit=3.2)


def cloth(name, col, **kw):
    """Woven or rubberised fabric."""
    LIB[name] = {**dict(col=col, rough=.86, metal=0, dust=.42, streak=.18, grain=.0016, bump=.35, rv=.08), **kw}
    return name


def studio(bg="#B9BBBB", low=1, scale=.5):
    sc = C.scene
    for m in list(D.materials):
        if m.name in LIB:
            m["low"] = low
            m.use_nodes = True
            R._build(m, scale)
    kit._cycles(64)
    sc.cycles.use_denoising = True
    sc.cycles.use_adaptive_sampling = True
    sc.cycles.adaptive_threshold = .02
    sc.cycles.max_bounces, sc.cycles.diffuse_bounces, sc.cycles.glossy_bounces = 5, 2, 3
    sc.view_settings.view_transform, sc.view_settings.look = "AgX", "AgX - Medium High Contrast"
    sc.view_settings.exposure = -.35
    w = D.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = nt.nodes["Background"]
    tc, sep, rp = N("ShaderNodeTexCoord"), N("ShaderNodeSeparateXYZ"), N("ShaderNodeValToRGB")
    L(tc.outputs["Generated"], sep.inputs[0])
    L(sep.outputs[2], rp.inputs[0])
    e = rp.color_ramp.elements
    e[0].position, e[0].color = .0, (.16, .16, .165, 1)
    e[1].position, e[1].color = .9, (.62, .65, .70, 1)
    L(rp.outputs[0], b.inputs[0])
    b.inputs[1].default_value = .55
    cam = N("ShaderNodeBackground")
    cam.inputs[0].default_value = tuple(v * 1.35 for v in kit.lin(bg)) + (1,)
    lp, ms = N("ShaderNodeLightPath"), N("ShaderNodeMixShader")
    L(lp.outputs["Is Camera Ray"], ms.inputs[0])
    L(b.outputs[0], ms.inputs[1])
    L(cam.outputs[0], ms.inputs[2])
    L(ms.outputs[0], nt.nodes["World Output"].inputs[0])
    # floor that only catches the shadow
    me = D.meshes.new("floor")
    me.from_pydata([(-30, -30, 0), (30, -30, 0), (30, 30, 0), (-30, 30, 0)], [], [(0, 1, 2, 3)])
    fl = D.objects.new("floor", me)
    sc.collection.objects.link(fl)
    fl.is_shadow_catcher = True
    rig = D.objects.new("rig", None)
    sc.collection.objects.link(rig)
    for name, pos, size, e, col in (("key", (-2.2, -3.0, 3.0), 1.6, 190, (1, .96, .90)), ("fill", (3.0, -2.2, 1.6), 2.4, 60, (.86, .93, 1)),
                                    ("rimL", (-2.4, 2.6, 2.6), 1.2, 150, (.90, .95, 1)), ("rimR", (2.6, 2.4, 2.2), 1.2, 120, (.95, .97, 1))):
        l = D.lights.new(name, "AREA")
        l.shape, l.size, l.energy, l.color = "DISK", size, e, col
        o = D.objects.new(name, l)
        o.location = pos
        o.rotation_euler = (V(0, 0, 1.0) - V(*pos)).to_track_quat("-Z", "Y").to_euler()
        o.parent = rig
        sc.collection.objects.link(o)
    return rig


def shot(path, turn=0, rise=.05, size=(900, 1300), samples=48, centre=(0, 0, .92), span=2.0, lens=85):
    """Picture from `turn` degrees round the figure (0 front, 180 back). The lights turn with the camera."""
    sc = C.scene
    a = math.radians(turn)
    rig = D.objects["rig"]
    rig.rotation_euler = (0, 0, a)
    d = V(math.sin(a), -math.cos(a), rise).normalized()
    cam = D.cameras.new("cam")
    cam.lens = lens
    cam.sensor_fit = "VERTICAL"
    cam.sensor_height = 36
    dist = span * lens / 36
    o = D.objects.new("cam", cam)
    sc.collection.objects.link(o)
    o.location = V(*centre) + d * dist
    o.rotation_euler = d.to_track_quat("Z", "Y").to_euler()
    sc.camera = o
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.cycles.samples = samples
    sc.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    D.objects.remove(o)


def save(path):
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(path), compress=True)
