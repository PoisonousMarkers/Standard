"""LAMPLIT models: the small lamp tiers (match pot, candle shelf, oil lamp, street lamp,
lantern string) and the star.

What main.cpp relies on (see CONTRACT in make_models.py for the boxes):
  - match_pot: origin at the pot's base; "glow" is the one flame (hidden when off, scaled
    about its base to flicker), base at z = 0.63.
  - candle_shelf: wall-mounted, the wall is the plane y = 0 (the house is at y < 0), origin
    at the wall, bottom centre. The top of the shelf board is at z = 0.285 (the shelf is the
    sill of a house's ground-floor window). "glow" holds all three flames.
  - oil_lamp: wall-mounted over a door, origin at the wall plate's bottom centre (the plate
    is at z 0.25 .. 0.51); the lamp hangs at y = 0.42. "glow" is its glass.
  - street_lamp: 3.64 m, the collar at z = 2.75 is where the lantern strings are tied on
    (a ring on each side, +X and -X). "glow" is the lantern head's glass.
  - lantern_string: origin at the rope's left end; the rope runs to (3.0, 0, 0) and sags
    0.45 m. glow_0 / glow_1 are the paper bodies (the game colours each one).
  - star: a single node "glow", unlit, 1 m across in the XZ plane.
"""
import math

from mathutils import Matrix, Vector

import modelkit as K
from modelkit import axis_frame

FLAME = "#ff9a3c"
S2 = math.sqrt(2.0)


# --------------------------------------------------------------------------
# helpers
# --------------------------------------------------------------------------


def spiral(c, r0, r1, a0, a1, n):
    """2D points on a spiral about c: radius r0 -> r1 while the angle goes a0 -> a1 (degrees)."""
    out = []
    for i in range(n):
        t = i / (n - 1)
        a = math.radians(a0 + (a1 - a0) * t)
        r = r0 + (r1 - r0) * t
        out.append((c[0] + r * math.cos(a), c[1] + r * math.sin(a)))
    return out


def bezier(p0, p1, p2, p3, n):
    out = []
    for i in range(n):
        t = i / (n - 1)
        s = 1 - t
        out.append(tuple(s ** 3 * p0[k] + 3 * s * s * t * p1[k] + 3 * s * t * t * p2[k] + t ** 3 * p3[k]
                         for k in range(len(p0))))
    return out


def join(*runs):
    """Concatenates point runs, dropping a run's first point when it repeats the last one."""
    out = []
    for run in runs:
        for p in run:
            if out and (Vector(out[-1]) - Vector(p)).length < 1e-5:
                continue
            out.append(p)
    return out


def taper(n, r_a, r_mid, r_b, ends=0.25):
    """n radii: r_a at the start, r_mid through the middle, r_b at the end."""
    out = []
    for i in range(n):
        t = i / (n - 1)
        if t < ends:
            out.append(r_a + (r_mid - r_a) * (t / ends))
        elif t > 1 - ends:
            out.append(r_b + (r_mid - r_b) * ((1 - t) / ends))
        else:
            out.append(r_mid)
    return out


def stick(part, p0, p1, w, mat, bevel=0.002, tone=None):
    """A square stick from p0 to p1."""
    p0, p1 = Vector(p0), Vector(p1)
    ln = (p1 - p0).length
    m = axis_frame(p0, p1) @ Matrix.Translation((0, 0, ln / 2))
    return part.box((w, w, ln), mat=mat, matrix=m, bevel=bevel, grain="z", tone=tone)


def fluted(part, z0, z1, r0, r1, mat, flutes=12, depth=0.006):
    """A fluted round shaft about the Z axis (open ends: they sit inside collars)."""
    prof = ((0.0, 0.0), (0.2, 0.0), (0.4, 1.0), (0.8, 1.0))   # (fraction of a flute, depth)
    n = flutes * len(prof)
    pts, faces = [], []
    for z, r in ((z0, r0), (z1, r1)):
        for i in range(flutes):
            for f, d in prof:
                a = 2 * math.pi * (i + f) / flutes
                rr = r - d * depth
                pts.append((rr * math.cos(a), rr * math.sin(a), z))
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
    return part.poly(pts, faces, mat=mat, smooth=True, recalc=False)


def pennant(part, a, c, drop, mat, sway=0.0, curl=0.0, thick=0.005):
    """A small triangular cloth flag: its hem runs from a to c (on the rope), its point hangs
    `drop` below; sway leans it out of the rope's plane, curl bends it."""
    a, c = Vector(a), Vector(c)
    mid = (a + c) / 2
    tip = mid + Vector((0.0, sway * drop, -drop))
    m0 = a.lerp(tip, 0.52) + Vector((0, curl, 0))
    m1 = c.lerp(tip, 0.52) + Vector((0, curl * 0.6, 0))
    tip = tip + Vector((0, -curl * 1.3, 0))
    n = (c - a).cross(tip - mid).normalized() * (thick / 2)
    base = [a, mid, c, m0, m1, tip]
    pts = [p + n for p in base] + [p - n for p in base]
    tris = [(0, 1, 3), (1, 2, 4), (1, 4, 3), (3, 4, 5)]
    faces = list(tris) + [(k + 6, j + 6, i + 6) for i, j, k in tris]
    for i, j in ((0, 1), (1, 2), (2, 4), (4, 5), (5, 3), (3, 0)):
        faces.append((i, j, j + 6, i + 6))
    return part.poly(pts, faces, mat=mat, smooth=False, recalc=True)


# --------------------------------------------------------------------------
# tier 1: match pot
# --------------------------------------------------------------------------


