"""Trees and plants for Hollow Orchard, in the painted storybook look (board 07 + the Visual directions mockup).

Trees are the hero assets: hand-shaped gnarled trunks, grown branches and layered leaf cards. The engine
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

import common as K
import paint
from common import P

D = bpy.data


# ============================================================================= painted swatch palettes
def _paint_swatch(rnd, w, h, base, tip, rib, loose=1.0, spots=0):
    """One leaf swatch: gradient base->tip along v, a pale midrib, loose brush dabs."""
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    v = yy / (h - 1)
    u = xx / (w - 1)
    base, tip, rib = (np.array(c, np.float32) for c in (base, tip, rib))
    img = base[None, None, :] * (1 - v[..., None]) + tip[None, None, :] * v[..., None]
    edge = np.abs(u - 0.5) * 2
    img *= (1.0 - 0.18 * edge ** 2)[..., None]
    ribm = np.clip(1 - np.abs(u - 0.5) / 0.035, 0, 1) * (v > 0.05) * (v < 0.92)
    img = img * (1 - 0.55 * ribm[..., None]) + rib[None, None, :] * 0.55 * ribm[..., None]
    for _ in range(int(14 * loose)):
        cx, cy = rnd.uniform(0, w), rnd.uniform(0, h)
        rx, ry = rnd.uniform(0.08, 0.2) * w, rnd.uniform(0.04, 0.09) * h
        ang = rnd.uniform(-0.9, 0.9) + (0.6 if cx > w / 2 else -0.6)
        ca, sa = math.cos(ang), math.sin(ang)
        dx, dy = xx - cx, yy - cy
        d = ((dx * ca + dy * sa) / rx) ** 2 + ((-dx * sa + dy * ca) / ry) ** 2
        m = np.clip(1.4 - d, 0, 1) ** 0.6 * 0.5
        k = rnd.choice((1.12, 1.18, 0.86, 0.9, 1.05))
        warm = np.array((1.04, 1.0, 0.9) if k > 1 else (0.94, 0.98, 1.06), np.float32)
        img = img * (1 - m[..., None]) + np.clip(img * k * warm, 0, 1) * m[..., None]
    for _ in range(spots):
        cx, cy, r = rnd.uniform(0.2, 0.8) * w, rnd.uniform(0.2, 0.85) * h, rnd.uniform(0.03, 0.07) * w
        d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2) / r
        m = np.clip(1.2 - d, 0, 1)
        img = img * (1 - m[..., None]) + np.array((0.33, 0.22, 0.1), np.float32) * m[..., None]
    return np.clip(img, 0, 1)


def _hexf(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))


def _shade(c, k, warm=0.0):
    r, g, b = c
    return (min(1, r * k * (1 + warm)), min(1, g * k), min(1, b * k * (1 - warm)))


# leaf palettes: 4x4 cells, row 0 = darkest (inner/under), row 3 = lightest (sunlit top)
LEAF_SETS = {
    "spring": ("#4c7a37", "#7fae55", "#b4d486"),
    "summer": ("#33572a", "#4F7A3A", "#8db65a"),
    "autumn": None,
    "pear": ("#405f30", "#5f8a42", "#a0bd63"),
    "seedling": ("#5d7f3c", "#7e9f4e", "#b4c77a"),
}


def leaf_palette(key, path, seed=1, loose=1.0, blemish=False):
    rnd = random.Random(seed)
    cell = 128
    img = np.zeros((cell * 4, cell * 4, 3), np.float32)
    for row in range(4):
        t = row / 3
        for col in range(4):
            if key == "autumn":
                hue = [_hexf("#b8432b"), _hexf("#d9862f"), _hexf("#e3b04a"), _hexf("#8d7a3a")][col]
                base = _shade(hue, 0.6 + 0.42 * t)
            else:
                dark, mid, light = (_hexf(c) for c in LEAF_SETS[key])
                if t < 0.5:
                    base = tuple(dark[i] + (mid[i] - dark[i]) * t * 2 for i in range(3))
                else:
                    base = tuple(mid[i] + (light[i] - mid[i]) * (t - 0.5) * 2 for i in range(3))
                base = _shade(base, rnd.uniform(0.94, 1.05), rnd.uniform(-0.03, 0.06))
            tip = _shade(base, 1.1, 0.04)
            root = _shade(base, 0.84, -0.02)
            rib = _shade(base, 1.3, 0.1)
            sw = _paint_swatch(rnd, cell, cell, root, tip, rib, loose=loose,
                               spots=(rnd.randint(1, 3) if blemish and rnd.random() < 0.6 else 0))
            img[row * cell:(row + 1) * cell, col * cell:(col + 1) * cell] = sw
    from PIL import Image
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray((img[::-1] * 255).astype(np.uint8)).save(path)   # flip: UV v=0 is the image bottom
    return path


def image_material(name, path, rough=0.7, sheen=0.25):
    m = K.mat(name, "#ffffff", rough=rough, sheen=sheen)
    nt = m.node_tree
    img = D.images.load(path, check_existing=True)
    it = nt.nodes.new("ShaderNodeTexImage")
    it.image = img
    nt.links.new(it.outputs["Color"], nt.nodes["Principled BSDF"].inputs["Base Color"])
    return m


# ============================================================================= leaves
PROFILE = [(0.0, 0.0), (0.88, 0.32), (0.72, 0.68), (0.0, 1.0)]


def leaf_bm(bm, uvl, M, L, W, cell, fold=0.18, curl=0.12, nibble=None, matidx=0):
    """Append one two-sided folded leaf to bm. M: placement (blade along +Y, face +Z). cell: (col, row)."""
    c0, r0 = cell
    eps = 0.08

    def uv(x, y):
        u = 0.5 + x / W
        v = y / L
        return ((c0 + eps + u * (1 - 2 * eps)) / 4, (r0 + eps + v * (1 - 2 * eps)) / 4)

    def co(x, y):
        z = -fold * abs(x) + curl * L * (y / L) ** 2
        return M @ Vector((x, y, -z))

    rib = [(0.0, y * L) for (_, y) in PROFILE]
    sides = []
    for s in (-1, 1):
        row = []
        for (x, y) in PROFILE:
            xx = s * x * W / 2
            if nibble and s == nibble[0] and abs(y - nibble[1]) < 0.15:
                xx *= 0.4
            row.append((xx, y * L))
        sides.append(row)
    n = len(PROFILE)
    for side in sides:
        for flip in (False, True):
            nv = (M.to_3x3() @ Vector((0, 0, 1))).normalized() * (-0.0007 if flip else 0.0)
            rv = [bm.verts.new(co(*p) + nv) for p in rib]
            sv = [rv[0]] + [bm.verts.new(co(*side[i]) + nv) for i in range(1, n - 1)] + [rv[-1]]
            for i in range(n - 1):
                quad = [rv[i], rv[i + 1], sv[i + 1], sv[i]]
                uvs = [uv(*rib[i]), uv(*rib[i + 1]), uv(*side[i + 1]), uv(*side[i])]
                # remove duplicated corner verts (base / tip are shared)
                q, qu = [], []
                for v, u in zip(quad, uvs):
                    if v not in q:
                        q.append(v)
                        qu.append(u)
                if len(q) < 3:
                    continue
                # orient so the front faces +Z of the leaf frame (back side reversed)
                a = (q[1].co - q[0].co).cross(q[2].co - q[0].co)
                want = M.to_3x3() @ Vector((0, 0, 1 if not flip else -1))
                if a.dot(want) < 0:
                    q.reverse()
                    qu.reverse()
                try:
                    f = bm.faces.new(q)
                except ValueError:
                    continue
                f.material_index = matidx
                f.smooth = True
                for loop, u in zip(f.loops, qu):
                    loop[uvl].uv = u


def leaf_frame(pos, out, rnd, droop=0.45, spin=1.0):
    """Matrix placing a leaf at pos, blade heading roughly along `out`, face tilted toward the sky."""
    out = Vector(out).normalized()
    d = (out + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * 0.6
         + Vector((0, 0, -droop))).normalized()
    up = Vector((0, 0, 1))
    side = d.cross(up)
    if side.length < 1e-3:
        side = Vector((1, 0, 0))
    side.normalize()
    face = side.cross(d).normalized()
    if face.z < 0:
        face = -face
        side = -side
    q = Quaternion(d, rnd.uniform(-0.7, 0.7) * spin)
    side, face = q @ side, q @ face
    return Matrix(((side.x, d.x, face.x, pos.x), (side.y, d.y, face.y, pos.y), (side.z, d.z, face.z, pos.z),
                   (0, 0, 0, 1)))


class Foliage:
    def __init__(self, name, material):
        self.name = name
        self.material = material
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.count = 0

    def leaf(self, M, L, W, cell, **kw):
        leaf_bm(self.bm, self.uv, M, L, W, cell, **kw)
        self.count += 1

    def obj(self):
        return K.obj_from_bm(self.name, self.bm, self.material, smooth=True)


def shade_row(pos, center, radius, rnd):
    rel = pos - center
    outer = min(1.0, rel.length / max(radius, 1e-3))
    up = rel.z / max(radius, 1e-3)
    s = 0.5 * outer + 0.5 * (0.5 + 0.5 * max(-1, min(1, up))) + rnd.uniform(-0.2, 0.2)
    return max(0, min(3, int(s * 4)))


def cluster(fol, tip, d, rnd, n=34, radius=0.32, L=0.12, W=0.064, center=None, crown_r=2.0, regular=False,
            nibble=0.0):
    """A twig-tip spray of leaves around `tip`, heading along d. Made (regular) clusters repeat exactly."""
    d = Vector(d).normalized()
    if center is None:
        center = tip - Vector((0, 0, 1))
    r2 = random.Random(1234) if regular else rnd
    for i in range(n):
        a = r2.uniform(0, 2 * math.pi)
        z = r2.uniform(-0.7, 1.0)
        rr = math.sqrt(max(0.0, 1 - z * z)) * r2.uniform(0.35, 1.0)
        pos = tip + Vector((math.cos(a) * rr, math.sin(a) * rr, z)) * radius + d * radius * 0.3
        out = (pos - tip).normalized() * 0.7 + d * 0.3 + (pos - center).normalized() * 0.4
        M = leaf_frame(pos, out, r2)
        row = shade_row(pos, center, crown_r, rnd)
        s = r2.uniform(0.82, 1.15)
        nb = (rnd.choice((-1, 1)), rnd.uniform(0.3, 0.7)) if nibble and rnd.random() < nibble else None
        fol.leaf(M, L * s, W * s, (r2.randrange(4), row), nibble=nb)
    return fol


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

    def grow(self, base, d, L, r, level):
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
                      radii[idx] * p["rad_decay"], level + 1)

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
            L = tr * (2.2 if sym else rnd.uniform(1.8, 2.8))
            self.branches.append(([Vector((0, 0, 0.45)), dd * tr * 0.9 + Vector((0, 0, 0.12)),
                                   dd * L + Vector((0, 0, -0.06))], [tr * 0.55, tr * 0.42, tr * 0.12], 0))
        s = p["scaffolds"]
        for i in range(s):
            az = 2 * math.pi * i / s + (0 if sym else rnd.uniform(-0.35, 0.35))
            d = Vector((math.cos(az) * p["spread"], math.sin(az) * p["spread"], 1.0)).normalized()
            base = pts[-1] if (i % 2 == 0 or sym) else pts[-2]
            self.grow(base, d, p["length"] * (1 if sym else rnd.uniform(0.9, 1.1)), tr * 0.68, 1)
        return self

    def wood(self, material, name="wood", max_level=99, gnarl=0.25):
        objs = []
        for i, (pts, radii, lvl) in enumerate(self.branches):
            if lvl > max_level:
                continue
            res = 12 if lvl <= 1 else (8 if lvl <= 2 else 6)
            objs.append(K.tube(f"{name}{i}", pts, radii, material, res=res))
        ob = K.join(objs, name)
        if gnarl:
            me = ob.data
            for v in me.vertices:
                n = noise.fractal(v.co * Vector((5, 5, 1.6)), 0.6, 2.0, 3)
                thick = min(1.0, (abs(v.co.x) + abs(v.co.y)) * 4 + 0.3) if v.co.z < 1.5 else 0.6
                v.co += v.normal * n * 0.035 * gnarl * 4 * thick
            me.update()
        K.set_smooth(ob, True)
        return ob


# ============================================================================= materials
def bark_material(name="bark", real=False):
    m = K.mat(name, P["bark"], rough=0.92)
    paint.recipe(m, [("#3e2a1c", ("noise", 6, 0.48, 0.6, (1, 1, 0.12), 3), 0.85),
                     ("#8b7660", ("mul", ("nz", 0.2, 0.9), ("noise", 5, 0.5, 0.6, (1, 1, 0.3), 5)), 0.55),
                     ("#9a8f78", ("noise", 3.5, 0.55, 0.62, (1, 1, 0.4), 9), 0.45),
                     ("#7d8a4e", ("mul", ("ny", 0.1, 0.7), ("noise", 2.5, 0.55, 0.62, (1, 1, 1), 8)), 0.65),
                     ("#a7b26a", ("mul", ("z", 0.6, 0.0), ("noise", 4, 0.58, 0.64, (1, 1, 1), 2)), 0.5)],
                 var=0.12, scale=3, streak=(1, 1, 0.2), grain=0.14, grain_scale=28,
                 strokes=0.4 if real else 0.3, stroke_scale=7, even=not real, lift=0.2)
    return m


def bake_wood(ob, name, res=1024):
    paint.bake_atlas(ob, name, os.path.join(K.OUT, "textures"), res=res)
    return ob


def fruit_mats():
    return (K.mat("apple_red", "#b8372a", rough=0.42), K.mat("apple_blush", "#d0702e", rough=0.42),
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


def blossom_mats():
    return (K.mat("blossom_pink", P["spring_blossom"], rough=0.6, sheen=0.5),
            K.mat("blossom_white", "#fbf2ee", rough=0.6, sheen=0.5),
            K.mat("blossom_eye", "#e5c04a", rough=0.6))


def blossom_bm(bm, M, size, rnd, regular=False):
    """Five-petal apple blossom as a two-sided star disc facing M's +Z (slots: 0 pink, 1 white, 2 centre)."""
    pet_i = 0 if rnd.random() < 0.55 else 1
    up = (M.to_3x3() @ Vector((0, 0, 1))).normalized()
    rim = []
    # five rounded petals: notch, shoulder, tip, shoulder (20 rim points)
    shape = [(-0.63, 0.2), (-0.34, 0.43), (0.0, 0.52), (0.34, 0.43)]
    turn = rnd.uniform(0, 1.2)
    for p in range(5):
        jit = 0 if regular else rnd.uniform(-0.06, 0.06)
        for da, rr in shape:
            a = turn + 2 * math.pi * p / 5 + da + jit
            r = size * rr * (1 if regular else rnd.uniform(0.93, 1.05))
            rim.append(M @ Vector((math.cos(a) * r, math.sin(a) * r, 0.16 * size * (r / size))))
    for flip in (False, True):
        off = -up * (0.0006 if flip else 0)
        c = bm.verts.new(M @ Vector((0, 0, 0.02 * size)) + off)
        vs = [bm.verts.new(p + off) for p in rim]
        nr = len(vs)
        for k in range(nr):
            tri = [c, vs[k], vs[(k + 1) % nr]]
            f = bm.faces.new(tri)
            if (f.normal.dot(up) < 0) != flip:
                f.normal_flip()
            f.material_index = pet_i
            f.smooth = True
    # small raised yellow centre
    cen = [bm.verts.new(M @ Vector((math.cos(2 * math.pi * k / 5) * size * 0.09,
                                    math.sin(2 * math.pi * k / 5) * size * 0.09, 0.03 * size))) for k in range(5)]
    top = bm.verts.new(M @ Vector((0, 0, 0.07 * size)))
    for k in range(5):
        f = bm.faces.new([cen[k], cen[(k + 1) % 5], top])
        if f.normal.dot(up) < 0:
            f.normal_flip()
        f.material_index = 2


