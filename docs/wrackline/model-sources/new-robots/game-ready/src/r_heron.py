"""HERON: a rail rifle with wings and legs. Flies to high ground, folds its wings, shoots, moves on.

The wings turn on one skewed hinge each (the way carrier aircraft stow theirs): 120 degrees about an axis that points out, back and up
takes a wing from flat beside the body to upright along the spine, leading edge down."""
import rk
from rk import *
from r_lurcher import cables, optic, rip, flat_bits

LIB["winding"] = dict(col="#2B211C", rough=.42, metal=.8, dust=.22, streak=.2, grain=.001, bump=.02, rv=.12)

A = RAD(6)                                      # the body sits a little nose down
O = V(0, .06, 1.46)
F, U = V(0, -math.cos(A), -math.sin(A)), V(0, -math.sin(A), math.cos(A))


def q(x, f, u):
    return O + X * x + F * f + U * u


CAP = (-.495, -.002)                              # (f, u) where the capacitor starts, and the way it points: straight back, clear of the folded wings
CD = (-F * .99 - U * .09).normalized()
PIV = {"L": q(.205, .185, .060), "R": q(-.205, .185, .060)}   # wing hinges


def _fold(s):
    """Folded wing as (axis, angle): span runs straight back along the flank; the wings lean together over the spine like a roof, leading edge low and outside."""
    d = (-F - U * .085 + X * s * .070).normalized()
    c = -U * .80 + X * s * .60
    c = (c - d * c.dot(d)).normalized()
    m = lambda e1, e2: Matrix((e1, e2, e1.cross(e2))).transposed()  # noqa: E731
    r = (m(d, c) @ m(X * s, F).transposed()).to_quaternion()
    return r.to_axis_angle()


def wing(P, n, k, up=0.):
    """k = 0 spread, 1 folded; up: degrees of dihedral when spread."""
    s = 1 if n == "L" else -1
    ax, an = _fold(s)
    e = (Quaternion(ax, an * k) @ Quaternion(F, RAD(s * up * (1 - k)))).to_euler("XYZ")
    pose(P, "wing_" + n, tuple(DEG(a) for a in e))
    for i in range(len(VANES)):                 # the shutter vanes lie shut over the fans in the folded wing and lean open in flight
        pose(P, f"vane_{n}{i}", (-(VSHUT + (VOPEN - VSHUT) * ease(.05, .75, 1 - k)), 0, 0))


