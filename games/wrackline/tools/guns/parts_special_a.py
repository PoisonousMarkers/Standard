"""Special magazines that change what their gun is for: the Gaff's light rounds, the Fid's ram rounds, the Bollard's crowd cassette."""
from parts_bodkin import at, mcap, sec
from parts_halyard_b import lips
from parts_kit import *  # noqa: F401,F403
from parts_kit import _slot
from parts_more import tri
from parts_scupper import tower, yokepins


def clean(new, old, **kw):
    """A turned piece is only a few pixels wide on the sheet: chips and dust would leave it ragged, so it has none."""
    R.LIB[new] = {**R.LIB[old], "wear": 0, "dust": 0, "streak": 0, **kw}


clean("rim", "shell")
clean("tip", "shell", rough=.62)
clean("bezel", "graphite")
clean("band", "titan", rough=.30)
clean("turnsteel", "steel")
clean("turnbrass", "brass")


clean("seam", "shell2")
clean("dark", "bore")
clean("primer", "copper")


def soften(ob, flat=3):
    """One normal to a point, led by the largest plane there (flat: how strongly): flats stay flat, bevels roll over. Where a
    point has several normals the baker misses the seam between them, and a ring a few pixels wide comes out ragged."""
    me = ob.data
    planes = [[] for _ in me.vertices]
    for f in me.polygons:
        for i in f.vertices:
            p = next((p for p in planes[i] if p[0].dot(f.normal) > .9995), None)
            if p:
                p[1] += f.area
            else:
                planes[i].append([f.normal.copy(), f.area])
    at = [sum((n * (a / max(b for _, b in q)) ** flat for n, a in q), Vector()).normalized() if q else V(0, 0, 1) for q in planes]
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.normals_split_custom_set([tuple(at[l.vertex_index]) for l in me.loops])
    return ob


def turn(pts, c, n, m, seg=32, flat=1):
    """Turned piece, open at the ends."""
    ob = lathe(pts, c, n, m, seg=seg, angle=180)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if len(f.verts) > 4], context="FACES")
    bm.to_mesh(ob.data)
    bm.free()
    return soften(ob, flat)


def trim(spots, n, pts, m, k=6):
    """Clean frame round a window with round corners: spots are the centres of the corners, pts (radius, height along n) from inside out."""
    n = Vector(n).normalized()
    c = [Vector(q) for q in spots]
    way = []
    for i, q in enumerate(c):
        a, b = (q - c[i - 1]).normalized().cross(n), (c[(i + 1) % len(c)] - q).normalized().cross(n)
        t = a.angle(b)
        if a.cross(b).dot(n) < 0:                           # listed the other way round
            return trim(spots[::-1], n, pts, m, k)
        if len(c) == 2:
            u = (q - c[i - 1]).normalized()
            way += [(q, a * math.cos(math.pi * e / k) + u * math.sin(math.pi * e / k)) for e in range(k + 1)]
        else:
            way += [(q, (a * math.sin(t * (1 - e / k)) + b * math.sin(t * e / k)) / math.sin(t)) for e in range(k + 1)]
    bm = bmesh.new()
    rows = [[bm.verts.new(q + d * r + n * h) for q, d in way] for r, h in pts]
    for x, y in zip(rows, rows[1:]):
        for i in range(len(way)):
            j = (i + 1) % len(way)
            bm.faces.new((x[i], x[j], y[j], y[i]))
    ob = kit._finish(bm, m, angle=180)
    # it is open behind: the face that looks along n says which way out is
    top = max(ob.data.polygons, key=lambda f: abs(f.normal.dot(n)) * f.area)
    if top.normal.dot(n) < 0:
        ob.data.flip_normals()
    return soften(ob, 1)


def bolt(c, n, r, m="gunmetal"):
    """Button head, cheap enough to be real."""
    turn([(r, -.1 * r), (r, .50 * r), (.78 * r, .76 * r), (0, .76 * r)], c, n, m, seg=10)


