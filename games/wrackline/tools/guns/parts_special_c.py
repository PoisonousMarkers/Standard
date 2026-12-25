"""Special parts: the Windlass's dart drum, the Donkey's hip brace, the Keelson's deep sight."""
import parts_halyard_b as HB
import parts_more_b
import parts_scupper_b
from parts_kit import *  # noqa: F401,F403
from parts_kit import _slot


# ------------------------------------------------------------------------------------------------ Windlass: dart drum
# Seen from the slot: receiver underside z -.020, front hand from y -.137 forward, trigger guard behind y .130.
CZ = -.0870                                             # the drum turns round this height, along the barrel
SIDES = [math.pi / 3 * k for k in range(6)]             # flats left and right, an edge on top and one below


def hexring(y, ap, c=.0050):
    """Hexagon across the drum's axis with cut corners; ap: from the middle to a flat."""
    R_ = ap / math.cos(math.pi / 6)
    P = [V(R_ * math.sin(a), y, CZ + R_ * math.cos(a)) for a in SIDES]
    out = []
    for i, p in enumerate(P):
        out += [p + (P[i - 1] - p).normalized() * c, p + (P[(i + 1) % 6] - p).normalized() * c]
    return out


def hexbar(m, secs, cuts=(), bevel=.0010):
    return hull([hexring(*s) for s in secs], m, bevel=bevel, cuts=cuts)


def plug(o, u, t, pts, up, down, m):
    """Cutter: outline pts (along y, along t) round o, from `up` above it to `down` below it along u."""
    bm = bmesh.new()
    q = [o + V(0, y, 0) + t * w for y, w in pts]
    lo, hi = [bm.verts.new(p - u * down) for p in q], [bm.verts.new(p + u * up) for p in q]
    bm.faces.new(lo)
    bm.faces.new(hi)
    n = len(q)
    for i in range(n):
        bm.faces.new((lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]))
    return kit._finish(bm, m)


def dart(tail, L, u, t):
    """Long finned needle pointing forward."""
    r = .0027
    lathe([(0, 0), (r * .8, 0), (r, .0015), (r, L - .030), (r * .72, L - .016), (r * .36, L - .005), (0, L)], tail, (0, -1, 0), "steel", seg=16, angle=40)
    for d in (u + t, u - t):
        d = d.normalized()
        beam(tail + V(0, -.0030, 0), tail + V(0, -.0190, 0), (.0011, .0118), (.0011, .0118), "shell", up=d, bevel=0)
        beam(tail + V(0, -.0188, 0), tail + V(0, -.0280, 0), (.0011, .0118), (.0011, .0050), "shell", up=d, bevel=0)


