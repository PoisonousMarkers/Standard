"""LAMPLIT models: the harbour's loose props: barrel, fish crate, coil of mooring rope, the
fishing boat and the channel buoy.

What main.cpp relies on (see CONTRACT in make_models.py for the boxes):
  - crate: a 0.62 m cube whose lid is flat at z = 0.62 (one crate is stacked on two others);
  - boat: origin at the waterline amidships, bow toward Blender +Y; the part "hull" (the planking,
    inside and outside) is tinted per boat, so it is baked as neutral paint;
  - buoy: origin at the waterline, 0.35 m of the float below it; boats and buoys roll and
    pitch about their origin.
"""
import math

from mathutils import Matrix, Vector

import modelkit as K
from modelkit import frame

# --------------------------------------------------------------------------
# material helpers: painting over a kit material (stencils, streaks, weed)
# --------------------------------------------------------------------------


def gwrap(mat):
    """A kit graph helper (K.G) around an existing material, to add nodes to it."""
    g = K.G.__new__(K.G)
    g.m = mat
    g.nt = mat.node_tree
    g.n = g.nt.nodes
    g.l = g.nt.links
    g.bsdf = g.n["Principled BSDF"]
    g._x = -4000
    return g


def cur(g, name):
    """What feeds a Principled input now: its socket, or its value."""
    s = g.bsdf.inputs[name]
    if s.is_linked:
        return s.links[0].from_socket
    v = s.default_value
    return tuple(v) if hasattr(v, "__len__") else v


def overlay(mat, mask_fn, color=None, rough=None, metal=None, darken=None):
    """Paints over `mat` where mask_fn(g) (a socket, 0..1) says: a colour ('#hex' or a function
    of g returning a socket), a roughness, a metallic value; `darken` multiplies instead."""
    g = gwrap(mat)
    mask = mask_fn(g)
    base = cur(g, "Base Color")
    if color is not None:
        c = color(g) if callable(color) else K.col(color)
        g.val(g.bsdf.inputs["Base Color"], g.mix(mask, base, c))
    elif darken is not None:
        g.val(g.bsdf.inputs["Base Color"], g.mix(mask, base, g.mix(1.0, base, darken, "MULTIPLY")))
    if rough is not None:
        g.val(g.bsdf.inputs["Roughness"], g.mixf(mask, cur(g, "Roughness"), rough))
    if metal is not None:
        g.val(g.bsdf.inputs["Metallic"], g.mixf(mask, cur(g, "Metallic"), metal))
    return mat


def band(g, v, lo, hi, soft=0.002):
    """1 where lo < v < hi."""
    a = g.maprange(v, lo - soft, lo + soft)
    b = g.inv(g.maprange(v, hi - soft, hi + soft))
    return g.mul(a, b)


def gmax(g, a, b):
    return g.math("MAXIMUM", a, b)


def gmin(g, a, b):
    return g.math("MINIMUM", a, b)


def gabs(g, a):
    return g.math("ABSOLUTE", a)


def worn(g, mask, scale=18.0, amount=0.55, grain=None):
    """Breaks a paint mask up: worn patches, and thinner along the wood's grain."""
    obj = g.objpos()
    n = g.maprange(g.noise(obj, scale, 4, 0.7), 0.3, 0.55, 1.0 - amount, 1.0, smooth=True)
    m = g.mul(mask, n)
    if grain is not None:
        gn = g.noise(g.mapping(g.lpos(), scale=grain), 6.0, 4, 0.6)
        m = g.mul(m, g.maprange(gn, 0.3, 0.6, 0.55, 1.0))
    return m


def fish_mark(g, u, v, k=1.0):
    """The fishery's stencil: a fish over three tally bars, about 0.2 m wide (times k), in
    the plane coordinates u (across) and v (up), centred on the fish."""
    u, v = g.mul(u, 1.0 / k), g.mul(v, 1.0 / k)
    fu = g.add(u, 0.02)
    body = g.sub(1.0, g.add(g.math("POWER", g.math("DIVIDE", fu, 0.085), 2.0),
                            g.math("POWER", g.math("DIVIDE", v, 0.036), 2.0)))
    body = g.maprange(body, 0.0, 0.08)
    tu = g.sub(fu, 0.07)                                    # tail: a wedge opening away from the body
    tail = g.mul(band(g, tu, 0.0, 0.06), g.maprange(g.sub(g.mul(tu, 0.75), gabs(g, v)), 0.0, 0.004))
    eye = g.maprange(g.math("SQRT", g.add(g.math("POWER", g.add(fu, 0.05), 2.0),
                                          g.math("POWER", g.sub(v, 0.008), 2.0))), 0.007, 0.01)
    bridge = g.inv(band(g, gabs(g, g.add(fu, 0.005)), 0.0, 0.004))     # the stencil's tie
    fish = g.mul(g.mul(gmax(g, body, tail), eye), bridge)
    bars = g.mul(band(g, g.math("PINGPONG", g.add(u, 0.058), 0.02), 0.011, 0.03),
                 g.mul(band(g, v, -0.105, -0.062), band(g, u, -0.062, 0.058)))
    return gmax(g, fish, bars)


def laid_rope(color="#9a8462", r=0.04, strands=3, lay=0.85, yarns=5):
    """Laid (twisted) rope for thick lines, on Part.rope / Part.tube of radius r: a whole
    number of strands round the tube (no seam), dark grooves between them, yarn lines in each
    strand. The kit's rope_mat is a soft sine, which melts away at a hawser's size."""
    g = K.G(K._name("hawser"))
    v = g.lpos()
    x, y, _ = g.xyz(v)
    ky = strands / r
    ph = g.add(g.mul(x, ky * lay), g.mul(y, ky))
    s = gabs(g, g.math("SINE", g.mul(ph, 0.5)))             # 0 in a groove, 1 on a strand's crown
    crown = g.math("POWER", s, 0.5)
    yarn = g.maprange(g.math("SINE", g.sub(g.mul(y, ky * yarns), g.mul(x, ky * 0.9))), -1.0, 1.0)
    fibre = g.noise(g.mapping(v, scale=(8.0, 70.0, 70.0)), 18.0, 3, 0.6)
    c = g.mix(g.maprange(s, 0.0, 0.62, smooth=True), K.scale_col(color, 0.2), K.scale_col(color, 1.12))
    c = g.mix(g.mul(g.inv(yarn), 0.3), c, K.scale_col(color, 0.6))
    c = g.mix(g.mul(fibre, 0.35), c, K.scale_col(color, 0.72))
    occ = g.inv(g.ao(0.05))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.15, 0.7), 0.6, clamp=True), c, (0.02, 0.015, 0.01, 1))
    h = g.add(crown, g.add(g.mul(yarn, 0.12), g.mul(fibre, 0.15)))
    return g.out(color=c, rough=0.95, metal=0.0, normal=g.bump(h, 1.0, 0.008))


# --------------------------------------------------------------------------
# geometry helpers
# --------------------------------------------------------------------------


def stud(part, pos, normal, r=0.008, h=0.004, mat="iron", segs=6, flat=False):
    """A rivet / nail head on a surface: a low dome (or, flat=True, a faceted rose head)."""
    pos, normal = Vector(pos), Vector(normal).normalized()
    m = K.axis_frame(pos - normal * 0.0005, pos + normal)
    if flat:
        return part.lathe([(r, 0.0), (0.0, h)], mat=mat, segs=4, smooth=False, cap_bottom=False, matrix=m,
                          phase=0.5)
    return part.lathe([(r, 0.0), (r * 0.72, h * 0.62), (0.0, h)], mat=mat, segs=segs, cap_bottom=False, matrix=m)


def sweep(part, pts, sides, ups, w, h, mat, chamfer=0.0, closed=False, caps=True, tone=None, smooth=False,
          section=None):
    """Sweeps a rectangular (optionally chamfered) section along a path. `sides` / `ups` are
    the section's two axes at each point (one vector for all, or one per point), `w` / `h` its
    sizes along them (numbers, or one per point). lpos.x is the length along the path, so the
    wood's grain follows the curve. `section`: a list of (side, up) points replacing the
    rectangle (in units of w / 2 and h / 2, counter-clockwise seen from the path's end)."""
    pts = [Vector(p) for p in pts]
    n = len(pts)

    def per(v, i, vec=False):
        if vec:
            return Vector(v[i]) if isinstance(v, list) else Vector(v)
        return v[i] if isinstance(v, (list, tuple)) else v

    rings, dist = [], [0.0]
    for i in range(1, n):
        dist.append(dist[-1] + (pts[i] - pts[i - 1]).length)
    bm = part.bm
    out = []
    rnd = part.model.rnd
    off = Vector((rnd.uniform(-40, 40), rnd.uniform(-40, 40), 0.0))
    tone = rnd.random() if tone is None else tone
    idx = part._slot(mat)
    prof = []
    for i in range(n):
        s, u = per(sides, i, True).normalized(), per(ups, i, True).normalized()
        hw, hh = per(w, i) / 2, per(h, i) / 2
        if section is not None:
            sec = [(a * hw, b * hh) for a, b in section]
        elif chamfer > 0:
            c = min(chamfer, hw * 0.7, hh * 0.7)
            sec = [(hw - c, -hh), (hw, -hh + c), (hw, hh - c), (hw - c, hh), (-hw + c, hh), (-hw, hh - c),
                   (-hw, -hh + c), (-hw + c, -hh)]
        else:
            sec = [(hw, -hh), (hw, hh), (-hw, hh), (-hw, -hh)]
        if i == 0:
            # arc length around the section, for lpos.y
            k = len(sec)
            around = [0.0]
            for j in range(k):
                a, b2 = sec[j], sec[(j + 1) % k]
                around.append(around[-1] + math.hypot(b2[0] - a[0], b2[1] - a[1]))
            prof = around
        rings.append([bm.verts.new(pts[i] + s * a + u * b2) for a, b2 in sec])
    k = len(rings[0])

    def face(vs, lps):
        try:
            f = bm.faces.new(vs)
        except ValueError:
            return
        f.material_index = idx
        f.smooth = smooth
        f[part.f_rnd] = tone
        f[part.f_pid] = part.index
        for lp, v in zip(f.loops, lps):
            lp[part.l_lpos] = Vector(v) + off
        out.append(f)

    pairs = [(i, i + 1) for i in range(n - 1)] + ([(n - 1, 0)] if closed else [])
    for i, j in pairs:
        dj = dist[j] if j > i else dist[i] + (pts[j] - pts[i]).length
        for q in range(k):
            q2 = (q + 1) % k
            face((rings[i][q], rings[i][q2], rings[j][q2], rings[j][q]),
                 ((dist[i], prof[q], 0), (dist[i], prof[q + 1], 0), (dj, prof[q + 1], 0), (dj, prof[q], 0)))
    if caps and not closed:
        face(list(reversed(rings[0])), [(dist[0], prof[q], 0.01) for q in reversed(range(k))])
        face(rings[-1], [(dist[-1], prof[q], 0.01) for q in range(k)])
    bm.normal_update()
    # the section may be wound either way depending on side x up: make it face outward
    if out:
        f = out[0]
        mid = (pts[0] + pts[1]) / 2 if n > 1 else pts[0]
        if f.normal.dot(f.calc_center_median() - mid) < 0:
            for f in out:
                f.normal_flip()
    return out


