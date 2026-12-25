"""GANNET: three-engine strike bomber. Two lift fans in gull wings, one jet at the tail, a rotary bomb bay."""
import rk
from rk import *


def optic(loc, direction, r, depth=None, material="anodized"):
    """Camera with plain black glass: the coated lens of the kit looks green from the side, and only red may glow or shine here."""
    d = Vector(direction).normalized()
    h = depth or r * 1.6
    lathe([(r * .92, -h), (r, -h * .9), (r, -h * .55), (r * .95, -h * .5), (r, -h * .45), (r, -r * .06), (r * .96, 0), (r * .86, 0), (r * .80, -r * .10),
           (r * .72, -r * .12), (r * .70, -r * .24), (0, -r * .24)], loc, d, material, seg=48, angle=25)
    lathe([(r * .69, -r * .22), (r * .55, -r * .10), (r * .30, -r * .03), (0, -r * .01)], loc, d, "glass", seg=40, angle=80)


# The belly is what a player sees: a paler, cleaner and cooler paint, because all the light down there comes off brown sand.
paint("belly", "#D9DCDA", under="#4A4B4A", rough=.44, wear=.40, dust=.16, streak=.30, grain=.0012, bump=.025, rv=.12)
paint("slateb", "#5B6871", under="#8C8E8E", rough=.46, wear=.5, dust=.14, streak=.3, grain=.0012, bump=.03, rv=.14)

# span stations: x, leading edge y, trailing edge y, height of the middle, thickness
WING = [(.10, -.66, .74, .000, .138), (.26, -.56, .72, .010, .134), (.62, -.40, .66, .085, .116), (1.00, -.24, .60, .160, .094), (1.42, .06, .64, .120, .066), (1.86, .44, .74, .030, .030)]
TOP = [(0, .12), (.10, .56), (.34, 1.), (.66, .86), (1., .12)]
BOT = [(0, -.12), (.10, -.50), (.34, -.80), (.70, -.64), (1., -.12)]
FAN = V(.625, .125, .088)
RF = .268


def _lin(tab, q):
    for a, b in zip(tab, tab[1:]):
        if q <= b[0]:
            break
    k = (q - a[0]) / (b[0] - a[0])
    return [u + (v - u) * k for u, v in zip(a, b)][1:]


def su(s, x, y, g, lift=0.):
    """Point on the upper (g = 1) or lower (g = -1) wing surface."""
    le, te, z, t = _lin(WING, x)
    f = max(0., min(1., (y - le) / (te - le)))
    return V(s * x, y, z + t * .5 * _lin(TOP if g > 0 else BOT, f)[0] + g * lift)


def sn(s, x, y, g):
    a, b = su(s, x + .01, y, g) - su(s, x - .01, y, g), su(s, x, y + .01, g) - su(s, x, y - .01, g)
    n = a.cross(b).normalized()
    return n if n.z * g > 0 else -n


def ch(f, d=0.):
    """Chord line: y at the fraction f of the chord, d further back."""
    return lambda x: (lambda w: w[0] + (w[1] - w[0]) * f + d)(_lin(WING, x))


def hin(x):                                     # hinge line of the flap and of the aileron
    return .505 - .055 * (x - .32)


def hout(x):
    return .478 + .12 * (x - 1.06)


def _xs(x0, x1):
    return [x0] + [w[0] for w in WING if x0 + .004 < w[0] < x1 - .004] + [x1]


def skin(s, x0, x1, ya, yb, g, m, lift=0., th=.010, cuts=(), bevel=.0022):
    """One skin panel of the wing, bent along the airfoil: from span x0 to x1, between the chord lines ya and yb."""
    rings = []
    xs = _xs(x0, x1)
    kinks = [f for f, _ in (TOP if g > 0 else BOT)[1:-1] if all(ya(x) + .006 < ch(f)(x) < yb(x) - .006 for x in xs)]
    for x in xs:
        ys = [ya(x)] + [ch(f)(x) for f in kinks] + [yb(x)]
        rings.append([su(s, x, y, g, lift) for y in ys] + [su(s, x, y, g, lift - th) for y in ys[::-1]])
    return hull(rings, m, bevel, list(cuts))


def nose(s, x0, x1, m="slateb", lift=.0035, cuts=()):
    """Chamfered leading edge cap."""
    rings = []
    for x in _xs(x0, x1):
        le, te, z, t = _lin(WING, x)
        a, b, c = ch(.105)(x), ch(.05)(x), ch(.012)(x)
        rings.append([su(s, x, a, 1, lift), su(s, x, b, 1, lift + .002), V(s * x, c - .006, z + t * .10), V(s * x, c - .006, z - t * .11), su(s, x, b, -1, lift + .002), su(s, x, a, -1, lift)])
    return hull(rings, m, .003, list(cuts))


def _core(s, x0, x1, hinge, inset, cuts=()):
    rings = []
    for x in _xs(x0, x1):
        e = hinge(x) - .024
        ys = [ch(.07)(x), ch(.10)(x), ch(.34)(x), ch(.66)(x) if ch(.66)(x) < e - .01 else e - .01, e]
        rings.append([su(s, x, y, 1, -inset) for y in ys] + [su(s, x, y, -1, -inset) for y in ys[::-1]])
    ob = hull(rings, "graphite", 0)
    if cuts:
        cut(ob, *cuts, bevel=0)


def _sec(s, x, k=1., d0=0., d1=0.):
    """Whole wing section at x as a closed ring."""
    le, te, z, t = _lin(WING, x)
    le, te = le + d0, te + d1
    return [V(s * x, le + (te - le) * f, z + t * .5 * h * k) for f, h in [(0, .12)] + TOP[1:] + BOT[:0:-1] + [(0, -.12)]]


JACKS = {}


