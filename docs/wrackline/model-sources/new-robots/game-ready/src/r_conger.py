"""CONGER: screw-driven eel for the mud. Shoot a joint and it breaks in two; the half with the head keeps coming."""
import rk
from rk import *

N = 5                                           # body sections behind the head
LEN = [.74, .72, .66, .60, .54]                 # they get shorter,
K = [1.0, 1.05, 1.02, .93, .82, .69]            # thinner (scale at every joint)
Y0 = -1.55                                      # first joint
YJ = [Y0 + sum(LEN[:i]) for i in range(N + 1)]
H = .335                                        # height of the spine at the neck
HJ = [H, .335, .330, .312, .288, .262]          # and lower toward the tail
SR = [.122, .126, .116, .104, .090]             # radius of the screws
GAP = .062                                      # from a joint to the end of the shell


def helix(p1, p2, r0, r1, turns, hand, material="gunmetal", blade="steel"):
    """Archimedes screw: a tapered drum with one deep flight."""
    p1, p2 = Vector(p1), Vector(p2)
    L = (p2 - p1).length
    lathe([(r0 * .45, 0), (r0 * .82, L * .05), (r0, L * .14), (r0, L * .86), (r0 * .82, L * .95), (r0 * .45, L)], p1, p2 - p1, material, seg=48, angle=30)
    m = frame(p1, p2)
    bm = bmesh.new()
    k = int(turns * 40)
    rings = []
    for i in range(k + 1):
        t = i / k
        a = hand * 2 * math.pi * turns * t
        e = min(1, min(t, 1 - t) / .10)
        ro = r0 * .7 + (r1 - r0 * .7) * (e * (2 - e))
        z = L * (.04 + .92 * t)
        u = V(math.cos(a), math.sin(a), 0)
        rings.append([bm.verts.new(m @ (u * q + V(0, 0, z + o))) for q, o in ((r0 * .55, -.011), (ro * .97, -.0045), (ro, 0), (ro * .97, .0045), (r0 * .55, .011))])
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    for a, b in zip(rings, rings[1:]):
        for j in range(5):
            bm.faces.new((a[j], a[(j + 1) % 5], b[(j + 1) % 5], b[j]))
    kit._finish(bm, blade, angle=40)


def sect(y, w, h, zc=H, up=1.):
    """Cross-section: broad keel, sharp shoulder, narrow back."""
    half = [(0, -.095 * h), (.090 * w, -.095 * h), (.168 * w, -.030 * h), (.172 * w, .015 * h), (.108 * w, .118 * h * up), (.045 * w, .152 * h * up), (0, .152 * h * up)]
    return [V(x, y, zc + z) for x, z in mirror(half)]


def _joint(i, parent):
    """Universal joint with its amber motor ring bare all the way round. The spine runs on into both shells."""
    y, h, k = YJ[i - 1], HJ[i - 1], K[i - 1]
    part(f"weak_joint_{i}", (0, y, h), parent)
    c = V(0, y, h)
    full_ring(c, Y, [(.076 * k, -.030), (.104 * k, -.030), (.104 * k, .030), (.076 * k, .030)], "amber_cell", seg=64)
    n = 12 if i < 4 else 9
    for j in range(n):
        u = V(math.cos(2 * math.pi * j / n), 0, math.sin(2 * math.pi * j / n))
        beam(c + u * .102 * k - Y * .036, c + u * .102 * k + Y * .036, (.011, .016), (.011, .016), "anodized", up=u, bevel=0)
    for o in (-1, 1):
        full_ring(c + Y * o * .040, Y, [(.060 * k, -.010), (.112 * k, -.010), (.112 * k, .010), (.060 * k, .010)], "graphite", seg=64)
    rod(c - Y * .085, c + Y * .085, .058 * k, "graphite", seg=40)
    rod(c - Y * .20, c + Y * .20, .034 * k, "steel", seg=32)
    for o in (-1, 1):
        for q in (.125, .150, .175):
            torus(c + Y * o * q, Y, .036 * k, .006, "rubber", seg=32, rseg=8)