# ============================================================================= whole trees
SEASONS = {
    "spring": dict(leaf="spring", blossom=True, apples=0, density=0.85),
    "summer": dict(leaf="summer", blossom=False, apples=40, density=1.0),
    "autumn": dict(leaf="autumn", blossom=False, apples=24, density=0.6, fallen=14),
    "winter": dict(leaf=None, blossom=False, apples=0, density=0.0, snow=True),
}


def crown_center(tree):
    pts = [t[0] for t in tree.tips]
    c = sum(pts, Vector()) / len(pts)
    return c, max((q - c).length for q in pts)


def foliage_for(tree, leafkey, name, rnd, density=1.0, regular=True, leaf_scale=1.0, nibble=0.0, loose=1.0,
                blemish=False, n_tip=22, n_mid=9, radius=0.36):
    pal = leaf_palette(leafkey, os.path.join(K.OUT, "textures", f"{name}_leaves.png"),
                       seed=sum(map(ord, name)), loose=loose, blemish=blemish)
    lm = image_material(f"{name}_leaf", pal, rough=0.72, sheen=0.08)
    fol = Foliage(name + "_leaves", lm)
    cen, cr = crown_center(tree)
    for (p, d, lvl) in tree.tips:
        if rnd.random() < density:
            cluster(fol, p, d, rnd, n=n_tip, radius=radius, L=0.2 * leaf_scale, W=0.11 * leaf_scale,
                    center=cen, crown_r=cr, regular=regular, nibble=nibble)
    for (p, d) in tree.mids:
        if rnd.random() < density:
            cluster(fol, p, d, rnd, n=n_mid, radius=radius * 0.75, L=0.18 * leaf_scale, W=0.1 * leaf_scale,
                    center=cen, crown_r=cr, regular=regular, nibble=nibble)
    return fol.obj()


