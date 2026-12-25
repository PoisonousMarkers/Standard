"""Design 1 again with curved plates: same soldier, same places, colours and markings, every surface a flowing one."""
import kit
import designs as DS
from armour import *  # noqa: F401,F403
from curved import *  # noqa: F401,F403
import curved as K
from designs import C, T0, T1, at_z, frame_at, joints, tz, belt, straps
from wearer import boot, hand_plates, unit

TH = .0075


def chest(F):
    F.on("chest", "spine01")
    pec = [(1.262, [(.022, -.182), (.060, -.186), (.104, -.176), (.142, -.148), (.172, -.092)]), (1.318, [(.022, -.198), (.066, -.202), (.114, -.190), (.154, -.158), (.180, -.104)]),
           (1.372, [(.022, -.196), (.066, -.201), (.112, -.189), (.148, -.158), (.172, -.114)]), (1.418, [(.024, -.174), (.062, -.177), (.102, -.168), (.134, -.146), (.156, -.118)]),
           (1.450, [(.034, -.146), (.062, -.147), (.094, -.142), (.118, -.130), (.134, -.112)])]
    for s in (1, -1):
        # lower edge sweeps up to the side; a raised field follows the outline
        p = F.sheet([[(s * x, y, z) for x, y in r] for z, r in pec], "shell", C, th=.009, rim=.0035, lip=.0035,
                    out=dict(r=(.012, .034, .010, .030), bot=lambda b: .020 * smooth((b + .15) / 1.15), top=lambda b: -.010 * smooth(b)),
                    relief=[field(lambda P: np.minimum(P.d - .0125, (P.s - .034 - .024 * smooth(P.t / P.W))), .0036, .0028)],
                    lines=[["poly", (2.05, -.6), (2.05, .95), (1.45, 1.55), (1.45, 4.6)]] if s > 0 else [["poly", (4.6, 2.35), (2.9, 2.35), (2.35, 2.9), (2.35, 4.6)]],
                    cuts=lambda q: slots(q, .42, 1.55, 4, .006, .026, .012, lean=.25 * s))
        bolts_on(p, [(.22, .30), (3.55, .45), (2.95, 3.4), (1.2, 3.6)], .0040)
        if s > 0:
            lamp(p, 3.05, 1.45, .038, .0068)
        else:
            label(p, 2.45, 1.05, "WRK 07", .011)
    rib = [(1.176, [(.022, -.160), (.060, -.162), (.100, -.152), (.132, -.122), (.152, -.082)]), (1.215, [(.022, -.170), (.064, -.173), (.110, -.161), (.145, -.128), (.166, -.082)]),
           (1.262, [(.022, -.176), (.064, -.179), (.110, -.167), (.148, -.134), (.171, -.086)])]
    for s in (1, -1):
        p = F.sheet([[(s * x, y, z) for x, y in r] for z, r in rib], "shell", C, th=.008, rim=.003, lip=.003,
                    out=dict(r=(.010, .024, .008, .014), bot=lambda b: .016 * smooth((b + .4) / 1.4), top=lambda b: -.010 + .020 * smooth((b + .15) / 1.15)), relief=[step(.009, .0028, .0026)])
        bolts_on(p, [(1.0, .55), (1.25, 3.3)], .0036)
    st = F.sheet(at_z([(1.185, [(-.016, -.168), (0, -.171), (.016, -.168)]), (1.255, [(-.016, -.184), (0, -.188), (.016, -.184)]), (1.330, [(-.016, -.201), (0, -.205), (.016, -.201)]), (1.395, [(-.017, -.186), (0, -.190), (.017, -.186)]),
                       (1.445, [(-.026, -.150), (0, -.154), (.026, -.150)])], 0), "graphite", C, th=.012, out=dict(r=.008), rim=.003, cuts=lambda q: [hole(q, 1.35 + k * .115, 1, fillet(rect(.018, .0036, .4), .0017, 4), .004) for k in range(5)])
    del st
    b = F.sheet(at_z([(1.195, [(0, .094), (.045, .096), (.090, .092), (.128, .070), (.156, .030)]), (1.270, [(0, .110), (.050, .113), (.104, .109), (.148, .084), (.178, .036)]), (1.360, [(0, .117), (.054, .121), (.112, .118), (.156, .096), (.180, .056)]),
                      (1.435, [(0, .112), (.052, .116), (.100, .115), (.134, .102), (.154, .078)]), (1.485, [(0, .090), (.045, .092), (.082, .091), (.110, .083), (.128, .070)])], 0), "shell", C, th=.009, whole=True,
                out=dict(r=(.034, .034, .036, .036), bot=lambda b: .018 * (1 - abs(b)) ** 1.5), rim=.0035, relief=[step(.013, .0036, .0028)], lines=[[(1.62 - .30 * abs(q - 4) / 4 + .0, q) for q in np.linspace(-.6, 8.6, 11)]])
    bolts_on(b, [(.6, 1.2), (.6, 6.8), (3.2, 1.6), (3.2, 6.4)], .0044)


