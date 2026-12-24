"""Two chests of drawers: a robot mechanic's cart and a low chest for plans and instruments. The top drawer comes out."""
from PIL import Image, ImageDraw, ImageFilter

from box import *
from tech import *

GREEN = armour("cart_green", "#191F1C", wear=.24, dirt=.40, fade=.15, rust=.16)
SPARE = armour("cart_spare", "#34393A", wear=.6, dirt=.6)                # a side plate from another cart
RAIL = paint("cart_rail", "#1C1F20", rough=.45, wear=-.1, rust=.12, dirt=.3, fade=.1, primer="#30312D", patches=.1)
TOP = plastic("composite", "#1E1D1A", rough=.7, wear=.35, dirt=.35, fade=.2, under="#59574F")
BROWN = armour("plan_brown", "#28231F", wear=.28, dirt=.42, fade=.15, rust=.16)
SPARE2 = armour("plan_spare", "#2B2E2B", wear=.4, dirt=.5, fade=.2)      # a front from another chest
INLAY = plastic("plan_inlay", "#141617", rough=.62, wear=.3, dirt=.25, fade=.1, under="#4E504E")
GREY = paint("drawer_grey", "#2B3032", rough=.55, wear=-.35, rust=0, dirt=.55, fade=0, primer="#24272A", patches=.1)
LIB["cap"] = dict(kind="bare", col="#4C4F50", rough=.48, rust=.12, dirt=.6)          # bolts and fittings that keep their zinc
LIB["handled"] = dict(kind="bare", col="#535452", rough=.36, rust=.10, dirt=.25)     # steel that hands have rubbed bare
LIB["ribbed"] = dict(kind="soft", col="#1C1D1C", rough=.78, dirt=.55)
LIB["tyre"] = dict(kind="soft", col="#161716", rough=.80, dirt=.35)
LIB["rag_oily"] = dict(kind="soft", col="#2B2824", rough=.92, grain=.0025, bump=.6, dirt=.5)
LIB["chart"] = dict(kind="soft", col="#5E5F55", rough=.80, grain=.0015, bump=.12, dirt=.30)
LIB["card"] = dict(kind="soft", col="#26241E", rough=.9, dirt=.4)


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


