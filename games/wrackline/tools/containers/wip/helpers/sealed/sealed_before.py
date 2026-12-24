"""The company's sealed case and the ship's safe: what is worth the noise."""
import marks
from PIL import Image, ImageDraw, ImageFilter
from box import *

CASE = plastic("case", "#111417", rough=.76, wear=.42, dirt=.42, fade=.20, under="#4A4D4F")
BUMPER = plastic("bumper", "#0D0E0F", rough=.84, wear=.68, dirt=.62, fade=.16, under="#6A6D6F")
# Wear below nothing: the kit then draws no even row of specks along the edges, and chips() puts the few hard knocks where they belong.
SAFE = paint("safe_green", "#0E1412", rough=.42, wear=-.16, rust=.16, dirt=.45, fade=.10, primer="#2B2A26", patches=.2)
SAFE_DOOR = paint("safe_door", "#0E1412", rough=.40, wear=-.24, rust=.12, dirt=.42, fade=.10, primer="#2B2A26", patches=.12)
SAFE_IN = paint("safe_in", "#3B3F39", rough=.55, wear=.22, rust=.10, dirt=.55, fade=0, primer="#2B2A26", patches=.2)
LIB["case_foam"] = dict(kind="soft", col="#74787A", rough=.97, grain=.003, bump=.7, dirt=.16)
LIB["foam"] = dict(kind="soft", col="#383C3E", rough=.97, grain=.004, bump=.5, dirt=.26)
LIB["latch"] = dict(kind="bare", col="#6A6D6E", rough=.42, rust=.10, dirt=.45)
LIB["old_brass"] = dict(kind="bare", col="#484132", rough=.46, rust=0, dirt=.75)
LIB["worn_brass"] = dict(kind="bare", col="#6B5E40", rough=.40, rust=0, dirt=.45)
LIB["worn_steel"] = dict(kind="bare", col="#6C6D6B", rough=.33, rust=.12, dirt=.45)
LIB["ledger"] = dict(kind="soft", col="#4A4032", rough=.92, dirt=.5)


# ------------------------------------------------------------------------------------------------ moulded shapes
def mould(rings, material, seg=5, bevel=0.0, angle=35, closed=False):
    """A skin over rounded oblongs, one above the other: (z, half width, front, back, corner radius)."""
    bm = bmesh.new()
    rows = []
    for z, hx, y0, y1, r in rings:
        row = []
        for sx, sy, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
            cx, cy = sx * (hx - r), (y1 - r) if sy > 0 else (y0 + r)
            for k in range(seg + 1):
                a = math.radians(a0 + 90 * k / seg)
                row.append(bm.verts.new((cx + r * math.cos(a), cy + r * math.sin(a), z)))
        rows.append(row)
    n = len(rows[0])
    for a, b in list(zip(rows, rows[1:])) + ([(rows[-1], rows[0])] if closed else []):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    if not closed:
        bm.faces.new(rows[0])
        bm.faces.new(rows[-1])
    ob = kit._finish(bm, material, angle=angle)
    return finish(ob, bevel) if bevel else ob


def bumpers(z0, z1, up):
    """The four thick corners at the foot of the case, or at the top of its lid, with two grooves round them."""
    e, r, prof = .014, .068, []
    for z in ((z0 + .030, z0 + .046) if up else (z1 - .046, z1 - .030)):
        prof += [(z - .0075, 0), (z - .0015, .0038), (z + .0015, .0038), (z + .0075, 0)]
    if up:
        prof = [(z0, 0)] + prof + [(z1 - .012, 0), (z1 - .0035, .0045), (z1, e)]
    else:
        prof = [(z0, e), (z0 + .0035, .0045), (z0 + .012, 0)] + prof + [(z1, 0)]
    ob = mould([(z, .600 - i, -.360 + i, .360 - i, r - i) for z, i in prof], BUMPER, seg=5)
    core = mould([(z, .562, -.322, .322, .05) for z in ((.500, .600) if up else (.020, .20))], BUMPER)
    cut(ob, core, box((.94, 1, 1), (0, 0, .3), BUMPER, bevel=0), box((2, .47, 1), (0, 0, .3), BUMPER, bevel=0), bevel=0)
    for sx in (-1, 1):                                                   # what every wall and tailgate has met first
        for sy in (-1, 1):
            z = z1 - .004 if up else z0 + .035
            decal(BUMPER, scratches(3 + sx + 3 * sy + 7 * up, .25 if up else 0), (sx * .578, sy * .338, z), (sx, sy, .55 if up else 0), (0, 0, 1), (.13, .11), "#6A6D6F", .30)
    return finish(ob, .0025, seg=1, angle=50)


def bent(points, r, k=4):
    """A line with its corners rounded: each is replaced by an arc that begins r before it."""
    p = [Vector(q) for q in points]
    out = [p[0]]
    for a, b, c in zip(p, p[1:], p[2:]):
        s, e = b + (a - b).normalized() * r, b + (c - b).normalized() * r
        out += [s * (1 - t) ** 2 + b * 2 * t * (1 - t) + e * t * t for t in (i / k for i in range(k + 1))]
    return out + [p[-1]]


RIB = [(.0180, -.0045), (.0172, .0003), (.0128, .0020), (.0088, .0070), (.0056, .0106), (0, .0125)]     # out from the flat top, up from the skin