def build_match_pot():
    """A squat clay pot of matches on the quay, one of them burning. Origin: pot base."""
    M = K.Model("match_pot", tex=512, bevel=0.003, ground=0.0, ao_dist=0.3)
    M.mat("clay", K.surface("#a35a3c", color2="#74402c", mottle=0.75, mottle_scale=5.0, tone=0.06, speckle=0.35,
                            speckle_scale=70.0, wear=0.3, wear_color="#c08a62", wear_scale=9.0, damp=0.7,
                            damp_height=0.1, dirt=0.8, rough=0.88, bump=0.4, bump_scale=60.0))
    M.mat("glaze", K.clay("#2e5d58", glaze=0.85, wear=0.25, wear_color="#8a5a3c"))
    M.mat("sand", K.surface("#6d5b47", color2="#4b3229", mottle=0.8, mottle_scale=14.0, speckle=0.7,
                            speckle_scale=160.0, rough=1.0, bump=0.9, bump_scale=160.0, dirt=0.5))
    M.mat("rope", K.rope_mat("#a38c68", twist=220.0))
    M.mat("stick", K.wood("#d9b888", tone=0.14, dirt=0.35, grain=0.4), density=1.3)
    M.mat("head", K.surface("#b3302a", color2="#7d221f", mottle=0.7, mottle_scale=30.0, rough=0.8, bump=0.5,
                            bump_scale=150.0, dirt=0.3), density=1.3)
    M.mat("char", K.surface("#16120f", color2="#2c221b", rough=0.95, bump=0.7, bump_scale=120.0, dirt=0.2))
    M.mat("flame", K.flame_mat(0.2, 0.06), density=1.6)
    b = M.body
    rnd = M.rnd

    # the pot: terracotta belly, glazed neck and rolled rim
    b.lathe([(0.0, 0.0), (0.124, 0.0), (0.136, 0.006), (0.141, 0.02), (0.150, 0.03), (0.176, 0.055),
             (0.201, 0.098), (0.214, 0.15), (0.212, 0.2), (0.199, 0.246), (0.197, 0.255), (0.202, 0.262),
             (0.197, 0.27), (0.186, 0.275)], mat="clay", segs=24, cap_bottom=False, cap_top=False)
    b.lathe([(0.186, 0.273), (0.169, 0.298), (0.154, 0.322), (0.152, 0.336), (0.163, 0.35), (0.174, 0.358),
             (0.177, 0.368), (0.171, 0.378), (0.157, 0.381), (0.144, 0.375), (0.138, 0.36), (0.141, 0.33)],
            mat="glaze", segs=24, cap_bottom=False, cap_top=False)
    # runs of glaze down the shoulder
    def wall(z):     # the pot's radius between the glaze line and the belly
        return 0.214 - 0.028 * max(0.0, (z - 0.15) / 0.125) ** 2.2

    for i in range(9):
        a = i / 9 * 2 * math.pi + rnd.uniform(-0.2, 0.2)
        ln = rnd.uniform(0.02, 0.085)
        zs = [0.276, 0.262, 0.262 - ln * 0.5, 0.262 - ln]
        rr = [0.186, 0.2015, wall(zs[2]) + 0.001, wall(zs[3]) + 0.0005]
        b.tube([(r * math.cos(a), r * math.sin(a), z) for r, z in zip(rr, zs)], [0.008, 0.0075, 0.006, 0.008],
               mat="glaze", segs=5)
    # a mound of sand and spent heads
    b.lathe([(0.143, 0.338), (0.1, 0.347), (0.05, 0.353), (0.0, 0.355)], mat="sand", segs=16, cap_bottom=False,
            cap_top=False)
    # a rope wound twice round the neck, knotted at the front, the ends hanging
    b.torus(0.176, 0.0115, loc=(0, 0, 0.3), mat="rope", segs=22, tube=6)
    b.torus(0.167, 0.0115, loc=(0, 0, 0.3205), rot=(2.5, 0, 0), mat="rope", segs=22, tube=6)
    ka = math.radians(62.0)
    kx, ky = math.cos(ka), math.sin(ka)
    b.blob(0.023, loc=(0.183 * kx, 0.183 * ky, 0.309), mat="rope", subdiv=1, scale=(1.0, 1.0, 1.1), noise=0.2)
    for da, zs, rr in ((-0.09, (0.3, 0.262, 0.22, 0.165), (0.19, 0.212, 0.222, 0.228)),
                       (0.1, (0.3, 0.266, 0.235, 0.2), (0.19, 0.21, 0.219, 0.226))):
        pts = [(r * math.cos(ka + da * (1 + i * 0.25)), r * math.sin(ka + da * (1 + i * 0.25)), z)
               for i, (z, r) in enumerate(zip(zs, rr))]
        b.tube(pts, [0.009, 0.009, 0.009, 0.012], mat="rope", segs=6)

    # matches standing in the sand, heads up
    head = [(0.0, -0.022), (0.014, -0.016), (0.0205, 0.0), (0.0195, 0.012), (0.012, 0.024), (0.0, 0.029)]
    n = 7
    for i in range(n):
        a = i / n * 2 * math.pi + 0.3 + rnd.uniform(-0.18, 0.18)
        r0 = rnd.uniform(0.045, 0.085)
        r1 = r0 * rnd.uniform(1.75, 2.25)
        a1 = a + rnd.uniform(-0.2, 0.2)
        p0 = Vector((r0 * math.cos(a), r0 * math.sin(a), 0.33))
        p1 = Vector((r1 * math.cos(a1), r1 * math.sin(a1), 0.545 + rnd.uniform(-0.05, 0.03)))
        stick(b, p0, p1, 0.02, "stick")
        d = (p1 - p0).normalized()
        b.lathe(head, mat="head", segs=8, matrix=axis_frame(p1, p1 + d))
    # two spent ones, burnt black and bent
    for (x, y), (dx, dy), h in (((-0.035, -0.07), (-0.03, -0.035), 0.12), ((0.07, -0.02), (0.035, -0.03), 0.09)):
        p1 = (x + dx, y + dy, 0.34 + h)
        stick(b, (x, y, 0.335), p1, 0.016, "char", bevel=0.0)
        stick(b, p1, (p1[0] + dx * 0.9, p1[1] + dy * 0.9 + 0.012, p1[2] + h * 0.42), 0.014, "char", bevel=0.0)
    # the burning one stands straight up in the middle
    stick(b, (0.004, 0.006, 0.335), (0.0, 0.0, 0.585), 0.021, "stick")
    stick(b, (0.0, 0.0, 0.58), (0.0, 0.0, 0.642), 0.019, "char", bevel=0.0)
    b.lathe([(0.0, -0.016), (0.012, -0.011), (0.017, 0.0), (0.014, 0.014), (0.0, 0.02)], loc=(0, 0, 0.642),
            mat="char", segs=8)
    g = M.glow_part("glow", color="#ffb24a", strength=6.0, base="#ffd9a0")
    g.flame((0, 0, 0.63), 0.2, 0.06, mat="flame", lean=(0.015, 0.0), segs=20)
    M.view = (0.55, 1.0, 0.5)
    M.glow_preview = {"*": FLAME}
    return M


