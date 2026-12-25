"""Buildings and set pieces. Front faces Blender -Y (glTF +Z).

Everything here is honest hand work: worn, slightly out of true, patched. (Only grove_gate is deliberately
too regular: both halves are exact mirror images, down to the stains.)"""
import math
import random

import bmesh
from mathutils import Matrix, Vector, noise

import common as K
import paint
from common import P
from tools import (BRUSH, bar, boulder, brass, brush, bvh_of, drape_rays, extrude_poly, fieldstone, helix, iron, mirror_x, moss_clump,
                   moss_drape, moss_mat, moss_patch, recipe, rod, shade, soft_brush, spline, spoked_wheel, steel, stone, stone_mats, sweep,
                   wood, xform)


# ----------------------------------------------------------------------------- shared builders
def rubble_mat(name, hexc="#b3a58a", sc=3.0, mortar="#7b715f", grime=(0.0, 0.6), dark=1.0, seed=0, moss=0.5):
    """One material that paints a whole rubble-stone wall: per-stone tints, mortar joints, damp foot."""
    m = K.mat(name, hexc, rough=0.95)
    st = (1, 1, 1.9)
    layers = [
        (shade(hexc, 0.8, -0.02), ("hx_cell", sc, 0.3, 0.2, st, seed), 0.75),
        (shade(hexc, 1.12, 0.03), ("hx_cell", sc, 0.45, 0.55, st, seed), 0.7),
        (shade(hexc, 0.95, 0.09), ("hx_cell", sc, 0.74, 0.8, st, seed), 0.7),
        (shade(hexc, 0.8), ("noise", sc * 4, 0.5, 0.65, (1, 1, 1), seed + 2), 0.4),
        (shade(hexc, 1.25), ("noise", sc * 7, 0.56, 0.7, (1, 1, 1), seed + 3), 0.35),
        ("#d8d4c0", ("mul", ("spots", sc * 14, 0.16, False), ("noise", sc * 1.5, 0.5, 0.58, (1, 1, 1), 7)), 0.4),
        (mortar, ("hx_edge", sc, 0.075, st, seed), 0.95),
        (shade(mortar, 0.6), ("hx_edge", sc, 0.03, st, seed), 0.7),
    ]
    if moss:
        layers.append(("#6f8448", ("mul", ("z", grime[1] * 0.8, grime[0]), ("noise", sc * 1.2, 0.45, 0.6, (1, 1, 1),
                                                                             seed + 5)), moss))
    layers.append(("#4a4636", ("mul", ("z", grime[1], grime[0]), ("noise", sc * 0.8, 0.2, 0.65, (1, 1, 1), 1)), 0.6))
    if dark != 1.0:
        layers.append(("#1d1c1a", ("z", -10, -9), 1.0 - dark))
    recipe(m, layers, var=0.1, scale=sc * 0.6, grain=0.12, grain_scale=sc * 25, ao=0.65)
    return m


def _cells(x0, x1, z0, z1, course, sw, rnd):
    """Fits a rectangle with stones the way a waller does: a Voronoi pattern of loose rows, wide stones, no straight courses.
    Returns convex outlines [(x, z), ...]."""
    W, H = x1 - x0, z1 - z0
    n = max(1, round(H / course))
    hs = [1.0 + 0.16 * (n - 1 - 2 * i) / max(1, n - 1) * rnd.uniform(0.6, 1.2) for i in range(n)]      # bigger at the foot
    t = sum(hs)
    asp = (sw[0] + sw[1]) / 2 / course      # squash x so that cells come out wide
    P_, z = [], z0
    for i, h in enumerate(hs):
        h = h / t * H
        k = max(1, round(W / (rnd.uniform(0.9, 1.1) * (sw[0] + sw[1]) / 2 * (h / course) ** 0.5)))
        ws = [rnd.uniform(sw[0], sw[1]) for _ in range(k)]
        x = x0
        for j, w in enumerate(ws):
            w = w / sum(ws) * W
            P_.append((x + w * rnd.uniform(0.38, 0.62), z + h * rnd.uniform(0.3, 0.7)))
            x += w
        z += h
    out = []
    for i, (px, pz) in enumerate(P_):
        poly = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
        for j, (qx, qz) in enumerate(P_):
            if i == j or not poly:
                continue
            nx_, nz_ = (qx - px) / asp ** 2, qz - pz
            c = nx_ * (px + qx) / 2 + nz_ * (pz + qz) / 2
            new = []
            for (ax, az), (bx, bz) in zip(poly, poly[1:] + poly[:1]):
                da, db = nx_ * ax + nz_ * az - c, nx_ * bx + nz_ * bz - c
                if da <= 0:
                    new.append((ax, az))
                if da * db < 0:
                    f = da / (da - db)
                    new.append((ax + (bx - ax) * f, az + (bz - az) * f))
            poly = new
        if len(poly) >= 3:
            out.append(poly)
    return out


def _wall_stone(name, poly, y_face, d, face, material, rnd, gap=0.014, chamf=0.46, closed=False):
    """A stone with the given front outline: sides leaning in toward the front, the front rim broken into facets."""
    # drop slivers in the outline
    q = []
    for p in poly:
        if not q or (Vector(p) - Vector(q[-1])).length > 0.045:
            q.append(p)
    if len(q) > 3 and (Vector(q[0]) - Vector(q[-1])).length <= 0.045:
        q.pop()
    cx, cz = sum(p[0] for p in q) / len(q), sum(p[1] for p in q) / len(q)
    planes = []
    half = min(max(p[0] for p in q) - min(p[0] for p in q), max(p[1] for p in q) - min(p[1] for p in q)) / 2
    for i, ((ax, az), (bx, bz)) in enumerate(zip(q, q[1:] + q[:1])):
        e = Vector((bx - ax, bz - az))
        n = Vector((e.y, -e.x)).normalized()
        mid = Vector(((ax + bx) / 2, (az + bz) / 2))
        if n.dot(mid - Vector((cx, cz))) < 0:
            n = -n
        g = gap / 2 * rnd.uniform(0.5, 1.7)
        planes.append((Vector((mid.x - n.x * g, y_face + face * -0.09, mid.y - n.y * g)), Vector((n.x, face * rnd.uniform(0.06, 0.26), n.y)).normalized()))
        if rnd.random() < 0.88:
            c = half * chamf * rnd.uniform(0.55, 1.35)
            planes.append((Vector((mid.x - n.x * c, y_face, mid.y - n.y * c)),
                           Vector((n.x, face * rnd.uniform(0.75, 1.5), n.y + rnd.uniform(-0.15, 0.15))).normalized()))
    for i in range(len(q)):         # knock the outline's corners off: the sharper, the more
        a, b, c = Vector(q[i - 1]), Vector(q[i]), Vector(q[(i + 1) % len(q)])
        u, v = (a - b).normalized(), (c - b).normalized()
        n = -(u + v)
        if n.length < 0.55:
            continue
        cut = min(0.3 * min((a - b).length, (c - b).length), 0.075) * (0.5 + n.length * 0.6) * rnd.uniform(0.7, 1.3)
        n.normalize()
        planes.append((Vector((b.x - n.x * cut, y_face, b.y - n.y * cut)), Vector((n.x, face * rnd.uniform(0.2, 0.6), n.y)).normalized()))
    # the front is split along a ridge: one plane turns up to the light, the other down or sideways
    a = rnd.uniform(-0.9, 0.9)
    for sg, k in ((1, rnd.uniform(0.2, 0.42)), (-1, rnd.uniform(0.05, 0.24))):
        planes.append((Vector((cx + rnd.uniform(-0.2, 0.2) * half, y_face, cz + rnd.uniform(-0.2, 0.2) * half)),
                       Vector((math.sin(a) * k * sg, face, math.cos(a) * k * sg)).normalized()))
    planes.append((Vector((cx, y_face - face * d, cz)), Vector((0, -face, 0))))
    if closed:              # seen from the wall's end: round the inner edge too
        xe = max(q, key=lambda p: abs(p[0]))[0]
        sg = 1 if xe > 0 else -1
        c = rnd.uniform(0.04, 0.08)
        planes.append((Vector((xe - sg * c, y_face - face * d, cz)), Vector((sg, -face * rnd.uniform(0.7, 1.3), rnd.uniform(-0.2, 0.2))).normalized()))
    return boulder(name, planes, material, bevel=0.016, weld=0.022, open_back=None if closed else (0, -face, 0))


def dry_wall(prefix, length, breaks, t0, t1, mats, rnd, holes=(), course=0.2, sw=(0.24, 0.46), front_seg=2,
             depth=0.3, back=True, back_seg=None):
    """Dry-stone wall along x, centred on the origin: boulders fitted together with dark joints.
    breaks: z levels where a straight joint is forced (first = base, last = top). t0/t1: thickness at base/top.
    holes: (x0, x1, z0, z1) openings in the front face."""
    objs = []
    ztop, zbase = breaks[-1], breaks[0]
    half = length / 2
    k = 0
    for face in ((-1, 1) if back else (-1,)):
        bands = list(zip(breaks, breaks[1:])) if (holes and face == -1) else [(zbase, ztop)]
        for za, zb in bands:
            free = [(-half, half)]
            for (h0, h1, hz0, hz1) in holes if face == -1 else ():
                if zb <= hz0 + 1e-3 or za >= hz1 - 1e-3:
                    continue
                free = [p for (a_, b_) in free for p in ((a_, min(b_, h0)), (max(a_, h1), b_)) if p[1] - p[0] > 0.07]
            for (a_, b_) in free:
                big = 1.0 if face == -1 else 1.25       # the back is seen less: fewer, bigger stones
                for poly in _cells(a_, b_, za, zb, course * big, (sw[0] * big, sw[1] * big), rnd):
                    zc = sum(p[1] for p in poly) / len(poly)
                    thick = t0 + (t1 - t0) * (zc - zbase) / (ztop - zbase)
                    end = min(abs(p[0]) for p in poly) < half and max(abs(p[0]) for p in poly) > half - 0.01
                    out = rnd.uniform(-0.02, 0.03)
                    # the joint on the wall's end steps from one row to the next
                    step = 0.07 * face * (-1) ** int((zc - zbase) / (ztop - zbase) * max(1, round((ztop - zbase) / course)))
                    d = thick / 2 + out + step + 0.045 if end else min(depth, thick / 2)
                    objs.append(_wall_stone(f"{prefix}_s{k}", poly, face * (thick / 2 + out), d, face,
                                            mats[rnd.randrange(len(mats))], rnd, closed=end))
                    k += 1
    return objs


def wall_moss(prefix, stones, moss, rnd, y_face, z_top, spots, tufts=0.35, step=0.05):
    """Moss draped over the top stones and down the face. spots: (x, half length, how far back, how far down, thickness)."""
    tree = bvh_of(stones)
    objs = []
    for i, (x, half, back, drop, th) in enumerate(spots):
        objs += moss_drape(f"{prefix}{i}", tree, (x, y_face, z_top), drape_rays(back, drop), half, moss, rnd, thick=th, tufts=tufts, step=step)
    return objs


def cap_stones(prefix, length, z, depth, mats, rnd, h=(0.13, 0.22), w=(0.26, 0.46), cuts=2, moss=None, moss_n=0.5):
    """Top course of big rounded stones spanning the wall, bumpy along the skyline, with cushions of moss."""
    objs = []
    x = -length / 2
    k = 0
    while x < length / 2 - 0.05:
        ww = rnd.uniform(*w)
        if x + ww > length / 2 - 0.16:
            ww = length / 2 - x
        hh = rnd.uniform(*h)
        dd = depth + rnd.uniform(-0.06, 0.04)
        yy = rnd.uniform(-0.02, 0.02)
        objs.append(fieldstone(f"{prefix}_c{k}", (ww * 1.06, dd, hh), (x + ww / 2, yy, z + hh / 2 - 0.025),
                               mats[rnd.randrange(len(mats))], rnd,
                               rot=(rnd.uniform(-6, 6), rnd.uniform(-9, 9), rnd.uniform(-6, 6)), cuts=cuts,
                               rnd_k=rnd.uniform(0.75, 1.0), chops=5))
        if moss is not None and rnd.random() < moss_n:
            r = rnd.uniform(0.11, 0.17)
            objs += moss_patch(f"{prefix}_m{k}", (x + ww * rnd.uniform(0.3, 0.9), yy + rnd.uniform(-0.3, 0.1) * dd,
                                                  z + hh - 0.05), r, moss, rnd, n=rnd.choice((3, 3, 4, 5)),
                               along=(1, rnd.uniform(-0.5, 0.5), 0))
        x += ww
        k += 1
    return objs


def cope_stones(prefix, length, z, depth, mats, rnd, h=(0.17, 0.24), t=(0.07, 0.13), seg=2):
    """Upright cope stones ('cock and hen') along the top of a wall."""
    objs = []
    x = -length / 2
    k = 0
    while x < length / 2 - 0.03:
        w = min(rnd.uniform(*t), length / 2 - x)
        hh = rnd.uniform(*h) * (1.0 if k % 3 else 1.18)
        objs.append(stone(f"{prefix}_c{k}", (w - 0.006, depth + rnd.uniform(-0.05, 0.03), hh),
                          (x + w / 2, rnd.uniform(-0.015, 0.015), z + hh / 2 - 0.01), mats[rnd.randrange(len(mats))],
                          rnd, rot=(rnd.uniform(-4, 4), rnd.uniform(-9, 9), 0), jit=0.09, bevel=0.3, seg=seg))
        x += w
        k += 1
    return objs