def crown_core(tree, name, leafkey, shrink=0.55, radius=0.36):
    """An inner painted leaf mass that fills the gaps between leaf cards, so the crown reads full and
    deep from a distance (cheap: a few thousand triangles)."""
    cen, cr = crown_center(tree)
    E = [dict(t="BALL", co=tuple(p - d * radius * 0.5 - (p - cen).normalized() * radius * 0.35), r=radius * 0.9,
              stiff=1.5) for (p, d, _) in tree.tips]
    E += [dict(t="BALL", co=tuple(p - (p - cen).normalized() * radius * 0.3), r=radius * 0.85, stiff=1.5)
          for (p, d) in tree.mids[::2]]
    ob = K.metaballs(name + "_core", E, res=0.12, thresh=0.6)
    K.displace_noise(ob, 0.08, 2.5, seed=3, octaves=2)
    ob = K.decimate(ob, 4000)
    if leafkey == "autumn":
        dark, mid, light = "#6e2e1c", "#9a5424", "#c0822e"
    else:
        dark, mid, light = {"spring": ("#2f5a22", "#4f8a2e", "#78b443"), "summer": ("#1f4418", "#35672a", "#5d9234"),
                            "pear": ("#2a4a20", "#3f6a2c", "#6a9a3a")}[leafkey]
    m = K.mat(name + "_core", mid, rough=0.85)
    paint.recipe(m, [(dark, ("max", ("nz", 0.0, -0.7), ("noise", 2.5, 0.5, 0.6, (1, 1, 1), 4)), 0.85),
                     (light, ("mul", ("nz", 0.4, 0.95), ("noise", 3.0, 0.45, 0.6, (1, 1, 1), 6)), 0.7)],
                 var=0.12, ao=0.9, strokes=0.3, stroke_scale=5, even=True, lift=0.1)
    ob.data.materials.clear()
    ob.data.materials.append(m)
    bake_wood(ob, name + "_core", res=512)
    return ob


