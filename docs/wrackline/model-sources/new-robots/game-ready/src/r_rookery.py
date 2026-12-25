"""ROOKERY: a carrier held up by the six strike drones it throws. Every launch and every hit costs it lift."""
import rk
from rk import *
from r_gannet import cords, optic, _petal
from r_skua import snap

RC, RR = 1.02, .285                             # distance of a chick from the middle, rotor radius of a chick
NAMES = ["A", "B", "C", "D", "E", "F"]


def dirv(i):
    a = RAD(-90 + 30 + 60 * i)                  # two in front, two behind, one on each side
    return V(math.cos(a), math.sin(a), 0)


def _plan(p, c, z):
    """Hexagon with its flats towards the docks: apothem p, corners cut back by c."""
    h = p * math.tan(RAD(30)) - c
    out = []
    for i in range(6):
        u = dirv(i)
        t = Z.cross(u)
        out += [u * p - t * h + Z * z, u * p + t * h + Z * z]
    return out


PROFILE = [(.335, .040, -.150), (.455, .050, -.080), (.500, .055, -.028), (.500, .055, .046), (.405, .046, .134), (.392, .045, .140)]
BAY = .122                                      # half width of a launch bay
FLOOR = -.058                                   # floor of the bays
DECK = .116                                     # flight deck, sunk between the shoulders


def _hullrings(d):
    k = len(PROFILE) - 1
    return [_plan(p + d, c, z + (d if i == k else -d if i == 0 else 0)) for i, (p, c, z) in enumerate(PROFILE)]


def _bays(e, m, floor=0.):
    return [kit.beam(dirv(i) * (.372 - e) + Z * (FLOOR - floor + .5), dirv(i) * 1.2 + Z * (FLOOR - floor + .5), (2 * BAY + 2 * e, 1.), (2 * BAY + 2 * e, 1.), m, up=Z, bevel=0) for i in range(6)]


def corner(j):
    a = RAD(30 + 60 * j)
    return V(math.cos(a), math.sin(a), 0)


def _bastion(j, e, m):
    """Cutter for the armour seat on a corner, drawn in by e."""
    w = corner(j)
    u0, u1 = (Matrix.Rotation(RAD(o), 3, "Z") @ w for o in (-30, 30))
    ap = w * ((BAY + .020 + e) / math.sin(RAD(30)))
    k = (.452 + e - ap.length) / math.cos(RAD(30))
    P = [ap + u0 * k, ap + u0 * .7, ap + u1 * .7, ap + u1 * k]
    return hull([[p + Z * z for p in P] for z in (.004 + e, .1235 - e)], m, 0)


def crisp(ob, bevel, angle=16):
    """Bevelled and shaded flat across every facet: 30 degree corners would otherwise melt together."""
    ob.data.set_sharp_from_angle(angle=RAD(angle))
    return finish(ob, bevel, 2, angle)