def rib(path, across, flat=.030, ramps=(.0, .0), material=CASE):
    """A rib as a mould makes it: hollow where it leaves the skin, round where it turns. path: on the skin; ramps: how long its ends take to rise."""
    p, across = [Vector(q) for q in path], Vector(across)
    for end, r in ((0, ramps[0]), (-1, ramps[1])):                       # more points where it rises
        if r:
            a, b = (p[0], p[1]) if end == 0 else (p[-1], p[-2])
            more = [a + (b - a).normalized() * r * t for t in (.35, .7, 1)]
            p = [a] + more + p[1:] if end == 0 else p[:-1] + more[::-1] + [a]
    run = [0.0]
    for a, b in zip(p, p[1:]):
        run.append(run[-1] + (b - a).length)
    cross = [(-flat / 2 - u, h) for u, h in RIB] + [(flat / 2 + u, h) for u, h in RIB[::-1]]
    bm, rows = bmesh.new(), []
    middle = sum(p, V(0, 0, 0)) / len(p) * .5 + V(0, 0, .15)
    for i, q in enumerate(p):
        n = (p[min(i + 1, len(p) - 1)] - p[max(i - 1, 0)]).normalized().cross(across)
        if n.dot(q - middle) < 0:
            n = -n
        f = min(smooth(run[i] / ramps[0]) if ramps[0] else 1, smooth((run[-1] - run[i]) / ramps[1]) if ramps[1] else 1)
        rows.append([bm.verts.new(q + across * u + n * (h * f if h > 0 else h - .002 * (1 - f))) for u, h in cross])
    for a, b in zip(rows, rows[1:]):
        for k in range(len(cross) - 1):
            bm.faces.new((a[k], a[k + 1], b[k + 1], b[k]))
    for r in (rows[0], rows[-1]):
        bm.faces.new(r)
    for r, q in zip(rows, rows[1:]):
        bm.faces.new((r[0], q[0], q[-1], r[-1]))
    return kit._finish(bm, material, angle=60)