def rubble_face(name, M, u0, u1, v0, v1, mats, rnd, holes=(), top=None, course=(0.2, 0.32), sw=(0.22, 0.6),
                gap=0.022, proud=(0.035, 0.075), breaks=()):
    """Rubble-stone facing for a flat wall, as one mesh: every stone is a low rounded cushion (22 triangles)
    with its own outline, so the joints are real, dark gaps. M maps (u across, v up, n out of the wall).
    holes: (u0, u1, v0, v1) openings. top(u) -> highest v allowed there (gable rake). breaks: forced course lines."""
    bm = bmesh.new()
    levels = sorted({v0, v1, *[b for b in breaks if v0 < b < v1]})
    cuts = [v0]
    for la, lb in zip(levels, levels[1:]):
        n = max(1, round((lb - la) / ((course[0] + course[1]) / 2)))
        cs = [la + (lb - la) * i / n for i in range(1, n)]
        cuts += [c + rnd.uniform(-0.045, 0.045) for c in cs] + [lb]
    for ci, (c0, c1) in enumerate(zip(cuts, cuts[1:])):
        h = c1 - c0
        u = u0 - rnd.uniform(0.0, 0.2)
        while u < u1 - 1e-4:
            w = rnd.uniform(*sw) * (h / 0.26) ** 0.6
            if rnd.random() < 0.12:
                w *= 0.55
            ua, ub = max(u, u0), min(u + w, u1)
            u += w
            if u1 - ub < 0.1:
                ub = u1
                u = u1
            va, vb = c0, c1
            skip = False
            for (h0, h1, hv0, hv1) in holes:
                if vb <= hv0 + 1e-3 or va >= hv1 - 1e-3:
                    continue
                if ua >= h0 - 0.02 and ub <= h1 + 0.02:
                    skip = True
                elif ua < h0 < ub and ub <= h1 + 0.02:
                    ub = h0
                elif ua >= h0 - 0.02 and ua < h1 < ub:
                    ua = h1
                elif ua < h0 and ub > h1:
                    ub = h0
                    u = h1
            if top is not None:
                vb = min(vb, top(ua) - 0.02, top(ub) - 0.02, top((ua + ub) / 2) - 0.02)
            if skip or ub - ua < 0.09 or vb - va < 0.07:
                continue
            g = gap / 2
            ua, ub = ua + g + rnd.uniform(0, 0.015), ub - g - rnd.uniform(0, 0.015)
            va, vb = va + g + rnd.uniform(0, 0.02), vb - g - rnd.uniform(0, 0.03)
            ww, hh = ub - ua, vb - va
            mn = min(ww, hh)
            ch = [rnd.uniform(0.1, 0.48) * mn for _ in range(4)]
            j = lambda: rnd.uniform(-0.012, 0.012)
            ring = [(ua + ch[0], va), (ub - ch[1], va), (ub, va + ch[1]), (ub, vb - ch[2]), (ub - ch[2], vb),
                    (ua + ch[3], vb), (ua, vb - ch[3]), (ua, va + ch[0])]
            ring = [(a + j(), b + j()) for a, b in ring]
            cu = (ua + ub) / 2 + rnd.uniform(-0.12, 0.12) * ww
            cv = (va + vb) / 2 + rnd.uniform(-0.12, 0.12) * hh
            ht = rnd.uniform(*proud)
            k = rnd.uniform(0.5, 0.66)
            base = [bm.verts.new((a, b, 0.0)) for a, b in ring]
            crown = [bm.verts.new((cu + (a - cu) * k + j(), cv + (b - cv) * k + j(), ht * rnd.uniform(0.8, 1.1)))
                     for a, b in ring]
            mi = rnd.randrange(len(mats))
            for i in range(8):
                f = bm.faces.new((base[i], base[(i + 1) % 8], crown[(i + 1) % 8], crown[i]))
                f.material_index = mi
            f = bm.faces.new(crown)
            f.material_index = mi
    bm.transform(M)
    if M.determinant() < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    ob = K.obj_from_bm(name, bm, None, True)
    for m in mats:
        ob.data.materials.append(m)
    K.set_smooth(ob, True, 50)
    return ob


def stone_stack(prefix, cx, cy, sx, sy, z0, z1, mats, rnd, course=0.19, jit=0.05, bevel=0.14, exact=False):
    """Square stack of big blocks (chimney / pillar): alternate courses turn 90 degrees."""
    objs = []
    n = max(1, round((z1 - z0) / course))
    h = (z1 - z0) / n
    for i in range(n):
        zc = z0 + h * (i + 0.5)
        for s in (-1, 1):
            if i % 2 == 0:
                size, loc = (sx, sy / 2, h), (cx, cy + s * sy / 4, zc)
            else:
                size, loc = (sx / 2, sy, h), (cx + s * sx / 4, cy, zc)
            g = 0.0 if exact else 0.006
            objs.append(stone(f"{prefix}_{i}{s}", (size[0] - g, size[1] - g, size[2] - g), loc,
                              mats[(i + (s > 0)) % len(mats)] if exact else mats[rnd.randrange(len(mats))], rnd,
                              jit=jit, bevel=bevel, seg=1))
    return objs


def plank_panel(prefix, x0, x1, z0, z1, y, thick, mats, rnd, n=5, bevel=0.004, gap=0.004):
    """Vertical boards side by side in the XZ plane."""
    objs = []
    w = (x1 - x0) / n
    for i in range(n):
        objs.append(K.box(f"{prefix}{i}", (w - gap, thick, z1 - z0 + rnd.uniform(-0.006, 0.006)),
                          loc=(x0 + w * (i + 0.5), y + rnd.uniform(-0.002, 0.002), (z0 + z1) / 2),
                          material=mats[i % len(mats)], bevel=bevel))
    return objs


def painted_wood(name, hexc, axis="z", n=2, s=30.0, chip=0.5, under="#8a7354", grime=None):
    """Old paint over wood: brush streaks, sun fade, chips down to the timber."""
    st = {"x": (0.09, 1, 1), "y": (1, 0.09, 1), "z": (1, 1, 0.09)}[axis]
    out = []
    for i in range(n):
        c = shade(hexc, 1.0 + 0.1 * (i - (n - 1) / 2))
        m = K.mat(f"{name}_{axis}{i}", c, rough=0.75)
        A = lambda ch, a, b: ("br", s * 0.8, a, b, st, 3 * i + ch, 0.12)
        B = lambda ch, a, b: ("br", s * 1.9, a, b, st, 3 * i + ch, 0.12)
        layers = [
            (shade(c, 0.84), ("isl", 0.4, 0.32), 0.6), (shade(c, 1.1, 0.03), ("isl", 0.68, 0.76), 0.6),
            (shade(c, 0.72), A(0, 0.42, 0.34), 0.65),
            (shade(c, 1.2, 0.04), A(1, 0.6, 0.68), 0.6),
            (shade(c, 1.35, 0.05), B(1, 0.8, 0.86), 0.5),
            (under, ("mul", A(2, 0.72, 0.78), B(0, 0.4, 0.5)), chip),
            (under, ("mul", ("edge", 0.35 / s, 0.03, 0.12), A(0, 0.3, 0.45)), chip * 0.9),
            (shade(under, 0.45), ("mul", ("hx_edge", s * 0.55, 0.025, {"x": (0.035, 1, 1), "y": (1, 0.035, 1), "z": (1, 1, 0.035)}[axis], i),
                                  A(1, 0.36, 0.28)), 0.7),
        ]
        if grime:
            layers.append(("#4a3d2e", ("mul", ("z", grime[1], grime[0]), A(2, 0.2, 0.6)), 0.5))
        recipe(m, layers, var=0.05, scale=s * 0.2, streak=st, grain=0.04, grain_scale=s * 2.5, dabs=0, strokes=0.0, lift=0.08)
        out.append(m)
    return out


def skep(prefix, loc, straw, dark, band, R=0.2, H=0.34, coils=9, seg=18, rot_z=0.0):
    """Coiled straw bee skep: a ridged dome, one ridge per straw rope."""
    prof = [(R * 0.2, 0.0), (R * 0.97, 0.0)]
    N = coils * 4
    for i in range(N + 1):
        t = i / N
        phi = t * math.pi / 2
        r = R * math.cos(phi) ** 0.75
        z = H * math.sin(phi) ** 1.05
        nr, nz_ = math.cos(phi), math.sin(phi)
        b = 0.013 * abs(math.sin(math.pi * coils * t)) ** 0.6
        prof.append((max(0.0, r + nr * b), z + nz_ * b))
    prof.append((0.0, prof[-1][1]))
    objs = [K.lathe(prefix, prof, seg=seg, material=straw)]
    objs.append(sweep(prefix + "_loop", [Vector((0.03 * math.cos(a), 0, H + 0.004 + 0.03 * math.sin(a)))
                                         for a in [math.pi * k / 6 for k in range(7)]], 0.008, straw, sides=5))
    objs.append(K.cyl(prefix + "_door", 0.036, 0.036, 0.03, loc=(0, -R * 0.985 - 0.012, 0.014), rot=(90, 0, 0),
                      material=dark, seg=10))
    objs.append(K.cyl(prefix + "_board", R * 1.2, R * 1.2, 0.03, loc=(0, 0, -0.03), material=band, seg=18))
    return xform(objs, K.T(loc, (0, 0, rot_z)))


def straw_mat(name="skep_straw"):
    m = K.mat(name, "#d3b06a", rough=0.95)
    st = (0.12, 0.12, 1)
    recipe(m, [("#a88648", ("noise", 110, 0.48, 0.6, st, 2), 0.65),
               ("#efd9a0", ("noise", 150, 0.55, 0.66, st, 4), 0.55),
               ("#8f8a78", ("mul", ("nz", 0.3, 0.9), ("noise", 9, 0.45, 0.6, (1, 1, 1), 3)), 0.5),
               ("#7b6337", ("noise", 14, 0.6, 0.7, (1, 1, 1), 8), 0.4)],
           var=0.12, scale=6, streak=st, grain=0.14, grain_scale=260, ao=0.75)
    return m


# ----------------------------------------------------------------------------- fruit crate
def _crate(wood_x, wood_y, wood_z, ir, rnd, L=0.5, Dp=0.34, H=0.27):
    objs = []
    t = 0.009
    for sx in (1, -1):
        for sy in (1, -1):
            objs.append(K.box(f"crate_post{sx}{sy}", (0.03, 0.03, H - 0.02), loc=(sx * (L / 2 - 0.024),
                                                                               sy * (Dp / 2 - 0.024), H / 2 - 0.008),
                              material=wood_z[(sx + sy) % 2], bevel=0.003))
    for i in range(5):       # floor
        y = -Dp / 2 + 0.035 + i * (Dp - 0.07) / 4
        objs.append(K.box(f"crate_floor{i}", (L - 0.004, 0.052, t), loc=(0, y, t / 2 + 0.012),
                          rot=(0, 0, rnd.uniform(-0.6, 0.6)), material=wood_x[i % len(wood_x)], bevel=0.002))
    for sx in (1, -1):       # runners under the floor
        objs.append(K.box(f"crate_runner{sx}", (0.03, Dp, 0.012), loc=(sx * (L / 2 - 0.05), 0, 0.006),
                          material=wood_y[0], bevel=0.002))
    for sy in (1, -1):       # long sides: three slats
        for i in range(3):
            z = 0.045 + i * 0.09 + rnd.uniform(-0.003, 0.003)
            objs.append(K.box(f"crate_side{sy}{i}", (L + rnd.uniform(-0.004, 0.006), t, 0.068),
                              loc=(rnd.uniform(-0.003, 0.003), sy * (Dp / 2 - t / 2), z),
                              rot=(0, rnd.uniform(-0.5, 0.5), 0), material=wood_x[(i + (sy > 0)) % len(wood_x)],
                              bevel=0.002))
            for sx in (1, -1):
                objs.append(K.cyl(f"crate_nail{sy}{i}{sx}", 0.004, 0.004, 0.003,
                                  loc=(sx * (L / 2 - 0.024), sy * (Dp / 2 + 0.001), z), rot=(-sy * 90, 0, 0),
                                  material=ir, seg=6))
    for sx in (1, -1):       # ends: boards with a hand hold gap
        for i, (z, hh) in enumerate(((0.065, 0.105), (0.215, 0.085))):
            objs.append(K.box(f"crate_end{sx}{i}", (t + 0.003, Dp - 2 * t - 0.002, hh),
                              loc=(sx * (L / 2 - 0.006), 0, z), material=wood_y[i % len(wood_y)], bevel=0.002))
    return objs


def _crate_mats():
    kw = dict(s=70, weather=0.3, wear=0.35)
    wx = wood("crate_wood", "#b4915e", axis="x", n=3, **kw)
    wy = wood("crate_wood", "#ab8856", axis="y", n=2, **kw)
    wz = wood("crate_wood", "#a07d4e", axis="z", n=2, **kw)
    for m in wx + wy + wz:
        paint.RECIPES[m.name]["layers"].append(("#5a4632", ("mul", ("z", 0.06, 0.0), ("br", 30, 0.3, 0.5)), 0.5))
    for m in wx:     # faded red stencil band on the middle slats
        paint.RECIPES[m.name]["layers"].insert(3, ("#b5452f", ("mul", ("mul", ("z", 0.118, 0.124), ("z", 0.152, 0.146)),
                                                                ("mul", ("ax", 0.2, 0.17), ("br", 60, 0.3, 0.42, (0.12, 1, 1), 6))),
                                                    0.8))
    return wx, wy, wz, iron("crate_nail", s=200, rust=0.6)


def build_fruit_crate():
    soft_brush(28)
    rnd = random.Random(4)
    return _crate(*_crate_mats(), rnd)


def apple_mats():
    out = []
    for nm, base, blush, fleck in (("red", "#c8452d", "#8e2a1e", "#e9c26a"), ("gold", "#e2a72e", "#d2603a", "#f2dc8a"),
                                   ("green", "#a9b84e", "#cf6a3c", "#d9dc8a")):
        m = K.mat("apple_" + nm, base, rough=0.42)
        recipe(m, [(blush, ("noise", 22, 0.48, 0.62, (1, 1, 1), 3), 0.7),
                   (fleck, ("noise", 60, 0.55, 0.66, (1, 1, 0.25), 5), 0.5),
                   (fleck, ("spots", 260, 0.2, False), 0.5),
                   ("#fff1cf", ("nz", 0.75, 1.0), 0.25)], var=0.1, scale=30, grain=0.05, grain_scale=300, ao=0.7)
        out.append(m)
    stem = K.mat("apple_stem", "#5b4028", rough=0.9)
    return out, stem


def build_fruit_crate_full():
    soft_brush(28)
    import flora
    rnd = random.Random(4)
    objs = _crate(*_crate_mats(), rnd)
    am, stem = apple_mats()
    k = 0
    z = 0.021
    for layer, (nx, ny) in enumerate(((6, 4), (5, 3), (4, 3))):
        r0 = 0.037
        z += r0 if layer == 0 else 0.058
        for i in range(nx):
            for j in range(ny):
                if layer == 2 and rnd.random() < 0.25:
                    continue
                r = r0 * rnd.uniform(0.9, 1.08)
                x = (i - (nx - 1) / 2) * 0.077 + rnd.uniform(-0.008, 0.008)
                y = (j - (ny - 1) / 2) * 0.077 + rnd.uniform(-0.008, 0.008)
                a = flora.apple_mesh(f"crate_apple{k}", r, (0, 0, 0), am[rnd.choice((0, 0, 0, 1, 1, 2))], stem,
                                     rot_z=rnd.uniform(0, 360))
                a.matrix_world = K.T((x, y, z + rnd.uniform(-0.004, 0.006)),
                                     (rnd.uniform(-35, 35), rnd.uniform(-35, 35), rnd.uniform(0, 360))) @ K.T(
                    (0, 0, -r * 0.62))
                objs.append(a)
                k += 1
    return objs


# ----------------------------------------------------------------------------- terrace wall
def gap_mat(name, hexc="#3b3936"):
    """The dark hearting seen in the gaps between stones."""
    m = K.mat(name, hexc, rough=1.0)
    recipe(m, [(shade(hexc, 0.6), ("noise", 9, 0.45, 0.6, (1, 1, 1), 2), 0.6),
               ("#4d5536", ("noise", 4, 0.5, 0.62, (1, 1, 1), 5), 0.4)], var=0.1, ao=0.8, lift=0.0)
    return m