def _core():
    part("body")
    # one flat hexagonal hull with six launch bays sawn into its sides; the six corners between them carry the armour
    hull(_hullrings(-.010), "graphite", 0, _bays(.004, "graphite", .004) + [hull([_plan(.335, .04, DECK - .004), _plan(.335, .04, .5)], "graphite", 0)])
    ob = hull(_hullrings(0), "slate", 0)
    cut(ob, *_bays(0, "slate") + [_bastion(j, 0, "slate") for j in range(6)] + [slab("z", -.030, .006)] + [kit.beam(corner(j) * .25 + Z * -.55, corner(j) + Z * -.55, (.006, 1.), (.006, 1.), "slate", up=Z, bevel=0) for j in range(6)] + [hull([_plan(.342, .042, DECK), _plan(.350, .042, .5)], "slate", 0)], bevel=0)
    crisp(ob, .004)
    for j in range(6):
        w = corner(j)
        t = Z.cross(w)
        ob = hull(_hullrings(.005), "shell", 0)
        cut(ob, _bastion(j, .0045, "shell"), bevel=0, op="INTERSECT")
        n = (w * .625 + Z * .78).normalized()    # the sloped face at the corner
        c = w * .5095 + Z * .083
        g = [kit.beam(w * .3 + Z * .0425, w * .9 + Z * .0425, (2, .004), (2, .004), "shell", up=Z, bevel=0)]
        if j % 2:                               # exhaust louvres on every second corner
            up = Z - n * n.z
            g.append(kit.beam(c - n * .013, c + n * .06, (.066, .060), (.066, .060), "shell", up=up, bevel=0))
        else:
            g.append(kit.beam(w * .3 + Z * .2, w * .9 + Z * .2, (.004, 1), (.004, 1), "shell", up=Z, bevel=0))
        cut(ob, *g, bevel=0)
        crisp(ob, .003)
        if j % 2:
            louvres(c - n * .002, n, up, .050, .044, 4, depth=.0095, rim=.007)
        for o in (-1, 1):
            m = (Matrix.Rotation(RAD(o * 30), 3, "Z") @ w * .68 + Z * .735).normalized()
            for k in ((.112, .066), (.112, .108)):
                y = .500 + .005 - (k[1] - .046) * 1.08
                screws([Matrix.Rotation(RAD(o * 30), 3, "Z") @ w * y + (Z.cross(Matrix.Rotation(RAD(o * 30), 3, "Z") @ w)) * -o * (BAY + .044) + Z * k[1]], m, .0065)
    for i in range(6):                          # inside a launch bay: slide rails, ram, louvred back wall, floor marks
        u = dirv(i)
        t = Z.cross(u)
        louvres(u * .3755 + Z * .052, u, Z, .150, .052, 4, depth=.004)
        for s in (-1, 1):
            q = u * .374 + t * s * .082 + Z * -.036
            rod(q, q + u * .092, .0095, "chrome", seg=24)
            beam(u * .490 + t * s * .082 + Z * (FLOOR + .001), u * .490 + t * s * .082 + Z * -.030, (.026, .030), (.024, .030), "graphite", up=u, bevel=.003)
            rod(q - u * .002, q + u * .016, .016, "graphite", seg=28)
            beam(u * .385 + t * s * (BAY - .004) + Z * .010, u * .490 + t * s * (BAY - .004) + Z * .010, (.010, .040), (.010, .030), "graphite", bevel=.002)
        cylinder(u * .378 + Z * -.004, u * .468 + Z * -.004, .015, split=.5, barrel="graphite")
        for k in range(3):
            tick(u * (.405 + k * .034) + Z * (FLOOR + .0005), Z, u, .060, .009, "markpale")
        # belly below the bay
        n = (u * .5 - Z * .86).normalized()
        c = u * .398 + Z * -.1142
        if i % 2:
            louvres(c + n * .010, n, u, .150, .060, 5, depth=.012)
        else:
            d = n.cross(t)
            panel([c + t * a + d * b for a, b in ((-.085, -.030), (.085, -.030), (.095, -.018), (.095, .018), (.085, .030), (-.085, .030), (-.095, .018), (-.095, -.018))], n, .005, "graphite", .0015)
            screws([c + t * a + d * b + n * .005 for a in (-.078, .078) for b in (-.017, .017)], n, .0055)
    _deck()
    # belly: ring of amber cells in a cage, with a dark hub
    part("weak_core", (0, 0, -.15), "body")
    c = V(0, 0, -.150)
    disc(c - Z * .010, Z, .372, .040, "graphite", seg=6)
    lathe([(.235, .0), (.235, -.120), (0, -.120)], c, Z, "amber_deep", seg=48)
    for i in range(24):
        a = 2 * math.pi * i / 24
        rod(c + V(math.cos(a), math.sin(a), 0) * .276 - Z * .028, c + V(math.cos(a), math.sin(a), 0) * .276 - Z * .134, .0295, "amber_cell", seg=24)
    full_ring(c, Z, [(.246, -.026), (.328, -.026), (.328, -.046), (.246, -.046)], "graphite", seg=72)
    full_ring(c, Z, [(.230, -.122), (.326, -.122), (.322, -.154), (.290, -.170), (.230, -.170)], "graphite", seg=72)
    for i in range(6):
        u = corner(i)
        beam(c + u * .314 - Z * .02, c + u * .314 - Z * .15, (.030, .018), (.030, .018), "graphite", up=u, bevel=.003)
        beam(c + u * .330 - Z * .02, c + u * .345 - Z * .02 + Z * .022, (.040, .030), (.050, .030), "graphite", up=u, bevel=.003)
        screw(c + u * .306 - Z * .166, -Z, .008)
    lathe([(.228, -.126), (.215, -.178), (.140, -.215), (0, -.224)], c, Z, "slate", seg=56)
    ring_of(screw, c - Z * .200, V(0, 0, -1), .175, 6, r=.007)
    optic(c - Z * .221, -Z, .040, depth=.04)


