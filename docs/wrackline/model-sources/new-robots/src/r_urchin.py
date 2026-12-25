"""URCHIN: a rolling armoured ball. Shut it shrugs off fire, open it shoots in every direction and bares its core."""
from rk import *

RS = .50                                        # radius of the shut ball
CZ = .685                                       # height of the middle when it stands open
C0 = V(0, 0, CZ)
HR, HZ = .452, .034                             # hinge circle of the blades: radius, height above and below the equator
TW = 46                                         # the seams wind round the poles by this many degrees
HALF = 30
LIFT = .205                                     # the gun ring rises by this much,
DECK = .045                                     # the deck with the blades by this much,
SLIDE = .125                                    # and the barrels run out by this much
UP = [RAD(60 * i - 90) for i in range(6)]
DOWN = [RAD(120 * i - 90) for i in range(3)]
LEGS = [UP[2 * i] for i in range(3)]
BELLY = [RAD(120 * i - 30) for i in range(3)]
OPEN = (109, 114, 108, 113, 110, 115)
LEG, CLAW = 72, 28                              # degrees: legs swing out, claws slide out of their tips


SKEW = 26


def polar(az, r, z):
    return C0 + V(math.cos(az) * r, math.sin(az) * r, z)


# ------------------------------------------------------------------------------------------------ rams that stay pinned at both ends
def pin(az, s):
    """Where the ram takes hold of a blade: close to the hinge, so that one stage reaches from shut to open without leaving its barrel."""
    e = RAD(14 if s > 0 else 16)
    return C0 + V(math.cos(az) * math.cos(e), math.sin(az) * math.cos(e), s * math.sin(e)) * (RS - .070)


def ram(name, A, pa, B, pb, r=.016, split=.86):
    """Barrel pinned at A on part pa, rod pinned at B on part pb. aim() turns both so that they stay in line."""
    A, B = Vector(A), Vector(B)
    d = (B - A).normalized()
    L = (B - A).length
    part(name + "_a", A, pa)
    lathe([(r * .7, r * .6), (r * 1.15, r * .8), (r * 1.15, r * 1.8), (r, r * 2), (r, L * split - r), (r * 1.2, L * split - r * .8), (r * 1.2, L * split), (r * .6, L * split)], A, d, "graphite", seg=32, angle=28)
    part(name + "_b", B, pb)
    rod(B - d * L * split * .977, B, r * .52, "chrome", seg=24)
    for p, n in ((A, "_a"), (B, "_b")):
        part(name + n)
        ball(p, r * 1.15, "steel", seg=16)


def aim(P, name):
    a, b = P[name + "_a"], P[name + "_b"]
    C.view_layer.update()
    pa, pb = a.matrix_world.translation, b.matrix_world.translation
    d0 = (PIV[name + "_b"] - PIV[name + "_a"]).normalized()
    for o in (a, b):
        o.rotation_mode = "QUATERNION"
        o.rotation_quaternion = d0.rotation_difference(o.parent.matrix_world.to_3x3().inverted() @ (pb - pa).normalized())


def split(P, name, at, d, seed=1, jag=.05, n=7):
    """Tears a part in two. The piece past the break becomes a new part, <name>_off."""
    ob = P[name]
    o2 = ob.copy()
    o2.data = ob.data.copy()
    C.scene.collection.objects.link(o2)
    P[name + "_off"], PIV[name + "_off"] = o2, PIV[name]
    tear(P, name, at, d, seed, jag, n)
    tear(P, name + "_off", Vector(at) + Vector(d).normalized() * jag * .4, -Vector(d), seed + 50, jag, n)
    return name + "_off"


