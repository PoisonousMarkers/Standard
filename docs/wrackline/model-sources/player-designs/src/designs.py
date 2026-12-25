"""Six directions for the WRACKLINE player. Each function builds one figure; run_designs.py renders them."""
import numpy as np

from figure import *  # noqa: F401,F403
from figure import C, D, LIB, S, V
from style_c import hull, mirror  # the near-future shells of the robots

paint("deepblue", "#1D3F8F", under="#8A8D90", rough=.50, wear=.95, dust=.5, streak=.5, grain=.002, bump=.06)
paint("graph", "#292C2F", under="#6C7072", rough=.48, wear=.5, dust=.4, streak=.25, grain=.0012, bump=.04)
paint("ink", "#15181B", under="#4A4D50", rough=.42, wear=.25, dust=.3, streak=.1, grain=.001, bump=.04)
paint("helmblue", "#22344F", under="#8E9396", rough=.40, metal=.35, wear=.7, dust=.4, streak=.4, grain=.002, bump=.04)
paint("bare", "#7C8082", under="#4A4744", rough=.42, metal=.9, wear=.4, dust=.4, streak=.5, grain=.003, bump=.08)
paint("teal", "#0F6A70", under="#2F3A3C", rough=.42, wear=.35, dust=.35, streak=.2, grain=.001, bump=.03)
paint("petrol", "#17596B", under="#8A9092", rough=.34, wear=.5, dust=.4, streak=.3, grain=.0012, bump=.02, coat=.25)
paint("violetshell", "#4A3FB0", under="#26272B", rough=.45, wear=.4, dust=.35, streak=.2, grain=.001, bump=.03)
LIB["visor"] = dict(col="#05070A", rough=.07, coat=1.0, dust=.05, rv=.03)
SKIN = dict(all=1.0)


class Fig:
    pass


def dressed(key, material, inner=None, outer=1.10, grow=.08, pins=None, sub=1, voxel=.009, **kw):
    """Body in simulated cloth, with a Limb for every part that gear sits on."""
    base = body(inner)
    o = {k: v * outer for k, v in dict(chest=1, waist=1, hip=1, thigh=1, calf=1, uarm=1, farm=1, shoulder=1).items()}
    for k, v in (inner or {}).items():
        if k == "all":
            o = {a: b * v for a, b in o.items()}
        else:
            o[k] *= v
    g = body(o, material=material, voxel=voxel)
    drape(g, [base], pins or pin_bands(), key=key, grow=grow, **kw)
    drop(base)
    soften(g, 1)
    refine(g, sub)
    return limbs(g)


def limbs(g):
    f = Fig()
    f.ob = g
    f.tree = t = tree(g)
    f.T = Limb((0, 0, .90), (0, 0, 1.50), t, reach=.32, first=True, t0=-.12, t1=1.02, smooth=3)
    f.UA, f.FA, f.TH, f.SH = {}, {}, {}, {}
    for s in SIDES:
        f.UA[s] = Limb(j("shoulder", s), j("elbow", s), t, front=(s, 0, .3), reach=.125, t0=-.22, t1=1.1)
        f.FA[s] = Limb(j("elbow", s), j("wrist", s), t, front=(s, 0, .3), reach=.10, t0=-.15, t1=1.05)
        f.TH[s] = Limb(j("hip", s), j("knee", s), t, reach=.135, t0=.10, t1=1.12)
        f.SH[s] = Limb(j("knee", s), j("ankle", s), t, reach=.12, t0=-.2, t1=1.05)
    return f


def backmount(T, material="graph", port="steel", lo=.36, hi=.80, w=27):
    """Flat harness plate where the separate backpack clips on."""
    p = Plate(T, [(180 - w, lo), (180 - w * 1.05, hi), (180 + w * 1.05, hi), (180 + w, lo)], material, gap=.006, thick=.010, soft=2)
    p.screws([(180 + a * w * .82, t) for a in (-1, 1) for t in (lo + .05, (lo + hi) / 2, hi - .05)], r=.005)
    for a in (-1, 1):
        m = sit(T, 180 + a * w * .45, (lo + hi) / 2 + .02, .018)
        obox(m, (0, 0, 0), (.016, .150, .012), "gunmetal", .003)
        for y in (-.055, .0, .055):
            obox(m, (0, y, .004), (.024, .012, .014), "steel", .002)
    m = sit(T, 180, hi - .075, .016)
    lathe([(.026, 0), (.026, .010), (.021, .014), (.021, .024), (.015, .024), (.015, .010), (0, .010)], m @ V(0, 0, 0), m.to_3x3() @ V(0, 0, 1), port, seg=32)
    return m


def gripgloves(material, girth, cuff, **kw):
    for s in SIDES:
        glove(s, material, girth, cuff, **kw)


