"""Style A: modern military hardware. Unmanned vehicles and weapons as they could stand on a trials range today."""
import math

import bmesh

import kit
from real import *  # noqa: F401,F403

paint("a_tan", "#6C6A5A", under="#8A867B", wear=.50, rough=.72, dust=.45, streak=.35)
paint("a_olive", "#4B4F43", under="#7E7C72", wear=.50, rough=.72, dust=.45, streak=.35)
paint("a_dark", "#34372F", under="#77756C", wear=.45, rough=.68, dust=.45, streak=.3)
paint("a_fde", "#5C5546", under="#4A4A49", wear=.35, rough=.6, dust=.2, streak=.05, grain=.0008, bump=.05, rv=.08)
paint("a_poly", "#47433A", under="#6E6450", wear=.1, rough=.7, dust=.2, streak=0, grain=.0007, bump=.16, rv=.06)
paint("a_mark", "#15160F", wear=.5, rough=.8, dust=.2, streak=0, bump=0)
paint("a_white", "#B9B7AA", wear=.6, rough=.8, dust=.3, streak=0, bump=0)
X, Y, Z = V(1, 0, 0), V(0, 1, 0), V(0, 0, 1)


# ------------------------------------------------------------------------------------------------ helpers
def basis(u, n):
    """Rotation whose local X is u, local Z is n (a plate lies in local XY)."""
    n = Vector(n).normalized()
    u = Vector(u)
    u = (u - n * u.dot(n)).normalized()
    return Matrix((u, n.cross(u), n)).transposed()


def many(items, material, bevel=.002):
    """One object from many boxes: items are (centre, size, 3x3 rotation or None)."""
    bm = bmesh.new()
    for c, s, r in items:
        m = Matrix.Translation(Vector(c)) @ (r.to_4x4() if r is not None else Matrix.Identity(4)) @ Matrix.Diagonal((*s, 1))
        bmesh.ops.create_cube(bm, size=1, matrix=m)
    ob = kit._finish(bm, material)
    return finish(ob, bevel, seg=1) if bevel else ob


def convex(pts, material, bevel=.004):
    """Welded armour shell: the convex hull of the given corners."""
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in pts]
    r = bmesh.ops.convex_hull(bm, input=vs)
    bmesh.ops.delete(bm, geom=list({g for g in r["geom_interior"] + r["geom_unused"] if isinstance(g, bmesh.types.BMVert)}), context="VERTS")
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1), verts=bm.verts, edges=bm.edges)
    ob = kit._finish(bm, material)
    return finish(ob, bevel) if bevel else ob


def panel(c, u, n, w, h, t, material, nx=2, ny=2, r=.006, inset=None, fix=screw, bevel=.002, fmat=None):
    """Bolted plate standing on a surface point c with outward normal n; fasteners round its edge."""
    b = basis(u, n)
    c, n = Vector(c), Vector(n).normalized()
    many([(c + n * t / 2, (w, h, t), b)], material, bevel)
    e = inset or r * 2.4
    kw = {"material": fmat} if fmat else {}
    for i in range(nx):
        for j in range(ny):
            if 0 < i < nx - 1 and 0 < j < ny - 1:
                continue
            x = -w / 2 + e + (w - 2 * e) * (i / (nx - 1) if nx > 1 else .5)
            y = -h / 2 + e + (h - 2 * e) * (j / (ny - 1) if ny > 1 else .5)
            fix(c + n * t + b @ V(x, y, 0), n, r=r, **kw)


def line(fn, a, b, n, normal, **kw):
    a, b = Vector(a), Vector(b)
    for i in range(n):
        fn(a.lerp(b, i / max(1, n - 1)), normal, **kw)


def lug(loc, n, u, r=.02, material="a_dark"):
    """Lifting eye on a small bolted foot."""
    n, u, c = Vector(n).normalized(), Vector(u).normalized(), Vector(loc)
    many([(c + n * r * .15, (r * 3.2, r * 1.6, r * .3), basis(u, n))], material, r * .06)
    torus(c + n * r * 1.05, n.cross(u), r * .85, r * .25, material, seg=24, rseg=8)
    for s in (-1, 1):
        screw(c + u * s * r * 1.25 + n * r * .3, n, r=r * .22)


def shackle(loc, d, r=.05, material="gunmetal"):
    """Bow shackle through a welded tow lug; d points outward."""
    c, d = Vector(loc), Vector(d).normalized()
    beam(c - d * r * .4, c + d * r * 1.1, (r * .55, r * 1.5), (r * .55, r * 1.1), "a_dark", bevel=r * .08)
    q = c + d * r * .75
    rod(q - X * r * .95, q + X * r * .95, r * .22, "steel", seg=16)
    cable([q - X * r * .72, q - X * r * .85 + d * r * .7 - Z * r * .5, q + d * r * 1.35 - Z * r * 1.1, q + X * r * .85 + d * r * .7 - Z * r * .5, q + X * r * .72], r * .2, material, res=6)


def connector(loc, d, r=.012, col="anodized"):
    """Circular military connector with knurled ring."""
    c, d = Vector(loc), Vector(d).normalized()
    many([(c + d * r * .12, (r * 2.7, r * 2.7, r * .24), basis(X if abs(d.x) < .8 else Y, d))], "alu", r * .05)
    lathe([(r, 0), (r, r * .8), (r * 1.15, r * .85), (r * 1.15, r * 1.9), (r * .8, r * 2.0), (r * .7, r * 3.0), (r * .45, r * 3.1)], c + d * r * .2, d, col, seg=20)
    return c + d * r * 3.2