def _drive(i, ends, xs, zc, k):
    """Screws on trailing arms, one each side, under a fender rail."""
    a, b = ends
    n, r = f"seg_{i}", SR[i - 1]
    z = r + .008
    for s in (-1, 1):
        x = s * xs
        for y in (a + .030, b - .030):
            hull([[V(x * .52 + s * o * .020 * k, y + q, zc - .055 * k) for o, q in ((-1, -.026), (1, -.026), (1, .026), (-1, .026))],
                  [V(x + s * o * .016 * k, y + q, z + .045 * k) for o, q in ((-1, -.026), (1, -.026), (1, .026), (-1, .026))],
                  [V(x + s * o * .016 * k, y + q, z - .012) for o, q in ((-1, -.018), (1, -.018), (1, .018), (-1, .018))]], "graphite", .004)
            disc((x, y, z), Y, .042 * k, .044, "graphite", seg=36)
            disc((x, y, z), Y, .018 * k, .054, "steel", seg=24)
        # fender: follows the shell on long sections, a bare skid rail on the short ones
        if i in (1, 3):
            rim = [(R * math.sin(RAD(w)), R * math.cos(RAD(w))) for R, w in ((r + .010, 4), (r + .010, 28), (r + .010, 50), (r + .021, 51), (r + .021, 28), (r + .021, 4))]      # clear of the blades all round
            hull([[V(x + s * p, y, z + q) for p, q in rim] for y in (a + .05, b - .05)], "shell2", .002, [slab("y", (a + b) / 2, .005)])
        elif i in (2, 4):
            beam((x + s * .64 * (r + .024), a + .030, z + .77 * (r + .024)), (x + s * .64 * (r + .024), b - .030, z + .77 * (r + .024)), (.014, .040), (.014, .030), "slate", up=Z, bevel=.003)
        for y in (a + .034, b - .034):
            beam((x, y, z + .03), (x + s * .64 * (r + (.024 if i % 2 == 0 else .008)), y, z + .77 * (r + (.024 if i % 2 == 0 else .008))), (.024, .020), (.022, .016), "graphite", up=Y, bevel=.002)
        part(f"screw_{i}{'L' if s > 0 else 'R'}", (x, (a + b) / 2, z), n)
        helix((x, a + .050, z), (x, b - .050, z), r * .50, r, (2.7, 2.6, 2.4, 2.2, 2.0)[i - 1], s)
        part(n)


