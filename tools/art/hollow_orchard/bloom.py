"""Leaves and blossom for Hollow Orchard, drawn after the Painted storybook mockup.

Apple trees leaf and flower in "spurs": a rosette of broad, drooping leaves round a short twig, with a
truss of cupped white-and-pink flowers in the middle in spring. Everything here is real geometry (the
engine has no alpha cut-outs and culls back faces), so each leaf and flower is a thin two-sided shell.

Colour comes from two small painted atlases of 4x4 cells (soft brush dabs, veins, blushed petal tips).
Shading normals are bent away from the crown, so a canopy takes the light as one soft mass instead of
a glitter of separate cards.
"""
import math
import os
import random

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
import numpy as np
from mathutils import Matrix, Quaternion, Vector

import common as K

D = bpy.data
CELL = 192
DETAIL = 0          # 0 full model, 1 and 2 the distance models: same leaves and flowers in the same places, simpler


# ============================================================================= painting
def _rgb(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)], np.float32)


def _mix(a, b, t):
    return a * (1 - t) + b * t


def _grid():
    yy, xx = np.mgrid[0:CELL, 0:CELL].astype(np.float32)
    return xx / (CELL - 1), yy / (CELL - 1)          # u across, v from base to tip


def _dab(img, u, v, cx, cy, rx, ry, ang, colour, amount):
    """One brush mark: a soft-ended, crisp-sided ellipse."""
    ca, sa = math.cos(ang), math.sin(ang)
    dx, dy = u - cx, v - cy
    d = ((dx * ca + dy * sa) / rx) ** 2 + ((-dx * sa + dy * ca) / ry) ** 2
    m = np.clip((1.0 - d) * 3.0, 0, 1)[..., None] * amount
    return img * (1 - m) + colour * m


def leaf_cell(rnd, base, loose=1.0, spots=0):
    """Broad leaf: one half in light, the other in shade, pale midrib and side veins, visible dabs."""
    u, v = _grid()
    dark, light = base * np.array((0.74, 0.8, 0.8), np.float32), base * np.array((1.2, 1.16, 1.0), np.float32)
    side = rnd.choice((-1, 1))
    img = np.where(((u - 0.5) * side > 0)[..., None], _mix(base, light, 0.45), _mix(base, dark, 0.45))
    img = img * (0.88 + 0.2 * v)[..., None]
    for _ in range(int(26 * loose)):
        cx, cy = rnd.uniform(0, 1), rnd.uniform(0, 1)
        s = 1 if cx > 0.5 else -1
        lit = (cx - 0.5) * side > 0
        c = _mix(base, light if (lit or rnd.random() < 0.25) else dark, rnd.uniform(0.3, 1.0))
        c = c * np.array((rnd.uniform(0.95, 1.08), 1.0, rnd.uniform(0.85, 1.05)), np.float32)
        img = _dab(img, u, v, cx, cy, rnd.uniform(0.09, 0.2), rnd.uniform(0.025, 0.05), s * rnd.uniform(0.5, 1.0), c,
                   rnd.uniform(0.35, 0.75))
    rib = _mix(light, np.array((0.86, 0.86, 0.5), np.float32), 0.45)
    a = np.abs(u - 0.5)
    for k in range(5):                                # side veins, sweeping up toward the edge
        v0 = 0.14 + 0.15 * k
        m = np.clip(1 - np.abs(v - (v0 + a * 0.62)) / 0.011, 0, 1) * (a < 0.42)
        img = _mix(img, rib, (m * 0.42)[..., None])
    m = np.clip(1.2 - a / (0.024 * (1.15 - 0.8 * v)), 0, 1)
    img = _mix(img, rib, (m * 0.75)[..., None])
    for _ in range(spots):
        img = _dab(img, u, v, rnd.uniform(0.2, 0.8), rnd.uniform(0.2, 0.85), rnd.uniform(0.03, 0.06),
                   rnd.uniform(0.03, 0.05), 0, np.array((0.36, 0.24, 0.12), np.float32), 0.9)
    return np.clip(img, 0, 1)