def build_terrace_wall():
    soft_brush(9)
    rnd = random.Random(21)
    st = stone_mats("wall_stone", n=5, s=13, moss=0.6, lichen=0.5, grime=(0.0, 0.25))
    core = gap_mat("wall_core")
    moss = moss_mat("wall_moss")
    objs = dry_wall("tw", 3.06, [0.0, 0.74], 0.64, 0.52, st, rnd, course=0.225, sw=(0.2, 0.42))
    objs.append(K.box("tw_core", (2.86, 0.3, 0.72), loc=(0, 0, 0.36), material=core))
    objs += cap_stones("tw", 3.06, 0.72, 0.5, st, rnd, w=(0.2, 0.36), h=(0.16, 0.235))
    # moss lies over the cap in long cushions and runs down the face in a few places
    objs += wall_moss("tw_moss", objs, moss, rnd, -0.22, 0.91,
                      ((-0.98, 0.4, 0.36, 0.14, 0.045), (-0.12, 0.33, 0.32, 0.5, 0.05), (0.52, 0.32, 0.38, 0.1, 0.045),
                       (1.12, 0.33, 0.34, 0.56, 0.05)))
    for i, (x, y, s) in enumerate(((-1.0, -0.5, 0.2), (0.72, -0.52, 0.16), (0.98, -0.42, 0.12))):
        objs.append(fieldstone(f"tw_fallen{i}", (s * 1.5, s, s * 0.85), (x, y, s * 0.36), st[i % 5], rnd, rnd_k=0.9, chops=5,
                               rot=(rnd.uniform(-10, 10), 0, rnd.uniform(0, 180))))
    return objs


# ----------------------------------------------------------------------------- bee wall
def build_bee_wall():
    soft_brush(9)
    rnd = random.Random(33)
    st = stone_mats("bee_stone", n=4, s=13, moss=0.55, lichen=0.5, grime=(0.0, 0.3))
    slab = stone_mats("bee_slab", "#82745f", n=2, s=10, wash=True, moss=0.3, lichen=0.5)
    core = gap_mat("bee_core")
    moss = moss_mat("bee_moss")
    straw = straw_mat()
    dark = K.mat("skep_dark", "#1f1a14", rough=1.0)
    board = wood("skep_board", "#8a6e4a", axis="x", n=1, s=40, weather=0.5)[0]
    Lw, T0, T1, Ht = 3.3, 0.78, 0.66, 1.52
    NX = (-1.05, 0.0, 1.05)
    NW, NZ0, NZ1 = 0.58, 0.56, 1.14
    holes = [(x - NW / 2, x + NW / 2, NZ0, NZ1) for x in NX]
    holes += [(x - NW / 2 - 0.085, x + NW / 2 + 0.085, NZ0 - 0.09, NZ0) for x in NX]
    holes += [(x - NW / 2 - 0.125, x + NW / 2 + 0.125, NZ1, NZ1 + 0.13) for x in NX]
    objs = dry_wall("bw", Lw, [0.0, NZ0 - 0.09, NZ0, NZ1, NZ1 + 0.13, Ht], T0, T1, st, rnd, holes=holes, course=0.2,
                    sw=(0.2, 0.4))
    # core with the niches cut out of it
    corebox = K.box("bw_core", (Lw - 0.12, T1 - 0.2, Ht - 0.02), loc=(0, 0.02, Ht / 2), material=core)
    for i, x in enumerate(NX):
        cut = K.box(f"bw_cut{i}", (NW, 0.8, NZ1 - NZ0 + 0.3), loc=(x, -0.4 + 0.14, (NZ0 + NZ1) / 2))
        md = corebox.modifiers.new(f"b{i}", "BOOLEAN")
        md.operation = "DIFFERENCE"
        md.object = cut
        md.solver = "EXACT"
        corebox = K.apply_mods(corebox)
        K.D.objects.remove(cut, do_unlink=True)
    K.set_smooth(corebox, False)
    objs.append(corebox)
    yf = -T0 / 2 + 0.04
    for i, x in enumerate(NX):
        objs.append(fieldstone(f"bw_sill{i}", (NW + 0.16, 0.6, 0.095), (x, yf + 0.3 - 0.11, NZ0 - 0.045), slab[i % 2], rnd,
                               rnd_k=0.3, skew=0.05, chops=3))
        objs.append(fieldstone(f"bw_lintel{i}", (NW + 0.24, 0.5, 0.15), (x, yf + 0.25 - 0.03, NZ1 + 0.065), slab[(i + 1) % 2],
                               rnd, rnd_k=0.3, skew=0.05, chops=3))
        objs += skep(f"bw_skep{i}", (x + rnd.uniform(-0.02, 0.02), yf + 0.2, NZ0 + 0.03), straw, dark, board,
                     R=0.2 * rnd.uniform(0.95, 1.03), H=0.34 * rnd.uniform(0.94, 1.05), rot_z=rnd.uniform(-12, 12))
    objs += cap_stones("bw", Lw, Ht, T1 + 0.02, st, rnd, w=(0.22, 0.4), h=(0.13, 0.2))
    objs += wall_moss("bw_moss", objs, moss, rnd, -T1 / 2 + 0.04, Ht + 0.16,
                      ((-1.25, 0.32, 0.4, 0.16, 0.045), (-0.2, 0.36, 0.42, 0.08, 0.045), (0.5, 0.2, 0.3, 0.3, 0.045),
                       (1.3, 0.3, 0.4, 0.34, 0.05)))
    return objs


# ----------------------------------------------------------------------------- keeper's house
def slate_roof(name, M, width, slope_len, mats, rnd, pitch=0.33, expo=0.27, slate_len=0.42, thick=0.02):
    """Rows of individual slates on a roof plane. M maps (x across, s up the slope, n out of the roof)."""
    bm = bmesh.new()
    rows = int(slope_len / expo)
    cols = int(width / pitch)
    tilt = math.asin(min(0.9, thick * 1.2 / expo))
    for r in range(rows):
        off = (pitch / 2 if r % 2 else 0.0) + rnd.uniform(-0.02, 0.02)
        for c in range(-1, cols + 1):
            x0 = -width / 2 + c * pitch + off
            x1 = x0 + pitch - 0.008
            x0, x1 = max(x0, -width / 2), min(x1, width / 2)
            if x1 - x0 < 0.06:
                continue
            L = slate_len + rnd.uniform(-0.02, 0.02)
            slip = 0.0
            if rnd.random() < 0.035:
                slip = rnd.uniform(0.04, 0.1)
            s = r * expo + L / 2 - 0.06 - slip
            lift = 0.012 + L / 2 * math.sin(tilt) + rnd.uniform(0, 0.004)
            mm = M @ K.T(((x0 + x1) / 2, s, lift), (-math.degrees(tilt), 0, rnd.uniform(-1.5, 1.5) + (9 if slip else 0)),
                         (x1 - x0, L, thick))
            res = bmesh.ops.create_cube(bm, size=1.0, matrix=mm)
            mi = rnd.randrange(len(mats))
            for f in {f for v in res["verts"] for f in v.link_faces}:
                f.material_index = mi
    ob = K.obj_from_bm(name, bm, None, False)
    for m in mats:
        ob.data.materials.append(m)
    return ob


