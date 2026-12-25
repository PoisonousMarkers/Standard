"""Style B: converted heavy industrial machinery. Demolition, dredging and mining plant, automated and armed."""
from real import *  # noqa: F401,F403
import real as R

paint("yel", "#95804A", under="#5F4C3E", wear=1.25, rough=.66, dust=.85, streak=1.0)
paint("yel2", "#857045", under="#564236", wear=1.35, rough=.70, dust=.8, streak=.8)
paint("primer", "#6E7170", under="#5B4436", wear=.8, rough=.72, dust=.7, streak=.7)
paint("darkpaint", "#2F3231", under="#6A5A4C", wear=.8, rough=.6, dust=.65, streak=.5)
paint("hazwhite", "#A9A69C", under="#6E6A62", wear=.8, rough=.65, dust=.6, streak=.7)
R.LIB["burned"] = dict(col="#4B4845", rough=.62, metal=.65, wear=.7, under="#8C8983", dust=.5, streak=.65, grain=.005, bump=.22, rv=.2)
R.LIB["wornsteel"] = dict(col="#7C7A76", rough=.4, metal=.95, dust=.4, streak=.45, grain=.006, bump=.12, rv=.25)
R.LIB["stack"] = dict(col="#46352C", rough=.85, metal=.2, dust=.4, streak=.7, grain=.006, bump=.35, rv=.15)
R.LIB["grease"] = dict(col="#0E0C0A", rough=.22, grain=.006, bump=.6, rv=.2)
R.LIB["weldm"] = dict(col="#5E5A55", rough=.5, metal=.85, dust=.25, rv=.2)
R.LIB["trackshoe"] = dict(col="#57504A", rough=.55, metal=.75, wear=.9, under="#A09C95", dust=.8, streak=.4, grain=.005, bump=.25, rv=.2)
R.LIB["scoured"] = dict(col="#6F6A62", rough=.42, metal=.9, wear=.5, under="#A7A39B", dust=.35, streak=.9, grain=.008, bump=.18, rv=.3)
# weapons: cleaner steels, heat-tinted tube
R.LIB["billet"] = dict(col="#5D6062", rough=.40, metal=.95, wear=.5, under="#A3A5A6", dust=.15, streak=.15, grain=.0012, bump=.06, rv=.18)
R.LIB["tube"] = dict(col="#3C3B3A", rough=.48, metal=.9, wear=.7, under="#8E8D8A", dust=.18, streak=.2, grain=.0012, bump=.08, rv=.2)
R.LIB["heatblue"] = dict(col="#2B313D", rough=.33, metal=1, wear=.3, under="#8D8D8D", dust=.1, rv=.18)
R.LIB["heatstraw"] = dict(col="#5C4B34", rough=.36, metal=1, wear=.3, under="#8D8D8D", dust=.1, rv=.18)
R.LIB["micarta"] = dict(col="#2C2620", rough=.75, wear=.25, under="#453A2E", dust=.2, streak=0, grain=.0006, bump=.25, rv=.12)
R.LIB["shellhull"] = dict(col="#2F3329", rough=.5, dust=.15, rv=.1)
R.LIB["casehead"] = dict(col="#75664A", rough=.45, metal=1, dust=.3, rv=.2)
R.LIB["tape"] = dict(col="#20211F", rough=.85, dust=.3, grain=.0008, bump=.35, rv=.1)

X, Y, Z = V(1, 0, 0), V(0, 1, 0), V(0, 0, 1)


# ------------------------------------------------------------------------------------------------ shop-floor helpers
def holes(ob, pts, axis, r, L, bevel=.002, seg=20):
    """Drill round holes through ob at pts, then bevel."""
    a = Vector(axis).normalized() * L / 2
    return cut(ob, *[rod(Vector(p) - a, Vector(p) + a, r, "steel", seg=seg) for p in pts], bevel=bevel)


def many(items, material, bevel=0.0):
    """Many oriented boxes in one mesh: items are (matrix, (sx, sy, sz))."""
    bm = bmesh.new()
    for m, s in items:
        bmesh.ops.create_cube(bm, size=1.0, matrix=m @ Matrix.Diagonal((*s, 1)))
    ob = kit._finish(bm, material)
    return finish(ob, bevel, seg=1) if bevel else ob


def pin(loc, axis, r, w, keeper=True):
    """Pivot pin: hardened bush, collar, keeper plate and grease nipple on each end."""
    c, a = Vector(loc), Vector(axis).normalized()
    disc(c, a, r, w, "wornsteel", seg=28)
    u = a.orthogonal().normalized()
    for s in (-1, 1):
        e = c + a * s * w / 2
        disc(e - a * s * r * .18, a, r * 1.55, r * .30, "burned", seg=32)
        if keeper:
            m = frame(e, e + a * s)
            many([(m @ Matrix.Translation((0, r * .9, r * .06)), (r * .75, r * 1.9, r * .14))], "steel", r * .03)
            hexbolt(m @ V(0, r * 1.5, r * .12), a * s, r=r * .22)
        lathe([(r * .13, 0), (r * .13, r * .12), (r * .07, r * .2), (r * .1, r * .28), (r * .04, r * .34)], e, a * s, "brass", seg=10)
    torus(c + a * w * .5, a, r * 1.18, r * .10, "grease", seg=24, rseg=6)
    torus(c - a * w * .5, a, r * 1.18, r * .10, "grease", seg=24, rseg=6)


def boltline(a, b, n, normal, r=.010, ends=True):
    a, b = Vector(a), Vector(b)
    for i in range(n):
        t = i / (n - 1) if ends else (i + .5) / n
        hexbolt(a.lerp(b, t), normal, r=r)