# ------------------------------------------------------------------------------------------------ 1
def bell():
    """Old salvage diving gear made modern: heavy, round, bolted."""
    begin()
    part("body")
    cloth("navy", "#1C2E55", bump=.5, grain=.002)
    cloth("patch", "#141A26", bump=.5, grain=.002)
    cloth("web", "#20242A", bump=.6, grain=.0025)
    cloth("bootblack", "#15171A", rough=.6, bump=.15)
    f = dressed("bell", "navy", dict(all=1.13, waist=1.08), 1.12, .10, pin_bands(ankle=.72, wrist=.90))
    T = f.T
    # corselet
    prof = [(1.520, .128, .122), (1.505, .150, .136), (1.470, .188, .150), (1.430, .214, .160), (1.385, .224, .166), (1.345, .219, .167)]
    loft([((0, .002, z), a, b) for z, a, b in prof], "helmblue", seg=72, power=2.35)
    for z, a, b, r in ((1.347, .222, .170, .0085), (1.372, .2265, .1695, .003)):
        P = []
        for k in range(72):
            t = 2 * math.pi * k / 72
            ca, sa = math.cos(t), math.sin(t)
            P.append(V(math.copysign(abs(ca) ** (2 / 2.35), ca) * a, .002 + math.copysign(abs(sa) ** (2 / 2.35), sa) * b, z))
        tube(P, r, "steel" if r > .005 else "helmblue", closed=True, seg=12)
        if r > .005:
            for k in range(0, 72, 6):
                q = P[k]
                n = V(q.x / a ** 2, q.y / b ** 2, 0).normalized()
                hexbolt(q + n * .006, n, .0075)
    c = V(0, -.004, 1.652)
    lathe([(.150, 0), (.150, .012), (.143, .016), (.143, .026), (.150, .030), (.150, .042), (.128, .050)], (0, 0, 1.508), (0, 0, 1), "steel", seg=72)
    ring_of(hexbolt, V(0, 0, 1.529), (0, 0, 1), .1475, 14, r=.0065)
    R0 = .146
    star(c, lambda d: R0 * (1 - .05 * max(0, -d.z)), "helmblue", 120, 72)
    # welded crest and seam
    for sx in (-1, 1):
        tube([c + V(sx * .013, math.cos(a) * (R0 + .001), math.sin(a) * (R0 + .001)) for a in np.linspace(.62, math.pi - .1, 40)], .0022, "steel")
    ribbon([(c + V(0, -math.cos(a) * R0, math.sin(a) * R0), V(0, -math.cos(a), math.sin(a))) for a in np.linspace(.72, math.pi - .12, 40)], .026, .005, "graph")

    def port(d, r, bars, bolts=8):
        d = d.normalized()
        o = c + d * math.sqrt(R0 ** 2 - (r * .98) ** 2)
        lathe([(r * 1.16, -.012), (r * 1.18, .012), (r * 1.12, .018), (r * 1.12, .026), (r * 1.04, .032), (r * .90, .032), (r * .86, .020), (r * .86, .0)], o, d, "steel", seg=64, angle=28)
        lathe([(r * .90, .010), (r * .80, .021), (r * .55, .029), (0, .034)], o, d, "visor", seg=64, angle=80)
        ring_of(hexbolt, o + d * .024, d, r * 1.08, bolts, r=.0052, start=.2)
        x = d.cross(V(0, 0, 1)).normalized()
        u = x.cross(d)
        for k in range(bars):
            q = (k - (bars - 1) / 2) * r * .62
            e = math.sqrt(max(0, (r * .97) ** 2 - q * q))
            tube(smooth_path([o + x * q - u * e + d * .026, o + x * q - u * e * .7 + d * .046, o + x * q + d * .052, o + x * q + u * e * .7 + d * .046, o + x * q + u * e + d * .026], 8), .0042, "steel")
    port(V(0, -1, -.02), .083, 2, 10)
    for s in SIDES:
        port(V(s, -.12, .02), .046, 0, 6)
    # rear air valve and hose
    m = backmount(T, "graph", lo=.30, hi=.70)
    q = c + V(.052, .132, -.055)
    lathe([(.026, -.02), (.026, .012), (.020, .016), (.020, .034)], q, (.25, 1, -.15), "steel", seg=32)
    ribbed_hose([q + V(.008, .030, -.005), q + V(.030, .066, -.050), V(.080, .215, 1.44), V(.060, .220, 1.36), m @ V(0, 0, .020)], .017)
    # harness, weight belt
    for s in SIDES:
        Strap(T, [(s * 25, .15), (s * 27, .42), (s * 31, .70)], .034, "web").buckle(.45, k=1.3)
        Strap(T, [(180 - s * 32, .15), (180 - s * 30, .42), (180 - s * 28, .70)], .034, "web")
    b = band(T, .205, .058, "web", .005)
    for k in range(10):
        if k in (0,):
            continue
        a = 36 * k
        m = sit(T, a, .205, .008)
        obox(m, (0, 0, .012), (.056, .066, .030), "ink", .007)
        obox(m, (0, 0, .029), (.036, .010, .003), "gunmetal", .001)
    m = sit(T, 0, .205, .008)
    obox(m, (0, 0, .006), (.074, .070, .012), "steel", .006)
    obox(m, (0, 0, .014), (.044, .040, .008), "gunmetal", .004)
    # breast weight
    # patches
    for s in SIDES:
        Plate(f.TH[s], [(-62, .80), (-62, 1.10), (62, 1.10), (62, .80)], "patch", gap=.002, thick=.005, soft=2)
        Plate(f.FA[s], [(s * 90 - 60, -.12), (s * 90 - 60, .22), (s * 90 + 60, .22), (s * 90 + 60, -.12)], "patch", gap=.002, thick=.004, soft=2)
        k = f.TH[s]
        q = Plate(k, [(s * 90 - 42, .34), (s * 90 - 42, .62), (s * 90 + 42, .62), (s * 90 + 42, .34)], "patch", gap=.002, thick=.010, soft=2)
        obox(sit(k, s * 90, .40, .014), (0, 0, 0), (.085, .034, .006), "navy", .002)
        band(f.UA[s], .58, .026, "web", .003)
        glove(s, "bootblack", 1.28, "steel", cuff_len=.055, cuff_r=.062)
        band(f.FA[s], .70, .020, "web", .003)
        bt, _ = boot(s, "bootblack", top=.33, girth=1.26, toe="steel", width=1.02, chunk=1.55)
        for t in (.12, .33):
            q = band(bt, t, .024, "web", .004)
        band(bt, .555, .030, "steel", .005)
    lamp(Matrix.Translation(V(.158, -.02, 1.463)) @ Euler((0, math.radians(32), 0)).to_matrix().to_4x4(), 1.15)