def _body():
    part("body", O)
    half = [(0, -.125), (.050, -.125), (.108, -.060), (.128, .010), (.092, .092), (.034, .126), (0, .126)]

    def ring(f, sx, sz, du=0.):
        return [q(x * sx, f, z * sz + du) for x, z in mirror(half)]
    # deep keeled chest in front, waist behind: a wading bird and not an egg
    st = [(-.46, .50, .44, .024), (-.36, .70, .62, .024), (-.16, .98, .92, .008), (.10, 1.16, 1.14, -.010), (.30, 1.06, 1.08, -.012), (.44, .76, .80, -.006), (.52, .56, .58, -.010)]
    slot = kit.beam(q(0, .70, -.02), q(0, -.10, -.02), (.070, .112), (.070, .112), "shell", up=U, bevel=0)
    sheet = [kit.beam(q(0, f - .002, 0), q(0, f + .002, 0), (2, 2), (2, 2), "shell", up=U, bevel=0) for f in (-.26, .015, .365)]
    bays = [kit.beam(q(s * .102, -.24, .035), q(s * .102, -.06, .030), (.060, .070), (.070, .076), "shell", up=U, bevel=0) for s in (-1, 1)]
    doors = []                                  # charging hatch low on each side of the chest
    for s in (-1, 1):
        doors += hatch(q(s * .0877, .195, -.1137), X * s * .75 - U * .66, U * .75 + X * s * .66, .150, .050, ch=.22, t=.0045, depth=.008, r=.0042)
    hull([ring(*s) for s in st], "shell", .0045, sheet + [slot] + bays + doors, core="graphite", inset=.007)
    # slate keel under the chest: the front leading edge of the bird
    hull([[q(x * a, f, u) for x, u in ((-1, u0), (-.35, u0 - .034), (.35, u0 - .034), (1, u0), (.8, u0 + .03), (-.8, u0 + .03))] for f, a, u0 in ((-.14, .034, -.104), (.06, .056, -.140), (.26, .054, -.136), (.43, .030, -.100))],
         "slate", .003, [kit.beam(q(0, f - .0025, -.15), q(0, f + .0025, -.15), (1, 1), (1, 1), "slate", up=U, bevel=0) for f in (.02, .21)], core="graphite", inset=.004)
    for s in (-1, 1):
        # cooling bay in the flank: finned block set into the shell
        for i in range(8):
            c = q(s * .104, -.232 + i * .0235, .033)
            beam(c - U * .031, c + U * .031, (.0045, .046), (.0045, .046), "anodized", up=X, bevel=0)
        # shoulder: a faired block that carries the skewed hinge
        ax, _ = _fold(s)
        ax = Vector(ax) * (1 if ax.x * s > 0 else -1)
        p = PIV["L" if s > 0 else "R"]
        hull([[q(s * x, f, u) for f, u in ((f0, u0), (f1, u0 - .01), (f1 - .02, u1), (f0 + .03, u1 + .006))] for x, f0, f1, u0, u1 in ((.085, .06, .30, -.015, .092), (.150, .105, .262, .010, .090))], "graphite", .005)
        lathe([(.058, -.075), (.066, -.068), (.066, -.030), (.058, -.026), (0, -.026)], p, ax, "graphite", seg=56, angle=25)
        ring_of(screw, p - ax * .072, -ax, .050, 8, r=.0036)
        cable([q(s * .098, .00, .070), q(s * .138, .02, .080), q(s * .168, .09, .080), q(s * .178, .145, .066)], .0075, "cablejacket", res=10)
        # hips: stout block under the waist, seen from the side as the bird's thigh root
        hull([[q(s * x, f, u) for f, u in ((-.215, u0), (-.030, u0), (-.055, u1), (-.170, u1))] for x, u0, u1 in ((.030, -.085, -.200), (.092, -.080, -.205))], "graphite", .006)
        screws([q(s * .094, f, -.105) for f in (-.185, -.065)], X * s, .0055)
        screws([q(s * .086, f, .108) for f in (.045, .335)], X * s * .8 + U * .6, .0048)
        tk = (X * s * .97 + U * -.24)
        ticks(q(s * .1465, .195, -.018), tk, U, 3, .008, .032, .008, slant=.4)
    # rump: capacitor drum on a boom. It is the counterweight for the rail and the thing to shoot at
    a = q(0, *CAP)
    beam(q(0, -.40, .014), a + CD * .02, (.110, .100), (.120, .110), "graphite", up=U, bevel=.006)
    part("weak_cap", a, "body")
    r = .070
    rod(a, a + CD * .30, .034, "amber_deep", seg=32)
    m = frame(a, a + CD)
    for i in range(9):
        t = 2 * math.pi * i / 9
        o = (m.to_3x3() @ V(math.cos(t), math.sin(t), 0)) * .056
        rod(a + o + CD * .035, a + o + CD * .245, .0165, "amber_cell", seg=24)
        o = (m.to_3x3() @ V(math.cos(t + math.pi / 9), math.sin(t + math.pi / 9), 0)) * .076
        if i % 3 == 0:
            beam(a + o + CD * .02, a + o + CD * .26, (.012, .010), (.012, .010), "graphite", up=o, bevel=.002)
    for z0, z1, rr in ((0, .040, .086), (.130, .148, .082), (.236, .285, .086)):
        lathe([(0, z0), (rr * .93, z0), (rr, z0 + .006), (rr, z1 - .006), (rr * .93, z1), (0, z1)], a, CD, "graphite", seg=64, angle=28)
    ring_of(screw, a + CD * .285, CD, .064, 6, r=.0055)
    # tail: two slate vanes and a spike, carried by the drum
    b = a + CD * .285
    lathe([(.050, 0), (.050, .020), (.030, .055), (.018, .075), (0, .075)], b, CD, "gunmetal", seg=40)
    e = b + CD * .045
    up = CD.cross(X)
    up = up if up.z > 0 else -up
    for s in (-1, 1):
        w = (X * s * .98 + up * .12).normalized()
        n = CD.cross(w).normalized()
        hull([[e + w * x + CD * y + n * t for x, y in ((.012, -.02), (.080, .030), (.150, .265), (.120, .315), (.050, .190), (.012, .130))] for t in (-.0045, .0045)], "slate", .002)
        beam(e + w * .030 + CD * .0, e + w * .105 + CD * .240, (.012, .018), (.007, .012), "graphite", up=n, bevel=.002)
        screws([e + w * x + CD * y + n * .0045 * (1 if n.z > 0 else -1) for x, y in ((.050, .015), (.028, .100))], n if n.z > 0 else -n, .0042)
    _head()