def facet(pts, t, at, material, normal="-y", ch=.005, holes=(), bevel=.0012):
    """A plate of any outline, its edge planed off to a flat chamfer. `at`: where its back lies; u to the right of whoever looks at it."""
    n = len(pts)
    P = [Vector(p) for p in pts]
    if sum(a.x * b.y - b.x * a.y for a, b in zip(P, P[1:] + P[:1])) < 0:
        P.reverse()
    small = []
    for i, p in enumerate(P):
        d1, d2 = (p - P[i - 1]).normalized(), (P[(i + 1) % n] - p).normalized()
        n1, n2 = Vector((-d1.y, d1.x)), Vector((-d2.y, d2.x))
        m = (n1 + n2).normalized()
        small.append(p + m * ch / m.dot(n1))
    bm = bmesh.new()
    loops = [[bm.verts.new((p.x, y, p.y)) for p in ring] for ring, y in ((P, 0), (P, ch - t), (small, -t))]
    bm.faces.new(loops[0])
    bm.faces.new(loops[-1])
    for a, b in zip(loops, loops[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    ob = kit._finish(bm, material)
    if holes:
        cut(ob, *[kit.prism(h, t * 4, material, axis="y", bevel=0) for h in holes], bevel=0)
    ob.data.transform(Matrix.Translation(at) @ TURN[normal])
    return finish(ob, bevel, seg=1) if bevel else ob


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


# ------------------------------------------------------------------------------------------------ the mechanic's
FRONTS = (.157, [.200, .140, .107, .085, .085, .163], .004)              # from below: where they start, how high each is, the gap


def rows():
    z, out = FRONTS[0], []
    for h in FRONTS[1]:
        out.append((z, z + h))
        z += h + FRONTS[2]
    return out


# Where each drawer is taken hold of, from below: the middle, half the width, how much of the paint is gone.
HELD = ((.09, .10, .45), (-.13, .12, .72), (.06, .15, 1.0), (-.03, .09, .50), (.16, .115, .80), (-.07, .15, 1.15))


def rubbed(i, p):
    """More than 0 where hands have taken the paint off rail i: its two bends go first."""
    cx, half, much = HELD[i]
    top = rows()[i][1]
    u = (p.x - cx) / half
    along = 1 - abs(u + .35 * mnoise.noise(V(i * 3.1, 0, p.z * 90))) ** 1.7
    upper, lower = math.hypot(p.y + .270, p.z - top + .007), math.hypot(p.y + .270, p.z - top + .016)
    bend = math.exp(-(upper / .0070) ** 2) + .8 * math.exp(-(lower / .006) ** 2) + .30 * much
    q = V(p.x * 30, (p.z - p.y) * 95, i * 7.3)
    return max(0, along) ** .8 * bend * (.55 + .45 * much) - .58 + .62 * mnoise.noise(q) + .16 * mnoise.noise(q * 2.3) + min(0, along) * 2


def front(i, z0, z1, half=.303):
    """A drawer's front: a dark carrier, a green plate on it, and over the plate a groove for the fingers with a rail above."""
    box((2 * half - .002, .010, z1 - z0), (0, -.239, (z0 + z1) / 2), GRAPHITE, bevel=0)
    rail = kit.prism([(-.244, z1), (-.262, z1), (-.270, z1 - .007), (-.270, z1 - .016), (-.265, z1 - .020), (-.260, z1 - .018), (-.260, z1 - .012), (-.244, z1 - .008)],
                     2 * half - .020, RAIL, axis="x", bevel=0)
    cx, w, _ = HELD[i]
    finish(rail, .0012, seg=1)
    gone(rail, "handled", lambda p: rubbed(i, p), (cx - w * 1.2, -.2715, z1 - .0195), (cx + w * 1.2, -.243, z1 + .001), .0095, V(0, -.7, .7))
    for s in (-1, 1):                                                    # what holds the rail at its ends
        o = [(-.243, z1), (-.263, z1), (-.2715, z1 - .008), (-.2715, z1 - .030), (-.262, z1 - .0415), (-.243, z1 - .0415)]
        kit.prism(o, .013, GRAPHITE, axis="x", at=s * (half - .0065), bevel=0)
        finish(last(), .0015, seg=1)
    h = z1 - z0 - .041
    small = min(.012, h * .2)
    low = [(.034, small), (small, .030), (small, small), (.022, small), (small, .022), (.034, .034)][i]
    ob = facet(outline(2 * half, h, small, small, *low), .020, (0, -.2442, z0 + h / 2), GREEN, ch=.006)
    y = -.2642
    if h < .06:
        bolts([(-half + .016, 0), (half - .016, 0)], (0, y, z0 + h / 2), r=.0042, material="cap")
    else:
        bolts([(-half + .018, h / 2 - .020), (half - .018, h / 2 - .020), (-half + .05, -h / 2 + .016), (half - .05, -h / 2 + .016)], (0, y, z0 + h / 2), r=.0050, material="cap")
    return ob


def castor(brake):
    """A wheel in an armoured fork, with a guard over it."""
    r = .047
    lathe([(r * .60, -.0165), (r * .84, -.0165), (r * .95, -.012), (r, -.007), (r, -.0015), (r * .95, -.0015), (r * .95, .0015), (r, .0015), (r, .007), (r * .95, .012), (r * .84, .0165), (r * .60, .0165)],
          (0, .014, r), (1, 0, 0), "tyre", seg=20, angle=40)
    lathe([(0, -.014), (r * .24, -.014), (r * .30, -.010), (r * .56, -.010), (r * .61, -.0155), (r * .61, .0155), (r * .56, .010), (r * .30, .010), (r * .24, .014), (0, .014)], (0, .014, r), (1, 0, 0), "zinc", seg=16, angle=40)
    for s in (-1, 1):
        fork = [(.014 - .016, r - .016), (.014 + .012, r - .016), (.014 + .022, r - .004), (.052, .088), (.040, .108), (-.034, .108), (-.034, .090), (-.006, r + .012)]
        kit.prism(fork, .005, FRAME, axis="x", at=s * .0215, bevel=0)
        finish(last(), .0012, seg=1)
        bolt((s * .0240, .014, r), (s, 0, 0), .0070, stains=None)
    sheet([(-.046, .064), (-.040, .088), (-.022, .1045), (.038, .1045), (.058, .088), (.064, .060)], .0045, .052, FRAME, r=.001, k=1)
    finish(last(), .0010, seg=1)
    box((.080, .080, .012), (0, 0, .1125), FRAME, bevel=.003)
    if brake:
        prism([(-.044, .082), (-.066, .070), (-.074, .062), (-.075, .066), (-.067, .076), (-.044, .088)], .030, "iron", bevel=.0008)


def tool_drawers():
    """0.70 x 1.05 x 0.50. A robot mechanic's cart: dark chassis on armoured castors, six drawers behind green plates, a composite worktop with a clamp rail."""
    r = S.rng
    part("body")
    base, top = .118, 1.006
    for sx in (-1, 1):
        for sy in (-1, 1):                                               # posts with their outer corner cut off
            o = [(.307, .195), (.307, .250), (.316, .250), (.338, .228), (.338, .195), (.330, .187), (.315, .187)]
            kit.prism([(sx * x, sy * y) for x, y in o], top - base - .030, FRAME, axis="z", at=(base + top + .030) / 2, bevel=0)
            finish(last(), .0020)
            n = V(sx, sy, 0).normalized()
            for z in (.190, .880):
                bolt(V(sx * .327, sy * .239, z), n, .0060, "cap", "paint") if sy < 0 else None
    hull([(.640, .460, .040, base), (.676, .496, .040, base + .012), (.676, .496, .040, base + .030), (.660, .480, .036, base + .035)], GRAPHITE, bevel=.002)
    facet(outline(.440, .022, .006, .006, .006, .006), .005, (0, -.2475, base + .0205), FRAME, ch=.002)     # a bumper
    box((.644, .003, top - base - .03), (0, .2380, (top + base) / 2), GRAPHITE, bevel=0)
    for s in (-1, 1):                                                    # the sides: sheet, and armour on it
        nn = "+x" if s > 0 else "-x"
        box((.006, .420, top - base - .03), (s * .327, 0, (top + base) / 2), GRAPHITE, bevel=0)
        a = facet(outline(.366, .345, *((.022, .070, .022, .045) if s > 0 else (.070, .022, .045, .022))), .013, (s * .330, 0, .335), GREEN, nn)
        vents = [slot(s * -.085 + k * .026, .060, .0095, .060, .016) for k in range(-2, 3)]
        b = facet(outline(.366, .325, *((.022, .022, .070, .022) if s > 0 else (.022, .022, .022, .070))), .013, (s * .330, 0, .6845), GREEN if s > 0 else SPARE, nn, holes=vents)
        box((.004, .150, .076), (s * .3315, -.085, .7445), "slot", bevel=0)
        for k in range(-2, 3):
            drip((s * .3435, s * (s * -.085 + k * .026), .715), (s, 0, 0), .0035, "paint")
        for o, at, rr, dd in ((a, (s * .343, .06 * s, .30), .13, .007), (b, (s * .343, .10, .62), .11, .003 if s > 0 else .008)):
            grid(o, .07)
            dent(o, at, rr, dd, (s, 0, 0))
        bolts([(-.150, .130), (.150, .110 if s > 0 else .150), (-.150, -.110 if s > 0 else -.150), (.150, -.150)] if s > 0 else [(-.150, .150), (.150, .130), (-.150, -.150), (.150, -.110)], (s * .343, 0, .335), nn, material="cap", stains="paint")
        bolts([(-.160, .140), (.160, .140), (s * -.160, -.140), (s * .105, -.140)], (s * .343, 0, .6845), nn, material="cap", stains="paint")
    box((.606, .004, .034), (0, -.2175, .9485), "slot", bevel=0)         # closes the gap over the top drawer; its back passes below
    box((.612, .002, .640), (0, -.222, .467), "slot", bevel=0)           # the dark between the lower fronts
    box((.640, .440, .002), (0, .010, .783), GREY, bevel=0)              # what one looks down on behind the top drawer
    for s in (-1, 1):                                                    # its slides, the half that stays
        sheet([(s * .2955, .834), (s * .3055, .834), (s * .3055, .876), (s * .2955, .876)], .0012 * s, .455, "zinc", axis="y", at=-.004, r=.002)
        box((.020, .440, .200), (s * .3165, .012, .885), GRAPHITE, bevel=0)
    z0 = rows()
    for i, (a, b) in enumerate(z0[:-1]):
        n = len(S.parts["body"]["objs"])
        ob = front(i, a, b)
        out = {1: .010, 3: .004}.get(i, 0)                               # two that nobody pushed home
        if i == 0:
            grid(ob, .045)
            dent(ob, (.13, -.264, .25), .10, .008, (0, -1, 0))
        for o in S.parts["body"]["objs"][n:]:
            o.data.transform(Matrix.Translation((0, -out, 0)))
    for x in (-.283, .283):
        for y, turn in ((-.183, r.uniform(-60, 60)), (.183, r.uniform(165, 200))):
            placed(Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.radians(turn), 4, "Z"), castor, y < 0)

    # Over the drawers a dark band with slots and the latch that locks them all. The tag hangs in its eye.
    box((.612, .020, .0405), (0, -.232, .98575), GRAPHITE, bevel=0)
    facet(outline(.400, .034, .010, .003, .003, .010), .011, (-.100, -.242, .986), FRAME, ch=.003, holes=[slot(-.150 + k * .017, 0, .0070, .020, .007) for k in range(6)])
    box((.120, .003, .024), (-.2075, -.2435, .986), "slot", bevel=0)
    lx, lz = .205, .986
    facet(outline(.180, .034, .003, .010, .010, .003), .009, (lx, -.242, lz), GRAPHITE, ch=.003)
    lathe([(.0150, 0), (.0150, .005), (.0125, .008), (.0060, .008), (.0060, .0095), (0, .0095)], (lx, -.251, lz), (0, -1, 0), "cap", seg=16, angle=35)
    kit.prism([(lx - .010, lz - .0085), (lx + .012, lz - .0095), (lx + .062, lz - .006), (lx + .068, lz), (lx + .062, lz + .006), (lx + .012, lz + .0095), (lx - .010, lz + .0085)], .008, "cap", axis="y", at=-.2640, bevel=0)
    finish(last(), .0020)
    bolt((lx, -.2682, lz), (0, -1, 0), .0052, stains=None)
    eye = V(lx + .020, -.2765, lz - .010)
    torus(eye + V(0, .0035, .003), (1, 0, 0), .0085, .0022, "steel", seg=18, rseg=8)
    k = eye + V(0, -.004, -.004)
    seal(k, turn=7, loop=[k + V(-.0045, -.003, -.010), k + V(-.0040, .003, -.0015), k + V(.0040, .003, -.0015), k + V(.0045, -.003, -.010)])

    # The worktop: a dark composite slab. Saws have been into its front edge, to the right of the clamp rail.
    ob = hull([(.684, .484, .018, 1.006), (.700, .500, .024, 1.013), (.700, .500, .024, 1.041), (.682, .482, .018, 1.050)], TOP, bevel=0)
    cut(ob, *[kit.box((w, .05, .05), (x, -.250 + L - .025, 1.050 - d + .025), TOP, rot=(-14, 0, a), bevel=0) for x, w, d, L, a in
              ((.118, .0034, .010, .026, 9), (.171, .0060, .013, .020, -5), (.183, .0030, .007, .034, -14), (.262, .0040, .011, .024, 4))], bevel=.0014)
    rail = [(-.249, 1.017), (-.260, 1.017), (-.264, 1.020), (-.264, 1.0245), (-.257, 1.0245), (-.257, 1.0315), (-.264, 1.0315), (-.264, 1.036), (-.260, 1.039), (-.249, 1.039)]
    kit.prism(rail, .360, "cap", axis="x", at=-.130, bevel=0)
    finish(last(), .0008, seg=1)
    for x in (-.295, -.130, .035):
        disc((x, -.2572, 1.028), (0, 1, 0), .0030, .0012, "iron", seg=6, bevel=0)
    # A small clamp that still sits on it.
    cx = -.052
    kit.prism([(-.2505, 1.0135), (-.270, 1.0135), (-.276, 1.0195), (-.276, 1.044), (-.264, 1.0605), (-.206, 1.0605), (-.198, 1.056), (-.198, 1.0503), (-.246, 1.0503), (-.2505, 1.046)], .030, FRAME, axis="x", at=cx, bevel=0)
    finish(last(), .0018)
    rod((cx, -.276, 1.029), (cx, -.281, 1.029), .0055, "steel", seg=12)
    lathe([(.0110, 0), (.0125, .0020), (.0125, .0090), (.0105, .0110), (0, .0110)], (cx, -.281, 1.029), (0, -1, 0), "rubber", seg=8, angle=30)

    # To push it by, on the right; on the left a rack for the drivers that are gone.
    hz = .925
    for yy in (-.135, .135):
        kit.prism([(.330, hz - .024), (.340, hz - .024), (.3765, hz - .010), (.3765, hz + .010), (.340, hz + .018), (.330, hz + .018)], .022, FRAME, axis="y", at=yy, bevel=0)
        finish(last(), .0020)
    kit.prism([(.3585, hz - .008), (.3625, hz - .012), (.3725, hz - .012), (.3765, hz - .008), (.3765, hz + .008), (.3725, hz + .012), (.3625, hz + .012), (.3585, hz + .008)], .252, "handled", axis="y", bevel=0)
    finish(last(), .0010, seg=1)
    lip = [(-.330, .948), (-.334, .948), (-.336, .934), (-.368, .934), (-.3755, .927), (-.3755, .914), (-.371, .914), (-.371, .924), (-.366, .928), (-.330, .928)]
    st = kit.prism(lip, .330, FRAME, axis="y", bevel=0)
    cut(st, *[kit.rod((-.3525, -.135 + i * .034, .90), (-.3525, -.135 + i * .034, .96), .0085 if i % 3 else .0110, FRAME, seg=12) for i in range(9)], bevel=0)

    part("drawer")
    a, b = z0[-1]
    front(5, a, b)
    hi, back = .930, .200
    box((.576, .430, .0015), (0, -.016, .8035), GREY, bevel=0)
    for s in (-1, 1):
        sheet([(s * .2820, .8035), (s * .2885, .8035), (s * .2885, hi), (s * .2825, hi), (s * .2825, hi - .008)], .0014 * s, .432, GREY, axis="y", at=-.0165, r=.002, k=2)
        # The half of the slide that comes out with it, with its stops and screws.
        sheet([(s * .2905, .838), (s * .3005, .838), (s * .3005, .842), (s * .2940, .842), (s * .2940, .868), (s * .3005, .868), (s * .3005, .872), (s * .2905, .872)], .0010 * s, .430, "steel", axis="y", at=-.016, r=.001, k=1)
        for yy in (-.19, -.03, .14):
            rivet((s * .2942, yy, .855), (s, 0, 0), .0042, "zinc", None)
        for yy in (-.11, .06):
            disc((s * .2942, yy, .855), (1, 0, 0), .0042, .0008, "slot", seg=12, bevel=0)
        box((.007, .012, .020), (s * .2965, .188, .855), "rubber", bevel=.001)
    sheet([(back - .010, .8035), (back, .8035), (back, hi), (back - .006, hi), (back - .006, hi - .008)], -.0014, .576, GREY, r=.002, k=2)
    n, y0, y1 = 44, -.2325, back - .006                                  # a ribbed mat; its ribs end where found things lie. One corner is gone
    prof = []
    for i in range(n):
        q, d = y0 + (y1 - y0) * i / n, (y1 - y0) / n
        prof += [(q + d * .12, .8085), (q + d * .28, .8100), (q + d * .72, .8100), (q + d * .88, .8085)]
    mat = kit.prism([(y0, .8045)] + prof + [(y1, .8045)], .569, "ribbed", bevel=0)
    cut(mat, kit.box((.09, .06, .02), (-.2845, back - .006, .808), "ribbed", rot=(0, 0, 38), bevel=0), bevel=0)
    crumple((.215, .165, .8100), .050, .024, "rag_oily")
    for x, yy, q in ((-.248, -.2205, .0075), (.236, -.2195, .0060), (-.10, .172, .010)):
        lathe([(q, 0), (q, .0016), (q * .5, .0016), (q * .5, 0), (q, 0)], (x, yy, .8101), (0, 0, 1), "zinc", seg=18, angle=40)
    signs()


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


def tool_sign(kind, k=256):
    """What is in a drawer, as a picture: a spanner, a nut, a drill bit, a cog."""
    im = Image.new("L", (k, k), 0)
    d = ImageDraw.Draw(im)
    c = k / 2
    star = lambda n, q, turn=0.0: [(c + q * math.cos(math.tau * i / n + turn), c + q * math.sin(math.tau * i / n + turn)) for i in range(n)]  # noqa: E731
    if kind == "spanner":
        d.line([(k * .30, k * .70), (k * .70, k * .30)], fill=255, width=int(k * .15))
        for x, y, mx, my in ((.27, .73, .16, .84), (.73, .27, .84, .16)):
            d.ellipse([k * (x - .19), k * (y - .19), k * (x + .19), k * (y + .19)], fill=255)
            d.line([(k * x, k * y), (k * (2 * mx - x), k * (2 * my - y))], fill=0, width=int(k * .13))
    elif kind == "nut":
        d.polygon(star(6, k * .46), fill=255)
        d.ellipse([k * .28, k * .28, k * .72, k * .72], fill=0)
    elif kind == "drill":
        d.polygon([(k * .40, 0), (k * .60, 0), (k * .60, k * .80), (k * .50, k * .98), (k * .40, k * .80)], fill=255)
        for i in range(4):
            y = k * (.26 + .16 * i)
            d.line([(k * .36, y + k * .08), (k * .64, y - k * .04)], fill=0, width=int(k * .05))
    else:
        for i in range(8):
            a = math.tau * i / 8
            d.line([(c, c), (c + k * .47 * math.cos(a), c + k * .47 * math.sin(a))], fill=255, width=int(k * .15))
        d.ellipse([k * .18, k * .18, k * .82, k * .82], fill=255)
        d.ellipse([k * .36, k * .36, k * .64, k * .64], fill=0)
    return im


def signs():
    """Signs, the black that oily fingers leave under the rails, and what the worktop has been through."""
    r = random.Random(12)
    up, out = (0, 0, 1), (0, -1, 0)
    z0 = rows()
    for i, s in ((1, "cog"), (2, "nut"), (3, "drill"), (4, "spanner")):
        a, b = z0[i]
        q = .036 if i < 3 else .028
        decal(GREEN, tool_sign(s), (-.200, -.264, a + (b - a - .041) / 2), out, up, (q, q), "#53564C", .55)
    decal(GREEN, register(9), (.185, -.264, z0[5][0] + .034), out, up, (.115, .036), "#53564C", .55)
    decal(GREEN, chevrons(3), (.343, -.095, .220), (1, 0, 0), up, (.13, .042), "#53564C", .6)
    lo, hi, w, k = .150, .970, .640, 1500
    W, H = int(w * k), int((hi - lo) * k)
    oil = Image.new("L", (W, H), 0)
    o = ImageDraw.Draw(oil)
    for (a, b), (cx, half, much) in zip(z0, HELD):
        for _ in range(int(22 * much)):
            x, y = (r.gauss(cx, half * .55) + w / 2) * k, (hi - b + .040) * k
            blobs(o, r, 5, (x - 24, y, x + 24, y + min(.030, (b - a) * .3) * k), 20, r.randint(60, 130))
    decal(GREEN, oil.filter(ImageFilter.GaussianBlur(12)), (0, -.262, (lo + hi) / 2), out, up, (w, hi - lo), "#080A08", .1)
    im = Image.new("L", (1400, 1000), 0)
    d = ImageDraw.Draw(im)
    blobs(d, r, 14, (0, 420, 1400, 1000), 90, 90)                        # oil, most of it where the work was done
    blobs(d, r, 16, (560, 600, 1250, 1000), 80, 170)
    im = im.filter(ImageFilter.GaussianBlur(22))
    d = ImageDraw.Draw(im)
    for x, y, q in ((250, 330, 92), (330, 420, 92), (560, 260, 64)):     # where tins stood
        d.ellipse([x - q, y - q, x + q, y + q], outline=220, width=14)
    decal(TOP, im.filter(ImageFilter.GaussianBlur(4)), (0, 0, 1.050), up, (0, 1, 0), (.70, .50), "#070707", .25)
    im = Image.new("L", (2100, 1500), 0)
    d = ImageDraw.Draw(im)
    for _ in range(26):                                                  # long cuts along a rule, and many short ones
        x, y, a, L = r.uniform(300, 1700), r.uniform(500, 1450), r.choice((0, 1.571)) + r.gauss(0, .10), r.uniform(200, 700)
        d.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(120, 230), width=r.randint(2, 3))
    for _ in range(130):
        x, y, a, L = r.uniform(900, 2100), 1500 - abs(r.gauss(0, 380)), r.gauss(1.5, .5), r.uniform(20, 160)
        d.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(90, 220), width=r.randint(2, 4))
    decal(TOP, im, (0, 0, 1.050), up, (0, 1, 0), (.70, .50), "#5F5D55", .3)