# ------------------------------------------------------------------------------------------------ blades
def gore(name, az, s, hinged=True, parent="core", detail=0):
    """One blade of the ball. s = 1 above the equator, -1 below. The seams wind like the teeth of a cutter, so shut they make a swirl
    and open every blade is a scythe with one ground edge. Returns the point function."""
    u, t = V(math.cos(az), math.sin(az), 0), V(-math.sin(az), math.cos(az), 0)
    h = C0 + u * HR + Z * HZ * s
    part(name, h if hinged else C0, parent)

    def pt(a, e, r):
        """a: -1 at the ground edge .. 1 at the back edge, e: degrees from the equator, r: distance from the middle."""
        w = HALF - DEG(.004 / max(.03, .5 * math.cos(RAD(e))))
        g, e = az + s * RAD(TW) * (e / 90) ** 1.3 + s * RAD(a * w), RAD(e)
        return C0 + V(math.cos(g) * math.cos(e), math.sin(g) * math.cos(e), s * math.sin(e)) * r

    def strip(prof, els, material, bevel=.003, cuts=(), core=None):
        """Cross-section [(a, r)] swept along the blade; a function of e if callable."""
        return hull([[pt(a, e, r) for a, r in (prof(e) if callable(prof) else prof)] for e in els], material, bevel, cuts, core=core, inset=.006)
    f = 1.012                                   # facets stand on the sphere instead of inside it
    E = [5.5, 18, 31, 44, 56, 66]

    def nrm(a, e):
        return (pt(a, e, 1) - C0).normalized()
    cuts = []
    for e0, e1 in zip((9, 20, 34, 48), (20, 34, 48, 61)):                       # long seam that runs with the back edge
        cuts += groove([pt(.52, e0, RS * f), pt(.52, e1, RS * f)], nrm(.52, (e0 + e1) / 2), .006, .013, False)
    cuts += groove([pt(.52, 61, RS * f), pt(1.1, 57, RS * f)], nrm(.8, 60), .006, .013, False)
    cuts += groove([pt(.52, 24, RS * f), pt(1.1, 24, RS * f)], nrm(.8, 24), .006, .013, False)
    if detail == 1:                             # cooling slots
        for k in range(4):
            q = pt(.16, 15 + k * 4.2, RS * f)
            v = (pt(.36, 15 + k * 4.2, RS * f) - q).normalized()
            cuts.append(kit.beam(q - v * .036, q + v * .036, (.012, .050), (.012, .050), "shell", up=nrm(.16, 15 + k * 4.2), bevel=0))
    if detail == 2:                             # inspection hatch
        cuts += groove([pt(a, e, RS * f) for a, e in ((-.08, 14), (.36, 14), (.36, 27), (.10, 30), (-.08, 27))], nrm(.14, 22), .005, .013)
        for a, e in ((-.01, 16.5), (.29, 16.5), (.29, 25.5), (-.01, 25.5)):
            screw(pt(a, e, RS * f - .001), nrm(a, e), .0050)
    # armour: thick, full height at the back edge, stepping down to the ground edge in front
    strip(lambda e: [(a, r if e > 6 or r < RS - .04 else .468) for a, r in ((-.60, RS * .985), (-.51, RS * f), (-.08, RS * f), (.45, RS * f), (1, RS * f * .996), (1, RS - .046), (.4, RS - .046), (-.2, RS - .046), (-.60, RS - .046))], [E[0], 13] + E[1:], "shell", .004, cuts)
    # ground steel edge
    strip(lambda e: [(a, min(r, .467 if e < 9 else 1)) for a, r in ((-1, RS - .030), (-1, RS - .035), (-.72, RS - .046), (-.56, RS - .046), (-.56, RS - .010), (-.68, RS - .010))], [6.2, 13] + E[1:-1] + [66.5], "steel", .0012,
          [kit.beam(pt(-1.05, e, RS - .06), pt(-1.05, e, RS + .02), (.012, .012), (.012, .012), "steel", up=pt(-1, e + 3, RS) - pt(-1, e - 3, RS), bevel=0) for e in range(14, 65, 5)])
    # point: solid steel, closes the pole
    strip(lambda e: [(-1, RS - .022), (-.5, RS * .998), (.5, RS * .998), (1, RS * .990), (1, RS - .050), (-1, RS - .046)] if e < 86 else [(-1, RS - .016), (-.5, RS - .010), (.5, RS - .010), (1, RS - .016), (1, RS - .034), (-1, RS - .034)], [66.8, 74, 81, 87.5], "steel", .002)
    # dark lining: one smooth tray with a rolled rim, two plain pads in it
    strip([(-.80, RS - .040), (0, RS - .040), (.88, RS - .040), (.85, RS - .064), (.68, RS - .064), (.60, RS - .051), (0, RS - .051), (-.52, RS - .051), (-.60, RS - .064), (-.76, RS - .064)], [10, 20, 34, 48, 62, 76], "graphite", .0025)
    for e in ((22, 34, 45), (47.5, 58, 68)) if s > 0 else ():
        strip([(-.42, RS - .049), (0, RS - .049), (.50, RS - .049), (.45, RS - .058), (0, RS - .058), (-.37, RS - .058)], e, "slate", .0025)
    # cleats: three saw teeth that run with the ground edge, each rising toward the point and broken off steeply
    for e0, e1, ht, w in ((10, 28, .036, .017), (29.5, 46, .032, .015), (47.5, 62, .025, .012)) if s > 0 or hinged else ((10, 29, .036, .017), (30.5, 48, .028, .015)):
        rings = []
        for e, k in ((e0, .10), (e0 + (e1 - e0) * .55, .62), (e1 - 2.0, 1.), (e1, .15)):
            c, n = pt(-.32, e, RS * f), nrm(-.32, e)
            d = (pt(-.32, e + 2, RS) - pt(-.32, e - 2, RS)).normalized()
            x = n.cross(d) * s
            m = .55 + .45 * k
            rings.append([c + x * a * w * m + n * b for a, b in ((-1.7, -.012), (1.5, -.012), (1.4, .003), (.5, ht * k + .003), (-.1, ht * k + .003), (-1.6, .003))])
        hull(rings, "slate", .0025)
    if hinged:                                  # piano hinge: two motor barrels and arms into the shell
        for o in (-1, 1):
            q = h + t * o * .118
            disc(q, t, .027, .086, "graphite", seg=36)
            disc(q, t, .013, .104, "steel", seg=24)
            beam(q, pt(o * .50 * s, 12, RS - .050), (.056, .024), (.070, .018), "graphite", up=t.cross(Z), bevel=.003)
        for a0, a1 in ((-.94, -.5), (-.5, 0), (0, .5), (.5, .94)) if s < 0 else ():   # apron behind the hinge: shut, no light gets in
            q0, q1 = (polar(az + RAD(HALF * a), .437, s * .038) for a in (a0, a1))
            beam(q0, q1, (.007, .044), (.007, .044), "graphite", bevel=0)
        q = pin(az, s)                          # ram lug
        n = (q - C0).normalized()
        for o in (-1, 1):
            beam(q + n * .026 + t * o * .022, q + t * o * .022 - n * .016, (.010, .046), (.010, .026), "steel", up=Z, bevel=.002)
        disc(q, t, .0075, .062, "alu", seg=20)
    return pt