def build_keepers_house():
    soft_brush(7)
    rnd = random.Random(12)
    W, Dp, Hw, TH = 6.0, 4.2, 2.5, 0.4
    hx, hy = W / 2, Dp / 2
    rise = 2.0
    a = math.atan2(rise, hy)
    Hr = Hw + rise
    # the wall behind the facing stones: only seen as the dark joints between them
    wall = rubble_mat("house_wall", "#665845", sc=4.2, mortar="#3d3429", grime=(0.0, 0.7), moss=0.3)
    stn = stone_mats("house_stone", "#8c7758", n=3, s=8, moss=0.2, lichen=0.35, grime=(0.0, 0.6))
    for m in stn:      # soot and rain streaks under the eaves, green damp at the foot
        paint.RECIPES[m.name]["layers"].insert(-4, ("#5f5b55", ("mul", ("z", Hw - 0.6, Hw + 0.2),
                                                                ("noise", 3, 0.35, 0.6, (1, 1, 0.3), 4)), 0.35))
    dressed = [stn[0], stn[2], stn[1]]
    slates = []
    for i, c in enumerate(("#3d4653", "#474d58")):
        m = K.mat(f"house_slate{i}", c, rough=0.7)
        A = lambda ch, a, b: ("br", 5, a, b, (1, 0.6, 0.6), 3 * i + ch)
        recipe(m, [(shade(c, 0.82), ("isl", 0.3, 0.2), 0.7), (shade(c, 1.16), ("isl", 0.7, 0.8), 0.7),       # slate by slate
                   ("#5d5552", ("isl", 0.93, 0.935), 0.6),                                                 # a few brown ones
                   (shade(c, 0.82), A(0, 0.4, 0.3), 0.5), (shade(c, 1.2, 0.02), A(1, 0.62, 0.72), 0.45),
                   ("#8a8f98", ("mul", ("edge", 0.02, 0.05, 0.2), A(2, 0.4, 0.55)), 0.4),
                   ("#5e6038", ("mul", ("z", 3.4, 2.4), ("br", 1.8, 0.72, 0.8, (1, 1, 1), 5)), 0.45)],
               var=0.05, scale=2, grain=0.03, grain_scale=60, ao=0.6, lift=0.06, strokes=0.0, dabs=0)
        slates.append(m)
    under = K.mat("house_under", "#3a342c", rough=0.95)
    recipe(under, [], var=0.08, ao=0.6)
    soft_brush(14)        # woodwork and fittings are small: finer dabs
    tim_x = wood("house_timber", "#6b4a2f", axis="x", n=1, s=22, weather=0.3)[0]
    tim_z = wood("house_timber", "#74512f", axis="z", n=1, s=26, weather=0.25)[0]
    tim_s = tim_z
    pw = painted_wood("house_paint", "#a5412e", axis="z", n=1, s=26, chip=0.55, grime=(0.0, 0.5)) * 2
    pwx = pw[0]
    ir = iron("house_iron", "#3c3f41", s=30, rust=0.4)
    glass = K.mat("house_glass", "#5f7d8c", rough=0.15)
    recipe(glass, [("#cfe0d8", ("noise", 2.2, 0.52, 0.6, (1, 0.2, 1), 3), 0.55),
                   ("#2f3f4a", ("noise", 1.6, 0.5, 0.62, (0.3, 1, 1), 6), 0.6),
                   ("#f6e7c8", ("noise", 5, 0.62, 0.7, (1, 1, 1), 8), 0.5)], var=0.08, scale=3, grain=0.03, ao=0.6,
           lift=0.0)
    clay = K.mat("house_clay", "#b5583a", rough=0.85)
    recipe(clay, [("#8a3d28", ("noise", 12, 0.5, 0.62), 0.6), ("#d98e62", ("noise", 25, 0.56, 0.68), 0.5),
                  ("#2c2622", ("nz", 0.8, 1.0), 0.3),
                  ("#8a9358", ("mul", ("nz", 0.3, 0.9), ("noise", 5, 0.5, 0.6, (1, 1, 1), 4)), 0.5)], var=0.12)
    objs = []
    yf, yi = -hy, -hy + TH          # front wall outer / inner faces
    gx = hx - TH                    # gable inner face
    DW, DH = 0.92, 2.0              # door
    WX, WW, WZ0, WZ1 = 1.72, 0.92, 0.95, 1.95

    def wbox(nm, x0, x1, z0, z1, y0=yf, y1=yi):
        objs.append(K.box("house_" + nm, (x1 - x0, y1 - y0, z1 - z0), loc=((x0 + x1) / 2, (y0 + y1) / 2,
                                                                         (z0 + z1) / 2), material=wall))

    # front wall around the door and the two windows
    wbox("f0", -gx, -WX - WW / 2, 0, Hw)
    wbox("f1", -WX + WW / 2, -DW / 2, 0, Hw)
    wbox("f2", DW / 2, WX - WW / 2, 0, Hw)
    wbox("f3", WX + WW / 2, gx, 0, Hw)
    for sx in (-1, 1):
        wbox(f"fu{sx}", sx * WX - WW / 2, sx * WX + WW / 2, 0, WZ0)
        wbox(f"fo{sx}", sx * WX - WW / 2, sx * WX + WW / 2, WZ1, Hw)
    wbox("fd", -DW / 2, DW / 2, DH, Hw)
    wbox("back", -gx, gx, 0, Hw, hy - TH, hy)
    gable = [(-hy, 0), (hy, 0), (hy, Hw), (0, Hr), (-hy, Hw)]
    GM = Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
    for sx in (-1, 1):
        g = extrude_poly(f"house_gable{sx}", gable, 0, TH, wall, M=Matrix.Translation((gx if sx > 0 else -hx, 0, 0)) @ GM)
        K.set_smooth(g, False)
        objs.append(g)
    # dark inside so the door and window reveals have something behind them
    objs.append(K.box("house_inside", (2 * gx, 0.05, Hw), loc=(0, yi + 0.03, Hw / 2), material=under))
    # rubble facing: every stone modelled as a low cushion, with real joints
    LT = DH + 0.27
    f_holes = [(-DW / 2 - 0.26, DW / 2 + 0.26, 0.0, LT)]
    f_holes += [(sx * WX - WW / 2 - 0.21, sx * WX + WW / 2 + 0.21, WZ0 - 0.11, LT) for sx in (-1, 1)]
    col = lambda u_, v_, n_: Matrix((u_, v_, n_)).transposed().to_4x4()
    Z = (0, 0, 1)
    objs.append(rubble_face("house_rub_f", Matrix.Translation((0, yf, 0)) @ col((1, 0, 0), Z, (0, -1, 0)),
                            -hx + 0.3, hx - 0.3, 0.0, Hw, stn, rnd, holes=f_holes, breaks=(WZ0 - 0.11, LT)))
    objs.append(rubble_face("house_rub_b", Matrix.Translation((0, hy, 0)) @ col((-1, 0, 0), Z, (0, 1, 0)),
                            -hx + 0.3, hx - 0.3, 0.0, Hw, stn, rnd))
    rake = lambda u_: Hr - rise * abs(u_) / hy - 0.05
    objs.append(rubble_face("house_rub_r", Matrix.Translation((hx, 0, 0)) @ col((0, 1, 0), Z, (1, 0, 0)),
                            -hy + 0.3, hy - 0.3, 0.0, Hr, stn, rnd, top=rake,
                            holes=[(-0.97, -0.13, 2.84, 3.68), (-0.4, 0.4, Hr - 0.72, Hr)], breaks=(2.84, 3.68)))
    objs.append(rubble_face("house_rub_l", Matrix.Translation((-hx, 0, 0)) @ col((0, -1, 0), Z, (-1, 0, 0)),
                            -hy + 0.3, hy - 0.3, 0.0, Hr, stn, rnd, top=rake,
                            holes=[(-0.42, 0.42, 2.84, 3.68)], breaks=(2.84, 3.68)))
    # squared stones up both sides of the door
    for sx in (-1, 1):
        z = 0.0
        for i, h in enumerate((0.42, 0.36, 0.44, 0.38, 0.4)):
            objs.append(fieldstone(f"house_jamb{sx}{i}", (0.27, 0.3, h * 1.02), (sx * (DW / 2 + 0.135), yf + 0.09 - 0.012 * (i % 2), z + h / 2),
                                   stn[(i + (sx > 0)) % 3], rnd, cuts=1, rnd_k=0.2, lump=0.08, skew=0.04, chops=1))
            z += h
    # big corner stones, long and short sides alternating
    for sx in (-1, 1):
        for sy in (-1, 1):
            n = 8
            h = Hw / n
            for i in range(n):
                lx, ly = (0.7, 0.42) if i % 2 == 0 else (0.42, 0.7)
                objs.append(fieldstone(f"house_q{sx}{sy}{i}", (lx, ly, h * 1.04),
                                       (sx * (hx + 0.06 - lx / 2), sy * (hy + 0.06 - ly / 2), h * (i + 0.5)),
                                       stn[(i + (sx > 0) + (sy > 0)) % 3], rnd, cuts=1, rnd_k=0.3, lump=0.08,
                                       skew=0.05, chops=1))
    # plinth course
    # roof: two slabs with slates
    over_e, over_g = 0.3, 0.3
    Ls = (hy + over_e) / math.cos(a)
    RW = W + 2 * over_g
    zr = Hr + 0.12
    for sgn in (-1, 1):
        eave = Vector((0, sgn * (hy + over_e), zr - (hy + over_e) * math.tan(a)))
        ridge = Vector((0, 0, zr))
        objs.append(bar(f"house_roofslab{sgn}", eave, ridge, RW - 0.04, 0.09, under))
        sdir = (ridge - eave).normalized()
        nrm = Vector((0, sgn * math.sin(a), math.cos(a)))
        xdir = sdir.cross(nrm)
        Mr = Matrix.Translation(eave + nrm * 0.045) @ Matrix((xdir, sdir, nrm)).transposed().to_4x4()
        objs.append(slate_roof(f"house_slates{sgn}", Mr, RW, Ls - 0.02, slates, rnd))
        # barge boards and fascia
        for sx in (-1, 1):
            objs.append(bar(f"house_barge{sgn}{sx}", eave + Vector((sx * (RW / 2 - 0.02), 0, -0.07)) - sdir * 0.02,
                            ridge + Vector((sx * (RW / 2 - 0.02), 0, -0.07)), 0.035, 0.2, tim_s))
        objs.append(bar(f"house_fascia{sgn}", eave + Vector((-RW / 2, 0, -0.05)), eave + Vector((RW / 2, 0, -0.05)),
                        0.035, 0.17, tim_x, up=nrm))
        # rafter ends under the eaves
        for i in range(9):
            x = -hx + 0.25 + i * (W - 0.5) / 8
            p = eave + Vector((x, 0, 0)) - nrm * 0.1
            objs.append(bar(f"house_rafter{sgn}{i}", p + sdir * 0.02, p + sdir * 0.62, 0.07, 0.1, tim_s, up=nrm))
    # ridge tiles
    x = -RW / 2
    i = 0
    while x < RW / 2 - 0.05:
        L = min(0.46, RW / 2 - x)
        objs.append(rod(f"house_ridge{i}", (x + 0.006, 0, zr + 0.05 + rnd.uniform(-0.006, 0.006)),
                        (x + L - 0.006, 0, zr + 0.05 + rnd.uniform(-0.006, 0.006)), 0.135, slates[0], r2=0.125, seg=8))
        x += L
        i += 1
    # chimney on the right gable
    cx = gx + TH / 2 - 0.02
    objs += stone_stack("house_chim", cx, 0, 0.82, 0.66, Hr - 0.7, Hr + 1.0, dressed, rnd, course=0.2, jit=0.045)
    objs.append(stone("house_chimcap", (0.98, 0.82, 0.09), (cx, 0, Hr + 1.045), dressed[1], rnd, jit=0.04, bevel=0.2,
                      seg=2))
    for sx in (-1, 1):
        objs.append(K.lathe(f"house_pot{sx}", [(0.0, 0.0), (0.13, 0.0), (0.125, 0.05), (0.1, 0.09), (0.095, 0.3),
                                               (0.115, 0.32), (0.115, 0.36), (0.085, 0.36), (0.085, 0.3), (0.0, 0.3)],
                            seg=12, loc=(cx + sx * 0.2, 0, Hr + 1.09), material=clay))
    # small loft windows in the gables (the right one sits beside the flue)
    for sx in (-1, 1):
        xo = sx * (hx + 0.012)
        yo = -0.55 if sx > 0 else 0.0
        objs.append(K.box(f"house_loftglass{sx}", (0.03, 0.44, 0.5), loc=(xo, yo, 3.2), material=glass))
        for nm, size, loc in (("a", (0.05, 0.06, 0.6), (xo, yo - 0.25, 3.2)), ("b", (0.05, 0.06, 0.6), (xo, yo + 0.25, 3.2)),
                              ("c", (0.05, 0.56, 0.06), (xo, yo, 3.47)), ("d", (0.04, 0.04, 0.5), (xo, yo, 3.2))):
            objs.append(K.box(f"house_loft{nm}{sx}", size, loc=loc, material=tim_z if size[2] > 0.3 else tim_s, bevel=0.005))
        objs.append(stone(f"house_loftsill{sx}", (0.16, 0.7, 0.09), (xo, yo, 2.9), dressed[1], rnd, jit=0.04, bevel=0.16))
        objs.append(stone(f"house_loftlintel{sx}", (0.12, 0.8, 0.16), (xo, yo, 3.58), dressed[0], rnd, jit=0.04, bevel=0.12))
    # door
    yd = yf + 0.2
    objs += plank_panel("house_door", -DW / 2 + 0.07, DW / 2 - 0.07, 0.03, DH - 0.07, yd, 0.045, pw, rnd, n=5)
    for sx in (-1, 1):
        objs.append(K.box(f"house_dframe{sx}", (0.08, 0.14, DH), loc=(sx * (DW / 2 - 0.04), yd + 0.01, DH / 2),
                          material=tim_z, bevel=0.006))
    objs.append(K.box("house_dhead", (DW, 0.14, 0.08), loc=(0, yd + 0.01, DH - 0.04), material=tim_x, bevel=0.006))
    for z in (0.42, 1.55):
        objs.append(extrude_poly(f"house_hinge{z}", [(-0.36, -0.03), (0.2, -0.018), (0.3, 0.0), (0.2, 0.018),
                                                     (-0.36, 0.03)], 0, 0.008, ir,
                                 M=K.T((0.0, yd - 0.023, z), (90, 0, 0))))
    objs.append(K.torus("house_ring", 0.045, 0.007, loc=(0.27, yd - 0.035, 1.02), rot=(90, 0, 0), material=ir, seg=14,
                        rseg=5))
    objs.append(K.cyl("house_ringplate", 0.03, 0.03, 0.01, loc=(0.27, yd - 0.022, 1.07), rot=(90, 0, 0), material=ir,
                      seg=10))
    objs.append(stone("house_dlintel", (DW + 0.5, TH + 0.06, 0.26), (0, yf + TH / 2 - 0.04, DH + 0.13), dressed[0], rnd,
                      jit=0.03, bevel=0.1))
    objs.append(stone("house_step", (DW + 0.5, 0.55, 0.14), (0, yf - 0.2, 0.07), dressed[2], rnd, jit=0.05, bevel=0.14,
                      seg=2))
    objs.append(stone("house_step2", (DW + 1.0, 0.5, 0.07), (0.05, yf - 0.6, 0.035), dressed[1], rnd, jit=0.06,
                      bevel=0.2, seg=2))
    # windows with shutters
    for sx in (-1, 1):
        cxw = sx * WX
        yw = yf + 0.16
        objs.append(K.box(f"house_glass{sx}", (WW, 0.02, WZ1 - WZ0), loc=(cxw, yw + 0.03, (WZ0 + WZ1) / 2),
                          material=glass))
        for nm, size, loc in (("l", (0.07, 0.07, WZ1 - WZ0), (cxw - WW / 2 + 0.035, yw, (WZ0 + WZ1) / 2)),
                              ("r", (0.07, 0.07, WZ1 - WZ0), (cxw + WW / 2 - 0.035, yw, (WZ0 + WZ1) / 2)),
                              ("m", (0.045, 0.05, WZ1 - WZ0), (cxw, yw, (WZ0 + WZ1) / 2))):
            objs.append(K.box(f"house_wf{nm}{sx}", size, loc=loc, material=tim_z, bevel=0.005))
        for nm, size, loc in (("t", (WW, 0.07, 0.07), (cxw, yw, WZ1 - 0.035)), ("b", (WW, 0.07, 0.07), (cxw, yw, WZ0 + 0.035)),
                              ("h", (WW, 0.045, 0.04), (cxw, yw + 0.002, (WZ0 + WZ1) / 2 + 0.08))):
            objs.append(K.box(f"house_wf{nm}{sx}", size, loc=loc, material=tim_x, bevel=0.005))
        objs.append(stone(f"house_wlintel{sx}", (WW + 0.4, TH + 0.06, 0.28), (cxw, yf + TH / 2 - 0.04, WZ1 + 0.14),
                          dressed[(sx > 0) + 1], rnd, jit=0.03, bevel=0.1))
        objs.append(stone(f"house_wsill{sx}", (WW + 0.24, 0.34, 0.1), (cxw, yf + 0.08, WZ0 - 0.05), dressed[sx > 0], rnd,
                          jit=0.04, bevel=0.16, seg=2))
        for ss in (-1, 1):
            sxc = cxw + ss * (WW / 2 + 0.26)
            sh = plank_panel(f"house_sh{sx}{ss}", sxc - 0.22, sxc + 0.22, WZ0 - 0.02, WZ1 + 0.03, yf - 0.1, 0.03, pw,
                             rnd, n=3)
            for z in (WZ0 + 0.16, WZ1 - 0.16):
                sh.append(K.box(f"house_shb{sx}{ss}{z}", (0.43, 0.022, 0.07), loc=(sxc, yf - 0.125, z), material=pwx,
                                bevel=0.004))
            xform(sh, K.T((sxc, yf, 0), (0, 0, ss * rnd.uniform(-3, 7))) @ K.T((-sxc, -yf, 0)))
            objs += sh
    # moss: cushions low on the roof, on the step and where the walls meet the ground
    moss = moss_mat("house_moss", s=26)
    ez = zr - (hy + over_e) * math.tan(a)
    for i, (x, d) in enumerate(((-2.6, 0.35), (-1.9, 0.2), (-0.3, 0.3), (1.2, 0.22), (2.5, 0.5), (2.9, 0.25), (0.4, 1.3),
                                (-1.2, 0.9))):
        objs += xform(moss_patch(f"house_rm{i}", (0, 0, 0), rnd.uniform(0.09, 0.14), moss, rnd, tris=90, n=rnd.choice((2, 3, 4)),
                                 scale=(1, 1, 0.3)),
                      K.T((x, -(hy + over_e) + d * math.cos(a), ez + d * math.sin(a) + 0.075), (math.degrees(a), 0, 0)))
    for i, (x, y) in enumerate(((-2.2, yf - 0.06), (2.75, yf - 0.05), (0.75, yf - 0.42), (hx + 0.05, -1.0),
                                (hx + 0.06, 1.3), (-hx - 0.05, 0.4), (-1.0, hy + 0.05), (1.6, hy + 0.06))):
        objs += moss_patch(f"house_gm{i}", (x, y, 0.03), rnd.uniform(0.09, 0.14), moss, rnd, tris=90, n=3, scale=(1, 1, 0.5),
                           along=(1, 0, 0) if abs(y) > hy - 0.5 and abs(x) < hx else (0, 1, 0))
    # water butt under the left eave and a bench by the door
    bw = tim_z
    bx, by = -hx + 0.55, yf - 0.48
    objs.append(K.lathe("house_butt", [(0.0, 0.0), (0.27, 0.0), (0.31, 0.2), (0.33, 0.42), (0.31, 0.66), (0.275, 0.84),
                                       (0.25, 0.84), (0.25, 0.79), (0.0, 0.79)], seg=18, loc=(bx, by, 0), material=bw))
    water = glass
    objs.append(K.cyl("house_buttwater", 0.25, 0.25, 0.004, loc=(bx, by, 0.79), material=water, seg=18))
    for z, r in ((0.12, 0.3), (0.42, 0.336), (0.72, 0.303)):
        objs.append(K.torus(f"house_hoop{z}", r, 0.012, loc=(bx, by, z), scale=(1, 1, 1.8), material=ir, seg=20,
                            rseg=5))
    bxc = 1.02 + 0.0
    objs.append(K.box("house_bench", (1.25, 0.3, 0.05), loc=(WX, yf - 0.3, 0.44), rot=(0, 0.6, 0), material=tim_x,
                      bevel=0.008))
    for sx in (-1, 1):
        objs.append(stone(f"house_benchleg{sx}", (0.24, 0.3, 0.42), (WX + sx * 0.42, yf - 0.3, 0.21), dressed[sx > 0],
                          rnd, jit=0.06, bevel=0.16, seg=2))
    return objs


