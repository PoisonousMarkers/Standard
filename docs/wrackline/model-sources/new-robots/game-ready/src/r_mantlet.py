"""MANTLET: a tracked assault shield, pike-nosed, with a twin gun behind it. Break the plates, or go round."""
from rk import *
import rk

TX, TW = .665, .28                              # track centre and width
LOOP = [(-.80, .335, .140), (-.48, .164, .115), (.54, .164, .115), (.80, .330, .165), (.08, .500, .055), (-.42, .488, .055)]   # wheels (y, z, r) round the belt, front to back to top
BELT = .016                                     # middle of the belt plates outside the wheel rims; the pads end 38 mm out, 6 mm under z = 0
GZ = 1.035                                      # gun axis


def _belt(circles, over=.0):
    """Outside path round wheels listed counter-clockwise seen from +X... returns closed (y, z) points."""
    pts = []
    n = len(circles)
    tang = []
    for i in range(n):
        (y0, z0, r0), (y1, z1, r1) = circles[i], circles[(i + 1) % n]
        dy, dz = y1 - y0, z1 - z0
        L = math.hypot(dy, dz)
        a = math.atan2(dz, dy)
        b = math.acos((r0 - r1) / L)
        t = a - b
        tang.append(((y0 + r0 * math.cos(t), z0 + r0 * math.sin(t)), (y1 + r1 * math.cos(t), z1 + r1 * math.sin(t)), t))
    for i in range(n):
        p, q, t = tang[i]
        pts += [p, q]
        t2 = tang[(i + 1) % n][2]
        while t2 < t:
            t2 += 2 * math.pi
        y, z, r = circles[(i + 1) % n]
        k = max(1, int((t2 - t) / .16))
        pts += [(y + r * math.cos(t + (t2 - t) * j / k), z + r * math.sin(t + (t2 - t) * j / k)) for j in range(1, k)]
    return pts


def _links():
    """Frames of the belt plates round the running gear, seen from +X: [(end, other end, outwards, what it runs on, distance along the belt)].
    What it runs on: ("line", i) between wheel i and the next, or ("arc", i) round wheel i."""
    path = _belt([(y, z, r + BELT) for y, z, r in LOOP])
    P = [V(0, *p) for p in path]
    seg = [(P[(i + 1) % len(P)] - P[i]).length for i in range(len(P))]
    total = sum(seg)
    n = round(total / .062)
    pitch = total / n

    def at(d):
        d %= total
        for i, L in enumerate(seg):
            if d <= L:
                return P[i].lerp(P[(i + 1) % len(P)], d / L)
            d -= L
        return P[0]
    out = []
    for i in range(n):
        a, b = at(i * pitch + .003), at((i + 1) * pitch - .003)
        m = (a + b) / 2
        u = X.cross((b - a).normalized())
        u = u if (m - V(0, 0, .28)).dot(u) > 0 else -u
        q = min(range(len(LOOP)), key=lambda j: abs((m - V(0, *LOOP[j][:2])).length - LOOP[j][2] - BELT))
        y, z, r = LOOP[q]
        on = ("arc", q) if abs((m - V(0, y, z)).length - r - BELT) < .004 else None
        if not on:                                                             # nearest straight run
            def off(j):
                (y0, z0, r0), (y1, z1, r1) = LOOP[j], LOOP[(j + 1) % len(LOOP)]
                c, e = V(0, y0, z0) + u * (r0 + BELT), V(0, y1, z1) + u * (r1 + BELT)
                t = max(0, min(1, (m - c).dot(e - c) / (e - c).length_squared))
                return (m - c.lerp(e, t)).length
            on = ("line", min(range(len(LOOP)), key=off))
        out.append((a, b, u, on, (i + .5) * pitch))
    return out, pitch


def _link(c, a, b, out, i):
    d = (b - a).normalized()
    beam(c + a, c + b, (TW, .022), (TW, .022), "gunmetal", up=out, bevel=.003)
    rod(c + a - X * TW * .515, c + a + X * TW * .515, .0085, "steel", seg=12)      # link pin, its head shows at the edge
    m = (a + b) / 2 + out * .023
    for o in (-1, 1):                                                      # chevron pads
        p0, p1 = c + m + X * o * .010 - d * .012, c + m + X * o * TW * .46 + d * .012
        beam(p0, p1, (.034, .030), (.034, .026), "tread", up=out, bevel=.003)
    if i % 2 == 0:
        beam(c + a.lerp(b, .2) - out * .022, c + a.lerp(b, .8) - out * .022, (.026, .030), (.026, .030), "steel", up=out, bevel=.003)


def _track(s):
    """Belt, wheels, side plate and guard. The game's version (rk.TURNING) has them in parts of their own, and one belt plate only."""
    k = "L" if s > 0 else "R"
    turning = getattr(rk, "TURNING", False)
    home = "part_track_" + k
    part(home, (s * TX, 0, .28), "body")

    def own(name, c):
        part(name + k, c, home) if turning else None
    links, _ = _links()
    own("belt_", (s * TX, 0, .28))
    for i, (a, b, out, _, _) in enumerate(links[:1] if turning else links):
        _link(V(s * TX, 0, 0), a, b, out, 1 if turning else i)
    for j, (y, z, r) in enumerate(LOOP[:4]):
        w = TW * .80
        c = V(s * TX, y, z)
        own(f"wheel_{j}_", c)
        for o in (-1, 1):
            lathe([(r * .55, -w * .16), (r * .97, -w * .16), (r, -w * .12), (r, w * .12), (r * .97, w * .16), (r * .55, w * .16), (r * .50, 0), (r * .55, -w * .16)], c + X * o * w * .30, X, "tread" if j in (1, 2) else "graphite", seg=56, angle=30)
        hub(c, X * s, r * .58, w * 1.06, fins=0)
    for j, y in enumerate((-.23, .03, .29)):
        c = V(s * TX, y, .144)
        own(f"wheel_{j + 4}_", c)
        for o in (-1, 1):
            disc(c + X * o * TW * .24, X, .095, TW * .26, "tread", seg=48, bevel=.006)
            disc(c + X * o * TW * .24, X, .058, TW * .29, "graphite", seg=40, bevel=.003)
        hub(c, X * s, .040, TW * .92, fins=0)
    for j, (y, z, r) in enumerate(LOOP[4:]):
        own(f"wheel_{j + 7}_", V(s * TX, y, z))
        disc(V(s * TX, y, z), X, r, TW * .5, "graphite", seg=40, bevel=.004)
    own("skirt_", V(s * (TX + TW * .5), 0, .38))
    # side plate over the running gear
    sx = s * (TX + TW * .5 - .006)
    prof = [(-.70, .350), (-.50, .255), (.40, .255), (.66, .345), (.60, .455), (.10, .520), (-.38, .505), (-.62, .430)]
    hull([[V(sx, y, z) for y, z in prof], [V(sx + s * .018, y, z) for y, z in prof], [V(sx + s * .034, .0 + y * .94, .38 + (z - .38) * .84) for y, z in prof]], "shell", .004, [slab("y", -.17, .005), slab("y", .24, .005)], core="graphite", inset=.006)
    screws([(sx + s * .033, y, z) for y, z in ((-.55, .365), (-.40, .300), (-.24, .300), (-.24, .460), (-.42, .455), (-.10, .300), (.17, .300), (.17, .470), (-.10, .475), (.31, .300), (.52, .370), (.33, .450))], X * s, .0075)
    ticks((sx + s * .0345, .035, .385), X * s, Z, 4, .014, .060, .014, slant=.4 * s, big=(0,))
    part(home)
    beam((s * (TX - TW * .55), -.42, .36), (s * (TX - TW * .55), .50, .36), (.036, .120), (.036, .120), "graphite", bevel=.006)
    # mudguard
    # folded guard: flat deck, chamfered shoulder, a lip that comes down over the edge of the belt, a beak in front
    sec = ((-.54, 0), (.40, 0), (.62, -.045), (.62, -.085), (.655, -.085), (.655, -.036), (.42, .015), (-.54, .015))
    hull([[V(s * (TX + o * TW), y, z + q * k) for o, q in sec] for y, z, k in ((-1.010, .470, .30), (-.900, .545, .7), (-.640, .604, 1), (-.420, .630, 1), (.160, .640, 1), (.700, .606, 1), (.930, .528, .7), (1.040, .430, .30))], "shell2", .003, [slab("y", -.42, .005), slab("y", .16, .005), slab("y", .70, .005)])
    for y, z in ((-.30, .638), (.44, .625)):                                   # stays that hold the guard to the hull
        beam((s * .40, y, z - .085), (s * (TX - TW * .40), y, z - .016), (.050, .030), (.050, .018), "graphite", bevel=.004)


