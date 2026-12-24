# ------------------------------------------------------------------------------------------------ stores box
COL = .36                                                                # the two dark columns the latches sit in run up the front and over the lid


def stores_box():
    """1.30 x 0.66 x 0.74. An army's equipment chest: a dark tub, olive plates on it, two toggle latches, a lid held up by two bars."""
    hy, hz = .32, .62
    part("body")
    hull([(1.17, .53, .050, .052), (1.21, .57, .055, .088), (1.21, .57, .055, .572), (1.245, .605, .060, .586), (1.245, .605, .060, .612),
          (1.155, .535, .045, .612), (1.145, .526, .040, .590), (1.140, .525, .040, .346), (1.140, .525, .040, .340)], GRAPHITE, seg=1)
    hull([(1.190, .562, .050, .611), (1.190, .562, .050, .6185), (1.172, .546, .046, .6185), (1.172, .546, .046, .611)], "rubber", bevel=0)
    for s in (-1, 1):                                                    # two runners across, room for a fork or a hand between them
        hull([(.125, .54, .016, 0), (.145, .57, .020, .014), (.145, .57, .020, .060)], "rubber", at=(s * COL, 0, 0), bevel=.003, seg=1)
    _bed()
    y = -.285
    face = (0, y - .018, .325)
    # In front: one long plate between the latches and a short one at each side.
    slab([(u, v) for u, v in ((-.290, -.215), (.200, -.215), (.250, -.165), (.290, -.165), (.290, .170), (.235, .225), (-.262, .225), (-.290, .197))], .018, (0, y, .325), OLIVE,
         holes=[slot(.075 + i * .032, -.150, .012, .062, .018) for i in range(4)])
    box((.17, .003, .09), (.123, y - .001, .175), "slot", bevel=0)
    for v in (-.030, .100):
        step(.0 if v > 0 else -.020, v, .470 if v > 0 else .430, .090, .009, face, OLIVE, c=.024, ramp=.010)
    studs([(-.265, .150), (.262, .140), (-.265, -.190), (.180, -.192), (.264, -.140)], face, r=.0075)
    for s in (-1, 1):
        o = [(-.062, -.225), (.030, -.225), (.062, -.193), (.062, .170), (.007, .225), (-.062, .225)]
        slab(o if s > 0 else [(-u, v) for u, v in o][::-1], .018, (s * .487, y, .325), OLIVE)
        studs([(s * .040, .150), (-s * .040, .200), (-s * .040, -.200), (s * .040, -.150)], (s * .487, y - .018, .325), r=.0075)
        slab(outline(.104, .330, .020, .020, .020, .020), .008, (s * COL, y, .275), FRAME, bevel=.0025)      # the column below the latch, ribbed
        for i in range(5):
            step(0, -.085 + i * .044, .070, .020, .007, (s * COL, y - .008, .250), FRAME, c=.005, ramp=.004, bevel=0)
        _keep(s * COL, y)
    # The back is plain: it stands against walls.
    slab(outline(1.08, .43, .05, .05, .03, .03), .016, (0, .285, .325), OLIVE, "+y")
    for s, n in ((1, "+x"), (-1, "-x")):                                 # the ends: a plate with a recessed pull in it
        at = (s * .605, 0, .325)
        slab(outline(.430, .450, *((.085, .030, .030, .055) if s > 0 else (.030, .085, .055, .030))), .018, at, OLIVE if s > 0 else OLIVE2, n, holes=[slot(0, .085, .182, .090)])
        pull((s * .625, 0, .410), .158, .066, .032, normal=n)
        out = (s * .623, 0, .325)
        step(0, -.095, .300, .110, .009, out, OLIVE if s > 0 else OLIVE2, n, c=.024, ramp=.010)
        studs([(s * .185, .100), (-s * .185, .170), (s * .185, -.170), (-s * .185, -.190)], out, n, r=.0075)
    # Shoes of cast metal on the four lower corners, and the pillars above them.
    for sx in (-1, 1):
        for sy in (-1, 1):
            turn = Matrix.Rotation(math.radians({(1, -1): 45, (1, 1): 135, (-1, 1): 225, (-1, -1): 315}[sx, sy]), 4, "Z")
            shoe = kit.prism([(-.062, .030), (-.062, .012), (-.040, -.010), (.040, -.010), (.062, .012), (.062, .030)], .110, FRAME, axis="z", bevel=0)
            post = kit.prism([(-.036, .010), (-.036, -.004), (-.028, -.010), (.028, -.010), (.036, -.004), (.036, .010)], .395, FRAME, axis="z", at=.055 + .200, bevel=0)
            for ob in (shoe, post):
                ob.data.transform(Matrix.Translation((sx * .5775, sy * .2575, .118)) @ turn)
                finish(ob, .0030, seg=1)
            n = V(sx, sy, 0).normalized()
            for z in (.118, .540):
                stud(V(sx * .5775, sy * .2575, z) + n * .0100, n, .0075)
    # Three short hinges behind, their pin where the game turns the lid.
    for x in (-.42, 0, .42):
        for i in range(5):
            part("lid" if i % 2 else "body", (0, hy, hz))
            a = x - .080 + i * .032
            rod((a + .0008, hy, hz), (a + .0312, hy, hz), .0095, "cast", seg=10)
            if i % 2:
                block((.030, .012, .034), (a + .016, hy - .004, hz + .018), "cast", bevel=0)
            else:
                block((.030, .014, .040), (a + .016, hy - .010, hz - .022), "cast", bevel=0)
    part("body")
    decal(OLIVE, spanner(), (-.205, y - .018, .180), (0, -1, 0), (0, 0, 1), (.080, .080), KHAKI, .55)
    decal(OLIVE, marks.arrows(), (.493, y - .018, .180), (0, -1, 0), (0, 0, 1), (.062, .062), KHAKI, .55)
    decal(OLIVE, marks.band(), (-.487, y - .018, .390), (0, -1, 0), (0, 0, 1), (.13, .022), KHAKI, .6)
    decal(OLIVE, marks.band(), (-.487, y - .018, .350), (0, -1, 0), (0, 0, 1), (.13, .022), KHAKI, .6)
    _stores_lid(hy, hz)
    for s in (-1, 1):
        _stay(s, hy, hz)
    _stores_wear()