def add_blossom(tree, rnd, name, count=260, regular=True, size=1.0):
    """Blossom sprays on the outside of the crown: small bunches of 3-5 flowers, as in the mockup."""
    bm = bmesh.new()
    cen, cr = crown_center(tree)
    sources = list(tree.tips) * 2 + [(p, d, 0) for (p, d) in tree.mids]
    n = 0
    while n < count:
        p, d, _ = rnd.choice(sources)
        a = rnd.uniform(0, 2 * math.pi)
        outward = (p - cen).normalized()
        base = p + (outward * 1.0 + Vector((math.cos(a), math.sin(a), rnd.uniform(-0.2, 0.9))) * 0.5) * \
            rnd.uniform(0.32, 0.55) * size
        k = rnd.randint(3, 5)
        for j in range(k):
            jitter = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-0.6, 1))) * 0.09 * size
            pos = base + jitter
            face = ((pos - cen).normalized() + Vector((0, 0, 0.5)) +
                    Vector((rnd.uniform(-0.4, 0.4), rnd.uniform(-0.4, 0.4), 0))).normalized()
            M = Matrix.Translation(pos) @ face.to_track_quat("Z", "Y").to_matrix().to_4x4()
            blossom_bm(bm, M, rnd.uniform(0.16, 0.21) * size, rnd, regular=regular)
            n += 1
    ob = K.obj_from_bm(name + "_blossom", bm, None, smooth=True)
    for m in blossom_mats():
        ob.data.materials.append(m)
    return ob