def spiral_coil(r0, r1, z0, turns, steps=24, start=0.0, z1=None, wobble=0.0, rnd=None):
    """Points of a flat spiral from radius r0 to r1 (z from z0 to z1)."""
    n = max(2, int(round(turns * steps)))
    z1 = z0 if z1 is None else z1
    pts = []
    for i in range(n + 1):
        t = i / n
        a = start + 2 * math.pi * turns * t
        r = r0 + (r1 - r0) * t
        if wobble and rnd:
            r += rnd.uniform(-wobble, wobble)
        pts.append(Vector((r * math.cos(a), r * math.sin(a), z0 + (z1 - z0) * t)))
    return pts


def smooth_path(pts, sub=4):
    """Catmull-Rom through the points, `sub` steps per span."""
    pts = [Vector(p) for p in pts]
    out = []
    n = len(pts)
    for i in range(n - 1):
        p0 = pts[max(i - 1, 0)]
        p1, p2 = pts[i], pts[i + 1]
        p3 = pts[min(i + 2, n - 1)]
        for k in range(sub):
            t = k / sub
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
                              (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    out.append(pts[-1])
    return out


# --------------------------------------------------------------------------
# barrel
# --------------------------------------------------------------------------


def build_barrel():
    """A 0.9 m oak cask: 18 staves with V joints, four riveted iron hoops, a recessed head of
    three boards inside the chime, a bung in the bilge and a stencilled mark."""
    M = K.Model("barrel", tex=1024, bevel=0.006, ao_dist=0.35)
    H, R_END, BULGE = 0.9, 0.262, 0.064
    wood = K.wood("#8a6038", damp=0.5, damp_height=0.2, tone=0.22, wear=0.25)
    head = K.wood("#7d5a38", tone=0.2, dirt=0.9)
    M.mat("stave", wood)
    M.mat("head", head)
    M.mat("iron", K.iron(rust=0.7, rough=0.55))
    M.mat("bung", K.wood("#a88a5c", tone=0.1, grain=0.4))
    M.mat("dark", K.surface("#1a140f", rough=0.95, dirt=0.3))
    b = M.body
    rnd = M.rnd

    def rad(z):
        return R_END + BULGE * math.sin(math.pi * min(max(z / H, 0.0), 1.0)) ** 0.9

    # ---- staves ------------------------------------------------------------
    n = 18
    wts = [rnd.uniform(0.8, 1.2) for _ in range(n)]
    tot = sum(wts)
    ang = [0.0]
    for w_ in wts:
        ang.append(ang[-1] + 2 * math.pi * w_ / tot)
    ang = [a + 0.31 for a in ang]
    zs = [0.0, 0.1, 0.22, 0.34, 0.45, 0.56, 0.68, 0.8, H]
    th = 0.026           # stave thickness
    z_head = H - 0.042   # top of the head boards
    groove, gw = 0.0045, 0.005
    for i in range(n):
        a0, a1 = ang[i], ang[i + 1]
        am = (a0 + a1) / 2
        lean = rnd.uniform(-0.0015, 0.0015)      # a stave standing a hair proud of its neighbours
        cols = []
        for a, dr in ((a0, -groove), (a0 + gw / 0.3, 0.0), (am, 0.0), (a1 - gw / 0.3, 0.0), (a1, -groove)):
            col_ = []
            for z in zs:
                r = rad(z) + dr + lean
                col_.append((r * math.cos(a), r * math.sin(a), z))
            # over the top and down the inside to the head
            rt = rad(H) - th + (0.004 if dr else 0.0)
            col_.append((rt * math.cos(a), rt * math.sin(a), H - 0.004))
            rh = rad(z_head) - th + 0.002
            col_.append((rh * math.cos(a), rh * math.sin(a), z_head - 0.01))
            cols.append(col_)
        rows = len(cols[0])
        pts = [p for c in cols for p in c]
        faces = []
        for c in range(len(cols) - 1):
            for j in range(rows - 1):
                faces.append((c * rows + j, (c + 1) * rows + j, (c + 1) * rows + j + 1, c * rows + j + 1))
        b.poly(pts, faces, mat="stave", smooth=True, fr=K.GRAIN_PERM["z"], recalc=False)
    # the floor under it, so nothing shows through from below
    b.lathe([(rad(0.0) - 0.004, 0.004)], mat="dark", segs=18, cap_bottom=True, cap_top=False)

    # ---- head: three boards in the croze, dowelled; a tap plug -------------
    rh = rad(z_head) - th + 0.004
    cuts = [-rh, -0.085, 0.07, rh]
    for k in range(3):
        x0, x1 = cuts[k], cuts[k + 1]
        g = 0.0025
        xa, xb = x0 + (g if k > 0 else 0.0), x1 - (g if k < 2 else 0.0)
        top, low = [], []
        steps = 7
        # outline: along +y arc from xa to xb, back along the -y arc
        xs = [xa + (xb - xa) * s / steps for s in range(steps + 1)]
        outline = [(x, math.sqrt(max(rh * rh - x * x, 0.0))) for x in xs] + \
                  [(x, -math.sqrt(max(rh * rh - x * x, 0.0))) for x in reversed(xs)]
        # drop doubled points at the round ends
        clean = []
        for p in outline:
            if not clean or (Vector(p) - Vector(clean[-1])).length > 1e-4:
                clean.append(p)
        if (Vector(clean[0]) - Vector(clean[-1])).length < 1e-4:
            clean.pop()
        zt = z_head + rnd.uniform(-0.0015, 0.0015)
        pts = [(x, y, zt) for x, y in clean]
        pts = list(reversed(pts))          # counter-clockwise seen from above
        faces = [tuple(range(len(pts)))]
        # chamfers down into the joints
        for xj, has in ((xa, k > 0), (xb, k < 2)):
            if not has:
                continue
            yj = math.sqrt(max(rh * rh - xj * xj, 0.0))
            xo = xj + (-g if xj == xa else g)
            base = len(pts)
            pts += [(xj, -yj, zt), (xj, yj, zt), (xo, yj, zt - 0.004), (xo, -yj, zt - 0.004)]
            faces.append((base, base + 1, base + 2, base + 3) if xj == xa else (base + 1, base, base + 3, base + 2))
        b.poly(pts, faces, mat="head", fr=K.GRAIN_PERM["y"], recalc=False)
    b.lathe([(rh, z_head - 0.006)], mat="dark", segs=18, cap_bottom=False, cap_top=True)
    # tap plug near the rim, and its drip stain is in the material
    b.cyl(0.02, 0.022, loc=(0.0, 0.14, z_head + 0.006), mat="bung", segs=10, bevel=0.004)

    # ---- hoops: chime, quarter and bilge hoops, each lapped and riveted -----
    hoops = [(0.012, 0.062), (0.19, 0.232), (H - 0.232, H - 0.19), (H - 0.068, H - 0.014)]
    for k, (z0, z1) in enumerate(hoops):
        e = 0.0055
        r0, r1 = rad(z0), rad(z1)
        b.lathe([(r0 + 0.001, z0 - 0.001), (r0 + e, z0 + 0.003), (r1 + e, z1 - 0.003), (r1 + 0.001, z1 + 0.001)],
                mat="iron", segs=36, cap_bottom=False, cap_top=False)
        # the lap: the hoop's end over itself, two rivets
        a = (0.95, 2.35, 1.25, 4.1)[k]
        zm = (z0 + z1) / 2
        rm = rad(zm) + e
        slope = math.atan2(r1 - r0, z1 - z0)
        c = Vector((rm * math.cos(a), rm * math.sin(a), zm))
        radial = Vector((math.cos(a), math.sin(a), 0.0))
        tang = Vector((-math.sin(a), math.cos(a), 0.0))
        up = (Vector((0, 0, 1)) * math.cos(slope) + radial * math.sin(slope)).normalized()
        nrm = tang.cross(up).normalized()
        b.box((0.075, (z1 - z0) - 0.008, 0.005), mat="iron", matrix=frame(c + nrm * 0.001, tang, up, nrm), bevel=0.0015,
              open_faces="-z")
        for s in (-0.02, 0.02):
            stud(b, c + tang * s + nrm * 0.0035, nrm, r=0.0075, h=0.004, mat="iron")

    # ---- bung in the bilge stave --------------------------------------------
    ab = (ang[1] + ang[2]) / 2
    rb = rad(0.45)
    d = Vector((math.cos(ab), math.sin(ab), 0.0))
    pb = d * (rb - 0.012) + Vector((0, 0, 0.45))
    b.cyl(0.026, 0.034, mat="bung", segs=10, bevel=0.005, matrix=K.axis_frame(pb, pb + d) @
          Matrix.Translation((0, 0, 0.017)), r2=0.021)

    # ---- paint: a stencilled fish and tally bars on the staves facing front, a ring on the head
    def side_mark(g):
        x, y, z = g.xyz(g.objpos())
        u = g.mul(g.math("ARCTAN2", x, y), 0.325)           # metres around the belly, 0 at the front
        return worn(g, fish_mark(g, u, g.sub(z, 0.455)), grain=(3.0, 60.0, 60.0))

    overlay(wood, side_mark, color="#d8d2c0", rough=0.6)

    def stain(g):
        # dark wet streak below the bung
        x, y, z = g.xyz(g.objpos())
        ua = g.mul(g.sub(g.math("ARCTAN2", y, x), ab % (2 * math.pi)), 0.325)
        wide = g.maprange(z, 0.1, 0.45, 0.03, 0.012)
        m = g.mul(g.inv(g.maprange(gabs(g, g.add(ua, g.mul(g.sub(g.noise(g.objpos(), 9.0, 3, 0.6), 0.5), 0.03))),
                                   g.mul(wide, 0.4), wide)), band(g, z, 0.0, 0.44, 0.02))
        return g.mul(m, 0.75)

    overlay(wood, stain, darken=(0.32, 0.22, 0.2, 1.0), rough=0.45)

    def head_mark(g):
        x, y, z = g.xyz(g.objpos())
        r = g.math("SQRT", g.add(g.mul(x, x), g.mul(y, y)))
        ring = band(g, r, 0.088, 0.102)
        gaps = g.inv(band(g, gabs(g, g.sub(gabs(g, x), gabs(g, y))), 0.0, 0.007))
        dia = g.maprange(g.sub(0.038, g.add(gabs(g, x), gabs(g, y))), 0.0, 0.004)
        hole = g.maprange(g.add(gabs(g, x), gabs(g, y)), 0.014, 0.018)
        return worn(g, gmax(g, g.mul(ring, gaps), g.mul(dia, hole)), amount=0.7)

    overlay(head, head_mark, color="#d8d2c0", rough=0.6)
    M.view = (0.5, 1.0, 0.55)
    return M


# --------------------------------------------------------------------------
# crate
# --------------------------------------------------------------------------


def build_crate():
    """A 0.62 m slatted fish crate: corner posts, four slats a side with gaps, diagonal braces
    and rope handles on the two ends, iron corner straps, a lid of four boards (flat, its top
    at z = 0.62: crates are stacked), rose-head nails and the fishery's stencil."""
    M = K.Model("crate", tex=512, bevel=0.005, ao_dist=0.3)
    S, HS = 0.62, 0.31
    def slat_wood():
        return K.wood("#a07a50", tone=0.22, wear=0.35, wear_color="#b9a887", damp=0.5, damp_height=0.16, dirt=0.8)

    front = slat_wood()                          # the stencilled side: its own material, more texels
    M.mat("slat", slat_wood())
    M.mat("slat_front", front, density=1.8)
    M.mat("post", K.wood("#5f4630", tone=0.18, damp=0.5, damp_height=0.2))
    M.mat("lid", K.wood("#94704a", tone=0.2, wear=0.4, wear_color="#b3a383", dirt=0.8))
    M.mat("iron", K.iron(rust=0.75, rough=0.6))
    M.mat("nail", K.iron("#3a3a3c", rust=0.4, dirt=0.2))
    M.mat("dark", K.surface("#191410", rough=0.95, dirt=0.4), density=0.3)
    M.mat("rope", K.rope_mat("#a8906a", twist=3 / (1.6 * 0.011)))
    b = M.body
    rnd = M.rnd
    post = 0.056
    lid_t = 0.022
    z_lid = S - 0.001 - lid_t            # the nails' heads make up the last millimetre
    # posts
    for sx in (-1, 1):
        for sy in (-1, 1):
            b.boxz((post, post, z_lid), (sx * (HS - post / 2), sy * (HS - post / 2), 0.0), mat="post", bevel=0.006,
                   open_faces="-z +z", grain="z")
    # what is inside: dark, and a floor
    inner = S - 2 * 0.034
    b.boxz((inner, inner, z_lid - 0.03), (0, 0, 0.012), mat="dark", bevel=0, open_faces="-z +z")
    b.boxz((S - 0.03, S - 0.03, 0.018), (0, 0, 0.004), mat="post", bevel=0, open_faces="+z")
    # sides: local frame x along the side, y outward, z up
    n_slat = 4
    gap = 0.026
    z0, z1 = 0.03, z_lid - 0.006
    hh = (z1 - z0 - gap * (n_slat - 1)) / n_slat
    ln = S - 2 * post + 0.02
    th = 0.016
    inset = 0.013
    for side in range(4):
        R = K.T(rot=(0, 0, 90 * side))
        ends = side in (1, 3)          # the +-X sides: handles and braces
        for k in range(n_slat):
            dz = rnd.uniform(-0.004, 0.004)
            zc = z0 + k * (hh + gap) + hh / 2
            skew = rnd.uniform(-0.6, 0.6)
            m = R @ K.T((0, HS - inset - th / 2 + rnd.uniform(-0.0015, 0.0015), zc), (0, skew, 0))
            b.box((ln, th, hh + dz), mat="slat" if side else "slat_front", matrix=m, bevel=0.004, open_faces="-y", grain="x")
            for sx in (-1, 1):
                for nz in (-0.28, 0.28):
                    p = R @ Vector((sx * (ln / 2 - 0.024 + rnd.uniform(-0.003, 0.003)), HS - inset, zc + nz * hh))
                    stud(b, p, R.to_3x3() @ Vector((0, 1, 0)), r=0.0062, h=0.003, mat="nail", flat=True)
        if ends:
            # diagonal brace over the slats
            dx, dzz = ln - 0.03, z1 - z0 - 0.02
            a = math.degrees(math.atan2(dzz, dx)) * (1 if side == 1 else -1)
            m = R @ K.T((0, HS - inset + 0.006, (z0 + z1) / 2), (0, -a, 0))
            b.box((math.hypot(dx, dzz) - 0.03, 0.013, 0.062), mat="post", matrix=m, bevel=0.004, open_faces="-y",
                  grain="x")
            for t in (-0.36, -0.12, 0.12, 0.36):
                p = m @ Vector((t * math.hypot(dx, dzz), 0.0065, 0.0))
                stud(b, p, R.to_3x3() @ Vector((0, 1, 0)), r=0.0062, h=0.003, mat="nail", flat=True)
            # rope handle through two holes in the top slat
            zt = z0 + (n_slat - 1) * (hh + gap) + hh * 0.62
            yo = HS - inset
            path = [(-0.115, yo - 0.02, zt), (-0.112, yo + 0.012, zt - 0.004), (-0.085, yo + 0.03, zt - 0.045),
                    (0.0, yo + 0.034, zt - 0.085), (0.085, yo + 0.03, zt - 0.045), (0.112, yo + 0.012, zt - 0.004),
                    (0.115, yo - 0.02, zt)]
            if side == 3:           # one handle hangs askew
                path = [(x + 0.012 * (1 if 0 < i < 6 else 0), y, z - (0.008 if 1 < i < 5 else 0)) for
                        i, (x, y, z) in enumerate(path)]
            b.rope([R @ Vector(p) for p in smooth_path(path, 3)], r=0.011, mat="rope", segs=6)
            for hx in (-0.115, 0.115):
                b.torus(0.014, 0.004, matrix=R @ K.T((hx, yo + 0.001, zt), (90, 0, 0)), mat="dark", segs=8, tube=4)
    # iron straps round the corners, top and bottom
    for cx, cy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        for zc in (0.075, z_lid - 0.06):
            w_ = 0.036
            arm = 0.088
            b.box((arm, 0.003, w_), (cx * (HS - arm / 2 + 0.003), cy * (HS + 0.0015), zc), mat="iron", bevel=0,
                  open_faces="-y" if cy > 0 else "+y")
            b.box((0.003, arm, w_), (cx * (HS + 0.0015), cy * (HS - arm / 2 + 0.003), zc), mat="iron", bevel=0,
                  open_faces="-x" if cx > 0 else "+x")
            for t in (0.022, 0.066):
                stud(b, (cx * (HS - t), cy * (HS + 0.003), zc), (0, cy, 0), r=0.0068, h=0.0035, mat="nail", segs=5)
                stud(b, (cx * (HS + 0.003), cy * (HS - t), zc), (cx, 0, 0), r=0.0068, h=0.0035, mat="nail", segs=5)
    # lid: four boards running front to back, their tops in one plane
    widths = [0.158, 0.149, 0.162, 0.151]
    tot = sum(widths)
    x = -HS
    for i, w_ in enumerate(widths):
        w_ = w_ * S / tot
        short = 0.0 if i != 2 else 0.0
        b.box((w_ - 0.007, S - rnd.uniform(0.0, 0.006), lid_t), (x + w_ / 2, short, z_lid + lid_t / 2), mat="lid",
              bevel=0.004, grain="y", rot=(0, 0, rnd.uniform(-0.25, 0.25)))
        for sy in (-1, 1):
            for nx in (-0.27, 0.27):
                stud(b, (x + w_ / 2 + nx * w_, sy * (HS - 0.028 + rnd.uniform(-0.003, 0.003)), z_lid + lid_t),
                     (0, 0, 1), r=0.0062, h=0.001, mat="nail", flat=True)
        x += w_

    def mark(g):
        x_, y_, z_ = g.xyz(g.objpos())
        front = g.maprange(y_, 0.27, 0.28)
        return g.mul(worn(g, fish_mark(g, g.mul(x_, -1.0), g.sub(z_, 0.36), k=1.55), amount=0.6,
                          grain=(3.0, 60.0, 60.0)), front)

    overlay(front, mark, color="#26221f", rough=0.7)
    M.view = (0.75, 1.0, 0.62)
    return M


# --------------------------------------------------------------------------
# rope coil
# --------------------------------------------------------------------------


def build_rope_coil():
    """A coil of thick mooring rope on the quay: one line laid down in three layers, its
    whipped end run off along the ground (to x = 0.58), the other end's eye splice flopped
    over the top."""
    M = K.Model("rope_coil", tex=512, bevel=0.004, ao_dist=0.25)
    r = 0.039
    rope = laid_rope("#a08a66", r, strands=4, lay=1.25)
    M.mat("rope", rope)
    M.mat("splice", laid_rope("#978160", r * 1.25, strands=5, lay=2.2))
    M.mat("twine", K.rope_mat("#3d3a34", twist=14 / (1.6 * 0.0425)))
    b = M.body
    rnd = M.rnd
    ph = [rnd.uniform(0, 6.28) for _ in range(4)]

    def wob(a, k):          # slow irregularity: nobody coils a hawser perfectly
        return 0.006 * math.sin(2.3 * a + ph[k]) + 0.004 * math.sin(5.1 * a + ph[k + 1])

    # the line: tail on the ground -> layer 1 (spiral inward) -> layer 2 (outward) -> layer 3 -> eye
    pts = []
    a0 = math.radians(62)
    steps = 30
    L1 = 2.0             # layer 1: radius 0.27 -> 0.112 in two turns
    n1 = int(L1 * steps)
    for i in range(n1 + 1):
        t = i / n1
        a = a0 + 2 * math.pi * L1 * t
        rr = 0.27 - (0.27 - 0.112) * t + wob(a, 0) * (1 - t)
        pts.append(Vector((rr * math.cos(a), rr * math.sin(a), r + 0.001)))
    a_end = a0 + 2 * math.pi * L1
    L2 = 1.55            # up onto layer 2 and out to radius 0.232
    n2 = int(L2 * steps)
    z2 = r + 0.067
    for i in range(1, n2 + 1):
        t = i / n2
        a = a_end + 2 * math.pi * L2 * t
        up = min(1.0, t / 0.16)
        up = up * up * (3 - 2 * up)
        rr = 0.112 + (0.152 - 0.112) * up + (0.232 - 0.152) * max(0.0, (t - 0.16) / 0.84) + wob(a, 1) * up
        pts.append(Vector((rr * math.cos(a), rr * math.sin(a), r + 0.001 + (z2 - r) * up + 0.003 * math.sin(3 * a))))
    a_end2 = a_end + 2 * math.pi * L2
    L3 = 1.083           # layer 3: a turn at radius 0.19, ending at the back (290 degrees)
    n3 = int(L3 * steps)
    z3 = z2 + 0.066
    for i in range(1, n3 + 1):
        t = i / n3
        a = a_end2 + 2 * math.pi * L3 * t
        up = min(1.0, t / 0.2)
        up = up * up * (3 - 2 * up)
        rr = 0.232 - (0.232 - 0.192) * up - 0.012 * t + wob(a, 2) * up
        pts.append(Vector((rr * math.cos(a), rr * math.sin(a), z2 + (z3 - z2) * up + 0.003 * math.sin(2 * a))))
    # the standing end leaves the top layer, crosses the hollow and lays its eye over the front
    a_fin = a_end2 + 2 * math.pi * L3
    p_last = pts[-1]
    tan = Vector((-math.sin(a_fin), math.cos(a_fin), 0.0))
    e0 = Vector((0.025, -0.02, z3 + 0.062))
    lead = [p_last, p_last + tan * 0.07 + Vector((-0.01, 0.012, 0.012)), Vector((0.075, -0.085, z3 + 0.045)), e0]
    body_pts = pts + smooth_path(lead, 4)[1:]
    # tail: from the whipped end on the ground into the first turn
    p0 = pts[0]
    t0 = Vector((-math.sin(a0), math.cos(a0), 0.0))
    zt = r + 0.001
    tail_ctrl = [Vector((0.552, 0.035, zt)), Vector((0.47, 0.012, zt)), Vector((0.38, 0.03, zt)),
                 Vector((0.29, 0.10, zt)), p0 - t0 * 0.09, p0]
    tail = smooth_path(tail_ctrl, 4)
    line = tail[:-1] + body_pts
    b.rope(line, r=r, mat="rope", segs=10)
    # the eye: the end turned back on itself and spliced (a thicker, tapering throat)
    over = Vector((-0.045, 0.185, z3 + 0.078))        # where it rides over the top turn
    dirn = (over - e0).normalized()
    side = Vector((-dirn.y, dirn.x, 0.0)).normalized()
    eye_r = 0.094
    throat = 0.12
    c = e0 + dirn * (throat + eye_r * 0.92)
    loop = []
    k = 18
    for i in range(k + 1):
        a = math.radians(-132 + 264 * i / k)
        far = 0.5 + 0.5 * math.cos(a)                 # 1 at the eye's far end, which hangs down
        loop.append(c + dirn * (eye_r * math.cos(a)) + side * (eye_r * 0.8 * math.sin(a)) +
                    Vector((0, 0, -0.085 * far * far)))
    ent = e0 + dirn * throat
    path = [e0, e0 + dirn * throat * 0.5, ent - side * 0.014] + loop[1:-1] + [ent + side * 0.03 - dirn * 0.03]
    b.rope(smooth_path(path, 2), r=r, mat="rope", segs=10)
    sp = [e0 + dirn * (throat * f) + side * (0.008 * max(f, 0)) + Vector((0, 0, 0.003 * max(f, 0))) for f in
          (-0.6, -0.3, 0.05, 0.4, 0.75, 0.98)]
    b.tube(sp, [r * 1.03, r * 1.15, r * 1.3, r * 1.38, r * 1.33, r * 1.15], mat="splice", segs=10)
    # whipping on the tail's end, and the frayed tip beyond it
    tip = Vector(tail[0])
    back = (tail[0] - tail[1]).normalized()
    wm = K.axis_frame(tip - back * 0.075, tip)
    b.lathe([(r * 0.98, 0.0), (r * 1.08, 0.006), (r * 1.08, 0.05), (r * 0.98, 0.056)], mat="twine", segs=10,
            matrix=wm, cap_bottom=False, cap_top=False)
    b.lathe([(r * 0.97, 0.0), (r * 1.0, 0.016), (r * 1.02, 0.03), (r * 0.6, 0.026), (0.0, 0.02)], mat="rope",
            segs=10, matrix=K.axis_frame(tip - back * 0.002, tip + back), cap_bottom=False, cap_top=False)

    def grime(g):
        x_, y_, z_ = g.xyz(g.objpos())
        n = g.maprange(g.noise(g.objpos(), 5.0, 4, 0.65), 0.45, 0.72, smooth=True)
        low = g.inv(g.maprange(z_, 0.0, 0.05, smooth=True))
        return g.math("MINIMUM", g.add(g.mul(n, 0.4), g.mul(low, 0.5)), 0.8)

    for m_ in (rope, M.mats["splice"]):
        overlay(m_, grime, darken=(0.5, 0.47, 0.42, 1.0))
    M.view = (0.55, 1.0, 0.8)
    return M


# --------------------------------------------------------------------------
# boat
# --------------------------------------------------------------------------

# sections along the boat: (y, half beam, gunwale z, keel z): the old model's table
BOAT_SECS = [(-1.6, 0.52, 0.42, -0.12), (-1.1, 0.66, 0.38, -0.24), (-0.4, 0.74, 0.36, -0.3), (0.3, 0.72, 0.37, -0.3),
             (0.9, 0.6, 0.42, -0.26), (1.4, 0.36, 0.5, -0.18), (1.72, 0.04, 0.6, -0.02)]


def _hermite(xs, vs, x):
    """Cubic through (xs, vs) with Catmull-Rom tangents."""
    n = len(xs)
    x = min(max(x, xs[0]), xs[-1])
    i = 0
    while i < n - 2 and x > xs[i + 1]:
        i += 1

    def tan(k):
        a, b2 = max(k - 1, 0), min(k + 1, n - 1)
        return (vs[b2] - vs[a]) / (xs[b2] - xs[a])

    h = xs[i + 1] - xs[i]
    t = (x - xs[i]) / h
    t2, t3 = t * t, t * t * t
    return ((2 * t3 - 3 * t2 + 1) * vs[i] + (t3 - 2 * t2 + t) * h * tan(i) + (-2 * t3 + 3 * t2) * vs[i + 1] +
            (t3 - t2) * h * tan(i + 1))


def boat_sec(y):
    ys = [q[0] for q in BOAT_SECS]
    hb = max(0.04, _hermite(ys, [q[1] for q in BOAT_SECS], y))
    return hb, _hermite(ys, [q[2] for q in BOAT_SECS], y), _hermite(ys, [q[3] for q in BOAT_SECS], y)


class Section:
    """The hull's cross-section at y (starboard half): a curve from the keel to the gunwale
    through the old model's section points, with arc length."""

    def __init__(self, y, n=40):
        self.y = y
        hb, g, k = boat_sec(y)
        self.hb, self.g, self.k = hb, g, k
        ctrl = [Vector((-0.45 * hb, 0.9 * k)), Vector((0.0, k)), Vector((0.45 * hb, 0.9 * k)),
                Vector((0.92 * hb, 0.35 * (g + k))), Vector((hb, g))]
        ctrl.append(ctrl[-1] + (ctrl[-1] - ctrl[-2]))
        pts = []
        for sp in range(1, 4):
            p0, p1, p2, p3 = ctrl[sp - 1], ctrl[sp], ctrl[sp + 1], ctrl[sp + 2]
            for q in range(n):
                t = q / n
                t2, t3 = t * t, t * t * t
                pts.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 +
                                  (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
        pts.append(ctrl[4])
        self.pts = pts
        self.arc = [0.0]
        for a, b2 in zip(pts, pts[1:]):
            self.arc.append(self.arc[-1] + (b2 - a).length)

    def at(self, f):
        """Point and outward normal (both in the section's x, z) at girth fraction f."""
        d = f * self.arc[-1]
        i = 0
        while i < len(self.arc) - 2 and self.arc[i + 1] < d:
            i += 1
        a, b2 = self.pts[i], self.pts[i + 1]
        seg = self.arc[i + 1] - self.arc[i]
        t = (d - self.arc[i]) / seg if seg > 1e-9 else 0.0
        p = a + (b2 - a) * t
        j0, j1 = max(i - 1, 0), min(i + 2, len(self.pts) - 1)
        tg = (self.pts[j1] - self.pts[j0]).normalized()
        return p, Vector((tg.y, -tg.x))

    def x_at(self, z):
        """Half-width of the moulded section at height z (0 below the keel)."""
        if z <= self.pts[0].y:
            return 0.0
        for a, b2 in zip(self.pts, self.pts[1:]):
            if a.y <= z <= b2.y and b2.y > a.y:
                return a.x + (b2.x - a.x) * (z - a.y) / (b2.y - a.y)
        return self.pts[-1].x


def net_mat(twine="#6a6448", dark="#14130e", mesh=0.026):
    """A heap of fishing net: diamond meshes of tarred twine over their own shadow."""
    g = K.G(K._name("net"))
    obj = g.objpos()
    w = g.mix(0.1, obj, g.noise(obj, 5.0, 3, 0.5, out="Color"))
    x, y, z = g.xyz(w)
    k = math.pi / mesh
    a = gabs(g, g.math("SINE", g.mul(g.add(g.add(x, y), g.mul(z, 0.7)), k)))
    b2 = gabs(g, g.math("SINE", g.mul(g.add(g.sub(x, y), g.mul(z, 0.9)), k)))
    line = g.inv(g.maprange(gmin(g, a, b2), 0.0, 0.36, smooth=True))
    n = g.noise(obj, 9.0, 4, 0.6)
    c = g.mix(line, K.col(dark), g.mix(n, K.scale_col(twine, 0.6), K.scale_col(twine, 1.25)))
    occ = g.inv(g.ao(0.08))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.15, 0.7), 0.7, clamp=True), c, (0.01, 0.01, 0.008, 1))
    return g.out(color=c, rough=0.92, metal=0.0, normal=g.bump(line, 0.9, 0.006))


