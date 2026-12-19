"""LAMPLIT models: the three landmarks (the top lamp tiers).

What main.cpp relies on (see CONTRACT in make_models.py for the boxes):
  - beacon: the part "glow" is the whole fire (ember bed and flames); the game hides it when
    the beacon is off and scales it about its bottom centre to make it flicker.
  - lighthouse: "glow" is the lantern room's glass drum (radius 0.5, z 7.34 .. 8.12); the
    turning beam's light sits at its centre. The door faces +Y.
  - star_kiln: "glow" is ONE part: the furnace mouth's opening and the disc in the cannon's
    muzzle. The game puts a light 1.2 m in front of and 0.6 m below that part's centre. The
    kiln stands on a round terrace of radius 2.4, so it stays within +-1.36 in x and y.
"""
import math

import bmesh
from mathutils import Matrix, Vector

import modelkit as K
from modelkit import frame

# --------------------------------------------------------------------------
# helpers
# --------------------------------------------------------------------------


def rivet(p, loc, n, r=0.012, mat="iron", segs=6):
    """A domed rivet head at `loc`, standing along the normal `n`."""
    loc, n = Vector(loc), Vector(n).normalized()
    m = K.axis_frame(loc - n * r * 0.1, loc + n)
    return p.lathe([(r, 0.0), (r * 0.82, r * 0.42), (r * 0.45, r * 0.7), (0.0, r * 0.78)], mat=mat, segs=segs,
                   matrix=m, cap_bottom=False, cap_top=False)


def bar(p, p0, p1, w, t, out, mat="iron", bevel=None, **kw):
    """A flat bar from p0 to p1: `t` thick along `out` (made perpendicular to the bar), `w`
    wide across it."""
    p0, p1, out = Vector(p0), Vector(p1), Vector(out)
    y = (p1 - p0).normalized()
    z = (out - y * out.dot(y)).normalized()
    x = y.cross(z)
    return p.box((w, (p1 - p0).length, t), mat=mat, matrix=frame((p0 + p1) / 2, x, y, z), grain="y", bevel=bevel,
                 **kw)


def hoop(p, R, w, t, loc=(0, 0, 0), mat="iron", segs=32, rot=(0, 0, 0), matrix=None, exact=False, r2=None,
         smooth=True):
    """A flat band (forged hoop): radius R at its middle, `w` along the axis, `t` thick. r2:
    the radius at its top edge (a conical band)."""
    ra, rb = R, (R if r2 is None else r2)
    prof = [(ra - t / 2, -w / 2), (ra + t / 2, -w / 2), (rb + t / 2, w / 2), (rb - t / 2, w / 2),
            (ra - t / 2, -w / 2)]
    return p.lathe(prof, loc=loc, rot=rot, matrix=matrix, mat=mat, segs=segs, cap_bottom=False, cap_top=False,
                   exact=exact, smooth=smooth)


def ring_course(p, r, depth, z0, h, n, phase=0.0, gap=None, mat="stone", bevel=0.014, jitter=0.004, proud=0.012,
                joint=0.012, open_faces="+y"):
    """One course of stone blocks around the Z axis: `n` blocks whose outer corners lie on
    radius r, reaching `depth` inward. gap = (centre angle, half width) in radians leaves an
    opening (blocks are cut at its edges)."""
    rnd = p.model.rnd
    step = 2 * math.pi / n
    out = []
    for i in range(n):
        a0 = (i + phase) * step
        spans = [(a0, a0 + step)]
        if gap is not None:
            gc, gw = gap
            u0 = (a0 - gc + math.pi) % (2 * math.pi) - math.pi
            u1 = u0 + step
            spans = []
            if u1 <= -gw or u0 >= gw:
                spans.append((u0 + gc, u1 + gc))
            else:
                if u0 < -gw:
                    spans.append((u0 + gc, -gw + gc))
                if u1 > gw:
                    spans.append((gw + gc, u1 + gc))
        for s0, s1 in spans:
            if s1 - s0 < step * 0.22:
                continue
            am, half = (s0 + s1) / 2, (s1 - s0) / 2
            rf = r * math.cos(step / 2) + rnd.uniform(0.0, proud)
            ln = 2 * r * math.cos(step / 2) * math.tan(half) - joint
            c, s = math.cos(am), math.sin(am)
            m = frame((c * (rf - depth / 2), s * (rf - depth / 2), z0 + h / 2), (-s, c, 0), (-c, -s, 0), (0, 0, 1))
            out += p.box((ln, depth, h - joint), mat=mat, matrix=m, bevel=bevel, jitter=jitter, grain="x",
                         open_faces=open_faces)
    return out


def transform(part, faces, m):
    """Moves primitives already in a part (their material coordinates stay as built)."""
    for v in part.verts_of(faces):
        v.co = m @ v.co
    return faces


def star_solid(p, loc, r, mat, depth=0.03, points=4, inner=0.36, m=None, phase=0.0):
    """A faceted star in the local XZ plane (its two apexes along local Y)."""
    n = points * 2
    pts = []
    for i in range(n):
        a = math.pi / 2 + phase + i * 2 * math.pi / n
        rr = r if i % 2 == 0 else r * inner
        pts.append((rr * math.cos(a), 0.0, rr * math.sin(a)))
    pts += [(0, depth, 0), (0, -depth, 0)]
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n))
        faces.append((j, i, n + 1))
    mm = Matrix.Translation(loc) @ (m if m is not None else Matrix.Identity(4))
    return p.poly(pts, faces, mat=mat, matrix=mm, smooth=False)



def painted_masonry(color, *, radius=0.85, brick=(0.2428, 0.085), under="#8f4f38", peel=0.3, streaks=0.5,
                    rust=None, damp=None):
    """Brickwork under thick paint, on a tower about the model's Z axis: the courses show as
    relief, the paint flakes off in patches, rain has drawn dark streaks down it.
    rust = (z0, z1): rust runs down from z1, fading out at z0 (under an iron gallery).
    damp = (z0, z1): algae and damp below z1, strongest at z0."""
    g = K.G(K._name("paintbrick"))
    v = g.cyl_coords(radius)
    obj = g.objpos()
    _, _, oz = g.xyz(obj)
    bn = g.brick(v, brick[0], brick[1], 0.011)
    per, mort = bn.outputs["Color"], bn.outputs["Fac"]
    base = g.mix(per, K.scale_col(color, 0.86), K.col(color))
    base = g.mix(1.0, base, g.maprange(g.noise(obj, 2.2, 4, 0.6), 0.25, 0.75, 0.8, 1.08), "MULTIPLY")
    c = g.mix(g.mul(mort, 0.45), base, K.scale_col(color, 0.5))
    # flaking paint
    fl = g.add(g.noise(obj, 4.5, 5, 0.72), g.mul(mort, 0.05))
    pm = g.maprange(fl, 0.665 - peel * 0.25, 0.69 - peel * 0.25)
    bare = g.mix(mort, g.mix(per, K.col("#6a3324"), K.col(under)), K.col("#8d8676"))
    c = g.mix(pm, c, bare)
    # rain streaks
    st = g.maprange(g.noise(g.mapping(obj, scale=(13.0, 13.0, 0.5)), 1.0, 4, 0.6), 0.5, 0.78, smooth=True)
    c = g.mix(g.mul(st, streaks * 0.55), c, (0.06, 0.055, 0.045, 1))
    r = g.mixf(pm, g.add(0.5, g.mul(st, 0.25)), 0.93)
    h = g.add(g.mul(g.inv(mort), 1.0), g.add(g.mul(g.noise(obj, 70.0, 3, 0.6), 0.2), g.mul(pm, -0.5)))
    if rust is not None:
        rz = g.math("POWER", g.maprange(oz, rust[0], rust[1]), 1.6)
        rn = g.noise(g.mapping(obj, scale=(12.0, 12.0, 0.35)), 1.0, 4, 0.65)
        rm = g.math("MULTIPLY", g.maprange(g.add(rn, g.mul(rz, 0.16)), 0.68, 0.77, smooth=True), g.mul(rz, 2.5),
                    clamp=True)
        rc = g.mix(g.noise(obj, 30.0, 3, 0.6), K.col("#4a2410"), K.col("#b5661f"))
        c = g.mix(g.mul(rm, 0.9), c, rc)
        r = g.mixf(rm, r, 0.9)
    if damp is not None:
        dz = g.add(oz, g.mul(g.sub(g.noise(obj, 2.5, 4, 0.6), 0.5), 0.8))
        dm = g.inv(g.maprange(dz, damp[0], damp[1], smooth=True))
        alg = g.mix(g.noise(obj, 9.0, 4, 0.7), K.col("#2e3524"), K.col("#55603a"))
        c = g.mix(g.mul(dm, 0.5), c, alg)
        c = g.mix(g.mul(dm, 0.3), c, g.mix(1.0, c, (0.4, 0.42, 0.4, 1), "MULTIPLY"))
    occ = g.inv(g.ao(0.18))
    dmask = g.math("MULTIPLY", g.maprange(occ, 0.12, 0.7, smooth=True), 0.75, clamp=True)
    c = g.mix(dmask, c, (0.015, 0.012, 0.01, 1))
    return g.out(color=c, rough=g.math("MINIMUM", g.add(r, g.mul(dmask, 0.1)), 1.0), metal=0.0,
                 normal=g.bump(h, 0.45, 0.006))



