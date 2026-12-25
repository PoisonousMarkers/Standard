"""Helmets: a glass or dark core inside a gasket inside a shell, with the openings really cut."""
import kit
from armour import *  # noqa: F401,F403


def lev(z, w, yf, yb, fw, cf, bw, cb, nose=.0):
    """One level: half width w, front at yf, back at yb; fw/bw half width of the flat front and back, cf/cb depth of the chamfers."""
    return [(0, yf - nose, z), (fw, yf, z), (w, yf + cf, z), (w, yb - cb, z), (bw, yb, z), (0, yb, z)]


def rings(levels, d=0.0):
    """Closed rings from half levels, all moved inwards by d."""
    out = []
    zs = [l[0][2] for l in levels]
    for q in levels:
        z = q[0][2]
        if z == zs[0]:
            z += d
        if z == zs[-1]:
            z -= d
        cy = (q[0][1] + q[-1][1]) / 2
        half = []
        for x, y, _ in q:
            r = math.hypot(x, y - cy)
            k = max(.1, 1 - d / max(r, .001))
            half.append((x * k, cy + (y - cy) * k, z))
        out.append(half + [(-x, y, z_) for x, y, z_ in reversed(half) if x > 1e-6])
    return out


def shell(levels, material, d=0.0, cuts=(), bevel=.003, keep=None):
    ob = kit._finish(_mk(rings(levels, d)), material)
    if keep is not None:
        ob = cut(ob, keep, bevel=0, op="INTERSECT")
    if cuts:
        cut(ob, *cuts, bevel=0)
    return finish(ob, bevel, 2, 12)


def _mk(rr):
    bm = bmesh.new()
    vs = [[bm.verts.new(q) for q in r] for r in rr]
    n = len(vs[0])
    bm.faces.new(vs[0])
    bm.faces.new(vs[-1])
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    return bm


def front(outline, y0, y1, m="shell"):
    """Cutter with an (x, z) outline from y0 to y1."""
    return kit.prism(outline, y1 - y0, m, axis="y", at=(y0 + y1) / 2, bevel=0)


def sideways(outline, w=.6, m="shell"):
    """Cutter with a (y, z) outline through both sides."""
    return kit.prism(outline, w, m, axis="x", bevel=0)


def sym(half):
    """Closed (x, z) outline from its right half listed bottom to top."""
    return [(x, z) for x, z in half] + [(-x, z) for x, z in reversed(half) if x > 1e-6]


def grow(pts, d):
    cx, cz = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
    return [(x + math.copysign(d, x - cx) if abs(x - cx) > .004 else x, z + math.copysign(d, z - cz)) for x, z in pts]


def ears(x, y, z, r=.030, w=.020, body="graphite", face="anodized", tilt=0):
    for s in (-1, 1):
        lathe([(r * 1.0, 0), (r * 1.06, w * .15), (r * 1.06, w * .55), (r * .90, w * .8), (r * .55, w * .8), (r * .5, w * .62), (0, w * .62)], (s * x, y, z), (s, 0, tilt), body, seg=48, bevel=.0012)
        ring_of(screw, (s * (x + w * .8), y, z), (s, 0, tilt), r * .73, 6, r=.0022, material=face)
        disc((s * (x + w * .60), y, z), (s, 0, tilt), r * .34, w * .3, face, seg=30, bevel=.001)


def light(ob, o, d, w, h, m="led_blue"):
    """Blue marker let into a surface where the ray from o along d meets it."""
    p, n = stick([ob], o, d, 0)
    k = len(S.parts[S.current]["objs"])
    prism(rect(w + .006, h + .006, .25), .005, "graphite", axis="y", bevel=.001)
    prism(rect(w, h, .3), .0066, m, axis="y", bevel=.0006)
    M = facing(p, n)
    for q in S.parts[S.current]["objs"][k:]:
        q.data.transform(M)