def oar(b, p0, p1, mat="spar", blade_mat="blade", leather="leather"):
    """An oar lying flat: grip at p0, blade tip at p1."""
    p0, p1 = Vector(p0), Vector(p1)
    d = (p1 - p0)
    L = d.length
    d.normalize()
    side = Vector((d.y, -d.x, 0.0)).normalized()
    up = side.cross(d).normalized()
    if up.z < 0:
        up = -up
    b.limb(p0, p0 + d * 0.14, 0.015, 0.017, mat=mat, segs=8)
    b.limb(p0 + d * 0.14, p0 + d * (L - 0.72), 0.024, 0.02, mat=mat, segs=8)
    b.limb(p0 + d * 0.58, p0 + d * 0.8, 0.0262, 0.0252, mat=leather, segs=8)           # the leather
    b.torus(0.027, 0.006, matrix=K.axis_frame(p0 + d * 0.58, p0 + d), mat=leather, segs=10, tube=5)
    # the blade: the loom flattens and widens
    fr = [0.0, 0.12, 0.3, 0.62, 0.72]
    ws = [0.04, 0.05, 0.1, 0.125, 0.11]
    hs = [0.04, 0.03, 0.018, 0.012, 0.01]
    base = p0 + d * (L - 0.72)
    pts = [base + d * f for f in fr]
    sweep(b, pts[:4], side, up, ws[:4], hs[:4], mat, chamfer=0.004, smooth=True)
    sweep(b, pts[3:], side, up, ws[3:], hs[3:], blade_mat, chamfer=0.004, smooth=True)   # painted tip