def windlass_magazine_dart():
    """A six-sided spindle that lies along the barrel. Behind each flat: one shot, three finned needles as long as a hand."""
    ap, c = .0520, V(0, 0, CZ)
    y0, y1 = .0790, -.0800                              # ends of the white housing
    norm = [V(math.cos(math.pi / 3 * k), 0, math.sin(math.pi / 3 * k)) for k in (0, 3, 4, 5)]      # the flats at the sides and below
    top = [V(math.cos(math.pi / 3 * k), 0, math.sin(math.pi / 3 * k)) for k in (1, 2)]
    way = lambda u: V(-u.z, 0, u.x)  # noqa: E731
    win = lambda g: [(.0660 - g, -.0150 + g), (.0660 - g, .0150 - g), (.0610 - g, .0200 - g), (-.0480 + g * .5, .0200 - g), (-.0700 + g, .0075 - g * .5), (-.0700 + g, -.0075 + g * .5), (-.0480 + g * .5, -.0200 + g), (.0610 - g, -.0200 + g)]  # noqa: E731
    cs = [hexbar("shell2", [(y0 + .01, ap - .0042), (y1 - .01, ap - .0042)], bevel=0)]
    cs += [plug(c + u * ap, u, way(u), win(0), .02, .010, "shell2") for u in norm]
    hexbar("shell2", [(y0, ap - .0010), (y0 - .0012, ap), (y1 + .0012, ap), (y1, ap - .0010)], cs, .0010)
    hexbar("graphite", [(y0 - .002, ap - .0040), (y1 + .002, ap - .0040)], [plug(c + u * ap, u, way(u), win(-.0012), .02, .0165, "graphite") for u in norm], .0008)
    for u in norm:
        t = way(u)
        o = c + u * (ap - .0088)
        for k in (-1, 0, 1):
            dart(o + t * k * .0122 + V(0, .0590 - (.0080 if k == 0 else 0), 0), .1150, u, t)
        beam(o + V(0, .0655, 0) - u * .0030, o + V(0, .0545, 0) - u * .0030, (.0370, .0100), (.0370, .0100), "brass", up=u, bevel=.0012)      # the foot of the shot
        beam(o + V(0, -.0040, 0) - u * .0032, o + V(0, -.0110, 0) - u * .0032, (.0390, .0082), (.0390, .0082), "polymer", up=u, bevel=.0014)     # the sabot that holds the three
    for u in top:                                       # closed flats above
        finish(capsule(c + u * ap + V(0, .055, 0) - way(u) * u.x * .02, c + u * ap + V(0, -.055, 0) - way(u) * u.x * .02, u, .0060, .0006, .003, "graphite"), .0004)
    # collars it turns in, and the tapered ends
    for s, y in ((1, y0), (-1, y1)):
        d = lambda k: y + s * k  # noqa: E731,B023
        hexbar("graphite", [(d(-.0070), ap + .0012), (d(-.0060), ap + .0026), (d(.0050), ap + .0026), (d(.0064), ap + .0012)], bevel=.0008)
        hexbar("graphite", [(d(.005), ap - .0040), (d(.0090), ap - .0040), (d(.0215), .0300, .0040)], bevel=.0016)
        hexbar("gunmetal", [(d(.0205), .0265, .0034), (d(.0235), .0265, .0034), (d(.0250), .0250, .0034)], bevel=.0006)
        for u in norm + top:
            screw(c + V(0, d(-.0005), 0) + u * (ap + .0024), u, .0032, "gunmetal")
            if u not in top:
                n = (u * .0125 + V(0, s * (ap - .034), 0)).normalized()
                screw(c + V(0, d(.0155), 0) + u * .0386, n, .0026, "gunmetal")
    # key at the back that winds it, needle bearing in front
    b = kit.lathe([(.0150, 0), (.0165, .0012), (.0165, .0060), (.0150, .0072), (.0070, .0072), (.0060, .0050), (0, .0050)], c + V(0, y0 + .0245, 0), (0, 1, 0), "steel", seg=48)
    cut(b, *[kit.rod(c + V(math.cos(a) * .0182, y0 + .02, math.sin(a) * .0182), c + V(math.cos(a) * .0182, y0 + .04, math.sin(a) * .0182), .0032, "steel", seg=16) for a in [TAU * k / 9 for k in range(9)]], bevel=.0006)
    lathe([(.0130, 0), (.0130, .0020), (.0090, .0040), (0, .0040)], c + V(0, y1 - .0245, 0), (0, -1, 0), "steel", seg=36)
    # what it hangs on: a long clamp under the receiver and a foot at each collar
    side("graphite", [(.0900, .004), (-.0880, .004), (-.0950, -.0060), (-.0900, -.0300), (-.0640, -.0300), (-.0560, -.0262), (.0560, -.0262), (.0640, -.0300), (.0880, -.0300), (.0950, -.0060)], .0860, ch=.006, deep=.009, bevel=.0026)
    for y in (y0 + .0010, y1 - .0010):
        side("graphite", [(y + .0055, -.0260), (y + .0055, -.0480), (y - .0055, -.0480), (y - .0055, -.0260)], .0560, ch=.0020, deep=.0120, bevel=.0012)
    pins([(.0760, -.0170), (-.0760, -.0170)], .0428, .0040)
    side("gunmetal", [(.0920, -.0060), (.1070, -.0100), (.1110, -.0230), (.1070, -.0250), (.1000, -.0160), (.0900, -.0140)], .0300, ch=.0012, deep=.0020, bevel=.0008)      # tab that lets it go