def apple_tree(season="summer", seed=11, tell=False, old=False, regular=True):
    S = SEASONS[season]
    rnd = random.Random(seed + 5)
    kw = dict(depth=4)
    if old:
        kw = dict(trunk_h=1.6, trunk_r=0.8, scaffolds=6, depth=4, length=2.1, spread=1.3, twist=0.05,
                  child_n=(2, 2), symmetric=True, up=0.2, droop=0.18, len_decay=0.74, lean=0.0)
    tree = Tree(seed, **kw).build()
    tag = f"apple_{season}{'_old' if old else ''}{'_tell' if tell else ''}"
    bark = bark_material()
    wood = tree.wood(bark, "apple_wood", gnarl=0.3 if not old else 0.2)
    bake_wood(wood, tag + "_bark", res=2048 if old else 1024)
    objs = [wood]
    if S["leaf"]:
        objs.append(foliage_for(tree, S["leaf"], tag, rnd, density=S["density"], regular=regular,
                                leaf_scale=1.7 if old else 1.0, radius=0.72 if old else 0.38,
                                n_tip=60 if old else 32, n_mid=14 if old else 11))
    if S["blossom"]:
        objs.append(add_blossom(tree, rnd, tag, count=750 if old else 640, size=1.6 if old else 1.0))
    if S["apples"]:
        red, red2, stem = fruit_mats()
        srcs = list(tree.tips) + [(p, d, 0) for (p, d) in tree.mids]
        apples = []
        for i in range(S["apples"]):
            p, d, _ = rnd.choice(srcs)
            a = rnd.uniform(0, 2 * math.pi)
            off = Vector((math.cos(a), math.sin(a), -0.5)).normalized() * 0.25
            apples.append(apple_mesh(f"ap{i}", 0.045, p + off, red if i % 3 else red2, stem, rot_z=rnd.uniform(0, 360)))
        objs.append(K.join(apples, "apple_fruit"))
    if S.get("fallen"):
        red, red2, stem = fruit_mats()
        fall = []
        for i in range(S["fallen"]):
            a, rr = rnd.uniform(0, 2 * math.pi), rnd.uniform(0.6, 2.2)
            ap = apple_mesh(f"fa{i}", 0.045, (math.cos(a) * rr, math.sin(a) * rr, 0.045), red, stem,
                            rot_z=rnd.uniform(0, 360))
            ap.rotation_euler.x = math.radians(rnd.uniform(50, 100))
            fall.append(ap)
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
    if tell:
        extra = tree_tell(tree, bark, rnd)
        ex = K.join(extra, "tell_parts")
        bake_wood(ex, tag + "_break", res=1024)
        objs.append(ex)
    return objs