def track(circles, x, w, pitch=.062, material="rubber"):
    """Track of separate links round a convex set of wheels given as (y, z, r)."""
    pts = [(y + r * math.cos(a * math.pi / 60), z + r * math.sin(a * math.pi / 60)) for y, z, r in circles for a in range(120)]
    pts = sorted(set(pts))

    def half(ps):
        h = []
        for p in ps:
            while len(h) > 1 and (h[-1][0] - h[-2][0]) * (p[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (p[0] - h[-2][0]) <= 0:
                h.pop()
            h.append(p)
        return h[:-1]
    loop = half(pts) + half(pts[::-1])
    seg = [math.dist(loop[i], loop[(i + 1) % len(loop)]) for i in range(len(loop))]
    n = round(sum(seg) / pitch)
    p = sum(seg) / n
    pads, lugs, horns, pins = [], [], [], []
    i, acc = 0, 0.0
    for k in range(n):
        while acc + seg[i] < k * p:
            acc += seg[i]
            i += 1
        a, b = loop[i], loop[(i + 1) % len(loop)]
        f = (k * p - acc) / seg[i]
        c = V(x, a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f)
        t = V(0, b[0] - a[0], b[1] - a[1]).normalized()
        o = V(0, t.z, -t.y)
        r = Matrix((X, t, o)).transposed()
        if r.determinant() < 0:
            r = Matrix((-X, t, o)).transposed()
        pads.append((c + o * .009, (w, p * .84, .016), r))
        for s in (-1, 1):
            lugs.append((c + o * .024 + X * s * w * .255, (w * .44, p * .38, .017), r))
        horns.append((c - o * .012, (.018, p * .34, .03), r))
        pins.append((c + t * p * .5 + o * .008, (w * 1.05, p * .16, .012), r))
    many(pads, material, .002)
    many(lugs, material, .003)
    many(horns, "castiron", .002)
    many(pins, "castiron", 0)


def roadwheel(c, r, w, side, spokes=6):
    """Dished wheel with rubber tyre, lightening holes and a bolted hub; side is the outward x sign."""
    c = Vector(c)
    lathe([(r * .86, -w / 2), (r * .97, -w / 2), (r, -w * .4), (r, w * .4), (r * .97, w / 2), (r * .86, w / 2), (r * .86, -w / 2)], c, X, "rubber", seg=48)
    d = lathe([(r * .86, -w * .42), (r * .86, w * .42), (r * .80, w * .42), (r * .74, w * .16), (r * .40, w * .10), (r * .34, w * .30), (0, w * .30), (0, -w * .30),
               (r * .34, -w * .30), (r * .40, -w * .10), (r * .74, -w * .16), (r * .80, -w * .42), (r * .86, -w * .42)], c, X, "a_dark", seg=48)
    cs = []
    for k in range(spokes):
        a = 2 * math.pi * k / spokes
        q = c + V(0, math.cos(a), math.sin(a)) * r * .57
        cs.append(rod(q - X * w, q + X * w, r * .115, "a_dark", seg=20))
    cut(d, *cs, bevel=.0015)
    ring_of(hexbolt, c + X * side * w * .30, X * side, r * .25, 6, r=r * .05)
    lathe([(r * .15, 0), (r * .15, r * .10), (r * .11, r * .15), (0, r * .15)], c + X * side * w * .30, X * side, "steel", seg=24)


def smoke(loc, out, n=4, r=.022, L=.10, fan=.16, material="a_olive", pitch=.45):
    """Bank of grenade dischargers on a bracket."""
    c, out = Vector(loc), Vector(out).normalized()
    t = Z.cross(out).normalized()
    many([(c, (n * r * 2.5, .012, r * 2.2), basis(t, Z))], "a_dark", .002)
    for i in range(n):
        k = i - (n - 1) / 2
        d = (out + t * k * fan + Z * pitch).normalized()
        b = c + t * k * r * 2.45 + out * .008
        lathe([(r * .7, 0), (r * 1.02, .006), (r * 1.02, L * .22), (r * .92, L * .25), (r * .92, L), (r * .80, L), (r * .80, L * .72), (0, L * .72)], b, d, material, seg=28)
        disc(b + d * L * .80, d, r * .78, .003, "rubber", bevel=0)


def whip(loc, h, lean=(0, .06)):
    """Radio antenna on a sprung base."""
    c = Vector(loc)
    lathe([(.028, 0), (.028, .012), (.016, .018), (.014, .05), (.018, .055), (.018, .075), (.008, .085)], c, Z, "rubber", seg=20)
    for k in range(6):
        torus(c + Z * (.022 + k * .005), Z, .0155, .0022, "gunmetal", seg=18, rseg=5)
    loft([(c + V(lean[0] * t * t, lean[1] * t * t, .08 + (h - .08) * t), .0035 * (1 - .6 * t), .0035 * (1 - .6 * t)) for t in (0, .2, .4, .6, .8, 1)], "polymer", seg=8, axis_up=(.1, 1, 0))
    ball(c + V(lean[0], lean[1], h), .005, "polymer", seg=8)


def chute(pts, w=.055, h=.018, n=34, material="steel"):
    """Flexible ammunition feed chute: overlapping links following a curve."""
    P = [Vector(p) for p in pts]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    m = (len(P) - 3)
    for k in range(n):
        u = k / (n - 1) * m * .9999
        i = int(u) + 1
        t = u - int(u)
        a, b, c, d = P[i - 1:i + 3]
        q = .5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)
        g = .5 * ((c - a) + 2 * (2 * a - 5 * b + 4 * c - d) * t + 3 * (3 * b - a - 3 * c + d) * t * t)
        out.append((q, g.normalized()))
    L = sum((out[i + 1][0] - out[i][0]).length for i in range(n - 1)) / (n - 1)
    a, b = [], []
    for i, (q, g) in enumerate(out):
        r = basis(Y, g)
        (a if i % 2 else b).append((q, (w, h, L * .92) if i % 2 else (w * .93, h * .8, L * 1.1), r))
    many(a, material, .001)
    many(b, "gunmetal", .001)


# ------------------------------------------------------------------------------------------------ fighter
def fighter():
    """Tracked unmanned ground vehicle with a stabilised remote weapon station."""
    tan, ol = "a_tan", "a_olive"
    part("body")
    tub = prism([(-.70, .33), (-.60, .17), (.60, .17), (.70, .27), (.70, .50), (-.44, .50), (-.70, .40)], .52, tan, bevel=0)
    cs = [rod((-1, y, .335), (1, y, .335), .020, tan) for y in (-.45, -.15, .15, .45)]
    cut(tub, *cs, bevel=.004)
    weld([(-.262, -.60, .172), (-.262, .60, .172)], .004)
    # sponsons and deck plates with gaps
    for s in (-1, 1):
        prism([(-.60, .452), (-.66, .425), (-.67, .432), (-.61, .470), (.66, .470), (.72, .400), (.712, .392), (.655, .452)], .265, tan, at=s * .392, bevel=.002)
        many([(V(s * .272, y, .435), (.02, .012, .07), None) for y in (-.5, -.25, 0, .25, .5)], tan, .001)
        line(screw, (s * .28, -.56, .470), (s * .28, .62, .470), 12, Z, r=.005)
    panel((0, -.27, .500), X, Z, .50, .30, .006, tan, 5, 4, .005)
    panel((0, .50, .500), X, Z, .50, .36, .006, tan, 5, 4, .005)
    for s in (-1, 1):
        lug((s * .20, -.36, .506), Z, Y, .016)
        lug((s * .20, .62, .506), Z, Y, .016)
    # nose: glacis, brush guard, driving camera, lights
    panel((0, -.572, .452), X, V(0, -.359, .933), .46, .24, .008, tan, 4, 2, .006, fix=hexbolt)
    for s in (-1, 1):
        shackle((s * .17, -.665, .25), (0, -1, -.25), .032)
        many([(V(s * .215, -.725, .365), (.075, .05, .062), None)], "a_dark", .004)
        lathe([(.024, 0), (.026, .004), (.026, .012), (.021, .012), (.021, .006), (0, .006)], (s * .215, -.750, .372), -Y, "anodized", seg=28)
        disc((s * .215, -.7575, .372), Y, .020, .002, "glass", bevel=0)
        box((.05, .004, .007), (s * .215, -.751, .345), "a_white", bevel=0)
        cable([(s * .235, -.80, .30), (s * .285, -.80, .32), (s * .285, -.80, .43), (s * .235, -.79, .445), (s * .12, -.79, .445)], .009, "a_dark")
        for z, x in ((.30, .235), (.445, .20)):
            rod((s * x, -.795, z), (s * x, -.69, z if z < .4 else .42), .008, "a_dark", seg=12)
    rod((-.13, -.79, .445), (.13, -.79, .445), .009, "a_dark", seg=16)
    rod((-.24, -.80, .30), (.24, -.80, .30), .009, "a_dark", seg=16)
    many([(V(0, -.715, .372), (.12, .045, .055), None)], "anodized", .003)
    optic((-.028, -.752, .374), -Y, .018, .02)
    optic((.030, -.748, .374), -Y, .011, .02)
    grille((0, -.647, .255), .20, .075, 6, normal=(0, -.848, -.53), up=(0, -.53, .848), depth=.012, material="a_dark")
    # rear: exhaust grille, connector plate, lights
    grille((-.10, .714, .39), .24, .15, 9, normal=(0, 1, 0), depth=.016, material="a_dark")
    panel((.15, .700, .39), X, Y, .15, .16, .006, "a_dark", 3, 3, .005)
    for i, (x, z) in enumerate(((.11, .43), (.15, .43), (.19, .43), (.12, .36), (.18, .36))):
        connector((x, .706, z), Y, .011 if i < 3 else .015)
    for s in (-1, 1):
        shackle((s * .17, .69, .27), (0, 1, -.25), .032)
    # running gear
    whs = [(-.36, .128, .096), (-.12, .128, .096), (.12, .128, .096), (.36, .128, .096)]
    idler, sprk = (-.600, .270, .110), (.600, .275, .118)
    for s in (-1, 1):
        x = s * .395
        track([(y, z, r + .006) for y, z, r in whs + [idler, sprk]], x, .185)
        for y, z, r in whs:
            for dx in (-.045, .045):
                roadwheel((x + dx, y, z), r, .052, s)
            c0 = V(s * .285, y - .12 if y > -.3 else y + .12, .235)
            beam(c0, (s * .285, y, z), (.035, .06), (.03, .045), "a_dark", up=X, bevel=.004)
            disc(c0, X, .034, .05, "castiron")
            ring_of(hexbolt, c0 + X * s * .025, X * s, .022, 6, r=.004)
        for y in (-.24, .24):
            disc((x, y, .372), X, .028, .13, "a_dark")
        for dx in (-.045, .045):
            roadwheel((x + dx, *idler[:2]), idler[2], .042, s, 8)
        q = V(x, *sprk[:2])
        g = disc(q, X, .100, .10, "castiron", bevel=0)
        cut(g, *[rod(q + V(-.2, .07 * math.cos(a), .07 * math.sin(a)), q + V(.2, .07 * math.cos(a), .07 * math.sin(a)), .013, "castiron") for a in [k * math.pi / 4 for k in range(8)]], bevel=.002)
        for dx in (-.05, .05):
            many([(q + V(dx, .112 * math.cos(a), .112 * math.sin(a)), (.012, .034, .022), basis(X, V(0, -math.sin(a), math.cos(a)))) for a in [k * math.pi / 6 for k in range(12)]], "steel", .002)
        disc(q + X * s * .06, X, .055, .03, "a_dark")
        ring_of(hexbolt, q + X * s * .075, X * s, .04, 8, r=.0055)
        beam((s * .285, -.46, .27), (s * .285, -.60, .27), (.03, .05), (.03, .04), "a_dark", up=X)
        # stowage on the sponsons
        yb = .30 if s > 0 else .34
        L = .52 if s > 0 else .40
        bx = many([(V(s * .405, yb, .545), (.215, L, .145), None)], ol, .005)
        many([(V(s * .405, yb, .621), (.225, L + .01, .010), None)], ol, .002)
        for f in (-.33, .33):
            yy = yb + f * L
            many([(V(s * .514, yy, .600), (.007, .026, .048), None), (V(s * .518, yy, .588), (.006, .018, .03), None)], "steel", .001)
            many([(V(s * .405, yy, .628), (.19, .014, .005), None)], "a_dark", .001)
        many([(V(s * .515, yb + dy, .53), (.006, .010, .10), None) for dy in (-.08, 0, .08)], ol, .001)
        for yy in (yb - L / 2 - .004, yb + L / 2 + .004):
            many([(V(s * .405, yy, .56), (.10, .01, .02), None)], "a_dark", .002)
    stencil("BATT 48V  LIFT HERE", (.5135, .30, .505), .017, "a_mark", (1, 0, 0))
    stencil("BATT 48V", (-.5135, .34, .505), .017, "a_mark", (-1, 0, 0))
    # radio, e-stop and front deck kit on the left sponson; tools on the right
    many([(V(-.40, -.09, .515), (.17, .26, .085), None)], "a_dark", .004)
    many([(V(-.40, -.09 + (i - 6) * .019, .564), (.15, .004, .016), None) for i in range(13)], "alu", 0)
    a = connector((-.34, -.222, .515), -Y, .009)
    b = connector((-.40, -.222, .515), -Y, .009)
    connector((-.455, -.222, .515), -Y, .009)
    loom([a, a + V(0, -.05, 0), (-.30, -.30, .53), (-.24, -.22, .53), (-.20, -.12, .56)], 4, .004, .005)
    whip((-.45, .08, .565), .72, (0, .10))
    whip((.45, -.02, .47), .60, (0, .10))
    disc((.40, -.36, .485), Z, .034, .03, "a_dark")
    lathe([(.020, 0), (.020, .012), (.028, .016), (.028, .026), (.022, .032), (0, .033)], (.40, -.36, .50), Z, paint("a_red", "#7E2219", wear=.3, rough=.5), seg=28)
    many([(V(.40, -.20, .492), (.16, .15, .04), None)], "a_dark", .004)
    line(screw, (.34, -.255, .512), (.46, -.255, .512), 4, Z, r=.004)
    line(screw, (.34, -.145, .512), (.46, -.145, .512), 4, Z, r=.004)
    stencil("UGV-A  0417", (.262, .0, .30), .001, "a_mark", (1, 0, 0))
    stencil("0417", (0, -.603, .4495), .045, "a_mark", (0, -.359, .933), (0, .933, .359))

    # pedestal and slew ring
    part("pedestal")
    lathe([(.185, 0), (.185, .014), (.150, .018), (.135, .12), (.160, .135), (.160, .150)], (0, .08, .500), Z, ol, seg=56)
    ring_of(hexbolt, (0, .08, .514), Z, .168, 16, r=.007)
    for k in range(8):
        a = k * math.pi / 4 + .2
        u = V(math.cos(a), math.sin(a), 0)
        beam(V(0, .08, .52) + u * .172, V(0, .08, .625) + u * .138, (.008, .012), (.008, .012), ol, up=u, bevel=.001)
    lathe([(.158, 0), (.172, .004), (.172, .030), (.158, .034)], (0, .08, .652), Z, "anodized", seg=64)
    many([(V(0, .08, .669) + V(math.cos(a), math.sin(a), 0) * .172, (.008, .005, .022), Matrix.Rotation(a, 3, "Z")) for a in [k * math.pi / 36 for k in range(72)]], "steel", 0)
    actuator((.185, .20, .72), Z, .045, .12, "anodized")
    # station base plate and yoke
    st = prism([(-.17, -.10), (-.12, -.16), (.12, -.16), (.17, -.10), (.17, .22), (.10, .28), (-.10, .28), (-.17, .22)], .022, ol, axis="z", at=.698, bevel=.003)
    many([(V(0, .10, .745), (.22, .24, .072), None)], ol, .005)
    line(screw, (-.09, -.0215, .745), (.09, -.0215, .745), 4, -Y, r=.005)
    grille((0, .222, .745), .14, .045, 4, normal=(0, 1, 0), depth=.008, material="a_dark")
    gz = 1.085
    for s in (-1, 1):
        arm = prism([(-.02, .71), (.20, .71), (.165, .93), (.135, gz + .06), (.045, gz + .06), (.015, .93)], .024, ol, at=s * .135, bevel=0)
        cut(arm, prism([(.045, .77), (.150, .77), (.128, .93), (.055, .93)], .2, ol, at=s * .135, bevel=0),
            rod((s * .135 - .1, .09, gz), (s * .135 + .1, .09, gz), .030, ol), bevel=.003)
        line(screw, (s * .148, .01, .727), (s * .148, .17, .727), 4, X * s, r=.005)
        disc((s * .15, .09, gz), X, .048, .022, "alu")
        ring_of(screw, (s * .161, .09, gz), X * s, .037, 8, r=.0042)
    actuator((.200, .09, gz), X, .052, .085, "anodized")
    # gun: receiver in a soft-recoil cradle
    part("gun")
    for s in (-1, 1):
        many([(V(s * .088, -.02, gz - .055), (.012, .50, .030), None), (V(s * .088, .09, gz - .015), (.014, .10, .09), None)], "alu", .002)
        rod((s * .088, -.27, gz - .055), (s * .088, -.42, gz - .055), .009, "chrome")
        lathe([(.016, 0), (.016, .11), (.012, .12)], (s * .088, -.26, gz - .055), Y, "gunmetal", seg=24)
    many([(V(0, -.41, gz - .052), (.20, .022, .034), None), (V(0, .22, gz - .055), (.20, .022, .034), None)], "alu", .003)
    rec = box((.082, .44, .115), (0, .02, gz), "parkerized", bevel=0)
    cut(rec, box((.05, .12, .05), (.05, -.05, gz + .028), "parkerized", bevel=0), box((.012, .20, .016), (-.042, .06, gz + .02), "parkerized", bevel=0),
        box((.05, .06, .05), (-.05, -.10, gz - .02), "parkerized", bevel=0), bevel=.002)
    cov = many([(V(0, -.03, gz + .069), (.086, .25, .024), None)], "parkerized", .004)
    many([(V(0, -.03 + (i - 3) * .032, gz + .083), (.060, .012, .005), None) for i in range(7)], "parkerized", .001)
    many([(V(0, .245, gz), (.070, .035, .095), None), (V(0, .275, gz + .01), (.035, .03, .05), None)], "parkerized", .003)
    for s in (-1, 1):
        line(screw, (s * .041, .06, gz - .042), (s * .041, .21, gz - .042), 5, X * s, r=.0045)
    rod((-.045, .10, gz + .02), (-.085, .10, gz + .02), .007, "steel")
    jacket = rod((0, -.20, gz + .012), (0, -.44, gz + .012), .034, "parkerized", seg=40)
    hs = []
    for i in range(5):
        for k in range(4):
            a = k * math.pi / 4 + (i % 2) * math.pi / 8
            u = V(math.cos(a), 0, math.sin(a)) * .1
            c = V(0, -.235 - i * .042, gz + .012)
            hs.append(rod(c - u, c + u, .0095, "parkerized", seg=16))
    cut(jacket, rod((0, -.19, gz + .012), (0, -.5, gz + .012), .027, "parkerized"), *hs, bevel=.0008)
    lathe([(.022, 0), (.022, .34), (.0175, .36), (.0165, .70), (.0165, .74)], (0, -.18, gz + .012), -Y, "gunmetal", seg=36)
    mb = lathe([(.017, 0), (.027, .008), (.027, .085), (.022, .092), (.010, .092), (.010, .02), (0, .02)], (0, -.90, gz + .012), -Y, "gunmetal", seg=36)
    cut(mb, *[box((.08, .009, .026), (0, -.925 - i * .017, gz + .012), "gunmetal", bevel=0) for i in range(3)], bevel=.001)
    rod((0, -.24, gz + .062), (0, -.55, gz + .046), .010, "gunmetal", seg=24)
    disc((0, -.55, gz + .030), Y, .030, .03, "gunmetal")
    # ammunition can and feed chute, on the outside of the left arm
    part("ammo")
    many([(V(.345, .08, .935), (.155, .36, .245), None)], ol, .006)
    many([(V(.345, .08, 1.066), (.165, .37, .014), None)], ol, .003)
    many([(V(.345 + dx, .08 + dy, .935), (.158 if dx == 0 else .012, .012 if dx == 0 else .30, .22 if dx == 0 else .012), None) for dx, dy in ((0, -.13), (0, .13))], ol, .002)
    many([(V(.426, .08, 1.04), (.01, .045, .06), None), (V(.432, .08, 1.02), (.008, .03, .035), None), (V(.345, -.104, 1.03), (.05, .008, .05), None)], "steel", .0015)
    many([(V(.24, .08, .84), (.09, .26, .012), None), (V(.24, -.02, .805), (.10, .012, .07), None), (V(.24, .18, .805), (.10, .012, .07), None)], "a_dark", .002)
    stencil("7.62 LINKED", (.4235, .08, .945), .022, "a_mark", (1, 0, 0))
    stencil("600 RDS", (.4235, .08, .905), .016, "a_mark", (1, 0, 0))
    many([(V(.315, -.03, 1.085), (.055, .085, .030), None)], "steel", .002)
    chute([(.315, -.03, 1.09), (.300, -.035, 1.165), (.225, -.045, 1.205), (.130, -.05, 1.175), (.052, -.05, gz + .030)], .070, .020, 40)
    # sensor pod on the right arm: day zoom, thermal, laser rangefinder, all different
    part("sensors")
    many([(V(-.195, .09, gz), (.07, .07, .05), None)], "alu", .003)
    pod = many([(V(-.300, .06, gz + .03), (.150, .27, .235), None)], "anodized", 0)
    cut(pod, box((.2, .02, .2), (-.300, .215, gz + .20), "anodized", rot=(45, 0, 0), bevel=0), bevel=.005)
    many([(V(-.300, .035, gz + .153), (.166, .36, .006), None)], ol, .001)
    many([(V(-.300 + s * .080, .035, gz + .115), (.006, .36, .076), None) for s in (-1, 1)], ol, .001)
    for y in (-.05, .06, .17):
        for s in (-1, 1):
            screw((-.300 + s * .083, y, gz + .13), X * s, r=.0045)
    panel((-.300, -.075, gz + .03), X, -Y, .138, .222, .010, "alu", 3, 4, .0045, fmat="gunmetal")
    optic((-.300, -.104, gz + .078), -Y, .047, .02)
    many([(V(-.313, -.090, gz - .008), (.080, .020, .054), None)], "gunmetal", .003)                       # thermal window
    many([(V(-.313, -.1005, gz - .008), (.066, .002, .040), None)], "lensblue", 0)
    optic((-.262, -.092, gz - .020), -Y, .013, .008)
    many([(V(-.300, -.088, gz - .058), (.07, .012, .018), None)], "gunmetal", .002)
    disc((-.318, -.095, gz - .058), Y, .006, .003, "glass", bevel=0)
    disc((-.286, -.095, gz - .058), Y, .006, .003, "glass", bevel=0)
    many([(V(-.377, .06 + (i - 5) * .018, gz + .01), (.008, .004, .11), None) for i in range(11)], "anodized", 0)
    p = connector((-.300, .198, gz + .02), Y, .013)
    q = connector((-.330, .198, gz - .04), Y, .010)
    loom([p, p + Y * .05, (-.24, .29, gz - .10), (-.14, .27, .90), (-.10, .225, .78)], 6, .0045, .007)
    loom([(.06, .24, .80), (.10, .27, .92), (.14, .20, 1.02), (.19, .15, gz - .03)], 4, .004, .006, seed=4)
    hose([(-.10, .22, .74), (-.17, .27, .66), (-.14, .33, .56), (-.10, .36, .51)], .010)
    # smoke dischargers on the base plate
    part("smoke")
    for s in (-1, 1):
        beam((s * .15, -.07, .712), (s * .235, -.135, .735), (.03, .012), (.03, .012), "a_dark", up=Z)
        smoke((s * .245, -.145, .755), (s * .75, -1, 0), 4, .021, .095)
    # met mast
    part("mast")
    many([(V(0, .305, .72), (.05, .06, .012), None)], "a_dark", .002)
    rod((0, .315, .72), (0, .315, 1.42), .010, "a_olive")
    for z in (.95, 1.22):
        disc((0, .315, z), Z, .015, .018, "gunmetal")
    lathe([(.020, 0), (.032, .006), (.032, .016), (.020, .02)], (0, .315, 1.42), Z, "alu", seg=28)
    for k in range(3):
        a = k * 2.094
        rod((.024 * math.cos(a), .315 + .024 * math.sin(a), 1.44), (.024 * math.cos(a), .315 + .024 * math.sin(a), 1.49), .0025, "alu", seg=8)
    lathe([(.030, 0), (.034, .006), (.034, .014), (.012, .026), (0, .027)], (0, .315, 1.49), Z, "a_white", seg=28)
    disc((0, .315, 1.518), Z, .004, .004, "led_red", bevel=0)


# ------------------------------------------------------------------------------------------------ scout
def scout():
    """Folding six-rotor reconnaissance drone with a stabilised two-lens camera."""
    z = .40
    part("body")
    outline = [(.115 * math.cos(a), .150 * math.sin(a)) for a in [math.pi / 12 + k * math.pi / 6 for k in range(12)]]
    for h, k in ((z - .020, 1), (z + .020, 1)):
        pl = prism([(x * k, y * k) for x, y in outline], .004, "carbon", axis="z", at=h, bevel=0)
        cut(pl, *[box((.022, .07, .05), (x, 0, h), "carbon", bevel=0) for x in (-.045, .045)], *[rod((0, y, h - .05), (0, y, h + .05), .012, "carbon") for y in (-.10, .10)], bevel=.0005)
    for a in [k * math.pi / 6 for k in range(12)]:
        q = V(.100 * math.cos(a), .132 * math.sin(a), 0)
        rod(q + Z * (z - .018), q + Z * (z + .018), .0035, "alu", seg=6)
        screw(q + Z * (z + .022), Z, r=.0036, material="steel")
        screw(q + Z * (z - .022), -Z, r=.0036, material="steel")
    # sealed avionics case with cooling fins, battery strapped above
    many([(V(0, .02, z + .040), (.120, .175, .036), None)], "a_olive", .004)
    many([(V(s * .063, .02 + (i - 7) * .010, z + .040), (.007, .003, .030), None) for s in (-1, 1) for i in range(15)], "anodized", 0)
    many([(V(0, .02, z + .088), (.092, .185, .058), None)], "polymer", .005)
    many([(V(0, .02 + s * .0945, z + .088), (.080, .006, .046), None) for s in (-1, 1)], "a_olive", .002)
    for y in (-.035, .075):
        many([(V(0, y, z + .1185), (.098, .020, .002), None), (V(.0475, y, z + .088), (.002, .020, .062), None), (V(-.0475, y, z + .088), (.002, .020, .062), None)], "canvas", 0)
        many([(V(.020, y, z + .121), (.018, .026, .004), None)], "gunmetal", .001)
    stencil("LI-ION 22.2V 16AH", (.0465, .02, z + .092), .0085, "a_white", (1, 0, 0))
    stencil("LI-ION 22.2V 16AH", (-.0465, .02, z + .092), .0085, "a_white", (-1, 0, 0))
    for i in range(4):
        disc((-.024 + i * .007, -.0772, z + .103), Y, .0014, .001, "led_green" if i < 3 else "polymer", bevel=0)
    for s, m in ((-1, paint("a_wred", "#6E1C15", wear=.0, rough=.5, streak=0)), (1, "cablejacket")):
        cable([(s * .012, .115, z + .095), (s * .014, .145, z + .092), (s * .020, .150, z + .060), (s * .022, .125, z + .030)], .0032, m)
    many([(V(0, .150, z + .070), (.034, .014, .012), None)], "polymer", .002)
    # nose sensor block
    many([(V(0, -.105, z + .038), (.060, .044, .030), None)], "a_olive", .003)
    optic((-.012, -.130, z + .040), -Y, .0095, .008)
    disc((.014, -.1285, z + .040), Y, .0045, .004, "glass")
    # arms
    R0 = .385
    for k in range(6):
        a = math.radians(30 + 60 * k)
        u, t = V(math.cos(a), math.sin(a), 0), V(-math.sin(a), math.cos(a), 0)
        part("arm_%d" % (k + 1))
        r0 = .085 + .035 * abs(math.sin(a))
        b = basis(u, Z)
        h = u * (r0 + .040) + Z * z
        cl = many([(h, (.062, .036, .034), b)], "anodized", 0)
        cut(cl, many([(h + u * .012 - Z * .017, (.05, .0025, .02), b)], "anodized", 0), many([(h + u * .02, (.012, .06, .012), b)], "anodized", 0), bevel=.0015)
        rod(h - u * .018 - Z * .024, h - u * .018 + Z * .026, .0065, "steel", seg=20)
        disc(h - u * .018 + Z * .024, Z, .011, .006, "gunmetal")
        for q in (.006, .026):
            screw(h + u * q + t * .018 + Z * -.010, t, r=.003, material="steel")
            screw(h + u * q - t * .018 + Z * -.010, -t, r=.003, material="steel")
        many([(h + u * .008 + t * .0225 + Z * .006, (.036, .004, .010), b)], "a_tan", .001)
        rod(h + u * .02, u * (R0 - .01) + Z * z, .0125, "carbon", seg=28)
        # motor lead along the arm, speed controller under it
        for d in (-1, 0, 1):
            cable([h + u * .03 - Z * .015 + t * d * .004, u * .24 - Z * -(z - .0155) + t * d * .004, u * (R0 - .03) + Z * (z - .0155) + t * d * .004], .0017, "cablejacket")
        e = u * .245 + Z * (z - .023)
        many([(e, (.055, .026, .012), b)], "anodized", .001)
        many([(e - Z * .009 + u * (i - 4) * .006, (.002, .024, .008), b) for i in range(9)], "alu", 0)
        for q in (.205, .285, .325):
            torus(u * q + Z * z, u, .0135, .0012, "polymer", seg=20, rseg=5)
        # motor mount and outrunner
        c = u * R0 + Z * z
        many([(c + Z * -.002, (.052, .030, .030), b)], "anodized", .003)
        disc(c + Z * .0145, Z, .0265, .004, "alu")
        ring_of(screw, c + Z * -.017, -Z, .0125, 4, start=a, r=.0026, material="steel")
        disc(c + Z * .0205, Z, .0225, .009, "copper", bevel=0)
        many([(c + Z * .0205 + V(math.cos(j), math.sin(j), 0) * .0205, (.008, .0035, .009), Matrix.Rotation(j, 3, "Z")) for j in [i * math.pi / 6 for i in range(12)]], "gunmetal", 0)
        bell = lathe([(.0270, 0), (.0280, .002), (.0280, .015), (.0245, .0205), (.008, .0215)], c + Z * .0245, Z, "anodized", seg=48)
        many([(c + Z * .0462 + V(math.cos(j), math.sin(j), 0) * .0155, (.011, .0042, .0018), Matrix.Rotation(j, 3, "Z")) for j in [i * math.pi / 4 for i in range(8)]], "polymer", 0)
        disc(c + Z * .036, Z, .0284, .002, "a_tan", bevel=0)
        rotor(c + Z * .056, .178, 2, pitch=.38 if k % 2 else -.38, chord=.125, phase=.5 + k * 1.1)
        disc(c + Z * .049, Z, .010, .012, "anodized")
        # tiny marker lamp under each motor
        disc(c - Z * .020, Z, .0045, .003, "led_red" if k in (3, 4) else "led_green" if k in (0, 5) else "led_white", bevel=0)
        many([(c - Z * .017 + u * .014, (.014, .012, .005), b)], "polymer", .001)
    # landing gear
    part("skids")
    for s in (-1, 1):
        for y in (-.055, .075):
            top, bot = V(s * .070, y, z - .024), V(s * .165, y * 1.35, .012)
            many([(top + Z * -.004, (.032, .026, .016), None)], "anodized", .002)
            rod(top, bot, .0065, "carbon", seg=20)
            many([(bot + Z * .004, (.022, .024, .022), None)], "polymer", .003)
            screw(bot + V(s * .011, 0, .004), X * s, r=.003, material="steel")
        rod((s * .165, -.17, .012), (s * .165, .19, .012), .0065, "carbon", seg=20)
        for y in (-.150, .165):
            rod((s * .165, y - .025, .012), (s * .165, y + .025, .012), .0118, "rubber", seg=20)
        cable([(s * .055, .10, z - .024), (s * .085, .10, z - .10), (s * .13, .102, .14), (s * .162, .11, .02)], .002, "cablejacket")
    # stabilised camera
    part("gimbal")
    y0 = -.075
    many([(V(0, y0, z - .028), (.075, .075, .003), None), (V(0, y0, z - .050), (.070, .070, .003), None)], "carbon", .0005)
    for sx in (-1, 1):
        for sy in (-1, 1):
            lathe([(.004, 0), (.0068, .005), (.0068, .012), (.004, .018)], (sx * .028, y0 + sy * .028, z - .048), Z, "rubber", seg=16)
    lathe([(.026, 0), (.027, .003), (.027, .020), (.022, .024)], (0, y0, z - .052), -Z, "anodized", seg=40)
    many([(V(0, y0 + .022, z - .080), (.026, .062, .010), None), (V(0, y0 + .050, z - .110), (.026, .010, .066), None)], "anodized", .003)
    lathe([(.021, 0), (.022, .002), (.022, .018), (.018, .020)], (0, y0 + .045, z - .138), -Y, "anodized", seg=40)
    many([(V(.026, y0 + .022, z - .138), (.050, .008, .022), None), (V(.0555, y0 - .004, z - .138), (.008, .060, .024), None)], "anodized", .002)
    lathe([(.018, 0), (.019, .002), (.019, .014), (.015, .016)], (.052, y0 - .024, z - .138), -X, "anodized", seg=36)
    cam = many([(V(-.004, y0 - .024, z - .138), (.074, .070, .062), None)], "a_olive", 0)
    cut(cam, box((.10, .02, .02), (0, y0 + .014, z - .104), "a_olive", rot=(45, 0, 0), bevel=0), bevel=.003)
    panel((-.004, y0 - .059, z - .138), X, -Y, .066, .054, .003, "anodized", 2, 2, .0022)
    optic((-.016, y0 - .074, z - .134), -Y, .0195, .012)
    optic((.018, y0 - .070, z - .128), -Y, .0105, .008)
    disc((.018, y0 - .0635, z - .150), Y, .0045, .003, "glass", bevel=0)
    many([(V(-.042, y0 - .024 + (i - 4) * .006, z - .138), (.004, .0022, .045), None) for i in range(9)], "anodized", 0)
    cable([(-.01, y0 + .045, z - .055), (-.03, y0 + .060, z - .075), (-.03, y0 + .060, z - .12), (-.015, y0 + .02, z - .145)], .0022, "cablejacket")
    # satellite receiver on its mast, data-link antennas
    part("mast")
    many([(V(.030, .118, z + .026), (.026, .022, .010), None)], "anodized", .002)
    rod((.030, .118, z + .025), (.030, .118, z + .160), .0042, "carbon", seg=16)
    lathe([(.020, 0), (.030, .002), (.031, .010), (.026, .015), (0, .017)], (.030, .118, z + .160), Z, "a_white", seg=40)
    cable([(.034, .118, z + .160), (.042, .122, z + .10), (.036, .116, z + .035)], .0016, "cablejacket")
    for s in (-1, 1):
        q = V(s * .060, .145, z + .004)
        many([(q, (.012, .02, .012), None)], "anodized", .001)
        disc(q + Y * .012, Y, .005, .008, "brass", bevel=0)
        rod(q + Y * .014, q + V(s * .025, .045, .115), .0042, "polymer", r2=.0032, seg=14)


# ------------------------------------------------------------------------------------------------ heavy
def _gunbarrel(c, L, r):
    c = Vector(c)
    lathe([(r * 2.3, 0), (r * 2.3, .20), (r * 1.95, .23), (r * 1.95, .46), (r * 1.55, .50), (r * 1.45, .54), (r * 1.15, L * .62), (r * 1.05, L)], c, -Y, "a_dark", seg=44)
    for y in (.04, .10, .16):
        torus(c - Y * y, Y, r * 2.3, .005, "a_dark", seg=44, rseg=8)
    for y in (.60, .95, 1.3):
        disc(c - Y * y, Y, r * 1.62, .022, "gunmetal")
    m = lathe([(r * 1.05, 0), (r * 1.75, .015), (r * 1.75, .19), (r * 1.55, .21), (r * .62, .21), (r * .62, .03), (0, .03)], c - Y * L, -Y, "gunmetal", seg=44)
    cut(m, *[box((r * 5, .022, r * 1.7), c - Y * (L + .06 + i * .045), "gunmetal", bevel=0) for i in range(3)], bevel=.002)


def heavy():
    """Six-wheeled unmanned armoured vehicle with a low autocannon turret."""
    tan, ol, dk = "a_tan", "a_olive", "a_dark"
    part("hull")
    prism([(-2.02, .98), (-1.70, .56), (1.90, .56), (2.10, .82), (2.10, 1.12), (-2.02, 1.12)], 1.26, tan, bevel=.008)
    up = convex([V(s * x, y, z) for s in (-1, 1) for x, y, z in
                 ((1.06, 2.12, 1.08), (1.06, 2.12, 1.20), (.84, 2.06, 1.50), (1.06, -1.20, 1.08), (1.06, -1.24, 1.20), (.84, -.86, 1.50), (.80, -2.16, 1.02), (.80, -2.18, 1.08))], tan, 0)
    finish(up, .008)
    for s in (-1, 1):
        weld([(s * 1.062, -1.22, 1.20), (s * 1.062, 2.12, 1.20)], .007, dk)
    # add-on armour: separate tiles with gaps on glacis and sides, stood off on bolts
    gn = (V(0, -.86, 1.50) - V(0, -2.18, 1.08))
    gv = gn.normalized()
    gnn = V(0, -gv.z, gv.y)
    for r_, (f, hh) in enumerate(((.17, .36), (.47, .36), (.77, .36))):
        q = V(0, -2.18, 1.08).lerp(V(0, -.86, 1.50), f)
        for x in ((-.36, .36) if r_ == 0 else (-.565, 0, .565)):
            panel(q + X * x + gnn * .022, X, gnn, .68 if r_ == 0 else .545, hh, .028, tan, 3, 2, .013, inset=.045, fix=hexbolt, bevel=.004, fmat="gunmetal")
    for s in (-1, 1):
        a, b = V(s * 1.06, 0, 1.20), V(s * .84, 0, 1.50)
        d = (b - a).normalized()
        n = V(s * d.z, 0, abs(d.x))
        for i in range(5):
            y = -.72 + i * .565
            if s < 0 and i == 3:
                continue
            panel(a.lerp(b, .5) + Y * y + n * .022, Y, n, .545, .325, .028, tan, 3, 2, .012, inset=.04, fix=hexbolt, bevel=.004, fmat="gunmetal")
    # exhaust and cooling on the right flank
    a, b = V(-1.06, 0, 1.20), V(-.84, 0, 1.50)
    d = (b - a).normalized()
    n = V(-d.z, 0, abs(d.x))
    grille(a.lerp(b, .5) + Y * .975 + n * .035, .46, .24, 10, normal=n, up=d, depth=.03, material=dk)
    # deck: hatches, vision blocks, lifting eyes, engine louvres
    for x in (-.40, .40):
        grille((x, 1.62, 1.528), .60, .62, 16, normal=Z, up=Y, depth=.03, material=dk)
    for s in (-1, 1):
        lug((s * .74, -.72, 1.50), Z, Y, .038, dk)
        lug((s * .74, 1.96, 1.50), Z, Y, .038, dk)
    panel((.0, 1.12, 1.50), X, Z, .5, .22, .012, tan, 4, 2, .009, fix=hexbolt)
    # nose kit
    many([(V(0, -2.12, .93), (1.30, .05, .10), None)], dk, .008)
    line(hexbolt, (-.58, -2.146, .93), (.58, -2.146, .93), 9, -Y, r=.012, material="gunmetal")
    for s in (-1, 1):
        shackle((s * .43, -1.93, .80), (0, -1, -.35), .070)
        c = V(s * .68, -2.10, 1.20)
        many([(c + V(0, .07, -.05), (.26, .20, .02), None), (c, (.24, .10, .115), None)], dk, .005)
        for dx, r in ((-.055, .040), (.055, .032)):
            lathe([(r * 1.12, 0), (r * 1.18, .006), (r * 1.18, .02), (r, .02), (r, .008), (0, .008)], c + V(dx, -.05, .005), -Y, "anodized", seg=36)
            disc(c + V(dx, -.063, .005), Y, r * .97, .003, "glass", bevel=0)
        box((.09, .004, .010), c + V(0, -.0515, -.046), "a_white", bevel=0)
        for dx in (-.135, 0, .135):
            cable([c + V(dx, .06, -.07), c + V(dx, -.10, -.06), c + V(dx, -.105, .05), c + V(dx, .02, .095), c + V(dx, .12, .06)], .007, dk)
        rod(c + V(-.135, -.104, 0), c + V(.135, -.104, 0), .006, dk, seg=12)
    many([(V(0, -2.17, 1.13), (.20, .09, .09), None)], dk, .005)
    optic((-.035, -2.225, 1.135), -Y, .028, .02)
    optic((.045, -2.220, 1.135), -Y, .017, .015)
    lathe([(.09, -.09), (.09, .09)], (0, -2.02, .76), X, "castiron", seg=32)
    for x in range(-8, 9):
        torus((x * .010, -2.02, .76), X, .094, .0055, "steel", seg=36, rseg=6)
    for s in (-1, 1):
        disc((s * .11, -2.02, .76), X, .125, .02, dk)
    # running gear
    for s in (-1, 1):
        for i, y in enumerate((-1.36, .06, 1.42)):
            c = V(s * .915, y, .50)
            part("wheel_%s%d" % ("RL"[s > 0], i + 1))
            tread(c, X, .50, .335, lugs=24, hub=dk)
            lathe([(.13, 0), (.13, .05), (.10, .08), (.06, .085), (.055, .11), (0, .11)], c + X * s * .08, X * s, dk, seg=36)
            ring_of(hexbolt, c + X * s * .13, X * s, .110, 10, r=.010)
            for k in range(8):
                t = k * math.pi / 4 + .2
                u = V(0, math.cos(t), math.sin(t))
                beam(c + X * s * .075 + u * .13, c + X * s * .125 + u * .27, (.05, .018), (.075, .018), dk, up=X, bevel=.003)
            part("hull")
            for zz, y2 in ((.42, .16), (.70, .12)):
                for sy in (-1, 1):
                    beam((s * .60, y + sy * y2, zz + .03), (s * .76, y, zz), (.05, .06), (.05, .05), "castiron", bevel=.006)
                ball((s * .765, y, zz), .045, "steel", seg=16)
            beam((s * .765, y, .38), (s * .765, y, .74), (.07, .10), (.07, .10), "castiron", bevel=.008)
            rod((s * .60, y, .52), (s * .80, y, .50), .035, "steel")
            cylinder((s * .72, y + .16, .44), (s * .66, y + .16, .98), .042, barrel=dk)
        # skirts between the wheels, arches and steps
        for y in (-.65, .74):
            panel((s * 1.02, y, .98), Y, X * s, .36, .26, .014, tan, 2, 2, .010, inset=.03, fix=hexbolt, fmat="gunmetal")
            many([(V(s * .82, y, .66), (.34, .30, .24), None)], ol, .008)
            many([(V(s * .995, y + dy, .72), (.012, .035, .07), None) for dy in (-.09, .09)], "steel", .002)
            many([(V(s * 1.0, y, .515), (.05, .30, .018), None)], dk, .003)
        for y in (-1.36, .06, 1.42):
            for dy in (-.53, .53):
                many([(V(s * .92, y + dy, 1.065), (.29, .010, .11), Matrix.Rotation(-dy * .7, 3, "X"))], "rubber", .002)
        # slat screen over the rear half
        x = s * 1.30
        many([(V(x, 1.35, .98 + i * .062), (.030, 1.50, .008), None) for i in range(9)], dk, .001)
        for y in (.62, 1.10, 1.60, 2.08):
            many([(V(x - s * .012, y, 1.228), (.012, .035, .54), None)], dk, .002)
            for z in (1.10, 1.36):
                rod((s * (1.06 if z < 1.2 else .97), y, z), (x - s * .01, y, z), .014, dk, seg=14)
                hexbolt((x + s * -.004, y, z), X * s, r=.012, material="gunmetal")
    # rear plate
    panel((0, 2.105, .96), X, Y, .70, .26, .014, tan, 4, 2, .012, fix=hexbolt)
    for s in (-1, 1):
        shackle((s * .45, 2.08, .72), (0, 1, -.3), .070)
        many([(V(s * .92, 2.14, 1.15), (.14, .05, .08), None)], dk, .004)
        box((.05, .004, .02), (s * .94, 2.167, 1.16), "led_red", bevel=0)
    stencil("AV-6  21", (1.0275, -.65, 1.00), .001, "a_mark", (1, 0, 0))

    # turret
    part("turret")
    ty = .10
    lathe([(.60, 0), (.60, .02), (.56, .03), (.56, .07)], (0, ty, 1.50), Z, dk, seg=64)
    ring_of(hexbolt, (0, ty, 1.52), Z, .582, 28, r=.010, material="gunmetal")
    body = convex([V(s * x, y, z) for s in (-1, 1) for x, y, z in
                   ((.30, -.72, 1.60), (.30, -.74, 1.72), (.24, -.42, 1.97), (.54, -.42, 1.58), (.60, -.38, 1.70), (.44, -.24, 1.98),
                    (.54, .72, 1.58), (.60, .74, 1.70), (.44, .70, 1.98))], ol, 0)
    cut(body, box((.24, .5, .25), (0, -.70, 1.775), ol, bevel=0), bevel=.007)
    # turret add-on tiles
    for s in (-1, 1):
        a, b = V(s * .60, 0, 1.70), V(s * .44, 0, 1.98)
        d = (b - a).normalized()
        n = V(s * d.z, 0, abs(d.x))
        for y in (-.09, .22, .53):
            panel(a.lerp(b, .5) + Y * y + n * .014, Y, n, .295, .27, .024, ol, 2, 2, .011, inset=.035, fix=hexbolt, bevel=.004, fmat="gunmetal")
        e0, e1 = V(s * .30, -.73, 0), V(s * .60, -.40, 0)
        t = (e1 - e0).normalized()
        n = V(s * abs(t.y), -abs(t.x), .62).normalized()
        q = V(s * .43, -.53, 1.80)
        panel(q + n * .02, t, n, .34, .24, .024, ol, 2, 2, .011, inset=.035, fix=hexbolt, bevel=.004, fmat="gunmetal")
        smoke((s * .66, .30, 1.665), (s * 1, -.55, 0), 4, .040, .19, .14, dk, .55)
        beam((s * .56, .30, 1.65), (s * .66, .30, 1.655), (.10, .03), (.10, .03), dk)
    # mantlet, cannon, coaxial gun
    part("cannon")
    gz = 1.79
    many([(V(0, -.66, gz), (.225, .22, .235), None)], dk, .012)
    rod((-.17, -.58, gz), (.17, -.58, gz), .05, "steel")
    many([(V(0, -.775, gz), (.185, .02, .185), None)], dk, .004)
    for sx in (-1, 1):
        for sz in (-1, 1):
            hexbolt((sx * .075, -.785, gz + sz * .075), -Y, r=.010, material="gunmetal")
    _gunbarrel((0, -.78, gz), 1.42, .026)
    rod((.075, -.78, gz + .075), (.075, -1.16, gz + .075), .012, "gunmetal")
    part("turret")
    # roof: ammunition hatch, stowage bin, cooling pack
    many([(V(.0, .06, 1.99), (.50, .40, .016), None)], ol, .004)
    for s in (-1, 1):
        rod((s * .17, .275, 2.0), (s * .10, .275, 2.0), .012, dk, seg=14)
    line(screw, (-.22, -.115, 1.998), (.22, -.115, 1.998), 7, Z, r=.008)
    many([(V(0, .02, 2.005), (.14, .02, .014), None)], dk, .003)
    many([(V(0, .90, 1.80), (.98, .34, .26), None)], ol, .008)
    many([(V(-.40 + i * .16, 1.075, 1.80), (.02, .012, .24), None) for i in range(6)], ol, .002)
    many([(V(0, .90, 1.938), (1.0, .36, .014), None)], ol, .003)
    for x in (-.30, .30):
        many([(V(x, 1.077, 1.90), (.05, .014, .08), None)], "steel", .002)
    grille((0, .55, 1.995), .62, .22, 8, normal=Z, up=Y, depth=.016, material=dk)
    # sighting head: one tall armoured box with stacked windows, off-centre
    part("sight")
    c = V(-.30, -.02, 2.02)
    lathe([(.125, 0), (.125, .035), (.10, .045), (.10, .09)], c, Z, "anodized", seg=48)
    ring_of(screw, c + Z * .035, Z, .112, 12, r=.006)
    hd = many([(c + Z * .225, (.225, .25, .27), None)], ol, 0)
    cut(hd, box((.4, .1, .1), c + V(0, -.125, .36), ol, rot=(45, 0, 0), bevel=0), box((.4, .08, .08), c + V(0, .125, .36), ol, rot=(45, 0, 0), bevel=0), bevel=.006)
    panel(c + V(0, -.125, .205), X, -Y, .20, .20, .010, "anodized", 3, 3, .006)
    optic(c + V(-.035, -.155, .235), -Y, .052, .025)
    optic(c + V(.058, -.148, .165), -Y, .028, .018)
    optic(c + V(.060, -.144, .245), -Y, .018, .012)
    many([(c + V(0, -.165, .315), (.225, .09, .008), None)], ol, .002)
    many([(c + V(-.117, (i - 4) * .022, .20), (.010, .005, .14), None) for i in range(9)], "anodized", 0)
    # mast with weather sensor and radar plate
    part("mast")
    m = V(.36, .56, 1.98)
    many([(m + Z * .012, (.13, .13, .024), None)], dk, .003)
    for sx in (-1, 1):
        for sy in (-1, 1):
            hexbolt(m + V(sx * .05, sy * .05, .024), Z, r=.008)
    rod(m, m + Z * .34, .026, dk)
    rod(m + Z * .34, m + Z * .50, .019, "alu")
    disc(m + Z * .34, Z, .034, .04, "gunmetal")
    many([(m + V(0, -.045, .43), (.17, .035, .13), None)], "a_white", .005)
    many([(m + V(0, -.02, .43), (.05, .05, .05), None)], "anodized", .003)
    lathe([(.030, 0), (.045, .006), (.045, .022), (.030, .028), (.026, .075), (.045, .08), (.045, .09), (0, .105)], m + Z * .50, Z, "alu", seg=32)
    loom([m + V(.02, .03, .40), m + V(.035, .035, .25), m + V(.035, .035, .10), m + V(.05, .10, .03)], 4, .005, .006)
    whip((-.40, .80, 1.945), .95, (0, .16))
    whip((.42, .98, 1.945), .75, (0, .14))
    stencil("21", (.614, .902, 1.80), .001, "a_mark", (1, 0, 0))
    stencil("21", (-.4915, .90, 1.80), .11, "a_mark", (-1, 0, 0))
    stencil("21", (.4915, .90, 1.80), .11, "a_mark", (1, 0, 0))
    stencil("TOW 14T", (-.27, -2.1475, .965), .001, "a_mark")
    hose([(-.50, 1.10, 1.75), (-.58, 1.24, 1.66), (-.60, 1.26, 1.56), (-.62, 1.30, 1.50)], .018)


# ------------------------------------------------------------------------------------------------ weapons
def _grip(material="a_poly"):
    g = prism([(.024, .006), (-.020, .006), (-.018, -.014), (-.006, -.040), (.010, -.095), (.052, -.088), (.040, -.040), (.030, -.012)], .028, material, bevel=0)
    finish(g, .0055, seg=3)
    for s in (-1, 1):
        many([(V(s * .0136, .012 + i * .0040, -.026 - i * .0105), (.0016, .026, .0048), Matrix.Rotation(-.28, 3, "X")) for i in range(5)], material, .0005)
    many([(V(0, .031, -.0935), (.024, .040, .003), Matrix.Rotation(-.17, 3, "X"))], "polymer", .001)


def _trigger(bz, y0=-.022, y1=-.078):
    """Guard from the lower receiver and a curved trigger."""
    cable([(0, y0, bz + .002), (0, y0 - .003, bz - .020), (0, y0 - .012, bz - .030), (0, y1 + .012, bz - .030), (0, y1 + .002, bz - .020), (0, y1, bz + .002)], .0026, "a_fde", res=6)
    loft([((0, -.040, bz + .004), .0032, .0042), ((0, -.043, bz - .008), .003, .0034), ((0, -.0485, bz - .017), .0028, .0026), ((0, -.0525, bz - .023), .0024, .002)], "gunmetal", seg=12, axis_up=(0, 1, 0))


def rifle():
    """0.86 m modular carbine: one-piece slotted fore-end, side charging handle, low-power scope, folding strut stock."""
    f = "a_fde"
    bz = .058                                    # bore line
    part("receiver")
    up = prism([(.095, .030), (.095, .076), (.088, .084), (-.128, .084), (-.128, .030)], .034, f, bevel=0)
    cut(up, box((.02, .062, .016), (-.017, -.052, bz + .002), f, bevel=0), box((.012, .110, .005), (.017, -.020, bz + .014), f, bevel=0),
        box((.05, .012, .004), (0, .080, .030), f, bevel=0), bevel=.0014)
    many([(V(-.0120, -.052, bz + .002), (.008, .060, .014), None)], "steel", .001)                        # bolt carrier in the port
    many([(V(-.0163, -.070, bz + .002), (.002, .004, .014), None)], "gunmetal", 0)
    beam((-.0165, -.083, bz - .008), (-.0165, -.021, bz - .008), (.004, .002), (.004, .002), "gunmetal", up=X, bevel=0)
    prism([(-.012, bz - .006), (-.024, bz - .006), (-.020, bz + .010), (-.012, bz + .010)], .007, f, at=-.0195, bevel=.001)   # case deflector
    rod((.017, -.052, bz + .014), (.040, -.052, bz + .014), .0042, "gunmetal", seg=20)
    lathe([(.0052, 0), (.0068, .002), (.0068, .015), (.0054, .017)], (.030, -.052, bz + .014), X, "polymer", seg=20)
    low = prism([(.090, .030), (.078, .008), (.030, .003), (-.080, .003), (-.086, -.016), (-.143, -.024), (-.143, .010), (-.128, .029)], .029, f, bevel=0)
    cut(low, box((.0225, .050, .08), (0, -.114, -.01), f, bevel=0), bevel=.0014)
    for y, z in ((.080, .0245), (-.123, .0225)):
        for s in (-1, 1):
            disc((s * .0148, y, z), X, .0040, .002, "gunmetal", bevel=.0004)
    for s in (-1, 1):
        disc((s * .0152, .006, .0165), X, .0052, .003, "gunmetal")
        beam((s * .0168, .006, .0165), (s * .0168, -.012, .0195), (.003, .006), (.003, .004), "gunmetal", up=Z, bevel=.0008)
        many([(V(s * .0152, -.071, .0155), (.003, .013, .009), None)], "gunmetal", .001)
        disc((s * .0148, -.040, .0125), X, .0026, .0014, "steel", bevel=0)
        disc((s * .0148, -.026, .0205), X, .0026, .0014, "steel", bevel=0)
    many([(V(.0155, -.086, .024), (.003, .030, .010), None)], "gunmetal", .001)
    stencil("MR-4   5.56", (.0171, .052, bz - .010), .0062, "a_white", (1, 0, 0))
    stencil("SAFE   FIRE", (-.0147, .012, .0268), .0030, "a_white", (-1, 0, 0))
    stencil("MR-4  00417", (-.0171, .045, bz + .000), .0062, "a_white", (-1, 0, 0))
    _grip()
    _trigger(.003)
    # fore-end: octagonal tube, slots on three faces
    part("foreend")
    w, h, c = .019, .023, .008
    oc = [(-w, -h + c), (-w + c, -h), (w - c, -h), (w, -h + c), (w, h - c), (w - c, h), (-w + c, h), (-w, h - c)]
    fe = prism([(x, bz + z) for x, z in oc], .285, f, axis="y", at=-.2725, bevel=0)
    bore = prism([(x * .84, bz + z * .86) for x, z in oc], .5, f, axis="y", at=-.2725, bevel=0)
    slots = [box((.06, .030, .0068), (0, -.165 - i * .040, bz), f, bevel=0) for i in range(6)]
    slots += [box((.0068, .030, .03), (0, -.165 - i * .040, bz - h), f, bevel=0) for i in range(6)]
    cut(fe, bore, *slots, bevel=.0008)
    rail((0, .088, .0835), (0, -.412, .0835), Z, .021, "anodized")
    for s in (-1, 1):
        line(screw, (s * w, -.137, bz - .009), (s * w, -.137, bz + .009), 2, X * s, r=.0028)
    # barrel, gas block, muzzle brake
    part("barrel")
    lathe([(.0125, 0), (.0125, .10), (.0100, .11), (.0092, .30), (.0092, .345)], (0, -.128, bz), -Y, "parkerized", seg=32)
    disc((0, -.33, bz), Y, .0145, .022, "parkerized")
    rod((0, -.13, bz + .0145), (0, -.33, bz + .0145), .0030, "steel", seg=14)
    mz = lathe([(.0095, 0), (.0118, .002), (.0118, .010), (.0108, .012), (.0120, .015), (.0120, .056), (.0105, .060), (.0042, .060), (.0042, .010), (0, .010)], (0, -.473, bz), -Y, "gunmetal", seg=36)
    cut(mz, *[box((.05, .0055, .0105), (0, -.4945 - i * .0105, bz), "gunmetal", bevel=0) for i in range(3)], *[rod((0, -.4945 - i * .0105, bz), (0, -.4945 - i * .0105, bz + .03), .0022, "gunmetal", seg=12) for i in range(3)], bevel=.0004)
    # hand stop, light module and switch lead
    part("fittings")
    finish(prism([(-.300, bz - h), (-.352, bz - h), (-.345, bz - h - .012), (-.330, bz - h - .021), (-.318, bz - h - .012)], .022, "a_poly", bevel=0), .003, seg=3)
    many([(V(.026, -.352, bz), (.012, .040, .016), None)], "anodized", .0015)
    lathe([(.0095, 0), (.0100, .002), (.0100, .046), (.0125, .052), (.0125, .068), (.0112, .068), (.0112, .064), (0, .064)], (.037, -.335, bz + .002), -Y, "anodized", seg=32)
    disc((.037, -.400, bz + .002), Y, .0108, .001, "glass", bevel=0)
    lathe([(.0100, 0), (.0100, .008), (.0075, .012)], (.037, -.335, bz + .002), Y, "anodized", seg=28)
    cable([(.037, -.324, bz + .003), (.034, -.300, bz + .010), (.023, -.27, bz + .020), (.0215, -.20, bz + .0235), (.015, -.175, bz + .029)], .0015, "cablejacket")
    many([(V(.004, -.182, bz + .0345), (.017, .040, .004), None)], "polymer", .001)
    for s, y, m in ((-1, -.205, "steel"), (1, .118, "steel")):
        disc((s * .0195, y, bz if y < 0 else .055), X, .0058, .003, "gunmetal")
        torus((s * .0275, y, (bz if y < 0 else .055) - .006), Y, .0088, .0016, m, seg=24, rseg=6)
    # magazine
    part("magazine")
    prof = [(-.0905, .012), (-.1375, .012), (-.1395, -.040), (-.1465, -.090), (-.1580, -.136), (-.1120, -.147), (-.1005, -.098), (-.0935, -.045)]
    finish(prism(prof, .0215, "a_poly", bevel=0), .003, seg=3)
    for s in (-1, 1):
        for i in range(6):
            t = i / 5
            y, z = -.117 - .013 * t ** 1.6, -.034 - .085 * t
            many([(V(s * .0110, y, z), (.0016, .036, .0042), Matrix.Rotation(-.05 - .20 * t, 3, "X"))], "a_poly", .0005)
    many([(V(0, -.1360, -.1455), (.0265, .054, .010), Matrix.Rotation(-.235, 3, "X"))], "a_poly", .002)
    # folding strut stock
    part("stock")
    many([(V(0, .1015, .054), (.030, .013, .048), None)], "anodized", .0015)
    rod((.016, .106, .031), (.016, .106, .077), .0045, "steel", seg=20)
    many([(V(0, .1155, .054), (.031, .014, .046), None)], "anodized", .0015)
    many([(V(-.0165, .110, .054), (.004, .024, .014), None)], "gunmetal", .001)
    tb = rod((0, .120, .064), (0, .262, .064), .0135, "anodized", seg=36)
    cut(tb, *[rod((0, .165 + i * .018, .064), (0, .165 + i * .018, .03), .0034, "anodized", seg=16) for i in range(5)], bevel=.0006)
    st = prism([(.175, .084), (.176, .046), (.196, .040), (.300, -.040), (.318, -.046), (.318, .080), (.300, .088)], .030, "a_poly", bevel=0)
    cut(st, prism([(.215, .042), (.300, -.020), (.300, .042)], .1, "a_poly", bevel=0), rod((-.1, .200, .055), (.1, .200, .055), .0055, "a_poly"), bevel=.0028)
    pad = many([(V(0, .3235, .017), (.032, .012, .130), None)], "rubber", .003)
    many([(V(0, .3300, -.040 + i * .0105), (.030, .003, .0045), None) for i in range(12)], "rubber", .0005)
    many([(V(0, .232, .0915), (.026, .100, .010), None)], "a_poly", .003)
    many([(V(0, .190, .036), (.012, .030, .008), None)], "gunmetal", .0015)
    # scope in a one-piece mount
    part("optic")
    oz = .0835 + .0395
    many([(V(0, -.035, .0945), (.024, .098, .010), None)], "anodized", .0015)
    for y in (-.072, .002):
        many([(V(0, y, .1035), (.012, .015, .014), None)], "anodized", .001)
        lathe([(.0148, -.0085), (.0196, -.0085), (.0196, .0085), (.0148, .0085), (.0148, -.0085)], (0, y, oz), Y, "anodized", seg=40)
        for s in (-1, 1):
            many([(V(s * .0195, y, oz), (.007, .016, .009), None)], "anodized", .001)
            for d in (-.005, .005):
                screw((s * .0195, y + d, oz + .0045), Z, r=.0020, material="steel")
    for y in (-.066, -.004):
        rod((.012, y, .0935), (.0190, y, .0935), .0050, "gunmetal", seg=6)
    lathe([(.0140, 0), (.0195, .001), (.0200, .004), (.0200, .030), (.0185, .034), (.0185, .044), (.0150, .056), (.0150, .110), (.0150, .172), (.0165, .182), (.0165, .218), (.0150, .222),
           (.0138, .222), (.0132, .214), (0, .214)], (0, .083, oz), -Y, "anodized", seg=48)
    lathe([(.0129, 0), (.0100, .0014), (0, .0024)], (0, -.1312, oz), -Y, "lensblue", seg=36, angle=80)
    lathe([(.0165, 0), (.0110, .0016), (0, .0026)], (0, .0815, oz), Y, "lensblue", seg=36, angle=80)
    many([(V(0, -.034, oz), (.034, .026, .030), None)], "anodized", .004)
    for d, L in ((Z, .017), (-X, .014), (X, .012)):
        q = V(0, -.034, oz) + d * .0155
        lathe([(.0098, 0), (.0098, .003), (.0112, .004), (.0112, L), (.0100, L + .001), (0, L + .001)], q, d, "anodized", seg=36)
        m = frame(q, q + d)
        many([(m @ V(.0112 * math.cos(a), .0112 * math.sin(a), .004 + (L - .004) / 2), (.0012, .0013, L - .0055), m.to_3x3() @ Matrix.Rotation(a, 3, "Z")) for a in [k * math.pi / 14 for k in range(28)]], "anodized", 0)
    many([(V(0, .058, oz + .0205), (.004, .010, .008), None)], "anodized", .001)
    many([(V(math.cos(a), 0, math.sin(a)) * .0200 + V(0, .066, oz), (.0014, .022, .0016), Matrix.Rotation(-a, 3, "Y")) for a in [k * math.pi / 14 for k in range(28)]], "polymer", 0)
    disc((0, -.034, oz + .0333), Z, .0014, .0006, "led_red", bevel=0)


def shotgun():
    """0.76 m tube-fed 12-gauge pump: vented barrel shield, shell carrier, small reflex sight, same family of parts."""
    f = "a_fde"
    bz = .060
    part("receiver")
    rc = prism([(.092, .022), (.092, .064), (.076, .084), (-.118, .084), (-.118, .012), (-.030, .004), (.060, .004)], .037, f, bevel=0)
    cut(rc, box((.022, .074, .021), (-.018, -.060, bz + .002), f, bevel=0), box((.024, .072, .03), (0, -.072, .008), f, bevel=0), bevel=.0018)
    many([(V(-.0125, -.060, bz + .002), (.008, .072, .019), None)], "steel", .001)
    many([(V(-.0170, -.078, bz + .002), (.002, .012, .005), None)], "gunmetal", 0)
    many([(V(0, -.072, .015), (.021, .070, .003), None)], "steel", .0005)
    for s in (-1, 1):
        for y, z in ((.050, .020), (-.012, .017)):
            disc((s * .0190, y, z), X, .0042, .002, "gunmetal", bevel=.0004)
        disc((s * .0192, .012, .030), X, .0048, .004, "gunmetal")
    disc((.0192, -.036, .024), X, .0040, .004, "gunmetal")
    stencil("MS-12  12 GA", (.0186, .046, .050), .0062, "a_white", (1, 0, 0))
    stencil("MS-12  00093", (-.0186, .040, .050), .0062, "a_white", (-1, 0, 0))
    _grip()
    _trigger(.004)
    rail((0, .072, .0835), (0, -.112, .0835), Z, .021, "anodized")
    # barrel, vented shield, breaching muzzle, magazine tube
    part("barrel")
    L = .345
    lathe([(.0140, 0), (.0140, .03), (.0118, .04), (.0115, L)], (0, -.118, bz), -Y, "parkerized", seg=40)
    sh = lathe([(.0182, 0), (.0182, .225)], (0, -.128, bz), -Y, "parkerized", seg=48)
    holes = []
    for i in range(7):
        for a in ((-.62, .62) if i % 2 else (-1.15, 0, 1.15)):
            u = V(math.sin(a), 0, math.cos(a))
            c = V(0, -.148 - i * .030, bz)
            holes.append(rod(c + u * .005, c + u * .05, .0052, "parkerized", seg=18))
    cut(sh, rod((0, -.10, bz), (0, -.40, bz), .0166, "parkerized", seg=40), box((.06, .30, .022), (0, -.24, bz - .0165), "parkerized", bevel=0), *holes, bevel=.0004)
    mz = lathe([(.0118, 0), (.0160, .003), (.0160, .050), (.0100, .050), (.0100, .004), (0, .004)], (0, -.455, bz), -Y, "gunmetal", seg=40)
    teeth = []
    for k in range(6):
        a = k * math.pi / 3
        u = V(math.cos(a), 0, math.sin(a))
        teeth.append(rod(V(0, -.505, bz) + u * .006, V(0, -.505, bz) + u * .03, .0050, "gunmetal", seg=16))
        if k in (1, 2, 4, 5):
            teeth.append(rod(V(0, -.480, bz) + u * .006, V(0, -.480, bz) + u * .03, .0034, "gunmetal", seg=16))
    cut(mz, *teeth, bevel=.0005)
    tz = bz - .0305
    rod((0, -.118, tz), (0, -.425, tz), .0128, "parkerized", seg=40)
    lathe([(.0128, 0), (.0142, .002), (.0142, .016), (.0110, .021), (0, .022)], (0, -.418, tz), -Y, "gunmetal", seg=36)
    many([(V(math.cos(a), 0, math.sin(a)) * .0142 + V(0, -.426, tz), (.0012, .012, .0016), Matrix.Rotation(-a, 3, "Y")) for a in [k * math.pi / 10 for k in range(20)]], "gunmetal", 0)
    ck = many([(V(0, -.395, bz - .0155), (.030, .017, .052), None)], "anodized", 0)
    cut(ck, box((.004, .03, .06), (.0, -.395, bz - .0155), "anodized", bevel=0), bevel=.002)
    for z in (.012, -.013):
        screw((-.015, -.395, bz - .0155 + z), -X, r=.0026, material="steel")
        screw((.015, -.395, bz - .0155 + z), X, r=.0026, material="steel")
    disc((-.0165, -.395, bz - .0155), X, .0055, .004, "gunmetal")
    torus((-.0250, -.395, bz - .022), Y, .0088, .0016, "steel", seg=24, rseg=6)
    # front post
    many([(V(0, -.440, bz + .0140), (.010, .020, .006), None), (V(0, -.440, bz + .024), (.0026, .007, .018), None)], "gunmetal", .0008)
    for s in (-1, 1):
        many([(V(s * .0055, -.440, bz + .0235), (.0022, .013, .016), None)], "gunmetal", .0008)
    # pump
    part("pump")
    w, h, c = .0205, .0190, .008
    oc = [(-w, -h + c), (-w + c, -h), (w - c, -h), (w, -h + c), (w, h - .002), (w - .002, h), (-w + .002, h), (-w, h - .002)]
    pm = prism([(x, tz - .003 + z) for x, z in oc], .150, "a_poly", axis="y", at=-.262, bevel=0)
    grooves = [box((.004, .005, .024), (s * w, -.205 - i * .0115, tz - .004), "a_poly", bevel=0) for s in (-1, 1) for i in range(10)]
    grooves += [box((.020, .005, .004), (0, -.205 - i * .0115, tz - .003 - h), "a_poly", bevel=0) for i in range(10)]
    cut(pm, rod((0, -.1, tz), (0, -.5, tz), .0134, "a_poly", seg=32), box((.05, .3, .02), (0, -.262, tz + .020), "a_poly", bevel=0), *grooves, bevel=.0010)
    finish(prism([(-.322, tz - .022), (-.342, tz - .022), (-.340, tz - .036), (-.331, tz - .038)], .026, "a_poly", bevel=0), .0025)
    for s in (-1, 1):
        many([(V(s * .0150, -.155, tz + .004), (.0025, .085, .008), None)], "steel", .0006)
    # spare shells in a carrier opposite the ejection port
    part("shells")
    many([(V(-.0200, .046, .066), (.003, .064, .010), None)], "anodized", .0008)
    many([(V(.0200, -.050, .046), (.0032, .108, .052), None)], "anodized", .001)
    many([(V(.0268, -.050, .036), (.011, .108, .014), None)], "polymer", .001)
    red = paint("a_shell", "#6B1F18", wear=0, rough=.5, streak=0, dust=.15, bump=.02)
    for i in range(4):
        y = -.089 + i * .026
        lathe([(.0112, 0), (.0112, .002), (.0102, .003), (.0102, .013)], (.0330, y, .022), Z, "brass", seg=28)
        lathe([(.0100, .013), (.0100, .054), (.0086, .057), (.0070, .0555), (0, .0555)], (.0330, y, .022), Z, red, seg=28)
    # stock
    part("stock")
    many([(V(0, .1015, .046), (.034, .017, .046), None)], "anodized", .002)
    tb = rod((0, .108, .056), (0, .222, .056), .0140, "anodized", seg=36)
    cut(tb, *[rod((0, .130 + i * .016, .056), (0, .130 + i * .016, .02), .0034, "anodized", seg=16) for i in range(4)], bevel=.0006)
    st = prism([(.140, .076), (.141, .036), (.158, .030), (.228, -.040), (.244, -.046), (.244, .072), (.228, .080)], .031, "a_poly", bevel=0)
    cut(st, prism([(.174, .034), (.228, -.022), (.228, .034)], .1, "a_poly", bevel=0), rod((-.1, .160, .046), (.1, .160, .046), .0050, "a_poly"), bevel=.0028)
    many([(V(0, .2520, .013), (.033, .016, .126), None)], "rubber", .0035)
    many([(V(0, .2610, -.042 + i * .0105), (.031, .003, .0045), None) for i in range(12)], "rubber", .0005)
    many([(V(0, .150, .026), (.012, .026, .008), None)], "gunmetal", .0015)
    # reflex sight
    part("optic")
    oz = .0835 + .009
    many([(V(0, -.020, oz + .003), (.026, .046, .010), None)], "anodized", .0015)
    many([(V(0, -.004, oz + .0115), (.025, .022, .009), None)], "anodized", .002)
    hood = many([(V(0, -.034, oz + .022), (.030, .014, .032), None)], "anodized", 0)
    cut(hood, box((.0225, .05, .0235), (0, -.034, oz + .0225), "anodized", bevel=0), bevel=.002)
    many([(V(0, -.036, oz + .0225), (.0222, .0015, .0232), Matrix.Rotation(.08, 3, "X"))], "lensblue", 0)
    rod((.012, -.020, oz + .001), (.0195, -.020, oz + .001), .0045, "gunmetal", seg=6)
    disc((-.0145, -.006, oz + .011), X, .0035, .003, "gunmetal")
    disc((0, .0045, oz + .0165), Z, .0045, .002, "gunmetal")
