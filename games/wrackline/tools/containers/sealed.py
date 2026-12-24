"""The company's sealed case and the ship's safe: what is worth the noise."""
import marks
from PIL import Image, ImageDraw
from box import *

CASE = plastic("case", "#101317", rough=.74, wear=.5, dirt=.30, fade=.06, under="#46494B")
BUMPER = plastic("bumper", "#0C0D0E", rough=.82, wear=.72, dirt=.42, fade=.05, under="#74777A")
SAFE = paint("safe_green", "#0E1412", rough=.42, wear=.44, rust=.10, dirt=.42, fade=.10, primer="#2B2A26")
SAFE_IN = paint("safe_in", "#3B3F39", rough=.55, wear=.35, rust=.10, dirt=.55, fade=0, primer="#2B2A26")
LIB["case_foam"] = dict(kind="soft", col="#2C2F31", rough=.97, grain=.003, bump=.6, dirt=.12)
LIB["latch"] = dict(kind="bare", col="#6E7172", rough=.40, rust=.06, dirt=.35)
LIB["old_brass"] = dict(kind="bare", col="#484132", rough=.46, rust=0, dirt=.75)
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
    ob = mould([(z, .600 - i, -.360 + i, .360 - i, r - i) for z, i in prof], BUMPER, seg=6)
    core = mould([(z, .562, -.322, .322, .05) for z in ((.500, .600) if up else (.020, .20))], BUMPER)
    cut(ob, core, box((.94, 1, 1), (0, 0, .3), BUMPER, bevel=0), box((2, .47, 1), (0, 0, .3), BUMPER, bevel=0), bevel=0)
    for sx in (-1, 1):                                                   # what every wall and tailgate has met first
        for sy in (-1, 1):
            z = z1 - .004 if up else z0 + .035
            decal(BUMPER, scratches(3 + sx + 3 * sy + 7 * up, .25 if up else 0), (sx * .578, sy * .338, z), (sx, sy, .55 if up else 0), (0, 0, 1), (.13, .11), "#6A6D6F", .30)
    return finish(ob, .0025, seg=1, angle=50)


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
                    dr.line([(a, q), (b, q + L)] if side == 0 else [(q, a), (q + L, b)], fill=r.randint(150, 255), width=2)
                q += L
    return im


