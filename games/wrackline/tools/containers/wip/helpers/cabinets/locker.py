# ------------------------------------------------------------------------------------------------ the crew's suit locker
def helmet():
    """Whose locker this is: a helmet with its visor, seen from the front."""
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    d.polygon([(84, 22), (172, 22), (216, 62), (226, 140), (204, 190), (170, 232), (86, 232), (52, 190), (30, 140), (40, 62)], fill=255)
    d.polygon([(62, 94), (194, 94), (206, 116), (188, 156), (148, 164), (128, 152), (108, 164), (68, 156), (50, 116)], fill=0)
    d.rectangle([112, 186, 144, 212], fill=0)
    return im


def scratches(seed=1, n=16, lean=-.5):
    """Thin bright lines, most of them the same way."""
    r = random.Random(seed)
    im = Image.new("L", (512, 512), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, y, L, a = r.gauss(256, 90), r.gauss(256, 90), 200 * r.random() ** 2 + 20, r.gauss(lean, .22)
        k = 14
        q = [(x + math.cos(a) * L * i / k, y + math.sin(a) * L * i / k + 4 * math.sin(i * .2 + x)) for i in range(k + 1)]
        for i, (p, e) in enumerate(zip(q, q[1:])):
            d.line([p, e], fill=int(r.randrange(110, 255) * math.sin(math.pi * (i + .5) / k) ** .5), width=r.choice((1, 2, 2, 3)))
    return im


def _lift(x, z, back, moves):
    """A cup let into the door and in it an upright bar that is lifted. An ear at its foot lies beside an eye of the cup: what goes through both holds it down."""
    here = S.current
    cup([(.106, .222, .020, 0), (.106, .222, .020, .010), (.080, .196, .013, .012), (.072, .186, .011, -.0105)], GRAPHITE, at=(x, back, z))
    for s in (-1, 1):
        for q in (-.100, .100):
            stud((x + s * .036, back - .0115, z + q), N, .0038, stains=None)
    y, eye = back - .0215, z - .077
    _ring((x + .0040, y, eye), .0030)
    box((.0030, .012, .013), (x + .0040, back - .0160, z - .0935), "steel", bevel=.0006)
    part(moves)
    _ring((x - .0004, y, eye), .0042)
    box((.0042, .010, .013), (x - .0004, y - .002, eye + .0145), "steel", bevel=.0006)
    box((.044, .003, .146), (x, back + .0085, z), "zinc", bevel=.0008)       # the slide that it sits on
    for q in (-.050, .050):
        box((.017, .040, .017), (x, back - .0115, z + q), FRAME, bevel=.002)
    ob = kit.prism([(-.012, -.006), (-.007, -.010), (.007, -.010), (.012, -.006), (.012, .004), (.007, .008), (-.007, .008), (-.012, .004)], .122, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, back - .0280, z)))
    finish(ob, .0015)
    for q in (-.024, -.012, 0, .012, .024):                              # notches for wet gloves
        box((.0245, .002, .0032), (x, back - .0378, z + q), "slot", bevel=0)
    part(here)
    return Vector((x, y, eye))


def _block_lock(at):
    """A squat lock through the eyes at `at`."""
    x, y, z = at + V(.0017, 0, -.0028)
    wire([(x - .0135, y, z - .044), (x - .0135, y, z - .014), (x - .0105, y, z - .0045), (x, y, z), (x + .0105, y, z - .0045), (x + .0135, y, z - .014), (x + .0135, y, z - .044)], .0036, "steel", res=3, seg=8)
    c = V(x, y - .004, z - .052)
    hull([(.052, .050, .010, 0), (.056, .054, .011, .004), (.056, .054, .011, .016), (.044, .042, .008, .022)], GRAPHITE, at=c + V(0, .009, 0), bevel=.0015, face="-y")
    hull([(.030, .028, .006, 0), (.028, .026, .005, .003)], "steel", at=c + V(0, -.0125, 0), bevel=.0008, face="-y")
    box((.003, .001, .012), c + V(0, -.0160, 0), "slot", bevel=0)