def lug(az, s):
    """Ram anchor on the drum."""
    return polar(az, .205, .086) if s > 0 else polar(az, .185, -.232)


def _petals():
    for i, a in enumerate(UP):
        n = f"part_blade_{i}"
        gore(n, a, 1, parent="deck", detail=(1, 0, 2, 1, 0, 2)[i])
        ram(f"ram_{i}", lug(a, 1), "deck", pin(a, 1), n, .0165)
    for i, a in enumerate(DOWN):
        n = f"part_leg_{i}"
        gore(n, a, -1, detail=2 if i else 0)
        ram(f"ramleg_{i}", lug(a, -1), "core", pin(a, -1), n, .021)
        # claw: a curved spike that slides out of the leg along the curve of the ball
        a_ = a - RAD(SKEW)                      # it lies along the middle of the wound blade, so its plane is turned from the hinge's
        t = V(-math.sin(a_), math.cos(a_), 0)
        part(n)

        def arc(e, r, x):
            return polar(a_, math.cos(RAD(e)) * r, -math.sin(RAD(e)) * r) + t * x
        # sheath welded into the leg, with two clamp bands
        hull([[arc(e, r, x * w) for r, x in ((r0, -.7), (r0, .7), (r0 + .016, 1), (.452, 1), (.452, -1), (r0 + .016, -1))] for e, w, r0 in ((42, .050, .392), (48, .062, .376), (68, .058, .372), (78, .044, .384))], "graphite", .003)
        for e in (52, 65):
            hull([[arc(e + q, r, x * .066) for r, x in ((.366, -.7), (.366, .7), (.384, 1), (.450, 1), (.450, -1), (.384, -1))] for q in (-1.6, 1.6)], "slate", .002)
        part(f"claw_{i}", C0, n)
        hull([[arc(e, r, x * w) for r, x in ((r0, -.55), (r0, .55), ((r0 + r1) / 2, 1), (r1, .5), (r1, -.5), ((r0 + r1) / 2, -1))] for e, w, r0, r1 in ((38, .040, .388, .440), (56, .044, .384, .444), (70, .038, .386, .446), (79, .025, .398, .447), (87.5, .003, .438, .445))], "steel", .0015)
    for i, a in enumerate(BELLY):
        gore(f"belly_{i}", a, -1, hinged=False, detail=1)
        beam(polar(a, .150, -.200), polar(a, .345, -.265), (.100, .060), (.120, .040), "graphite", bevel=.004)
        beam(polar(a, .330, -.070), polar(a, .425, -.075), (.200, .040), (.220, .034), "graphite", bevel=.004)