# ----------------------------------------------------------------------------- rail cart
def build_rail_cart():
    soft_brush(12)
    rnd = random.Random(17)
    sl = wood("rail_sleeper", "#5c4633", axis="x", n=3, s=22, weather=0.45, wear=0.25)
    wx = wood("cart_wood", "#8f6e48", axis="x", n=3, s=30, weather=0.35, wear=0.4)
    wy = wood("cart_wood", "#86663f", axis="y", n=2, s=30, weather=0.35)
    wz = wood("cart_wood", "#86663f", axis="z", n=2, s=30, weather=0.3)
    railm = iron("rail_iron", "#5a5350", s=18, rust=0.75, rough=0.6, metal=0.4)
    paint.RECIPES[railm.name]["layers"].append(("#c5c9c8", ("nz", 0.85, 1.0), 0.75))     # polished running surface
    ir = iron("cart_iron", "#45494b", s=30, rust=0.5)
    gravel = K.mat("rail_ballast", "#9a9384", rough=1.0)
    recipe(gravel, [("#7b766a", ("hx_cell", 55, 0.35, 0.25, (1, 1, 1), 1), 0.8),
                    ("#bdb5a2", ("hx_cell", 55, 0.6, 0.7, (1, 1, 1), 1), 0.7),
                    ("#55514a", ("hx_edge", 55, 0.1, (1, 1, 1), 1), 0.7),
                    ("#7d8a55", ("noise", 3, 0.56, 0.66, (1, 1, 1), 4), 0.45)], var=0.1, scale=3, ao=0.6)
    objs = []
    TL, G = 2.7, 0.3
    # ballast bed
    bx, by = 0.6, TL / 2
    bed = extrude_poly("rail_bed", spline([(-bx, -by - 0.12), (bx, -by - 0.12), (bx + 0.12, -by), (bx + 0.14, 0), (bx + 0.12, by),
                                           (bx, by + 0.12), (-bx, by + 0.12), (-bx - 0.12, by), (-bx - 0.14, 0),
                                           (-bx - 0.12, -by)], 3, closed=True), 0.0, 0.07, gravel, bevel=0.05, seg=2)
    K.displace_noise(bed, 0.01, 9, seed=2)
    objs.append(bed)
    n = 6
    for i in range(n):
        y = -TL / 2 + 0.2 + i * (TL - 0.4) / (n - 1)
        objs.append(K.box(f"rail_sleeper{i}", (1.02 + rnd.uniform(-0.05, 0.05), 0.17, 0.09),
                          loc=(rnd.uniform(-0.02, 0.02), y, 0.085), rot=(0, 0, rnd.uniform(-2, 2)),
                          material=sl[i % 3], bevel=0.012))
        for sx in (-1, 1):
            for dx in (-0.045, 0.045):
                objs.append(K.box(f"rail_spike{i}{sx}{dx}", (0.022, 0.022, 0.018),
                                  loc=(sx * (G + 0.015) + dx, y + dx * 0.6, 0.137), material=ir))
    prof = [(-0.032, 0.0), (0.032, 0.0), (0.032, 0.01), (0.008, 0.018), (0.008, 0.045), (0.017, 0.05), (0.017, 0.066),
            (-0.017, 0.066), (-0.017, 0.05), (-0.008, 0.045), (-0.008, 0.018), (-0.032, 0.01)]
    for sx in (-1, 1):
        r = extrude_poly(f"rail_rail{sx}", prof, -TL / 2, TL / 2, railm, M=K.T((sx * (G + 0.015), 0, 0.13), (90, 0, 0)))
        K.set_smooth(r, False)
        objs.append(r)
    RT = 0.13 + 0.066       # rail top
    WR = 0.14
    AZ = RT + WR
    wprof = [(0.0, -0.04), (0.032, -0.04), (0.034, -0.022), (0.11, -0.017), (0.116, -0.032), (WR + 0.026, -0.032),
             (WR + 0.026, -0.022), (WR + 0.002, -0.016), (WR - 0.002, 0.03), (0.116, 0.03), (0.108, 0.006),
             (0.036, 0.012), (0.032, 0.045), (0.0, 0.045)]
    cart = []
    for sy in (-1, 1):
        y = sy * 0.36
        for sx in (-1, 1):
            cart.append(K.lathe(f"cart_wheel{sx}{sy}", wprof, seg=20, loc=(sx * (G + 0.015), y, AZ),
                                rot=(0, sx * 90, 0), material=ir))
        cart.append(rod(f"cart_axle{sy}", (-G - 0.05, y, AZ), (G + 0.05, y, AZ), 0.02, ir, seg=8))
    # frame: solebars inside the wheels, headstocks, deck
    SB = AZ + 0.11
    for sx in (-1, 1):
        cart.append(K.box(f"cart_sole{sx}", (0.075, 1.16, 0.12), loc=(sx * 0.2, 0, SB), material=wy[sx > 0], bevel=0.006))
        for sy in (-1, 1):
            cart.append(K.box(f"cart_pedestal{sx}{sy}", (0.02, 0.15, 0.16), loc=(sx * 0.245, sy * 0.36, AZ + 0.03),
                              material=ir, bevel=0.004))
    DZ = SB + 0.06
    for sy in (-1, 1):
        cart.append(K.box(f"cart_head{sy}", (0.86, 0.085, 0.13), loc=(0, sy * 0.615, SB + 0.005), material=wx[sy > 0],
                          bevel=0.008))
        for sx in (-1, 1):   # dumb buffers
            cart.append(K.box(f"cart_buffer{sy}{sx}", (0.11, 0.06, 0.1), loc=(sx * 0.25, sy * 0.68, SB + 0.005),
                              material=wz[0], bevel=0.008))
    for i in range(8):
        y = -0.57 + i * 1.14 / 7
        cart.append(K.box(f"cart_deck{i}", (0.86 + rnd.uniform(-0.012, 0.012), 0.158, 0.032), loc=(0, y, DZ + 0.016),
                          rot=(0, 0, rnd.uniform(-0.4, 0.4)), material=wx[i % 3], bevel=0.005))
    DT = DZ + 0.032
    # low slatted sides on corner stakes
    for sx in (-1, 1):
        for sy in (-1, 1):
            tall = 0.98 if sy > 0 else 0.42
            cart.append(K.box(f"cart_stake{sx}{sy}", (0.05, 0.05, tall + 0.2), loc=(sx * 0.4, sy * 0.59, DT + tall / 2 - 0.1),
                              material=wz[(sx > 0) ^ (sy > 0)], bevel=0.006))
        for k, z in enumerate((0.1, 0.27)):
            cart.append(K.box(f"cart_side{sx}{k}", (0.022, 1.24, 0.12), loc=(sx * 0.435, 0, DT + z),
                              rot=(rnd.uniform(-0.5, 0.5), 0, 0), material=wy[(k + (sx > 0)) % 2], bevel=0.004))
        cart.append(K.box(f"cart_midstake{sx}", (0.04, 0.05, 0.36), loc=(sx * 0.402, 0.0, DT + 0.16), material=wz[1],
                          bevel=0.005))
    for sy in (-1, 1):
        for k, z in enumerate((0.1, 0.27)):
            cart.append(K.box(f"cart_end{sy}{k}", (0.78, 0.022, 0.12), loc=(0, sy * 0.625, DT + z), material=wx[(k + 1) % 3],
                              bevel=0.004))
    for sx in (-1, 1):
        for sy in (-1, 1):
            for z in (0.1, 0.27):
                cart.append(K.box(f"cart_strap{sx}{sy}{z}", (0.012, 0.11, 0.035), loc=(sx * 0.449, sy * 0.57, DT + z), material=ir,
                                  bevel=0.003))
    cart.append(bar("cart_brake", (0.47, 0.5, SB - 0.02), (0.47, 0.18, DT + 0.52), 0.014, 0.035, ir, bevel=0.004))
    cart.append(K.sphere("cart_brakeknob", 0.028, loc=(0.47, 0.17, DT + 0.54), material=wz[0], seg=8, rings=6))
    cart.append(K.box("cart_brakeshoe", (0.05, 0.05, 0.11), loc=(G + 0.015, 0.36 + WR + 0.03, AZ + 0.02), rot=(-20, 0, 0), material=wz[1],
                      bevel=0.006))
    # push bar across the tall rear stakes
    cart.append(rod("cart_pushbar", (-0.47, 0.59, DT + 0.92), (0.47, 0.59, DT + 0.92), 0.022, wx[0], seg=10))
    for sx in (-1, 1):
        cart.append(K.torus(f"cart_barring{sx}", 0.03, 0.007, loc=(sx * 0.4, 0.59, DT + 0.92), rot=(0, 90, 0),
                            material=ir, seg=10, rseg=5))
        cart.append(bar(f"cart_stay{sx}", (sx * 0.428, 0.56, DT + 0.75), (sx * 0.428, 0.2, DT + 0.3), 0.008, 0.03, ir))
    # coupling hook at the front, brake block lever on the side
    hook = [Vector((0, -0.655, SB)), Vector((0, -0.72, SB)), Vector((0, -0.76, SB - 0.03)), Vector((0, -0.74, SB - 0.07)),
            Vector((0, -0.7, SB - 0.06))]
    cart.append(sweep("cart_hook", spline(hook, 4), 0.011, ir, sides=6))
    cart.append(K.box("cart_hookplate", (0.12, 0.012, 0.09), loc=(0, -0.662, SB), material=ir, bevel=0.003))
    objs += cart
    return objs


# ----------------------------------------------------------------------------- cider press
def build_cider_press():
    soft_brush(12)
    rnd = random.Random(9)
    kw = dict(s=16, weather=0.15, wear=0.3)
    wz = wood("press_oak", "#7d5a36", axis="z", n=2, **kw)
    wx = wood("press_oak", "#80603a", axis="x", n=2, **kw)
    wy = wood("press_oak", "#775633", axis="y", n=2, **kw)
    stave = wood("press_stave", "#9a7446", axis="z", n=3, s=34, wear=0.2)
    stain = ("#5e3d1e", ("mul", ("z", 1.3, 0.55), ("br", 7, 0.3, 0.5, (1, 1, 0.3), 4)), 0.4)
    for m in wz + wx + wy + stave:
        paint.RECIPES[m.name]["layers"].append(stain)
        paint.RECIPES[m.name]["layers"].append(("#3f3324", ("mul", ("z", 0.25, 0.0), ("br", 9, 0.3, 0.5)), 0.5))
    ir = iron("press_iron", "#44484a", s=28, rust=0.55)
    juice = K.mat("press_juice", "#9a6420", rough=0.2)
    recipe(juice, [("#d9a23c", ("noise", 14, 0.5, 0.62), 0.6)], var=0.1, lift=0.05)
    pulp = K.mat("press_pomace", "#a88648", rough=0.95)
    recipe(pulp, [("#7a5a2c", ("spots", 70, 0.3, False), 0.7), ("#d7c184", ("noise", 40, 0.55, 0.66), 0.6)], var=0.15)
    objs = []
    UX = 0.66
    # sills, uprights, bed beams, head beam
    for sx in (-1, 1):
        objs.append(K.box(f"press_sill{sx}", (0.18, 1.4, 0.15), loc=(sx * UX, 0, 0.075), material=wy[sx > 0], bevel=0.012))
        objs.append(K.box(f"press_post{sx}", (0.18, 0.19, 2.06), loc=(sx * UX, 0, 0.15 + 1.03), rot=(0, 0, 0),
                          material=wz[sx > 0], bevel=0.012))
        for sy in (-1, 1):
            objs.append(bar(f"press_strut{sx}{sy}", (sx * UX, sy * 0.6, 0.15), (sx * UX, sy * 0.08, 0.72), 0.09, 0.09,
                            wz[sy > 0], bevel=0.008, up=(0, sy, 0)))
    for sy in (-1, 1):
        objs.append(K.box(f"press_bed{sy}", (1.62, 0.16, 0.2), loc=(0, sy * 0.24, 0.55), material=wx[sy > 0], bevel=0.012))
    BT = 0.65
    HB = 1.92
    objs.append(K.box("press_headbeam", (1.78, 0.28, 0.26), loc=(0, 0, HB + 0.13), material=wx[0], bevel=0.016))
    for sx in (-1, 1):
        objs.append(bar(f"press_knee{sx}", (sx * (UX - 0.08), 0, 1.5), (sx * 0.28, 0, HB + 0.02), 0.1, 0.09, wx[1],
                        bevel=0.008, up=(0, 1, 0)))
        for sy in (-1, 1):   # pegs through the joints
            objs.append(rod(f"press_peg{sx}{sy}", (sx * UX, sy * 0.15, HB + 0.13), (sx * UX, sy * 0.11, HB + 0.13),
                            0.018, wz[0], seg=6))
        objs.append(rod(f"press_pegb{sx}", (sx * UX, -0.11, 0.55), (sx * UX, 0.11, 0.55), 0.018, wz[1], seg=6))
    # tray with rim and a spout to the front
    for i in range(6):
        x = -0.5 + (i + 0.5) / 6
        objs.append(K.box(f"press_tray{i}", (1.0 / 6 - 0.004, 1.04, 0.05), loc=(x, -0.02, BT + 0.025), material=wy[i % 2],
                          bevel=0.004))
    for nm, size, loc in (("l", (0.05, 1.08, 0.1), (-0.525, -0.02, BT + 0.07)), ("r", (0.05, 1.08, 0.1), (0.525, -0.02, BT + 0.07)),
                          ("b", (1.1, 0.05, 0.1), (0, 0.5, BT + 0.07)), ("f1", (0.46, 0.05, 0.1), (-0.32, -0.54, BT + 0.07)),
                          ("f2", (0.46, 0.05, 0.1), (0.32, -0.54, BT + 0.07))):
        objs.append(K.box("press_rim" + nm, size, loc=loc, material=(wy if size[1] > size[0] else wx)[0], bevel=0.008))
    objs.append(K.box("press_spout", (0.17, 0.3, 0.025), loc=(0, -0.66, BT + 0.02), rot=(-9, 0, 0), material=wy[1],
                      bevel=0.004))
    for sx in (-1, 1):
        objs.append(K.box(f"press_spoutside{sx}", (0.02, 0.3, 0.06), loc=(sx * 0.085, -0.66, BT + 0.04), rot=(-9, 0, 0),
                          material=wy[0], bevel=0.004))
    objs.append(K.box("press_spoutjuice", (0.11, 0.3, 0.006), loc=(0, -0.66, BT + 0.036), rot=(-9, 0, 0), material=juice))
    objs.append(K.box("press_trayjuice", (0.98, 1.0, 0.006), loc=(0, -0.02, BT + 0.053), material=juice))
    # slatted basket with iron hoops
    BR, BH, BZ = 0.37, 0.52, BT + 0.055
    ns = 22
    for i in range(ns):
        a = 2 * math.pi * i / ns
        c, s = math.cos(a), math.sin(a)
        p = Vector((BR * c, BR * s, BZ))
        objs.append(bar(f"press_stave{i}", p, p + Vector((0, 0, BH + rnd.uniform(-0.008, 0.008))), 0.076, 0.024,
                        stave[i % 3], bevel=0.004, up=(c, s, 0)))
    for i, z in enumerate((0.07, 0.26, 0.45)):
        objs.append(K.lathe(f"press_hoop{i}", [(BR + 0.012, 0.0), (BR + 0.02, 0.0), (BR + 0.02, 0.045), (BR + 0.012, 0.045),
                                               (BR + 0.012, 0.0)], seg=28, loc=(0, 0, BZ + z), material=ir, close=False))
    objs.append(K.cyl("press_pomace", BR - 0.01, BR - 0.01, BH - 0.14, loc=(0, 0, BZ), material=pulp, seg=22))
    FZ = BZ + BH - 0.14
    objs.append(K.cyl("press_follower", BR - 0.03, BR - 0.03, 0.07, loc=(0, 0, FZ), material=wx[1], seg=22))
    objs.append(K.box("press_block1", (0.56, 0.16, 0.12), loc=(0, 0, FZ + 0.13), material=wx[0], bevel=0.01))
    objs.append(K.box("press_block2", (0.2, 0.3, 0.12), loc=(0, 0, FZ + 0.25), material=wy[0], bevel=0.01))
    SZ = FZ + 0.31
    # screw: hub with the lever bar, threaded shaft up through the head beam
    objs.append(K.lathe("press_hub", [(0.0, 0.0), (0.085, 0.0), (0.11, 0.02), (0.11, 0.17), (0.085, 0.19), (0.0, 0.19)], seg=16,
                        loc=(0, 0, SZ), material=wz[0]))
    for i, z in enumerate((0.03, 0.15)):
        objs.append(K.torus(f"press_hubband{i}", 0.111, 0.008, loc=(0, 0, SZ + z), scale=(1, 1, 2), material=ir, seg=18,
                            rseg=5))
    top = HB + 0.26 + 0.22
    objs.append(rod("press_screw", (0, 0, SZ + 0.19), (0, 0, top), 0.055, wz[1], seg=14))
    hl = helix((0, 0, SZ + 0.2), (0, 0, top - 0.02), 0.058, (top - SZ - 0.22) / 0.075, per=10)
    objs.append(sweep("press_thread", hl, 0.019, wz[0], sides=4))
    objs.append(K.box("press_nut", (0.3, 0.3, 0.07), loc=(0, 0, HB + 0.26 + 0.035), material=wy[1], bevel=0.01))
    la = math.radians(28)
    ld = Vector((math.cos(la), -math.sin(la), 0))
    lz = SZ + 0.095
    objs.append(rod("press_lever", ld * -0.36 + Vector((0, 0, lz)), ld * 0.98 + Vector((0, 0, lz + 0.02)), 0.03, wx[0],
                    r2=0.022, seg=10))
    objs.append(bar("press_paddle", (0.92, 0.25, 0.0), (0.76, 0.06, 1.25), 0.05, 0.028, wz[1], bevel=0.008, up=(0, 1, 0)))
    objs.append(bar("press_paddle_blade", (0.935, 0.268, -0.0), (0.9, 0.226, 0.3), 0.15, 0.022, wz[0], bevel=0.006, up=(0, 1, 0)))
    # bucket under the spout
    bk = wood("press_bucket", "#8a6a44", axis="z", n=1, s=40, weather=0.25, grime=(0.0, 0.1))[0]
    by = -0.86
    objs.append(K.lathe("press_bucketb", [(0.0, 0.0), (0.13, 0.0), (0.165, 0.28), (0.15, 0.28), (0.122, 0.03), (0.0, 0.03)],
                        seg=16, loc=(0, by, 0), material=bk))
    objs.append(K.cyl("press_bucketjuice", 0.147, 0.15, 0.004, loc=(0, by, 0.2), material=juice, seg=16))
    for z, r in ((0.05, 0.138), (0.21, 0.158)):
        objs.append(K.torus(f"press_bhoop{z}", r, 0.006, loc=(0, by, z), scale=(1, 1, 2.2), material=ir, seg=18, rseg=5))
    hpts = [Vector((0.16 * math.cos(t), by - 0.02 - 0.1 * math.sin(t), 0.26 + 0.05 * math.sin(t))) for t in
            [math.pi * k / 10 for k in range(11)]]
    objs.append(sweep("press_bhandle", hpts, 0.006, ir, sides=5))
    return objs