def _surface(s, name, parent, x0, x1, hinge, jacks, tab=None):
    """Hinged control surface with a round nose, stiffeners, a trim tab and pinned jacks."""
    side = "L" if s > 0 else "R"
    A, B = [V(s * x, hinge(x) + .008, (su(s, x, hinge(x), 1).z + su(s, x, hinge(x), -1).z) / 2) for x in (x0, x1)]
    piv = A.lerp(B, .5)
    part(name + side, piv, parent)
    for i, (a, b, m) in enumerate(((x0, tab, "slateb"), (tab + .005, x1, "belly")) if tab else ((x0, x1, "belly"),)):
        rings = []
        for x in (a, b):
            h, te = hinge(x), ch(1.)(x)
            rings.append([su(s, x, h + .010, 1), su(s, x, te, 1), su(s, x, te, -1), su(s, x, h + .010, -1)])
        cuts = []
        if b - a > .2:
            k = 4 if b - a > .4 else 2
            for j in range(1, k):
                x = a + (b - a) * j / k
                cuts.append(bit((.004, .5, .5), (s * x, hinge(x) + .27, 0)))
        hull(rings, m, .0025, cuts, core="graphite", inset=.0035)
    r = min((su(s, x, hinge(x), 1) - su(s, x, hinge(x), -1)).length for x in (x0, x1)) * .46
    rod(A, B, r, "graphite", seg=28)            # nose of the surface, seen in the gap
    ax = (B - A).normalized() * s               # points to +X
    out = []
    for i, x in enumerate(jacks):
        h = hinge(x)
        c, e = su(s, x, h - .135, -1, .026), su(s, x, h + .036, -1, .030)
        part(name + side)
        q = su(s, x, h + .040, -1, -.004)
        for o in (-1, 1):                       # horn on the flap
            hull([[q + V(o * .012 + k * .0025, -.022, 0), q + V(o * .012 + k * .0025, .040, 0), e + V(o * .012 + k * .0025, .009, -.006), e + V(o * .012 + k * .0025, -.009, -.006)] for k in (-1, 1)], "graphite", .001)
        rod(e - X * .017, e + X * .017, .0055, "steel", seg=16)
        part(parent)
        b0 = su(s, x, h - .135, -1, -.002)
        beam(b0 - Y * .035, b0 + Y * .030, (.050, .008), (.050, .008), "graphite", up=Z, bevel=.0015)
        for o in (-1, 1):
            beam(b0 + V(o * .017, 0, 0), c + V(o * .017, 0, -.008), (.006, .034), (.006, .018), "graphite", up=Y, bevel=.001)
        rod(c - X * .024, c + X * .024, .006, "steel", seg=16)
        d = (e - c).normalized()
        L = (e - c).length
        n = f"{name}{side}{i}"
        part("jack_" + n, c, parent)
        ball(c, .012, "steel")
        rod(c, c + d * L * .60, .0135, "gunmetal", seg=28)
        rod(c + d * L * .54, c + d * L * .62, .0160, "graphite", seg=28)
        rod(c + d * .018 , c + d * .030, .0160, "graphite", seg=28)
        part("rod_" + n, e, parent)
        ball(e, .010, "steel")
        rod(e, e - d * L * .55, .0072, "steel", seg=20)
        out.append((n, c, e))
    JACKS[name + side] = (piv, ax, out)


def flap(P, name, deg):
    """Swings a control surface, deg > 0 trailing edge down, and keeps its jacks pinned."""
    piv, ax, js = JACKS[name]
    ob = P[name]
    ob.rotation_mode = "AXIS_ANGLE"
    ob.rotation_axis_angle = (RAD(-deg), *ax)
    m = Matrix.Rotation(RAD(-deg), 3, ax)
    for n, c, e in js:
        e1 = piv + m @ (e - piv)
        q = (e - c).rotation_difference(e1 - c)
        for k in ("jack_", "rod_"):
            P[k + n].rotation_mode = "QUATERNION"
            P[k + n].rotation_quaternion = q
        P["rod_" + n].location = Vector(P["rod_" + n]["rest"]) + e1 - e