def regular():
    """1: wide wrap-round visor under a split crown, armoured jaw."""
    L = [lev(1.556, .066, -.150, .010, .030, .050, .040, .040), lev(1.590, .088, -.178, .050, .036, .062, .050, .050), lev(1.640, .106, -.186, .082, .044, .070, .058, .058),
         lev(1.700, .115, -.180, .096, .058, .070, .062, .064), lev(1.755, .113, -.168, .094, .058, .072, .060, .064), lev(1.805, .092, -.132, .070, .046, .062, .050, .054), lev(1.830, .056, -.086, .030, .028, .040, .030, .036)]
    vis = sym([(.050, 1.660), (.140, 1.682), (.140, 1.742), (.040, 1.756)])
    vis = [(.0, 1.654)] + vis[:4] + vis[4:] if False else vis
    vis2 = grow(vis, -.005)
    # shell with the visor open to just before the ears, a crown gap, and the mouth piece cut out
    mouth = sym([(.030, 1.535), (.046, 1.600), (.034, 1.648)])
    gapc = [bit((.012, .60, .10), (0, .10, 1.86), "shell")]
    top = shell(L, "shell", 0, [front(vis, -.40, -.035), front(mouth, -.40, -.13)] + gapc +
          [sideways([(-.062, 1.52), (-.059, 1.52), (-.040, 1.668), (-.043, 1.668)]), sideways([(.0, 1.7625), (.2, 1.7625), (.2, 1.7605), (.0, 1.7605)])], bevel=.0028)
    shell(L, "trim", .0055, [front(vis2, -.40, -.040)], bevel=.002)
    shell(L, "visor", .0105, bevel=.004)
    # breathing piece
    M = [lev(1.566, .024, -.170, -.06, .014, .012, .014, .02), lev(1.600, .040, -.196, -.06, .020, .022, .02, .02), lev(1.636, .033, -.196, -.06, .020, .016, .02, .02), lev(1.648, .026, -.184, -.06, .016, .012, .014, .02)]
    shell(M, "graphite", bevel=.002)
    for k in range(4):
        box((.030, .006, .0034), (0, -.1965, 1.604 + k * .0085), "polymer", rot=(20, 0, 0), bevel=.0008)
    ears(.1135, -.004, 1.676, .031, .018)
    # crown rail and rear housing
    prism([(-.128, 1.815), (-.070, 1.838), (.010, 1.838), (.050, 1.812), (.050, 1.80), (-.128, 1.80)], .016, "graphite", bevel=.002)
    box((.070, .020, .044), (0, .092, 1.690), "graphite", bevel=.004)
    for s in (-1, 1):
        light(top, (s * .3, -.050, 1.7705), (-s, 0, 0), .050, .0085)
        bolts_at([top], [(s * .2, y, z) for y, z in ((.050, 1.735), (.046, 1.650), (-.075, 1.640), (-.02, 1.785))], (-s, 0, 0), .0036)
    d, n = stick([top], (.5, .036, 1.772), (-1, 0, 0), -.0004)
    stencil("07", tuple(d), .018, "mark", normal=tuple(n))


def runner():
    """2: the whole face is one dark glass, under a swept shell that runs back to a point."""
    L = [lev(1.560, .058, -.146, .000, .026, .048, .034, .040), lev(1.595, .080, -.176, .044, .034, .066, .040, .050), lev(1.650, .097, -.188, .078, .038, .082, .046, .060),
         lev(1.715, .104, -.182, .100, .042, .086, .044, .070), lev(1.770, .098, -.160, .104, .040, .080, .040, .070), lev(1.808, .074, -.118, .084, .030, .062, .030, .060), lev(1.822, .040, -.070, .050, .020, .034, .018, .040)]
    face = sideways([(-.42, 1.570), (-.150, 1.588), (-.072, 1.640), (-.048, 1.700), (-.078, 1.752), (-.118, 1.786), (-.42, 1.800)])
    face2 = sideways([(-.42, 1.574), (-.152, 1.592), (-.077, 1.642), (-.053, 1.700), (-.082, 1.749), (-.120, 1.781), (-.42, 1.795)])
    top = shell(L, "shell", 0, [face, sideways([(.012, 1.5), (.0145, 1.5), (.0145, 1.9), (.012, 1.9)])], bevel=.0028)
    shell(L, "trim", .0045, [face2], bevel=.002)
    shell(L, "visor", .0075, bevel=.010)
    # chin guard and side sensor blades
    M = [lev(1.548, .040, -.160, -.06, .022, .030, .02, .02), lev(1.580, .062, -.186, -.06, .030, .046, .02, .02), lev(1.596, .062, -.190, -.06, .030, .046, .02, .02)]
    shell(M, "graphite", bevel=.0025)
    for s in (-1, 1):
        prism([(-.030, 1.690), (.020, 1.668), (.118, 1.742), (.128, 1.772), (.060, 1.752), (-.020, 1.716)], .010, "graphite", at=s * .1075, bevel=.002)
        box((.004, .050, .005), (s * .1135, .040, 1.722), "led_blue", rot=(38, 0, 0), bevel=.0008)
        rod((s * .1075, .110, 1.758), (s * .1075, .150, 1.90 if s > 0 else 1.83), .0022, "anodized", r2=.0014, seg=10)
        bolts_at([top], [(s * .2, y, z) for y, z in ((.055, 1.650), (.070, 1.765))], (-s, 0, 0), .0034)
    disc((0, .098, 1.700), (0, 1, 0), .020, .016, "graphite", seg=36)
    ring_of(screw, (0, .1062, 1.700), (0, 1, 0), .014, 6, r=.0020)


