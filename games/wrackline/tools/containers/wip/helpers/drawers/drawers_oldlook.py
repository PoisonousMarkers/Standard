"""Two chests of drawers: the steel one of a workshop and the one a ship keeps its charts in. The top drawer comes out."""
from PIL import Image, ImageDraw, ImageFilter

import box as B
from box import *

GREEN = paint("bottle", "#101C16", rough=.44, wear=.05, rust=.30, dirt=.36, fade=.12, primer="#2A2A25", patches=.2)
# Less than no wear: the chips are drawn as metal of its own, see rubbed(); specks of white along every edge would drown it.
RAIL = paint("bottle_rail", "#101C16", rough=.40, wear=-.35, rust=.12, dirt=.28, fade=.05, primer="#30312D", patches=.15)
GREY = paint("drawer_grey", "#2E3330", rough=.5, wear=.02, rust=.0, dirt=.6, fade=0, primer="#241B13", patches=.2)
BENCH = wood("bench", "#3B2B19", rough=.80, grey=0, stain=1.0, wear=.35, dirt=.22, bump=.6)
NOTCH = wood("bench_notch", "#38271A", rough=.86, grey=0, stain=.2, wear=0, dirt=.12, bump=.5)
# Varnish that stood in the damp for years: dull, greyed, less of its red.
OAK = wood("varnish", "#1B140D", rough=.35, grey=.0, stain=.35, wear=.12, dirt=.14, bump=.18, even=True)
PANEL = wood("varnish_panel", "#18120C", rough=.36, grey=.0, stain=.25, wear=.25, dirt=.14, bump=.05, even=True)
MOULD = wood("varnish_mould", "#1B140D", rough=.38, grey=.08, stain=.35, wear=0, dirt=.12, bump=.12, even=True)
OAK_TOP = wood("varnish_top", "#1F160E", rough=.50, grey=.12, stain=.6, wear=.10, dirt=.15, bump=.16, even=True)
FOOT = wood("varnish_foot", "#1A130D", rough=.52, grey=.0, stain=.22, wear=.25, dirt=.16, bump=.30, even=True)
VENEER = wood("veneer", "#1D150D", rough=.62, grey=0, stain=0, wear=.3, dirt=.04, bump=.3, even=True)
GROUND = wood("under_veneer", "#6A5638", rough=.92, grey=.1, stain=.15, wear=0, dirt=.15, bump=.9)
SIDES = wood("drawer_wood", "#54432D", rough=.72, grey=.10, stain=.3, wear=.3, dirt=.5, bump=.45)
LIB["brass_old"] = dict(kind="bare", col="#41372A", rough=.55, rust=0, dirt=.85)
LIB["brass_low"] = dict(kind="bare", col="#40372A", rough=.50, rust=0, dirt=.35)
for _k, _c, _r, _d in (("a", "#4D4331", .50, .75), ("b", "#3F3728", .57, .85), ("c", "#322B21", .66, .95), ("d", "#483E2D", .60, 1.0)):
    LIB["cup_" + _k] = dict(kind="bare", col=_c, rough=_r, rust=0, dirt=_d)
LIB["verdigris"] = dict(kind="soft", col="#283A2E", rough=.95, grain=.0015, bump=.5, dirt=.25)
LIB["handled"] = dict(kind="bare", col="#63625F", rough=.31, rust=.10, dirt=.25)      # steel that hands have rubbed bare
LIB["tarnish"] = dict(kind="bare", col="#2B2823", rough=.52, rust=.25, dirt=.2)       # its rim, where fingers seldom come: brown and dull
LIB["lock"] = dict(kind="bare", col="#55575A", rough=.38, rust=.05, dirt=.5)
LIB["pipe"] = dict(kind="bare", col="#4B4C4A", rough=.45, rust=.35, dirt=.5)
LIB["ribbed"] = dict(kind="soft", col="#1C1D1C", rough=.78, dirt=.55)
LIB["tyre"] = dict(kind="soft", col="#161716", rough=.80, dirt=.35)
LIB["rag_oily"] = dict(kind="soft", col="#4A3A33", rough=.92, grain=.0025, bump=.6, dirt=.5)
LIB["chart"] = dict(kind="soft", col="#85764F", rough=.86, grain=.0015, bump=.12, dirt=.35)
LIB["card"] = dict(kind="soft", col="#4A3E28", rough=.9, dirt=.5)


# ------------------------------------------------------------------------------------------------ helpers
def rounded(path, r, k=3):
    """The path with its corners bent round, as a press bends sheet."""
    P = [Vector((*p, 0)) for p in path]
    out = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]):
        u, w = (a - b), (c - b)
        q = min(r, u.length * .48, w.length * .48)
        s, e = b + u.normalized() * q, b + w.normalized() * q
        out += [s.lerp(b, t).lerp(b.lerp(e, t), t) for t in (i / k for i in range(k + 1))]
    return [(p.x, p.y) for p in out + [P[-1]]]


def sheet(path, t, width, material, axis="x", at=0.0, r=.003, k=3):
    """Folded sheet: a section drawn as one line, given the thickness t (to its left) and drawn out along an axis."""
    P = [Vector((*p, 0)) for p in rounded(path, r, k)]
    left = []
    for i, p in enumerate(P):
        a, b = P[max(i - 1, 0)], P[min(i + 1, len(P) - 1)]
        d1, d2 = (p - a).normalized() if i else (b - p).normalized(), (b - p).normalized() if i < len(P) - 1 else (p - a).normalized()
        n1, n2 = Vector((-d1.y, d1.x, 0)), Vector((-d2.y, d2.x, 0))
        m = (n1 + n2).normalized()
        left.append(p + m * t / max(.5, m.dot(n1)))
    return kit.prism([(p.x, p.y) for p in P] + [(p.x, p.y) for p in reversed(left)], width, material, axis=axis, at=at, bevel=0)


def placed(m, fn, *a, **kw):
    """Builds something at the origin and puts it where m says."""
    objs = S.parts[S.current]["objs"]
    n = len(objs)
    fn(*a, **kw)
    for ob in objs[n:]:
        ob.data.transform(m)


def grained(ob, along, own=.6):
    """Gives any solid of wood a grain, as board() does."""
    ob["axis"], ob["own"], ob["shift"] = "xyz".index(along), own, [S.rng.uniform(0, 9) for _ in range(3)]
    return ob


def plank(size, at, material, along="x", own=(.5, .75), **kw):
    """A board of furniture: truer than a crate's, and matched in colour with its neighbours."""
    ob = board(size, at, material, along=along, **{**dict(jitter=.0004, bevel=.0018), **kw})
    ob["own"] = S.rng.uniform(*own)
    return ob


def mould(profile, a, b, out, material, mitre=(1, 1), own=.6):
    """A moulding from a to b. profile: (inwards from the outer edge, height); mitre: the ends that are cut at 45 degrees."""
    a, b, out = Vector(a), Vector(b), Vector(out)
    d = (b - a).normalized()
    bm = bmesh.new()
    rows = [[bm.verts.new(p - out * o + V(0, 0, z) + d * s * o * m) for o, z in profile] for p, s, m in ((a, 1, mitre[0]), (b, -1, mitre[1]))]
    n = len(profile)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((rows[0][i], rows[0][j], rows[1][j], rows[1][i]))
    bm.faces.new(rows[0])
    bm.faces.new(rows[1])
    return grained(kit._finish(bm, material, angle=30), "x" if abs(d.x) > .5 else "y", own)