def _hull():
    part("body", (0, 0, .30))
    half = [(0, .225), (.30, .225), (.43, .300), (.46, .430), (.36, .598), (0, .608)]

    def ring(y, sx, sz):
        return outline(half, y, sx, sz, .36)
    hull([ring(-.60, .66, .62), ring(-.44, 1, 1), ring(.48, 1, 1), ring(.72, .84, .78)], "shell", .006, [slab("y", -.18, .005), slab("y", .22, .005), slab("z", .432, .016)], core="graphite", inset=.009)
    for s in (-1, 1):
        for y in (-.32, .34):
            beam((s * .40, y, .37), (s * .52, y, .36), (.12, .10), (.12, .10), "graphite", bevel=.006)
    louvres((0, .725, .390), Y, Z, .42, .10, 5, depth=.03)
    for s in (-1, 1):
        box((.060, .050, .032), (s * .24, .722, .285), "alu", bevel=.005)
        torus((s * .24, .760, .285), X, .022, .007, "steel", seg=28)
        led((s * .30, .722, .400), Y, "led_red", .007)
    # stub mast that carries shield, gun and core
    prism([(-.42, .595), (.36, .595), (.32, .660), (.20, .780), (-.28, .780), (-.46, .690)], .340, "graphite", bevel=.007)
    for s in (-1, 1):
        prism([(-.38, .615), (.29, .615), (.17, .750), (-.27, .750), (-.40, .685)], .014, "slate", at=s * .176, bevel=.003)
        screws([(s * .184, y, z) for y, z in ((-.35, .635), (-.08, .635), (.24, .635), (.13, .735), (-.24, .735))], X * s, .0075)
        # exhausts lie on the engine deck and blow out over the tail
        lathe([(.036, 0), (.036, .20), (.043, .21), (.043, .240), (.031, .240), (.031, .05), (0, .05)], (s * .300, .440, .628), V(s * .10, 1, .16), "heat", seg=36, angle=28)
        beam((s * .305, .50, .590), (s * .305, .50, .640), (.090, .040), (.090, .040), "graphite", up=Y, bevel=.004)
    # bow locker: fills the space behind the prow and carries the arms
    hull([[V(x * w, y, z) for x, z in ((-1, z0), (1, z0), (1, z1 - .035), (.72, z1), (-.72, z1), (-1, z1 - .035))] for y, w, z0, z1 in ((-.840, .105, .520, .665), (-.760, .150, .460, .740), (-.400, .150, .460, .740))], "slate", .005, [slab("y", -.60, .005)], core="graphite", inset=.007)
    hull([[V(x, y, z) for y, z in ((-.70, .742), (-.70, .752), (-.46, .752), (-.46, .742))] for x in (-.09, .09)], "graphite", .003)


def _arms():
    """Two arms with a cross pin carry the shield; two rams behind its head rake it."""
    for s in (-1, 1):
        part("body")
        limb((s * .185, -.28, .690), (s * .240, -.700, PZ), [(0, .034, .062, .4), (.5, .032, .052, .4), (1, .030, .046, .5)], "graphite", bevel=.004)
        disc((s * .240, PY, PZ), X, .054, .060, "graphite", seg=48)
        disc((s * .240, PY, PZ), X, .026, .150, "steel", seg=36)
        rod((s * .10, PY, .70), (s * .225, PY, PZ - .02), .024, "graphite", seg=24)
        ring_of(screw, (s * .272, PY, PZ), X * s, .040, 6, r=.0055)
        beam((s * .19, -.30, .640), (s * .285, -.30, .650), (.080, .070), (.060, .060), "graphite", bevel=.005)
        ram("ram_" + ("L" if s > 0 else "R"), (s * .285, -.30, .662), "body", RAM(s), "shield", .027, .66)