def _bed():
    """The floor found things lie on: three ribbed mats in the tub, and stiffening fields in its walls."""
    for x in (-.372, 0, .372):
        slab(outline(.360, .500, .03, .03, .03, .03), .016, (x, 0, .3405), "mat", "+z", bevel=.004)
        for i in range(8):
            block((.310, .022, .0035), (x, -.205 + i * .0586, .3575), "mat", bevel=.0012)
    for x in (-.372, 0, .372):
        for n, s in (("+y", -1), ("-y", 1)):
            step(0, 0, .300, .150, .008, (x, s * .2625, .475), GRAPHITE, n, c=.024, ramp=.008)
    for n, s in (("+x", -1), ("-x", 1)):
        step(-.02 * s, 0, .260, .150, .008, (s * .570, -.04, .455), GRAPHITE, n, c=.024, ramp=.008)


def _keep(x, y):
    """What a latch holds on to: a block with an undercut, on the body."""
    bar([(y + .002, .478), (y - .014, .478), (y - .020, .486), (y - .020, .497), (y - .034, .502), (y - .034, .520), (y - .026, .528), (y + .002, .528)], .064, "cast", axis="x", at=x, bevel=.0018)
    for s in (-1, 1):
        stud((x + s * .043, y - .0002, .503), (0, -1, 0), .0058)