def tube(pts, r, material, seg=12, res=6):
    """Bent pipe, rounder than cable()."""
    P = [Vector(p) for p in pts]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]):
        out += [.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for t in (i / res for i in range(res))]
    return kit.loft([(p, r, r) for p in out + [P[-2]]], material, seg=seg, axis_up=(.13, .21, 1))


def gone(ob, material, f, lo, hi, step=None, facing=None, sink=0.0):
    """Where f(point) > 0 the surface becomes another material, with a ragged edge: paint rubbed to the steel, veneer off, green on brass.
    Only within lo..hi and on faces that look the way of `facing`. step: how finely f is followed; sink: how much lower it lies."""
    lo, hi = Vector(lo), Vector(hi)
    if "custom_normal" in ob.data.attributes:
        ob.data.attributes.remove(ob.data.attributes["custom_normal"])
    ob.data.materials.append(kit.mat(material))
    bm = bmesh.new()
    bm.from_mesh(ob.data)

    def near():
        out = []
        for q in bm.faces:
            at = [v.co for v in q.verts]
            if (facing is None or q.normal.dot(facing) > .05) and all(min(p[i] for p in at) < hi[i] - 1e-6 and max(p[i] for p in at) > lo[i] + 1e-6 for i in range(3)):
                out.append(q)
        return out
    if step:
        for i in range(3):
            k = max(1, round((hi[i] - lo[i]) / step))
            for n in range(k + 1):
                faces = near()
                geom = list({v for q in faces for v in q.verts}) + list({e for q in faces for e in q.edges}) + faces
                bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-5, plane_co=V(*((lo[i] + (hi[i] - lo[i]) * n / k) if a == i else 0 for a in range(3))), plane_no=V(*(float(a == i) for a in range(3))))
    faces = bmesh.ops.triangulate(bm, faces=near())["faces"]
    val = {v: f(v.co) or -1e-6 for q in faces for v in q.verts}
    for e in {e for q in faces for e in q.edges}:
        a, b = e.verts
        if val[a] * val[b] < 0:
            _, v = bmesh.utils.edge_split(e, a, min(.94, max(.06, val[a] / (val[a] - val[b]))))
            val[v] = 0
    for q in list(faces):
        on = [v for v in q.verts if val[v] == 0]
        if len(on) == 2 and not bm.edges.get(on):
            faces.append(bmesh.utils.face_split(q, *on)[0])
    bare = [q for q in faces if sum(val[v] for v in q.verts) > 0]
    for q in bare:
        q.material_index = len(ob.data.materials) - 1
    if sink:
        down = {v: v.normal.copy() for q in bare for v in q.verts}
        new = bmesh.ops.extrude_face_region(bm, geom=bare)["geom"]
        bmesh.ops.delete(bm, geom=[q for q in bare if q.is_valid], context="FACES")
        n = sum(down.values(), V(0, 0, 0)).normalized()
        bmesh.ops.translate(bm, vec=-n * sink, verts=[v for v in new if v.is_valid and isinstance(v, bmesh.types.BMVert)])
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(3), verts=bm.verts[:], edges=bm.edges[:], delimit={"MATERIAL"})
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.set_sharp_from_angle(angle=math.radians(35))
    return ob


def blobs(draw, r, n, box4, size, value):
    for _ in range(n):
        x, y, q = r.uniform(box4[0], box4[2]), r.uniform(box4[1], box4[3]), r.uniform(.4, 1) * size
        draw.ellipse([x - q, y - q * .7, x + q, y + q * .7], fill=value)


# ------------------------------------------------------------------------------------------------ the workshop's
FRONTS = (.157, [.135, .125, .095, .095, .072, .072, .163], .005)         # from below: where they start, how high each is, the gap


def rows():
    z, out = FRONTS[0], []
    for h in FRONTS[1]:
        out.append((z, z + h))
        z += h + FRONTS[2]
    return out


# Where each drawer is taken hold of, from below: the middle, half the width, how much of the paint is gone.
HELD = ((.07, .12, .62), (-.12, .130, .82), (.05, .145, .95), (-.06, .120, .72), (.15, .115, .66), (-.17, .120, .78), (-.05, .15, 1.15))


def rubbed(i, p):
    """More than 0 where hands have taken the paint off grip i. They come from below and in front: its two bends go first."""
    cx, half, much = HELD[i]
    top = rows()[i][1]
    u = (p.x - cx) / half
    along = 1 - abs(u + .25 * mnoise.noise(V(i * 3.1, 0, p.z * 60))) ** 2.6
    upper, lower = math.hypot(p.y + .273, p.z - top), math.hypot(p.y + .273, p.z - top + .030)
    bend = math.exp(-(upper / .0085) ** 2) + .85 * math.exp(-(lower / .0075) ** 2) + .30 * much
    q = V(p.x * 38, (p.z - p.y) * 75, i * 7.3)
    return along * bend * (.55 + .45 * much) - .50 + .42 * mnoise.noise(q) + .22 * mnoise.noise(q * 3.7) + min(0, along) * 2


def front(i, z0, z1, y=-.247, half=.3115):
    """A drawer's front of folded sheet. Its upper edge is the grip: out, down, and hemmed back so that it doesn't cut."""
    ob = sheet([(y + .016, z0), (y, z0), (y, z1), (y - .026, z1), (y - .026, z1 - .030), (y - .019, z1 - .030), (y - .019, z1 - .022)], .0016, 2 * half, RAIL, r=.004)
    cx, w, _ = HELD[i]
    for m, inwards in (("tarnish", 0), ("handled", .12)):
        gone(ob, m, lambda p: rubbed(i, p) - inwards, (cx - w * 1.2, y - .028, z1 - .0315), (cx + w * 1.2, y - .003, z1 + .001), .0080, V(0, -.7, .7))
    for s in (-1, 1):                                                    # the ends are folded back
        box((.0016, .017, z1 - z0 - .002), (s * (half - .0008), y + .0085, (z0 + z1) / 2), RAIL, bevel=0)
        box((.003, .0245, .027), (s * (half - .0015), y - .0125, z1 - .0155), "rubber", bevel=.0008)
    return ob


# Sawn and chiselled into the bench's front edge for years: where, half the width, how deep, how far in, how much askew.
NOTCHES = ((.264, .013, .0125, .058, .16), (.214, .009, .0080, .036, -.26), (.142, .017, .0145, .044, .08), (-.052, .008, .0070, .062, .28), (-.214, .012, .0105, .034, -.12))


