"""The five designs. Each function builds armour on the resting body and returns how the figure stands."""
import kit
import helmets as HM
import pose
from armour import *  # noqa: F401,F403
from armour import cut  # noqa: F401
from wearer import band, boot, hand_plates, unit

T0, T1 = (0, .015, .93), (0, .015, 1.50)      # torso axis; t = (z - .93) / .57
LIMB = [(-.75, 1), (-.30, 1.0), (.45, 1.0), (1, .45), (1, -.45), (.45, -1), (-.30, -1.0), (-.75, -1)]
RING = [(0, -1), (.55, -1), (.95, -.55), (1, 0), (.95, .55), (.55, 1), (0, 1.02), (-.55, 1), (-.95, .55), (-1, 0), (-.95, -.55), (-.55, -1), (0, -1)]
BAND = [(-.93, .56), (-.56, .96), (-.20, 1.03), (.20, 1.03), (.56, .96), (.93, .56)]
tz = lambda z: (z - .93) / .57  # noqa: E731
C = (0, 0, 1.3)


def joints(F):
    J = F.h.J
    return [J[k + ".L"] for k in ("upperarm01", "lowerarm01", "wrist", "upperleg01", "lowerleg01", "foot")]


def at_z(rows, z):
    return [[(x, y, z_) for x, y in r] for z_, r in rows]


# ------------------------------------------------------------------------------------------------ shared pieces
def carrier(F, m="webbing", front=True):
    """Dark vest under the plates."""
    F.on("carrier", "spine01")
    if front:
        F.sheet(at_z([(1.175, [(0, -.153), (.060, -.153), (.110, -.136), (.150, -.080)]), (1.25, [(0, -.160), (.065, -.160), (.128, -.146), (.168, -.080)]),
                      (1.34, [(0, -.166), (.070, -.168), (.140, -.156), (.172, -.100)]), (1.41, [(0, -.150), (.065, -.152), (.120, -.142), (.142, -.118)]),
                      (1.45, [(0, -.128), (.058, -.128), (.092, -.120), (.120, -.106)])], 0), m, C, th=.006, bevel=.002, liner=None, whole=True)
    F.sheet(at_z([(1.175, [(0, .082), (.060, .084), (.110, .074), (.150, .020)]), (1.25, [(0, .096), (.065, .098), (.128, .088), (.170, .030)]),
                  (1.34, [(0, .102), (.070, .104), (.140, .100), (.172, .050)]), (1.42, [(0, .100), (.070, .104), (.125, .100), (.150, .070)]),
                  (1.48, [(0, .078), (.060, .080), (.105, .078), (.130, .060)])], 0), m, C, th=.006, bevel=.002, liner=None, whole=True)
    # side straps
    for s in (-1, 1):
        for z in (1.215, 1.265):
            ribbon([(s * .148, -.092, z), (s * .172, -.055, z), (s * .180, -.020, z), (s * .172, .022, z), (s * .152, .052, z)], .026, .004, "webbing", lambda p: (p.x, p.y + .02, 0))
            box((.008, .030, .020), (s * .182, -.020, z), "polymer", bevel=.002)


def belly(F, m="graphite", n=3, zs=(1.158, 1.108, 1.054), h=.056, over=1.0):
    for k, (z, bone) in enumerate(zip(zs[:n], ("spine02", "spine03", "spine04"))):
        F.on(f"belly{k}", bone)
        F.shell("torso", T0, T1, (0, -1, 0), BAND, [(tz(z), .90, 1.0), (tz(z + h * .5), .92, 1.03), (tz(z + h), .90, .98)], material=m, gap=.006 + .002 * k, th=.005 * over, bevel=.002)


def belt(F, pouches=(), m="webbing", plate=True, cod="shell"):
    """Belt with a buckle; pouches: (angle from the front towards the wearer's left, w, h, d)."""
    F.on("belt", "root")
    F.shell("torso", T0, T1, (0, -1, 0), RING, [(tz(1.004), 1.0, 1.0), (tz(1.012), 1.02, 1.02), (tz(1.044), 1.0, 1.0), (tz(1.052), .99, .99)], material=m, gap=.010, th=.006, bevel=.0015, liner=None)
    for a, w, h, d in pouches:
        t = math.radians(a)
        o = arr([.168 * math.sin(t), -.020 - (.140 if abs(a) < 90 else .118) * math.cos(t), 1.018 - h * .22])
        pouch(facing(o, (math.sin(t) / .168, -math.cos(t) / .14, 0)), w, h, d)
    if cod:
        p = F.shell("torso", T0, T1, (0, -1, 0), [(-.42, .98), (-.18, 1.06), (.18, 1.06), (.42, .98)], [(tz(.885), .30, .72, {"all": (0, .012, 0)}), (tz(.935), .62, .95), (tz(1.0), .95, 1.02), (tz(1.052), 1, 1.03)],
                    material=cod, gap=.014, th=.007, bevel=.0025)
        bolts_on(p, [(2.5, .5), (2.5, 2.5)], .004)