def _section(i, parent):
    y0, y1 = YJ[i - 1], YJ[i]
    n = f"seg_{i}"
    part(n, (0, y0, HJ[i - 1]), parent)
    a, b = y0 + GAP, y1 - GAP
    L = b - a
    at = lambda q: a + L * q  # noqa: E731
    kk = lambda q: K[i - 1] + (K[i] - K[i - 1]) * q  # noqa: E731
    zc = lambda q: HJ[i - 1] + (HJ[i] - HJ[i - 1]) * (GAP + L * q) / (y1 - y0)  # noqa: E731

    def S(q, w=1., h=1.):
        return sect(at(q), w * kk(q), h * kk(q), zc(q))

    def P(q, x, z, s=1):
        """Point given in the units of the cross-section."""
        return V(s * x * kk(q), at(q), zc(q) + z * kk(q))
    up = lambda s: V(s * .85, 0, .53)  # noqa: E731   normal of the upper flank
    lo = lambda s: V(s * .64, 0, -.77)  # noqa: E731  and of the lower one
    for q in (.16, .84):                        # bulkheads, seen when the shell is torn open
        disc((0, at(q), zc(q)), Y, .085 * kk(q), .014, "anodized", seg=40)
        ring_of(screw, (0, at(q) + (.007 if q > .5 else -.007), zc(q)), Y if q > .5 else -Y, .068 * kk(q), 8, r=.006)
    body = [S(0, .80, .78), S(.07, .96, .96), S(.35, 1.03, 1.03), S(.7), S(.93, .96, .95), S(1, .80, .78)]
    if i == 1:                                  # neck: slate saddle of three overlapping scales, one long hatch in the flank
        cuts = [slab("y", at(.33), .0045), slab("y", at(.70), .0045)]
        for s in (-1, 1):
            cuts += hatch(P(.51, .142, .064, s), up(s), Z, .155, .070, .3, r=.0048)
            louvres(P(.17, .133, -.062, s), lo(s), Y, .036, .080, 3, depth=.012)
            hose([P(.05, .120, -.075, s), P(.25, .150, -.080, s), P(.6, .152, -.078, s), P(.92, .120, -.075, s)], .009)
        hull(body, "shell", .0042, cuts, core="graphite", inset=.007)
        for q0, q1, w, h in ((.04, .37, 1.25, .024), (.33, .67, 1.1, .020), (.63, .95, 1.06, .016)):
            hull([[P(q, x * ww, .164 + z) for x, z in ((.112, -.040 + dz * .4), (.052, -.004 + dz), (.018, h + dz), (-.018, h + dz), (-.052, -.004 + dz), (-.112, -.040 + dz * .4), (-.106, -.062), (.106, -.062))] for q, ww, dz in ((q0, w * .97, .0), (q0 + .06, w, .004), (q1, w * .92, .014))], "slate", .0024)
    elif i == 2:                                # gun deck: flat back, ammunition blisters on the shoulders
        cuts = [slab("y", at(.20), .0045), slab("y", at(.82), .0045), bit((.190, L * .56, .16), (0, at(.51), HJ[1] + .150))]
        hull(body, "shell", .0042, cuts, core="graphite", inset=.007)
        for s in (-1, 1):
            hull([[P(q, x, z, s) for x, z in ((.096 * w, .142), (.120 * w + .012, .138), (.176 * w, .046), (.178 * w, .022), (.150, .010), (.094, .100))] for q, w in ((.25, .90), (.33, 1.02), (.66, 1.02), (.77, .88))], "slate", .003, [slab("y", at(.50), .005)], core="graphite", inset=.004)
            screws([P(q, .150, .096, s) for q in (.36, .63)], up(s), .0056)
            louvres(P(.51, .133, -.062, s), lo(s), Y, .034, .24, 9, depth=.012)
        louvres(P(.90, 0, .1535), Z, Y, .070, .060, 4, depth=.010)
    elif i == 3:                                # ribs: three ceramic hoops over an open cooling frame
        hull([[V(p.x * .86, p.y, zc(q) + (p.z - zc(q)) * .86) for p in S(q)] for q in (.02, .5, .98)], "graphite", .004)
        for q0, q1, w in ((.0, .25, 1.02), (.355, .645, 1.05), (.75, 1.0, 1.02)):
            e = .035
            hull([S(q0, w * (.84 if q0 == 0 else .95), w * (.84 if q0 == 0 else .95)), S(q0 + e, w, w), S(q1 - e, w, w), S(q1, w * (.84 if q1 == 1 else .95), w * (.84 if q1 == 1 else .95))], "shell", .004, [bit((.034, .034, .5), (0, at((q0 + q1) / 2), HJ[2] + .2))] if q1 - q0 > .27 else ())
        for g in (.302, .698):                  # what lies in the gaps: fins and coolant pipes
            for o in (-1.5, -.5, .5, 1.5):
                q = g + o * .020
                hull([[V(p.x * .95, p.y + d, zc(q) + (p.z - zc(q)) * .95) for p in S(q)] for d in (-.0025, .0025)], "anodized", 0)
        for s in (-1, 1):
            for x, z in ((.142, .066), (.120, .104)):
                rod(P(.23, x, z, s), P(.77, x, z, s), .0085, "copper" if False else "steel", seg=20)
            ticks(P(.5, .146, .072, s), up(s), Z, 3, .012, .034, .010, slant=.4 * s)
        for q0, q1, hh in ((.05, .20, .024), (.40, .60, .034), (.80, .95, .022)):
            hull([[P(q, x, z) for x, z in ((-.022, .150), (.022, .150), (.010, .152 + h), (-.010, .152 + h))] for q, h in ((q0, .006), (q0 + (q1 - q0) * .7, hh), (q1, hh * .8))], "slate", .002)
    elif i == 4:                                # second gun: closed shell with one big side grille and a collar round the turret
        cuts = [slab("y", at(.30), .0045), bit((.120, .20, .12), (0, at(.51), HJ[3] + .135))]
        hull(body, "shell", .0042, cuts, core="graphite", inset=.007)
        for s in (-1, 1):
            grille(tuple(P(.62, .143, .058, s) - up(s) * .004), .14, .046, 7, normal=tuple(up(s)), up=(0, 0, 1), depth=.012, material="graphite")
            screws([P(q, .148, .055, s) for q in (.10, .22)], up(s), .0050)
        full_ring((0, at(.51), HJ[3] + .124 * kk(.5)), Z, [(.078, -.03), (.096, -.03), (.092, .012), (.082, .016), (.078, .010)], "slate", seg=64)
    else:                                       # tail: slender, a single slate keel runs into the rudder
        cuts = [slab("y", at(.42), .0045), bit((1, L * .8, .010), (0, at(.5), HJ[4] - .020))]
        hull(body, "shell", .0040, cuts, core="graphite", inset=.007)
        hull([[P(q, x * w, .152 + z * h) for x, z in ((.075, -.030), (.030, .000), (.009, .040), (-.009, .040), (-.030, .0), (-.075, -.030), (-.060, -.050), (.060, -.050))] for q, w, h in ((.03, .8, .3), (.25, 1.0, .8), (.98, .85, 1.6))], "slate", .0024, [slab("y", at(.62), .004)], core="graphite", inset=.003)
        for s in (-1, 1):
            led(P(.90, .146, .058, s), up(s), "led_red", .005)
    _drive(i, (a, b), .130 * (K[i - 1] + K[i]) / 2, zc(.5), (K[i - 1] + K[i]) / 2)