def notches(ob):
    """Presses worn, V-shaped notches into the edge: their lips are round, their bottoms are not."""
    ob.data.attributes.remove(ob.data.attributes["custom_normal"])
    ob.data.materials.append(kit.mat(NOTCH))
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for x0, w, dp, L, skew in NOTCHES:
        lo, hi = V(x0 - w * 1.3 + min(0, skew * L), -.2515, 1.0505 - dp - .004), V(x0 + w * 1.3 + max(0, skew * L), -.250 + L, 1.0520)
        k = 8
        planes = [(0, lo.x + (hi.x - lo.x) * i / k) for i in range(k + 1)] + [(1, -.250 + L * t) for t in (.04, .15, .32, .55, .80, 1)] + [(2, lo.z), (2, lo.z + dp * .5)]
        for axis, at in planes:
            faces = [f for f in bm.faces if all(min(v.co[i] for v in f.verts) < hi[i] and max(v.co[i] for v in f.verts) > lo[i] for i in range(3))]
            geom = list({v for f in faces for v in f.verts}) + list({e for f in faces for e in f.edges}) + faces
            bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-5, plane_co=V(*(at if i == axis else 0 for i in range(3))), plane_no=V(*(float(i == axis) for i in range(3))))

    def deep(p):
        h = 0
        for x0, w, dp, L, skew in NOTCHES:
            t = max(0, p.y + .250)
            v = max(0, 1 - abs(p.x - x0 - skew * t) / w * (1 + .5 * t / L))
            h = max(h, dp * 1.12 * v * v / (v + .12) * max(0, 1 - t / L) ** .8)
        return h
    was = {v: deep(v.co) for v in bm.verts if v.co.z > 1.0505 - .020 and v.co.y < -.18}
    for v, h in was.items():
        if h > 0 and v.co.z > 1.050 - h:
            v.co.y += h * .22 * max(0, 1 - (v.co.y + .250) / .012)       # the corner at the front is gone too
            v.co.z = 1.050 - h
    for f in bm.faces:
        if f.normal.z > .2 and sum(was.get(v, 0) for v in f.verts) / len(f.verts) > .0016:
            f.material_index = 1
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=bm.edges[:])
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1), verts=bm.verts[:], edges=bm.edges[:], delimit={"MATERIAL"})
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if any(was.get(v, 0) for v in f.verts)])
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.set_sharp_from_angle(angle=math.radians(48))


def castor(brake):
    r = .047
    lathe([(r * .60, -.012), (r * .86, -.0135), (r * .97, -.010), (r, -.004), (r, .004), (r * .97, .010), (r * .86, .0135), (r * .60, .012)], (0, .018, r), (1, 0, 0), "tyre", seg=22, angle=50)
    lathe([(0, -.013), (r * .22, -.013), (r * .26, -.008), (r * .58, -.008), (r * .62, -.0125), (r * .62, .0125), (r * .58, .008), (r * .26, .008), (r * .22, .013), (0, .013)], (0, .018, r), (1, 0, 0), "zinc", seg=20, angle=40)
    for s in (-1, 1):
        prism([(.018 - .012, r - .010), (.018 + .012, r - .010), (.030, r + .014), (.022, .104), (-.026, .104), (-.020, .090)], .0028, "zinc", at=s * .0185, bevel=.0006)
        bolt((s * .0199, .018, r), (s, 0, 0), .0065, stains=None)
    box((.040, .050, .003), (0, -.001, .1045), "zinc", bevel=.0008)
    lathe([(.021, 0), (.024, .003), (.024, .008), (.020, .011)], (0, 0, .106), (0, 0, 1), "zinc", seg=20)
    box((.074, .074, .0035), (0, 0, .1185), "zinc", bevel=.001)
    for x in (-.028, .028):
        for y in (-.028, .028):
            rod((x, y, .112), (x, y, .117), .0055, "iron", seg=6)
    if brake:
        prism([(.030, .096), (.062, .088), (.071, .080), (.072, .083), (.063, .092), (.030, .100)], .030, "iron", bevel=.0008)