# --------------------------------------------------------------------------
# tier 2: candle shelf
# --------------------------------------------------------------------------


def candle(M, b, x, y, z0, top, r=0.042, drips=()):
    """A wax candle standing on z0 with its rim at `top`; drips: (angle deg, length) pairs."""
    h = top - z0
    b.lathe([(r * 0.94, 0.0), (r, 0.008), (r, h - 0.016), (r * 0.97, h - 0.004), (r * 0.8, h),
             (r * 0.5, h - 0.007), (0.0, h - 0.012)], loc=(x, y, z0), mat="wax", segs=16, cap_bottom=False)
    b.tube([(x, y, top - 0.013), (x + 0.001, y, top + 0.006), (x + 0.005, y + 0.001, top + 0.02)], 0.0035,
           mat="char", segs=5)
    for ang, ln in drips:
        a = math.radians(ang)
        c, s = math.cos(a), math.sin(a)
        zs = (top + 0.001, top - 0.008, top - ln * 0.5, top - ln * 0.85, top - ln)
        rr = (r * 0.86, r + 0.002, r + 0.003, r + 0.004, r + 0.002)
        b.tube([(x + q * c, y + q * s, z) for q, z in zip(rr, zs)], [0.006, 0.0065, 0.006, 0.0085, 0.004],
               mat="wax", segs=5)