def _wing(s):
    L = "L" if s > 0 else "R"
    W, K, O = "wing_" + L, "skin_" + L, "outer_" + L
    part(W, (s * .20, .1, 0), "body")
    n = V(-s * .205, 0, .979)
    c = V(s * FAN.x, FAN.y, FAN.z)
    hole = lambda r: kit.rod(c - n * .5, c + n * .5, r, "shell", seg=80)  # noqa: E731
    _core(s, .10, .985, hin, .013, [hole(RF + .012)])
    for x in (.30, .40, .50, .62, .74, .85, .93):          # ribs under the skin: seen only where it is torn off
        for g in (-1, 1):
            rr = [ch(.12)(x), ch(.34)(x)]
            if getattr(rk, "TURNING", False) and abs(x - FAN.x) < RF + .02:      # as designed, their ends stick out into the fan duct
                rr[1] = min(rr[1], FAN.y - math.sqrt((RF + .02) ** 2 - (x - FAN.x) ** 2))
            beam(su(s, x, rr[0], g, -.012), su(s, x, rr[1], g, -.012), (.007, .012), (.007, .012), "anodized", bevel=0)
    part(K, (s * .20, .1, 0), W)
    # skins: panels end on the folds of the airfoil, each at its own height
    for x0, x1 in ((.17, .452), (.457, .792), (.797, .972)):
        nose(s, x0, x1, cuts=[hole(RF + .012)] if x0 > .4 and x1 < .8 else ())
    G = .0025
    under = "belly_" + L if getattr(rk, "TURNING", False) else K         # the game tears the lower skin off: there it is a part of its own
    if under != K:
        part(under, (s * .20, .1, 0), W)
    for g, m in ((1, "shell"), (-1, "belly")):
        part(K if g > 0 else under)
        fr, md = ch(.105, .004), ch(.34 if g > 0 else .335, G)
        for x0, x1, a, b, mm, li in ((.17, .330, fr, ch(.337), "slateb" if g < 0 else m, .0), (.335, .905, fr, ch(.337), m, .003), (.910, .972, fr, ch(.337), "slateb", .0),
                                     (.17, .330, ch(.345), lambda x: hin(x) - .014, m, .002), (.335, .905, ch(.345), lambda x: hin(x) - .014, m, .0), (.910, .972, ch(.345), lambda x: hin(x) - .014, m, .002)):
            cs = [hole(RF + .012)]
            if g < 0 and x0 == .17 and mm == m:
                q = V(s * .245, .37, 0)
                cs += hatch(su(s, .262, .37, g, li), sn(s, .262, .37, g), Y, .085, .16, material=m)
            skin(s, x0, x1, a, b, g, mm, li, cuts=cs)
    # fixed trailing edge between the body and the flap
    part(K)
    hull([[su(s, x, hin(x) - .010, 1), su(s, x, ch(1.)(x), 1), su(s, x, ch(1.)(x), -1), su(s, x, hin(x) - .010, -1)] for x in (.15, .26, .311)], "shell", .003)
    # armoured collar round the exhaust of the fan, and a lower one round the inlet
    for g, m, h0, h1 in ((-1, "slateb", .022, .061), (1, "shell", .020, .064)):
        part(K if g > 0 else under)
        for i in range(4):
            a0 = 90 * i + 45 + 1
            arc_shell(c, n * g, [(RF + .036, h0), (RF + .068, h0), (RF + .063, h1 - .012), (RF + .048, h1), (RF + .036, h1)], a0, a0 + 88, m, seg=96, bevel=.002)
        ring_of(screw, c + n * g * (h1 - .001), n * g, RF + .042, 16, r=.0040)
    # fold joint: rib with knuckles on a pin
    part(W)
    hull([_sec(s, .977, 1.12, -.010, .006), _sec(s, .996, 1.12, -.010, .006)], "graphite", .003)
    y0, y1 = ch(.24)(1.), ch(.74)(1.)
    a, b = su(s, 1., y0, -1, .012), su(s, 1., y1, -1, .012)
    rod(a - Y * .012, a.lerp(b, 1) + Y * .012, .0075, "steel", seg=16)
    for i in range(9):
        p, q = a.lerp(b, (i + .06) / 9), a.lerp(b, (i + .94) / 9)
        if i % 2:
            part(W)
        else:
            part(O, V(s, .2, a.z), W)
        rod(p, q, .0165, "graphite" if i % 2 else "gunmetal", seg=24)
        m_ = (p + q) / 2
        beam(m_ + V(0, 0, .010), m_ + V(s * (-.030 if i % 2 else .030), 0, .016), ((q - p).length, .012), ((q - p).length, .008), "graphite" if i % 2 else "gunmetal", up=Z, bevel=.0015)
    # ---------------------------------------------------------------- outer panel
    part(O)
    hull([_sec(s, 1.002, 1.10, -.008, .004), _sec(s, 1.022, 1.06, -.004, .002)], "graphite", .003)
    _core(s, 1.015, 1.372, hout, .010)
    nose(s, 1.027, 1.20)
    nose(s, 1.205, 1.365)
    for g, m in ((1, "shell"), (-1, "belly")):
        fr = ch(.105, .004)
        for x0, x1, a, b, mm, li in ((1.027, 1.232, fr, ch(.337), m, .002), (1.237, 1.365, fr, ch(.337), m, .0), (1.027, 1.105, ch(.345), lambda x: hout(x) - .013, "slateb", .0), (1.110, 1.365, ch(.345), lambda x: hout(x) - .013, m, .002)):
            cs = hatch(su(s, 1.255, .315, g, li), sn(s, 1.255, .315, g), Y, .125, .085, material=m) if x0 == 1.110 else ()
            skin(s, x0, x1, a, b, g, mm, li, .008, cuts=cs)
    hull([[su(s, x, hout(x) - .010, 1), su(s, x, ch(1.)(x), 1), su(s, x, ch(1.)(x), -1), su(s, x, hout(x) - .010, -1)] for x in (1.024, 1.046)], "graphite", .002)
    ticks(su(s, 1.19, .115, -1, .0025), sn(s, 1.19, .115, -1), Y, 3, .013, .070, .013, "mark", slant=.5 * s)
    # tip: slate with one pale band, a thick end plate and static wicks
    for x0, x1, m in ((1.371, 1.495, "slateb"), (1.501, 1.560, "belly"), (1.566, 1.858, "slateb")):
        hull([_sec(s, x) for x in _xs(x0, x1)], m, .003, [slab("x", s * 1.715, .004)] if x1 > 1.8 else (), core="graphite", inset=.0035)
    hull([_sec(s, 1.375, .85, .01, -.01), _sec(s, 1.42, .85, .01, -.01), _sec(s, 1.84, .85, .01, -.01)], "graphite", 0)
    for x in (1.60, 1.69, 1.78):
        q = su(s, x, ch(.97)(x), 1, -.003)
        rod(q, q + V(s * .010, .075, -.004), .0022, "polymer", r2=.0012, seg=8)
    hull([[V(s * (x + o), y, z) for x, y, z in r for o in (0,)] for r in (
        [(1.850, .430, .048), (1.850, .600, .054), (1.850, .775, .044), (1.850, .775, .014), (1.850, .600, .004), (1.850, .430, .016)],
        [(1.872, .425, .048), (1.878, .600, .056), (1.874, .790, .046), (1.866, .790, .012), (1.866, .600, .002), (1.866, .425, .014)],
        [(1.905, .640, .112), (1.910, .710, .120), (1.915, .870, .124), (1.917, .872, .112), (1.913, .710, .108), (1.911, .640, .106)])], "slateb", .002)
    led(V(s * 1.8725, .52, .030), V(s, 0, 0), "led_red", .005)
    # pylon with one guided bomb
    x = 1.175
    y0, y1 = ch(.22)(x), ch(.72)(x)
    p0, p1 = su(s, x, y0, -1, -.004), su(s, x, y1, -1, -.004)
    zb = min(p0.z, p1.z) - .052
    hull([[V(s * x - .011 * k, y0, p0.z), V(s * x - .011 * k, y1, p1.z), V(s * x - .009 * k, y1 - .050, zb), V(s * x - .009 * k, y0 + .055, zb)] for k in (-1, 1)], "slateb", .003)
    hull([[V(s * x - .020 * k, y0 - .012, p0.z + .003), V(s * x - .020 * k, y1 + .012, p1.z + .003), V(s * x - .018 * k, y1 + .006, p1.z - .010), V(s * x - .018 * k, y0 - .002, p0.z - .010)] for k in (-1, 1)], "graphite", .002)
    r = .034
    q = V(s * x, (y0 + y1) / 2 - .02, zb - r - .006)
    for o in (-.055, .075):                     # sway braces
        for k in (-1, 1):
            beam(V(s * x, q.y + o, zb + .010), q + V(k * .029, o, .030), (.014, .007), (.018, .006), "graphite", up=Y, bevel=.001)
        beam(V(s * x, q.y + o, zb + .004), V(s * x, q.y + o, zb - .008), (.016, .024), (.016, .024), "steel", up=Y, bevel=.001)
    part("part_store_" + L, q, O)
    lathe([(0, -.335), (.009, -.332), (.016, -.318)], q, Y, "glass", seg=36, angle=40)
    lathe([(.016, -.319), (.026, -.285), (r, -.215), (r, -.150)], q, Y, "graphite", seg=36, angle=30)
    lathe([(r, -.146), (r, .150), (.031, .152)], q, Y, "belly", seg=36, angle=30)
    lathe([(0, -.155), (r * .95, -.155), (r * .95, .16), (0, .16)], q, Y, "graphite", seg=36)
    lathe([(r, .156), (r * .98, .235), (.024, .290), (.021, .290), (.018, .262), (0, .262)], q, Y, "slateb", seg=36, angle=30)
    full_ring(q, Y, [(r - .001, -.118), (r + .0012, -.118), (r + .0012, -.100), (r - .001, -.100)], "mark", seg=36)
    for i in range(4):
        a = math.pi / 4 + i * math.pi / 2
        u = V(math.cos(a), 0, math.sin(a))
        t = V(-math.sin(a), 0, math.cos(a)) * .0018
        hull([[q + u * r * .9 + Y * .165 + t * k, q + u * r * .9 + Y * .275 + t * k, q + u * .082 + Y * .285 + t * k, q + u * .082 + Y * .235 + t * k] for k in (-1, 1)], "graphite", .0008)
        hull([[q + u * r * .9 - Y * .205 + t * k, q + u * r * .9 - Y * .155 + t * k, q + u * .058 - Y * .158 + t * k, q + u * .058 - Y * .178 + t * k] for k in (-1, 1)], "graphite", .0008)
    # control surfaces
    _surface(s, "flap_", W, .317, .968, hin, (.352, .905), tab=.400)
    _surface(s, "ail_", O, 1.052, 1.362, hout, (1.085,))
    # ---------------------------------------------------------------- lift fan
    part("fan_duct_" + ("L" if s > 0 else "R"), c, "wing_" + ("L" if s > 0 else "R"))
    full_ring(c, n, [(RF, .052), (RF + .010, .066), (RF + .030, .068), (RF + .042, .060), (RF + .014, .050), (RF + .012, -.050), (RF + .034, -.058), (RF + .022, -.068), (RF + .004, -.066), (RF - .004, -.046)], "graphite", seg=112)
    ring_of(screw, c + n * .066, n, RF + .024, 20, r=.0036)
    m = frame(c, c + n, up=Y)
    ax, ay = (m.to_3x3() @ X), (m.to_3x3() @ Y)
    for i in range(5):                          # inlet vanes over the rear half of the disc
        o = (.10 + i * .040)
        h = math.sqrt(max(0, (RF + .004) ** 2 - o * o))
        q = c + ay * o + n * .056
        beam(q - ax * h, q + ax * h, (.026, .003), (.026, .003), "slate", up=(n + ay * .75), bevel=0)
    for i in range(3):
        a = 2 * math.pi * i / 3 + math.pi / 2
        u = ax * math.cos(a) + ay * math.sin(a)
        beam(c + u * .06 - n * .055, c + u * (RF + .004) - n * .036, (.012, .050), (.008, .036), "carbon", up=n, bevel=.002)
    part("motor_" + ("L" if s > 0 else "R"), c, "fan_duct_" + ("L" if s > 0 else "R"))
    motor(c - n * .080, n, .092, .105, fins=16)
    lathe([(.086, 0), (.080, -.014), (.052, -.036), (0, -.044)], c - n * .134, n, "shell2", seg=48)
    part("rotor_" + ("L" if s > 0 else "R"), c, "fan_duct_" + ("L" if s > 0 else "R"))
    blades(c + n * .012, RF - .010, 7, r0=.22, chord=.24, sweep=.30, pitch=.55, axis=n, cw=s)
    lathe([(.050, -.022), (.056, -.014), (.054, .018), (.034, .040), (0, .050)], c + n * .010, n, "graphite", seg=40)
    # bolts and marks on the upper skin
    part(K)
    for x, y in ((.38, -.36), (.62, -.25), (.86, -.17), (.36, .42), (.90, .40)):
        screws([su(s, x, y, 1, .002)], sn(s, x, y, 1), .0050)
    part(under)
    for x, y in ((.40, -.355), (.62, -.26), (.84, -.17), (.355, .335), (.945, .40), (.945, -.10)):
        screws([su(s, x, y, -1, .002)], sn(s, x, y, -1), .0050)
    part(K)
    ticks(su(s, .475, -.275, 1, .003), sn(s, .475, -.275, 1), -Y, 3, .012, .050, .012, "mark", slant=.5 * s)