def collar(F, m="graphite", z0=1.485, z1=1.560, r0=(.090, .100), r1=(.080, .088), cy=-.022, slope=.022, n=12):
    """Stiff ring the helmet sits in."""
    F.on("collar", "spine01")
    rr = []
    for z, rx, ry in ((z0, *r0), (z0 + .012, r0[0] * 1.04, r0[1] * 1.04), (z1, *r1), (z1, r1[0] - .010, r1[1] - .010), (z0, r0[0] - .012, r0[1] - .012)):
        rr.append([(rx * math.cos(2 * math.pi * (i + .5) / n), cy + ry * math.sin(2 * math.pi * (i + .5) / n), z + slope * math.sin(2 * math.pi * (i + .5) / n)) for i in range(n)])
    bm = bmesh.new()
    vs = [[bm.verts.new(q) for q in r] for r in rr]
    for a, b in zip(vs, vs[1:] + vs[:1]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    finish(kit._finish(bm, m), .003, 2, 12)


def yoke(F, m="graphite", x=.082, w=.050):
    F.on("yoke.L", "spine01")
    rr = []
    for y, z in ((-.135, 1.430), (-.092, 1.494), (-.020, 1.523), (.046, 1.514), (.084, 1.478)):
        rr.append([(x, y, z), (x + w, y, z - .016), (x + w, y, z - .030), (x, y, z - .014)])
    hull(rr, m, bevel=.003)
    return ["yoke.L"]


def pad(F, rows=None, m="shell", gap=.020, th=.008, seams=(("i", 1.5),), light=True, cols=None):
    sh, el = joints(F)[:2]
    F.on("pad.L", "pad.L")
    s = F.shell("upper.L", el, sh, (0, -1, 0), cols or [(-.05, 1.0), (.50, 1.0), (1, .5), (1, -.5), (.50, -1), (-.05, -1.0)],
                rows or [(.52, 1.06, 1.06), (.62, 1.16, 1.12), (.90, 1.20, 1.14), (1.10, .98, 1.02), (1.20, .55, .74)], material=m, gap=gap, th=th, bevel=.0035, seams=seams)
    return s, ["pad.L"]


def upper_arm(F, m="graphite", rows=None):
    sh, el = joints(F)[:2]
    F.on("uarm.L", "upperarm02.L")
    F.shell("upper.L", el, sh, (0, -1, 0), [(.0, 1.0), (.55, 1.0), (1, .5), (1, -.5), (.55, -1), (.0, -1.0)], rows or [(.20, 1.0, 1.0), (.30, 1.04, 1.04), (.60, 1.04, 1.04)], material=m, gap=.007, th=.005, bevel=.002)
    return ["uarm.L"]


def frame_at(o, z, y):
    z = unit(z)
    y = unit(np.asarray(y) - z * (np.asarray(y) @ z))
    M = Matrix(np.stack([np.cross(y, z), y, z], 1).tolist()).to_4x4()
    M.translation = Vector(np.asarray(o).tolist())
    return M


def elbow(F, m="graphite", k=1.0):
    sh, el, wr = joints(F)[:3]
    F.on("elbow.L", "lowerarm01.L")
    d = unit(unit(sh - el) + unit(wr - el))
    M = frame_at(el - d * .036, -d, unit(wr - sh))
    hull([[(x * s * k, y * s * k, z) for x, y in ((-.026, -.040), (.026, -.040), (.034, -.022), (.034, .022), (.026, .040), (-.026, .040), (-.034, .022), (-.034, -.022))]
          for z, s in ((-.006, 1.05), (.006, 1.05), (.016, .74), (.020, .45))], m, bevel=.0025).data.transform(M)
    return ["elbow.L"]


def forearm(F, m="shell", rows=None, gap=.009, th=.006, seams=(("i", 1.3),), bolts=True, name="fore.L"):
    sh, el, wr = joints(F)[:3]
    F.on(name, "lowerarm01.L")
    a = F.shell("fore.L", wr, el, (0, -.3, 1), [(-.62, -.85), (-1, -.4), (-1, .45), (-.45, 1), (.45, 1), (1, .45), (1, -.4), (.62, -.85)],
                rows or [(.10, 1.10, 1.10), (.20, 1.12, 1.12), (.62, 1.06, 1.08), (.84, 1.0, 1.02)], material=m, gap=gap, th=th, bevel=.0026, seams=seams)
    if bolts:
        bolts_on(a, [(1.7, 3.2), (1.7, 3.8), (2.6, 3.2), (2.6, 3.8)], .0036)
    return a, [name]


def thigh(F, m="shell", rows=None, gap=.010, cols=None, seams=(("i", 1.0, .0024),), cuts=()):
    hp, kn = joints(F)[3:5]
    F.on("thigh.L", "upperleg02.L")
    t = F.shell("thigh.L", kn, hp, (0, -1, 0), cols or [(-.62, .72), (-.30, 1.02), (.35, 1.02), (.88, .62), (1.0, .0)],
                rows or [(.17, .98, 1.0), (.25, 1.0, 1.04), (.48, 1.0, 1.04), (.60, .98, 1.0, {0: (0, 0, -.03)})], material=m, gap=gap, th=.007, bevel=.003, seams=seams, cuts=cuts)
    return t, ["thigh.L"]


def straps(F, arm=(.45,), leg=(.45, 1.62), fore=()):
    """Webbing round the limbs that holds the plates."""
    sh, el, wr, hp, kn, an = joints(F)
    out = []
    for i, t in enumerate(arm):
        out += band(F, f"sarm{i}.L", "upper.L", sh, el, t, .024, "upperarm02.L", buckle=11)
    for i, t in enumerate(leg):
        if t < 1:
            out += band(F, f"sleg{i}.L", "thigh.L", hp, kn, t, .034, "upperleg02.L", buckle=9)
        else:
            out += band(F, f"sleg{i}.L", "shin.L", kn, an, t - 1, .028, "lowerleg01.L", buckle=9)
    return out


def hip(F, m="shell", rows=None, gap=.018):
    hp, kn = joints(F)[3:5]
    F.on("hip.L", "upperleg01.L")
    q = F.shell("thigh.L", kn, hp, (0, -1, 0), [(.25, 1.0), (.75, .85), (1, .35), (1, -.35), (.75, -.85)], rows or [(.62, 1.0, 1.02), (.70, 1.03, 1.05), (.88, 1.05, 1.06), (.96, 1.02, 1.02)],
                material=m, gap=gap, th=.007, bevel=.003, seams=[("i", 1.35)])
    bolts_on(q, [(2.6, 1.5), (2.6, 2.6), (.6, 2.0)], .0044)
    return q, ["hip.L"]


def knee(F, m="shell", k=1.0, gap=.016):
    kn, an = joints(F)[4:]
    F.on("knee.L", "lowerleg01.L")
    p = F.shell("thigh.L+shin.L", an, kn, (0, -1, 0), [(-.86, .30), (-.76, .66), (-.40, 1.0), (.40, 1.0), (.76, .66), (.86, .30)],
                [(.895, .84 * k, 1.0), (.955, .98 * k, 1.10, {"all": (0, .008, 0)}), (1.045, .98 * k, 1.10, {"all": (0, .008, 0)}), (1.105, .74 * k, .96)], material=m, gap=gap, th=.008, bevel=.003, clear=False)
    bolts_on(p, [(1.5, 1.5), (1.5, 3.5)], .0046)
    return ["knee.L"]


def shin(F, m="shell", rows=None, gap=.010, cols=None, seams=(("i", 1.0, .0024),), bolts=True, cuts=()):
    kn, an = joints(F)[4:]
    F.on("shin.L", "lowerleg01.L")
    s = F.shell("shin.L", an, kn, (0, -1, 0), cols or [(-.55, -.9), (-1, -.35), (-1, .40), (-.40, 1.06), (.40, 1.06), (1, .40), (1, -.35), (.55, -.9)],
                rows or [(.24, 1.02, 1.02, {0: (0, 0, .03), 7: (0, 0, .03)}), (.34, 1.04, 1.06), (.66, 1.0, 1.05), (.86, 1.0, 1.06, {0: (0, 0, -.05), 7: (0, 0, -.05)})],
                material=m, gap=gap, th=.007, bevel=.003, seams=seams, cuts=cuts)
    if bolts:
        bolts_on(s, [(1.4, 2.6), (1.4, 4.4), (2.7, 2.6), (2.7, 4.4), (.55, 3.5)], .0042)
    return s, ["shin.L"]


def back_box(F, w=.125, z0=1.215, z1=1.440, y0=.100, d=.075, m="shell", name="pack", vent=True, hoses=True):
    """Hard pack on the back: chamfered case split by two gaps, louvres, a blue light."""
    F.on(name, "spine01")
    P = [(-w + .02, z0), (w - .02, z0), (w, z0 + .035), (w, z1 - .045), (w - .03, z1), (-w + .03, z1), (-w, z1 - .045), (-w, z0 + .035)]
    y = y0 + d
    ob = kit.prism(P, d, m, axis="y", at=y0 + d / 2, bevel=0)
    cs = [bit((.004, .3, .5), (s * w * .38, y, (z0 + z1) / 2)) for s in (-1, 1)]
    if vent:
        cs.append(bit((w * .54, .030, .080), (0, y, z0 + .085)))
    finish(cut(ob, *cs, bevel=0), .004, 2, 12)
    import guns_c
    kit.prism(guns_c.inset(P, .006), d - .008, "graphite", axis="y", at=y0 + d / 2 - .002, bevel=0)
    if vent:
        for k in range(6):
            box((w * .50, .010, .005), (0, y - .009, z0 + .053 + k * .0125), "graphite", rot=(-35, 0, 0), bevel=.0008)
    box((.052, .008, .012), (0, y + .001, z1 - .045), "graphite", bevel=.002)
    box((.042, .010, .005), (0, y + .001, z1 - .045), "led_blue", bevel=.001)
    for s in (-1, 1):
        screws([(s * (w - .019), y + .0005, z0 + .043), (s * (w - .019), y + .0005, z1 - .055)], (0, 1, 0), .005)
        if hoses:
            cable([(s * w * .62, y - .03, z1 - .012), (s * w * .72, y - .035, z1 + .040), (s * .078, y0 - .01, z1 + .085), (s * .066, y0 - .055, z1 + .105)], .0065, "cablejacket")


# ------------------------------------------------------------------------------------------------ 1
def regular(F):
    """1: line infantry. Even cover, split chest, wide visor."""
    left = boot(F, shell="darkshell") + hand_plates(F, "darkshell")
    carrier(F)
    F.on("chest", "spine01")
    pec = [(1.258, [(.026, -.176), (.078, -.176), (.136, -.153), (.172, -.092)]), (1.330, [(.026, -.190), (.084, -.192), (.148, -.166), (.180, -.104)]),
           (1.400, [(.026, -.178), (.080, -.180), (.136, -.160), (.158, -.126)]), (1.448, [(.040, -.150), (.072, -.150), (.104, -.138), (.128, -.120)])]
    for s in (1, -1):
        p = F.sheet([[(s * x, y, z) for x, y in r] for z, r in pec], "shell", C, th=.009, seams=[("i", 1.0, .0024, 1.0, 3.02)],
                    cuts=lambda q: slots(q, .42, 1.42, 4, .006, .028, .012, lean=.25 * s))
        bolts_on(p, [(.35, .5), (.45, 2.35), (2.45, .6), (2.3, 2.4), (1.35, 1.25)], .0044)
        if s > 0:
            lamp(p, 2.35, 1.0, .040, .007)
        else:
            label(p, 1.5, .62, "WRK 07", .012)
    rib = [(1.190, [(.026, -.164), (.070, -.164), (.116, -.147), (.150, -.092)]), (1.247, [(.026, -.172), (.078, -.172), (.134, -.149), (.170, -.090)])]
    for s in (1, -1):
        p = F.sheet([[(s * x, y, z) for x, y in r] for z, r in rib], "shell", C, th=.008)
        bolts_on(p, [(.5, .5), (.5, 2.4)], .0040)
    st = F.sheet(at_z([(1.185, [(-.018, -.168), (.018, -.168)]), (1.255, [(-.018, -.182), (.018, -.182)]), (1.330, [(-.018, -.194), (.018, -.194)]), (1.400, [(-.018, -.183), (.018, -.183)]), (1.440, [(-.028, -.156), (.028, -.156)])], 0),
                 "graphite", C, th=.012, bevel=.0025)
    louvre(st, 1.5, .5, .024, .050, 5)
    b = F.sheet(at_z([(1.195, [(0, .094), (.062, .096), (.116, .086), (.156, .030)]), (1.270, [(0, .110), (.068, .112), (.134, .102), (.178, .036)]), (1.360, [(0, .116), (.072, .118), (.146, .112), (.180, .056)]),
                      (1.435, [(0, .112), (.072, .116), (.128, .110), (.152, .078)]), (1.485, [(0, .090), (.060, .092), (.105, .088), (.128, .070)])], 0), "shell", C, th=.009, whole=True, seams=[("i", 1.5, .0026)])
    bolts_on(b, [(1.2, .6), (1.2, 5.4), (3.2, 1.4), (3.2, 4.6)], .0046)
    back_box(F, y0=.106, hoses=False)
    left += yoke(F)
    belly(F)
    belt(F, [(52, .070, .092, .036), (-62, .070, .092, .036), (128, .080, .10, .045), (-128, .080, .10, .045)])
    left += hip(F)[1]
    s, n = pad(F)
    left += n
    bolts_on(s, [(2.2, 1.3), (2.2, 3.7), (.55, 2.5), (3.0, 2.5)], .0046)
    lamp(s, 2.35, 2.5, .050, .008)
    paint_on(s, 1.62, 1.88, .02, 4.98)
    left += upper_arm(F) + elbow(F) + forearm(F)[1]
    ha = Hatch(1.55, 1.5, .044, .078, slits=0)
    t, n = thigh(F, cuts=lambda q: [ha.cutter(q)])
    ha.fill(t)
    left += n
    bolts_on(t, [(.45, 1.5), (.45, 2.6), (2.3, 2.7)], .0042)
    q, n = shin(F, cuts=lambda q: slots(q, 1.82, 3.5, 3, .007, .052, .015))
    left += knee(F) + n
    left += straps(F)
    F.on("helmet", "head")
    HM.regular()
    collar(F)
    F.mirrored(left)
    return dict(gun="gaff", lean=4, twist=8, head=(10, 5, 0), aim=(.74, -.30, -.62), butt=(.005, -.10, -.045), feet=((.17, -.07, 12), (-.17, .10, -20)))


# ------------------------------------------------------------------------------------------------ 2
def runner(F):
    """2: light and fast. Mostly soft suit, a high chest plate, one shoulder, a full glass face."""
    left = boot(F, shell="graphite") + hand_plates(F, "darkshell", back="darkshell")
    F.on("chest", "spine01")
    p = F.sheet(at_z([(1.268, [(0, -.166), (.050, -.164), (.098, -.146)]), (1.300, [(0, -.178), (.066, -.176), (.128, -.156)]), (1.372, [(0, -.178), (.070, -.176), (.134, -.156)]),
                      (1.425, [(0, -.150), (.058, -.148), (.104, -.136)])], 0), "shell", C, th=.008, whole=True, seams=[("j", 2.0, .0024)], cuts=lambda q: slots(q, 1.45, .95, 5, .006, .030, .0115, lean=-.35))
    bolts_on(p, [(1.2, .3), (1.2, 3.7), (2.6, .5), (2.6, 3.5)], .0042)
    lamp(p, 1.75, 3.1, .034, .007)
    paint_on(p, .92, 1.16, 2.25, 3.9)
    label(p, 2.35, 1.05, "RN 2", .013)
    b = F.sheet(at_z([(1.250, [(0, .098), (.040, .098), (.070, .092)]), (1.330, [(0, .110), (.060, .110), (.120, .102)]), (1.420, [(0, .108), (.066, .108), (.124, .100)]), (1.480, [(0, .086), (.056, .086), (.092, .080)])], 0), "darkshell", C, th=.008, whole=True)
    del b
    # harness
    for s in (-1, 1):
        ribbon([(s * .085, -.136, 1.425), (s * .092, -.092, 1.487), (s * .096, -.020, 1.512), (s * .094, .050, 1.505), (s * .080, .092, 1.465)], .034, .005, "webbing", lambda q: (q.x * .3, q.y, q.z - 1.38))
        ribbon([(s * .118, -.152, 1.315), (s * .162, -.105, 1.300), (s * .181, -.030, 1.292), (s * .170, .040, 1.300), (s * .110, .100, 1.330)], .030, .004, "webbing", lambda q: (q.x, q.y + .02, 0))
    # slim battery spine on the back
    F.on("pack", "spine01")
    ob = kit.prism([(-.052, 1.215), (.052, 1.215), (.064, 1.240), (.064, 1.420), (.044, 1.455), (-.044, 1.455), (-.064, 1.420), (-.064, 1.240)], .046, "shell", axis="y", at=.132, bevel=0)
    finish(cut(ob, bit((.3, .3, .0035), (0, .13, 1.29)), bit((.3, .3, .0035), (0, .13, 1.37)), bevel=0), .004, 2, 12)
    kit.prism([(-.050, 1.222), (.050, 1.222), (.058, 1.242), (.058, 1.418), (.040, 1.448), (-.040, 1.448), (-.058, 1.418), (-.058, 1.242)], .040, "graphite", axis="y", at=.130, bevel=0)
    for z in (1.255, 1.33):
        box((.050, .006, .024), (0, .1555, z), "polymer", bevel=.002)
    box((.036, .008, .006), (0, .1555, 1.41), "led_blue", bevel=.001)
    belt(F, [(38, .052, .085, .030), (62, .052, .085, .030), (-120, .090, .075, .050), (120, .070, .11, .040)], cod=None)
    # drop holster plate on the right thigh, armour only on the left shoulder and arm
    s, n = pad(F, rows=[(.62, 1.02, 1.04), (.70, 1.10, 1.08), (.92, 1.12, 1.08), (1.08, .94, .98), (1.16, .58, .74)], gap=.014, seams=())
    lamp(s, 2.2, 2.5, .040, .007)
    bolts_on(s, [(1.4, 1.3), (1.4, 3.7)], .0042)
    a, n2 = forearm(F, rows=[(.26, 1.08, 1.08), (.34, 1.10, 1.10), (.62, 1.05, 1.06), (.74, 1.0, 1.02)], gap=.007, seams=())
    left += forearm(F, "graphite", rows=[(.09, 1.06, 1.06), (.12, 1.09, 1.09), (.18, 1.09, 1.09), (.22, 1.04, 1.04)], gap=.007, seams=(), bolts=False, name="wcuff.L")[1]
    del n, n2
    on_plate(a, 1.6, 3.5, lambda: (prism(rect(.040, .058, .2), .008, "graphite", axis="y", bevel=.0015), prism(rect(.032, .048, .2), .0098, "visor", axis="y", bevel=.0006)))
    left += knee(F, k=.94, gap=.012)
    left += shin(F, cols=[(-1, .1), (-.92, .55), (-.36, 1.06), (.36, 1.06), (.92, .55), (1, .1)], rows=[(.26, 1.0, 1.02), (.34, 1.0, 1.05), (.66, 1.0, 1.04), (.86, .9, 1.03)], gap=.008, bolts=False, cuts=lambda q: slots(q, 1.9, 2.5, 1, .010, .110, .015))[1]
    left += thigh(F, "darkshell", rows=[(.30, .9, 1.0), (.36, 1.0, 1.03), (.52, 1.0, 1.03), (.60, .9, 1.0)], cols=[(.0, 1.0), (.45, .98), (.90, .60), (1.0, .0)], seams=(), gap=.008)[1]
    left += straps(F, arm=(.42,), leg=(.42, 1.62))
    F.on("helmet", "head")
    HM.runner()
    collar(F, "webbing", z1=1.555)
    F.mirrored([n for n in left])
    return dict(gun="sprat", right=dict(y=.030), lean=5, twist=6, head=(-16, 3, 0), aim=(.10, -.42, .90), up=(0, 1, .5), butt=(-.05, -.24, -.20), feet=((.13, -.17, 6), (-.15, .13, -30)),
                free=dict(at=(.13, -.03, -.545), f=(.06, -.22, -1), n=(-1, -.1, 0)),
                suit=dict(col="#3C4449", panel="#1D2022", legs=.045, arms=.055, torso=.04, baggy=(.010, .014, .010), straps_arm=(.42,), straps_leg=(.42, 1.62)))


# ------------------------------------------------------------------------------------------------ 3
def breacher(F):
    """3: heavy. Thick tiled plates, great shoulders, a high gorget and a slit."""
    left = boot(F, shell="darkshell", k=1.13) + hand_plates(F, "darkshell", back="tile")
    carrier(F, "graphite")
    F.on("chest", "spine01")
    rows = [(1.170, [(0, -.186), (.070, -.186), (.128, -.166), (.166, -.104)]), (1.250, [(0, -.208), (.082, -.208), (.152, -.180), (.188, -.110)]), (1.345, [(0, -.220), (.090, -.220), (.164, -.190), (.194, -.124)]),
            (1.415, [(0, -.206), (.088, -.206), (.150, -.182), (.170, -.142)]), (1.462, [(0, -.170), (.078, -.170), (.118, -.158), (.138, -.134)])]
    p = F.sheet(at_z(rows, 0), "tile", C, th=.020, bevel=.005, whole=True, seams=[("j", 3, .005), ("i", 2.05, .005), ("j", 1.55, .004, -.02, 2.05), ("j", 4.45, .004, -.02, 2.05)])
    bolts_on(p, [(i, j) for i in (.45, 1.65) for j in (.55, 2.0, 4.0, 5.45)] + [(2.65, j) for j in (.6, 2.5, 3.5, 5.4)], .0054)
    lamp(p, 3.45, 4.2, .050, .009)
    b = F.sheet(at_z([(1.170, [(0, .108), (.070, .108), (.128, .096), (.166, .036)]), (1.260, [(0, .126), (.080, .126), (.150, .116), (.190, .046)]), (1.365, [(0, .134), (.086, .134), (.162, .126), (.194, .062)]),
                      (1.445, [(0, .130), (.084, .130), (.142, .124), (.166, .088)]), (1.495, [(0, .104), (.070, .104), (.112, .098), (.132, .080)])], 0), "tile", C, th=.018, bevel=.005, whole=True, seams=[("i", 2.0, .005), ("j", 1.5, .005), ("j", 4.5, .005)])
    bolts_on(b, [(i, j) for i in (.5, 1.5, 2.6) for j in (.45, 1.15, 4.85, 5.55)], .0052)
    back_box(F, w=.145, z0=1.200, z1=1.455, y0=.122, d=.100, hoses=False)
    # gorget: a second wall in front of the throat and jaw
    F.on("gorget", "spine01")
    n = 9
    rr = []
    for z, rx, ry, dz in ((1.436, .206, .196, 0), (1.500, .188, .186, 0), (1.556, .152, .170, .002), (1.606, .136, .158, .008)):
        rr.append([(rx * math.sin(t) * (1.0 if abs(t) < 1 else .97), -.012 - ry * math.cos(t) * (1 if abs(t) < 1.6 else .72), z + dz * math.cos(t) - .012 * max(0, abs(t) - 1.0)) for t in (-2.2, -1.65, -1.08, -.62, -.2, .2, .62, 1.08, 1.65, 2.2)])
    hg = Hatch(1.0, 4.5, .048, .026, "graphite", bolts=False, slits=2)
    g = F.sheet(rr, "darkshell", (0, 0, 1.50), th=.014, bevel=.0045, seams=[("j", 2.5, .004), ("j", 6.5, .004)], cuts=lambda q: [hg.cutter(q)])
    hg.fill(g)
    bolts_on(g, [(1.5, 1.4), (1.5, 7.6), (1.5, 3.1), (1.5, 5.9)], .0050)
    left += yoke(F, "shell", x=.090, w=.060)
    belly(F, "darkshell", h=.060, over=1.6)
    for k_, (z, bone) in enumerate(((1.146, "spine02"), (1.092, "spine03"), (1.040, "spine04"))):       # the small of the back is covered as well
        F.on(f"bellyb{k_}", bone)
        F.sheet(at_z([(z - .004, [(0, .098), (.060, .100), (.112, .086), (.146, .040)]), (z + .026, [(0, .106), (.064, .108), (.118, .092), (.152, .042)]), (z + .054, [(0, .096), (.060, .098), (.112, .084), (.146, .038)])], 0), "darkshell", (0, 0, z), th=.010, bevel=.003, whole=True)
    belt(F, [(150, .085, .10, .045), (-150, .085, .10, .045)], cod=None)
    # tassets hanging from the belt, front and back
    F.on("skirt", "root")
    for s in (-1, 1):
        q = F.sheet([[(s * x, y, z) for x, y in r] for z, r in ((.835, [(.022, -.176), (.075, -.186), (.128, -.168)]), (.905, [(.014, -.176), (.080, -.186), (.146, -.160)]), (.990, [(.010, -.164), (.080, -.170), (.150, -.138)]), (1.030, [(.010, -.158), (.080, -.160), (.146, -.128)]))],
                    "tile", (0, 0, .95), th=.012, bevel=.004, seams=[("i", 1.0, .004)])
        bolts_on(q, [(1.6, .3), (1.6, 1.7), (.4, .4), (.4, 1.6)], .0046)
        q = F.sheet([[(s * x, y, z) for x, y in r] for z, r in ((.850, [(.018, .128), (.075, .134), (.128, .118)]), (.930, [(.012, .128), (.080, .132), (.146, .108)]), (1.030, [(.010, .104), (.080, .104), (.146, .076)]))], "tile", (0, 0, .95), th=.012, bevel=.004)
        bolts_on(q, [(1.4, .3), (1.4, 1.7)], .0046)
    left += hip(F, "tile", rows=[(.50, 1.04, 1.06), (.60, 1.08, 1.09), (.86, 1.08, 1.08), (.97, 1.04, 1.04)], gap=.026)[1]
    s, n = pad(F, rows=[(.34, 1.10, 1.10), (.48, 1.26, 1.24), (.86, 1.34, 1.28), (1.12, 1.16, 1.14), (1.28, .66, .80)], m="tile", gap=.026, th=.014, seams=(("i", 1.45, .004), ("j", 2.5, .004, 1.45, 4)))
    left += n
    bolts_on(s, [(i, j) for i in (.6, 1.8, 2.7) for j in (1.3, 2.2, 2.8, 3.7)], .0050)
    lamp(s, .72, 2.5, .055, .009)
    paint_on(s, 1.95, 2.35, .02, 4.98, m="darkshell")
    left += elbow(F, "shell", 1.2)
    a, n = forearm(F, "tile", rows=[(.06, 1.22, 1.22), (.16, 1.28, 1.28), (.60, 1.18, 1.20), (.90, 1.10, 1.12)], gap=.014, th=.009, seams=(("i", 1.0, .004),))
    left += n
    t, n = thigh(F, "tile", rows=[(.14, 1.04, 1.06), (.22, 1.08, 1.12), (.46, 1.08, 1.12), (.56, 1.04, 1.06)], gap=.014)
    left += n
    bolts_on(t, [(1.4, 1.2), (1.4, 1.8), (.45, 2.6), (1.5, 3.4)], .0046)
    left += knee(F, k=1.12, gap=.022)
    left += shin(F, "tile", rows=[(.20, 1.14, 1.12, {0: (0, 0, .03), 7: (0, 0, .03)}), (.30, 1.18, 1.18), (.66, 1.10, 1.15), (.88, 1.08, 1.12, {0: (0, 0, -.05), 7: (0, 0, -.05)})], gap=.014, seams=(("i", 1.0, .004), ("i", 1.6, .004), ("j", 3.5, .004, 1.6, 3)))[1]
    left += straps(F, leg=(.42, .60, 1.60))
    F.on("helmet", "head")
    HM.breacher()
    collar(F, "graphite", z1=1.545)
    F.mirrored(left)
    return dict(gun="bollard", lean=4, twist=-12, head=(16, 5, 0), aim=(.76, -.62, .14), up=(-.15, -.25, 1), butt=(-.17, .02, -.32), feet=((.20, -.08, 16), (-.20, .10, -24)))


# ------------------------------------------------------------------------------------------------ 4
def rigger(F):
    """4: a working frame. The robots' own joints and struts carry the load outside a dark suit."""
    sh, el, wr, hp, kn, an = joints(F)
    left = boot(F, shell="graphite") + hand_plates(F, "darkshell")
    carrier(F)
    F.on("chest", "spine01")
    p = F.sheet(at_z([(1.215, [(0, -.172), (.062, -.172), (.112, -.154)]), (1.255, [(0, -.182), (.074, -.182), (.134, -.160)]), (1.350, [(0, -.186), (.078, -.186), (.140, -.164)]), (1.410, [(0, -.168), (.066, -.168), (.116, -.152)])], 0),
                "shell", C, th=.010, whole=True, cuts=lambda q: [hole(q, 1.5, 2.0, rect(.070, .056), .02)])
    bolts_on(p, [(1.2, .4), (1.2, 3.6), (2.5, .5), (2.5, 3.5), (.4, 1), (.4, 3)], .0046)
    on_plate(p, 1.5, 2.0, lambda: (prism(rect(.068, .054), .006, "graphite", axis="y", at=.006, bevel=.001), [box((.056, .006, .005), (0, .0035, -.018 + k * .009), "darkshell", rot=(30, 0, 0), bevel=.0008) for k in range(5)]))
    lamp(p, 2.4, 3.2, .034, .007)
    label(p, 2.4, 1.1, "RIG 4", .013)
    paint_on(p, .12, .60, .02, 1.6)
    belly(F, "webbing", over=.9)
    belt(F, [(30, .060, .085, .034), (-30, .060, .085, .034)], cod="graphite")
    # hip frame
    F.on("frame", "root")
    for s in (-1, 1):
        pod((s * .060, .118, 1.035), (s * .176, .075, 1.010), [(0, .022, .030, .5), (.5, .024, .034, .5), (1, .020, .030, .5)], "shell", bevel=.003)
        pod((s * .176, .078, 1.012), (s * .205, .018, .985), [(0, .020, .030, .5), (1, .020, .034, .5)], "graphite", bevel=.003)
        actuator((s * .214, hp[1], hp[2] + .010), (s, 0, 0), .056, .060, body="graphite", face="anodized")
    box((.130, .040, .070), (0, .118, 1.035), "graphite", bevel=.006)
    screws([(x, .1385, z) for x in (-.05, .05) for z in (1.012, 1.058)], (0, 1, 0), .005)
    # spine column and power unit
    F.on("pack", "spine01")
    for k in range(8):
        z = 1.030 + k * .0305
        lathe([(.020, 0), (.027, .003), (.027, .018), (.020, .021)], (0, .116 - .006 * math.sin(k * .5), z), (0, 0, 1), "graphite", seg=28, bevel=.001)
    back_box(F, w=.118, z0=1.260, z1=1.470, y0=.110, d=.110, hoses=False)
    F.on("pack", "spine01")
    for s in (-1, 1):
        lathe([(.0, 0), (.026, 0), (.031, .006), (.031, .170), (.026, .176), (0, .176)], (s * .152, .160, 1.262), (0, 0, 1), "darkshell", seg=36, bevel=.002)
        for z in (1.300, 1.390):
            lathe([(.0315, 0), (.034, .001), (.034, .011), (.0315, .012)], (s * .152, .160, z), (0, 0, 1), "graphite", seg=36)
        pod((s * .100, .165, 1.455), (s * .205, .110, 1.545), [(0, .020, .026, .5), (.5, .022, .030, .5), (1, .018, .024, .5)], "shell", bevel=.003)
        cable([(s * .152, .160, 1.440), (s * .165, .185, 1.480), (s * .200, .150, 1.520), (s * .235, .090, 1.525)], .008, "cablejacket")
        rod((s * .070, .195, 1.46), (s * .070, .200, 1.86 if s > 0 else 1.70), .0028, "anodized", r2=.0016, seg=10)
        lathe([(.008, 0), (.007, .03), (.004, .045)], (s * .070, .195, 1.465), (0, 0, 1), "rubber", seg=16)
    # shoulder motor on the outside of the shoulder, carried by the back frame
    lat = unit(np.cross(unit(el - sh), [0, 1, 0]))
    lat = lat if lat[0] > 0 else -lat
    F.on("pad.L", "pad.L")
    c0 = sh + arr([.020, .010, .078])
    actuator(c0 + arr([0, .045, 0]), (0, 1, 0), .052, .062, body="graphite", face="anodized")
    s_ = F.shell("upper.L", el, sh, (0, -1, 0), [(.30, 1.0), (.80, .80), (1, .4), (1, -.4), (.80, -.80)], [(.55, 1.08, 1.06), (.64, 1.16, 1.12), (.90, 1.16, 1.12), (1.02, 1.02, 1.0)], gap=.022, th=.008, bevel=.0035)
    bolts_on(s_, [(1.5, 1.2), (1.5, 2.8), (.5, 2.0)], .0044)
    lamp(s_, 2.4, 2.0, .036, .007)
    left.append("pad.L")
    # arm struts on the outside, elbow motor on the hinge line
    hinge = unit(np.cross(wr - el, sh - el))
    if hinge @ lat < 0:
        hinge = -hinge
    F.on("astrut.L", "upperarm02.L")
    e0 = el + hinge * .066
    a0 = sh * .62 + el * .38 + lat * .080
    pod(a0, el * .90 + sh * .10 + hinge * .066, [(0, .013, .022, .5), (.2, .016, .028, .5), (.8, .015, .024, .5), (1, .012, .020, .5)], "shell", up=(0, 1, 0), bevel=.0025, gaps=(.5,), core="graphite")
    actuator(e0, hinge, .038, .040, body="graphite", face="anodized")
    left.append("astrut.L")
    F.on("fstrut.L", "lowerarm01.L")
    w0 = wr + (el - wr) * .16 + hinge * .046
    pod(el + (wr - el) * .14 + hinge * .072, w0, [(0, .012, .022, .5), (.3, .014, .024, .5), (1, .011, .018, .5)], "shell", up=(0, 1, 0), bevel=.0025, gaps=(.4,), core="graphite")
    left.append("fstrut.L")
    forearm(F, "graphite", rows=[(.08, 1.08, 1.08), (.14, 1.10, 1.10), (.26, 1.08, 1.08)], gap=.007, seams=(), bolts=False, name="cuff.L")
    forearm(F, "graphite", rows=[(.66, 1.02, 1.04), (.72, 1.04, 1.06), (.82, 1.0, 1.02)], gap=.007, seams=(), bolts=False, name="cuff2.L")
    left += ["cuff.L", "cuff2.L"]
    # leg struts
    x = arr([1.0, 0, 0])
    F.on("tstrut.L", "upperleg02.L")
    h0, k0 = arr([.222, hp[1], hp[2] + .010]), kn + x * .094
    pod(h0 + (k0 - h0) * .13, h0 + (k0 - h0) * .88, [(0, .017, .030, .5), (.15, .022, .042, .5), (.6, .021, .036, .5), (1, .016, .026, .5)], "shell", up=(0, -1, 0), bevel=.003, gaps=(.42,), core="graphite")
    d = unit(k0 - h0)
    screws([tuple(h0 + (k0 - h0) * t + arr([.022, o, 0]) + d * 0) for t in (.26, .40, .58) for o in (-.016, .016)], (1, 0, 0), .0044)
    actuator(k0, x, .046, .046, body="graphite", face="anodized")
    cylinder(h0 + (k0 - h0) * .30 + arr([0, .046, 0]), k0 + arr([0, .052, .030]), .011, .56, barrel="graphite", rodmat="steel")
    F.shell("thigh.L", kn, hp, (0, -1, 0), [(1, .3), (.80, .75), (.30, 1.02), (-.40, 1.0), (-.80, .70)], [(.40, 1.0, 1.02), (.45, 1.03, 1.05), (.55, 1.03, 1.05), (.60, 1.0, 1.02)], material="graphite", gap=.008, th=.006, bevel=.002)
    left.append("tstrut.L")
    left += knee(F, k=.94, gap=.012)
    F.on("sstrut.L", "lowerleg01.L")
    a1 = an + x * .066 + arr([0, 0, .020])
    pod(k0 + (a1 - k0) * .13, k0 + (a1 - k0) * .90, [(0, .015, .026, .5), (.2, .018, .034, .5), (.7, .017, .030, .5), (1, .013, .022, .5)], "shell", up=(0, -1, 0), bevel=.003, gaps=(.30,), core="graphite")
    actuator(a1, x, .032, .034, body="graphite", face="anodized", fins=False)
    F.shell("shin.L", an, kn, (0, -1, 0), [(1, .3), (.80, .75), (.30, 1.04), (-.40, 1.02), (-.85, .60)], [(.42, 1.0, 1.02), (.48, 1.03, 1.05), (.70, 1.03, 1.05), (.78, 1.0, 1.02)], material="shell", gap=.008, th=.006, bevel=.002)
    left.append("sstrut.L")
    F.on("fplate.L", "foot.L")
    pod(a1 + arr([.004, 0, -.028]), arr([a1[0] + .004, a1[1] - .030, .030]), [(0, .009, .016, .4), (1, .009, .022, .4)], "graphite", up=(0, -1, 0), bevel=.002)
    left.append("fplate.L")
    left += straps(F, arm=(.55,), leg=(.33, .68, 1.70))
    F.on("helmet", "head")
    HM.rigger()
    collar(F, "webbing")
    F.mirrored(left)
    return dict(gun="donkey", lean=8, twist=-14, head=(22, 4, 0), aim=(.60, -.79, -.12), butt=(-.12, .22, -.30), slide=(-1, -.2, 0), left_hold=pose.bar((-.062, -.17, .166)), left_pole=(.45, .1, -.35), feet=((.19, -.08, 12), (-.19, .10, -22)), suit=dict(col="#4A4840", panel="#2A2A27", legs=.05, arms=.06, torso=.04, baggy=(.012, .015, .010), straps_arm=(.55,), straps_leg=(.33, .68, 1.70)))


# ------------------------------------------------------------------------------------------------ 5
def longcoat(F):
    """5: the watcher. A dark armoured coat, a pale mantle, a closed face with one eye."""
    left = boot(F, shell="graphite") + hand_plates(F, "darkshell", back="shell")
    F.on("chest", "spine01")
    rows = [(1.300, [(.004, -.192), (.070, -.190), (.140, -.168), (.182, -.100)]), (1.360, [(.004, -.196), (.078, -.194), (.150, -.170), (.186, -.112)]), (1.420, [(.004, -.180), (.074, -.178), (.138, -.160), (.166, -.126)]), (1.470, [(.010, -.146), (.066, -.146), (.112, -.134), (.140, -.110)])]
    for s in (-1, 1):
        p = F.sheet([[(s * x + (.012 if s < 0 else .012), y - (.006 if s > 0 else 0), z) for x, y in r] for z, r in rows], "shell", C, th=.008,
                    cuts=(lambda q: slots(q, 1.0, 1.0, 4, .006, .034, .012, lean=.3)) if s < 0 else ())
        bolts_on(p, [(.4, .4), (.4, 2.3), (2.4, .7)], .0044)
        if s > 0:
            lamp(p, 2.3, 1.2, .036, .007)
    b = F.sheet(at_z([(1.270, [(0, .128), (.070, .126), (.140, .114), (.184, .040)]), (1.350, [(0, .130), (.076, .128), (.150, .120), (.186, .060)]), (1.435, [(0, .124), (.074, .122), (.136, .116), (.160, .082)]), (1.490, [(0, .098), (.062, .096), (.110, .090), (.134, .072)])], 0),
                "shell", C, th=.008, whole=True, seams=[("j", 3, .003)])
    bolts_on(b, [(.4, 1.2), (.4, 4.8), (2.4, 1.6), (2.4, 4.4)], .0046)
    for s in (-1, 1):          # what holds the mantle: straps under the arms and over the shoulders
        ribbon([(s * .150, -.150, 1.330), (s * .176, -.100, 1.318), (s * .188, -.030, 1.312), (s * .182, .040, 1.316), (s * .160, .098, 1.330)], .034, .005, "webbing", lambda q: (q.x, q.y + .02, 0))
        box((.010, .036, .026), (s * .191, -.030, 1.312), "polymer", bevel=.002)
        ribbon([(s * .092, -.122, 1.462), (s * .098, -.088, 1.496), (s * .102, -.020, 1.522), (s * .100, .050, 1.514), (s * .088, .090, 1.482)], .040, .006, "webbing", lambda q: (q.x * .3, q.y, q.z - 1.38))
    s, n = pad(F, rows=[(.40, 1.10, 1.08), (.50, 1.18, 1.14), (.90, 1.22, 1.16), (1.12, 1.02, 1.04), (1.24, .58, .76)], gap=.026, seams=(("i", 1.5),))
    left += n
    bolts_on(s, [(2.2, 1.3), (2.2, 3.7)], .0046)
    lamp(s, .55, 2.5, .046, .008)
    paint_on(s, .82, 1.05, .02, 4.98, m="olive")
    left += forearm(F, rows=[(.10, 1.16, 1.16), (.20, 1.18, 1.18), (.60, 1.12, 1.14), (.74, 1.08, 1.10)], gap=.014)[1]
    left += knee(F, k=.96) + shin(F, "darkshell")[1]
    belt(F, [], cod=None)
    # broad belt over the coat, with a plate buckle and two flat pouches
    F.on("cbelt", "root")
    rr = [[(rx * math.sin(t), -.018 - ry * math.cos(t), z) for t in np.linspace(-math.pi, math.pi, 25)] for z, rx, ry in ((1.012, .192, .170), (1.022, .196, .174), (1.054, .194, .172), (1.064, .189, .167))]
    F.sheet(rr, "webbing", (0, 0, 1.04), th=.005, bevel=.0015, liner=None)
    kit.prism([(-.036, 1.008), (.036, 1.008), (.044, 1.018), (.044, 1.058), (.036, 1.068), (-.036, 1.068), (-.044, 1.058), (-.044, 1.018)], .014, "darkshell", axis="y", at=-.196, bevel=.002)
    box((.030, .018, .022), (0, -.198, 1.038), "graphite", bevel=.002)
    for a in (62, -62, 118):
        t = math.radians(a)
        pouch(facing(arr([.200 * math.sin(t), -.018 - .178 * math.cos(t), 1.005]), (math.sin(t) / .2, -math.cos(t) / .178, 0)), .070, .090, .034)
    left += straps(F, arm=(), leg=(1.62,))
    F.on("helmet", "head")
    HM.longcoat()
    # stand-up collar of the coat
    F.on("collar", "spine01")
    rr = []
    for z, rx, ry in ((1.470, .122, .130), (1.530, .124, .132), (1.600, .130, .138)):
        rr.append([(rx * math.sin(t), -.012 + ry * math.cos(t) * (1 if abs(t) < 1.6 else 1.06), z + .010 * math.cos(t)) for t in np.linspace(-2.45, 2.45, 11)])
    F.sheet(rr, "darkshell", (0, 0, 1.53), th=.008, bevel=.003, liner="webbing")
    F.mirrored(left)
    return dict(gun="longshore", lean=1, twist=6, head=(-8, 3, 0), aim=(-.03, .02, 1), up=(-.80, -.60, 0), butt=None, stand=(-.31, -.40, 0), right_hold="beside", right_y=(-.60, -.64), right_way=dict(dips=(0, 14, 28, -14), yaws=(0, 25, 50, -25)), right_pole=(-.45, .30, -.75),
                free=dict(at=(.12, -.05, -.545), f=(.05, -.18, -1), n=(-1, -.1, 0)), feet=((.14, -.06, 10), (-.14, .08, -20)),
                coat=dict(col="#434A40", z1=.36, zf=.60, flare=.10), suit=dict(col="#1E2124", panel="#17191B", jacket="#434A40", arms=.07, torso=.05, baggy=(.012, .020, .018), straps_arm=(), straps_leg=(1.62,)))


BODY = {"regular": dict(muscle=.72, height=1.80), "runner": dict(muscle=.58, weight=.42, height=1.80), "breacher": dict(muscle=.95, weight=.58, height=1.80), "rigger": dict(muscle=.78, height=1.80), "longcoat": dict(muscle=.6, weight=.45, height=1.80)}
SHAPE = {"regular": dict(head=.91, legs=1.06, shoulder=.008), "runner": dict(head=.90, legs=1.08, chest=.95, depth=.95, size=.965),
         "breacher": dict(head=.94, legs=1.03, chest=1.14, depth=1.12, shoulder=.030, hips=.022, size=1.055), "rigger": dict(head=.91, legs=1.04, chest=1.02, shoulder=.012, hips=.008, size=1.0),
         "longcoat": dict(head=.88, legs=1.09, chest=.98, size=1.035)}
BODY["regular2"], SHAPE["regular2"] = BODY["regular"], SHAPE["regular"]


def regular2(F):
    import regular2 as Q
    return Q.regular2(F)