def boxsection(a, b, h1, h2, w, mat, t=.010, up=(0, 0, 1), gussets=True):
    """Fabricated boom section: two profiled side plates standing proud of top and bottom plates, welded on the seams."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    x = Vector((1, 0, 0))
    u = x.cross(d).normalized()
    if u.dot(Vector(up)) < 0:
        u = -u
    L = (b - a).length

    def pt(l, h):
        q = a + d * l + u * h
        return (q.y, q.z)
    prof = [pt(-h1 * .42, -h1 * .25), pt(0, -h1 * .52), pt(L * .35, -max(h1, h2) * .62), pt(L, -h2 * .52), pt(L + h2 * .42, -h2 * .25),
            pt(L + h2 * .42, h2 * .25), pt(L, h2 * .52), pt(L * .45, max(h1, h2) * .60), pt(0, h1 * .52), pt(-h1 * .42, h1 * .25)]
    for s in (-1, 1):
        prism(prof, t, mat, at=s * (w / 2), bevel=min(.002, t * .25))
        for l, h in ((0, h1), (L, h2)):                    # doubler plates round the pin bores
            disc(a + d * l + x * s * (w / 2 + t * .8), x, h * .40, t * .8, mat, seg=28)
            q = a + d * l + x * s * (w / 2 + t * .5)
            weld([q + (d * math.cos(k * math.pi / 8) + u * math.sin(k * math.pi / 8)) * h * .405 for k in range(17)], r=t * .28, material="weldm")
    k1, k2 = L * .12, L * .88
    for sg in (-1, 1):
        def edge(l):
            hm = max(h1, h2)
            if sg < 0:
                f = [(0, .52 * h1), (L * .35, .62 * hm), (L, .52 * h2)]
            else:
                f = [(0, .52 * h1), (L * .45, .60 * hm), (L, .52 * h2)]
            for (l0, e0), (l1, e1) in zip(f, f[1:]):
                if l <= l1:
                    return e0 + (e1 - e0) * (l - l0) / (l1 - l0)
            return f[-1][1]
        mid = L * (.35 if sg < 0 else .45)
        ls = [k1, mid, k2]
        for l0, l1 in zip(ls, ls[1:]):
            p, q = a + d * l0 + u * sg * (edge(l0) - t * 1.3), a + d * l1 + u * sg * (edge(l1) - t * 1.3)
            beam(p, q, (w - t, t), (w - t, t), mat, up=u, bevel=.001)
            for s in (-1, 1):
                o = x * s * (w / 2 - t * .6) + u * sg * t * .6
                weld([p + o, q + o], r=t * .32, material="weldm")
    return d, u


def clevis(loc, axis, direction, r, w, t, mat="yel", base=None):
    """Pair of lugs standing from a plate toward `direction`, with a pin through them."""
    c, a, d = Vector(loc), Vector(axis).normalized(), Vector(direction).normalized()
    L = base or r * 3
    for s in (-1, 1):
        o = a * s * (w / 2 + t / 2)
        beam(c + o - d * L, c + o, (t, r * 4.2), (t, r * 3.0), mat, up=a.cross(d), bevel=.001)
        disc(c + o, a, r * 1.5, t, mat, seg=28)
        q = c + o - d * L
        p = a.cross(d) * r * 2.0
        weld([q - p + a * s * t * .5, q + p + a * s * t * .5], r=t * .35, material="weldm")
    pin(c, a, r, w + t * 2.6)


def track(x, y0, y1, zlo, zhi, w, n, shoe=.012, grouser=.022, side=1, rollers=4, frame_mat="yel"):
    """Steel track: shoes with grousers on a link chain, toothed sprocket at the back, idler, rollers and side frame."""
    r = (zhi - zlo) / 2
    zc = (zhi + zlo) / 2
    ya, yb = y0 + r, y1 - r                     # wheel centres (front is y0)
    st = yb - ya
    per = 2 * st + 2 * math.pi * r

    def at(s):
        s %= per
        if s < st:
            return V(x, ya + s, zlo), Y, -Z
        s -= st
        if s < math.pi * r:
            a = s / r
            return V(x, yb + r * math.sin(a), zc - r * math.cos(a)), V(0, math.cos(a), math.sin(a)), V(0, math.sin(a), -math.cos(a))
        s -= math.pi * r
        if s < st:                               # sagging top run
            sag = -.10 * r * math.sin(math.pi * s / st)
            return V(x, yb - s, zhi + sag), -Y, Z
        s -= st
        a = s / r
        return V(x, ya - r * math.sin(a), zc + r * math.cos(a)), V(0, -math.cos(a), -math.sin(a)), V(0, -math.sin(a), math.cos(a))
    p = per / n
    shoes, grs, links, bolts = [], [], [], []
    for i in range(n):
        c, t, o = at((i + .3) * p)
        m = Matrix((X, t, X.cross(t))).transposed().to_4x4()
        if X.cross(t).dot(o) < 0:
            m = Matrix((-X, t, -X.cross(t))).transposed().to_4x4()
        m.translation = c - o * (shoe / 2 + grouser)
        T = Matrix.Translation
        shoes.append((m, (w, p * .90, shoe)))
        shoes.append((m @ T((0, p * .40, shoe * .35)), (w * .98, p * .16, shoe * .9)))
        grs.append((m @ T((0, -p * .30, shoe / 2 + grouser / 2)), (w, p * .11, grouser)))
        for sx in (-1, 1):
            links.append((m @ T((sx * w * .13, 0, -shoe * 1.6)), (w * .055, p * .98, shoe * 2.4)))
            links.append((m @ T((sx * w * .175, p * .25, -shoe * 1.6)), (w * .04, p * .5, shoe * 2.2)))
            for sy in (-.12, .20):
                bolts.append((m @ T((sx * w * .15, p * sy, shoe * .8)), (p * .11, p * .11, shoe * .6)))
    many(shoes, "trackshoe", shoe * .15)
    many(grs, "trackshoe", shoe * .15)
    many(links, "wornsteel")
    many(bolts, "wornsteel")
    ri = r - grouser - shoe * 3.0
    out = V(side, 0, 0)
    # sprocket
    c = V(x, yb, zc)
    disc(c, X, ri * .90, w * .16, "castiron", seg=48)
    teeth = 13
    many([(frame(c, c + V(0, math.cos(a), math.sin(a))) @ Matrix.Translation((0, 0, ri * .98)), (ri * .22, w * .10, ri * .26))
          for a in [2 * math.pi * k / teeth for k in range(teeth)]], "wornsteel", ri * .02)
    lathe([(ri * .62, 0), (ri * .62, w * .16), (ri * .55, w * .20), (ri * .50, w * .34), (ri * .42, w * .38), (0, w * .38)], c + out * w * .06, out, frame_mat, seg=40)
    ring_of(hexbolt, c + out * w * .22, out, ri * .585, 12, r=ri * .045)
    ring_of(hexbolt, c + out * w * .435, out, ri * .30, 6, r=ri * .04)
    # idler
    c = V(x, ya, zc)
    lathe([(ri * .30, -w * .16), (ri * .80, -w * .10), (ri * .98, -w * .14), (ri * .98, -w * .05), (ri * 1.06, -w * .04), (ri * 1.06, w * .04), (ri * .98, w * .05),
           (ri * .98, w * .14), (ri * .80, w * .10), (ri * .30, w * .16)], c, X, "castiron", seg=48)
    lathe([(ri * .32, 0), (ri * .32, w * .12), (ri * .22, w * .16), (0, w * .16)], c + out * w * .14, out, frame_mat, seg=28)
    ring_of(hexbolt, c + out * w * .27, out, ri * .24, 6, r=ri * .045)
    # frame and rollers
    fh = r * .62
    prof = [(ya + ri * .2, zc - fh * .55), (ya + ri * .2, zc + fh * .15), (ya + ri * 1.1, zc + fh * .52), (yb - ri * 1.05, zc + fh * .52), (yb - ri * 1.05, zc - fh * .55)]
    prism(prof, w * .50, frame_mat, at=x, bevel=.004)
    sx = x + side * (w * .25 + .006)
    pl = prism([(ya - ri * .15, zc - fh * .20), (ya - ri * .15, zc + fh * .20), (ya + ri * 1.15, zc + fh * .40), (yb - ri * 1.1, zc + fh * .40),
                (yb - ri * 1.1, zc - fh * .70), (ya + ri * .5, zc - fh * .70)], .012, frame_mat, at=sx, bevel=0)
    k = max(2, rollers - 1)
    holes(pl, [V(sx, ya + ri * 1.35 + (st - ri * 2.7) * i / (k - 1), zc + fh * .02) for i in range(k)], X, fh * .20, .1, bevel=.0015, seg=28)
    boltline((sx + side * .006, ya + ri * .5, zc - fh * .56), (sx + side * .006, yb - ri * 1.25, zc - fh * .56), rollers * 3, out, r=r * .035)
    for i in range(rollers):
        yy = ya + ri * .75 + (st - ri * 1.5) * i / (rollers - 1)
        zr = zlo + grouser + shoe * 3 + r * .20
        lathe([(r * .13, -w * .24), (r * .20, -w * .22), (r * .20, -w * .09), (r * .25, -w * .08), (r * .25, -w * .05), (r * .15, -w * .04), (r * .15, w * .04),
               (r * .25, w * .05), (r * .25, w * .08), (r * .20, w * .09), (r * .20, w * .22), (r * .13, w * .24)], (x, yy, zr), X, "castiron", seg=28)
        disc((x + side * w * .27, yy, zr), X, r * .11, w * .05, "wornsteel", seg=24)
    for i in (.33, .67):                         # carrier rollers under the top run
        yy = ya + st * i
        disc((x, yy, zhi - grouser - shoe * 3 - r * .16), X, r * .12, w * .40, "castiron", seg=24)
        beam((x, yy, zc + fh * .4), (x, yy, zhi - grouser - shoe * 3 - r * .16), (w * .06, r * .16), (w * .06, r * .12), frame_mat, up=Y)


def valveblock(loc, size, n, out=(0, 0, 1), along=(1, 0, 0), mat="billet"):
    """Machined manifold with screwed cartridges and solenoids; returns port points."""
    c, o, a = Vector(loc), Vector(out).normalized(), Vector(along).normalized()
    f = o.cross(a)
    L, W, H = size
    m = Matrix((a, f, o)).transposed().to_4x4()
    m.translation = c
    many([(m, (L, W, H))], mat, .002)
    ports = []
    for i in range(n):
        q = c + a * L * ((i + .5) / n - .5)
        top = q + o * H / 2
        lathe([(L / n * .30, 0), (L / n * .30, H * .18), (L / n * .22, H * .20), (L / n * .22, H * .75), (L / n * .16, H * .80)], top, o, "steel" if i % 2 else "gunmetal", seg=20)
        many([(Matrix.Translation(top + o * H * .48) @ m.to_3x3().to_4x4(), (L / n * .66, W * .55, H * .36))], "polymer", .001)
        for s in (-1, 1):
            p = q + f * s * W / 2
            rod(p, p + f * s * W * .16, L / n * .24, "steel", seg=6)
            ports.append(p + f * s * W * .16)
    for s in (-1, 1):
        for t in (-1, 1):
            screw(c + a * s * L * .44 + f * t * W * .38 + o * H / 2, o, r=min(L, W) * .05)
    return ports


def tubecage(pts, edges, r, material, joints=True):
    P = [Vector(p) for p in pts]
    for i, j in edges:
        rod(P[i], P[j], r, material, seg=14)
    if joints:
        for p in P:
            ball(p, r * 1.12, material, seg=12)


def worklamp(loc, direction, w=.09, h=.05, lit=False):
    c, d = Vector(loc), Vector(direction).normalized()
    m = frame(c, c + d)
    many([(m @ Matrix.Translation((0, 0, -h * .35)), (w, h, h * .7))], "darkpaint", .003)
    for i in range(6):
        many([(m @ Matrix.Translation(((i / 5 - .5) * w * .9, 0, -h * .85)), (w * .04, h * .9, h * .4))], "darkpaint")
    many([(m @ Matrix.Translation((0, 0, .001)), (w * .88, h * .76, .003))], "glass")
    for i in range(4):
        q = m @ V((i / 3 - .5) * w * .62, 0, .0028)
        disc(q, d, h * .20, .002, "led_white" if lit else "chrome", seg=16, bevel=0)


# ------------------------------------------------------------------------------------------------ autocannon
def cannon(o, L, r, cal, scale=1.0, mat="burned"):
    """Shrouded gun pointing -Y with its trunnion at o: receiver, slotted jacket, fluted barrel and brake."""
    o = Vector(o)
    s = scale
    b = box((.15 * s, .42 * s, .17 * s), o + V(0, .02 * s, 0), mat, bevel=0)
    cs = [box((.04 * s, .20 * s, .03 * s), o + V(sx * .08 * s, .02 * s, .035 * s), mat, bevel=0) for sx in (-1, 1)]
    cs += [box((.03 * s, .16 * s, .045 * s), o + V(sx * .08 * s, .05 * s, -.045 * s), mat, bevel=0) for sx in (-1, 1)]
    cut(b, *cs, bevel=.003 * s)
    box((.165 * s, .06 * s, .185 * s), o + V(0, -.17 * s, 0), mat, bevel=.004 * s)
    box((.13 * s, .30 * s, .022 * s), o + V(0, .03 * s, .095 * s), "darkpaint", bevel=.003 * s)
    for sx in (-1, 1):
        for i in range(5):
            screw(o + V(sx * .052 * s, (-.10 + i * .065) * s, .106 * s), Z, r=.0055 * s)
        for z in (-.065, .065):
            hexbolt(o + V(sx * .083 * s, -.17 * s, z * s), (sx, 0, 0), r=.011 * s)
    lathe([(.070 * s, 0), (.070 * s, .05 * s), (.055 * s, .07 * s), (.055 * s, .12 * s), (.035 * s, .13 * s)], o + V(0, .23 * s, 0), Y, "gunmetal", seg=28)
    # perforated jacket
    y0, jl = o.y - .20 * s, L * .52
    j = lathe([(r, 0), (r, jl), (r * .80, jl), (r * .80, 0), (r, 0)], (o.x, y0, o.z), -Y, mat, seg=40)
    pts = []
    n = max(4, int(jl / (r * 1.25)))
    cutters = []
    for i in range(n):
        for k in range(3):
            a = math.pi * k / 3 + (i % 2) * math.pi / 6
            c = V(o.x, y0 - jl * (i + .6) / (n + .2), o.z)
            u = V(math.cos(a), 0, math.sin(a)) * r * 1.4
            cutters.append(rod(c - u, c + u, r * .27, mat, seg=14))
    cut(j, *cutters, bevel=.001 * s)
    for q in (0, jl * .985):
        lathe([(r * 1.12, -.012 * s), (r * 1.12, .012 * s), (r * .6, .012 * s), (r * .6, -.012 * s), (r * 1.12, -.012 * s)], (o.x, y0 - q, o.z), -Y, "wornsteel", seg=36)
        ring_of(screw, V(o.x, y0 - q - .012 * s, o.z), -Y, r * .92, 6, r=.0045 * s)
    lathe([(cal * 2.2, 0), (cal * 2.1, L * .50), (cal * 1.7, L * .56), (cal * 1.55, L * .86)], (o.x, y0, o.z), -Y, "gunmetal", seg=32)
    m = lathe([(cal * 1.6, 0), (cal * 2.6, cal * .8), (cal * 2.6, L * .14), (cal * 2.2, L * .15), (cal * .95, L * .15), (cal * .95, L * .02), (cal * 1.6, 0)], (o.x, y0 - L * .85, o.z), -Y, "gunmetal", seg=32)
    cut(m, *[box((cal * 8, cal * 1.1, cal * 1.7), (o.x, y0 - L * (.90 + i * .034), o.z), "gunmetal", bevel=0) for i in range(3)], bevel=.001 * s)
    return y0 - L


# ------------------------------------------------------------------------------------------------ fighter
def fighter():
    """Demolition robot with a gun on the boom instead of a breaker."""
    part("undercarriage")
    for s in (-1, 1):
        track(s * .235, -.56, .56, .0, .30, .17, 34, shoe=.009, grouser=.012, side=s, rollers=4, frame_mat="darkpaint")
    b = box((.30, .86, .20), (0, 0, .25), "yel", bevel=0)
    cut(b, *[box((.4, .12, .07), (0, y, .20), "yel", bevel=0) for y in (-.26, 0, .26)], bevel=.003)
    for y in (-.44, .44):
        box((.52, .10, .18), (0, y, .30), "yel", bevel=.004)
        box((.54, .014, .22), (0, y * 1.13, .30), "burned", bevel=.002)
        boltline((-.22, y * 1.14 + math.copysign(.004, y), .39), (.22, y * 1.14 + math.copysign(.004, y), .39), 7, (0, y, 0), r=.009)
        weld([(-.25, y + math.copysign(.053, y), .215), (.25, y + math.copysign(.053, y), .215)], r=.005, material="weldm")
    # outriggers
    for sx in (-1, 1):
        for sy in (-1, 1):
            part("outrigger_%s%s" % ("LR"[sx < 0], "FB"[sy > 0]))
            u = V(sx * .60, sy * .80, 0).normalized()
            t = Z.cross(u)
            h = V(sx * .24, sy * .50, .335)
            tip = h + u * .50 + V(0, 0, -.215)
            clevis(h, t, u * -1, .017, .070, .014, "yel", base=.05)
            clevis(h, t, u, .017, .035, .012, "yel", base=.0)
            d = (tip - h).normalized()
            up = t.cross(d)
            up = up if up.z > 0 else -up
            mid = h.lerp(tip, .5) + up * .030
            for a, q, h0, h1 in ((h, mid, .075, .100), (mid, tip, .100, .060)):
                for s in (-1, 1):
                    beam(a + t * s * .028, q + t * s * .028, (.010, h0), (.010, h1), "yel", up=up, bevel=.0015)
                beam(a + up * h0 * .42, q + up * h1 * .42, (.050, .009), (.050, .009), "yel", up=up, bevel=.001)
                beam(a - up * h0 * .42, q - up * h1 * .42, (.050, .009), (.050, .009), "yel", up=up, bevel=.001)
                for s in (-1, 1):
                    weld([a + up * h0 * .47 + t * s * .026, q + up * h1 * .47 + t * s * .026], r=.0032, material="weldm")
            disc(mid, t, .030, .074, "wornsteel")
            top = V(sx * .185, sy * .455, .50)
            clevis(top, t, Z, .012, .034, .010, "yel", base=.06)
            lug = h.lerp(tip, .62) + up * .092
            clevis(lug, t, up, .011, .034, .009, "yel", base=.05)
            p1, p2 = cylinder(top, lug, .023, split=.60)
            hose([p1, p1 + V(-sx * .03, -sy * .02, .06), V(sx * .12, sy * .36, .47), V(sx * .08, sy * .28, .40)], .0065)
            hose([p2, p2 + V(-sx * .01, -sy * .01, .06), V(sx * .13, sy * .37, .50), V(sx * .06, sy * .28, .41)], .0065)
            # pad
            foot = V(tip.x, tip.y, 0)
            ball(tip, .026, "wornsteel")
            lathe([(.085, 0), (.090, .010), (.085, .022), (.050, .034), (.034, .060), (.030, .085)], foot, Z, "burned", seg=32, angle=25)
            lathe([(.092, 0), (.092, .012), (.080, .012)], foot, Z, "rubber", seg=32)
            many([(Matrix.Translation(foot + V(math.cos(a) * .055, math.sin(a) * .055, .035)) @ Matrix.Rotation(a, 4, "Z"), (.055, .006, .040))
                  for a in [k * math.pi / 3 for k in range(6)]], "burned", .001)
    # slew ring
    part("slew")
    lathe([(.205, .35), (.205, .385), (.19, .385), (.19, .40), (.215, .40), (.215, .43), (.10, .43)], (0, 0, 0), Z, "wornsteel", seg=64, angle=20)
    many([(Matrix.Rotation(2 * math.pi * k / 60, 4, "Z") @ Matrix.Translation((.207, 0, .366)), (.012, .010, .028)) for k in range(60)], "grease")
    ring_of(hexbolt, V(0, 0, .43), Z, .20, 20, r=.007)
    # turret: base plate, power pack, tank, counterweight
    part("turret")
    pl = prism([(-.27, -.30), (.27, -.30), (.29, -.12), (.29, .40), (.20, .47), (-.20, .47), (-.29, .40), (-.29, -.12)], .022, "burned", axis="z", at=.447, bevel=0)
    holes(pl, [(sx * .255, y, .447) for sx in (-1, 1) for y in (-.05, .10, .25)], Z, .012, .1, bevel=.002)
    # power pack housing (rear)
    hb = prism([(.06, .458), (.06, .80), (.12, .86), (.36, .86), (.45, .78), (.45, .458)], .34, "yel", at=.055, bevel=0)
    cut(hb, box((.05, .26, .20), (.225, .25, .64), "yel", bevel=0),         box((.18, .05, .22), (.055, .45, .62), "yel", bevel=0), bevel=.004)
    grille((.224, .25, .64), .24, .18, 7, normal=(1, 0, 0), depth=.022)
    grille((.055, .449, .62), .165, .20, 8, normal=(0, 1, 0), depth=.022, material="darkpaint")
    for y in (.085, .415):
        for z in (.49, .74):
            hexbolt((.2255, y, z), (1, 0, 0), r=.007)
    for x in (-.085,):
        rod((x, .16, .868), (x, .30, .868), .007, "wornsteel", seg=10)
        for y in (.16, .30):
            rod((x, y, .855), (x, y, .868), .007, "wornsteel", seg=10)
    for z in (.50, .56, .74):
        box((.012, .02, .035), (.229, .30, z), "steel", bevel=.001)
    stencil("DANGER  HIGH PRESSURE OIL", (.2262, .25, .775), .014, "darkpaint", normal=(1, 0, 0))
    # hydraulic tank (left of picture): welded cylinder with straps, sight glass, filler and return filter
    c = V(-.205, .26, .66)
    lathe([(.0, -.205), (.060, -.200), (.088, -.180), (.092, -.165), (.092, .165), (.088, .180), (.060, .200), (0, .205)], c, Y, "primer", seg=48)
    for y in (-.11, .11):
        lathe([(.0925, -.014), (.0965, -.014), (.0965, .014), (.0925, .014), (.0925, -.014)], c + Y * y, Y, "steel", seg=48)
        box((.022, .034, .030), c + V(-.030, y, .098), "steel", bevel=.002)
        rod(c + V(-.055, y, .100), c + V(-.005, y, .100), .005, "steel", seg=8)
        prism([(-.29, .458), (-.115, .458), (-.115, .60), (-.16, .578), (-.205, .566), (-.25, .578), (-.29, .60)], .014, "burned", axis="y", at=c.y + y, bevel=.002)
    weld([c + V(.0925 * math.cos(a), -.166, .0925 * math.sin(a)) for a in [k * math.pi / 14 for k in range(29)]], r=.0035, material="weldm")
    lathe([(.026, 0), (.026, .018), (.034, .018), (.034, .044), (.030, .048)], c + V(-.02, -.04, .088), Z, "darkpaint", seg=24)
    lathe([(.030, 0), (.034, .006), (.034, .075), (.030, .085), (.018, .088)], c + V(.0, .045, .088), Z, "polymer", seg=24)
    many([(Matrix.Translation(c + V(-.0935, .03, .0)), (.010, .020, .085))], "steel", .002)
    many([(Matrix.Translation(c + V(-.099, .03, .0)), (.004, .010, .066))], "glass")
    stencil("HYD OIL 46", c + V(-.0945, -.055, .012), .017, "darkpaint", normal=(-1, 0, 0))
    # counterweight
    cw = prism([(-.24, .458), (-.24, .72), (-.18, .78), (.18, .78), (.24, .72), (.24, .458)], .085, "burned", axis="y", at=.50, bevel=0)
    cut(cw, *[rod((x, .40, .69), (x, .60, .69), .020, "burned") for x in (-.13, .13)], bevel=.006)
    box((.12, .05, .04), (0, .553, .52), "wornsteel", bevel=.004)
    disc((0, .585, .52), X, .028, .05, "wornsteel")
    stencil("620 KG", (0, .5435, .60), .030, "hazwhite", normal=(0, 1, 0))
    # manifold and hoses at the front right
    ports = valveblock((.19, -.06, .515), (.18, .07, .065), 5, along=(0, 1, 0))
    for i, p in enumerate(ports):
        if p.x < .19:
            hose([p, p + V(-.045, 0, .02), V(.085, -.10 + .02 * i, .60 + .012 * i), V(.075, -.16, .72 + .01 * i), V(.066, -.14 + .008 * i, .86)], .0068)
        else:
            hose([p, p + V(.035, 0, .012), V(.268, .03 + .01 * i, .52 + .01 * i), V(.24, .09, .50 + .008 * i)], .0068)
    # boom foot
    A, B, Cc = V(0, -.16, .60), V(0, .05, 1.18), V(0, -.40, 1.36)
    part("boom")
    for s in (-1, 1):
        pr = prism([(-.30, .458), (-.24, .60), (-.18, .665), (-.12, .660), (-.02, .56), (.04, .458)], .020, "yel", at=s * .083, bevel=0)
        holes(pr, [(s * .083, -.06, .505)], X, .020, .1, bevel=.002)
        weld([(s * .095, -.29, .461), (s * .095, .03, .461)], r=.005, material="weldm")
        disc((s * .096, A.y, A.z), X, .046, .012, "yel", seg=32)
    pin(A, X, .024, .235)
    boxsection(A, B, .125, .115, .115, "yel", t=.011, up=(0, -1, 0))
    part("arm")
    for s in (-1, 1):
        disc(B + X * s * .072, X, .045, .018, "yel2")
    pin(B, X, .021, .195)
    # knuckle section: narrower, sits between the first section's cheeks at the elbow
    boxsection(B, Cc, .105, .090, .080, "yel2", t=.010)
    # rams
    lift_a, lift_b = V(0, -.30, .53), A.lerp(B, .52) + V(0, -.105, .035)
    for s in (-1, 1):
        prism([(-.33, .458), (-.33, .53), (-.30, .565), (-.265, .53), (-.265, .458)], .012, "yel", at=s * .030, bevel=.0015)
    pin(lift_a, X, .013, .085)
    clevis(lift_b, X, V(0, -.95, .3), .013, .042, .011, "yel", base=.055)
    p1, p2 = cylinder(lift_a, lift_b, .031, split=.62, barrel="yel2")
    hose([p1, p1 + V(.05, .0, .03), V(.10, -.22, .60), V(.15, -.10, .56)], .0068)
    hose([p2, p2 + V(.05, .01, .05), V(.095, -.12, .85), V(.090, -.12, .68), V(.15, -.06, .57)], .0068)
    fold_a, fold_b = A.lerp(B, .42) + V(0, .100, -.035), B + V(0, .115, .045)
    clevis(fold_a, X, V(0, .95, -.3), .013, .042, .011, "yel", base=.055)
    for s in (-1, 1):
        prism([(B.y + a, B.z + b) for a, b in ((-.04, -.035), (.055, .022), (.080, .045), (.065, .075), (.035, .07), (-.06, .05))], .012, "yel2", at=s * .032, bevel=.0015)
    pin(fold_b, X, .012, .090)
    p1, p2 = cylinder(fold_a, fold_b, .027, split=.60, barrel="yel2")
    hose([p2, p2 + V(.05, .03, .0), V(.085, .10, .96), V(.080, .02, .84), V(.075, -.06, .72)], .0062)
    # service lines clipped along the boom
    for k, xx in enumerate((-.082, -.096, -.110)):
        cable([V(xx + .01, -.02, .47), V(xx, -.16, .64), A.lerp(B, .35) + V(xx, .0, 0), A.lerp(B, .72) + V(xx, .01 * k, 0), B + V(xx, .03 - .012 * k, .10),
               B.lerp(Cc, .35) + V(xx * .82, 0, .05 - .012 * k), B.lerp(Cc, .8) + V(xx * .72, 0, .02 - .01 * k), Cc + V(xx * .7, -.02, .06)], .0068, "cablejacket", res=8)
    for f in (.30, .55, .78):
        q = A.lerp(B, f) + V(-.082, .005, 0)
        many([(frame(q, q + (B - A)), (.050, .040, .016))], "steel", .001)
    # gun cradle
    part("gun")
    g = Cc + V(0, -.03, .02)
    for s in (-1, 1):
        ck = prism([(g.y + .17, g.z - .07), (g.y + .12, g.z + .17), (g.y - .16, g.z + .17), (g.y - .20, g.z + .10), (g.y - .05, g.z - .075)], .012, "yel2", at=s * .097, bevel=0)
        holes(ck, [(s * .097, g.y + .04, g.z + .02), (s * .097, g.y - .09, g.z + .075)], X, .020, .06, bevel=.0015)
        boltline((s * .104, g.y + .09, g.z + .150), (s * .104, g.y - .14, g.z + .150), 5, (s, 0, 0), r=.007)
    pin(Cc, X, .018, .225)
    gz = g.z + .125
    gy = g.y - .02
    muz = cannon((0, gy, gz), 1.12, .052, .017, scale=1.12)
    for s in (-1, 1):
        disc((s * .088, gy - .02, gz), X, .028, .035, "wornsteel")
    # drum magazine under the left of the receiver, with feed chute
    d = V(-.222, gy + .04, gz - .035)
    lathe([(.100, -.095), (.108, -.088), (.108, -.060), (.104, -.056), (.104, .056), (.108, .060), (.108, .088), (.100, .095)], d, Y, "primer", seg=48, angle=25)
    ring_of(screw, d - Y * .095, -Y, .085, 10, r=.0045)
    disc(d - Y * .100, Y, .040, .014, "darkpaint")
    ring_of(hexbolt, d - Y * .107, -Y, .025, 4, r=.005)
    many([(Matrix.Translation(d) @ Matrix.Rotation(k * math.pi / 5, 4, "Y") @ Matrix.Translation((.104, 0, 0)), (.008, .110, .010)) for k in range(10)], "primer", .001)
    many([(Matrix.Translation((-.112 - i * .012, gy + .04, gz + .040 + .022 * math.sin(i * .42))) @ Matrix.Rotation(-.12 * i, 4, "Y"), (.010, .100, .050)) for i in range(9)], "burned", .001)
    stencil("30 x 113  120 RDS", d + V(-.1045, 0, .0), .013, "hazwhite", normal=(-1, 0, 0))
    # recoil ram beside the gun
    cylinder((.125, gy + .15, gz - .02), (.125, gy - .24, gz - .02), .017, split=.55)
    for y in (gy + .15, gy - .24):
        box((.05, .022, .03), (.105, y, gz - .02), "burned", bevel=.002)
    # sensor cage on the gun cradle
    part("sensors")
    q = V(-.20, .47, 1.16)
    box((.17, .17, .012), q + V(0, 0, -.018), "burned", bevel=.002)
    boltline(q + V(-.07, -.07, -.012), q + V(.07, -.07, -.012), 2, Z, r=.006)
    boltline(q + V(-.07, .07, -.012), q + V(.07, .07, -.012), 2, Z, r=.006)
    box((.075, .085, .070), q + V(-.030, 0, .028), "darkpaint", bevel=.003)
    optic(q + V(-.030, -.055, .030), (0, -1, 0), .023)
    lathe([(.030, 0), (.030, .016), (.028, .018), (.028, .046), (.030, .048), (.030, .058), (.026, .062)], q + V(.045, 0, -.010), Z, "anodized", seg=36)
    lathe([(.0285, .019), (.0285, .045)], q + V(.045, 0, -.010), Z, "glass", seg=36)
    disc(q + V(-.055, -.044, .058), Y, .003, .004, "led_red", seg=10, bevel=0)
    w, dd, hh = .092, .092, .108
    P = [q + V(sx * w, sy * dd, z) for z in (-.012, hh) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    tubecage(P, [(4, 5), (5, 6), (6, 7), (7, 4), (0, 4), (1, 5), (2, 6), (3, 7)], .0062, "yel2")
    for f in (.33, .66):
        rod(P[4].lerp(P[5], f), P[7].lerp(P[6], f), .0045, "yel2", seg=10)
    rod(P[0].lerp(P[4], .5), P[3].lerp(P[7], .5), .0045, "yel2", seg=10)
    rod(P[1].lerp(P[5], .5), P[2].lerp(P[6], .5), .0045, "yel2", seg=10)
    for sx in (-1, 1):
        rod((q.x + sx * .035, .49, .74), (q.x + sx * .035, .49, 1.14), .010, "yel2", seg=16)
    for z in (.84, .95, 1.06):
        rod((q.x - .035, .49, z), (q.x + .035, .49, z), .007, "yel2", seg=12)
    loom([q + V(-.03, .05, .02), q + V(-.04, .13, -.01), q + V(.02, .10, -.20), V(-.18, .49, .80)], n=3, r=.0035, spread=.005)
    # work lamp and electrics box on the turret, chain and shackle, antenna
    part("fit")
    worklamp((.24, -.255, .53), (0.1, -1, -.12), .085, .048)
    box((.012, .06, .07), (.24, -.215, .49), "burned", bevel=.002)
    box((.11, .16, .13), (-.215, -.06, .525), "darkpaint", bevel=.005)
    for y in (-.12, 0):
        for z in (.475, .575):
            screw((-.2705, y, z), (-1, 0, 0), r=.004)
    box((.004, .10, .05), (-.272, -.06, .535), "hazwhite", bevel=.001)
    for i in range(3):
        disc((-.2715, -.09 + i * .03, .488), X, .0045, .008, ("led_green", "led_amber", "polymer")[i], seg=12, bevel=0)
    loom([(-.215, .01, .56), (-.18, .05, .60), (-.12, .02, .50), (-.10, -.06, .48)], n=5, r=.004, spread=.008)
    rod((.18, .40, .84), (.18, .40, 1.30), .0035, "polymer", seg=8)
    lathe([(.012, 0), (.012, .02), (.006, .05)], (.18, .40, .84), Z, "rubber", seg=16)


# ------------------------------------------------------------------------------------------------ scout
def loop(pts, r, material, res=1):
    """Closed tube through pts."""
    P = [Vector(p) for p in pts]
    n = len(P)
    bm = bmesh.new()
    rings = []
    for i in range(n):
        d = P[(i + 1) % n] - P[i - 1]
        m = frame(P[i], P[i] + d, (.03, .05, 1))
        rings.append([bm.verts.new(m @ V(r * math.cos(a), r * math.sin(a), 0)) for a in [k * math.pi / 5 for k in range(10)]])
    for i in range(n):
        a, b = rings[i], rings[(i + 1) % n]
        for k in range(10):
            j = (k + 1) % 10
            bm.faces.new((a[k], a[j], b[j], b[k]))
    return kit._finish(bm, material, angle=70)


def rrect(w, d, c, z, n=8):
    out = []
    for cx, cy, a0 in ((w / 2 - c, d / 2 - c, 0), (-w / 2 + c, d / 2 - c, 90), (-w / 2 + c, -d / 2 + c, 180), (w / 2 - c, -d / 2 + c, 270)):
        for i in range(n + 1):
            a = math.radians(a0 + 90 * i / n)
            out.append(V(cx + c * math.cos(a), cy + c * math.sin(a), z))
    return out


def scout():
    """Twin ducted-fan inspection drone in a welded crash frame, with a tether reel and a sensor boom."""
    part("frame")
    z0 = 1.2
    zt, zb = z0 + .125, z0 - .125
    W_, D_ = 1.04, .56
    for z in (zt, zb):
        loop(rrect(W_, D_, .16, z), .0085, "yel")
    loop(rrect(W_ + .03, D_ + .03, .17, z0), .0125, "rubber")
    rim_t, rim_b = rrect(W_, D_, .16, zt), rrect(W_, D_, .16, zb)
    for i in (0, 4, 8, 9, 13, 17, 18, 22, 26, 27, 31, 35):
        rod(rim_t[i], rim_b[i], .0065, "yel", seg=12)
        for p in (rim_t[i], rim_b[i]):
            torus(p + (V(0, 0, -.009) if p.z > z0 else V(0, 0, .009)), Z, .0068, .0028, "weldm", seg=12, rseg=5)
    for sy in (-1, 1):
        for a, b in ((-.18, 0), (.18, 0)):
            rod((a, sy * D_ / 2, zt), (b, sy * D_ / 2, zb), .0055, "yel", seg=12)
        for sx in (-1, 1):
            rod((sx * .18, sy * D_ / 2, zb), (sx * .36, sy * D_ / 2, zt), .0055, "yel", seg=12)
    for sx in (-1, 1):
        for y in (-.05, .05):
            rod((sx * W_ / 2, y, zt), (sx * W_ / 2, y, zb), .0065, "yel", seg=12)
        # ducts
        part("duct_" + "LR"[sx < 0])
        c = V(sx * .262, 0, z0)
        lathe([(.212, -.085), (.205, -.060), (.200, 0), (.203, .050), (.214, .078), (.226, .082), (.232, .070), (.224, .045), (.222, .0), (.224, -.070), (.234, -.075), (.234, -.085),
               (.212, -.085)], c, Z, "primer", seg=72, angle=30)
        ring_of(screw, c + V(0, 0, -.085), -Z, .2275, 20, r=.0034)
        for k in range(6):
            a = k * math.pi / 3 + .26
            u = V(math.cos(a), math.sin(a), 0)
            box((.030, .012, .11), c + u * .229, "burned", rot=(0, 0, math.degrees(a) + 90), bevel=.0015)
            for z in (-.035, .035):
                screw(c + u * .2355 + V(0, 0, z), u, r=.004)
        for z, ph, sg in ((.030, .3, 1), (-.028, .9, -1)):
            rotor(c + V(0, 0, z), .196, 5, pitch=.62 * sg, chord=.19, material="polymer", phase=ph + sx)
        lathe([(.026, -.062), (.034, -.056), (.034, -.018), (.030, -.012)], c, Z, "castiron", seg=36)
        lathe([(.030, .014), (.034, .018), (.034, .050), (.024, .062)], c, Z, "castiron", seg=36)
        for z, m_, r in ((-.070, "burned", .0065), (.066, "burned", .0055)):
            for k in range(4):
                a = k * math.pi / 2 + math.pi / 4
                u = V(math.cos(a), math.sin(a), 0)
                beam(c + u * .028 + V(0, 0, z), c + u * .216 + V(0, 0, z), (r * .9, .018), (r * .9, .012), m_, up=Z, bevel=.001)
        disc(c + V(0, 0, -.068), Z, .034, .012, "wornsteel")
        ring_of(screw, c + V(0, 0, -.075), -Z, .023, 6, r=.003)
        for R_, r in ((.075, .0022), (.115, .0022), (.155, .0022), (.193, .0022)):      # finger guards
            for z in (-.082, .080):
                torus(c + V(0, 0, z), Z, R_, r, "wornsteel", seg=48, rseg=6)
        # control vanes under the fan
        for k in (-1, 1):
            q = c + V(k * .075, 0, -.105)
            beam(q + V(0, -.17, 0), q + V(0, .17, 0), (.0035, .040), (.0035, .040), "yel2", up=V(.18 * k, 0, 1), bevel=.001)
            for sy in (-1, 1):
                rod(q + V(0, sy * .17, 0), q + V(0, sy * .20, 0), .004, "steel", seg=8)
        box((.032, .022, .028), c + V(-.075, -.205, -.105), "polymer", bevel=.0015)
        rod(c + V(-.075, -.222, -.098), c + V(.075, -.222, -.098), .0022, "steel", seg=8)
        for k in (-1, 1):
            box((.006, .004, .022), c + V(k * .075, -.222, -.102), "steel", bevel=.0005)
        # speed controller with fins on the outside of the duct
        b = c + V(-sx * .0, .236, .0)
        box((.085, .020, .062), b + V(0, .006, 0), "anodized", bevel=.0015)
        for i in range(9):
            box((.003, .016, .058), b + V((i - 4) * .0095, .022, 0), "anodized", bevel=0)
    # spine: folded plate tray with battery slab and avionics box
    part("spine")
    tr = box((.085, .50, .012), (0, 0, z0 - .075), "burned", bevel=0)
    cut(tr, *[box((.040, .055, .05), (0, y, z0 - .075), "burned", bevel=0) for y in (-.17, -.08, .08, .17)], bevel=.001)
    for sx in (-1, 1):
        box((.006, .50, .055), (sx * .042, 0, z0 - .050), "burned", bevel=.001)
        boltline((sx * .0455, -.22, z0 - .045), (sx * .0455, .22, z0 - .045), 7, (sx, 0, 0), r=.0045)
    for z in (zt, zb):
        for y in (-.15, .15):
            rod((0, y, z), (0, math.copysign(D_ / 2, y), z), .0065, "yel", seg=12)
    part("weak_battery")
    box((.110, .30, .085), (0, .03, z0 + .115), "darkpaint", bevel=.004)
    for y in (-.06, .12):
        box((.116, .026, .091), (0, y, z0 + .115), "rubber", bevel=.002)
        box((.030, .032, .010), (0, y, z0 + .164), "steel", bevel=.001)
    for i in range(6):
        box((.112, .004, .060), (0, -.02 + i * .014 + .02, z0 + .115), "darkpaint", bevel=0)
    box((.05, .030, .040), (0, -.135, z0 + .112), "polymer", bevel=.002)
    loom([(0, -.15, z0 + .11), (.02, -.20, z0 + .08), (.05, -.215, z0 + .02), (.09, -.21, z0 - .03)], n=3, r=.0035, spread=.004)
    stencil("44V 32Ah  DO NOT CRUSH", (-.0555, .03, z0 + .128), .010, "hazwhite", normal=(-1, 0, 0))
    # nose: camera block, lidar puck, floodlight bar
    part("sensors")
    box((.095, .060, .070), (0, -.245, z0 - .010), "darkpaint", bevel=.003)
    optic((-.018, -.283, z0 - .008), (0, -1, 0), .019, material="gunmetal")
    disc((.028, -.277, z0 + .010), Y, .008, .008, "glass")
    disc((.028, -.277, z0 - .016), Y, .0018, .005, "led_red", seg=12, bevel=0)
    for sx in (-1, 1):
        for z in (.018, -.038):
            screw((sx * .040, -.2755, z0 + z), -Y, r=.0032)
    lathe([(.034, 0), (.034, .012), (.031, .014), (.031, .040), (.034, .042), (.034, .052), (.028, .057)], (0, -.205, zt + .010), Z, "anodized", seg=40)
    lathe([(.0316, .015), (.0316, .039)], (0, -.205, zt + .010), Z, "glass", seg=40)
    box((.075, .075, .008), (0, -.205, zt + .006), "burned", bevel=.001)
    for sx in (-1, 1):
        worklamp((sx * .115, -.300, zb + .012), (sx * .12, -1, -.45), .10, .034, lit=False)
        rod((sx * .115, -.285, zb), (sx * .115, -.280, zb + .02), .005, "steel", seg=8)
    # sensor boom: gas probe and hydrophone on a jointed stick
    part("probe")
    a, b, e = V(0, -.10, z0 - .085), V(0, -.135, z0 - .235), V(0, -.36, z0 - .345)
    box((.045, .055, .035), a + V(0, 0, -.012), "billet", bevel=.002)
    disc(a + V(0, 0, -.028), X, .021, .056, "castiron")
    beam(a + V(0, 0, -.028), b, (.018, .022), (.016, .020), "primer", up=Y, bevel=.0015)
    disc(b, X, .018, .044, "castiron")
    hexbolt(b + V(-.022, 0, 0), -X, r=.007)
    rod(b, e, .0075, "wornsteel", seg=16)
    d = (e - b).normalized()
    lathe([(.011, -.05), (.013, -.045), (.013, .012), (.018, .016), (.018, .062), (.011, .070), (.004, .072)], e, d, "gunmetal", seg=28)
    for i in range(5):
        torus(e + d * (.024 + i * .008), d, .0182, .0012, "wornsteel", seg=24, rseg=5)
    cable([a + V(.02, .01, -.01), a.lerp(b, .5) + V(.022, .012, 0), b + V(.026, .015, -.01), b.lerp(e, .5) + V(.006, 0, -.016), e - d * .04], .003, "cablejacket", res=8)
    # tether reel at the back
    part("reel")
    c = V(0, .16, z0 - .165)
    for s in (-1, 1):
        fl = disc(c + X * s * .040, X, .072, .005, "burned", seg=48, bevel=0)
        holes(fl, [c + X * s * .040 + V(0, math.cos(k * 1.2566), math.sin(k * 1.2566)) * .046 for k in range(5)], X, .013, .05, bevel=.0007)
        prism([(.115, z0 - .080), (.205, z0 - .080), (.180, z0 - .170), (.160, z0 - .185), (.140, z0 - .170)], .005, "yel2", at=s * .052, bevel=.001)
        hexbolt(c + X * s * .056, X * s, r=.009)
    for k in range(9):
        for lay in range(2):
            torus(c + X * (k - 4) * .0082, X, .050 + lay * .007 - (k % 2) * .0015, .0042, "cablejacket" if lay else "rubber", seg=36, rseg=6)
    cable([c + V(.01, .057, .0), c + V(.01, .055, -.06), c + V(.012, .03, -.16), c + V(.0, .02, -.26)], .0042, "cablejacket", res=8)
    lathe([(.004, 0), (.008, .004), (.008, .035), (.005, .040)], c + V(0, .02, -.30), Z, "wornsteel", seg=20)
    # antennas, skid shoes
    for sx in (-1, 1):
        rod((sx * .045, .245, zt), (sx * .075, .27, zt + .16), .003, "polymer", seg=8)
        lathe([(.006, 0), (.006, .02), (.0035, .035)], (sx * .045, .245, zt), (sx * .03, .025, .16), "rubber", seg=12)
        for y in (-.20, .20):
            box((.065, .022, .012), (sx * .30, math.copysign(D_ / 2, y), zb - .012), "rubber", bevel=.002)


# ------------------------------------------------------------------------------------------------ heavy
def applique(profile, axis, at, t, out, mat="burned", inset=.045, pitch=.17, r=.013, bevel=.003):
    """Bolt-on armour plate. out is +1/-1: which side of the plate the bolt heads are on."""
    prism(profile, t, mat, axis=axis, at=at, bevel=bevel)
    n = len(profile)
    cx, cy = sum(p[0] for p in profile) / n, sum(p[1] for p in profile) / n
    ins = []
    for px, py in profile:
        d = math.hypot(px - cx, py - cy)
        k = max(.2, 1 - inset * 1.35 / d)
        ins.append((cx + (px - cx) * k, cy + (py - cy) * k))
    nm = {"x": X, "y": Y, "z": Z}[axis] * out
    for i in range(n):
        a, b = ins[i], ins[(i + 1) % n]
        L = math.hypot(b[0] - a[0], b[1] - a[1])
        k = max(1, round(L / pitch))
        for j in range(k):
            u, v = a[0] + (b[0] - a[0]) * j / k, a[1] + (b[1] - a[1]) * j / k
            w = at + out * t / 2
            hexbolt({"x": (w, u, v), "y": (u, w, v), "z": (u, v, w)}[axis], nm, r=r)


def heavy():
    """Armoured tracked dozer: blade in front, engine bay behind it, plated superstructure, autocannon on a slewing mount."""
    part("tracks")
    for s in (-1, 1):
        track(s * .98, -1.50, 1.62, 0, .92, .50, 46, shoe=.022, grouser=.045, side=s, rollers=6, frame_mat="yel2")
    part("hull")
    prism([(-1.42, .52), (-1.30, .40), (1.45, .40), (1.62, .60), (1.62, 1.12), (-1.42, 1.12)], 1.38, "yel", bevel=.012)
    # fenders of chequer plate on brackets
    for s in (-1, 1):
        box((.60, 2.55, .014), (s * 1.0, .22, 1.10), "burned", bevel=.003)
        box((.014, 2.55, .075), (s * 1.30, .22, 1.07), "burned", bevel=.003)
        many([(Matrix.Translation((s * 1.0 + ((i * 7) % 11 - 5) * .052, -1.0 + i * .024, 1.1085)) @ Matrix.Rotation(.785 if i % 2 else -.785, 4, "Z"), (.040, .008, .004)) for i in range(100)], "burned")
        for y in (-.9, -.1, .7, 1.4):
            prism([(s * .70, 1.09), (s * 1.27, 1.09), (s * .70, .93)], .012, "burned", axis="y", at=y, bevel=.002)
    # engine bay
    part("engine")
    hood = prism([(-.52, 1.10), (-.52, 1.50), (-.42, 1.62), (.42, 1.62), (.52, 1.50), (.52, 1.10)], 1.22, "yel", axis="y", at=-.72, bevel=0)
    cs = [box((.08, .78, .26), (s * .52, -.72, 1.31), "yel", bevel=0) for s in (-1, 1)] + [box((.50, .16, .05), (0, y, 1.62), "yel", bevel=0) for y in (-1.0, -.72)]
    cut(hood, *cs, bevel=.006)
    for s in (-1, 1):
        grille((s * .515, -.72, 1.31), .75, .235, 9, normal=(s, 0, 0), depth=.035, material="darkpaint")
        for y in (-1.15, -.29):
            hexbolt((s * .521, y, 1.42), (s, 0, 0), r=.012)
            hexbolt((s * .521, y, 1.18), (s, 0, 0), r=.012)
        for y in (-1.27, -.15):
            box((.018, .05, .10), (s * .526, y, 1.32), "wornsteel", bevel=.002)
    for y in (-1.0, -.72):
        many([(Matrix.Translation((0, y - .07 + i * .0175, 1.612)) @ Matrix.Rotation(.6, 4, "X"), (.49, .022, .003)) for i in range(9)], "darkpaint")
    # radiator with guard behind the blade
    part("weak_radiator")
    box((.98, .06, .62), (0, -1.36, 1.26), "darkpaint", bevel=.006)
    many([(Matrix.Translation((-.42 + i * .0168, -1.392, 1.26)), (.004, .008, .50)) for i in range(51)], "alu")
    many([(Matrix.Translation((0, -1.396, 1.03 + i * .046)), (.86, .006, .010)) for i in range(11)], "alu")
    for x in (-.46, -.23, 0, .23, .46):
        beam((x, -1.435, .97), (x, -1.435, 1.56), (.018, .05), (.018, .05), "yel2", up=Y, bevel=.003)
    for z in (.98, 1.55):
        beam((-.48, -1.435, z), (.48, -1.435, z), (.05, .022), (.05, .022), "yel2", up=Z, bevel=.003)
    # exhaust stack, precleaner
    part("engine")
    e = V(-.27, -.40, 1.60)
    lathe([(.075, 0), (.075, .015), (.050, .018), (.050, .05), (.085, .07), (.088, .30), (.052, .33), (.044, .34), (.044, .62)], e, Z, "stack", seg=36)
    cut(rod(e + V(0, 0, .60), e + V(0, -.10, .74), .044, "stack", seg=32), rod(e + V(0, -.02, .63), e + V(0, -.14, .80), .037, "stack", seg=32), bevel=.001)
    ring_of(hexbolt, e + V(0, 0, .015), Z, .063, 6, r=.007)
    gs = lathe([(.094, .085), (.094, .285), (.091, .285), (.091, .085), (.094, .085)], e, Z, "burned", seg=36)
    cut(gs, *[rod(e + V(-.2 * math.cos(a), -.2 * math.sin(a), z), e + V(.2 * math.cos(a), .2 * math.sin(a), z), .012, "burned", seg=10)
              for a in [k * math.pi / 5 for k in range(5)] for z in (.12, .165, .21, .255)], bevel=0)
    e = V(.27, -.42, 1.60)
    lathe([(.045, 0), (.045, .16), (.085, .18), (.092, .21), (.092, .30), (.075, .34), (.03, .36)], e, Z, "polymer", seg=36)
    # superstructure
    part("cab")
    prism([(-.10, 1.10), (-.10, 1.52), (.10, 1.93), (1.28, 1.93), (1.52, 1.62), (1.52, 1.10)], 1.40, "yel", bevel=.008)
    for s in (-1, 1):
        side = "plate_side_" + "LR"[s < 0]
        part(side)
        applique([(-.06, 1.14), (-.06, 1.50), (.12, 1.88), (.62, 1.88), (.62, 1.14)], "x", s * .718, .022, s)
        applique([(.66, 1.42), (.66, 1.88), (1.25, 1.88), (1.46, 1.61), (1.46, 1.42)], "x", s * .718, .022, s)
        applique([(.66, 1.14), (.66, 1.38), (1.46, 1.38), (1.46, 1.14)], "x", s * .718, .022, s, mat="primer")
        # spare track shoes hung on the front plate
        for i in range(3):
            y = .12 + i * .165
            many([(Matrix.Translation((s * .745, y, 1.36)), (.022, .150, .36)), (Matrix.Translation((s * .770, y - .045, 1.36)), (.040, .020, .36))], "trackshoe", .003)
            for z in (1.25, 1.47):
                hexbolt((s * .757, y + .03, z), (s, 0, 0), r=.013)
        box((.03, .52, .03), (s * .740, .285, 1.165), "burned", bevel=.003)
        # grab rail
        for y in (.70, 1.22):
            rod((s * .728, y, 1.78), (s * .80, y, 1.78), .011, "wornsteel", seg=12)
        rod((s * .80, .68, 1.78), (s * .80, 1.24, 1.78), .012, "wornsteel", seg=14)
    part("plate_glacis")
    d = V(0, .20, .41).normalized()
    nrm = V(0, -.41, .20).normalized()
    ctr = V(0, 0, 1.725) + nrm * .014
    m = Matrix((X, d, X.cross(d))).transposed().to_4x4()
    m.translation = ctr
    g = many([(m, (1.36, .43, .024))], "burned")
    slot = many([(m, (.42, .075, .3))], "burned")
    cut(g, slot, bevel=.003)
    face = nrm
    for sx in (-1, 1):
        for i in range(4):
            hexbolt(m @ V(sx * .64, -.17 + i * .113, 0) + face * .012, face, r=.013)
        for k in (.18, .34, .50):
            for w in (-.185, .185):
                hexbolt(m @ V(sx * k, w, 0) + face * .012, face, r=.013)
    many([(Matrix.Translation(-face * .006) @ m, (.41, .070, .010))], "glass")
    many([(Matrix.Translation(face * .035) @ m @ Matrix.Translation((0, .058, 0)), (.50, .012, .075))], "burned", .002)
    # fuel tank and tool boxes on the fenders
    part("weak_fueltank")
    c = V(-1.02, .95, 1.30)
    lathe([(0, -.36), (.12, -.355), (.165, -.33), (.175, -.31), (.175, .31), (.165, .33), (.12, .355), (0, .36)], c, Y, "primer", seg=56)
    for y in (-.20, .20):
        lathe([(.1755, -.022), (.181, -.022), (.181, .022), (.1755, .022), (.1755, -.022)], c + Y * y, Y, "wornsteel", seg=56)
        box((.24, .05, .06), c + V(0, y, -.175), "burned", bevel=.004)
        rod(c + V(-.10, y, .165), c + V(-.04, y, .185), .009, "steel", seg=8)
    lathe([(.040, 0), (.040, .03), (.052, .03), (.052, .065), (.045, .07)], c + V(0, -.05, .168), Z, "darkpaint", seg=28)
    weld([c + V(.176 * math.cos(a), -.312, .176 * math.sin(a)) for a in [k * math.pi / 16 for k in range(33)]], r=.006, material="weldm")
    stencil("DIESEL  180 L", c + V(-.1765, 0, .02), .045, "darkpaint", normal=(-1, 0, 0))
    hose([c + V(.05, -.36, -.03), c + V(.12, -.44, -.04), c + V(.24, -.50, -.10), c + V(.33, -.60, -.12)], .012)
    part("fit")
    for (x, y, w, dd, h, mt) in ((-1.03, -.02, .44, .78, .22, "primer"), (1.03, .40, .44, 1.1, .26, "darkpaint")):
        s = 1 if x > 0 else -1
        box((w, dd, h), (x, y, 1.11 + h / 2), mt, bevel=.006)
        box((w + .02, dd + .02, .018), (x, y, 1.11 + h + .006), mt, bevel=.004)
        for k in (-.28, .28):
            box((.016, .05, .08), (x + s * (w / 2 + .006), y + dd * k, 1.11 + h - .03), "wornsteel", bevel=.002)
        box((.02, .12, .02), (x + s * (w / 2 + .016), y, 1.11 + h * .55), "wornsteel", bevel=.004)
    # hydraulic tank/manifold for the blade on the hood side
    ports = valveblock((-.60, -1.10, 1.17), (.26, .11, .10), 4, along=(0, 1, 0))
    for i, p in enumerate(ports[1::2]):
        hose([p, p + V(-.06, 0, .0), V(-.70 - .02 * i, -1.20 - .02 * i, 1.10), V(-.66, -1.36, 1.00 - .04 * i), V(-.60, -1.42, .92 - .04 * i)], .012)
    # blade
    part("plate_blade")
    prof = [(-2.20, .20), (-2.12, .36), (-2.08, .56), (-2.09, .76), (-2.15, .94), (-2.25, 1.08)]     # hollow face, as on a real blade
    by = -.12
    prism([(p + by, q) for p, q in prof] + [(p + by + .035, q) for p, q in reversed(prof)], 2.62, "yel", bevel=.003)
    low = [(-2.20, .20), (-2.12, .36), (-2.08, .56), (-2.079, .62)]
    for i in range(4):                                  # bolt-on wear liners, scoured bright
        x = -.975 + i * .65
        prism([(p + by - .016, q) for p, q in low] + [(p + by - .001, q) for p, q in reversed(low)], .636, "scoured", at=x, bevel=.002)
        for dx in (-.26, 0, .26):
            for p, q, n in ((-2.171, .27, V(0, -.9, .42)), (-2.090, .55, V(0, -1, .15))):
                disc((x + dx, p + by - .012, q), n, .017, .008, "wornsteel", seg=20)
    for i in range(3):                                  # reversible cutting edge
        x = -.8733 + i * .8733
        beam((x, -2.205 + by, .235), (x, -2.315 + by, .012), (.870, .040), (.870, .026), "wornsteel", up=Y, bevel=.003)
        d = V(0, -.110, -.223).normalized()
        n = X.cross(d)
        n = n if n.y < 0 else -n
        for dx in (-.36, -.18, 0, .18, .36):
            disc(V(x + dx, -2.245 + by, .150) + n * .020, n, .021, .012, "burned", seg=6)
    for s in (-1, 1):
        prism([(-2.29 + by, 1.12), (-2.24 + by, .90), (-2.30 + by, .22), (-2.33 + by, .03), (-1.94 + by, .03), (-1.90 + by, 1.00), (-2.04 + by, 1.13)], .030,
              "yel", at=s * 1.32, bevel=.004)
        weld([V(s * 1.300, p + by - .006, q) for p, q in prof], r=.008, material="weldm")
    box((2.60, .09, .09), (0, -2.175 + by, 1.065), "yel", bevel=.008)
    for x in (-1.0, -.5, 0, .5, 1.0):
        prism([(-2.18 + by, 1.03), (-2.11 + by, .92), (-2.055 + by, .76), (-2.045 + by, .56), (-2.085 + by, .37), (-2.15 + by, .22), (-1.95 + by, .18), (-1.95 + by, 1.0)],
              .025, "yel", at=x, bevel=.003)
    box((2.55, .13, .16), (0, -1.98 + by, .42), "yel", bevel=.008)
    for x in (-.80, .80):                                # lifting eyes
        q = prism([(x - .06, 1.10), (x - .03, 1.19), (x + .03, 1.19), (x + .06, 1.10)], .028, "yel", axis="y", at=-2.17 + by, bevel=0)
        holes(q, [(x, -2.17 + by, 1.145)], Y, .022, .1)
    # push arms and rams
    part("blade_arms")
    for s in (-1, 1):
        x = s * 1.36
        a, b = V(x, .10, .46), V(x, -1.98 + by, .34)
        beam(a, b, (.10, .20), (.10, .17), "yel2", bevel=.006)
        for z in (-.09, .09):
            weld([a + V(-s * .0 + s * .047, 0, z), b + V(s * .047, 0, z * .9)], r=.007, material="weldm")
        rod((s * 1.18, .10, .46), (s * 1.45, .10, .46), .065, "wornsteel", seg=32)
        disc((s * 1.415, .10, .46), X, .125, .035, "yel2", seg=40)
        ring_of(hexbolt, V(s * 1.432, .10, .46), (s, 0, 0), .095, 8, r=.012)
        # tilt strut
        c1, c2 = V(x, -1.02, .55), V(x, -2.03 + by, .93)
        clevis(c1, X, Z, .022, .07, .018, "yel2", base=.08)
        clevis(c2, X, -Y, .022, .07, .018, "yel", base=.06)
        cylinder(c1, c2, .045, split=.60, barrel="yel2")
        # lift ram from the engine bay
        l1, l2 = V(s * .62, -1.22, 1.44), V(s * .62, -2.0 + by, .50)
        box((.13, .16, .18), l1 + V(-s * .05, .07, 0), "yel", bevel=.008)
        clevis(l2, X, -Y, .022, .08, .018, "yel", base=.05)
        p1, p2 = cylinder(l1, l2, .055, split=.58, barrel="yel2")
        hose([p1, p1 + V(0, .02, .08), V(s * .56, -1.16, 1.62), V(s * .50, -1.02, 1.60)], .013)
        hose([p2, p2 + V(0, .0, .08), l1.lerp(l2, .3) + V(0, 0, .16), V(s * .60, -1.20, 1.60), V(s * .50, -.95, 1.62)], .013)
    # slewing mount and gun
    part("mount")
    o = V(0, .62, 1.93)
    lathe([(.40, 0), (.40, .035), (.36, .035), (.36, .06), (.42, .06), (.42, .10), (.10, .10)], o, Z, "wornsteel", seg=72, angle=20)
    ring_of(hexbolt, o + V(0, 0, .10), Z, .385, 24, r=.011)
    many([(Matrix.Translation(o) @ Matrix.Rotation(2 * math.pi * k / 72, 4, "Z") @ Matrix.Translation((.365, 0, .048)), (.022, .016, .022)) for k in range(72)], "grease")
    for s in (-1, 1):
        ck = prism([(.32, 2.03), (.44, 2.36), (.52, 2.44), (.64, 2.44), (.72, 2.36), (.92, 2.03)], .030, "yel", at=s * .215, bevel=0)
        holes(ck, [(s * .215, .52, 2.12), (s * .215, .70, 2.12)], X, .036, .1, bevel=.003, seg=28)
        weld([(s * .232, .33, 2.034), (s * .232, .91, 2.034)], r=.008, material="weldm")
        disc((s * .225, .58, 2.34), X, .075, .05, "wornsteel", seg=36)
        ring_of(hexbolt, V(s * .250, .58, 2.34), (s, 0, 0), .055, 6, r=.009)
        applique([(.10, 2.06), (.06, 2.42), (.20, 2.56), (.42, 2.56), (.42, 2.06)], "x", s * .30, .018, s, inset=.035, pitch=.13, r=.010)
        box((.09, .05, .05), (s * .262, .38, 2.12), "burned", bevel=.004)
        box((.09, .05, .05), (s * .262, .38, 2.42), "burned", bevel=.004)
    part("gun")
    cannon((0, .58, 2.34), 2.05, .078, .026, scale=1.75)
    cylinder((.0, .30, 2.08), (.0, .12, 2.26), .024)
    # ammunition box and feed chute
    box((.24, .46, .30), (-.42, .82, 2.19), "primer", bevel=.006)
    box((.26, .48, .02), (-.42, .82, 2.35), "primer", bevel=.004)
    for y in (.68, .96):
        box((.012, .035, .07), (-.546, y, 2.31), "wornsteel", bevel=.002)
    stencil("30 MM  LINKED", (-.5415, .82, 2.19), .040, "hazwhite", normal=(-1, 0, 0))
    many([(Matrix.Translation((-.36 + i * .021, .66 - i * .004, 2.38 + .05 * math.sin(i * .30))) @ Matrix.Rotation(-.35 + .06 * i, 4, "Y"), (.018, .17, .075)) for i in range(12)], "burned", .0015)
    # sensors: one camera housing on the mount cheek and a lidar puck in a guard
    part("sensors")
    q = V(.37, .55, 2.47)
    box((.12, .20, .11), q, "darkpaint", bevel=.005)
    box((.14, .24, .008), q + V(0, -.02, .062), "burned", bevel=.001)
    optic(q + V(0, -.125, -.005), (0, -1, 0), .036)
    box((.05, .08, .15), q + V(-.03, .04, -.12), "burned", bevel=.004)
    l = V(-.10, 1.10, 1.93)
    lathe([(.05, 0), (.05, .13), (.075, .14), (.075, .165), (.068, .17), (.068, .225), (.075, .23), (.075, .255), (.06, .265)], l, Z, "anodized", seg=40)
    lathe([(.069, .171), (.069, .224)], l, Z, "glass", seg=40)
    w = .11
    P = [l + V(sx * w, sy * w, z) for z in (0, .31) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    tubecage(P, [(4, 5), (5, 6), (6, 7), (7, 4), (0, 4), (1, 5), (2, 6), (3, 7), (4, 6)], .011, "yel2")
    worklamp((-.50, .02, 1.98), (-.15, -1, -.12), .17, .075)
    box((.03, .05, .05), (-.50, .05, 1.94), "burned", bevel=.003)
    for y in (1.0, 1.2):
        rod((.45, y, 1.93), (.50, y + .05, 2.75 if y < 1.1 else 2.55), .005, "polymer", seg=8)
        lathe([(.022, 0), (.022, .03), (.012, .09)], (.45, y, 1.92), Z, "rubber", seg=16)
    # chain and shackle over the glacis, tow hooks
    pts = [V(-.66 + .02 * i, -.075 - .0 * i, 1.50 - .10 * math.sin(math.pi * i / 22)) for i in range(23)]
    for i, p in enumerate(pts):
        torus(p, Y if i % 2 else (0, .4, 1), .017, .0052, "rust", seg=16, rseg=6, squash=1)


# ------------------------------------------------------------------------------------------------ weapons
def tubering(loc, axis, ro, ri, L, material, seg=40, bevel=0):
    a = Vector(axis).normalized()
    return lathe([(ro, -L / 2), (ro, L / 2), (ri, L / 2), (ri, -L / 2), (ro, -L / 2)], loc, a, material, seg=seg)


def wpin(p, x, r=.0042, material="steel"):
    """Roll pin / rivet visible on both sides."""
    disc((0, p[0], p[1]), X, r, x, material, seg=20, bevel=.0005)
    disc((0, p[0], p[1]), X, r * .5, x + .0006, "polymer", seg=14, bevel=0)


def grip(y, z, ang, h, w=.030, d=.044, scales="micarta", tape=False):
    """Pistol grip: steel tang between two bolted scales."""
    a = V(0, y, z)
    k = V(0, math.sin(ang), -math.cos(ang))
    f = X.cross(k)
    b = a + k * h
    beam(a, b, (.010, d), (.010, d * .92), "billet", up=f, bevel=.0008)
    for s in (-1, 1):
        o = X * s * (.005 + (w / 2 - .005) / 2)
        g = beam(a + o + k * .004, b + o - k * .003, (w / 2 - .005, d * .96), (w / 2 - .005, d * .88), scales, up=f, bevel=0)
        cut(g, *[rod(a + k * h * t + X * s * w * .5 - f * d, a + k * h * t + X * s * w * .5 + f * d, .0022, scales, seg=10) for t in [.22 + .075 * i for i in range(9)]], bevel=.0012)
        for t in (.12, .92 - .02):
            screw(a + k * h * t + X * s * (w / 2 - .001), X * s, r=.0042)
    if tape:
        for i in range(8):
            c = a + k * h * (.20 + i * .085)
            loft([(c - k * .006, w * .54, d * .53), (c + k * .006, w * .55, d * .54)], "tape", seg=20, axis_up=tuple(f), power=3)
    return k, f


def trigger(y, z, w=.046, mat="wornsteel"):
    pts = [(y + .030, z), (y + .030, z - .012), (y + .018, z - .026), (y - .022, z - .026), (y - .034, z - .014), (y - .034, z)]
    for a, b in zip(pts, pts[1:]):
        beam((0, *a), (0, *b), (.012, .0030), (.012, .0030), mat, up=(0, (b[1] - a[1]), -(b[0] - a[0])), bevel=.0006)
        disc((0, *b), X, .0016, .012, mat, seg=12, bevel=0)
    loft([((0, y + .004, z), .0035, .0045), ((0, y - .002, z - .009), .0035, .004), ((0, y - .001, z - .017), .003, .003), ((0, y - .006, z - .021), .0025, .002)], "steel", seg=12)


def rifle():
    """Semi-automatic made in a plant workshop: billet receiver, drilled pipe shroud, plate stock."""
    part("receiver")
    b = box((.040, .335, .060), (0, -.0475, .050), "billet", bevel=0)
    port = box((.030, .082, .024), (-.020, -.075, .064), "billet", bevel=0)
    slot = box((.020, .150, .0065), (-.018, .010, .064), "billet", bevel=0)
    pk = [box((.006, .060, .016), (s * .0205, .062, .035), "billet", bevel=0) for s in (-1, 1)] + [box((.006, .040, .016), (s * .0205, -.180, .036), "billet", bevel=0) for s in (-1, 1)]
    cut(b, port, slot, *pk, box((.028, .072, .06), (0, -.105, .02), "billet", bevel=0), box((.010, .05, .03), (0, -.020, .02), "billet", bevel=0), bevel=.0012)
    rod((-.002, -.125, .064), (-.002, .09, .064), .0125, "wornsteel", seg=28)
    many([(Matrix.Translation((-.0135, -.070, .0640)), (.006, .030, .010))], "steel", .0008)
    # charging handle
    rod((-.010, -.010, .064), (-.046, -.010, .064), .0042, "steel", seg=16)
    lathe([(.004, 0), (.0085, .002), (.0085, .020), (.006, .023)], (-.044, -.010, .064), -X, "gunmetal", seg=24)
    # bolted top cover and side plate
    pl = box((.044, .300, .005), (0, -.055, .0825), "burned", bevel=0)
    cut(pl, *[rod((0, -.17 + i * .032, .07), (0, -.17 + i * .032, .1), .0055, "burned", seg=16) for i in range(3)], bevel=.0006)
    for i in range(6):
        for s in (-1, 1):
            if i in (0, 2, 4, 5):
                screw((s * .0165, -.193 + i * .055, .085), Z, r=.0032)
    for y, z in ((.105, .064), (.105, .030), (-.055, .030), (.020, .034), (-.150, .064), (-.205, .066)):
        wpin((y, z), .0415)
    sp = prism([(-.052, .022), (-.052, .044), (.040, .044), (.052, .036), (.052, .022)], .0035, "burned", at=-.0215, bevel=.0005)
    for y in (-.042, .0, .040):
        screw((-.0232, y, .031), -X, r=.0030)
    disc((-.0225, .072, .052), X, .0075, .004, "gunmetal")                # safety
    many([(Matrix.Translation((-.0262, .078, .0535)) @ Matrix.Rotation(-.25, 4, "X"), (.0045, .024, .0055))], "gunmetal", .0008)
    stencil("C-SHOP 118", (-.0201, -.175, .055), .0068, "hazwhite", normal=(-1, 0, 0))
    # trunnion block clamped with through bolts
    part("barrel")
    tb = box((.052, .040, .066), (0, -.232, .056), "billet", bevel=0)
    cut(tb, box((.0020, .06, .03), (0, -.232, .094), "billet", bevel=0), rod((0, -.30, .060), (0, -.19, .060), .0195, "billet", seg=32), bevel=.0014)
    for z in (.032, .083):
        for y in (-.243, -.221):
            if z > .05:
                hexbolt((-.026, y, z), -X, r=.0045)
                rod((.026, y, z), (.034, y, z), .0032, "steel", seg=12)
                rod((.026, y, z), (.030, y, z), .0055, "steel", seg=6)
            else:
                screw((-.026, y, z), -X, r=.0040)
    # drilled pipe shroud
    y0, y1 = -.245, -.470
    zc = .060
    sh = lathe([(.0205, 0), (.0205, y0 - y1), (.0178, y0 - y1), (.0178, 0), (.0205, 0)], (0, y0, zc), -Y, "tube", seg=48)
    cs = []
    for i in range(9):
        for k in range(3):
            a = k * math.pi / 3 + (i % 2) * math.pi / 6
            u = V(math.cos(a), 0, math.sin(a)) * .03
            c = V(0, y0 - .030 - i * .0218, zc)
            cs.append(rod(c - u, c + u, .0058, "tube", seg=18))
    cut(sh, *cs, bevel=.0005)
    tubering((0, y1 + .002, zc), Y, .0225, .0110, .012, "billet")
    weld([V(.0212 * math.cos(a), y1 + .0085, zc + .0212 * math.sin(a)) for a in [k * math.pi / 14 for k in range(29)]], r=.0013, material="weldm")
    weld([V(.0212 * math.cos(a), y0 - .0085, zc + .0212 * math.sin(a)) for a in [k * math.pi / 14 for k in range(29)]], r=.0014, material="weldm")
    lathe([(.0212, .010), (.0208, .010), (.0208, .022), (.0212, .022)], (0, y0, zc), -Y, "heatstraw", seg=48)
    rod((0, -.22, zc), (0, -.590, zc), .0095, "gunmetal", seg=32)
    lathe([(.0097, 0), (.0097, .010)], (0, -.478, zc), -Y, "heatstraw", seg=32)
    lathe([(.0098, 0), (.0098, .010)], (0, -.488, zc), -Y, "heatblue", seg=32)
    # gas block and tube
    gb = box((.024, .026, .044), (0, -.512, zc + .010), "billet", bevel=.0012)
    screw((-.012, -.512, zc + .020), -X, r=.0036)
    screw((-.012, -.512, zc - .004), -X, r=.0036)
    # muzzle brake
    mb = lathe([(.0095, 0), (.0150, .003), (.0150, .062), (.0135, .065), (.0062, .065), (.0062, .004), (.0095, 0)], (0, -.575, zc), -Y, "billet", seg=40)
    cut(mb, *[box((.06, .0065, .016), (0, -.594 - i * .0125, zc), "billet", bevel=0) for i in range(3)], bevel=.0006)
    tubering((0, -.573, zc), Y, .0140, .0095, .006, "steel", seg=6)
    # sights: post on the gas block, tube optic on two split clamps
    beam((0, -.512, zc + .030), (0, -.512, zc + .056), (.004, .010), (.0028, .005), "billet", up=Y, bevel=.0004)
    part("optic")
    oz = .1235
    lathe([(.0165, 0), (.0175, .002), (.0175, .034), (.0150, .040), (.0150, .118), (.0195, .128), (.0195, .160), (.0180, .162), (.0165, .162), (.0165, .150), (0, .150)], (0, .055, oz), -Y, "parkerized", seg=48, angle=25)
    disc((0, -.0962, oz), Y, .0163, .001, "lensblue", seg=40, bevel=0)
    lathe([(.0060, 0), (.0085, .001), (.0085, .010), (.0070, .012)], (0, -.012, oz + .0145), Z, "parkerized", seg=20)
    lathe([(.0060, 0), (.0085, .001), (.0085, .010), (.0070, .012)], (-.0145, -.012, oz), -X, "parkerized", seg=20)
    for y in (.010, -.048):
        cl = box((.040, .014, .044), (0, y, .108), "billet", bevel=0)
        cut(cl, rod((0, y - .02, oz), (0, y + .02, oz), .0152, "billet", seg=36), box((.05, .03, .0016), (0, y, oz), "billet", bevel=0), box((.018, .03, .010), (0, y, .094), "billet", bevel=0), bevel=.0008)
        cap = lathe([(.0205, -.007), (.0205, .007), (.0151, .007), (.0151, -.007), (.0205, -.007)], (0, y, oz), Y, "billet", seg=40)
        for s in (-1, 1):
            screw((s * .0175, y, .131), Z, r=.0028)
            screw((s * .020, y, .092), X * s, r=.0026)
    # handguard: angle iron with taped micarta slab
    part("fore")
    hg = box((.034, .170, .005), (0, -.350, .030), "burned", bevel=0)
    cut(hg, *[rod((0, -.41 + i * .030, .02), (0, -.41 + i * .030, .04), .0065, "burned", seg=16) for i in range(5)], bevel=.0005)
    for s in (-1, 1):
        hs = box((.0045, .170, .026), (s * .0185, -.350, .040), "burned", bevel=0)
        cut(hs, *[box((.02, .020, .008), (s * .0185, -.408 + i * .029, .042), "burned", bevel=0) for i in range(5)], bevel=.0005)
    fg = box((.032, .115, .024), (0, -.345, .0155), "micarta", bevel=0)
    cut(fg, *[box((.05, .003, .003), (0, -.392 + i * .0085, .0035), "micarta", bevel=0) for i in range(12)], bevel=.002)
    for y in (-.392, -.298):
        screw((0, y, .0040), -Z, r=.0038)
        screw((-.0207, y - .02, .034), -X, r=.0028)
    torus((-.022, -.430, .030), X, .010, .0018, "steel", seg=24, rseg=8)
    # magazine: folded sheet, spot welded, ribbed
    part("magazine")
    a, e = V(0, -.105, .030), V(0, -.132, -.128)
    d = (e - a).normalized()
    f = X.cross(d)
    beam(a, e, (.0235, .064), (.0235, .064), "tube", up=f, bevel=.0012)
    for s in (-1, 1):
        for q in (-.018, .0, .018):
            beam(a.lerp(e, .28) + f * q + X * s * .0118, a.lerp(e, .90) + f * q + X * s * .0118, (.0022, .006), (.0022, .006), "tube", up=f, bevel=.0008)
        for t in (.34, .5, .66, .82):
            disc(a.lerp(e, t) + f * .0275 + X * s * .0118, X, .0022, .0006, "heatblue", seg=12, bevel=0)
    beam(e - d * .001, e + d * .006, (.0275, .070), (.0275, .070), "billet", up=f, bevel=.001)
    beam(V(0, -.060, .018), V(0, -.057, -.004), (.014, .004), (.016, .004), "steel", up=Y, bevel=.0008)
    # grip, trigger
    part("grip")
    trigger(-.010, .020)
    grip(.040, .024, .33, .112)
    # stock: profiled plate with lightening holes between two rails
    part("stock")
    st = prism([(.120, .076), (.120, .024), (.170, .012), (.322, -.052), (.322, .070), (.300, .076)], .0085, "burned", at=0, bevel=0)
    cut(st, prism([(.185, .058), (.185, .026), (.300, -.022), (.300, .058)], .05, "burned", bevel=0), rod((-.05, .150, .048), (.05, .150, .048), .012, "burned", seg=28), bevel=.0008)
    for z0, z1, yy in ((.0745, .0735, .322), (.018, -.050, .322)):
        for s in (-1, 1):
            rod((s * .0125, .110, .066 if z0 > .05 else .032), (s * .0125, yy, z1), .0058, "tube", seg=20)
            weld([(s * .0085, .140 + (yy - .15) * i / 1, (z0 + (z1 - z0) * i) - (.004 if z0 > .05 else -.004)) for i in (0, 1)], r=.0014, material="weldm")
    for s in (-1, 1):
        weld([(s * .0125 + .0066 * math.cos(k * math.pi / 6), .1215, .066 + .0066 * math.sin(k * math.pi / 6)) for k in range(13)], r=.0012, material="weldm")
    box((.036, .006, .136), (0, .325, .009), "burned", bevel=.001)
    pad = box((.038, .020, .140), (0, .338, .009), "rubber", bevel=0)
    cut(pad, *[box((.05, .010, .0028), (0, .347, -.045 + i * .012), "rubber", bevel=0) for i in range(10)], bevel=.0015)
    for z in (-.045, .062):
        screw((-.013, .3225, z), -Y, r=.003)
    for i in range(9):
        c = V(0, .186 + i * .0125, .0745)
        loft([(c - Y * .0065, .0215, .0100), (c + Y * .0065, .0220, .0104)], "tape", seg=20, axis_up=(0, 0, 1), power=2.6)
    torus((0, .312, -.058), X, .0095, .0018, "steel", seg=24, rseg=8)


def shotgun():
    """Pump gun: two lengths of thick-wall hydraulic tube in machined blocks."""
    part("receiver")
    b = prism([(-.105, .012), (-.105, .086), (.040, .086), (.075, .066), (.082, .040), (.082, .012)], .044, "billet", bevel=0)
    cut(b, box((.030, .078, .026), (-.022, -.048, .066), "billet", bevel=0), box((.026, .085, .03), (0, -.050, .008), "billet", bevel=0),
        *[box((.005, .050, .012), (s * .0225, .035, .034), "billet", bevel=0) for s in (-1, 1)], bevel=.0014)
    rod((-.004, -.100, .066), (-.004, .02, .066), .0135, "wornsteel", seg=32)
    many([(Matrix.Translation((-.0165, -.040, .0665)), (.004, .036, .007))], "steel", .0006)
    for y, z in ((.062, .052), (.062, .024), (.0, .020), (-.086, .024), (.015, .070)):
        wpin((y, z), .0455, r=.0046)
    for s in (-1, 1):
        sp = prism([(-.030, .014), (-.030, .030), (.004, .046), (.056, .046), (.074, .036), (.074, .014)], .003, "burned", at=s * .0232, bevel=.0005)
        for y, z in ((-.022, .021), (.012, .040), (.064, .021), (.052, .040)):
            screw((s * .0246, y, z), X * s, r=.0028)
    stencil("B-2 WORKS  12 GA", (-.0222, -.055, .041), .0062, "hazwhite", normal=(-1, 0, 0))
    box((.012, .110, .006), (0, -.045, .0885), "burned", bevel=.0008)
    for y in (-.090, -.045, .0):
        screw((0, y, .0912), Z, r=.0030)
    prism([(-.004, .090), (.000, .100), (.008, .100), (.012, .090)], .020, "billet", at=0, bevel=.0006)
    # barrel and magazine tube
    part("barrel")
    bz, mz = .066, .0275
    yb0, yb1 = -.098, -.455
    lathe([(.0165, 0), (.0165, yb0 - yb1 - .002), (.0155, yb0 - yb1), (.0098, yb0 - yb1), (.0095, yb0 - yb1 - .10), (0, yb0 - yb1 - .10)], (0, yb0, bz), -Y, "tube", seg=48)
    lathe([(.0145, 0), (.0145, .300)], (0, yb0, mz), -Y, "wornsteel", seg=48)
    lathe([(.0160, 0), (.0172, .002), (.0172, .020), (.0150, .024), (.0080, .024), (.0080, .018), (0, .018)], (0, yb0 - .298, mz), -Y, "billet", seg=6)
    # receiver collar with weld and heat tint
    tubering((0, -.110, bz), Y, .0215, .0160, .018, "billet")
    weld([V(.0178 * math.cos(a), -.1205, bz + .0178 * math.sin(a)) for a in [k * math.pi / 16 for k in range(33)]], r=.0016, material="weldm")
    lathe([(.0167, 0), (.0167, .012)], (0, -.121, bz), -Y, "heatblue", seg=48)
    lathe([(.01665, 0), (.01665, .012)], (0, -.133, bz), -Y, "heatstraw", seg=48)
    # split clamp blocks tying the tubes together
    for y, w in ((-.375, .024), (-.150, .0)):
        if not w:
            continue
        cb = box((.044, w, .082), (0, y, .0475), "billet", bevel=0)
        cut(cb, rod((0, y - .05, bz), (0, y + .05, bz), .0162, "billet", seg=36), rod((0, y - .05, mz), (0, y + .05, mz), .0142, "billet", seg=36),
            *[box((.03, .05, .0018), (s * .030, y, z), "billet", bevel=0) for s in (-1, 1) for z in (bz, mz)],
            *[rod((s * .0225, y - .05, .047), (s * .0225, y + .05, .047), .005, "billet", seg=16) for s in (-1, 1)], bevel=.0012)
        for s in (-1, 1):
            screw((s * .0190, y, .0885), Z, r=.0032)
            screw((s * .0190, y, .0065), -Z, r=.0032)
    torus((-.024, -.375, .047), X, .0095, .0018, "steel", seg=24, rseg=8)
    # rib and bead
    beam((0, -.125, bz + .0205), (0, -.445, bz + .0205), (.007, .0025), (.007, .0025), "tube", bevel=.0004)
    for i in range(7):
        box((.005, .008, .006), (0, -.140 - i * .049, bz + .0175), "tube", bevel=0)
    ball((0, -.440, bz + .0235), .0026, "steel", seg=12)
    # pump: turned sleeve with grooves and action bars
    part("pump")
    prof = [(.0150, 0), (.0235, .002)]
    for i in range(9):
        q = .012 + i * .0118
        prof += [(.0235, q), (.0205, q + .0015), (.0205, q + .0050), (.0235, q + .0065)]
    prof += [(.0235, .128), (.0210, .131), (.0150, .131), (.0150, 0)]
    lathe(prof, (0, -.200, mz), -Y, "micarta", seg=44, angle=25)
    for y in (-.199, -.332):
        tubering((0, y, mz), Y, .0225, .0148, .005, "billet")
    for s in (-1, 1):
        box((.0025, .125, .008), (s * .0175, -.145, mz + .004), "wornsteel", bevel=.0005)
    # grip, trigger, stock
    part("grip")
    trigger(-.008, .013)
    grip(.044, .018, .36, .108, tape=True)
    part("stock")
    # bent tube stock
    pts = [V(0, .075, .052), V(0, .110, .050), V(0, .200, .040), V(0, .238, .030), V(0, .246, .006), V(0, .246, -.050), V(0, .238, -.070)]
    for s in (-1, 1):
        cable([p + X * s * .0135 for p in pts], .0062, "tube", res=10)
    for y, z in ((.110, .050), (.155, .0455), (.200, .040)):
        rod((-.0135, y, z), (.0135, y, z), .0048, "tube", seg=14)
        for s in (-1, 1):
            torus((s * .0085, y, z), X, .0052, .0014, "weldm", seg=14, rseg=5)
    bl = box((.042, .020, .026), (0, .088, .051), "billet", bevel=.0012)
    for s in (-1, 1):
        screw((s * .021, .088, .051), X * s, r=.0036)
    pd = box((.040, .016, .108), (0, .256, -.018), "rubber", bevel=0)
    cut(pd, *[box((.06, .008, .0026), (0, .2635, -.060 + i * .0105), "rubber", bevel=0) for i in range(9)], bevel=.0015)
    box((.038, .004, .104), (0, .2465, -.018), "burned", bevel=.0006)
    for i in range(7):
        c = V(0, .122 + i * .0125, .0485 - i * .0013)
        loft([(c - Y * .0065, .0220, .0088), (c + Y * .0065, .0224, .0091)], "tape", seg=20, axis_up=(0, 0, 1), power=2.6)
    # spare shells in a bolted clip on the receiver side
    part("shells")
    for i in range(4):
        y = -.088 + i * .0245
        for m_, r, a, b in (("shellhull", .0098, .006, .052), ("casehead", .0102, -.004, .008)):
            rod((-.0350, y, .000 + a), (-.0350, y, .000 + b), r, m_, seg=24, bevel=0)
        disc((-.0350, y, -.005), Z, .0112, .002, "casehead", seg=24, bevel=0)
    many([(Matrix.Translation((-.0462, -.0512, .016)), (.0018, .104, .014)), (Matrix.Translation((-.0345, -.1035, .016)), (.0240, .0018, .014)), (Matrix.Translation((-.0345, .0010, .016)), (.0240, .0018, .014))], "burned", .0004)
    for y in (-.0757, -.0512, -.0267):
        rod((-.0230, y, .016), (-.0478, y, .016), .0022, "steel", seg=12)