ISLE = V(.115, .165, DECK)                      # foot of the command mast


def _deck():
    """Flight deck: lift with two doors in the middle, guide lines to the six bays, command mast at the back edge."""
    disc((0, 0, DECK), Z, .150, .014, "graphite", seg=72)
    full_ring((0, 0, DECK), Z, [(.128, .004), (.146, .004), (.146, .013), (.128, .013)], "shell2", seg=72)
    ob = kit.rod(V(0, 0, DECK), V(0, 0, DECK + .012), .122, "slate", seg=72)
    e = dirv(5)
    cut(ob, kit.beam(-e + Z * (DECK + .012), e + Z * (DECK + .012), (.006, .012), (.006, .012), "slate", bevel=0), *[kit.beam(-e + Z.cross(e) * o + Z * (DECK + .012), e + Z.cross(e) * o + Z * (DECK + .012), (.003, .006), (.003, .006), "slate", bevel=0) for o in (-.06, .06)], bevel=.0012)
    for s in (-1, 1):
        for o in (-.05, .05):
            q = Z.cross(e) * s * .112 + e * o + Z * (DECK + .014)
            rod(q - e * .016, q + e * .016, .0065, "steel", seg=20)
    for i in range(6):
        u = dirv(i)
        t = Z.cross(u)
        if (u * .25 - V(ISLE.x, ISLE.y, 0)).length < .11:
            continue
        for k in range(4):
            tick(u * (.182 + .037 * k) + Z * (DECK + .0005), Z, u, .012, .024, "markpale")
        for s in (-1, 1):
            tick(u * .318 + t * s * .040 + Z * (DECK + .0005), Z, u, .055, .008, "markpale", slant=0)
    for a in (150, 270):                        # two intake grids let into the deck
        w = V(math.cos(RAD(a)), math.sin(RAD(a)), 0)
        louvres(w * .268 + Z * (DECK + .010), Z, w, .120, .085, 7, depth=.012, frame_="slate")
    for a in (30, 210, 330):
        w = V(math.cos(RAD(a)), math.sin(RAD(a)), 0)
        torus(w * .318 + Z * (DECK + .006), Z, .014, .0032, "steel", seg=28, rseg=8)
        disc(w * .318 + Z * (DECK + .002), Z, .022, .006, "graphite", seg=32)
    # command mast: a raked tower with a window band, yard arm and a turning radar
    p = ISLE
    h = lambda w0, d0, d1, z: [p + V(x, y, z) for x, y in ((-w0 * .55, -d0), (w0 * .55, -d0), (w0, -d0 * .45), (w0, d1), (-w0, d1), (-w0, -d0 * .45))]  # noqa: E731
    hull([h(.078, .085, .070, 0), h(.074, .076, .068, .050)], "graphite", .004)
    hull([h(.068, .070, .064, .050), h(.060, .054, .060, .122)], "slate", .004, [slab("z", DECK + .086, .004)], core="graphite", inset=.005)
    hull([h(.055, .048, .056, .118), h(.057, .052, .056, .152)], "glass", 0)
    hull([h(.063, .062, .062, .150), h(.066, .068, .064, .162), h(.056, .052, .056, .184)], "shell", .003)
    for x in (-.026, .026):                     # mullions
        beam(p + V(x, -.050, .120), p + V(x, -.0535, .152), (.006, .006), (.006, .006), "graphite", up=X, bevel=0)
    eye(p + V(0, -.0655, .092), V(0, -1, .12), .0165)
    for s in (-1, 1):
        led(p + V(s * .030, -.066, .092), V(0, -1, .12), "led_red", .0040)
    rod(p + V(0, .020, .180), p + V(0, .020, .275), .015, "graphite", r2=.011, seg=28)
    beam(p + V(-.085, .020, .232), p + V(.085, .020, .232), (.012, .012), (.012, .012), "graphite", bevel=.002)
    for s in (-1, 1):
        lathe([(.011, 0), (.014, .006), (.014, .024), (.009, .034), (0, .036)], p + V(s * .080, .020, .236), Z, "shell2", seg=28)
        rod(p + V(s * .078, .020, .232), p + V(s * .030, .036, .180), .004, "steel", seg=12)
    aerial(p + V(-.040, .048, .180), .30, (-.02, .04))
    aerial(p + V(.040, .048, .180), .22, (.02, .03))
    loom([p + V(.066, .035, .100), p + V(.082, .040, .060), p + V(.088, .030, .020), p + V(.100, .010, .004)], n=3, r=.0045, spread=.005, seed=4)
    part("sensor", tuple(p + V(0, .020, .275)), "body")
    q = p + V(0, .020, .275)
    disc(q + Z * .008, Z, .026, .018, "graphite", seg=36)
    ob = hull([[q + V(x, y, z) for x, z in ((-.108, .022), (.108, .022), (.118, .034), (.108, .058), (-.108, .058), (-.118, .034))] for y in (-.020, .006)], "shell2", .003)
    beam(q + V(-.098, -.022, .040), q + V(.098, -.022, .040), (.004, .020), (.004, .020), "polymer", bevel=0)
    beam(q + V(0, .004, .018), q + V(0, .030, .040), (.040, .020), (.030, .020), "graphite", bevel=.002)
    part("body")


