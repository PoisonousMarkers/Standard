"""Halyard attachments, second half: magazines and sights."""
from parts_kit import *  # noqa: F401,F403
from mathutils import Matrix

GUN = "halyard"
SLOT = {"magazine": (0, .266, -.045), "sight": (0, .050, .137)}      # Blender x, y, z on the gun

# lens with a dull green-violet coating (the kit's own one is blue, and blue means something in the game)
R.LIB["coated"] = dict(R.LIB["lensblue"], col="#0B1512", film=520)


# ------------------------------------------------------------------------------------------------ helpers
def ribbon(way, w, n=8):
    """Outline (y, z) of a band w wide with round ends that follows the polyline `way`."""
    P = [Vector((y, z)) for y, z in way]
    D_ = [(P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized() for i in range(len(P))]
    N = [Vector((-d.y, d.x)) for d in D_]
    out = [p + q * w / 2 for p, q in zip(P, N)]
    for c, d, q, sg in ((P[-1], D_[-1], N[-1], 1), (P[0], D_[0], N[0], -1)):
        out += [c + (q * math.cos(a) + d * math.sin(a)) * sg * w / 2 for a in [math.pi * k / n for k in range(1, n)]]
        if sg == 1:
            out += [p - q * w / 2 for p, q in reversed(list(zip(P, N)))]
    return [(v.x, v.y) for v in out]


def both(pts, x0, x1, m="graphite"):
    """Two raw plates (or cutters) from |x| = x0 to x1 with the side outline pts."""
    return [kit.prism(pts, x1 - x0, m, at=s * (x0 + x1) / 2, bevel=0) for s in (-1, 1)]


def frames(outer, inner, x0, x1, m, bevel=.0007):
    """A flat ring (bezel) on both sides."""
    for a, b in zip(both(outer, x0, x1, m), both(inner, x0 - .01, x1 + .01, m)):
        cut(a, b, bevel=bevel)


def heads(pts, r, x, m="brass"):
    """Rounds lying across: heads on the right side, outer face at x (rim, extractor groove, primer in its pocket), bullet tips on the left."""
    for y, z in pts:
        lathe([(r * .98, -.006), (r * .98, -r * .62), (r * .84, -r * .55), (r * .80, -r * .50), (r * .74, -r * .22), (r * .52, r * .04), (r * .22, r * .18), (0, r * .20)], (x - r * .12, y, z), (1, 0, 0), "copper", seg=28, angle=50)
        lathe([(r, -.007), (r, -r * .60), (r * .86, -r * .54)], (x - r * .12, y, z), (1, 0, 0), m, seg=28)
        for s in (-1,):
            lathe([(r * .80, -.006), (r * .80, -r * .42), (r, -r * .30), (r, -r * .06), (r * .93, 0), (r * .46, 0), (r * .44, -r * .10), (r * .36, -r * .10), (r * .33, -r * .03), (0, -r * .01)],
                  (s * x, y, z), (s, 0, 0), m, seg=28, angle=30)


def cartridge(y0, y1, z, r, x=0.0):
    """Whole round lying along the gun, head at y0, tip at y1 (front)."""
    L = y0 - y1
    lathe([(0, 0), (r * .92, 0), (r, L * .01), (r, L * .035), (r * .82, L * .045), (r * .82, L * .065), (r * .98, L * .08), (r * .94, L * .58), (r * .62, L * .67), (r * .62, L * .75)],
          (x, y0, z), (0, -1, 0), "brass", seg=32, angle=28)
    lathe([(r * .56, L * .74), (r * .56, L * .80), (r * .46, L * .89), (r * .26, L * .97), (r * .10, L), (0, L)], (x, y0, z), (0, -1, 0), "gunmetal", seg=32, angle=40)


def lips(y0, y1, w, z0, z1, m, r, follower="polymer"):
    """Open top of a magazine: thin walls, two lips rolled over the top round, the follower under it."""
    t = .0022
    body = kit.prism([(y0, z0), (y0, z1 - .0105), (y1 + .026, z1 - .0105), (y1, z1 - .016), (y1, z0)], w, m, bevel=0)
    cut(body, kit.prism([(y0 - .003, z0 + .010), (y0 - .003, z1 + .01), (y1 + .003, z1 + .01), (y1 + .003, z0 + .010)], w - 2 * t, m, bevel=0),
        *[bit((.0026, .0150, .0060), (s * w / 2, y0 - .020, z0 + .0185), m) for s in (-1, 1)], bevel=.0006)
    for s in (-1, 1):
        a, b = w / 2 + .0005, r * .62
        o = [(a, z1 - .0135), (a, z1 - .0050), (a - .004, z1 - .0010), (b + .001, z1), (b, z1 - .0012), (b + .0015, z1 - .0026), (a - .005, z1 - .0034), (a - t - .0004, z1 - .0062), (a - t - .0004, z1 - .0135)]
        prism([(s * x, z) for x, z in o], (y0 - .006) - (y1 + .026), m, axis="y", at=(y0 - .006 + y1 + .026) / 2, bevel=.0004)
    prism([(y0 - .005, z0 + .008), (y0 - .005, z1 - 2 * r - .003), (y1 + .010, z1 - 2 * r - .003), (y1 + .005, z1 - 2 * r - .008), (y1 + .005, z0 + .008)], w - 2 * t - .001, follower, bevel=.0012)
    cartridge(y0 - .006, y1 + .006, z1 - r - .0022, r)


# ------------------------------------------------------------------------------------------------ magazines
def yc(z):
    """Centre of the long magazine: the standard one's slope, then it sweeps back."""
    t = -z
    return -.002 + .086 * t + (.0115 * ((t - .06) / .16) ** 2 if t > .06 else 0)


def way(z0, z1, dy=0.0, n=14):
    return [(yc(z) + dy, z) for z in [z0 + (z1 - z0) * i / (n - 1) for i in range(n)]]


def strip(z0, z1, a, b, n=16, tilt=.09, top=0.0):
    """Side outline between the offsets a (front) and b (back) from the centre line; the ends slope like the standard floor plate."""
    zs = [z0 + (z1 - z0) * i / (n - 1) for i in range(n)]
    f = [(yc(z) + a, z - (top + (tilt - top) * i / (n - 1)) * a) for i, z in enumerate(zs)]
    k = [(yc(z) + b, z - (top + (tilt - top) * i / (n - 1)) * b) for i, z in enumerate(zs)]
    return f + k[::-1]


def magazine_long(tier):
    zb = -.148 if tier == 1 else -.162                 # where the body ends and the floor plate starts
    w = {1: .043, 2: .046, 3: .046}[tier]
    hw = METAL[tier]
    m = {1: "bare", 2: "shell2", 3: "shell2"}[tier]
    lips(.038, -.043, .040, -.012, .030, "bare" if tier == 1 else "gunmetal" if tier == 2 else "titan", .0056)
    body = strip(-.002, zb, -.044, .044)
    r = .0048
    spine = kit.prism(strip(-.022, zb + .018, .0426, .060, tilt=0), .0140, m, bevel=0)      # shallow channel down the back
    zr = zb + (.040 if tier > 1 else .034)             # top finger rib
    grooves = []
    if tier > 1:                                       # one shallow panel for the fingers; the tier is counted by the bars above
        grooves += both([(yc(zr) - .029, zr + .0020), (yc(zr) + .027, zr - .0030), (yc(zr - .024) + .027, zr - .0270), (yc(zr - .024) - .029, zr - .0220)], w / 2 - .0012, w / 2 + .01, m)
    if tier < 3:
        z0, z1, n = (-.030, -.097, 7) if tier == 1 else (-.032, -.106, 7)
        win = way(z0, z1)
        slot = kit.prism(ribbon(win, .0140), .2, m, bevel=0)
        side(m, body, w, [slot, spine] + grooves, ch=.004, deep=.006, bevel=.0022 if tier == 2 else .0030)
        prism(strip(z0 + .02, z1 - .02, -.014, .014, tilt=0), w - .018, "glass", bevel=0)
        heads(way(z0, z1, n=n), r, w / 2 - .0036)
        if tier == 2:
            frames(ribbon(win, .0186), ribbon(win, .0136), w / 2 - .003, w / 2 + .0009, "graphite")
        else:                                          # pressed stiffening beads either side of the slot
            for dy in (-.026, .026):
                for p in both(ribbon(way(-.026, -.098, dy), .0050), w / 2 - .003, w / 2 + .0011, m):
                    finish(p, .0009)
    # floor plate, its locking button and the rubber bumper
    fw = w + (.0060 if tier == 1 else .0120)
    zf = zb + .003
    side(hw if tier != 2 else "graphite", strip(zf, zf - .013, -.0475, .0475, n=4, top=.09), fw, ch=.0025, deep=.004, bevel=.0014)
    if tier > 1:
        prism(strip(zf - .0125, zb - (.0195 if tier == 2 else .0195), -.0440, .0440, n=4, top=.09), fw - .006, "rubber", bevel=.0022)
    y = yc(zf)
    pins([(y - .036, zf - .0045 + .0032), (y + .036, zf - .0045 - .0032)], fw / 2 - .0012, .0026)
    if tier == 1:
        bars(1, w / 2, yc(-.020) - .034 + .008, -.0175, size=(.013, .0034))
    if tier == 2:
        bars(2, w / 2, yc(-.03) - .027, -.034, step=(-.0078, 0), size=(.014, .0034))
    if tier == 3:
        skeleton(body, w, m, zb, grooves + [spine])
        bars(3, w / 2, yc(-.02) - .025, -.0135, step=(-.0062, .0005), size=(.014, .0030))


def skeleton(body, w, m, zb, grooves):
    """Tier 3: the shell is only a frame with slanted struts; the titanium cage and two columns of rounds show behind it."""
    cs, z0, z1, n = [], -.036, -.114, 3
    h = (z0 - z1) / n
    for i in range(n):
        a, b = z0 - i * h, z0 - (i + 1) * h + .0058
        q = [(yc(a) - .033, a - .006), (yc(a) + .031, a + .006), (yc(b) + .031, b + .006), (yc(b) - .033, b - .006)]
        cs.append(rounded(q, .0050, w * 3, m))
    notch = [kit.rod((-.1, yc(z) - .0475, z), (.1, yc(z) - .0475, z), .0085, m, seg=40) for z in (-.045, -.071, -.097)]
    side(m, body, w, cs + grooves + notch, ch=.004, deep=.006, bevel=.0018)
    prism(strip(-.026, -.124, -.0365, .0365, tilt=0), w - .024, "glass", bevel=0)
    for k in (-1, 1):
        for i in range(n):                             # two whole rounds of each column in every window, in line with its slant
            zc = (z0 - i * h + z0 - (i + 1) * h + .0058) / 2
            heads([(yc(zc) + k * .0066 + q * .0010, zc + k * .0066 * .19 + q * .0050) for q in (-1, 1)], .0048, w / 2 - .0065)
    for s in (-1, 1):                                  # cage: two uprights
        for dy in (-.024, .024):
            for p in [kit.prism(ribbon(way(-.030, -.120, dy), .0050), .0040, "titan", at=s * (w / 2 - .0095), bevel=0)]:
                finish(p, .0008)


def rounded(q, r, w, m, n=5):
    """Cutter through x from a four-cornered (y, z) outline with round corners."""
    P, out = [Vector(p) for p in q], []
    for i, p in enumerate(P):
        a, b = (P[i - 1] - p).normalized(), (P[(i + 1) % len(P)] - p).normalized()
        half = math.acos(max(-1, min(1, a.dot(b)))) / 2
        t = r / math.tan(half)
        c = p + (a + b).normalized() * r / math.sin(half)
        u, v = p + a * t - c, p + b * t - c
        for k in range(n + 1):
            e = u.slerp(v, k / n) * r if k not in (0, n) else (u if k == 0 else v)
            out.append(c + e)
    return kit.prism([(v.x, v.y) for v in out], w, m, bevel=0)


def magazine_heavy():
    """Three huge rounds side by side in their own steel-lined chambers."""
    lips(.045, -.040, .054, -.016, .030, "gunmetal", .0113)
    ys, zc = (-.0245, .006, .0365), -.0495
    w = .084
    body = [(-.050, -.0050), (.062, -.0088), (.062, -.094), (.054, -.101), (-.042, -.101), (-.050, -.094)]
    cs = [kit.rod((-.1, y, zc), (.1, y, zc), .0138, "shell2", seg=56) for y in ys]
    for y in (.062, -.050):
        cs += [capsule((x, y, -.030), (x, y, -.082), (0, 1 if y > 0 else -1, 0), .0070, .01, .0020, "shell2") for x in (-.018, 0, .018)]
    side("shell2", body, w, cs, ch=.007, deep=.011, bevel=.0024)
    box((w - .020, .100, .060), (0, .006, zc), "bore", bevel=0)
    for y in ys:
        for s in (-1, 1):                              # chamber collar, proud of the shell, with a lead-in
            c = lathe([(.0128, -.012), (.0147, -.012), (.0147, .0030), (.0141, .0040), (.0134, .0040), (.0118, .0020), (.0118, -.012), (.0128, -.012)], (s * w / 2, y, zc), (s, 0, 0), "gunmetal", seg=64, angle=28)
            finish(c, .0004)
    # carrier plate that holds the three chambers, let into the shell
    for sx in (-1, 1):
        o = []
        for y, a0, a1 in ((ys[0], 62, 298), (ys[1], 242, 298), (ys[2], 242, 478), (ys[1], 62, 118)):
            o += [(y + .0186 * math.cos(math.radians(a0 + (a1 - a0) * i / 24)), zc + .0186 * math.sin(math.radians(a0 + (a1 - a0) * i / 24))) for i in range(25)]
        pl = kit.prism(o, .006, "graphite", at=sx * (w / 2 - .0015), bevel=0)
        cut(pl, *[kit.rod((-.1, y, zc), (.1, y, zc), .0140, "graphite", seg=56) for y in ys], bevel=.0007)
        screws([(sx * (w / 2 + .0012), (ys[0] + ys[1]) / 2 + k * .0305, zc + q * .0136) for k in (0, 1) for q in (-1, 1)], (sx, 0, 0), .0021)
    heads([(y, zc) for y in ys], .0113, w / 2 - .0010)
    # belt that ties the thick shell together, floor plate and bumper
    side("graphite", [(-.0525, -.0955), (.0645, -.0955), (.0645, -.110), (.058, -.116), (-.046, -.116), (-.0525, -.110)], w + .010, ch=.005, deep=.008, bevel=.002)
    prism([(-.046, -.115), (.058, -.115), (.055, -.122), (-.043, -.122)], w - .004, "rubber", bevel=.0024)
    pins([(-.040, -.1035), (.052, -.1035)], w / 2 + .0045, .0034)
    pins([(-.0350, -.0215), (.0470, -.0240)], w / 2 - .0004, .0028)


# ------------------------------------------------------------------------------------------------ sights
ZA = .043


def knob(c, axis, r, h, m="anodized", n=30, cap=True):
    """Turret drum: knurled skirt, stepped cap with a coin slot. c: foot, h: height."""
    c, a = Vector(c), Vector(axis).normalized()
    b = kit.lathe([(r * .92, 0), (r, h * .08), (r, h * .72), (r * .93, h * .80), (r * .93, h * .94), (r * .85, h), (0, h)], c, a, m, seg=max(48, n * 2))
    f = frame(c, c + a)
    cs = []
    for k in range(n):
        t = TAU * k / n
        u = f.to_3x3() @ V(math.cos(t), math.sin(t), 0)
        q = c + u * (r + .0040)
        cs.append(kit.beam(q + a * h * .16, q + a * h * .66, (r * 2.6 / n, .0095), (r * 2.6 / n, .0095), m, up=u, bevel=0))
    if cap:
        u = f.to_3x3() @ V(1, 0, 0)
        cs.append(kit.beam(c + a * (h - .0014), c + a * (h + .01), (r * 1.1, r * .20), (r * 1.1, r * .20), m, up=u, bevel=0))
    cut(b, *cs, bevel=.0004)


def tring(pts, m, z=ZA, cuts=(), bevel=.0008, seg=64):
    """Turned ring with a hole: closed (y, radius) outline."""
    return turned(list(pts) + [pts[0]], m, z=z, cuts=cuts, bevel=bevel, seg=seg)


def jaw(y, L, tier, x=.0150, t=.0052):
    """Clamp on the gun's rail: a fixed hook on the far side, a moving jaw with its cross bolt on the near side."""
    hw = METAL[tier]
    for s in (-1, 1):
        o = [(x - .004, .0040), (x + t - .0016, .0040), (x + t, .0010), (x + t, -.0060), (x + t - .0016, -.0078), (x + .0004, -.0078), (x + .0004, -.0030), (x - .004, -.0030)]
        prism([(s * a, z) for a, z in o], L, hw if tier != 2 else "gunmetal", axis="y", at=y, bevel=.0006)
    return x + t


def bolt(y, z, x, r=.0036, s=-1):
    disc((s * (x + .0004), y, z), (s, 0, 0), r * 1.35, .0010, "steel", seg=28, bevel=.0002)
    lathe([(r, 0), (r, r * .75), (r * .86, r * .95), (0, r * .95)], (s * (x + .0008), y, z), (s, 0, 0), "steel", seg=6, angle=20)


def lever(y, z, x, L=.030, m="anodized", hole=False):
    """Quick-release throw lever lying along the mount."""
    disc((-(x + .0022), y, z), (-1, 0, 0), .0062, .0044, m, seg=36, bevel=.0008)
    p = kit.prism([(y + .001, z + .0044), (y + L - .003, z + .0040), (y + L, z + .0010), (y + L - .001, z - .0026), (y + .001, z - .0044)], .0032, m, at=-(x + .0024), bevel=0)
    if hole:
        cut(p, kit.prism(ribbon([(y + .011, z), (y + L - .008, z)], .0036), .02, m, at=-(x + .0024), bevel=0), bevel=.0006)
    else:
        finish(p, .0008)
    screw((-(x + .0042), y, z), (-1, 0, 0), .0026)


def scope_ring(y, r, tier, t=.0055, L=.018):
    """Split scope ring: lower half on its post, cap with two screws a side."""
    m = {1: "bare", 2: "parkerized", 3: "titan"}[tier]
    ro = r + t
    tring([(y + L / 2, r - .0004), (y + L / 2, ro), (y - L / 2, ro), (y - L / 2, r - .0004)], m, cuts=[bit((.2, .1, .0014), (0, y, ZA), m)], bevel=.0009)
    for s in (-1, 1):
        for q in (-1, 1):
            box((.0085, L, .0062), (s * (ro + .0018), y, ZA + q * .0038), m, bevel=.0009)
        for q in (-1, 1):
            screw((s * (ro + .0024), y + q * L * .26, ZA + .0068), (0, 0, 1), .0021)


def glassware(y, r, out, m="coated"):
    """Lens at y, bulging towards `out` (+1 back, -1 front)."""
    lathe([(r, 0), (r * .80, r * .07), (r * .50, r * .125), (r * .22, r * .148), (0, r * .152)], (0, y, ZA), (0, out, 0), m, seg=56, angle=80)


def sight_magnified(tier):
    """Drawn larger than it is: made smaller about the line of sight, so that this stays where it is. Only the feet under the rings reach down to the rail as before."""
    n, k = drawn(), .88 if tier == 1 else .80
    scope(tier)
    r = .0180 if tier == 1 else .0200
    a, b, foot = ZA - r, ZA - k * r, .0040
    front, back = (-.036, .050) if tier == 1 else (-.040, .060)     # the rings

    def smaller(p):
        if p.z > .0065 and not front - .0202 < p.y < back + .0202:  # the bell and the eye end hang lower than the tube
            p.x, p.y, p.z = p.x * k, p.y * k, ZA + (p.z - ZA) * k
            return
        t = max(0.0, min(1.0, (p.z - foot) / (a - foot)))
        p.x, p.y = p.x * (1 + (k - 1) * t), p.y * k
        p.z = ZA + (p.z - ZA) * k if p.z > a else foot + (b - foot) * t if p.z > foot else p.z
    since(n, smaller)


def scope(tier):
    (f, b), hw = ((-.119, .113) if tier == 1 else (-.149, .138)), METAL[tier]
    dark = "bare" if tier == 1 else "graphite"
    r = .0170 if tier == 1 else .0190                  # main tube
    rb = .0310 if tier == 1 else .0350                 # front bell
    re = .0250 if tier == 1 else .0290                 # eye end
    ya, yb = (.050, -.036) if tier == 1 else (.060, -.040)
    # ---- eye end: rubber cup (not on tier 1), recessed lens, focus ring, power ring with its fin
    if tier == 1:
        tring([(b, re - .0035), (b, re - .0010), (b - .0010, re), (b - .010, re), (b - .0112, re - .0014), (b - .0135, re - .0014), (b - .0147, re), (b - .030, re), (b - .0365, r + .001),
               (b - .0365, r - .003), (b - .012, r + .001), (b - .009, re - .0045)], "bare")
        glassware(b - .010, re - .0040, 1, "glass")
    else:
        q = [(b, re - .0040), (b, re - .0014), (b - .0014, re - .0002)]
        for k in range(3):                             # soft folds
            y = b - .0060 - k * .0060
            q += [(y + .0026, re + .0008), (y - .0012, re + .0008), (y - .0026, re - .0012), (y - .0034, re - .0012)]
        q += [(b - .0235, re + .0010), (b - .0275, re + .0010), (b - .0275, re - .0060), (b - .012, re - .0060)]
        tring(q, "rubber", bevel=.0005)
        turned([(b - .013, re - .0055), (b - .0275, re - .0015), (b - .0285, re), (b - .0415, re), (b - .0425, re - .0012)], "graphite", z=ZA)
        tring([(b - .0085, re - .0058), (b - .0085, re - .0085), (b - .0130, re - .0085), (b - .0130, re - .0058)], "bore", bevel=0)
        glassware(b - .0125, re - .0083, 1, "glass")
        yk = b - .0425
        knurl(yk, yk - .0125, re - .0008, "anodized" if tier == 2 else "titan", 40, z=ZA)
        side("anodized" if tier == 2 else "titan", [(yk - .0020, ZA + re - .003), (yk - .0020, ZA + re + .0060), (yk - .0040, ZA + re + .0080), (yk - .0085, ZA + re + .0080), (yk - .0105, ZA + re + .0060), (yk - .0105, ZA + re - .003)],
             .0060, ch=.0012, deep=.0014, bevel=.0006)
        turned([(yk - .0120, re - .0028), (yk - .0150, re - .0028), (yk - .0230, r + .0016), (yk - .0245, r)], "graphite", z=ZA)
    # ---- main tube
    turned([(b - .0355 if tier == 1 else b - .070, r), (yb - .022, r)], dark, z=ZA, bevel=0)
    # ---- front bell
    yt = yb - .013
    if tier == 1:
        turned([(yt, r), (yt - .0030, r + .0016), (yt - .020, rb - .0014), (yt - .0225, rb), (f + .0145, rb)], "bare", z=ZA)
        hood(f, f + .0150, rb, "bare", 0)
    else:
        turned([(yt, r), (yt - .0020, r + .0018), (yt - .0060, r + .0018), (yt - .0290, rb - .0030), (yt - .0310, rb - .0016), (yt - .0345, rb - .0016)], "graphite", z=ZA)
        y1, y2 = yt - .0345, f + .0165
        turned([(y1 + .002, rb - .0040), (y2 - .002, rb - .0040)] if tier == 2 else [(y1 + .002, rb - .0034), (y2 - .002, rb - .0034)], "graphite" if tier == 2 else "gunmetal", z=ZA, bevel=0)
        cs = slots(6, y1 - .0055, y2 + .0055, rb, .0040, .0013, math.pi / 6, "shell") if tier == 2 else slots(10, y1 - .0045, y2 + .0045, rb, .0125, .010, math.pi / 10, "shell")
        for c in cs:
            c.data.transform(Matrix.Translation((0, 0, ZA)))
        turned([(y1 - .0008, rb - .0012), (y1 - .0020, rb), (y2 + .0020, rb), (y2 + .0008, rb - .0012)], "shell", z=ZA, cuts=cs, bevel=.0009, seg=96)
        if tier == 3:
            for i in range(5):
                y = y1 - .0075 - i * (y1 - y2 - .015) / 4
                turned([(y + .0016, rb - .0045), (y + .0013, rb - .0016), (y - .0013, rb - .0016), (y - .0016, rb - .0045)], "titan", z=ZA, bevel=0)
        hood(f, y2, rb, "graphite" if tier == 2 else "titan", 0 if tier == 2 else 8)
    # ---- turret block
    if tier == 1:
        pod((0, .0185, ZA + .001), (0, -.0045, ZA + .001), [(0, .0205, .0205, .55), (1, .0205, .0205, .55)], "bare", bevel=.0014)
        y0, top, sd = .007, ZA + .0215, .0205
        bars(1, sd, .0145, ZA + .001, size=(.0030, .0100))
        y0 = .0045
    else:
        ys, ye = .0400, -.0195
        pod((0, ys + .0035, ZA + .001), (0, ye - .0035, ZA + .001), [(0, .0245, .0205, .5), (1, .0245, .0205, .5)], "graphite", bevel=.0012)
        cs = [bit((.0016, .2, .02), (0, 0, ZA + .0265), "shell")] if False else []
        if tier == 3:                                  # openings show the titanium erector housing
            cs += [rounded([(.0365, ZA + .0110), (.0140, ZA + .0110), (.0140, ZA - .0010), (.0365, ZA - .0010)], .003, .2, "shell")]
            cs += [rounded([(-.0110, ZA + .0110), (-.0165, ZA + .0110), (-.0165, ZA - .0100), (-.0110, ZA - .0100)], .0022, .2, "shell")]
            cs += [capsule((sx * .0135, .0330, ZA + .0245), (sx * .0135, -.0125, ZA + .0245), (0, 0, 1), .0065, .02, .009, "shell") for sx in (-1, 1)]
        p = pod((0, ys, ZA + .001), (0, ye, ZA + .001), [(0, .0265, .0225, .42), (.10, .0285, .0245, .42), (.88, .0285, .0245, .42), (1, .0265, .0225, .42)], "shell", bevel=0)
        cut(p, *cs, bevel=.0014) if cs else finish(p, .0016)
        if tier == 3:
            pod((0, ys - .003, ZA + .001), (0, ye + .003, ZA + .001), [(0, .0225, .0195, .42), (1, .0225, .0195, .42)], "titan", bevel=0)
        y0, top, sd = .0030, ZA + .0252, .0285
        bars(tier, sd, .0345, ZA - (.0005 if tier == 2 else .0068), step=(0, -.0072 if tier == 2 else -.0068), size=(.0032, .0125 if tier == 2 else .0068))
        for sx in (-1, 1):
            led((sx * .0284, -.0135, ZA + (.0085 if tier == 2 else -.0125)), (sx, 0, 0), "led_green", .0011)
    # ---- turrets: up/down on top, sideways on the near side, focus on the far side
    tm = {1: "bare", 2: "anodized", 3: "titan"}[tier]
    k = .82 if tier == 1 else 1
    disc((0, y0, top + .0006), (0, 0, 1), .0142 * k, .0030, dark, seg=48, bevel=.0006)
    knob((0, y0, top + .0018), (0, 0, 1), .0122 * k, ZA + .0385 - top - .0018 if tier > 1 else .0110, tm)
    for sx in (-1, 1):
        disc((sx * (sd + .0004), y0, ZA + .001), (sx, 0, 0), .0122 * k, .0026, dark, seg=48, bevel=.0005)
        knob((sx * (sd + .0014), y0, ZA + .001), (sx, 0, 0), .0104 * k, .0370 - sd - .0014 if tier > 1 else .0090, tm)
    # ---- rings and mount
    for y in (ya, yb):
        scope_ring(y, r, tier, L=.0150 if tier == 1 else .0180)
    mount(tier, ya, yb, r)


def hood(f, y0, rb, m, notch):
    """Front cap of the scope: a deep hood with a stepped black throat; the coated lens sits well inside."""
    ro = rb + .0004
    cs = around(notch, f + .0055, f - .02, ro, .0100, .0052, math.pi / 8, m=m, z=ZA) if notch else []
    tring([(y0, rb - .0050), (y0, rb - .0010), (y0 - .0010, ro), (f + .0012, ro), (f, ro - .0012), (f, ro - .0032), (f + .0080, ro - .0042), (f + .0080, rb - .0050)], m, cuts=cs, bevel=.0007, seg=96)
    q, r, y = [], ro - .0034, f + .0030
    for k in range(4):                                 # steps that kill stray light
        q += [(y, r), (y + .0020, r)]
        y, r = y + .0020, r - .0009
    tring(q + [(y, r - .0006), (y + .002, r - .0006), (y + .002, ro - .0016), (f + .0035, ro - .0030)], "bore", bevel=0, seg=72)
    glassware(y + .0012, r, -1)


def mount(tier, ya, yb, r):
    """What carries the rings and grips the gun's rail."""
    m = {1: "bare", 2: "graphite", 3: "titan"}[tier]
    zt = ZA - r - .0010
    if tier == 1:                                      # two plain separate feet
        for y in (ya, yb):
            side(m, [(y + .0110, -.0040), (y + .0110, .0030), (y + .0065, .0075), (y + .0065, zt), (y - .0065, zt), (y - .0065, .0075), (y - .0110, .0030), (y - .0110, -.0040)], .029, ch=.0012, deep=.002, bevel=.0010)
            x = jaw(y, .0200, tier)
            bolt(y, -.0008, x)
            bolt(y, -.0008, x, s=1)
        return
    a, b = ya + .0200, yb - .0200
    o = [(a, -.0040), (a, .0040), (ya + .0095, .0105), (ya + .0080, zt), (ya - .0080, zt), (ya - .0125, .0098), (yb + .0125, .0098), (yb + .0080, zt), (yb - .0080, zt), (yb - .0095, .0105), (b, .0040), (b, -.0040)]
    if tier == 2:
        cs = [bit((.012, .0600, .0040), (sx * .0165, (ya + yb) / 2, .0032), m) for sx in (-1, 1)]
    else:                                              # truss: open triangles between the feet, holes in the feet
        u, v = ya - .0160, yb + .0160
        cs = [rounded([(u, .0070), (v, .0070), (v, -.0012), (u, -.0012)], .0016, .2, m)]
        L = (u - v) / 5
        for i in range(5):                             # diagonals, their ends let into both booms
            p, q = (u - i * L, u - (i + 1) * L)
            z = (-.0020, .0078) if i % 2 else (.0078, -.0020)
            beam((0, p, z[0]), (0, q, z[1]), (.0240, .0022), (.0240, .0022), m, bevel=.0003)
        cs += [kit.rod((-.1, y, .0125), (.1, y, .0125), .0042, m, seg=32) for y in (ya, yb)]
    side(m, o, .0280, cs, ch=.0014, deep=.0022, bevel=.0009)
    for y, d in ((ya, 1), (yb, 1)):
        x = jaw(y, .0240, tier)
        lever(y - .002, -.0010, x, .0250, "anodized" if tier == 2 else "titan", tier == 3)
        bolt(y - .002, -.0010, x, s=1)


# ------------------------------------------------------------------------------------------------ open sight
ZE = .034


def ears(tier, y, z0):
    """Two protecting wings, open at the top, curved round the same axis as the rear ring."""
    m = {1: "bare", 2: "graphite", 3: "shell"}[tier]
    y0, y1 = y + .0085, y - .0050
    ri, ro = .0150, .0188
    top = 32 if tier == 1 else 56
    for s in (-1, 1):
        A = [math.radians(-14 + (top + 14) * i / 14) for i in range(15)]
        o = [(.0156, z0)] + [(ro * math.cos(a), ZE + ro * math.sin(a)) for a in A] + [(ri * math.cos(a), ZE + ri * math.sin(a)) for a in reversed(A)] + [(.0112, z0)]
        p = kit.prism([(s * x, z) for x, z in o], y0 + .004 - y1, m, axis="y", at=(y0 + .004 + y1) / 2, bevel=0)
        # raked edges, so that the wings are broad at the foot and narrow at the tip
        h = .045 if tier > 1 else .043
        cs = [kit.prism([(y1 - .02, z0 + .007), (y1, z0 + .007), (y1 + .0050, h), (y1 + .0066, .06), (y1 - .02, .06)], .2, m, bevel=0),
              kit.prism([(y0 + .02, z0 + .009), (y0 + .004, z0 + .009), (y0, ZE - .006), (y0 - .0012, .06), (y0 + .02, .06)], .2, m, bevel=0)]
        if tier == 3:
            cs.append(rounded([(y0 - .0036, ZE + .0095), (y1 + .0072, ZE + .0095), (y1 + .0046, ZE - .0095), (y0 - .0020, ZE - .0095)], .0016, .2, m))
        cut(p, *cs, bevel=.0008)


def sight_open(tier):
    yf, yr = -.080, .0775
    X, W = .0150, .0290                                # inside of the clamps, width of the spine
    # ---- spine on the rail
    if tier == 1:
        zt = .0075
        cs = [capsule((s * W / 2, .030, .0002), (s * W / 2, -.028, .0002), (s, 0, 0), .0034, .01, .0012, "bare") for s in (-1, 1)]
        side("bare", [(.096, -.0040), (.096, .0045), (.093, zt), (.0610, zt), (.0560, .0040), (-.0560, .0040), (-.0610, zt), (-.0890, zt), (-.092, .0045), (-.092, -.0040)], W, cs, ch=.0012, deep=.002, bevel=.0010)
        bars(1, W / 2, .0905, .0018, size=(.0032, .0070))
    else:
        zt = .0130
        ends = [[(.0960, .0024), (.0960, .0095), (.0925, zt), (.0640, zt), (.0580, .0086), (.0580, .0024)], [(-.0580, .0024), (-.0580, .0086), (-.0640, zt), (-.0885, zt), (-.0920, .0095), (-.0920, .0024)]]
        if tier == 2:                                  # one long cover with a dark, dull sighting groove along the top
            side("graphite", [(.0950, -.0040), (.0950, .0050), (-.0910, .0050), (-.0910, -.0040)], W, ch=.0008, deep=.0012, bevel=.0008)
            g = capsule((0, .0480, .0090), (0, -.0480, .0090), (0, 0, 1), .0130, .02, .0034, "shell")
            side("shell", ends[0][:5] + ends[1][1:] , .0335, [g, slab("y", .0615, .0010), slab("y", -.0615, .0010)], ch=.0016, deep=.0030, bevel=.0009)
            for i in range(25):
                y = .0480 - i * .0040
                prism([(y + .0019, .0050), (y - .0014, .0074), (y - .0019, .0050)], .0118, "polymer", bevel=0)
        else:                                          # titanium truss between two white end blocks
            u, v = .0400, -.0380
            c = rounded([(u, .0072), (v, .0072), (v, -.0014), (u, -.0014)], .0016, .2, "titan")
            side("titan", [(.0950, -.0040), (.0950, .0060), (.0600, .0096), (-.0600, .0096), (-.0910, .0060), (-.0910, -.0040)], .0260, [c] + [capsule((0, y + .0062, .0096), (0, y - .0062, .0096), (0, 0, 1), .0125, .01, .0021 + .0010, "titan") for y in (.0295, .0010, -.0275)], ch=.0010, deep=.0016, bevel=.0008)
            L = (u - v) / 7
            for i in range(7):
                z = (-.0022, .0080) if i % 2 else (.0080, -.0022)
                beam((0, u - i * L, z[0]), (0, u - (i + 1) * L, z[1]), (.0225, .0020), (.0225, .0020), "titan", bevel=.0003)
            for o in ends:
                side("shell", o, .0335, ch=.0016, deep=.0030, bevel=.0009)
        bars(tier, .01675, .0905, .0072, step=(0, -.0062), size=(.0030, .0064))
        pins([(.0660, .0068), (-.0665, .0068), (-.0880, .0068)], .0163, .0017)
    ears(tier, yf, zt - .0042)
    front_post(tier, yf, zt)
    rear_ring(tier, yr, zt)
    for y in (.0480, -.0470):
        x = jaw(y, .0160, tier, x=X, t=.0040)
        bolt(y, -.0014, x, .0028)
        bolt(y, -.0014, x, .0028, s=1)


def front_post(tier, y, z0):
    m = {1: "bare", 2: "anodized", 3: "titan"}[tier]
    disc((0, y, z0 + .0010), (0, 0, 1), .0090, .0024, m, seg=40, bevel=.0005)
    # elevation wheel
    b = kit.lathe([(.0066, 0), (.0070, .0004), (.0070, .0030), (.0066, .0034)], (0, y, z0 + .0022), (0, 0, 1), m, seg=60)
    cs = []
    for k in range(20):
        a = TAU * k / 20
        u = V(math.cos(a), math.sin(a), 0)
        cs.append(kit.beam(V(0, y, z0) + u * .0098, V(0, y, z0 + .02) + u * .0098, (.0010, .0070), (.0010, .0070), m, up=u, bevel=0))
    cut(b, *cs, bevel=.0002)
    lathe([(.0040, 0), (.0040, .0046), (.0036, .0050), (.0032, .0050), (.0032, .0066), (.0029, .0069), (0, .0069)], (0, y, z0 + .0050), (0, 0, 1), "steel" if tier < 3 else "titan", seg=28)
    beam((0, y, z0 + .0112), (0, y, ZE), (.0030, .0044), (.0020, .0034), "polymer", up=(0, 1, 0), bevel=.0003)
    if tier > 1:
        disc((0, y + .0018, ZE - .0016), (0, 1, 0), .00075, .0010, "led_green", seg=12, bevel=0)


def rear_ring(tier, y, z0):
    m = {1: "bare", 2: "graphite", 3: "titan"}[tier]
    ro, ri = (.0150, .0112) if tier == 1 else (.0155, .0112)
    L = .0070 if tier == 1 else .0105
    cs = []
    if tier == 3:                                      # shallow pockets all round
        cs = slots(12, y + .0036, y - .0036, ro, .0052, .0016, math.pi / 12, m)
        for c in cs:
            c.data.transform(Matrix.Translation((0, 0, ZE)))
    tring([(y + L / 2, ri + .0010), (y + L / 2, ro - .0012), (y + L / 2 - .0012, ro), (y - L / 2 + .0012, ro), (y - L / 2, ro - .0012), (y - L / 2, ri + .0010), (y, ri)], m, z=ZE, cuts=cs, bevel=.0004, seg=72)
    # neck, dovetail slide and the side screw with its drum
    side(m, [(y + .0060, z0 - .002), (y + .0060, z0 + .0050), (y + .0036, ZE - ro + .0014), (y - .0036, ZE - ro + .0014), (y - .0060, z0 + .0050), (y - .0060, z0 - .002)], .0130, ch=.0008, deep=.0012, bevel=.0006)
    box((.0290, .0150, .0042), (0, y, z0 + .0016), "gunmetal" if tier < 3 else "titan", bevel=.0009)
    if tier > 1:                                       # drum that moves the ring sideways
        for k in (-1, 1):
            knob((k * .0135, y, z0 + .0052), (k, 0, 0), .0050, .0075, "anodized" if tier == 2 else "titan", 18)
    else:
        for k in (-1, 1):
            screw((k * .0142, y, z0 + .0016), (k, 0, 0), .0018)


PARTS = {f"halyard_magazine_long_{t}": (lambda t=t: magazine_long(t)) for t in (1, 2, 3)}
PARTS["halyard_magazine_heavy"] = magazine_heavy
PARTS.update({f"halyard_sight_magnified_{t}": (lambda t=t: sight_magnified(t)) for t in (1, 2, 3)})
PARTS.update({f"halyard_sight_open_{t}": (lambda t=t: sight_open(t)) for t in (1, 2, 3)})