# ------------------------------------------------------------------------------------------------ Gaff
RAKE = .10                                                  # the sticks reach forward as they go down
STICKS = (-.0300, .0285)                                    # middle of each, at z 0


def gy(z, d=0.0):
    return d + RAKE * z


def raked(z0, z1, a, b):
    """Side outline of a piece between a (front) and b (back) from z0 down to z1."""
    return [(gy(z0, a), z0), (gy(z1, a), z1), (gy(z1, b), z1), (gy(z0, b), z0)]


def gaff_light():
    """Two slim sticks with a window of air between them, one web across it, seven small rounds close together in each."""
    lips(.038, -.043, .040, -.012, .030, "gunmetal", .0045)
    side("graphite", [(-.0465, -.0030), (-.0475, -.0140), (-.0430, -.0190), (.0390, -.0190), (.0440, -.0140), (.0440, -.0030)], .0420, ch=.0026, deep=.004, bevel=.0010)
    w, half, r, step, low = .0270, .0100, .0036, .0094, -.1080
    zs = [-.0340 - step * i for i in range(7)]
    for d in STICKS:
        a, b = (gy(zs[0], d), zs[0]), (gy(zs[-1], d), zs[-1])
        side("shell2", raked(-.0170, low, d - half, d + half), w, [_slot(*a, *b, 2 * r + .0026, m="shell2")], ch=.0028, deep=.0044, bevel=.0012)
        box((w * .55, 2 * r + .0026, zs[0] - zs[-1] + .0100), (0, (a[0] + b[0]) / 2, (a[1] + b[1]) / 2), "glass", rot=(-math.degrees(math.atan(RAKE)), 0, 0), bevel=0)
        for z in zs:                                        # heads on the right, pale blunt tips on the left
            x, q = w / 2 - .0016, V(0, gy(z, d), z)
            turn([(r, -.005), (r, -.0006), (r * .86, 0), (r * .5, 0), (r * .4, -.0004)], q - V(x, 0, 0), (-1, 0, 0), "turnbrass", 18)
            turn([(r * .52, -.0004), (r * .50, -.0002), (0, -.0002)], q - V(x, 0, 0), (-1, 0, 0), "turnsteel", 12)
            turn([(r, -.006), (r, -.0028), (r * .86, -.0022)], q + V(x, 0, 0), (1, 0, 0), "turnbrass", 18)
            turn([(r * .88, -.0030), (r * .88, -.0010), (r * .74, .0002), (r * .46, .0010), (0, .0013)], q + V(x, 0, 0), (1, 0, 0), "tip", 18)
        for s in (-1, 1):
            q = r + .0013
            trim([V(s * w / 2, *a), V(s * w / 2, *b)], (s, 0, 0), [(q - .0003, -.0050), (q - .0003, -.0002), (q + .0004, .0005), (q + .0013, .0005), (q + .0019, -.0002)], "seam", 8)
            bolt((s * w / 2, gy(-.1022, d), -.1022), (s, 0, 0), .0019)
    # one web across the gap, drawn in at the waist, with a hole through it
    m, zw = sum(STICKS) / 2, -.0640
    g = (STICKS[1] - STICKS[0]) / 2 - half + .0015
    o = [(g * t, .0066 + .0072 * abs(t) ** 2.4) for t in (-1, -.8, -.6, -.4, -.15, .15, .4, .6, .8, 1)]
    web = [(gy(zw + z, m + y), zw + z) for y, z in o + [(y, -z) for y, z in reversed(o)]]
    eye = V(0, gy(zw, m), zw)
    side("band", web, .0130, [kit.rod(eye - V(.05, 0, 0), eye + V(.05, 0, 0), .0040, "band", seg=24)], ch=.0016, deep=.0018, bevel=.0010)
    for e in (-1, 1):
        turn([(.0036, -.0066), (.0036, .0010), (.0042, .0017), (.0050, .0017), (.0057, .0008), (.0057, -.0004)], eye + V(e * .0065, 0, 0), (e, 0, 0), "bezel", 24)
    # the foot ties the ends together, with the loop that pulls it out
    f, e = STICKS[0] - half - .0022, STICKS[1] + half + .0022
    side("graphite", [(gy(low + .0025, f), low + .0025), (gy(low - .0055, f), low - .0055), (gy(low - .0115, f + .0070), low - .0115),
                      (gy(low - .0115, e - .0070), low - .0115), (gy(low - .0055, e), low - .0055), (gy(low + .0025, e), low + .0025)], w + .0046,
         [capsule((0, gy(low - .0045, m - .0200), low - .0045), (0, gy(low - .0045, m + .0200), low - .0045), (1, 0, 0), .0064, .1, .1)], ch=.0022, deep=.0034, bevel=.0010)


