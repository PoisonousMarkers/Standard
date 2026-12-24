# ------------------------------------------------------------------------------------------------ first aid
def first_help():
    """A card with six small pictures that show what to do. No words on it."""
    im = Image.new("L", (400, 520), 0)
    d = ImageDraw.Draw(im)

    def person(x, y, arm=0, lying=False):
        at = (lambda u, v: (x + v, y - u + 40)) if lying else (lambda u, v: (x + u, y + v))
        a = at(0, -46)
        d.ellipse([a[0] - 13, a[1] - 13, a[0] + 13, a[1] + 13], fill=255)
        for p, q, w in (((0, -30), (0, 14), 22), ((-5, 12), (-9, 54), 10), ((5, 12), (9, 54), 10), ((-10, -26), (-24, 8), 8), ((10, -26), (26, 8 - arm), 8)):
            d.line([at(*p), at(*q)], fill=255, width=w)
    d.rectangle([8, 8, 391, 511], outline=255, width=5)
    for y in (92, 230, 370):
        d.line([(8, y), (391, y)], fill=255, width=4)
    d.line([(200, 92), (200, 511)], fill=255, width=4)
    d.rectangle([188, 22, 212, 78], fill=255)
    d.rectangle([172, 38, 228, 62], fill=255)
    person(100, 160)                                                     # one that sits it out, one with the arm up
    person(300, 160, 74)
    person(96, 300, lying=True)                                          # laid down, the legs raised
    d.polygon([(130, 354), (178, 354), (178, 326)], fill=255)
    d.line([(236, 318), (366, 286)], fill=255, width=34)                 # an arm with a bandage round it
    for k in range(5):
        d.line([(280 + k * 10, 288 - k * 2), (286 + k * 10, 326 - k * 2)], fill=0, width=3)
    d.ellipse([60, 400, 140, 480], outline=255, width=9)                 # a clock
    d.line([(100, 440), (100, 412)], fill=255, width=7)
    d.line([(100, 440), (120, 450)], fill=255, width=7)
    d.polygon([(300, 392), (326, 440), (322, 466), (300, 480), (278, 466), (274, 440)], fill=255)      # water
    return im


def _bottle(x, y, foot, r, h, cap=True, turn=0.0):
    """Brown glass with what is left of its label."""
    here = V(x, y, foot)
    lathe([(r * .86, 0), (r, .0025), (r, h * .66), (r * .93, h * .72), (r * .55, h * .80), (r * .42, h * .83), (r * .42, h * .90), (r * .50, h * .905), (r * .50, h * .93), (r * .42, h * .935), (r * .42, h), (r * .30, h), (r * .30, h * .92), (0, h * .92)],
          here, (0, 0, 1), "bottle", seg=22, angle=45)
    if cap:
        lathe([(r * .56, h * .915), (r * .58, h * .92), (r * .58, h * 1.04), (r * .52, h * 1.06), (0, h * 1.06)], here, (0, 0, 1), BLACK, seg=18, angle=40)
    bm = bmesh.new()                                                     # the label goes two thirds of the way round and is torn below
    n = 16
    rows = []
    for v in (0, 1):
        row = []
        for i in range(n + 1):
            a = math.radians(turn - 90 + 250 * (i / n - .5))
            low = .20 + .07 * mnoise.noise(V(i * .55, r * 90, 3)) + (.16 if i > n - 4 else 0)
            row.append(bm.verts.new(here + V((r + .0004) * math.cos(a), (r + .0004) * math.sin(a), h * (.60 if v else low))))
        rows.append(row)
    for i in range(n):
        f = bm.faces.new((rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]))
        f.smooth = True
    _loose_face(bm, "label")


def _bandage(x, y, foot, r, w):
    """A roll that lies on its side, its loose end on the floor."""
    p = [(r * .16, -w * .40), (r * .16, w / 2 - .003)]
    for i in range(6):                                                   # its layers
        q = r * (.22 + .13 * i)
        p += [(q, w / 2 - (.0004 if i % 2 else .0022)), (q + r * .10, w / 2 - (.0002 if i % 2 else .0020))]
    p += [(r, w / 2 - .0015), (r, -w / 2 + .001), (r * .16, -w / 2 + .001), (r * .16, -w * .40)]
    lathe(p, (x, y, foot + r), (.18, -1, 0), "gauze", seg=26, angle=50)
    top = [(x - r * .2, foot + .0030), (x + r * .9, foot + .0016), (x + r * 1.7, foot + .0014), (x + r * 2.3, foot + .0040), (x + r * 2.75, foot + .0024)]
    prism([(u, v - .0012) for u, v in top] + top[::-1], w * .94, "gauze", axis="y", at=y, bevel=0)