# ------------------------------------------------------------------------------------------------ the plans'
LEVELS = [(.096, .259), (.2635, .3765), (.381, .494), (.4985, .6115), (.616, .729), (.733, .868)]
SWAPPED, AJAR = 1, 3


def grip(at, w, h, depth, bar, normal="-y", sag=0.0):
    """A cup let into a plate, in a frame, with a bar across it that a hand goes behind. `at`: the middle, on the plate's face."""
    m = Matrix.Translation(at) @ TURN[normal]
    ob = hull([(w * .95, h * .88, .010, -depth - .002), (w + .004, h + .004, .013, -.003), (w + .020, h + .020, .017, -.001), (w + .020, h + .020, .017, .0035),
               (w + .001, h + .001, .012, .0035), (w * .93, h * .84, .009, -depth)], GRAPHITE, bevel=.0012, seg=1, face="-y")
    z = h * .20
    pts = [(-w / 2, z), (-w * .43, z - .002), (0, z - .002 - sag), (w * .43, z - .002), (w / 2, z)]
    b = kit.prism([(x, q + .0075) for x, q in pts] + [(x, q - .0065) for x, q in reversed(pts)], .010, bar, axis="y", at=-.001, bevel=0)
    finish(b, .0025)
    for o in (ob, b):
        o.data.transform(m)