def _turret(i, f=1.):
    L = LEN[i - 1] - 2 * GAP
    k = (K[i - 1] + K[i]) / 2
    c = V(0, YJ[i - 1] + GAP + L * .51, (HJ[i - 1] + HJ[i]) / 2 + .150 * k)
    n = f"part_gun_{i}"
    part("mount_" + n, c, f"seg_{i}")
    disc(c - Z * .055 * f, Z, .078 * f, .022, "graphite", seg=56)
    ring_of(screw, c - Z * .044 * f, Z, .066 * f, 10, r=.0050)
    rod(c - Z * .06, c + Z * .030, .036 * f, "steel", seg=36)
    part(n, c + Z * .055 * f, "mount_" + n)
    g = c + Z * .062 * f
    if i == 2:                                  # twin cannon in a wedge-nosed housing
        limb(g + Y * .125, g - Y * .115, [(0, .034, .024, .45), (.2, .056, .040, .45), (.72, .058, .042, .45), (1, .042, .026, .45, 0, -.006)], "shell", gaps=(.34,), bevel=.003)
        for s in (-1, 1):
            barrel(g + V(s * .022, -.090, -.004), -Y, .270, .0125, bore=.0080, brake=True)
            limb(g + V(s * .070, .060, .0), g + V(s * .070, -.070, .0), [(0, .010, .020, .4), (.3, .014, .030, .4), (1, .012, .022, .4)], "slate", bevel=.002)
        optic(g + V(0, -.106, .026), -Y, .010, depth=.02)
    else:                                       # single long tube with a sleeve
        limb(g + Y * .085, g - Y * .080, [(0, .030, .022, .45), (.3, .044, .032, .45), (1, .034, .026, .45)], "slate", bevel=.003)
        barrel(g - Y * .070, -Y, .270, .0120, bore=.0075, brake=True, shroud=(.05, .55, .021))
        disc(g + V(.050, .010, .004), X, .034, .030, "shell2", seg=40, bevel=.003)