def build_boat():
    """A small clinker-built fishing boat, 3.4 m, bow toward +Y, origin at the waterline
    amidships. The planking (eight overlapping strakes a side, inside and outside, and the
    transom) is the part "hull", baked neutral and tinted per boat; all the rest is body."""
    M = K.Model("boat", tex=1024, bevel=0.006, ground=None, ao_dist=0.45)
    hull = M.part("hull", tint="#2f6580")
    b = M.body
    rnd = M.rnd
    paint_out = K.painted_wood("#ffffff", under="#b9b3a6", chips=0.25, damp=0.9, damp_height=0.07)
    paint_in = K.painted_wood("#eeeeee", under="#a39d90", chips=0.5, dirt=0.9)
    M.mat("paint_out", paint_out)
    M.mat("paint_in", paint_in)
    M.mat("rail", K.wood("#6b4629", tone=0.14, rough=0.6, wear=0.3))
    M.mat("oak", K.wood("#5b4532", tone=0.2))
    M.mat("floor", K.wood("#806746", tone=0.22, wear=0.35, wear_color="#a39679", dirt=0.9))
    M.mat("thwart", K.wood("#8a6a44", tone=0.16, wear=0.4, wear_color="#b09c78"))
    M.mat("spar", K.wood("#b28c58", tone=0.1, rough=0.55, grain=0.45))
    M.mat("blade", K.painted_wood("#c9c2ad", chips=0.4, under="#a88456"))
    M.mat("leather", K.surface("#4a3020", color2="#2e1e15", rough=0.7, bump=0.3))
    M.mat("sail", K.cloth("#d8cbac", dirt=0.6))
    M.mat("iron", K.iron(rust=0.6))
    M.mat("copper", K.surface("#7d6a48", color2="#4f6a5a", mottle=0.8, mottle_scale=30.0, rough=0.5, metal=0.8,
                              dirt=0.3))
    M.mat("rope", laid_rope("#a08a66", 0.016, strands=3, lay=1.2, yarns=3))
    M.mat("line", K.rope_mat("#8f7c5c", twist=3 / (1.6 * 0.007)))
    M.mat("net", net_mat())
    M.mat("cork", K.surface("#a57a4c", color2="#7c5632", speckle=0.5, speckle_scale=60.0, rough=0.9, bump=0.5))
    M.mat("fish", K.surface("#aab6bb", color2="#526272", mottle=0.9, mottle_scale=22.0, tone=0.2, rough=0.28,
                            metal=0.55, dirt=0.5, bump=0.15))
    M.mat("ice", K.surface("#cfd8dc", color2="#9fb0ba", mottle=0.7, mottle_scale=30.0, rough=0.35, dirt=0.5,
                           bump=0.8, bump_scale=70.0, bump_dist=0.006))

    NS = 8                       # strakes a side
    T_PL = 0.02                  # planking thickness (the clinker step)
    ys = [-1.6, -1.42, -1.24, -1.06, -0.88, -0.7, -0.5, -0.3, -0.1, 0.1, 0.3, 0.5, 0.7, 0.88, 1.04, 1.18, 1.3,
          1.4, 1.48, 1.55, 1.61, 1.66, 1.7, 1.72]
    secs = [Section(y) for y in ys]
    cache = {}

    def sec(y):
        key = round(y, 4)
        if key not in cache:
            cache[key] = Section(y)
        return cache[key]

    def girth(sc, j):
        """Strake boundary j at a section: 3D point (starboard) and outward normal."""
        p, n = sc.at(j / NS)
        return Vector((p.x, sc.y, p.y)), Vector((n.x, 0.0, n.y))

    def xin(y, z, clear=T_PL):
        """Half-width inside the planking at height z."""
        return max(0.0, sec(y).x_at(z) - clear)

    def mir(v, sx):
        return Vector((v.x * sx, v.y, v.z))

    # ---- planking: each strake is its own piece, stepped over the one below ----
    def strake(j, sx):
        OL, OU, IU, IL = [], [], [], []
        for sc in secs:
            p0, n0 = girth(sc, j)
            p1, n1 = girth(sc, j + 1)
            OL.append(mir(p0 + n0 * T_PL, sx))
            OU.append(mir(p1, sx))
            IU.append(mir(p1 - n1 * T_PL, sx))
            IL.append(mir(p0, sx))
        tone = rnd.random()
        k = len(secs)

        def emit(quads, mat):
            pts, faces, idx = [], [], {}

            def vi(v):
                key = (round(v.x, 5), round(v.y, 5), round(v.z, 5))
                if key not in idx:
                    idx[key] = len(pts)
                    pts.append(v)
                return idx[key]

            for q, ref in quads:
                nrm = (q[1] - q[0]).cross(q[2] - q[0]) + (q[2] - q[0]).cross(q[3] - q[0])
                if nrm.dot(ref) < 0:
                    q = list(reversed(q))
                f = []
                for v in q:
                    ii = vi(v)
                    if ii not in f:
                        f.append(ii)
                if len(f) >= 3:
                    faces.append(tuple(f))
            hull.poly(pts, faces, mat=mat, smooth=True, fr=K.GRAIN_PERM["y"], tone=tone, recalc=False)

        outer, inner = [], []
        for i in range(k - 1):
            n_ref = mir(girth(secs[i], j + 0.5)[1], sx)
            up_ref = OU[i] - OL[i]
            outer.append(((OL[i], OL[i + 1], OU[i + 1], OU[i]), n_ref))
            if j > 0:
                outer.append(((IL[i], IL[i + 1], OL[i + 1], OL[i]), -up_ref))
            inner.append(((IU[i], IU[i + 1], IL[i + 1], IL[i]), -n_ref))
            inner.append(((OU[i], OU[i + 1], IU[i + 1], IU[i]), up_ref))
        outer.append(((OL[0], OU[0], IU[0], IL[0]), Vector((0, -1, 0))))
        outer.append(((OL[-1], OU[-1], IU[-1], IL[-1]), Vector((0, 1, 0))))
        emit(outer, "paint_out")
        emit(inner, "paint_in")

    for sx in (1, -1):
        for j in range(NS):
            strake(j, sx)

    # ---- transom: three boards, in the tinted paint; sternpost and rudder ----
    st = sec(-1.6)
    zb = [st.k + 0.004, 0.07, 0.25, st.g + 0.012]
    for q in range(3):
        z0, z1 = zb[q] + (0.004 if q else 0.0), zb[q + 1] - (0.004 if q < 2 else 0.0)
        zz = [z0 + (z1 - z0) * e / 4 for e in range(5)]
        right = [(st.x_at(z) + 0.004, z) for z in zz]
        left = [(-x, z) for x, z in reversed(right)]
        outl = []
        for pt in right + left:
            if not outl or (Vector(pt) - Vector(outl[-1])).length > 2e-3:
                outl.append(pt)
        if (Vector(outl[0]) - Vector(outl[-1])).length < 2e-3:
            outl.pop()
        hull.extrude(outl, -1.632, -1.596, mat="paint_out", plane="xz", bevel=0.004, grain="x")
    b.box((0.07, 0.05, st.g - st.k + 0.1), (0, -1.652, (st.g + st.k) / 2 - 0.03), mat="oak", bevel=0.008, grain="z")
    # rudder: blade and stock in one board, two iron straps, a tiller over the stern sheets
    rud = [(-1.68, 0.56), (-1.735, 0.56), (-1.745, 0.3), (-1.8, 0.02), (-1.805, -0.26), (-1.69, -0.24),
           (-1.68, -0.1)]
    b.extrude(rud, -0.016, 0.016, mat="oak", plane="yz", bevel=0.005, grain="z")
    for zz in (0.3, -0.02):
        b.box((0.046, 0.11, 0.03), (0, -1.71, zz), mat="iron", bevel=0.003)
        b.cyl(0.011, 0.07, loc=(0, -1.672, zz), mat="iron", segs=8, bevel=0.002)
    b.limb((0, -1.72, 0.535), (0.03, -1.02, 0.6), 0.021, 0.015, mat="spar", segs=8)
    b.box((0.05, 0.1, 0.05), (0, -1.71, 0.535), mat="iron", bevel=0.004)

    # ---- keel and stem: one timber swept along the profile ----------------
    prof = [Vector((0, -1.66, sec(-1.6).k - 0.03))]
    for y in ys[:-3]:
        prof.append(Vector((0, y, sec(y).k - 0.035)))
    prof += [Vector((0, 1.705, -0.075)), Vector((0, 1.745, 0.02)), Vector((0, 1.757, 0.2)),
             Vector((0, 1.762, 0.45)), Vector((0, 1.766, 0.7))]
    ups = []
    for i in range(len(prof)):
        tg = (prof[min(i + 1, len(prof) - 1)] - prof[max(i - 1, 0)]).normalized()
        ups.append(Vector((0, -tg.z, tg.y)))
    sweep(b, prof, (1, 0, 0), ups, 0.085, [0.07] * (len(prof) - 5) + [0.085, 0.095, 0.095, 0.09, 0.085], "oak",
          chamfer=0.01, smooth=True)
    b.box((0.1, 0.1, 0.02), (0, 1.766, 0.708), mat="iron", bevel=0.004)          # stem band

    # ---- gunwale: capping, rubbing strake, inwale ---------------------------
    sheer = [Vector((sc.hb, sc.y, sc.g)) for sc in secs]
    outs = []
    for i in range(len(sheer)):
        tg = sheer[min(i + 1, len(sheer) - 1)] - sheer[max(i - 1, 0)]
        outs.append(Vector((tg.y, -tg.x, 0.0)).normalized())
    for sx in (1, -1):
        so = [mir(o, sx) for o in outs]
        cap = [mir(p - o * 0.004 + Vector((0, 0, 0.012)), sx) for p, o in zip(sheer, outs)]
        sweep(b, cap, so, (0, 0, 1), 0.078, 0.026, "rail", chamfer=0.007, smooth=True)
        rub = [mir(p + o * (T_PL * 0.4 + 0.012) + Vector((0, 0, -0.03)), sx) for p, o in zip(sheer, outs)]
        sweep(b, rub, so, (0, 0, 1), 0.032, 0.052, "rail", chamfer=0.008, smooth=True)
        inw = [mir(p - o * (T_PL + 0.018) + Vector((0, 0, -0.024)), sx) for p, o in zip(sheer[:-3], outs)]
        sweep(b, inw, so[:-3], (0, 0, 1), 0.026, 0.044, "rail", smooth=True)
    # breasthook at the stem and quarter knees at the transom
    ya = 1.42
    sa = sec(ya)
    xa = sa.hb - T_PL - 0.02
    pts = [(-xa, ya, sa.g), (xa, ya, sa.g), (0.02, 1.7, 0.6), (-0.02, 1.7, 0.6), (-xa * 0.55, ya - 0.035, sa.g - 0.006),
           (xa * 0.55, ya - 0.035, sa.g - 0.006)]
    top = [pts[0], pts[4], pts[5], pts[1], pts[2], pts[3]]
    allp = [Vector(q) for q in top] + [Vector(q) - Vector((0, 0, 0.045)) for q in top]
    faces = [tuple(range(6)), tuple(reversed(range(6, 12)))] + [(i, 6 + i, 6 + (i + 1) % 6, (i + 1) % 6) for i in range(6)]
    b.poly(allp, faces, mat="rail", fr=K.GRAIN_PERM["y"])
    for sx in (1, -1):
        x0 = st.hb - T_PL - 0.012
        kn = [(sx * x0, -1.596, st.g), (sx * (x0 - 0.2), -1.596, st.g), (sx * (sec(-1.36).hb - T_PL - 0.012), -1.36,
                                                                      sec(-1.36).g)]
        allp = [Vector(q) for q in kn] + [Vector(q) - Vector((0, 0, 0.04)) for q in kn]
        b.poly(allp, [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)], mat="rail", fr=K.GRAIN_PERM["y"])

    # ---- ribs: steamed timbers from gunwale to gunwale, copper nails through every lap ----
    rib_y = [-1.38 + 0.25 * i for i in range(12)]
    RIB = 0.022
    for y in rib_y:
        sc = sec(y)
        fs = [0.965, 0.88, 0.77, 0.66, 0.55, 0.44, 0.33, 0.22, 0.11]
        path, upv = [], []
        for f in fs:
            p, n = sc.at(f)
            path.append(Vector((-(p.x - n.x * (T_PL + RIB / 2)), y, p.y - n.y * (T_PL + RIB / 2))))
            upv.append(Vector((-n.x, 0, n.y)))
        p, n = sc.at(0.0)
        path.append(Vector((0, y, p.y + T_PL + RIB / 2)))
        upv.append(Vector((0, 0, -1)))
        for f in reversed(fs):
            p, n = sc.at(f)
            path.append(Vector((p.x - n.x * (T_PL + RIB / 2), y, p.y - n.y * (T_PL + RIB / 2))))
            upv.append(Vector((n.x, 0, n.y)))
        sweep(b, path, (0, 1, 0), upv, 0.032, RIB, "oak", smooth=True)
        for sx in (1, -1):
            for j in range(1, NS):
                p0, n0 = girth(sc, j)
                p1, n1 = girth(sc, j + 1)
                ol = p0 + n0 * T_PL
                pos = ol + (p1 - ol) * 0.13 + n0 * 0.0005
                stud(b, mir(pos, sx), mir(n0, sx), r=0.008, h=0.004, mat="copper", flat=True)

    # ---- risers, thwarts with knees, stern sheets, floorboards ---------------
    RZ = 0.185
    for sx in (1, -1):
        rs = [Vector((sx * (xin(y, RZ) - RIB - 0.011), y, RZ)) for y in [-1.58 + 0.2 * q for q in range(15)]]
        sweep(b, rs, (1, 0, 0), (0, 0, 1), 0.022, 0.05, "oak", smooth=True)
    TH = 0.04
    for y0 in (-0.9, 0.45):
        hw = min(xin(y0 - 0.11, 0.23), xin(y0 + 0.11, 0.23)) - RIB + 0.004
        b.box((2 * hw, 0.22, TH), (0, y0, 0.21 + TH / 2), mat="thwart", bevel=0.008, grain="x")
        for sx in (1, -1):
            x2 = xin(y0, 0.36) - RIB
            outl = [(sx * hw, 0.25), (sx * (hw - 0.17), 0.25), (sx * (hw - 0.07), 0.275), (sx * (x2 - 0.012), 0.355),
                    (sx * x2, 0.355)]
            b.extrude(outl, y0 - 0.02, y0 + 0.02, mat="oak", plane="xz", bevel=0.004, grain="x")
    for y0, wd in ((-1.5, 0.15), (-1.345, 0.15)):
        hw = xin(y0 - wd / 2, 0.27) - RIB + 0.004
        b.box((2 * hw, wd - 0.008, 0.032), (0, y0, 0.262 + 0.016), mat="thwart", bevel=0.006, grain="x")
    b.box((0.05, 0.3, 0.05), (0, -1.43, 0.235), mat="oak", bevel=0.006)
    ZF = -0.165                  # top of the floorboards
    bw = 0.152
    for q in range(-2, 3):
        xc = q * bw
        edge = abs(xc) + bw / 2 + RIB + 0.012
        ok = [y for y in [-1.34 + 0.02 * e for e in range(140)] if xin(y, ZF - 0.03) > edge]
        if not ok:
            continue
        y0, y1 = max(min(ok), -1.3 + 0.03 * abs(q)), min(max(ok), 1.3)
        b.box((bw - 0.008, y1 - y0, 0.026), (xc, (y0 + y1) / 2, ZF - 0.013 + rnd.uniform(-0.003, 0.0)), mat="floor",
              bevel=0.005, grain="y", open_faces="-z")
        for yy in (y0 + 0.05, (y0 + y1) / 2 + rnd.uniform(-0.2, 0.2), y1 - 0.05):
            for dx in (-0.045, 0.045):
                stud(b, (xc + dx, yy, ZF), (0, 0, 1), r=0.006, h=0.002, mat="iron", flat=True)

    # ---- mast, boom, gaff and the furled sail -----------------------------------
    MY = 0.45
    b.box((0.16, 0.2, 0.06), (0, MY, sec(MY).k + T_PL + 0.05), mat="oak", bevel=0.01)           # mast step
    b.limb((0, MY, -0.2), (0, MY, 2.556), 0.047, 0.029, mat="spar", segs=12)
    b.sphere(0.041, loc=(0, MY, 2.572), scale=(1, 1, 0.62), mat="spar", segs=12, rings=6)
    b.lathe([(0.052, 0.0), (0.058, 0.008), (0.058, 0.032), (0.05, 0.04)], loc=(0, MY, 0.25), mat="iron", segs=12,
            cap_bottom=False, cap_top=False)
    for zz in (2.3, 0.76):
        rr = 0.047 - (0.047 - 0.029) * (zz + 0.2) / 2.756 + 0.002
        b.lathe([(rr, 0.0), (rr + 0.006, 0.005), (rr + 0.006, 0.03), (rr, 0.035)], loc=(0, MY, zz - 0.017),
                mat="iron", segs=12, cap_bottom=False, cap_top=False)

    def boom_z(y):
        return 0.76 + 0.1 * (MY - y) / 1.95

    b.limb((0, MY - 0.055, boom_z(MY)), (0, -1.5, boom_z(-1.5)), 0.031, 0.026, mat="spar", segs=10)
    b.cyl(0.03, 0.012, loc=(0, -1.5, boom_z(-1.5)), rot=(90, 0, 0), mat="iron", segs=10, bevel=0.003)
    # furled sail: a lumpy roll lashed between boom and gaff
    n_st = 13
    path, wv, hv = [], [], []
    for q in range(n_st):
        f = q / (n_st - 1)
        y = 0.3 - 1.72 * f
        endk = min(1.0, 0.55 + 3.0 * min(f, 1 - f))
        pinch = 0.86 if q % 2 == 0 else 1.1
        wv.append(0.2 * endk * pinch * rnd.uniform(0.94, 1.06))
        hv.append(0.165 * endk * pinch * rnd.uniform(0.94, 1.06))
        path.append(Vector((rnd.uniform(-0.006, 0.006), y, boom_z(y) + 0.028 + hv[-1] / 2 - 0.012)))
    ell = [(math.cos(math.radians(a)) * (1.0 + 0.07 * math.sin(math.radians(3 * a))),
            math.sin(math.radians(a)) * (1.0 + 0.07 * math.sin(math.radians(3 * a)))) for a in range(0, 360, 30)]
    roll = sweep(b, path, (1, 0, 0), (0, 0, 1), wv, hv, "sail", smooth=True, section=ell)
    b.displace(roll, 0.02, scale=9.0)
    gy0, gy1 = 0.34, -1.3
    gz0, gz1 = boom_z(gy0) + 0.028 + 0.15, boom_z(gy1) + 0.028 + 0.145
    b.limb((0.012, gy0, gz0), (-0.008, gy1, gz1), 0.022, 0.018, mat="spar", segs=8)
    for q in range(0, n_st, 2):                    # the sail ties
        if q in (0, n_st - 1):
            continue
        y = path[q].y
        zlo = boom_z(y) - 0.034
        zhi = gz0 + (gz1 - gz0) * (y - gy0) / (gy1 - gy0) + 0.026
        cz, bz, ax = (zlo + zhi) / 2, (zhi - zlo) / 2, wv[q] / 2 + 0.004
        loop = [(ax * math.cos(a) * (0.82 if abs(math.sin(a)) > 0.8 else 1.0), y + 0.012 * math.sin(2 * a),
                 cz + bz * math.sin(a)) for a in [2 * math.pi * e / 14 for e in range(14)]]
        b.tube(loop, 0.007, mat="line", segs=5, closed=True)
    # standing and running rigging
    stem_head = Vector((0, 1.752, 0.7))
    b.rope([(0, MY + 0.03, 2.31), stem_head], r=0.007, mat="line", segs=5)
    for sx in (1, -1):
        sc = sec(0.2)
        foot = Vector((sx * (sc.hb - 0.03), 0.2, sc.g + 0.028))
        b.rope([(sx * 0.03, MY, 2.31), foot + Vector((0, 0, 0.06))], r=0.006, mat="line", segs=5)
        b.limb(foot, foot + Vector((0, 0, 0.07)), 0.008, 0.006, mat="iron", segs=6)
        b.box((0.012, 0.06, 0.012), foot, mat="iron", bevel=0.002)
    b.rope([(0, MY - 0.03, 2.5), (0, -1.47, boom_z(-1.47) + 0.03)], r=0.006, mat="line", segs=5)   # topping lift
    b.rope([(0.045, MY + 0.02, 2.48), (0.05, MY + 0.03, 1.2), (0.052, MY + 0.035, 0.42)], r=0.006, mat="line", segs=5)
    b.box((0.02, 0.1, 0.022), (0.05, MY + 0.03, 0.4), mat="oak", bevel=0.004)                 # cleat
    b.box((0.04, 0.03, 0.06), (0, MY - 0.045, 2.47), mat="oak", bevel=0.006)                  # masthead block
    # lantern hook: an iron crook on a band round the mast, reaching forward
    hz = 1.52
    rr = 0.047 - (0.047 - 0.029) * (hz + 0.2) / 2.756 + 0.002
    b.lathe([(rr, 0.0), (rr + 0.006, 0.005), (rr + 0.006, 0.035), (rr, 0.04)], loc=(0, MY, hz - 0.02), mat="iron",
            segs=12, cap_bottom=False, cap_top=False)
    crook = [(0, MY + rr, hz), (0, MY + 0.14, hz + 0.03), (0, MY + 0.25, hz + 0.1), (0, MY + 0.31, hz + 0.19),
             (0, MY + 0.3, hz + 0.26), (0, MY + 0.25, hz + 0.275), (0, MY + 0.215, hz + 0.245), (0, MY + 0.225, hz + 0.21)]
    b.tube(smooth_path(crook, 3), 0.009, mat="iron", segs=6)
    b.limb((0, MY + rr, hz - 0.14), (0, MY + 0.17, hz + 0.045), 0.006, mat="iron", segs=5)     # its stay

    # ---- oars on the thwarts, rowlocks on the gunwale ------------------------
    oz = 0.25 + 0.024
    oar(b, (0.34, -1.08, oz), (0.27, 1.22, oz + 0.012))
    oar(b, (-0.3, -1.02, oz), (-0.3, 1.27, oz + 0.012))
    for sx in (1, -1):
        y0 = -0.42
        sc = sec(y0)
        base = Vector((sx * (sc.hb - 0.004), y0, sc.g + 0.025))
        b.box((0.07, 0.24, 0.03), base + Vector((0, 0, 0.012)), mat="rail", bevel=0.008, grain="y")
        top = base + Vector((0, 0, 0.027))
        b.cyl(0.02, 0.008, loc=top + Vector((0, 0, 0.003)), mat="iron", segs=8, bevel=0.002)
        b.limb(top, top + Vector((0, 0, 0.035)), 0.009, mat="iron", segs=6)
        u = [(top.x, top.y + 0.034 * math.cos(a), top.z + 0.068 - 0.034 * math.sin(a)) for a in
             [math.pi * e / 6 for e in range(7)]]
        u = [(top.x, top.y + 0.038, top.z + 0.115)] + u + [(top.x, top.y - 0.038, top.z + 0.115)]
        b.tube(u, 0.0075, mat="iron", segs=6)

    # ---- gear: rope coil and net with cork floats aft, fish box amidships, anchor forward, bucket
    cx, cy = 0.27, -1.16
    zr = ZF + 0.017
    coil = spiral_coil(0.165, 0.075, zr, 2.6, steps=14, start=1.0) + \
        [Vector((p.x, p.y, p.z)) for p in spiral_coil(0.09, 0.145, zr + 0.03, 1.8, steps=14, start=1.0 + 2.6 * 2 * math.pi)]
    coil = [Vector((cx + p.x * 0.92, cy + p.y, p.z)) for p in coil]
    coil += [Vector((cx - 0.1, cy + 0.16, zr + 0.035)), Vector((cx - 0.16, cy + 0.27, zr + 0.004)),
             Vector((cx - 0.1, cy + 0.4, zr))]
    b.rope(coil, r=0.016, mat="rope", segs=6)
    # the net: a heap against the port side, its headline and corks on top
    nx, ny, nz = -0.24, -1.1, ZF + 0.07
    b.blob(0.25, loc=(nx, ny, nz), mat="net", subdiv=3, scale=(1.0, 1.2, 0.5), noise=0.22, noise_scale=1.6,
           flatten_below=ZF + 0.002)
    b.blob(0.13, loc=(nx - 0.02, ny + 0.36, ZF + 0.04), mat="net", subdiv=2, scale=(1.3, 1.0, 0.45), noise=0.25,
           noise_scale=1.8, flatten_below=ZF + 0.002)
    head = []
    for e in range(13):
        a = math.radians(-60 + 300 * e / 12)
        rr = 0.19 - 0.008 * e
        head.append(Vector((nx + rr * math.cos(a), ny + rr * 1.15 * math.sin(a) + 0.02,
                            nz + 0.075 + 0.045 * (e / 12) + 0.012 * math.sin(3 * a))))
    head = smooth_path(head, 2)
    b.rope(head, r=0.008, mat="line", segs=5)
    for e in range(2, len(head) - 1, 3):
        d = (head[e + 1] - head[e - 1]).normalized()
        b.lathe([(0.012, -0.022), (0.036, -0.014), (0.04, 0.0), (0.036, 0.014), (0.012, 0.022)], mat="cork", segs=8,
                matrix=K.axis_frame(head[e], head[e] + d))
    # fish box with the catch on ice
    fb = K.T((-0.02, -0.3, ZF), (0, 0, 14))
    bx, by, bh = 0.52, 0.36, 0.2
    b.box((bx - 0.03, by - 0.03, 0.016), mat="floor", matrix=fb @ K.T((0, 0, 0.008)), bevel=0)
    for sxx in (-1, 1):
        for q in range(2):
            b.box((bx, 0.016, 0.085), mat="thwart", matrix=fb @ K.T((0, sxx * (by / 2 - 0.008), 0.05 + q * 0.1)),
                  bevel=0.004, grain="x")
            b.box((0.016, by - 0.034, 0.085), mat="thwart", matrix=fb @ K.T((sxx * (bx / 2 - 0.008), 0, 0.05 + q * 0.1)),
                  bevel=0.004, grain="y")
        for syy in (-1, 1):
            b.box((0.03, 0.03, bh), mat="oak", matrix=fb @ K.T((sxx * (bx / 2 - 0.03), syy * (by / 2 - 0.03), bh / 2)),
                  bevel=0.004, grain="z")
    ice = b.box((bx - 0.036, by - 0.036, 0.04), mat="ice", matrix=fb @ K.T((0, 0, 0.125)), bevel=0.01, jitter=0.012)
    fishes = [(-0.15, -0.06, 8, 0.0), (-0.02, 0.05, -14, 0.004), (0.11, -0.04, 20, 0.0), (0.05, -0.09, -5, 0.012),
              (-0.1, 0.07, 30, 0.01), (0.16, 0.07, -24, 0.006), (0.0, 0.0, 12, 0.022)]
    for fx, fy, fa, fz in fishes:
        m = fb @ K.T((fx, fy, 0.158 + fz), (rnd.uniform(-10, 10), 90, fa + 90), (0.5, 1.0, 1.0))
        b.lathe([(0.0, 0.0), (0.02, 0.018), (0.034, 0.06), (0.034, 0.11), (0.022, 0.165), (0.008, 0.2), (0.03, 0.24),
                 (0.0, 0.232)], mat="fish", segs=6, matrix=m @ Matrix.Translation((0, 0, -0.12)))
    # a fisherman's anchor stowed flat forward, its warp led aft
    az = ZF + 0.02
    a0, a1 = Vector((0.05, 0.64, az)), Vector((-0.02, 1.1, az + 0.004))
    ad = (a1 - a0).normalized()
    aside = Vector((ad.y, -ad.x, 0))
    b.limb(a0, a1, 0.014, 0.018, mat="iron", segs=8)
    arms = [a1 + ad * (0.02 - 0.15 * (1 - math.cos(a))) + aside * (0.19 * math.sin(a)) for a in
            [math.radians(-78 + 156 * e / 10) for e in range(11)]]
    b.tube(arms, [0.011] + [0.014] * 9 + [0.011], mat="iron", segs=6)
    for end, sgn in ((arms[0], -1), (arms[-1], 1)):
        fl = [end + aside * (sgn * 0.02) - ad * 0.055, end - aside * (sgn * 0.035) - ad * 0.035,
              end + aside * (sgn * 0.012) + ad * 0.03]
        allp = [q + Vector((0, 0, 0.006)) for q in fl] + [q - Vector((0, 0, 0.006)) for q in fl]
        b.poly(allp, [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)], mat="iron")
    b.limb(a0 + ad * 0.05 + aside * 0.03 - ad * 0.2, a0 + ad * 0.05 + aside * 0.03 + ad * 0.2, 0.011, mat="iron", segs=6)
    for e in (-0.2, 0.2):
        b.sphere(0.02, loc=a0 + ad * (0.05 + e) + aside * 0.03, mat="iron", segs=8, rings=5)
    b.torus(0.032, 0.007, matrix=K.T(a0 - ad * 0.03, (0, 0, 0)), mat="iron", segs=12, tube=5)
    warp = [a0 - ad * 0.06, Vector((0.16, 0.5, ZF + 0.012)), Vector((0.2, 0.33, ZF + 0.012)),
            Vector((0.12, 0.2, ZF + 0.012)), Vector((0.2, 0.08, ZF + 0.012)), Vector((0.3, -0.02, ZF + 0.012))]
    b.rope(smooth_path(warp, 3), r=0.011, mat="line", segs=5)
    # a bucket by the stern sheets
    bm_ = K.T((0.36, -0.72, ZF), (0, 0, 30))
    b.lathe([(0.085, 0.0), (0.105, 0.2), (0.094, 0.2), (0.078, 0.02), (0.0, 0.02)], mat="thwart", segs=12, matrix=bm_)
    for zz in (0.045, 0.15):
        rr = 0.085 + 0.02 * zz / 0.2 + 0.001
        b.lathe([(rr, zz - 0.012), (rr + 0.004, zz - 0.008), (rr + 0.004, zz + 0.008), (rr, zz + 0.012)], mat="iron",
                segs=12, matrix=bm_, cap_bottom=False, cap_top=False)
    hb_ = [bm_ @ Vector((0.1 * math.cos(a), 0.03 * math.sin(a) + 0.0, 0.19 + 0.02 * math.sin(a))) for a in
           [math.pi * e / 8 for e in range(9)]]
    b.rope(hb_, r=0.006, mat="line", segs=5)
    # two rope fenders over the side
    for sx, y0 in ((1, 0.62), (-1, -0.78)):
        sc = sec(y0)
        x0 = sx * (sc.hb + T_PL + 0.062)
        b.lathe([(0.018, 0.0), (0.05, 0.02), (0.056, 0.07), (0.056, 0.16), (0.05, 0.21), (0.018, 0.23)], mat="rope",
                segs=10, loc=(x0, y0, sc.g - 0.36))
        b.rope([(x0, y0, sc.g - 0.14), (sx * (sc.hb + 0.045), y0, sc.g - 0.01), (sx * (sc.hb + 0.01), y0, sc.g + 0.03),
                (sx * (sc.hb - 0.05), y0, sc.g + 0.012), (sx * (sc.hb - 0.055), y0, sc.g - 0.03)], r=0.007,
               mat="line", segs=5)

    # the waterline: a dark, slimy band where the paint meets the water
    def scum(g):
        x_, y_, z_ = g.xyz(g.objpos())
        zz = g.add(z_, g.mul(g.sub(g.noise(g.objpos(), 5.0, 4, 0.6), 0.5), 0.05))
        return g.mul(band(g, zz, -0.035, 0.03, 0.012), 0.75)

    overlay(paint_out, scum, darken=(0.45, 0.5, 0.42, 1.0), rough=0.5)
    M.view = (0.75, 0.75, 0.6)
    return M