# ------------------------------------------------------------------------------------------------ inside
def _inside():
    part("core", C0)
    lathe([(0, -.330), (.085, -.330), (.120, -.300), (.150, -.285), (.160, -.180), (.205, -.150), (.310, -.100), (.350, -.050), (.350, -.002), (0, -.002)], C0, Z, "graphite", seg=96, angle=25)
    for i in range(5):                          # finned lower drum
        full_ring(C0 - Z * (.196 + i * .016), Z, [(.150, -.003), (.180, -.003), (.180, .003), (.150, .003)], "anodized", seg=72)
    full_ring(C0, Z, [(.345, -.036), (.418, -.030), (.426, -.012), (.426, -.002), (.345, -.002)], "slate", seg=96)
    for a in DOWN:
        t = V(-math.sin(a), math.cos(a), 0)
        for o in (-1, 1):
            beam(polar(a, .395, -.012) + t * o * .058, polar(a, HR, -HZ) + t * o * .058, (.024, .028), (.024, .046), "graphite", bevel=.003)
        q = lug(a, -1)
        for o in (-1, 1):
            beam(polar(a, .140, -.225) + t * o * .030, q + t * o * .030, (.014, .070), (.014, .034), "steel", up=Z, bevel=.002)
        disc(q, t, .010, .082, "alu", seg=20)
        loom([polar(a + .5, .150, -.17), polar(a + .42, .230, -.20), polar(a + .30, .33, -.13), polar(a + .22, .40, -.045)], n=3, r=.006, spread=.006, seed=int(a * 10))
    # the deck carries blades, reactor and guns; it rises on a finned neck, so that the blades swing down clear of the legs
    part("deck", C0, "core")
    lathe([(0, .0), (.350, .0), (.350, .026), (.300, .040), (.170, .040), (0, .040)], C0, Z, "graphite", seg=96, angle=25)
    full_ring(C0, Z, [(.345, .0), (.426, .0), (.426, .012), (.418, .026), (.345, .034)], "slate", seg=96)
    lathe([(0, -.085), (.296, -.085)] + [(r, -.080 + i * .016 + q) for i in range(5) for q, r in ((0, .300), (.004, .292), (.010, .292), (.014, .300))] + [(.300, .002), (0, .002)], C0, Z, "anodized", seg=96, angle=25)
    for a in UP:
        u, t = V(math.cos(a), math.sin(a), 0), V(-math.sin(a), math.cos(a), 0)
        for o in (-1, 1):                       # fork that carries the ram
            q = lug(a, 1) + t * o * .024
            beam(q - Z * .050 - u * .012, q + Z * .014, (.011, .060), (.011, .026), "steel", up=u, bevel=.002)
            beam(polar(a, .395, .012) + t * o * .058, polar(a, HR, HZ) + t * o * .058, (.024, .028), (.024, .046), "graphite", bevel=.003)
        disc(lug(a, 1), t, .0075, .066, "alu", seg=20)
        b = a + RAD(30)                         # between the rams one plain armour wedge, a low parapet behind the hinges closes the ball
        w = V(-math.sin(b), math.cos(b), 0)
        hull([[polar(b, r0, z) + w * x for x in (-w0, w0)] + [polar(b, r1, z - d) + w * x for x in (w1, -w1)] for z, r0, r1, w0, w1, d in ((.028, .196, .338, .060, .134, .0), (.056, .196, .338, .060, .134, .014), (.064, .206, .322, .054, .120, .012))], "slate", .003)
        arc_shell(C0, Z, [(.410, .020), (.428, .020), (.426, .066), (.416, .066)], DEG(a) + 5.5, DEG(a) + 54.5, "graphite", seg=24, bevel=.002)
        screws([polar(b + o * .10, .380, .031) for o in (-1, 1)], Z, .0060)
    _reactor()
    _guns()