# ------------------------------------------------------------------------------------------------ 2
def runner():
    """Slim, fast, smooth: a pressure suit with thin moulded guards."""
    begin()
    part("body")
    cloth("neo", "#0E5F66", rough=.55, bump=.12, grain=.001, dust=.35)
    cloth("neoblack", "#15191B", rough=.6, bump=.2, grain=.001, dust=.3)
    g = body(dict(all=.99, waist=.94, chest=1.02, shoulder=1.0, thigh=1.02), "neo", voxel=.0065)
    refine(g)

    def ribs(p):
        k, s, t = region(p)
        w = 0
        if k == "arm":
            w = max(1 - ramp(abs(t - .52), .07, .11), 1 - ramp(abs(t - .06), .03, .09))
            u = t * .56
        elif k == "leg":
            w = 1 - ramp(abs(t - .505), .055, .095)
            u = p.z
        else:
            w = (1 - ramp(abs(p.z - 1.10), .055, .085)) * ramp(abs(p.x), .02, .07)
            u = p.z
        return -.0042 * w * (.5 + .5 * math.cos(2 * math.pi * u / .0165))
    swell(g, ribs)

    def zone(p):
        k, s, t = region(p)
        if k == "arm":
            return int(.41 < t < .63)
        if k == "leg":
            return int(.41 < t < .60 or p.z > .70 and p.x * s < .085)
        return int(1.015 < p.z < 1.185 or p.z > 1.475 or p.z < .84)
    tint(g, zone, ["neo", "neoblack"])
    f = limbs(g)
    T = f.T
    # trunk
    for s in SIDES:
        Plate(T, [(s * 3, .62), (s * 3, .93), (s * 24, .965), (s * 62, .80), (s * 58, .60), (s * 30, .54)], "teal", gap=.003, thick=.008, crown=.006)
        Plate(T, [(s * 5, .30), (s * 5, .50), (s * 40, .55), (s * 44, .36), (s * 26, .28)], "ink", gap=.001, thick=.005, crown=.002)
        Plate(T, [(s * 60, .02), (s * 58, .17), (s * 116, .18), (s * 118, .03)], "teal", gap=.003, thick=.007)
        Plate(T, [(180 - s * 22, .56), (180 - s * 22, .92), (180 - s * 50, .92), (180 - s * 66, .70), (180 - s * 46, .54)], "teal", gap=.003, thick=.008, crown=.004)
    for k in range(7):
        t = .05 + k * .125
        w = 15 - abs(k - 4) * 1.4
        Plate(T, [(180 - w, t), (180 - w * .8, t + .105), (180, t + .125), (180 + w * .8, t + .105), (180 + w, t), (180, t + .018)], "ink", gap=.006, thick=.011, ridge=.010, soft=1)
    band(T, .205, .030, "neoblack", .004)
    obox(sit(T, 0, .205, .004), (0, 0, .004), (.052, .036, .010), "graph", .004)
    # clip rails for the pack on the shoulder blades
    for s in SIDES:
        obox(sit(T, 180 - s * 34, .74, .014), (0, 0, 0), (.014, .110, .012), "gunmetal", .003)
    # high collar
    lathe([(.084, 0), (.080, .020), (.078, .045), (.074, .052), (.066, .050)], (0, .004, 1.488), (0, -.04, 1), "ink", seg=56)
    for s in SIDES:
        ua, fa, th, sh = f.UA[s], f.FA[s], f.TH[s], f.SH[s]
        Plate(ua, [(-58, -.02), (-50, -.18), (50, -.18), (58, -.02), (36, .32), (0, .40), (-36, .32)], "teal", gap=.004, thick=.007, crown=.004)
        Plate(ua, [(-34, .46), (-34, .70), (0, .76), (34, .70), (34, .46), (0, .43)], "ink", gap=.002, thick=.005)
        Plate(fa, [(-58, .24), (-40, .16), (40, .16), (58, .24), (44, .82), (0, .90), (-44, .82)], "teal", gap=.003, thick=.007, ridge=.004)
        Plate(fa, [(s * 90 - 26, -.13), (s * 90 - 30, .06), (s * 90, .14), (s * 90 + 30, .06), (s * 90 + 26, -.13)], "ink", gap=.003, thick=.007, crown=.004)
        o = s * 28
        Plate(th, [(o - 40, .18), (o - 46, .60), (o - 20, .78), (o + 26, .72), (o + 52, .40), (o + 46, .16)], "teal", gap=.003, thick=.007, crown=.003)
        Plate(th, [(-44, .86), (-50, 1.0), (-30, 1.12), (30, 1.12), (50, 1.0), (44, .86), (0, .82)], "ink", gap=.004, thick=.008, crown=.007)
        Plate(sh, [(-52, .14), (0, .08), (52, .14), (44, .62), (20, .84), (-20, .84), (-44, .62)], "teal", gap=.003, thick=.008, ridge=.008)
        Plate(sh, [(140, .20), (140, .56), (180, .62), (220, .56), (220, .20), (180, .15)], "ink", gap=.002, thick=.005, crown=.003)
        glove(s, "neoblack", 1.02, "ink", pad="teal", cuff_len=.040, cuff_r=.040)
        bt, _ = boot(s, "neoblack", top=.235, girth=.92, chunk=.85, toe="ink", length=.285)
        band(bt, .20, .018, "ink", .004, tilt=.006)
    # helmet: teardrop with a low fin
    c = V(0, .000, 1.655)
    base = ellipsoid(.106, .128, .140, 2.15)

    def tear(d):
        r = base(d)
        if d.y > 0:
            r += .062 * max(0, d.y) ** 3.2 * max(0, 1 - abs(d.z - .12) * 1.1)
        r *= 1 - .10 * max(0, -d.z) ** 2 * (1 if d.y > 0 else .4)
        return r
    h = star(c, tear, "teal", 128, 80)
    H = Limb(c - V(0, 0, .13), c + V(0, 0, .13), tree(h), reach=.26, t0=.03, t1=.97, nt=60, na=120, smooth=1)
    Plate(H, [(-96, .60), (-70, .74), (0, .80), (70, .74), (96, .60), (72, .43), (26, .26), (0, .22), (-26, .26), (-72, .43)], "visor", gap=.001, thick=.005, edge=.008, soft=3)
    Plate(H, [(-30, .045), (-34, .16), (0, .185), (34, .16), (30, .045)], "ink", gap=.001, thick=.007, soft=2)
    for s in SIDES:
        Plate(H, [(s * 104, .42), (s * 104, .58), (s * 128, .64), (s * 138, .50), (s * 126, .38)], "ink", gap=.001, thick=.006)
        for k in range(3):
            Plate(H, [(s * (12 + k * 9), .075), (s * (12 + k * 9), .135), (s * (16 + k * 9), .135), (s * (16 + k * 9), .075)], "gunmetal", gap=.007, thick=.002, soft=1)
    P = [(.045, .128), (.100, .124), (.160, .092), (.205, .040), (.196, .020), (.140, .030), (.060, .080)]
    prism([(c.y + y, c.z + z) for y, z in rounded(P, 2)], .012, "ink", axis="x", bevel=.004, taper=.8)
    m = sit(T, 180, .86, .020)
    ribbed_hose([c + V(.030, .120, -.085), c + V(.040, .150, -.125), V(.034, .165, 1.46), m @ V(.012, 0, .004)], .011, pitch=.008)
    lamp(sit(f.UA[1], -8, -.05, .012), .85)