def build_candle_shelf():
    """A wall shelf with three candles. Wall-mounted: the wall is y = 0, origin at the wall,
    bottom centre; the shelf stands out toward +Y and its top is at z = 0.285."""
    M = K.Model("candle_shelf", tex=512, bevel=0.005, ground=None, ao_dist=0.3)
    M.mat("wood", K.wood("#80593a", tone=0.22, wear=0.3, wear_color="#a88660"))
    M.mat("dark", K.wood("#5a3e2a", tone=0.18, wear=0.2))
    M.mat("wax", K.wax("#efe3c8"))
    M.mat("brass", K.brass())
    M.mat("iron", K.iron(rust=0.4))
    M.mat("clay", K.clay("#a8583a"))
    M.mat("char", K.surface("#15110e", rough=0.95, dirt=0.2))
    M.mat("twine", K.rope_mat("#a38c68", twist=400.0))
    M.mat("flame", K.flame_mat(0.11, 0.032), density=1.6)
    b = M.body
    top = 0.285

    # wall cleats, an apron with an arched lower edge between them, carved brackets
    lo = []
    for i in range(9):
        x = 0.287 - 0.574 * i / 8
        lo.append((x, 0.19 - 0.075 * (x / 0.287) ** 2))
    b.extrude([(-0.287, 0.24), (0.287, 0.24)] + lo, 0.002, 0.018, mat="wood", plane="xz", bevel=0.003, grain="x")
    corbel = [(0.02, 0.0), (0.05, 0.0), (0.064, 0.018), (0.064, 0.046), (0.052, 0.064), (0.058, 0.092),
              (0.078, 0.13), (0.11, 0.163), (0.155, 0.186), (0.196, 0.194), (0.21, 0.206), (0.21, 0.24),
              (0.02, 0.24)]
    for x in (-0.32, 0.32):
        b.box((0.085, 0.02, 0.24), (x, 0.01, 0.12), mat="dark", bevel=0.004, grain="z")
        b.extrude(corbel, x - 0.024, x + 0.024, mat="wood", plane="yz", bevel=0.004, grain="z")
        for z in (0.03, 0.215):      # nail heads in the cleat
            for sx in (-1, 1):
                b.cyl(0.006, 0.006, loc=(x + sx * 0.034, 0.021, z), rot=(90, 0, 0), mat="iron", segs=6,
                      bevel=0.0)
    # the board: two planks, and a moulded strip along the front
    b.planks((-0.45, 0.226, 0.24), (0, -1, 0), (1, 0, 0), 0.226, 0.9, mat="wood", plank=0.113, thick=0.045,
             jitter=0.0, vary=0.12, gap=0.004)
    b.extrude([(0.222, 0.214), (0.243, 0.214), (0.25, 0.224), (0.25, 0.262), (0.244, 0.276), (0.222, 0.277)],
              -0.47, 0.47, mat="dark", plane="yz", bevel=0.003, grain="x")

    g = M.glow_part("glow", color="#ffb24a", strength=6.0, base="#ffd9a0")
    cy = 0.13

    # left: a candle in a brass chamberstick
    x = -0.27
    b.lathe([(0.03, 0.0), (0.066, 0.0), (0.081, 0.011), (0.085, 0.021), (0.08, 0.0235), (0.067, 0.012),
             (0.03, 0.008)], loc=(x, cy, top), mat="brass", segs=18, cap_top=False)
    b.lathe([(0.03, 0.008), (0.049, 0.01), (0.054, 0.019), (0.049, 0.028), (0.051, 0.046), (0.057, 0.052),
             (0.052, 0.058), (0.041, 0.056)], loc=(x, cy, top), mat="brass", segs=16, cap_bottom=False,
            cap_top=False)
    b.torus(0.021, 0.005, loc=(x - 0.1, cy, top + 0.027), rot=(90, 0, 0), mat="brass", segs=12, tube=6)
    b.box((0.03, 0.02, 0.005), (x - 0.103, cy, top + 0.05), rot=(0, 12, 0), mat="brass", bevel=0.002)
    candle(M, b, x, cy, top + 0.03, top + 0.2, drips=((35, 0.07), (140, 0.045), (255, 0.1)))
    g.flame((x, cy, top + 0.2 + 0.015), 0.11, 0.032, mat="flame", segs=12)

    # middle: the tall one, standing in its own wax; one run has gone over the edge
    b.blob(0.068, loc=(0.004, cy + 0.006, top + 0.002), mat="wax", subdiv=2, scale=(1.0, 0.88, 0.17), noise=0.3,
           noise_scale=1.6, flatten_below=top - 0.002)
    candle(M, b, 0.0, cy, top, top + 0.3, drips=((20, 0.16), (75, 0.27), (160, 0.09), (215, 0.2), (300, 0.12)))
    b.tube([(0.02, 0.17, top + 0.002), (0.03, 0.212, top + 0.002), (0.034, 0.238, top - 0.004),
            (0.036, 0.2515, top - 0.02), (0.036, 0.2525, top - 0.055), (0.036, 0.2525, top - 0.078)],
           [0.009, 0.008, 0.0075, 0.007, 0.0065, 0.0095], mat="wax", segs=6)
    g.flame((0.0, cy, top + 0.3 + 0.015), 0.11, 0.032, mat="flame", segs=12)

    # right: a stub in a clay saucer
    x = 0.26
    b.lathe([(0.02, 0.0), (0.054, 0.0), (0.071, 0.01), (0.074, 0.018), (0.07, 0.0195), (0.056, 0.009),
             (0.02, 0.007)], loc=(x, cy, top), mat="clay", segs=16, cap_top=False)
    b.lathe([(0.06, 0.011), (0.052, 0.015), (0.03, 0.016)], loc=(x, cy, top), mat="wax", segs=12, cap_bottom=False,
            cap_top=False)
    candle(M, b, x, cy, top + 0.007, top + 0.15, r=0.044, drips=((100, 0.11), (200, 0.06), (330, 0.13)))
    g.flame((x, cy, top + 0.15 + 0.015), 0.11, 0.032, mat="flame", segs=12)

    # two spare tapers tied with twine, and a brass snuffer at the end of the shelf
    for dx, dz, r in ((-0.012, 0.0125, 0.0125), (0.014, 0.0125, 0.0125)):
        b.limb((-0.133 + dx, 0.03, top + dz), (-0.127 + dx, 0.2, top + dz * 0.85), r, r * 0.72, mat="wax", segs=6)
    b.torus(0.0185, 0.003, loc=(-0.13, 0.1, top + 0.0125), rot=(90, 0, 0), mat="twine", segs=10, tube=4)
    sx_, sy_ = 0.405, 0.07
    b.lathe([(0.03, 0.0), (0.0315, 0.004), (0.021, 0.036), (0.009, 0.058), (0.0065, 0.064), (0.01, 0.069),
             (0.0, 0.074), (0.0, 0.07), (0.0055, 0.06), (0.018, 0.035), (0.027, 0.003), (0.03, 0.0)],
            loc=(sx_, sy_, top), mat="brass", segs=14)
    hp = [(sx_, sy_ + 0.02, top + 0.034), (sx_ + 0.004, sy_ + 0.07, top + 0.044),
          (sx_ + 0.006, sy_ + 0.115, top + 0.036), (sx_ + 0.006, sy_ + 0.132, top + 0.03)]
    b.tube(hp, 0.0036, mat="brass", segs=5)
    b.torus(0.011, 0.0032, loc=(sx_ + 0.006, sy_ + 0.143, top + 0.028), rot=(18, 0, 0), mat="brass", segs=10,
            tube=5)
    M.view = (0.5, 1.0, 0.5)
    M.glow_preview = {"*": FLAME}
    return M


# --------------------------------------------------------------------------
# tier 3: oil lamp on a wall bracket
# --------------------------------------------------------------------------


