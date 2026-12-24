# ------------------------------------------------------------------------------------------------ the sealed case
def flat(points, z0, z1, material):
    """An outline (x, y) seen from above, between two heights."""
    return kit.prism(points, z1 - z0, material, axis="z", at=(z0 + z1) / 2, bevel=0)


def _corners(rings, core, material=BUMPER):
    """Four thick corners: a ring round the case, of which only the corners are left."""
    ob = hull(rings, material, bevel=0)
    cut(ob, hull(core, material, bevel=0), box((.900, 2, 2), (0, 0, .3), material, bevel=0), box((2, .430, 2), (0, 0, .3), material, bevel=0), bevel=0)
    finish(ob, .005, seg=1)


def _bed():
    """The foam: light on top, dark at the bottom of each cut-out, so that one sees what the case was made for."""
    z = KINDS["sealed_case"]["opening"]["inside"][1] - KINDS["sealed_case"]["opening"]["inside half"][1]    # what is found lies on it
    hull([(1.088, .608, .087, .020), (1.088, .608, .087, .394), (1.078, .598, .083, .399), (1.014, .574, .064, .399), (1.004, .564, .060, .391), (1.004, .564, .060, .026)], "foam_wall", bevel=.0020)
    flat(octagon(1.008, .568, .061), .024, .040, "foam_low")
    gun = [(-.455, .030), (-.455, .140), (-.300, .158), (-.250, .190), (.020, .190), (.060, .155), (.270, .155), (.270, .128), (.410, .128), (.410, .092), (.270, .092), (.270, .062), (.070, .052),
           (.045, -.045), (-.020, -.045), (-.020, .040), (-.120, .035), (-.165, -.065), (-.228, -.065), (-.200, .040), (-.330, .055), (-.380, .030)]
    bed = flat(octagon(1.008, .568, .061), .030, z, "case_foam")
    deep = [gun, slot(-.360, -.150, .170, .080), slot(.100, -.215, .230, .055), slot(.405, -.110, .100, .250), circle(-.170, -.180, .037, 28), circle(-.070, -.180, .037, 28)]
    mags = [slot(.105 + i * .062, -.070, .038, .115, .014) for i in range(4)]
    cut(bed, *[flat(q, -.1, .3, "case_foam") for q in deep + mags], bevel=0)
    finish(bed, .0028, seg=1)
    for q in mags:
        flat(q, .034, z - .034, "foam_low")
    for x in (-.375, -.125, .125, .375):                                 # the wall behind is lined in blocks
        hull([(.238, .255, .014, 0), (.238, .255, .014, .003), (.226, .243, .012, .007)], "foam_wall", at=(x, .288, .255), bevel=0, face="-y")
    decal("case_foam", rubbed(41, 900, 500, 10, .25, .4), (.05, -.02, z), (0, 0, 1), (0, 1, 0), (.90, .50), "#3C4041", .25)


def _lamp_bezel(z):
    plate(.050, .021, .008, (0, -.353, z), "gunsteel", corner=.006, holes=[(0, 0, .0156, .0064)], bevel=.0012)
    box((.017, .002, .008), (0, -.3512, z), "slot", bevel=0)


def _latch_seat(x):
    """The box's half of a latch: a block with a channel, so that nothing can knock the lever open."""
    hull([(.136, .124, .016, 0), (.130, .118, .015, .0290)], SHELL, at=(x, -.3200, .3440), bevel=.002, face="-y")
    for s in (-1, 1):
        prism([(-.315, .284), (-.348, .284), (-.3720, .304), (-.3720, .3980), (-.3640, .4085), (-.315, .4085)], .0190, CASE_OLD, at=x + s * .0560, bevel=.0035)
        disc((x + s * .0665, -.36, .400), (1, 0, 0), .0085, .004, "worn_steel", seg=16, bevel=.001)
    rod((x - .046, -.36, .400), (x + .046, -.36, .400), .0040, "worn_steel", seg=12)


def _latch_lever(x):
    """The lever: thick plate with a window, its end bent out for the fingers."""
    ob = prism([(-.3580, .4045), (-.3670, .4045), (-.3705, .4005), (-.3705, .3230), (-.3830, .3060), (-.3830, .2980), (-.3765, .2980), (-.3620, .3160), (-.3580, .3230)], .0840, "gunsteel", at=x, bevel=0)
    cut(ob, box((.050, .030, .016), (x, -.366, .3400), "gunsteel", bevel=0), bevel=.0018)
    hull([(.062, .036, .008, 0), (.056, .030, .007, .0035)], CASE, at=(x, -.3703, .3760), bevel=.0008, face="-y")
    bolts([(-.020, 0), (.020, 0)], (x, -.3738, .3760), r=.0038, material="worn_steel")