# ------------------------------------------------------------------------------------------------ Donkey: hip brace
def bow(x):
    """How far back the yoke stands at x: hollow towards the body."""
    return .1400 + .0310 * (x / .100) ** 2


def yoke(m, y0, y1, X, z0, z1, tip, r, cuts=(), n=14, bevel=.0014):
    """Curved plate: from y0 to y1 behind bow(), as far as |x| = X, its ends lower by tip."""
    rings = []
    for i in range(n + 1):
        x = X * (2 * i / n - 1)
        k = max(0, (abs(x) / X - .55) / .45) ** 2 * tip
        a, b, lo, hi = bow(x) + y0, bow(x) + y1, z0 + k, z1 - k
        rings.append([(x, a, lo + r), (x, a, hi - r), (x, a + r * .5, hi), (x, b - r * .5, hi), (x, b, hi - r), (x, b, lo + r), (x, b - r * .5, lo), (x, a + r * .5, lo)])
    return hull(rings, m, bevel=bevel, cuts=cuts)


def donkey_stock_brace():
    """No butt: two arms carry a wide padded yoke down to the hip, a stack of steel under them keeps the muzzle from rising."""
    # plate over both halves of the receiver's end (it is 138 mm high, from -.074 to .064), 8 mm into it, and a neck nearly as thick as the head
    chest = lambda y, w, lo, hi, k: [(x, y, z) for x, z in ((w - k, lo), (w, lo + k), (w, hi - k), (w - k, hi), (-w + k, hi), (-w, hi - k), (-w, lo + k), (-w + k, lo))]  # noqa: E731
    hull([chest(-.0080, .0340, -.0490, .0500, .0100), chest(.0070, .0340, -.0490, .0500, .0100), chest(.0088, .0322, -.0472, .0482, .0094)], "graphite", bevel=.0010)
    hull([chest(.0080, .0262, -.0300, .0420, .0100), chest(.0120, .0236, -.0220, .0400, .0090), chest(.0260, .0236, -.0220, .0400, .0090)], "graphite", bevel=.0012)
    hull([chest(.0168, .0256, -.0240, .0420, .0098), chest(.0208, .0256, -.0240, .0420, .0098)], "gunmetal", bevel=.0007)
    for s in (-1, 1):
        for z in (-.0390, .0400):
            screw((s * .0245, .0086, z), (0, 1, 0), .0046, "gunmetal")
    # head on the tube
    side("shell", [(.0240, -.0260), (.0240, .0410), (.0300, .0470), (.0660, .0470), (.0880, .0270), (.0880, -.0040), (.0700, -.0260)], .0580,
         [capsule((s * .0290, .0370, .0330), (s * .0290, .0580, .0330), (s, 0, 0), .0050, .01, .0016, "shell") for s in (-1, 1)], ch=.008, deep=.010, bevel=.0026)
    # arms: down, back and apart
    for s in (-1, 1):
        rings = []
        for x, y, z, w, h in ((.0330, .0420, .0060, .0060, .0165), (.0350, .0700, .0040, .0070, .0165), (.0480, .1080, -.0230, .0070, .0135), (.0600, .1500, -.0500, .0080, .0190)):
            e = .0035
            rings.append([(s * (x + a), y + b * .35, z + b) for a, b in ((-w, -h + e), (-w, h - e), (-w + e, h), (w - e, h), (w, h - e), (w, -h + e), (w - e, -h), (-w + e, -h))])
        hull(rings, "graphite", bevel=.0014)
        disc((s * .0400, .0570, .0060), (s, 0, 0), .0125, .0050, "steel", seg=40, bevel=.0010)
        hexbolt((s * .0420, .0570, .0060), (s, 0, 0), .0062, "gunmetal")
    # yoke: shell in front, a dark tray, a ribbed pad
    z0, z1 = -.1150, .0010
    sl = [capsule((s * .0905, .16, -.0740), (s * .0905, .16, -.0400), (0, 1, 0), .0070, .06, .06, "shell") for s in (-1, 1)]
    sl += [capsule((-.0230, bow(0) - .001, q), (.0230, bow(0) - .001, q), (0, -1, 0), .0060, .02, .0030, "shell") for q in (-.0300, -.0420)]
    yoke("shell", 0, .0110, .1020, z0, z1, .0190, .0040, sl)
    yoke("graphite", .0100, .0135, .0820, z0 + .003, z1 - .003, .0090, .0012, bevel=.0006)
    gr = [kit.box((.0046, .015, .2), (x, bow(x) + .0325, -.055), "rubber", bevel=0) for x in [.0145 * k for k in range(-5, 6)]]
    yoke("rubber", .0130, .0300, .0805, z0 + .004, z1 - .004, .0090, .0070, gr, bevel=.0014)
    for s in (-1, 1):
        for z in (-.0900, -.0130):
            screw((s * .0600, bow(.060) + .0004, z), (-s * .1, -1, 0), .0036, "gunmetal")
        box((.0230, .0060, .0500), (s * .0600, bow(.060) - .0006, -.0500), "graphite", bevel=.0014)
        led((s * .0292, .0700, .0180), (s, 0, 0), "led_green", .0013)
    # damper that holds the yoke down: cylinder, rod and spring between two forks, a pin through each
    z, ya, yb = -.0860, .0460, .1265
    side("graphite", [(.0300, -.0180), (.0680, -.0180), (.0590, -.0480), (.0590, -.0930), (.0530, -.1010), (.0370, -.1010), (.0320, -.0950)], .0360,
         [bit((.0150, .06, .0600), (0, .0460, -.1010), "graphite")], ch=.0030, deep=.0040, bevel=.0014)
    box((.0400, .0060, .0440), (0, bow(0) - .0010, z), "graphite", bevel=.0014)
    for s in (-1, 1):
        side("graphite", [(bow(0), z - .0150), (bow(0), z + .0150), (yb - .0040, z + .0100), (yb - .0100, z + .0050), (yb - .0100, z - .0050), (yb - .0040, z - .0100)], .0070, ch=.0010, deep=.0016, bevel=.0010, at=s * .0115)
        for q in (-.0170, .0170):
            screw((s * .0140, bow(0) - .0038, z + q), (0, -1, 0), .0028, "gunmetal")
    for y, w in ((ya, .0180), (yb, .0150)):
        rod((-w - .0010, y, z), (w + .0010, y, z), .0042, "steel", seg=24)
        for s in (-1, 1):
            disc((s * (w + .0012), y, z), (s, 0, 0), .0066, .0030, "steel", seg=32, bevel=.0007)
        lathe([(.0050, -.0068), (.0092, -.0068), (.0092, .0068), (.0050, .0068)], (0, y, z), (1, 0, 0), "gunmetal", seg=36)       # eye
    turned([(.0640, .0070), (.0530, .0070)], "gunmetal", z=z, bevel=0, seg=28)
    turned([(.0655, .0200), (.0645, .0212), (.0615, .0212), (.0605, .0200)], "gunmetal", z=z, bevel=.0004)       # fixed seat
    turned([(.0920, .0118), (.0905, .0132), (.0650, .0132)], "anodized", z=z, bevel=.0004, seg=48)                 # cylinder
    rod((0, .0900, z), (0, .1200, z), .0062, "chrome", seg=28)
    turned([(.1128, .0200), (.1118, .0212), (.1088, .0212), (.1078, .0200)], "gunmetal", z=z, bevel=.0004)       # seat on the rod
    parts_scupper_b.coil(.0652, .1080, z, .0178, .0027, 5.0, "steel", per=22, seg=8)