def tree_tell(tree, bark, rnd):
    """A snapped limb: pale fibre and amber resin in the break (no copper), the broken piece hanging
    by fibres, and a too-straight pale seam up the trunk."""
    fibre = K.mat("tell_fibre", P["bone"], rough=0.7)
    paint.recipe(fibre, [("#cfc7b4", ("noise", 40, 0.5, 0.6, (1, 1, 0.1)), 0.5)], even=True, strokes=0.1)
    resin = K.mat("tell_resin", "#c98a2e", rough=0.2)
    paint.recipe(resin, [("#e7b45a", ("nz", 0.3, 0.9), 0.6)], even=True, strokes=0.08)
    out = []
    cands = sorted([b for b in tree.branches if b[2] == 2], key=lambda b: b[0][0].z)
    pts, radii, _ = cands[0]
    k = 2
    brk, r = pts[k], radii[k]
    dvec = (pts[k] - pts[k - 1]).normalized()
    rot = tuple(math.degrees(a) for a in dvec.to_track_quat("Z", "Y").to_euler())
    out.append(K.cyl("snap_face", r * 0.98, r * 0.94, 0.012, loc=brk, rot=rot, material=fibre, seg=12))
    out.append(K.cyl("snap_core", r * 0.45, r * 0.4, 0.016, loc=brk, rot=rot, material=resin, seg=10))
    out.append(K.sphere("snap_bead", r * 0.22, loc=brk + dvec * 0.01 + Vector((0, 0, -r * 0.7)), scale=(1, 1, 1.7),
                        material=resin))
    for i in range(12):
        dd = (dvec + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * 0.45).normalized()
        L = rnd.uniform(0.05, 0.14)
        p0 = brk + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * r * 0.5
        out.append(K.tube(f"snap_f{i}", [p0, p0 + dd * L * 0.5 + Vector((0, 0, -0.01)), p0 + dd * L],
                          [0.004, 0.0035, 0.002], fibre, res=4))
    hang_top = brk + dvec * 0.05 + Vector((0, 0, -0.06))
    hang = [hang_top, hang_top + Vector((0.12, -0.08, -0.55)), hang_top + Vector((0.2, -0.15, -1.0))]
    out.append(K.tube("snap_limb", hang, [r * 0.9, r * 0.75, r * 0.45], bark_material("bark_limb"), res=8))
    out.append(K.cyl("snap_face2", r * 0.86, r * 0.82, 0.012, loc=hang_top, rot=(180, 0, 0), material=fibre, seg=12))
    for i in range(8):
        p0 = hang_top + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), 0)) * r * 0.5
        p1 = brk + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), 0)) * r * 0.5
        out.append(K.tube(f"snap_h{i}", [p0, (p0 + p1) / 2 + Vector((0, 0, -0.012)), p1], [0.003] * 3, fibre, res=4))
    seam = K.mat("tell_seam", "#d8cfbd", rough=0.6)
    tp, tr = tree.branches[0][0], tree.branches[0][1]
    out.append(K.tube("bark_seam", [Vector((tp[1].x + tr[1] * 1.05, tp[1].y, 0.25)),
                                    Vector((tp[4].x + tr[4] * 1.05, tp[4].y, tp[4].z))], [0.004, 0.004], seam, res=4))
    return out