def _head():
    part("head", (0, Y0, H), None)
    st = [(Y0 - .062, .74, .76, 0), (Y0 - .10, .96, .98, .0), (Y0 - .26, 1.12, 1.06, -.002), (Y0 - .44, .98, .86, -.014), (Y0 - .56, .72, .60, -.026)]
    hull([sect(y, w, h, H + dz) for y, w, h, dz in st], "shell", .0042, [bit((1, .30, .018), (0, Y0 - .50, H + .012)), slab("y", Y0 - .20, .0045), slab("y", Y0 - .37, .0045)], core="glass", inset=.007)
    for s in (-1, 1):
        # brow plates over the eye slit; as designed the head and their own core show through them in two spots, so the game's lie 6 mm higher
        up, deep = (.006, .010) if getattr(rk, "TURNING", False) else (0, .004)
        hull([[V(s * (x + up * .6), y, z + up) for x, y, z in p] for p in ([(.024, Y0 - .12, H + .178), (.120, Y0 - .15, H + .150), (.186, Y0 - .17, H + .062), (.176, Y0 - .17, H + .040), (.040, Y0 - .12, H + .130)],
                                                          [(.016, Y0 - .46, H + .146), (.092, Y0 - .47, H + .122), (.170, Y0 - .47, H + .044), (.160, Y0 - .47, H + .022), (.030, Y0 - .46, H + .080)],
                                                          [(.010, Y0 - .625, H + .078), (.050, Y0 - .620, H + .066), (.100, Y0 - .600, H + .028), (.096, Y0 - .600, H + .014), (.016, Y0 - .620, H + .044)])], "slate", .003, [slab("y", Y0 - .33, .005)], core="graphite", inset=deep)
        screws([V(s * .150, Y0 - .20, H + .115), V(s * .146, Y0 - .42, H + .095)], V(s * .8, 0, .6), .0060)
        optic((s * .060, Y0 - .548, H + .010), V(s * .25, -1, 0), .0105, depth=.03)
        louvres(V(s * .146, Y0 - .26, H - .064), V(s * .64, 0, -.77), Y, .036, .10, 4, depth=.012)
        # mandibles: hinged electrode arms with ceramic stand-offs
        hj = V(s * .118, Y0 - .43, H - .055)
        k = "L" if s > 0 else "R"
        part("jaw_" + k, hj, "head")
        hub(hj, Z, .038, .070, fins=2)
        el = hj + V(s * .055, -.135, -.004)
        limb(hj, el, [(0, .022, .024, .45), (.5, .026, .027, .45), (1, .020, .020, .45)], "slate", bevel=.003)
        tip = V(s * .040, Y0 - .765, H - .062)
        limb(el, tip, [(-.05, .020, .020, .45), (.25, .020, .020, .45), (.75, .013, .014, .45), (1, .006, .008, .4)], "graphite", bevel=.002)
        for q in (.42, .56, .70):
            disc(el.lerp(tip, q), tip - el, .0225, .009, "nose", seg=28)
        rod(el.lerp(tip, .80), tip + (tip - el).normalized() * .040, .0075, "steel", r2=.0022, seg=16)
        loom([V(s * .10, Y0 - .30, H - .075), V(s * .150, Y0 - .38, H - .080), V(s * .165, Y0 - .47, H - .070), el + V(0, .02, .018)], n=2, r=.0050, spread=.004, seed=2 + s)
    part("head")
    # arc gun in the throat: red emitter in a dark muzzle
    c = V(0, Y0 - .50, H - .058)
    lathe([(.050, 0), (.052, .08), (.046, .105), (.034, .105), (.030, .06), (0, .055)], c, -Y, "graphite", seg=48, angle=28)
    lathe([(.029, .058), (.022, .075), (0, .082)], c, -Y, "red_cell", seg=36)
    eye((0, Y0 - .572, H + .030), V(0, -1, .1), .0125)