def _head():
    """Sensor head: a blunt hood with one big camera in a flat glass face and a rangefinder pod on each side. Nothing on it points like a bill."""
    part("head", q(0, .335, .10), "body")
    rod(q(0, .335, .075), q(0, .335, .185), .034, "carbon", seg=32)
    lathe([(.050, 0), (.050, .018), (.040, .024), (.040, .034)], q(0, .335, .112), U, "graphite", seg=48, angle=28)
    z = .222
    limb(q(0, .195, z + .004), q(0, .452, z), [(0, .040, .026, .5, 0, .012), (.22, .070, .050, .42), (.55, .080, .060, .36), (1, .076, .056, .34)], "shell", up=U, gaps=(.40,),
         cuts=[kit.beam(q(0, .436, z), q(0, .60, z), (.128, .084), (.128, .084), "shell", up=U, bevel=.006)], core="graphite", bevel=.0035, inset=.006)
    beam(q(0, .428, z), q(0, .440, z), (.126, .082), (.122, .078), "glass", up=U, bevel=.003)
    c = q(-.024, .440, z - .002)                 # main camera, off centre: the rail needs a sight and not a face
    lathe([(.037, 0), (.037, .010), (.034, .014), (.030, .014)], c, F, "graphite", seg=56, angle=28)
    optic(c + F * .020, F, .029, depth=.03)
    optic(q(.036, .447, z + .016), F, .0125, depth=.015)
    eye(q(.036, .446, z - .020), F, .0080)
    # brow visor against the sun, slate
    hull([[q(x * w, f, u + h) for x, h in ((-1, -.026), (-.62, 0), (.62, 0), (1, -.026), (1, -.031), (.60, -.006), (-.60, -.006), (-1, -.031))] for f, w, u in ((.330, .083, .289), (.420, .084, .288), (.497, .074, .281))], "slate", .0015)
    screws([q(x, .352, .2895) for x in (-.040, .040)], U, .0045)
    for s in (-1, 1):
        # stereo rangefinder: one pod each side on a stub arm
        beam(q(s * .070, .365, z - .006), q(s * .104, .365, z - .006), (.050, .030), (.040, .024), "graphite", up=U, bevel=.003)
        limb(q(s * .116, .300, z - .006), q(s * .116, .428, z - .006), [(0, .012, .014, .5), (.15, .019, .024, .5), (.8, .019, .024, .5), (1, .017, .021, .5)], "slate", up=U, gaps=(.70,), bevel=.002, inset=.004)
        optic(q(s * .116, .433, z - .006), F, .0140, depth=.02)
        for k, (l, u) in enumerate(((.17, .262), (.12, .240))):                 # swept aerial blades
            hull([[q(s * x, f, zz) for f, zz in ((.29, u0 - .010), (.24, u0 + .004), (.29 - l, u + .032 - k * .02), (.29 - l + .02, u + .022 - k * .02))] for x, u0 in ((.040 + k * .022, .262 - k * .020), (.045 + k * .022, .261 - k * .020))], "slate", .0015)


def _rail():
    part("rail", q(0, .0, -.02), "body")
    z = -.020
    T = 1.46                                    # muzzle
    limb(q(0, -.06, z), q(0, .46, z), [(0, .028, .046, .4), (1, .028, .046, .4)], "graphite", bevel=.003)
    hull([[q(x, f, u) for x, u in ((-w, z + h * .35), (-w, z + h), (-w * .5, z + h + .016), (w * .5, z + h + .016), (w, z + h), (w, z + h * .35))] for f, w, h in ((.47, .044, .052), (.66, .038, .047), (.98, .029, .036), (1.10, .020, .028))],
         "shell", .003, [kit.beam(q(0, f - .002, 0), q(0, f + .002, 0), (1, 1), (1, 1), "shell", up=U, bevel=0) for f in (.70, .93)], core="graphite", inset=.004)
    for o in (-1, 1):
        beam(q(0, .40, z + o * .042), q(0, T - .10, z + o * .024), (.046, .024), (.024, .014), "carbon", up=U, bevel=.002)
    hull([[q(x, f, u) for x, u in ((-w, z - h * .5), (-w * .6, z - h - .012), (w * .6, z - h - .012), (w, z - h * .5))] for f, w, h in ((.46, .036, .056), (.74, .031, .047), (.90, .022, .036))], "slate", .002)
    # coil stages: dark bobbin with thin copper turns, a gap of black air between the stages
    for i in range(9):
        f = .515 + i * .088
        w = 1 - (f - .5) * .46
        for g in (0, .056):
            beam(q(0, f + g, z), q(0, f + g + .008, z), (.066 * w, .070 * w), (.066 * w, .070 * w), "graphite", up=U, bevel=.0015)
        if getattr(rk, "TURNING", False):       # the game lights the stages one after another: each winding is a part of its own
            part(f"coil_{i}", q(0, f + .032, z), "rail")
        beam(q(0, f, z), q(0, f + .06, z), (.046 * w, .050 * w), (.046 * w, .050 * w), "graphite", up=U, bevel=0)
        for k in range(7):
            g = f + .0105 + k * .0066
            beam(q(0, g, z), q(0, g + .0050, z), (.055 * w, .059 * w), (.055 * w, .059 * w), "winding", up=U, bevel=.0012)
        part("rail")
    rod(q(0, .40, z), q(0, T - .1, z), .0125, "gunmetal", seg=28)
    ob = limb(q(0, T - .17, z), q(0, T, z), [(0, .020, .031, .4), (.22, .027, .038, .4), (.80, .024, .034, .4), (1, .017, .025, .4)], "graphite", bevel=0)
    cut(ob, kit.rod(q(0, T - .1, z), q(0, T + .1, z), .0095, "graphite", seg=28), *[kit.beam(q(-.1, T - .125 + i * .036, z), q(.1, T - .125 + i * .036, z), (.013, .030), (.013, .030), "graphite", up=U, bevel=0) for i in range(3)], bevel=.001)
    for f in (.485, .765, 1.030):
        w = 1 - (f - .47) * .44
        beam(q(0, f, z - .001), q(0, f + .024, z - .001), (.080 * w, .124 * w), (.080 * w, .124 * w), "graphite", up=U, bevel=.004)
        for s in (-1, 1):
            screws([q(s * .040 * w, f + .012, z + o * .040 * w) for o in (-1, 1)], X * s, .0045)
    for s in (-1, 1):                           # power leads from the body into the first stage
        hose([q(s * .066, .33, -.112), q(s * .078, .42, -.112), q(s * .062, .50, -.088), q(s * .040, .555, -.058)], .0085)