# ------------------------------------------------------------------------------------------------ 3
def knight():
    """Armour cut from dead machines, over a quilted suit."""
    begin()
    part("body")
    cloth("quilt", "#23272E", bump=.45, grain=.0018)
    cloth("web", "#2E3136", bump=.6, grain=.0025)
    cloth("bootblack", "#17191B", rough=.6, bump=.15)
    f = dressed("knight", "quilt", dict(all=1.03), 1.08, .045, sub=1, voxel=.0075)

    def quilting(p):
        k, s, t = region(p)
        if k == "arm":
            a = J["shoulder"].lerp(J["wrist"], t)
            q = math.atan2(p.y - a.y, abs(p.x) - a.x) * .055
            v = t * .56
        elif k == "leg":
            q, v = math.atan2(p.x * s - .115, -p.y) * .075, p.z
        else:
            q, v = math.atan2(p.x, -p.y) * .150, p.z
        n = .050
        a, b = abs(math.sin(math.pi * (q + v) / n)), abs(math.sin(math.pi * (q - v) / n))
        return .0055 * min(a, b) ** .5
    swell(f.ob, quilting)
    T = f.T
    B, N, G = "deepblue", "bare", "graph"
    p = Plate(T, [(-68, .56), (-66, .84), (-34, .96), (10, .97), (12, .52), (-30, .50)], B, gap=.010, thick=.009, crown=.008, soft=1)
    p.screws([(-58, .62), (-57, .80), (-32, .90), (3, .91), (4, .58), (-30, .56)], .006, "steel")
    p = Plate(T, [(15, .60), (15, .95), (38, .95), (66, .82), (68, .60), (40, .54)], N, gap=.012, thick=.008, crown=.006, soft=1)
    p.screws([(22, .66), (22, .89), (40, .88), (58, .78), (59, .65)], .006)
    weld([T.at(13.5, t, .021) for t in np.linspace(.60, .93, 14)], .0045)
    q = Plate(T, [(-54, .33), (-58, .50), (0, .485), (50, .51), (50, .36), (0, .30)], G, gap=.012, thick=.008, crown=.005, soft=1)
    q.screws([(-48, .42), (44, .44)], .006, "steel")
    Plate(T, [(-44, .16), (-50, .345), (0, .315), (44, .345), (40, .18), (0, .10)], B, gap=.016, thick=.008, crown=.004, soft=1).screws([(-38, .27), (36, .28)], .006, "steel")
    # back
    Plate(T, [(126, .60), (128, .88), (150, .95), (232, .93), (234, .62), (180, .55)], B, gap=.010, thick=.009, crown=.004, soft=1).screws([(134, .66), (136, .84), (226, .86), (227, .67)], .006, "steel")
    Plate(T, [(130, .28), (128, .56), (180, .50), (232, .56), (230, .28), (180, .23)], G, gap=.006, thick=.008, soft=1)
    m = backmount(T, "graph", lo=.36, hi=.82, w=22)
    # tassets
    for s in SIDES:
        th = f.TH[s]
        o = s * 12
        Plate(th, [(o - 40, .12), (o - 46, .46), (o + 4, .52), (o + 44, .44), (o + 40, .10)], B if s > 0 else G, gap=.012, thick=.008, crown=.006, soft=1).screws([(o - 32, .19), (o + 32, .17)], .0055, "steel")
        o = s * 88
        Plate(th, [(o - 34, .12), (o - 36, .54), (o + 34, .56), (o + 34, .12)], G if s > 0 else B, gap=.010, thick=.007, crown=.004, soft=1).screws([(o - 24, .19), (o + 24, .19), (o, .48)], .0055)
        band(th, .66, .026, "web", .003)
        sh = f.SH[s]
        Plate(th, [(-52, .86), (-62, 1.0), (-44, 1.10), (0, 1.13), (44, 1.10), (62, 1.0), (52, .86), (0, .80)], N if s > 0 else B, gap=.012, thick=.009, crown=.016, soft=2)
        Plate(sh, [(-60, .15), (0, .10), (60, .15), (50, .70), (0, .76), (-50, .70)], B if s > 0 else N, gap=.008, thick=.008, ridge=.010, soft=1).screws([(-46, .22), (46, .22), (-40, .62), (40, .62)], .0055, "steel")
        band(sh, .34, .020, "web", .003)
        band(sh, .56, .020, "web", .003)
        glove(s, "bootblack", 1.12, G, pad="bare", cuff_len=.075, cuff_r=.052)
        bt, _ = boot(s, "bootblack", top=.27, girth=1.08, toe="bare", chunk=1.25)
        band(bt, .16, .022, "web", .004)
        band(bt, .34, .022, "web", .004)
        fa = f.FA[s]
        Plate(fa, [(s * 90 - 40, -.14), (s * 90 - 46, .06), (s * 90, .15), (s * 90 + 46, .06), (s * 90 + 40, -.14)], G, gap=.008, thick=.008, crown=.010)
    # right arm: the big one. left arm: light, with the lamp
    ua, fa = f.UA[-1], f.FA[-1]
    for t0, t1, w, g_, mt in ((.34, .66, 62, .010, G), (.12, .44, 70, .020, B), (-.22, .22, 82, .032, B)):
        q = Plate(ua, [(-w * .86, t0), (-w, t1 - .10), (-w * .5, t1), (w * .5, t1), (w, t1 - .10), (w * .86, t0)], mt, gap=g_, thick=.009, crown=.010 if mt == B else .004, soft=2)
        q.screws([(-w * .72, t1 - .12), (w * .72, t1 - .12)], .006, "steel")
        if t0 < 0:
            q.rim(.005, "steel", inset=.004)
    Plate(fa, [(-74, .12), (-60, .06), (60, .06), (74, .12), (60, .80), (0, .86), (-60, .80)], B, gap=.010, thick=.009, crown=.004, soft=1).screws([(-56, .16), (56, .16), (-48, .72), (48, .72)], .0055, "steel")
    band(fa, .30, .020, "web", .003)
    ua, fa = f.UA[1], f.FA[1]
    q = Plate(ua, [(-56, -.16), (-62, .16), (0, .30), (62, .16), (56, -.16)], N, gap=.012, thick=.008, crown=.006, soft=2)
    q.screws([(-46, .10), (46, .10)], .006)
    Plate(ua, [(-46, .32), (-46, .60), (46, .60), (46, .32)], G, gap=.006, thick=.006, soft=1)
    Plate(fa, [(-52, .16), (-44, .10), (44, .10), (52, .16), (44, .66), (-44, .66)], G, gap=.008, thick=.008, soft=1).screws([(-38, .20), (38, .20), (0, .58)], .0055, "steel")
    lamp(sit(ua, -10, -.08, .024), 1.0)
    # straps
    Strap(T, [(-36, .94), (-20, 1.01)], .032, "web")
    Strap(T, [(34, .92), (20, 1.01)], .032, "web")
    b = band(T, .215, .046, "web", .005)
    for a in (-78, 78, 104, -104):
        pouch(sit(T, a, .185, .006), (.062, .074, .030), "web")
    # helm
    z0 = 1.520
    half = [(0, -.128), (.052, -.112), (.092, -.052), (.098, .030), (.074, .098), (0, .118)]

    def ring(z, k, dy=0.0, kx=1.0):
        return [V(x * k * kx, y * k + dy, z) for x, y in mirror(half)]
    cuts = [kit.box((.150, .16, .013), (0, -.12, 1.672), B, bevel=0)]
    for i in range(5):
        for r in range(2):
            cuts.append(kit.rod((-.020 - i * .010, -.2, 1.592 - r * .016), (-.020 - i * .010, 0, 1.592 - r * .016), .0032, B, seg=10))
    hull([ring(z0 - .012, .93), ring(z0 + .05, 1.0), ring(1.690, 1.03), ring(1.752, .99, .002), ring(1.785, .80, .004), ring(1.797, .55, .006)], B, .004, cuts, core="visor", inset=.012)
    for s in SIDES:      # riveted cross band and brow
        ribbon([(V(s * x, y, z), V(s * nx, ny, 0)) for x, y, z, nx, ny in ((.004, -.1325, 1.648, .1, -1), (.056, -.1150, 1.648, .5, -1), (.0945, -.056, 1.648, 1, -.4), (.1012, .028, 1.648, 1, .1))], .022, .004, "bare")
        for x, y in ((.030, -.127), (.078, -.090), (.1015, -.015)):
            screw((s * x, y, 1.648), V(s * x, y * .6, 0), .0045, "gunmetal")
    ribbon([(V(0, y, z), n) for y, z, n in ((-.1295, 1.545, V(0, -1, 0)), (-.1320, 1.600, V(0, -1, 0)), (-.1335, 1.655, V(0, -1, .02)))], .020, .005, "bare")
    ribbon([(V(0, y, z), n) for y, z, n in ((-.1335, 1.688, V(0, -1, .05)), (-.1270, 1.752, V(0, -1, .5)), (-.098, 1.788, V(0, -.4, 1)), (0, 1.799, V(0, 0, 1)), (.085, 1.790, V(0, .4, 1)), (.119, 1.750, V(0, 1, .4)), (.122, 1.66, V(0, 1, 0)))],
           .020, .005, "bare")
    lathe([(.112, 0), (.108, .016), (.098, .034), (.090, .034)], (0, .004, 1.492), (0, 0, 1), "graph", seg=48)
    ribbed_hose([V(-.060, .100, 1.575), V(-.085, .150, 1.545), V(-.075, .190, 1.47), m @ V(0, 0, .018)], .015)
    lathe([(.022, -.01), (.022, .014), (.017, .018)], V(-.056, .094, 1.578), (-.5, 1, -.35), "steel", seg=24)