def tool_drawers():
    """0.70 x 1.05 x 0.50. Sheet steel on four castors, seven drawers, a bench top that has had a vice on it."""
    r = S.rng
    base, top, t = .122, 1.010, .0025
    part("body")
    for s in (-1, 1):                                                    # each side with its front post is one folded sheet
        path = [(s * .327, .247), (s * .335, .247), (s * .335, -.250), (s * .3145, -.250), (s * .3145, -.226), (s * .3190, -.226)]
        ob = sheet(path, t * s, top - base, GREEN, axis="z", at=(base + top) / 2, r=.005)
        grid(ob, .10)
        buckle(ob, .0007, .3)
        panels = [plate(.35, h, .010, (s * .3375, .012, z), GREEN, "+x" if s > 0 else "-x", corner=.022, bevel=0) for z, h in ((.335, .33), (.700, .33))]
        for p in panels:                                                 # pressed out so that the sheet stays stiff
            finish(p, .0065, seg=2)
            grid(p, .05)
        for at, rr, dd in (((s * .3375, -.06, .30), .15, .006), ((s * .3375, .08, .64), .13, .004 if s > 0 else .008), ((s * .335, -.245, .20), .05, .004)):
            for o in (ob, *panels):
                dent(o, at, rr, dd, (s, 0, 0))
        for z in (.15, .52, .885):                                       # spot welds hold the inner frame
            for y in (-.215, .225):
                rivet((s * .3352, y, z), (s, 0, 0), .0035, GREEN, None)
    box((.660, .0022, top - base), (0, .2455, (top + base) / 2), GREEN, bevel=0)
    box((.664, .490, .003), (0, 0, base + .0015), GREEN, bevel=0)
    sheet([(-.215, base), (-.2485, base), (-.2485, .152), (-.215, .152)], .002, .628, GREEN, r=.004)
    sheet([(-.222, .947), (-.2485, .947), (-.2485, top + .002)], .002, .628, GREEN, r=.003)
    box((.632, .004, .034), (0, -.2175, .9485), "slot", bevel=0)         # closes the gap over the top drawer; its back passes below
    box((.626, .002, .640), (0, -.222, .467), "slot", bevel=0)           # the dark between the lower fronts
    box((.638, .470, .002), (0, .008, .783), GREY, bevel=0)              # what one looks down on behind the top drawer
    for s in (-1, 1):                                                    # its slides, the half that stays: a channel with the balls in it
        sheet([(s * .3035, .834), (s * .3135, .834), (s * .3135, .876), (s * .3035, .876)], .0012 * s, .455, "zinc", axis="y", at=-.004, r=.002)

    z0 = rows()
    for i, (a, b) in enumerate(z0[:-1]):
        n = len(S.parts["body"]["objs"])
        ob = front(i, a, b)
        out = {1: .009, 4: .004}.get(i, 0)                               # two that nobody pushed home
        if i == 1:
            grid(ob, .085)
            dent(ob, (.12, -.247, .37), .10, .006, (0, -1, 0))
        for o in S.parts["body"]["objs"][n:]:
            o.data.transform(Matrix.Translation((0, -out, 0)))

    for x in (-.283, .283):
        for y, turn in ((-.185, r.uniform(-60, 60)), (.185, r.uniform(-20, 20))):
            placed(Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.radians(turn), 4, "Z"), castor, y < 0)

    # One lock for all the drawers. Its key is still in it, and the tag hangs from that.
    lx, lz = .235, .979
    lathe([(.0135, 0), (.0135, .0025), (.012, .004), (.0095, .004), (.0095, .003), (0, .003)], (lx, -.2492, lz), (0, -1, 0), "lock", seg=24, angle=40)
    box((.0030, .0165, .0062), (lx, -.2600, lz), "lock", rot=(0, 18, 0), bevel=.0006)
    lathe([(.0056, -.0011), (.0112, -.0011), (.0118, 0), (.0112, .0011), (.0056, .0011), (.0056, -.0011)], (lx, -.2790, lz), (math.cos(math.radians(18)), 0, -math.sin(math.radians(18))), "lock", seg=20, angle=50)
    k = V(lx, -.2790, lz)
    seal(k, turn=7, loop=[k + V(-.0045, -.003, -.012), k + V(-.0040, 0, -.0040), k + V(.0040, 0, -.0040), k + V(.0045, -.003, -.012)])

    # The bench top. Four boards; the vice stood at the right, its jaws and many a saw have been at the front edge.
    y = -.250
    for i, w in enumerate((.130, .122, .126, .122)):
        ob = plank((.700, w, .040), (0, y + w / 2, 1.030), BENCH, own=(.35, .85), jitter=0, bevel=0 if not i else .0010)
        if not i:
            keep = {k: ob[k] for k in ("grain", "axis", "own", "shift")}
            cut(ob, *[kit.ball((x, -.254, 1.053), q, BENCH, scale=(1.5, .7, .6), seg=10) for x, q in ((.085, .010), (-.145, .013), (-.325, .017))], bevel=.0018)
            for k, v in keep.items():
                ob[k] = v
            notches(ob)
        y += w
    for x in (.135, .255):                                               # where the vice was bolted down
        for yy in (-.185, -.075):
            disc((x, yy, 1.0502), (0, 0, 1), .0062, .0012, "slot", seg=14, bevel=0)
            drip((x, yy, 1.050), (0, 0, 1), .007, "wood")

    # A pipe to push it by, and on the left a strip for the screwdrivers that are gone.
    hz = .940
    tube([(.336, -.165, hz), (.362, -.163, hz), (.381, -.145, hz), (.384, -.10, hz), (.384, .10, hz), (.381, .145, hz), (.362, .163, hz), (.336, .165, hz)], .0095, "pipe", seg=10, res=4)
    rod((.384, -.085, hz), (.384, .085, hz), .0128, "rubber", seg=16, bevel=.002)
    for yy in (-.165, .165):
        lathe([(.024, 0), (.024, .0028), (.0135, .004), (.0125, .010)], (.3352, yy, hz), (1, 0, 0), "zinc", seg=20, angle=40)
        for a in (-.0165, .0165):
            bolt((.338, yy, hz + a), (1, 0, 0), .0042)
    st = sheet([(-.3345, .955), (-.3375, .955), (-.3375, .925), (-.378, .925), (-.378, .917)], .0022, .34, GREEN, axis="y", at=.01, r=.002, k=2)
    cut(st, *[kit.rod((-.358, -.13 + i * .035, .90), (-.358, -.13 + i * .035, .94), .0085 if i % 3 else .011, GREEN, seg=14) for i in range(9)], bevel=0)
    for yy in (-.13, .15):
        bolt((-.3375, yy, .942), (-1, 0, 0), .0045)

    part("drawer")
    a, b = z0[-1]
    front(6, a + .0015, b - .001)
    lo, hi, back = .800, .930, .200
    box((.590, .430, .0015), (0, -.016, .8035), GREY, bevel=0)
    for s in (-1, 1):
        sheet([(s * .2900, .8035), (s * .2965, .8035), (s * .2965, hi), (s * .2905, hi), (s * .2905, hi - .008)], .0014 * s, .445, GREY, axis="y", at=-.0235, r=.002, k=2)
        # The half of the slide that comes out with it, with its stops and screws.
        sheet([(s * .2985, .838), (s * .3085, .838), (s * .3085, .842), (s * .3020, .842), (s * .3020, .868), (s * .3085, .868), (s * .3085, .872), (s * .2985, .872)], .0010 * s, .440, "steel", axis="y", at=-.018, r=.001, k=1)
        for yy in (-.19, -.03, .14):
            rivet((s * .3022, yy, .855), (s, 0, 0), .0042, "zinc", None)
        for yy in (-.11, .06):
            disc((s * .3022, yy, .855), (1, 0, 0), .0042, .0008, "slot", seg=12, bevel=0)
        box((.007, .012, .020), (s * .3045, .188, .855), "rubber", bevel=.001)
    sheet([(back - .010, .8035), (back, .8035), (back, hi), (back - .006, hi), (back - .006, hi - .008)], -.0014, .592, GREY, r=.002, k=2)
    box((.584, .0012, .135), (0, -.2305, .872), GREY, bevel=0)           # the front has an inner skin
    sheet([(-.2305, .9400), (-.2455, .9400)], .0012, .600, GREY, r=0)
    # A mat of ribbed rubber: its ribs end where found things lie. One corner is gone.
    n, y0, y1 = 44, -.2285, back - .006
    prof = []
    for i in range(n):
        q, d = y0 + (y1 - y0) * i / n, (y1 - y0) / n
        prof += [(q + d * .12, .8085), (q + d * .28, .8100), (q + d * .72, .8100), (q + d * .88, .8085)]
    mat = kit.prism([(y0, .8045)] + prof + [(y1, .8045)], .575, "ribbed", bevel=0)
    cut(mat, kit.box((.09, .06, .02), (-.2875, back - .006, .808), "ribbed", rot=(0, 0, 38), bevel=0), bevel=0)
    crumple((.215, .165, .8100), .055, .028, "rag_oily")
    for x, yy, q in ((-.248, -.2205, .0075), (.236, -.2195, .0060), (-.10, .172, .010)):
        lathe([(q, 0), (q, .0016), (q * .5, .0016), (q * .5, 0), (q, 0)], (x, yy, .8101), (0, 0, 1), "zinc", seg=18, angle=40)
    rod((-.215, -.2215, .8118), (-.188, -.2195, .8118), .0016, "iron", seg=8)
    wear_of_hands()


def crumple(at, w, h, material, seed=4):
    """A rag thrown down."""
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=14, y_segments=11, size=1)
    for v in bm.verts:
        x, y = v.co.x, v.co.y
        d = min(1, math.hypot(x, y))
        q = V(x * 2.3, y * 2.3, seed)
        v.co = V(at[0] + w * (x + .18 * mnoise.noise(q)), at[1] + w * .55 * (y + .25 * mnoise.noise(q + V(5, 0, 0))), at[2] + .001 + h * (1 - d * d) * (.45 + abs(mnoise.noise(q * 1.4)) * 1.5))
    return kit._finish(bm, material, angle=80)