def index_plate(n, x, y, z):
    """A small dark frame with n strokes in its window: which drawer this is."""
    facet(outline(.096, .038, .010, .003, .010, .003), .0045, (x, y, z), FRAME, ch=.0015, holes=[slot(0, 0, .074, .020)], bevel=0)
    box((.078, .0008, .024), (x, y - .0012, z), "card", bevel=0)
    im = Image.new("L", (370, 100), 0)
    d = ImageDraw.Draw(im)
    for i in range(n):
        a = 185 + (i - (n - 1) / 2) * 44
        d.polygon([(a - 2, 18), (a + 18, 18), (a + 2, 82), (a - 18, 82)], fill=255)
    decal("card", im, (x, y - .0016, z), (0, -1, 0), (0, 0, 1), (.074, .020), "#5F5D52", .35)


# The bars of the pulls, from below, left and right: what hands have left of their paint, and how far they are bent.
BARS = ((("cap", 0), ("cap", .001)), (("handled", 0), ("cap", 0)), (("cap", .004), ("handled", 0)), (("handled", 0), ("handled", .001)), (("cap", 0), ("handled", .003)), (("handled", 0), ("handled", 0)))


def plan_front(i, z0, z1, y=-.380, half=.483):
    """A drawer's front: a thick chamfered plate with two pulls let into it and its number in strokes between them."""
    h, c = z1 - z0, (z0 + z1) / 2
    big = [(.012, .012, .050, .012), (.012, .012, .012, .026), (.012, .012, .026, .012), (.012, .026, .012, .012), (.012, .012, .012, .026), (.030, .012, .012, .012)][i]
    w, q = .150, .050
    holes = [slot(s * .28, 0, w + .008, q + .008) for s in (-1, 1)]
    panel(outline(2 * half - .006, h - .004, *big), .008, (0, y + .0245, c), GRAPHITE, bevel=0, holes=holes)
    ob = facet(outline(2 * half, h, *big), .020, (0, y + .020, c), SPARE2 if i == SWAPPED else BROWN, ch=.0065, holes=holes)
    for s in (-1, 1):
        grip((s * .28, y, c), w, q, .026, BARS[i][s > 0][0], sag=BARS[i][s > 0][1])
    index_plate(i + 1, 0, y, c)
    e = half - .019
    bolts([(s * e, v * (h / 2 - .022)) for s in (-1, 1) for v in (-1, 1) if not (max(big) > .025 and (s, v) == {0: (-1, 1), 1: (1, 1), 2: (1, -1), 3: (-1, -1)}[big.index(max(big))])],
          (0, y, c), r=.0050, material="cap", stains="paint" if i in (1, 4) else None)
    return ob