# ============================================================================= other plants
def sapling(seed=4):
    rnd = random.Random(seed)
    tree = Tree(seed, trunk_h=0.55, trunk_r=0.025, scaffolds=3, depth=2, length=0.45, spread=0.9, up=0.4,
                droop=0.05, twist=0.2, lean=0.03).build()
    wood = tree.wood(bark_material("sapling_bark"), "sapling_wood", gnarl=0.0)
    bake_wood(wood, "sapling_bark", res=512)
    fol = foliage_for(tree, "spring", "sapling", rnd, n_tip=16, n_mid=6, radius=0.14, leaf_scale=0.9)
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
    return [wood, fol, ground]


def pear_tree(seed=23):
    rnd = random.Random(seed)
    tree = Tree(seed, trunk_h=1.5, trunk_r=0.17, scaffolds=5, depth=4, length=1.15, spread=0.55, up=0.45,
                droop=0.1, twist=0.25, fork_angle=(22, 36)).build()   # taller, more upright than the apples
    wood = tree.wood(bark_material("pear_bark"), "pear_wood", gnarl=0.2)
    bake_wood(wood, "pear_bark")
    fol = foliage_for(tree, "pear", "pear", rnd, n_tip=22, radius=0.3, leaf_scale=0.95)

    pm = K.mat("pear_fruit", "#b6b34a", rough=0.55)
    stem = K.mat("apple_stem", "#4a3523", rough=0.9)
    fruit = []
    for i in range(28):
        p = rnd.choice(tree.tips)[0]
        fruit.append(apple_mesh(f"pr{i}", 0.035, p + Vector((rnd.uniform(-0.2, 0.2), rnd.uniform(-0.2, 0.2), -0.28)),
                                pm, stem, rot_z=rnd.uniform(0, 360), pear=True))
    return [wood, fol, K.join(fruit, "pear_fruit")]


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
    pal = leaf_palette("seedling", os.path.join(K.OUT, "textures", "seedling_leaves.png"), seed=5, loose=2.4,
                       blemish=True)
    fol = Foliage("seedling_leaves", image_material("seedling_leaf", pal, rough=0.75))
    anchors = [(pts[5], Vector((0.2, 0.3, 1))), (pts[4], Vector((1, -0.2, 0.3))), (pts[3], Vector((-0.6, 0.4, 0.4))),
               (br_end, Vector((-1, 0.2, 0.5))), (pts[2], Vector((0.4, -1, 0.4))), (pts[4], Vector((-0.5, 0.8, 0.6))),
               (br_end, Vector((-0.4, -0.6, 0.6)))]
    for i, (p, d) in enumerate(anchors):
        M = leaf_frame(p, d, rnd, droop=0.25 + 0.15 * (i % 2), spin=1.4)
        nb = (1, 0.5) if i in (1, 4) else None
        fol.leaf(M, rnd.uniform(0.045, 0.075), rnd.uniform(0.026, 0.04), (rnd.randrange(4), rnd.randrange(1, 4)),
                 nibble=nb, fold=0.3, curl=0.25)
    return [rest, fol.obj()]