def breacher():
    """3: a block of armour with one slit; the brow is a separate thick plate."""
    L = [lev(1.550, .086, -.158, .030, .044, .046, .056, .040), lev(1.590, .108, -.186, .070, .050, .058, .066, .050), lev(1.670, .121, -.196, .096, .058, .064, .074, .056), lev(1.735, .121, -.186, .102, .062, .062, .076, .058),
         lev(1.800, .108, -.150, .088, .060, .054, .068, .054), lev(1.832, .072, -.104, .052, .044, .040, .048, .044)]
    slit = sym([(.028, 1.694), (.200, 1.704), (.200, 1.724), (.028, 1.722)])
    shell(L, "graphite", .003, [front(slit, -.4, -.06)], bevel=.003)
    shell(L, "slit", .016, bevel=.004)
    # tiles over it: jaw, cheeks, brow, crown
    big = 9.0
    brow = sym([(0, 1.727), (.200, 1.729), (.200, 1.790), (0, 1.790)])
    jaw = sym([(0, 1.560), (.2, 1.560), (.2, 1.699), (0, 1.689)])
    a = shell([[(x * 1.075, -.048 + (y + .048) * 1.09, z) for x, y, z in l] for l in L], "tile", 0, [bit((.004, .5, .4), (0, -.2, 1.6)), sideways([(-.090, 1.5), (-.086, 1.5), (-.086, 1.72), (-.090, 1.72)])], keep=kit.prism(jaw, .50, "tile", axis="y", at=-.165, bevel=0), bevel=.0045)
    b = shell([[(x * 1.10, -.048 + (y + .048) * 1.13, z) for x, y, z in l] for l in L], "tile", 0, [bit((.004, .5, .4), (s * .052, -.2, 1.76)) for s in (-1, 1)], keep=kit.prism(brow, .30, "tile", axis="y", at=-.180, bevel=0), bevel=.0045)
    c = shell([[(x * 1.06, -.048 + (y + .048) * 1.06, z + .006) for x, y, z in l] for l in L], "tile", 0, [bit((.004, .5, .4), (0, .05, 1.8))], keep=kit.prism([(-.028, 1.62), (.20, 1.62), (.20, 1.88), (-.12, 1.88), (-.12, 1.796), (-.028, 1.796)], .4, "tile", axis="x", bevel=0), bevel=.0045)
    del big
    bolts_at([a, b, c], [(x, -.5, z) for x in (-.080, -.022, .022, .080) for z in (1.760,)] + [(x, -.5, 1.610) for x in (-.066, -.020, .020, .066)], (0, 1, 0), .0046)
    for s in (-1, 1):
        bolts_at([a, b, c], [(s * .3, y, z) for y, z in ((.030, 1.660), (.030, 1.770), (-.060, 1.620))], (-s, 0, 0), .0046)
        disc((s * .131, -.006, 1.680), (s, 0, 0), .024, .016, "graphite", seg=40)
        ring_of(screw, (s * .1392, -.006, 1.680), (s, 0, 0), .017, 6, r=.0022)
    for k in range(5):
        box((.050, .008, .0036), (0, -.2075 + abs(k - 2) * .0004, 1.625 + k * .0085), "graphite", rot=(20, 0, 0), bevel=.0008)
    for s in (-1, 1):
        light(b, (s * .081, -.5, 1.7425), (0, 1, 0), .036, .0075)