def crew_locker():
    """0.80 x 1.80 x 0.50. A graphite tub under a slanted brow, two tall doors in plates; the left one opens, the right one is barred."""
    S.seed += 7                                                          # with its own number a broad pale smear lies across the left door
    k = KINDS["crew_locker"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    face, t, back, frame = -.250, .016, .247, -.204                      # front of the plates, their thickness, the wall, the tub's rim
    fr = face + t                                                        # front of the doors' frames
    z0, z1, grip = .118, 1.632, 1.052

    part("body")
    tub((-.385, .385, .055, 1.655), (0, 0, .025, .025), [(.006, back), (0, back - .006), (0, frame + .010), (.006, frame), (.0125, frame), (.0130, back - .012)], GRAPHITE, inner=LINER, turns=4, bevel=.002)
    for s in (-1, 1):                                                    # runners, and the sill between them
        hull([(.190, .420, .022, 0), (.205, .440, .024, .014), (.205, .440, .024, .058)], "rubber", at=(s * .262, .012, 0), bevel=.003)
    hull([(.760, .052, .018, 0), (.770, .056, .018, .006), (.770, .056, .018, .030)], FRAME, at=(0, frame - .016, .084), bevel=.002, face="-y")
    # The brow: it slants back to the roof.
    ring = lambda w, y, c, z: [(-w, back, z), (w, back, z), (w, y + c, z), (w - c, y, z), (-w + c, y, z), (-w, y + c, z)]  # noqa: E731
    skin([ring(.392, -.238, .020, 1.642), ring(.399, -.245, .022, 1.650), ring(.399, -.245, .022, 1.668), ring(.345, -.128, .050, 1.785), ring(.335, -.118, .046, 1.788)], GRAPHITE, bevel=.004)
    n = drawn()
    panel(outline(.300, .118, .030, .014, .050, .014), .012, (-.172, -.006, 0), SUIT, bevel=.0035)
    panel(outline(.228, .118, .014, .060, .014, .014), .012, (.208, -.006, 0), SUIT, bevel=.0035, holes=vents(-.01, 0, 5, .012, .052, .016, .028))
    dark((.165, .064), (.198, -.0008, 0))
    hull([(.062, .100, .012, 0), (.056, .094, .010, .008)], FRAME, at=(.035, 0, 0), bevel=.0015, face="-y")
    for q in (-.022, .022):                                              # two lamps, long dead
        hull([(.030, .020, .005, 0), (.026, .016, .004, .004)], "glassy", at=(.035, -.0075, q), bevel=.001, face="-y")
    for u, v in ((-.295, .036), (-.295, -.040), (-.050, .036), (.110, .042), (.300, -.042)):
        stud((u, -.012, v), N, .0060, stains=None)
    moved(n, Matrix.Translation((0, -.1865, 1.7265)) @ Matrix.Rotation(math.radians(-45), 4, "X"))
    panel(outline(.62, .270, .03, .05, .02, .02), .008, (0, .092, 1.792), SUIT, "+z", bevel=.003)
    # The sides: two thick plates each, one with slots.
    for s, nn in ((1, "+x"), (-1, "-x")):
        x = s * .385
        big = outline(.405, .800, .030, .075, .020, .020) if s > 0 else outline(.405, .800, .075, .030, .020, .020)
        panel(big, .013, (x + s * .0065, .022, 1.205), SUIT, nn, bevel=.0035, holes=vents(s * .02, .285, 6, step=.036))
        dark((.225, .080), (x + s * .0008, .022 + .02, 1.490), nn)
        small = outline(.405, .620, .020, .020, .060, .020) if s > 0 else outline(.405, .620, .020, .020, .020, .060)
        bashed(small, .013, (x + s * .0065, .022, .478), SUIT, ((-s * .10, .03, .16, .007), (s * .12, -.16, .10, .005)), nn, fine=.12)
        studs([(-.180, .36), (.180, .36 - .05 * (s > 0)), (-.180, -.375), (.180, -.375)], (x + s * .013, .022, 1.205), nn)
        studs([(-.180, .285), (.180, .285), (-.180 * s, -.285), (.140 * s, -.285)], (x + s * .013, .022, .478), nn)
    # Post and wall between the halves, rubber on the rim.
    box((.034, .012, z1 - z0 - .004), (.002, frame - .002, (z0 + z1) / 2), FRAME, bevel=.002)
    box((.014, back - frame - .018, 1.56), (.004, .022, .866), LINER, bevel=0)
    for x in (-.3775, .3775):
        kit.box((.009, .006, z1 - z0 - .02), (x, frame - .003, (z0 + z1) / 2), "rubber", bevel=0)
    # Inside the left half: a floor and shelf of ribbed plate, a top shelf, hooks for the armour.
    c, w = -.1885, .366
    for z, y0 in ((.110, frame + .004), (.750, frame + .016), (1.500, frame + .045)):
        box((w, back - .013 - y0, .012), (c, (back - .013 + y0) / 2, z - .006), LINER, bevel=.0015)
        hull([(w, .030, .005, 0), (w, .026, .005, .007)], FRAME, at=(c, y0, z - .014), bevel=.0015, face="-y")
        if z < 1.4:
            for i in range(7):
                kit.box((w - .06, .010, .0008), (c, y0 + .055 + i * .055, z + .0002), "rubber", bevel=0)
    y = back - .012
    for q, h in ((1.13, .66), (.42, .54)):                               # the back wall: a raised field with two grooves
        panel(outline(.30, h, .03, .03, .03, .03), .006, (c, y - .003, q), LINER, bevel=.002)
        for u in (-.09, .09):
            kit.box((.010, .0012, h - .10), (c + u, y - .0062, q), "slot", bevel=0)
    hull([(.110, .080, .014, 0), (.104, .074, .012, .022), (.080, .050, .009, .026)], GRAPHITE, at=(c, y - .005, 1.392), bevel=.002, face="-y")      # where a suit was plugged in
    for u in (-.022, .022):
        lathe([(.013, 0), (.013, .006), (.009, .006), (.008, -.004), (0, -.004)], (c + u, y - .031, 1.392), N, "steel", seg=16, angle=40)
    for s in (-1, 1):                                                    # hooks under the top shelf
        x = c + s * .095
        box((.022, .10, .006), (x, .02, 1.485), FRAME, bevel=.001)
        beam((x, -.02, 1.484), (x, -.02, 1.462), (.012, .006), (.012, .006), "steel", up=(0, 1, 0), bevel=.001)
        beam((x, -.018, 1.463), (x, -.055, 1.463), (.012, .006), (.012, .006), "steel", bevel=.001)
        beam((x, -.054, 1.461), (x, -.054, 1.478), (.012, .006), (.012, .006), "steel", up=(0, 1, 0), bevel=.001)
    _rag((-.255, -.030, 1.5005), .085, .10, .045, 3)

    # The plates of a door, in (u, v) round their middle: seen from the front the left door's; the right one's are the mirror of them.
    w, m0, m1, t0, t1, k0, k1 = .175, .338, 1.330, 1.338, 1.624, .126, .330
    mid, hh = (m0 + m1) / 2, (m1 - m0) / 2
    a, b = grip - .140 - mid, grip + .140 - mid
    main = [(-w + .02, -hh), (w - .05, -hh), (w, -hh + .05), (w, a - .050), (w - .050, a), (.068, a), (.050, a + .018), (.050, b - .018), (.068, b), (w - .050, b), (w, b + .050), (w, hh - .02), (w - .02, hh), (-w + .02, hh), (-w, hh - .02), (-w, -hh + .02)]
    main = [q for i, q in enumerate(main) if (Vector(q) - Vector(main[i - 1])).length > 1e-4]
    high = outline(2 * w, t1 - t0, .055, .020, .020, .020)
    kick = outline(2 * w, k1 - k0, .020, .050, .020, .020)

    def door(s, lever):
        """s: -1 the left one, 1 the right one."""
        x, turn = s * .1865, (lambda p: p) if s < 0 else mirrored
        rect = (-.3705, -.0050, z0, z1) if s < 0 else (.0050, .3705, z0, z1)
        cup = s * .072
        leaf(rect, (.012, .012, .012, .012), fr, .0235, holes=[(cup, grip, .080, .196, .0118)])
        panel(turn(high), t, (x, face + t / 2, (t0 + t1) / 2), SUIT, holes=vents(s * .02, .045, 6, step=.034, lean=.020))
        dark((.215, .080), (x + s * .02, fr - .0008, (t0 + t1) / 2 + .045))
        panel(turn(main), t, (x, face + t / 2, mid), SUIT, holes=[slot(s * .065, -hh + .055, .012, .034, .010), slot(s * .091, -hh + .055, .012, .034, .010)])
        dark((.05, .045), (x + s * .078, fr - .0008, m0 + .055))
        bashed(turn(kick), t, (x, face + t / 2, (k0 + k1) / 2), SUIT if s < 0 else OTHER, ((.05 * s, -.02, .13, .008), (-.10, .03, .08, .005)), fine=.05)
        flip = lambda *p: [(-s * u, v) for u, v in p]  # noqa: E731
        studs(flip((-.150, .070), (.150, .118), (-.150, -.118), (.150, -.118)), (x, face, (t0 + t1) / 2))
        studs(flip((-.150, .470), (.150, .470), (-.150, 0), (-.150, -.470), (.150, -.36)), (x, face, mid))
        studs(flip((-.150, .075), (.120, .075), (-.150, -.075), (.150, -.075)), (x, face, (k0 + k1) / 2))
        return _lift(cup, grip, fr, lever)

    eye = door(1, "body")
    _block_lock(eye)
    x = .072                                                             # a bar over the pull, bolted on both sides of it
    panel(outline(.142, .036, .010, .010, .010, .010), .007, (x, fr - .0445, grip + .012), "zinc", bevel=.0015)
    for u in (-.060, .060):
        box((.018, .042, .030), (x + u, fr - .020, grip + .012), FRAME, bevel=.002)
        stud((x + u, fr - .048, grip + .012), N, .0080, "steel")
    for z in (.300, .900, 1.500):
        block_hinge((-hx, hy, z), "body", side=-1)

    part("door", g(*k["hinge"]))
    eye = door(-1, "lever")
    for z in (.300, .900, 1.500):
        block_hinge((hx, hy, z), "door")
    # Its inside: the bar that the pull lifts with three catches, a blind mirror, stiffeners.
    y = fr + .0125
    part("lever")
    box((.014, .005, 1.24), (-.036, y + .0095, .900), "zinc", bevel=.0008)
    box((.050, .004, .030), (-.056, y + .0090, grip + .030), "zinc", bevel=.0008)
    for z in (.40, .90, 1.40):
        box((.016, .006, .034), (-.028, y + .0098, z), "steel", bevel=.001)
    part("door")
    for z in (.33, .72, 1.24, 1.49):
        box((.030, .015, .016), (-.036, y + .0068, z), GRAPHITE, bevel=.0015)
    for z in (.225, .640, 1.150):
        hull([(.240, .040, .010, 0), (.226, .026, .007, .008)], LINER, at=(-.205, y, z), bevel=.0015, face="-y")
        moved(drawn() - 1, Matrix.Translation((0, 2 * y, 0)) @ Matrix.Scale(-1, 4, (0, 1, 0)))
        S.parts["door"]["objs"][-1].data.flip_normals()
    panel(outline(.170, .230, .030, .012, .030, .012), .005, (-.205, y + .0025, 1.335), FRAME, "+y", bevel=.0012)
    panel(outline(.154, .214, .026, .010, .026, .010), .0015, (-.205, y + .0056, 1.335), "mirror", "+y", bevel=0)

    # What the years and the port have done to it.
    c = .1865
    decal(SUIT, helmet(), (-.285, face, 1.235), N, UP, (.080, .080), "#6A6D69", .35)
    decal(SUIT, register(11), (-.262, face, .468), N, UP, (.150, .047), "#6A6D69", .55)
    decal(SUIT, chevrons(3), (-.168, face, 1.052), N, (-1, 0, 0), (.110, .034), "#6A6D69", .45)       # up with it
    decal(SUIT, marks.ring(), (.166, face, 1.052), N, UP, (.045, .045), "#6A6D69", .5)
    for x, seed in ((-c, 2), (c, 7)):
        decal(SUIT, streaks(seed, 30), (x + math.copysign(.02, x), face, 1.390), N, UP, (.21, .16), GRIME, .1)
        decal(SUIT, streaks(seed + 9, 40), (x, face, 1.06), N, UP, (.34, .54), GRIME, .1)
    decal(SUIT, smudge(3), (-.165, face, 1.00), N, UP, (.20, .34), GRIME, .3)
    decal(SUIT, scratches(5), (-.170, face, .760), N, UP, (.30, .30), "#77797A", .1)
    decal(SUIT, scratches(8, 12, .7), (.215, face, .930), N, UP, (.26, .30), "#77797A", .1)
    decal(SUIT, scratches(12, 9, -.1), (.215, face, .480), N, UP, (.28, .20), "#77797A", .15)
    decal(SUIT, scuffs(5), (-c, face, .225), N, UP, (.34, .20), GRIME, .2)
    decal(OTHER, scuffs(6), (c, face, .225), N, UP, (.34, .20), GRIME, .2)
    for s in (-1, 1):
        decal(SUIT, streaks(20 + s, 44), (s * .398, .022, 1.26), (s, 0, 0), UP, (.38, .40), GRIME, .1)
        decal(SUIT, scratches(30 + s, 14, .2), (s * .398, .02, .74 if s > 0 else 1.0), (s, 0, 0), UP, (.34, .34), "#77797A", .1)
        decal(SUIT, scuffs(40 + s), (s * .398, .02, .23), (s, 0, 0), UP, (.40, .18), GRIME, .2)
    decal(SUIT, chevrons(3), (.398, .150, .900), (1, 0, 0), UP, (.120, .040), "#6A6D69", .6)
    seal(eye + V(-.002, -.002, .001), "lever", turn=7)