def kiln_bricks(color="#9a5236", color2="#6a3324", *, mortar="#a09886", radius=0.9, size=(0.2175, 0.07),
                mouth_z=1.7, neck_z=1.9):
    """Brickwork of the kiln's dome (about the model's Z axis): hard-fired bricks, some burnt
    dark, soot fanning up from the furnace mouth (at the front, +Y) and around the neck."""
    g = K.G(K._name("kilnbrick"))
    v = g.cyl_coords(radius)
    obj = g.objpos()
    ox, oy, oz = g.xyz(obj)
    bn = g.brick(v, size[0], size[1], 0.012)
    per, mort = bn.outputs["Color"], bn.outputs["Fac"]
    base = g.mix(per, K.col(color2), K.col(color))
    base = g.mix(g.maprange(per, 0.82, 0.9), base, K.col("#3f2424"))            # over-fired headers
    base = g.mix(g.maprange(per, 0.08, 0.02), base, K.col("#b87a4e"))           # a few pale ones
    n = g.noise(obj, 14.0, 4, 0.6)
    base = g.mix(1.0, base, g.maprange(n, 0.2, 0.8, 0.78, 1.12), "MULTIPLY")
    c = g.mix(mort, base, K.col(mortar))
    r = g.mixf(mort, g.maprange(per, 0, 1, 0.76, 0.92), 0.97)
    h = g.add(g.mul(g.inv(mort), 1.0), g.mul(g.noise(obj, 90.0, 3, 0.6), 0.25))
    # soot: a fan above the mouth, a collar under the neck, and odd smudges
    wob = g.mul(g.sub(g.noise(obj, 2.6, 4, 0.65), 0.5), 0.7)
    dx = g.math("DIVIDE", ox, 0.62)
    dz = g.math("DIVIDE", g.sub(oz, mouth_z), 0.75)
    d = g.add(g.math("SQRT", g.add(g.mul(dx, dx), g.mul(dz, dz))), wob)
    fan = g.mul(g.inv(g.maprange(d, 0.3, 1.15, smooth=True)), g.maprange(oy, 0.0, 0.45))
    neck = g.mul(g.maprange(g.add(oz, wob), neck_z - 0.15, neck_z + 0.45, smooth=True), 0.85)
    smudge = g.mul(g.maprange(g.noise(obj, 1.5, 4, 0.6), 0.5, 0.78, smooth=True), 0.4)
    sm = g.math("MAXIMUM", g.math("MAXIMUM", g.mul(fan, 0.95), neck), smudge)
    c = g.mix(sm, c, (0.018, 0.016, 0.015, 1))
    r = g.mixf(sm, r, 0.98)
    # damp foot
    dzz = g.add(oz, g.mul(g.sub(g.noise(obj, 3.0, 4, 0.6), 0.5), 0.4))
    dm = g.mul(g.inv(g.maprange(dzz, 0.3, 0.75, smooth=True)), 0.4)
    c = g.mix(g.mul(dm, 0.5), c, g.mix(1.0, c, (0.35, 0.37, 0.36, 1), "MULTIPLY"))
    occ = g.inv(g.ao(0.15))
    dmask = g.math("MULTIPLY", g.maprange(occ, 0.12, 0.7, smooth=True), 0.7, clamp=True)
    c = g.mix(dmask, c, (0.012, 0.01, 0.008, 1))
    return g.out(color=c, rough=r, metal=0.0, normal=g.bump(h, 0.7, 0.006))


def engraved_brass(width, n=60, color="#b8873c"):
    """Brass of an instrument ring (a band lathed with exact=True: lpos.x runs across the
    band, lpos.y / z around it): a graduated scale of fine and long ticks between two
    scribed lines, dark in the cuts."""
    g = K.G(K._name("engraved"))
    x, y, z = g.xyz(g.lpos())
    obj = g.objpos()
    ang = g.add(g.math("ARCTAN2", z, y), math.pi)
    u = g.math("FRACT", g.mul(ang, n / (2 * math.pi)))
    fine = g.inv(g.maprange(g.math("ABSOLUTE", g.sub(u, 0.5)), 0.05, 0.11))
    u5 = g.math("FRACT", g.mul(ang, n / 5 / (2 * math.pi)))
    major = g.inv(g.maprange(g.math("ABSOLUTE", g.sub(u5, 0.5)), 0.014, 0.028))
    ax = g.math("ABSOLUTE", x)
    hw = width / 2
    line = g.inv(g.maprange(g.math("ABSOLUTE", g.sub(ax, hw * 0.72)), 0.002, 0.005))
    eng = g.math("MAXIMUM", g.math("MAXIMUM", g.mul(fine, g.maprange(x, 0.0, 0.004)),
                                   g.mul(major, g.inv(g.maprange(ax, hw * 0.66, hw * 0.72)))), line)
    base = g.mix(g.maprange(g.noise(obj, 5.0, 5, 0.6), 0.32, 0.68, smooth=True), K.col(color),
                 K.scale_col(color, 0.62))
    base = g.mix(1.0, base, g.maprange(g.noise(obj, 16.0, 4, 0.6), 0.25, 0.75, 0.86, 1.08), "MULTIPLY")
    c = g.mix(g.mul(eng, 0.88), base, K.col("#1c160c"))
    occ = g.inv(g.ao(0.03))
    dmask = g.math("MULTIPLY", g.maprange(occ, 0.12, 0.7, smooth=True), 0.8, clamp=True)
    c = g.mix(dmask, c, K.col("#2a2416"))
    r = g.add(g.add(0.3, g.mul(g.sub(g.noise(obj, 20.0, 3, 0.6), 0.5), 0.3)), g.mul(eng, 0.45))
    h = g.add(g.mul(eng, -1.0), g.mul(g.noise(obj, 80.0, 3, 0.6), 0.1))
    return g.out(color=c, rough=g.math("MINIMUM", r, 1.0), metal=g.inv(g.mul(eng, 0.6)),
                 normal=g.bump(h, 0.5, 0.002))


def prof_r(prof, z):
    """Radius of a lathe profile [(r, z), ...] (z rising) at height z."""
    for (r0, z0), (r1, z1) in zip(prof, prof[1:]):
        if z0 <= z <= z1 and z1 > z0:
            return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
    return prof[-1][0] if z > prof[-1][1] else prof[0][0]

# --------------------------------------------------------------------------
# beacon
# --------------------------------------------------------------------------