# --------------------------------------------------------------------------
# buoy
# --------------------------------------------------------------------------


def build_buoy():
    """A channel buoy, 1.73 m overall (1.38 above the water): a riveted steel float in red
    with a white band and top, a rope fender round its belly, an iron cage carrying a red
    topmark can, lifting eyes and a mooring chain. Origin at the waterline; 0.35 m of the
    float is below it. It rolls and pitches about its origin."""
    M = K.Model("buoy", tex=1024, bevel=0.005, ground=None, ao_dist=0.4)

    def waterline(mat, top=0.07):
        """Weed and slime from the water up to a ragged line, salt streaks above it."""
        def weed(g):
            x, y, z = g.xyz(g.objpos())
            zz = g.add(z, g.mul(g.sub(g.noise(g.objpos(), 6.0, 4, 0.6), 0.5), 0.09))
            return g.inv(g.maprange(zz, top - 0.07, top, smooth=True))

        def weed_col(g):
            return g.mix(g.noise(g.objpos(), 30.0, 3, 0.6), K.col("#141d12"), K.col("#33421f"))

        def salt(g):
            x, y, z = g.xyz(g.objpos())
            n = g.noise(g.mapping(g.objpos(), scale=(14.0, 14.0, 1.2)), 1.0, 4, 0.6)
            up = g.mul(g.maprange(z, top, top + 0.1, smooth=True), g.inv(g.maprange(z, 0.2, 0.42, smooth=True)))
            return g.mul(g.mul(g.maprange(n, 0.52, 0.7, smooth=True), up), 0.45)

        overlay(mat, salt, color="#c9c4b4", rough=0.85)
        overlay(mat, weed, color=weed_col, rough=0.4, metal=0.0)
        return mat

    def steel_paint(color, chips=0.3):
        return K.surface(color, color2=K.scale_col(color, 0.78), mottle=0.5, mottle_scale=6.0, tone=0.05,
                         wear=chips, wear_color="#3a2a22", wear_scale=9.0, rust=0.5, rust_scale=7.0,
                         dirt=0.7, rough=0.5, rough_var=0.2, metal=0.0, bump=0.25, bump_scale=60.0,
                         coords="object", name=K._name("steelpaint"))

    M.mat("red", waterline(steel_paint("#b23a2a")))
    M.mat("white", steel_paint("#d9d5c8", chips=0.22))
    M.mat("can", steel_paint("#b23a2a", chips=0.18))
    M.mat("iron", K.iron(rust=0.75, rough=0.55))
    M.mat("fend", laid_rope("#8f7a58", r=0.034))
    M.mat("rope", K.rope_mat("#8f7a58"))
    M.mat("glass", K.surface("#28343a", mottle=0.2, rough=0.18, dirt=0.4, bump=0.0))
    M.mat("brass", K.brass(tarnish=0.7))
    b = M.body
    SEG = 28

    # ---- float: a red hull, a white shoulder band, a red deck cone --------------
    hull = [(0.0, -0.35), (0.12, -0.345), (0.26, -0.315), (0.36, -0.25), (0.435, -0.14), (0.468, -0.02),
            (0.474, 0.08), (0.462, 0.17), (0.43, 0.25)]
    b.lathe(hull, mat="red", segs=SEG, cap_bottom=False, cap_top=False)
    b.lathe([(0.43, 0.25), (0.39, 0.315), (0.335, 0.365)], mat="white", segs=SEG, cap_bottom=False, cap_top=False)
    b.lathe([(0.335, 0.365), (0.24, 0.41), (0.13, 0.44), (0.105, 0.445)], mat="red", segs=SEG, cap_bottom=False,
            cap_top=False)
    # plate seams: riveted lap straps round the belly and up the sides
    def hull_r(z):
        for (r0, z0), (r1, z1) in zip(hull, hull[1:]):
            if z0 <= z <= z1:
                return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
        return hull[-1][0]

    for zc in (-0.2, 0.2):
        r_ = hull_r(zc)
        b.lathe([(hull_r(zc - 0.022) + 0.001, zc - 0.022), (r_ + 0.006, zc - 0.016), (r_ + 0.006, zc + 0.016),
                 (hull_r(zc + 0.022) + 0.001, zc + 0.022)], mat="red", segs=SEG, cap_bottom=False, cap_top=False)
        for i in range(SEG):
            a = 2 * math.pi * (i + 0.5) / SEG
            n = Vector((math.cos(a), math.sin(a), 0.0))
            stud(b, n * (r_ + 0.006) + Vector((0, 0, zc)), n, r=0.009, h=0.005, mat="red")
    for k in range(4):
        a = math.radians(45 + 90 * k)
        n = Vector((math.cos(a), math.sin(a), 0.0))
        side = Vector((-math.sin(a), math.cos(a), 0.0))
        zs = [-0.17, -0.1, -0.03, 0.04, 0.11, 0.17]
        pts = [n * (hull_r(z) + 0.004) + Vector((0, 0, z)) for z in zs]
        sweep(b, pts, [side] * len(pts), [n] * len(pts), 0.04, 0.006, "red", chamfer=0.002)
        for z in zs[1:-1]:
            stud(b, n * (hull_r(z) + 0.007) + Vector((0, 0, z)), n, r=0.008, h=0.005, mat="red")
    # ---- rope fender round the belly, lashed through four iron eyes ------------
    zf, rf = 0.085, 0.034
    b.torus(0.474 + rf * 0.8, rf, loc=(0, 0, zf), mat="fend", segs=40, tube=10)
    for k in range(4):
        a = math.radians(90 * k)
        m = K.T((0, 0, 0), (0, 0, math.degrees(a)))
        b.torus(rf + 0.012, 0.008, mat="iron", segs=14, tube=5,
                matrix=m @ K.T((0.474 + rf * 0.8, 0, zf), (90, 0, 0)))
    # ---- deck collar and the lifting eyes ---------------------------------------
    b.lathe([(0.13, 0.43), (0.135, 0.445), (0.135, 0.47), (0.12, 0.482), (0.0, 0.486)], mat="iron", segs=20,
            cap_bottom=False)
    for i in range(8):
        a = 2 * math.pi * i / 8
        stud(b, (0.118 * math.cos(a), 0.118 * math.sin(a), 0.48), (0, 0, 1), r=0.01, h=0.007)
    for k in range(2):
        a = math.radians(60 + 180 * k)
        c, s = math.cos(a), math.sin(a)
        rr = 0.365
        base = Vector((rr * c, rr * s, 0.345))
        up = Vector((-c * 0.5, -s * 0.5, 1.0)).normalized()
        b.box((0.09, 0.07, 0.012), mat="iron", bevel=0.003,
              matrix=frame(base + up * 0.004, Vector((-s, c, 0)), up.cross(Vector((-s, c, 0))), up))
        b.torus(0.036, 0.009, mat="iron", segs=14, tube=6,
                matrix=frame(base + up * 0.04, Vector((-s, c, 0)), up, Vector((c, s, 0))))
    # ---- cage: three flat-bar legs, two hoops, a platform ------------------------
    foot_r, top_r, z0, z1 = 0.255, 0.085, 0.4, 1.1
    for k in range(3):
        a = math.radians(30 + 120 * k)
        c, s = math.cos(a), math.sin(a)
        n = Vector((c, s, 0.0))
        side = Vector((-s, c, 0.0))
        pts = [n * (foot_r + 0.035) + Vector((0, 0, z0 + 0.004)), n * foot_r + Vector((0, 0, z0 + 0.02))]
        for t in (0.25, 0.5, 0.75, 1.0):
            pts.append(n * (foot_r + (top_r - foot_r) * t) + Vector((0, 0, z0 + 0.02 + (z1 - z0 - 0.02) * t)))
        sweep(b, pts, [side] * len(pts), [n] * len(pts), 0.036, 0.012, "iron", chamfer=0.002)
        fp = n * (foot_r + 0.02) + Vector((0, 0, z0 + 0.012))
        stud(b, fp + side * 0.0 + Vector((0, 0, 0.004)), (-c * 0.4, -s * 0.4, 1.0), r=0.011, h=0.008)
    for zc, w in ((0.66, 0.03), (0.9, 0.026)):
        t = (zc - z0 - 0.02) / (z1 - z0 - 0.02)
        rr = foot_r + (top_r - foot_r) * t + 0.008
        b.lathe([(rr, zc - w / 2), (rr + 0.007, zc - w / 2 + 0.003), (rr + 0.007, zc + w / 2 - 0.003),
                 (rr, zc + w / 2), (rr - 0.004, zc + w / 2 - 0.003), (rr - 0.004, zc - w / 2 + 0.003),
                 (rr, zc - w / 2)], mat="iron", segs=20, cap_bottom=False, cap_top=False)
        for k in range(3):
            a = math.radians(30 + 120 * k)
            n = Vector((math.cos(a), math.sin(a), 0.0))
            stud(b, n * (rr + 0.007) + Vector((0, 0, zc)), n, r=0.008, h=0.006)
    b.cyl(top_r + 0.03, 0.016, loc=(0, 0, z1 + 0.004), mat="iron", segs=16, bevel=0.003)
    # ---- a small lens lantern inside the cage (dark: the buoy is unlit) ---------
    b.lathe([(0.06, 0.486), (0.066, 0.5), (0.066, 0.53), (0.05, 0.54)], mat="brass", segs=16, cap_bottom=False,
            cap_top=False)
    b.lathe([(0.047, 0.538), (0.054, 0.56), (0.056, 0.6), (0.054, 0.64), (0.047, 0.662)], mat="glass", segs=16,
            cap_bottom=False, cap_top=False)
    b.lathe([(0.05, 0.66), (0.066, 0.668), (0.062, 0.684), (0.03, 0.712), (0.012, 0.72), (0.012, 0.74),
             (0.0, 0.745)], mat="brass", segs=16, cap_bottom=False)
    for k in range(3):
        a = math.radians(90 + 120 * k)
        b.limb((0.058 * math.cos(a), 0.058 * math.sin(a), 0.538), (0.058 * math.cos(a), 0.058 * math.sin(a), 0.664),
               0.005, mat="brass", segs=5)
    # ---- topmark: a red can with a rolled rim, an iron cone cap and finial ------
    zc0 = z1 + 0.012
    b.lathe([(0.0, zc0), (0.098, zc0), (0.104, zc0 + 0.008), (0.104, zc0 + 0.02), (0.098, zc0 + 0.026),
             (0.098, zc0 + 0.1), (0.104, zc0 + 0.106), (0.104, zc0 + 0.118), (0.098, zc0 + 0.124)], mat="can",
            segs=20, cap_bottom=False, cap_top=False)
    b.lathe([(0.112, zc0 + 0.12), (0.116, zc0 + 0.127), (0.07, zc0 + 0.2), (0.022, zc0 + 0.248),
             (0.016, zc0 + 0.256), (0.016, zc0 + 0.262), (0.0, zc0 + 0.268)], mat="iron", segs=20, cap_bottom=True)
    # ---- mooring: an eye under the keel and a chain into the deep ----------------
    b.lathe([(0.0, -0.385), (0.03, -0.38), (0.045, -0.352), (0.06, -0.34)], mat="iron", segs=12, cap_top=False)
    b.torus(0.038, 0.011, loc=(0, 0, -0.412), rot=(90, 0, 0), mat="iron", segs=14, tube=6)
    # a tarred painter coiled over one lifting eye, its end trailing down the side
    a = math.radians(60)
    c, s = math.cos(a), math.sin(a)
    pts = []
    for i, (rr, z) in enumerate(((0.35, 0.375), (0.395, 0.335), (0.432, 0.275), (0.458, 0.2), (0.476, 0.135))):
        aa = a + math.radians(4 * i)
        pts.append(((rr + 0.014) * math.cos(aa), (rr + 0.014) * math.sin(aa), z))
    b.rope(smooth_path(pts, 3), r=0.011, mat="rope", segs=6)
    M.view = (0.6, 1.0, 0.45)
    return M


BUILDERS = {
    "barrel": build_barrel,
    "crate": build_crate,
    "rope_coil": build_rope_coil,
    "boat": build_boat,
    "buoy": build_buoy,
}