def _reactor():
    """The weak point: an eight-sided drum of amber glass standing in a cage of graphite ribs."""
    part("weak_core", C0 + Z * .05, "deck")
    c = C0
    n = 8
    ang = [2 * math.pi * (i + .5) / n for i in range(n)]

    def oct_(r, z):
        return [c + V(math.cos(a) * r, math.sin(a) * r, z) for a in ang]
    hull([oct_(.158, .050), oct_(.172, .056), oct_(.172, .068), oct_(.150, .074)], "graphite", .003)
    hull([oct_(.128, .070), oct_(.142, .084), oct_(.142, .158), oct_(.122, .176)], "amber_cell", .002)
    hull([oct_(.136, .170), oct_(.152, .174), oct_(.152, .188), oct_(.100, .196)], "graphite", .003)
    for a in ang:
        u = V(math.cos(a), math.sin(a), 0)
        for (r0, z0), (r1, z1) in (((.158, .060), (.156, .086)), ((.156, .084), (.156, .160)), ((.156, .158), (.142, .184))):
            beam(c + u * r0 + Z * z0, c + u * r1 + Z * z1, (.017, .022), (.017, .022), "graphite", up=u, bevel=.002)
    for i in range(n):                          # thin divider inside every pane: cells, not tubes
        a = ang[i] + math.pi / n
        u = V(math.cos(a), math.sin(a), 0)
        w = Z.cross(u)
        r = .142 * math.cos(math.pi / n) + .001
        for z in (.108, .134):
            beam(c + u * r + Z * z - w * .052, c + u * r + Z * z + w * .052, (.0045, .004), (.0045, .004), "graphite", up=u, bevel=0)
    ring_of(screw, C0 + Z * .066, Z, .163, 8, r=.0050)


GUNS = [RAD(60 * i - 60) for i in range(6)]


def _guns():
    part("deck")
    lathe([(.086, .19), (.086, .204), (.076, .214), (.062, .214)], C0, Z, "gunmetal", seg=48)
    g = C0 + Z * .222
    part("guns", g, "deck")
    lathe([(0, -.300), (.066, -.300)] + [(r, -.242 + i * .024 + q) for i in range(9) for q, r in ((0, .066), (.003, .060), (.008, .060), (.011, .066))] + [(.066, 0), (0, 0)], g, Z, "steel", seg=48, angle=25)
    lathe([(.0, -.030), (.135, -.030), (.178, -.020), (.186, .0), (.178, .028), (.150, .040), (0, .040)], g, Z, "graphite", seg=72, angle=25)
    for i, a in enumerate(GUNS):
        u, w = V(math.cos(a), math.sin(a), 0), V(-math.sin(a), math.cos(a), 0)
        part("guns")
        limb(g + u * .110, g + u * .250, [(0, .056, .032, .4), (.45, .054, .034, .4), (.80, .042, .032, .45), (1, .036, .030, .45)], "shell2", bevel=.003)
        lathe([(.030, 0), (.032, .006), (.032, .018), (.0265, .024), (.0265, .056), (.030, .062), (.030, .076), (.0215, .076), (.0195, .072), (.0195, .0)], g + u * .240, u, "gunmetal", seg=40, angle=28)
        # long barrel, run back into the housing while the ball is shut
        part(f"muzzle_{i}", g, "guns")
        lathe([(.012, 0), (.0180, 0), (.0180, .178), (.024, .182), (.024, .189), (.021, .191), (.021, .195), (.024, .197), (.024, .203), (.022, .205), (.0125, .205), (.0115, .200), (.0115, .120), (0, .120)], g + u * .140, u, "gunmetal", seg=40, angle=28)
    _cap(g)


