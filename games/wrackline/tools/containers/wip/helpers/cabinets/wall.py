# ------------------------------------------------------------------------------------------------ the breaker box on the wall
def _module(x, y, z, w, h, d, on=None, material=UNIT):
    """One unit on a rail: a body with a stepped front, and a rocker if `on` says how it stands."""
    kit.prism([(y, z - h / 2), (y - d * .72, z - h / 2), (y - d * .72, z - h * .27), (y - d, z - h * .22), (y - d, z + h * .22), (y - d * .72, z + h * .27), (y - d * .72, z + h / 2), (y, z + h / 2)], w - .0012, material, axis="x", at=x, bevel=0)
    if on is not None:
        kit.box((w * .42, .007, .013), (x, y - d - .001, z + (.004 if on else -.004)), BLACK, rot=(-24 if on else 24, 0, 0), bevel=0)
    for s in (-1, 1):
        _screw(x, y - d * .72 - .0004, z + s * h * .38, min(.0042, w * .22))


def _tee(x, z, front):
    """A short T on an eight-sided hub. An ear at its foot lies beside an eye of the door, and the seal goes through both."""
    part("door")
    hull([(.112, .176, .026, 0), (.112, .176, .026, .009), (.090, .154, .020, .0105), (.084, .148, .018, .003)], GRAPHITE, at=(x, front, z), bevel=.0018, face="-y")
    turn8 = lambda prof, m, seg=8, angle=30: lathe(prof, (x, front, z), N, m, seg=seg, angle=angle)  # noqa: E731
    turn8([(.036, .002), (.036, .013), (.031, .018), (0, .018)], FRAME)
    for a in (0, 90):                                                    # where it stands shut and where open
        q = V(math.sin(math.radians(-a)), 0, math.cos(math.radians(a)))
        kit.box((.004, .001, .009), V(x, front - .0185, z) + q * .026, "steel", rot=(0, -a, 0), bevel=0)
    y, eye = front - .0390, z - .0800
    _ring((x + .0036, y, eye), .0028, r=.0045, out=.0090)
    beam((x + .0036, front - .002, eye), (x + .0036, y + .0070, eye), (.008, .010), (.004, .008), FRAME, bevel=.001)
    part("lever")
    turn8([(.021, .0185), (.021, .026), (.015, .032), (.013, .044), (0, .044)], FRAME)
    ob = kit.prism([(-.0125, -.0070), (-.0070, -.0125), (.0070, -.0125), (.0125, -.0070), (.0125, .0040), (.0070, .0095), (-.0070, .0095), (-.0125, .0040)], .132, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, front - .0480, z)))
    finish(ob, .0018)
    for s in (-1, 1):                                                    # rubber where the fingers go
        ob = kit.prism([(-.0138, -.0076), (-.0076, -.0138), (.0076, -.0138), (.0138, -.0076), (.0138, .0046), (.0076, .0108), (-.0076, .0108), (-.0138, .0046)], .040, GRAPHITE, axis="z", bevel=0)
        ob.data.transform(Matrix.Translation((x, front - .0480, z + s * .040)))
        finish(ob, .0012)
    _ring((x - .0004, y, eye), .0040, r=.0045, out=.0090)
    box((.0042, .010, .011), (x - .0004, y - .003, z - .0690), "steel", bevel=.0006)
    return Vector((x, y, eye))


def _conduit(x, q, foot, y=-.030, ribs=True):
    """A ribbed hose: out of a gland in the floor of the box, round, and into the wall."""
    lathe([(q * 1.55, 0), (q * 1.55, .010), (q * 1.30, .012), (q * 1.30, .022), (q * 1.05, .026), (q * .9, .026)], (x, y, foot + .001), (0, 0, -1), FRAME, seg=8, angle=30)
    a, b, c, d = V(x, y, foot - .020), V(x, y, foot - .072), V(x, y + .045, foot - .066), V(x, .1285, foot - .054)
    way = lambda t: a * (1 - t) ** 3 + b * 3 * t * (1 - t) ** 2 + c * 3 * t * t * (1 - t) + d * t ** 3  # noqa: E731
    n = 26 if ribs else 12
    ob = kit.loft([(way(i / n), *(2 * (q * (1 if not ribs or i % 2 else .86),))) for i in range(n + 1)], "rubber" if ribs else "zinc", seg=10, axis_up=(1, 0, 0))
    ob.data.set_sharp_from_angle(angle=math.radians(80))
    hull([(q * 3.6, q * 3.0, .008, 0), (q * 3.4, q * 2.8, .007, .006)], FRAME, at=(x, .1285, foot - .056), bevel=.001, face="-y")