def _carton(at, w, d, h, turn):
    """A small box of card, open, wet once, one corner torn down."""
    n = len(S.parts[S.current]["objs"])
    shell((-w / 2, -d / 2, 0), (w / 2, d / 2, h), .0014, "carton", bevel=0)
    ob = last()
    grid(ob, .011)
    for v in ob.data.vertices:
        c, up = v.co, v.co.z / h
        k = max(0, 1 - math.hypot(c.x - w / 2, c.y + d / 2) / (w * .55))
        if up > .3:
            c.z -= h * (.62 * k ** .7 + .05 * mnoise.noise(V(c.x * 160, c.y * 160, 5))) * (up - .3) / .7
        c.x += .0045 * up * math.sin(c.y * 45 + 1)
        c.y += (.004 * math.sin(c.x * 50) - .003) * up * (1 if c.y < 0 else .6)
    box((w * .96, d * .55, .0011), (0, d / 2 + d * .20, h + .008), "carton", rot=(34, 0, 0), bevel=0)      # two flaps
    box((w * .42, d * .96, .0011), (-w / 2 - w * .15, 0, h - .008), "carton", rot=(0, -48, 0), bevel=0)
    m = Matrix.Translation(at) @ Matrix.Rotation(math.radians(turn), 4, "Z")
    for o in S.parts[S.current]["objs"][n:]:
        o.data.transform(m)
    decal("carton", marks.cross(), m @ V(-w * .20, -d / 2, h * .48), m.to_3x3() @ V(0, -1, 0), (0, 0, 1), (h * .52, h * .52), "#26382E", .35)


def _pull_bar(x, z, back, h=.150, w=.052, deep=.0105):
    """A cup let into a door with an upright bar that stands out of it. Returns the eye below the bar."""
    cup([(w + .028, h + .028, .018, 0), (w + .028, h + .028, .018, .008), (w + .004, h + .004, .011, .010), (w - .004, h - .006, .009, -deep)], GRAPHITE, at=(x, back, z))
    for q in (-1, 1):
        box((.016, .034, .015), (x, back - .012, z + q * (h / 2 - .030)), FRAME, bevel=.002)
    ob = kit.prism([(-.011, -.006), (-.006, -.010), (.006, -.010), (.011, -.006), (.011, .004), (.006, .008), (-.006, .008), (-.011, .004)], h - .036, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, back - .0280, z)))
    finish(ob, .0015)
    eye = V(x, back - .0265, z - h / 2 + .0095)
    _ring(eye, .0040, r=.0045, out=.0090)
    return eye