FUS = [(0, -.110), (.090, -.110), (.165, -.040), (.178, .010), (.120, .098), (.055, .132), (0, .132)]


FST = [(-1.50, .16, .16, -.045), (-1.38, .30, .32, -.036), (-1.05, .62, .66, -.014), (-.62, .98, 1.0, 0), (.10, 1.12, 1.08, 0), (.62, 1.04, 1.02, .008), (.92, .86, .92, .016)]


def fu(x, z, y, d=0.):
    """Point of the fuselage outline (x, z) at the station y, pushed out by d."""
    sx, sz, dz = _lin(FST, y)
    n = V(x, 0, z + .01).normalized() * d
    return V(x * sx, y, z * sz + dz) + n


def _belt(ys, pts, m, d=.007, cuts=(), bevel=.0025):
    """Armour plate that follows the fuselage: pts are outline points from one side to the other."""
    return hull([[fu(x, z, y, d) for x, z in pts] + [fu(x, z, y, -.004) for x, z in pts[::-1]] for y in ys], m, bevel, list(cuts))


def _fuselage():
    part("body")
    st = [(y, sx, sz, dz) for y, sx, sz, dz in FST]
    rings = [[V(p.x, p.y, p.z + dz) for p in outline(FUS, y, sx, sz)] for y, sx, sz, dz in st]
    low = [(0, -.110), (.090, -.110), (.165, -.040), (.178, .006)]
    top = [(0, .010), (.178, .010), (.120, .098), (.055, .132), (0, .132)]
    # as designed, the lowest bomb hangs out through the shut doors; the game's version has a higher bay and rack, so that it can shut
    turning = getattr(rk, "TURNING", False)
    up = .135 if turning else 0
    bay = bit((.236, .70, .20 + up), (0, .10, -.150 + up / 2))
    hull([[V(p.x, p.y, p.z + dz) for p in outline(low, y, sx, sz)] for y, sx, sz, dz in st], "belly", .0035,
         [bit((2, .44, .020), (0, -1.33, -.034)), slab("y", -.98, .0045), slab("y", -.30, .0045), slab("y", .50, .0045), slab("y", .70, .0045), bay, bit((.128, .128, .06), (0, .60, -.110))], core=None)
    hull([[V(p.x, p.y, p.z + dz) for p in outline(top, y, sx, sz)] for y, sx, sz, dz in st], "shell", .0035,
         [slab("y", -1.10, .0045), slab("y", -.50, .0045), slab("y", .56, .0045), bit((.004, .90, .3), (.075, .02, .25)), bit((.004, .90, .3), (-.075, .02, .25))] + ([bit((.236, .70, .20 + up), (0, .10, -.150 + up / 2))] if turning else []), core=None)
    core = hull([[V(p.x * .93, p.y * .995, .01 + (p.z - .01) * .93) for p in r] for r in rings], "glass", 0)
    cut(core, bit((.232, .69, .20 + up), (0, .10, -.146 + up / 2)), bevel=0)
    # belly: slate chin in two facets, graphite keel, hatches, exhaust louvres of the electronics bay
    wide = [(-.168, -.036), (-.090, -.110), (.090, -.110), (.168, -.036)]
    keel = [(-.052, -.110), (-.050, -.1101), (.050, -.1101), (.052, -.110)]
    _belt((-1.345, -1.20, -1.055), wide, "slateb", .006)
    _belt((-1.048, -.985, -.955), [(-.140, -.063), (-.090, -.110), (.090, -.110), (.140, -.063)], "slateb", .006)
    _belt((-.945, -.62, -.262), keel, "graphite", .006, [slab("y", -.62, .004)])
    for k in (-1, 1):
        n = V(k * .070, 0, -.075).normalized()
        q = fu(k * .1275, -.075, -.46)
        P = [fu(k * x, z, y) for x, z, y in ((.100, -.1007, -.56), (.155, -.0493, -.52), (.155, -.0493, -.36), (.100, -.1007, -.36))]
        panel(P, n, .006, "slateb", .0015, .004)
        screws([p.lerp(q, .16) + n * .0055 for p in P], n, .0045)
        hull([[fu(k * .072, -.110, y, d) + V(k * w, 0, 0) for w, y, d in ((-.0025, -.90, -.002), (.0025, -.90, -.002), (.0025, -.72, -.002), (-.0025, -.72, -.002))],
              [fu(k * .072, -.110, y, .034) + V(k * w, 0, 0) for w, y in ((-.001, -.80), (.001, -.80), (.001, -.73), (-.001, -.73))]], "graphite", .0008)
    louvres(fu(0, -.110, .60, .002), -Z, Y, .120, .120, 6, depth=.020)
    screws([fu(k * .080, -.110, y, 0) for k in (-1, 1) for y in (.525, .675, .75, .86)], -Z, .0050)
    # chin turret: the bomb aimer's eye
    q = V(0, -.800, -.112)
    disc(q, Z, .070, .020, "graphite", seg=56)
    ring_of(screw, q - Z * .010, -Z, .060, 10, r=.0036)
    lathe([(.050, .012), (.050, -.012), (.0475, -.030), (.036, -.047), (.018, -.056), (0, -.058)], q, Z, "graphite", seg=56, angle=40)
    d = V(0, -.90, -.44).normalized()
    eye(q - Z * .016 + d * .045, d, .0185)
    for k in (-1, 1):
        e = V(k * .62, -.72, -.36).normalized()
        optic(q - Z * .014 + e * .049, e, .0105, depth=.02)
    # frame round the bomb bay, with hinge knuckles for the doors
    for k in (-1, 1):
        beam((k * .1285, -.262, -.094), (k * .1285, .462, -.094), (.014, .040), (.014, .040), "graphite", bevel=.002)
        for y in (-.235, .035, .305):
            rod((k * .1225, y, -.110), (k * .1225, y + .06, -.110), .0075, "gunmetal", seg=16)
    for y in (-.258, .458):
        beam((-.128, y, -.103), (.128, y, -.103), (.016, .028), (.016, .028), "graphite", bevel=.002)
    # nose probe and lenses
    rod((0, -1.50, -.045), (0, -1.66, -.047), .0085, "steel", r2=.005, seg=16)
    rod((0, -1.66, -.047), (0, -1.70, -.047), .0035, "steel", seg=10)
    for x in (-.030, .030):
        optic((x, -1.372, -.034), -Y, .0095, depth=.02)
    # spine: raised slate fairing with intake grille
    hull([[V(x * w, y, .118 + h * q) for x, q in ((1, 0), (.62, 1), (-.62, 1), (-1, 0))] for y, w, h in ((-.44, .040, .012), (-.30, .070, .050), (.44, .078, .068), (.86, .058, .040))], "slate", .003, [slab("y", -.06, .004), slab("y", .34, .004)], core="graphite", inset=.004)
    louvres((0, .15, .180), V(0, -.02, 1), Y, .070, .26, 9, depth=.016)
    screws([(s * .056, y, .168) for s in (-1, 1) for y in (-.18, .0, .28, .42)], V(0, 0, 1), .0045)
    for s in (-1, 1):
        # side intake under the wing root
        ob = limb((s * .185, -.62, -.055), (s * .180, .30, -.050), [(0, .046, .052, .35), (.3, .058, .058, .35), (1, .030, .030, .4)], "belly", cuts=[bit((.072, .24, .080), (s * .186, -.62, -.055))], core=None, bevel=.003)
        beam((s * .186, -.50, -.055), (s * .186, -.49, -.055), (.080, .090), (.080, .090), "polymer", bevel=0)
        for i in range(3):
            beam((s * .186, -.600, -.082 + i * .027), (s * .186, -.545, -.082 + i * .027), (.078, .003), (.078, .003), "graphite", bevel=0)
        # tail fins, canted out
        a, b = V(s * .150, .60, .080), V(s * .330, .98, .430)
        hull([[a + V(0, -.17, 0), a + V(s * .013, .02, 0), a + V(0, .25, -.01), a + V(-s * .013, .02, 0)], [b + V(0, -.07, 0), b + V(s * .005, .01, 0), b + V(0, .10, 0), b + V(-s * .005, .01, 0)]], "shell", .002,
             [kit.box((.8, .8, .004), a.lerp(b, .66), "shell", bevel=0), kit.beam(a + V(0, .13, -.1), b + V(0, .045, .1), (.5, .004), (.5, .004), "shell", up=Y, bevel=0)], core="graphite", inset=.0025)
        hull([[a.lerp(b, .665) + V(0, -.103, .003), a.lerp(b, .665) + V(s * .0082, .013, .003), a.lerp(b, .665) + V(0, .150, .003), a.lerp(b, .665) + V(-s * .0082, .013, .003)], [b + V(s * .002, -.071, .003), b + V(s * .007, .01, .003), b + V(0, .101, .003), b + V(-s * .004, .01, .003)]], "slate", .0015)
        led((s * .160, .90, .07), V(s, .2, 0), "led_red", .004)
        screws([(s * .172, y, .040) for y in (-.40, -.14)], V(s * .8, 0, .6), .0050)