def _keeper(x):
    """The lid's half: cheeks, the plate that the lever pulls down, and a lip to lift the lid by."""
    for s in (-1, 1):
        prism([(-.315, .4310), (-.3640, .4310), (-.3720, .4400), (-.3720, .4720), (-.3420, .5120), (-.315, .5120)], .0190, CASE_OLD, at=x + s * .0560, bevel=.0035)
    box((.0880, .0060, .0800), (x, -.3535, .4310), "gunsteel", bevel=.0012)
    prism([(-.320, .5000), (-.336, .5000), (-.3520, .4760), (-.3520, .4400), (-.320, .4400)], .0920, SHELL, at=x, bevel=.001)
    prism([(-.3500, .4760), (-.3720, .4670), (-.3860, .4500), (-.3860, .4390), (-.3790, .4390), (-.3760, .4460), (-.3500, .4560)], .0860, "gunsteel", at=x, bevel=.0018)
    for i in (-1, 0, 1):                                                 # so that a wet glove holds
        box((.0040, .0100, .0080), (x + i * .022, -.3835, .4450), "rubber", bevel=.001)


def _case_body():
    hull([(1.040, .580, .070, .012), (1.100, .640, .078, .044), (1.100, .640, .078, .360), (1.170, .700, .096, .384), (1.170, .700, .096, .412),
          (1.100, .620, .086, .412), (1.090, .610, .086, .402), (1.090, .610, .086, .018)], SHELL, bevel=.0035)
    ob = hull([(1.1770, .7070, .098, .4115), (1.1770, .7070, .098, .4245)], "rubber", bevel=0)
    cut(ob, hull([(1.110, .630, .088, .30), (1.110, .630, .088, .50)], "rubber", bevel=0), bevel=.0020)
    _corners([(1.130, .670, .088, 0), (1.180, .712, .100, .016), (1.180, .712, .100, .128), (1.150, .690, .092, .144)], [(1.030, .570, .068, .018), (1.092, .632, .076, .048), (1.092, .632, .076, .400)])
    face, h = -.320, .250
    # The front: a big calm plate in the middle, lower ones below the latches.
    panel(outline(.440, h, .022, .072, .022, .048), .016, (0, face - .008, .2150), CASE, bevel=.0045, holes=[slot(-.150 + i * .030, -.082, .012, .050, .018) for i in range(4)])
    box((.135, .003, .070), (-.105, face - .0015, .1330), "slot", bevel=0)
    bolts([(-.200, .105), (.130, .105), (.200, -.105), (-.182, -.030)], (0, face - .016, .2150))
    for s in (-1, 1):
        o = outline(.225, .165, *((.018, .050, .018, .018) if s < 0 else (.050, .018, .018, .018)))
        panel(o, .016, (s * .3500, face - .008, .1840), CASE if s < 0 else CASE_OLD, bevel=.0045)
        bolts([(-s * .092, .032), (s * .092, .062), (-s * .092, -.064)], (s * .3500, face - .016, .1840))
    for x in (-.250, .250):                                              # behind, plainer
        panel(outline(.470, h, .03, .03, .03, .03), .016, (x, .328, .2150), CASE, "+y", bevel=.0045)
        bolts([(-.205, .09), (.205, .09), (-.205, -.09), (.205, -.09)], (x, .336, .2150), "+y")
    for n, s in (("+x", 1), ("-x", -1)):
        panel(outline(.420, h, .055, .055, .022, .022), .018, (s * .559, 0, .2150), CASE, n, bevel=.0045, holes=[slot(0, .045, .185, .094)])
        pull((s * .566, 0, .260), .160, .068, .014, normal=n)
        bolts([(-.185, .040), (.185, .040), (-.185, -.100), (.185, -.100)], (s * .568, 0, .2150), n)
        decal(CASE, rubbed(15 + s, 600, 300, 16, .3), (s * .568, 0, .16), (s, 0, 0), (0, 0, 1), (.38, .14), "#4A4E4E", .3)
        decal(CASE, chevrons(3), (s * .568, .110, .150), (s, 0, 0), (0, 0, 1), (.110, .036), "#07090A", .5)
    _bed()
    _lamp_bezel(.398)
    for s in (-1, 1):
        _latch_seat(s * .36)
    # The valve that lets the pressure out before the case is opened.
    x, z = .150, .150
    lathe([(.0260, 0), (.0260, .0040), (.0230, .0065), (.0170, .0065), (.0170, .0160), (.0150, .0180), (0, .0180)], (x, face - .0155, z), (0, -1, 0), BUMPER, seg=24, angle=35)
    box((.028, .006, .0060), (x, face - .0345, z), "worn_steel", bevel=.0012)
    drip((x, face - .016, z - .024), (0, -1, 0), .006, "paint")
    for x in (-.36, 0, .36):                                             # hinges on the line the lid turns on
        box((.110, .006, .026), (x, .3525, .3980), "gunsteel", bevel=.001)
        for q in (-.037, .037):
            rod((x + q - .017, .340, .420), (x + q + .017, .340, .420), .0165, "gunsteel", seg=20)
    decal(CASE, register(12), (-.115, face - .016, .270), (0, -1, 0), (0, 0, 1), (.135, .042), "#07090A", .45)
    decal(CASE, marks.arrows(), (.145, face - .016, .238), (0, -1, 0), (0, 0, 1), (.070, .070), "#07090A", .45)
    decal(CASE, rubbed(8, 1100, 200, 14, .22), (0, face - .016, .215), (0, -1, 0), (0, 0, 1), (.80, .14), "#4A4E4E", .25)
    decal(SHELL, rubbed(12, 1100, 60, 14, .16), (0, -.350, .398), (0, -1, 0), (0, 0, 1), (1.05, .026), "#3A3D3F", .35)