def _gun():
    """Twin gun in a cradle: armoured breech on trunnions, jacketed barrels, two magazines with belt chutes. Yaws as one, the gun alone nods and recoils."""
    part("gun_yaw", (0, -.05, .79), "body")
    b = GZ - .243
    disc((0, -.05, b), Z, .165, .030, "graphite", seg=72)
    ring_of(screw, (0, -.05, b + .015), Z, .150, 16, r=.0065)
    for s in (-1, 1):
        prism([(-.20, b + .012), (.09, b + .012), (.04, GZ + .005), (-.02, GZ + .070), (-.12, GZ + .070), (-.17, GZ + .005)], .030, "shell2", at=s * .118, bevel=.005)
        disc((s * .140, -.07, GZ), X, .046, .020, "graphite")
        ring_of(screw, (s * .150, -.07, GZ), X * s, .032, 6, r=.005)
        # cradle: side rails running forward under the jacket
        prism([(-.17, GZ - .175), (-.80, GZ - .118), (-.83, GZ - .095), (-.83, GZ - .010), (-.76, GZ - .010), (-.72, GZ - .060), (-.40, GZ - .060), (-.30, GZ - .030), (-.17, GZ - .030)], .016, "shell2", at=s * .112, bevel=.003)
        for y in (-.26, -.40, -.54, -.68):
            screw((s * .120, y, GZ - .085 - (.030 if y > -.3 else 0)), X * s, .0075)
        disc((s * .112, -.795, GZ - .042), X, .017, .030, "steel", seg=24)
        # magazine on a bracket off the ring, clear of rams and arms
        beam((s * .130, -.09, b - .004), (s * .235, -.09, b - .004), (.150, .022), (.120, .022), "graphite", bevel=.003)
        q = [(.012, .0), (.170, .0), (.205, .050), (.205, .190), (.170, .245), (.040, .245), (.012, .215)]
        m0 = .725
        hull([[V(s * (.205 + x * k + (1 - k) * .10), y, m0 + .12 + (z - .12) * k) for x, z in q] for y, k in ((-.235, .86), (-.205, 1), (.045, 1), (.075, .86))], "shell", .005, [slab("y", -.08, .005)], core="graphite", inset=.007)
        beam((s * .412, -.155, m0 + .12), (s * .412, .000, m0 + .12), (.010, .120), (.010, .120), "slate", bevel=.002)
        for y in (-.125, -.030):                                                # lid clasps
            beam((s * .392, y, m0 + .200), (s * .368, y, m0 + .250), (.026, .012), (.026, .012), "steel", up=X * s, bevel=.002)
        louvres((s * .305, .078, m0 + .13), Y, Z, .09, .09, 4, depth=.012)
        # belt chute: overlapping links from the lid of the magazine over into the feed throat
        P = [V(s * .315, -.060, m0 + .235), V(s * .318, -.015, GZ + .040), V(s * .262, .055, GZ + .098), V(s * .188, .110, GZ + .070), V(s * .140, .130, GZ + .018)]
        N = 13
        pt = []
        for i in range(N + 1):                                                  # Bezier of degree four
            t = i / N
            pt.append(sum((p * w * t ** k * (1 - t) ** (4 - k) for k, (p, w) in enumerate(zip(P, (1, 4, 6, 4, 1)))), Vector()))
        for i in range(N):
            d = (pt[i + 1] - pt[i]).normalized()
            beam(pt[i] - d * .003, pt[i + 1] - d * .004, (.100, .036), (.100, .036), "gunmetal", up=d.cross(Y).normalized() if abs(d.y) < .9 else Z, bevel=.003)
            beam(pt[i] + d * .003, pt[i] + d * .011, (.110, .046), (.110, .046), "steel", up=d.cross(Y).normalized() if abs(d.y) < .9 else Z, bevel=.002)
        beam((s * .100, .130, GZ + .005), (s * .150, .130, GZ + .022), (.120, .078), (.116, .066), "graphite", bevel=.004)
        beam((s * .118, .060, GZ - .060), (s * .118, .150, GZ - .030), (.022, .060), (.022, .040), "graphite", bevel=.003)
    beam((0, -.16, GZ - .165), (0, -.80, GZ - .112), (.216, .016), (.216, .012), "graphite", bevel=.003)      # floor of the cradle
    # laying drive and recoil accumulators slung under the floor: they close the gap down to the bow locker
    hull([[V(x * w, y, z) for x, z in ((-1, z0 + .025), (-.75, z0), (.75, z0), (1, z0 + .025), (1, z1), (-1, z1))] for y, w, z0, z1 in ((-.250, .092, .796, .872), (-.290, .108, .788, .880), (-.600, .108, .784, .904), (-.680, .084, .806, .908))], "shell2", .004, [slab("y", -.38, .005)], core="graphite", inset=.006)
    for s in (-1, 1):
        lathe([(.0, 0), (.020, .006), (.026, .024), (.026, .300), (.020, .318), (.010, .324), (.010, .345), (0, .345)], (s * .128, -.270, .838), -Y, "gunmetal", seg=32, angle=28)
        for y in (-.340, -.520):
            beam((s * .100, y - .010, .838), (s * .100, y + .010, .838), (.112, .064), (.112, .064), "steel", bevel=.004)
        louvres((s * .1085, -.470, .816), X * s, Z, .120, .022, 2, depth=.010)
        loom([V(s * .128, -.606, .838), V(s * .128, -.650, .836), V(s * .110, -.700, .868), V(s * .098, -.690, .905)], n=2, r=.007, spread=.006, seed=31 + s)
    part("part_gun", (0, -.07, GZ), "gun_yaw")
    g = V(0, -.07, GZ)
    # breech: stepped housing, sliding block, back plate
    limb(g + Y * .27, g - Y * .27, [(0, .066, .056, .4), (.10, .086, .072, .4), (.55, .086, .072, .4), (.62, .094, .072, .4), (.92, .094, .072, .4), (1, .088, .060, .4)], "shell", gaps=(.22, .60), bevel=.005)
    disc(g + Y * .276, Y, .040, .020, "graphite", seg=40)
    for s in (-1, 1):
        beam(g + V(s * .046, .272, -.030), g + V(s * .046, .272, .030), (.012, .026), (.012, .026), "steel", up=Y, bevel=.002)
        barrel(g + V(s * .042, -.25, .0), -Y, 1.13, .0345, bore=.0235, brake=True)
        rod(g + V(s * .074, -.26, -.036), g + V(s * .074, -.735, -.036), .012, "chrome", seg=20)            # recoil rods, end in the collar
    # barrel jacket with cooling windows, held by a collar at each end
    win = [kit.beam(g + V(-.2, y, 0), g + V(.2, y, 0), (.066, .030), (.066, .030), "graphite", up=Z, bevel=0) for y in (-.375, -.470, -.565, -.660)]
    win += [kit.beam(g + V(0, y, -.2), g + V(0, y, .2), (.026, .066), (.026, .066), "graphite", up=Y, bevel=0) for y in (-.375, -.470, -.565, -.660)]
    limb(g - Y * .27, g - Y * .745, [(0, .088, .050, .45), (1, .083, .046, .45)], "slate", bevel=.003, cuts=win, core="gunmetal", inset=.006)
    for y in (-.300, -.745):
        beam(g + Y * (y + .016), g + Y * (y - .016), (.188, .108), (.188, .108), "graphite", bevel=.006)
    louvres(g + V(0, -.02, .0690), Z, Y, .10, .11, 5, depth=.012)
    optic(g + V(-.045, -.262, .100), -Y, .024, depth=.09)
    beam(g + V(-.045, -.20, .070), g + V(-.045, -.10, .070), (.040, .040), (.040, .040), "graphite", bevel=.004)


CX, CA = .070, 54                               # half width of the middle column, how far the outer ones fold back