def wear_of_hands():
    """Round the bare steel of the grips the primer shows, and below them is the black that oily fingers leave."""
    r = random.Random(12)
    lo, hi, w, k = .150, .960, .640, 1500
    W, H = int(w * k), int((hi - lo) * k)
    ring, oil = Image.new("L", (W, H), 0), Image.new("L", (W, H), 0)
    o, px = ImageDraw.Draw(oil), ring.load()
    for i, ((z0, z1), (cx, half, much)) in enumerate(zip(rows(), HELD)):
        for x in range(max(0, int((cx - half * 1.25 + w / 2) * k)), min(W, int((cx + half * 1.25 + w / 2) * k))):
            for y in range(int((hi - z1) * k), int((hi - z1 + .032) * k)):
                px[x, y] = int(255 * min(1, max(0, 1 + rubbed(i, V((x + .5) / k - w / 2, -.273, hi - (y + .5) / k)) / .13)))
        for _ in range(int(18 * much)):
            x = (r.gauss(cx, half * .55) + w / 2) * k
            blobs(o, r, 5, (x - 24, (hi - z1 + .034) * k, x + 24, (hi - z1 + .034 + min(.034, (z1 - z0) * .35)) * k), 20, r.randint(60, 130))
    decal(RAIL, ring, (0, -.262, (lo + hi) / 2), (0, -1, 0), (0, 0, 1), (w, hi - lo), "#23231E", .05)
    decal(RAIL, oil.filter(ImageFilter.GaussianBlur(12)), (0, -.250, (lo + hi) / 2), (0, -1, 0), (0, 0, 1), (w, hi - lo), "#080A08", .1)
    # On the bench: the ghost of the vice's foot, rings of oil tins, and saw marks.
    im = Image.new("L", (1400, 1000), 0)
    d = ImageDraw.Draw(im)
    blobs(d, r, 14, (0, 420, 1400, 1000), 90, 90)                        # oil, most of it where the work was done
    blobs(d, r, 16, (560, 600, 1250, 1000), 80, 170)
    im = im.filter(ImageFilter.GaussianBlur(22))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([905, 560, 1275, 940], 34, outline=255, width=20)
    for x, y, q in ((250, 330, 92), (330, 420, 92), (560, 260, 64)):
        d.ellipse([x - q, y - q, x + q, y + q], outline=255, width=14)
    decal(BENCH, im.filter(ImageFilter.GaussianBlur(4)), (0, 0, 1.050), (0, 0, 1), (0, 1, 0), (.70, .50), "#0B0805", .25)
    im = Image.new("L", (1400, 1000), 0)
    d = ImageDraw.Draw(im)
    for _ in range(110):                                                 # where saw and chisel went too far
        x, y, a, L = r.uniform(0, 1400), 1000 - abs(r.gauss(0, 300)), r.gauss(1.5, .22), r.uniform(15, 110)
        d.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(60, 190), width=r.randint(1, 3))
    decal(BENCH, im, (0, 0, 1.050), (0, 0, 1), (0, 1, 0), (.70, .50), "#0A0704", .3)


# ------------------------------------------------------------------------------------------------ the ship's
def cup(x, y, z, a=.046, h=.030, out=.026, material="brass_old", green=0.0, loose=0):
    """A cup pull: a quarter of a flattened ball, open below, on a plate with two screws. green: how far the damp has got into its corners."""
    bm = bmesh.new()
    n, m = 12, 5
    pw = lambda v, e: math.copysign(abs(v) ** e, v)  # noqa: E731
    grid_ = []
    for i in range(n + 1):
        th = math.pi * i / n
        row = []
        for j in range(m + 1):
            ph = math.pi / 2 * j / m
            row.append(bm.verts.new((x + a * pw(math.cos(th), .8) * pw(math.cos(ph), .55), y - .0015 - out * math.sin(ph) ** .85, z - .012 + h * pw(math.sin(th), .85) * pw(math.cos(ph), .55))))
        grid_.append(row)
    for p, q in zip(grid_, grid_[1:]):
        for j in range(m):
            bm.faces.new((p[j], p[j + 1], q[j + 1], q[j]))
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5)
    ob = kit._finish(bm, material, angle=60)
    s = ob.modifiers.new("s", "SOLIDIFY")
    s.thickness, s.offset = .0018, -1
    R._apply(ob)
    n = V(x * 9, z * 31, 2.2)
    crust = lambda p: green - .32 + .55 * mnoise.noise(p * 85 + n) + .30 * mnoise.noise(p * 260 + n)  # noqa: E731
    gone(ob, "verdigris", lambda p: crust(p) - max(0, y - .0050 - p.y) * 75, (x - a - .001, y - .012, z - .02), (x + a + .001, y + .01, z + h))
    pts = [(x + (a + .005) * pw(math.cos(t), .8), z - .012 + (h + .005) * pw(math.sin(t), .85)) for t in (math.pi * i / 16 for i in range(17))]
    pts = [q for q in pts if q[1] > z - .001]
    e = a + .017
    kit.prism([*pts, (x - a - .004, z - .003), (x - e + .003, z - .003), (x - e, z - .006), (x - e, z - .014), (x - e + .003, z - .017),
               (x + e - .003, z - .017), (x + e, z - .014), (x + e, z - .006), (x + e - .003, z - .003), (x + a + .004, z - .003)], .0018, material, axis="y", at=y - .0009, bevel=0)
    gone(last(), "verdigris", lambda p: crust(p) - .22 + .30 * min(1, abs(p.x - x) / a), (x - e, y - .003, z - .02), (x + e, y - .001, z + h), .006, V(0, -1, 0))
    for s in (-1, 1):
        if s != loose:
            rivet((x + s * (a + .0105), y - .0017, z - .010), (0, -1, 0), .0030, material, None)
    if loose:                                                            # a screw that has worked itself out, enough for a wire
        at = V(x + loose * (a + .0105), y - .0017, z - .010)
        rod(at, at + V(0, -.0075, 0), .0018, "iron", seg=8)
        rivet(at + V(0, -.0070, 0), (0, -1, 0), .0042, material, None)


def card_frame(x, y, z, card=True):
    w, h = .086, .040
    plate(w, h, .0022, (x, y - .0011, z), "brass_old", holes=[(0, .003, w - .016, h - .017)], bevel=0, corner=.003)
    if card:
        box((w - .015, .0004, h - .016), (x, y - .0004, z + .003), "card", bevel=0)
    for s in (-1, 1):
        rivet((x + s * (w / 2 - .004), y - .002, z - .0145), (0, -1, 0), .0020, "brass_old", None)


# The left and the right pull of every drawer, from below: what the brass looks like, how green it is. One has come off.
PULLS = (("c", .34), ("b", .22)), (("b", .28), ("d", .40)), (("d", .16), ("c", .25)), (None, ("b", .36)), (("c", .30), ("d", .12)), (("b", .20), ("a", .10))
AJAR = 2


def chest_front(i, z0, z1, card=True, y=-.3625, half=.4745):
    """The front of a drawer with all its brass."""
    ob = plank((2 * half, .022, z1 - z0), (0, y + .011, (z0 + z1) / 2), OAK, bevel=.003, own=(.45, .80))
    c = (z0 + z1) / 2
    for x, pull in zip((-.28, .28), PULLS[i]):
        if pull:
            cup(x, y, c, material="cup_" + pull[0], green=pull[1], loose=-1 if i == 5 and x > 0 else 0)
        else:                                                            # two holes, one with what is left of its screw
            disc((x - .0565, y - .0002, c - .010), (0, 1, 0), .0021, .0006, "slot", seg=10, bevel=0)
            disc((x + .0565, y - .0004, c - .010), (0, 1, 0), .0021, .0014, "iron", seg=10, bevel=0)
    card_frame(0, y, c - .002, card)
    return ob