def chart_drawers():
    """1.10 x 0.95 x 0.75. An instrument and plan chest: a graphite frame, six wide shallow drawers, a worktop with a ruled dark inlay."""
    part("body")
    for x in (-.40, .40):                                                # runners, room for a fork between them
        hull([(.20, .60, .03, 0), (.22, .64, .03, .012), (.22, .64, .03, .040)], "rubber", at=(x, 0, 0), bevel=.003)
    hull([(1.030, .680, .050, .030), (1.090, .738, .054, .046), (1.090, .738, .054, .078), (1.066, .716, .046, .089)], GRAPHITE, bevel=.0025)
    for x in (-.17, .17):
        facet(outline(.20, .022, .006, .006, .006, .006), .005, (x, -.3685, .062), FRAME, ch=.002)
    for sx in (-1, 1):
        for sy in (-1, 1):                                               # posts with their outer corner cut off
            o = [(.487, .310), (.487, .366), (.508, .366), (.541, .333), (.541, .310), (.533, .302), (.495, .302)]
            kit.prism([(sx * x, sy * y) for x, y in o], .822, FRAME, axis="z", at=.495, bevel=0)
            finish(last(), .0022)
            if sy < 0:
                for z in (.150, .830):
                    bolt(V(sx * .5245, -.3495, z), (sx, -1, 0), .0075, "cap", "paint")
    box((1.000, .004, .82), (0, .355, .495), GRAPHITE, bevel=0)
    for s in (-1, 1):                                                    # the sides: sheet, and two plates standing off it
        nn = "+x" if s > 0 else "-x"
        box((.006, .620, .82), (s * .508, 0, .495), GRAPHITE, bevel=0)
        lo_ = outline(.590, .405, *((.024, .090, .024, .040) if s > 0 else (.090, .024, .040, .024)))
        up_ = outline(.590, .335, *((.024, .024, .060, .024) if s > 0 else (.024, .024, .024, .060)))
        hole = slot(0, .060, .180, .068)
        vents = [slot(s * -.185 + k * .030, -.095, .011, .070, .018) for k in range(-2, 4)]
        for o, z, hs in ((lo_, .3125, []), (up_, .6985, [hole, *vents])):
            box((.013, .52, .30 if hs else .36), (s * .5175, 0, z), "slot", bevel=0) if not hs else [box((.013, .52, b - a), (s * .5175, 0, (a + b) / 2), "slot", bevel=0) for a, b in ((.545, .712), (.808, .850))]
            p = facet(o, .016, (s * .524, 0, z), BROWN, nn, ch=.006, holes=hs)
            if not hs or s < 0:
                grid(p, .08)
                dent(p, (s * .540, .10 * s, z - .09), .15, .009 if hs else .006, (s, 0, 0))
        grip((s * .540, 0, .7585), .172, .060, .026, "cap", normal=nn)
        for k in range(-2, 4):
            drip((s * .5405, s * (s * -.185 + k * .030), .569), (s, 0, 0), .0035, "paint")
        cut_ = -1 if s < 0 else 1
        bolts([(-cut_ * .265, .172), (cut_ * .205, .172), (-cut_ * .245, -.172), (cut_ * .265, -.172)], (s * .540, 0, .3125), nn, r=.0065, material="cap", stains="paint")
        bolts([(-.265, .138), (.265, .138), (-cut_ * .265, -.138), (cut_ * .225, -.138)], (s * .540, 0, .6985), nn, r=.0065, material="cap", stains="paint")
        sheet([(s * .4755, .770), (s * .4855, .770), (s * .4855, .812), (s * .4755, .812)], .0012 * s, .640, "zinc", axis="y", at=-.010, r=.002)      # the slides, the half that stays
        box((.020, .640, .165), (s * .4960, .0, .815), GRAPHITE, bevel=0)
    box((.970, .002, .640), (0, -.340, .412), "slot", bevel=0)           # the dark between the lower fronts
    box((.984, .690, .003), (0, .005, .7295), GREY, bevel=0)             # what one looks down on behind the top drawer
    box((.972, .004, .030), (0, -.335, .8635), "slot", bevel=0)          # closes the gap over it
    for i, (a, b) in enumerate(LEVELS[:-1]):
        n = len(S.parts["body"]["objs"])
        ob = plan_front(i, a, b)
        m = Matrix.Translation((0, -.003 if i == 0 else 0, 0))
        if i == 4:
            grid(ob, .05)
            dent(ob, (-.10, -.380, .640), .09, .006, (0, -1, 0))
        if i == AJAR:                                                    # it jams: one end is 2 cm out and hangs, the other hardly 1
            for s in (-1, 1):
                box((.002, .060, b - a - .024), (s * .4675, -.325, (a + b) / 2), GREY, bevel=0)
            box((.934, .060, .002), (0, -.325, a + .013), GREY, bevel=0)
            c = V(0, -.360, (a + b) / 2)
            m = Matrix.Translation(c + V(0, -.0145, 0)) @ Matrix.Rotation(math.radians(-.75), 4, "Z") @ Matrix.Rotation(math.radians(.14), 4, "Y") @ Matrix.Translation(-c)
        for o in S.parts["body"]["objs"][n:]:
            o.data.transform(m)

    # Between the drawers and the top a dark band, with slots at the right end and a lock in the middle.
    box((.972, .030, .034), (0, -.345, .8890), GRAPHITE, bevel=0)
    facet(outline(.600, .028, .003, .003, .009, .003), .009, (-.180, -.360, .8870), FRAME, ch=.0025)
    facet(outline(.345, .028, .003, .003, .003, .009), .009, (.3075, -.360, .8870), FRAME, ch=.0025, holes=[slot(.140 - k * .017, 0, .0065, .016, .006) for k in range(7)])
    box((.130, .002, .020), (.397, -.3615, .8870), "slot", bevel=0)
    lathe([(.0110, 0), (.0110, .002), (.0095, .0032), (.0055, .0032), (.0055, .0018), (0, .0018)], (0, -.369, .887), (0, -1, 0), "cap", seg=18, angle=35)
    decal(FRAME, register(17), (-.420, -.369, .887), (0, -1, 0), (0, 0, 1), (.058, .018), "#6A6C69", .4)

    hull([(1.066, .714, .036, .901), (1.100, .750, .046, .912), (1.100, .750, .046, .933), (1.074, .724, .040, .950), (1.018, .668, .034, .950), (1.014, .664, .033, .9470)], FRAME, bevel=.0014)
    facet([(u, v) for u, v in octagon(1.004, .654, .031)], .003, (0, 0, .9465), INLAY, "+z", ch=.0008, bevel=0)
    bolts([(s * .528, v) for s in (-1, 1) for v in (-.20, .20)], (0, 0, .950), "+z", r=.0055, material="cap")

    part("drawer")
    a, b = LEVELS[-1]
    plan_front(5, a, b)
    front_y, back, hi = -.3520, .280, .845
    box((.936, back - front_y, .0015), (0, (back + front_y) / 2, .7455), GREY, bevel=0)
    box((.934, .0015, .1000), (0, front_y + .0015, .7955), GREY, bevel=0)                    # the front has an inner skin
    for s in (-1, 1):
        sheet([(s * .4620, .7455), (s * .4685, .7455), (s * .4685, hi), (s * .4625, hi), (s * .4625, hi - .008)], .0014 * s, back - front_y, GREY, axis="y", at=(back + front_y) / 2, r=.002, k=2)
        sheet([(s * .4705, .774), (s * .4805, .774), (s * .4805, .778), (s * .4740, .778), (s * .4740, .804), (s * .4805, .804), (s * .4805, .808), (s * .4705, .808)], .0010 * s, .615, "steel", axis="y", at=-.038, r=.001, k=1)
        for yy in (-.30, -.10, .08, .22):
            rivet((s * .4742, yy, .791), (s, 0, 0), .0042, "zinc", None)
        for yy in (-.20, .0, .16):
            disc((s * .4742, yy, .791), (1, 0, 0), .0042, .0008, "slot", seg=12, bevel=0)
        box((.007, .012, .020), (s * .4765, .264, .791), "rubber", bevel=.001)
    sheet([(back - .010, .7455), (back, .7455), (back, hi), (back - .006, hi), (back - .006, hi - .008)], -.0014, .936, GREY, r=.002, k=2)
    box((.930, back - front_y - .010, .0030), (0, (back + front_y) / 2, .7478), LINER, bevel=0)
    for s in (-1, 1):                                                    # strips round the film hold it down
        box((.0245, back - front_y - .010, .0030), (s * .4550, (back + front_y) / 2, .7487), LINER, bevel=.0008)
    for y, w in ((-.3418, .017), (.2670, .012)):
        box((.886, w, .0030), (0, y, .7487), LINER, bevel=.0008)
    z = (a + b) / 2 + .050 * .20 - .002                                  # the tag hangs from the bar of the right pull
    k = V(.243, -.387, z - .012)
    seal(k, "drawer", turn=-6, loop=[k + V(-.0045, -.0005, .004), k + V(-.0025, -.0005, .0165), k + V(0, .006, .0215), k + V(.0025, .0135, .012), k + V(.0040, .004, .0015), k + V(.0045, -.001, -.008)])
    chart(-.445, .445, -.334, .262, .7500)
    ruled()