def _column(c, n):
    """Two flat amber cells one above the other in a bolted cage."""
    x = Z.cross(n)
    beam(c - n * .056, c - n * .034, (.128, .272), (.128, .272), "graphite", up=Z, bevel=.003)
    for j in (-1, 1):
        q = c + Z * j * .066
        hull([[q + x * a * k + Z * b * k - n * h for a, b in ((-.046, -.044), (-.030, -.058), (.030, -.058), (.046, -.044), (.046, .044), (.030, .058), (-.030, .058), (-.046, .044))] for k, h in ((1, .040), (1, .010), (.80, .0))], "amber_cell", .0015)
    for j, w in ((-1, .026), (0, .012), (1, .026)):
        beam(c + Z * j * .144 - n * .056, c + Z * j * .144 + n * (.018 if j else .010), (.134, w), (.130, w - .003), "graphite", up=Z, bevel=.003)
    screws([c + x * i * .048 + Z * j * .144 + n * .018 for i in (-1, 1) for j in (-1, 1)], n, .0065)


def _core():
    """Power core at the tail: a wedge of six cells, so that it can also be hit past the shield from the flanks."""
    part("weak_core", (0, .30, .79), "body")
    zc, y0 = .775, .440
    plan = [(CX - .012, y0 - .055), (.148, .272), (.148, .180), (-.148, .180), (-.148, .272), (-CX + .012, y0 - .055)]
    hull([[V(x, y, z) for x, y in plan] for z in (.610, .920)], "graphite", .005)
    _column(V(0, y0, zc), Y)
    for s in (-1, 1):
        a = RAD(CA)
        u, n = V(s * math.cos(a), -math.sin(a), 0), V(s * math.sin(a), math.cos(a), 0)
        _column(V(s * CX, y0, zc) + u * .078, n)
        e = V(s * CX, y0, zc) + V(s * math.sin(a / 2), math.cos(a / 2), 0) * .002
        beam(e - Z * .162, e + Z * .162, (.024, .046), (.024, .046), "graphite", up=V(s * math.sin(a / 2), math.cos(a / 2), 0), bevel=.004)
        e = V(s * CX, y0, zc) + u * .150 - n * .012
        beam(e - Z * .162, e + Z * .162, (.024, .050), (.024, .050), "graphite", up=n, bevel=.004)
        loom([V(s * .120, .250, .680), V(s * .175, .265, .660), V(s * .205, .23, .630), V(s * .215, .16, .606)], n=4, r=.008, spread=.008, seed=5 + s)
    # armoured eyelid over the cells and the step they stand on
    lid = [(CX + .010, y0 + .046), (.196, .318), (.196, .190), (-.196, .190), (-.196, .318), (-CX - .010, y0 + .046)]
    hull([[V(x * k, .19 + (y - .19) * k, z) for x, y in lid] for z, k in ((.924, 1), (.932, 1), (.942, .90))], "shell", .003)
    hull([[V(x * k, .19 + (y - .19) * k, z) for x, y in lid] for z, k in ((.590, 1), (.610, 1), (.622, .92))], "slate", .003)


# ------------------------------------------------------------------------------------------------ helpers
def ram(name, A, pa, B, pb, r=.016, split=.70):
    """Barrel pinned at A on part pa, rod pinned at B on part pb. aim() turns both so that they stay in line."""
    A, B = Vector(A), Vector(B)
    d = (B - A).normalized()
    L = (B - A).length
    part(name + "_a", A, pa)
    lathe([(r * .7, r * .6), (r * 1.15, r * .8), (r * 1.15, r * 1.8), (r, r * 2), (r, L * split - r), (r * 1.2, L * split - r * .8), (r * 1.2, L * split), (r * .6, L * split)], A, d, "graphite", seg=36, angle=28)
    disc(A, X, r * .95, r * 1.7, "steel", seg=32)
    part(name + "_b", B, pb)
    rod(B - d * L * split * .92, B, r * .52, "chrome", seg=28)
    disc(B, X, r * .95, r * 1.5, "steel", seg=32)


def aim(P, name):
    a, b = P[name + "_a"], P[name + "_b"]
    C.view_layer.update()
    pa, pb = a.matrix_world.translation, b.matrix_world.translation
    d0 = (PIV[name + "_b"] - PIV[name + "_a"]).normalized()
    for o in (a, b):
        o.rotation_mode = "QUATERNION"
        o.rotation_quaternion = d0.rotation_difference(o.parent.matrix_world.to_3x3().inverted() @ (pb - pa).normalized())


def inset(poly, ks):
    """Convex (x, z) outline with every edge moved inward by its own amount. Edge i runs from point i to i + 1."""
    n = len(poly)
    ks = [ks] * n if isinstance(ks, (int, float)) else ks
    area = sum(poly[i][0] * poly[(i + 1) % n][1] - poly[(i + 1) % n][0] * poly[i][1] for i in range(n))
    sg = 1 if area > 0 else -1
    ln = []
    for i in range(n):
        (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % n]
        L = math.hypot(x1 - x0, y1 - y0)
        nx, ny = -(y1 - y0) / L * sg, (x1 - x0) / L * sg
        ln.append((nx, ny, nx * x0 + ny * y0 + ks[i]))
    out = []
    for i in range(n):
        (a, b, c), (d, e, f) = ln[i - 1], ln[i]
        k = a * e - b * d
        out.append(((c * e - b * f) / k, (a * f - c * d) / k))
    return out


def snap(P, name, at, d, seed=1, jag=.05, n=7, off=True, fill="nose", slant=1.1):
    """Breaks a thick plate like stoneware: both halves get a solid ragged face. Returns the name of the piece past the break."""
    ob = P[name]
    if fill not in D.materials or not D.materials[fill].get("built"):
        m = kit.mat(fill)
        build_material(m, STATE["scale"])
        m["built"] = 1
    r = random.Random(seed)
    c, d = Vector(at) - PIV[name], Vector(d).normalized()
    y = Vector(ob["face"]).normalized()                                         # through the thickness
    x = d.cross(y).normalized()
    ob.data.materials.append(D.materials[fill])
    slot = len(ob.data.materials) - 1
    W = 1.0
    xs = [(-.5 + (i + 1 + r.uniform(-.32, .32)) / n) * .76 for i in range(n - 1)]
    xs = [-W] + xs + [W]
    keep, gone_ = [], []
    lay_ = [(-9, .022 + r.uniform(-.004, .004)), (None, 9)]
    lay_[1] = (lay_[0][1], 9)
    for a, b in zip(xs, xs[1:]):
        dep = r.uniform(-jag, jag)
        tilt = r.uniform(-slant, slant)
        for k, (h0, h1) in enumerate(lay_):                                     # the front layer spalls further than the back one
            p = c + d * (dep + (.0 if k == 0 else -r.uniform(.004, jag * .7)))
            no = (d + x * tilt + y * r.uniform(-.5, .1)).normalized()
            mid = (max(a, -.4) + min(b, .4)) / 2
            box_ = [(c + x * a, -x), (c + x * b, x), (c + y * h0, -y), (c + y * h1, y)]
            keep.append(_solid(ob, box_ + [(p + x * mid, no)], slot))
            if off:
                gone_.append(_solid(ob, box_ + [(p + x * mid, -no)], slot))
    if off:
        o2 = ob.copy()
        o2.data = ob.data.copy()
        C.scene.collection.objects.link(o2)
        rk._swap(o2, gone_)
        P[name + "_off"], PIV[name + "_off"] = o2, PIV[name]
    rk._swap(ob, keep)
    return name + "_off"


