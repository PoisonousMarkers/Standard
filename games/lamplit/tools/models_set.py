"""LAMPLIT models: the set (quay, quay_steps, pier, rock_outcrop, pine, hill).

What main.cpp relies on (see CONTRACT in make_models.py for the boxes), in Blender axes
(Z up, front = +Y, the water surface is z = 0):
  - quay / quay_steps: a block x -2..2 (exactly: five quays and the steps stand side by side),
    y -4..4, top FLAT at z = 0.9 (houses on y -4..-1.2, props y 0..2.7, street lamps y 3.2,
    match pots y 3.55); the bollard is at (1.5, 3.7), radius 0.16. quay_steps adds six steps
    in front of the wall: step k spans x -1.5 + 0.55 k .. +0.55, y 4.0..4.9, top at
    0.9 - (k + 1) * 0.9 / 6.5 (match pots stand on steps 0, 2 and 4);
  - pier: x -1..1, y -4..4, deck FLAT at z = 0.78 (a beacon stands at y 3.2, a rope coil at
    (-0.6, -3.1)); cleats at (+-0.75, 3.7), ladder at x 0.5..0.85 on the far end;
  - rock_outcrop: FLAT top at z = 1.6 within 1.64 m of the origin (the lighthouse);
  - hill: front edge at y = 0, z = 0.9 (skirt down to 0), the old height function, a flat
    terrace at z = 6.0 within 2.4 m of (7, -9.5) for the star kiln.
"""
import math

from mathutils import Matrix, Vector, noise as mnoise

import modelkit as K
from modelkit import frame


# --------------------------------------------------------------------------
# helpers
# --------------------------------------------------------------------------


