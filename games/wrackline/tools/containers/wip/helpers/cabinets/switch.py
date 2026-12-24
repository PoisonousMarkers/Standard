# ------------------------------------------------------------------------------------------------ the switch cabinet
def _gland(at, axis, r, cable_to=None, material="w_black"):
    """A nut that holds a cable where it goes through the sheet."""
    a, at = Vector(axis).normalized(), Vector(at)
    rod(at, at + a * r * .55, r * 1.25, "zinc", seg=6)
    lathe([(r * 1.02, r * .5), (r * 1.02, r * 1.3), (r * .85, r * 1.75), (r * .62, r * 1.85), (0, r * 1.85)], at, a, BLACK, seg=12)
    if cable_to:
        wire([at + a * r * 1.4, *cable_to], r * .58, material, res=2, seg=8)


def _breaker(x, y, z, on=True):
    """One pole, on its rail."""
    prism([(y, z - .040), (y - .030, z - .040), (y - .030, z - .024), (y - .043, z - .022), (y - .043, z + .022), (y - .030, z + .024), (y - .030, z + .040), (y, z + .040)], .0168, PALE, axis="x", at=x, bevel=0)
    box((.0085, .010, .012), (x, y - .046, z + (.004 if on else -.006)), BLACK, rot=(-22 if on else 22, 0, 0), bevel=0)
    for s in (-1, 1):
        _screw(x, y - .0306, z + s * .032, .0040)


def _contactor(x, y, z):
    box((.046, .034, .078), (x, y - .017, z), BLACK, bevel=0)
    box((.044, .012, .044), (x, y - .040, z), DUCT, bevel=0)
    box((.016, .004, .012), (x, y - .047, z + .004), BLACK, bevel=0)
    for q in (-.015, 0, .015):
        for s in (-1, 1):
            _screw(x + q, y - .0347, z + s * .031, .0046)


def _duct(p, q, y, w=.034, d=.045, pitch=.036):
    """A channel for wires with slits in its sides, from p to q (x, z)."""
    (x0, z0), (x1, z1) = p, q
    level = abs(x1 - x0) > abs(z1 - z0)
    c = ((x0 + x1) / 2, y - d / 2, (z0 + z1) / 2)
    L = abs(x1 - x0) if level else abs(z1 - z0)
    box((L, d - .004, w) if level else (w, d - .004, L), (c[0], c[1] + .002, c[2]), DUCT, bevel=0)
    box((L, .005, w + .003) if level else (w + .003, .005, L), (c[0], y - d + .0025, c[2]), DUCT, bevel=.0012)
    n = int(L / pitch)
    for i in range(n):
        t = (i + .5) / n - .5
        for s in (-1, 1):
            if level:
                _leaf((c[0] + t * L, y - d * .46, c[2] + s * (w / 2 + .0004)), (.0090, d * .60), (0, 0, s), "slot")
            else:
                _leaf((c[0] + s * (w / 2 + .0004), y - d * .46, c[2] + t * L), (.0090, d * .60), (s, 0, 0), "slot")


def _rail(x0, x1, y, z):
    """A hat rail with its holes."""
    box((x1 - x0, .0012, .027), ((x0 + x1) / 2, y - .006, z), "zinc", bevel=0)
    for s in (-1, 1):
        box((x1 - x0, .0055, .0012), ((x0 + x1) / 2, y - .0088, z + s * .0135), "zinc", bevel=0)
        box((x1 - x0, .0012, .005), ((x0 + x1) / 2, y - .0112, z + s * .0155), "zinc", bevel=0)


def _flat(pts, m, material, hole=None):
    """An outline laid on something, with a hole of as many corners or none."""
    bm = bmesh.new()
    a = [bm.verts.new(m @ V(x, 0, z)) for x, z in pts]
    if hole:
        b = [bm.verts.new(m @ V(x, 0, z)) for x, z in hole]
        fs = [bm.faces.new((a[i], a[(i + 1) % len(a)], b[(i + 1) % len(a)], b[i])) for i in range(len(a))]
    else:
        fs = [bm.faces.new(a)]
    for f in fs:
        f.normal_update()
        if f.normal.y > 0:
            f.normal_flip()
    _loose_face(bm, material)