# ------------------------------------------------------------------------------------------------ Fid
def belt(b, n, r, z, w):
    """Driving band: a ring of its own round a round, with even bevels."""
    e = .0005
    turn([(r - .0014, z), (r - e, z), (r, z + e), (r, z + w - e), (r - e, z + w), (r - .0014, z + w), (r - .0014, z)], b, n, "band", 40)


def ram(c, r, L, whole=True):
    """A fat round along the magazine's sole: brass case, blunt steel ram with two driving bands and a flat, dished face."""
    n = V(0, -1, -.125).normalized()
    b, k = c - n * L / 2, L * .47
    turn([(0, .0014), (r * .40, .0014), (r * .42, 0), (r * .90, 0), (r, .0012), (r, .0040), (r * .86, .0052), (r * .86, .0078), (r * .98, .0094), (r * .98, k - .0008), (r * .92, k)], b, n, "turnbrass", 40, 3)
    turn([(r * .32, 0), (r * .32, -.0002), (r * .26, -.0006), (0, -.0006)], b + n * .0014, n, "primer", 20, 3)
    turn([(r * .88, k - .002), (r * .88, L - .0026), (r * .72, L), (r * .46, L), (r * .34, L - .0022), (0, L - .0022)], b, n, "turnsteel", 40, 3)
    if whole:
        for z in (k + .0045, k + .0125):
            belt(b, n, r * .98, z, .0042)


def feed(c, r, L):
    """What the window of the grip shows of the next round: case, band and ram, as fat as the shaft."""
    n = V(0, -1, -.125).normalized()
    b = c - n * L / 2
    turn([(r, 0), (r, L * .47), (r * .93, L * .49)], b, n, "turnbrass", 40)
    turn([(r * .90, L * .46), (r * .90, L)], b, n, "turnsteel", 40)
    belt(b, n, r, L * .53, .0040)