def _clamp(i):
    u = dirv(i)
    t = Z.cross(u)
    part("clamp_" + NAMES[i], u * .50, "body")
    beam(u * .46 + Z * .000, u * .655, (.200, .100), (.150, .078), "graphite", bevel=.006)
    for s in (-1, 1):
        beam(u * .585 + t * s * .088, u * .725 + t * s * .118, (.030, .060), (.022, .044), "shell2", bevel=.004)
        beam(u * .720 + t * s * .118, u * .742 + t * s * .098, (.026, .044), (.020, .036), "steel", bevel=.003)
        screws([u * .62 + t * s * .098 + Z * .031], Z, .0055)
        cylinder(u * .56 + t * s * .050 + Z * .044, u * .685 + t * s * .098 + Z * .020, .0085, barrel="graphite")
    for z in (-.016, .016):
        rod(u * .65 + Z * z, u * .70 + Z * z, .012, "graphite", seg=20)
    loom([u * .50 + Z * .055 + t * .02, u * .57 + Z * .070 + t * .012, u * .64 + Z * .052, u * .668 + Z * .030], n=3, r=.0050, spread=.006, seed=i)


def chick(name, c, u, parent):
    """Single-fan loitering drone: armoured nose with a charge and a seeker, open ring behind it."""
    t = Z.cross(u)
    part(name, c, parent)
    a0 = DEG(math.atan2(u.y, u.x))
    full_ring(c, Z, [(RR + .006, -.052), (RR + .020, -.060), (RR + .038, -.050), (RR + .042, .026), (RR + .030, .048), (RR + .012, .052), (RR + .000, .040)], "graphite", seg=112)

    def swell(k, r, h):
        e = max(0., math.sin(math.pi * k)) ** 1.1
        return (RR + .028 + (r - RR - .028) * (.35 + .95 * e), h * (.55 + .60 * e))
    prof = [(RR + .028, -.066), (RR + .056, -.080), (RR + .112, -.030), (RR + .120, .012), (RR + .092, .052), (RR + .044, .078), (RR + .028, .066), (RR + .036, 0)]
    for b0, b1, m, g in ((-122, -26, "shell", (-66,)), (-25.2, 25.2, "slate", ()), (26, 122, "shell", (66,))):      # pale flanks, dark warhead collar in front
        arc_shell(c, Z, prof, a0 + b0, a0 + b1, m, seg=30, bevel=.003, core="graphite", inset=.006, gaps=[a0 + q for q in g], gap=.0055, shape=lambda k, r, h, b0=b0, b1=b1: swell((b0 + k * (b1 - b0) + 122) / 244, r, h))
    for o in (-15, 15):                         # latches of the charge
        w = V(math.cos(RAD(a0 + o)), math.sin(RAD(a0 + o)), 0)
        beam(c + w * (RR + .052) + Z * .0835, c + w * (RR + .096) + Z * .0595, (.026, .012), (.026, .012), "graphite", bevel=.002)
    # nose: shaped charge and red seeker in a dark wedge
    q = c + u * (RR + .112)
    limb(q - u * .050, q + u * .088, [(0, .078, .062, .4), (.35, .074, .056, .4), (1, .040, .030, .45)], "graphite", bevel=.004)
    lathe([(.030, 0), (.030, .020), (.024, .022), (.022, .010), (0, .008)], q + u * .082, u, "gunmetal", seg=36)
    disc(q + u * .094, u, .020, .004, "red_cell", seg=32, bevel=0)
    for s in (-1, 1):
        led(q + u * .030 + t * s * .066 + Z * .018, (t * s + u * .3), "led_red", .0035)
        b = c - u * .02 + t * s * (RR + .048)
        hull([[b + u * .10 + Z * .010, b + t * s * .008 + Z * .010, b - u * .10 + Z * .010, b - t * s * .008 + Z * .010], [b - u * .03 + t * s * .085 - Z * .070, b - u * .075 + t * s * .091 - Z * .070, b - u * .13 + t * s * .085 - Z * .070, b - u * .075 + t * s * .079 - Z * .070]], "slate", .0015)
    for o in (-96, -44, 44, 96):
        a = RAD(a0 + o)
        w = V(math.cos(a), math.sin(a), 0)
        screws([c + w * (RR + .046) + Z * .068 * (.55 + .6 * math.sin(math.pi * (o + 122) / 244) ** 1.1)], (w * .5 + Z).normalized(), .0045)
    for s in (-1, 1):
        tick(c + (u * math.cos(RAD(40)) + t * s * math.sin(RAD(40))) * (RR + .110) + Z * .010, u * math.cos(RAD(40)) + t * s * math.sin(RAD(40)), Z, .010, .032, "mark")
    # docking plug on the inside
    beam(c - u * (RR + .010), c - u * (RR + .062), (.130, .064), (.105, .052), "graphite", bevel=.004)
    for i in range(4):
        w = V(math.cos(RAD(a0 + 45 + 90 * i)), math.sin(RAD(a0 + 45 + 90 * i)), 0)
        beam(c + w * .035 - Z * .040, c + w * (RR + .010) - Z * .020, (.011, .044), (.008, .030), "carbon", bevel=.002)
    lathe([(0, -.092), (.022, -.088), (.050, -.066), (.056, -.040), (.056, -.012), (.048, -.004), (0, -.004)], c, Z, "shell2", seg=44)
    part("rotor_" + name[-1], c, name)
    blades(c + Z * .014, RR - .006, 5, r0=.19, chord=.25, sweep=.36, pitch=.48, cw=1 if NAMES.index(name[-1]) % 2 else -1)
    lathe([(.046, -.010), (.050, .0), (.046, .024), (.026, .042), (0, .046)], c + Z * .004, Z, "graphite", seg=40)