def medicine_box():
    """0.55 x 0.65 x 0.22 at 1.10. A graphite shell on the wall, a thick door in worn bone plates with a green cross; below the shelf a low room that others have emptied."""
    S.seed += 3
    k = KINDS["medicine_box"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    face, t, back, frame = -.110, .014, .1085, -.0765
    fr = face + t
    z0, z1, shelf = 1.112, 1.738, 1.240
    part("body")
    tub((-.264, .264, 1.104, 1.746), (.050, .090, .050, .050), [(.030, back), (0, back - .030), (0, frame + .008), (.006, frame), (.0125, frame), (.0130, back - .014)], GRAPHITE, inner=BONE_IN, turns=4, bevel=.0025)
    for s, nn in ((1, "+x"), (-1, "-x")):                                # the sides: a plate each, with slots low down
        o = outline(.118, .420, .020, .012, .030, .012) if s > 0 else outline(.118, .420, .012, .020, .012, .030)
        panel(o, .008, (s * .268, .004, 1.420), BONE, nn, bevel=.0025, holes=vents(0, -.135, 3, .010, .048, .012, .026))
        dark((.080, .056), (s * .2648, .004, 1.285), nn)
        studs([(-.042, .185), (.042, .185), (-.042, -.185), (.042, -.185)], (s * .272, .004, 1.420), nn, r=.0050)
    for x in (-.150, .150):                                              # rails above that it hangs by
        hull([(.070, .034, .008, 0), (.064, .028, .007, .006)], FRAME, at=(x, .050, 1.7445), bevel=.0015)
    for x in (-.2565, .2565):
        kit.box((.007, .005, .47), (x, frame - .0015, 1.400), "rubber", bevel=0)
    # Inside: the shelf, a narrow one above, a back with grooves.
    y = back - .014
    for z, y0, h in ((shelf, frame + .014, .009), (1.674, frame + .030, .007)):
        w = .500 if z < 1.5 else .420
        box((w, y - y0, h), (0, (y + y0) / 2, z - h / 2), BONE_IN, bevel=.0012)
        box((w, .006, h + .010), (0, y0, z - h / 2 + .002), GRAPHITE, bevel=.0015)
    for i in range(5):
        kit.box((.44, .008, .0008), (0, -.040 + i * .027, shelf + .0002), "rubber", bevel=0)
    panel(outline(.42, .38, .04, .06, .03, .03), .004, (0, y - .002, 1.452), BONE_IN, bevel=.0015)
    for x in (-.150, 0, .150):
        kit.box((.009, .001, .30), (x, y - .0043, 1.452), "slot", bevel=0)
    f = 1.1172                                                           # below the shelf: what nobody wanted
    _bottle(-.178, -.012, f, .0260, .090, turn=20)
    _bottle(-.112, .020, f, .0215, .074, cap=False, turn=-30)
    _bandage(-.018, -.010, f, .0290, .052)
    _carton((.146, .012, f), .118, .074, .066, -11)
    for z in (1.215, 1.625):
        block_hinge((hx, hy, z), "door", w=.022, h=.026, reach=.014)

    part("door", g(*k["hinge"]))
    x0, x1, px, pz = -.2535, .2585, .200, 1.400
    leaf((x0, x1, z0, z1), (.046, .086, .046, .046), fr, .0170, inner=BONE_IN, hollow=.0055, holes=[(px, pz, .056, .152, .0110)])
    # The big plate with its notch for the pull, and a low one with slots under it.
    a, b, c, d = x0 + .006, x1 - .006, 1.208, z1 - .006
    n0, n1, m = pz - .102, pz + .102, .146
    big = [(a + .012, c), (b - .012, c), (b, c + .012), (b, n0 - .042), (b - .042, n0), (m + .016, n0), (m, n0 + .016), (m, n1 - .016), (m + .016, n1), (b - .042, n1), (b, n1 + .042), (b, d - .078), (b - .078, d), (a + .040, d), (a, d - .040), (a, c + .012)]
    mx, mz = (a + b) / 2, (c + d) / 2
    panel([(u - mx, v - mz) for u, v in big], t, (mx, face + t / 2, mz), BONE, bevel=.004)
    low = outline(b - a, .084, .012, .012, .040, .040)
    lz = z0 + .006 + .042
    panel(low, t, (mx, face + t / 2, lz), BONE, bevel=.0035, holes=vents(.115, .002, 5, .012, .046, .014, .030))
    dark((.170, .056), (mx + .115, fr - .0008, lz + .002))
    studs([(a + .022, 1.232), (b - .022, 1.232), (a + .024, 1.500), (a + .042, d - .024), (b - .078, d - .024)], (0, face, 0), r=.0058)
    studs([(-.200, .014), (.226, .014)], (mx, face, lz), r=.0052)
    # The cross stands on a dark ground let into the plate.
    cx, cz, q, e = -.060, 1.482, .100, .036
    cross = [(e, -q), (e, -e), (q, -e), (q, e), (e, e), (e, q), (-e, q), (-e, e), (-q, e), (-q, -e), (-e, -e), (-e, -q)]
    panel(cross, .006, (cx, face - .002, cz), GREEN, bevel=.0018)
    hull([(.050, .022, .006, 0), (.044, .016, .005, .006)], FRAME, at=(.196, face, 1.650), bevel=.0012, face="-y")      # a lamp, long dead
    kit.box((.030, .002, .007), (.196, face - .0062, 1.650), "glassy", bevel=0)
    eye = _pull_bar(px, pz, fr)
    # Its inside: what to do, in pictures, and a pocket with a booklet.
    y = fr + .0115
    c_, up = V(-.010, y, 1.555), V(.012, 0, 1)
    decal(BONE_IN, marks.band(), c_, (0, 1, 0), up, (.210, .272), "#4C493F", .1)
    decal(BONE_IN, first_help(), c_, (0, 1, 0), up, (.192, .250), "#A09A86", .25)
    box((.110, .008, .125), (-.045, y + .0085, 1.330), "label", rot=(2, -4, 0), bevel=.001)
    panel(outline(.250, .110, .030, .030, .012, .012), .004, (-.010, y + .0165, 1.285), GRAPHITE, "+y", bevel=.0015, holes=[slot(0, .004, .13, .022)])
    for u, w, z, h in ((-.133, .006, 1.285, .100), (.113, .006, 1.285, .100), (-.010, .240, 1.232, .006)):
        box((w, .018, h), (u, y + .008, z), GRAPHITE, bevel=.001)
    # The years.
    decal(BONE, smudge(5), (.150, face, 1.34), N, UP, (.20, .30), GRIME, .35)
    decal(BONE, streaks(9, 40), (-.03, face, 1.60), N, UP, (.42, .26), GRIME, .1)
    decal(BONE, streaks(4, 26), (cx, face, 1.330), N, UP, (.21, .19), GRIME, .1)
    decal(BONE, scratches(6, 14, -.6), (.020, face, 1.330), N, UP, (.30, .24), "#4A4B49", .1)
    decal(BONE, scuffs(9, 16), (0, face, 1.245), N, UP, (.44, .12), GRIME, .3)
    decal(BONE, register(23), (-.165, face, 1.262), N, UP, (.105, .033), "#1C1D1C", .5)
    decal(BONE, chevrons(3), (.105, face, 1.400), N, UP, (.060, .022), "#1F3A2C", .45)
    for s in (-1, 1):
        decal(BONE, streaks(30 + s, 30), (s * .272, .004, 1.52), (s, 0, 0), UP, (.11, .22), GRIME, .1)
    seal(eye + V(0, -.002, .001), "door", turn=5)