def smoothstep(a, b, x):
    t = min(1.0, max(0.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def _wrap(mat):
    """A K.G graph helper around an existing kit material, to add to its node graph."""
    g = K.G.__new__(K.G)
    g.m = mat
    g.nt = mat.node_tree
    g.n = g.nt.nodes
    g.l = g.nt.links
    g.bsdf = g.n["Principled BSDF"]
    g._x = -4000
    return g


def _sock(g, name):
    s = g.bsdf.inputs[name]
    if s.is_linked:
        return s.links[0].from_socket
    v = s.default_value
    return v if isinstance(v, float) else tuple(v)


def weather(mat, *, algae=0.0, top=0.15, band=0.25, ragged=0.3, algae_color="#232c1c", joints=0.0,
            joint_color="#41582c", joint_dist=0.05, patches=0.0, patch_color="#8d917c", streaks=0.0):
    """Adds harbour weathering to a kit material:
    algae    a dark green slimy band below z = top (the waterline is z = 0), fading over `band`
             with an edge `ragged` metres uneven
    joints   moss in crevices (the joints between stones, plank gaps)
    patches  pale lichen blotches (dry stone)
    streaks  dark run-off streaks down vertical faces"""
    g = _wrap(mat)
    c = _sock(g, "Base Color")
    r = _sock(g, "Roughness")
    obj = g.objpos()
    if patches > 0:
        m = g.mul(g.maprange(g.noise(obj, 3.2, 5, 0.7), 0.6, 0.68, smooth=True), patches)
        c = g.mix(m, c, K.col(patch_color))
    if streaks > 0:
        _, _, nz = g.xyz(g.normal())
        sn = g.noise(g.mapping(obj, scale=(9.0, 9.0, 0.55)), 1.0, 4, 0.6)
        m = g.mul(g.maprange(sn, 0.5, 0.72, smooth=True), g.inv(g.math("ABSOLUTE", nz)))
        c = g.mix(g.mul(m, streaks), c, g.mix(1.0, c, (0.42, 0.4, 0.36, 1), "MULTIPLY"))
    if joints > 0:
        crev = g.inv(g.ao(joint_dist))
        m = g.mul(g.maprange(crev, 0.18, 0.55, smooth=True),
                  g.maprange(g.noise(obj, 1.7, 4, 0.6), 0.4, 0.58, smooth=True))
        m = g.mul(m, joints)
        jc = g.mix(g.noise(obj, 45.0, 3, 0.6), K.scale_col(joint_color, 0.55), K.scale_col(joint_color, 1.35))
        c = g.mix(m, c, jc)
        r = g.mixf(m, r, 0.97)
    if algae > 0:
        _, _, oz = g.xyz(obj)
        z = g.add(oz, g.mul(g.sub(g.noise(obj, 2.6, 5, 0.65), 0.5), ragged * 2))
        m = g.mul(g.inv(g.maprange(z, top - band, top, smooth=True)), algae)
        ac = g.mix(g.noise(obj, 24.0, 4, 0.65), K.scale_col(algae_color, 0.45), K.scale_col(algae_color, 1.6))
        c = g.mix(m, c, ac)
        r = g.mixf(m, r, 0.35)
    g.out(color=c, rough=r)
    return mat


def bar(b, p0, p1, width, thick, mat, normal=(1, 0, 0), **kw):
    """A timber / flat bar from p0 to p1: `thick` along `normal`, `width` across."""
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    x = d.normalized()
    n = Vector(normal)
    n = (n - x * n.dot(x)).normalized()
    y = n.cross(x)
    return b.box((d.length, width, thick), mat=mat, matrix=frame((p0 + p1) / 2, x, y, n), grain="x", **kw)


def bolt(b, p, axis, r=0.02, h=0.014, mat="iron", segs=6):
    """A bolt head / washer sitting on the point p, sticking out along `axis`."""
    p = Vector(p)
    m = K.axis_frame(p, p + Vector(axis)) @ Matrix.Translation((0, 0, h / 2))
    return b.cyl(r, h, mat=mat, segs=segs, bevel=min(0.004, h * 0.3), matrix=m)


def mooring_ring(b, x, y, z, R=0.1, r=0.016, mat="iron"):
    """A ring hanging from an eye on a plate, on a wall facing +Y whose face is at y."""
    b.box((0.14, 0.05, 0.14), (x, y, z), mat=mat, bevel=0.008)
    for sx in (-1, 1):
        for sz in (-1, 1):
            bolt(b, (x + sx * 0.048, y + 0.025, z + sz * 0.048), (0, 1, 0), r=0.012, h=0.008, mat=mat)
    pts = [(x, y + 0.02 + 0.05 * math.sin(a), z + 0.045 * math.cos(a)) for a in
           [math.pi * i / 8 for i in range(9)]]
    b.tube(pts, 0.013, mat=mat, segs=6)
    b.torus(R, r, loc=(x, y + 0.052, z - R + 0.014), rot=(83, 0, 0), mat=mat, segs=22, tube=7)


# --------------------------------------------------------------------------
# quay and quay_steps
# --------------------------------------------------------------------------

QUAY_TOP = 0.9


def fender(b, x, wall_y, z0=-0.7, z1=0.6):
    """A timber fender baulk bolted to the quay wall with two iron straps."""
    w, d = 0.16, 0.11
    b.extrude([(wall_y - 0.02, z0), (wall_y + d, z0), (wall_y + d, z1 - 0.08), (wall_y - 0.02, z1)],
              x - w / 2, x + w / 2, mat="fender", plane="yz", grain="z", bevel=0.012)
    for z in (0.36, -0.14):
        b.box((w + 0.03, 0.012, 0.055), (x, wall_y + d + 0.005, z), mat="iron", bevel=0.003)
        for sx in (-1, 1):
            b.box((0.012, d + 0.02, 0.055), (x + sx * (w / 2 + 0.008), wall_y + d / 2, z), mat="iron", bevel=0.003)
            b.box((0.07, 0.03, 0.055), (x + sx * (w / 2 + 0.045), wall_y + 0.002, z), mat="iron", bevel=0.003)
            bolt(b, (x + sx * (w / 2 + 0.05), wall_y + 0.017, z), (0, 1, 0), r=0.014, h=0.01)
        bolt(b, (x, wall_y + d + 0.011, z), (0, 1, 0), r=0.017, h=0.012)


def wall_ladder(b, x0, x1, wall_y, z0, z1):
    """An iron ladder flat against the quay wall: flat-bar rails on standoffs, round rungs.
    It stops at the coping's edge (the top of the quay stays clear)."""
    ly = wall_y + 0.085
    for sx in (x0, x1):
        b.box((0.014, 0.045, z1 - z0), (sx, ly, (z0 + z1) / 2), mat="iron", bevel=0.004, grain="z")
        for zz in (z1 - 0.34, (z0 + z1) / 2, z0 + 0.12):
            b.box((0.032, 0.1, 0.032), (sx, wall_y + 0.035, zz), mat="iron", bevel=0.004)
    z = z0 + 0.09
    while z < z1 - 0.04:
        b.tube([(x0, ly, z), (x1, ly, z)], 0.012, mat="iron", segs=6)
        z += 0.255


def bollard(b, x, y, z):
    """A cast-iron mooring bollard: bolted flange, waisted shaft, mushroom head. Radius 0.158,
    0.53 tall."""
    b.lathe([(0.158, 0.0), (0.158, 0.018), (0.15, 0.026), (0.118, 0.034), (0.106, 0.06), (0.1, 0.12), (0.092, 0.29),
             (0.094, 0.33), (0.112, 0.36), (0.142, 0.385), (0.154, 0.42), (0.154, 0.455), (0.142, 0.49),
             (0.11, 0.515), (0.06, 0.528), (0.0, 0.53)], loc=(x, y, z), mat="iron", segs=28, cap_bottom=False)
    # a raised band on the shaft and the flange bolts
    b.lathe([(0.1, 0.0), (0.108, 0.006), (0.108, 0.024), (0.099, 0.03)], loc=(x, y, z + 0.13), mat="iron", segs=28,
            cap_bottom=False, cap_top=False)
    for i in range(6):
        a = math.radians(30 + 60 * i)
        bolt(b, (x + 0.136 * math.cos(a), y + 0.136 * math.sin(a), z + 0.018), (0, 0, 1), r=0.013, h=0.012)


def quay(M, steps=False):
    """Quay block: 4 m along X, 8 m deep; the water side (front, +Y) is a wall of dressed
    stone under a row of coping stones, the top (z 0.9, flat) is paved: big slabs under the
    houses, flagstones on the street, a band of setts behind the coping. Reaches 0.7 m below
    the water. With `steps`: stone stairs down to the water in front of the wall."""
    M.mat("wall", weather(K.stone("#645f58", color2="#4b4741", damp=0.8, damp_height=0.55, moss=0.5, bump=0.6),
                          algae=0.8, top=0.2, band=0.45, ragged=0.25, joints=0.8, streaks=0.6))
    M.mat("cope", weather(K.stone("#7e796f", color2="#645e55", moss=0.1, wear=0.3), joints=0.6))
    M.mat("flag", weather(K.stone("#6f6a62", color2="#5d5347", tone=0.3, moss=0.05, wear=0.25), joints=0.9))
    M.mat("sett", weather(K.stone("#5a5752", color2="#47423c", tone=0.32, moss=0.05, rough=0.82), joints=0.9))
    M.mat("back", K.stone("#69645c", tone=0.12), density=0.45)
    M.mat("core", K.stone("#58544e", coords="object", damp=0.9, damp_height=0.45, speckle=0.2), density=0.3)
    M.mat("iron", K.iron(rust=0.65))
    M.mat("fender", weather(K.wood("#5b4631", dark="#3b2d20", damp=0.9, damp_height=0.5, wear=0.3, tone=0.2),
                            algae=0.85, top=0.14))
    b = M.body
    W, D, top = 4.0, 8.0, QUAY_TOP
    hw, front = W / 2, D / 2
    wall_y = front - 0.06          # the wall's face plane; the coping overhangs it
    cope_d, cope_h = 0.66, 0.22
    # the core: its ends are the plain stone that meets the next block; its top is the bed
    # that shows in the paving joints
    b.box((W, D - 0.12, top - 0.045 + 0.7), (0, -0.06, (top - 0.045 - 0.7) / 2), mat="core", bevel=0,
          open_faces="-z -y")
    # the wall
    b.masonry((hw, wall_y, -0.7), (-1, 0, 0), (0, 0, 1), W, top - cope_h + 0.7, mat="wall", course=(0.3, 0.4),
              length=(0.5, 0.95), depth=0.2, gap=0.016, proud=0.03, jitter=0.005, bevel=0.02)
    # coping stones, held together with iron cramps
    joints = [-hw, -1.18, -0.36, 0.38, 1.02, hw]
    for x0, x1 in zip(joints, joints[1:]):
        b.box((x1 - x0 - 0.012, cope_d, cope_h), ((x0 + x1) / 2, front - cope_d / 2, top - cope_h / 2), mat="cope",
              bevel=0.02, grain="x")
    for xj in joints[1:-1]:
        b.box((0.17, 0.034, 0.016), (xj, front - 0.24, top - 0.003), mat="iron", bevel=0.004)
    # paving: everything within 1 cm of z = 0.9
    zp = top - 0.004

    def paving(y0, y1, mat, course, length, gap=0.014, bevel=0.012):
        b.masonry((-hw, y0, zp), (1, 0, 0), (0, 1, 0), W, y1 - y0, mat=mat, course=course, length=length, depth=0.06,
                  gap=gap, proud=0.007, jitter=0.002, bevel=bevel)

    y_cope = front - cope_d
    paving(-front, -1.5, "back", (0.75, 0.95), (0.9, 1.4), bevel=0.01)
    paving(-1.5, 2.5, "flag", (0.3, 0.46), (0.42, 0.85))
    paving(2.5, y_cope, "sett", (0.13, 0.15), (0.16, 0.25), gap=0.016, bevel=0.012)
    bollard(b, 1.5, 3.7, top)
    if not steps:
        fender(b, -1.3, wall_y + 0.02)
        fender(b, 1.05, wall_y + 0.02)
        wall_ladder(b, -0.42, -0.08, wall_y, -0.55, top - 0.03)
        mooring_ring(b, 0.5, wall_y + 0.012, 0.42)
    else:
        mooring_ring(b, 1.3, wall_y + 0.012, 0.5)
        quay_stairs(M, b, front)
    M.view = (0.55, 1.0, 0.5)
    return M


def quay_stairs(M, b, front):
    """Six stone steps down to the water along the wall, in front of it, with a block at
    their head. Step k: x -1.5 + 0.55 k .. + 0.55, y front .. front + 0.9, top hs[k]."""
    M.mat("tread", weather(K.stone("#7d786f", color2="#625c52", damp=0.9, damp_height=0.4, moss=0.3, wear=0.3),
                           algae=0.85, top=0.24, joints=0.6))
    top = QUAY_TOP
    n = 6
    rise = top / (n + 0.5)
    hs = [top - (k + 1) * rise for k in range(n + 1)]     # hs[k]: top of step k; hs[n]: under the last
    y0, y1 = front, front + 0.9
    face = y1 - 0.025
    yc, yd = (y0 - 0.05 + y1) / 2, y1 - y0 + 0.05
    # treads: one worn slab per step, exactly flat
    for k in range(n):
        x0 = -1.5 + 0.55 * k
        b.box((0.55 - 0.008, yd, rise), (x0 + 0.275, yc, hs[k] - rise / 2), mat="tread", bevel=0.014, grain="y",
              open_faces="-z -y")
        b.box((0.55, y1 - y0 - 0.1, hs[k + 1] + 0.7 - 0.01), (x0 + 0.275, y0 + (y1 - y0 - 0.1) / 2 - 0.01,
                                                            (hs[k + 1] - 0.01 - 0.7) / 2), mat="core", bevel=0,
              open_faces="-z -y -x")
    # the block at the head of the stairs
    b.box((0.25, yd, rise), (-1.625, yc, top - rise / 2), mat="tread", bevel=0.014, grain="y", open_faces="-z -y")
    b.box((0.21, y1 - y0 - 0.1, hs[0] + 0.7), (-1.625 + 0.02, y0 + (y1 - y0 - 0.1) / 2 - 0.01, (hs[0] - 0.7) / 2),
          mat="core", bevel=0, open_faces="-z -y")
    kw = dict(mat="wall", depth=0.14, gap=0.014, proud=0.016, jitter=0.004, bevel=0.014)
    b.masonry((-1.73, y1 - 0.012, -0.7), (0, -1, 0), (0, 0, 1), y1 - y0 + 0.03, hs[0] + 0.7, course=(0.32, 0.4),
              length=(0.4, 0.6), **kw)

    # the stairs' front wall: courses two risers tall, a half block under every second tread
    def row(xa, xb, za, zb):
        b.masonry((xb, face, za), (-1, 0, 0), (0, 0, 1), xb - xa, zb - za, course=(zb - za, zb - za),
                  length=(0.42, 0.8), **kw)

    xl, xr = -1.75, -1.5 + 0.55 * n
    row(xl, xr, -0.7, -0.37)
    row(xl, xr, -0.37, hs[6])
    for m in range(3):
        xe = -1.5 + 0.55 * (4 - 2 * m)
        row(xl, xe, hs[6 - 2 * m], hs[4 - 2 * m])
        row(xe, xe + 0.55, hs[6 - 2 * m], hs[5 - 2 * m])


def build_quay():
    return quay(K.Model("quay", tex=1024, bevel=0.01, ground=-0.7, ao_dist=0.5))


def build_quay_steps():
    """quay with stone steps down to the water in front of its wall (front + 0.9 m)."""
    return quay(K.Model("quay_steps", tex=1024, bevel=0.01, ground=-0.7, ao_dist=0.5), steps=True)


# --------------------------------------------------------------------------
# pier
# --------------------------------------------------------------------------


def cleat(b, x, y, z):
    """An iron horn cleat along Y on the deck."""
    b.box((0.08, 0.25, 0.012), (x, y, z + 0.006), mat="iron", bevel=0.003)
    for sy in (-1, 1):
        b.cyl(0.018, 0.05, loc=(x, y + sy * 0.055, z + 0.036), mat="iron", segs=8, bevel=0.003)
        bolt(b, (x, y + sy * 0.108, z + 0.012), (0, 0, 1), r=0.011, h=0.007)
    pts, rad = [], []
    for i in range(11):
        t = -1 + 2 * i / 10
        pts.append((x, y + 0.165 * t, z + 0.07 + 0.02 * t * t))
        rad.append(0.022 * (1 - 0.6 * abs(t) ** 2.4))
    b.tube(pts, rad, mat="iron", segs=8)


def build_pier():
    """Wooden pier, 2 m wide and 8 m long (along Y), deck flat at z 0.78. Five bents of
    round piles with twin clamping beams and cross braces, three stringers, cross planks.
    Iron caps and rope lashings on the pile tops, cleats and a ladder at the far end."""
    M = K.Model("pier", tex=1024, bevel=0.008, ground=-0.8, ao_dist=0.5)
    M.mat("plank", weather(K.wood("#7f7263", dark="#594d41", tone=0.3, wear=0.4, wear_color="#a3988a", moss=0.1),
                           joints=0.5, joint_dist=0.04))
    M.mat("plank_new", K.wood("#a08a68", dark="#7d6a4e", tone=0.15, wear=0.15))
    M.mat("beam", weather(K.wood("#5c4a39", dark="#3f3226", damp=0.9, damp_height=0.4, tone=0.22),
                          algae=0.8, top=0.14), density=0.8)
    M.mat("pile", weather(K.wood("#54432f", dark="#372b20", damp=1.0, damp_height=0.5, tone=0.25, bump=0.6,
                                 wear=0.25, wear_color="#7d705f"),
                          algae=0.9, top=0.3, band=0.3, algae_color="#22321c"))
    M.mat("iron", K.iron(rust=0.7))
    M.mat("rope", K.rope_mat())
    M.mat("fend", K.rope_mat("#7b6a50", twist=80.0))
    M.mat("bucket", K.wood("#6e5a44", tone=0.25, wear=0.2))
    b = M.body
    rnd = M.rnd
    L, Wd, deck = 8.0, 2.0, 0.78
    pt = 0.05                                        # plank thickness
    # deck planks across the pier, ragged ends, a few newer boards
    y = -L / 2
    i = 0
    while y < L / 2 - 1e-4:
        w = min(rnd.uniform(0.17, 0.23), L / 2 - y)
        if L / 2 - y - w < 0.09:
            w = L / 2 - y
        ln = Wd + rnd.uniform(-0.02, 0.05)
        b.box((ln, w - 0.009, pt), (rnd.uniform(-0.02, 0.02), y + w / 2, deck - pt / 2),
              mat="plank_new" if i in (9, 10, 27) else "plank", bevel=0.006, jitter=0.002, grain="x")
        y += w
        i += 1
    # stringers and the fascia across the far end
    sz = deck - pt
    for sx in (-0.7, 0.0, 0.7):
        b.box((0.12, L, 0.16), (sx, 0, sz - 0.08), mat="beam", bevel=0.01, grain="y")
    b.box((Wd + 0.04, 0.045, 0.19), (0, L / 2 + 0.022, sz - 0.085), mat="beam", bevel=0.008, grain="x")
    for sx in (-0.7, 0.0, 0.7):
        for dz in (-0.045, 0.035):
            bolt(b, (sx, L / 2 + 0.045, sz - 0.085 + dz), (0, 1, 0), r=0.013, h=0.008)
    # bents
    px = 0.92
    cz = sz - 0.16 - 0.085                           # centre of the clamping beams
    bents = [-L / 2 + 0.2 + k * (L - 0.4) / 4 for k in range(5)]
    for k, py in enumerate(bents):
        for sx in (-1, 1):
            r0 = 0.112
            base = 0.4
            m = K.T((sx * px, py, base), (rnd.uniform(-1.0, 1.0), rnd.uniform(-1.0, 1.0), rnd.uniform(0, 360)))
            iron_cap = k % 2 == 0
            ptop = (1.1 if iron_cap else 1.13) - base
            rt = r0 - 0.012
            b.lathe([(r0, -0.8 - base), (r0 - 0.003, -0.25 - base), (r0 - 0.007, 0.4 - base), (rt, ptop - 0.03),
                     (rt - 0.022, ptop)], mat="pile", segs=14, cap_bottom=False, matrix=m)
            if iron_cap:
                b.lathe([(rt + 0.004, ptop - 0.1), (rt + 0.012, ptop - 0.094), (rt + 0.012, ptop - 0.02),
                         (rt - 0.004, ptop - 0.002), (0.045, ptop + 0.034), (0.0, ptop + 0.04)], mat="iron", segs=14,
                        cap_bottom=False, matrix=m)
            else:
                prof = []
                for t in range(5):
                    z = ptop - 0.3 + 0.034 * t
                    prof += [(rt + 0.006, z), (rt + 0.022, z + 0.008), (rt + 0.022, z + 0.026)]
                prof.append((rt + 0.004, ptop - 0.3 + 0.034 * 5))
                b.lathe(prof, mat="rope", segs=14, cap_bottom=False, cap_top=False, matrix=m)
            # through bolts of the clamps
            for sy in (-1, 1):
                bolt(b, (sx * px, py + sy * 0.185, cz), (0, sy, 0), r=0.024, h=0.014)
        for sy in (-1, 1):
            b.box((2 * px + 0.2, 0.075, 0.17), (0, py + sy * 0.148, cz), mat="beam", bevel=0.01, grain="x")
        # cross braces in the bent, one on each side of the piles
        b_lo, b_hi = -0.5, 0.31
        bar(b, (-px - 0.06, py + 0.128, b_lo), (px + 0.06, py + 0.128, b_hi), 0.1, 0.036, "beam", normal=(0, 1, 0),
            bevel=0.006)
        bar(b, (-px - 0.06, py - 0.128, b_hi), (px + 0.06, py - 0.128, b_lo), 0.1, 0.036, "beam", normal=(0, 1, 0),
            bevel=0.006)
    # diagonal braces along the sides: outside one way, inside the other
    for k in range(4):
        ya, yb = bents[k], bents[k + 1]
        lo, hi = 0.06, 0.48
        za, zb = (lo, hi) if k % 2 == 0 else (hi, lo)
        for sx in (-1, 1):
            xo, xi = sx * (px + 0.118), sx * (px - 0.118)
            bar(b, (xo, ya - 0.08, za), (xo, yb + 0.08, zb), 0.1, 0.036, "beam", normal=(1, 0, 0), bevel=0.006)
            bar(b, (xi, ya - 0.08, zb), (xi, yb + 0.08, za), 0.1, 0.036, "beam", normal=(1, 0, 0), bevel=0.006)
            for yy, zz in ((ya, za), (yb, zb)):
                t = (yy - (ya - 0.08)) / (yb - ya + 0.16)
                bolt(b, (xo + sx * 0.018, yy, za + (zb - za) * t), (sx, 0, 0), r=0.02, h=0.012)
    # mooring cleats at the far end
    for sx in (-1, 1):
        cleat(b, sx * 0.75, 3.7, deck)
    # the ladder: iron rails hooped over onto the deck, rungs, standoffs to a waler
    ly = L / 2 + 0.075
    b.box((2 * px + 0.1, 0.07, 0.12), (0, L / 2 - 0.005, -0.2), mat="beam", bevel=0.01, grain="x")
    for sx in (0.5, 0.85):
        pts = [(sx, ly, -0.55), (sx, ly, 0.3), (sx, ly, 0.96), (sx, ly - 0.012, 1.06), (sx, ly - 0.05, 1.125),
               (sx, ly - 0.11, 1.155), (sx, ly - 0.17, 1.14), (sx, ly - 0.215, 1.08), (sx, ly - 0.235, 0.98),
               (sx, ly - 0.235, deck)]
        b.tube(pts, 0.017, mat="iron", segs=8)
        b.cyl(0.034, 0.01, loc=(sx, ly - 0.235, deck + 0.005), mat="iron", segs=8, bevel=0.002)
        for zz in (sz - 0.085, -0.2):
            b.box((0.03, 0.06, 0.03), (sx, ly - 0.03, zz), mat="iron", bevel=0.004)
    for k in range(6):
        zz = -0.42 + k * 0.235
        b.tube([(0.5, ly, zz), (0.85, ly, zz)], 0.013, mat="iron", segs=6)
    # rope fenders hanging at the sides
    for sx, fy in ((-1, 2.85), (1, 1.0), (-1, -0.95)):
        fx = sx * (px + 0.205)       # clear of the side braces
        b.lathe([(0.0, -0.17), (0.03, -0.165), (0.055, -0.13), (0.062, -0.05), (0.062, 0.05), (0.055, 0.13),
                 (0.03, 0.165), (0.0, 0.17)], loc=(fx, fy, 0.3), mat="fend", segs=10)
        b.rope([(sx * 0.9, fy, deck + 0.012), (sx * 0.98, fy, deck + 0.014), (sx * 1.03, fy, deck - 0.01),
                (sx * (px + 0.17), fy, 0.64), (fx, fy, 0.46)], r=0.011, mat="rope", segs=6)
        bolt(b, (sx * 0.9, fy, deck), (0, 0, 1), r=0.02, h=0.012)
    # a hank of rope hung over a pile, and a bucket left on the deck
    hx, hy = -px, bents[2]
    for j in range(3):
        pts = []
        for i in range(14):
            a = 2 * math.pi * i / 14
            pts.append((hx - 0.118 - 0.012 * j + 0.02 * math.cos(a), hy + (0.085 + 0.012 * j) * math.sin(a),
                        0.8 + 0.01 * j - (0.2 + 0.02 * j) * math.cos(a)))
        b.tube(pts, 0.011, mat="rope", segs=6, closed=True)
    b.rope([(hx - 0.13, hy - 0.02, 1.0), (hx - 0.05, hy - 0.11, 1.02), (hx + 0.06, hy - 0.1, 1.02),
            (hx + 0.12, hy, 1.01), (hx + 0.05, hy + 0.11, 1.0), (hx - 0.06, hy + 0.1, 1.0), (hx - 0.13, hy + 0.02, 1.0)],
           r=0.011, mat="rope", segs=6)
    bx, by = 0.66, 0.42
    b.lathe([(0.088, 0.0), (0.108, 0.23), (0.097, 0.23), (0.08, 0.018), (0.0, 0.018)], loc=(bx, by, deck),
            mat="bucket", segs=16)
    for zz in (0.045, 0.17):
        rr = 0.088 + 0.02 * zz / 0.23
        b.lathe([(rr, 0.0), (rr + 0.005, 0.003), (rr + 0.007, 0.022), (rr + 0.002, 0.025)], loc=(bx, by, deck + zz),
                mat="iron", segs=16, cap_bottom=False, cap_top=False)
    b.rope([(bx - 0.102, by, deck + 0.215), (bx - 0.09, by + 0.05, deck + 0.25), (bx - 0.03, by + 0.11, deck + 0.262),
            (bx + 0.05, by + 0.11, deck + 0.258), (bx + 0.1, by + 0.045, deck + 0.24), (bx + 0.102, by, deck + 0.215)],
           r=0.008, mat="rope", segs=6)
    M.view = (0.62, 1.0, 0.42)
    return M


# --------------------------------------------------------------------------
# rock outcrop
# --------------------------------------------------------------------------


def terrace(z, step, a=0.22, b_=0.6):
    k = math.floor(z / step)
    f = z / step - k
    return (k + smoothstep(a, b_, f)) * step


def build_rock_outcrop():
    """The lighthouse's rock: ~7 x 7 m of stratified crag with a flat top at z 1.6 (radius
    1.64 around the origin), hewn steps up the front from a landing at the water, a mooring
    post with a ring, lower rocks around it. Reaches 0.9 m under the water at its rim (and
    a plain root below that)."""
    M = K.Model("rock_outcrop", tex=1024, bevel=0.012, ground=None, ao_dist=1.0)
    M.mat("rock", weather(K.rock(moss=0.55, damp=0.7, damp_height=0.5), algae=0.9, top=0.22, band=0.3,
                          algae_color="#1a2618", patches=0.35))
    M.mat("step", weather(K.stone("#77726a", color2="#5d574e", damp=0.9, damp_height=0.45, moss=0.35, wear=0.3),
                          algae=0.85, top=0.2, joints=0.6))
    M.mat("iron", K.iron(rust=0.75))
    b = M.body
    rnd = M.rnd
    seed = Vector((rnd.uniform(-50, 50), rnd.uniform(-50, 50), rnd.uniform(-50, 50)))
    TOP, RF = 1.6, 1.64
    NA, NR = 96, 18
    stair_run, stair_n = 1.76, 8
    rise = 1.5 / stair_n

    def outline(th):
        c, s = math.cos(th), math.sin(th)
        n = mnoise.fractal(Vector((c * 1.3, s * 1.3, 0.0)) + seed, 1.0, 2.0, 3)
        return 3.02 + 0.3 * n + 0.42 * max(0.0, s) ** 3

    dip = Vector((0.2, 0.09, 0.0))

    def height(x, y, s):
        p = Vector((x, y, 0.0))
        n1 = mnoise.fractal(p * 0.5 + seed, 1.0, 2.0, 4)
        n2 = mnoise.noise(p * 1.9 + seed * 1.7)
        z = TOP - 2.5 * s ** 0.8 + (0.5 * n1 + 0.14 * n2) * min(1.0, s * 3.5)
        tilt = dip.dot(p) + 0.1 * n2
        z += (terrace(z + tilt, 0.46) - tilt - z) * 0.8
        z = min(z, TOP)
        if y > RF - 0.1:
            # a gully for the stairs
            w = 1.0 - smoothstep(0.5, 0.95, abs(x))
            if w > 0:
                zr = TOP - (y - RF) * (1.5 / stair_run)
                zr = max(-0.2, min(TOP, zr)) - 0.3
                z += (zr - z) * w
        return z

    pts = [(0.0, 0.0, TOP)]
    rings = []
    for rr in (0.9, RF):
        ring = []
        for i in range(NA):
            a = 2 * math.pi * i / NA
            ring.append(len(pts))
            pts.append((rr * math.cos(a), rr * math.sin(a), TOP))
        rings.append(ring)
    for k in range(1, NR + 2):
        s = k / NR
        ring = []
        for i in range(NA):
            a = 2 * math.pi * i / NA
            rr = RF + (outline(a) - RF) * s
            x, y = rr * math.cos(a), rr * math.sin(a)
            ring.append(len(pts))
            pts.append((x, y, height(x, y, s)))
        rings.append(ring)
    faces = [(0, rings[0][i], rings[0][(i + 1) % NA]) for i in range(NA)]
    for ra, rb in zip(rings, rings[1:]):
        for i in range(NA):
            j = (i + 1) % NA
            faces.append((ra[i], rb[i], rb[j], ra[j]))
    # a plain root under the water, down to the old model's depth
    root = len(pts)
    pts.append((0.0, 0.0, -3.1))
    last = rings[-1]
    for i in range(NA):
        faces.append((last[(i + 1) % NA], last[i], root))
    b.poly(pts, faces, "rock", smooth=True, recalc=False, exact=True)
    # lower rocks around it
    for (x, y, z), r, sc, sub, rg in (
            ((2.0, 2.0, -0.6), 1.75, (1.2, 0.9, 0.62), 3, 0.3),
            ((-2.25, 1.6, -0.6), 1.5, (1.0, 1.1, 0.58), 3, 0.3),
            ((2.65, -1.4, -0.5), 1.2, (1.0, 1.0, 0.8), 3, 0.28),
            ((-2.7, -1.5, -0.5), 1.0, (1.0, 1.15, 0.75), 2, 0.3),
            ((1.35, 3.5, -0.15), 0.58, (1.0, 1.0, 0.72), 2, 0.3),
            ((-1.2, 3.3, -0.2), 0.5, (1.1, 1.0, 0.8), 2, 0.3),
            ((-3.35, 0.2, -0.25), 0.42, (1.0, 1.0, 0.8), 2, 0.3),
            ((0.4, -2.95, -0.3), 0.5, (1.3, 0.8, 0.8), 2, 0.3)):
        b.blob(r, loc=(x, y, z), mat="rock", subdiv=sub, scale=sc, noise=0.2, noise_scale=1.3, ridged=rg,
               exact=True)
    # steps: two stones per step, each tucked under the one above
    tread = stair_run / stair_n
    for k in range(stair_n):
        ztop = TOP - rise * (k + 1)
        ya = RF + tread * k
        split = rnd.uniform(-0.18, 0.18)
        xs = [-0.5 - rnd.uniform(0.0, 0.07), split, 0.5 + rnd.uniform(0.0, 0.07)]
        for x0, x1 in zip(xs, xs[1:]):
            d = tread + 0.06 + rnd.uniform(0.0, 0.025)
            b.box((x1 - x0 - 0.012, d, 0.34), ((x0 + x1) / 2, ya - 0.06 + d / 2, ztop - 0.17), mat="step",
                  bevel=0.02, jitter=0.008, grain="x", open_faces="-z")
    # landing at the water, level with the last step
    yl = RF + stair_run
    for x0, x1, d in ((-0.72, -0.05, 0.62), (-0.05, 0.7, 0.55)):
        b.box((x1 - x0 - 0.014, d, 1.0), ((x0 + x1) / 2, yl + d / 2 + 0.02, 0.1 - 0.5), mat="step", bevel=0.022,
              jitter=0.008, grain="x", open_faces="-z")
    # mooring post with a ring
    mx, my, mz = 0.42, yl + 0.36, 0.1
    b.lathe([(0.07, 0.0), (0.07, 0.012), (0.04, 0.02), (0.034, 0.2), (0.05, 0.22), (0.055, 0.25), (0.045, 0.275),
             (0.0, 0.285)], loc=(mx, my, mz), mat="iron", segs=14, cap_bottom=False)
    b.torus(0.085, 0.013, loc=(mx, my + 0.05, mz + 0.14), rot=(74, 0, 0), mat="iron", segs=18, tube=6)
    b.torus(0.03, 0.009, loc=(mx, my + 0.036, mz + 0.215), rot=(0, 90, 0), mat="iron", segs=10, tube=5)
    M.view = (0.5, 1.0, 0.5)
    return M


# --------------------------------------------------------------------------
# pine
# --------------------------------------------------------------------------

PINE_H = 3.57


def bark_mat():
    return K.surface("#4b3a2c", color2="#2e241c", mottle=0.7, mottle_scale=3.0, tone=0.15, hue=0.02, grain=0.85,
                     grain_stretch=(2.0, 26.0, 26.0), rough=0.95, bump=0.8, bump_scale=30.0, bump_dist=0.008,
                     dirt=0.5, moss=0.15)


def pine(part, loc, scale, rnd, tiers=11, boughs=13, mat="needles", bark="bark", segs=8):
    """A conifer about 3.57 * scale tall, radius about 0.95 * scale: a tapering trunk and
    tiers of drooping boughs, each bough its own ridged, pointed wedge, so the outline is
    ragged. Adds to any part (the hill plants many)."""
    x0, y0, z0 = loc
    s = scale
    part.lathe([(0.13 * s, -0.02 * s), (0.1 * s, 0.1 * s), (0.085 * s, 0.4 * s), (0.07 * s, 1.1 * s),
                (0.045 * s, 2.3 * s), (0.02 * s, 3.2 * s)], loc=loc, mat=bark, segs=segs, cap_bottom=False)
    # a dark core of foliage so the trunk doesn't show through, ending in the leader
    part.lathe([(0.0, 0.66 * s), (0.27 * s, 0.76 * s), (0.2 * s, 1.7 * s), (0.11 * s, 2.75 * s), (0.05 * s, 3.3 * s),
                (0.0, PINE_H * s)], loc=loc, mat=mat, segs=segs, tone=0.15)

    def pol(rr, a, z):
        return (x0 + s * rr * math.cos(a), y0 + s * rr * math.sin(a), z0 + s * z)

    for i in range(tiers):
        t = i / (tiers - 1)
        zt = 0.66 + (3.2 - 0.66) * t ** 0.93
        r = 0.15 + 0.8 * (1 - t) ** 0.88
        drop = r * (0.62 - 0.22 * t)
        n = max(5, int(round(boughs * (0.45 + 0.55 * (1 - t)))))
        phase = rnd.uniform(0, 2 * math.pi)
        da = math.pi / n * 1.28
        for j in range(n):
            a = phase + 2 * math.pi * (j + rnd.uniform(-0.2, 0.2)) / n
            ln = rnd.uniform(0.8, 1.06)
            dz = rnd.uniform(-0.05, 0.05) * r
            dr = drop * rnd.uniform(0.85, 1.2)
            zz = zt + dz
            A = pol(0.03, a, zz + 0.1 * r)
            M1 = pol(0.42 * r, a, zz - 0.2 * dr + 0.09 * r)
            M2 = pol(0.76 * r * ln, a, zz - 0.6 * dr + 0.05 * r)
            TP = pol(r * ln, a, zz - dr)
            L1 = pol(0.42 * r, a + da, zz - 0.32 * dr - 0.05 * r)
            R1 = pol(0.42 * r, a - da, zz - 0.32 * dr - 0.05 * r)
            L2 = pol(0.7 * r * ln, a + da * 0.62, zz - 0.85 * dr - 0.04 * r)
            R2 = pol(0.7 * r * ln, a - da * 0.62, zz - 0.85 * dr - 0.04 * r)
            U = pol(0.14 * r, a, zz - 0.5 * dr - 0.22 * r)
            part.poly([A, M1, M2, TP, L1, R1, L2, R2, U],
                      [(0, 4, 1), (0, 1, 5), (4, 6, 2, 1), (1, 2, 7, 5), (6, 3, 2), (2, 3, 7),
                       (8, 0, 5), (8, 5, 7), (8, 7, 3), (8, 3, 6), (8, 6, 4), (8, 4, 0)], mat=mat, smooth=True)


def build_pine():
    """A conifer, about 3.6 m tall (also planted on the hill by build_hill)."""
    M = K.Model("pine", tex=512, bevel=0.008, ground=0.0, ao_dist=0.5)
    M.mat("needles", K.foliage("#28402f", "#3d5c3a"))
    M.mat("bark", bark_mat())
    b = M.body
    pine(b, (0, 0, 0), 1.0, M.rnd)
    # fit the ragged outline to the box the game knows
    lo = Vector((min(v.co.x for v in b.bm.verts), min(v.co.y for v in b.bm.verts), 0.0))
    hi = Vector((max(v.co.x for v in b.bm.verts), max(v.co.y for v in b.bm.verts), max(v.co.z for v in b.bm.verts)))
    tlo, thi = Vector((-0.89, -1.03, 0.0)), Vector((0.92, 1.01, PINE_H))
    for v in b.bm.verts:
        for i in range(3):
            if i == 2 and v.co.z < 0:
                continue
            v.co[i] = tlo[i] + (v.co[i] - lo[i]) / (hi[i] - lo[i]) * (thi[i] - tlo[i])
    for v in b.bm.verts:
        v.co.z = max(v.co.z, 0.0)
    M.view = (0.62, 1.0, 0.3)
    return M


# --------------------------------------------------------------------------
# hill
# --------------------------------------------------------------------------

HILL_W, HILL_D = 44.0, 14.0
TERRACE = Vector((7.0, -9.5))
TERRACE_H = 6.0  # a knoll, so the kiln shows over the roofs


def hill_height(x, y):
    """The old model's height function, unchanged: the game stands the star kiln on it."""
    t = max(0.0, -y / HILL_D)  # 0 at the front, 1 at the back
    h = 0.9 + 6.2 * (t ** 1.2)
    h += 1.2 * math.sin(x * 0.35) * t + 0.8 * math.sin(x * 0.17 + 1.3) * t
    dist = (Vector((x, y)) - TERRACE).length
    if dist < 2.4:
        h = TERRACE_H
    elif dist < 5.0:
        k = (dist - 2.4) / 2.6
        h = TERRACE_H + (h - TERRACE_H) * k * k * (3 - 2 * k)
    return h


def hill_ground(x, y):
    """hill_height plus gentle relief, none on the terrace or along the front edge."""
    h = hill_height(x, y)
    dist = math.hypot(x - TERRACE.x, y - TERRACE.y)
    k = smoothstep(2.6, 5.2, dist) * smoothstep(0.0, 1.6, -y)
    if k > 0:
        n = mnoise.fractal(Vector((x * 0.21, y * 0.21, 3.1)), 1.0, 2.0, 3) * 0.4
        n += mnoise.noise(Vector((x * 0.8, y * 0.8, 7.7))) * 0.1
        h += n * k
    return h


def hill_normal(x, y, e=0.25):
    dx = (hill_ground(x + e, y) - hill_ground(x - e, y)) / (2 * e)
    dy = (hill_ground(x, y + e) - hill_ground(x, y - e)) / (2 * e)
    return Vector((-dx, -dy, 1.0)).normalized()


def build_hill():
    """Backdrop hill behind the town: 44 m wide, 14 m deep. Its front (low) edge sits at
    z 0.9 (the quay top) with a skirt down to 0; it rises to ~7 m at the back. A flat terrace
    for the star kiln is at (7, -9.5), height 6.0, ringed by a low dry-stone wall with a gap
    at the front, from which stepping stones lead down toward the town. Pines, boulders and
    bushes grow on it (part of this model)."""
    M = K.Model("hill", tex=2048, bevel=0.02, ground=None, ao_dist=1.4)
    M.mat("ground", K.ground())
    M.mat("needles", K.foliage("#28402f", "#3d5c3a"), density=0.42)
    M.mat("bark", bark_mat(), density=0.4)
    M.mat("rock", K.rock(moss=0.6, damp=0.0), density=0.6)
    M.mat("bush", K.foliage("#35502b", "#557238"), density=0.5)
    M.mat("drystone", weather(K.stone("#7c766c", color2="#5f594f", tone=0.25, moss=0.4), patches=0.4), density=0.7)
    M.mat("path", K.stone("#8a8374", color2="#6f685b", tone=0.2, moss=0.3, wear=0.3), density=0.7)
    b = M.body
    rnd = M.rnd
    W, D = HILL_W, HILL_D
    nx, ny = 112, 36
    pts = []
    for j in range(ny + 1):
        for i in range(nx + 1):
            x = -W / 2 + W * i / nx + (rnd.uniform(-0.1, 0.1) if 0 < i < nx else 0.0)
            y = -D * j / ny + (rnd.uniform(-0.1, 0.1) if 0 < j < ny else 0.0)
            pts.append((x, y, hill_ground(x, y) if j > 0 else 0.9))
    faces = []
    for j in range(ny):
        for i in range(nx):
            a = j * (nx + 1) + i
            faces.append((a, a + nx + 2, a + 1))
            faces.append((a, a + nx + 1, a + nx + 2))
    # skirts down to z 0 along the front and the two ends, so no gap shows
    base = len(pts)
    pts += [(pts[i][0], pts[i][1], 0.0) for i in range(nx + 1)]
    for i in range(nx):
        faces.append((base + i, i, i + 1, base + i + 1))
    for i_col, flip in ((0, False), (nx, True)):
        base = len(pts)
        col = [j * (nx + 1) + i_col for j in range(ny + 1)]
        pts += [(pts[c][0], pts[c][1], 0.0) for c in col]
        for j in range(ny):
            f = (base + j, base + j + 1, col[j + 1], col[j])
            faces.append(tuple(reversed(f)) if flip else f)
    b.poly(pts, faces, "ground", smooth=True, recalc=False, exact=True)

    def far(x, y, d):
        return math.hypot(x - TERRACE.x, y - TERRACE.y) >= d

    # the footpath: stepping stones from the gap in the terrace wall down toward the town
    wall_r = 2.62
    path = []
    y_a, y_b = TERRACE.y + wall_r + 0.15, -1.3
    u = 0.0
    while u <= 1.0:
        path.append((TERRACE.x - 2.2 * u + 0.75 * math.sin(u * 7.2), y_a + (y_b - y_a) * u))
        u += 0.058

    def on_path(x, y, d):
        return any(math.hypot(x - px, y - py) < d for px, py in path)

    for k, (px, py) in enumerate(path):
        nxt = path[min(k + 1, len(path) - 1)]
        prv = path[max(k - 1, 0)]
        tdir = Vector((nxt[0] - prv[0], nxt[1] - prv[1], 0.0)).normalized()
        nrm = hill_normal(px, py)
        nrm = (nrm + Vector((0, 0, 1.2))).normalized()          # stones sit flatter than the slope
        tx = (tdir - nrm * tdir.dot(nrm)).normalized()
        ty = nrm.cross(tx)
        c = Vector((px + rnd.uniform(-0.08, 0.08), py, hill_ground(px, py) + 0.0))
        m = frame(c, tx, ty, nrm) @ K.T(rot=(0, 0, rnd.uniform(-25, 25)))
        b.box((rnd.uniform(0.42, 0.56), rnd.uniform(0.5, 0.75), 0.2), mat="path", matrix=m, bevel=0.035, jitter=0.02,
              grain="y", open_faces="-z")
    # the terrace wall: dry-stone, two courses and a broken third, a gap at the front
    gap = math.radians(13)
    for course in range(3):
        a = math.pi / 2 + gap
        end = math.pi / 2 + 2 * math.pi - gap
        while a < end - 0.03:
            ln = rnd.uniform(0.3, 0.52)
            da = min(ln / wall_r, end - a)
            if end - a - da < 0.06:
                da = end - a
            am = a + da / 2
            a += da
            back = math.sin(am) < 0.25
            if course == 2 and (not back or rnd.random() < 0.3):
                continue
            rr = wall_r + rnd.uniform(-0.02, 0.02) + 0.015 * course
            cx, cy = TERRACE.x + rr * math.cos(am), TERRACE.y + rr * math.sin(am)
            hgt = rnd.uniform(0.17, 0.21)
            z_lo = TERRACE_H - 0.22 if course == 0 else TERRACE_H - 0.07 + 0.19 * course
            z_hi = TERRACE_H - 0.07 + 0.19 * course + hgt
            tng = Vector((-math.sin(am), math.cos(am), 0.0))
            rad = Vector((math.cos(am), math.sin(am), 0.0))
            m = frame((cx, cy, (z_lo + z_hi) / 2), tng, -rad, (0, 0, 1)) @ K.T(
                rot=(rnd.uniform(-3, 3), rnd.uniform(-3, 3), rnd.uniform(-5, 5)))
            b.box((da * wall_r - 0.02, rnd.uniform(0.26, 0.34), z_hi - z_lo), mat="drystone", matrix=m, bevel=0.03,
                  jitter=0.018, grain="x", open_faces="-z" if course == 0 else "")
    # boulders: a few clusters and singles
    spots = []
    tries = 0
    while len(spots) < 15 and tries < 500:
        tries += 1
        x, y = rnd.uniform(-20.5, 20.5), rnd.uniform(-12.8, -1.8)
        if not far(x, y, 3.6) or on_path(x, y, 1.1):
            continue
        spots.append((x, y))
    for x, y in spots:
        r = rnd.uniform(0.45, 1.0)
        b.blob(r, loc=(x, y, hill_ground(x, y) - 0.2 * r), mat="rock", subdiv=2, scale=(1.3, 1.0, 0.72), noise=0.22,
               noise_scale=1.3, ridged=0.3)
        if rnd.random() < 0.6:
            r2 = r * rnd.uniform(0.4, 0.6)
            x2, y2 = x + rnd.uniform(-1, 1) * r * 1.2, y + rnd.uniform(0.3, 1.0) * r
            if far(x2, y2, 3.2) and abs(x2) < 21.2 and y2 < -0.8:
                b.blob(r2, loc=(x2, y2, hill_ground(x2, y2) - 0.2 * r2), mat="rock", subdiv=2, scale=(1.1, 1.0, 0.75),
                       noise=0.22, noise_scale=1.3, ridged=0.3)
    # pines: mostly toward the back, none near the terrace or in front of the kiln
    pines = []
    tries = 0
    while len(pines) < 26 and tries < 5000:
        tries += 1
        x = rnd.uniform(-21, 21)
        y = rnd.uniform(-13.1, -3.5)
        s = rnd.uniform(0.75, 1.35)
        if not far(x, y, 5.5):
            continue
        if abs(x - TERRACE.x) < 3.6 and y > TERRACE.y:
            continue
        if y > -6 and rnd.random() < 0.7:
            continue
        if abs(x) + 1.0 * s > 21.9 or y - 1.08 * s < -14.5 or on_path(x, y, 1.6):
            continue
        if any(math.hypot(x - px, y - py) < 1.3 for px, py, _ in pines):
            continue
        zb = hill_ground(x, y) - 0.15
        s = min(s, (10.85 - zb) / PINE_H)
        pines.append((x, y, s))
    tops = [hill_ground(x, y) - 0.15 + PINE_H * s for x, y, s in pines]
    best = max(range(len(pines)), key=lambda i: tops[i])
    x, y, s = pines[best]
    pines[best] = (x, y, (10.85 - (hill_ground(x, y) - 0.15)) / PINE_H)
    for x, y, s in pines:
        pine(b, (x, y, hill_ground(x, y) - 0.15), s, rnd, tiers=9, boughs=10, segs=6)
    # bushes
    placed = 0
    tries = 0
    while placed < 24 and tries < 2000:
        tries += 1
        x, y = rnd.uniform(-21, 21), rnd.uniform(-13.2, -1.7)
        if not far(x, y, 3.3) or on_path(x, y, 0.9):
            continue
        if any(math.hypot(x - px, y - py) < 0.9 for px, py, _ in pines):
            continue
        r = rnd.uniform(0.4, 0.75)
        for k in range(rnd.choice((2, 2, 3))):
            rr = r * (1.0 if k == 0 else rnd.uniform(0.55, 0.8))
            ox, oy = (0.0, 0.0) if k == 0 else (rnd.uniform(-1, 1) * r * 0.9, rnd.uniform(-1, 1) * r * 0.9)
            bx, by = x + ox, y + oy
            if abs(bx) + rr > 21.9 or by + rr > -0.3 or not far(bx, by, 3.2):
                continue
            b.blob(rr, loc=(bx, by, hill_ground(bx, by) + rr * 0.3), mat="bush", subdiv=2, scale=(1.15, 1.0, 0.8),
                   noise=0.32, noise_scale=1.7)
        placed += 1
    M.view = (0.35, 1.0, 0.45)
    return M


BUILDERS = {
    "quay": build_quay,
    "quay_steps": build_quay_steps,
    "pier": build_pier,
    "rock_outcrop": build_rock_outcrop,
    "pine": build_pine,
    "hill": build_hill,
}