def pack(F, w=.120, z0=1.215, z1=1.440, y0=.104, d=.074):
    F.on("pack", "spine01")
    at = lambda y: facing((0, y, 0), (0, 1, 0))  # noqa: E731
    P = fillet([(-w + .012, z0), (w - .012, z0), (w, z0 + .05), (w - .004, z1 - .05), (w - .034, z1), (-w + .034, z1), (-w + .004, z1 - .05), (-w, z0 + .05)], [.030, .030, .08, .08, .034, .034, .08, .08], 10)
    ob = dome(P, d, "shell", .004, .005, chamfer=.014)
    x = w * .42
    cs = [kit.prism([(s * x - .0013, z0 - .02), (s * x + .0013, z0 - .02), (s * x * .86 + .0013, z1 + .02), (s * x * .86 - .0013, z1 + .02)], .052, "shell", axis="y", at=-d, bevel=0) for s in (-1, 1)]
    cs.append(kit.prism(fillet(rect_at(0, z0 + .085, .064, .082), .012), .040, "shell", axis="y", at=-d, bevel=0))
    ob.data.transform(at(y0))
    for c in cs:
        c.data.transform(at(y0))
    carve(ob, cs, .0009)
    g = dome([(x_ * .965, (z0 + z1) / 2 + (z - (z0 + z1) / 2) * .965) for x_, z in P], d - .006, "graphite", .004, .005, chamfer=.014)
    g.data.transform(at(y0))
    y = y0 + d
    for k in range(6):
        box((.060, .012, .0045), (0, y - .013, z0 + .054 + k * .0125), "graphite", rot=(-35, 0, 0), bevel=.0012)
    kit.disc((0, y - .024, z0 + .085), (0, 1, 0), .034, .004, "polymer")
    for (ww, hh, dd, m) in ((.052, .013, d + .0010, "graphite"), (.040, .0052, d + .0020, "led_blue")):
        o = dome(fillet(rect_at(0, z1 - .046, ww, hh), hh * .45), dd, m, .0010, .0002, base=d - .02)
        o.data.transform(at(y0))
    for s in (-1, 1):
        for z in (z0 + .040, z1 - .052):
            screw(*stick([ob], (s * (w - .022), .5, z), (0, -1, 0)), .0046, "anodized")


def rect_at(x, z, w, h):
    return [(x - w / 2, z - h / 2), (x + w / 2, z - h / 2), (x + w / 2, z + h / 2), (x - w / 2, z + h / 2)]


def collar(F):
    F.on("collar", "spine01")
    n = 96
    a = 2 * math.pi * np.arange(n) / n
    rr = []
    for z, rx, ry in ((1.486, .078, .088), (1.485, .087, .097), (1.488, .0915, .1015), (1.496, .0935, .1035), (1.520, .0885, .0980), (1.545, .0835, .0920), (1.556, .0815, .0898), (1.5605, .0785, .0868), (1.561, .0745, .0825), (1.556, .0715, .0795)):
        rr.append(np.stack([rx * np.cos(a), -.022 + ry * np.sin(a), z + .020 * np.sin(a) - .008 * np.maximum(0, -np.sin(a)) ** 3], 1))
    bm = bmesh.new()
    vs = [[bm.verts.new(q) for q in r] for r in rr]
    for p, q in zip(vs, vs[1:] + vs[:1]):
        for i in range(n):
            bm.faces.new((p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]))
    ob = kit._finish(bm, "graphite", angle=60)
    cs = [kit.prism([(s * .052 - .0011, 1.45), (s * .052 + .0011, 1.45), (s * .046 + .0011, 1.60), (s * .046 - .0011, 1.60)], .14, "graphite", axis="y", at=-.13, bevel=0) for s in (-1, 1)]
    K.carve(ob, cs, .0006)
    for s in (-1, 1):
        for x in (.040, .061):
            screw(*stick([ob], (s * x, -.5, 1.522), (0, 1, 0), .0014), .0030, "anodized")