WHITE, CREAM, PINK, ROSE = _rgb("#f6e9de"), _rgb("#ecd0be"), _rgb("#ec979a"), _rgb("#d96a7a")


def petal_cell(rnd, blush, back=False):
    """One petal, base at v=0: white with a warm shadow, blushed pink in patches at the tip and edges."""
    u, v = _grid()
    img = np.broadcast_to(WHITE, (CELL, CELL, 3)).copy()
    if back:
        img = np.broadcast_to(_mix(WHITE, PINK, 0.55), (CELL, CELL, 3)).copy()
    for _ in range(16):                               # brushed cream shadows running along the petal
        img = _dab(img, u, v, rnd.uniform(0.05, 0.95), rnd.uniform(0.1, 0.9), rnd.uniform(0.02, 0.05),
                   rnd.uniform(0.1, 0.24), rnd.uniform(-0.25, 0.25), _mix(CREAM, WHITE, rnd.random() * 0.7), 0.6)
    edge = np.maximum(np.abs(u - 0.5) * 2, np.clip((v - 0.55) / 0.45, 0, 1))
    side = rnd.choice((-1, 1))
    for _ in range(int(34 * blush)):
        cx, cy = 0.5 + side * abs(rnd.gauss(0.2, 0.24)), 1 - abs(rnd.gauss(0, 0.24))
        img = _dab(img, u, v, cx, cy, rnd.uniform(0.03, 0.07), rnd.uniform(0.07, 0.17), rnd.uniform(-0.5, 0.5),
                   _mix(PINK, ROSE, rnd.random() * (0.75 if back else 0.4)), rnd.uniform(0.25, 0.6))
    img = _mix(img, PINK, (np.clip(edge - 0.8, 0, 0.2) * 5 * 0.35 * min(1, blush))[..., None])
    for k in range(-2, 3):                            # faint veins fanning from the base
        m = np.clip(1 - np.abs((u - 0.5) - k * 0.15 * v) / 0.008, 0, 1) * (v > 0.12) * (v < 0.8)
        img = _mix(img, CREAM * 0.94, (m * 0.35)[..., None])
    img = img * (1.0 - 0.15 * np.clip(0.5 + side * (0.5 - u) * 1.6, 0, 1) - 0.1 * (1 - v))[..., None]     # each petal shades its neighbour
    m = np.clip(1 - v / 0.34, 0, 1)                   # greenish-gold throat
    img = _mix(img, _rgb("#cdbb4e"), (m * 0.95)[..., None])
    return np.clip(img, 0, 1)


def flat_cell(rnd, colour, k=0.12):
    u, v = _grid()
    c = _rgb(colour)
    img = np.broadcast_to(c, (CELL, CELL, 3)).copy()
    for _ in range(22):
        img = _dab(img, u, v, rnd.random(), rnd.random(), 0.16, 0.07, rnd.uniform(-1, 1),
                   np.clip(c * rnd.uniform(1 - k, 1 + k), 0, 1), 0.7)
    return img