def build_beacon():
    """Tier 6: a tar-fire brazier on a stone plinth at the end of the pier, 2.8 m.
    glow = the fire (ember bed and flames)."""
    M = K.Model("beacon", tex=1024, bevel=0.006, ground=0.0, ao_dist=0.45)
    M.mat("stone", K.stone("#7f786c", damp=0.5, moss=0.3))
    M.mat("iron", K.iron(rust=0.55))
    M.mat("scorched", K.iron("#2a2523", rust=0.75, rough=0.7, rust_color="#7a3f22"))
    M.mat("char", K.surface("#191613", color2="#3d2b20", mottle=0.8, mottle_scale=6.0, tone=0.25, grain=0.5,
                            cracks=0.9, crack_scale=16.0, rough=0.95, bump=0.9, dirt=0.3))
    M.mat("coal", K.surface("#141312", color2="#2b2826", mottle=0.7, mottle_scale=20.0, tone=0.3, rough=0.6,
                            rough_var=0.3, bump=0.8, bump_scale=25.0, dirt=0.3))
    M.mat("wood", K.wood("#6f4c31", tone=0.25))
    M.mat("tar", K.surface("#0b0a0a", color2="#1a1612", rough=0.22, rough_var=0.1, bump=0.2, bump_scale=18.0,
                           dirt=0.2))
    M.mat("ember", K.ember_mat())
    M.mat("sooty", K.stone("#6a645a", color2="#2b2826", damp=0.0, moss=0.12, speckle=0.6))
    b = M.body
    rnd = M.rnd

    # ---- plinth: three stepped courses of blocks and a cap of four flags ----
    for row in range(3):
        z0 = row * 0.22
        w = 1.1 - row * 0.1
        hw = w / 2
        kw = dict(mat="stone", course=(0.22, 0.22), length=(0.3, 0.52), depth=0.24, proud=0.012, bevel=0.014,
                  jitter=0.005)
        b.masonry((hw, hw, z0), (-1, 0, 0), (0, 0, 1), w, 0.22, **kw)
        b.masonry((hw, -hw, z0), (0, 1, 0), (0, 0, 1), w, 0.22, **kw)
        b.masonry((-hw, -hw, z0), (1, 0, 0), (0, 0, 1), w, 0.22, **kw)
        b.masonry((-hw, hw, z0), (0, -1, 0), (0, 0, 1), w, 0.22, **kw)
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.boxz((0.425, 0.425, 0.062), (sx * 0.2145, sy * 0.2145, 0.658), mat="sooty", bevel=0.014, jitter=0.004,
                   open_faces="-z")

    # ---- tripod: forged square bars on bolted feet, a riveted brace ring ----
    top = 1.75
    for k in range(3):
        a = k * 2 * math.pi / 3 + math.pi / 2
        c, s = math.cos(a), math.sin(a)
        foot = Vector((0.34 * c, 0.34 * s, 0.72))
        head = Vector((0.2 * c, 0.2 * s, top + 0.02))
        bar(b, foot, head, 0.064, 0.052, (c, s, 0), mat="iron", bevel=0.008)
        # a curved stay from the leg out to the basket's middle hoop
        pts = []
        for i in range(9):
            u = i / 8
            rr = (1 - u) ** 2 * 0.245 + 2 * u * (1 - u) * 0.37 + u * u * 0.352
            zz = (1 - u) ** 2 * 1.36 + 2 * u * (1 - u) * 1.52 + u * u * 1.895
            pts.append((rr * c, rr * s, zz))
        b.tube(pts, 0.014, mat="iron", segs=6)
        rivet(b, (0.262 * c, 0.262 * s, 1.37), (c, s, -0.3), r=0.015)
        # foot plate with two bolts, and a short splayed toe
        b.box((0.2, 0.13, 0.024), mat="iron", matrix=frame(foot + Vector((c * 0.02, s * 0.02, 0.011)), (c, s, 0),
                                                           (-s, c, 0), (0, 0, 1)), bevel=0.005)
        for d in (-0.035, 0.07):
            rivet(b, foot + Vector((c * d, s * d, 0.022)) + Vector((c * 0.02, s * 0.02, 0)), (0, 0, 1), r=0.014)
        # collar where the leg passes the brace ring
        t = (1.2 - 0.72) / (top + 0.02 - 0.72)
        q = foot.lerp(head, t)
        rivet(b, q + Vector((c, s, 0)) * 0.027, (c, s, 0.1), r=0.018)
    hoop(b, 0.25, 0.055, 0.016, loc=(0, 0, 1.2), mat="iron", segs=28)
    # a second, lighter ring low down and a hook with a chain for the tar pail
    hoop(b, 0.296, 0.04, 0.014, loc=(0, 0, 0.98), mat="iron", segs=28)

    # ---- basket: bottom plate, three hoops, eight straps with spiked tips ----
    b.cyl(0.205, 0.035, loc=(0, 0, top), mat="scorched", segs=24, bevel=0.006)
    b.cyl(0.07, 0.05, loc=(0, 0, top - 0.04), mat="iron", segs=12, bevel=0.008)
    rings = [(0.2, top), (0.34, top + 0.17), (0.46, top + 0.36)]
    slope = (0.14 / 0.17, 0.12 / 0.19)
    for (r, z), w in zip(rings, (0.07, 0.06, 0.07)):
        hoop(b, r + 0.016, w, 0.02, loc=(0, 0, z), mat="scorched", segs=32,
             r2=r + 0.016 + w * (slope[0] if z < top + 0.1 else slope[1]) * 0.5)
    for k in range(8):
        a = k * math.pi / 4 + math.pi / 8
        c, s = math.cos(a), math.sin(a)

        def at(r, z):
            return Vector((r * c, r * s, z))

        n0 = Vector((c * 0.17, s * 0.17, -0.14)).normalized()
        n1 = Vector((c * 0.19, s * 0.19, -0.12)).normalized()
        bar(b, at(0.2, top - 0.02), at(0.34, top + 0.17), 0.05, 0.014, n0, mat="scorched", bevel=0.003)
        bar(b, at(0.34, top + 0.17), at(0.475, top + 0.40), 0.05, 0.014, n1, mat="scorched", bevel=0.003)
        # spike: the strap drawn out to a point, curling outward
        b.tube([at(0.475, top + 0.40), at(0.498, top + 0.445), at(0.525, top + 0.47), at(0.545, top + 0.465)],
               [0.016, 0.013, 0.009, 0.003], mat="scorched", segs=6)
        for r, z in rings:
            rivet(b, at(r + 0.026, z), (c, s, 0.0), r=0.016, mat="scorched")

    # ---- the fuel: charred logs leaning together over a heap of coals ----
    b.blob(0.25, loc=(0, 0, top + 0.1), mat="coal", subdiv=2, scale=(1, 1, 0.42), noise=0.3, noise_scale=2.5,
           ridged=0.25)
    for k in range(5):
        a = k * 2 * math.pi / 5 + 0.3
        c, s = math.cos(a), math.sin(a)
        p0 = Vector((0.27 * c, 0.27 * s, top + 0.1))
        p1 = Vector((-0.13 * c + 0.04 * s, -0.13 * s - 0.04 * c, top + 0.5))
        b.limb(p0, p1, 0.058, 0.046, mat="char", segs=9)
    for a, z, ln in ((0.9, top + 0.07, 0.36), (2.6, top + 0.1, 0.3), (4.4, top + 0.08, 0.34)):
        c, s = math.cos(a), math.sin(a)
        mid = Vector((0.1 * c, 0.1 * s, z))
        b.limb(mid - Vector((-s, c, 0.08)) * ln / 2, mid + Vector((-s, c, 0.08)) * ln / 2, 0.045, 0.04, mat="char",
               segs=8)

    # spare logs stacked on the cap behind the tripod
    for x, z, r, ln, yy in ((-0.02, 0.72 + 0.05, 0.05, 0.42, -0.36), (0.0, 0.72 + 0.047, 0.047, 0.4, -0.262),
                            (0.01, 0.72 + 0.132, 0.045, 0.38, -0.312)):
        b.limb((x - ln / 2, yy, z), (x + ln / 2, yy + rnd.uniform(-0.02, 0.02), z), r, r * 0.92, mat="wood", segs=9)

    # ---- story: a pail of tar with its brush, a poker hung on the brace ring ----
    bx, by = 0.275, 0.285
    b.lathe([(0.062, 0.0), (0.08, 0.15), (0.086, 0.152), (0.086, 0.162), (0.074, 0.162), (0.06, 0.03)],
            loc=(bx, by, 0.72), mat="iron", segs=14, cap_top=False)
    b.lathe([(0.071, 0.0), (0.0, 0.004)], loc=(bx, by, 0.72 + 0.125), mat="tar", segs=14, cap_bottom=False)
    hoop(b, 0.074, 0.016, 0.006, loc=(bx, by, 0.72 + 0.06), mat="iron", segs=14)
    pts = [(bx + 0.085 * math.cos(t), by + 0.012, 0.72 + 0.15 + 0.1 * math.sin(t)) for t in
           [math.pi * i / 8 for i in range(9)]]
    b.tube(pts, 0.005, mat="iron", segs=5)
    b.limb((bx - 0.03, by - 0.02, 0.84), (bx + 0.12, by + 0.03, 1.12), 0.011, 0.009, mat="wood", segs=6)
    b.blob(0.03, loc=(bx - 0.035, by - 0.022, 0.845), mat="tar", subdiv=1, scale=(1, 1, 1.4), noise=0.2)
    # poker: hooked over the brace ring, its tip on the cap
    pa = math.radians(152)
    pc, ps = math.cos(pa), math.sin(pa)
    hook = Vector((0.262 * pc, 0.262 * ps, 1.235))
    tip = Vector((0.37 * pc, 0.37 * ps, 0.735))
    b.tube([hook + Vector((-pc * 0.035, -ps * 0.035, -0.04)), hook + Vector((-pc * 0.03, -ps * 0.03, 0.0)),
            hook + Vector((-pc * 0.01, -ps * 0.01, 0.022)), hook + Vector((pc * 0.012, ps * 0.012, 0.005)),
            hook.lerp(tip, 0.12), tip], 0.009, mat="iron", segs=6)
    b.tube([tip, tip + Vector((pc * 0.03, ps * 0.03, 0.004)), tip + Vector((pc * 0.045, ps * 0.045, 0.03))], 0.008,
           mat="iron", segs=6)

    # ---- the fire ----
    g = M.glow_part("glow", color="#ff8030", strength=6.0, base="#ffd9a0")
    g.blob(0.3, loc=(0, 0, top + 0.28), mat="ember", subdiv=2, scale=(1, 1, 0.45), noise=0.28, noise_scale=2.2,
           ridged=0.2)
    for k in range(7):
        a = k * 2 * math.pi / 7 + 0.5
        rr = 0.27 + 0.05 * rnd.random()
        g.blob(0.06 + 0.02 * rnd.random(), loc=(rr * math.cos(a), rr * math.sin(a), top + 0.2 + 0.06 * rnd.random()),
               mat="ember", subdiv=1, noise=0.3)
    flames = [((0.0, 0.0, top + 0.3), 0.75, 0.2, (0.05, 0.0)),
              ((0.17, 0.08, top + 0.28), 0.52, 0.125, (0.09, 0.03)),
              ((-0.15, -0.1, top + 0.28), 0.57, 0.13, (-0.07, 0.03)),
              ((-0.05, 0.19, top + 0.28), 0.44, 0.105, (0.0, 0.07)),
              ((0.07, -0.2, top + 0.27), 0.4, 0.095, (0.04, -0.07)),
              ((-0.24, 0.07, top + 0.26), 0.31, 0.08, (-0.08, 0.0)),
              ((0.25, -0.07, top + 0.26), 0.27, 0.07, (0.08, -0.02))]
    for i, (loc, h, r, lean) in enumerate(flames):
        key = M.mat(f"flame{i}", K.flame_mat(h, r))
        g.flame(loc, h, r, mat=key, lean=lean, segs=12 if i else 16)
    M.glow_preview = {"*": "#ff7a2a"}
    return M

# --------------------------------------------------------------------------
# lighthouse
# --------------------------------------------------------------------------

LH_R0, LH_R1, LH_Z0, LH_Z1 = 1.05, 0.66, 0.6, 7.0


def lh_r(z):
    """The tower's radius at height z."""
    return LH_R0 + (LH_R1 - LH_R0) * (z - LH_Z0) / (LH_Z1 - LH_Z0)