def _cap(g):
    """A low helmet: heavy brow over an all-round slit of black glass, the lamp in the slit."""
    part("cap", g + Z * .04, "guns")

    def ring_(r, z, tilt=0., n=17):
        return [g + V(math.cos(q) * r, math.sin(q) * r * 1.06, z + tilt * math.sin(q)) for j in range(6) for d in (-n, n) for q in (RAD(60 * j + 30 + d),)]
    hull([ring_(.172, .034), ring_(.200, .046), ring_(.202, .058), ring_(.170, .068)], "shell", .003, core="graphite", inset=.005,
         cuts=[kit.beam(g, g + V(math.cos(a), math.sin(a), 0), (.004, .5), (.004, .5), "shell", bevel=0) for a in (RAD(-15), RAD(-165))])
    hull([ring_(.160, .058), ring_(.148, .134)], "glass", 0)
    for j in (0, 1, 2, 3, 5):                   # pillars of the slit, none in front
        q = RAD(60 * j + 30)
        u = V(math.cos(q), math.sin(q) * 1.06, 0)
        beam(g + u * .158 + Z * .062, g + u * .149 + Z * .132, (.026, .014), (.026, .014), "graphite", up=u, bevel=.002)
    hull([ring_(.156, .128, .012), ring_(.171, .119, .012), ring_(.174, .127, .012), ring_(.128, .151, .006), ring_(.070, .162, .002)], "shell", .003, core="graphite", inset=.006,
         cuts=[kit.beam(g, g + V(math.cos(a), math.sin(a), 0), (.004, .5), (.004, .5), "shell", bevel=0) for a in (RAD(-38), RAD(-142), RAD(90))])
    for s in (-1, 1):                           # two lids that drop toward the lamp and give it a scowl
        hull([[g + V(s * x, y, z) for x, y, z in p] for p in ([(.002, -.198, .092), (.002, -.198, .100), (.002, -.150, .148), (.002, -.158, .120)],
                                                              [(.070, -.180, .106), (.070, -.180, .114), (.052, -.138, .150), (.060, -.146, .124)],
                                                              [(.150, -.110, .124), (.149, -.109, .130), (.118, -.086, .148), (.128, -.094, .130)])], "slate", .002)
    hull([[g + V(x, y, z) for x, z in ((-w, z0), (w, z0), (w * .45, z1), (-w * .45, z1))] for y, w, z0, z1 in ((-.100, .014, .146, .158), (-.020, .026, .152, .172), (.100, .020, .144, .162))], "slate", .0025)
    eye(g + V(0, -.172, .0765), V(0, -1, .15), .0130)


def build():
    _inside()
    _petals()


# ------------------------------------------------------------------------------------------------ poses
def _turn(P, name, az, deg):
    """Swing a blade about its hinge, outward for positive angles."""
    ob = P[name]
    ob.rotation_mode = "AXIS_ANGLE"
    ob.rotation_axis_angle = (RAD(deg), -math.sin(az), math.cos(az), 0)


def _legs(P, k, claw=None):
    for i, a in enumerate(DOWN):
        _turn(P, f"part_leg_{i}", a, -LEG * k)
        _turn(P, f"claw_{i}", a - RAD(SKEW), CLAW * (k if claw is None else claw))


def _slide(P, k):
    """Runs the barrels out of their housings."""
    for i, a in enumerate(GUNS):
        pose(P, f"muzzle_{i}", (0, 0, 0), (math.cos(a) * SLIDE * k, math.sin(a) * SLIDE * k, 0))


def _rams(P):
    for i in range(6):
        aim(P, f"ram_{i}")
    for i in range(3):
        aim(P, f"ramleg_{i}")


def opened(P, k=1., up=OPEN):
    """k: 0 shut, 1 open."""
    for i, a in enumerate(UP):
        _turn(P, f"part_blade_{i}", a, up[i] * k)
    _legs(P, k)
    pose(P, "deck", (0, 0, 0), (0, 0, DECK * k))
    pose(P, "guns", (0, 0, 0), (0, 0, LIFT * k))
    _slide(P, k)
    _rams(P)
    plant(P) if k == 1 else None