# ============================================================================= pieces for the game
def piece_trunk():
    tree = Tree(11, depth=4).build()
    wood = tree.wood(bark_material(), "apple_trunk", max_level=2, gnarl=0.25)
    bake_wood(wood, "apple_trunk_bark")
    return [wood]


def piece_cluster(season):
    def build():
        rnd = random.Random(5)
        S = SEASONS[season]
        pal = leaf_palette(S["leaf"], os.path.join(K.OUT, "textures", f"leaf_cluster_{season}_leaves.png"), seed=7)
        fol = Foliage(f"leaf_cluster_{season}", image_material(f"cluster_{season}_leaf", pal, rough=0.72, sheen=0.08))
        tip = Vector((0, 0, 0.32))
        cluster(fol, tip, Vector((0, 0, 1)), rnd, n=48, radius=0.3, L=0.2, W=0.11, center=Vector((0, 0, -0.2)),
                crown_r=1.4, regular=True)
        twig = K.tube("twig", [Vector((0, 0, 0)), Vector((0.02, 0.01, 0.18)), tip + Vector((0.0, 0.02, 0.1))],
                      [0.014, 0.009, 0.004], bark_material("twig_bark"), res=6)
        bake_wood(twig, f"leaf_cluster_{season}_twig", res=256)
        objs = [fol.obj(), twig]
        if season == "spring":
            bm = bmesh.new()
            for i in range(42):
                a = rnd.uniform(0, 2 * math.pi)
                pos = tip + Vector((math.cos(a), math.sin(a), rnd.uniform(-0.3, 0.9))) * rnd.uniform(0.22, 0.4)
                face = ((pos - Vector((0, 0, -0.2))).normalized() + Vector((0, 0, 0.6))).normalized()
                M = Matrix.Translation(pos) @ face.to_track_quat("Z", "Y").to_matrix().to_4x4()
                blossom_bm(bm, M, rnd.uniform(0.15, 0.19), rnd)
            bl = K.obj_from_bm("cluster_blossom", bm, None)
            for m in blossom_mats():
                bl.data.materials.append(m)
            objs.append(bl)
        return objs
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


def piece_blossom(n):
    """A single five-petal blossom (n=1) or a small spray (n>1), facing up (+Y in glTF), base at origin."""
    def build():
        rnd = random.Random(21 + n)
        bm = bmesh.new()
        if n == 1:
            blossom_bm(bm, Matrix.Translation((0, 0, 0.01)), 0.18, rnd)
        else:
            for j in range(n):
                a = 2 * math.pi * j / n + rnd.uniform(-0.3, 0.3)
                pos = Vector((math.cos(a) * 0.08, math.sin(a) * 0.08, 0.02 + rnd.uniform(0, 0.05))) if j else Vector((0, 0, 0.07))
                face = (Vector((pos.x, pos.y, 0)) * 3 + Vector((0, 0, 1))).normalized()
                M = Matrix.Translation(pos) @ face.to_track_quat("Z", "Y").to_matrix().to_4x4()
                blossom_bm(bm, M, rnd.uniform(0.15, 0.19), rnd)
        ob = K.obj_from_bm("blossom" if n == 1 else "blossom_spray", bm, None, smooth=True)
        for m in blossom_mats():
            ob.data.materials.append(m)
        return [ob]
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
    "leaf_cluster_spring": dict(build=piece_cluster("spring"), note="Game piece: leaf cluster with blossom.", **NP),
    "leaf_cluster_summer": dict(build=piece_cluster("summer"), note="Game piece: leaf cluster.", **NP),
    "leaf_cluster_autumn": dict(build=piece_cluster("autumn"), note="Game piece: leaf cluster.", **NP),
    "apple": dict(build=piece_fruit(False), note="Game piece: one apple with stem and leaf.", group="trees"),
    "pear": dict(build=piece_fruit(True), note="Game piece: one pear with stem and leaf.", group="trees"),
    "blossom": dict(build=piece_blossom(1), cam=dict(view=(0.6, -1.0, 1.4)), **NP,
                    note="Game piece: one five-petal blossom, 0.18 m across (stylised, sized to match the leaf cards)."),
    "blossom_spray": dict(build=piece_blossom(5), cam=dict(view=(0.6, -1.0, 1.4)), **NP,
                          note="Game piece: a spray of five blossoms, for branch tips in spring."),
}
