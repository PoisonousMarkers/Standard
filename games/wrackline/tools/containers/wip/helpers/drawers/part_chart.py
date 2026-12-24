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