def sealed_case():
    """1.20 x 0.62 x 0.72. A moulded transport case: ribs, thick corners, a rubber lip, two lever latches."""
    k = KINDS["sealed_case"]["opening"]["parts"]
    part("body")
    lip, back = .412, .334
    mould([(.012, .552, -.312, .312, .04), (.016, .560, -.320, .320, .046), (.026, .566, -.326, .326, .05), (.374, .575, -.335, .331, .05),
           (.382, .587, -.349, back, .056), (.386, .588, -.350, back, .057), (lip - .003, .588, -.350, back, .057), (lip, .585, -.347, back - .003, .054),
           (lip, .554, -.314, .312, .03), (lip - .004, .551, -.311, .309, .028), (.05, .549, -.309, .307, .028)], CASE)
    mould([(.4115, .586, -.348, .332, .055), (.4135, .5895, -.3515, .3345, .058), (.4190, .5905, -.3525, .335, .059), (.4235, .5885, -.3505, .3342, .057), (.4250, .583, -.345, .329, .052),
           (.4235, .578, -.340, .324, .047), (.4180, .5755, -.3375, .322, .044), (.4115, .575, -.337, .321, .044)], "rubber", closed=True, angle=60)
    bumpers(0, .125, False)
    for x in (-.26, -.10, .10, .26):
        prism([(-.30, .040), (-.329, .040), (-.3475, .060), (-.3515, .068), (-.3530, .384), (-.30, .384)], .040, CASE, at=x, bevel=.0035)
        prism([(.30, .040), (.329, .040), (.3435, .060), (.3465, .068), (.3445, .376), (.330, .392), (.30, .392)], .040, CASE, at=x, bevel=.0035)
    for s in (-1, 1):
        for y in (-.135, .135):
            prism([(s * .53, .040), (s * .568, .040), (s * .585, .060), (s * .589, .068), (s * .591, .384), (s * .53, .384)], .036, CASE, axis="y", at=y, bevel=.0035)
        _side_handle(s)
    # Foam: walls, and a floor cut in cubes. Some have been pulled out along the walls.
    mould([(.06, .551, -.311, .309, .028), (.396, .551, -.311, .309, .028), (.401, .546, -.306, .304, .024), (.401, .513, -.293, .291, .020), (.396, .508, -.288, .286, .016), (.06, .508, -.288, .286, .016)], "foam", closed=True, angle=50)
    p, z = .032, .100
    bed = box((1.09, .61, .05), (0, 0, z - .025), "case_foam", bevel=0)
    gone = [box((p * w, p * h, .08), (p * (i + w / 2 - 16), p * (j + h / 2 - 9), z + .006), "case_foam", bevel=0)
            for i, j, w, h in ((1, 1, 1, 6), (2, 1, 4, 1), (30, 9, 1, 7), (25, 16, 5, 1), (12, 17, 7, .55))]
    cut(bed, *gone, bevel=.002)
    decal("case_foam", scored(1.024, .576, p), (0, 0, z), (0, 0, 1), (0, 1, 0), (1.024, .576), "#131414", .12)
    # The lamp in its bezel, a hand's breadth under the edge of the lid.
    zz = .396
    bez = plate(.046, .019, .008, (0, -.352, zz), "latch", corner=.006, holes=[(0, 0, .0156, .0064)], bevel=.0012)
    box((.017, .002, .008), (0, -.3512, zz), "slot", bevel=0)
    for x in (-.0165, .0165):
        rivet((x, -.356, zz), (0, -1, 0), .0026, "latch", stains=None)
    # Pressure valve: turned by hand before the case is opened.
    lathe([(.030, -.004), (.030, .004), (.027, .007), (.022, .007), (.022, .004), (.0195, .004), (.0195, .014), (.018, .016), (.010, .016), (.009, .0145), (0, .0145)], (0, -.332, .255), (0, -1, 0), BUMPER, seg=24, angle=40)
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
            rivet((x + q, back + .006, .372), (0, 1, 0), .0045, "latch", stains=None)
    decal(CASE, marks.arrows(), (-.18, -.334, .235), (0, -1, 0), (0, 0, 1), (.075, .075), "#5C605F", .45)
    decal(CASE, marks.glass(), (.18, -.334, .235), (0, -1, 0), (0, 0, 1), (.075, .075), "#5C605F", .45)
    decal(CASE, marks.umbrella(), (.18, -.334, .145), (0, -1, 0), (0, 0, 1), (.070, .070), "#5C605F", .5)

    part("lamp", (0, -.352, zz))
    prism([(math.copysign(abs(math.cos(a)) ** .6, math.cos(a)) * .0074, zz + math.copysign(abs(math.sin(a)) ** .7, math.sin(a)) * .0029) for a in [math.pi * 2 * i / 24 for i in range(24)]], .0032, "lamp", axis="y", at=-.3533, bevel=.0008)

    part("lid", g(*k[0]["hinge"]))
    b0 = .4265
    mould([(b0 + .075, .550, -.310, .306, .026), (b0 + .001, .553, -.313, .309, .028), (b0, .556, -.316, .312, .03), (b0, .585, -.347, back - .003, .054), (b0 + .003, .588, -.350, back, .057),
           (.448, .588, -.350, back, .057), (.452, .587, -.349, back, .056), (.460, .575, -.335, .331, .05), (.575, .567, -.327, .327, .05), (.593, .561, -.321, .321, .05),
           (.602, .551, -.311, .311, .046), (.606, .538, -.298, .298, .04), (.606, .505, -.265, .265, .03), (.602, .500, -.260, .260, .03)], CASE)
    bumpers(.500, .620, True)
    for x in (-.26, -.10, .10, .26):                                     # ribs from the front over the top to the back
        o = [(-.3530, .450), (-.3445, .575), (-.336, .603), (-.322, .614), (-.300, .6185), (.300, .6185), (.322, .614), (.336, .603), (.3435, .575), (.3450, .468), (.334, .452)]
        i = [(.30, .452), (.30, .59), (-.30, .59), (-.30, .450)]
        prism(o + i, .040, CASE, at=x, bevel=.0035)
    for s in (-1, 1):
        for y in (-.135, .135):
            prism([(s * .54, .450), (s * .591, .450), (s * .584, .575), (s * .576, .603), (s * .562, .614), (s * .540, .6185), (s * .47, .6185), (s * .455, .600), (s * .54, .590)], .036, CASE, axis="y", at=y, bevel=.0035)
        _keeper(s * .36)
    _egg_foam(.556, -.316, .312, .456)
    for x in (-.36, 0, .36):
        box((.10, .006, .050), (x, back + .003, .456), "latch", bevel=0)
        rod((x - .0185, .340, .420), (x + .0185, .340, .420), .0075, "latch", seg=16)
        box((.034, .005, .016), (x, .3365, .4285), "latch", bevel=0)
        for q in (-.034, .034):
            rivet((x + q, back + .006, .463), (0, 1, 0), .0045, "latch", stains=None)

    for node, x in (("latch_L", -.36), ("latch_R", .36)):
        part(node, (x, -.36, .40))
        _lever(x)
    seal((.36, -.374, .3225), "latch_R", turn=-5)