def build():
    _core()
    for i, n in enumerate(NAMES):
        _clamp(i)
        chick("part_chick_" + n, dirv(i) * RC, dirv(i), "body")


def hover(P, gone=()):
    for i, n in enumerate(NAMES):
        if n not in gone:
            spin(P, "rotor_" + n, Z, 27 * (1 if i % 2 else -1), 23 * i)
    pose(P, "body", (6, -4, 0))


def launching(P):
    """One drone away, the next one just let go."""
    hover(P)
    u, w = dirv(0), dirv(1)
    pose(P, "part_chick_A", (-14 * u.y, 14 * u.x, 0), u * .56 + Z * -.10)


def taut(p, q, r=.0095, seed=1):
    """A power cable pulled straight between two world points, with a clamped sleeve and an eye at each end."""
    d = (q - p).normalized()
    L = (q - p).length

    def tube(pts, rad, m):
        cu = D.curves.new("taut", "CURVE")
        cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.use_fill_caps = "3D", rad, 5, True
        sp = cu.splines.new("POLY")
        sp.points.add(len(pts) - 1)
        for a, b in zip(sp.points, pts):
            a.co = (*b, 1)
        ob = D.objects.new("taut", cu)
        cu.materials.append(D.materials.get(m) or D.materials["graphite"])
        C.scene.collection.objects.link(ob)
    tube([p + d * L * i / 8 - Z * .006 * math.sin(math.pi * i / 8) for i in range(9)], r, "rubber")
    x = d.orthogonal().normalized()
    y = d.cross(x)
    for o, g in ((p, d), (q, -d)):
        tube([o + g * .022, o + g * .075], r * 1.45, "steel")
        tube([o + g * .012 + (x * math.cos(a) + g * math.sin(a)) * .017 for a in [2 * math.pi * i / 14 for i in range(15)]], .0055, "steel")
        tube([o + g * .012 - y * .022, o + g * .012 + y * .022], .007, "graphite")


