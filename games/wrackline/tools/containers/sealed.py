"""The company's sealed case and the vault block: what is worth the noise."""
import marks
from tech import *

CASE = armour("case_plate", "#292C2C", wear=.33, rust=.06, fade=.15, dirt=.42)
CASE_OLD = armour("case_plate_old", "#1D2020", wear=.42, rust=.08, fade=.15, dirt=.5)     # a plate that has been replaced
SHELL = plastic("case_shell", "#0D0F10", rough=.62, wear=.30, dirt=.45, fade=.15, under="#4A4D4F")
BUMPER = plastic("bumper", "#08090A", rough=.84, wear=.45, dirt=.55, fade=.12, under="#3C3F41")
SAFE = armour("vault", "#1A1E1C", wear=.30, fade=.15, dirt=.42)
SAFE_OLD = armour("vault_old", "#232423", wear=.42, rust=.28, fade=.15)     # a plate that came from another one
SAFE_BODY = armour("vault_body", "#0E1110", wear=.30, fade=.15, dirt=.5)
RING = plastic("dial_ring", "#0B0C0D", rough=.5, wear=.2, dirt=.15, fade=0)
LIB["gunsteel"] = dict(kind="bare", col="#4C4F4F", rough=.42, rust=.12, dirt=.5)
LIB["worn_steel"] = dict(kind="bare", col="#74777A", rough=.34, rust=.08, dirt=.4)
LIB["mat"] = dict(kind="soft", col="#34383A", rough=.95, grain=.003, bump=.4, dirt=.3)
LIB["case_foam"] = dict(kind="soft", col="#64686A", rough=.97, grain=.003, bump=.6, dirt=.16)
LIB["foam_wall"] = dict(kind="soft", col="#2B2E30", rough=.97, grain=.003, bump=.5, dirt=.25)
LIB["foam_low"] = dict(kind="soft", col="#15171A", rough=.97, grain=.003, bump=.4, dirt=.1)


# ------------------------------------------------------------------------------------------------ marks of use
def rubbed(seed, w, h, n, long, slope=.03):
    """Long scrapes that run side by side: something heavy was pushed past."""
    r, im = random.Random(seed), Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, y, q = r.uniform(0, w), r.gauss(h / 2, h / 6), r.uniform(.2, 1) * long * w
        for i in range(r.randint(1, 5)):
            o, s = i * r.uniform(2, 6), r.uniform(-slope, slope)
            d.line([(x + r.uniform(0, 30), y + o), (x + q * r.uniform(.6, 1), y + o + q * s)], fill=r.randint(50, 210), width=r.choice((1, 1, 2, 3)))
    return im


def swept(a0, a1, q0, seed=8):
    """What knuckles have rubbed off where a lever goes round."""
    r, im = random.Random(seed), Image.new("L", (640, 640), 0)
    d = ImageDraw.Draw(im)
    for _ in range(34):
        q, a = r.gauss(q0, 22), r.uniform(a0, a1)
        d.arc([320 - q, 320 - q, 320 + q, 320 + q], a, a + r.uniform(8, 38), fill=r.randint(60, 210), width=r.choice((1, 1, 2, 3)))
    return im