def _side_handle(s):
    """A sprung handle on a steel plate, folded down."""
    n = "+x" if s > 0 else "-x"
    x = s * .574
    plate(.170, .118, .005, (x, 0, .262), "latch", normal=n, corner=.012, bevel=.0012)
    plate(.142, .080, .003, (x + s * .0032, 0, .252), "slot", normal=n, corner=.010, bevel=0)
    for y in (-.074, .074):
        for zz in (.214, .310):
            rivet((x + s * .0025, y, zz), (s, 0, 0), .0045, "latch", stains=None)
    for y in (-.058, .058):
        box((.018, .020, .020), (x + s * .009, y, .300), "latch", bevel=.002)
    X = x + s * .015
    cable([(X, -.048, .300), (X, -.066, .296), (X + s * .001, -.068, .270), (X + s * .002, -.062, .236), (X + s * .002, -.045, .229), (X + s * .002, 0, .229), (X + s * .002, .045, .229), (X + s * .002, .062, .236),
           (X + s * .001, .068, .270), (X, .066, .296), (X, .048, .300)], .0045, "latch", res=3)
    lathe([(.008, -.050), (.0115, -.047), (.0125, -.040), (.0118, -.030), (.0125, -.020), (.0118, -.010), (.0125, 0), (.0118, .010), (.0125, .020), (.0118, .030), (.0125, .040), (.0115, .047), (.008, .050)],
          (X + s * .002, 0, .229), (0, 1, 0), "rubber", seg=14, angle=60)


def _latch_bed(x):
    """The box's half of a latch: a raised bed with a hollow, so that nothing can knock the lever open."""
    ob = prism([(-.31, .270), (-.334, .270), (-.362, .290), (-.3690, .298), (-.3690, .4085), (-.31, .4085)], .124, CASE, at=x, bevel=0)
    cut(ob, box((.088, .040, .20), (x, -.371, .409), CASE, bevel=0), bevel=.003)
    box((.078, .003, .095), (x, -.3495, .357), "latch", bevel=.0006)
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
        rivet((x + s * .027, -.3655, .391), (0, -1, 0), .0034, "latch", stains=None)


def _keeper(x):
    """The lid's half: cheeks on both sides, between them the plate the lever pulls down."""
    for s in (-1, 1):
        prism([(-.31, .4285), (-.3670, .4285), (-.3670, .470), (-.3630, .482), (-.333, .515), (-.31, .515)], .018, CASE, at=x + s * .053, bevel=.003)
    prism([(-.31, .4285), (-.3512, .4285), (-.3512, .479), (-.333, .497), (-.31, .497)], .092, CASE, at=x, bevel=.002)
    box((.087, .0032, .056), (x, -.3528, .4505), "latch", bevel=.0008)
    box((.066, .0032, .050), (x, -.3528, .415), "latch", bevel=.0008)
    box((.056, .0060, .0045), (x, -.3545, .3935), "latch", bevel=.0010)
    prism([(-.3535, .4475), (-.3650, .4425), (-.3715, .4355), (-.3725, .4310), (-.3705, .4305), (-.3695, .4345), (-.3640, .4400), (-.3535, .4440)], .060, "latch", at=x, bevel=.0006)      # to lift it by
    for s in (-1, 1):
        rivet((x + s * .029, -.3544, .462), (0, -1, 0), .0052, "latch", stains=None)