def lh_window(M, b, z, w=0.3, h=0.46):
    """A small window on the tower's front: dark glass in a stone surround, shutters folded
    back against the curved wall. z is the bottom of the glass."""
    t = math.atan2(LH_R0 - LH_R1, LH_Z1 - LH_Z0)
    R = lh_r(z)
    Wm = frame((0, R, z), (1, 0, 0), (0, math.cos(t), math.sin(t)), (0, -math.sin(t), math.cos(t)))

    def bx(size, loc, mat, rz=0.0, **kw):
        return b.box(size, mat=mat, matrix=Wm @ Matrix.Translation(loc) @ Matrix.Rotation(math.radians(rz), 4, "Z"),
                     **kw)

    bx((w, 0.03, h), (0, -0.005, h / 2), "pane", bevel=0, grain="x")
    bx((0.022, 0.02, h), (0, 0.016, h / 2), "sash", bevel=0.004)
    bx((w, 0.02, 0.022), (0, 0.016, h * 0.56), "sash", bevel=0.004)
    for sx in (-1, 1):
        bx((0.02, 0.02, h), (sx * (w / 2 - 0.01), 0.016, h / 2), "sash", bevel=0.004)
        bx((0.075, 0.15, h + 0.01), (sx * (w / 2 + 0.0375), 0.005, h / 2), "stone", bevel=0.012, jitter=0.003)
    bx((w, 0.02, 0.02), (0, 0.016, 0.01), "sash", bevel=0.004)
    bx((w + 0.3, 0.2, 0.07), (0, 0.04, -0.035), "stone", bevel=0.014, jitter=0.003)
    bx((w + 0.22, 0.16, 0.1), (0, 0.012, h + 0.05), "stone", bevel=0.014, jitter=0.003)
    bx((0.1, 0.18, 0.14), (0, 0.015, h + 0.06), "stone", bevel=0.014)
    # shutters
    sw = 0.165
    for sx in (-1, 1):
        xc = sx * (w / 2 + 0.075 + sw / 2 + 0.012)
        ys = math.sqrt(R * R - xc * xc) - R
        ang = -sx * math.degrees(math.asin(abs(xc) / R))
        for k in range(3):
            dx = (k - 1) * sw / 3
            ca, sa = math.cos(math.radians(ang)), math.sin(math.radians(ang))
            bx((sw / 3 - 0.005, 0.02, h + 0.04), (xc + dx * ca, ys + 0.02 + dx * sa, h / 2), "door", rz=ang,
               bevel=0.004, grain="z")
        for zz in (h * 0.2, h * 0.8):
            bx((sw - 0.02, 0.014, 0.04), (xc, ys + 0.036, zz), "door", rz=ang, bevel=0.004)
            bx((0.07, 0.01, 0.02), (xc - sx * (sw / 2 - 0.02), ys + 0.046, zz), "iron", rz=ang, bevel=0.003)