SLOTS = [(.1160 + i * .1244, .1160 + i * .1244 + .1089) for i in range(5)] + [(.738, .867)]


def chart_drawers():
    """1.10 x 0.95 x 0.75. Framed sides, six wide drawers, brass, a moulded top."""
    part("body")
    X, F, top = .525, -.360, .915
    H = top - .09
    for s in (-1, 1):
        plank((.048, .022, H), (s * .501, F + .011, .09 + H / 2), OAK, along="z")
        # The side: two stiles, three rails, two fielded panels let into them.
        for y, w in ((-.303, .070), (.330, .070)):
            plank((.022, w, H), (s * (X - .011), y, .09 + H / 2), OAK, along="z", bevel=.0025)
        y0, y1 = -.268, .295
        for z, h in ((.140, .080), (.5135, .064), (.880, .070)):
            plank((.0215, y1 - y0, h), (s * (X - .0113), (y0 + y1) / 2, z), OAK, along="y", bevel=.0025)
        for za, zb in ((.180, .4815), (.5455, .845)):
            field(s, X - .010, y0, y1, za, zb)
        plank((.020, .690, .172), (s * .4885, .0, .824), SIDES, along="y", own=(.2, .4))      # what guides the drawer
    for i in range(5):                                                   # the back: boards on the flat
        plank((1.046, .012, .164), (0, .366, .172 + i * .165), SIDES, own=(.1, .4))
    for a, b in SLOTS[:-1]:
        plank((.956, .020, .0155), (0, F + .0105, b + .00775), OAK, bevel=.0015)
    plank((.956, .020, .020), (0, F + .0105, .106), OAK)
    plank((.956, .020, top - .867), (0, F + .0105, (top + .867) / 2), OAK)
    box((.956, .002, .615), (0, F + .024, .4175), "slot", bevel=0)
    plank((.956, .090, .008), (0, -.292, .7335), SIDES, own=(.1, .4))      # the dust board under the top drawer, and the dark behind it
    box((.956, .600, .002), (0, .054, .7335), "slot", bevel=0)
    # Plinth and top.
    foot = [(.0, 0), (.0, .092), (.0015, .096), (.006, .0985), (.0075, .103), (.012, .108), (.017, .110), (.030, .110), (.030, 0)]
    ogee = [(.030, .915), (.0245, .915), (.0235, .9185), (.0205, .9220), (.0150, .9245), (.0090, .9262), (.0045, .9288), (.0015, .9330), (0, .939), (.0012, .9445), (.005, .9485), (.010, .950), (.052, .950), (.052, .915)]
    for prof, m, px, py in ((foot, FOOT, .542, .376 - .002), (ogee, MOULD, .550, .375)):
        ob = mould(prof, (-px, -py, 0), (px, -py, 0), (0, -1, 0), m, own=.62)
        if m == FOOT:
            veneer(ob, .155, .425, -py)
        for s in (-1, 1):
            mould(prof, (s * px, -py, 0), (s * px, .372, 0), (s, 0, 0), m, mitre=(1, 0), own=.55 + s * .06)
    for s in (-1, 1):                                                    # brass where the ship's officers kicked it
        x, yy = s * .5432, -.3752
        ob = sheet([(x - s * .075, yy), (x, yy), (x, yy + .075)], -.0014 * s, .066, "brass_low", axis="z", at=.045, r=.004)
        grid(ob, .025)
        dent(ob, (x, yy, .022 if s > 0 else .06), .022, .0022, (s, -1, 0))
        for zz in (.022, .068):
            rivet((x - s * .062, yy, zz), (0, -1, 0), .0032, "brass_old", None)
            rivet((x, yy + .062, zz), (s, 0, 0), .0032, "brass_old", None)
    y = -.375 + .0515
    for i, w in enumerate((.176, .170, .179, .1690)):
        ob = plank((.9970, w, .030), (0, y + w / 2, .9349), OAK_TOP, own=(.45, .8), jitter=0, bevel=0)     # glued: the joint is a change of grain, not a gap
        y += w
    for i, (a, b) in enumerate(SLOTS[:-1]):
        n = len(S.parts["body"]["objs"])
        chest_front(i, a + .0025, b - .0025, card=i != 2)
        m = Matrix.Translation((0, -.003 if i == 0 else 0, 0)) @ Matrix.Rotation(math.radians(.25 if i == 1 else 0), 4, "Z")
        if i == AJAR:                                                    # it jams: one end is 2 cm out and hangs, the other hardly 1
            for s in (-1, 1):
                plank((.012, .060, b - a - .022), (s * .4660, F + .049, (a + b) / 2), SIDES, along="y")
            plank((.920, .058, .005), (0, F + .049, a + .012), SIDES)
            c = V(0, F, (a + b) / 2)
            m = Matrix.Translation(c + V(0, -.0135, 0)) @ Matrix.Rotation(math.radians(-.72), 4, "Z") @ Matrix.Rotation(math.radians(.16), 4, "Y") @ Matrix.Translation(-c)
        for o in S.parts["body"]["objs"][n:]:
            o.data.transform(m)

    part("drawer")
    a, b = SLOTS[-1]
    a, b = a + .0025, b - .0025
    chest_front(5, a, b)
    y0, back = -.3405, .280
    lathe([(.0095, 0), (.0095, .0012), (.008, .002), (0, .002)], (0, -.3625, .846), (0, -1, 0), "brass_old", seg=20, angle=40)
    disc((0, -.3646, .8475), (0, 1, 0), .0022, .0006, "slot", seg=10, bevel=0)
    box((.0022, .0006, .006), (0, -.3646, .8445), "slot", bevel=0)
    for s in (-1, 1):
        plank((.0120, back + .3550, .1000), (s * .4675, (back - .3550) / 2, .7415 + .05), SIDES, along="y", own=(.55, .75))
        k = 3                                                            # dovetails: the front's dark wood between the tails
        for i in range(k + 1):
            z = .7415 + .100 * i / k
            q = .0070
            zs = [(-.3556, z - q * .65), (-.3556, z + q * .65), (-.3335, z + q * 1.6), (-.3335, z - q * 1.6)]
            zs = [(u, min(.8415, max(.7415, v))) for u, v in zs]
            grained(kit.prism(zs, .0126, OAK, axis="x", at=s * .4677, bevel=0), "x", .4)
        box((.0126, .0072, .1190), (s * .4681, -.3590 + .0002, .8015), OAK, bevel=0)
        grained(last(), "x", .4)
    plank((.922, .012, .092), (0, back - .006, .7415 + .046), SIDES, own=(.55, .75))
    plank((.921, .614, .0050), (0, y0 + .3075, .7440), SIDES, own=(.5, .7), jitter=.0002, bevel=0)
    k = V(.28 - .0565, -.3625 - .0050, (a + b) / 2 - .010)               # round the neck of the loose screw
    seal(k, "drawer", turn=-6, loop=[k + V(-.0034, -.001, -.004), k + V(-.0030, .001, .0012), k + V(0, .001, .0032), k + V(.0030, .001, .0012), k + V(.0034, -.001, -.004)])
    chart(-.452, .452, -.334, .262, .7500)
    ages()