def _engine():
    part("engine", (0, .95, .03), "body")
    c = V(0, .86, .028)
    full_ring(c, Y, [(.122, 0), (.156, .02), (.168, .10), (.164, .20), (.148, .235), (.134, .235), (.134, .02)], "graphite", seg=80)
    full_ring(c, Y, [(.140, .236), (.152, .236), (.152, .282), (.140, .282)], "amber_cell", seg=80)
    for i in range(20):
        a = 2 * math.pi * i / 20
        u = V(math.cos(a), 0, math.sin(a))
        beam(c + u * .152 + Y * .232, c + u * .152 + Y * .288, (.012, .012), (.012, .012), "anodized", up=u, bevel=0)
    full_ring(c, Y, [(.132, .284), (.160, .284), (.160, .312), (.150, .320), (.132, .320)], "graphite", seg=80)
    for i in range(12):                         # nozzle petals
        a = 2 * math.pi * (i + .5) / 12
        u, t = V(math.cos(a), 0, math.sin(a)), V(-math.sin(a), 0, math.cos(a))
        hull([[c + u * r + t * w * o + Y * y for r, o in ((r0, -1), (r0, 1), (r0 - .010, 1), (r0 - .010, -1))] for r0, w, y in ((.152, .038, .318), (.140, .035, .40), (.116, .028, .47))], "heat", .0015)
    lathe([(.052, .10), (.050, .30), (.030, .40), (0, .44)], c, Y, "heat", seg=40)
    disc(c + Y * .16, Y, .134, .01, "polymer")
    for i in range(9):
        a = 2 * math.pi * i / 9
        u = V(math.cos(a), 0, math.sin(a))
        beam(c + u * .04 + Y * .20, c + u * .134 + Y * .20, (.030, .006), (.040, .006), "gunmetal", up=(Y + V(-math.sin(a), 0, math.cos(a)) * .8), bevel=0)


def _bay():
    rz = .066 if getattr(rk, "TURNING", False) else 0
    part("rack", (0, .10, -.055 + rz), "body")
    c = V(0, .10, -.060 + rz)
    rod(c - Y * .33, c + Y * .33, .020, "steel", seg=24)
    for y in (-.20, .20):
        disc(c + Y * y, Y, .046, .022, "graphite", seg=36)
    for i in range(6):
        a = 2 * math.pi * i / 6 + math.pi / 6
        u = V(math.cos(a), 0, math.sin(a))
        q = c + u * .073
        part(f"bomb_{i}", q, "rack")
        lathe([(0, -.215), (.010, -.212), (.021, -.190), (.029, -.150), (.0305, -.110), (.0305, .100), (.024, .150), (.017, .172), (0, .172)], q, Y, "nose", seg=32, angle=40)
        full_ring(q, Y, [(.0300, -.098), (.0318, -.098), (.0318, -.080), (.0300, -.080)], "red_cell", seg=32)
        for j in range(4):
            b = a + math.pi / 4 + j * math.pi / 2
            w = V(math.cos(b), 0, math.sin(b))
            beam(q + w * .020 + Y * .115, q + w * .020 + Y * .175, (.002, .030), (.002, .036), "graphite", up=w, bevel=0)
        part("rack")
        for y in (-.12, .10):
            beam(c + u * .03 + Y * y, c + u * .075 + Y * y, (.030, .012), (.056, .012), "graphite", up=Y, bevel=.002)
    for s in (-1, 1):
        part("door_" + ("L" if s > 0 else "R"), (s * .1225, .10, -.110), "body")
        hull([[V(s * x, y, z) for x, z in ((.002, -.123), (.100, -.123), (.120, -.110), (.120, -.102), (.002, -.113))] for y in (-.245, .445)], "belly", .0025, [slab("y", -.085, .003), slab("y", .285, .003)], core="graphite", inset=.0025)
        for y in (-.205, -.05, .10, .25, .405):
            beam((s * .008, y, -.110), (s * .112, y, -.103), (.010, .014), (.010, .010), "graphite", bevel=.0015)
        beam((s * .010, -.235, -.110), (s * .010, .435, -.110), (.010, .012), (.010, .012), "graphite", bevel=.0015)
        for y in (-.17, .10, .37):
            rod((s * .1225, y - .012, -.110), (s * .1225, y + .012, -.110), .0085, "graphite", seg=16)
        ticks(V(s * .055, .10, -.1235), -Z, X, 5, .012, .070, .016, "mark", slant=.6)