# ----------------------------------------------------------------------------- sluice gate
def build_sluice_gate():
    soft_brush(9)
    rnd = random.Random(27)
    st = stone_mats("sluice_stone", n=4, s=13, moss=0.75, lichen=0.35, grime=(0.0, 0.45))
    moss = moss_mat("sluice_moss")
    for m in st:
        paint.RECIPES[m.name]["layers"].append(("#4d5a48", ("mul", ("ax", 0.75, 0.45), ("z", 0.75, 0.3)), 0.6))
    core = gap_mat("sluice_core")
    oak = dict(s=20, weather=0.4, wear=0.3)
    wz = wood("sluice_oak", "#6f5437", axis="z", n=3, **oak)
    wx = wood("sluice_oak", "#74583a", axis="x", n=2, **oak)
    for m in wz + wx:
        paint.RECIPES[m.name]["layers"].append(("#3a3a2c", ("z", 0.95, 0.35), 0.6))          # wet, dark timber
        paint.RECIPES[m.name]["layers"].append(("#6d8048", ("mul", ("z", 1.0, 0.5), ("br", 9, 0.52, 0.64)), 0.5))
    ir = iron("sluice_iron", "#474b4c", s=30, rust=0.6)
    water = K.mat("sluice_water", "#7fa3b5", rough=0.08)
    recipe(water, [("#4f7385", ("noise", 2.5, 0.42, 0.6, (1, 0.25, 1), 2), 0.7),
                   ("#cfe0d8", ("noise", 7, 0.56, 0.64, (1, 0.2, 1), 5), 0.7),
                   ("#eef5f2", ("noise", 16, 0.63, 0.7, (1, 0.3, 1), 7), 0.6),
                   ("#3f5a63", ("ax", 0.3, 0.5), 0.45)], var=0.06, scale=2, grain=0.02, ao=0.35, lift=0.0)
    foam = K.mat("sluice_foam", "#eef3f0", rough=0.6)
    recipe(foam, [("#b9d0d6", ("noise", 30, 0.45, 0.6), 0.6)], var=0.05, ao=0.2)
    objs = []
    CW, WT, WL, WH = 0.5, 0.5, 2.2, 0.82
    for sx in (-1, 1):
        w = dry_wall(f"sl{sx}", WL, [0.0, 0.42, WH], WT, WT - 0.04, st, rnd, course=0.24, sw=(0.26, 0.44))
        w.append(K.box(f"sl_core{sx}", (WL - 0.1, WT - 0.22, WH - 0.02), loc=(0, 0, WH / 2), material=core))
        # flat cope slabs to walk on
        x = -WL / 2
        k = 0
        while x < WL / 2 - 0.05:
            Lc = min(rnd.uniform(0.4, 0.62), WL / 2 - x)
            w.append(fieldstone(f"sl_cope{sx}{k}", (Lc + 0.01, WT + 0.1, 0.12), (x + Lc / 2, 0, WH + 0.045), st[k % 4],
                                rnd, rot=(rnd.uniform(-2, 2), rnd.uniform(-2, 2), rnd.uniform(-2, 2)), rnd_k=0.3,
                                lump=0.08, skew=0.05))
            x += Lc
            k += 1
        for face in (-1, 1):        # cushions over both edges of the wall
            M = Matrix.Rotation(math.pi if face > 0 else 0.0, 4, "Z")
            for i, xm in enumerate((-0.72, 0.62) if face < 0 else (-0.55, 0.8)):
                w += moss_drape(f"sl_dr{sx}{face}{i}", bvh_of(w), (xm, face * (WT / 2 - 0.02), WH + 0.1), drape_rays(0.18, rnd.uniform(0.12, 0.34)),
                                rnd.uniform(0.2, 0.27), moss, rnd, thick=0.04, M=M, step=0.042)
        xform(w, K.T((sx * (CW + WT / 2), 0, 0), (0, 0, 90 * sx)))
        objs += w
    for i, y in enumerate((-0.74, 0.0, 0.74)):
        objs.append(stone(f"sl_floor{i}", (2 * CW + 0.2, 0.73, 0.12), (0, y, 0.06), st[(i + 1) % 4], rnd, jit=0.03,
                          bevel=0.12))
    # water: held high behind the gate, low and fast in front
    objs.append(K.box("sl_water_hi", (2 * CW + 0.06, WL / 2 - 0.04, 0.5), loc=(0, WL / 4 + 0.02, 0.12 + 0.25),
                      material=water))
    lo = K.box("sl_water_lo", (2 * CW + 0.06, WL / 2, 0.1), loc=(0, -WL / 4, 0.12 + 0.05), material=water)
    objs.append(lo)
    for i in range(7):
        objs.append(K.sphere(f"sl_foam{i}", rnd.uniform(0.05, 0.09), loc=(rnd.uniform(-0.38, 0.38), -0.1 - rnd.uniform(0, 0.16),
                                                                         0.21), scale=(1.3, 1.0, 0.45), material=foam,
                             seg=8, rings=5))
    # frame
    PH = 2.05
    for sx in (-1, 1):
        objs.append(K.box(f"sl_post{sx}", (0.15, 0.17, PH - 0.1), loc=(sx * (CW - 0.02), 0, 0.1 + (PH - 0.1) / 2),
                          material=wz[sx > 0], bevel=0.01))
        objs.append(bar(f"sl_brace{sx}", (sx * (CW + 0.1), 0.0, WH + 0.1), (sx * (CW + 0.42), 0.0, WH + 0.1), 0.1, 0.02, ir))
        objs.append(bar(f"sl_knee{sx}", (sx * (CW - 0.06), 0, PH - 0.42), (sx * 0.16, 0, PH - 0.02), 0.08, 0.07, wx[1],
                        bevel=0.006, up=(0, 1, 0)))
    objs.append(K.box("sl_top", (2 * CW + 0.5, 0.2, 0.17), loc=(0, 0, PH + 0.05), material=wx[0], bevel=0.012))
    # gate board, part raised
    GB = 0.3
    gate = plank_panel("sl_gate", -CW + 0.06, CW - 0.06, GB, GB + 0.86, 0.0, 0.055, wz, rnd, n=5, bevel=0.005)
    for z in (GB + 0.14, GB + 0.7):
        gate.append(K.box(f"sl_strap{z}", (2 * CW - 0.16, 0.012, 0.06), loc=(0, -0.034, z), material=ir, bevel=0.003))
        for i in range(5):
            gate.append(K.cyl(f"sl_bolt{z}{i}", 0.012, 0.012, 0.012, loc=(-0.33 + i * 0.165, -0.04, z), rot=(90, 0, 0),
                              material=ir, seg=6))
    objs += gate
    # rack stem up through the top beam, pinion box, shaft and hand wheel
    RT = PH + 0.62
    objs.append(K.box("sl_rack", (0.05, 0.022, RT - GB - 0.4), loc=(0, -0.045, (RT + GB + 0.4) / 2), material=ir))
    z = GB + 0.95
    k = 0
    while z < RT - 0.02:
        objs.append(K.box(f"sl_tooth{k}", (0.05, 0.02, 0.018), loc=(0, -0.064, z), material=ir))
        z += 0.04
        k += 1
    objs.append(K.box("sl_rackcap", (0.09, 0.05, 0.03), loc=(0, -0.05, RT), material=ir, bevel=0.004))
    gz = PH + 0.05
    objs.append(K.box("sl_gearbox", (0.2, 0.1, 0.2), loc=(0.02, -0.13, gz), material=ir, bevel=0.012))
    objs.append(K.cyl("sl_pinion", 0.055, 0.055, 0.06, loc=(-0.03, -0.085, gz), rot=(0, 90, 0), material=ir, seg=10))
    wxp = CW + 0.3
    objs.append(rod("sl_shaft", (0.1, -0.13, gz), (wxp + 0.05, -0.13, gz), 0.017, ir, seg=8))
    objs.append(K.box("sl_bearing", (0.05, 0.08, 0.1), loc=(CW + 0.16, -0.12, gz), material=ir, bevel=0.006))
    wheel = spoked_wheel("sl_wheel", 0.24, 0.028, ir, ir, [ir], ir, spokes=6, hub_r=0.04, hub_w=0.07, rim_t=0.03,
                         tyre_t=0.004, spoke_w=0.022, seg=24, round_spokes=True)
    wheel.append(rod("sl_crank", (0.0, 0.0, 0.2), (0.12, 0.0, 0.2), 0.016, wx[1], seg=8))
    xform(wheel, K.T((wxp, -0.13, gz), (25, 0, 0)))
    objs += wheel
    gauge = painted_wood("sluice_gauge", "#e6e2d2", axis="z", n=1, s=40, chip=0.5)[0]
    objs.append(K.box("sl_gauge", (0.11, 0.025, 0.95), loc=(-CW + 0.02, 0.92, 0.12 + 0.475), material=gauge, bevel=0.004))
    for i in range(8):
        objs.append(K.box(f"sl_gaugetick{i}", (0.07 if i % 2 else 0.04, 0.006, 0.012), loc=(-CW + 0.02 + (0.0 if i % 2 else 0.015), 0.906,
                                                                                        0.25 + i * 0.1), material=ir))
    # foot plank across the walls behind the gate
    for i, y in enumerate((0.38, 0.62)):
        objs.append(K.box(f"sl_plank{i}", (2 * (CW + WT) + 0.1, 0.22, 0.045), loc=(rnd.uniform(-0.03, 0.03), y, WH + 0.11),
                          rot=(0, 0, rnd.uniform(-1.5, 1.5)), material=wx[i], bevel=0.006))
    return objs


# ----------------------------------------------------------------------------- fence with gate
def build_fence_gate():
    soft_brush(12)
    rnd = random.Random(41)
    kw = dict(s=24, weather=0.6, wear=0.3)
    wz = wood("fence_wood", "#84694a", axis="z", n=3, grime=(0.0, 0.35), moss=0.45, **kw)
    wx = wood("fence_wood", "#8a6f4e", axis="x", n=3, moss=0.35, **kw)
    ir = iron("fence_iron", "#414546", s=40, rust=0.65)
    objs = []
    HX, LX = -0.78, 0.62          # hinge post, latch post

    def post(nm, x, size, h, m):
        o = [K.box(nm, (size, size, h), loc=(x, 0, h / 2 - 0.02), rot=(rnd.uniform(-1.5, 1.5), rnd.uniform(-1.5, 1.5),
                                                                     rnd.uniform(-4, 4)), material=m, bevel=0.012)]
        o.append(K.cyl(nm + "_cap", size * 0.72, 0.02, size * 0.42, loc=(x, 0, h - 0.025), rot=(0, 0, 45), material=m,
                       seg=4, smooth=False))
        return o

    posts = [(-2.25, 0.13, 1.22), (HX - 0.09, 0.17, 1.42), (LX + 0.09, 0.17, 1.42), (2.25, 0.13, 1.2)]
    for i, (x, s, h) in enumerate(posts):
        objs += post(f"fence_post{i}", x, s, h, wz[i % 3])
    for bay, (xa, xb) in enumerate(((-2.36, HX - 0.1), (LX + 0.1, 2.36))):
        for k, z in enumerate((0.3, 0.64, 0.98)):
            za, zb = z + rnd.uniform(-0.035, 0.035), z + rnd.uniform(-0.035, 0.035)
            objs.append(bar(f"fence_rail{bay}{k}", (xa, -0.085 - 0.02 * (bay == 0), za), (xb, -0.085 - 0.02 * (bay == 1), zb),
                            0.125 + rnd.uniform(-0.02, 0.02), 0.055, wx[(k + bay) % 3], bevel=0.01, up=(0, 1, 0),
                            taper=rnd.uniform(0.8, 1.0)))
            for x in (xa + 0.1, xb - 0.1) if bay == 0 else (xa + 0.1, xb - 0.1):
                t = (x - xa) / (xb - xa)
                objs.append(K.cyl(f"fence_nail{bay}{k}{x}", 0.009, 0.009, 0.006, loc=(x, -0.112 - 0.02, za + (zb - za) * t),
                                  rot=(90, 0, 0), material=ir, seg=6))
    # gate: five bars, stiles, diagonal and upright braces; sags a little on its hinges
    gate = []
    gx0, gx1 = HX + 0.03, LX - 0.03
    gate.append(K.box("gate_stile_h", (0.075, 0.07, 1.16), loc=(gx0 + 0.037, 0, 0.7), material=wz[0], bevel=0.008))
    gate.append(K.box("gate_stile_l", (0.065, 0.06, 1.0), loc=(gx1 - 0.032, 0, 0.66), material=wz[1], bevel=0.008))
    zs = (0.2, 0.39, 0.6, 0.84, 1.12)
    for k, z in enumerate(zs):
        gate.append(bar(f"gate_bar{k}", (gx0 + 0.02, 0, z), (gx1 - 0.01, 0, z), 0.085, 0.028, wx[k % 3], bevel=0.005,
                        up=(0, 1, 0)))
    gate.append(bar("gate_diag", (gx0 + 0.06, -0.03, 0.2), (gx1 - 0.08, -0.03, 1.1), 0.08, 0.024, wx[1], bevel=0.004,
                    up=(0, 1, 0)))
    gate.append(bar("gate_mid", ((gx0 + gx1) / 2, -0.03, 0.17), ((gx0 + gx1) / 2, -0.03, 1.15), 0.075, 0.024, wz[2],
                    bevel=0.004, up=(0, 1, 0)))
    for z in (0.39, 1.12):
        gate.append(extrude_poly(f"gate_hinge{z}", [(-0.05, -0.028), (0.3, -0.016), (0.4, 0.0), (0.3, 0.016), (-0.05, 0.028)],
                                 0, 0.008, ir, M=K.T((gx0, -0.047, z), (90, 0, 0))))
        gate.append(K.cyl(f"gate_pintle{z}", 0.014, 0.014, 0.09, loc=(gx0 - 0.035, -0.045, z - 0.045), material=ir, seg=8))
    xform(gate, K.T((gx0, 0, 1.1), (0, 1.6, 0)) @ K.T((-gx0, 0, -1.1)))
    objs += gate
    # latch: iron loop dropped over the stile from the latch post
    lp = [Vector((LX + 0.02, -0.07, 1.14)), Vector((LX - 0.05, -0.085, 1.15)), Vector((LX - 0.1, -0.03, 1.15)),
          Vector((LX - 0.1, 0.04, 1.15)), Vector((LX - 0.05, 0.085, 1.15)), Vector((LX + 0.02, 0.07, 1.14))]
    objs.append(sweep("gate_loop", spline(lp, 4), 0.007, ir, sides=6))
    stn = stone_mats("fence_stone", n=2, s=30, moss=0.5)
    for i, (x, y, s) in enumerate(((HX - 0.2, 0.09, 0.12), (HX - 0.02, -0.14, 0.09), (LX + 0.22, 0.08, 0.11), (-2.3, 0.11, 0.09),
                                   (2.18, -0.12, 0.1))):
        objs.append(fieldstone(f"fence_chock{i}", (s * 1.4, s, s * 0.85), (x, y, s * 0.3), stn[i % 2], rnd, rnd_k=0.85, chops=4,
                               rot=(rnd.uniform(-10, 10), rnd.uniform(-10, 10), rnd.uniform(0, 180))))
    return objs