def veneer(ob, x0, x1, y):
    """The plinth's lower edge stood in water: from x0 the veneer has broken away, towards x1 it still hangs on and curls out."""
    top = lambda x: .050 * max(0, math.sin(math.pi * min(1, max(0, (x - x0) / (x1 - x0))))) ** .45 + .010 * mnoise.noise(V(x * 45, 0, 7)) + .005 * mnoise.noise(V(x * 170, 0, 7))  # noqa: E731
    gone(ob, GROUND, lambda p: (top(p.x) - p.z) / .01, (x0 - .005, y - .001, 0), (x1 + .005, y + .001, .066), .0055, V(0, -1, 0), sink=.0011)
    bm = bmesh.new()
    n, m, a = 16, 6, x0 + (x1 - x0) * .42
    skins = []
    for back in (0, 1):
        g_ = {}
        for i in range(n + 1):
            u = i / n
            x = a + (x1 - .010 - a) * u
            up = top(x) + .0015
            long = (up - .002) * (min(1, .35 + 1.5 * u) + .10 * mnoise.noise(V(x * 70, 3, 0)))
            far = .030 * math.sin(math.pi * (.12 + .80 * u)) * (1 + .3 * mnoise.noise(V(x * 25, 9, 0)))
            for j in range(m + 1):
                v = j / m
                g_[i, j] = bm.verts.new((x, y - .0004 - far * v ** 1.9 + back * .0009, up - long * (v - .10 * v ** 3)))
        for i in range(n):
            for j in range(m):
                q = (g_[i, j], g_[i, j + 1], g_[i + 1, j + 1], g_[i + 1, j])
                bm.faces.new(q if not back else q[::-1])
        skins.append(g_)
    rim = [(i, 0) for i in range(n)] + [(n, j) for j in range(m)] + [(i, m) for i in range(n, 0, -1)] + [(0, j) for j in range(m, 0, -1)]
    for p, q in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((skins[0][p], skins[0][q], skins[1][q], skins[1][p]))
    flap = grained(kit._finish(bm, VENEER, angle=60), "x", .62)
    flap.data.materials.append(kit.mat(GROUND))
    for f in flap.data.polygons:                                         # its other side never saw varnish
        f.material_index = int(f.normal.y > .1 or f.area < 1.2e-5)


def field(s, x, y0, y1, z0, z1):
    """A panel with its middle raised, let into a frame. Grain upright."""
    e, d = .004, .042
    bm = bmesh.new()
    rings = []
    for inset, out in ((-e, -.0075), (.003, -.0075), (d, -.0010), (d + .0030, .0022), (d + .006, .0028)):
        rings.append([bm.verts.new((s * (x + out), y, z)) for y, z in ((y0 + inset, z0 + inset), (y1 - inset, z0 + inset), (y1 - inset, z1 - inset), (y0 + inset, z1 - inset))])
    for p, q in zip(rings, rings[1:]):
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new((p[i], p[j], q[j], q[i]))
    bm.faces.new(rings[-1])
    ob = kit._finish(bm, PANEL, angle=8)
    bm = bmesh.new()                                                     # an open sheet: it must look outwards
    bm.from_mesh(ob.data)
    for f in bm.faces:
        if f.normal.x * s < 0:
            f.normal_flip()
    bm.to_mesh(ob.data)
    bm.free()
    grained(ob, "z", S.rng.uniform(.6, .8))


def chart(x0, x1, y0, y1, z):
    """An old sheet as a liner: flat where things lie, its edges and one corner have curled."""
    bm = bmesh.new()
    n, m = 22, 13
    grid_ = []
    for i in range(n + 1):
        row = []
        for j in range(m + 1):
            u, v = i / n, j / m
            x, y = x0 + (x1 - x0) * u, y0 + (y1 - y0) * v
            q = max(0, 1 - (1 - v) * 8) ** 2 * .012 * (.6 + .5 * mnoise.noise(V(x * 5, 0, 1)))
            c = max(0, 1 - math.hypot((1 - u) * 1.5, v) * 9) ** 2 * .020
            row.append(bm.verts.new((x + .002 * mnoise.noise(V(y * 6, 0, 3)), y, z - .0004 + q + c)))
        grid_.append(row)
    for p, q in zip(grid_, grid_[1:]):
        for j in range(m):
            bm.faces.new((p[j], q[j], q[j + 1], p[j + 1]))
    ob = kit._finish(bm, "chart", angle=80)
    if ob.data.polygons[0].normal.z < 0:
        ob.data.flip_normals()
    W, H = 1500, 990
    a = np.array([[mnoise.fractal(V(i / 26, j / 26, 4.2), 1.0, 2.0, 3) for i in range(150)] for j in range(99)], np.float32)
    f = np.asarray(Image.fromarray(a).resize((W, H), Image.BICUBIC))
    gy, gx = np.gradient(f)
    line = np.clip(1.5 - np.abs((f * 9) % 1 - .5) / (9 * np.hypot(gx, gy) + 1e-5), 0, 1) * (f < .22)
    coast = np.clip(2.4 - np.abs(f - .22) / (np.hypot(gx, gy) + 1e-5), 0, 1)
    im = Image.fromarray((np.maximum(line * 95, coast * 170)).astype(np.uint8))
    d = ImageDraw.Draw(im)
    d.rectangle([40, 40, W - 40, H - 40], outline=150, width=2)
    d.rectangle([52, 52, W - 52, H - 52], outline=110, width=1)
    for k in range(1, 6):
        d.line([(W * k / 6, 52), (W * k / 6, H - 52)], fill=60, width=1)
    for k in (1, 3):
        d.line([(52, H * k / 4), (W - 52, H * k / 4)], fill=60, width=1)
    at, size = ((x0 + x1) / 2, (y0 + y1) / 2, z), (x1 - x0, y1 - y0)
    decal("chart", im, at, (0, 0, 1), (0, 1, 0), size, "#2B2A22", .15)
    im = Image.new("L", (W, H), 0)                                       # folds, and the brown of damp
    d = ImageDraw.Draw(im)
    for x in (W * .25, W * .5, W * .75):
        d.line([(x, 0), (x + 4, H)], fill=120, width=12)
    d.line([(0, H * .56), (W, H * .56 + 5)], fill=120, width=12)
    d.ellipse([980, 560, 1330, 860], outline=150, width=9)
    d.ellipse([990, 570, 1320, 850], fill=46)
    for k in range(60):
        d.rectangle([k, k, W - k, H - k], outline=int(150 * (1 - k / 60) ** 1.5))
    decal("chart", im.filter(ImageFilter.GaussianBlur(5)), at, (0, 0, 1), (0, 1, 0), size, "#3E2C14", .1)


def clouds(w, h, size, seed, detail=4):
    """A picture of soft patches, 0..1. size: of the patches, in parts of the width."""
    n, m = 160, max(2, int(160 * h / w))
    a = np.array([[mnoise.fractal(V(i / n / size, j / n / size, seed), 1.0, 2.0, detail) for i in range(n)] for j in range(m)], np.float32)
    return np.asarray(Image.fromarray(a).resize((w, h), Image.BICUBIC)) * .5 + .5


def grey(a):
    return Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))