# wing outline: (span, chord), leading edge first, chord positive towards the front
LE = [(.000, .040), (.110, .062), (.360, .058), (.600, .036), (.800, .002), (.930, -.058), (.990, -.145)]
VANES = [(-.018 - .0605 * i, a, b) for i, (a, b) in enumerate(((.140, .845), (.124, .925), (.122, .952), (.126, .950), (.142, .905), (.180, .800), (.235, .640)))]    # (chord, first and last span)
VOPEN = 52                                        # in flight their top edges lean forward like intake louvres
VSHUT, VN = 5.5, .056                            # shut they overlap like slates; height of their pins over the wing
TE = [(.962, -.250), (.880, -.318), (.760, -.346), (.630, -.366), (.520, -.428), (.350, -.458), (.190, -.420), (.090, -.320), (.040, -.180), (.000, -.075)]
FANS = (("F", .345, -.205, .210), ("B", .757, -.182, .145))   # name, span, chord, radius


def _wing(s):
    k = "L" if s > 0 else "R"
    piv = PIV[k]
    W = "wing_" + k
    part(W, piv, "body")
    n = U
    w = lambda a, b, u=0.: piv + X * s * a + F * b + n * u  # noqa: E731
    P = LE + TE
    cen = (.52, -.19)

    def lay(u, i=0.):
        out = []
        for a, b in P:
            d = math.hypot(a - cen[0], b - cen[1])
            out.append(w(a + (cen[0] - a) * i / d, b + (cen[1] - b) * i / d, u))
        return out
    holes = lambda e, m: [kit.rod(w(a, b, -.3), w(a, b, .3), r + e, m, seg=80) for _, a, b, r in FANS]  # noqa: E731
    ax, _ = _fold(s)
    ax = Vector(ax) * (1 if ax.x * s > 0 else -1)
    clear = lambda r: kit.rod(piv - ax * .12, piv + ax * .12, r, "shell", seg=48)  # noqa: E731  room for the hinge drum
    seams = [kit.beam(w(.565, .3, -.2), w(.555, -.1, -.2), (.004, 2), (.004, 2), "shell", up=n, bevel=0), kit.beam(w(.565, -.33, -.2), w(.565, -.7, -.2), (.004, 2), (.004, 2), "shell", up=n, bevel=0),
             kit.beam(w(.13, .3, -.2), w(.15, -.12, -.2), (.004, 2), (.004, 2), "shell", up=n, bevel=0), kit.beam(w(.35, -.40, -.2), w(.35, -.7, -.2), (.004, 2), (.004, 2), "shell", up=n, bevel=0)]
    hull([lay(-.024, .016), lay(-.010), lay(.012), lay(.026, .016)], "shell", .003, holes(.004, "shell") + seams + [clear(.071)])
    cr = hull([lay(-.019, .020), lay(-.008, .006), lay(.010, .006), lay(.021, .020)], "graphite", 0)
    cut(cr, *holes(.006, "graphite"), clear(.074), bevel=0)
    # arm bone along the leading edge: root forging, tapered spar, wrist, slate leading edge
    hub(piv + ax * .022, ax, .060, .090, fins=3)
    beam(w(.030, .000), w(.150, .022), (.080, .070), (.062, .056), "graphite", up=n, bevel=.007)
    limb(w(.115, .036), w(.590, .016), [(0, .026, .036, .5), (.15, .030, .043, .5), (.85, .022, .034, .5), (1, .018, .026, .5)], "slate", up=n, gaps=(.40,), bevel=.003, inset=.005)
    limb(w(.600, .014), w(.940, -.082), [(0, .020, .030, .5), (.15, .022, .033, .5), (.8, .015, .024, .5), (1, .009, .014, .5)], "slate", up=n, bevel=.003)
    disc(w(.597, .014), n, .030, .074, "graphite", seg=44, bevel=.004)
    for o in (-1, 1):
        screws([w(.597, .014, o * .037)], n * o, .0095)
    # fans
    for nm, a, b, r in FANS:
        p = w(a, b)
        full_ring(p, n, [(r - .004, -.040), (r + .010, -.045), (r + .014, -.040), (r + .014, .038), (r + .006, .046), (r - .006, .040), (r - .010, 0)], "graphite", seg=112)
        for i in range(3):
            g = 2 * math.pi * i / 3 + .5
            e = X * math.cos(g) + F * math.sin(g)
            beam(p + e * .03 - n * .034, p + e * r - n * .030, (.011, .026), (.008, .020), "carbon", up=n, bevel=.0015)
        lathe([(0, -.060), (.028, -.054), (.044, -.036), (.046, -.006), (.032, .004), (0, .004)], p, n, "graphite", seg=48)
        part("rotor_" + k + nm, p, W)
        blades(p + n * .001, r - .010, 6 if nm == "F" else 5, r0=.19, chord=.23, sweep=.3, pitch=.42, axis=n, cw=s * (1 if nm == "F" else -1))
        lathe([(.032, -.010), (.036, .004), (.024, .018), (0, .021)], p + n * .001, n, "anodized", seg=36)
        part(W)
    # shutters: seven long vanes over both fans, on three ribs. Shut they are the feathers of the folded wing, open they stand on edge in the air stream
    for pts in ((( .100, -.005), (.112, -.300), (.225, -.408)), ((.571, -.005), (.571, -.384)), ((.880, -.020), (.950, -.110), (.950, -.235), (.882, -.300))):
        for (a0, b0), (a1, b1) in zip(pts, pts[1:]):
            beam(w(a0, b0, .032), w(a1, b1, .032), (.014, .020), (.014, .020), "graphite", up=n, bevel=.002)
    for i, (b, a0, a1) in enumerate(VANES):
        part(W)
        for a in (a0 + .012, .571, a1 - .030):
            beam(w(a, b, .030), w(a, b, VN), (.016, .012), (.012, .008), "graphite", up=X, bevel=.0015)
        part(f"vane_{k}{i}", w((a0 + a1) / 2, b, VN), W)
        h, t = .0325, .0022
        am = a1 - .20 - .02 * (i % 2)
        for x0, x1, m_, tip in ((a0, am - .002, "shell", 0), (am + .002, a1, "slate", .045)):
            out = [(x0 + (.010 if not tip else 0), h), (x0, h - .010 if not tip else h), (x0, -h + (.010 if not tip else 0)), (x0 + (.010 if not tip else 0), -h), (x1 - tip * 1.5, -h), (x1 - tip * .2, -h * .55), (x1, 0), (x1 - tip * .6, h)] if tip else [(x0 + .012, h), (x0, h - .012), (x0, -h + .012), (x0 + .012, -h), (x1, -h), (x1, h)]
            hull([[w(x, b + y, VN + o) for x, y in out] for o in (-t, t)], m_, .0012)
        rod(w(a0 + .006, b, VN - .004), w(a1 - .05, b, VN - .004), .0042, "graphite", seg=12)
        beam(w(am - .02, b, VN), w(am + .02, b, VN), (.030, .0075), (.030, .0075), "graphite", up=n, bevel=.001)
    part(W)
    # primaries: five overlapping slate vanes on their own hinge strip at the wing tip, they steer the bird
    H = [(.974, -.165), (.957, -.226), (.915, -.276), (.850, -.310), (.770, -.330)]
    D_ = [(1., -.06), (1., -.16), (.98, -.27), (.95, -.38), (.90, -.50)]
    for i, ((a, b), (da, db), l) in enumerate(zip(H, D_, (.340, .345, .320, .285, .240))):
        d = (X * s * da + F * db).normalized()
        t = n.cross(d)
        c = w(a, b, -.004 + .0055 * (i % 2))
        beam(c - d * .020, c + d * .030, (.050, .026), (.046, .018), "graphite", up=n, bevel=.003)
        c = c + d * .018
        hull([[c + t * x + d * y + n * z for x, y in ((-.030, 0), (.030, 0), (.040, l * .60), (.020, l), (-.012, l * .90), (-.040, l * .50))] for z in (-.0035, .0035)], "slate", .0015)
        beam(c + d * .01, c + d * l * .80, (.007, .013), (.004, .009), "graphite", up=n, bevel=.001)
    for o in (-1, 1):
        screws([w(a, b, o * (.026 if o > 0 else .024)) for a, b in ((.075, -.20), (.10, -.30), (.215, -.415), (.455, -.425), (.553, -.020), (.600, -.350), (.555, -.345))], n * o, .0045)
    ticks(w(.558, -.075, .0262), n, F, 2, .009, .030, .009, "mark", slant=.4)
    cable([w(.06, -.03, -.034), w(.13, -.03, -.036), w(.20, -.035, -.036), w(.24, -.06, -.030)], .0065, "cablejacket", res=8)