def build_oil_lamp():
    """A brass oil lamp hung from a scrolled wrought-iron wall bracket. Wall-mounted: the wall
    is y = 0, origin at the wall plate's bottom centre; the lamp hangs 0.42 m out."""
    M = K.Model("oil_lamp", tex=512, bevel=0.003, ground=None, ao_dist=0.25)
    M.mat("iron", K.iron(rust=0.45))
    M.mat("brass", K.brass(), density=1.2)
    M.mat("glass", K.lamp_glass(), density=1.5)
    b = M.body

    def yz(p):
        return (0.0, p[0], p[1])

    # wall plate with shaped ends, four bolts
    half = [(0.0, 0.25), (0.03, 0.262), (0.046, 0.285), (0.046, 0.305), (0.034, 0.325), (0.034, 0.435),
            (0.046, 0.455), (0.046, 0.475), (0.03, 0.498), (0.0, 0.51)]
    b.extrude(half + [(-x, z) for x, z in reversed(half[1:-1])], 0.0, 0.02, mat="iron", plane="xz", bevel=0.004,
              grain="z")
    for z in (0.288, 0.472):
        for sx in (-1, 1):
            b.cyl(0.0085, 0.01, loc=(sx * 0.03, 0.023, z), rot=(90, 0, 0), mat="iron", segs=6, bevel=0.002)

    # the arm: a square bar with a twisted middle, ending in a curl
    def arm(y):
        return (y, 0.474 + 0.055 * y)

    r_bar = 0.0135
    b.tube([yz(arm(0.012)), yz(arm(0.125))], r_bar, mat="iron", segs=4)
    tw0, tw1 = 0.125, 0.285
    k = 20
    b.tube([yz(arm(tw0 + (tw1 - tw0) * i / k)) for i in range(k + 1)], r_bar, mat="iron", segs=4,
           twist=2 * math.pi * 1.5 / (tw1 - tw0), caps=False)
    curl = spiral((0.455, 0.527), 0.028, 0.011, -90, 215, 15)
    pts = join([arm(tw1), arm(0.37), arm(0.44)], curl)
    b.tube([yz(p) for p in pts], [r_bar] * 3 + [r_bar - (r_bar - 0.006) * i / 13 for i in range(len(pts) - 3)],
           mat="iron", segs=4)
    b.sphere(0.0095, loc=yz(curl[-1]), mat="iron", segs=8, rings=6)
    for y in (tw0, tw1):       # forged collars at the ends of the twist
        b.cyl(0.0185, 0.014, loc=yz(arm(y)), rot=(90, 0, 0), mat="iron", segs=8, bevel=0.003)
    b.box((0.04, 0.012, 0.045), (0, 0.024, arm(0.02)[1]), mat="iron", bevel=0.004)
    # the scroll under it: from the plate, curling in under the arm
    sc = join(bezier((0.02, 0.318), (0.09, 0.318), (0.205, 0.345), (0.262, 0.43), 9),
              spiral((0.224, 0.4215), 0.039, 0.011, 12.6, 12.6 + 430, 17))
    b.tube([yz(p) for p in sc], taper(len(sc), 0.0095, 0.0095, 0.0045, ends=0.35), mat="iron", segs=6)
    b.sphere(0.008, loc=yz(sc[-1]), mat="iron", segs=8, rings=6)
    b.box((0.03, 0.012, 0.03), (0, 0.024, 0.318), mat="iron", bevel=0.004)
    b.torus(0.017, 0.0045, loc=yz((0.25, arm(0.25)[1] - 0.012)), rot=(0, 90, 0), mat="iron", segs=10, tube=5)
    # a little leaf back along the top of the arm
    lf = spiral((0.075, 0.5215), 0.03, 0.01, -90, -90 - 300, 13)
    b.tube([yz(p) for p in lf], taper(len(lf), 0.007, 0.007, 0.004, ends=0.4), mat="iron", segs=5)

    # the lamp hangs from an eye under the arm on three links of chain
    ly = 0.42
    az = arm(ly)[1]
    b.torus(0.0095, 0.0035, loc=(0, ly, az - 0.019), rot=(0, 90, 0), mat="iron", segs=10, tube=5)
    b.chain((0, ly, az - 0.025), (0, ly, 0.413), link=0.026, r=0.003, mat="iron", segs=5)
    b.torus(0.0105, 0.0035, loc=(0, ly, 0.409), rot=(90, 0, 0), mat="brass", segs=10, tube=5)
    # crown with a vent, burner gallery, font with a drip finial
    b.lathe([(0.045, 0.327), (0.057, 0.3305), (0.063, 0.3405), (0.058, 0.348), (0.049, 0.351), (0.037, 0.372),
             (0.031, 0.384), (0.036, 0.3875), (0.036, 0.3925), (0.03, 0.396), (0.013, 0.4005), (0.0, 0.4015)],
            loc=(0, ly, 0), mat="brass", segs=18, cap_bottom=False)
    b.lathe([(0.049, 0.188), (0.062, 0.191), (0.0655, 0.199), (0.0655, 0.207), (0.06, 0.2125), (0.05, 0.2135)],
            loc=(0, ly, 0), mat="brass", segs=18, cap_bottom=False, cap_top=False)
    b.lathe([(0.0, 0.12), (0.009, 0.1205), (0.0145, 0.127), (0.01, 0.135), (0.014, 0.139), (0.04, 0.1425),
             (0.071, 0.1505), (0.084, 0.162), (0.086, 0.172), (0.082, 0.182), (0.066, 0.19), (0.049, 0.193)],
            loc=(0, ly, 0), mat="brass", segs=20, cap_top=False)
    # wick wheel
    b.limb((0.05, ly, 0.2), (0.094, ly, 0.2), 0.0035, mat="brass", segs=6)
    b.cyl(0.012, 0.006, loc=(0.097, ly, 0.2), rot=(0, 90, 0), mat="brass", segs=10, bevel=0.002)
    # the glass
    g = M.part("glow", glow="#ffb24a", glow_strength=4.0, base="#e9d0a0")
    g.lathe([(0.05, 0.2), (0.058, 0.212), (0.07, 0.232), (0.0755, 0.252), (0.0745, 0.272), (0.066, 0.295),
             (0.053, 0.317), (0.046, 0.334)], loc=(0, ly, 0), mat="glass", segs=18, cap_bottom=False,
            cap_top=False)
    # guard wires and a ring round the widest part
    wire = [(0.064, 0.208), (0.0775, 0.228), (0.0835, 0.253), (0.082, 0.276), (0.073, 0.3), (0.06, 0.322),
            (0.055, 0.334)]
    for i in range(4):
        a = math.pi / 4 + i * math.pi / 2
        b.tube([(r * math.cos(a), ly + r * math.sin(a), z) for r, z in wire], 0.0036, mat="brass", segs=5)
    b.torus(0.0845, 0.0034, loc=(0, ly, 0.2535), mat="brass", segs=20, tube=5)
    M.view = (1.0, 0.62, 0.3)
    M.glow_preview = {"*": FLAME}
    return M


# --------------------------------------------------------------------------
# tier 4: street lamp
# --------------------------------------------------------------------------