# ------------------------------------------------------------------------------------------------ 4
def hood():
    """The quiet scavenger: waxed hood, sealed mask, closed storm coat over waders."""
    begin()
    part("body")
    cloth("wax", "#2C4636", rough=.55, bump=.22, grain=.0016, dust=.4, streak=.35)
    cloth("waxdark", "#1B2B24", rough=.5, bump=.22, grain=.0016, dust=.4, streak=.35)
    cloth("wader", "#1D2428", rough=.42, bump=.12, dust=.55, streak=.4)
    cloth("wrap", "#4D5A5C", bump=.8, grain=.002)
    cloth("web", "#23282A", bump=.6, grain=.0025)
    cloth("maskrub", "#111315", rough=.5, bump=.08, grain=.001, dust=.25)
    f = dressed("hood", "wax", dict(all=1.0), 1.12, .11, pin_bands(ankle=.60, wrist=.55, belt=1.05))
    tint(f.ob, lambda p: int(p.z < 1.02 and region(p)[0] != "arm"), ["wax", "wader"])
    T = f.T
    # coat skirt, simulated on its own
    nu, nv = 168, 46
    bm = bmesh.new()
    rows = []
    for i in range(nv):
        t = i / (nv - 1)
        z = 1.056 - .405 * t
        row = []
        for k in range(nu + 1):
            a = -178 + 372 * k / nu                           # laps over itself at the front
            lap = .010 * max(0, (a - 160) / 34) if a > 160 else 0
            r = max(T.r(a + 180, max(-.1, (z - .90) / .60)) + .004, .150) if t < .06 else 0
            ca, sa = math.cos(math.radians(a + 180)), math.sin(math.radians(a + 180))
            rx, ry = .172 + .105 * t ** .8, .128 + .100 * t ** .8
            e = (abs(ca / ry) ** 2.2 + abs(sa / rx) ** 2.2) ** (-1 / 2.2)
            row.append(bm.verts.new(V(sa * (e + lap), -ca * (e + lap) + .004, z)))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for k in range(nu):
            bm.faces.new((a[k], b[k], b[k + 1], a[k + 1]))
    skirt = _obj(bm, "wax")
    drape(skirt, [f.ob], lambda p: 1 if p.z > 1.040 else 0, key="hood_skirt", grow=.03, frames=40, stiff=14, bend=1.2, mass=.5, gap=.004)
    m = skirt.modifiers.new("t", "SOLIDIFY")
    m.thickness, m.offset = .005, 1
    R._apply(skirt)
    refine(skirt)
    # storm flap down the chest
    Plate(T, [(-14, .24), (-16, .94), (14, .97), (12, .24)], "waxdark", gap=.004, thick=.005, soft=1)
    for t in (.36, .53, .70, .86):
        m = sit(T, -5, t, .010)
        obox(m, (0, 0, .002), (.046, .015, .005), "web", .002)
        obox(m, (.016, 0, .005), (.012, .020, .005), "gunmetal", .002)
    # belt, cross strap, pouches
    band(T, .262, .044, "web", .005, gap=.006)
    m = sit(T, -4, .262, .010)
    obox(m, (0, 0, .003), (.062, .054, .008), "gunmetal", .004)
    obox(m, (0, 0, .008), (.038, .030, .006), "steel", .003)
    s1 = Strap(T, [(58, .30), (36, .52), (10, .74), (-16, .92), (-24, 1.01)], .036, "web", gap=.010)
    s1.buckle(.62, "gunmetal", 1.3)
    s1.loop(.25, "waxdark")
    Strap(T, [(180 + 60, .30), (180 + 36, .52), (180, .74), (180 - 24, .92), (180 - 28, 1.01)], .036, "web", gap=.010)
    for a, w in ((-62, .078), (-94, .070), (70, .086), (102, .064)):
        pouch(sit(T, a, .232, .010), (w, .092, .036), "waxdark")
    m = backmount(T, "graph", lo=.42, hi=.84, w=23)
    ARM = {}
    for s in SIDES:
        fa = f.FA[s]
        w = fa
        Strap(w, [(k * 40, .02 + k * .92 / 58) for k in range(59)], .030, "wrap", t=.0022, gap=.002, res=4)
        band(w, .06, .018, "web", .003, gap=.003).buckle(.02, k=.8)
        band(w, .80, .018, "web", .003, gap=.003)
        Plate(f.UA[s], [(-60, -.20), (-66, .10), (0, .20), (66, .10), (60, -.20)], "waxdark", gap=.004, thick=.004, soft=2)
        Plate(f.UA[s], [(-26, .42), (-26, .74), (26, .74), (26, .42)], "waxdark", gap=.003, thick=.009, soft=2)
        glove(s, "maskrub", 1.04, "maskrub", cuff_len=.050, cuff_r=.044)
        bt, _ = boot(s, "maskrub", top=.44, girth=1.12, chunk=1.15, toe="ink")
        band(bt, .16, .020, "web", .004)
        band(bt, .80, .022, "web", .004)
    # mask
    c = V(0, -.004, 1.648)
    base = ellipsoid(.088, .108, .122, 2.2)
    star(c, lambda d: base(d) * (1 + .10 * max(0, -d.y) ** 4 * max(0, -d.z + .25)), "maskrub", 96, 60)
    for s in SIDES:
        d = V(s * .42, -1, .10).normalized()
        o = c + V(s * .040, -.090, .018)
        lathe([(.040, -.016), (.040, .008), (.037, .014), (.034, .014), (.031, .006)], o, d, "gunmetal", seg=48)
        lathe([(.034, .004), (.029, .012), (.016, .0165), (0, .018)], o, d, "visor", seg=48, angle=80)
        ring_of(screw, o + d * .011, d, .0365, 6, r=.0022)
    # snout and the single side filter
    o, d = c + V(0, -.100, -.050), V(0, -1, -.30).normalized()
    lathe([(.036, -.020), (.034, .012), (.029, .022), (.029, .030), (.024, .034), (.020, .030), (0, .030)], o, d, "ink", seg=40)
    for k in range(3):
        obox(Matrix.Translation(o + d * .031) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), (0, (k - 1) * .010, 0), (.030, .0035, .004), "gunmetal", .001)
    o, d = c + V(-.052, -.088, -.052), V(-.80, -.62, -.30).normalized()
    lathe([(.022, -.012), (.022, .012), (.036, .016), (.038, .020), (.038, .030), (.036, .033), (.038, .036), (.038, .048), (.035, .053), (.012, .055), (0, .055)], o, d, "graph", seg=48, angle=28)
    # hood: a shell open at the front, sagging to a soft point behind
    rng = random.Random(5)
    ph = [rng.uniform(0, 6.28) for _ in range(6)]

    def cowl(d):
        r = ellipsoid(.126, .140, .150, 2.1)(d)
        r += .040 * max(0, d.y) ** 2 * max(0, d.z + .35)
        r += .022 * max(0, d.z) ** 6 * (1 if d.y < .3 else .6)
        q = math.atan2(d.x, d.z)
        r += .0045 * math.sin(q * 5 + ph[0] + d.y * 5) * max(0, d.y + .4) + .003 * math.sin(d.z * 17 + d.y * 9 + ph[1]) * max(0, d.y + .3)
        return r
    hd = star(c + V(0, .006, .004), cowl, "wax", 168, 104)
    bm = bmesh.new()
    bm.from_mesh(hd.data)
    cc = c + V(0, .006, .004)

    def opening(p):
        q = p - cc
        if q.y > -.045:
            return False
        return (abs(q.x) / .086) ** 2.3 + (abs(q.z - .004) / (.112 if q.z > 0 else .20)) ** 2.3 < 1
    bmesh.ops.delete(bm, geom=[a for a in bm.faces if opening(a.calc_center_median())], context="FACES")
    bmesh.ops.delete(bm, geom=[a for a in bm.faces if a.calc_center_median().z < cc.z - .135], context="FACES")
    for _ in range(6):                                          # even out the cut edge
        nv_ = {}
        for v in bm.verts:
            if v.is_boundary:
                e = [x.other_vert(v) for x in v.link_edges if x.is_boundary]
                if len(e) == 2:
                    nv_[v] = v.co.lerp((e[0].co + e[1].co) / 2, .6)
        for v, p in nv_.items():
            v.co = p
    bm.to_mesh(hd.data)
    bm.free()
    m = hd.modifiers.new("t", "SOLIDIFY")
    m.thickness, m.offset = .008, -1
    m2 = hd.modifiers.new("b", "BEVEL")
    m2.width, m2.segments, m2.limit_method = .0025, 2, "ANGLE"
    R._apply(hd)
    refine(hd)
    tube([cc + V(0, y, z) for y, z in ((-.095, .118), (-.03, .1575), (.05, .163), (.12, .132), (.168, .066), (.178, 0), (.158, -.07))], .0024, "waxdark")
    # folded cowl round the neck
    for k, (z, a, b, r) in enumerate(((1.530, .118, .112, .026), (1.502, .142, .124, .028), (1.473, .158, .130, .024))):
        P = []
        for i in range(96):
            t = 2 * math.pi * i / 96
            w = .006 * math.sin(3 * t + ph[k]) + .004 * math.sin(7 * t + ph[k + 1])
            P.append(V(math.cos(t) * (a + w), .010 + math.sin(t) * (b + w), z + .008 * math.sin(2 * t + ph[k + 2]) - .014 * max(0, -math.sin(t)) + .004 * math.sin(9 * t + ph[k])))
        tube(P, r, "wax" if k != 1 else "waxdark", closed=True, seg=20, squash=.8)
    ribbed_hose([V(-.115, -.105, 1.565), V(-.165, -.075, 1.505), V(-.170, .050, 1.500), V(-.100, .175, 1.470), m_at(T, 180, .765, .034)], .013)
    lamp(sit(f.UA[1], -6, -.12, .010), .95)