def rim(k, r, h):
    """The cowl of a chick at the fraction k of its length, as in chick()."""
    e = max(0., math.sin(math.pi * k)) ** 1.1
    return RR + .028 + (r - RR - .028) * (.35 + .95 * e), h * (.55 + .60 * e)


CLAMP_BEND, CLAMP_TWIST = 44, 32               # what the pull did to the arm that still holds the dead drone


def hurt(P):
    """The right side is empty: two drones shot away, a third dead and hanging from its bent clamp. Three cannot hold it level."""
    hover(P, ("A", "B", "C"))
    gone(P, "part_chick_A", "part_chick_C")
    pose(P, "body", (-5, 23, -13))
    # the dead drone B hangs from the one clamp that still grips it, and from its two power cables
    u = dirv(1)
    t = Z.cross(u)
    c = u * RC
    c0, grip = u * .540, u * .695
    B, Tw = Matrix.Rotation(RAD(CLAMP_BEND), 3, t), Matrix.Rotation(RAD(CLAMP_TWIST), 3, u)
    m = B @ Tw @ Matrix.Rotation(RAD(17), 3, t) @ Matrix.Rotation(RAD(24), 3, u)
    ob = P["part_chick_B"]
    ob.rotation_euler = m.to_euler("XYZ")
    ob.location = c0 + B @ Tw @ (grip - c0) + m @ (c - grip)
    bend(P, "clamp_B", c0, u, CLAMP_TWIST, u, .11)
    bend(P, "clamp_B", c0, u, CLAMP_BEND, t, .11)
    a0 = DEG(math.atan2(u.y, u.x))
    prof = [(RR + .028, -.066), (RR + .056, -.080), (RR + .112, -.030), (RR + .120, .012), (RR + .092, .052), (RR + .044, .078), (RR + .028, .066), (RR + .036, 0)]
    cowl = lambda a: [rim(max(0., min(1., ((a - a0 + 180) % 360 - 180 + 122) / 244)), r, h) for r, h in prof]  # noqa: E731
    e0, e1 = HOLE
    snap(P, "part_chick_B", c, Z, (a0 + e0, a0 + e1), cowl, seed=4, n=14, jag=.026, curl=.012, deep={"graphite": .022}, liner=.6)
    for o, sg, h, sd in ((e0, 1, .030, 2), (e1, -1, -.020, 7)):
        w = Matrix.Rotation(RAD(o), 3, "Z") @ u
        _petal(P, "part_chick_B", c + w * (max(p[0] for p in cowl(a0 + o)) - .004) + Z * h, Z.cross(w) * sg, (w + Z * h * 9).normalized(), .060, .085, 90, sd, "shell", weld=True)
        cords(P, "part_chick_B", c + w * (RR + .055) + Z.cross(w) * sg * .02, Z.cross(w) * sg, 5, .17, .0050, 9 + sg, .020)
    bite(P, "rotor_B", c, Z, a0 + e0 - 60, a0 + e1 + 10, seed=7)
    pose(P, "rotor_B", (6, -5, 25))
    for o, r in ((e0, .40), (e1, .40)):         # soot round both broken ends of the ring
        burn(P, ["part_chick_B", "rotor_B"], c + Matrix.Rotation(RAD(o), 3, "Z") @ u * (RR + .05), r)
    for s in (-1, 1):
        taut(world(P, "body", u * .512 + t * s * .175 - Z * .012), world(P, "part_chick_B", -u * .205 + t * s * .247 + Z * .030), .0085)
    # clamps A and C: jaws ripped out, bent, cables hanging
    for n, sd in (("A", 1), ("C", -1)):
        i = NAMES.index(n)
        u = dirv(i)
        t = Z.cross(u)
        tear(P, "clamp_" + n, u * .655 + t * sd * .03, (u + t * sd * .55).normalized(), seed=4 + i, jag=.030, n=8)
        bend(P, "clamp_" + n, u * .60, u, 24, t * -1 + Z * .6 * sd, .10)
        burn(P, ["clamp_" + n], u * .66, .20)
        cords(P, "clamp_" + n, u * .62 + Z * .01, u + t * sd * .2, 7 if n == "C" else 5, .24 if n == "C" else .15, .0060, 6 + i, .024)
    u = dirv(2)
    burn(P, ["body"], u * .52 + Z * .03, .42)
    burn(P, ["body"], dirv(0) * .52 - Z * .02, .36)
    smoke(world(P, "clamp_C", u * .10 + Z * .03), 1.4, .07, .20, (.50, 1.0), 32.)