def _stay(s, hy, hz):
    """A quadrant stay at each end. The flat bar is a piece of a circle round the hinge and hangs on the lid, so it slides through its
    clamp on the rim however far the lid is up; the pin at its end stops it and the thumbscrew holds it."""
    R0, x, half = .250, s * .549, .0110
    at = lambda up, r=R0: (hy - r * math.cos(math.radians(up)), hz + r * math.sin(math.radians(up)))  # noqa: E731
    first, final = 17.0, -76.6
    ways = [first + (final - first) * i / 14 for i in range(15)]
    part("lid")
    prism([at(a, R0 + half) for a in ways] + [at(a, R0 - half) for a in ways[::-1]], .0050, "worn", axis="x", at=x, bevel=0)
    y, z = at(first)
    bar([(y - .034, .707), (y + .036, .707), (y + .036, .700), (y + .016, .698), (y + .013, z - .016), (y - .010, z - .016), (y - .016, .698), (y - .034, .700)], .012, "cast", axis="x", at=x - s * .0085, bevel=.0012)
    y, z = at(-75.4)
    rod((x - s * .0115, y, z), (x + s * .0045, y, z), .0048, "worn", seg=10)
    part("body")
    y, z = at(6.0)
    # The clamp: a cheek on either side of the bar on a foot from the rim, and the thumbscrew that draws them together.
    for q, thick, low in ((s * .0072, .004, .575), (-s * .0060, .004, z - .0115)):
        prism([(y - .024, low), (y + .024, low), (y + .024, z + .010), (y + .015, z + .019), (y - .015, z + .019), (y - .024, z + .010)], thick, "cast", axis="x", at=x + q, bevel=.0010)
    block((.016, .048, .030), (x + s * .0165, y, .595), "cast", bevel=.002)
    for q in (-1, 1):
        rod((x - s * .007, y + q * .0170, z), (x + s * .008, y + q * .0170, z), .0032, "worn", seg=8)
    lathe([(.0085, 0), (.0085, .004), (.006, .006), (.006, .013), (0, .013)], (x - s * .0080, y, z), (-s, 0, 0), "worn", seg=10)
    finish(kit.box((.006, .034, .012), (x - s * .0220, y, z), "worn", rot=(24, 0, 0), bevel=0), .003, seg=1)


def _stores_lid(hy, hz):
    part("lid", (0, hy, hz))
    hull([(1.115, .495, .038, .707), (1.150, .528, .044, .628), (1.160, .536, .046, .6200), (1.262, .622, .064, .6200), (1.276, .636, .068, .631), (1.276, .636, .068, .664),
          (1.200, .560, .055, .714), (1.190, .550, .054, .714)], GRAPHITE, seg=1)
    for x, w, cuts in ((-.487, .124, (.045, .016, .016, .045)), (0, .580, (.020, .055, .020, .055)), (.487, .124, (.016, .045, .045, .016))):
        slab(outline(w, .500, *cuts), .015, (x, 0, .7135), OLIVE2 if x < 0 else OLIVE, "+z")
        q = w / 2 - .024
        studs([(-q if x >= 0 else q, .225 if x else -.205), (q if x >= 0 else -q, -.225 if x else .205), (0 if x else -q, -.226 if x else .226), (0 if x else q, .226 if x else -.226)], (x, 0, .7285), "+z", r=.0070)
    for v in (-.095, .095):
        step(0, v, .470, .120, .0085, (0, 0, .7285), OLIVE, "+z", c=.028, ramp=.010)
    for s in (-1, 1):                                                    # the columns go on over the lid as ribbed treads
        for i in range(7):
            block((.076, .034, .010), (s * COL, -.216 + i * .072, .717), GRAPHITE, bevel=.003)
    # Inside: soft fields that press on what is in the box.
    for x in (-.340, .0, .340):
        step(x, 0, .300, .400, .007, (0, 0, .707), "foam", "-z", c=.035, ramp=.006)
    for s in (-1, 1):
        _toggle(s * COL, -.318)
    # The grip the lid is lifted by: two chamfered arms and a flat bar with a sleeve.
    f = -.318
    for s in (-1, 1):
        slab(outline(.044, .032, .007, .007, .007, .007), .005, (s * .104, f, .6475), FRAME, bevel=.0015)
        bar([(f, .660), (f - .010, .660), (f - .050, .622), (f - .050, .596), (f - .036, .596), (f - .036, .616), (f - .004, .640), (f, .640)], .020, FRAME, axis="x", at=s * .104, bevel=.0025)
    ob = kit.box((.196, .018, .030), (0, f - .043, .609), "grip", bevel=0)
    finish(finish(ob, .0055, seg=1), .0012, seg=1)
    for i in range(7):
        block((.010, .0205, .020), (-.069 + i * .023, f - .043, .609), "grip", bevel=.0012)
    seal((COL, f - .034, .488), "lid", turn=7)