def fid_ram():
    """An anvil under the grip: three rams side by side, one whole on each flank, three noses in front and three heads behind."""
    s0, w = -.02, .0128
    hull([sec(-.004, w, .0205, .0045, .0020), sec(.0440, w, .0205, .0045, .0020, s=s0), sec(.0590, .0112, .0205, .0036, .0020, s=s0), sec(.0755, .0112, .0205, .0036, .0020, s=s0)], "parkerized",
         cuts=[mcap((.0057, .0080), (.0057, .0600), .0150, m="parkerized"), hull([sec(.001, .0110, .0185, .002), sec(.090, .0092, .0185, .002, s=s0)], "parkerized", bevel=0)], bevel=.0005)
    # behind the window of the grip: the next fat round on a lifter as wide as the shaft, dark behind them
    feed(at(.0045, .0525), .0106, .0330)
    hull([sec(-.0010, .0016, .0180, .001), sec(.0700, .0016, .0180, .001, s=s0)], "dark", bevel=0)
    for h0, h1 in ((.0010, .0125), (.0143, .0258), (.0276, .0396)):
        hull([sec(h0, .0098, .0165, .0020), sec(h0 + .0010, .0110, .0165, .0020), sec(h1 - .0010, .0110, .0165, .0020), sec(h1, .0098, .0165, .0020)], "band", bevel=.0008)
    # collar up against the grip, spreading into the block
    hull([sec(.0018, .0195, .0290, .005), sec(-.0010, .0215, .0310, .0055), sec(-.0040, .0215, .0310, .0055), sec(-.0075, .0300, .0340, .007)], "graphite", bevel=.0009)
    r, pitch, hc, W, DD, top, low = .0112, .0236, -.0250, .0400, .0400, -.0060, -.0440
    xs = (-pitch, 0, pitch)
    n = V(0, -1, -.125).normalized()
    bores = lambda m, k: [kit.rod(at(0, hc, x) + n * .08, at(0, hc, x) - n * .08, r + k, m, seg=40) for x in xs]  # noqa: E731
    win = lambda m: tri([tuple(at(d, h).yz) for d, h in ((-.0265, hc + .0108), (.0265, hc + .0108), (.0265, hc - .0108), (-.0265, hc - .0108))], .0040, m=m)  # noqa: E731
    k = .0034
    hull([sec(top + .0020, W - .0030, DD - .0030, .0030), sec(top - .0012, W, DD, .0036), sec(low, W, DD, .0036)], "shell2",
         cuts=[win("shell2"), *bores("shell2", .0007), hull([sec(top - .0035, W - k, DD - k, .0030), sec(low - .01, W - k, DD - k, .0030)], "shell2", bevel=0)], bevel=.0014)
    hull([sec(top - .0030, W - k - .0002, DD - .0050, .0024), sec(low + .001, W - k - .0002, DD - .0050, .0024)], "graphite", cuts=[win("graphite"), *bores("graphite", .0004)], bevel=0)
    for x in xs:
        ram(at(-.0030, hc, x), r, .0860, x != 0)
        for e in (-1, 1):                                   # steel collar round every bore
            q = at(0, hc, x) + n * e * (DD + .0004)
            turn([(r + .0002, -.0040), (r + .0002, .0009), (r + .0005, .0012), (r + .0008, .0012), (r + .0012, .0007), (r + .0012, -.0015)], q, n * e, "bezel", 40)
    hull([sec(low + .0020, W + .0005, DD + .0005, .0048), sec(low + .0004, W + .0022, DD + .0022, .0055), sec(low - .0050, W + .0022, DD + .0022, .0055)], "graphite", bevel=.0009)
    hull([sec(low - .0045, W, DD, .0050), sec(low - .0105, W, DD, .0050), sec(low - .0125, W - .0030, DD - .0030, .0044)], "rubber", bevel=.0012)
    for s in (-1, 1):
        trim([at(d, h, s * W) for d, h in ((-.0225, hc + .0068), (.0225, hc + .0068), (.0225, hc - .0068), (-.0225, hc - .0068))], (s, 0, 0),
             [(.0037, -.0050), (.0037, -.0002), (.0043, .0005), (.0052, .0005), (.0058, -.0002)], "seam")
        for d in (-.0310, .0310):
            for h in (hc + .0125, hc - .0125):
                bolt(at(d, h, s * W), (s, 0, 0), .0019)


# ------------------------------------------------------------------------------------------------ Bollard
def pellet(c, r, s):
    """The front of a small bright ball, looking out to side s."""
    bm = bmesh.new()
    n, rings = 9, [[bm.verts.new(c + V(s * r, 0, 0))]]
    for q in (math.radians(43), math.radians(88)):
        rings.append([bm.verts.new(c + V(s * r * math.cos(q), r * math.sin(q) * math.cos(TAU * k / n), r * math.sin(q) * math.sin(TAU * k / n))) for k in range(n)])
    for k in range(n):
        j = (k + 1) % n
        bm.faces.new((rings[0][0], rings[1][k], rings[1][j]))
        bm.faces.new((rings[1][k], rings[2][k], rings[2][j], rings[1][j]))
    ob = kit._finish(bm, "turnsteel", angle=80)
    if ob.data.polygons[0].normal.x * s < 0:
        ob.data.flip_normals()
    return ob