HOLE = (38, 98)                                 # where the ring of the dead drone is blown open, degrees from its nose


STEER = {"A": V(.80, .05, 0), "D": V(.05, 1.5, 0), "B": V(.92, .38, 0)}


def move(P, t):
    """Lets three drones go one after another; it lurches and sinks a little each time."""
    order = (("A", .35), ("D", 1.15), ("B", 1.95))
    tilt, sink = V(0, 0, 0), 0.
    for i, n in enumerate(NAMES):
        spin(P, "rotor_" + n, Z, 27 * (1 if i % 2 else -1), (t * 24 * 108 + 23 * i) * (1 if i % 2 else -1))
    for n, t0 in order:
        u = dirv(NAMES.index(n))
        a = t - t0
        pose(P, "part_chick_" + n)              # docked until its turn, also when a clip starts again
        if a > 0:
            j = spring(a, 1.0, 2.8)
            tilt += V(-u.y, u.x, 0) * 8 * j
            sink += .10 * (1 - math.exp(-2 * a))
            k = min(1, a / .35)
            # clear of its dock it banks away across the picture, never at the camera
            go = u * (.45 * a + 2.4 * a * a * (1 - .8 * ease(0, .5, a))) + STEER.get(n, V(0, 0, 0)) * (1.9 * a * a * ease(0, .5, a))
            pose(P, "part_chick_" + n, (-24 * u.y * k, 24 * u.x * k, 0), go + Z * (-.55 * a * math.exp(-a * 1.2) * 1.0 - .5 * a * a))
    pose(P, "body", (4 + tilt.x + math.sin(1.9 * t), -3 + tilt.y + 1.2 * math.sin(1.5 * t + 1), 5 * t), (0, 0, .04 * math.sin(2.1 * t) - sink))
    pose(P, "sensor", (0, 0, 60 * math.sin(t * 1.3)))


SPEC = dict(floating=True, scale=.8, view=(-.62, -1, .29), view_hurt=(-.02, -1, -.10), size=2.9, ground=-3., pose=launching, hurt=hurt, move=move, anim=dict(until=.38, go=lambda t: V(0, 0, -.22 * ease(.3, 3., t)), view=(-.62, -1, .20)))