def _solid(ob, planes, slot):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for co, no in planes:
        g = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=co, plane_no=no, clear_outer=True)
        e = [q for q in g["geom_cut"] if isinstance(q, bmesh.types.BMEdge) and q.is_valid]
        if e:
            for f in bmesh.ops.edgenet_fill(bm, edges=e, mat_nr=slot, use_smooth=False)["faces"]:
                f.material_index = slot
                f.smooth = False
    return bm


def lie(P, name, at, yaw, tip=(0, 0), sink=.03):
    """A plate lies on its back on the ground: its outer face up, turned by yaw, tipped a few degrees."""
    ob = P[name]
    if "face" not in ob:
        ob["face"] = P[name.replace("_off", "")]["face"]
    q = Vector(ob["face"]).normalized().rotation_difference(Z)
    e = (Euler((RAD(tip[0]), RAD(tip[1]), RAD(yaw))).to_quaternion() @ q).to_euler()
    lay(P, name, at, [math.degrees(a) for a in e], sink=sink)
    c = sum((ob.matrix_world @ v.co for v in ob.data.vertices), Vector()) / len(ob.data.vertices)      # at = middle of the piece, not its old pivot
    ob.location.x += at[0] - c.x
    ob.location.y += at[1] - c.y


def swing(P, name, at, axis, deg, slip=(0, 0, 0)):
    """Turns a plate round one bolt (rest pose point `at`)."""
    ob = P[name]
    R_ = Matrix.Rotation(RAD(deg), 3, Vector(axis).normalized())
    q = Vector(at) - PIV[name]
    ob.rotation_mode = "QUATERNION"
    ob.rotation_quaternion = R_.to_quaternion()
    ob.location = Vector(ob["rest"]) + q - R_ @ q + Vector(slip)


# ------------------------------------------------------------------------------------------------ the shield
SW = math.tan(RAD(33))                          # sweep of each half
PY, PZ = -.700, .770                            # cross pin the shield turns on
SEAM = [(.13, -.860), (.66, -1.215), (1.104, -1.095), (1.54, -.670)]     # the nose seen from the side: (z, y) of the middle line
SX, SZ0, SZ1 = .185, 1.035, 1.225               # gun port: half width, sill, lintel (drawing heights)


def XM(x):
    """Plates are drawn on a taller, narrower shield; these two squash it wide and low."""
    return x if x <= .25 else .25 + (x - .25) * 1.2


def ZM(z):
    return z if z <= .66 else .66 + (z - .66) * .8


def F(row, s, x, z, h=0.):
    """Point on the armour plane of a row (0 lower, 1 middle, 2 upper), h in front of it."""
    (z0, y0), (z1, y1) = SEAM[row], SEAM[row + 1]
    x, z = XM(x), ZM(z)
    return V(s * x, y0 + (z - z0) * (y1 - y0) / (z1 - z0) + x * SW, z) + FN(row, s) * h


def FN(row, s):
    (z0, y0), (z1, y1) = SEAM[row], SEAM[row + 1]
    return V(s * SW, -1, (y1 - y0) / (z1 - z0)).normalized()


def RAM(s):
    return F(2, s, .285, 1.43, -.115)


def armour(name, row, s, poly, t, ks, base=.010, material="tile", cuts=(), rim=.42, sub=None):
    """Thick cast plate on a row's plane: straight rim, broad chamfers of different width, flat face. sub: (outline, height) of a raised field."""
    at = lambda q, h: [F(row, s, x, z, base + h) for x, z in q]  # noqa: E731
    rings = [at(inset(poly, .006), 0), at(poly, .010), at(poly, t * rim), at(inset(poly, ks), t)]
    if sub:
        k2, h2 = sub
        q = inset(poly, k2)
        rings += [at(q, t), at(inset(q, .014), t + h2)]
    return hull(rings, material, .0035, list(cuts))


def bolts_(row, s, pts, h, r=.0125):
    n = FN(row, s)
    for x, z in pts:
        q = F(row, s, x, z, h)
        lathe([(r * 2.0, -.004), (r * 2.0, .002), (r * 1.55, .006), (0, .006)], q, n, "graphite", seg=28, angle=25)
        lathe([(r * 1.02, .004), (r * 1.02, .013), (r * .86, .016), (0, .016)], q, n, "steel", seg=6, angle=20)


BOLTS = {1: [(.115, .235), (.365, .335), (.365, .590), (.115, .590)], 2: [(.105, .735), (.585, .775), (.585, 1.120), (.250, 1.160)], 3: [(.115, 1.300), (.520, 1.300), (.520, 1.425), (.330, 1.650), (.115, 1.650)]}


def _plates(s):
    k = "L" if s > 0 else "R"
    p1 = [(.014, .135), (.300, .135), (.430, .300), (.430, .640), (.014, .640)]
    p2 = [(.014, .668), (.600, .668), (.643, .740), (.643, 1.130), (.600, 1.205), (.014, 1.205)]
    p3 = [(.014, 1.232), (.590, 1.232), (.590, 1.440), (.395, 1.735), (.014, 1.735)]
    # lower plate: the undercut chin, ribbed toe that cuts through banks
    part(f"plate_{k}_1", F(0, s, .21, .42), "shield")
    armour("", 0, s, p1, .070, [.050, .040, .030, .028, .012], cuts=pocks(F(0, s, .23, .46, .080), FN(0, s), .25, .25, 4, 20 + s, (.012, .024)))
    for i in range(3):
        x = .125 + i * .098
        hull([[F(0, s, x + a, z, h) for a, z, h in ((-.020, z0, .02), (.020, z0, .02), (.020, z0, h1), (.008, z0, h1 + .012), (-.008, z0, h1 + .012), (-.020, z0, h1))] for z0, h1 in ((.150 + (.045 if i == 2 else 0), .060), (.215 + (.03 if i == 2 else 0), .128), (.390 - i * .035, .112), (.460 - i * .035, .075))], "slate", .003)
    bolts_(0, s, BOLTS[1][1:], .080)
    # middle plate: the thickest, with a spaced slate plate standing off it
    part(f"plate_{k}_2", F(1, s, .33, .94), "shield")
    port = kit.box((SX * 2, 1.2, .252), (0, -1.0, ZM(SZ0) + .126), "tile", bevel=0)
    armour("", 1, s, p2, .092, [.026, .050, .060, .050, .020, .010], cuts=[port] + pocks(F(1, s, .38, .92, .102), FN(1, s), .4, .35, 5, 31 + s, (.012, .026)))
    q = [(.225, .715), (.520, .715), (.600, .800), (.600, .985), (.560, 1.030), (.300, 1.030), (.225, .960)]
    n = FN(1, s)
    hull([[F(1, s, x, z, h) for x, z in inset(q, i)] for i, h in ((.004, .146), (0, .150), (0, .160), (.016, .172))], "slate", .003,
         [kit.beam(F(1, s, .20, .905, .16), F(1, s, .70, .935, .16), (.015, .09), (.015, .09), "slate", up=n, bevel=0)] + pocks(F(1, s, .42, .87, .172), n, .25, .2, 3, 41 + s, (.010, .020), "slate"))
    for x, z in ((.265, .755), (.500, .755), (.560, .950), (.300, .990)):
        rod(F(1, s, x, z, .09), F(1, s, x, z, .150), .015, "steel", seg=20)
    bolts_(1, s, ((.265, .755), (.500, .755), (.560, .950), (.300, .990)), .172, .0095)
    bolts_(1, s, [BOLTS[2][0], BOLTS[2][3], (.625, 1.095), (.120, .985)][:3], .102)
    # upper plate: raked far back, stepped field, a brow over the port
    part(f"plate_{k}_3", F(2, s, .30, 1.47), "shield")
    n = FN(2, s)
    armour("", 2, s, p3, .058, [.022, .036, .048, .034, .010], cuts=pocks(F(2, s, .34, 1.50, .068), n, .35, .25, 4, 51 + s, (.012, .024)) + [kit.beam(F(2, s, .10 + i * .034, 1.395, .07), F(2, s, .13 + i * .034, 1.475, .07), (.013, .05), (.013, .05), "tile", up=n, bevel=0) for i in range(5)])
    bolts_(2, s, [BOLTS[3][1], BOLTS[3][3], BOLTS[3][4]], .068)
    hull([[F(2, s, x, 1.228, .030), F(2, s, x, 1.232, .060 + d), F(2, s, x, 1.262, .075 + d), F(2, s, x, 1.320, .0745), F(2, s, x, 1.320, .030)] for x, d in ((.006, .105), (.205, .085), (.247, .0605), (.289, .036), (.330, .012))], "slate", .003)


