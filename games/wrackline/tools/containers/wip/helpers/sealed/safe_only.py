"""The company's sealed case and the vault block: what is worth the noise."""
import marks
from tech import *

CASE = armour("case_plate", "#3A3D3C", wear=.5, rust=.08, fade=.2)
CASE_OLD = armour("case_plate_old", "#2C2F2E", wear=.7, rust=.08, fade=.2)
SAFE = armour("vault", "#2C322F", wear=.5)
SAFE_OLD = armour("vault_old", "#383B34", wear=.75, rust=.3)            # a plate that came from another one
SAFE_BODY = armour("vault_body", "#1C201F", wear=.55)
LIB["gunsteel"] = dict(kind="bare", col="#4C4F4F", rough=.42, rust=.12, dirt=.5)
LIB["worn_steel"] = dict(kind="bare", col="#74777A", rough=.34, rust=.08, dirt=.4)
LIB["mat"] = dict(kind="soft", col="#5A5E5E", rough=.95, grain=.003, bump=.4, dirt=.3)
LIB["case_foam"] = dict(kind="soft", col="#7C8081", rough=.97, grain=.003, bump=.6, dirt=.16)
LIB["foam_low"] = dict(kind="soft", col="#2A2D2F", rough=.97, grain=.003, bump=.4, dirt=.1)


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
        decal(SAFE if s > 0 else SAFE_OLD, rubbed(15 + s, 600, 300, 20, .3), (s * .2945, .06, .40), (s, 0, 0), (0, 0, 1), (.38, .20), "#5A5E5B", .4)
        decal(SAFE if s > 0 else SAFE_OLD, chevrons(3), (s * .2945, .062, .455), (s, 0, 0), (0, 0, 1), (.150, .048), "#121414", .55)
    panel(outline(.420, .400, .030, .085, .030, .055), .016, (0, .062, .776), SAFE, "+z", bevel=.0045)
    bolts([(-.175, .165), (.150, .165), (.175, -.165), (-.155, -.165)], (0, .062, .784), "+z")
    decal(SAFE, rubbed(5, 600, 400, 12, .3, .3), (0, .06, .784), (0, 0, 1), (0, 1, 0), (.40, .38), "#5A5E5B", .4)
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
    lathe([(.0840, 0), (.0840, .0120), (.0780, .0180), (.0600, .0180), (.0560, .0135), (.0560, .0100), (0, .0100)], (x, -.2960, z), (0, -1, 0), GRAPHITE, seg=56, angle=30)
    for i in range(36):                                                  # marks on the ring, longer ones at each quarter
        a = 2 * math.pi * i / 36
        q = lambda r: V(x + r * math.cos(a), -.3143, z + r * math.sin(a))  # noqa: E731
        kit.beam(q(.0625 if i % 9 == 0 else .0685), q(.0755), (.0024 if i % 9 == 0 else .0012, .0006), (.0024 if i % 9 == 0 else .0012, .0006), "worn_steel", up=(0, -1, 0), bevel=0)
    decal(SAFE, swept(-100, 10, 285), (x, fy, z), (0, -1, 0), (0, 0, 1), (.36, .36), "#5D615E", .45)
    decal(SAFE, register(9), (-.085, fy, .275), (0, -1, 0), (0, 0, 1), (.125, .040), "#101212", .5)
    decal(SAFE, chevrons(2), (.190, fy, .660), (0, -1, 0), (0, 0, 1), (.075, .034), "#101212", .5)
    decal(SAFE, rubbed(31, 700, 300, 14, .25, .2), (-.05, fy, .60), (0, -1, 0), (0, 0, 1), (.26, .20), "#5D615E", .35)
    # A staple below the ring: the wire goes through it and through the lever's tail.
    box((.030, .005, .022), (x, fy - .0025, .3350), "gunsteel", bevel=.0015)
    torus((x, fy - .0110, .3340), (1, 0, 0), .0095, .0026, "worn_steel", seg=18, rseg=8)
    # Behind: guides for the bolts, a cover over the works with slots that show the rods.
    for zz in BOLTS:
        ob = plate(.036, .052, .0025, (.2400, -.2500, zz), "gunsteel", normal="+x", corner=.006, bevel=0)
        cut(ob, box((.02, .0275, .0315), (.2400, -.2500, zz), "gunsteel", bevel=0), bevel=.0006)
    ob = panel(outline(.340, .500, .070, .024, .024, .060), .010, (0, -.1890, MID), FRAME, "+y", bevel=.003, holes=[slot(-.06, z_, .150, .030) for z_ in (-.130, .130)] + [slot(.110, i * .040, .070, .014) for i in (-1, 0, 1)])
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


SHOTS = {}