def pad(x, z, w, h, y0, y1, r=.012, material=CASE):
    """A raised bed on the front, with a slope to its sides and round edges."""
    ob = mould([(q, w / 2 + o, z - h / 2 - o, z + h / 2 + o, r + max(0, o)) for o, q in
                ((.0070, -y0 - .012), (.0070, -y0), (.0045, -y0 + .0018), (.0025, -y0 + .0060), (-.0010, -y1 - .0085), (-.0024, -y1 - .0045), (-.0048, -y1 - .0014), (-.0082, -y1))], material, seg=4)
    ob.data.transform(Matrix(((1, 0, 0, x), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
    return ob


def blot(w, h, seed, size, share, soft=.18, wiped=()):
    """Patches of dust: the grey of a cloud above some height. wiped: strokes (x, y, x, y, width) in shares, that a sleeve has cleaned."""
    r = np.random.default_rng(seed)
    a = np.zeros((h, w), np.float32)
    for k, f in ((1, .5), (2.3, .3), (6, .2), (17, .16)):
        g_ = Image.fromarray(r.random((max(2, int(h / size * k)), max(2, int(w / size * k)))).astype(np.float32))
        a += np.asarray(g_.resize((w, h), Image.BICUBIC)) * f
    lo, hi = np.quantile(a, 1 - share), np.quantile(a, 1 - share) + soft * a.std() * 6
    a = np.clip((a - lo) / (hi - lo), 0, 1)
    if wiped:
        im = Image.new("L", (w, h), 0)
        d = ImageDraw.Draw(im)
        for x0, y0, x1, y1, t in wiped:
            for i in range(7):                                           # a stroke is many streaks
                o = (i / 6 - .5) * t * h
                d.line([(x0 * w, y0 * h + o), ((x0 + x1) / 2 * w, (y0 + y1) / 2 * h + o + .03 * h), (x1 * w, y1 * h + o)], fill=int(r.integers(120, 255)), width=max(2, int(t * h / 6)))
        a *= 1 - np.asarray(im.filter(ImageFilter.GaussianBlur(3)), np.float32) / 255 * .85
    v, u = np.mgrid[0:h, 0:w]
    a *= np.clip(np.minimum(np.minimum(u, w - 1 - u) / (w * .06), np.minimum(v, h - 1 - v) / (h * .08)), 0, 1)
    return Image.fromarray((a * 255).astype(np.uint8))


def rubbed(seed, w, h, n, long, slope=.03):
    """Long scrapes that run side by side: another case was pushed past, or a strap has worked there."""
    r, im = random.Random(seed), Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, y, q = r.uniform(0, w), r.gauss(h / 2, h / 6), r.uniform(.2, 1) * long * w
        for i in range(r.randint(1, 5)):
            o, s = i * r.uniform(2, 6), r.uniform(-slope, slope)
            d.line([(x + r.uniform(0, 30), y + o), (x + q * r.uniform(.6, 1), y + o + q * s)], fill=r.randint(50, 210), width=r.choice((1, 1, 2, 3)))
    return im


def torn_line(a, b, rough, n, seed):
    """Points from a to b along which something was torn."""
    r = random.Random(seed)
    a, b = Vector((*a, 0)), Vector((*b, 0))
    side = Vector((-(b - a).y, (b - a).x, 0)).normalized()
    return [tuple((a + (b - a) * ((i + r.uniform(-.3, .3)) / n) + side * r.uniform(-rough, rough))[:2]) for i in range(1, n)]


def ragged(front, back, y0, y1, material="foam"):
    """A cutter between two torn outlines (x, z), so that the break slopes."""
    bm = bmesh.new()
    a, b = [bm.verts.new((x, y0, z)) for x, z in front], [bm.verts.new((x, y1, z)) for x, z in back]
    bm.faces.new(a)
    bm.faces.new(b)
    for i in range(len(a)):
        j = (i + 1) % len(a)
        bm.faces.new((a[i], a[j], b[j]))
        bm.faces.new((a[i], b[j], b[i]))
    return kit._finish(bm, material)


def oblong(x, y, w, h, r, turn=0.0, k=4):
    """The outline of a hole with round corners."""
    m, out = Matrix.Rotation(math.radians(turn), 2), []
    for sx, sy, a0 in ((1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)):
        for i in range(k + 1):
            a = math.radians(a0 + 90 * i / k)
            q = m @ Vector((sx * (w / 2 - r) + r * math.cos(a), sy * (h / 2 - r) + r * math.sin(a)))
            out.append((x + q.x, y + q.y))
    return out


def scored(w, d, pitch, seed=4):
    """Foam cut in cubes that can be pulled out: the lines of the knife."""
    r = random.Random(seed)
    k = 1000
    im = Image.new("L", (int(w * k), int(d * k)), 0)
    dr = ImageDraw.Draw(im)
    for n, long, side in ((int(w / pitch), d, 0), (int(d / pitch), w, 1)):
        for i in range(1, n):
            at, q = i * pitch * k, 0.0
            while q < long * k:
                L = r.uniform(60, 190)
                if r.random() < .93:
                    a, b = at + r.uniform(-1, 1), at + r.uniform(-1, 1)
                    dr.line([(a, q), (b, q + L)] if side == 0 else [(q, a), (q + L, b)], fill=r.randint(90, 200), width=2)
                q += L
    return im


RIBS = (-.25, -.10, .10, .25)


def sealed_case():
    """1.20 x 0.62 x 0.72. A moulded transport case: ribs, thick corners, a rubber lip, two lever latches."""
    k = KINDS["sealed_case"]["opening"]["parts"]
    part("body")
    lip, back = .412, .334
    mould([(.012, .552, -.312, .312, .04), (.016, .560, -.320, .320, .046), (.026, .566, -.326, .326, .05), (.374, .575, -.335, .331, .05),
           (.382, .587, -.349, back, .056), (.386, .588, -.350, back, .057), (lip - .003, .588, -.350, back, .057), (lip, .585, -.347, back - .003, .054),
           (lip, .554, -.314, .312, .03), (lip - .004, .551, -.311, .309, .028), (.021, .547, -.307, .305, .028)], CASE)
    mould([(.4115, .586, -.348, .332, .055), (.4135, .5895, -.3515, .3345, .058), (.4190, .5905, -.3525, .335, .059), (.4235, .5885, -.3505, .3342, .057), (.4250, .583, -.345, .329, .052),
           (.4235, .578, -.340, .324, .047), (.4180, .5755, -.3375, .322, .044), (.4115, .575, -.337, .321, .044)], "rubber", closed=True, angle=60)
    bumpers(0, .125, False)
    for x in RIBS:
        rib([(x, -.3262, .034), (x, -.3350, .374), (x, -.3365, .386)], (1, 0, 0), ramps=(.030, 0))
        rib([(x, .3262, .034), (x, .3310, .374), (x, .3315, .388)], (1, 0, 0), ramps=(.030, .012))
    for s in (-1, 1):
        for y in (-.135, .135):
            rib([(s * .5662, y, .034), (s * .5750, y, .374), (s * .5765, y, .386)], (0, 1, 0), ramps=(.030, 0))
        _side_handle(s)
    _foam_bed()
    # The lamp in its bezel, a hand's breadth under the edge of the lid.
    zz = .396
    bez = plate(.046, .019, .008, (0, -.352, zz), "latch", corner=.006, holes=[(0, 0, .0156, .0064)], bevel=.0012)
    box((.017, .002, .008), (0, -.3512, zz), "slot", bevel=0)
    for x in (-.0165, .0165):
        stud((x, -.356, zz), (0, -1, 0), .0026)
    # Pressure valve: turned by hand before the case is opened.
    lathe([(.030, -.004), (.030, .004), (.027, .007), (.022, .007), (.022, .004), (.0195, .004), (.0195, .014), (.018, .016), (.010, .016), (.009, .0145), (0, .0145)], (0, -.332, .255), (0, -1, 0), BUMPER, seg=20, angle=40)
    for i in range(10):
        a = math.pi * 2 * i / 10
        rod((.0198 * math.cos(a), -.336, .255 + .0198 * math.sin(a)), (.0198 * math.cos(a), -.347, .255 + .0198 * math.sin(a)), .0024, BUMPER, seg=6)
    box((.021, .003, .003), (0, -.3482, .255), "latch", bevel=.0006)
    for s in (-1, 1):
        _latch_bed(s * .36)
    for x in (-.36, 0, .36):                                             # hinges, body half
        box((.10, .006, .055), (x, back + .003, .383), "latch", bevel=0)
        for q in (-.034, .034):
            rod((x + q - .015, .340, .420), (x + q + .015, .340, .420), .0075, "latch", seg=16)
            stud((x + q, back + .006, .372), (0, 1, 0), .0045)
    decal(CASE, marks.arrows(), (-.18, -.334, .235), (0, -1, 0), (0, 0, 1), (.075, .075), "#5C605F", .45)
    decal(CASE, marks.glass(), (.18, -.334, .235), (0, -1, 0), (0, 0, 1), (.075, .075), "#5C605F", .45)
    decal(CASE, marks.umbrella(), (.18, -.334, .145), (0, -1, 0), (0, 0, 1), (.070, .070), "#5C605F", .5)

    _travelled()

    part("lamp", (0, -.352, zz))
    prism([(math.copysign(abs(math.cos(a)) ** .6, math.cos(a)) * .0074, zz + math.copysign(abs(math.sin(a)) ** .7, math.sin(a)) * .0029) for a in [math.pi * 2 * i / 24 for i in range(24)]], .0032, "lamp", axis="y", at=-.3533, bevel=.0008)

    part("lid", g(*k[0]["hinge"]))
    b0 = .4265
    mould([(b0 + .075, .550, -.310, .306, .026), (b0 + .001, .553, -.313, .309, .028), (b0, .556, -.316, .312, .03), (b0, .585, -.347, back - .003, .054), (b0 + .003, .588, -.350, back, .057),
           (.448, .588, -.350, back, .057), (.452, .587, -.349, back, .056), (.460, .575, -.335, .331, .05), (.575, .567, -.327, .327, .05), (.593, .561, -.321, .321, .05),
           (.602, .551, -.311, .311, .046), (.606, .538, -.298, .298, .04), (.606, .505, -.265, .265, .03), (.602, .500, -.260, .260, .03)], CASE)
    bumpers(.500, .620, True)
    for x in RIBS:                                                       # from the front over the top to the back
        rib([(x, -.3368, .452)] + bent([(x, -.3350, .460), (x, -.3235, .608), (x, -.274, .6070)], .034) + [(x, -.258, .6050), (x, -.236, .6028), (x, .236, .6028), (x, .258, .6050)] + bent([(x, .274, .6070), (x, .3235, .608), (x, .3310, .460)], .034) + [(x, .3318, .452)], (1, 0, 0))
    for s in (-1, 1):
        for y in (-.135, .135):
            rib([(s * .5768, y, .452)] + bent([(s * .5750, y, .460), (s * .5635, y, .608), (s * .505, y, .6060), (s * .440, y, .5985)], .024), (0, 1, 0), ramps=(0, .040))
        _keeper(s * .36)
    _egg_foam(.556, -.316, .312, .456)
    for x in (-.36, 0, .36):
        box((.10, .006, .050), (x, back + .003, .456), "latch", bevel=0)
        rod((x - .0185, .340, .420), (x + .0185, .340, .420), .0075, "latch", seg=16)
        box((.034, .005, .016), (x, .3365, .4285), "latch", bevel=0)
        for q in (-.034, .034):
            stud((x + q, back + .006, .463), (0, 1, 0), .0045)

    for node, x in (("latch_L", -.36), ("latch_R", .36)):
        part(node, (x, -.36, .40))
        _lever(x)
    seal((.36, -.374, .3225), "latch_R", turn=-5)


def _foam_bed():
    """Foam on the walls and a thick bed of it, with holes cut for what the case was made for. Someone tore out more than belonged to him."""
    y = .286                                                             # the walls' own face
    ob = mould([(.06, .551, -.311, .309, .028), (.396, .551, -.311, .309, .028), (.401, .546, -.306, .304, .024), (.401, .513, -.293, .291, .020), (.396, .508, -.288, .286, .016), (.06, .508, -.288, .286, .016)], "foam", closed=True, angle=50)
    edge = [(.186, .392)] + torn_line((.186, .392), (.258, .338), .007, 8, 3) + [(.258, .338)] + torn_line((.258, .338), (.345, .386), .007, 10, 5) + [(.345, .386)]
    r = random.Random(17)
    cut(ob, ragged([(.170, .43)] + edge + [(.360, .43)], [(.176, .43)] + [(x + (.260 - x) * .16, z + .013 + r.uniform(-.005, .005)) for x, z in edge] + [(.350, .43)], .280, .3095), bevel=0)
    seams = Image.new("L", (1000, 340), 0)                               # it is glued up from sheets
    d = ImageDraw.Draw(seams)
    r = random.Random(6)
    for z in (118, 226):
        for x in range(0, 1000, 40):
            d.line([(x, z + r.uniform(-1, 1)), (x + 41, z + r.uniform(-1, 1))], fill=r.randint(120, 255), width=2)
    for n, at in (((0, -1, 0), (0, y, .23)), ((0, 1, 0), (0, -.288, .23))):
        decal("foam", seams, at, n, (0, 0, 1), (1.0, .34), "#17191A", .15)
    p, z = .032, KINDS["sealed_case"]["opening"]["inside"][1] - KINDS["sealed_case"]["opening"]["inside half"][1]    # what is found lies on it
    deep = z - .064
    bed = box((1.09, .61, z - .022), (0, 0, (z + .022) / 2), "case_foam", bevel=0)
    body = oblong(-.180, .175, .200, .060, .012)                         # an instrument with a grip
    grip = oblong(-.226, .115, .050, .120, .012, -12)
    holes = [prism(q, .20, "case_foam", axis="z", at=low + .10, bevel=0) for q, low in (
        (body, deep), (grip, deep), (oblong(-.405, .188, .058, .150, .010), deep + .006), (oblong(.075, .188, .092, .092, .0459), deep), (oblong(.200, .188, .092, .092, .0459), deep),
        (oblong(.075, .085, .058, .058, .0289), z - .044), (oblong(.175, .085, .058, .058, .0289), z - .044), (oblong(.395, .105, .054, .270, .012), z - .054),
        (oblong(-.400, -.150, .110, .160, .012), z - .050), (oblong(-.070, -.170, .300, .052, .012), z - .050), (oblong(.240, -.170, .120, .090, .012), z - .044))]
    cut(bed, *holes, bevel=0)
    line = [(.371, .236)] + torn_line((.371, .236), (.285, .205), .006, 6, 11) + torn_line((.285, .205), (.268, .110), .009, 8, 12) + torn_line((.268, .110), (.371, .026), .008, 9, 13) + [(.371, .026)]
    cut(bed, prism(line + [(.380, .026), (.380, .236)], .20, "case_foam", axis="z", at=z - .050 + .10, bevel=0), bevel=0)
    finish(bed, .0022, seg=1, angle=40)
    _torn_face(line, .3705, z)
    decal("case_foam", scored(1.024, .576, p), (0, 0, z), (0, 0, 1), (0, 1, 0), (1.024, .576), "#33373A", .30)
    k = 1000
    fresh = Image.new("L", (int(.16 * k), int(.26 * k)), 0)              # torn foam is paler than what was cut long ago
    ImageDraw.Draw(fresh).polygon([((x - .245) * k, (.262 - yy) * k) for x, yy in line], fill=200)
    decal("case_foam", fresh.filter(ImageFilter.GaussianBlur(2)), (.325, .132, z - .020), (0, 0, 1), (0, 1, 0), (.16, .26), "#8B8F90", .45)
    for _ in range(6):                                                   # and leaves crumbs
        x, yy, q = r.gauss(.27, .05), r.gauss(.10, .07), r.uniform(.003, .0075)
        if x > .36 or yy > .28 or abs(x - .19) < .075 and yy > .04:
            continue
        lump = box((q * 1.6, q * 1.2, q), (x, yy, z + q * .45), "case_foam", rot=(0, 0, r.uniform(0, 180)), bevel=0)
        for v in lump.data.vertices:
            v.co += V(r.uniform(-1, 1), r.uniform(-1, 1), 0) * q * .35


def _torn_face(line, x1, top):
    """Where a handful was pulled out: from the torn line it falls off in lumps to the hole beside it."""
    bm, rows, n = bmesh.new(), [], 8
    wide = max(x1 - x for x, _ in line)
    pts = [tuple(a[q] + (b[q] - a[q]) * t for q in (0, 1)) for a, b in zip(line, line[1:]) for t in (0, .5)] + [line[-1]]
    for x, y in pts:
        row, low = [], .040 * min(1, (x1 - x) / wide * 1.5)
        for i in range(n + 1):
            t = i / n
            q = V(x + (x1 - x) * t, y, 0)
            lump = mnoise.noise(q * 62 + V(3, 1, 0)) * .010 + mnoise.noise(q * 150) * .005
            row.append(bm.verts.new((q.x + lump * .3 * (0 < t < 1), y + lump * .4 * (0 < t < 1), top - .0004 - low * min(1, t * 1.25) ** .7 + lump * math.sin(math.pi * min(1, t * 1.05)) * min(1, low / .02))))
        row.append(bm.verts.new((x1 + .001, y, top - .052)))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for i in range(n + 1):
            bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
    ob = kit._finish(bm, "case_foam", angle=75)
    if sum(f.normal.z * f.area for f in ob.data.polygons) < 0:
        ob.data.flip_normals()


def _travelled():
    """What years of lorries and quays leave on a black case: dust that lies, sleeves that wiped it, and what rubbed past."""
    decal(CASE, blot(1100, 640, 5, 260, .62, wiped=((.52, .80, .80, .70, .16), (.12, .72, .30, .84, .13), (.60, .35, .74, .30, .10))), (0, 0, .606), (0, 0, 1), (0, 1, 0), (1.10, .62), "#4E4A41", .10)
    decal(CASE, rubbed(3, 1100, 640, 34, .30, .25), (0, 0, .606), (0, 0, 1), (0, 1, 0), (1.05, .60), "#505355", .45)
    decal(CASE, blot(1100, 200, 9, 420, .30, .40), (0, -.334, .130), (0, -1, 0), (0, 0, 1), (1.14, .18), "#2E2B26", .35)
    decal(CASE, rubbed(8, 1100, 200, 26, .22), (0, -.337, .285), (0, -1, 0), (0, 0, 1), (1.10, .16), "#46494B", .40)
    decal(CASE, rubbed(12, 1100, 160, 22, .16), (0, -.335, .520), (0, -1, 0), (0, 0, 1), (1.10, .11), "#46494B", .40)
    for s in (-1, 1):
        decal(CASE, rubbed(15 + s, 600, 300, 20, .3), (s * .572, 0, .30), (s, 0, 0), (0, 0, 1), (.60, .30), "#46494B", .40)


def _side_handle(s):
    """A sprung handle on a steel plate, folded down."""
    n = "+x" if s > 0 else "-x"
    x = s * .574
    plate(.170, .118, .005, (x, 0, .262), "latch", normal=n, corner=.012, bevel=.0012)
    plate(.142, .080, .003, (x + s * .0032, 0, .252), "slot", normal=n, corner=.010, bevel=0)
    for y in (-.074, .074):
        for zz in (.214, .310):
            stud((x + s * .0025, y, zz), (s, 0, 0), .0045)
    for y in (-.058, .058):
        box((.018, .020, .020), (x + s * .009, y, .300), "latch", bevel=.002)
    X = x + s * .015
    cable([(X, -.048, .300), (X, -.066, .296), (X + s * .001, -.068, .270), (X + s * .002, -.062, .236), (X + s * .002, -.045, .229), (X + s * .002, 0, .229), (X + s * .002, .045, .229), (X + s * .002, .062, .236),
           (X + s * .001, .068, .270), (X, .066, .296), (X, .048, .300)], .0045, "latch", res=2)
    lathe([(.008, -.050), (.0115, -.047), (.0125, -.040), (.0118, -.030), (.0125, -.020), (.0118, -.010), (.0125, 0), (.0118, .010), (.0125, .020), (.0118, .030), (.0125, .040), (.0115, .047), (.008, .050)],
          (X + s * .002, 0, .229), (0, 1, 0), "rubber", seg=10, angle=60)


def _latch_bed(x):
    """The box's half of a latch: a raised bed with a hollow, so that nothing can knock the lever open."""
    ob = pad(x, .3400, .118, .130, -.330, -.3690)
    cut(ob, box((.30, .2, .06), (x, -.35, .4390), CASE, bevel=0), box((.088, .040, .20), (x, -.371, .409), CASE, bevel=0), bevel=0)
    finish(ob, .003, seg=1)
    box((.078, .003, .095), (x, -.3512, .357), "latch", bevel=.0006)
    for s in (-1, 1):
        box((.004, .016, .024), (x + s * .0405, -.3565, .399), "latch", bevel=.0008)
    rod((x - .0445, -.36, .400), (x + .0445, -.36, .400), .0036, "latch", seg=12)
    torus((x, -.3555, .3235), (1, 0, 0), .0085, .0018, "latch", seg=16, rseg=6)


def _lever(x):
    """The lever: pressed steel, turned over at its sides, with a lip for the fingers."""
    out = [(-.3610, .4045), (-.3640, .4025), (-.3655, .398), (-.3655, .336), (-.3670, .327), (-.3710, .3185), (-.3760, .3135)]
    inn = [(y + .0022 if i < 5 else y + .0008, z + (.0 if i < 5 else -.0022)) for i, (y, z) in enumerate(out)]
    ob = prism(out + inn[::-1], .072, "latch", at=x, bevel=0)
    cut(ob, box((.007, .03, .013), (x, -.367, .3275), "latch", bevel=0), bevel=.0007)
    for s in (-1, 1):
        prism([(-.3645, .403), (-.3645, .333), (-.3575, .338), (-.3560, .398), (-.3585, .4045)], .0022, "latch", at=x + s * .0349, bevel=.0004)
    prism([(-.3672, .388), (-.3672, .350), (-.3645, .345), (-.3645, .393)], .036, "latch", at=x, bevel=.0010)
    for s in (-1, 1):
        stud((x + s * .027, -.3655, .391), (0, -1, 0), .0034)


def _keeper(x):
    """The lid's half: cheeks on both sides, between them the plate the lever pulls down."""
    for s in (-1, 1):
        prism([(-.31, .4285), (-.3670, .4285), (-.3670, .470), (-.3630, .482), (-.333, .515), (-.31, .515)], .018, CASE, at=x + s * .053, bevel=.0055)
    prism([(-.31, .4285), (-.3512, .4285), (-.3512, .479), (-.333, .497), (-.31, .497)], .092, CASE, at=x, bevel=.002)
    box((.087, .0032, .056), (x, -.3528, .4505), "latch", bevel=.0008)
    box((.066, .0032, .050), (x, -.3528, .415), "latch", bevel=.0008)
    box((.056, .0060, .0045), (x, -.3545, .3935), "latch", bevel=.0010)
    prism([(-.3535, .4475), (-.3650, .4425), (-.3715, .4355), (-.3725, .4310), (-.3705, .4305), (-.3695, .4345), (-.3640, .4400), (-.3535, .4440)], .060, "latch", at=x, bevel=.0006)      # to lift it by
    for s in (-1, 1):
        stud((x + s * .029, -.3544, .462), (0, -1, 0), .0052)


def _egg_foam(hx, y0, y1, z):
    """Foam with peaks and hollows, as in the lid of every such case. Its slopes are gentle, or the unwrapping takes it apart."""
    bm = bmesh.new()
    nx, ny, rows = 44, 24, []                                            # two steps from a peak to a hollow
    for j in range(ny + 1):
        row = []
        for i in range(nx + 1):
            x, y = -hx + 2 * hx * i / nx, y0 + (y1 - y0) * j / ny
            e = min(1, min(hx - abs(x), y - y0, y1 - y) / .035)
            row.append(bm.verts.new((x, y, z - .0095 * e * math.sin(math.pi / 2 * i) * math.sin(math.pi / 2 * j) - .004 * e)))
        rows.append(row)
    for j, (a, b) in enumerate(zip(rows, rows[1:])):
        for i in range(nx):                                              # split towards the peak or the hollow, whichever corner is one
            q = (a[i], b[i], b[i + 1], a[i + 1])
            for t in ((0, 1, 2), (0, 2, 3)) if (i + j) % 2 == 0 else ((0, 1, 3), (1, 2, 3)):
                bm.faces.new([q[k] for k in t])
    ob = kit._finish(bm, "foam", angle=80)
    if ob.data.polygons[0].normal.z > 0:
        ob.data.flip_normals()


def stud(at, normal, r, material="latch"):
    """A small rivet with few faces, for the many that are seen from afar."""
    lathe([(r, 0), (r * .80, r * .5), (0, r * .7)], at, Vector(normal), material, seg=9, angle=80)


# ------------------------------------------------------------------------------------------------ the safe
def pinstripe(w, h):
    """A painter's line round a door, with its corners cut in."""
    k = 1400
    im = Image.new("L", (int(w * k), int(h * k)), 0)
    d = ImageDraw.Draw(im)
    for q, t, c in ((.004, 5, .030), (.0125, 2, .026)):
        a, b, x1, y1, c = q * k, q * k, (w - q) * k, (h - q) * k, c * k
        d.line([(a + c, b), (x1 - c, b)], fill=255, width=t)
        d.line([(a + c, y1), (x1 - c, y1)], fill=255, width=t)
        d.line([(a, b + c), (a, y1 - c)], fill=255, width=t)
        d.line([(x1, b + c), (x1, y1 - c)], fill=255, width=t)
        for x, y, s in ((a, b, 0), (x1, b, 90), (x1, y1, 180), (a, y1, 270)):
            d.arc([x - c, y - c, x + c, y + c], s, s + 90, fill=255, width=t)
    return im


def swept():
    """What knuckles and rings have rubbed off over the years where the lever goes round."""
    r, im = random.Random(8), Image.new("L", (640, 640), 0)
    d = ImageDraw.Draw(im)
    for _ in range(46):
        q, a = r.gauss(205, 34), r.uniform(-95, -10)
        d.arc([320 - q, 320 - q, 320 + q, 320 + q], a, a + r.uniform(8, 42), fill=r.randint(60, 230), width=r.choice((1, 1, 2, 3)))
    return im


def scratches(seed, tilt):
    """Short scratches in all directions, thickest in the middle: a key that missed, a crowbar that slipped."""
    r, im = random.Random(seed), Image.new("L", (400, 400), 0)
    d = ImageDraw.Draw(im)
    for _ in range(34):
        x, y, a, q = r.gauss(200, 60), r.gauss(200, 60), r.gauss(tilt * 6, .7), r.uniform(12, 70)
        d.line([(x, y), (x + q * math.cos(a), y + q * math.sin(a))], fill=r.randint(70, 240), width=r.choice((1, 2, 3)))
    return im


def chips(material, seed, at, normal, w, h, n, steel="#3E3E3A"):
    """Paint knocked off an edge that runs along the longer side: a few hard knocks close together, then nothing for a while. Primer round it, steel in the middle."""
    r, k = random.Random(seed), 2400
    im = Image.new("L", (int(w * k), int(h * k)), 0)
    d = ImageDraw.Draw(im)
    long, wide = max(im.size), min(im.size)
    spots = [r.uniform(.1, .9) for _ in range(3)]
    for _ in range(n):
        x, q = (r.choice(spots) + r.gauss(0, .035)) * long, r.choice((.05, .08, .08, .13, .20)) * wide
        y, lie = wide * r.uniform(.30, .60), r.uniform(1, 2.6)
        ring = [(x + q * lie * r.uniform(.55, 1.1) * math.cos(t), y + q * r.uniform(.55, 1.1) * math.sin(t)) for t in (math.pi * 2 * i / 17 for i in range(17))]
        d.polygon([(a, b) if w > h else (b, a) for a, b in ring], fill=255)
    decal(material, im, at, normal, (0, 0, 1), (w, h), "#27231C", .30)
    decal(material, im.filter(ImageFilter.MinFilter(9)), at, normal, (0, 0, 1), (w, h), steel, .55)


BOLTS, HINGES, CASE_AT = (.18, .41, .64), (.175, .645), (-.205, .2520)


def _knuckle(z, up, material):
    """Half of a barrel hinge, round the line the door turns on, with a ball at its end. up: 1 or -1."""
    lathe([(0, .0008), (.0175, .0008), (.0190, .0022), (.0190, .0500), (.0178, .0530), (.0120, .0545), (.0092, .0560), (.0092, .0575), (.0118, .0592), (.0138, .0625), (.0145, .0665), (.0138, .0705), (.0118, .0738),
           (.0080, .0762), (.0040, .0772), (0, .0774)], (-.27, -.30, z), (0, 0, up), material, seg=28, angle=50)
    if up > 0:
        rod((-.27, -.30, z - .0010), (-.27, -.30, z + .0010), .0165, "worn_steel", seg=24)


def safe():
    """0.62 x 0.80 x 0.60. Nine centimetres of wall, a stepped door on outside hinges, bolts, a dial and a lever."""
    k = KINDS["safe"]["opening"]["parts"]
    part("body")
    face, y1 = -.285, .298
    ob = mould([(.030, .300, face + .008, y1 - .008, .018), (.034, .306, face + .002, y1 - .002, .022), (.040, .308, face, y1, .024), (.775, .308, face, y1, .024), (.787, .3045, face + .0035, y1 - .0035, .021),
                (.795, .296, face + .012, y1 - .012, .014)], SAFE, seg=6)
    x0, x1, z0, z1 = -.252, .268, .062, .762                             # the hole the door goes into, then the room behind it
    cut(ob, box((x1 - x0, .20, z1 - z0), ((x0 + x1) / 2, -.300, (z0 + z1) / 2), SAFE, bevel=0), box((.43, .60, .62), (0, -.075, .395), SAFE, bevel=0),
        *[rod((x1 - .010, -.232, z), (x1 + .0275, -.232, z), .0180, SAFE, seg=24) for z in BOLTS], bevel=.004)
    # The room: its own lining of sheet.
    ob = shell((-.2145, -.196, .0855), (.2145, .2245, .7045), .003, SAFE_IN, open="-y", bevel=.0015)
    plate(.519, .699, .004, (.008, -.1985, .412), SAFE_IN, holes=[(-.008, -.017, .421, .613)], bevel=.001)    # covers the filling between the walls
    for x in (-.232, .240):
        for z in (.12, .30, .49, .68):
            rivet((x, -.2005, z), (0, -1, 0), .004, "iron", stains=None)
    # The shelf that things lie on, a drawer under it, and the floor beside that with old books on it.
    prism([(.221, .160), (-.186, .160), (-.190, .1575), (-.190, .146), (-.187, .146), (-.187, .1555), (.221, .1555)], .422, SAFE_IN, at=0, bevel=.0008)
    box((.004, .38, .068), (-.004, .02, .1215), SAFE_IN, bevel=.001)
    box((.200, .30, .058), (-.108, -.030, .1185), SAFE_IN, bevel=.002)
    lathe([(.004, 0), (.004, .008), (.009, .011), (.0105, .015), (.008, .019), (0, .020)], (-.108, -.180, .118), (0, -1, 0), "old_brass", seg=20)
    for x, w, h, d, turn in ((.080, .13, .016, .20, 3), (.088, .12, .013, .19, -5), (.075, .11, .011, .19, 8)):
        zz = .0885 + sum(q for u, q in ((.080, .0), (.088, .0165), (.075, .030)) if u == x)
        box((w, d, h), (x, -.05, zz + h / 2), "ledger", rot=(0, 0, turn), bevel=.0015)
    for z in BOLTS:                                                      # what the bolts go into: worn plates with a hole
        ob = plate(.046, .062, .003, (x1 - .0010, -.232, z), "worn_steel", normal="-x", corner=.006, bevel=0)
        cut(ob, rod((x1 - .02, -.232, z), (x1 + .01, -.232, z), .0172, "worn_steel", seg=24), bevel=.0008)
    for x in (-.262, .262):                                              # feet
        for y in (-.235, .250):
            lathe([(.026, 0), (.030, .003), (.030, .009), (.022, .014), (.018, .022), (.024, .031)], (x, y, 0), (0, 0, 1), "iron", seg=24)
    for z in HINGES:                                                     # the lower half of each hinge, on the frame
        _knuckle(z, -1, SAFE)
        prism([(-.3060, -.290), (-.3000, -.2990), (-.2800, -.3040), (-.2580, -.2990), (-.2540, -.290), (-.2540, -.278), (-.3060, -.278)], .046, SAFE, axis="z", at=z - .029, bevel=.004)
    chips(SAFE, 4, (.140, face, .781), (0, -1, 0), .34, .030, 15)
    chips(SAFE, 21, (.283, face, .60), (0, -1, 0), .030, .16, 9)
    chips(SAFE, 7, (.299, face, .20), (0, -1, 0), .030, .30, 14, "#3A2415")
    chips(SAFE, 9, (-.10, face, .046), (0, -1, 0), .36, .030, 16, "#3A2415")
    decal(SAFE, rubbed(5, 600, 400, 12, .3, .3), (0, 0, .795), (0, 0, 1), (0, 1, 0), (.55, .50), "#4E524C", .35)
    for x, z, q in ((-.21, .058, .006), (.10, .058, .008), (.19, .058, .005)):    # water stands on the sill
        drip((x, face, z), (0, -1, 0), q, "paint")

    part("door", g(*k[0]["hinge"]))
    a, b, z0, z1, fy = -.2465, .2625, .0675, .7565, -.315
    box((b - a, .060, z1 - z0), ((a + b) / 2, fy + .030, (z0 + z1) / 2), SAFE_DOOR, bevel=.0045)
    mx, mz = (a + b) / 2, (z0 + z1) / 2
    ow, oh = .435, .615                                                  # a raised moulding round the middle of the door
    ob = plate(ow, oh, .010, (mx, fy - .001, mz), SAFE_DOOR, corner=.022, bevel=0)
    cut(ob, plate(ow - .030, oh - .030, .05, (mx, fy, mz), SAFE_DOOR, corner=.012, bevel=0), bevel=.0025)
    decal(SAFE_DOOR, pinstripe(.375, .555), (mx, fy, mz), (0, -1, 0), (0, 0, 1), (.375, .555), "#5E5742", .60)
    decal(SAFE_DOOR, swept(), (.12, fy, .44), (0, -1, 0), (0, 0, 1), (.32, .32), "#3C403B", .55)
    decal(SAFE_DOOR, scratches(9, .10), (.12, fy, .30), (0, -1, 0), (0, 0, 1), (.13, .13), "#41433C", .40)
    decal(SAFE_DOOR, scratches(5, .22), (.243, fy, .47), (0, -1, 0), (0, 0, 1), (.045, .20), "#5A5C56", .35)
    box((CASE_AT[1] - CASE_AT[0], .052, .610), (sum(CASE_AT) / 2, -.2305, .412), SAFE_IN, bevel=.003)       # the case with the works, as wide as the frame lets it swing
    ob = plate(.350, .550, .005, (0, -.2025, .412), SAFE_IN, normal="+y", corner=.010, bevel=.0012)
    for x in (-.160, .160):
        for z in (.152, .325, .499, .672):
            bolt((x, -.200, z), (0, 1, 0), .0062, "iron", stains="paint")
    for z in BOLTS:                                                      # guides for the bolts, and dead ones at the hinges
        lathe([(.0215, -.001), (.0215, .0008), (.0205, .0015), (.0168, .0015), (.0162, .0008), (.0162, -.001)], (CASE_AT[1], -.232, z), (1, 0, 0), "iron", seg=24)
    for z in (.295, .525):
        lathe([(.0155, 0), (.0155, .024), (.0130, .0270), (0, .0270)], (-.205, -.232, z), (-1, 0, 0), "worn_steel", seg=24)
    box((.115, .013, .085), (-.045, -.1945, .44), "iron", bevel=.002)    # the lock behind the dial, and the lever's nut
    for x, z in ((-.092, .408), (.002, .408), (-.092, .472), (.002, .472)):
        rivet((x, -.188, z), (0, 1, 0), .0045, "worn_steel", stains=None)
    bolt((.12, -.200, .44), (0, 1, 0), .011, "iron")
    for z in HINGES:                                                     # the upper halves, cast in one with a foot on the door's margin
        _knuckle(z, 1, SAFE_DOOR)
        prism([(-.2760, -.3165), (-.2690, -.3200), (-.2560, -.3235), (-.2360, -.3235), (-.2220, -.3205), (-.2150, -.3150), (-.2150, -.3080), (-.2430, -.3080), (-.2500, -.2900), (-.2700, -.2900)],
              .044, SAFE_DOOR, axis="z", at=z + .029, bevel=.004)
    _dial(-.045, .44, fy)
    # The keyhole's plate. Its cover is shut and has a staple through it, for the wire. Above, the plate the lever turns in.
    plate(.036, .080, .003, (.12, fy - .0015, .306), "old_brass", corner=.016, bevel=.0008)
    drop = [(.12 + q * math.cos(a), z + q * math.sin(a)) for z, q, a0, a1 in ((.331, .0085, 0, 180), (.309, .0135, 160, 215), (.279, .0055, 200, 340), (.309, .0135, 325, 380)) for a in (math.radians(a0 + (a1 - a0) * i / 6) for i in range(7))]
    prism(drop, .0020, "worn_brass", axis="y", at=fy - .0041, bevel=.0006)
    rivet((.12, fy - .0050, .331), (0, -1, 0), .0048, "worn_brass", stains=None)
    lathe([(.0085, 0), (.0080, .0012), (.0055, .0022), (0, .0026)], (.12, fy - .0050, .309), (0, -1, 0), "worn_brass", seg=20)
    torus((.12, fy - .0060, .282), (1, 0, 0), .0062, .0014, "iron", seg=18, rseg=6)
    lathe([(.036, 0), (.036, .003), (.033, .006), (.024, .006), (.022, .010), (.0, .010)], (.12, fy, .44), (0, -1, 0), "latch", seg=36)
    for i in range(3):
        a3 = math.pi / 2 + math.pi * 2 * i / 3 + math.pi
        rivet((.12 + .0285 * math.cos(a3), fy - .006, .44 + .0285 * math.sin(a3)), (0, -1, 0), .003, "iron", stains=None)
    chips(SAFE_DOOR, 2, (.2555, fy, .45), (0, -1, 0), .026, .32, 24)                         # where hands and keys have pulled it open
    chips(SAFE_DOOR, 12, (-.16, fy, .076), (0, -1, 0), .18, .026, 14, "#3A2415")              # and boots have shut it
    chips(SAFE_DOOR, 15, (mx + ow / 2 - .008, fy - .006, .165), (0, -1, 0), .020, .14, 12)

    part("bolts")
    for z in BOLTS:
        lathe([(0, 0), (.0155, 0), (.0155, .0720), (.0150, .0735), (.0128, .0755), (0, .0755)], (.2150, -.232, z), (1, 0, 0), "worn_steel", seg=28)

    part("lever", g(*k[1]["hinge"]))
    lathe([(.0165, .006), (.0165, .020), (.0205, .022), (.0205, .040), (.0185, .044), (.010, .047), (0, .047)], (.12, fy, .44), (0, -1, 0), "worn_steel", seg=28)
    kit.loft([(V(.12, -.348, .446), .0105, .0085), (V(.12, -.349, .470), .0085, .0075), (V(.12, -.354, .492), .0078, .0072), (V(.12, -.361, .510), .0090, .0088), (V(.12, -.366, .530), .0112, .0110),
              (V(.12, -.368, .550), .0118, .0116), (V(.12, -.368, .566), .0108, .0106), (V(.12, -.367, .575), .0072, .0070), (V(.12, -.367, .578), .002, .002)], "worn_steel", seg=16)
    seal((.12, fy - .0105, .278), "door", turn=6)


def _dial(x, z, fy):
    """The dial: a ring with marks but no numbers, a milled knob on it."""
    lathe([(.052, 0), (.052, .004), (.0495, .0065), (.043, .0065), (.043, .004)], (x, fy, z), (0, -1, 0), "latch", seg=48)
    lathe([(.0415, .002), (.0415, .010), (.039, .0125), (.026, .0165), (.0235, .0175), (.0225, .020), (.0225, .036), (.0205, .0385), (.0, .0395)], (x, fy, z), (0, -1, 0), BUMPER, seg=48, angle=30)
    for i in range(24):
        a = math.pi * 2 * i / 24
        rod((x + .0225 * math.cos(a), fy - .021, z + .0225 * math.sin(a)), (x + .0225 * math.cos(a), fy - .036, z + .0225 * math.sin(a)), .0016, BUMPER, seg=6)
    for i in range(50):
        a = math.pi * 2 * i / 50
        r0, r1 = (.0285 if i % 5 == 0 else .0325), .0375
        q = lambda r: V(x + r * math.cos(a), fy - (.0168 - (r - .026) * .308), z + r * math.sin(a))  # noqa: E731
        kit.beam(q(r0), q(r1), (.0011, .0006), (.0011, .0006), "paper", up=(0, -1, 0), bevel=0)
    prism([(x - .003, z + .0505), (x + .003, z + .0505), (x, z + .0435)], .001, "brass", axis="y", at=fy - .0068, bevel=0)


SHOTS = {}