def ages():
    """Fifty years of hands and mugs, then years of damp in which nobody came."""
    r = random.Random(8)
    k, w, lo, hi = 1500, 1.05, .10, .90
    W, H = int(w * k), int((hi - lo) * k)
    pale, dark = Image.new("L", (W, H), 0), Image.new("L", (W, H), 0)
    p, d = ImageDraw.Draw(pale), ImageDraw.Draw(dark)
    for n, (a, b) in enumerate(SLOTS):
        for x in (-.28, .28):
            cx, cy = W / 2 + x * k, (hi - (a + b) / 2) * k
            for _ in range(r.randint(8, 24)):                            # varnish gone round the pulls, below them most
                q = r.uniform(8, 26)
                ex, ey = cx + r.gauss(0, 62), cy + 22 + r.gauss(0, 18)
                p.ellipse([ex - q * 1.6, ey - q * .6, ex + q * 1.6, ey + q * .6], fill=r.randint(35, 85) + 20 * (n == 5))
            blobs(d, r, 9, (cx - 80, cy - 10, cx + 80, cy + 40), 30, 80)
    front_of = lambda m, im, y, col, worn: decal(m, im, (0, y, (lo + hi) / 2), (0, -1, 0), (0, 0, 1), (w, hi - lo), col, worn)  # noqa: E731
    front_of(OAK, pale.filter(ImageFilter.GaussianBlur(9)), -.362, "#4C3D2A", .55)
    front_of(OAK, dark.filter(ImageFilter.GaussianBlur(14)), -.362, "#0C0906", .3)
    front_of(OAK, grey((clouds(W, H, .22, 3.3, 5) - .56) * 2.2), -.362, "#3C382F", .55)       # the varnish has gone blind here and there
    # Under the pull that came off the varnish is as dark as it was, with fifty years of polish round it.
    im = Image.new("L", (300, 200), 0)
    e = ImageDraw.Draw(im)
    pw = lambda v, q: math.copysign(abs(v) ** q, v)  # noqa: E731
    shape = [(150 + 1.1 * 102 * pw(math.cos(t), .8), 124 - 1.1 * 70 * pw(math.sin(t), .85)) for t in (math.pi * i / 24 for i in range(25))] + [(24, 106), (24, 136), (276, 136), (276, 106)]
    e.polygon(shape[:25], fill=255)
    e.rounded_rectangle([24, 106, 276, 134], 8, fill=255)
    a, b = SLOTS[3]
    at = (-.28, -.3625, (a + b) / 2)
    full = np.asarray(im.filter(ImageFilter.GaussianBlur(1.5)), np.float32) / 255
    halo = np.asarray(im.filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.GaussianBlur(3)), np.float32) / 255
    decal(OAK, grey(full), at, (0, -1, 0), (0, 0, 1), (.1364, .0909), "#130D08", .05)
    decal(OAK, grey((halo - full) * 1.2), at, (0, -1, 0), (0, 0, 1), (.1364, .0909), "#5A5240", .35)
    tide(r)

    k = 1500
    W, H = int(1.10 * k), int(.75 * k)
    top = lambda m, im, col, worn: decal(m, im, (0, 0, .950), (0, 0, 1), (0, 1, 0), (1.10, .75), col, worn)  # noqa: E731
    im = Image.new("L", (W, H), 0)
    e = ImageDraw.Draw(im)
    for x, y, q, f in ((420, 700, 66, 150), (505, 640, 66, 90)):         # mugs
        e.ellipse([x - q, y - q, x + q, y + q], outline=f, width=10)
    for _ in range(9):                                                   # a bottle of ink went over
        x, y, q = 1330 + r.gauss(0, 50), 800 + r.gauss(0, 34), r.uniform(12, 56)
        e.ellipse([x - q, y - q * .8, x + q, y + q * .8], fill=225)
    top(OAK_TOP, im.filter(ImageFilter.GaussianBlur(3)), "#0B0906", .35)
    im = Image.new("L", (W, H), 0)
    e = ImageDraw.Draw(im)
    for _ in range(70):                                                  # rubbed where forearms lie, and scratches
        x, y, q = r.uniform(120, 1530), 1125 - abs(r.gauss(0, 150)), r.uniform(20, 70)
        e.ellipse([x - q * 2, y - q * .5, x + q * 2, y + q * .5], fill=r.randint(30, 80))
    im = im.filter(ImageFilter.GaussianBlur(12))
    e = ImageDraw.Draw(im)
    for _ in range(46):
        x, y, a, L = r.uniform(0, 1650), r.uniform(0, 1125), r.uniform(-.6, .6) + r.choice((0, 0, 1.5)), r.uniform(30, 260)
        e.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(60, 140), width=r.randint(1, 3))
    top(OAK_TOP, im, "#54452F", .4)
    # Water stood on it: a grey bloom with a sharper edge where it dried, and the white rings of wet tins.
    c = clouds(W, H, .30, 9.1)
    bloom = np.clip((c - .50) * 2.6, 0, .60) + np.exp(-((c - .51) / .008) ** 2) * .35
    for m in (OAK_TOP, MOULD):
        top(m, grey(bloom), "#5A564D", .50)
    im = Image.new("L", (W, H), 0)
    e = ImageDraw.Draw(im)
    for x, y, q, f in ((1080, 760, 82, 235), (1205, 640, 82, 150), (760, 380, 120, 190), (250, 880, 54, 210)):
        e.ellipse([x - q, y - q, x + q, y + q], outline=f, width=9)
        e.ellipse([x - q + 9, y - q + 9, x + q - 9, y + q - 9], fill=f // 5)
        s = r.uniform(0, 300)
        e.arc([x - q - 4, y - q - 4, x + q + 4, y + q + 4], s, s + 50, fill=0, width=18)     # not all the way round
    top(OAK_TOP, im.filter(ImageFilter.GaussianBlur(2.5)), "#7B776B", .35)


def tide(r):
    """How high the water stood in the room: darker below, a pale crust along the line."""
    k = 1000
    for where, wide in (((0, -1, 0), 1.10), ((1, 0, 0), .76), ((-1, 0, 0), .76)):
        W, H, no = int(wide * k), 260, Vector(where)
        x = np.arange(W)
        line = np.array([95 + 34 * mnoise.noise(V(i / 260, no.x * 5, 1.7)) + 13 * mnoise.noise(V(i / 60, no.x * 5, 4)) + 4 * mnoise.noise(V(i / 14, no.x * 5, 6)) for i in x])
        z = H - np.arange(H)[:, None]
        wet = np.clip((line[None] - z) / 14, 0, 1) * .55
        crust = np.exp(-((z - line[None] - 1) / 3.0) ** 2) + .35 * np.exp(-((z - line[None] * .72) / 2.6) ** 2)
        crust = crust * np.clip(clouds(W, H, .07, no.x * 3 + 5.5) * 3.4 - 1.35, 0, 1)      # it has flaked off here and there
        for m, out in ((FOOT, .376), (OAK, .3625)) if no.y else ((FOOT, .542), (OAK, .525)):
            at = no * out + V(0, 0, H / k / 2)
            decal(m, grey(wet), at, no, (0, 0, 1), (wide, H / k), "#17120C", .30)
            decal(m, grey(crust), at, no, (0, 0, 1), (wide, H / k), "#6A6558", .48)


SHOTS = {}