def plant(P):
    """For shot.py: the claws stab the mud: a low heap pushed up round each, a scratch where it was dragged in. The front one stands in a pool."""
    C.view_layer.update()
    con, fur = [], []
    for i in range(3):
        ob = P[f"claw_{i}"]
        vs = [ob.matrix_world @ v.co for v in ob.data.vertices]
        lo = min(vs, key=lambda v: v.z)
        up = [v for v in vs if v.z > .04]
        z1 = min(v.z for v in up)
        up = [v for v in up if v.z < z1 + .10]
        hi = sum(up, Vector()) / len(up)
        c = lo.lerp(hi, max(0., -lo.z) / (hi.z - lo.z))
        d = V(hi.x - lo.x, hi.y - lo.y, 0).normalized()
        con.append((c.x, c.y, .045))
        if i:                                           # negative depth: a heap instead of a trench
            w = Z.cross(d)
            for a, b, fw, fd in ((c - d * .020, c + d * .030, .052, -.013), (c + d * .02 - w * .035, c + d * .05 - w * .055, .026, -.008), (c - d * .03 + w * .03, c - d * .06 + w * .02, .030, -.007), (c + d * .055 + w * .01, c + d * .19 + w * .025, .020, .011)):
                fur.append(((a.x, a.y), (b.x, b.y), fw, fd))
    SPEC["contacts"], SPEC["furrows"] = con, fur


def closed(P):
    opened(P, 0.)
    SPEC["furrows"] = ()
    P["core"].rotation_euler = (RAD(24), RAD(20), RAD(10))
    P["core"].location = Vector(P["core"]["rest"]) + V(0, 0, RS - .005 - CZ)


DROWNED = (0, 2, 3, 6, 9, 15, 17, 19, 22, 23, 24, 31)


def hurt(P):
    """Two blades torn off: it can no longer shut, so the core stays bare."""
    opened(P)
    off = []
    for i, sd in ((0, 5), (5, 9)):
        n = f"part_blade_{i}"
        a = UP[i]
        c = polar(a, .42, .205)
        off.append(split(P, n, c, Z - V(math.cos(a), math.sin(a), 0) * .35, sd, .040, 8))
        burn(P, [n], c, .16)
        burn(P, [off[-1]], c, .20)
        wires(P, n, c - Z * .02, Z, 5, .17, .0045, sd)
    lay(P, off[0], (.62, -.98), (-36, -8, 40), sink=.014)
    lay(P, off[1], (-1.05, -.50), (168, -22, -30), sink=.035)
    P["core"].rotation_euler = (RAD(3), RAD(-3), 0)
    pose(P, "guns", (2, -3, 0), (0, 0, LIFT - .02))
    plant(P)
    burn(P, ["core", "deck"], polar(RAD(-120), .36, .05), .40)
    old = set(D.objects)
    scatter((-.55, -.95), 26, .75, (.012, .05))
    scatter((.25, -1.0), 12, .5, (.012, .04), seed=8)
    for i, o in enumerate(sorted(set(D.objects) - old, key=lambda o: o.name)):
        if i in DROWNED:                                # over deep water: a chip would seem to hover there
            D.objects.remove(o)


def move(P, t):
    """Rolls in shut, stops, stands up on three blades and opens all round."""
    stop, r = 1.25, .515
    k = min(1., t / stop)
    a = (1 - k) ** 1.5 * 2 * math.pi * 1.1              # angle still to roll
    y = a * r
    legs = ease(stop + .02, stop + .55, t)
    for i, az in enumerate(UP):
        o = ease(stop + .16 + .035 * i, stop + .60 + .035 * i, t)
        _turn(P, f"part_blade_{i}", az, OPEN[i] * o + 5 * math.sin(max(0., t - stop - .6) * 22) * math.exp(-9 * max(0., t - stop - .6)) * (o > .99))
    _legs(P, legs, ease(stop + .10, stop + .50, t))
    P["core"].rotation_euler = (a, 0, 0)
    P["core"].location = Vector(P["core"]["rest"]) + V(0, y, (RS + .012 - CZ) * (1 - legs))
    s = ease(stop + .45, stop + .85, t)
    pose(P, "deck", (0, 0, 0), (0, 0, DECK * ease(stop + .10, stop + .40, t)))
    pose(P, "guns", (0, 0, 200 * max(0., t - stop - 1.05)), (0, 0, LIFT * s))
    _slide(P, ease(stop + .72, stop + .98, t))
    _rams(P)


_r = .635
SPEC = dict(floating=False, scale=.55, view=(-.62, -1, .50), size=1.7, pose=opened, hurt=hurt, move=move, anim=dict(view=(-.75, -1, .45), extent=6), closed=closed, view_closed=(-.62, -1, .30), contacts=[(math.cos(a) * _r, math.sin(a) * _r, .04) for a in DOWN], contacts_closed=[(0, 0, .16)])