# ----------------------------------------------------------------------------- Old Grove gate
def _spiral(c, r0, r1, turns, a0, n=22, cw=1):
    pts = []
    for i in range(n + 1):
        t = i / n
        a = a0 + cw * turns * 2 * math.pi * t
        r = r0 + (r1 - r0) * t ** 0.8
        pts.append(Vector((c[0] + r * math.cos(a), c[1], c[2] + r * math.sin(a))))
    return pts


def build_grove_gate():
    soft_brush(7, 0.0)
    rnd = random.Random(1)
    ash = stone_mats("grove_stone", "#a09483", n=2, wash=True, s=8, moss=0.35, lichen=0.35, grime=(0.0, 0.5), mirror=True)
    ir = iron("grove_iron", "#2c3230", s=24, rust=0.12, rough=0.5, metal=0.5)
    paint.RECIPES[ir.name]["layers"] = [
        ("#3f4a45", ("hx_mnoise", 9, 0.5, 0.64, (1, 1, 0.3), 2), 0.6),
        ("#6b4a34", ("hx_mnoise", 16, 0.62, 0.72, (1, 1, 1), 5), 0.3),
        ("#7c8a84", ("nz", 0.6, 1.0), 0.3)]
    paint.RECIPES[ir.name].update(var=0.0, grain=0.0)
    gold = K.mat("grove_gilt", "#d9a93a", rough=0.35, metal=0.6)
    recipe(gold, [("#8f6a22", ("hx_mnoise", 40, 0.5, 0.64, (1, 1, 1), 3), 0.55), ("#f6e7c8", ("nz", 0.5, 1.0), 0.4)],
           var=0.0, grain=0.0, dabs=0)
    half = []
    # --- pillar (right side, x > 0)
    PX, PS, PHt = 1.6, 0.64, 2.66
    half.append(stone("grove_plinth", (PS + 0.2, PS + 0.2, 0.3), (PX, 0, 0.15), ash[1], rnd, jit=0.0, bevel=0.1, seg=2))
    half += stone_stack("grove_pillar", PX, 0, PS, PS, 0.3, PHt, ash, rnd, course=0.393, jit=0.0, bevel=0.085, exact=True)
    half.append(stone("grove_cap1", (PS + 0.06, PS + 0.06, 0.07), (PX, 0, PHt + 0.035), ash[0], rnd, jit=0.0, bevel=0.2))
    half.append(stone("grove_cap2", (PS + 0.24, PS + 0.24, 0.14), (PX, 0, PHt + 0.14), ash[1], rnd, jit=0.0, bevel=0.2, seg=2))
    half.append(stone("grove_cap3", (PS - 0.14, PS - 0.14, 0.1), (PX, 0, PHt + 0.26), ash[0], rnd, jit=0.0, bevel=0.25, seg=2))
    # carved stone apple finial
    r = 0.2
    half.append(K.lathe("grove_apple", [(0.0, -0.02), (0.09, -0.02), (0.09, 0.04), (r * 0.42, 0.05), (r * 0.9, 0.3 * r + 0.04),
                                        (r * 1.08, 0.72 * r + 0.04), (r * 1.0, 1.15 * r + 0.04), (r * 0.66, 1.46 * r + 0.04),
                                        (r * 0.3, 1.44 * r + 0.04), (r * 0.1, 1.3 * r + 0.04), (0.0, 1.26 * r + 0.04)], seg=20,
                        loc=(PX, 0, PHt + 0.31), material=ash[1]))
    half.append(rod("grove_stalk", (PX, 0, PHt + 0.31 + 1.25 * r), (PX, 0, PHt + 0.31 + 1.78 * r), 0.018, gold, r2=0.013, seg=6))
    half.append(K.sphere("grove_stoneleaf", 0.11, loc=(PX - 0.1, 0, PHt + 0.31 + 1.6 * r), scale=(1.0, 0.5, 0.16), rot=(0, 28, 0), material=ash[0], seg=10, rings=6))
    # --- gate leaf (hinge at x = HG, meeting at x = MG)
    MG, HG = 0.022, PX - PS / 2 - 0.045
    span = HG - MG
    ztop = lambda x: 2.02 + 0.52 * (1 - ((x - MG) / span) ** 2)
    yb = 0.0
    half.append(bar("grove_stile_h", (HG, yb, 0.1), (HG, yb, ztop(HG) + 0.1), 0.05, 0.05, ir, bevel=0.006, up=(0, 1, 0)))
    half.append(bar("grove_stile_m", (MG + 0.02, yb, 0.1), (MG + 0.02, yb, ztop(MG) + 0.02), 0.04, 0.05, ir, bevel=0.006,
                    up=(0, 1, 0)))
    for nm, z, h in (("bot", 0.14, 0.05), ("lock", 1.0, 0.045), ("lock2", 1.16, 0.03), ("dog", 0.62, 0.025)):
        half.append(bar("grove_rail_" + nm, (MG + 0.02, yb, z), (HG, yb, z), 0.03, h, ir, bevel=0.004))
    arch = [Vector((MG + 0.02 + (span - 0.02) * i / 16, yb, ztop(MG + 0.02 + (span - 0.02) * i / 16))) for i in range(17)]
    half.append(sweep("grove_arch", arch, 0.022, ir, sides=6))
    arch2 = [p + Vector((0, 0, -0.16)) for p in arch]
    half.append(sweep("grove_arch2", arch2, 0.014, ir, sides=6))
    nb = 9
    xs = [MG + 0.02 + (span - 0.02) * (i + 1) / (nb + 1) for i in range(nb)]
    for i, x in enumerate(xs):
        zt = ztop(x) + 0.2
        half.append(rod(f"grove_bar{i}", (x, yb, 0.14), (x, yb, zt), 0.012, ir, seg=6))
        half.append(K.lathe(f"grove_spear{i}", [(0.0, -0.035), (0.02, -0.02), (0.012, -0.008), (0.026, 0.02), (0.018, 0.07),
                                                (0.0, 0.13)], seg=6, loc=(x, yb, zt), material=gold, scale=(1, 0.6, 1)))
        # rings between the two arch rails
        half.append(K.torus(f"grove_ring{i}", 0.05, 0.008, loc=(x - (span - 0.02) / (nb + 1) / 2, yb, 1.08), rot=(90, 0, 0),
                            material=ir, seg=14, rseg=4))
    half.append(K.torus("grove_ring_last", 0.05, 0.008, loc=(xs[-1] + (span - 0.02) / (nb + 1) / 2, yb, 1.08), rot=(90, 0, 0),
                        material=ir, seg=14, rseg=4))
    # dog bars in the lower panel
    for i in range(nb + 1):
        x = MG + 0.02 + (span - 0.02) * (i + 0.5) / (nb + 1)
        half.append(rod(f"grove_dog{i}", (x, yb, 0.14), (x, yb, 0.7), 0.009, ir, seg=5))
        half.append(K.sphere(f"grove_dogtip{i}", 0.02, loc=(x, yb, 0.72), material=gold, seg=8, rings=5))
    # medallion: a ring carrying an apple outline, half on each leaf
    yo = -0.03
    cz = 1.68
    ringp = [Vector((0.36 * math.sin(a), yo, cz + 0.36 * math.cos(a))) for a in [math.pi * k / 20 for k in range(21)]]
    ringp[0].x = ringp[-1].x = 0.004
    half.append(sweep("grove_medal", ringp, 0.016, ir, sides=6))
    ap = [(0.0, 0.2), (0.05, 0.235), (0.13, 0.24), (0.21, 0.17), (0.24, 0.05), (0.21, -0.09), (0.14, -0.2), (0.06, -0.235),
          (0.0, -0.215)]
    app = [Vector((max(p.x, 0.004), yo, cz + p.y)) for p in spline(ap, 5)]
    half.append(sweep("grove_apple_iron", app, 0.014, gold, sides=6))
    half.append(sweep("grove_leaf", spline([Vector((0.004, yo, cz + 0.2)), Vector((0.05, yo, cz + 0.285)),
                                            Vector((0.13, yo, cz + 0.31))], 5), [0.006 + 0.012 * math.sin(math.pi * i / 10)
                                                                                 for i in range(11)], gold, sides=6))
    # scrolls: cresting on the arch and in the corners of the upper panel
    for i, (c, r1, turns, a0, cw) in enumerate((
            ((0.62, yo, 1.4), 0.15, 1.7, math.radians(200), 1),
            ((0.97, yo, 1.42), 0.14, 1.7, math.radians(-20), -1),
            ((0.6, yo, 2.0), 0.13, 1.6, math.radians(160), -1),
            ((0.98, yo, 1.84), 0.13, 1.6, math.radians(20), 1),
            ((0.3, yo, 2.2), 0.1, 1.5, math.radians(200), 1))):
        pts = _spiral(c, 0.012, r1, turns, a0, n=24, cw=cw)
        half.append(sweep(f"grove_scroll{i}", pts, [0.009 + 0.009 * k / 24 for k in range(25)], ir, sides=5))
    # hinges on the pillar, lock box at the meeting stile
    for z in (0.45, 1.75):
        half.append(K.box(f"grove_hinge{z}", (0.1, 0.07, 0.09), loc=(HG + 0.045, yb, z), material=ir, bevel=0.01))
    half.append(K.box("grove_lock", (0.1, 0.075, 0.2), loc=(MG + 0.06, yb, 1.08), material=ir, bevel=0.012))
    half.append(K.sphere("grove_knob", 0.03, loc=(MG + 0.075, yb - 0.06, 1.1), material=gold, seg=10, rings=6))
    objs = half + mirror_x(half)
    # one threshold slab, dead centre
    objs.append(stone("grove_sill", (2 * (PX - PS / 2) + 0.1, 0.5, 0.08), (0, 0, 0.04), ash[0], rnd, jit=0.0, bevel=0.2, seg=2))
    return objs


# ----------------------------------------------------------------------------- Mabry Holm's grave (Old Grove)
_FONT = {   # hand-cut block capitals as strokes on a unit square
    "M": [(0, 0, 0, 1), (1, 0, 1, 1), (0, 1, 0.5, 0.38), (0.5, 0.38, 1, 1)],
    "A": [(0, 0, 0.5, 1), (0.5, 1, 1, 0), (0.2, 0.36, 0.8, 0.36)],
    "B": [(0, 0, 0, 1), (0, 1, 0.8, 1), (0, 0.53, 0.86, 0.53), (0, 0, 0.94, 0), (0.8, 0.53, 0.8, 1),
          (0.94, 0, 0.94, 0.53)],
    "R": [(0, 0, 0, 1), (0, 1, 0.9, 1), (0.9, 0.53, 0.9, 1), (0, 0.53, 0.9, 0.53), (0.4, 0.53, 1, 0)],
    "Y": [(0, 1, 0.5, 0.48), (1, 1, 0.5, 0.48), (0.5, 0.48, 0.5, 0)],
    "H": [(0, 0, 0, 1), (1, 0, 1, 1), (0, 0.52, 1, 0.52)],
    "O": [(0, 0, 0, 1), (1, 0, 1, 1), (0, 1, 1, 1), (0, 0, 1, 0)],
    "L": [(0, 0, 0, 1), (0, 0, 0.92, 0)],
    "K": [(0, 0, 0, 1), (0, 0.42, 1, 1), (0.32, 0.6, 1, 0)],
    "E": [(0, 0, 0, 1), (0, 1, 0.92, 1), (0, 0.52, 0.72, 0.52), (0, 0, 0.92, 0)],
    "P": [(0, 0, 0, 1), (0, 1, 0.9, 1), (0.9, 0.5, 0.9, 1), (0, 0.5, 0.9, 0.5)],
}


def carved_text(prefix, text, cx, z0, lw, lh, pitch, t, y_face, depth, material, rnd):
    """Cutter bars for a line of block capitals centred on cx, baseline z0, facing -Y. The mason's hand
    wanders: each letter sits a little high or low and leans a hair."""
    objs = []
    x = cx - pitch * len(text) / 2 + (pitch - lw) / 2
    for i, chr_ in enumerate(text):
        if chr_ != " ":
            dz = rnd.uniform(-0.004, 0.004)
            lean = rnd.uniform(-0.03, 0.03)
            sc = rnd.uniform(0.95, 1.04)
            for j, (a0, b0, a1, b1) in enumerate(_FONT[chr_]):
                p0 = Vector((x + (a0 + lean * b0) * lw, y_face - 0.02 + depth / 2 + 0.01 - 0.01, z0 + dz + b0 * lh * sc))
                p1 = Vector((x + (a1 + lean * b1) * lw, p0.y, z0 + dz + b1 * lh * sc))
                d = (p1 - p0).normalized()
                yc = y_face + (depth - 0.03) / 2
                p0.y = p1.y = yc
                objs.append(bar(f"{prefix}{i}_{j}", p0 - d * t / 2, p1 + d * t / 2, t, depth + 0.03, material,
                                up=(0, 1, 0)))
        x += pitch
    return objs


def daisy(prefix, c, r, petal, heart, rnd, n=9, tilt=(0, 0, 0)):
    objs = [K.ico(prefix + "_h", r * 0.3, loc=(0, 0, 0), scale=(1, 1, 0.6), material=heart, sub=1)]
    for i in range(n):
        a = 360.0 * i / n + rnd.uniform(-8, 8)
        ar = math.radians(a)
        objs.append(K.ico(f"{prefix}_p{i}", r * 0.38, loc=(math.cos(ar) * r * 0.62, math.sin(ar) * r * 0.62, -r * 0.04),
                          scale=(1.0, 0.42, 0.14), rot=(0, rnd.uniform(-22, 4), a), material=petal, sub=1))
    return xform(objs, K.T(c, tilt))