def yoke(F, x=.080, w=.052):
    F.on("yoke.L", "spine01")
    pts = [(-.135, 1.430), (-.092, 1.494), (-.020, 1.523), (.046, 1.514), (.084, 1.478)]
    F.sheet([[(x + w * u, y, z - .016 * u + .004 * (1 - (2 * u - 1) ** 2)) for u in (0, .5, 1)] for y, z in pts], "graphite", (.1, 0, 1.40), th=.012, liner=None, out=dict(r=.014), rim=.004, relief=[step(.008, .0018, .004)])
    return ["yoke.L"]


def belly(F):
    for k, (z, bone) in enumerate(zip((1.150, 1.106, 1.054), ("spine02", "spine03", "spine04"))):
        F.on(f"belly{k}", bone)
        h = .052
        F.shell("torso", T0, T1, (0, -1, 0), K.arc(-66, 66, 9, 2.4), [(tz(z), .92, 1.0), (tz(z + h * .5), .925, 1.01), (tz(z + h), .92, 1.0)], material="webbing", gap=.006 + .002 * k, th=.004, rim=.0014, liner=None,
                out=dict(r=.018, bot=lambda b: -.010 * (1 - b * b)), relief=[lambda P: -.0012 * np.exp(-((P.d - .006) / .0011) ** 2)])


def pouch2(M, w, h, d):
    n = len(S.parts[S.current]["objs"])
    dome(fillet(rect_at(0, 0, w, h), .014), d, "webbing", .008, .004)
    dome(fillet([(-w / 2 - .002, h * .10), (0, h * .02), (w / 2 + .002, h * .10), (w / 2 + .002, h / 2 + .004), (-w / 2 - .002, h / 2 + .004)], [.012, .05, .012, .014, .014]), d + .005, "graphite", .008, .004)
    dome(fillet(rect_at(0, h * .11, w * .26, h * .15), .004), d + .009, "polymer", .0020, .0006, base=d - .004)
    for o in S.parts[S.current]["objs"][n:]:
        o.data.transform(M)


def cod(F):
    """Three dark overlapping bands instead of one white shield."""
    for k, (t0, t1, w0, w1, g_, dv) in enumerate(((.868, .925, .34, .62, .013, .010), (.912, .968, .58, .86, .017, .004), (.955, 1.004, .84, 1.0, .021, 0))):
        F.on("belt", "root")
        tm = (t0 + t1) / 2
        F.shell("torso", T0, T1, (0, -1, 0), [(-.44, .985), (-.22, 1.03), (0, 1.045), (.22, 1.03), (.44, .985)], [(tz(t0), w0, .72 + .12 * k, {"all": (0, dv, 0)}), (tz(tm), (w0 + w1) / 2, .80 + .10 * k, {"all": (0, dv * .6, 0)}), (tz(t1), w1, .90 + .05 * k)],
                material="graphite", gap=g_, th=.0045, liner=None, rim=.0018, out=dict(r=(.012, .012, .006, .006), bot=lambda b: -.006 * (1 - b * b)), relief=[step(.007, .0014, .0022)])
    b = F.shell("torso", T0, T1, (0, -1, 0), [(-.30, 1.0), (0, 1.04), (.30, 1.0)], [(tz(1.004), 1, 1.0), (tz(1.028), 1, 1.0), (tz(1.052), 1, 1.0)], material="shell", gap=.021, th=.006, liner=None, out=dict(r=.010), relief=[step(.007, .0024, .0026)])
    bolts_on(b, [(1, .28), (1, 1.72)], .0034)


def pad(F):
    """Two shells: a round cap over the joint and a lame that comes out from under it."""
    sh, el = joints(F)[:2]
    F.on("pad.L", "pad.L")
    cols = K.arc(-2, 182, 11, 2.15)
    F.shell("upper.L", el, sh, (0, -1, 0), cols, [(.48, 1.08, 1.07), (.56, 1.13, 1.10), (.68, 1.15, 1.10)], material="shell", gap=.019, th=.0065, rim=.003, lip=.003,
            out=dict(r=(.030, .030, .004, .004), bot=lambda b: -.012 * (1 - b * b)))
    s = F.shell("upper.L", el, sh, (0, -1, 0), cols, [(.62, 1.13, 1.10), (.76, 1.20, 1.14), (.92, 1.20, 1.14), (1.06, 1.05, 1.04), (1.16, .78, .84), (1.225, .42, .56)], material="shell", gap=.026, th=.008, rim=.0034, lip=.003,
                out=dict(r=(.040, .040, .046, .046), bot=lambda b: -.014 * (1 - b * b)),
                relief=[field(lambda P: np.minimum(P.d - .011, P.s - .056 + .010 * P.b ** 2), .0032, .0028)])
    bolts_on(s, [(.45, 1.6), (.45, 8.4), (3.6, 5)], .0044)
    lamp(s, 2.55, 5, .046, .0075)
    stripe(s, .016, .046, t0=.078, t1=.118, lean=.25)
    stripe(s, .016, .046, t0=.126, t1=.133, lean=.25)
    return s