def chart(x0, x1, y0, y1, z):
    """A plan of the port on heavy film: flat where things lie, its far edge and one corner have curled."""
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
            row.append(bm.verts.new((x + .002 * mnoise.noise(V(y * 6, 0, 3)), y, z - .0002 + q + c)))
        grid_.append(row)
    for p, q in zip(grid_, grid_[1:]):
        for j in range(m):
            bm.faces.new((p[j], q[j], q[j + 1], p[j + 1]))
    ob = kit._finish(bm, "chart", angle=80)
    if ob.data.polygons[0].normal.z < 0:
        ob.data.flip_normals()
    r = random.Random(3)
    W, H = 1500, 1000
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    for k in range(1, 15):                                               # a grid, the quay's edge, sheds and tracks
        d.line([(W * k / 15, 50), (W * k / 15, H - 50)], fill=55, width=1)
    for k in range(1, 10):
        d.line([(50, H * k / 10), (W - 50, H * k / 10)], fill=55, width=1)
    d.rectangle([40, 40, W - 40, H - 40], outline=170, width=3)
    d.line([(40, 330), (420, 330), (480, 270), (900, 270), (900, 470), (1080, 470), (1080, 220), (W - 40, 220)], fill=230, width=5, joint="curve")
    for x in range(90, 1400, 150):
        if not 830 < x < 1080 and r.random() < .85:
            w, h = r.randint(70, 125), r.randint(90, 210)
            d.rectangle([x, 560, x + w, 560 + h], outline=200, width=3)
            for q in range(560 + 14, 560 + h, 14):
                d.line([(x, q), (x + w, q)], fill=80, width=1)
    for y in (850, 868, 905):
        d.line([(40, y), (700, y), (960, y - 60), (W - 40, y - 60)], fill=150, width=2)
    for x, y, q in ((640, 170, 60), (640, 170, 44), (1240, 400, 90)):
        d.ellipse([x - q, y - q, x + q, y + q], outline=140, width=2)
    at, size = ((x0 + x1) / 2, (y0 + y1) / 2, z), (x1 - x0, y1 - y0)
    decal("chart", im, at, (0, 0, 1), (0, 1, 0), size, "#14181A", .12)
    im = Image.new("L", (W, H), 0)                                       # folds, and what damp has done
    d = ImageDraw.Draw(im)
    for x in (W * .25, W * .5, W * .75):
        d.line([(x, 0), (x + 4, H)], fill=120, width=10)
    d.line([(0, H * .52), (W, H * .52 + 5)], fill=120, width=10)
    d.ellipse([1010, 590, 1340, 880], outline=150, width=9)
    d.ellipse([1020, 600, 1330, 870], fill=46)
    for k in range(60):
        d.rectangle([k, k, W - k, H - k], outline=int(150 * (1 - k / 60) ** 1.5))
    decal("chart", im.filter(ImageFilter.GaussianBlur(5)), at, (0, 0, 1), (0, 1, 0), size, "#2C2820", .1)