def _toggle(x, f):
    """A compact over-centre latch: its foot on the lid, a flat lever with a lip for the fingers, side arms that go to the keeper."""
    slab(outline(.084, .040, .008, .008, .008, .008), .006, (x, f, .6475), FRAME, bevel=.0015)
    rod((x - .038, f - .012, .652), (x + .038, f - .012, .652), .0075, "cast", seg=10)
    for s in (-1, 1):
        bar([(f - .004, .660), (f - .018, .660), (f - .020, .640), (f - .016, .545), (f - .008, .545), (f - .010, .632), (f - .004, .640)], .006, "cast", axis="x", at=x + s * .0385, bevel=.001)
    y = f - .012
    bar([(y, .640), (y - .010, .640), (y - .013, .630), (y - .013, .532), (y - .026, .512), (y - .024, .506), (y - .014, .506), (y - .003, .526), (y, .532)], .060, "bar", axis="x", at=x, bevel=.0020)
    slab(outline(.034, .060, .007, .007, .007, .007), .003, (x, y - .0125, .588), "grip", bevel=.0010)
    eye = kit.prism([(x - .012, .512), (x - .012, .496), (x - .006, .488), (x + .006, .488), (x + .012, .496), (x + .012, .512)], .005, "bar", axis="y", at=y - .019, bevel=0)
    cut(eye, kit.rod((x, y - .05, .4975), (x, y + .02, .4975), .0045, "steel", seg=10), bevel=0)


def _stores_wear():
    """Set down hard, dragged and stood on: scraped feet and corners, dirty runs below bolts, slots and the lip."""
    z = -.36
    r = Rust((0, -.300, .36), (0, -1, 0), 1.32, .74, 11, px=1300)
    r.line((-.55, z + .108), (.55, z + .108), .016, 1.0, even=.0)
    r.line((-.60, z + .070), (.60, z + .070), .020, .9, even=.1)
    for s in (-1, 1):
        r.spot(s * .585, z + .09, .060, 1.0)
        r.line((s * .425, z + .545), (s * .55, z + .545), .012, .9, even=.0)
        r.spot(s * COL, z + .455, .030, .8)
    r.line((.055, z + .142), (.190, z + .142), .012, .9, even=.3)
    r.line((-.28, z + .547), (.22, z + .547), .010, .85, even=.0)
    r.scrape((-.26, z + .345), (.06, z + .385), .0035, .70)
    r.scrape((.03, z + .485), (.26, z + .455), .0025, .55, 2)
    r.scrape((.44, z + .235), (.54, z + .265), .0035, .75)
    r.lay((OLIVE, FRAME), ran="#14130F", fresh="#4A4C4B", run=.16, stain=.60)
    r = Rust((.620, 0, .36), (1, 0, 0), .70, .74, 15, px=1300)
    r.line((-.18, z + .108), (.18, z + .108), .016, 1.0, even=.0)
    r.line((-.08, z + .366), (.08, z + .366), .012, .9, even=.4)         # below the pull
    r.scrape((-.17, z + .470), (.06, z + .500), .003, .6, 2)
    r.scrape((-.02, z + .215), (.19, z + .250), .0035, .7)
    r.lay((OLIVE, FRAME), ran="#14130F", fresh="#4A4C4B", run=.16, stain=.60)
    r = Rust((0, 0, .732), (0, 0, 1), 1.30, .68, 19, px=1300, up=(0, 1, 0))
    r.line((-.26, -.246), (.24, -.246), .012, 1.0, even=.0)
    r.line((-.55, -.244), (-.43, -.244), .012, .9, even=.0)
    r.line((.55, -.20), (.55, .20), .010, .9, even=.0)
    r.scrape((-.22, -.16), (-.02, .16), .004, .7)
    r.scrape((.05, -.19), (.23, -.05), .003, .62)
    r.lay((OLIVE, OLIVE2), ran="#14130F", fresh="#4A4C4B", run=.012, stain=.5)