def _frame(s):
    """Welded box-section frame behind the plates. Nothing crosses the port."""
    part("shield")

    def bar(row, a, b, w=.058, d=.082, h=-.046, m="graphite"):
        beam(F(row, s, *a, h), F(row, s, *b, h), (w, d), (w, d), m, up=FN(row, s), bevel=.005)

    def gusset(row, c, ex, ez, r=.115):
        q = [(c[0], c[1]), (c[0] + ex * r, c[1]), (c[0], c[1] + ez * r)]
        hull([[F(row, s, x, z, h) for x, z in q] for h in (-.030, -.018)], "graphite", .002)
        for x, z in ((c[0] + ex * r * .62, c[1] + ez * r * .14), (c[0] + ex * r * .14, c[1] + ez * r * .62)):
            screw(F(row, s, x, z, -.017), FN(row, s), .0080)
    # chin
    bar(0, (.045, .165), (.045, .64), .062)
    bar(0, (.385, .30), (.385, .65))
    bar(0, (.02, .175), (.300, .175))
    bar(0, (.290, .170), (.390, .310))
    bar(0, (.070, .200), (.365, .610), .046, .060, -.052)
    # knuckle: the heavy rail both lower rows are bolted to
    bar(1, (.02, .690), (.640, .690), .074, .105, -.056)
    bar(1, (.625, .690), (.625, 1.200), .062, .095, -.052)
    bar(1, (.240, .690), (.240, 1.210), .066, .095, -.052)
    bar(1, (.045, .690), (.045, 1.000), .062)
    bar(1, (.02, 1.000), (.240, 1.000), .058, .090, -.050)                       # the outer bay stays open: the gun can be serviced through it
    bar(2, (.02, 1.288), (.600, 1.288), .050, .060, -.034)
    # head
    bar(2, (.565, 1.262), (.565, 1.425))
    bar(2, (.567, 1.410), (.375, 1.705))
    bar(2, (.390, 1.700), (.02, 1.700))
    bar(2, (.045, 1.300), (.045, 1.700), .062)
    bar(2, (.285, 1.262), (.285, 1.700), .062, .095, -.052)
    bar(2, (.30, 1.450), (.56, 1.450), .046, .060, -.052)
    gusset(1, (.270, .724), 1, 1)
    gusset(1, (.594, .724), -1, 1)
    gusset(1, (.594, 1.150), -1, -1, .09)
    gusset(2, (.318, 1.296), 1, 1)
    gusset(2, (.254, 1.296), -1, 1)
    gusset(0, (.355, .610), -1, -1, .10)
    # bolt bosses: what the plates sat on
    for r, pts in ((0, BOLTS[1]), (1, [(.115, .700), (.625, 1.095), (.250, 1.160), (.120, .985)]), (2, [(.52, 1.300), (.330, 1.650), (.115, 1.650)])):
        for x, z in pts:
            disc(F(r, s, x, z, -.004), FN(r, s), .024, .022, "gunmetal", seg=28)
            if (x, z) in BOLTS[r + 1]:                                          # torn-out bolt with a collar of plate still on it: inside the plate until that goes
                rr = random.Random(int(x * 900 + z * 70))
                e = [(RAD(60 * i + rr.uniform(-18, 18)), rr.uniform(.024, .044)) for i in range(6)]
                hull([[F(r, s, x + math.cos(a) * q * k, z + math.sin(a) * q * k, h) for a, q in e] for h, k in ((.012, 1.), (.030 + rr.uniform(-.006, .006), .8), (.046, .45))], "tile", .001)
                rod(F(r, s, x, z, .0), F(r, s, x, z, .052), .0085, "steel", seg=14)
    # trunnion lugs and ram eyes
    a = F(1, s, .240, .800, -.09)
    beam(a + V(0, .02, 0), (s * .240, PY - .010, PZ), (.034, .150), (.034, .070), "graphite", up=Z, bevel=.004)
    b = RAM(s)
    for o in (-1, 1):
        beam(b + X * o * .030 + FN(2, s) * .055, b + X * o * .030 - FN(2, s) * .020, (.014, .090), (.014, .050), "graphite", up=Z, bevel=.003)
    loom([F(1, s, .285, .72, -.120), F(1, s, .285, .90, -.125), F(1, s, .285, 1.18, -.120), F(2, s, .235, 1.36, -.115), F(2, s, .10, 1.62, -.105), F(2, s, .05, 1.70, -.09)], n=3, r=.007, spread=.007, seed=11 + s)


WA = 54                                         # the wings turn back further than the halves of the nose
WH = V(.796, -.690, 0)                          # hinge at height WZ; it leans back with the middle plates
WZ = .880
HA = V(0, .270, 1).normalized()


def wing_axes(s):
    """Along the wing, out of its face."""
    a = RAD(WA)
    wx = V(math.cos(a) * s, math.sin(a), 0)
    n = HA.cross(wx).normalized()
    return wx, n if n.y < 0 else -n