def build():
    _head()
    prev = "head"
    for i in range(1, N + 1):
        _joint(i, prev)
        _section(i, f"weak_joint_{i}")
        if i in (2, 4):
            _turret(i, 1.06 if i == 2 else .86)
        prev = f"seg_{i}"
    # tail: rudder fin over a small ducted screw
    y, h = YJ[N], HJ[N]
    part("tail", (0, y - .062, h), prev)
    limb((0, y - .070, h - .003), (0, y + .20, h - .02), [(0, .076, .062, .5), (.5, .052, .046, .5), (1, .030, .028, .5)], "graphite", up=Z, bevel=.004)
    hull([[V(x * w, yy, z) for x, yy in ((-.010, y0), (.010, y0), (.005, y1), (-.005, y1))] for z, y0, y1, w in ((h + .02, y - .06, y + .19, 1.), (h + .115, y + .0, y + .215, .9), (h + .235, y + .115, y + .245, .5))], "slate", .0015, [slab("z", h + .125, .004)], core="graphite", inset=.002)
    full_ring((0, y + .215, h - .022), Y, [(.068, -.034), (.080, -.030), (.078, .028), (.068, .032)], "graphite", seg=64)
    for j in range(4):
        a = RAD(90 * j + 45)
        beam(V(0, y + .200, h - .022), V(math.cos(a) * .072, y + .205, h - .022 + math.sin(a) * .072), (.006, .030), (.005, .026), "carbon", up=Y, bevel=0)
    if getattr(rk, "TURNING", False):                 # turns by itself in the game
        part("prop", (0, y + .222, h - .022), "tail")
    blades((0, y + .222, h - .022), .062, 5, r0=.2, chord=.32, sweep=.3, pitch=.7, axis=Y, tip="gunmetal", material="gunmetal")


BEND = [16, -22, -24, 16, 30]                   # yaw of each joint in the resting curve
SINK = .088                                     # how deep the screws bite: a third of their height
LIFT = .045                                     # the neck carries the head this much higher


def _neck(P, lift, yaw1, yaw2, nose=2.):
    """Pitch of head, first and second joint so that the neck rises by `lift` over its length."""
    p = DEG(math.asin(lift / LEN[0]))
    pose(P, "weak_joint_1", (-p - nose, 0, yaw1))
    pose(P, "weak_joint_2", (p, 0, yaw2))


def furrow(P, sections=range(1, N + 1), trail=((0, .0), (7, .75), (-9, .85), (-14, .95), (-6, 1.1), (9, 1.2)), width=.108, depth=.052):
    """Ploughed tracks for shot.py: under every screw, and two that run on behind the tail. trail: (turn in degrees, length) of each stretch."""
    C.view_layer.update()
    out = []
    for i in sections:
        for k in "LR":
            m, L = P[f"screw_{i}{k}"].matrix_world, LEN[i - 1] / 2 - GAP - .03
            p, q = m @ V(0, -L, 0), m @ V(0, L, 0)
            f = SR[i - 1] / .122
            out.append(((p.x, p.y), (q.x, q.y), width * f * (.8 if i == 1 else .95), depth * f * (.40 if i == 1 else .60)))
    m = P[f"seg_{N}"].matrix_world
    c, d = m @ V(0, LEN[-1] + .05, 0), (m.to_3x3() @ Y)
    a = math.atan2(d.y, d.x)
    c, f, sep = Vector((c.x, c.y)), .80, .105
    for turn, L in trail:
        a += RAD(turn)
        d = Vector((math.cos(a), math.sin(a)))
        w = Vector((-d.y, d.x))
        if L:
            for s in (-1, 1):
                p, q = c + w * s * sep + d * width * f * .5, c + w * s * sep + d * (L - width * f * .5)
                out.append((tuple(p), tuple(q), width * f, depth * f))
            c = c + d * L
    SPEC["furrows"] = out


def slither(P, bend=BEND):
    """Head reared, body in an S. The chain hangs from the head, so the head is placed first."""
    pose(P, "head", (2, 0, -10), (.30, .10, LIFT - SINK))
    _neck(P, LIFT, bend[0], bend[1])
    pose(P, "seg_1", (0, 0, 0))
    for i in range(3, N + 1):
        pose(P, f"weak_joint_{i}", (0, 0, bend[i - 1]))
    pose(P, "jaw_L", (0, 0, 12))
    pose(P, "jaw_R", (0, 0, -12))
    pose(P, "mount_part_gun_2", (0, 0, 30))
    pose(P, "mount_part_gun_4", (0, 0, -14))
    furrow(P)