def m_at(T, a, t, h):
    return sit(T, a, t, h) @ V(0, 0, 0)


def _obj(bm, material):
    from figure import _object
    return _object(bm, material)


# ------------------------------------------------------------------------------------------------ 5
def deeprig():
    """A hard deep-water suit on a human scale: shells and rotary joints, no cloth at all."""
    begin()
    part("body")
    P, K, G = "petrol", "ink", "graph"
    lim = {}

    def ringjoint(p, d, r, w=.030, bolts=12):
        lathe([(r * .90, -w / 2), (r, -w / 2 + .003), (r, -w * .12), (r * .965, -w * .06), (r * .965, w * .06), (r, w * .12), (r, w / 2 - .003), (r * .90, w / 2)], p, d, "steel", seg=64, angle=28)
        ring_of(screw, Vector(p) + Vector(d).normalized() * w * .30, d, r * 1.0, 0, r=.004)
        for i in range(bolts):
            a = 2 * math.pi * i / bolts
            m = frame(Vector(p), Vector(p) + Vector(d))
            q = m @ V(r * math.cos(a), r * math.sin(a), w * .28)
            screw(q, (q - m @ V(0, 0, w * .28)), .0032, "gunmetal")

    def shell(a, b, prof, mat_=P, seg=64):
        a, b = Vector(a), Vector(b)
        L = (b - a).length
        lathe([(r, t * L) for t, r in prof], a, b - a, mat_, seg=seg, angle=38)

    # trunk
    sec = [(.985, .120, .100), (1.000, .150, .122), (1.045, .166, .134), (1.13, .184, .152), (1.23, .200, .170), (1.33, .204, .176), (1.41, .186, .168), (1.46, .160, .154), (1.485, .135, .138)]
    tr = loft([((0, .004, z), a, b) for z, a, b in sec], P, seg=96, power=2.5)
    T = Limb((0, .004, .90), (0, .004, 1.50), tree(tr), reach=.30, first=True, t0=.16, t1=.96, smooth=0)
    band(T, .575, .012, G, .003, gap=-.001)
    pl = Plate(T, [(-40, .40), (-44, .80), (-26, .88), (26, .88), (44, .80), (40, .40)], P, gap=.002, thick=.012, crown=.004, soft=2)
    pl.rim(.0035, K, inset=-.002, h=.002)
    pl.screws([(-35, .46), (35, .46), (-36, .78), (36, .78), (0, .43), (0, .845)], .0055, "steel")
    m = sit(T, -20, .66, .020)
    grille(m @ V(0, 0, .004), .060, .040, 4, normal=m.to_3x3() @ V(0, 0, 1), up=m.to_3x3() @ V(0, 1, 0), depth=.010)
    m = sit(T, 20, .66, .018)
    lathe([(.028, 0), (.028, .010), (.024, .014), (.024, .008), (0, .008)], m @ V(0, 0, 0), m.to_3x3() @ V(0, 0, 1), "steel", seg=40)
    lathe([(.022, .008), (.012, .011), (0, .012)], m @ V(0, 0, 0), m.to_3x3() @ V(0, 0, 1), "visor", seg=40, angle=80)
    for s in SIDES:
        Plate(T, [(s * 74, .36), (s * 72, .56), (s * 108, .56), (s * 106, .36)], K, gap=.001, thick=.008, soft=2).screws([(s * 80, .40), (s * 100, .40), (s * 79, .52), (s * 101, .52)], .004)
    bm_ = backmount(T, G, lo=.38, hi=.80, w=25)
    # waist joint and hip shell
    torus((0, .004, .985), (0, 0, 1), .001, .001, K)
    for k, z in enumerate((.988, .972, .956)):
        loft([((0, .004, z - .007), .150 - k * .002, .122), ((0, .004, z), .158 - k * .002, .129), ((0, .004, z + .007), .150 - k * .002, .122)], "rubber", seg=72, power=2.4)
    hp = loft([((0, .004, .952), .150, .124), ((0, .004, .940), .166, .134), ((0, .004, .900), .172, .136), ((0, .004, .860), .150, .124), ((0, .004, .825), .090, .096), ((0, .004, .805), .050, .070)], P, seg=80, power=2.4)
    # dome
    c = V(0, -.006, 1.575)
    Rr = .172
    lathe([(.150, 0), (.186, .006), (.190, .014), (.190, .034), (.184, .040), (.172, .044)], (0, -.002, 1.468), (0, -.05, 1), "steel", seg=96, angle=28)
    ring_of(screw, V(0, -.003, 1.492), (0, -.05, 1), .0, 0)
    ob = star(c, ellipsoid(Rr, Rr, .200, 2.05), P, 128, 80)
    H = Limb(c - V(0, 0, .19), c + V(0, 0, .19), tree(ob), reach=.24, t0=.03, t1=.97, nt=64, na=128, smooth=0)
    vis = Plate(H, [(-78, .34), (-82, .58), (-62, .75), (0, .82), (62, .75), (82, .58), (78, .34), (0, .30)], "visor", gap=.001, thick=.010, edge=.012, soft=3)
    vis.rim(.0075, "graph", inset=-.003, h=.003)
    for d in range(-72, 73, 24):
        screw(H.at(d, .325 if abs(d) < 60 else .33, .009), H.normal(d, .33) + V(0, 0, -.4), .0042, "steel")
    for s in SIDES:
        Plate(H, [(s * 100, .42), (s * 100, .62), (s * 150, .62), (s * 150, .42)], K, gap=.001, thick=.007, soft=2)
        ribbon([(H.at(s * 38 + s * a * .0, .83 + 0 * a, .002), H.normal(s * 38, .83)) for a in (0, 1)] if False else [(H.at(s * 30, t, .001), H.normal(s * 30, t)) for t in np.linspace(.86, .95, 6)], .010, .005, K)
    # limbs
    for s in SIDES:
        sh, el, wr, hi, kn, an = (j(n, s) for n in ("shoulder", "elbow", "wrist", "hip", "knee", "ankle"))
        sh = sh + V(s * .022, 0, -.022)
        d = (el - sh).normalized()
        o = V(s * .92, 0, -.30).normalized()
        ringjoint(V(s * .178, .004, 1.408), o, .094, .034)
        ball(sh, .090, P, seg=48)
        ringjoint(sh + d * .062, d, .076, .026)
        shell(sh + d * .070, el - d * .030, [(0, .064), (.02, .071), (.35, .071), (.80, .062), (.98, .058), (1, .050)])
        ball(el, .058, K, seg=40)
        ringjoint(el - d * .026, d, .062, .022, 10)
        e = (wr - el).normalized()
        ringjoint(el + e * .030, e, .062, .022, 10)
        a, b = el + e * .038, wr - e * .012
        shell(a, b, [(0, .054), (.03, .061), (.30, .064), (.78, .054), (.97, .050), (1, .042)])
        ringjoint(wr - e * .004, e, .049, .022, 8)
        fa = Limb(a, b, D_tree(s, a, b, .064), front=(s, 0, .3), reach=.1, t0=0, t1=1, smooth=0)
        # gauntlet
        g, _ = glove(s, "rubber", 1.22, None, pad=P)
        ax = V(s, 0, 0)
        # leg
        dl = (kn - hi).normalized()
        ho = hi + V(s * .012, .004, -.045)
        ringjoint(ho, (V(s * .42, 0, -1)).normalized(), .104, .034)
        t0 = ho + dl * .030
        shell(t0, kn - dl * .040, [(0, .080), (.04, .095), (.35, .093), (.80, .078), (.97, .072), (1, .060)])
        ringjoint(kn - dl * .034, dl, .076, .024)
        ball(kn, .070, K, seg=44)
        dk = (an - kn).normalized()
        ringjoint(kn + dk * .038, dk, .076, .024)
        a, b = kn + dk * .048, an - dk * .085
        shell(a, b, [(0, .064), (.04, .074), (.30, .077), (.80, .066), (.96, .063), (1, .054)])
        ringjoint(b + dk * .008, dk, .064, .024, 10)
        cap = Limb(hi, kn + dk * .06, None, reach=0) if False else None
        # knee and thigh fairings
        kl = Limb(kn - dl * .055, kn + dk * .060, tree(*S.parts["body"]["objs"][-60:]), reach=.13, t0=0, t1=1, nt=24, na=60, smooth=3)
        Plate(kl, [(-40, .08), (-52, .50), (-38, .92), (38, .92), (52, .50), (40, .08)], P, gap=.006, thick=.009, crown=.006, soft=2).screws([(-30, .20), (30, .20), (-30, .80), (30, .80)], .004, "steel")
        boot(s, "graph", top=.150, girth=1.26, chunk=1.6, toe=P, width=1.04)
        rm = V(an.x, an.y + .004, .150)
        ringjoint(rm, (0, 0, 1), .068, .024, 10)
        # forearm console and piping
        q = Limb(el, wr, tree(*S.parts["body"]["objs"][-400:]), front=(s, 0, .3), reach=.12, t0=.1, t1=.95, smooth=1)
        Plate(q, [(-30, .30), (-30, .70), (30, .70), (30, .30)], K, gap=.001, thick=.009, soft=2)
        up = V(0, 1, 0)
        ribbed_hose([sh + V(s * .010, .088, .000), sh.lerp(el, .45) + V(s * .010, .098, 0), el + V(s * .010, .074, 0), el.lerp(wr, .30) + V(0, .066, 0)], .0075, pitch=.007)
    ribbed_hose([V(.085, .150, 1.560), V(.120, .195, 1.520), V(.095, .215, 1.45), bm_ @ V(0, 0, .02)], .016)
    lathe([(.024, -.02), (.024, .010), (.019, .016)], V(.080, .142, 1.565), (.45, 1, -.2), "steel", seg=28)
    lamp(Matrix.Translation(V(.200, -.006, 1.488)) @ Euler((0, math.radians(24), 0)).to_matrix().to_4x4(), 1.1)