def _corners(h, c, d=0.0):
    """An upright triangle with its corners cut off by c, its middle at half its height. d: how far in from its edge."""
    w = h * 1.13
    p = [V(0, h / 2, 0), V(-w / 2, -h / 2, 0), V(w / 2, -h / 2, 0)]
    m = V(0, -h / 6, 0)
    p = [m + (q - m) * (1 - d / (h / 3)) for q in p]
    out = []
    for i, q in enumerate(p):
        for e in (p[i - 1], p[(i + 1) % 3]):
            v = q + (e - q).normalized() * c
            out.append((v.x, v.y))
    return out


def _throw(x, z, front, reach):
    """A deep tray in the door and over it a long lever on an eight-sided hub; it lies on a staple that the seal goes through. z: the pivot."""
    part("door")
    mid = z - .048
    cup([(.104, .264, .024, 0), (.104, .264, .024, .013), (.082, .242, .018, .015), (.074, .230, .016, -.010)], GRAPHITE, at=(x, front, mid))
    for s in (-1, 1):
        for q in (-.121, .121):
            stud((x + s * .037, front - .0146, mid + q), N, .0040, stains=None)
    lathe([(.034, -.009), (.034, .022), (.029, .027), (0, .027)], (x, front, z), N, FRAME, seg=8, angle=30)
    y, eye = front - .0400, z - reach - .0115
    _ring((x + .0040, y, eye), .0030)
    beam((x + .0040, front - .008, eye - .004), (x + .0040, y + .0085, eye - .002), (.008, .014), (.004, .012), FRAME, bevel=.001)
    part("lever")
    lathe([(.026, .0275), (.026, .042), (.021, .047), (0, .047)], (x, front, z), N, FRAME, seg=8, angle=30)
    lathe([(.010, .047), (.010, .0495), (0, .0495)], (x, front, z), N, "steel", seg=6, angle=30)
    beam((x, front - .035, z - .012), (x, front - .044, z - .046), (.034, .013), (.027, .015), "steel", up=N, bevel=.0025)
    ob = kit.prism([(-.0135, -.0060), (-.0085, -.0110), (.0085, -.0110), (.0135, -.0060), (.0135, .0050), (.0085, .0100), (-.0085, .0100), (-.0135, .0050)], reach - .040, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, front - .0450, z - .040 - (reach - .040) / 2)))
    finish(ob, .0018)
    ob = kit.prism([(-.0150, -.0068), (-.0092, -.0124), (.0092, -.0124), (.0150, -.0068), (.0150, .0058), (.0092, .0114), (-.0092, .0114), (-.0150, .0058)], .078, GRAPHITE, axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, front - .0450, z - reach + .055)))
    finish(ob, .0012)
    for q in range(4):
        kit.box((.0186, .0012, .0035), (x, front - .0578, z - reach + .034 + q * .014), "slot", bevel=0)
    _ring((x - .0002, y, eye), .0042)
    box((.0044, .012, .012), (x - .0002, y - .003, z - reach + .0015), "steel", bevel=.0006)
    return Vector((x, y, eye))