def ruled():
    """The inlay of the worktop: a faint measuring grid, scratches, rings of wet tins; and grease below the pulls."""
    r = random.Random(8)
    k = 1900
    W, H = int(1.004 * k), int(.654 * k)
    top = lambda im, col, worn: decal(INLAY, im, (0, 0, .9495), (0, 0, 1), (0, 1, 0), (1.004, .654), col, worn)  # noqa: E731
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    p = .05 * k
    for i in range(1, 20):
        d.line([(i * p + 4, 60), (i * p + 4, H - 60)], fill=150 if i % 5 == 0 else 75, width=3 if i % 5 == 0 else 2)
    for i in range(1, 13):
        d.line([(60, i * p), (W - 60, i * p)], fill=150 if i % 5 == 0 else 75, width=3 if i % 5 == 0 else 2)
    for i in range(1, 96):                                               # a rule along the front edge
        x = 60 + i * .01 * k
        d.line([(x, H - 26), (x, H - (62 if i % 10 == 0 else 50 if i % 5 == 0 else 40))], fill=230, width=3)
    top(im, "#5D6260", .42)
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    for _ in range(60):
        x, y, q = r.uniform(120, W - 120), H - abs(r.gauss(0, 260)), r.uniform(20, 80)
        d.ellipse([x - q * 2, y - q * .5, x + q * 2, y + q * .5], fill=r.randint(20, 60))
    im = im.filter(ImageFilter.GaussianBlur(14))
    d = ImageDraw.Draw(im)
    for _ in range(90):
        x, y, a, L = r.uniform(0, W), r.uniform(0, H), r.uniform(-.7, .7) + r.choice((0, 0, 1.5)), abs(r.gauss(0, 260)) + 30
        d.line([(x, y), (x + math.cos(a) * L, y - math.sin(a) * L)], fill=r.randint(90, 230), width=r.randint(2, 4))
    top(im, "#555550", .38)
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    for x, y, q, f in ((1230, 830, 82, 200), (1370, 700, 82, 130), (430, 420, 120, 160)):
        d.ellipse([x - q, y - q, x + q, y + q], outline=f, width=10)
        s = r.uniform(0, 300)
        d.arc([x - q - 4, y - q - 4, x + q + 4, y + q + 4], s, s + 70, fill=0, width=20)     # not all the way round
    top(im.filter(ImageFilter.GaussianBlur(2.5)), "#6C685C", .40)
    k, w, lo, hi = 1200, 1.0, .09, .88
    W, H = int(w * k), int((hi - lo) * k)
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    for a, b in LEVELS:
        for x in (-.28, .28):
            cx, cy = W / 2 + x * k, (hi - (a + b) / 2) * k
            blobs(d, r, r.randint(5, 14), (cx - 100, cy + 34, cx + 100, cy + 62), 26, 100)
    decal(BROWN, im.filter(ImageFilter.GaussianBlur(10)), (0, -.380, (lo + hi) / 2), (0, -1, 0), (0, 0, 1), (w, hi - lo), "#0B0908", .2)


SHOTS = {}