# ------------------------------------------------------------------------------------------------ Keelson: deep sight
AX = .0580                                              # both glasses on one line, so high above the rail


R.LIB["deepglass"] = dict(R.LIB["lensblue"], col="#10262F", film=520)
R.LIB["sky"] = dict(R.LIB["lensblue"], col="#3E6573", film=0)          # the sky in the coating
DOME = [(1, 0), (.84, .05), (.48, .115), (0, .140)]


def bulge(y, r, out, m, x=0.0, z=AX):
    lathe([(r * a, r * h) for a, h in DOME], (x, y, z), (0, out, 0), m, seg=64, angle=80)


def sky(y, r, x=0.0, z=AX):
    """What the front glass mirrors: a broad sickle above, a short faint one opposite. Lies on bulge(y, r, -1)."""
    def h(a):
        for (a0, h0), (a1, h1) in zip(DOME, DOME[1:]):
            if a >= a1:
                return h0 + (h1 - h0) * (a0 - a) / (a0 - a1)
    for mid, half, ra, wide in ((2.25, .80, .84, .20), (5.35, .42, .80, .06)):
        rings = []
        for i in range(17):
            t = i / 8 - 1
            g, w = mid + half * t, wide * (1 - t * t) + .004
            rings.append([(x + r * a * math.cos(g), y - r * h(a) - d, z + r * a * math.sin(g)) for a, d in ((ra, .0003), (ra - w, .0003), (ra - w, -.0004), (ra, -.0004))])
        hull(rings, "sky", bevel=0)