def build_street_lamp():
    """A cast-iron street lamp, 3.64 m. The lantern head's glass is the glow part; the collar
    at z = 2.75 carries a ring on each side for the lantern strings."""
    M = K.Model("street_lamp", tex=1024, bevel=0.005, ground=0.0, ao_dist=0.4)
    M.mat("iron", K.iron("#262b2c", rust=0.28))
    M.mat("brass", K.brass())
    M.mat("soot", K.surface("#0b0a09", rough=0.95, dirt=0.0))
    M.mat("glass", K.lamp_glass(), density=1.5)
    b = M.body

    # ---- base: octagonal plinth, torus, panelled drum, bell shoulder
    b.lathe([(0.26, 0.0), (0.26, 0.068), (0.246, 0.086), (0.17, 0.09)], mat="iron", segs=8, phase=0.5,
            smooth=False, cap_bottom=False, cap_top=False)
    for i in range(8):
        a = i * math.pi / 4
        b.cyl(0.0135, 0.014, loc=(0.213 * math.cos(a), 0.213 * math.sin(a), 0.094), mat="iron", segs=6,
              bevel=0.0)
    b.lathe([(0.17, 0.086), (0.186, 0.092), (0.193, 0.106), (0.187, 0.121), (0.168, 0.128), (0.156, 0.14),
             (0.153, 0.16)], mat="iron", segs=24, cap_bottom=False, cap_top=False)
    b.lathe([(0.166, 0.156), (0.166, 0.398), (0.15, 0.405)], mat="iron", segs=8, phase=0.5, smooth=False,
            cap_bottom=False, cap_top=False)
    ap = 0.166 * math.cos(math.pi / 8)
    for i in range(8):
        m = K.T(rot=(0, 0, i * 45.0)) @ K.T(loc=(ap + 0.002, 0, 0.277))
        if i == 2:     # the front (+Y): the valve door, hinged, with a brass keyhole plate
            b.box((0.012, 0.094, 0.19), mat="iron", matrix=m, bevel=0.004, grain="z")
            for dz in (-0.06, 0.06):
                b.cyl(0.008, 0.03, loc=(0.052, ap + 0.008, 0.277 + dz), mat="iron", segs=8, bevel=0.002)
            b.cyl(0.011, 0.006, loc=(-0.028, ap + 0.011, 0.277), rot=(90, 0, 0), mat="brass", segs=10, bevel=0.002)
        else:          # cast panels
            b.box((0.008, 0.084, 0.18), mat="iron", matrix=m, bevel=0.0, grain="z", open_faces="-x")
            b.box((0.008, 0.05, 0.146), mat="iron", matrix=m @ K.T(loc=(0.004, 0, 0)), bevel=0.003, grain="z")
    b.lathe([(0.15, 0.398), (0.169, 0.404), (0.174, 0.419), (0.167, 0.432), (0.143, 0.44), (0.118, 0.468),
             (0.095, 0.508), (0.079, 0.55), (0.071, 0.585)], mat="iron", segs=24, cap_bottom=False, cap_top=False)
    b.lathe([(0.07, 0.58), (0.083, 0.585), (0.088, 0.6), (0.083, 0.615), (0.064, 0.62), (0.062, 0.72)],
            mat="iron", segs=20, cap_bottom=False, cap_top=False)

    # ---- the post: fluted, with collars
    def collar(z, r_in, r, hgt, segs=20):
        h = hgt / 2
        b.lathe([(r_in, z - h - 0.006), (r - 0.004, z - h), (r, z - h * 0.55), (r, z + h * 0.55),
                 (r - 0.004, z + h), (r_in - 0.002, z + h + 0.006)], mat="iron", segs=segs, cap_bottom=False,
                cap_top=False)

    collar(0.75, 0.062, 0.08, 0.06)
    fluted(b, 0.78, 1.57, 0.061, 0.0545, "iron")
    collar(1.6, 0.054, 0.07, 0.06)
    fluted(b, 1.63, 2.25, 0.0545, 0.0495, "iron")
    collar(2.275, 0.049, 0.062, 0.04, segs=16)
    b.lathe([(0.0485, 2.3), (0.0455, 2.7)], mat="iron", segs=16, cap_bottom=False, cap_top=False)
    # a brass number plate at eye height
    b.box((0.06, 0.008, 0.042), (0, 0.0575, 1.34), mat="brass", bevel=0.003)
    for sx in (-1, 1):
        b.sphere(0.0045, loc=(sx * 0.022, 0.062, 1.34), mat="iron", segs=6, rings=4)

    # ---- the ladder bar and the scrolls that carry it
    zb = 2.5
    collar(zb, 0.047, 0.061, 0.07, segs=16)
    b.cyl(0.03, 0.15, loc=(0, 0, zb), rot=(0, 90, 0), mat="iron", segs=12, bevel=0.005)
    b.limb((-0.258, 0, zb), (0.258, 0, zb), 0.0155, mat="iron", segs=10)
    for sx in (-1, 1):
        b.sphere(0.027, loc=(sx * 0.262, 0, zb), mat="iron", segs=12, rings=8)
        b.cyl(0.021, 0.012, loc=(sx * 0.236, 0, zb), rot=(0, 90, 0), mat="iron", segs=10, bevel=0.003)
        sc = join(spiral((0.085, 2.2), 0.008, 0.025, 180 + 400, 180, 12),
                  bezier((0.06, 2.2), (0.062, 2.36), (0.125, 2.474), (0.2, 2.481), 8),
                  spiral((0.203, 2.446), 0.035, 0.01, 95, 95 - 400, 14))
        b.tube([(sx * u, 0, z) for u, z in sc], taper(len(sc), 0.005, 0.0095, 0.005, ends=0.3), mat="iron",
               segs=5)

    # ---- the collar the lantern strings are tied to, a ring on each side
    b.lathe([(0.0455, 2.69), (0.062, 2.695), (0.072, 2.71), (0.075, 2.735), (0.075, 2.765), (0.072, 2.78),
             (0.06, 2.792), (0.046, 2.797)], mat="iron", segs=20, cap_bottom=False, cap_top=False)
    for sx in (-1, 1):
        b.cyl(0.011, 0.03, loc=(sx * 0.082, 0, 2.738), rot=(0, 90, 0), mat="iron", segs=8, bevel=0.002)
        b.torus(0.026, 0.0065, loc=(sx * 0.108, 0, 2.712), rot=(90, 0, 0), mat="iron", segs=14, tube=6)

    # ---- capital, and four arms up to the corners of the lantern's tray
    b.lathe([(0.046, 2.79), (0.047, 2.862), (0.061, 2.874), (0.064, 2.886), (0.052, 2.9)], mat="iron", segs=16,
            cap_bottom=False, cap_top=False)
    for i in range(4):
        a = math.pi / 4 + i * math.pi / 2
        arm = bezier((0.044, 2.8), (0.115, 2.795), (0.085, 2.905), (0.168, 2.935), 9)
        b.tube([(u * math.cos(a), u * math.sin(a), z) for u, z in arm], 0.0085, mat="iron", segs=5)
        b.sphere(0.014, loc=(0.172 * math.cos(a), 0.172 * math.sin(a), 2.936), mat="iron", segs=6, rings=4)

    # ---- the lantern: tray, frame, glass, roof with a vent and a finial
    def sq(prof, mat="iron", part=b, **kw):
        return part.lathe([(r * S2, z) for r, z in prof], mat=mat, segs=4, phase=0.5, **kw)

    sq([(0.05, 2.896), (0.085, 2.9), (0.128, 2.94), (0.134, 2.946), (0.134, 2.957), (0.126, 2.962)],
       cap_bottom=False)
    g = M.part("glow", glow="#ffc070", glow_strength=5.0, base="#f2d9a8")
    sq([(0.11, 2.96), (0.17, 3.3)], mat="glass", part=g, smooth=False, cap_bottom=False, cap_top=False)

    def hw(z):
        return 0.11 + 0.06 * (z - 2.96) / 0.34

    sq([(hw(2.958) - 0.004, 2.958), (hw(2.958) + 0.013, 2.958), (hw(2.986) + 0.012, 2.986),
        (hw(2.99) - 0.002, 2.99)], cap_bottom=False, cap_top=False)
    sq([(hw(3.268) - 0.002, 3.268), (hw(3.268) + 0.011, 3.266), (hw(3.3) + 0.012, 3.3), (hw(3.3) - 0.004, 3.3)],
       cap_bottom=False, cap_top=False)
    sq([(hw(3.183) - 0.002, 3.183), (hw(3.183) + 0.006, 3.183), (hw(3.197) + 0.006, 3.197),
        (hw(3.197) - 0.002, 3.197)], cap_bottom=False, cap_top=False)
    for i in range(4):
        cx, cy = ((1, 1), (-1, 1), (-1, -1), (1, -1))[i]
        e0, e1 = hw(2.96) + 0.004, hw(3.3) + 0.004
        b.tube([(cx * e0, cy * e0, 2.96), (cx * e1, cy * e1, 3.3)], 0.0125, mat="iron", segs=4)
    # the door's knob and hinges on the front pane's frame
    b.sphere(0.0085, loc=(-0.085, hw(3.1) + 0.012, 3.1), mat="brass", segs=8, rings=6)
    # roof: a shallow pagoda of sheet iron with ribs down the hips
    sq([(0.166, 3.297), (0.208, 3.29), (0.214, 3.297), (0.21, 3.309), (0.135, 3.36), (0.075, 3.424),
        (0.06, 3.43)], cap_bottom=False, cap_top=False)
    for i in range(4):
        cx, cy = ((1, 1), (-1, 1), (-1, -1), (1, -1))[i]
        b.tube([(cx * u, cy * u, z) for u, z in ((0.211, 3.311), (0.136, 3.363), (0.076, 3.427))], 0.007,
               mat="iron", segs=5)
        b.sphere(0.0125, loc=(cx * 0.213, cy * 0.213, 3.306), mat="iron", segs=6, rings=4)
    b.lathe([(0.07, 3.418), (0.074, 3.428), (0.061, 3.436), (0.061, 3.47), (0.088, 3.474), (0.093, 3.481),
             (0.088, 3.488), (0.034, 3.516), (0.022, 3.522), (0.019, 3.532), (0.031, 3.545), (0.034, 3.558),
             (0.027, 3.572), (0.012, 3.582), (0.0085, 3.602), (0.0035, 3.636), (0.0, 3.64)], mat="iron",
            segs=16, cap_bottom=False)
    for i in range(8):       # vent slots
        m = K.T(rot=(0, 0, i * 45.0 + 22.5)) @ K.T(loc=(0.0595, 0, 3.453))
        b.box((0.006, 0.019, 0.021), mat="soot", matrix=m, bevel=0.0)
    M.view = (0.5, 1.0, 0.3)
    M.glow_preview = {"*": "#ffc070"}
    return M