def save_atlas(cells, path):
    """cells[row][col]; row 0 is v=0 in UV space (the bottom of the image)."""
    from PIL import Image
    img = np.concatenate([np.concatenate(r, axis=1) for r in cells], axis=0)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    Image.fromarray((img[::-1] * 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS).save(path)
    return path


# rows run from the shaded inside of the crown to the sunlit top
LEAF_ROWS = {
    "spring": ("#273810", "#3b4e15", "#52651b", "#7a8424"),
    "summer": ("#21320f", "#334713", "#495d18", "#6e7a1e"),
    "pear": ("#283b12", "#3d5519", "#567020", "#82912c"),
    "seedling": ("#4f6a2e", "#66823a", "#83994a", "#a5b360"),
}
AUTUMN = ("#a83a22", "#cf7426", "#dda03a", "#87803a")


def leaf_atlas(key, path, rnd, loose=1.0, blemish=False):
    rows = []
    for r in range(4):
        row = []
        for c in range(4):
            if key == "autumn":
                base = _rgb(AUTUMN[c]) * (0.54 + 0.13 * r)
            else:
                base = _rgb(LEAF_ROWS[key][r]) * np.array((rnd.uniform(0.94, 1.08), rnd.uniform(0.96, 1.04), 1.0), np.float32)
            row.append(leaf_cell(rnd, base, loose, rnd.randint(1, 3) if blemish and rnd.random() < 0.6 else 0))
        rows.append(row)
    return save_atlas(rows, path)


def petal_atlas(path, rnd):
    """Row 0 petal backs, row 1 pale fronts, row 2 blushed fronts, row 3 throat, anther, bud, calyx."""
    return save_atlas([[petal_cell(rnd, 1.0, True) for _ in range(4)],
                       [petal_cell(rnd, b) for b in (0.3, 0.45, 0.6, 0.75)],
                       [petal_cell(rnd, b) for b in (0.9, 1.1, 1.3, 1.5)],
                       [flat_cell(rnd, "#b9b356"), flat_cell(rnd, "#e2a52e"), petal_cell(rnd, 1.6, True),
                        flat_cell(rnd, "#74883a")]], path)


# ============================================================================= mesh building
class Cards:
    """Collects thin two-sided pieces with atlas UVs and hand-set shading normals."""

    def __init__(self, name, material, center, lift=0.3, soft=0.6):
        self.name, self.material, self.center = name, material, Vector(center)
        self.lift, self.soft = lift, soft
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.nrm = self.bm.verts.layers.float_vector.new("shade")

    def _normal(self, pos, face):
        out = pos - self.center
        out = out.normalized() if out.length > 1e-4 else Vector((0, 0, 1))
        out = (out + Vector((0, 0, self.lift))).normalized()
        if face.dot(out) < 0:
            face = -face
        return (out * self.soft + face * (1 - self.soft)).normalized()

    def shell(self, M, pts, faces, cell, back=None, thick=0.0006, face=(0, 0, 1)):
        """pts: (x, y, z, u, v) in M's space, front toward +Z; faces: index tuples, counter-clockwise from +Z."""
        up = (M.to_3x3() @ Vector(face)).normalized()
        for flip, (c, r) in ((False, cell), (True, back or cell)):
            vs = []
            for (x, y, z, _, _) in pts:
                p = M @ Vector((x, y, z))
                vert = self.bm.verts.new(p - up * (thick if flip else 0))
                vert[self.nrm] = self._normal(p, up)
                vs.append(vert)
            for f in faces:
                idx = tuple(reversed(f)) if flip else f
                bf = self.bm.faces.new([vs[i] for i in idx])
                bf.smooth = True
                for loop, i in zip(bf.loops, idx):
                    u, v = pts[i][3], pts[i][4]
                    loop[self.uv].uv = ((c + 0.05 + 0.9 * u) / 4, (r + 0.05 + 0.9 * v) / 4)

    def solid(self, M, verts, faces, cell):
        """A small closed piece in one flat atlas cell."""
        c, r = cell
        vs = []
        for co in verts:
            p = M @ Vector(co)
            vert = self.bm.verts.new(p)
            vert[self.nrm] = self._normal(p, (M.to_3x3() @ Vector(co)).normalized() if Vector(co).length else Vector((0, 0, 1)))
            vs.append(vert)
        for f in faces:
            bf = self.bm.faces.new([vs[i] for i in f])
            bf.smooth = True
            for loop, i in zip(bf.loops, f):
                co = verts[i]
                loop[self.uv].uv = ((c + 0.3 + 0.4 * (i % 3) / 2) / 4, (r + 0.3 + 0.4 * ((i // 3) % 3) / 2) / 4)

    def obj(self):
        ob = K.obj_from_bm(self.name, self.bm, self.material, smooth=True)
        me = ob.data
        data = np.zeros(len(me.vertices) * 3, np.float32)
        me.attributes["shade"].data.foreach_get("vector", data)
        me.attributes.remove(me.attributes["shade"])
        me.normals_split_custom_set_from_vertices(data.reshape(-1, 3).tolist())
        return ob


# half outlines (y along the leaf, half width) as fractions of length and width
LEAF_FINE = [(0.0, 0.0), (0.11, 0.6), (0.33, 1.0), (0.6, 0.92), (0.84, 0.5), (1.0, 0.0)]
LEAF_COARSE = [(0.0, 0.0), (0.24, 0.94), (0.66, 0.84), (1.0, 0.0)]      # whole trees, and the clusters one level away
LEAF_FAR = (0.42, 1.08)                                                  # one kite: where it is widest, how wide


def leaf(cards, M, L, W, cell, rnd, fine=True, fold=0.32, curl=0.22, nibble=None):
    """A broad leaf from M's origin along +Y, face +Z: folded along the midrib and curling down to the tip."""
    level = min(2, DETAIL + (0 if fine else 1))
    prof = LEAF_COARSE if level else LEAF_FINE
    n = len(prof)
    rnd = random.Random(rnd.random())       # so every detail level draws the same numbers from the caller

    def pt(x, y):
        z = fold * abs(x) - curl * L * y * y
        return (x, y * L, z, 0.5 + x / W, y)

    if level > 1:
        y, w = LEAF_FAR
        cards.shell(M, [pt(0, 0), pt(w * W / 2, y), pt(0, 1), pt(-w * W / 2, y)], [(0, 1, 2), (0, 2, 3)], cell)
        return
    pts = [pt(0, y) for (y, _) in prof]
    faces = []
    for s in (-1, 1):
        row = [0]
        for i in range(1, n - 1):
            y, w = prof[i]
            w *= (1.0 + (0.05 if i % 2 else -0.05)) * rnd.uniform(0.97, 1.03)      # a hint of a toothed edge
            if nibble and s == nibble[0] and abs(y - nibble[1]) < 0.15:
                w *= 0.45
            row.append(len(pts))
            pts.append(pt(s * w * W / 2, y))
        row.append(n - 1)
        for i in range(n - 1):
            q = [i, row[i], row[i + 1], i + 1] if s < 0 else [i, i + 1, row[i + 1], row[i]]
            f = []
            for k in q:
                if k not in f:
                    f.append(k)
            faces.append(tuple(reversed(f)))
    cards.shell(M, pts, faces, cell)


# a petal's outline, base to tip up one side: (share of the length, half width as a share of the length)
PETAL = [(0.0, 0.0), (0.2, 0.17), (0.47, 0.37), (0.72, 0.41), (0.92, 0.26), (0.97, 0.0)]
PETAL_COARSE = [(0.0, 0.0), (0.45, 0.4), (0.85, 0.36), (0.97, 0.0)]


def petal(cards, M, ln, wide, cup, lift, cell, back, level=0):
    """One rounded, cupped petal from M's origin along +Y: a fan of triangles round a sunken middle."""
    if level > 1:
        pts = [(0, 0, 0, 0.5, 0)] + [(s * 0.42 * ln * wide, 0.74 * ln, lift * ln * 0.5, 0.5 + 0.44 * s, 0.8) for s in (1, -1)]
        cards.shell(M, pts, [(0, 1, 2)], cell, back=back, thick=0.0008)
        return
    prof = PETAL_COARSE if level else PETAL

    def pt(s, y, w):
        z = ln * (lift * y ** 1.6 + cup * (w * 2) ** 2 * 0.3)
        return (s * w * ln * wide, y * ln, z, 0.5 + s * w * 1.12, y)

    outline = [pt(1, y, w) for (y, w) in prof] + [pt(-1, y, w) for (y, w) in reversed(prof[1:-1])]
    n = len(outline)
    mid = (0, 0.58 * ln, ln * (lift * 0.58 ** 1.6 - 0.03), 0.5, 0.58)
    flat = [(0, i, i + 1) for i in range(1, n - 1)]
    if level:
        cards.shell(M, outline, flat, cell, back=back, thick=0.0008)
    else:
        cards.shell(M, outline + [mid], [(n, i, (i + 1) % n) for i in range(n)], cell, back=back, thick=0.0008)


def flower(cards, M, size, rnd, open_=1.0, blush=None, fine=True):
    """An apple blossom facing M's +Z: five broad, overlapping, cupped petals round a gold-tipped tuft."""
    R = size / 2
    level = DETAIL + (0 if fine else 1)
    b = rnd.random() if blush is None else blush
    rnd = random.Random(rnd.random())
    turn = rnd.uniform(0, 1.25)
    tilt0 = _lerp(0.75, 0.12, open_)                  # a flower just opening is a cup, an old one nearly flat
    for k in range(5):
        a = turn + 2 * math.pi * k / 5 + rnd.uniform(-0.08, 0.08)
        PM = M @ Matrix.Rotation(a - math.pi / 2, 4, "Z") @ Matrix.Rotation(tilt0 * rnd.uniform(0.8, 1.2), 4, "X") \
            @ Matrix.Rotation(0.14, 4, "Y") @ Matrix.Translation((0, 0.03 * R, 0))
        row = 1 if rnd.random() > b else 2
        petal(cards, PM, R * rnd.uniform(0.94, 1.08), rnd.uniform(0.96, 1.1), rnd.uniform(0.5, 0.9),
              rnd.uniform(0.16, 0.34), (rnd.randrange(4), row), (rnd.randrange(4), 0), level)
    n, w = (3, 0.29) if level else (5, 0.21)
    ring = [(math.cos(2 * math.pi * i / n) * R * w, math.sin(2 * math.pi * i / n) * R * w, R * 0.07) for i in range(n)]
    cards.solid(M, ring + [(0, 0, R * 0.2)], [(i, (i + 1) % n, n) for i in range(n)], (1, 3) if level else (0, 3))
    if level:
        return
    for i in range(7):                                # stamens: thin blades with gold tips
        a = turn + 2 * math.pi * i / 7 + rnd.uniform(-0.2, 0.2)
        rr = R * rnd.uniform(0.24, 0.42)
        tip = Vector((math.cos(a) * rr, math.sin(a) * rr, R * rnd.uniform(0.26, 0.4)))
        side = Vector((-math.sin(a), math.cos(a), 0)) * R * 0.02
        base = Vector((math.cos(a), math.sin(a), 0)) * R * 0.08 + Vector((0, 0, R * 0.08))
        cards.solid(M, [base - side, base + side, tip], [(0, 1, 2)], (0, 3))
        s = R * 0.095
        cards.solid(M @ Matrix.Translation(tip), [(s, 0, 0), (-s * 0.5, s * 0.87, 0), (-s * 0.5, -s * 0.87, 0), (0, 0, s * 0.9)],
                    [(0, 1, 3), (1, 2, 3), (2, 0, 3)], (1, 3))


def _lerp(a, b, t):
    return a + (b - a) * t


def bud(cards, M, size, rnd):
    """A closed pink bud on a green cup, pointing along M's +Z."""
    n = 5 if DETAIL < 2 else 3
    prof = [(0.26, 0.1), (0.5, 0.42), (0.36, 0.8)]
    verts = [(math.cos(2 * math.pi * i / n + 0.6 * k) * w * size, math.sin(2 * math.pi * i / n + 0.6 * k) * w * size, z * size)
             for k, (w, z) in enumerate(prof) for i in range(n)] + [(0, 0, size)]
    faces = []
    for k in range(2):
        for i in range(n):
            j = (i + 1) % n
            faces.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
    faces += [(2 * n + i, 2 * n + (i + 1) % n, 3 * n) for i in range(n)]
    cards.solid(M, verts, faces, (2, 3))
    cup = [(math.cos(2 * math.pi * i / n) * 0.3 * size, math.sin(2 * math.pi * i / n) * 0.3 * size, 0.26 * size) for i in range(n)]
    cards.solid(M, cup + [(0, 0, -0.1 * size)], [((i + 1) % n, i, n) for i in range(n)], (3, 3))


def frame(pos, along, face):
    """Matrix at pos with +Y along `along` and +Z as near `face` as it can be."""
    y = Vector(along).normalized()
    x = y.cross(Vector(face))
    if x.length < 1e-3:
        x = y.orthogonal()
    x.normalize()
    z = x.cross(y)
    return Matrix(((x.x, y.x, z.x, pos.x), (x.y, y.y, z.y, pos.y), (x.z, y.z, z.z, pos.z), (0, 0, 0, 1)))


def spur(leaves, petals, pos, d, rnd, row, n_leaf=7, L=0.17, n_flower=0, size=0.115, n_bud=0, fine=True, droop=0.75,
         nibble=0.0):
    """A rosette of leaves round `pos` with a truss of flowers above it, growing along d."""
    d = Vector(d).normalized()
    u = d.orthogonal().normalized()
    a0 = rnd.uniform(0, 6.28)
    for i in range(n_leaf):
        a = a0 + i * 2.399963
        radial = Quaternion(d, a) @ u
        out = (radial + d * rnd.uniform(-0.1, 0.65)).normalized()
        along = (out + Vector((0, 0, -droop * rnd.uniform(0.35, 1.15)))).normalized()
        s = rnd.uniform(0.78, 1.18)
        M = frame(pos + radial * 0.012 - d * rnd.uniform(0, 0.05), along, d * 0.55 + Vector((0, 0, 1)) + radial * 0.25)
        M = M @ Matrix.Rotation(rnd.uniform(-0.55, 0.55), 4, "Y")
        nb = (rnd.choice((-1, 1)), rnd.uniform(0.3, 0.7)) if nibble and rnd.random() < nibble else None
        r = max(0, min(3, row(M @ Vector((0, L * 0.6, 0))) if callable(row) else row))
        leaf(leaves, M, L * s, L * s * rnd.uniform(0.62, 0.72), (rnd.randrange(4), r), rnd, fine=fine, nibble=nb)
    k = n_flower + n_bud
    for i in range(k):
        a = a0 + 2 * math.pi * i / max(1, k - (1 if k > 3 else 0)) + rnd.uniform(-0.25, 0.25)
        centre = k > 3 and i == 0
        radial = Quaternion(d, a) @ u * (0.0 if centre else 1.0)
        face = (d * (1.0 if centre else 0.62) + radial).normalized()
        p = pos + d * size * (0.66 if centre else 0.36) + radial * size * 0.57
        if DETAIL + (0 if fine else 1) < 2:             # the stalk that carries it
            foot, side = pos - d * 0.02, face.cross(d if not centre else u)
            side = side.normalized() * size * 0.028 if side.length > 1e-3 else u * size * 0.028
            petals.solid(Matrix(), [foot - side, foot + side, p - face * 0.004], [(0, 1, 2)], (3, 3))
            petals.solid(Matrix(), [foot + side, foot - side, p - face * 0.004], [(0, 1, 2)], (3, 3))
        M = Matrix.Translation(p) @ face.to_track_quat("Z", "Y").to_matrix().to_4x4()
        if i < n_flower:
            flower(petals, M, size * rnd.uniform(0.88, 1.12), rnd, open_=rnd.uniform(0.45, 1.0), fine=fine)
        else:
            bud(petals, M, size * 0.42, rnd)