def stripe(pl, s0, s1, t0, t1, lean=0.0, m="blue"):
    """Painted block that keeps its distance from the lower edge; t0, t1 metres from the front edge."""
    s = np.linspace(s0, s1, 24)[:, None]
    t = np.linspace(t0, t1, max(4, int((t1 - t0) / .0014)))[None] + (s - s0) * lean
    s = np.broadcast_to(s, t.shape) + pl.bot(np.clip(2 * t / pl.W - 1, -1, 1))
    return grid_solid(pl.surf(s, t, .0004)[0], pl.surf(s, t, -.0010)[0], m, None)


def arm(F):
    sh, el, wr = joints(F)[:3]
    F.on("uarm.L", "upperarm02.L")
    F.shell("upper.L", el, sh, (0, -1, 0), K.arc(12, 168, 9, 2.1), [(.20, 1.0, 1.0), (.32, 1.04, 1.03), (.47, 1.02, 1.02)], material="graphite", gap=.007, th=.005, out=dict(r=.026), rim=.0024, relief=[step(.009, .0016, .004)], liner=None)
    F.on("elbow.L", "elb.L")
    d = unit(unit(sh - el) + unit(wr - el))
    M = frame_at(el - d * .029, -d, unit(wr - sh))
    o = dome([(.037 * math.cos(a), .047 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 48, endpoint=False)], .014, "graphite", .004, .005, base=-.026, chamfer=.008)
    o.data.transform(M @ Matrix.Rotation(math.radians(90), 4, "X").inverted())
    F.on("fore.L", "lowerarm01.L")
    a = F.shell("fore.L", wr, el, (0, -.3, 1), K.arc(-150, 150, 13, 2.15), [(.09, 1.10, 1.10), (.22, 1.11, 1.12), (.42, 1.10, 1.11), (.64, 1.08, 1.09), (.86, 1.02, 1.03)], material="shell", gap=.009, th=.006, rim=.0028, lip=.003,
                out=dict(r=(.016, .016, .030, .030), top=lambda b: .016 * np.cos(b * math.pi) * .5 - .008, bot=lambda b: -.008 * (1 - b * b)),
                relief=[field(lambda P: np.minimum(np.minimum(P.d - .010, .036 + .016 * P.a - abs(P.t - P.W * .5)), P.s - .040), .0030, .0028)], lines=[[(.95 + .10 * abs(q - 6) / 6, q) for q in np.linspace(-.6, 12.6, 9)]])
    bolts_on(a, [(.45, 5.1), (.45, 6.9), (3.3, 6)], .0034)