def wall_box():
    """0.60 x 0.80 x 0.26 at 0.95. A graphite shell under a brow, teal plates, fins at one side, a T handle; hoses go from its floor into the wall."""
    k = KINDS["wall_box"]["opening"]["parts"]
    hx, hy, _ = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    face, t, back, frame = -.126, .014, .1285, -.086
    fr = face + t
    foot, top, z0, z1 = 1.036, 1.712, 1.050, 1.700
    part("body")
    tub((-.283, .283, foot, top), (0, 0, .045, .045), [(.012, back), (0, back - .012), (0, frame + .008), (.006, frame), (.0125, frame), (.0130, back - .014)], GRAPHITE, inner=TEAL_IN, turns=4, bevel=.0025)
    ring = lambda w, y, c, z: [(-w, back, z), (w, back, z), (w, y + c, z), (w - c, y, z), (-w + c, y, z), (-w, y + c, z)]  # noqa: E731
    skin([ring(.292, -.124, .016, 1.703), ring(.297, -.129, .018, 1.708), ring(.297, -.129, .018, 1.722), ring(.268, -.092, .030, 1.747), ring(.260, -.084, .028, 1.749)], GRAPHITE, bevel=.003)
    for x in (-.17, .02):
        hull([(.120, .020, .006, 0), (.112, .014, .005, .004)], FRAME, at=(x, -.1115, 1.7352), bevel=.001)
        moved(drawn() - 1, Matrix.Translation((x, -.1115, 1.7352)) @ Matrix.Rotation(math.radians(33), 4, "X") @ Matrix.Translation((-x, .1115, -1.7352)))
    # One side has a plate, the other fins for the heat.
    panel(outline(.160, .560, .012, .040, .012, .030), .010, (-.288, .022, 1.395), TEAL, "-x", bevel=.003, holes=vents(0, -.200, 4, .010, .050, .012, .026))
    dark((.110, .056), (-.2836, .022, 1.195), "-x")
    studs([(-.062, .245), (.045, .258), (-.062, -.262), (.062, -.250)], (-.293, .022, 1.395), "-x", r=.0052)
    for i in range(7):
        hull([(.560, .0075, .003, 0), (.530, .0045, .0015, .0130)], FIN, bevel=0)
        moved(drawn() - 1, Matrix.Translation((.2830, -.052 + i * .0235, 1.395)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
    # Floor: a block with the hoses.
    hull([(.340, .120, .016, 0), (.360, .140, .020, .010), (.360, .140, .020, .024)], FRAME, at=(-.030, -.010, foot - .020), bevel=.002)
    _conduit(-.140, .0190, foot - .020)
    _conduit(-.062, .0190, foot - .020)
    _conduit(.018, .0125, foot - .020, ribs=False)
    lathe([(.022, 0), (.022, .010), (.015, .012), (.015, .018), (0, .018)], (.092, -.030, foot - .019), (0, 0, -1), FRAME, seg=8, angle=30)      # a blind one
    for x in (-.2755, .2755):
        kit.box((.008, .006, .560), (x, frame - .002, 1.390), "rubber", bevel=0)
    _wall_inside(back - .014)
    for z in (1.190, 1.560):
        block_hinge((hx, hy, z), "door", w=.028, h=.034, reach=.018)

    part("door", g(*k[0]["hinge"]))
    x0, x1 = -.2705, .2730
    leaf((x0, x1, z0, z1), (.012, .012, .046, .046), fr, .0215, inner=TEAL_IN, hollow=.009)
    a, b, c, d, m = x0 + .006, x1 - .006, z0 + .006, z1 - .006, .150
    # The big plate stands back for the handle; two small ones above and below that.
    big = [(a + .040, c), (.098, c), (.120, c + .022), (.120, 1.216), (m - .008, 1.244), (m - .008, 1.456), (.092, 1.506), (.092, d - .012), (.080, d), (a + .012, d), (a, d - .012), (a, c + .040)]
    mx, mz = (a + .142) / 2, (c + d) / 2
    panel([(u - mx, v - mz) for u, v in big], t, (mx, face + t / 2, mz), TEAL, bevel=.004, holes=[[(p - mx, q - mz) for p, q in vents(-.150 + i * .032, 1.122, 1, .013, .060, .018)[0]] for i in range(5)])
    dark((.18, .072), (-.085, fr - .0008, 1.122))
    u0, u1, v0 = .100, b, 1.512
    panel(outline(u1 - u0, d - v0, .012, .040, .012, .030), t, ((u0 + u1) / 2, face + t / 2, (v0 + d) / 2), TEAL, bevel=.0035)
    u0, v1 = .128, 1.196
    bashed(outline(u1 - u0, v1 - c, .026, .012, .040, .012), t, ((u0 + u1) / 2, face + t / 2, (c + v1) / 2), OTHER, ((.02, .03, .07, .005),), bevel=.0035)
    studs([(a + .024, d - .026), (.070, d - .026), (a + .024, 1.375), (.098, 1.090), (a + .030, 1.106), (.120, d - .060), (b - .018, 1.540), (b - .018, 1.170), (.150, 1.082)], (0, face, 0), r=.0058)
    hull([(.100, .050, .010, 0), (.092, .042, .008, .006), (.080, .030, .006, .0045)], FRAME, at=(.186, face, 1.612), bevel=.0012, face="-y")       # three lamps, long dead
    for u in (-.024, 0, .024):
        kit.box((.016, .003, .018), (.186 + u, face - .0050, 1.612), "glassy", bevel=0)
    eye = _tee(lx, lz, fr)
    part("door")
    y = fr + .0125
    for z in (1.18, 1.54):
        hull([(.420, .036, .010, 0), (.408, .024, .007, .007)], TEAL_IN, bevel=.0012, face="-y")
        moved(drawn() - 1, Matrix.Translation((0, y, z)) @ Matrix.Rotation(math.pi, 4, "Z"))
    box((.040, .009, .050), (lx, y + .0060, lz), FRAME, bevel=.0015)      # the bolt that the handle turns
    box((.030, .005, .020), (lx + .022, y + .0090, lz), "steel", bevel=.001)
    up = (.020, 0, 1)
    decal(TEAL_IN, marks.band(), (-.03, fr + .0125, 1.36), (0, 1, 0), up, (.23, .24), "#625D4C", .15)
    decal(TEAL_IN, circuit(), (-.03, fr + .0125, 1.36), (0, 1, 0), up, (.205, .215), "#201F1B", .3)
    # The years.
    decal(TEAL, marks.bolt(), (-.085, face, 1.455), N, UP, (.150, .150), "#686A62", .42)
    decal(OTHER, marks.hazard(256, 128, 40), (.198, face, 1.072), N, UP, (.150, .026), "#161616", .5)
    decal(TEAL, register(31), (-.172, face, 1.628), N, UP, (.105, .033), "#5C5F59", .5)
    decal(TEAL, streaks(5, 46), (-.09, face, 1.57), N, UP, (.36, .26), GRIME, .1)
    decal(TEAL, streaks(11, 26), (-.085, face, 1.074), N, UP, (.18, .05), GRIME, .1)
    decal(TEAL, smudge(6), (.120, face, 1.33), N, UP, (.16, .30), GRIME, .3)
    decal(TEAL, scratches(9, 16, -.8), (-.02, face, 1.290), N, UP, (.26, .26), "#6E7070", .1)
    decal(TEAL, streaks(14, 34), (-.293, .022, 1.56), (-1, 0, 0), UP, (.16, .24), GRIME, .1)
    seal(eye + V(-.002, -.001, .001), "lever", turn=6)


def circuit():
    """A circuit diagram, faded."""
    r = random.Random(4)
    im = Image.new("L", (320, 336), 0)
    d = ImageDraw.Draw(im)
    for x in range(30, 306, 26):
        d.line([(x, 24), (x, 310)], fill=200, width=2)
        for _ in range(3):
            y = r.randrange(40, 280)
            d.rectangle([x - 7, y, x + 7, y + 18], fill=0, outline=230, width=2)
    for y in (24, 120, 310):
        d.line([(20, y), (300, y)], fill=200, width=3)
    return im


def _wall_inside(y):
    """Breakers on two rails, contactors, terminals and the looms between them. All of it stays behind y = .080: what is found lies in front of that."""
    r = random.Random(8)
    cols = ("w_black", "w_black", "w_grey", "w_brown", "w_blue")
    box((.474, y + .084, .010), (0, (y - .084) / 2, 1.0450), TEAL_IN, bevel=.001)    # its floor, level with what lies in it
    for i in range(6):
        kit.box((.44, .009, .0008), (0, -.055 + i * .026, 1.0502), "rubber", bevel=0)
    panel(outline(.500, .600, .03, .03, .03, .03), .003, (0, y - .0015, 1.372), "zinc", bevel=.001)
    y -= .003
    for z in (1.560, 1.370, 1.170):
        box((.440, .0040, .024), (-.006, y - .002, z), "steel", bevel=0)
    for i in range(13):                                                  # a row of breakers
        if i != 9:
            _module(-.174 + i * .0275, y - .003, 1.560, .0265, .082, .0255, on=i not in (3, 8))
    for i, w in ((0, .060), (1, .060), (2, .060)):                       # contactors, a relay with a dead window
        x = -.160 + i * .068
        _module(x, y - .003, 1.370, w, .080, .0255, material=BLACK)
        kit.box((w * .5, .002, .016), (x, y - .0290, 1.370), UNIT, bevel=0)
    _module(.090, y - .003, 1.370, .092, .080, .0255)
    kit.box((.060, .002, .022), (.090, y - .0290, 1.372), "glassy", bevel=0)
    for i in range(22):                                                  # terminals
        x = -.186 + i * .0170
        kit.box((.0156, .0170, .046), (x, y - .0125, 1.170), UNIT if i % 7 else BLACK, bevel=0)
        for s in (-1, 1):
            _screw(x, y - .0214, 1.170 + s * .013, .0044)
    # Every wire leaves its screw straight and bends the same way into the loom beside it.
    deep = y - .010
    for i in range(13):
        if i == 9:
            continue
        x = -.174 + i * .0275
        lead((x, y - .020, 1.522), (x - .052, deep + .001, 1.459 + r.uniform(-.003, .003)), (0, -.002, -.040), (-.040, 0, -.002), .0023, r.choice(cols), n=7, seg=5)
        if i % 3 != 1:
            lead((x, y - .020, 1.598), (x + .048, deep + .002, 1.650 + r.uniform(-.002, .002)), (0, -.002, .034), (.034, 0, .002), .0023, r.choice(cols), n=7, seg=5)
    for x in (-.178, -.160, -.142, -.110, -.092, -.074, -.042, -.024, -.006, .062, .090, .118):
        lead((x, y - .020, 1.408), (x - .046, deep + .001, 1.450), (0, -.002, .030), (-.034, 0, .003), .0023, r.choice(cols), n=7, seg=5)
        if x < .1:
            lead((x, y - .020, 1.332), (x - .050, deep + .002, 1.270), (0, -.002, -.040), (-.038, 0, -.003), .0021, r.choice(cols), n=7, seg=5)
    for i in range(22):
        x = -.186 + i * .0170
        if i % 5 != 3:
            lead((x, y - .018, 1.191), (x - .046, deep + .002, 1.262), (0, -.002, .040), (-.038, 0, .004), .0020, r.choice(cols), n=7, seg=5)
        if i % 4 != 2:                                                   # down and out through the floor
            to = -.140 + .078 * (i // 8) + (i % 8) * .0050
            lead((x, y - .018, 1.149), (to, deep + .002, 1.054), (0, -.002, -.045), (0, 0, -.050), .0021, r.choice(cols), n=7, seg=5)
    q, p = .0085, deep + .002                                            # the looms they all run into
    for path in ([(-.233, p, 1.054), (-.233, p, 1.60), (-.229, p, 1.632), (-.214, p, 1.647), (-.190, p, 1.651), (.190, p, 1.651)],
                 [(-.233, p, 1.395), (-.230, p, 1.428), (-.217, p, 1.446), (-.190, p, 1.453), (.150, p, 1.453)],
                 [(-.233, p, 1.215), (-.230, p, 1.244), (-.217, p, 1.260), (-.190, p, 1.266), (.140, p, 1.266)]):
        wire(path, q, "w_black", res=3, seg=8)
    for x, z in ((-.16, 1.453), (-.05, 1.453), (.07, 1.453), (-.13, 1.651), (.05, 1.651), (-.10, 1.266), (.06, 1.266)):       # what ties them
        kit.box((.0050, .0186, .0186), (x, p, z), "w_grey", bevel=0)
    for z in (1.11, 1.33, 1.52):
        kit.box((.0186, .0186, .0050), (-.233, p, z), "w_grey", bevel=0)
    for i, x in enumerate((.212, .226, .240)):                           # bars of copper up the other side
        kit.box((.0095, .004, .460), (x, y - .012 - i * .0035, 1.400), "copper", bevel=0)
    for z in (1.19, 1.40, 1.61):
        box((.052, .018, .018), (.226, y - .009, z), BLACK, bevel=.0015)