def build():
    _fuselage()
    for s in (-1, 1):
        _wing(s)
    _engine()
    _bay()


def controls(P, l, r, al=0., ar=0.):
    """Flaps and ailerons, degrees, positive down."""
    for n, d in (("flap_L", l), ("flap_R", r), ("ail_L", al), ("ail_R", ar)):
        flap(P, n, d)


def run_in(P):
    n = V(-.205, 0, .979)
    spin(P, "rotor_L", n, 26, 20)
    spin(P, "rotor_R", V(.205, 0, .979), -26, 75)
    pose(P, "door_L", (0, -100, 0))
    pose(P, "door_R", (0, 100, 0))
    pose(P, "body", (4, 12, 0))
    controls(P, 20, 14, -8, 12)


# ------------------------------------------------------------------------------------------------ damage
def _cutout(P, name, pts, n, half=.4):
    """Punches a hole of any outline (rest-pose points) through a part, along n. The torn edge shows bare graphite."""
    ob, piv = P[name], PIV[name]
    n = Vector(n).normalized()
    bm = bmesh.new()
    a, b = [[bm.verts.new(Vector(p) - piv + n * k * half) for p in pts] for k in (-1, 1)]
    bm.faces.new(a)
    bm.faces.new(b)
    for i in range(len(a)):
        j = (i + 1) % len(a)
        bm.faces.new((a[i], a[j], b[j], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = D.meshes.new("cutter")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(D.materials["graphite"])
    cu, tmp = D.objects.new("cutter", me), D.objects.new("tmp", ob.data)
    for o in (cu, tmp):
        C.scene.collection.objects.link(o)
    m = tmp.modifiers.new("c", "BOOLEAN")
    m.operation, m.solver, m.object, m.use_self, m.material_mode = "DIFFERENCE", "EXACT", cu, True, "TRANSFER"
    dg = C.evaluated_depsgraph_get()
    dg.update()
    new = D.meshes.new_from_object(tmp.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    co = np.empty(len(new.vertices) * 3, np.float32)
    new.vertices.foreach_get("co", co)
    at = new.attributes.get("rest") or new.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    at.data.foreach_set("vector", (co.reshape(-1, 3) + np.array(piv, np.float32)).ravel())
    ob.data = new
    for o in (cu, tmp):
        D.objects.remove(o)


def _raw(P, name, me, mats):
    """Adds a loose mesh (rest-pose coordinates) to a posed part."""
    q = me.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    co = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", co)
    q.data.foreach_set("vector", co)
    for m in mats:
        me.materials.append(D.materials[m])
    o = D.objects.new("torn", me)
    o.parent = P[name]
    o.matrix_parent_inverse = Matrix.Translation(-PIV[name])
    C.scene.collection.objects.link(o)
    return o


def graft(P, name, bm, mats):
    """Joins a bmesh in rest-pose coordinates to the mesh of a part, so that bend() and burn() work on it too. Its material indices count through mats."""
    ob, piv = P[name], PIV[name]
    me = ob.data
    have = [m.name.split(".")[0] for m in me.materials]
    idx = []
    for m in mats:
        if m not in have:
            me.materials.append(D.materials[m])
            have.append(m)
        idx.append(have.index(m))
    acc = bmesh.new()
    acc.from_mesh(me)
    rest = acc.verts.layers.float_vector.get("rest")
    new = {}
    for v in bm.verts:
        q = new[v] = acc.verts.new(v.co - piv)
        if rest:
            q[rest] = v.co
    for f in bm.faces:
        acc.faces.new([new[v] for v in f.verts]).material_index = idx[f.material_index]
    acc.to_mesh(me)
    acc.free()
    bm.free()
    if "custom_normal" in me.attributes:                                        # stale now, and torn metal has hard folds
        me.attributes.remove(me.attributes["custom_normal"])
    me.set_sharp_from_angle(angle=RAD(26))
    me.update()


def cords(P, name, at, d, n=6, L=.26, r=.006, seed=1, spread=.02, stiff=1.):
    """Torn cables that hang: every one has its own thickness and length; thin ones drop at once, thick ones hold their direction and then sag. World down is taken from the pose the part has now."""
    ob, rr = P[name], random.Random(seed)
    C.view_layer.update()
    c, d = Vector(at) - PIV[name], Vector(d).normalized()
    down = (ob.matrix_world.to_3x3().inverted() @ V(0, 0, -1)).normalized()
    x = d.orthogonal().normalized()
    y = d.cross(x)
    sizes = [1.7, .55, .85, .45, 1.15, .6, .4, 1.4, .7, .5]

    def curve(pts, rad, m):
        cu = D.curves.new("wire", "CURVE")
        cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.resolution_u, cu.use_fill_caps = "3D", rad, 3, 4, True
        sp = cu.splines.new("BEZIER")
        sp.bezier_points.add(len(pts) - 1)
        for bp, q in zip(sp.bezier_points, pts):
            bp.co = q
            bp.handle_left_type = bp.handle_right_type = "AUTO"
        cu.materials.append(D.materials.get(m) or D.materials["graphite"])
        o = D.objects.new("wire", cu)
        o.parent = ob
        C.scene.collection.objects.link(o)
    for i in range(n):
        k = sizes[i % len(sizes)] * rr.uniform(.9, 1.1)
        ll = L * rr.uniform(.45, 1.25) * (.8 if k > 1.3 else 1.)
        o = x * rr.uniform(-1, 1) + y * rr.uniform(-1, 1)
        p = c + o * spread
        v = (d + o * .45).normalized()
        wob, ph = (x * rr.uniform(-1, 1) + y * rr.uniform(-1, 1)) * .5, rr.uniform(0, 6)
        m = 9
        pts = [p - d * .05]
        for j in range(m + 1):
            pts.append(p.copy())
            v = (v + down * (.16 + .16 * j / m) * ll / L * 1.7 / (stiff * (.45 + .75 * k)) + wob * math.sin(ph + j * .9) * .22 / k).normalized()
            p = p + v * ll / m
        curve(pts, r * k, "rubber" if i % 3 else "graphite")
        e = (pts[-1] - pts[-2]).normalized()
        for j in range(2 if k < .8 else 4):                                     # bare strands, splayed a little
            w = V(rr.uniform(-1, 1), rr.uniform(-1, 1), rr.uniform(-1, 1)) * .35
            curve([pts[-1] - e * r, pts[-1] + (e + w * .4) * r * 2, pts[-1] + (e + w).normalized() * r * rr.uniform(3.5, 5.5)], r * k * .24, "steel")


def _petal(P, name, at, out, n, w, L, curl, seed, mat_="belly", th=.0045, taper=.55, jag=.24, weld=False):
    """A strip of skin peeled back from the edge of a hole: starts at `at`, runs along `out`, curls towards n."""
    r = random.Random(seed)
    at, out, n = Vector(at), Vector(out).normalized(), Vector(n).normalized()
    side = out.cross(n).normalized()
    k, m = 9, 5
    p, d = at - out * .012, out.copy()
    twist = r.uniform(-.5, .5)
    rows = []
    for i in range(k + 1):
        t = i / k
        ww = w * (1 - taper * t ** 1.5) * .5
        a = RAD(curl) * t ** .8
        dd = out * math.cos(a) + n * math.sin(a)
        nn = n * math.cos(a) - out * math.sin(a)
        ss = (side + nn * twist * t).normalized()
        end = [r.uniform(-jag, jag) * L if i == k else r.uniform(-.004, .004) for _ in range(m + 1)]
        rows.append([p + ss * (2 * j / m - 1) * ww * (1 + r.uniform(-.10, .10)) + dd * end[j] + nn * (.10 * w * (2 * j / m - 1) ** 2 * (1 - 2 * t)) for j in range(m + 1)])
        p = p + dd * L / k
    bm = bmesh.new()
    f = [[bm.verts.new(q + n * th * .5) for q in row] for row in rows]
    g = [[bm.verts.new(q - n * th * .5) for q in row] for row in rows]
    for i in range(k):
        for j in range(m):
            bm.faces.new((f[i][j], f[i][j + 1], f[i + 1][j + 1], f[i + 1][j])).material_index = 1
            bm.faces.new((g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1])).material_index = 0
    for i in range(k):
        for j in (0, m):
            bm.faces.new((f[i][j], f[i + 1][j], g[i + 1][j], g[i][j])).material_index = 1
    for j in range(m):
        for i in (0, k):
            bm.faces.new((f[i][j], f[i][j + 1], g[i][j + 1], g[i][j])).material_index = 1
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if weld:
        return graft(P, name, bm, (mat_, "graphite"))
    me = D.meshes.new("petal")
    bm.to_mesh(me)
    bm.free()
    return _raw(P, name, me, (mat_, "graphite"))


def trail(p, d, L, r0=.05, r1=.40, bend=(0, 0, 0), dens=30., seed=0., col=(.13, .125, .12), rough=1.):
    """Smoke that starts solid at the world point p, streams along d and breaks up into billows; bend: how far the wind has carried its end."""
    p, d, bend = Vector(p), Vector(d).normalized(), Vector(bend)
    lo, hi = V(9e9, 9e9, 9e9), V(-9e9, -9e9, -9e9)
    for i in range(21):
        t = i / 20
        q = p + d * L * t + bend * t ** 1.7
        r = (r0 + (r1 - r0) * t ** .75) * 1.5
        for k in range(3):
            lo[k], hi[k] = min(lo[k], q[k] - r), max(hi[k], q[k] + r)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.)
    me = D.meshes.new("smoke")
    bm.to_mesh(me)
    bm.free()
    ob = D.objects.new("smoke", me)
    ob.location, ob.scale = (lo + hi) / 2, hi - lo
    C.scene.collection.objects.link(ob)
    m = D.materials.new("smoke")
    m.use_nodes = True
    nt = m.node_tree
    N, K = nt.nodes, nt.links.new
    N.clear()

    def mth(op, a, b=0., c=0.):
        q = N.new("ShaderNodeMath")
        q.operation = op
        for i, v in enumerate((a, b, c)):
            if isinstance(v, (int, float)):
                q.inputs[i].default_value = v
            else:
                K(v, q.inputs[i])
        return q.outputs[0]

    def vec(op, a, b=(0, 0, 0), scale=None):
        q = N.new("ShaderNodeVectorMath")
        q.operation = op
        for i, v in enumerate((a, b)):
            if isinstance(v, (tuple, Vector)):
                q.inputs[i].default_value = v
            else:
                K(v, q.inputs[i])
        if scale is not None:
            K(scale, q.inputs["Scale"])
        return q.outputs["Value"] if op in ("DOT_PRODUCT", "LENGTH") else q.outputs[0]

    def noise(size, detail, w, out=0):
        q = N.new("ShaderNodeTexNoise")
        q.noise_dimensions = "4D"
        q.inputs["Scale"].default_value, q.inputs["Detail"].default_value, q.inputs["Roughness"].default_value, q.inputs["W"].default_value = 1 / size, detail, .6, w
        K(rel, q.inputs["Vector"])
        return q.outputs[out]
    rel = vec("SUBTRACT", N.new("ShaderNodeNewGeometry").outputs["Position"], p)
    s = mth("DIVIDE", vec("DOT_PRODUCT", rel, d), L)
    s0 = mth("MINIMUM", mth("MAXIMUM", s, 0.), 1.)
    rad = mth("MULTIPLY_ADD", mth("POWER", s0, .75), r1 - r0, r0)
    # the plume is carried about by big slow eddies, more and more the further it has gone
    eddy = vec("SCALE", vec("SUBTRACT", noise(r1 * 1.5, 1, seed + 3, 1), (.5, .5, .5)), scale=mth("MULTIPLY", rad, mth("MULTIPLY_ADD", s0, 2.0 * rough, .5)))
    off = vec("SUBTRACT", vec("SUBTRACT", rel, vec("SCALE", d, scale=mth("MULTIPLY", s, L))), vec("SCALE", bend - d * bend.dot(d), scale=mth("POWER", s0, 1.7)))
    dist = mth("DIVIDE", vec("LENGTH", vec("ADD", off, eddy)), rad)
    fine = mth("SUBTRACT", noise(r1 * .55, 6, seed), .5)
    puff = mth("SUBTRACT", noise(r1 * .22, 4, seed + 7), .5)
    e = mth("ADD", mth("SUBTRACT", .92, dist), mth("ADD", mth("MULTIPLY", fine, mth("MULTIPLY_ADD", s0, 2.4 * rough, .9)), mth("MULTIPLY", puff, 1.1)))
    e = mth("MINIMUM", mth("MAXIMUM", mth("MULTIPLY", e, 1.6), 0.), 1.)
    head = mth("MINIMUM", mth("MAXIMUM", mth("MULTIPLY_ADD", s, L / r0 * .8, .8), 0.), 1.)
    e = mth("MULTIPLY", mth("MULTIPLY", e, head), mth("POWER", mth("SUBTRACT", 1., s0), 1.1))
    v = N.new("ShaderNodeVolumePrincipled")
    v.inputs["Color"].default_value = (*col, 1)
    K(mth("MULTIPLY", mth("MULTIPLY", e, dens), mth("DIVIDE", r0, rad)), v.inputs["Density"])
    v.inputs["Anisotropy"].default_value = .3
    o = N.new("ShaderNodeOutputMaterial")
    K(v.outputs[0], o.inputs["Volume"])
    me.materials.append(m)
    C.scene.cycles.volume_step_rate = 1.5
    C.scene.cycles.volume_max_steps = 192
    return ob


def _star(c, n, spec, seed, jag=.022):
    """Ragged outline round c in the plane across n: spec lists (degrees, radius)."""
    r = random.Random(seed)
    ref = (X - n * X.dot(n)).normalized()
    y = n.cross(ref)
    out = []
    for (a0, r0), (a1, r1) in zip(spec, spec[1:] + [(spec[0][0] + 360, spec[0][1])]):
        k = max(1, int((a1 - a0) / 7))
        for i in range(k):
            t = i / k
            a = RAD(a0 + (a1 - a0) * t + r.uniform(-1.8, 1.8))
            q = r0 + (r1 - r0) * t + (jag if i % 2 else -jag) * r.uniform(.4, 1.6)
            out.append(c + (ref * math.cos(a) + y * math.sin(a)) * q)
    return out


def _wreck(P):
    """A shell went through the front of the left fan: the lip is open, the skin peeled off its ribs, two blades gone, the outer wing hangs on its pin."""
    n = V(-.205, 0, .979).normalized()
    c = V(*FAN)
    ref = (X - n * X.dot(n)).normalized()
    y = n.cross(ref)
    pol = lambda a, r: c + (ref * math.cos(RAD(a)) + y * math.sin(RAD(a))) * r  # noqa: E731
    _cutout(P, "skin_L", _star(c, n, [(-125, .22), (-112, .43), (-90, .46), (-68, .47), (-45, .44), (-20, .39), (5, .37), (22, .22), (130, .16)], 5), n)
    _cutout(P, "wing_L", _star(c, n, [(-125, .20), (-104, .30), (-90, .38), (-66, .36), (-48, .39), (-30, .31), (-5, .30), (20, .20), (130, .16)], 9, .014), n)
    bite(P, "fan_duct_L", c, n, -112, 8, seed=4, jag=9)
    bend(P, "fan_duct_L", pol(30, RF), V(.2, -1, 0), 26, V(1, .2, .2), .16)
    bite(P, "rotor_L", c, n, -120, -10, seed=6)
    bite(P, "rotor_L", c, n, 52, 88, seed=8, jag=5)
    bend(P, "rotor_L", pol(200, .13), pol(200, 1) - c, -34, y, .09)
    r = random.Random(3)
    # skin torn off along its panel lines: straight-sided sheets still held on one edge, folded down along the rib or the spar there
    for i, (x, y_, dx, dy, w, L_, cu, m_, tp) in enumerate(((.49, -.255, 1, .10, .100, .11, 62, "belly", .15), (.68, -.305, .15, 1, .150, .075, 96, "slateb", .10), (.845, -.225, -1, -.12, .085, .13, 78, "slateb", .25),
                                                           (.925, .02, -1, .05, .150, .10, 104, "belly", .12), (.93, .17, -1, -.1, .080, .15, 70, "belly", .35))):
        _petal(P, "wing_L", su(1, x, max(y_, _lin(WING, x)[0] + .03), -1, .001), V(dx, dy, 0), -n, w, L_, cu, i, m_, taper=tp, jag=.09)
    _petal(P, "wing_L", su(1, .925, .10, 1), V(-1, .1, 0), n, .16, .07, 34, 25, "shell", taper=.2)
    burn(P, ["motor_L", "rotor_L", "fan_duct_L"], c + V(.05, -.10, 0), .55)
    burn(P, ["skin_L", "wing_L", "outer_L"] + [k for k in P if k.startswith(("flap_L", "part_store_L"))], pol(-50, .30), .62)
    cords(P, "wing_L", pol(-78, .40) - n * .02, V(.1, .5, -1), 7, .26, .0060, 3)
    cords(P, "wing_L", pol(-22, .34) - n * .02, V(-.7, .5, -.6), 6, .22, .0060, 11)
    cords(P, "motor_L", c - n * .17 + ref * .05, V(.8, .5, -.5), 5, .20, .0060, 5)
    # stubs of ribs and stringers left standing in the hole
    for i, (a, r0, r1, z) in enumerate(((-96, .47, .315, -.012), (-74, .48, .36, .010), (-52, .45, .30, -.016), (-30, .42, .33, .006))):
        p, q = pol(a, r0) + n * z, pol(a + r.uniform(-5, 5), r1) + n * (z + r.uniform(-.05, .01))
        bm = bmesh.new()
        m = frame(p, q, up=n)
        L_ = (q - p).length
        rows = [[bm.verts.new(m @ V(x_ * .5, y_ * .5 + .02 * t * t, L_ * t)) for x_, y_ in ((-.010, -.024), (.010, -.024), (.010, .024), (-.010, .024))] for t in (0, .35, .7, 1)]
        for u, v in zip(rows, rows[1:]):
            for j in range(4):
                bm.faces.new((u[j], u[(j + 1) % 4], v[(j + 1) % 4], v[j]))
        bm.faces.new(rows[0]); bm.faces.new(rows[-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        me = D.meshes.new("stub")
        bm.to_mesh(me)
        bm.free()
        _raw(P, "wing_L", me, ("anodized",))


def hurt(P):
    """Left fan dead: it drops that wing and can only turn one way."""
    run_in(P)
    P["rotor_L"].animation_data_clear()
    pose(P, "body", (2, 24, 0))
    controls(P, 34, -6, 16, -14)
    _wreck(P)
    pose(P, "outer_L", (3, 11, 0))
    trail(world(P, "motor_L", (0, .02, -.13)), (.10, 1, -.34), 3.1, .060, .52, (.15, 0, .50), 75., 2., rough=2.3)


def move(P, t):
    """Attack run: rolls in, opens the bay, the rack turns and lets bombs go, pulls out."""
    n = V(-.205, 0, .979)
    spin(P, "rotor_L", n, 26, t * 24 * 104)
    spin(P, "rotor_R", V(.205, 0, .979), -26, 75 - t * 24 * 104)
    k = ease(.5, .95, t) - ease(2.5, 2.9, t)
    a, f = 14 * (ease(0, .25, t) - ease(.6, 1.1, t)), 22 * ease(2.1, 2.5, t)                # ailerons roll it level, flaps go down for the pull-out
    controls(P, 8 + f, 8 + f, a - f * .4, -a - f * .4)
    pose(P, "door_L", (0, -100 * k, 0))
    pose(P, "door_R", (0, 100 * k, 0))
    pose(P, "rack", (0, 60 * sum(ease(1.0 + .4 * i, 1.22 + .4 * i, t) for i in range(4)), 0))
    pose(P, "body", (4 + 5 * ease(0, .8, t) - 9 * ease(2.2, 3., t), 34 - 30 * ease(0, 1.0, t) - 28 * ease(2.2, 3.1, t), 0), (0, -9 * t, .06 * math.sin(3 * t)))
    for j, i in enumerate((4, 3, 2, 1)):                # the lowest bomb goes each time the rack has stopped
        ob, a = P[f"bomb_{i}"], t - (1.24 + .4 * j)
        if a > 0:
            if "drop" not in ob:
                C.view_layer.update()
                ob["drop"] = [q for row in ob.matrix_world for q in row]
                ob["v"] = 1
                ob.parent = None
            m = Matrix([ob["drop"][k:k + 4] for k in (0, 4, 8, 12)])
            a += 1 / 48
            ob.matrix_world = Matrix.Translation(V(0, -9 * a + 1.2 * a * a, -1.2 * a - 4.9 * a * a)) @ m @ Matrix.Rotation(RAD(22 * a), 4, "X")


SPEC = dict(floating=True, scale=.8, view=(-.60, -1, -.54), size=3.4, view_hurt=(-.42, -1, -.55), ground=-6, pose=run_in, hurt=hurt, move=move, anim=dict(replay=1, skip=("bomb",), go=lambda t: V(0, -9 * t, 0), view=(-.72, -1, -.34), extent=30))