def octo(m, secs, cuts=(), bevel=.0014, z=AX):
    """Chamfered box along the sight; secs: (y, half width, half height, chamfer)."""
    return hull([[(x, y, z + q) for x, q in ((w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k), (-w + k, -h))] for y, w, h, k in secs], m, bevel=bevel, cuts=cuts)


def rangefinder():
    """Second, smaller eye: hangs at the lower left corner of the hood and looks out ahead of it."""
    x, z, h, k = -.0640, .0215, .0215, .0090
    o = lambda m, secs, cuts=(), bevel=.0012: hull([[(x + a, y, z + b) for a, b in ((w - c, -w), (w, -w + c), (w, w - c), (w - c, w), (-w + c, w), (-w, w - c), (-w, -w + c), (-w + c, -w))] for y, w, c in secs], m, bevel=bevel, cuts=cuts)  # noqa: E731
    f, r = -.2590, .0168
    hole = lambda m: kit.rod((x, f - .02, z), (x, -.2300, z), r + .0008, m, seg=48)  # noqa: E731
    o("graphite", [(-.1270, .0130, .0055), (-.1290, .0150, .0062), (-.1400, h - .0008, k)])
    o("shell", [(-.1390, h - .0012, k), (-.1402, h, k), (-.2180, h, k)], [capsule((x - h, -.1600, z), (x - h, -.1960, z), (-1, 0, 0), .0060, .01, .0016, "shell")])
    o("graphite", [(-.2176, h - .0010, k), (-.2200, h + .0014, k + .0005), (f + .0020, h + .0014, k + .0005), (f, h - .0006, k)], [hole("graphite")])
    lathe([(r - .0022, .0010), (r + .0014, .0010), (r + .0014, -.0006), (r - .0012, -.0006), (r - .0022, .0010)], (x, f, z), (0, 1, 0), "gunmetal", seg=48)
    lathe([(r + .0012, 0), (r + .0012, .0150), (r - .0030, .0150), (r - .0030, .0090), (r - .0014, .0090), (r - .0014, 0), (r + .0012, 0)], (x, f + .0008, z), (0, 1, 0), "bore", seg=48)
    bulge(f + .0115, r - .0024, -1, "deepglass", x, z)
    sky(f + .0115, r - .0024, x, z)
    for y in (-.1480, -.2090):
        screw((x - h, y, z), (-1, 0, 0), .0028, "gunmetal")
    # lead to the body
    rod((x, -.1290, z), (x, -.1190, z), .0062, "gunmetal", seg=24)
    g, n = V(-.0282, -.0800, AX - .0282), V(-1, 0, -1).normalized()      # gland on the slope under the grooves
    rod(g - n * .002, g + n * .0050, .0062, "gunmetal", seg=6)
    kit.cable([(x, -.1200, z), (x + .0005, -.1080, z), (x + .0070, -.0930, z - .0030), g + n * .0130 + V(0, -.0040, 0), g + n * .0030], .0034, "rubber", res=5)