def D_tree(s, a, b, r):
    o = kit.rod(a, b, r, "ink", seg=32)
    t = tree(o)
    drop(o)
    return t


# ------------------------------------------------------------------------------------------------ 6
def courier():
    """Bright, graphic, modern: colour-blocked technical suit and an angular helmet."""
    begin()
    part("body")
    cloth("vio", "#4637A8", rough=.7, bump=.22, grain=.0013, dust=.35)
    cloth("blk", "#17181C", rough=.75, bump=.3, grain=.0013, dust=.35)
    cloth("pale", "#8FA0C8", rough=.7, bump=.2, grain=.0013, dust=.35)
    cloth("web", "#202228", bump=.6, grain=.0025)
    f = dressed("courier", "vio", dict(all=1.0), 1.12, .10, pin_bands(ankle=.74, wrist=.92, belt=1.01))

    def zone(p):
        k, s, t = region(p)
        x = abs(p.x)
        if k == "arm":
            return 1 if t > .56 else 0
        if k == "leg":
            if .56 < (0.905 - p.z) / .41 + .0 * x < .60:
                return 0
            return 1 if x < .100 or p.z < .56 else 0
        if p.z < 1.02:
            return 1 if x < .100 else 0
        return 1 if x > .118 and p.z < 1.34 or p.z > 1.43 - .0 and x < .1 else 0
    tint(f.ob, zone, ["vio", "blk"])
    T = f.T
    # seam tape over the colour changes
    for s in SIDES:
        fr = [((s * 52), .22), ((s * 53), .45), ((s * 54), .62), ((s * 60), .74)]
        Strap(T, fr, .014, "blk", t=.0015, gap=.001)
        Strap(T, [(180 - s * a, t) for a, t in ((52, .22), (53, .45), (54, .62), (60, .74))], .014, "blk", t=.0015, gap=.001)
        band(f.FA[s], .13, .020, "blk", .002)
        ua, fa, th, sh = f.UA[s], f.FA[s], f.TH[s], f.SH[s]
        # shoulder panel, chevron
        Plate(ua, [(-56, -.20), (-62, .24), (0, .40), (62, .24), (56, -.20)], "blk", gap=.003, thick=.004, soft=1)
        for k in range(2):
            t = .48 + k * .13
            Strap(ua, [(-60, t - .06), (0, t + .03), (60, t - .06)], .020, "pale", t=.0018, gap=.002)
        # soft armour
        for k, (t0, t1) in enumerate(((.74, .87), (.885, 1.0), (1.015, 1.12))):
            Plate(th, [(-50, t0 + .02), (-54, t1 - .02), (-34, t1), (34, t1), (54, t1 - .02), (50, t0 + .02), (30, t0), (-30, t0)], "ink", gap=.005, thick=.012, crown=.008, soft=2)
        band(th, .70, .022, "web", .003).buckle(.26, k=.9)
        e = s * 90
        Plate(fa, [(e - 40, -.14), (e - 44, .08), (e, .16), (e + 44, .08), (e + 40, -.14)], "ink", gap=.004, thick=.011, crown=.007)
        Plate(fa, [(-40, .28), (-40, .74), (0, .80), (40, .74), (40, .28), (0, .24)], "violetshell", gap=.004, thick=.007, soft=1)
        # cargo pocket and leg line
        pouch(sit(th, s * 90, .46, .002), (.100, .130, .020), "blk", "blk", bulge=.010)
        Strap(th, [(s * 42, .12), (s * 46, .40), (s * 44, .68)], .016, "pale", t=.0018, gap=.002)
        glove(s, "blk", 1.08, "blk", pad="violetshell", cuff_len=.060, cuff_r=.050)
        bt, _ = boot(s, "blk", top=.31, girth=1.14, chunk=1.55, toe="ink")
        Plate(bt, [(-58, .30), (-50, .50), (50, .50), (58, .30), (40, .12), (-40, .12)], "violetshell", gap=.002, thick=.008, crown=.003, soft=2)
        for t in (.10, .40):
            band(bt, t, .022, "web", .004)
        Plate(bt, [(150, .10), (150, .40), (210, .40), (210, .10)], "ink", gap=.002, thick=.007, soft=2)
    # jacket hem and zip
    band(T, .185, .050, "blk", .005, gap=.003)
    Plate(T, [(-6, .24), (-6, .93), (6, .93), (6, .24)], "blk", gap=.002, thick=.003, soft=1)
    tube([T.at(0, t, .0065) for t in np.linspace(.25, .92, 30)], .0026, "gunmetal")
    obox(sit(T, 0, .185, .008), (0, 0, .003), (.056, .044, .008), "ink", .004)
    # chest rig: webbing only
    for s in SIDES:
        q = Strap(T, [(s * 24, .20), (s * 26, .45), (s * 27, .70), (s * 25, .90), (s * 19, 1.01)], .038, "web", gap=.005)
        q.buckle(.40, "ink", 1.4)
        q.loop(.72, "violetshell", .040)
        q.loop(.58, "ink")
        Strap(T, [(180 - s * a, t) for a, t in ((30, .22), (24, .45), (22, .70), (20, 1.0))], .038, "web", gap=.005)
        pouch(sit(T, s * 58, .34, .006), (.080, .100, .026), "blk", "violetshell")
        Strap(T, [(s * 27, .50), (s * 58, .52), (s * 90, .50), (s * 122, .50), (180 - s * 24, .52)], .026, "web", gap=.006)
    Strap(T, [(-26, .68), (0, .69), (26, .68)], .026, "web", gap=.009).buckle(.5, "ink", 1.2)
    m = backmount(T, "ink", lo=.36, hi=.80, w=24)
    # collar
    lathe([(.112, 0), (.108, .020), (.103, .055), (.101, .078), (.093, .080), (.090, .060)], (0, .008, 1.468), (0, -.05, 1), "blk", seg=48, angle=60)
    # helmet: folded planes round a flat black face
    def ring(y, w0, w1, w2, z0, z1, z2, z3):
        return [V(x, y, z) for x, z in mirror([(0, z0), (w0, z0), (w1, z1), (w1 * 1.0, (z1 + z2) / 2), (w2, z2), (w2 * .62, z3), (0, z3)])]
    hull([ring(-.112, .050, .074, .070, 1.552, 1.592, 1.735, 1.752), ring(-.078, .066, .098, .092, 1.532, 1.580, 1.758, 1.786), ring(.020, .074, .110, .100, 1.530, 1.580, 1.768, 1.800),
          ring(.088, .068, .098, .088, 1.548, 1.592, 1.752, 1.782), ring(.128, .046, .066, .058, 1.592, 1.622, 1.722, 1.742)], "violetshell", .005)
    f0 = [(0, 1.560), (.043, 1.560), (.068, 1.594), (.069, 1.668), (.064, 1.728), (.040, 1.742), (0, 1.742)]
    hull([[V(x, -.106, z) for x, z in mirror(f0)], [V(x, -.119, z) for x, z in mirror(f0)], [V(x * .93, -.124, 1.652 + (z - 1.652) * .95) for x, z in mirror(f0)]], "visor", .002)
    hull([[V(x * 1.10, y, 1.652 + (z - 1.652) * 1.09) for x, z in mirror(f0)] for y in (-.100, -.113)], "ink", .003)
    for s in SIDES:
        d = V(s, 0, .06).normalized()
        o = V(s * .108, .012, 1.662)
        lathe([(.040, -.012), (.040, .006), (.036, .011), (.028, .011), (.026, .007), (0, .007)], o, d, "ink", seg=8, angle=20)
        disc(o + d * .009, d, .014, .006, "gunmetal", seg=24)
        prism([(-.060, 1.752), (-.020, 1.782), (.080, 1.774), (.110, 1.742), (.080, 1.748), (-.020, 1.756)], .010, "ink", axis="x", at=s * .088, bevel=.002)
        # antennae
        a = V(s * .072, .088, 1.752)
        lathe([(.0085, -.010), (.0085, .020), (.006, .026), (.0045, .050)], a, (s * .10, .42, 1), "ink", seg=20)
        rod(a, a + V(s * .10, .42, 1).normalized() * (.125 if s < 0 else .095), .0024, "polymer", seg=10)
    beam((0, -.02, 1.8005), (0, .095, 1.782), (.030, .008), (.022, .006), "ink")
    grille((0, .1285, 1.668), .050, .040, 4, normal=(0, 1, 0), depth=.006)
    hull([[V(x * k, y, z) for x, z in mirror([(0, 1.538), (.040, 1.542), (.052, 1.566), (.036, 1.584), (0, 1.586)])] for y, k in ((-.090, 1.1), (-.122, 1.0), (-.130, .8))], "ink", .003)
    for x in (-.018, 0, .018):
        obox(Matrix.Translation(V(x, -.1305, 1.562)), (0, 0, 0), (.009, .004, .026), "gunmetal", .001)
    ribbed_hose([V(-.060, .110, 1.600), V(-.082, .160, 1.560), V(-.070, .195, 1.47), m @ V(0, 0, .018)], .013)
    lamp(sit(f.UA[1], -8, -.10, .008), .95)


ALL = dict(bell=bell, runner=runner, knight=knight, hood=hood, deeprig=deeprig, courier=courier)