HIP, KNEE, HOCK, FOOT = V(.128, .16, 1.285), V(.165, -.055, .985), V(.185, .275, .560), V(.195, .045, .070)


def _leg(s):
    k = "L" if s > 0 else "R"
    hip, knee, hock, foot = (V(p.x * s, p.y, p.z) for p in (HIP, KNEE, HOCK, FOOT))
    ax = X * s
    part("thigh_" + k, hip, "body")
    hub(hip, ax, .074, .096)
    a, b = hip + ax * .040, knee + ax * .004
    d = (b - a).normalized()
    sd = d.cross(ax).normalized()
    limb(a, b, [(0, .030, .062, .5), (.22, .040, .086, .5), (.72, .034, .062, .5), (1, .027, .046, .5)], "shell", up=F, gaps=(.55,), bevel=.004, inset=.008)
    rod(a, b, .020, "carbon", seg=28)
    screws([a.lerp(b, .30) + ax * .0405 + sd * o for o in (-.030, .030)], ax, .0055)
    part("shin_" + k, knee, "thigh_" + k)
    hub(knee, ax, .054, .092, fins=3)
    rod(knee, hock, .0215, "carbon", seg=28)
    limb(knee.lerp(hock, .09), knee.lerp(hock, .72), [(0, .028, .044, .5), (.2, .036, .062, .5), (.75, .028, .044, .5), (1, .023, .031, .5)], "shell", up=F, gaps=(.42,), bevel=.0035)
    d = (hock - knee).normalized()
    sd = d.cross(ax).normalized()
    for o in (-1, 1):                           # paired rams behind the shin work the hock like tendons
        cylinder(knee + sd * -.052 + d * .075 + ax * o * .022, hock - sd * .044 - d * .012 + ax * o * .022, .0125, barrel="graphite")
    beam(knee + sd * -.030 + d * .072, knee + sd * -.058 + d * .076, (.062, .026), (.056, .022), "graphite", up=d, bevel=.003)
    part("foot_" + k, hock, "shin_" + k)
    hub(hock, ax, .046, .080, fins=3)
    beam(hock - sd * .018, hock - sd * .050, (.060, .034), (.056, .024), "graphite", up=d, bevel=.003)
    d2 = (foot - hock).normalized()
    s2 = d2.cross(ax).normalized()
    rod(hock, foot, .0205, "carbon", seg=28)
    limb(hock.lerp(foot, .08), hock.lerp(foot, .66), [(0, .025, .038, .5), (.18, .030, .048, .5), (.8, .022, .031, .5), (1, .019, .023, .5)], "slate", up=F, gaps=(.55,), bevel=.0035, inset=.005)
    rod(hock.lerp(foot, .64) - s2 * .024, hock.lerp(foot, .93) - s2 * .021, .0065, "chrome", seg=20)
    lathe([(.029, 0), (.029, .024), (.024, .030)], hock.lerp(foot, .84), d2, "graphite", seg=36)
    part("toes_" + k, foot, "foot_" + k)
    ball(foot, .037, "graphite", seg=32)
    disc(foot, ax, .027, .086, "alu", seg=32)
    for a_, L in ((-32, .255), (0, .290), (32, .255), (180, .185)):     # long wading toes: two joints, claw, rubber sole
        u = V(math.sin(RAD(a_)), -math.cos(RAD(a_)), 0)
        t = Z.cross(u)
        m = foot + u * L * .48 + Z * -.012
        e = V(foot.x, foot.y, .017) + u * L
        beam(foot + u * .018, m, (.037, .040), (.029, .032), "graphite", bevel=.004)
        disc(m, t, .0195, .036, "anodized", seg=28)
        beam(m + u * .006, e, (.028, .030), (.018, .020), "shell2", bevel=.003)
        rod(e - u * .004, V(e.x, e.y, -.012) + u * .034, .0105, "steel", r2=.002, seg=14)
        beam(m - Z * .021, e - Z * .011, (.024, .009), (.017, .008), "rubber", bevel=.0015)