def rigger():
    """4: no window at all: a plate of cameras, a lamp and a hard hat brim."""
    L = [lev(1.556, .066, -.140, .010, .034, .040, .040, .040), lev(1.592, .090, -.164, .056, .044, .050, .050, .050), lev(1.650, .106, -.172, .086, .056, .052, .058, .056), lev(1.720, .110, -.170, .096, .060, .052, .060, .060),
         lev(1.770, .106, -.158, .092, .058, .050, .058, .060), lev(1.808, .086, -.124, .068, .046, .044, .050, .050), lev(1.826, .056, -.086, .036, .030, .034, .032, .036)]
    cutf = sideways([(-.40, 1.50), (-.120, 1.50), (-.096, 1.600), (-.092, 1.745), (-.40, 1.752)])
    top = shell(L, "shell", 0, [cutf, bit((.5, .0024, .4), (0, .020, 1.7))], bevel=.0028)
    shell(L, "graphite", .005, bevel=.003)
    # brim
    hull([[(x * s, y, z) for x, y in ((-.112, -.060), (-.112, -.120), (-.060, -.196), (.060, -.196), (.112, -.120), (.112, -.060))] for z, s in ((1.745, 1.0), (1.752, 1.03), (1.764, .97))], "shell", bevel=.0022)
    # cameras: one large, two small, one wide
    for x, z, r, d in ((.026, 1.700, .0250, .030), (-.032, 1.712, .0155, .026), (-.034, 1.674, .0125, .024), (.030, 1.652, .0105, .022)):
        lathe([(r * 1.0, 0), (r * 1.28, .002), (r * 1.28, d * .8), (r * 1.16, d), (r * .96, d), (r * .90, d - .004)], (x, -.160, z), (0, -1, 0), "anodized", seg=48, bevel=.0007)
        disc((x, -.160 - d + .007, z), (0, -1, 0), r * .95, .004, "polymer", seg=40, bevel=0)
        ball((x, -.160 - d + .013, z), r * .80, "lensblue", scale=(1, .35, 1), seg=36)
    led((-.052, -.1665, 1.694), (0, -1, 0), "led_blue", .0026)
    # breathing box
    M = [lev(1.566, .034, -.176, -.06, .022, .014, .02, .02), lev(1.590, .046, -.196, -.06, .030, .018, .02, .02), lev(1.628, .044, -.196, -.06, .030, .016, .02, .02), lev(1.640, .036, -.182, -.06, .024, .014, .02, .02)]
    shell(M, "darkshell", bevel=.0025)
    for s in (-1, 1):
        lathe([(.020, 0), (.023, .003), (.023, .018), (.019, .022), (0, .022)], (s * .044, -.150, 1.598), (s * .8, -.6, 0), "graphite", seg=36, bevel=.001)
        bolts_at([top], [(s * .3, y, z) for y, z in ((.052, 1.655), (.052, 1.755), (-.030, 1.635))], (-s, 0, 0), .0036)
    ears(.1080, -.030, 1.690, .029, .020)
    # lamp on the wearer's left, rail on the crown
    lathe([(.014, 0), (.017, .004), (.017, .040), (.019, .044), (.019, .054), (.016, .054), (.015, .050)], (.1235, -.055, 1.752), (0, -1, 0), "graphite", seg=40, bevel=.0008)
    disc((.1235, -.1055, 1.752), (0, -1, 0), .0150, .003, "lensblue", seg=32, bevel=0)
    prism([(-.100, 1.818), (-.060, 1.834), (.030, 1.834), (.060, 1.812), (.060, 1.79), (-.100, 1.79)], .022, "graphite", bevel=.002)


def longcoat():
    """5: a smooth closed face, split by one line, with a single upright eye off the middle."""
    L = [lev(1.550, .046, -.150, .000, .016, .046, .030, .040), lev(1.592, .076, -.190, .046, .022, .078, .044, .050), lev(1.655, .098, -.206, .082, .026, .096, .052, .060), lev(1.720, .104, -.200, .098, .028, .096, .054, .064),
         lev(1.775, .098, -.172, .094, .026, .084, .050, .062), lev(1.812, .074, -.124, .068, .022, .060, .040, .050), lev(1.828, .044, -.080, .036, .016, .036, .026, .036)]
    eye = [(.020, 1.640), (.032, 1.634), (.038, 1.650), (.038, 1.742), (.028, 1.756), (.020, 1.742)]
    seams_ = lambda: [sideways([(-.060, 1.5), (-.0575, 1.5), (-.0275, 1.9), (-.030, 1.9)]), front([(-.0011, 1.5), (.0011, 1.5), (.0011, 1.95), (-.0011, 1.95)], -.4, -.05)]  # noqa: E731
    quarter = front([(0, 1.5), (.2, 1.5), (.2, 1.95), (0, 1.95)], -.4, -.0445)
    top = shell(L, "shell", 0, seams_() + [quarter], bevel=.0028)
    dark = shell(L, "darkshell", 0, [front(eye, -.4, -.10), front([(-.2, 1.5), (.0011, 1.5), (.0011, 1.95), (-.2, 1.95)], -.4, .4), front([(0, 1.5), (.2, 1.5), (.2, 1.95), (0, 1.95)], -.0467, .4)], bevel=.0028)
    shell(L, "graphite", .0050, [front(grow(eye, -.0025), -.4, -.10)], bevel=.002)
    vis = shell(L, "visor", .0095, bevel=.004)
    light(vis, (.0290, -.5, 1.697), (0, 1, 0), .0050, .078)
    for z in (1.655, 1.683, 1.711, 1.739):
        d, n = stick([top], (-.5, -.110, z), (1, 0, 0))
        del n
        box((.004, .030, .0045), (d.x + .0008, -.110, z), "graphite", bevel=.0008)
    for s in (-1, 1):
        bolts_at([top], [(s * .3, y, z) for y, z in ((.020, 1.650), (.030, 1.765))], (-s, 0, 0), .0036)
        disc((s * .1035, -.004, 1.705), (s, 0, 0), .022, .010, "graphite", seg=40)
    prism([(.086, 1.640), (.106, 1.650), (.110, 1.760), (.092, 1.775)], .060, "graphite", bevel=.004)