def spill(p, d, n=6, L=.6, r=.0065, seed=1, ground=.0, to=None):
    """Cables that fall out of a wound at world point p and lie about on the mud. With `to` they run on to that point."""
    rr = random.Random(seed)
    p, d = Vector(p), Vector((d[0], d[1], 0)).normalized()
    w = Z.cross(d)
    for i in range(n):
        k = r * rr.uniform(.65, 1.3)
        o = V(rr.uniform(-1, 1), rr.uniform(-1, 1), rr.uniform(-1, 1)) * .040
        a = rr.uniform(-.9, .9)
        e = (d + w * a).normalized()
        f = p + e * rr.uniform(.10, .22)
        pts = [p + o - d * .10, p + o + d * .05 + Z * rr.uniform(-.02, .04), V(f.x, f.y, ground + (p.z - ground) * .30), V(f.x + e.x * .06, f.y + e.y * .06, ground + k)]
        if to is not None:
            q = Vector(to) + V(rr.uniform(-1, 1), rr.uniform(-1, 1), rr.uniform(-1, 1)) * .035
            for t in (.35, .65):
                m = pts[3].lerp(q, t) + w * rr.uniform(-.16, .16)
                pts.append(V(m.x, m.y, ground + k))
            pts += [q - d * .10 - Z * .05, q + d * .06]
        else:
            q, h = pts[-1], math.atan2(e.y, e.x)
            for _ in range(rr.randint(2, 4)):
                h += rr.uniform(-1.3, 1.3)
                q = q + V(math.cos(h), math.sin(h), 0) * L * rr.uniform(.12, .30)
                pts.append(V(q.x, q.y, ground + k * rr.uniform(.6, 1.6)))
        cu = D.curves.new("wire", "CURVE")
        cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.resolution_u = "3D", k, 3, 10
        sp = cu.splines.new("BEZIER")
        sp.bezier_points.add(len(pts) - 1)
        for bp, q in zip(sp.bezier_points, pts):
            bp.co = q
            bp.handle_left_type = bp.handle_right_type = "AUTO"
        cu.materials.append(D.materials.get(("rubber", "graphite", "rubber")[i % 3]) or D.materials.get("graphite"))
        ob = D.objects.new("wire", cu)
        C.scene.collection.objects.link(ob)


# the dead half: per section yaw, roll and pitch in degrees. It leans on its right screws, limp, each section twisted a little further
DEAD = [(-20, -27, 0.), (4, -33, 0.), (30, -22, .6)]
DROWNED = (0, 2, 8, 9, 11, 13, 15, 18, 21, 27, 36, 41, 43, 44)


def slump(P, at, angles, deep=.125):
    """Lays the chain from the third joint on flat in the mud: every section keeps its own yaw and roll in the world."""
    ob = P["weak_joint_3"]
    ob.parent = None
    old = None
    for i, (yaw, roll, pitch) in zip((3, 4, 5), angles):
        m = Matrix.Rotation(RAD(yaw), 3, "Z") @ Matrix.Rotation(RAD(pitch), 3, "X") @ Matrix.Rotation(RAD(roll), 3, "Y")
        o = P[f"weak_joint_{i}"]
        o.rotation_mode = "XYZ"
        o.rotation_euler = (old.inverted() @ m if old else m).to_euler("XYZ")
        old = m
    ob.location = (at[0], at[1], 0)
    C.view_layer.update()
    ob.location.z = -deep - min((P["screw_3R"].matrix_world @ v.co).z for v in P["screw_3R"].data.vertices)
    ob["laid"] = 0.