def build():
    _body()
    _rail()
    for s in (-1, 1):
        _wing(s)
        _leg(s)


def perch(P):
    for n in "LR":
        wing(P, n, 1.)
    pose(P, "head", (0, 0, 10))


def _rotors(P, deg, f):
    for i, n in enumerate(sorted(q_ for q_ in P if q_.startswith("rotor"))):
        w = 1 if i % 2 else -1
        spin(P, n, U, deg * w, f * w + 30 * i)


def petals(P, name, at, d, side, rx, ry, n=9, seed=1, mat_="shell"):
    """Peels the skin outward round a wound: ragged tongues of shell joined to the part, so soot and bends work on them too. Rest pose."""
    ob = P[name]
    piv = rk.PIV[name]
    rr = random.Random(seed)
    c, d = Vector(at) - piv, Vector(d).normalized()
    x = Vector(side).normalized()
    y = d.cross(x)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    rest = bm.verts.layers.float_vector.get("rest")
    k = next((i for i, m in enumerate(ob.data.materials) if m.name.startswith(mat_)), 0)
    for i in range(n):
        a, w = 2 * math.pi * (i + rr.uniform(-.2, .2)) / n, math.pi / n * rr.uniform(.8, 1.15)
        e = lambda b, g: x * math.cos(b) * rx * g + y * math.sin(b) * ry * g  # noqa: E731
        l, fl, tw = rr.uniform(.030, .085), rr.uniform(1.15, 1.75), rr.uniform(-.5, .5) * w
        P_ = [c + e(a - w, 1.) - d * .035, c + e(a + w, 1.) - d * .035, c + e(a + w * .8 + tw, 1.12) + d * l * .35, c + e(a + w * .25 + tw, fl) + d * l, c + e(a - w * .35 + tw, fl * .96) + d * l * .80, c + e(a - w * .85 + tw, 1.10) + d * l * .25]
        o = [bm.verts.new(q_) for q_ in P_]
        u = [bm.verts.new(q_ - e(a, 1.).normalized() * .004) for q_ in P_]
        for v in o + u:
            if rest:
                v[rest] = v.co + piv
        fs = [bm.faces.new(o), bm.faces.new(u[::-1])] + [bm.faces.new((o[j], u[j], u[(j + 1) % 6], o[(j + 1) % 6])) for j in range(6)]
        for f in fs:
            f.material_index = k
        bmesh.ops.recalc_face_normals(bm, faces=fs)
    bm.to_mesh(ob.data)
    bm.free()