def build_lighthouse():
    """Tier 7: a striped lighthouse on its rock, 9.15 m. glow = the lantern room's glass drum
    (the beam's light sits at its centre, z 7.73)."""
    M = K.Model("lighthouse", tex=1024, bevel=0.01, ground=0.0, ao_dist=0.8)
    M.mat("white", painted_masonry("#e4decd", peel=0.22, rust=(4.9, 6.7), damp=(0.5, 1.7)))
    M.mat("red", painted_masonry("#a2372b", under="#7d4634", rust=(4.9, 6.7), streaks=0.6))
    M.mat("stone", K.stone("#7c766c", damp=0.6, moss=0.3))
    M.mat("iron", K.iron(rust=0.55))
    M.mat("blackiron", K.iron("#1d1f23", rust=0.3, rough=0.45))
    M.mat("brass", K.brass())
    M.mat("copper", K.surface("#5f7f6c", color2="#8a4a30", mottle=0.7, mottle_scale=3.0, tone=0.05, rough=0.55,
                              metal=0.6, dirt=0.5, bump=0.2))
    M.mat("roof", K.surface("#9c3327", color2="#7a251d", mottle=0.6, mottle_scale=3.0, tone=0.04, wear=0.35,
                            wear_color="#4f6f60", wear_scale=6.0, rust=0.3, rough=0.5, rough_var=0.15, metal=0.0,
                            dirt=0.6, bump=0.2, coords="object"))
    M.mat("door", K.painted_wood("#2f5f5a", chips=0.45, under="#5a4630"))
    M.mat("sash", K.painted_wood("#e6dcc6", chips=0.3))
    M.mat("timber", K.wood("#4c3424", tone=0.25))
    M.mat("pane", K.surface("#0b1017", color2="#1b2633", mottle=0.8, mottle_scale=6.0, tone=0.0, rough=0.12,
                            rough_var=0.05, dirt=0.5, bump=0.03))
    M.mat("lens", K.lamp_glass(bands=0.35, band_scale=60.0))
    M.mat("rope", K.rope_mat())
    M.mat("lead", K.surface("#5c6066", color2="#3e4248", rough=0.55, metal=0.7, dirt=0.5, bump=0.15))
    b = M.body
    FRONT = math.pi / 2

    # ---- stone base: two courses and a cap course, open at the front for the steps ----
    gap = (FRONT, math.asin(0.5 / 1.32))
    ring_course(b, 1.35, 0.32, 0.0, 0.27, 14, phase=0.0, gap=gap, bevel=0.018)
    ring_course(b, 1.345, 0.32, 0.27, 0.24, 14, phase=0.5, gap=gap, bevel=0.018)
    ring_course(b, 1.355, 0.3, 0.505, 0.115, 18, phase=0.25, gap=gap, bevel=0.03, proud=0.004)
    b.lathe([(1.12, 0.56), (1.1, 0.612), (0.9, 0.612)], mat="stone", segs=36, cap_bottom=False, cap_top=False)
    # steps: two treads and a landing before the door
    for y1, ztop in ((1.46, 0.21), (1.31, 0.415), (1.16, 0.62)):
        b.box((1.06, y1 - 0.88, ztop), (0, (y1 + 0.88) / 2, ztop / 2), mat="stone", bevel=0.016, jitter=0.004,
              open_faces="-z -y", grain="x")
    # handrails
    for sx in (-1, 1):
        x = sx * 0.545
        b.tube([(x, 1.42, 0.0), (x, 1.42, 0.92), (x, 1.4, 1.0), (x, 1.34, 1.08), (x, 1.14, 1.37), (x, 1.08, 1.43),
                (x, 1.0, 1.45), (x, 0.84, 1.45)], 0.016, mat="iron", segs=6)
        b.limb((x, 1.15, 0.6), (x, 1.15, 1.36), 0.014, mat="iron", segs=6)
        b.sphere(0.028, loc=(x, 1.42, 0.94), mat="iron", segs=8, rings=5)

    # ---- the tower: six painted bands ----
    bands = 6
    for i in range(bands):
        za = LH_Z0 + (LH_Z1 - LH_Z0) * i / bands
        zb = LH_Z0 + (LH_Z1 - LH_Z0) * (i + 1) / bands
        b.lathe([(lh_r(za), za), (lh_r(zb), zb)], mat="white" if i % 2 == 0 else "red", segs=40, cap_bottom=False,
                cap_top=False)
    # plinth moulding at its foot
    b.lathe([(1.05, 0.6), (1.1, 0.612), (1.1, 0.68), (1.075, 0.72), (1.04, 0.74)], mat="stone", segs=40,
            cap_bottom=False, cap_top=False, arc=320.0, rot=(0, 0, 110))      # open behind the door
    # iron anchor plates of the floor beams
    for z, n, ph in ((2.55, 6, 0.25), (4.55, 6, 0.75)):
        for k in range(n):
            a = 2 * math.pi * (k + ph) / n
            if abs(a - FRONT) < 0.5:
                continue
            c, s = math.cos(a), math.sin(a)
            r = lh_r(z) + 0.006
            am = frame((r * c, r * s, z), (-s, c, 0), (-c, -s, 0), (0, 0, 1))
            for rz in (35, -35):
                b.box((0.04, 0.02, 0.34), mat="iron", matrix=am @ Matrix.Rotation(math.radians(rz), 4, "Y"),
                      bevel=0.005)
            rivet(b, ((r + 0.012) * c, (r + 0.012) * s, z), (c, s, 0), r=0.022)

    # ---- door: stone surround with an arch, plank leaf, gabled hood ----
    dy = 1.02
    for sx in (-1, 1):
        for k in range(3):
            b.box((0.17 + 0.03 * (k % 2), 0.3, 0.27), (sx * (0.385 + 0.015 * (k % 2)), dy, 0.62 + 0.14 + k * 0.277),
                  mat="stone", bevel=0.016, jitter=0.004, grain="z")
    spring = 1.45
    nv = 7
    for i in range(nv):
        am = math.pi * (i + 0.5) / nv
        key = (i == nv // 2)
        rr = 0.3 + (0.11 if key else 0.085)
        b.box((0.22 if key else 0.17, 0.33 if key else 0.3, math.pi * 0.385 / nv - 0.008),
              loc=(rr * math.cos(am), dy + (0.01 if key else 0.0), spring + rr * math.sin(am)),
              rot=(0, -math.degrees(am), 0), mat="stone", bevel=0.014, jitter=0.003, grain="z")
    ly = 1.06
    for k in range(5):
        x = -0.24 + 0.12 * k
        ztop = spring + math.sqrt(max(0.0, 0.335 ** 2 - x * x))
        b.box((0.114, 0.04, ztop - 0.62), (x, ly, (ztop + 0.62) / 2), mat="door", bevel=0.005, grain="z")
    for zz in (0.86, 1.34):
        b.box((0.44, 0.012, 0.05), (0.07, ly + 0.026, zz), mat="iron", bevel=0.004)
        b.cyl(0.018, 0.08, loc=(0.292, ly + 0.03, zz), mat="iron", segs=8, bevel=0.003)
        for k in range(3):
            rivet(b, (0.2 - k * 0.15, ly + 0.032, zz), (0, 1, 0), r=0.011)
    b.box((0.055, 0.01, 0.15), (-0.21, ly + 0.025, 1.1), mat="iron", bevel=0.004)
    b.torus(0.04, 0.008, loc=(-0.21, ly + 0.04, 1.08), rot=(80, 0, 0), mat="iron", segs=14, tube=6)
    # hood: two lead-covered slopes on timber brackets
    hy0, hy1 = 0.86, 1.29
    b.slab((-0.5, 1.8), (0.0, 2.07), hy0, hy1, 0.04, mat="lead")
    b.slab((0.0, 2.07), (0.5, 1.8), hy0, hy1, 0.04, mat="lead")
    b.limb((0, hy0, 2.105), (0, hy1 + 0.01, 2.105), 0.028, mat="lead", segs=8)
    for sx in (-1, 1):
        b.box((0.06, hy1 - hy0 - 0.03, 0.07), (sx * 0.42, (hy0 + hy1) / 2 - 0.01, 1.795), mat="timber", bevel=0.008)
        b.limb((sx * 0.42, 1.16, 1.56), (sx * 0.42, 1.25, 1.77), 0.024, mat="timber", segs=6)
        # barge board on the front edge
        a, c = Vector((sx * 0.5, hy1 - 0.012, 1.775)), Vector((0.0, hy1 - 0.012, 2.045))
        bar(b, a, c, 0.09, 0.024, (0, 1, 0), mat="sash", bevel=0.005)

    # ---- windows ----
    lh_window(M, b, 3.4)
    lh_window(M, b, 5.2)

    # ---- brass plaque and a fog bell by the door ----
    pa = math.radians(53)
    R = lh_r(1.32)
    c, s = math.cos(pa), math.sin(pa)
    pm = frame((R * c, R * s, 1.32), (-s, c, 0), (-c, -s, 0), (0, 0, 1))
    b.box((0.25, 0.03, 0.18), mat="blackiron", matrix=pm @ Matrix.Translation((0, 0.0, 0)), bevel=0.006)
    b.box((0.21, 0.03, 0.14), mat="brass", matrix=pm @ Matrix.Translation((0, -0.012, 0)), bevel=0.006)
    for k in range(3):
        b.box((0.15 - 0.03 * (k == 2), 0.01, 0.012), mat="blackiron", matrix=pm @ Matrix.Translation(
            (0, -0.026, 0.035 - k * 0.035)), bevel=0.002)
    for sx in (-1, 1):
        for sz in (-1, 1):
            rivet(b, pm @ Vector((sx * 0.11, -0.016, sz * 0.075)), (c, s, 0), r=0.009, mat="brass")
    ba = math.radians(127)
    R = lh_r(1.62)
    c, s = math.cos(ba), math.sin(ba)

    def rad(r, z):
        return Vector((r * c, r * s, z))

    bar(b, rad(R - 0.02, 1.64), rad(R + 0.26, 1.64), 0.03, 0.022, (0, 0, 1), mat="iron", bevel=0.004)
    b.tube([rad(R - 0.01, 1.42), rad(R + 0.05, 1.45), rad(R + 0.15, 1.55), rad(R + 0.2, 1.63)], 0.011, mat="iron",
           segs=6)
    b.box((0.03, 0.09, 0.3), mat="iron", matrix=frame(rad(R + 0.004, 1.53), (c, s, 0), (-s, c, 0), (0, 0, 1)),
          bevel=0.004)
    hang = rad(R + 0.19, 1.63)
    b.torus(0.018, 0.005, loc=hang - Vector((0, 0, 0.022)), rot=(90, 0, math.degrees(ba)), mat="iron", segs=8, tube=5)
    b.lathe([(0.082, -0.15), (0.086, -0.14), (0.07, -0.115), (0.056, -0.07), (0.05, -0.04), (0.036, -0.012),
             (0.0, 0.0)], loc=hang - Vector((0, 0, 0.04)), mat="brass", segs=16)
    b.rope([hang - Vector((0, 0, 0.18)), hang - Vector((0.004, 0, 0.3)), hang - Vector((0, 0.004, 0.44))], r=0.007,
           mat="rope", segs=6)
    b.sphere(0.014, loc=hang - Vector((0, 0.004, 0.45)), mat="rope", segs=6, rings=4)

    # ---- gallery: corbelled cornice, iron brackets, stone deck, railing ----
    b.lathe([(lh_r(6.56), 6.56), (0.715, 6.57), (0.725, 6.64), (0.76, 6.68), (0.77, 6.76), (0.815, 6.8),
             (0.825, 6.9), (0.86, 6.94), (0.86, 7.0)], mat="stone", segs=40, cap_bottom=False, cap_top=False)
    nb = 12
    for k in range(nb):
        a = 2 * math.pi * (k + 0.5) / nb
        f = b.extrude([(0.69, 6.3), (0.74, 6.3), (0.775, 6.52), (0.86, 6.76), (0.985, 6.93), (0.985, 7.0),
                       (0.69, 7.0)], -0.03, 0.03, mat="blackiron", plane="xz", bevel=0.006)
        transform(b, f, Matrix.Rotation(a, 4, "Z"))
        rivet(b, (0.745 * math.cos(a), 0.745 * math.sin(a), 6.36), (math.cos(a), math.sin(a), 0), r=0.014,
              mat="blackiron")
    b.lathe([(0.84, 6.995), (0.985, 6.995), (1.0, 7.01), (1.0, 7.13), (0.985, 7.16), (0.55, 7.16)], mat="stone",
            segs=48, cap_bottom=False, cap_top=False)
    npost = 16
    for k in range(npost):
        a = 2 * math.pi * k / npost
        c, s = math.cos(a), math.sin(a)
        b.limb((0.94 * c, 0.94 * s, 7.15), (0.94 * c, 0.94 * s, 7.63), 0.02, 0.017, mat="blackiron", segs=6)
        b.cyl(0.036, 0.022, loc=(0.94 * c, 0.94 * s, 7.17), mat="blackiron", segs=8, bevel=0.005)
        b.sphere(0.03, loc=(0.94 * c, 0.94 * s, 7.655), mat="blackiron", segs=8, rings=5)
    b.torus(0.94, 0.024, loc=(0, 0, 7.62), mat="blackiron", segs=48, tube=6)
    b.torus(0.94, 0.013, loc=(0, 0, 7.44), mat="blackiron", segs=48, tube=5)
    b.torus(0.94, 0.013, loc=(0, 0, 7.28), mat="blackiron", segs=48, tube=5)

    # ---- lantern room ----
    b.lathe([(0.6, 7.155), (0.6, 7.3), (0.625, 7.31), (0.625, 7.34), (0.49, 7.34)], mat="blackiron", segs=24,
            cap_bottom=False, cap_top=False, phase=0.5)
    ng = 12
    g = M.part("glow", glow="#fff0c8", glow_strength=6.0, base="#fff0c8")
    g.lathe([(0.5, 7.34), (0.5, 8.12)], mat="lens", segs=ng, phase=0.5, smooth=False, cap_bottom=False,
            cap_top=False)
    for k in range(ng):
        a = 2 * math.pi * (k + 0.5) / ng
        c, s = math.cos(a), math.sin(a)
        b.box((0.04, 0.05, 0.8), mat="blackiron", matrix=frame((0.512 * c, 0.512 * s, 7.73), (-s, c, 0), (-c, -s, 0),
                                                              (0, 0, 1)), bevel=0.006)
        for zz in (7.2, 7.27):
            rivet(b, (0.6 * c, 0.6 * s, zz), (c, s, 0), r=0.012, mat="blackiron")
    hoop(b, 0.512, 0.03, 0.03, loc=(0, 0, 7.73), mat="blackiron", segs=ng, smooth=False)
    # cupola: painted metal with ribs, a vent ball, lightning rod with compass arms
    b.lathe([(0.48, 8.1), (0.685, 8.1), (0.705, 8.125), (0.705, 8.17), (0.665, 8.2), (0.59, 8.36), (0.45, 8.5),
             (0.28, 8.6), (0.13, 8.655), (0.11, 8.7), (0.0, 8.7)], mat="roof", segs=36)
    b.torus(0.705, 0.016, loc=(0, 0, 8.148), mat="blackiron", segs=36, tube=5)
    prof = [(0.672, 8.2), (0.598, 8.36), (0.458, 8.5), (0.288, 8.6), (0.14, 8.66)]
    for k in range(ng):
        a = 2 * math.pi * (k + 0.5) / ng
        b.tube([(r * math.cos(a), r * math.sin(a), z + 0.004) for r, z in prof], 0.015, mat="roof", segs=5)
    b.lathe([(0.1, 8.69), (0.125, 8.7), (0.125, 8.72), (0.06, 8.74)], mat="blackiron", segs=16, cap_bottom=False,
            cap_top=False)
    b.sphere(0.1, loc=(0, 0, 8.79), mat="brass", segs=16, rings=10)
    b.limb((0, 0, 8.85), (0, 0, 9.15), 0.016, 0.004, mat="blackiron", segs=6)
    for a in (0.0, math.pi / 2):
        c, s = math.cos(a + 0.4), math.sin(a + 0.4)
        b.limb((-0.15 * c, -0.15 * s, 8.98), (0.15 * c, 0.15 * s, 8.98), 0.007, mat="blackiron", segs=5)
        for sg in (-1, 1):
            b.sphere(0.016, loc=(sg * 0.15 * c, sg * 0.15 * s, 8.98), mat="brass", segs=6, rings=4)

    # ---- lightning conductor: a copper strap from the rod to the ground ----
    ca = math.radians(18)
    c, s = math.cos(ca), math.sin(ca)
    pts = [(0.02, 8.9), (0.11, 8.72), (0.14, 8.675), (0.288, 8.615), (0.458, 8.515), (0.598, 8.375), (0.675, 8.21),
           (0.72, 8.17), (0.725, 8.1), (0.66, 7.98), (0.64, 7.36), (0.62, 7.3), (0.615, 7.19), (0.65, 7.172),
           (0.98, 7.172), (1.012, 7.15), (1.012, 7.0), (0.96, 6.9), (0.8, 6.62), (lh_r(6.4) + 0.02, 6.4)]
    pts += [(lh_r(z) + 0.016, z) for z in (5.5, 4.5, 3.5, 2.5, 1.5, 0.78)]
    pts += [(1.12, 0.74), (1.12, 0.635), (1.3, 0.63), (1.365, 0.6), (1.37, 0.4), (1.375, 0.0)]
    b.tube([(r * c, r * s, z) for r, z in pts], 0.011, mat="copper", segs=5)
    for z in (6.0, 5.0, 4.0, 3.0, 2.0, 1.1):
        r = lh_r(z) + 0.012
        b.box((0.06, 0.035, 0.03), mat="iron", matrix=frame((r * c, r * s, z), (-s, c, 0), (-c, -s, 0), (0, 0, 1)),
              bevel=0.004)

    M.view = (0.5, 1.0, 0.3)
    M.glow_preview = {"*": "#fff0c8"}
    return M



# --------------------------------------------------------------------------
# star kiln
# --------------------------------------------------------------------------


def kiln_bellows(M, b, Bm):
    """A paddle bellows on a low trestle. Local frame: x from the nose toward the handle,
    z up, origin at the nose (the nozzle runs on toward -x)."""
    xs = [(0.0, 0.035), (0.05, 0.07), (0.13, 0.125), (0.24, 0.16), (0.35, 0.155), (0.43, 0.115), (0.49, 0.065),
          (0.52, 0.035)]
    outline = [(x, -w) for x, w in xs] + [(x, w) for x, w in reversed(xs)]         # counter-clockwise from above
    th = 0.024
    lift = Matrix.Translation((0, 0, 0.03)) @ Matrix.Rotation(math.radians(-17), 4, "Y")
    f = b.extrude(outline, -th / 2, th / 2, mat="wood", plane="xy", bevel=0.005, grain="x")
    transform(b, f, Bm)
    f = b.extrude(outline, -th / 2, th / 2, mat="wood", plane="xy", bevel=0.005, grain="x")
    transform(b, f, Bm @ lift)
    # leather: pleated between the boards' edges
    n = len(outline)
    zig = [-0.012, 0.02, -0.016, 0.02, -0.012]
    rows = []
    for k, off in enumerate(zig):
        t = k / (len(zig) - 1)
        row = []
        for i in range(n):
            a, c = Vector(outline[i - 1]), Vector(outline[(i + 1) % n])
            tg = (c - a).normalized()
            nr = Vector((tg.y, -tg.x))
            p2 = Vector(outline[i]) + nr * (off - 0.006)
            lo = Vector((p2.x, p2.y, th / 2))
            hi = lift @ Vector((p2.x, p2.y, -th / 2))
            row.append(Bm @ lo.lerp(hi, t))
        rows.append(row)
    pts = [p for row in rows for p in row]
    faces = []
    for k in range(len(zig) - 1):
        for i in range(n):
            j = (i + 1) % n
            faces.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
    b.poly(pts, faces, mat="leather", smooth=False, recalc=False)
    # handles, studs, nozzle
    b.limb(Bm @ Vector((0.5, 0, 0)), Bm @ Vector((0.66, 0, 0)), 0.02, 0.024, mat="wood", segs=8)
    b.limb(Bm @ lift @ Vector((0.5, 0, 0)), Bm @ lift @ Vector((0.66, 0, 0)), 0.02, 0.024, mat="wood", segs=8)
    up = (Bm @ lift).to_3x3() @ Vector((0, 0, 1))
    for i in range(1, n - 1):
        if i in (len(xs) - 1, len(xs)):
            continue
        a, c = Vector(outline[i - 1]), Vector(outline[(i + 1) % n])
        tg = (c - a).normalized()
        p2 = Vector(outline[i]) - Vector((tg.y, -tg.x)) * 0.02
        rivet(b, Bm @ lift @ Vector((p2.x, p2.y, th / 2)), up, r=0.009, mat="brass")
    b.cyl(0.03, 0.012, matrix=Bm @ lift @ Matrix.Translation((0.3, 0, th / 2 + 0.005)), mat="iron", segs=10,
          bevel=0.003)                                                             # the valve
    nose, tip = Bm @ Vector((0.03, 0, 0.012)), Bm @ Vector((-0.27, 0, 0.0))
    b.lathe([(0.05, 0.0), (0.05, 0.04), (0.036, 0.06), (0.024, 0.3)], matrix=K.axis_frame(nose, tip), mat="iron",
            segs=12)
    # trestle
    for x in (0.12, 0.4):
        top = Bm @ Vector((x, 0, -th / 2 - 0.02))
        zf = 0.32 - top.z
        b.box((0.05, 0.3, 0.04), mat="wood", matrix=Bm @ Matrix.Translation((x, 0, -th / 2 - 0.02)), bevel=0.006)
        for sy in (-1, 1):
            b.limb(Bm @ Vector((x, sy * 0.1, -th / 2 - 0.03)), Bm @ Vector((x, sy * 0.17, zf + 0.0)), 0.02, 0.022,
                   mat="wood", segs=6)
    b.limb(Bm @ Vector((0.12, 0, -0.16)), Bm @ Vector((0.4, 0, -0.16)), 0.014, mat="wood", segs=6)


def build_star_kiln():
    """Tier 8: the star kiln, a brick beehive kiln with a brass sky-cannon that fires new
    stars. glow (one part) = the furnace mouth and the disc in the cannon's muzzle."""
    M = K.Model("star_kiln", tex=1024, bevel=0.01, ground=0.0, ao_dist=0.7)
    M.mat("brick", kiln_bricks())
    M.mat("stone", K.stone("#7c766c", damp=0.5, moss=0.3))
    M.mat("paving", K.stone("#8a8478", color2="#4a4640", moss=0.2, damp=0.0, speckle=0.5))
    M.mat("ashlar", K.stone("#8f887a", color2="#3b3632", damp=0.0, moss=0.0, speckle=0.5, dirt=0.9))
    M.mat("iron", K.iron(rust=0.5))
    M.mat("sootiron", K.iron("#1f1d1c", rust=0.65, rough=0.7))
    M.mat("brass", K.brass())
    M.mat("ring1", engraved_brass(0.085, n=60), density=1.6)
    M.mat("ring2", engraved_brass(0.075, n=72), density=1.6)
    M.mat("wood", K.wood("#6f4c31", tone=0.25))
    M.mat("leather", K.surface("#5b3a27", color2="#33201a", mottle=0.7, mottle_scale=8.0, tone=0.1, wear=0.3,
                               wear_color="#8a6244", rough=0.62, bump=0.35, bump_scale=70.0, dirt=0.7))
    M.mat("coal", K.surface("#141312", color2="#2b2826", mottle=0.7, mottle_scale=20.0, tone=0.3, rough=0.55,
                            rough_var=0.3, bump=0.8, bump_scale=25.0, dirt=0.3))
    M.mat("dust", K.surface("#e9dcae", color2="#c9b77c", mottle=0.8, mottle_scale=25.0, speckle=0.5,
                            speckle_color="#fff6d8", speckle_scale=140.0, rough=0.5, dirt=0.4, bump=0.5,
                            bump_scale=120.0))
    M.mat("ember", K.ember_mat())
    b = M.body
    rnd = M.rnd
    g = M.glow_part("glow", color="#ffe0a8", strength=6.0, base="#ffd9a0")

    # ---- base: a course of big blocks under a flagged top ----
    hw, bh = 1.335, 0.26
    kw = dict(mat="stone", course=(bh, bh), length=(0.42, 0.72), depth=0.22, proud=0.012, bevel=0.018, jitter=0.005)
    b.masonry((hw, hw, 0.0), (-1, 0, 0), (0, 0, 1), 2 * hw, bh, **kw)
    b.masonry((hw, -hw, 0.0), (0, 1, 0), (0, 0, 1), 2 * hw, bh, **kw)
    b.masonry((-hw, -hw, 0.0), (1, 0, 0), (0, 0, 1), 2 * hw, bh, **kw)
    b.masonry((-hw, hw, 0.0), (0, -1, 0), (0, 0, 1), 2 * hw, bh, **kw)
    pw = 1.35
    rows = 6
    dy = 2 * pw / rows
    for j in range(rows):
        y0 = -pw + j * dy
        cuts = [-pw + dy * i for i in range(rows + 1)]
        if j % 2:
            cuts = [-pw] + [-pw + dy * (i + 0.5) for i in range(rows)] + [pw]
        for x0, x1 in zip(cuts, cuts[1:]):
            far = max(math.hypot(x, y) for x in (x0, x1) for y in (y0, y0 + dy))
            if far < 1.07 and not (y0 > 0.4 and abs((x0 + x1) / 2) < 0.6):
                continue                                    # hidden under the dome
            b.box((x1 - x0 - 0.012, dy - 0.012, 0.062), ((x0 + x1) / 2, y0 + dy / 2, bh + 0.031 + rnd.uniform(-0.003, 0.0)),
                  mat="paving", bevel=0.014, jitter=0.004, open_faces="-z")

    # ---- the dome ----
    zs = [0.32, 0.45, 0.58, 0.7] + [0.78 + 0.07 * i for i in range(10)]
    ctrl = [(1.1, 0.32), (1.118, 0.55), (1.12, 0.8), (1.095, 1.08), (1.02, 1.35), (0.925, 1.62), (0.8, 1.85),
            (0.66, 2.03), (0.5, 2.18), (0.38, 2.26), (0.3, 2.3), (0.3, 2.36)]
    dome = sorted(set([(round(prof_r(ctrl, z), 4), z) for z in zs] + ctrl), key=lambda q: q[1])
    faces = b.lathe(dome, mat="brick", segs=56, cap_bottom=False, cap_top=False)
    kill = []
    for f in faces:
        if all(v.co.y > 0 and abs(v.co.x) < 0.53 and (v.co.z < 0.78 or math.hypot(v.co.x, v.co.z - 0.78) < 0.545)
               for v in f.verts):
            kill.append(f)
    bmesh.ops.delete(b.bm, geom=kill, context="FACES")          # the furnace mouth

    def dome_r(z):
        return prof_r(ctrl, z)

    # a stone footing ring and three riveted iron bands
    b.lathe([(1.1, 0.318), (1.165, 0.32), (1.165, 0.4), (1.14, 0.43), (1.11, 0.44)], mat="ashlar", segs=56,
            cap_bottom=False, cap_top=False)
    for z, w in ((0.74, 0.08), (1.5, 0.07), (1.97, 0.06)):
        r0, r1 = dome_r(z - w / 2), dome_r(z + w / 2)
        hoop(b, r0 + 0.012, w, 0.022, loc=(0, 0, z), mat="iron", segs=56, r2=r1 + 0.012)
        nr = int(round(2 * math.pi * dome_r(z) / 0.2))
        for k in range(nr):
            a = 2 * math.pi * (k + 0.5) / nr
            c, s = math.cos(a), math.sin(a)
            if z < 1.4 and s > 0.84:
                continue                                    # behind the mouth's stonework
            rr = dome_r(z) + 0.022
            rivet(b, (rr * c, rr * s, z), (c, s, (r0 - r1) / w), r=0.016)
    # neck collar
    b.lathe([(0.3, 2.27), (0.345, 2.285), (0.345, 2.37), (0.32, 2.4), (0.2, 2.41)], mat="iron", segs=32,
            cap_bottom=False, cap_top=False)
    for k in range(10):
        a = 2 * math.pi * k / 10
        rivet(b, (0.345 * math.cos(a), 0.345 * math.sin(a), 2.33), (math.cos(a), math.sin(a), 0), r=0.014)

    # ---- furnace mouth: stone arch, glowing opening, fire bars, ash apron ----
    y0, y1 = 0.82, 1.24
    ro, ri, zc = 0.57, 0.38, 0.78
    for sx in (-1, 1):
        for k in range(2):
            b.box((ro - ri + 0.005, y1 - y0 + 0.02 * k, 0.224), (sx * (ri + ro) / 2, (y0 + y1) / 2 + 0.01 * k,
                                                                0.32 + 0.115 + 0.23 * k), mat="ashlar", bevel=0.016,
                  jitter=0.004, grain="z")
    nv = 9
    for i in range(nv):
        a0, a1 = math.pi * i / nv + 0.012, math.pi * (i + 1) / nv - 0.012
        key = (i == nv // 2)
        r1 = ro + (0.07 if key else 0.0)
        rr0 = ri - (0.012 if key else 0.0)
        outl = [(rr0 * math.cos(a0), zc + rr0 * math.sin(a0)), (r1 * math.cos(a0), zc + r1 * math.sin(a0)),
                (r1 * math.cos(a1), zc + r1 * math.sin(a1)), (rr0 * math.cos(a1), zc + rr0 * math.sin(a1))]
        b.extrude(outl, y0, y1 + (0.035 if key else 0.0), mat="ashlar", plane="xz", bevel=0.014)
    arch = [(0.41, 0.3)] + [(0.41 * math.cos(a), zc + 0.41 * math.sin(a)) for a in
                            [math.pi * i / 12 for i in range(13)]] + [(-0.41, 0.3)]
    g.extrude(arch, 0.8, 0.88, mat="ember", plane="xz", bevel=0.0)
    for k in range(9):
        x = -0.3 + 0.075 * k + rnd.uniform(-0.02, 0.02)
        g.blob(rnd.uniform(0.05, 0.075), loc=(x, rnd.uniform(0.93, 1.04), 0.33 + rnd.uniform(0.03, 0.07)), mat="ember",
               subdiv=1, noise=0.3, scale=(1, 1, 0.8))
    # fire bars across the opening, hooked into the jambs
    for z in (0.47, 0.57):
        b.limb((-0.39, 1.12, z), (0.39, 1.12, z), 0.014, mat="sootiron", segs=6)
    for k in range(7):
        x = -0.3 + 0.1 * k
        b.limb((x, 1.12, 0.34), (x, 1.12, 0.62), 0.011, 0.008, mat="sootiron", segs=5)
    # ash apron: an iron plate before the mouth, lipped at the sides
    b.box((0.98, 0.5, 0.02), (0, 1.095, 0.332), mat="sootiron", bevel=0.005)
    for sx in (-1, 1):
        b.box((0.02, 0.5, 0.045), (sx * 0.49, 1.095, 0.345), mat="sootiron", bevel=0.005)
        for yy in (0.95, 1.28):
            rivet(b, (sx * 0.44, yy, 0.342), (0, 0, 1), r=0.012, mat="sootiron")
    b.blob(0.07, loc=(0.3, 1.27, 0.345), mat="coal", subdiv=1, scale=(1.3, 0.8, 0.3), noise=0.3)

    # ---- the wicket (lift-off iron door) leaning on the dome beside the mouth ----
    da = math.radians(40)
    Dm = Matrix.Translation((1.305 * math.cos(da), 1.305 * math.sin(da), 0.325)) @ \
        Matrix.Rotation(da - math.pi / 2, 4, "Z") @ Matrix.Rotation(math.radians(12.5), 4, "X")
    dw, ds = 0.4, 0.44
    outl = [(dw, 0.0)] + [(dw * math.cos(a), ds + dw * math.sin(a)) for a in [math.pi * i / 12 for i in range(13)]] + \
        [(-dw, 0.0)]
    df = b.extrude(outl, -0.014, 0.014, mat="sootiron", plane="xz", bevel=0.005)
    for z in (0.14, 0.5):
        df += b.box((0.8 if z < 0.4 else 0.74, 0.012, 0.06), (0, 0.02, z), mat="iron", bevel=0.004)
        for k in range(6):
            df += rivet(b, (-0.33 + 0.132 * k, 0.026, z), (0, 1, 0), r=0.012)
    for sx in (-1, 1):
        df += b.tube([(sx * 0.2, 0.02, 0.24), (sx * 0.2, 0.075, 0.26), (sx * 0.2, 0.075, 0.38), (sx * 0.2, 0.02, 0.4)],
                     0.012, mat="iron", segs=6)
    df += b.cyl(0.05, 0.016, loc=(0, 0.022, 0.68), rot=(90, 0, 0), mat="iron", segs=12, bevel=0.004)
    df += b.box((0.012, 0.012, 0.09), (0.0, 0.034, 0.68), rot=(0, 30, 0), mat="brass", bevel=0.003)
    transform(b, df, Dm)

    # ---- coal scuttle and a shovel at the front corner ----
    sx_, sy_ = 1.1, 1.12
    b.lathe([(0.1, 0.0), (0.105, 0.012), (0.15, 0.24), (0.158, 0.245), (0.158, 0.258), (0.142, 0.258), (0.1, 0.03)],
            loc=(sx_, sy_, 0.322), mat="iron", segs=16, cap_top=False)
    b.blob(0.14, loc=(sx_, sy_, 0.322 + 0.22), mat="coal", subdiv=2, scale=(1, 1, 0.55), noise=0.4, noise_scale=3.0,
           ridged=0.4)
    hoop(b, 0.128, 0.02, 0.008, loc=(sx_, sy_, 0.322 + 0.12), mat="iron", segs=16)
    b.tube([(sx_ + 0.155 * math.cos(t), sy_ - 0.02, 0.322 + 0.25 + 0.12 * math.sin(t)) for t in
            [math.pi * i / 8 for i in range(9)]], 0.006, mat="iron", segs=5)
    for (x, y, r) in ((0.88, 1.2, 0.045), (0.95, 1.27, 0.035), (0.84, 1.28, 0.03)):
        b.blob(r, loc=(x, y, 0.322 + r * 0.6), mat="coal", subdiv=1, noise=0.35, ridged=0.3)

    # ---- stoking tools leaning beside the mouth ----
    for ang, zt, kind in ((121.0, 1.34, "rake"), (127.0, 1.2, "poker")):
        a = math.radians(ang)
        c, s = math.cos(a), math.sin(a)
        foot = Vector((1.315 * c, 1.315 * s, 0.335))
        head = Vector(((dome_r(zt) + 0.025) * c, (dome_r(zt) + 0.025) * s, zt))
        mid = foot.lerp(head, 0.42)
        b.limb(foot, mid, 0.011, mat="sootiron", segs=6)
        b.limb(mid, head, 0.017, 0.02, mat="wood", segs=7)
        b.cyl(0.02, 0.03, matrix=K.axis_frame(mid - (head - foot).normalized() * 0.015, head), mat="iron", segs=8,
              bevel=0.003)
        if kind == "rake":
            b.box((0.2, 0.012, 0.06), mat="sootiron", matrix=frame(foot + Vector((c * 0.012, s * 0.012, 0.022)),
                                                                   (-s, c, 0), (-c, -s, 0), (0, 0, 1)), bevel=0.004)
        else:
            b.tube([foot, foot + Vector((-s * 0.05, c * 0.05, -0.004)), foot + Vector((-s * 0.07, c * 0.07, 0.03))],
                   0.01, mat="sootiron", segs=6)

    # ---- bellows at the front-left corner, blowing into a tuyere ----
    ba = math.radians(135)
    Bm = Matrix.Translation((1.3 * math.cos(ba), 1.3 * math.sin(ba), 0.63)) @ Matrix.Rotation(ba, 4, "Z")
    kiln_bellows(M, b, Bm)
    b.cyl(0.055, 0.07, matrix=K.axis_frame((1.09 * math.cos(ba), 1.09 * math.sin(ba), 0.63),
                                           (1.3 * math.cos(ba), 1.3 * math.sin(ba), 0.63)) @
          Matrix.Translation((0, 0, 0.035)), mat="iron", segs=14, bevel=0.008)

    # ---- armillary rings on trunnions ----
    R1, R2 = 1.25, 1.33
    m1 = K.T((0, 0, 1.2), (18, 0, 0))
    m2 = K.T((0, 0, 1.25), (0, -24, 45))
    hoop(b, R1, 0.085, 0.028, matrix=m1, mat="ring1", segs=72, exact=True)
    hoop(b, R2, 0.075, 0.026, matrix=m2, mat="ring2", segs=72, exact=True)
    # ring 1 turns on two posts at the sides
    for sx in (-1, 1):
        b.lathe([(0.055, 0.0), (0.055, 0.03), (0.04, 0.05), (0.03, 0.09), (0.042, 0.2), (0.042, 0.24), (0.026, 0.3),
                 (0.024, 0.62), (0.036, 0.66), (0.036, 0.7), (0.026, 0.74), (0.026, 0.83)],
                loc=(sx * 1.305, 0, 0.322), mat="brass", segs=14)
        b.cyl(0.048, 0.05, loc=(sx * 1.31, 0, 1.2), rot=(0, 90, 0), mat="brass", segs=14, bevel=0.008)
        b.cyl(0.02, 0.15, loc=(sx * 1.28, 0, 1.2), rot=(0, 90, 0), mat="iron", segs=8, bevel=0.004)
        b.cyl(0.04, 0.02, loc=(sx * 1.226, 0, 1.2), rot=(0, 90, 0), mat="brass", segs=12, bevel=0.005)
    # ring 2 on two iron brackets off the dome
    for k in (0, 1):
        a = math.radians(135 + 180 * k)
        c, s = math.cos(a), math.sin(a)

        def rz(r, z):
            return Vector((r * c, r * s, z))

        bar(b, rz(dome_r(1.19) - 0.03, 1.185), rz(1.415, 1.185), 0.06, 0.022, (0, 0, 1), mat="iron", bevel=0.005)
        b.tube([rz(dome_r(0.86) + 0.0, 0.86), rz(1.2, 0.93), rz(1.33, 1.06), rz(1.385, 1.18)], 0.014, mat="iron",
               segs=6)
        b.box((0.05, 0.1, 0.15), mat="iron", matrix=frame(rz(1.392, 1.25), (c, s, 0), (-s, c, 0), (0, 0, 1)),
              bevel=0.008)
        b.cyl(0.02, 0.16, matrix=K.axis_frame(rz(1.285, 1.25), rz(1.445, 1.25)) @ Matrix.Translation((0, 0, 0.08)),
              mat="brass", segs=8, bevel=0.004)
        b.cyl(0.04, 0.02, matrix=K.axis_frame(rz(1.295, 1.25), rz(1.445, 1.25)), mat="brass", segs=12, bevel=0.005)
        rivet(b, rz(dome_r(1.19) + 0.06, 1.197), (0, 0, 1), r=0.014)
    # markers riding the rings: a star at the top of the first, a sun bead on the second
    top1 = m1 @ Vector((0, R1 + 0.014, 0))
    star_solid(b, top1 + Vector((0, 0.01, 0.1)), 0.1, "brass", depth=0.03, points=4)
    b.cyl(0.02, 0.05, loc=top1 + Vector((0, 0.008, 0.03)), mat="brass", segs=8, bevel=0.004)
    top2 = m2 @ Vector((R2, 0, 0))
    b.sphere(0.065, loc=top2, mat="brass", segs=14, rings=8)
    ax2 = m2.to_3x3() @ Vector((0, 1, 0))
    for sg in (-1, 1):
        b.cyl(0.045, 0.03, matrix=K.axis_frame(top2 + ax2 * sg * 0.07, top2 + ax2 * sg), mat="brass", segs=12,
              bevel=0.006)

    # ---- hopper of star dust on the dome's shoulder ----
    ha = math.radians(196)
    hc = Vector((0.97 * math.cos(ha), 0.97 * math.sin(ha), 0.0))
    b.lathe([(0.045, 1.98), (0.06, 2.02), (0.25, 2.34), (0.262, 2.35), (0.262, 2.38), (0.245, 2.38), (0.2, 2.31)],
            loc=hc, mat="brass", segs=20, cap_bottom=False, cap_top=False)
    hoop(b, 0.262, 0.03, 0.01, loc=hc + Vector((0, 0, 2.365)), mat="brass", segs=20)
    b.lathe([(0.21, 2.31), (0.12, 2.37), (0.0, 2.4)], loc=hc, mat="dust", segs=16, cap_bottom=False)
    inner = Vector((dome_r(1.72) * math.cos(ha), dome_r(1.72) * math.sin(ha), 1.72)) * 0.97
    inner.z = 1.72
    b.tube([hc + Vector((0, 0, 2.0)), hc + Vector((0, 0, 1.9)), hc.lerp(inner, 0.45) + Vector((0, 0, 1.8)), inner],
           0.045, mat="brass", segs=10)
    b.torus(0.045, 0.012, loc=hc + Vector((0, 0, 1.97)), mat="brass", segs=12, tube=6)
    for da_ in (-0.5, 0.5):
        q = Vector((dome_r(1.55) * math.cos(ha + da_ * 0.5), dome_r(1.55) * math.sin(ha + da_ * 0.5), 1.55))
        rim = hc + Vector((0.2 * math.cos(ha + math.pi + da_ * 1.6), 0.2 * math.sin(ha + math.pi + da_ * 1.6), 2.26))
        b.limb(q, rim, 0.012, mat="iron", segs=6)

    # ---- the sky-cannon ----
    p0 = Vector((0.0, 0.0, 2.2))
    d = Vector((0.35, 0.45, 1.0)).normalized()
    Cm = K.axis_frame(p0, p0 + d)
    barrel = [(0.215, -0.08), (0.215, 0.1), (0.252, 0.12), (0.252, 0.2), (0.222, 0.225),
              (0.21, 0.5), (0.236, 0.52), (0.236, 0.585), (0.206, 0.605),
              (0.192, 0.95), (0.216, 0.97), (0.216, 1.03), (0.186, 1.05),
              (0.172, 1.5), (0.2, 1.52), (0.2, 1.575), (0.176, 1.6),
              (0.195, 1.69), (0.25, 1.79), (0.315, 1.875), (0.34, 1.92), (0.346, 1.937), (0.33, 1.945),
              (0.3, 1.915)]
    b.lathe(barrel, matrix=Cm, mat="brass", segs=32, cap_bottom=False, cap_top=False)
    g.lathe([(0.3, 1.9), (0.2, 1.915), (0.0, 1.925)], matrix=Cm, mat="ember", segs=24, cap_bottom=False)
    # yoke: two iron cheeks from the collar to the barrel's trunnions
    hz = Vector((-d.y, d.x, 0)).normalized()
    ct = p0 + d * 0.555
    for sg in (-1, 1):
        pin = ct + hz * sg * 0.285
        foot = Vector((hz.x * sg * 0.33, hz.y * sg * 0.33, 2.3))
        bar(b, foot, pin + (pin - foot).normalized() * 0.05, 0.075, 0.024, hz * sg, mat="iron", bevel=0.005)
        b.cyl(0.04, 0.13, matrix=K.axis_frame(ct + hz * sg * 0.2, pin) @ Matrix.Translation((0, 0, 0.065)),
              mat="brass", segs=10, bevel=0.006)
        rivet(b, pin + hz * sg * 0.012 - Vector((0, 0, 0.16)), hz * sg, r=0.014)
    # sighting tube along the barrel, on two saddles
    side = d.cross(hz).normalized()            # away from the ground side of the tilted barrel
    if side.z < 0:
        side = -side
    for t0, t1, rr in ((0.66, 1.42, 0.03),):
        a_, c_ = p0 + d * t0 + side * 0.265, p0 + d * t1 + side * 0.24
        b.limb(a_, c_, rr, rr * 0.9, mat="brass", segs=10)
        b.cyl(rr + 0.008, 0.03, matrix=K.axis_frame(a_, c_), mat="brass", segs=10, bevel=0.004)
        b.cyl(rr + 0.006, 0.03, matrix=K.axis_frame(c_, c_ + (c_ - a_)), mat="brass", segs=10, bevel=0.004)
        for t in (0.78, 1.3):
            q = p0 + d * t
            b.limb(q + side * 0.18, q + side * 0.25, 0.018, mat="iron", segs=6)
    # firing lanyard: a chain from the breech with a star-shaped pull
    lug = p0 + d * 0.16 - side * 0.255
    end = Vector((lug.x - 0.02, lug.y - 0.05, 1.86))
    b.chain(lug, end, link=0.05, r=0.007, mat="iron", segs=5)
    star_solid(b, end - Vector((0, 0, 0.06)), 0.06, "brass", depth=0.018, points=4,
               m=Matrix.Rotation(math.radians(-38), 4, "Z"))

    # ---- star finial on a curled stem ----
    b.tube([(-0.22, -0.11, 2.39), (-0.3, -0.15, 2.52), (-0.36, -0.18, 2.7), (-0.4, -0.2, 2.86)],
           [0.024, 0.02, 0.016, 0.012], mat="brass", segs=6)
    b.sphere(0.03, loc=(-0.4, -0.2, 2.875), mat="brass", segs=8, rings=5)
    star_solid(b, (-0.4, -0.2, 2.98), 0.105, "brass", depth=0.035, points=4)
    star_solid(b, (-0.4, -0.2, 2.98), 0.06, "brass", depth=0.03, points=4, phase=math.pi / 4)

    M.glow_preview = {"*": "#ffd8a0"}
    return M


BUILDERS = {
    "beacon": build_beacon,
    "lighthouse": build_lighthouse,
    "star_kiln": build_star_kiln,
}