def W(s, d, z, h=0.):
    """Point on a wing: d from the hinge, z drawing height, h in front of the frame."""
    wx, n = wing_axes(s)
    z = ZM(z)
    return V(s * WH.x, WH.y + (z - WZ) * HA.y / HA.z, z) + wx * d + n * h


def fold(P, s, deg):
    """Turns a wing on its slanted hinge pin; positive opens it to the front."""
    ob = P["wing_L" if s > 0 else "wing_R"]
    ob.rotation_mode = "XYZ"
    ob.rotation_euler = Matrix.Rotation(RAD(deg) * s, 3, HA).to_euler()


WING = dict(_1=([(.040, .690), (.215, .735), (.415, .915), (.440, 1.030), (.040, 1.030)], [.030, .044, .036, .012, .018], .056, [(.085, .760), (.225, .800), (.375, .985)]),
            _2=([(.040, 1.046), (.444, 1.046), (.520, 1.240), (.500, 1.620), (.040, 1.330)], [.012, .034, .040, .050, .018], .048, [(.085, 1.110), (.400, 1.110), (.085, 1.300), (.455, 1.520)]))


def _wing(s):
    k = "L" if s > 0 else "R"
    wx, wn = wing_axes(s)

    def w(d, z, h=0.):
        return W(s, d, z, h)
    part("shield")
    for z in (.800, 1.120):                     # shield side of the hinge
        beam(F(1, s, .625, z, -.055), w(0, z), (.050, .060), (.040, .050), "graphite", bevel=.004)
        disc(w(0, z), HA, .030, .066, "graphite", seg=36)
    part("wing_" + k, w(0, .935), "shield")
    disc(w(0, .960), HA, .029, .160, "graphite", seg=36)
    disc(w(0, .960), HA, .013, .400, "steel", seg=28)

    def bar(p, q, wd=.050, d=.062, h=-.026):
        beam(w(*p, h), w(*q, h), (wd, d), (wd, d), "graphite", up=wn, bevel=.004)
    bar((.052, .720), (.052, 1.320))
    bar((.385, .925), (.420, 1.500))
    bar((.030, .735), (.220, .775))
    bar((.205, .765), (.400, .945))
    bar((.030, 1.300), (.450, 1.530))
    bar((.030, 1.045), (.410, 1.045))
    bar((.070, .765), (.360, 1.025), .036, .044)
    bar((.070, 1.070), (.420, 1.440), .036, .044)
    beam(w(.014, .955, -.006), w(.052, .955, -.020), (.100, .05), (.100, .05), "graphite", up=HA, bevel=.003)
    for nm, (poly, ks, t, bl) in WING.items():
        for d, z in bl:
            disc(w(d, z, .000), wn, .020, .034, "steel", seg=24)
    for nm, (poly, ks, t, bl) in WING.items():
        zc = sum(p[1] for p in poly) / len(poly)
        part(f"plate_wing_{k}{nm}", w(.22, zc, .03), "wing_" + k)
        cu = [kit.beam(w(.16 + i * .045, 1.14 + i * .012, .062), w(.16 + i * .045, 1.27 + i * .012, .062), (.015, .05), (.015, .05), "tile", up=wn, bevel=0) for i in range(4)] if nm == "_2" and s < 0 else []
        hull([[w(d, z, h) for d, z in inset(poly, i)] for i, h in ((.005, .010), (0, .018), (0, .034), (ks, .010 + t))], "tile", .003, cu + pocks(w(.2, zc, .010 + t), wn, .2, .2, 2, 61 + s + len(nm), (.010, .020)))
        for d, z in bl:
            q = w(d, z, .010 + t)
            lathe([(.022, -.004), (.022, .002), (.017, .006), (0, .006)], q, wn, "graphite", seg=28, angle=25)
            lathe([(.011, .004), (.011, .013), (.009, .016), (0, .016)], q, wn, "steel", seg=6, angle=20)
        if nm == "_1":
            tick(w(.20, .900, .0665), wn, Z, .110, .018, "mark")
            tick(w(.20, .935, .0665), wn, Z, .110, .006, "mark")


def _liner(s):
    """Spall liner on the back of the frame beside the port, so that the nose is a box and not a fence."""
    part("shield")
    q = [(.078, .728), (.206, .728), (.206, .972), (.078, .972)]
    hull([[F(1, s, x, z, h) for x, z in inset(q, i)] for i, h in ((0, -.070), (0, -.060), (.012, -.050))], "slate", .003)
    q = [(.272, .728), (.420, .728), (.272, .860)]
    hull([[F(1, s, x, z, h) for x, z in q] for h in (-.090, -.080)], "slate", .002)
    screws([F(1, s, x, z, -.050) for x in (.100, .184) for z in (.750, .950)], FN(1, s), .0075)


def _shield():
    part("shield", (0, PY, PZ), "body")
    for s in (-1, 1):
        _frame(s)
        _plates(s)
        _wing(s)
        _liner(s)
    part("shield")
    # port liner: four deep cheeks round the opening
    for s in (-1, 1):
        beam(F(1, s, SX + .016, SZ0 - .02, -.01), F(1, s, SX + .016, SZ1 - .01, -.01), (.026, .150), (.026, .150), "gunmetal", up=FN(1, s), bevel=.003)
        beam(F(1, s, .004, SZ0 - .048, -.01), F(1, s, SX + .02, SZ0 - .048, -.01), (.024, .150), (.024, .150), "gunmetal", up=FN(1, s), bevel=.003)
    # keel: the steel edge of the nose, broken by the port
    for zs, w in (((.115, .40, .66, .84, .985), .052), ((1.33, 1.50, 1.70), .044)):
        rings = []
        for i, z in enumerate(zs):
            row = 0 if z < .66 else 1 if z < 1.2 else 2
            y, zz = F(row, 1, 0, z).y, ZM(z)
            e = (.100, .185, .220, .180, .130)[i] if len(zs) == 5 else (.150, .110, .080)[i]
            rings.append([V(-w, y - .020, zz), V(-w, y - e * .62, zz), V(-.010, y - e, zz), V(.010, y - e, zz), V(w, y - e * .62, zz), V(w, y - .020, zz)])
        hull(rings, "slate", .004, [slab("z", .30, .006), slab("z", .78, .006)] if len(zs) == 5 else [slab("z", 1.35, .006)], core="graphite", inset=.007)
    for z, row, e in ((.225, 0, .115), (.56, 0, .195), (.92, 1, .160), (1.42, 2, .125)):
        for s in (-1, 1):
            y = F(row, 1, 0, z).y
            screw((s * .036, y - e * .76, ZM(z)), V(s * .62, -.78, 0), .0105)
    part("visor", (0, -.62, 1.50), "shield")
    y, z = -.700, 1.590
    limb((-.19, y, z), (.19, y, z), [(0, .044, .026, .4), (.14, .056, .042, .4), (.86, .056, .042, .4), (1, .044, .026, .4)], "shell", up=Z, cuts=[bit((.29, .06, .036), (0, y - .058, z + .002))], core="glass", bevel=.003)
    for s in (-1, 1):
        beam((s * .080, y + .085, z - .110), (s * .080, y + .015, z - .015), (.034, .040), (.030, .034), "graphite", up=Y, bevel=.003)
    eye((0, y - .053, z + .002), -Y, .0185)
    for x in (-.095, .095):
        optic((x, y - .046, z + .002), -Y, .013, depth=.03)
    aerial((.15, y + .02, z + .035), .28, (.0, .05))