def strut(P, name, pts, r, mat_):
    """Bent and snapped rod inside a wound, points in the rest pose."""
    cu = D.curves.new("strut", "CURVE")
    cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.use_fill_caps = "3D", r, 6, True
    sp = cu.splines.new("POLY")
    sp.points.add(len(pts) - 1)
    for a, b in zip(sp.points, pts):
        a.co = (*b, 1)
    ob = D.objects.new("strut", cu)
    cu.materials.append(D.materials.get(mat_) or D.materials["graphite"])
    ob.parent = P[name]
    C.scene.collection.objects.link(ob)


LEG = (-68, 5, 58)


def hurt(P):
    """Right leg shot off below the knee: it cannot perch any more and has to shoot from a wobbling hover. The leg lies in the mud."""
    for n in "LR":
        wing(P, n, 0., 10)
    pose(P, "body", (2, 4, -4), (0, 0, .04))
    pose(P, "thigh_R", (14, 3, 0))
    pose(P, "shin_R", (-8, 0, 0))
    pose(P, "thigh_L", (-44, -3, 0))
    pose(P, "shin_L", (48, 0, 0))
    pose(P, "foot_L", (6, 0, 0))
    pose(P, "toes_L", (34, 0, 0))
    pose(P, "head", (0, 0, 12))
    _rotors(P, 26, 0)
    knee, hock = V(-KNEE.x, KNEE.y, KNEE.z), V(-HOCK.x, HOCK.y, HOCK.z)
    d = (hock - knee).normalized()
    at = knee.lerp(hock, .40)
    # the leg in the mud keeps the lower end of its shin, stretched out behind the hock
    frag = P["shin_R"].copy()
    frag.data = P["shin_R"].data.copy()
    frag.parent = P["foot_R"]
    frag.rotation_euler = (RAD(-60), 0, 0)
    frag.location = Matrix.Rotation(RAD(-60), 3, "X") @ (KNEE - HOCK) * 1.
    frag.location.x = (hock - knee).x * -1.
    C.scene.collection.objects.link(frag)
    P["frag_R"], rk.PIV["frag_R"] = frag, rk.PIV["shin_R"]
    rip(P, "frag_R", knee.lerp(hock, .53), -d, seed=6, jag=.035, n=17, curl=.012, deep=dict(carbon=.05, chrome=.07, steel=.07))
    pose(P, "toes_R", (66, 0, 0))
    lay(P, "foot_R", (-.30, -.75), LEG, sink=.042)
    C.view_layer.update()
    tear(P, "shin_R", at, d, seed=5, jag=.060, n=9)
    petals(P, "shin_R", at, d, X, .037, .060, 9, 3)
    bend(P, "shin_R", at - d * .13, d, 13, X, .12)
    sd = d.cross(X).normalized()
    o = lambda a, b, c=0.: d * a + sd * b + X * c  # noqa: E731
    strut(P, "shin_R", [o(.03, 0), o(.17, -.012), o(.245, -.030), o(.290, -.085, -.02), o(.325, -.120, -.03)], .0195, "carbon")
    for c, b in ((-.022, .055), (.022, .10)):   # the two rams, one kinked, one pulled apart
        strut(P, "shin_R", [o(.10, .046, c), o(.21, .050, c), o(.285, .050 + b * .5, c * 1.6), o(.36 + b * .4, .060 + b, c * 2)], .0075, "chrome")
    burn(P, ["shin_R"], at + d * .02, .30)
    burn(P, ["thigh_R"], knee, .26)
    burn(P, ["frag_R"], knee.lerp(hock, .53), .24)
    cables(P, "shin_R", at - d * .02, d, .34, .0068, 9, 3, 2.4)
    cables(P, "frag_R", knee.lerp(hock, .57), -d, .22, .0062, 6, 8, 2.0, floor=.010)
    scatter((-.42, -.58), 12, .55, (.02, .07), seed=4)
    flat_bits()
    smoke(world(P, "shin_R", d * .15), .95, .045, .16, (.50, .9), 24.)