def keelson_sight_deep():
    """A telescope folded into a sealed box: a front glass as wide as a hand, a prism housing, an eye cup."""
    f, b = -.2350, .1480
    ring_ = lambda pts, m, **k: HB.tring(pts, m, z=AX, **k)  # noqa: E731
    # ---- front: an eight-cornered hood round the big glass
    F, C_ = .0520, .0235
    bore = lambda y0, y1, r, m: kit.rod((0, y0, AX), (0, y1, AX), r, m, seg=72)  # noqa: E731
    cs = [bore(f - .02, -.1500, .0480, "shell")]
    cs += [capsule((0, -.1480, AX + F), (0, -.2040, AX + F), (0, 0, 1), .0220, .01, .0014, "shell")]
    octo("shell", [(-.1355, F - .0015, F - .0015, C_), (-.1370, F, F, C_), (-.2150, F, F, C_)], cs)
    octo("graphite", [(-.2146, F - .0012, F - .0012, C_), (-.2175, F + .0016, F + .0016, C_ + .0006), (f + .0025, F + .0016, F + .0016, C_ + .0006), (f, F - .0006, F - .0006, C_)], [bore(f - .02, -.20, .0474, "graphite")], .0012)
    q, r, y = [], .0458, f + .0050
    for k in range(2):                                  # steps that kill stray light
        q += [(y, r), (y + .0070, r)]
        y, r = y + .0070, r - .0022
    ring_(q + [(y, r - .0008), (y + .003, r - .0008), (y + .003, .0490), (f + .0050, .0490)], "bore", bevel=0, seg=72)
    ring_([(f + .0060, .0452), (f + .0060, .0490), (f - .0006, .0490), (f - .0014, .0482), (f - .0014, .0452)], "gunmetal", bevel=0, seg=72)      # ring that holds the glass, over the edge of the bore
    bulge(y + .0010, r, -1, "deepglass")
    sky(y + .0010, r)
    for s in (-1, 1):                                   # on the flats, well inside the outline
        for yy in (-.1480, -.2050):
            screw((s * F, yy, AX + .0190), (s, 0, 0), .0032, "gunmetal")
    rangefinder()
    # ---- neck between hood and body
    octo("graphite", [(-.0900, .0330, .0330, .0150), (-.1050, .0350, .0350, .0160), (-.1300, .0490, .0490, .0220), (-.1375, .0490, .0490, .0220)], bevel=.0016)
    # ---- body
    W = .0360
    cs = [capsule((s * W, -.0420, AX - .0130), (s * W, -.0800, AX - .0130), (s, 0, 0), .0050, .01, .0016, "shell") for s in (-1, 1)]
    cs += [capsule((s * W, -.0420, AX + z), (s * W, -.0800, AX + z), (s, 0, 0), .0050, .01, .0016, "shell") for s in (-1, 1) for z in (0, .0130)]
    octo("shell", [(.0290, W - .0012, W - .0012, .0150), (.0276, W, W, .0155), (-.0926, W, W, .0155), (-.0940, W - .0012, W - .0012, .0150)], cs)
    # ---- prism housing: a taller block with a leaning back, the fold inside it
    P = [(.0310, AX - .0385), (.0310, AX + .0420), (.0350, AX + .0460), (.0640, AX + .0460), (.0920, AX + .0270), (.0920, AX - .0300), (.0835, AX - .0385)]
    side("graphite", P, .0860, ch=.0080, deep=.0110, bevel=.0024)
    for s in (-1, 1):                                   # white cover, bolted on
        side("shell", [(.0390, AX - .0290), (.0390, AX + .0330), (.0430, AX + .0370), (.0610, AX + .0370), (.0830, AX + .0215), (.0830, AX - .0240), (.0780, AX - .0290)], .0050, ch=.0022, deep=.0022, bevel=.0010, at=s * .0436)
    pins([(.0445, AX - .0235), (.0445, AX + .0310), (.0775, AX - .0235)], .0458, .0031)
    # ---- eye end
    turned([(.0900, .0330), (.0990, .0330), (.1000, .0320)][::-1], "gunmetal", z=AX, bevel=.0006)
    knurl(.1135, .1000, .0325, "anodized", 24, z=AX)
    turned([(.1230, .0290), (.1120, .0290)], "graphite", z=AX, bevel=.0004)
    re = .0320
    q = [(b, re - .0040), (b - .0004, re)]
    for k in range(3):
        y = b - .0065 - k * .0065
        q += [(y + .0024, re + .0010), (y - .0012, re + .0010), (y - .0030, re - .0014)]
    ring_(q + [(.1215, re + .0006), (.1190, re - .0010), (.1190, re - .0060), (b - .012, re - .0060)], "rubber", bevel=.0005)
    ring_([(b - .0085, re - .0055), (b - .0085, re - .0085), (b - .0140, re - .0085), (b - .0140, re - .0055)], "bore", bevel=0)
    bulge(b - .0135, re - .0082, 1, "glass")
    # ---- drums: height on top, sideways and focus on the sides
    y = -.0080
    disc((0, y, AX + W + .0008), (0, 0, 1), .0205, .0040, "graphite", seg=56, bevel=.0008)
    HB.knob((0, y, AX + W + .0024), (0, 0, 1), .0175, .0150, "anodized", 26)
    for s in (-1, 1):
        disc((s * (W + .0006), y, AX), (s, 0, 0), .0190, .0036, "graphite", seg=56, bevel=.0008)
        if s < 0:
            HB.knob((s * (W + .0020), y, AX), (s, 0, 0), .0160, .0120, "anodized", 24)
        else:                                           # lid of the battery on the far side
            lathe([(.0160, 0), (.0160, .0050), (.0148, .0062), (0, .0062)], (W + .0020, y, AX), (1, 0, 0), "anodized", seg=48)
            box((.0024, .0230, .0040), (W + .0088, y, AX), "graphite", bevel=.0006)
        led((s * W, .0185, AX + .0130), (s, 0, 0), "led_green", .0013)
    # ---- mount: one long foot, two levers
    ya, yb = .0560, -.0560
    HB.mount(2, ya, yb, HB.ZA - .0010 - (AX - W + .0020))
    side("graphite", [(.0700, .0070), (.0720, AX - W + .0040), (-.0720, AX - W + .0040), (-.0700, .0070)], .0300, [_slot(.0300, .0145, -.0300, .0145, .0075, m="graphite")], ch=.0020, deep=.0040, bevel=.0012)


PARTS = {"windlass_magazine_dart": windlass_magazine_dart, "donkey_stock_brace": donkey_stock_brace, "keelson_sight_deep": keelson_sight_deep}
OF = {"windlass_magazine_dart": "windlass", "donkey_stock_brace": "donkey", "keelson_sight_deep": "keelson"}
GUN = "keelson"