def legs(F):
    hp, kn, an = joints(F)[3:]
    F.on("hip.L", "upperleg01.L")
    q = F.shell("thigh.L", kn, hp, (0, -1, 0), K.arc(16, 146, 9, 2.2), [(.60, 1.0, 1.02), (.70, 1.04, 1.05), (.86, 1.05, 1.06), (.97, 1.01, 1.02)], material="shell", gap=.018, th=.007, lip=.003,
                out=dict(r=(.044, .036, .018, .018), bot=lambda b: .010 * b), relief=[step(.011, .0028, .0028)], lines=[["poly", (1.15, -.6), (1.15, 3.0), (1.45, 3.7), (1.45, 8.6)]])
    bolts_on(q, [(2.45, 1.7), (2.45, 5.2), (.62, 3.4)], .0042)
    F.on("thigh.L", "upperleg02.L")
    ho = fillet(rect_at(0, 0, .036, .072), .012)
    t = F.shell("thigh.L", kn, hp, (0, -1, 0), K.arc(-44, 92, 9, 2.2), [(.165, .97, 1.0), (.25, 1.0, 1.04), (.37, 1.0, 1.06), (.48, 1.0, 1.05), (.595, .98, 1.01)], material="shell", gap=.010, th=.007, lip=.003,
                out=dict(r=(.030, .030, .046, .026), bot=lambda b: .012 * (1 - b * b), top=lambda b: -.026 * smooth(-b)), cuts=lambda q_: [hole(q_, 1.75, 3.6, ho, .014)],
                relief=[step(.010, .0028, .0028)], lines=[["poly", (.80, -.6), (.80, 2.6), (1.15, 3.3), (1.15, 8.6)]])
    def hatch():
        dome(fillet(rect_at(0, 0, .0328, .0688), .0105), .006, "shell", .0016, .0004, base=-.004)
        for q_ in (-1, 1):
            screw((0, -.0058, q_ * .023), (0, -1, 0), .0030, "anodized")
    on_plate(t, 1.75, 3.6, hatch, lift=-.0045)
    bolts_on(t, [(.42, 2.0), (.42, 5.6), (3.35, 5.8)], .0040)
    F.on("knee.L", "lowerleg01.L")
    k = F.shell("thigh.L+shin.L", an, kn, (0, -1, 0), K.arc(-74, 74, 9, 2.3), [(.885, .84, .98), (.940, .97, 1.08, {"all": (0, .006, 0)}), (1.0, .99, 1.11, {"all": (0, .008, 0)}), (1.055, .95, 1.08, {"all": (0, .006, 0)}), (1.112, .78, .97)], material="shell", gap=.016, th=.008,
                clear=False, lip=.003, rim=.0035, out=dict(r=(.034, .034, .028, .028), bot=lambda b: -.012 * (1 - b * b), top=lambda b: .006 * (1 - b * b)),
                relief=[field(lambda P: np.minimum(P.d - .010, P.W * .36 + .10 * (P.s - P.H * .5) - abs(P.t - P.W * .5)), .0034, .0028)],
                cuts=lambda q: [hole(q, 1.52 + .40 * n_, 4, fillet(rect_at(0, 0, .040 + .004 * n_, .0052), .0025), .0026) for n_ in range(3)])
    bolts_on(k, [(2, .95), (2, 7.05)], .0042)
    F.on("shin.L", "lowerleg01.L")
    s = F.shell("shin.L", an, kn, (0, -1, 0), K.arc(-140, 140, 13, 2.15), [(.215, .97, 1.0), (.34, .95, 1.0), (.50, .95, 1.0), (.68, .97, 1.01), (.865, .90, .97)], material="shell", gap=.006, th=.0060, lip=.003,
                out=dict(r=(.030, .030, .040, .040), bot=lambda b: .030 * np.clip(abs(b) - .1, 0, 1) ** 1.6 + .006, top=lambda b: .006 - .060 * np.clip(abs(b) - .15, 0, 1) ** 1.4),
                relief=[crease(lambda a: .5, .0070, .024, .003), field(lambda P: np.minimum(P.d - .010, P.s - .050 - .25 * abs(P.t - P.W * .5)), .0036, .0028)],
                lines=[[(.95 + .55 * abs(x - 6) / 6, x) for x in np.linspace(-.6, 12.6, 14)]], cuts=lambda q_: slots(q_, 2.35, 7.9, 3, .006, .044, .013))
    bolts_on(s, [(.42, 5.0), (.42, 7.0), (3.35, 4.2), (3.35, 7.8)], .0040)


def regular2(F):
    F.__class__ = CFig
    LIB["visor"] = dict(col="#06080B", rough=.16, coat=.3, dust=.10, rv=.05)
    left = boot(F, shell="darkshell", smooth=True) + hand_plates(F, "darkshell", smooth=True)
    DS.carrier.__globals__["Fig"] = CFig
    DS.carrier(F)
    chest(F)
    pack(F)
    left += yoke(F)
    belly(F)
    F.on("belt", "root")
    F.shell("torso", T0, T1, (0, -1, 0), K.arc(-180, 180, 25, 2.3), [(tz(1.002), 1.0, 1.0), (tz(1.014), 1.015, 1.015), (tz(1.042), 1.01, 1.01), (tz(1.054), .995, .995)], material="webbing", gap=.010, th=.006, liner=None, out=dict(r=0), rim=.0022)
    for a, w, h, d in ((52, .070, .092, .036), (-62, .070, .092, .036), (128, .080, .10, .045), (-128, .080, .10, .045)):
        t = math.radians(a)
        pouch2(facing(arr([.168 * math.sin(t), -.020 - (.140 if abs(a) < 90 else .118) * math.cos(t), 1.018 - h * .22]), (math.sin(t) / .168, -math.cos(t) / .14, 0)), w, h, d)
    cod(F)
    pad(F)
    arm(F)
    legs(F)
    left += ["pad.L", "uarm.L", "elbow.L", "fore.L", "hip.L", "thigh.L", "knee.L", "shin.L"] + straps(F, leg=(.45,))
    F.on("helmet", "head")
    K.helmet_regular()
    collar(F)
    F.mirrored(left)
    return dict(gun="gaff", lean=4, twist=8, head=(10, 5, 0), aim=(.74, -.30, -.62), butt=(.005, -.10, -.045), feet=((.17, -.07, 12), (-.17, .10, -20)))
