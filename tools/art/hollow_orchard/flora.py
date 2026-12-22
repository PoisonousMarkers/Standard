"""Trees and plants for Hollow Orchard, in the painted storybook look (board 07 + the Visual directions mockup).

Trees are the hero assets: hand-shaped gnarled trunks, branches grown to fill a rounded Crown, and
spurs of leaves, blossom and fruit hung evenly over it. The engine
culls back faces and has no alpha cut-outs, so a "leaf card" here is a small leaf-shaped, slightly folded,
two-sided mesh. Leaves sample a painted swatch palette (generated here with loose strokes) so each leaf
gets its own shade: sunlit outer leaves are lighter, inner and lower leaves darker.

Pieces for the game (which grows its own branches so pruning can cut real limbs):
    apple_trunk           trunk + first branch orders only, baked painted bark
    leaf_cluster_<season> one twig-tip cluster of leaves (spring adds blossom), twig base at origin, pointing up
    apple, pear           single fruit with stem and a leaf
Full trees for reference and set dressing:
    apple_tree_<season>, apple_tree_tell, sapling, pear_tree, old_grove_apple, crooked_seedling

Made trees are a touch too regular (leaves that match too well, near-symmetry). The crooked seedling is the
only real, blemished plant: loose strokes, nibbled spotted leaves, a crooked stem.
The tell tree shows pale fibre and amber resin in a snapped limb (no copper: copper is held back).
"""
import math
import os
import random

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
import numpy as np
from mathutils import Matrix, Quaternion, Vector, noise

import bloom
import common as K
import paint
from common import P

D = bpy.data


def image_material(name, path, rough=0.7, sheen=0.25):
    m = K.mat(name, "#ffffff", rough=rough, sheen=sheen)
    nt = m.node_tree
    img = D.images.load(path, check_existing=True)
    it = nt.nodes.new("ShaderNodeTexImage")
    it.image = img
    nt.links.new(it.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Base Color"])
    # Previews only: Cycles turns a face black when its hand-set normal points away from the viewer.
    geo, add, unit = nt.nodes.new("ShaderNodeNewGeometry"), nt.nodes.new("ShaderNodeVectorMath"), nt.nodes.new("ShaderNodeVectorMath")
    unit.operation, add.operation = "NORMALIZE", "MULTIPLY_ADD"
    nt.links.new(geo.outputs["True Normal"], add.inputs[0])
    add.inputs[1].default_value = (1.3, 1.3, 1.3)
    nt.links.new(geo.outputs["Normal"], add.inputs[2])
    nt.links.new(add.outputs[0], unit.inputs[0])
    nt.links.new(unit.outputs[0], nt.nodes["Principled BSDF"].inputs["Normal"])
    return m


def shade_row(pos, center, radius, rnd):
    rel = pos - center
    outer = min(1.0, rel.length / max(radius, 1e-3))
    up = rel.z / max(radius, 1e-3)
    s = 0.5 * outer + 0.5 * (0.5 + 0.5 * max(-1, min(1, up))) + rnd.uniform(-0.2, 0.2)
    return max(0, min(3, int(s * 4)))


# ============================================================================= branch skeletons
def rot_away(d, angle, azimuth):
    d = d.normalized()
    perp = Quaternion(d, azimuth) @ d.orthogonal().normalized()
    return (Quaternion(perp, angle) @ d).normalized()


class Tree:
    def __init__(self, seed, trunk_h=1.0, trunk_r=0.25, scaffolds=4, depth=4, length=1.25, spread=1.25,
                 up=0.22, droop=0.22, twist=0.32, child_n=(2, 3), len_decay=0.72, rad_decay=0.6,
                 symmetric=False, seg=5, lean=0.12, fork_angle=(30, 50)):
        self.rnd = random.Random(seed)
        self.p = dict(trunk_h=trunk_h, trunk_r=trunk_r, scaffolds=scaffolds, depth=depth, length=length,
                      spread=spread, up=up, droop=droop, twist=twist, child_n=child_n, len_decay=len_decay,
                      rad_decay=rad_decay, symmetric=symmetric, seg=seg, lean=lean, fork_angle=fork_angle)
        self.branches = []   # (pts, radii, level)
        self.tips = []       # (pos, dir, level)
        self.mids = []       # (pos, dir)
        self.parent = {}     # branch index -> the branch it grew from

    def grow(self, base, d, L, r, level, parent=None):
        rnd, p = self.rnd, self.p
        sym = p["symmetric"]
        pts, radii = [Vector(base)], [r]
        cur = Vector(base)
        n = p["seg"]
        for i in range(1, n + 1):
            jit = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * p["twist"]
            if sym:
                jit *= 0.15
            bias = p["up"] - p["droop"] * (level / max(1, p["depth"])) ** 1.5
            d = (d + jit + Vector((0, 0, bias))).normalized()
            cur = cur + d * (L / n)
            pts.append(cur.copy())
            radii.append(r * (1 - 0.42 * i / n))
        me = len(self.branches)
        self.parent[me] = parent
        self.branches.append((pts, radii, level))
        if level >= p["depth"]:
            self.tips.append((cur.copy(), d.copy(), level))
            return
        if level >= p["depth"] - 1:
            for k in range(2, n):
                self.mids.append((pts[k].copy(), (pts[k] - pts[k - 1]).normalized()))
        kmin, kmax = p["child_n"]
        k = kmin if sym else rnd.randint(kmin, kmax)
        a0, a1 = p["fork_angle"]
        for c in range(k):
            idx = n if (c == 0 or sym) else rnd.randint(max(2, n // 2), n - 1)
            az = 2 * math.pi * c / k + (0.0 if sym else rnd.uniform(-0.7, 0.7)) + level * 0.9
            ang = math.radians(a0 if c == 0 else a1) * (1 if sym else rnd.uniform(0.8, 1.2))
            self.grow(pts[idx], rot_away(d, ang, az), L * p["len_decay"] * (1 if sym else rnd.uniform(0.82, 1.12)),
                      radii[idx] * p["rad_decay"], level + 1, me)

    def snap(self, i, keep):
        """Break branch i off after `keep` points: everything that grew from it goes too."""
        gone = {i}
        while True:
            more = {k for k, up in self.parent.items() if up in gone} - gone
            if not more:
                break
            gone |= more
        pts, radii, lvl = self.branches[i]
        self.branches = [(pts[:keep], radii[:keep], lvl) if k == i else b
                         for k, b in enumerate(self.branches) if k == i or k not in gone]
        return pts, radii

    def build(self):
        p, rnd = self.p, self.rnd
        sym = p["symmetric"]
        lean = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), 0)).normalized() * p["lean"] if not sym else Vector()
        h, tr = p["trunk_h"], p["trunk_r"]
        pts = [Vector((0, 0, -0.05))]
        for i in range(1, 6):
            t = i / 5
            wob = Vector((math.sin(t * 5.1 + h) * 0.05, math.cos(t * 4.3) * 0.05, 0)) * (0 if sym else 1)
            pts.append(Vector((0, 0, h * t)) + lean * t * h + wob)
        self.branches.append((pts, [tr * 1.35, tr * 1.08, tr, tr * 0.95, tr * 0.9, tr * 0.86], 0))
        for i in range(6):
            a = 2 * math.pi * i / 6 + (0 if sym else rnd.uniform(-0.3, 0.3))
            dd = Vector((math.cos(a), math.sin(a), 0))
            L = tr * (2.0 if sym else rnd.uniform(1.55, 2.1))
            self.branches.append(([Vector((0, 0, tr * 2.0)), dd * tr * 0.8 + Vector((0, 0, tr * 0.6)),
                                   dd * L + Vector((0, 0, -tr * 0.38))], [tr * 0.62, tr * 0.6, tr * 0.34], 0))
        s = p["scaffolds"]
        for i in range(s):
            az = 2 * math.pi * i / s + (0 if sym else rnd.uniform(-0.35, 0.35))
            d = Vector((math.cos(az) * p["spread"], math.sin(az) * p["spread"], 1.0)).normalized()
            base = pts[-1] if (i % 2 == 0 or sym) else pts[-2]
            self.grow(base, d, p["length"] * (1 if sym else rnd.uniform(0.9, 1.1)), tr * 0.68, 1)
        return self

    def wood(self, material, name="wood", max_level=99, gnarl=0.25, fused=2, tris=7000):
        """The trunk and the first `fused` branch orders melt into one sculpted form; thinner branches stay tubes."""
        thick, thin = [], []
        for i, (pts, radii, lvl) in enumerate(self.branches):
            if lvl > max_level:
                continue
            res = 12 if lvl <= 1 else (8 if lvl <= 2 else 6)
            if lvl > max(2, fused):
                thin.append(limb(f"{name}{i}", pts, [max(0.011, r) for r in radii] if gnarl else radii, material, 6 if lvl == 3 else 4))
                continue
            (thick if lvl <= fused and gnarl else thin).append(K.tube(f"{name}{i}", pts, radii, material, res=res))
        if thick:
            body = K.join(thick, name + "_body")
            m = body.modifiers.new("fuse", "REMESH")
            m.mode, m.voxel_size = "VOXEL", self.p["trunk_r"] * 0.12
            m = body.modifiers.new("soften", "SMOOTH")
            m.factor, m.iterations = 0.5, 6
            body = K.apply_mods(body)
            body.data.materials.clear()
            body.data.materials.append(material)
            tr = self.p["trunk_r"]
            for v in body.data.vertices:            # broad ridges running up the trunk, knots where they cross
                s = 0.25 / tr
                n = noise.fractal(v.co * Vector((6, 6, 0.9)) * s, 0.6, 2.0, 2) + 0.5 * noise.noise(v.co * 3.1 * s)
                v.co += v.normal * n * tr * gnarl * 0.42 * (1.0 if v.co.z < self.p["trunk_h"] else 0.45)
            body.data.update()
            m = body.modifiers.new("thin", "DECIMATE")
            m.ratio = min(1.0, tris / max(1, K.tri_count(body)))
            body = K.apply_mods(body)
            thin.insert(0, body)
        ob = K.join(thin, name)
        K.set_smooth(ob, True)
        return ob