def hurt(P):
    """Third joint shot through: the tail half is dead on its side, the head half keeps coming."""
    slither(P)
    y, h = YJ[2], HJ[2]
    pose(P, "head", (0, 0, -20), (.10, -.10, .07 - SINK))
    _neck(P, .07, 26, 18, 0.)
    # both shells ripped open round the joint
    tear(P, "seg_2", V(0, y - .165, h), Y + V(-.25, 0, .2), 5, .060, 11)
    tear(P, "seg_3", V(0, y + .150, h), -Y + V(-.3, 0, .3), 9, .055, 11)
    bite(P, "weak_joint_3", V(0, y, h), Y, 200, 350, seed=3)
    slump(P, (.27, .20), DEAD)
    pose(P, "mount_part_gun_4", (0, 0, 24))
    pose(P, "part_gun_4", (14, 0, 0))
    burn(P, ["seg_3", "weak_joint_3", "screw_3L", "screw_3R"], V(0, y + .02, h), .42)
    burn(P, ["seg_2", "screw_2L", "screw_2R"], V(0, y - .04, h), .42)
    for n in ("weak_joint_4", "weak_joint_5", "seg_5"):
        burn(P, [n])
    C.view_layer.update()
    m2, m3 = P["seg_2"].matrix_world, P["weak_joint_3"].matrix_world
    p, q = m2 @ V(0, LEN[1] - .19, 0), m3 @ V(0, .06, 0)
    d2, d3 = m2.to_3x3() @ Y, m3.to_3x3() @ -Y
    spill(p, d2, 5, .8, .0075, 3)
    spill(q, d3, 5, .8, .0075, 8)
    spill(p, d2, 2, .8, .0095, 12, to=q)
    mid = (p + q) / 2
    chips = set(D.objects)
    scatter((mid.x - .1, mid.y), 46, .75, (.012, .060))
    for i, o in enumerate(sorted(set(D.objects) - chips, key=lambda o: o.name)):
        if i in DROWNED:                                # over deep water: a chip would seem to hover there
            D.objects.remove(o)
    smoke(q + V(0, 0, .05), 1.2, .06, .15, (-.35, .8), 20.)
    furrow(P)
    d = (q - p).normalized()                            # the live half has dragged itself on from where the dead half stopped
    w = Z.cross(d).normalized() * .125
    SPEC["furrows"] += [((q.x + s * w.x, q.y + s * w.y), (p.x + s * w.x, p.y + s * w.y), .100, .034) for s in (-1, 1)]


def move(P, t, v=.95):
    """Swims over the mud: a wave runs from head to tail while the screws push."""
    A, q = .20, 2 * math.pi / 2.5                       # width and length of the wave it swims along
    fx = lambda y: A * math.sin(q * y + .6)           # noqa: E731
    y = Y0 - v * t
    ys, yaws = [y], []
    for i in range(N):                                  # every joint sits on the path the head has drawn
        dy = LEN[i] * .95
        for _ in range(8):
            f = math.hypot(dy, fx(ys[-1] + dy) - fx(ys[-1])) - LEN[i]
            dy -= f
        yaws.append(-math.atan2(fx(ys[-1] + dy) - fx(ys[-1]), dy))
        ys.append(ys[-1] + dy)
    hy = -math.atan2(fx(y) - fx(y - .35), .35)
    pose(P, "head", (2, 0, DEG(hy)), (fx(y), -v * t, LIFT - SINK))
    _neck(P, LIFT, DEG(yaws[0] - hy), DEG(yaws[1] - yaws[0]))
    for i in range(3, N + 1):
        pose(P, f"weak_joint_{i}", (0, 0, DEG(yaws[i - 1] - yaws[i - 2])))
    k = .5 + .5 * math.sin(5 * t)
    pose(P, "jaw_L", (0, 0, 14 * k))
    pose(P, "jaw_R", (0, 0, -14 * k))
    pose(P, "mount_part_gun_2", (0, 0, 30 - 24 * math.sin(1.7 * t)))
    pose(P, "mount_part_gun_4", (0, 0, -14 + 20 * math.sin(1.3 * t)))
    for i in range(1, N + 1):
        for s, n in ((1, "L"), (-1, "R")):
            pose(P, f"screw_{i}{n}", (0, s * 360 * 3.1 * t, 0))


SPEC = dict(floating=False, scale=.5, view=(-1, -.92, .42), view_hurt=(-1, -.66, .42), size=3.2, pose=slither, hurt=hurt, move=move, furrows=[], anim=dict(go=lambda t: V(0, -.95 * t, 0), extent=11), contacts=())