# --------------------------------------------------------------------------
# tier 5: lantern string
# --------------------------------------------------------------------------


def build_lantern_string():
    """A rope strung 3.0 m between two street lamps with two paper lanterns and bunting.
    Origin: the rope's left end; the right end is at x = +3.0; the rope sags 0.45 m.
    glow_0 / glow_1 are the lanterns' paper."""
    M = K.Model("lantern_string", tex=1024, bevel=0.003, ground=None, ao_dist=0.3)
    M.mat("rope", K.rope_mat("#9c8564", twist=170.0))
    M.mat("cord", K.rope_mat("#6e5a40", twist=420.0))
    M.mat("cap", K.painted_wood("#2a1c18", chips=0.25, under="#6b4a30", rough=0.45))
    M.mat("rib", K.surface("#2b1d16", color2="#4a3424", rough=0.6, dirt=0.3, bump=0.2))
    M.mat("brass", K.brass())
    M.mat("paper", K.paper_mat(), density=1.3)
    M.mat("tassel", K.surface("#a52a22", color2="#7a1c18", grain=0.8, grain_stretch=(1.0, 60.0, 60.0), tone=0.1,
                              rough=0.9, dirt=0.4, bump=0.6, bump_scale=200.0))
    flags = ("#b8453a", "#d9c9a0", "#3f6a63", "#c99a3a")
    for i, c in enumerate(flags):
        M.mat(f"flag{i}", K.cloth(c, dirt=0.35))
    b = M.body
    rnd = M.rnd
    L, sag = 3.0, 0.45

    def rope(t):
        return Vector((L * t, 0.0, -sag * math.sin(math.pi * t)))

    def tangent(t):
        return Vector((L, 0.0, -sag * math.pi * math.cos(math.pi * t))).normalized()

    n = 30
    b.rope([rope(i / n) for i in range(n + 1)], r=0.012, mat="rope")

    def rad(s):
        return 0.098 + 0.112 * math.sin(math.pi * s) ** 0.8

    for k, t in enumerate((1 / 3, 2 / 3)):
        p = rope(t)
        x, top = p.x, p.z - 0.12
        bot = top - 0.42
        # a cord round the rope, down to a wire bail on the top cap
        for off in (-0.0045, 0.0045):
            b.torus(0.0165, 0.0045, mat="cord", matrix=axis_frame(p + tangent(t) * off, p + tangent(t)), segs=8,
                    tube=4)
        b.tube([(x, 0, p.z - 0.012), (x, 0, top + 0.05)], 0.0045, mat="cord", segs=6)
        b.torus(0.011, 0.0035, loc=(x, 0, top + 0.047), rot=(90, 0, 0), mat="brass", segs=8, tube=4)
        b.tube([(x + 0.074 * math.cos(a), 0, top - 0.024 + 0.066 * math.sin(a))
                for a in [math.pi * i / 8 for i in range(9)]], 0.0036, mat="brass", segs=4)
        # caps
        b.lathe([(0.084, top - 0.056), (0.104, top - 0.053), (0.109, top - 0.041), (0.107, top - 0.022),
                 (0.096, top - 0.01), (0.05, top - 0.003), (0.0, top - 0.001)], loc=(x, 0, 0), mat="cap", segs=20,
                cap_bottom=False)
        b.lathe([(0.0, bot - 0.041), (0.05, bot - 0.039), (0.096, bot - 0.031), (0.107, bot - 0.018),
                 (0.109, bot), (0.104, bot + 0.012), (0.084, bot + 0.015)], loc=(x, 0, 0), mat="cap", segs=20,
                cap_top=False)
        for sx in (-1, 1):      # the bail's pins
            b.sphere(0.008, loc=(x + sx * 0.076, 0, top - 0.026), mat="brass", segs=6, rings=4)
        # the paper: pleated between its ribs
        g = M.part(f"glow_{k}", glow="#ff9a50", glow_strength=4.0, base="#e89a62")
        nr = 8
        h0, h1 = top - 0.045, bot + 0.005
        prof = []
        for i in range(2 * nr + 1):
            s = 1.0 - i / (2 * nr)
            prof.append((rad(s) - (0.0075 if i % 2 else 0.0), h0 + (h1 - h0) * s))
        g.lathe(prof, loc=(x, 0, 0), mat="paper", segs=20, cap_bottom=False, cap_top=False)
        for i in range(1, nr):
            s = i / nr
            b.torus(rad(s) + 0.0015, 0.0048, loc=(x, 0, h0 + (h1 - h0) * s), mat="rib", segs=20, tube=3)
        # tassel: cord, bead, a skirt of threads
        zt = top - 0.64
        b.tube([(x, 0, bot - 0.038), (x, 0, bot - 0.075)], 0.0045, mat="cord", segs=6)
        b.sphere(0.015, loc=(x, 0, bot - 0.078), mat="brass", segs=8, rings=5)
        b.lathe([(0.0, zt + 0.004), (0.026, zt), (0.031, zt + 0.004), (0.03, zt + 0.02), (0.022, zt + 0.075),
                 (0.0145, zt + 0.103), (0.019, zt + 0.108), (0.019, zt + 0.118), (0.0135, zt + 0.123),
                 (0.007, zt + 0.132)], loc=(x, 0, 0), mat="tassel", segs=12, cap_top=False)
        b.torus(0.0185, 0.0035, loc=(x, 0, zt + 0.113), mat="brass", segs=12, tube=3)

    # bunting: small cloth pennants sewn over the rope
    xs = (0.34, 0.54, 0.74, 1.26, 1.5, 1.74, 2.26, 2.46, 2.66)
    for i, x in enumerate(xs):
        t = x / L
        w = 0.14 + rnd.uniform(-0.012, 0.012)
        tg = tangent(t)
        a = rope(t - w / 2 / L) + Vector((0, 0, 0.007))
        c = rope(t + w / 2 / L) + Vector((0, 0, 0.007))
        pennant(b, a, c, 0.2 + rnd.uniform(-0.02, 0.02), f"flag{i % len(flags)}", sway=rnd.uniform(-0.3, 0.3),
                curl=rnd.uniform(-0.022, 0.022))
    M.view = (0.12, 1.0, 0.22)
    M.glow_preview = {"glow_0": "#ff7a50", "glow_1": "#ffcf6a"}
    return M