def circle(u, v, r, n=48): return [(u + r * math.cos(2 * math.pi * i / n), v + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


# ------------------------------------------------------------------------------------------------ the vault block
BOLTS, HINGES, MID = (.185, .415, .645), (.190, .640), .415


def _barrel(z0, z1, material="gunsteel"):
    """One knuckle of a hinge, round the line the door turns on."""
    lathe([(0, 0), (.0185, 0), (.0210, .0025), (.0210, z1 - z0 - .0025), (.0185, z1 - z0), (0, z1 - z0)], (-.27, -.30, z0), (0, 0, 1), material, seg=28, angle=40)


def _vault_body():
    ob = hull([(.500, .650, .060, 0), (.555, .710, .075, .024), (.555, .710, .075, .466), (.615, .765, .085, .490), (.615, .765, .085, .553), (.595, .745, .078, .568),
               (.500, .686, .050, .568), (.490, .676, .046, .520), (.440, .630, .028, .520), (.434, .624, .024, .050)], SAFE_BODY, at=(0, .298, MID), bevel=0, face="-y")
    cut(ob, *[box((.050, .030, .034), (.260, -.250, z), SAFE_BODY, bevel=0) for z in BOLTS], bevel=.0035)
    shell((-.2145, -.2180, MID - .3095), (.2145, .2460, MID + .3095), .004, LINER, open="-y", bevel=.0015)
    for z in BOLTS:                                                      # worn plates that the bolts go into
        ob = plate(.046, .056, .003, (.2475, -.250, z), "worn_steel", normal="-x", corner=.006, bevel=0)
        cut(ob, box((.02, .030, .034), (.2475, -.250, z), "worn_steel", bevel=0), bevel=.0006)
    # The room: a mat in a tray on two rails, a gap below, ribs on the walls.
    hull([(.414, .426, .012, .134), (.420, .432, .014, .138), (.420, .432, .014, .1585), (.408, .420, .010, .1585), (.408, .420, .010, .1525)], GRAPHITE, at=(0, .022, 0), bevel=.0015)
    box((.406, .418, .010), (0, .022, .155), "mat", bevel=.0015)
    for s in (-1, 1):
        box((.012, .40, .016), (s * .204, .022, .126), "gunsteel", bevel=.002)
        for z in (.300, .440, .580):
            box((.005, .39, .020), (s * .208, .020, z), LINER, bevel=.002)
    for u in (-.12, 0, .12):
        panel(outline(.085, .43, .012, .012, .012, .012), .004, (u, .240, .455), LINER, "-y", bevel=.0015)
    # Side plates behind the collar, a top plate, feet.
    for n, s in (("+x", 1), ("-x", -1)):
        o = outline(.405, .545, *((.030, .090, .030, .055) if s < 0 else (.090, .030, .055, .030)))
        holes = [slot(s * .020 + i * .036, -.165, .013, .075, .024) for i in range(-2, 3)]
        panel(o, .018, (s * .2855, .062, MID), SAFE if s > 0 else SAFE_OLD, n, bevel=.0045, holes=holes)
        box((.003, .200, .090), (s * .2785, .062 + .020, MID - .165), "slot", bevel=0)
        bolts([(s * .175, .195), (-s * .175, .240), (s * .175, -.190), (-s * .150, -.240)], (s * .2945, .062, MID), n, stains="paint")
        tie((s * .2945, .062, MID + .185), n)
        decal(SAFE if s > 0 else SAFE_OLD, rubbed(15 + s, 600, 300, 20, .3), (s * .2945, .06, .40), (s, 0, 0), (0, 0, 1), (.38, .20), "#4A4E4B", .3)
        decal(SAFE if s > 0 else SAFE_OLD, chevrons(3), (s * .2945, .062, .455), (s, 0, 0), (0, 0, 1), (.150, .048), "#050606", .45)
    panel(outline(.420, .400, .030, .085, .030, .055), .016, (0, .062, .776), SAFE, "+z", bevel=.0045)
    bolts([(-.175, .165), (.150, .165), (.175, -.165), (-.155, -.165)], (0, .062, .784), "+z")
    decal(SAFE, rubbed(5, 600, 400, 12, .3, .3), (0, .06, .784), (0, 0, 1), (0, 1, 0), (.40, .38), "#4A4E4B", .3)
    for x in (-.205, .205):
        for y in (-.205, .220):
            hull([(.110, .080, .016, 0), (.122, .092, .018, .012), (.122, .092, .018, .062)], "rubber", at=(x, y, 0), bevel=.003)
    for z in HINGES:                                                     # brackets on the collar, a knuckle above and one below the door's
        for s in (-1, 1):
            a, b = sorted((z + s * .0245, z + s * .0660))
            _barrel(a, b)
            prism([(-.3040, -.262), (-.3040, -.291), (-.2910, -.304), (-.2520, -.304), (-.2505, -.262)], b - a, "gunsteel", axis="z", at=(a + b) / 2, bevel=.003)
        for s in (-1, 1):
            lathe([(.0140, 0), (.0140, .004), (.0115, .0065), (.0070, .0065), (.0060, .003), (0, .003)], (-.27, -.30, z + s * .066), (0, 0, s), "worn_steel", seg=20)
    for x, q in ((-.18, .006), (.06, .008), (.20, .005)):                # water stands on the sill
        drip((x, -.27, .060), (0, -1, 0), q, "paint")


def _vault_door():
    ob = hull([(.386, .560, .030, .1920), (.400, .574, .034, .1990), (.400, .574, .034, .2280), (.472, .656, .042, .2280), (.480, .666, .045, .2360), (.480, .666, .045, .2725),
               (.524, .710, .064, .2725), (.524, .710, .064, .2900), (.511, .697, .060, .2965)], SAFE_BODY, at=(0, 0, MID), bevel=0, face="-y")
    cut(ob, *[box((.050, .10, .136), (-.269, -.29, z), SAFE_BODY, bevel=0) for z in HINGES], bevel=.0025)
    for z in HINGES:
        _barrel(z - .0230, z + .0230)
        prism([(-.275, -.3205), (-.250, -.3205), (-.206, -.3165), (-.196, -.3100), (-.196, -.2940), (-.236, -.2940), (-.246, -.2800), (-.275, -.2800)], .0440, "gunsteel", axis="z", at=z, bevel=.003)
        bolts([(-.216, .011), (-.216, -.011)], (0, -.3165, z), r=.0052)
    fy = -.3125                                                          # the face of the plates
    hub = (.120, .440)
    # A big calm plate round the hub, and below it one from another door.
    w, h, mx, mz = .428, .520, .031, .4850
    o = outline(w, h, .026, .092, .026, .070)
    ob = panel(o, .016, (mx, fy + .008, mz), SAFE, bevel=.0045, holes=[circle(hub[0] - mx, hub[1] - mz, .0900)])
    bolts([(-.185, .225), (.105, .238), (.192, -.130), (.110, -.236), (-.130, -.236)], (mx, fy, mz), stains="paint")
    mx2, mz2 = .012, .1460
    panel(outline(.466, .118, .060, .022, .046, .022), .016, (mx2, fy + .008, mz2), SAFE_OLD, bevel=.0045, holes=[slot(-.100 + i * .032, 0, .012, .062, .022) for i in range(5)])
    box((.180, .003, .080), (mx2 - .036, -.2975, mz2), "slot", bevel=0)
    bolts([(-.200, -.036), (.205, .036), (.165, -.040)], (mx2, fy, mz2), stains="paint")
    x, z = hub
    lathe([(.0840, 0), (.0840, .0120), (.0780, .0180), (.0600, .0180), (.0560, .0135), (.0560, .0100), (0, .0100)], (x, -.2960, z), (0, -1, 0), RING, seg=56, angle=30)
    for i in range(36):                                                  # marks on the ring, longer ones at each quarter
        a = 2 * math.pi * i / 36
        q = lambda r: V(x + r * math.cos(a), -.3143, z + r * math.sin(a))  # noqa: E731
        kit.beam(q(.0625 if i % 9 == 0 else .0685), q(.0755), (.0034 if i % 9 == 0 else .0018, .0008), (.0034 if i % 9 == 0 else .0018, .0008), "worn_steel", up=(0, -1, 0), bevel=0)
    decal(SAFE, swept(-100, 10, 285), (x, fy, z), (0, -1, 0), (0, 0, 1), (.36, .36), "#4A4E4B", .25)
    decal(SAFE, register(9), (-.085, fy, .275), (0, -1, 0), (0, 0, 1), (.125, .040), "#050606", .45)
    decal(SAFE, chevrons(2), (.190, fy, .660), (0, -1, 0), (0, 0, 1), (.075, .034), "#050606", .45)
    decal(SAFE, rubbed(31, 700, 300, 14, .25, .2), (-.05, fy, .60), (0, -1, 0), (0, 0, 1), (.26, .20), "#4A4E4B", .15)
    # A staple below the ring: the wire goes through it and through the lever's tail.
    box((.030, .005, .022), (x, fy - .0025, .3350), "gunsteel", bevel=.0015)
    torus((x, fy - .0110, .3340), (1, 0, 0), .0095, .0026, "worn_steel", seg=18, rseg=8)
    # Behind: guides for the bolts, a cover over the works with slots that show the rods.
    for zz in BOLTS:
        ob = plate(.036, .052, .0025, (.2400, -.2500, zz), "gunsteel", normal="+x", corner=.006, bevel=0)
        cut(ob, box((.02, .0275, .0315), (.2400, -.2500, zz), "gunsteel", bevel=0), bevel=.0006)
    ob = panel(outline(.340, .500, .070, .024, .024, .060), .010, (0, -.1890, MID), SAFE, "+y", bevel=.003, holes=[slot(-.06, z_, .150, .030) for z_ in (-.130, .130)] + [slot(.110, i * .040, .070, .014) for i in (-1, 0, 1)])
    for z_ in (-.130, .130):
        box((.170, .002, .044), (.06, -.1915, MID + z_), "slot", bevel=0)
        box((.170, .006, .012), (.06, -.1895, MID + z_), "worn_steel", bevel=.0015)
    box((.090, .002, .110), (-.110, -.1915, MID), "slot", bevel=0)
    bolts([(-.148, .150), (.148, .222), (.148, -.222), (-.130, -.222)], (0, -.1840, MID), "+y", r=.0058)


def safe():
    """0.62 x 0.80 x 0.60. A small vault: a thick collar, a stepped plug door on two barrels, square bolts, a lever in a dial ring."""
    k = KINDS["safe"]["opening"]["parts"]
    part("body")
    _vault_body()
    part("door", g(*k[0]["hinge"]))
    _vault_door()
    part("bolts")
    for z in BOLTS:                                                      # 3.4 cm out while it is shut
        prism([(.150, z - .0150), (.2715, z - .0150), (.2775, z - .0100), (.2775, z + .0100), (.2715, z + .0150), (.150, z + .0150)], .0260, "worn_steel", axis="y", at=-.2500, bevel=.0015)
    part("lever", g(*k[1]["hinge"]))
    x, z = .120, .440
    lathe([(.0500, .0110), (.0500, .0270), (.0450, .0330), (.0200, .0330), (0, .0330)], (x, -.2960, z), (0, -1, 0), "gunsteel", seg=40, angle=35)
    for i in range(12):                                                  # a milled edge
        a = 2 * math.pi * (i + .5) / 12
        rod((x + .0500 * math.cos(a), -.3080, z + .0500 * math.sin(a)), (x + .0500 * math.cos(a), -.3215, z + .0500 * math.sin(a)), .0032, "gunsteel", seg=8)
    prism([(-.3480, .4030), (-.3500, .4080), (-.3500, .4700), (-.3790, .4980), (-.3830, .5060), (-.3830, .5950), (-.3790, .6010), (-.3650, .6010), (-.3610, .5950), (-.3610, .5130), (-.3270, .4800), (-.3270, .4030)],
          .0300, "gunsteel", at=x, bevel=.0030)
    hull([(.034, .026, .007, .512), (.040, .032, .009, .517), (.040, .032, .009, .588), (.034, .026, .007, .593)], GRAPHITE, at=(x, -.3720, 0), bevel=.002)
    for i in range(4):
        box((.0420, .0340, .0070), (x, -.3720, .5325 + i * .0135), "rubber", bevel=.0014)
    disc((x, -.3515, z), (0, -1, 0), .0120, .003, "worn_steel", seg=20, bevel=.001)
    R.hexbolt((x, -.3530, z), (0, -1, 0), r=.0075, material="worn_steel")
    torus((x, -.3500, .4030), (1, 0, 0), .0070, .0022, "worn_steel", seg=16, rseg=8)
    fy = -.3125
    seal((x, fy - .0205, .3270), "door", turn=5, loop=[V(x - .007, fy - .014, .331), V(x - .008, fy - .030, .366), V(x - .004, fy - .042, .396), V(x + .004, fy - .042, .396), V(x + .008, fy - .030, .366), V(x + .007, fy - .014, .331)])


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


SHOTS = {}