def limb(name, pts, radii, material, sides):
    """A thin branch: one ring of `sides` corners per point, closed to a tip."""
    bm = bmesh.new()
    rings = []
    a = (pts[1] - pts[0]).orthogonal().normalized()
    for i, (p, r) in enumerate(zip(pts, radii)):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        a = (a - d * a.dot(d)).normalized()
        rings.append([bm.verts.new(p + (Quaternion(d, 2 * math.pi * k / sides) @ a) * r) for k in range(sides)])
    for q0, q1 in zip(rings, rings[1:]):
        for k in range(sides):
            bm.faces.new((q0[k], q0[(k + 1) % sides], q1[(k + 1) % sides], q1[k]))
    tip = bm.verts.new(pts[-1] + d * radii[-1] * 1.5)
    for k in range(sides):
        bm.faces.new((rings[-1][k], rings[-1][(k + 1) % sides], tip))
    return K.obj_from_bm(name, bm, material, smooth=True)


class Crown:
    """The rounded outline a tree is grown to fill: a lathe shape, half width `width(t)` at height share t.
    Branches that run past it are bent back inside, and the leaves are hung evenly over it."""

    def __init__(self, tree, z0, z1, R, shape, sym=0):
        self.z0, self.z1, self.R, self.shape, self.sym = z0, z1, R, shape, sym
        tips = [t[0] for t in tree.tips]
        self.axis = Vector() if sym else sum(tips, Vector()) / len(tips)
        self.axis.z = 0
        top = [b for b in tree.branches if b[2] == 0][0][0][-1]
        for (pts, _, lvl) in tree.branches:
            if lvl:
                for i, p in enumerate(pts):
                    pts[i] = self.fit(p, top)
        ends = {}
        for (pts, _, lvl) in tree.branches:
            if lvl >= tree.p["depth"]:
                ends[tuple(round(c, 4) for c in pts[-1])] = (pts[-1], (pts[-1] - pts[-2]).normalized(), lvl)
        tree.tips = list(ends.values())

    def width(self, t):
        t = max(0.0, min(1.0, t))
        for (t0, w0), (t1, w1) in zip(self.shape, self.shape[1:]):
            if t <= t1:
                k = (t - t0) / (t1 - t0)
                return self.R * (w0 + (w1 - w0) * k)
        return self.R * self.shape[-1][1]

    def fit(self, p, top):
        def ease(q, a=0.62, lim=0.93):
            return q if q < a else a + (lim - a) * math.tanh((q - a) / (lim - a))
        t = (p.z - self.z0) / (self.z1 - self.z0)
        t2 = ease(t) if t > 0 else t
        rel = Vector((p.x - self.axis.x, p.y - self.axis.y, 0))
        w = self.width(t2)
        q = rel.length / w
        k = ease(q) / q if q > 1e-6 else 1.0
        near = min(1.0, max(0.0, (p - top).length / (0.3 * self.R)))      # the forks stay where they left the trunk
        k = 1.0 + (k - 1.0) * near
        return Vector((self.axis.x + rel.x * k, self.axis.y + rel.y * k, self.z0 + t2 * (self.z1 - self.z0)))

    def spots(self, n, inset, rnd, billow=0.34):
        """n places spread evenly over the crown (inset 1 = on its outline): (position, outward, t)."""
        steps = 60
        area = [0.0]
        for i in range(steps):
            a, b = i / steps, (i + 1) / steps
            wa, wb = self.width(a), self.width(b)
            area.append(area[-1] + (wa + wb) / 2 * math.hypot((b - a) * (self.z1 - self.z0), wb - wa))
        sym = self.sym or 1
        out = []
        for i in range(n // sym):
            want = (i + 0.5) / (n // sym) * area[-1]
            k = next(j for j in range(steps) if area[j + 1] >= want)
            t = (k + (want - area[k]) / (area[k + 1] - area[k])) / steps
            az = i * 2.399963 / (1 if sym == 1 else sym) + (0 if self.sym else rnd.uniform(-0.12, 0.12))
            for s in range(sym):
                a = az + 2 * math.pi * s / sym
                d = Vector((math.cos(a), math.sin(a), 0))
                slope = (self.width(t - 0.03) - self.width(t + 0.03)) / (0.06 * (self.z1 - self.z0))
                w = self.width(t) * inset
                z = self.z0 + (0.5 + (t - 0.5) * (inset if t > 0.5 else 1.0)) * (self.z1 - self.z0)
                if not self.sym:                    # boughs: the outline swells and sinks, and opens here and there
                    at = Vector((d.x * 1.5, d.y * 1.5, t * 2.6 + self.R))
                    if inset == 1.0 and noise.noise(at * 1.7 + Vector((5, 0, 0))) < -0.42:
                        continue
                    w *= 1 + billow * noise.noise(at) + rnd.uniform(-0.09, 0.05)
                    z += rnd.uniform(-0.1, 0.1)
                p = Vector((self.axis.x, self.axis.y, z)) + d * w
                out.append((p, (d + Vector((0, 0, max(-0.9, min(3.0, slope))))).normalized(), t))
        return out


# ============================================================================= materials
def bark_material(name="bark", real=False):
    """Bark in chunky brush patches: warm tan where the light falls, grey-violet brown in the furrows."""
    m = K.mat(name, "#58463a", rough=0.92)
    paint.recipe(m, [("#332a28", ("noise", 7, 0.47, 0.54, (1, 1, 0.16), 3), 0.85),
                     ("#7a5c40", ("noise", 8, 0.52, 0.58, (1, 1, 0.16), 5), 0.8),
                     ("#9c7b54", ("noise", 13, 0.58, 0.63, (1, 1, 0.2), 9), 0.65),
                     ("#4c434a", ("noise", 9, 0.57, 0.63, (1, 1, 0.15), 14), 0.5),
                     ("#62643c", ("mul", ("z", 0.5, 0.0), ("noise", 4, 0.56, 0.63, (1, 1, 1), 2)), 0.5)],
                 var=0.12, scale=3, streak=(1, 1, 0.3), grain=0.1, grain_scale=22,
                 strokes=0.42 if real else 0.36, stroke_scale=6, even=not real, lift=0.12)
    return m


def bake_wood(ob, name, res=1024):
    if not bloom.DETAIL:       # distance models take their wood from the full one (lods.py)
        paint.bake_atlas(ob, name, os.path.join(K.OUT, "textures"), res=res)
    return ob


def fruit_mats():
    return (K.mat("apple_red", "#b01616", rough=0.38), K.mat("apple_blush", "#be2a1c", rough=0.38),
            K.mat("apple_stem", "#4a3523", rough=0.9))


def apple_mesh(name, r, loc, material, stem_mat, rot_z=0.0, leaf_mat=None, pear=False, seg=14):
    if pear:
        prof = [(0.0, 0.02 * r), (r * 0.5, 0.03 * r), (r * 0.95, 0.35 * r), (r * 0.95, 0.75 * r), (r * 0.7, 1.15 * r),
                (r * 0.5, 1.55 * r), (r * 0.42, 1.85 * r), (r * 0.18, 2.05 * r), (0.0, 2.08 * r)]
        top = 2.05 * r
    else:
        prof = [(0.0, 0.03 * r), (r * 0.45, 0.02 * r), (r * 0.9, 0.25 * r), (r * 1.0, 0.6 * r), (r * 0.93, 1.0 * r),
                (r * 0.58, 1.26 * r), (r * 0.18, 1.18 * r), (0.0, 1.08 * r)]
        top = 1.05 * r
    if seg > 14:   # hero fruit: a finer profile so baked AO stays smooth
        # Catmull-Rom through the profile points so the outline curves instead of kinking
        fine = []
        pts = [prof[0]] + prof + [prof[-1]]
        for i in range(1, len(pts) - 2):
            p0, p1, p2, p3 = pts[i - 1], pts[i], pts[i + 1], pts[i + 2]
            for k in range(4):
                t = k / 4
                fine.append(tuple(0.5 * (2 * p1[j] + (-p0[j] + p2[j]) * t + (2 * p0[j] - 5 * p1[j] + 4 * p2[j] - p3[j]) * t * t
                                         + (-p0[j] + 3 * p1[j] - 3 * p2[j] + p3[j]) * t ** 3) for j in (0, 1)))
        prof = [(max(0.0, r), z) for r, z in fine] + [prof[-1]]
    parts = [K.set_smooth(K.lathe(name, prof, seg=seg, material=material), True, 85),
             K.cyl(name + "_s", r * 0.07, r * 0.05, r * 0.5, loc=(0, 0, top), rot=(14, 0, 0), material=stem_mat, seg=5)]
    if leaf_mat:
        parts.append(K.sphere(name + "_l", r * 0.55, loc=(r * 0.35, 0, top + r * 0.35), scale=(1.0, 0.42, 0.07),
                              rot=(0, -25, 20), material=leaf_mat, seg=10, rings=5))
    a = K.join(parts, name)
    a.matrix_world = K.T(loc, (0, 0, rot_z))
    return a


# ============================================================================= whole trees
SEASONS = {
    "spring": dict(leaf="spring", spurs=(320, 70), flowers=0.62),
    "summer": dict(leaf="summer", spurs=(340, 80), apples=44),
    "autumn": dict(leaf="autumn", spurs=(260, 40), n_leaf=6, apples=34, fallen=14),
    "winter": dict(leaf=None, snow=True),
}
# half width of the crown at each share of its height
DOME = ((0.0, 0.74), (0.1, 0.9), (0.25, 1.0), (0.42, 1.0), (0.6, 0.93), (0.76, 0.76), (0.88, 0.54), (0.96, 0.3), (1.0, 0.1))
PYRAMID = ((0.0, 0.5), (0.06, 0.82), (0.16, 1.0), (0.3, 0.94), (0.5, 0.74), (0.7, 0.5), (0.86, 0.29), (0.96, 0.14), (1.0, 0.05))


def crown_center(tree):
    pts = [t[0] for t in tree.tips]
    c = sum(pts, Vector()) / len(pts)
    return c, max((q - c).length for q in pts)


def _made(regular, seed, rnd):
    """Made trees repeat one hand of leaves everywhere; real ones never do."""
    return random.Random(seed) if regular else rnd


def foliage_for(tree, leafkey, name, rnd, density=1.0, regular=True, leaf_scale=1.0, nibble=0.0, loose=1.0,
                blemish=False, tip_spurs=5, mid_spurs=1, radius=0.3, fine=False):
    """Leaves on a small plant: spurs on short twigs round every branch tip and along the last branch
    orders. Returns [leaves, twigs]. (Whole trees use crown_foliage.)"""
    tex = os.path.join(K.OUT, "textures")
    seed = sum(map(ord, name))
    pal = bloom.leaf_atlas(leafkey, os.path.join(tex, f"{name}_leaves.png"), random.Random(seed), loose, blemish)
    cen, cr = crown_center(tree)
    low = cen - Vector((0, 0, cr * 0.35))
    leaves = bloom.Cards(name + "_leaves", image_material(f"{name}_leaf", pal, rough=1.0, sheen=0.0), low)
    twigs = []
    L = 0.17 * leaf_scale

    def row(p):
        return shade_row(p, cen, cr, rnd)

    def add(p, d, rr, r2, n_leaf):
        q = p + rr
        if rr.length > 0.05:
            twigs.append((p, p + rr * 0.55 + Vector((0, 0, 0.02)), q))
        bloom.spur(leaves, None, q, (rr.normalized() + d * 0.5 + (q - low).normalized() * 0.8), r2, row,
                   n_leaf=n_leaf, L=L, fine=fine, nibble=nibble)

    for (p, d, lvl) in tree.tips:
        r2 = _made(regular, 1234, rnd)
        u = d.orthogonal().normalized()
        for i in range(tip_spurs):
            if rnd.random() > density:
                continue
            side = Quaternion(d, i * 2.4 + 0.5) @ u
            t = i / max(1, tip_spurs - 1)
            rr = (d * (1.0 - 1.1 * t) + side * (0.25 + 0.85 * math.sin(math.pi * min(1, t + 0.15)))) * radius
            add(p, d, rr * r2.uniform(0.8, 1.1), r2, 7)
    for k, (p, d) in enumerate(tree.mids):
        r2 = _made(regular, 77 + k % 3, rnd)
        for i in range(mid_spurs):
            if rnd.random() > density:
                continue
            side = Quaternion(d, k * 2.4 + i * math.pi) @ d.orthogonal().normalized()
            add(p, d, (side + Vector((0, 0, 0.35))) * radius * r2.uniform(0.45, 0.75), r2, 6)
    return [leaves.obj(), twig_mesh(name + "_twigs", twigs, 0.006 * leaf_scale)]


def crown_foliage(tree, crown, leafkey, name, rnd, n_out, n_in, L=0.2, n_leaf=7, flowers=0.0, size=0.16,
                  reach=0.7, truss=(3, 5), apples=0, apple_r=0.058, regular=True, gap=None, extra=()):
    """Leaves, blossom and fruit hung evenly over a Crown. Every spur sits at the end of a twig from the nearest
    branch; where the nearest branch is further than `reach` the spur is drawn in to it, never left floating.
    gap: (from, to, radius), a sight line kept clear of leaves. Returns [leaves, twigs] + [blossom] + [fruit]."""
    tex = os.path.join(K.OUT, "textures")
    pal = bloom.leaf_atlas(leafkey, os.path.join(tex, f"{name}_leaves.png"), random.Random(sum(map(ord, name))))
    low = crown.axis + Vector((0, 0, crown.z0 + 0.3 * (crown.z1 - crown.z0)))
    leaves = bloom.Cards(name + "_leaves", image_material(f"{name}_leaf", pal, rough=1.0, sheen=0.0), low)
    petals = bloom.Cards(name + "_blossom", blossom_material(tex, name), low) if flowers else None
    bones = []
    for (pts, radii, lvl) in tree.branches:
        if lvl >= 2:
            for a, b in zip(pts, pts[1:]):
                bones += [a, a.lerp(b, 0.5)]
            bones.append(pts[-1])
    bones = np.array(bones)
    twigs, hung = [], []
    outer = crown.spots(n_out, 1.0, rnd)
    inner = crown.spots(n_in, 0.62, rnd) if n_in else []
    fruiting = set(rnd.sample([i for i, s in enumerate(outer) if s[2] < 0.8], apples)) if apples else ()
    for i, (q, out, t) in enumerate(outer + inner):
        shell = i < len(outer)
        r2 = random.Random(1234 + (i // (crown.sym or 1)) % 7) if regular else rnd
        gaps = np.linalg.norm(bones - np.array(q), axis=1)
        p = Vector(bones[int(gaps.argmin())])
        if (q - p).length > reach:
            q = p + (q - p).normalized() * reach
        if gap:
            a, b, clear = gap
            if (q - a.lerp(b, max(0.0, min(1.0, (q - a).dot(b - a) / (b - a).length_squared)))).length < clear:
                continue
        twigs.append((p, p.lerp(q, 0.55) + Vector((0, 0, 0.12 * (q - p).length)), q))
        flower = petals is not None and shell and rnd.random() < flowers
        size_k = rnd.uniform(0.82, 1.2)
        up = t if shell else t * 0.5

        def row(_):
            return int(4 * ((0.26 if shell else 0.05) + 0.32 * up + rnd.uniform(-0.24, 0.36)))

        bloom.spur(leaves, petals, q, out, r2, row, n_leaf=n_leaf - (2 if flower else 0), L=L * size_k,
                   n_flower=r2.randint(*truss) if flower else 0, n_bud=r2.randint(0, 1) if flower else 0, size=size, fine=False)
        if i in fruiting:
            side = Vector((out.x, out.y, 0)).normalized()
            at = q + side * (0.45 * L + rnd.uniform(0, 0.04)) + Vector((0, 0, -0.35 * L - 2 * apple_r))
            twigs.append((q, q.lerp(at, 0.5) + side * 0.03 + Vector((0, 0, 0.04)), at + Vector((0, 0, 1.15 * apple_r))))
            hung.append((at, len(hung) % 3 == 2))
    for (q, d) in extra:
        bloom.spur(leaves, None, q, d, random.Random(1234), lambda _: rnd.randint(0, 1), n_leaf=5, L=L * 0.85, fine=False, droop=1.6)
    objs = [leaves.obj(), twig_mesh(name + "_twigs", twigs, 0.03 * L, leafy=True)]
    if petals:
        objs.append(petals.obj())
    if hung:
        red, red2, stem = fruit_mats()
        objs.append(K.join([apple_mesh(f"ap{i}", apple_r, at, red2 if two else red, stem, rot_z=rnd.uniform(0, 360), seg=8)
                            for i, (at, two) in enumerate(hung)], "apple_fruit"))
    return objs


def twig_mesh(name, paths, r, leafy=False):
    """Hair-thin three-sided twigs that carry the spurs, one plain colour."""
    bm = bmesh.new()
    for pts in paths[::4] if leafy and bloom.DETAIL > 1 else paths:      # from afar the leaves hide most of them
        if bloom.DETAIL:
            pts = (pts[0], pts[-1])
        rings = []
        d = (pts[-1] - pts[0]).normalized()
        a = d.orthogonal().normalized()
        for i, p in enumerate(pts):
            k = r * (1 - 0.3 * i)
            rings.append([bm.verts.new(p + (Quaternion(d, j * 2.0944) @ a) * k) for j in range(3)])
        for q0, q1 in zip(rings, rings[1:]):
            for j in range(3):
                bm.faces.new((q0[j], q0[(j + 1) % 3], q1[(j + 1) % 3], q1[j]))
    return K.obj_from_bm(name, bm, K.mat("twig", "#57422c", rough=0.95), smooth=True)


def blossom_material(tex, name):
    pal = bloom.petal_atlas(os.path.join(tex, f"{name}_petals.png"), random.Random(31))
    return image_material(f"{name}_blossom", pal, rough=1.0, sheen=0.0)


def apple_tree(season="summer", seed=11, tell=False, old=False, regular=True):
    S = SEASONS[season]
    rnd = random.Random(seed + 5)
    kw = dict(depth=4)
    if old:
        kw = dict(trunk_h=1.6, trunk_r=0.8, scaffolds=6, depth=4, length=2.1, spread=1.3, twist=0.05,
                  child_n=(2, 2), symmetric=True, up=0.2, droop=0.18, len_decay=0.74, lean=0.0)
    tree = Tree(seed, **kw).build()
    if old:
        crown = Crown(tree, 2.7, 7.5, 4.45, DOME, sym=6)
    else:
        crown = Crown(tree, 1.3, 4.35, 2.0, DOME)
    tag = f"apple_{season}{'_old' if old else ''}{'_tell' if tell else ''}"
    broken = snap_limb(tree) if tell else None
    bark = bark_material()
    wood = tree.wood(bark, "apple_wood", gnarl=0.3 if not old else 0.2)
    bake_wood(wood, tag + "_bark", res=2048 if old else 1024)
    objs = [wood]
    extra = {}
    if tell:
        parts, clear, ends = tree_tell(tree, wood, broken, rnd)
        parts = K.join(parts, "tell_parts")
        bake_wood(parts, tag + "_break", res=1024)
        objs.append(parts)
        extra = dict(gap=clear, extra=ends)
    if S["leaf"]:
        out, inn = (468, 60) if old else S["spurs"]
        objs += crown_foliage(tree, crown, S["leaf"], tag, rnd, out, inn, L=0.4 if old else 0.215,
                              n_leaf=6 if old else S.get("n_leaf", 7), flowers=S.get("flowers", 0) * (0.7 if old else 1),
                              size=0.32 if old else 0.165, truss=(2, 4) if old else (3, 5), reach=1.5 if old else 0.75, apples=S.get("apples", 0),
                              regular=regular, **extra)
    else:       # bare: only the fine twigs the leaves hung on
        bones = [(p, (b - a).normalized()) for (pts, _, lvl) in tree.branches if lvl >= 3 for a, b, p in zip(pts, pts[1:], pts[1:])]
        twigs = []
        for i, (p, d) in enumerate(bones):
            side = Quaternion(d, i * 2.4) @ d.orthogonal().normalized()
            q = p + (d * 0.8 + side + Vector((0, 0, 0.25))).normalized() * rnd.uniform(0.16, 0.34)
            twigs.append((p, p.lerp(q, 0.5) + d * 0.02, q))
        objs.append(twig_mesh(tag + "_twigs", twigs, 0.009))
    if S.get("fallen"):
        red, red2, stem = fruit_mats()
        fall = []
        ground = min(v.co.z for v in wood.data.vertices) + 0.03        # the roots are the lowest part of the model
        for i in range(S["fallen"]):
            a, rr = rnd.uniform(0, 2 * math.pi), rnd.uniform(0.6, 2.2)
            ap = apple_mesh(f"fa{i}", 0.056, (math.cos(a) * rr, math.sin(a) * rr, 0.05), red, stem,
                            rot_z=rnd.uniform(0, 360), seg=8)
            ap.rotation_euler.x = math.radians(rnd.uniform(50, 100))
            bpy.context.view_layer.update()
            ap.location.z += ground - min((ap.matrix_world @ v.co).z for v in ap.data.vertices)
            fall.append(ap)
        bpy.context.view_layer.update()
        objs.append(K.join(fall, "apple_fallen"))
    if S.get("snow"):
        snow = K.mat("snow", P["winter_snow"], rough=0.6, sheen=0.3)
        paint.recipe(snow, [("#c9d6e3", ("nz", 0.6, 0.1), 0.7)], var=0.05, strokes=0.1)
        caps = []
        for i, (pts, radii, lvl) in enumerate(tree.branches):
            if lvl < 1 or lvl > 3:
                continue
            for k in range(1, len(pts)):
                a, b = pts[k - 1], pts[k]
                if (b - a).normalized().z > 0.75:
                    continue
                rr = (radii[k - 1] + radii[k]) / 2
                caps.append(K.tube(f"sn{i}_{k}", [a + Vector((0, 0, rr * 0.8)), b + Vector((0, 0, rr * 0.8))],
                                   [rr * 0.6, rr * 0.5], snow, res=6))
        if caps:
            sn = K.join(caps, "apple_snow")
            bake_wood(sn, tag + "_snow", res=512)
            objs.append(sn)
    return objs


TELL_VIEW = Vector((-0.21, -0.98, 0))      # the side the hint is read from


def snap_limb(tree):
    """Breaks off the main limb that stands best clear of the trunk for the reader. Returns its (points, radii) as grown."""
    across = Vector((-TELL_VIEW.y, TELL_VIEW.x, 0))

    def score(i):
        pts, _, lvl = tree.branches[i]
        return abs(pts[3].dot(across)) + pts[3].dot(TELL_VIEW) if lvl == 1 else -9
    return tree.snap(max(range(len(tree.branches)), key=score), 4)


def broken_end(name, at, d, r, material, rnd, teeth=0.1, n=13):
    """Torn wood: a pale collar that starts inside the bark and ends in uneven splinters round a hollow."""
    bm = bmesh.new()
    u = d.orthogonal().normalized()
    rings = []
    for back, wide in ((-0.05, 0.9), (0.012, 0.99), (None, 0.84)):
        ring = []
        for k in range(n):
            side = Quaternion(d, 2 * math.pi * k / n) @ u
            s = back if back is not None else 0.015 + teeth * (0.15 + 0.85 * rnd.random() ** 1.6) * (1 if k % 2 else 0.35)
            ring.append(bm.verts.new(at + d * s + side * r * wide * rnd.uniform(0.95, 1.03)))
        rings.append(ring)
    for q0, q1 in zip(rings, rings[1:]):
        for k in range(n):
            bm.faces.new((q0[k], q0[(k + 1) % n], q1[(k + 1) % n], q1[k]))
    mid = bm.verts.new(at + d * 0.012)
    for k in range(n):
        bm.faces.new((rings[-1][k], rings[-1][(k + 1) % n], mid))
    return K.obj_from_bm(name, bm, material, smooth=False)


def tree_tell(tree, wood, broken, rnd):
    """A snapped limb: pale fibre and amber resin in the break (no copper), the broken piece hanging
    by fibres, and a too-straight pale seam up the trunk. Everything is set on the sculpted wood by ray, so it
    touches whatever shape the bark took. Returns parts, the space to keep clear of leaves, and where the
    hanging piece still has some."""
    fibre = K.mat("tell_fibre", "#e6d3a6", rough=0.7)
    paint.recipe(fibre, [("#c9ad78", ("noise", 40, 0.5, 0.6, (1, 1, 0.1)), 0.5)], even=True, strokes=0.1)
    resin = K.mat("tell_resin", "#d08a1e", rough=0.2)
    paint.recipe(resin, [("#f0b84a", ("nz", 0.3, 0.9), 0.6)], even=True, strokes=0.08)
    pts, radii = broken
    d = (pts[3] - pts[2]).normalized()
    at, _ = K.surface_point(wood, pts[3] + d * 0.6, -d)
    if at is None or (at - pts[3]).length > 0.2:
        at = pts[3].copy()
    u = d.orthogonal().normalized()
    wide = []
    for k in range(8):                              # how thick the sculpted stump is just behind its end
        side = Quaternion(d, k * math.pi / 4) @ u
        hit, _ = K.surface_point(wood, at - d * 0.07 + side * 0.4, -side)
        if hit is not None and (hit - (at - d * 0.07)).length < radii[3] * 2:
            wide.append((hit - (at - d * 0.07)).length)
    r = max(0.6 * radii[3], sorted(wide)[len(wide) // 2] if wide else radii[3])
    face = at - d * 0.035
    out = [broken_end("snap_face", face, d, r * 1.06, fibre, rnd, teeth=0.2, n=17)]
    down = (Vector((0, 0, -1)) - d * d.dot(Vector((0, 0, -1)))).normalized()
    out.append(K.sphere("snap_core", r * 0.5, loc=face + d * 0.03 + down * r * 0.2, scale=(1, 1, 0.7), material=resin, seg=10, rings=6))
    for k, (side, drop, size) in enumerate(((0.0, 0.0, 0.3), (0.5, -0.045, 0.2), (-0.45, 0.02, 0.17), (0.1, -0.085, 0.15))):
        across = d.cross(down)
        out.append(K.sphere(f"snap_bead{k}", r * size, loc=face + d * 0.025 + down * r * 0.98 + across * r * side + Vector((0, 0, drop)),
                            scale=(1, 1, 1.7), material=resin, seg=8, rings=6))
    # the broken piece hangs from the lower rim, its torn end up
    side = Vector((d.x, d.y, 0)).normalized()
    top = face + d * 0.07 + down * r * 1.0 + Vector((0, 0, -0.09)) + side * r * 0.6
    line = [top, top + side * 0.07 + Vector((0, 0, -0.3)), top + side * 0.06 + Vector((0, 0, -0.62)), top - side * 0.02 + Vector((0, 0, -0.92))]
    limb_bark = bark_material("bark_limb")
    out.append(K.tube("snap_limb", line, [r * 0.86, r * 0.74, r * 0.56, r * 0.26], limb_bark, res=8))
    out.append(broken_end("snap_face2", top + Vector((0, 0, -0.01)), (line[0] - line[1]).normalized(), r * 0.88, fibre, rnd, teeth=0.13, n=15))
    ends = []
    for k, (j, a) in enumerate(((1, 0.6), (2, 2.9), (2, -1.0), (3, 1.4))):
        o = Vector((math.cos(a), math.sin(a), -0.75)).normalized()
        e = line[j] + o * (0.3 if j < 3 else 0.16)
        out.append(limb(f"snap_twig{k}", [line[j], line[j].lerp(e, 0.5) + Vector((0, 0, 0.02)), e], [r * 0.26, r * 0.17, r * 0.08], limb_bark, 5))
        ends.append((e, o))
    rim = face + d * 0.02 + down * r * 0.8
    for i in range(9):                              # the fibres that still hold it
        o = d.cross(down) * r * rnd.uniform(-0.6, 0.6)
        p1 = top + o * 0.8 + side * r * rnd.uniform(-0.5, 0.3)
        p0 = rim + o
        out.append(limb(f"snap_h{i}", [p0, p0.lerp(p1, 0.5) + d * rnd.uniform(0.0, 0.03), p1 + Vector((0, 0, -0.02))],
                        [0.007, 0.0045, 0.006], fibre, 4))
    # the seam: one plumb line up the bark, straight however the trunk swells
    seam = K.mat("tell_seam", "#e2d6bb", rough=0.6)
    axis = tree.branches[0][0]
    line, z = [], 0.12
    while z < axis[-1].z + 0.12:
        c = next((a.lerp(b, (z - a.z) / (b.z - a.z)) for a, b in zip(axis, axis[1:]) if a.z <= z <= b.z), axis[-1])
        c = Vector((axis[2].x, axis[2].y, z)) if abs(c.x - axis[2].x) < 0.1 else c
        hit, _ = K.surface_point(wood, c + TELL_VIEW * 1.5, -TELL_VIEW)
        if hit is not None and (hit - c).length < 0.6:
            line.append(hit + TELL_VIEW * 0.002)
        z += 0.03
    out.append(limb("bark_seam", line, [0.0075] * len(line), seam, 4))
    return out, (at + Vector((0, 0, -0.1)), at + TELL_VIEW * 1.8 + Vector((0, 0, 0.15)), 0.8), ends


# ============================================================================= other plants
def sapling(seed=4):
    rnd = random.Random(seed)
    tree = Tree(seed, trunk_h=0.55, trunk_r=0.025, scaffolds=3, depth=2, length=0.45, spread=0.9, up=0.4,
                droop=0.05, twist=0.2, lean=0.03).build()
    wood = tree.wood(bark_material("sapling_bark"), "sapling_wood", gnarl=0.0)
    bake_wood(wood, "sapling_bark", res=512)
    fol = foliage_for(tree, "spring", "sapling", rnd, tip_spurs=2, radius=0.12, leaf_scale=0.6, fine=True)
    wood_m = K.mat("stake", "#8a6d4c", rough=0.9)
    paint.recipe(wood_m, [("#5d4632", ("noise", 8, 0.5, 0.6, (1, 1, 0.15), 1), 0.7)], stroke_scale=30, strokes=0.4)
    tie = K.mat("tie", "#c9b98a", rough=0.9)
    stake = K.cyl("stake", 0.018, 0.016, 1.15, loc=(0.06, 0.0, -0.1), material=wood_m, seg=8)
    ring = K.torus("tie", 0.045, 0.006, loc=(0.035, 0, 0.5), scale=(1, 0.6, 0.5), material=tie)
    soil = K.mat("soil", "#4b3a2c", rough=1.0)
    paint.recipe(soil, [("#6b5440", ("noise", 12, 0.5, 0.6), 0.6)], stroke_scale=20, strokes=0.4)
    mound = K.lathe("soil", [(0.0, 0.025), (0.22, 0.018), (0.3, 0.0)], seg=24, material=soil)
    K.displace_noise(mound, 0.006, 20, seed=2)
    ground = K.join([stake, ring, mound], "sapling_ground")
    bake_wood(ground, "sapling_ground", res=512)
    return [wood, *fol, ground]


def leader(tree, top):
    """A pear keeps one straight stem to the top, with shorter and shorter limbs set round it."""
    rnd, base = tree.rnd, tree.branches[0][0][-1]
    r = tree.p["trunk_r"] * 0.8
    pts = [base + Vector((0.05 * math.sin(i * 1.3), 0.05 * math.cos(i * 1.7) - 0.05, (top - base.z) * i / 6)) for i in range(7)]
    me = len(tree.branches)
    tree.parent[me] = None
    tree.branches.append((pts, [r * (1 - 0.13 * i) for i in range(7)], 1))
    for i in range(1, 7):
        for k in range(3):
            a = i * 1.1 + k * 2.094 + rnd.uniform(-0.3, 0.3)
            d = Vector((math.cos(a), math.sin(a), 0.75 + 0.12 * i)).normalized()
            tree.grow(pts[i], d, 1.05 - 0.13 * i, r * (0.5 - 0.055 * i), 3)


def pear_tree(seed=23):
    rnd = random.Random(seed)
    tree = Tree(seed, trunk_h=0.85, trunk_r=0.17, scaffolds=6, depth=4, length=1.0, spread=0.8, up=0.3,
                droop=0.12, twist=0.2, len_decay=0.78, fork_angle=(20, 42))
    tree.build()
    leader(tree, 3.9)
    crown = Crown(tree, 0.95, 4.75, 1.4, PYRAMID)
    wood = tree.wood(bark_material("pear_bark"), "pear_wood", gnarl=0.2)
    bake_wood(wood, "pear_bark")
    fol = crown_foliage(tree, crown, "pear", "pear", rnd, 250, 60, L=0.17, n_leaf=7, reach=0.6)

    pm = K.mat("pear_fruit", "#b6b34a", rough=0.55)
    stem = K.mat("apple_stem", "#4a3523", rough=0.9)
    fruit = []
    twigs = []
    spots = crown.spots(26, 1.0, rnd)
    ends = [t[0] for t in tree.tips] + [m[0] for m in tree.mids]
    for i, (q, d, t) in enumerate(spots):
        if t > 0.85:
            continue
        p = min(ends, key=lambda e: (e - q).length)
        q = p + (q - p).normalized() * min(0.6, (q - p).length) + Vector((d.x, d.y, 0)) * 0.05
        twigs.append((p, p.lerp(q, 0.55) + Vector((0, 0, 0.06)), q))
        fruit.append(apple_mesh(f"pr{i}", 0.043, q - Vector((0, 0, 2.25 * 0.043)), pm, stem, rot_z=rnd.uniform(0, 360), pear=True, seg=8))
    return [wood, *fol, twig_mesh("pear_stalks", twigs, 0.005), K.join(fruit, "pear_fruit")]


def crooked_seedling(seed=9):
    """The only real plant: crooked, leaning, nibbled spotted leaves, loose visible strokes."""
    rnd = random.Random(seed)
    bark = bark_material("seedling_bark", real=True)
    pts = [Vector((0, 0, -0.02)), Vector((0.02, 0.0, 0.08)), Vector((0.06, -0.02, 0.15)), Vector((0.05, -0.05, 0.24)),
           Vector((0.1, -0.06, 0.31)), Vector((0.08, -0.04, 0.38))]
    stem = K.tube("seedling_stem", pts, [0.009, 0.008, 0.007, 0.006, 0.005, 0.004], bark, res=6)
    br_end = pts[3] + Vector((-0.1, 0.03, 0.06))
    br = K.tube("seedling_br", [pts[3], pts[3] + Vector((-0.06, 0.01, 0.05)), br_end], [0.004, 0.0035, 0.003],
                bark, res=6)
    soil = K.mat("soil_real", "#4b3a2c", rough=1.0)
    paint.recipe(soil, [("#6b5440", ("noise", 12, 0.5, 0.6), 0.6), ("#2f241b", ("noise", 25, 0.55, 0.62), 0.6)],
                 stroke_scale=40, strokes=0.45)
    mound = K.lathe("seedling_soil", [(0.0, 0.035), (0.04, 0.032), (0.075, 0.016), (0.1, 0.0)], seg=28, material=soil)
    K.displace_noise(mound, 0.006, 30, seed=2)
    pebble_m = K.mat("pebble", "#8f8a80", rough=0.8)
    paint.recipe(pebble_m, [], stroke_scale=200, strokes=0.4)
    pebbles = [K.ico(f"pb{i}", rnd.uniform(0.008, 0.016), loc=(math.cos(a) * 0.085, math.sin(a) * 0.085, 0.006),
                     scale=(1.2, 1, 0.6), material=pebble_m, sub=1) for i, a in enumerate([0.3, 1.9, 2.4, 4.4])]
    rest = K.join([stem, br, mound] + pebbles, "seedling_body")
    paint.STYLE["stroke_scale"] = 60.0
    bake_wood(rest, "seedling_body", res=512)
    paint.STYLE["stroke_scale"] = 9.0
    pal = bloom.leaf_atlas("seedling", os.path.join(K.OUT, "textures", "seedling_leaves.png"), random.Random(5), 1.8, True)
    fol = bloom.Cards("seedling_leaves", image_material("seedling_leaf", pal, rough=1.0, sheen=0.0), (0.05, -0.03, 0.05),
                      soft=0.45)
    anchors = [(pts[5], Vector((0.2, 0.3, 1))), (pts[4], Vector((1, -0.2, 0.3))), (pts[3], Vector((-0.6, 0.4, 0.4))),
               (br_end, Vector((-1, 0.2, 0.5))), (pts[2], Vector((0.4, -1, 0.4))), (pts[4], Vector((-0.5, 0.8, 0.6))),
               (br_end, Vector((-0.4, -0.6, 0.6)))]
    for i, (p, d) in enumerate(anchors):
        along = d.normalized() + Vector((rnd.uniform(-0.3, 0.3), rnd.uniform(-0.3, 0.3), -0.35 - 0.2 * (i % 2)))
        M = bloom.frame(Vector(p), along, Vector((0, 0, 1)) - d * 0.3) @ Matrix.Rotation(rnd.uniform(-0.6, 0.6), 4, "Y")
        L = rnd.uniform(0.055, 0.085)
        bloom.leaf(fol, M, L, L * rnd.uniform(0.6, 0.72), (rnd.randrange(4), rnd.randrange(1, 4)), rnd,
                   nibble=(1, 0.5) if i in (1, 4) else None)
    return [rest, fol.obj()]


# ============================================================================= pieces for the game
def piece_trunk():
    tree = Tree(11, depth=4).build()
    wood = tree.wood(bark_material(), "apple_trunk", max_level=2, gnarl=0.25)
    bake_wood(wood, "apple_trunk_bark")
    return [wood]


def piece_cluster(season):
    """A branch end for the game to hang on its own trees: a forked twig with a spur on every fork."""
    def build():
        rnd = random.Random(8)
        S = SEASONS[season]
        tex = os.path.join(K.OUT, "textures")
        name = f"leaf_cluster_{season}"
        low = Vector((0, 0, -0.12))
        pal = bloom.leaf_atlas(S["leaf"], os.path.join(tex, name + "_leaves.png"), random.Random(7))
        leaves = bloom.Cards(name, image_material(f"cluster_{season}_leaf", pal, rough=1.0, sheen=0.0), low)
        petals = bloom.Cards("cluster_blossom", blossom_material(tex, name), low) if season == "spring" else None
        stem = [Vector((0, 0, -0.04)), Vector((0.02, 0.01, 0.17)), Vector((0.0, 0.03, 0.36))]
        ends = [(0.0, 0.0, 0.43)]
        for i in range(9):                              # forks spiral up the twig, lower ones wide and drooping
            a, t = i * 2.4 + 0.4, i / 8
            rr = (0.42 - 0.2 * t) * rnd.uniform(0.85, 1.12)
            ends.append((math.cos(a) * rr, math.sin(a) * rr, 0.02 + 0.36 * t + rnd.uniform(-0.05, 0.05)))
        for i, (rr, z) in enumerate(((0.3, -0.2), (0.24, -0.34), (0.27, -0.1))):     # and a few trail back along the bough
            a = i * 2.2 + 1.5
            ends.append((math.cos(a) * rr, math.sin(a) * rr, z))
        n_leaf = {"spring": 6, "summer": 7, "autumn": 6}[season]
        twigs = [tuple(stem)]
        for i, e in enumerate(ends):
            e = Vector(e)
            z = min(0.34, max(0.0, e.z - 0.08))
            root = stem[0].lerp(stem[1], (z + 0.04) / 0.21) if z < 0.17 else stem[1].lerp(stem[2], (z - 0.17) / 0.19)
            if i:
                twigs.append((root, root.lerp(e, 0.55) + Vector((0, 0, 0.03)), e))
            d = (e - root).normalized() * 0.8 + (e - low).normalized()
            flower = petals is not None and i % 2 == 0
            size_k = rnd.uniform(0.85, 1.18)
            bloom.spur(leaves, petals, e, d, rnd, lambda p: int(4 * (0.3 + 0.55 * p.z + rnd.uniform(-0.25, 0.38))),
                       n_leaf=n_leaf - (1 if flower else 0), L=0.18 * size_k, n_flower=(3 if i % 4 else 2) if flower else 0,
                       n_bud=(i // 2) % 3 if flower else 0, size=0.165, droop=0.9)
        return [leaves.obj(), twig_mesh("twig", twigs, 0.009)] + ([petals.obj()] if petals else [])
    return build


def piece_fruit(pear=False):
    def build():
        if pear:
            m = K.mat("pear_fruit", "#b6b34a", rough=0.55)
            paint.recipe(m, [("#c9813a", ("mul", ("nx", 0.2, 0.9), ("z", 0.02, 0.06)), 0.5),
                             ("#8a8a3a", ("spots", 400, 0.08, False), 0.5)], stroke_scale=120, var=0.08)
        else:
            m = K.mat("apple_red", "#b8372a", rough=0.42)
            paint.recipe(m, [("#e0a240", ("mul", ("nx", -0.2, -0.9), ("z", 0.02, 0.07)), 0.6),
                             ("#f2d27a", ("spots", 500, 0.07, False), 0.45),
                             ("#7a1f1a", ("noise", 60, 0.5, 0.6, (1, 1, 0.2)), 0.4)], stroke_scale=120, var=0.08)
        stem = K.mat("apple_stem", "#4a3523", rough=0.9)
        leaf = K.mat("fruit_leaf", "#4F7A3A", rough=0.7)
        paint.recipe(leaf, [("#86ad57", ("nz", 0.2, 0.9), 0.6)], stroke_scale=200)
        return [apple_mesh("pear" if pear else "apple", 0.04, (0, 0, 0), m, stem, leaf_mat=leaf, pear=pear, seg=32)]
    return build


# ============================================================================= registry
def _tree(season, **kw):
    return lambda: apple_tree(season, **kw)


CAM_TREE = dict(view=(1.0, -1.3, 0.42))
NP = dict(paint=False, group="trees")
TIP = dict(ground=False, stage=dict(floor_z=-0.55), **NP)      # hung on a branch tip: the origin must stay at the twig's foot


def piece_blossom(n):
    """A single blossom (n=1) or a truss of n with buds and a few leaves, facing up (+Y in glTF)."""
    def build():
        rnd = random.Random(21 + n)
        tex = os.path.join(K.OUT, "textures")
        name = "blossom" if n == 1 else "blossom_spray"
        petals = bloom.Cards(name, blossom_material(tex, name), (0, 0, -0.1), soft=0.6)
        if n == 1:
            bloom.flower(petals, Matrix.Translation((0, 0, 0.01)), 0.18, rnd, blush=0.4)
            return [petals.obj()]
        pal = bloom.leaf_atlas("spring", os.path.join(tex, name + "_leaves.png"), random.Random(7))
        leaves = bloom.Cards(name + "_leaves", image_material(name + "_leaf", pal, rough=1.0, sheen=0.0), (0, 0, -0.1))
        bloom.spur(leaves, petals, Vector((0, 0, 0.0)), Vector((0, 0, 1)), rnd, lambda p: rnd.randint(1, 3),
                   n_leaf=5, L=0.13, n_flower=n, n_bud=2, size=0.145, droop=0.45)
        return [petals.obj(), leaves.obj()]
    return build


MODELS = {
    "apple_tree_spring": dict(build=_tree("spring"), cam=CAM_TREE, note="Apple tree in blossom, ~4.5 m.", **NP),
    "apple_tree_summer": dict(build=_tree("summer"), cam=CAM_TREE, note="Apple tree fruiting, summer.", **NP),
    "apple_tree_autumn": dict(build=_tree("autumn"), cam=CAM_TREE, note="Autumn colour and windfalls.", **NP),
    "apple_tree_winter": dict(build=_tree("winter"), cam=CAM_TREE, note="Bare winter tree with snow.", **NP),
    "apple_tree_tell": dict(build=_tree("summer", tell=True), cam=dict(view=(-0.3, -1.4, 0.35)), **NP,
                            note="Hint: a snapped limb shows pale fibre and amber resin; a too-straight bark seam."),
    "old_grove_apple": dict(build=_tree("spring", seed=3, old=True), cam=CAM_TREE, **NP,
                            note="The Old Grove apple: enormous, old, and too perfect (symmetric)."),
    "sapling": dict(build=sapling, note="Young staked apple whip in a soil ring.", **NP),
    "pear_tree": dict(build=pear_tree, cam=CAM_TREE, note="Upright pear tree with fruit.", **NP),
    "crooked_seedling": dict(build=crooked_seedling, cam=dict(view=(1, -1.3, 0.7)), **NP,
                             note="The only real plant: crooked, nibbled and spotted, loose strokes."),
    "apple_trunk": dict(build=piece_trunk, note="Game piece: trunk + first two branch orders.", **NP),
    "leaf_cluster_spring": dict(build=piece_cluster("spring"), note="Game piece: leaf cluster with blossom.", **TIP),
    "leaf_cluster_summer": dict(build=piece_cluster("summer"), note="Game piece: leaf cluster.", **TIP),
    "leaf_cluster_autumn": dict(build=piece_cluster("autumn"), note="Game piece: leaf cluster.", **TIP),
    "apple": dict(build=piece_fruit(False), note="Game piece: one apple with stem and leaf.", group="trees"),
    "pear": dict(build=piece_fruit(True), note="Game piece: one pear with stem and leaf.", group="trees"),
    "blossom": dict(build=piece_blossom(1), cam=dict(view=(0.6, -1.0, 1.4)), **NP,
                    note="Game piece: one cupped five-petal blossom, white blushed with pink, gold-tipped stamens."),
    "blossom_spray": dict(build=piece_blossom(5), cam=dict(view=(0.6, -1.0, 1.4)), **TIP,
                          note="Game piece: a truss of five blossoms with buds and leaves, for branch tips in spring."),
}