def switch_cabinet():
    """0.80 x 1.80 x 0.50. A heavy power cabinet: a plinth, one broad door in concrete grey plates, a bank of cooling fins at its side, a cooler on its roof."""
    S.seed += 2                                                          # with its own number a broad pale smear lies across the door
    k = KINDS["switch_cabinet"]["opening"]["parts"]
    hx, hy, _ = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    face, t, back, frame = -.248, .018, .247, -.202
    fr = face + t
    foot, top, z0, z1 = .100, 1.708, .122, 1.690

    part("body")
    tub((-.362, .362, foot, top), (.030, .110, 0, 0), [(.006, back), (0, back - .006), (0, frame + .010), (.007, frame), (.0125, frame), (.0130, back - .012)], GRAPHITE, inner=CAB_IN, turns=4, bevel=.0025)
    ob = hull([(.760, .440, .040, 0), (.784, .464, .044, .016), (.784, .464, .044, .082), (.752, .432, .038, foot + .001)], FRAME, at=(0, .012, 0), bevel=0)
    cut(ob, *[kit.box((.150, .60, .050), (x, 0, .046), FRAME, bevel=0) for x in (-.19, .19)], bevel=.003)      # for the fork of a truck
    for x in (-.330, 0, .330):
        stud((x, -.220, .050), N, .0085)
    # On the roof a cooler, not in the middle.
    ring = lambda x0, x1, y, c, z: [(x0, .236, z), (x1, .236, z), (x1, y + c, z), (x1 - c, y, z), (x0 + c, y, z), (x0, y + c, z)]  # noqa: E731
    skin([ring(-.330, .215, -.168, .030, 1.704), ring(-.330, .215, -.168, .030, 1.742), ring(-.300, .185, -.116, .026, 1.792), ring(-.292, .177, -.106, .024, 1.796)], FRAME, bevel=.004)
    n = drawn()
    panel(outline(.440, .056, .010, .018, .010, .010), .008, (0, -.004, 0), CONCRETE, bevel=.0025, holes=vents(.075, 0, 8, .013, .034, .010, .028))
    dark((.240, .040), (.078, -.0008, 0))
    studs([(-.200, 0), (.205, -.012)], (0, -.008, 0), r=.0050, stains=None)
    moved(n, Matrix.Translation((-.0575, -.1420, 1.7670)) @ Matrix.Rotation(math.radians(-46), 4, "X"))
    # The right side: a bank of fins between two plates. The left side: plates.
    for i in range(12):
        hull([(.880, .0095, .004, 0), (.835, .0060, .002, .0300)], FIN, bevel=0)
        moved(drawn() - 1, Matrix.Translation((.3625, -.158 + i * .0320, .960)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
    dark((.375, .860), (.3622, .018, .960), "+x")
    for q, h, o in ((1.500, .170, (.012, .012, .012, .040)), (.315, .370, (.040, .012, .012, .012))):
        panel(outline(.400, h, *o), .014, (.369, .020, q), CONCRETE, "+x", bevel=.0035)
        studs([(-.176, h / 2 - .028), (.176, h / 2 - .028), (-.140, -h / 2 + .028), (.176, -h / 2 + .028)], (.376, .020, q), "+x")
    for q, h, o in ((1.260, .740, (.080, .012, .012, .012)), (.505, .740, (.012, .012, .060, .012))):
        ob = panel(outline(.400, h, *o), .014, (-.369, .020, q), CONCRETE, "-x", bevel=.0035, holes=vents(0, .24 if q > 1 else -.22, 7, .014, .080, .022, .038))
        dark((.300, .092), (-.3628, .020, q + (.24 if q > 1 else -.22)), "-x")
        studs([(-.176, h / 2 - .100), (.176, h / 2 - .030), (-.176, -h / 2 + .030), (.130, -h / 2 + .030)], (-.376, .020, q), "-x")
    # Cables leave low at the side: three glands, one blind, one with a cable that was cut.
    for y_, q, way in ((-.080, .015, None), (.000, .021, [(.4000, .000, .272), (.4000, .001, .235), (.3950, .004, .200)]), (.085, .021, None)):
        hull([(q * 3.2, q * 3.2, q * .8, 0), (q * 3.0, q * 3.0, q * .7, .005)], FRAME, bevel=.001)
        moved(drawn() - 1, Matrix.Translation((.3755, y_, .285)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
        lathe([(q * 1.1, 0), (q * 1.1, .008), (q * .85, .012), (q * .85, .016), (0, .016)], (.3800, y_, .285), (1, 0, 0), BLACK, seg=8, angle=30)
        if way:
            wire([(.3900, y_, .285), (.3975, y_, .283), *way], .0095, "w_black", res=2, seg=8)
    for x in (-.3545, .3545):
        kit.box((.009, .006, 1.420), (x, frame - .003, .850), "rubber", bevel=0)
    _cabinet_inside(back, S.rng)
    for z in (.300, .900, 1.500):
        block_hinge((hx, hy, z), "door", w=.032, h=.042, reach=.018)

    part("door", g(*k[0]["hinge"]))
    x0, x1 = -.3490, .3520
    a, b, mx = x0 + .006, x1 - .006, (x0 + x1) / 2
    leaf((x0, x1, z0, z1), (.022, .102, .022, .022), fr, .0245, inner=CAB_IN, rim=.024, hollow=.011, holes=[(lx, lz - .048, .080, .238, .0125)])
    P = lambda pts, cz, m=CONCRETE, **kw: panel([(u - mx, v - cz) for u, v in pts], t, (mx, face + t / 2, cz), m, **{**dict(bevel=.005), **kw})  # noqa: E731
    # Low: a heavy plate with two groups of slots. Above it the big one with a bay for the lever. On top a plate and a dark field for the dials.
    c0, c1, m0, m1, h0, h1 = z0 + .006, .420, .430, 1.292, 1.302, z1 - .006
    P([(a + .018, c0), (b - .018, c0), (b, c0 + .018), (b, c1 - .070), (b - .070, c1), (a + .018, c1), (a, c1 - .018), (a, c0 + .018)], (c0 + c1) / 2,
      holes=[[(u, v) for u, v in q] for w in (-.150, .130) for q in vents(w, -.010, 6, .017, .130, .036, .038)])
    for w in (-.150, .130):
        dark((.250, .142), (mx + w, fr - .0008, (c0 + c1) / 2 - .010))
    q0, q1, m = lz - .048 - .150, lz - .048 + .150, .218
    P([(a + .018, m0), (b - .082, m0), (b, m0 + .082), (b, q0 - .060), (b - .060, q0), (m + .022, q0), (m, q0 + .022), (m, q1 - .022), (m + .022, q1), (b - .060, q1), (b, q1 + .060), (b, m1 - .018), (b - .018, m1), (a + .018, m1), (a, m1 - .018), (a, m0 + .018)], (m0 + m1) / 2)
    e = -.020
    P([(a + .018, h0), (e - .018, h0), (e, h0 + .018), (e, h1 - .070), (e - .070, h1), (a + .018, h1), (a, h1 - .018), (a, h0 + .018)], (h0 + h1) / 2, OTHER)
    r0 = e + .012
    P([(r0 + .018, h0), (b - .018, h0), (b, h0 + .018), (b, 1.400), (b - .040, 1.440), (r0 + .018, 1.440), (r0, 1.422), (r0, h0 + .018)], (h0 + 1.440) / 2)
    y = face
    studs([(a + .028, c0 + .030), (b - .028, c0 + .034), (a + .028, c1 - .030), (b - .100, c1 - .026), (a + .028, m0 + .032), (a + .028, m1 - .032), (b - .028, m1 - .032), (.180, m0 + .032), (a + .028, .860), (b - .030, .760),
           (a + .028, h1 - .030), (a + .028, h0 + .030), (e - .028, h0 + .030), (r0 + .028, h0 + .030), (b - .028, h0 + .030)], (0, face, 0), r=.0070)
    # The dials: a meter gone blind, three dead lamps, a selector.
    hull([(.310, .170, .020, 0), (.310, .170, .020, .009), (.296, .156, .016, .011), (.290, .150, .015, .006)], GRAPHITE, at=(.152, fr, 1.538), bevel=.0018, face="-y")
    hull([(.116, .086, .010, 0), (.110, .080, .008, .010), (.098, .068, .006, .010), (.096, .066, .006, .007)], BLACK, at=(.076, fr - .005, 1.556), bevel=.0012, face="-y")
    kit.box((.094, .002, .064), (.076, fr - .0125, 1.556), "glassy", bevel=0)
    for i in range(3):
        hull([(.030, .030, .008, 0), (.026, .026, .007, .006)], FRAME, at=(.170 + i * .040, fr - .005, 1.580), bevel=.001, face="-y")
        hull([(.019, .019, .005, 0), (.015, .015, .004, .004)], "glassy", at=(.170 + i * .040, fr - .0108, 1.580), bevel=.0008, face="-y")
    lathe([(.022, 0), (.022, .008), (.018, .012), (0, .012)], (.215, fr - .005, 1.512), N, FRAME, seg=8, angle=30)
    box((.010, .016, .036), (.215, fr - .024, 1.512), "steel", rot=(0, 40, 0), bevel=.002)
    for i in range(3):
        kit.box((.082 - .022 * i, .0012, .005), (.066 - .011 * i, fr - .0065, 1.500 - i * .011), "slot", bevel=0)
    # The warning: a plate of its own, dull, with a black flash.
    s, h = V(-.110, face - .0010, 1.105), .205
    ob = kit.prism(_corners(h, .020), .0030, SIGN, axis="y", bevel=0)
    ob.data.transform(Matrix.Translation(s))
    finish(ob, .0008, seg=1)
    m4 = Matrix.Translation(s + V(0, -.0019, 0))
    _flat(_corners(h, .018, .0060), m4, INK, hole=_corners(h, .013, .0200))
    _flat([(x * .00068, z * .00068 - .022) for x, z in ((9, 62), (-31, -10), (-5, -10), (-17, -66), (31, 13), (4, 13), (24, 62))], m4, INK)
    eye = _throw(lx, lz, fr, .150)
    part("door")
    # Its inside: two bars that lock above and below, stiffeners, a pocket with the plans.
    y = fr + .0135
    for z, w in ((.350, .60), (1.000, .52), (1.420, .60)):
        hull([(w, .050, .013, 0), (w - .018, .032, .009, .010)], CAB_IN, bevel=.0015, face="-y")
        moved(drawn() - 1, Matrix.Translation((-.030, y, z)) @ Matrix.Rotation(math.pi, 4, "Z"))
    for p, q in ((lz + .045, 1.655), (.160, lz - .045)):
        box((.018, .006, q - p), (.300, y + .0140, (p + q) / 2), "zinc", bevel=.0008)
    hull([(.060, .120, .012, 0), (.052, .112, .010, .020)], FRAME, bevel=.0015, face="-y")
    moved(drawn() - 1, Matrix.Translation((.292, y, lz)) @ Matrix.Rotation(math.pi, 4, "Z"))
    for z in (.300, .700, 1.320, 1.600):
        box((.034, .018, .020), (.300, y + .0085, z), BLACK, bevel=0)
    box((.210, .004, .270), (-.080, y + .0100, .690), "drawing", rot=(0, 2.5, 0), bevel=0)
    decal("drawing", circuit(), (-.080, y + .0120, .700), (0, 1, 0), UP, (.18, .22), "#24221C", .1)
    panel(outline(.340, .200, .060, .020, .020, .020), .005, (-.060, y + .0265, .620), CAB_IN, "+y", bevel=.0015)
    for u in (-.225, .105):
        box((.008, .026, .180), (u, y + .0125, .610), CAB_IN, bevel=0)
    box((.330, .026, .008), (-.060, y + .0125, .524), CAB_IN, bevel=0)
    # The years.
    decal(CONCRETE, register(17), (-.245, face, .480), N, UP, (.150, .047), "#1D1E1C", .5)
    decal(CONCRETE, chevrons(3), (.060, face, .478), N, UP, (.150, .044), "#1D1E1C", .6)
    decal(OTHER, marks.hazard(512, 64, 40), (-.182, face, 1.336), N, UP, (.240, .030), "#141413", .5)
    decal(CONCRETE, streaks(3, 60), (-.060, face, 1.120), N, UP, (.54, .34), GRIME, .1)
    decal(CONCRETE, streaks(13, 36), (-.110, face, .905), N, UP, (.24, .22), GRIME, .1)
    decal(CONCRETE, streaks(15, 50), (0, face, .300), N, UP, (.64, .23), GRIME, .15)
    decal(OTHER, streaks(6, 30), (-.182, face, 1.590), N, UP, (.30, .18), GRIME, .1)
    decal(CONCRETE, smudge(4), (.200, face, .980), N, UP, (.16, .40), GRIME, .3)
    decal(CONCRETE, scratches(21, 16, -.4), (.020, face, .800), N, UP, (.40, .34), "#33342F", .1)
    decal(CONCRETE, scuffs(9, 22), (0, face, .175), N, UP, (.62, .11), GRIME, .2)
    for sx in (-1, 1):
        decal(CONCRETE, streaks(24 + sx, 50), (sx * .376, .020, 1.42), (sx, 0, 0), UP, (.38, .34), GRIME, .1)
        decal(CONCRETE, streaks(34 + sx, 50), (sx * .376, .020, .400), (sx, 0, 0), UP, (.38, .20), GRIME, .1)
    seal(eye + V(-.001, -.001, .001), "lever", turn=5)


def _cabinet_inside(back, r):
    """A plate full of switchgear behind a shelf. Nothing between the shelf and 0.80 m above it comes further out than y = .16."""
    y = .222
    panel(outline(.690, 1.565, .020, .100, .010, .010), .003, (0, y + .0015, .9035), GEAR, bevel=0)
    for x in (-.335, .335):
        for z in (.19, .95, 1.560):
            _nut((x, y, z), .006)
            rod((x, y + .003, z), (x, back, z), .006, "zinc", seg=6)
    box((.686, .332, .012), (0, -.016, .644), "zinc", bevel=.0015)        # the shelf: ribbed plate on two rails
    hull([(.686, .034, .006, 0), (.680, .028, .005, .008)], FRAME, at=(0, -.182, .636), bevel=.0015, face="-y")
    for i in range(6):
        kit.box((.60, .011, .0008), (0, -.140 + i * .052, .6502), "rubber", bevel=0)
    for s in (-1, 1):
        box((.012, .34, .034), (s * .342, -.010, .622), FRAME, bevel=.001)
    for x in (-.305, .305):
        _duct((x, .70), (x, 1.660 if x < 0 else 1.590), y, w=.036)
    for z in (1.485, 1.225, .965, .720):
        _duct((-.285, z), (.285, z), y)
    # Three rows of gear between the ducts.
    _rail(-.285, .285, y, 1.355)
    for i in range(20):
        if i not in (5, 12, 13):
            _breaker(-.215 + i * .0176 + (.03 if i > 5 else 0) + (.02 if i > 12 else 0), y - .012, 1.355, on=i not in (2, 9, 16))
    _rail(-.285, .285, y, 1.095)
    for i, x in enumerate((-.235, -.180, -.125, -.040, .015)):
        _contactor(x, y - .012, 1.095)
    box((.120, .040, .090), (.150, y - .032, 1.095), PALE, bevel=.002)       # a relay with a grey window
    box((.070, .002, .030), (.150, y - .053, 1.110), "glassy", bevel=0)
    for q in (-.040, -.020, 0, .020, .040):
        for s in (-1, 1):
            _screw(.150 + q, y - .0527, 1.095 + s * .037, .0044)
    _rail(-.285, .285, y, .842)
    for i in range(36):
        x = -.262 + i * .0148
        if i in (11, 24):
            continue
        box((.0125, .036, .052), (x, y - .030, .842), PALE if i % 12 < 9 else DUCT, bevel=0)
        _screw(x, y - .0486, .852, .0042)
    # Above: the main switch, fuses, and a transformer below on the floor.
    box((.125, .075, .130), (-.205, y - .040, 1.600), BLACK, bevel=.003)
    box((.090, .010, .060), (-.205, y - .082, 1.600), DUCT, bevel=.002)
    box((.020, .040, .055), (-.205, y - .105, 1.608), BLACK, rot=(14, 0, 0), bevel=.004)
    for x in (-.075, .000, .075):
        box((.058, .034, .130), (x, y - .017, 1.600), PALE, bevel=.002)
        rod((x, y - .052, 1.572), (x, y - .052, 1.628), .019, DUCT, seg=14, bevel=.002)
        for s in (-1, 1):
            box((.030, .034, .012), (x, y - .046, 1.600 + s * .036), "copper", bevel=.001)
            _nut((x, y - .034, 1.600 + s * .054), .006)
    box((.115, .055, .115), (.205, y - .028, 1.600), DUCT, bevel=.002)
    for i in range(6):
        box((.095, .001, .005), (.205, y - .0560, 1.565 + i * .014), "slot", bevel=0)
    floor = .1015
    box((.66, .385, .003), (0, -.004, floor + .009), "zinc", bevel=.0008)
    for x in (-.24, -.16, -.08):
        _gland((x, .165, floor + .010), (0, 0, 1), .021, [(x, .165, .24), (x, .168, .40), (x - .010, .185, .55), (x - .02, .196, .66), (x - .02, .196, .70)], "w_black" if x != -.16 else "w_grey")
    for i in range(9):                                                   # the core of the transformer, then its coils
        box((.150, .0085, .150), (.250, .055 + i * .0105, floor + .087), "iron", bevel=0)
    for x in (.200, .300):
        rod((x, .098, floor + .034), (x, .098, floor + .140), .042, "copper", seg=20, bevel=.004)
    for sx in (-1, 1):
        box((.020, .16, .004), (.250 + sx * .060, .098, floor + .013), "zinc", bevel=.0008)
    # Wires: short ones from each terminal into its duct, and a few that hang loose.
    cols = ("w_black", "w_grey", "w_black", "w_brown", "w_blue")
    for i in range(20):
        if i in (5, 12, 13):
            continue
        x = -.215 + i * .0176 + (.03 if i > 5 else 0) + (.02 if i > 12 else 0)
        for s, d in ((-1, 1.244), (1, 1.466)):
            if s < 0 or i % 2:
                wire([(x, y - .040, 1.355 + s * .034), (x + r.uniform(-.003, .003), y - .047, 1.355 + s * .046), (x + r.uniform(-.004, .004), y - .038, (1.355 + s * .046 + d) / 2), (x + r.uniform(-.006, .006), y - .024, d)], .0019, r.choice(cols), res=2)
    for x in (-.235, -.180, -.125, -.040, .015):
        for q in (-.015, 0, .015):
            for s, d in ((-1, .984), (1, 1.206)) if q else ((1, 1.206),):
                wire([(x + q, y - .046, 1.095 + s * .032), (x + q, y - .053, 1.095 + s * .046), (x + q + r.uniform(-.004, .004), y - .034, (1.095 + s * .05 + d) / 2), (x + q, y - .024, d)], .0021, r.choice(cols), res=1)
    for i in range(36):
        if i % 5 in (0, 3) and i not in (11, 24):
            x = -.262 + i * .0148
            wire([(x, y - .046, .866), (x + r.uniform(-.003, .003), y - .046, .885), (x + r.uniform(-.006, .006), y - .036, .915), (x, y - .022, .948)], .0018, r.choice(cols), res=1)
    for pts, q, m in (([(.245, y - .030, 1.225), (.268, .176, 1.215), (.282, .168, 1.13), (.290, .166, 1.02), (.300, .150, .93), (.316, .120, .88)], .0024, "w_grey"),
                      ([(.252, y - .030, 1.225), (.290, .172, 1.235), (.318, .150, 1.17), (.326, .130, 1.06), (.322, .118, .985)], .0024, "w_brown"),
                      ([(-.250, y - .030, 1.485), (-.290, .165, 1.50), (-.330, .120, 1.40), (-.338, .090, 1.20), (-.334, .075, 1.03), (-.326, .060, .92)], .0032, "w_black"),
                      ([(-.262, y - .030, 1.485), (-.300, .160, 1.47), (-.322, .140, 1.36), (-.318, .125, 1.25)], .0022, "w_blue"),
                      ([(.090, .10, 1.692), (.085, .09, 1.64), (.12, .07, 1.575), (.17, .07, 1.560), (.205, .08, 1.60), (.215, .09, 1.692)], .0036, "w_black"),
                      ([(.200, .098, floor + .135), (.200, .11, .32), (.215, .15, .45), (.24, .185, .58), (.25, .195, .70)], .0032, "w_brown"),
                      ([(.300, .098, floor + .135), (.300, .11, .33), (.296, .15, .46), (.293, .185, .58), (.29, .195, .70)], .0032, "w_earth")):
        wire(pts, q, m, res=3, seg=5)
        a, b = Vector(pts[-1]), Vector(pts[-2])
        if a.y < .13:                                                    # a bare end
            rod(a, a + (a - b).normalized() * .012, q * .45, "copper", seg=5)