SEAT, FACE, RIM, WALL = .0420, .0470, .0178, .0023          # the plate, the shells' ends, their radius, the wall of the rim


def crowd_shell(y, z, s, spin):
    """Short fat shell sunk in a round seat, its end clear: nineteen balls packed behind an even cream rim."""
    c, d, e, i = V(0, y, z), V(s, 0, 0), .0006, RIM - WALL
    turn([(RIM + .0009, SEAT - .0060), (RIM + .0009, SEAT + .0006), (RIM + .0021, SEAT + .0006), (RIM + .0026, SEAT - .0002)], c, d, "bezel", 28, 0)
    turn([(RIM - .0002, SEAT - .0060), (RIM - .0002, SEAT + .0032)], c, d, "band", 28)
    turn([(i, FACE - .0070), (i, FACE - e), (i + e, FACE), (RIM - e, FACE), (RIM, FACE - e), (RIM, SEAT + .0027)], c, d, "rim", 28)
    disc(c + d * (FACE - .0064), d, i + .0003, .0010, "dark", seg=14, bevel=0)
    b = i / 5.2
    at_ = [(0, 0, 0)] + [(2 * b, TAU * k / 6, .0003) for k in range(6)] + [(q * b, TAU * k / 12, .0008) for k in range(12) for q in [4 if k % 2 == 0 else 2 * math.sqrt(3)]]
    for q, a, back in at_:
        pellet(c + V(s * (FACE - .0008 - b - back), q * math.cos(a + spin), q * math.sin(a + spin)), b * 1.03, s)


def bollard_crowd():
    """An open rack: five fat short shells sunk in each side, three over two, a bar along each row that holds them in."""
    tower(-.010)
    yokepins()
    step, ym, zt = .0412, -.0030, -.0312
    zb = zt - step * math.sqrt(3) / 2
    spots = [(ym + step * k, zt) for k in (-1, 0, 1)] + [(ym + step * k, zb) for k in (-.5, .5)]
    o = [(ym + .0655, -.0080), (ym + .0655, -.0420), (ym + .0440, -.0900), (ym - .0440, -.0900), (ym - .0655, -.0420), (ym - .0655, -.0080)]
    side("graphite", inset(o, .0030), .0560, ch=.003, deep=.004, bevel=.0010)
    for s in (-1, 1):
        side("shell2", o, .0140, [kit.rod((s * .01, y, z), (s * .09, y, z), RIM + .0016, "shell2", seg=32) for y, z in spots], ch=.0025, deep=.0030, bevel=.0012, at=s * (SEAT - .0070))
        for i, (y, z) in enumerate(spots):
            crowd_shell(y, z, s, .26 * i)
        for z0, z1, h, ys in ((-.0098, -.0152, .0585, (-.0545, 0, .0545)), (zb - .0160, zb - .0214, .0375, (-.0335, .0335))):
            side("bezel", [(ym + h - .0012, z0), (ym + h, z0 - .0012), (ym + h, z1 + .0012), (ym + h - .0012, z1), (ym - h + .0012, z1), (ym - h, z1 + .0012), (ym - h, z0 - .0012), (ym - h + .0012, z0)], .0090, ch=.0010, deep=.0012, bevel=.0008, at=s * .0448)
            for y in ys:
                bolt((s * .0493, ym + y, (z0 + z1) / 2), (s, 0, 0), .0016, "band")
        for y in (-.0585, .0585):
            bolt((s * SEAT, ym + y, -.0540), (s, 0, 0), .0021)
    side("rubber", [(ym + .0450, -.0880), (ym + .0430, -.0945), (ym - .0430, -.0945), (ym - .0450, -.0880)], .0800, ch=.0020, deep=.003, bevel=.0012)


PARTS = {"gaff_magazine_light": gaff_light, "fid_magazine_ram": fid_ram, "bollard_magazine_crowd": bollard_crowd}
OF = {"gaff_magazine_light": "gaff", "fid_magazine_ram": "fid", "bollard_magazine_crowd": "bollard"}
GUN = "gaff"