def build():
    _hull()
    for s in (-1, 1):
        _track(s)
    _gun()
    _core()
    _shield()
    _arms()


# ------------------------------------------------------------------------------------------------ poses
RAKE = -9


def advance(P):
    for n, row in ((n, int(n[-1]) - 1) for n in P if n.startswith("plate_") and "wing" not in n):
        P[n]["face"] = tuple(FN(row, 1 if "_L" in n else -1))
    for n in P:
        if n.startswith("plate_wing"):
            s = 1 if "_L" in n else -1
            P[n]["face"] = tuple(wing_axes(s)[1])
    pose(P, "part_gun", (-2.5, 0, 0))
    pose(P, "shield", (RAKE, 0, 0))                                             # raked back like a glacis
    fold(P, 1, 8)
    for k in "LR":
        aim(P, "ram_" + k)


def hurt(P):
    """Right half of the shield broken open: one plate snapped, one folded and thrown off, one hanging by its last bolt."""
    advance(P)
    # upper plate snapped across: the inner half is still bolted on
    c3 = F(2, -1, .33, 1.47, .06)
    off = snap(P, "plate_R_3", F(2, -1, .33, 1.47), V(-.8, .5, .25), 4, .050, 11)
    burn(P, ["plate_R_3"], c3 + V(.02, 0, -.05), .26)
    burn(P, [off], c3, .22)
    # middle plate blown off: ceramic does not bend, so it lies there flat in three pieces, its outer bolt holes ripped out
    for (x, z), d, sd in (((.585, .775), V(-1, .6, -.8), 3), ((.60, 1.12), V(-1, .6, .9), 6)):
        snap(P, "plate_R_2", F(1, -1, x, z), d, sd, .015, 7, off=False, slant=.6)
    burn(P, ["plate_R_2"], F(1, -1, .16, 1.10, .08), .34)
    p2 = snap(P, "plate_R_2", F(1, -1, .36, .93), V(-1, .6, .35), 5, .012, 6, slant=.45)
    P[p2]["face"] = P["plate_R_2"]["face"]
    P["plate_R_2b"], PIV["plate_R_2b"] = P.pop(p2), PIV.pop(p2)                 # the next snap uses the same name
    p2 = "plate_R_2b"
    p3 = snap(P, "plate_R_2", F(1, -1, .25, .84), V(-.35, .2, -1), 9, .010, 5, slant=.45)
    lie(P, "plate_R_2", (-.98, -1.86), 12, (12, -9), .040)
    lie(P, p2, (-1.66, -1.46), -28, (-5, 13), .040)
    lie(P, p3, (-1.34, -2.02), 64, (3, 6), .030)
    lie(P, off, (-1.62, -.98), 100, (4, -5), .030)
    # the wing is forced open on its hinge; its horn has broken off, the rest of that plate dangles from one bolt
    fold(P, -1, 42)
    wx, wn = wing_axes(-1)
    horn = snap(P, "plate_wing_R_2", W(-1, .25, 1.28), wx * .9 + Z * .5, 8, .035, 9)
    burn(P, ["plate_wing_R_2"], W(-1, .16, 1.32), .24)
    swing(P, "plate_wing_R_2", W(-1, .085, 1.110), wn, 16, wn * .012)
    lie(P, horn, (-1.80, -.46), 30, (-4, 5), .030)
    # the chin has a corner missing
    c1 = snap(P, "plate_R_1", F(0, -1, .33, .53), V(-.8, .5, .7), 12, .040, 10)
    burn(P, ["plate_R_1"], F(0, -1, .34, .60, .06), .24)
    lie(P, c1, (-1.18, -1.50), 140, (6, 4), .025)
    burn(P, ["shield", "wing_R", "part_gun", "plate_wing_R_1"], F(1, -1, .46, 1.08), .46)
    wires(P, "shield", F(1, -1, .30, .98, -.09), V(-.5, -.8, -.2), 6, .26, .0065, 4)
    wires(P, "shield", F(2, -1, .42, 1.30, -.05), V(-.5, -.6, -.6), 4, .20, .0060, 9)
    scatter((-.80, -1.50), 46, .95, (.018, .085), mats=("tile", "tile", "graphite", "tile", "slate"))
    scatter((-.55, -1.70), 24, .5, (.012, .04), seed=21, mats=("tile", "tile", "graphite"))
    smoke(world(P, "shield", F(1, -1, .45, 1.10) - PIV["shield"]), 1.3, .06, .15, (.55, 1.1), 16.)


def move(P, t):
    """Wings swing out, gun hunts through the slot, then the right half of the shield is shot off tile by tile."""
    pose(P, "shield", (RAKE * ease(0, .8, t), 0, 0))
    k = ease(.1, .75, t)
    fold(P, 1, 38 - 30 * k)
    fold(P, -1, 38 - 38 * k)
    pose(P, "gun_yaw", (0, 0, 4 * math.sin(2.4 * t)))
    rec = sum(math.exp(-26 * (t - q)) for q in (1.0, 1.22, 1.44, 1.66) if t >= q)
    pose(P, "part_gun", (-1 - 1.5 * ease(0, .8, t), 0, 0), (0, .055 * rec, 0))
    for q in "LR":
        aim(P, "ram_" + q)
    for n, t0, vel, face, yaw, tip in (("plate_R_2", 1.15, (-.95, -1.0, .9), FN(1, -1), -14, (5, -3)), ("plate_R_1", 1.6, (.55, -1.0, 1.3), FN(0, -1), 24, (-4, 3)),
                                       ("plate_wing_R_2", 2.05, (-1.1, -.3, .8), wing_axes(-1)[1], 40, (3, 4))):
        q = Euler((RAD(tip[0]), RAD(tip[1]), RAD(yaw))).to_quaternion() @ face.rotation_difference(Z)      # lands on its back
        toss(P, n, t - t0, (0, 0, .035), vel, [math.degrees(a) for a in q.to_euler()])


SPEC = dict(floating=False, scale=.9, view=(-.95, -1, .22), view_hurt=(-1, -.56, .25), size=2.5, pose=advance, hurt=hurt, move=move, anim=dict(replay=1),
            contacts=[(s * TX, y, .14) for s in (-1, 1) for y in (-.46, -.3, -.14, .02, .18, .34, .5)],
            furrows=[((s * TX, .78), (s * TX + .10, 5.5), .170, .034) for s in (-1, 1)])