# --------------------------------------------------------------------------
# the star
# --------------------------------------------------------------------------


def build_star():
    """A fired star: a four-pointed sparkle with four shorter diagonal points, 1 m across,
    0.24 thick at the centre, centred on its origin in the XZ plane (it faces +Y). The whole
    thing is one glow node; the game draws it unlit."""
    M = K.Model("star", tex=0, ground=None)
    M.mat("glow", K.flat("#ffffff"))
    g = M.glow_part("glow", color="#fff2d0", strength=6.0, base="#ffd9a0")
    pts = []
    n = 16
    for i in range(n):
        a = math.pi / 2 + i * 2 * math.pi / n
        r = 0.5 if i % 4 == 0 else (0.24 if i % 4 == 2 else 0.075)
        pts.append((r * math.cos(a), 0.0, r * math.sin(a)))
    pts += [(0.0, 0.12, 0.0), (0.0, -0.12, 0.0)]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n))
        faces.append((j, i, n + 1))
    g.poly(pts, faces, mat="glow", smooth=False, recalc=True)
    M.view = (0.35, 1.0, 0.25)
    M.glow_preview = {"*": "#fff2d0"}
    return M


BUILDERS = {
    "match_pot": build_match_pot,
    "candle_shelf": build_candle_shelf,
    "oil_lamp": build_oil_lamp,
    "street_lamp": build_street_lamp,
    "lantern_string": build_lantern_string,
    "star": build_star,
}