def _case_lid():
    hull([(1.080, .600, .086, .4680), (1.090, .610, .086, .4260), (1.170, .700, .096, .4260), (1.170, .700, .096, .4520), (1.100, .640, .078, .4760), (1.100, .640, .078, .5580), (1.030, .570, .068, .5960)], SHELL, bevel=.0035)
    _corners([(1.150, .690, .092, .4880), (1.180, .712, .100, .5020), (1.180, .712, .100, .5900), (1.110, .642, .088, .6200)], [(1.092, .632, .076, .400), (1.092, .632, .076, .5560), (1.022, .562, .066, .5920)])
    for s in (-1, 1):
        o = outline(.430, .470, *((.030, .095, .030, .060) if s < 0 else (.095, .030, .060, .030)))
        panel(o, .016, (s * .2500, 0, .6030), CASE, "+z", bevel=.0045)
        bolts([(-s * .180, .195), (s * .150, .205), (s * .185, -.200), (-s * .150, -.200)], (s * .2500, 0, .6110), "+z")
        hull([(.160, .056, .010, 0), (.150, .048, .009, .008)], CASE_OLD, at=(s * .195, -.3195, .5180), bevel=.0015, face="-y")
    for i in range(7):                                                   # a ribbed spine between the plates
        box((.034, .034, .010), (0, -.180 + i * .060, .5990), SHELL, bevel=.0030)
    hull([(.150, .056, .010, 0), (.140, .048, .009, .008)], CASE, at=(0, -.3195, .5180), bevel=.0015, face="-y")
    decal(CASE, chevrons(3), (0, -.3275, .5180), (0, -1, 0), (0, 0, 1), (.085, .026), "#07090A", .5)
    for s in (-1, 1):
        _keeper(s * .36)
        decal(CASE, rubbed(3 + s, 700, 700, 16, .30, .25), (s * .25, 0, .611), (0, 0, 1), (0, 1, 0), (.40, .44), "#4A4E4E", .3)
    decal(CASE, register(5), (.330, -.150, .611), (0, 0, 1), (0, 1, 0), (.130, .042), "#07090A", .45)
    decal(CASE, marks.glass(), (-.370, -.140, .611), (0, 0, 1), (0, 1, 0), (.080, .080), "#07090A", .45)
    flat(octagon(1.082, .602, .087), .4480, .4720, "foam_low")           # inside: a dark ground with five cushions on it
    for i in range(5):
        hull([(.190, .555, .034, .4560), (.190, .555, .034, .4350), (.172, .537, .030, .4290)], "foam_wall", at=((i - 2) * .207, 0, 0), bevel=.003)
    for x in (-.36, 0, .36):
        box((.110, .006, .026), (x, .3525, .4460), "gunsteel", bevel=.001)
        rod((x - .0190, .340, .420), (x + .0190, .340, .420), .0165, "gunsteel", seg=20)


def sealed_case():
    """1.20 x 0.62 x 0.72. The company's transit case: a black shell with grey plates, thick corners, two heavy latches, a bed of cut foam."""
    k = KINDS["sealed_case"]["opening"]["parts"]
    part("body")
    _case_body()
    zz = .398
    part("lamp", (0, -.352, zz))
    prism([(math.copysign(abs(math.cos(a)) ** .6, math.cos(a)) * .0074, zz + math.copysign(abs(math.sin(a)) ** .7, math.sin(a)) * .0029) for a in [math.pi * 2 * i / 24 for i in range(24)]], .0032, "lamp", axis="y", at=-.3543, bevel=.0008)
    part("lid", g(*k[0]["hinge"]))
    _case_lid()
    for node, x in (("latch_L", -.36), ("latch_R", .36)):
        part(node, (x, -.36, .40))
        _latch_lever(x)
    torus((.36, -.3830, .2990), (1, 0, 0), .0075, .0022, "worn_steel", seg=16, rseg=8)
    seal((.36, -.3850, .2950), "latch_R", turn=-5)