def move(P, t):
    """From the perch: unfolds its wings, fans wind up, pushes off, legs trail."""
    k = ease(.12, 1.10, t)
    up = 1.15 * ease(1.25, 2.9, t) ** 1.3 - .10 * ease(.75, 1.15, t) * (1 - ease(1.2, 1.5, t))
    for n in "LR":
        wing(P, n, 1 - k, 10 * ease(1.1, 1.5, t) - 4 * ease(1.7, 2.4, t))
    sp = ease(.6, 1.5, t)
    _rotors(P, 2 + 26 * sp, t * 300 + max(0, t - .6) ** 2 * 900)
    pitch = 5 * ease(1.2, 1.9, t)
    fwd = -.7 * ease(1.5, 3., t) ** 1.5
    pose(P, "body", (pitch, 2.0 * math.sin(3 * t) * ease(1.4, 2., t), 0), (0, fwd, up))
    m = Matrix.Translation(O + V(0, fwd, up)) @ Euler((RAD(pitch), 0, 0)).to_matrix().to_4x4() @ Matrix.Translation(-O)
    for s, n in ((1, "L"), (-1, "R")):
        pts = [V(p.x * s, p.y, p.z) for p in (HIP, KNEE, HOCK, FOOT)]
        air = max(0., up - .16)
        tr = ease(0, .5, air)
        tip = min(1, max(0, up) / .16)            # the heel comes up first, the toes push last
        reach(P, ("thigh_" + n, "shin_" + n, "foot_" + n), pts, (s * .195, .045 + .46 * tr + fwd * tr, .070 + air * .93), m, lift=RAD(34 * tip + 26 * tr))
        pose(P, "toes_" + n, (-34 * tip * (1 - tr) + 42 * tr, 0, 0))
    pose(P, "head", (0, 0, 10 - 32 * ease(.2, .5, t) + 40 * ease(1.0, 1.4, t)))


SPEC = dict(floating=False, scale=.7, view=(-1, -.80, .10), view_hurt=(-.95, -1, .06), size=2.0, pose=perch, hurt=hurt, move=move, anim=dict(view=(-.80, -1, .52), go=lambda t: V(0, 0, .55 * ease(1.25, 3., t))),
            contacts=[(.195, 0, .20), (-.195, 0, .20)], contacts_hurt=[(-.30, -.75, .15), (-.04, -.91, .14), (.20, -1.06, .22), (-.52, -.61, .14)])