def _egg_foam(hx, y0, y1, z):
    """Foam with peaks and hollows, as in the lid of every such case."""
    bm = bmesh.new()
    nx, ny = 44, 24
    rows = []
    for j in range(ny + 1):
        row = []
        for i in range(nx + 1):
            x, y = -hx + 2 * hx * i / nx, y0 + (y1 - y0) * j / ny
            e = min(1, min(hx - abs(x), y - y0, y1 - y) / .045)
            row.append(bm.verts.new((x, y, z - .011 * e * (-1) ** (i + j))))
        rows.append(row)
    for j, (a, b) in enumerate(zip(rows, rows[1:])):
        for i in range(nx):                                              # split from hollow to hollow, so that every peak stands alone
            q = (a[i], b[i], b[i + 1], a[i + 1])
            for t in ((0, 1, 3), (1, 2, 3)) if (i + j) % 2 else ((0, 1, 2), (0, 2, 3)):
                bm.faces.new([q[k] for k in t])
    ob = kit._finish(bm, "foam", angle=80)
    if ob.data.polygons[0].normal.z > 0:
        ob.data.flip_normals()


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


def safe():
    """0.62 x 0.80 x 0.60. Nine centimetres of wall, a stepped door on outside hinges, bolts, a dial and a lever."""
    k = KINDS["safe"]["opening"]["parts"]
    part("body")
    face, y1 = -.285, .298
    ob = mould([(.030, .300, face + .008, y1 - .008, .018), (.034, .306, face + .002, y1 - .002, .022), (.040, .308, face, y1, .024), (.775, .308, face, y1, .024), (.787, .3045, face + .0035, y1 - .0035, .021),
                (.795, .296, face + .012, y1 - .012, .014)], SAFE, seg=6)
    x0, x1, z0, z1 = -.252, .268, .062, .762                             # the hole the door goes into, then the room behind it
    cut(ob, box((x1 - x0, .20, z1 - z0), ((x0 + x1) / 2, -.300, (z0 + z1) / 2), SAFE, bevel=0), box((.43, .60, .62), (0, -.075, .395), SAFE, bevel=0), bevel=.004)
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
    for z in (.18, .41, .64):                                            # what the bolts go into
        plate(.044, .056, .003, (x1 - .0010, -.232, z), "iron", normal="-x", corner=.006, bevel=.0008)
        rod((x1 - .0030, -.232, z), (x1 - .0020, -.232, z), .0165, "slot", seg=20)
    for x in (-.262, .262):                                              # feet
        for y in (-.235, .250):
            lathe([(.026, 0), (.030, .003), (.030, .009), (.022, .014), (.018, .022), (.024, .031)], (x, y, 0), (0, 0, 1), "iron", seg=24)
    hx, hy = -.27, -.30
    for z in (.175, .645):                                               # hinges: the lower knuckle on the frame
        rod((hx, hy, z - .046), (hx, hy, z - .001), .0145, SAFE, seg=20)
        lathe([(.0145, 0), (.0125, .003), (.006, .006), (.0, .007)], (hx, hy, z - .046), (0, 0, -1), SAFE, seg=20)
        box((.034, .020, .040), (hx - .012, -.290, z - .0235), SAFE, bevel=.003)

    part("door", g(*k[0]["hinge"]))
    a, b, z0, z1, fy = -.2465, .2625, .0675, .7565, -.315
    box((b - a, .060, z1 - z0), ((a + b) / 2, fy + .030, (z0 + z1) / 2), SAFE, bevel=.0045)
    mx, mz = (a + b) / 2, (z0 + z1) / 2
    ow, oh = .435, .615                                                  # a raised moulding round the middle of the door
    ob = plate(ow, oh, .010, (mx, fy - .001, mz), SAFE, corner=.022, bevel=0)
    cut(ob, plate(ow - .030, oh - .030, .05, (mx, fy, mz), SAFE, corner=.012, bevel=0), bevel=.0025)
    decal(SAFE, pinstripe(.375, .555), (mx, fy, mz), (0, -1, 0), (0, 0, 1), (.375, .555), "#5E5742", .60)
    decal(SAFE, swept(), (.12, fy, .44), (0, -1, 0), (0, 0, 1), (.32, .32), "#4E524C", .55)
    decal(SAFE, scratches(9, .10), (.12, fy, .30), (0, -1, 0), (0, 0, 1), (.13, .13), "#55574F", .35)
    decal(SAFE, scratches(5, .22), (.243, fy, .47), (0, -1, 0), (0, 0, 1), (.045, .20), "#5A5C56", .35)
    box((.410, .052, .610), (0, -.2305, .412), SAFE_IN, bevel=.003)       # the case with the works
    ob = plate(.350, .550, .005, (0, -.2025, .412), SAFE_IN, normal="+y", corner=.010, bevel=.0012)
    for x in (-.160, .160):
        for z in (.152, .325, .499, .672):
            bolt((x, -.200, z), (0, 1, 0), .0062, "iron", stains="paint")
    for z in (.18, .41, .64):                                            # the bolts, and dead ones at the hinges
        lathe([(.0225, 0), (.0225, .003), (.0165, .0035)], (.205, -.232, z), (1, 0, 0), "iron", seg=24)
        lathe([(.0155, 0), (.0155, .040), (.0130, .0435), (0, .0435)], (.206, -.232, z), (1, 0, 0), "worn_steel", seg=24)
    for z in (.295, .525):
        lathe([(.0155, 0), (.0155, .024), (.0130, .0270), (0, .0270)], (-.205, -.232, z), (-1, 0, 0), "worn_steel", seg=24)
    box((.115, .013, .085), (-.045, -.1945, .44), "iron", bevel=.002)    # the lock behind the dial, and the lever's nut
    for x, z in ((-.092, .408), (.002, .408), (-.092, .472), (.002, .472)):
        rivet((x, -.188, z), (0, 1, 0), .0045, "worn_steel", stains=None)
    bolt((.12, -.200, .44), (0, 1, 0), .011, "iron")
    for z in (.175, .645):
        rod((hx, hy, z + .001), (hx, hy, z + .046), .0145, SAFE, seg=20)
        lathe([(.0145, 0), (.0125, .003), (.006, .006), (.0, .007)], (hx, hy, z + .046), (0, 0, 1), SAFE, seg=20)
        prism([(hx + .004, -.3135), (hx + .025, -.3200), (hx + .115, -.3200), (hx + .118, -.3170), (hx + .118, -.3100), (hx + .025, -.3100), (hx + .004, -.290)], .038, SAFE, axis="z", at=z + .0235, bevel=.0018)
        for q in (.050, .095):
            bolt((hx + q, -.3200, z + .0235), (0, -1, 0), .0060, "iron")
    _dial(-.045, .44, fy)
    # Keyhole with a cover that hangs beside it, and the plate the lever turns in.
    ob = plate(.034, .062, .003, (.12, fy - .0015, .315), "old_brass", corner=.015, bevel=.0008)
    rod((.12, fy - .0034, .321), (.12, fy - .0026, .321), .0052, "slot", seg=16)
    prism([(.1175, .319), (.1225, .319), (.1240, .303), (.1160, .303)], .0008, "slot", axis="y", at=fy - .0031, bevel=0)
    lathe([(.036, 0), (.036, .003), (.033, .006), (.024, .006), (.022, .010), (.0, .010)], (.12, fy, .44), (0, -1, 0), "latch", seg=36)
    for i in range(3):
        a3 = math.pi / 2 + math.pi * 2 * i / 3 + math.pi
        rivet((.12 + .0285 * math.cos(a3), fy - .006, .44 + .0285 * math.sin(a3)), (0, -1, 0), .003, "iron", stains=None)
    torus((.232, fy - .006, .485), (1, 0, 0), .009, .0022, "iron", seg=16, rseg=6)

    part("lever", g(*k[1]["hinge"]))
    lathe([(.0165, .006), (.0165, .020), (.0205, .022), (.0205, .040), (.0185, .044), (.010, .047), (0, .047)], (.12, fy, .44), (0, -1, 0), "worn_steel", seg=28)
    kit.loft([(V(.12, -.348, .446), .0105, .0085), (V(.12, -.349, .470), .0085, .0075), (V(.12, -.354, .492), .0078, .0072), (V(.12, -.361, .510), .0090, .0088), (V(.12, -.366, .530), .0112, .0110),
              (V(.12, -.368, .550), .0118, .0116), (V(.12, -.368, .566), .0108, .0106), (V(.12, -.367, .575), .0072, .0070), (V(.12, -.367, .578), .002, .002)], "worn_steel", seg=16)
    seal((.232, fy - .008, .478), "door", turn=5)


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