def build_mabry_grave():
    soft_brush(18, 0.2)
    rnd = random.Random(58)
    st = stone_mats("grave_stone", "#8d8070", n=1, wash=True, s=17, moss=0.7, lichen=0.75, grime=(0.02, 0.4))[0]
    L = paint.RECIPES[st.name]["layers"]
    L.append(("#59603a", ("mul", ("z", 0.5, 0.05), ("br", 9, 0.35, 0.55, (1, 1, 0.6), 3)), 0.5))     # green damp rising
    L.append(("#4b4a44", ("mul", ("z", 0.95, 0.55), ("br", 14, 0.62, 0.74, (1, 1, 0.12), 6)), 0.35))  # rain streaks
    cut = K.mat("grave_cut", "#4f4b44", rough=1.0)
    recipe(cut, [("#5f6a3c", ("noise", 30, 0.45, 0.6, (1, 1, 1), 2), 0.5),
                 ("#2f2c29", ("noise", 60, 0.5, 0.62, (1, 1, 1), 4), 0.5)], var=0.1, ao=0.8, lift=0.0, dabs=0.1)
    rocks = stone_mats("grave_rock", n=2, s=22, moss=0.7, lichen=0.5, grime=(0.0, 0.12))
    moss = moss_mat("grave_moss", s=55)
    grass = []
    for i, c in enumerate(("#84a03c", "#6c9236")):
        m = K.mat(f"grave_grass{i}", c, rough=1.0)
        recipe(m, [("#567a2e", ("br", 16, 0.42, 0.34, (0.6, 1.3, 1), 2 + i), 0.6),
                   ("#a9b848", ("br", 16, 0.62, 0.7, (0.6, 1.3, 1), 7 + i), 0.55),
                   ("#c9c95a", ("mul", ("nz", 0.6, 1.0), ("noise", 14, 0.52, 0.62, (1, 1, 1), 5)), 0.5),
                   ("#6b5a3a", ("mul", ("z", 0.03, 0.0), ("noise", 12, 0.4, 0.6, (1, 1, 1), 7)), 0.5)],
               var=0.14, scale=5, grain=0.1, grain_scale=90, ao=0.7, lift=0.25, dabs=0.08)
        grass.append(m)
    glass = K.mat("grave_jar", "#9fb7a8", rough=0.12)
    recipe(glass, [("#e9f1e6", ("noise", 40, 0.55, 0.62, (1, 1, 0.2), 3), 0.7),
                   ("#5f7d6c", ("noise", 26, 0.5, 0.62, (1, 1, 0.3), 6), 0.6),
                   ("#6f8a72", ("z", 0.075, 0.03), 0.6)], var=0.08, lift=0.1, ao=0.5, stroke_scale=40, dabs=0.12)
    petal = K.mat("grave_petal", "#f3efe2", rough=0.8)
    recipe(petal, [("#d9cfd6", ("noise", 120, 0.5, 0.62), 0.5)], var=0.06, ao=0.45, stroke_scale=60, dabs=0.1)
    heart = K.mat("grave_heart", "#e2a72e", rough=0.8)
    recipe(heart, [("#c47d20", ("noise", 150, 0.5, 0.62), 0.6)], var=0.08, ao=0.4, stroke_scale=60, dabs=0.1)

    # --- the headstone: a hand-cut slab with a round head, not quite symmetrical, one shoulder chipped
    Wd, Ht, Th, Bur = 0.62, 0.9, 0.1, 0.12
    hw = Wd / 2
    sh = 0.63                     # shoulder height
    outline = [(-hw + 0.008, -Bur), (hw - 0.004, -Bur), (hw + 0.004, 0.3), (hw - 0.002, sh - 0.05), (hw - 0.03, sh + 0.012),
               (hw - 0.05, sh + 0.02)]
    n = 12
    for i in range(1, n):
        a = math.pi * i / n
        r = 1.0 + 0.018 * math.sin(a * 3.3 + 1.0)
        outline.append((math.cos(a) * (hw - 0.05) * r + 0.006 * math.sin(a), sh + 0.02 + math.sin(a) * (Ht - sh - 0.02) * r))
    outline += [(-hw + 0.05, sh + 0.02), (-hw + 0.012, sh + 0.02), (-hw - 0.003, sh - 0.01), (-hw + 0.004, 0.33)]
    Mst = Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))      # outline y -> world z, extrude z -> -y
    slab = extrude_poly("grave_slab", outline, -Th / 2, Th / 2, st, bevel=0.014, seg=2, M=Mst)
    yface = -Th / 2
    cutters = carved_text("gc_a", "MABRY HOLM", 0.0, 0.47, 0.04, 0.072, 0.0525, 0.0095, yface, 0.011, cut, rnd)
    cutters += carved_text("gc_b", "KEEPER", 0.0, 0.345, 0.03, 0.05, 0.043, 0.0075, yface, 0.009, cut, rnd)
    # a five-petalled apple blossom cut above the name, and a thin rule under it
    bz = 0.69
    for i in range(5):
        a = math.radians(90 + 72 * i + 4)
        cutters.append(K.cyl(f"gc_bl{i}", 0.021, 0.021, 0.04, loc=(math.cos(a) * 0.031, yface + 0.01, bz + math.sin(a) * 0.031),
                             rot=(90, 0, 0), material=cut, seg=8))
    cutters.append(bar("gc_rule", (-0.15, yface - 0.008, 0.303), (0.15, yface - 0.008, 0.307), 0.006, 0.03, cut, up=(0, 1, 0)))
    cutter = K.join(cutters, "grave_cutter")
    slab.data.materials.append(cut)
    md = slab.modifiers.new("carve", "BOOLEAN")
    md.operation = "DIFFERENCE"
    md.object = cutter
    md.solver = "EXACT"
    try:
        md.use_self = True
        md.material_mode = "TRANSFER"
    except Exception:
        pass
    slab = K.apply_mods(slab)
    K.D.objects.remove(cutter, do_unlink=True)
    K.set_smooth(slab, True, 35)
    stone_objs = [slab]
    stone_objs.append(K.ico("grave_bl_c", 0.012, loc=(0, yface + 0.004, bz), scale=(1, 0.5, 1), material=st, sub=1))
    # moss on the head and one shoulder, lichen is painted
    stone_objs += moss_drape("grave_m0", bvh_of(stone_objs), (-0.09, yface, Ht - 0.02), drape_rays(0.085, 0.09, r=0.03, n=3, step=0.02),
                             0.17, moss, rnd, step=0.02, thick=0.03)
    stone_objs += moss_patch("grave_m1", (-hw + 0.045, 0.0, sh + 0.0), 0.05, moss, rnd, n=2, scale=(1, 0.9, 0.5), tris=110)
    stone_objs += moss_patch("grave_m2", (0.17, yface + 0.012, 0.035), 0.05, moss, rnd, n=3, scale=(1, 0.5, 0.8), tris=110)
    # it has settled: leaning back and a little to one side
    xform(stone_objs, K.T((0, 0.16, 0.04), (-5.0, 3.2, -2.0)))
    objs = list(stone_objs)

    # --- low grassy mound
    prof = [(0.0, 1.0)] + [(r_, max(0.0, 1 - r_ * r_) ** 1.5) for r_ in (0.2, 0.4, 0.58, 0.74, 0.87, 0.96, 1.04)]
    mound = K.lathe("grave_mound", list(reversed(prof)), seg=28, material=grass[0], close=False)
    for v in mound.data.vertices:
        a = math.atan2(v.co.y, v.co.x)
        k = 1.0 + 0.09 * math.sin(a * 3 + 1.3) + 0.06 * math.sin(a * 5 + 0.4)
        nz_ = noise.noise(Vector((v.co.x * 2.4, v.co.y * 2.4, 3.1)))
        v.co = Vector((v.co.x * 0.7 * k, v.co.y * 0.56 * k - 0.1, v.co.z * 0.11 + 0.012 * nz_ * v.co.z))
    objs.append(mound)
    # stones set round the foot
    for i, (x, y, sz, rz) in enumerate(((-0.33, -0.02, 0.2, 20), (-0.16, -0.12, 0.15, -30), (0.3, 0.0, 0.17, 70),
                                        (0.4, 0.2, 0.13, 10), (-0.42, 0.2, 0.12, 50), (0.14, -0.16, 0.1, 0))):
        objs.append(fieldstone(f"grave_rock{i}", (sz * 1.35, sz, sz * 0.75), (x, y, 0.11 * max(0.0, 1 - (x / 0.73) ** 2 - ((y + 0.1) / 0.58) ** 2) ** 1.5 + sz * 0.2), rocks[i % 2], rnd, rnd_k=0.95, chops=4,
                               rot=(rnd.uniform(-8, 8), rnd.uniform(-8, 8), rz)))
    objs += moss_patch("grave_m3", (-0.33, -0.03, 0.2), 0.06, moss, rnd, n=3, tris=150)
    # grass tufts crowding the stone and the mound's edge
    k = 0
    tufts = [(-0.24, 0.1), (0.05, 0.08), (0.24, 0.07), (0.33, -0.2), (-0.45, -0.15), (-0.05, -0.42), (0.5, -0.02),
             (-0.6, 0.05), (0.1, 0.36), (-0.25, 0.34), (0.55, -0.3), (-0.3, -0.5), (0.3, -0.52), (-0.62, -0.3),
             (0.62, 0.22), (-0.5, 0.36), (0.42, 0.42), (0.0, -0.66), (0.68, -0.1), (-0.12, -0.2), (0.2, -0.33)]
    for (tx, ty) in tufts:
        tx, ty = tx * 0.85, ty * 0.85
        zt = 0.11 * max(0.0, 1 - (tx / 0.73) ** 2 - ((ty + 0.1) / 0.58) ** 2) ** 1.5
        for j in range(rnd.choice((5, 6, 7))):
            a = rnd.uniform(0, 2 * math.pi)
            l = rnd.uniform(0.09, 0.2)
            b0 = Vector((tx + math.cos(a) * 0.02, ty + math.sin(a) * 0.02, zt - 0.01))
            b1 = b0 + Vector((math.cos(a) * l * rnd.uniform(0.15, 0.6), math.sin(a) * l * rnd.uniform(0.15, 0.6), l))
            objs.append(bar(f"grave_blade{k}", b0, b1, 0.016, 0.004, grass[k % 2], taper=0.12,
                            up=(math.cos(a), math.sin(a), 0.3)))
            k += 1
    # --- a jam jar of wildflowers, set down a little crooked
    jx, jy, jz = -0.2, -0.36, 0.085
    jar = [K.lathe("grave_jar", [(0.0, 0.0), (0.03, 0.0), (0.034, 0.008), (0.034, 0.075), (0.028, 0.088), (0.028, 0.1),
                                 (0.031, 0.1), (0.031, 0.108), (0.024, 0.108), (0.024, 0.09), (0.0, 0.09)], seg=12,
                   material=glass)]
    blooms = [((-0.04, 0.01, 0.25), (-32, -14, 0), 0.042), ((0.05, -0.02, 0.22), (-38, 26, 0), 0.038),
              ((0.0, 0.03, 0.3), (-18, 4, 0), 0.044), ((0.07, 0.04, 0.19), (0, 34, 0), 0.032),
              ((-0.075, -0.03, 0.18), (-40, -36, 0), 0.036)]
    for i, (c, tilt, r) in enumerate(blooms):
        c = Vector(c)
        mid = Vector((c.x * 0.35, c.y * 0.35, 0.12))
        jar.append(sweep(f"grave_stem{i}", spline([(0, 0, 0.02), mid, c - Vector((0, 0, 0.004))], 4), 0.0022, grass[1],
                         sides=4, caps=False))
        if i == 3:      # one buttercup among the daisies
            jar += daisy(f"grave_fl{i}", c, r * 0.8, heart, heart, rnd, n=5, tilt=tilt)
        else:
            jar += daisy(f"grave_fl{i}", c, r, petal, heart, rnd, tilt=tilt)
    for i, a in enumerate((20, 150, 260)):      # a few leaves over the rim
        ar = math.radians(a)
        jar.append(bar(f"grave_leaf{i}", (0, 0, 0.08), (math.cos(ar) * 0.06, math.sin(ar) * 0.06, 0.15), 0.02, 0.003,
                       grass[i % 2], taper=0.2, up=(math.cos(ar), math.sin(ar), -0.5)))
    xform(jar, K.T((jx, jy, jz), (4, -6, 25)))
    objs += jar
    return objs


MODELS = {
    "keepers_house": dict(build=build_keepers_house, group="props", tex=2048,
                          note="Keeper's stone cottage: slate roof, chimney, plank door, two shuttered windows.",
                          cam=dict(view=(0.8, -1.35, 0.32), margin=0.95)),
    "mabry_grave": dict(build=build_mabry_grave, group="props", tex=2048,
                        note="Mabry Holm's headstone in the Old Grove: hand-cut, leaning, mossed, a jar of wildflowers.",
                        cam=dict(view=(0.45, -1.5, 0.45), margin=0.85)),
    "terrace_wall": dict(build=build_terrace_wall, group="props", tex=2048,
                         note="Dry-stone terrace wall section: rounded field stones, moss along the top.",
                         cam=dict(view=(0.7, -1.4, 0.5), margin=0.98)),
    "bee_wall": dict(build=build_bee_wall, group="props", tex=2048,
                     note="Bee-bole wall: three niches holding coiled straw skeps.",
                     cam=dict(view=(0.6, -1.5, 0.45))),
    "rail_cart": dict(build=build_rail_cart, group="props", note="Hand-pushed narrow-gauge orchard cart on a length of track.",
                      cam=dict(view=(1.2, -1.2, 0.6))),
    "fruit_crate": dict(build=build_fruit_crate, group="props", note="Slatted wooden fruit crate, empty.",
                        cam=dict(view=(1.0, -1.3, 0.8))),
    "fruit_crate_full": dict(build=build_fruit_crate_full, group="props", note="Fruit crate heaped with apples.",
                             cam=dict(view=(1.0, -1.3, 0.9))),
    "cider_press": dict(build=build_cider_press, group="props", tex=2048,
                        note="Oak screw press with slatted basket, tray, spout and bucket.",
                        cam=dict(view=(0.9, -1.4, 0.4), margin=1.0)),
    "sluice_gate": dict(build=build_sluice_gate, group="props", tex=2048,
                        note="Timber sluice gate in a stone channel, rack lift with hand wheel.",
                        cam=dict(view=(0.75, -1.45, 0.5), margin=1.0)),
    "fence_gate": dict(build=build_fence_gate, group="props", note="Post-and-rail fence section with a five-bar gate.",
                       cam=dict(view=(0.6, -1.5, 0.4), margin=1.0, dist_scale=1.0)),
    "grove_gate": dict(build=build_grove_gate, group="props", tex=2048,
                       note="Old Grove gate: wrought iron between ashlar pillars, exactly mirrored.",
                       cam=dict(view=(0.45, -1.6, 0.3))),
}
