"""BAILIFF: dock-breaker on two legs. An autocannon on one arm, a pile driver on the other, a tug's bow fender on the chest."""
from rk import *
import rk
from r_lurcher import ram, link, rip, mound, cables, optic, _mat, flat_bits
from r_heron import petals, strut       # hydraulic rams pinned at both ends in every pose, ragged tears

RAMS = []

HX = .40
HIP, KNEE, HOCK, FOOT = V(HX, .06, 1.62), V(HX + .06, -.30, 1.12), V(HX + .06, .36, .56), V(HX + .06, .02, .13)
SH = V(.80, .04, 2.47)


def own(name, pivot, parent):
    """What comes off or slides in the game stays with its parent here, and is a part of its own in the game's version (rk.TURNING)."""
    part(name, pivot, parent) if getattr(rk, "TURNING", False) else None


def lug(base, p, ax, w, r, material="graphite", t=None):
    """As in r_lurcher, but the round end stands a little proud of the cheek: two faces in one plane flicker in the game."""
    base, p, ax = Vector(base), Vector(p), Vector(ax).normalized()
    t = t or r * .55
    d = (p - base).normalized()
    for o in (-1, 1):
        c = ax * o * (w + t) / 2
        beam(base + c, p + c, (t, r * 3.4), (t, r * 2.1), material, up=ax.cross(d), bevel=t * .15)
        disc(p + c, ax, r * 1.12, t + .003, material, seg=28, bevel=t * .15)
    disc(p, ax, r * .50, w + t * 2.7, "steel", seg=20, bevel=r * .08)


def _pelvis():
    part("pelvis", (0, .06, 1.62))
    prism([(-.16, 1.48), (.22, 1.46), (.32, 1.58), (.26, 1.74), (-.18, 1.76), (-.26, 1.64)], .42, "graphite", bevel=.010)
    hull([[V(x, y, z) for x, z in mirror([(0, 1.36), (.09, 1.38), (.17, 1.56), (.17, 1.74), (0, 1.74)])] for y in (-.300, -.190)], "shell", .007, [slab("z", 1.56, .007)], core="graphite", inset=.008)
    hull([[V(x, y, z) for x, z in mirror([(0, 1.42), (.08, 1.44), (.15, 1.58), (.15, 1.73), (0, 1.73)])] for y in (.27, .345)], "shell2", .006)
    disc((0, .05, 1.79), Z, .235, .070, "graphite", seg=80, bevel=.006)
    ring_of(screw, (0, .05, 1.825), Z, .210, 18, r=.0095)
    bellows((0, .05, 1.81), (0, .05, 1.93), .200, 3)
    for s in (-1, 1):
        louvres((s * .10, .349, 1.64), Y, Z, .085, .085, 4, depth=.02)


def _torso():
    part("body", (0, .05, 1.86), "pelvis")
    # dark frame; everything pale is a plate standing off it
    prism([(-.24, 2.11), (.32, 2.11), (.44, 2.20), (.43, 2.62), (.14, 2.71), (-.34, 2.64), (-.48, 2.38), (-.42, 2.20)], .64, "graphite", bevel=.012)
    prism([(-.22, 2.13), (.36, 2.13), (.40, 2.60), (-.28, 2.60)], .94, "graphite", bevel=.010)
    # abdomen: a dark column inside three separate slate hoops that telescope into one another when it bows
    o = lambda w, h, z, k: oct_ring((0, .03, z), w, h, k, X, Y)  # noqa: E731
    hull([o(.205, .185, 1.895, .08), o(.235, .215, 1.98, .09), o(.300, .265, 2.13, .11)], "graphite", .004)
    for z0, z1, w, h in ((1.912, 1.978, .250, .228), (1.988, 2.056, .297, .272), (2.066, 2.128, .345, .315)):
        k = w * .42
        hull([o(w - .022, h - .022, z0, k), o(w, h, z0 + .018, k), o(w + .010, h + .010, z1, k)], "slate", .004)
    # bow: a tug's stem with rubber fender blocks, made to lean on a gate and push
    prism([(-.40, 2.68), (-.640, 2.655), (-.735, 2.56), (-.755, 2.30), (-.690, 2.12), (-.560, 2.045), (-.34, 2.06)], .215, "slate", bevel=.010)
    bow = [V(0, -.655, 2.640), V(0, -.742, 2.545), V(0, -.762, 2.300), V(0, -.698, 2.125), V(0, -.600, 2.070)]
    run = [0.]
    for p, q in zip(bow, bow[1:]):
        run.append(run[-1] + (q - p).length)

    def on_bow(d):
        for i in range(len(bow) - 1):
            if d <= run[i + 1] + 1e-6:
                return bow[i].lerp(bow[i + 1], (d - run[i]) / (run[i + 1] - run[i]))
    k = 6
    for i in range(k):
        p, q = on_bow(run[-1] * (i + .04) / k), on_bow(run[-1] * (i + .96) / k)
        d = (q - p).normalized()
        n = X.cross(d)
        n = n if n.y < 0 else -n
        hull([[m_ + X * a_ + n * b_ for a_, b_ in ((-.078, -.012), (.078, -.012), (.078, .030), (.040, .074), (-.040, .074), (-.078, .030))] for m_ in (p, q)], "rubber", .007)
        for o_ in (-1, 1):
            disc((p + q) / 2 + X * o_ * .061 + n * .044, (n + X * o_ * .9), .0135, .016, "steel", seg=6, bevel=.001)
    # bumper beam under the chest plates, swept back like a bow wave, rubber faced
    for s in (-1, 1):
        P0, P1 = V(s * .105, -.600, 2.112), V(s * .500, -.375, 2.118)
        d = (P1 - P0).normalized()
        n = d.cross(Z)
        n = n if n.y < 0 else -n
        hull([[P0 + n * a_ + Z * b_ for a_, b_ in ((-.10, -.045), (.0, -.045), (.022, -.020), (.022, .020), (.0, .045), (-.10, .045))], [P1 + n * a_ + Z * b_ for a_, b_ in ((-.07, -.032), (-.012, -.032), (.006, -.014), (.006, .016), (-.012, .034), (-.07, .034))]], "graphite", .006)
        for i in range(3):
            p, q = P0.lerp(P1, .05 + i * .31), P0.lerp(P1, .05 + i * .31 + .285)
            beam(p + n * .030, q + n * (.026 - .003 * i), (.030, .052), (.030, .048), "rubber", up=Z, bevel=.008)
        beam(V(s * .30, -.44, 2.12), V(s * .30, -.22, 2.16), (.06, .05), (.06, .07), "graphite", bevel=.004)
    for s in (-1, 1):
        # chest: upper and lower plate on each side of a sharp middle ridge
        ridge_t, ridge_m, ridge_b = V(s * .125, -.560, 2.625), V(s * .125, -.690, 2.400), V(s * .125, -.560, 2.175)
        out_t, out_m, out_b = V(s * .480, -.330, 2.640), V(s * .580, -.400, 2.415), V(s * .470, -.345, 2.185)
        for pts, nm in (((ridge_t, out_t, out_m, ridge_m), "up"), ((ridge_m, out_m, out_b, ridge_b), "low")):
            n = (pts[1] - pts[0]).cross(pts[3] - pts[0]).normalized()
            n = n if n.y < 0 else -n
            c = sum(pts, Vector()) / 4
            u = (pts[1] - pts[0]).normalized()
            v = n.cross(u) if n.cross(u).z > 0 else -n.cross(u)
            P = [p.lerp(c, .022) for p in pts]
            cu = []
            own(f"plate_chest_{'L' if s > 0 else 'R'}_{1 if nm == 'up' else 2}", c, "body")
            top = c + n * .052
            if nm == "up":
                cu += hatch(top + u * .035 - v * .005, n, v, .150, .105, r=.0075, t=.006, depth=.007) if s > 0 else []
                cu += pocks(top + u * .02, n, .22, .10, 4, 9, (.010, .020)) if s < 0 else []
                pass
            else:
                pass
                cu += pocks(top - u * .05 - v * .04, n, .26, .10, 3, 4 + s, (.010, .018))
            hull([[p - n * .012 for p in P], [p + n * .030 for p in P], [p.lerp(c, .075) + n * .052 for p in P]], "shell", .005, cu)
            screws([p.lerp(c, .22) + n * .050 for p in P], n, .0100)
        part("body")
        # flank plate under the arm, with a deep intake
        f = [V(s * .500, -.270, 2.155), V(s * .505, .360, 2.155), V(s * .530, .400, 2.300), V(s * .565, -.330, 2.375)]
        hull([f, [p + X * s * .030 for p in f], [p.lerp(sum(f, Vector()) / 4, .07) + X * s * .046 for p in f]], "shell2", .005, [bit((.3, .30, .085), (s * .55, .035, 2.235))])
        louvres(V(s * .545, .035, 2.235), X * s, Z, .28, .068, 4, depth=.05)
        low = [V(s * .375, -.250, 2.020), V(s * .385, .300, 2.020), V(s * .495, .350, 2.142), V(s * .490, -.250, 2.142)]
        n = (low[1] - low[0]).cross(low[3] - low[0]).normalized()
        n = n if n.x * s > 0 else -n
        panel(low, n, .034, "slate", .004, .014)
        screws([p.lerp(sum(low, Vector()) / 4, .2) + n * .034 for p in low], n, .009)
        # deck plates either side of the head, sloping out
        dk = [V(s * .165, -.500, 2.700), V(s * .165, .330, 2.735), V(s * .455, .345, 2.655), V(s * .470, -.310, 2.660)]
        n = (dk[1] - dk[0]).cross(dk[3] - dk[0]).normalized()
        n = n if n.z > 0 else -n
        c = sum(dk, Vector()) / 4
        if getattr(rk, "TURNING", False):                                       # flat underneath: it is seen from below once it is off
            dk = [p - n * (p - c).dot(n) for p in dk]
        own("plate_deck_" + ("L" if s > 0 else "R"), c, "body")
        hull([dk, [p + n * .026 for p in dk], [p.lerp(c, .06) + n * .044 for p in dk]], "shell", .005, [kit.box((1, .007, 1), (s * .3, .135, 2.7), "shell", bevel=0)] + hatch(c + n * .044 - Y * .10, n, Y, .125, .20, r=.0075, t=.006, depth=.007))
        screws([p.lerp(c, .15) + n * .043 for p in dk], n, .0095)
        part("body")
        # collar round the head
        hull([[V(s * x, y, z) for x, z in ((.150, 2.64), (.200, 2.70), (.190, 2.790 + q), (.165, 2.800 + q))] for y, q in ((-.52, -.060), (-.40, .0), (.10, .0), (.24, -.050))], "slate", .004)
        # shoulder yoke, lift eyes, smoke tubes
        beam((s * .42, .04, 2.46), (s * .66, .04, 2.47), (.34, .32), (.30, .28), "graphite", bevel=.010)
        torus((s * .33, .285, 2.735), Y, .026, .008, "steel", seg=28)
        for i in range(3):
            p = V(s * (.355 + .056 * i), .400, 2.60 - .012 * i)
            full_ring(p, V(s * .35, .10, .9), [(.018, 0), (.018, .13), (.025, .13), (.025, 0)], "graphite", seg=32)
    louvres((0, .30, 2.715), V(0, .10, 1), Y, .24, .16, 5, depth=.03)
    # low armoured head in the collar
    part("head", (0, -.18, 2.72), "body")
    disc((0, -.18, 2.735), Z, .120, .040, "graphite", seg=64)
    st = [(-.470, .080, .040, .010), (-.440, .108, .062, .006), (-.300, .150, .086, .0), (-.080, .146, .080, .0), (.030, .105, .056, .0)]
    hull([[V(x * w, y, 2.812 + dz + z * h) for x, z in mirror([(0, -.75), (.72, -.75), (1., -.05), (.86, .55), (.45, 1.), (0, 1.)])] for y, w, h, dz in st], "shell", .0045,
         [bit((.5, .30, .026), (0, -.46, 2.800)), slab("y", -.215, .006), slab("y", -.05, .006)], core="glass", inset=.008)
    hull([[V(x, y, z) for x, y, z in ((-.110, -.462, 2.838), (.110, -.462, 2.838), (.152, -.300, 2.888), (-.152, -.300, 2.888))], [V(x, y, z) for x, y, z in ((-.104, -.500, 2.842), (.104, -.500, 2.842), (.140, -.300, 2.908), (-.140, -.300, 2.908))]], "slate", .003, [bit((.006, 1, 1), (0, -.4, 2.88))])
    eye((.036, -.462, 2.801), -Y, .0135)
    for x in (-.060, -.022, .074):
        optic((x, -.458, 2.801), V(x * .8, -1, 0), .0125, depth=.03)
    part("body")
    # power core on the back between two exhaust stacks
    part("weak_core", (0, .50, 2.36), "body")
    n = V(0, .985, -.17).normalized()
    c = V(0, .545, 2.40)
    beam((0, .38, 2.42), (0, .53, 2.40), (.56, .52), (.50, .46), "graphite", bevel=.010)
    cell_bank(c + n * .040, n, V(0, .17, .985), .380, .360, 6, depth=.070, bars=2)
    for s in (-1, 1):
        lathe([(.062, 0), (.062, .40), (.074, .42), (.074, .47), (.056, .47), (.056, .10), (0, .10)], (s * .330, .47, 2.36), V(s * .10, .16, 1), "graphite", seg=48, angle=28)
        full_ring(V(s * .330, .47, 2.36) + V(s * .10, .16, 1).normalized() * .16, V(s * .10, .16, 1), [(.060, 0), (.088, .01), (.088, .15), (.060, .16)], "shell2", seg=48)
        hose([V(s * .28, .46, 2.22), V(s * .33, .55, 2.12), V(s * .28, .48, 2.02), V(s * .17, .285, 2.005)], .020)
    aerial((.40, .36, 2.66), .62, (.02, .10), r=.0045)
    aerial((.30, .38, 2.68), .46, (.0, .10), r=.0045)


def _leg(s):
    k = "L" if s > 0 else "R"
    P = [V(p.x * s, p.y, p.z) for p in (HIP, KNEE, HOCK, FOOT)]
    ax = X * s
    part("hip_" + k, V(s * .24, P[0].y, P[0].z), "pelvis")
    bellows((s * .20, P[0].y, P[0].z), (s * .30, P[0].y, P[0].z), .125, 3)
    part("thigh_" + k, P[0], "hip_" + k)
    hub(P[0], ax, .175, .250, fins=6)
    a, b = P[0] + ax * .085, P[1] + ax * .02
    d = (b - a).normalized()
    f = d.cross(ax)
    limb(a - d * .06, b - d * .02, [(0, .064, .155, .45), (.18, .100, .212, .42), (.55, .096, .186, .42), (1, .068, .112, .45)], "shell", up=f, gaps=(.70,), bevel=.009, gap=.010, inset=.012)
    back = V(0, 1, -.36 / .50).normalized()                                     # out of the back of the thigh, at right angles to it
    # thigh: one slate appliqué plate on the outside, bolted at its corners
    own("plate_thigh_" + k, a.lerp(b, .27) + ax * .094, "thigh_" + k)
    ob_ = [a.lerp(b, t) + ax * .094 + f * o for t, o in ((.02, -.085), (.02, .085), (.12, .125), (.44, .112), (.50, .080), (.50, -.080), (.44, -.112), (.12, -.125))]
    panel(ob_, ax, .024, "slate", .004, .012)
    screws([a.lerp(b, t) + ax * .118 + f * o for t, o in ((.10, .090), (.10, -.090), (.43, .080), (.43, -.080))], ax, .0115)
    if s < 0:
        ticks(a.lerp(b, .27) + ax * .1185, ax, d, 2, .020, .090, .024, material="markpale", slant=-.4)
    part("thigh_" + k)
    ka = P[0].lerp(P[1], .10) + back * .285 + ax * .035
    lug(ka - back * .13 - d * .02, ka, ax, .052, .040)
    part("shin_" + k, P[1], "thigh_" + k)
    hub(P[1], ax, .125, .230, fins=5)
    c0, c1 = P[1], P[2]
    d = (c1 - c0).normalized()
    f = d.cross(ax)
    rod(c0.lerp(c1, .66), c1, .046, "carbon", seg=36)
    limb(c0.lerp(c1, .10), c0.lerp(c1, .74), [(0, .070, .110, .45), (.22, .096, .146, .42), (.70, .076, .088, .45), (1, .056, .058, .45)], "shell", up=f, gaps=(.66,), bevel=.008, gap=.009, inset=.011)
    # knee guard
    kn = P[1] - Y * .10
    own("plate_knee_" + k, kn, "shin_" + k)
    hull([[kn + V(s * x + s * .01, y, z) for x, y, z in ((-.095, .02, .14), (.105, .02, .14), (.125, -.02, .0), (.085, .02, -.17), (-.075, .02, -.17), (-.115, -.02, .0))], [kn + V(s * x + s * .01, y - .055, z) for x, y, z in ((-.070, .02, .105), (.080, .02, .105), (.092, -.02, .0), (.060, .02, -.125), (-.050, .02, -.125), (-.082, -.02, .0))]], "tile", .006)
    for z in (.062, -.080):                                                     # rubber dock fenders on the knee
        beam(kn + V(s * .015 - .058, -.052 + (.0 if z > 0 else .004), z), kn + V(s * .015 + .058, -.052 + (.0 if z > 0 else .004), z), (.040, .062), (.040, .062), "rubber", up=Z, bevel=.010)
        for o in (-1, 1):
            disc(kn + V(s * .015 + o * .038, -.074 + (.0 if z > 0 else .004), z), Y, .0105, .008, "steel", seg=6, bevel=.001)
    part("shin_" + k)
    sb, sf = V(0, .647, .762), V(0, -.647, -.762)                               # up out of the calf, down out of the shin
    kb = c0 + d * .150 + sb * .185 + ax * .015
    lug(kb - sb * .11 + d * .05, kb, ax, .052, .040)
    ram(RAMS, "ram_knee_" + k, "thigh_" + k, ka, "shin_" + k, kb, .037, ax, .90, 1.24)
    part("shin_" + k)
    ha = c0.lerp(c1, .17) + sf * .225
    lug(ha - sf * .11 + d * .03, ha, ax, .046, .036)
    part("foot_" + k, P[2], "shin_" + k)
    hub(P[2], ax, .100, .190, fins=4)
    d = (P[3] - P[2]).normalized()
    f = d.cross(ax)
    limb(P[2] - d * .02, P[3], [(0, .060, .078, .45), (.25, .082, .100, .42), (.75, .070, .082, .45), (1, .058, .064, .45)], "slate", up=f, bevel=.007)
    ff = V(0, -.785, .620)
    hb = P[2].lerp(P[3], .16) + ff * .128
    lug(P[2].lerp(P[3], .26) + ff * .05, hb, ax, .046, .036)
    ram(RAMS, "ram_hock_" + k, "shin_" + k, ha, "foot_" + k, hb, .033, ax, .86, 1.38)
    part("foot_" + k)
    ta = P[2].lerp(P[3], .30) - ff * .135
    lug(ta + ff * .06, ta, ax, .030, .024)
    # foot: ankle, two splayed toes in front, one heel, cleated rubber soles
    part("toes_" + k, P[3], "foot_" + k)
    q = P[3]
    hub(q, ax, .078, .185, fins=0)
    tb = q + V(0, .150, .055)
    lug(q + V(0, .110, -.040), tb, ax, .030, .024)
    ram(RAMS, "ram_toes_" + k, "foot_" + k, ta, "toes_" + k, tb, .022, ax, .92, 1.20)
    part("toes_" + k)
    beam(q + V(0, .10, -.040), q + V(0, -.12, -.040), (.20, .080), (.22, .090), "graphite", bevel=.010)
    for o in (-1, 1):
        r0, r1 = q + V(o * .060, -.09, -.045), q + V(o * .125, -.42, -.085)
        dd = (r1 - r0).normalized()
        w = Z.cross(dd).normalized()
        hull([[r0 + w * a_ + Z * b_ for a_, b_ in ((-.068, -.045), (.068, -.045), (.066, .030), (.036, .060), (-.036, .060), (-.066, .030))],
              [r0.lerp(r1, .55) + w * a_ + Z * b_ for a_, b_ in ((-.074, -.042), (.074, -.042), (.070, .010), (.036, .048), (-.036, .048), (-.070, .010))],
              [r1 + w * a_ + Z * b_ for a_, b_ in ((-.052, -.022), (.052, -.022), (.046, -.004), (.024, .012), (-.024, .012), (-.046, -.004))]], "shell2", .006, [kit.beam(r0.lerp(r1, .42) - dd * .003, r0.lerp(r1, .42) + dd * .003, (.5, .5), (.5, .5), "shell2", bevel=0)], core="graphite", inset=.008)
        for t in (.18, .42, .66, .88):
            e = r0.lerp(r1, t)
            beam(V(e.x, e.y, .026) - w * .064 * (1 - t * .25), V(e.x, e.y, .026) + w * .064 * (1 - t * .25), (.046, .052), (.046, .052), "rubber", up=Z, bevel=.006)
        screws([r0.lerp(r1, t) + Z * (.056 - t * .012) for t in (.22, .60)], Z, .010)
    h0, h1 = q + V(0, .09, -.045), q + V(0, .31, -.080)
    hull([[h0 + V(a_, 0, b_) for a_, b_ in ((-.070, -.040), (.070, -.040), (.062, .045), (-.062, .045))], [h1 + V(a_, 0, b_) for a_, b_ in ((-.052, -.024), (.052, -.024), (.044, .020), (-.044, .020))]], "shell2", .006)
    for t in (.35, .80):
        e = h0.lerp(h1, t)
        beam(V(e.x - .060, e.y, .026), V(e.x + .060, e.y, .026), (.050, .052), (.050, .052), "rubber", up=Z, bevel=.006)


def _shoulder(s):
    k = "L" if s > 0 else "R"
    p = V(SH.x * s, SH.y, SH.z)
    ax = X * s
    part("shoulder_" + k, p, "body")
    hub(p, ax, .195, .260, fins=6)
    # stepped pauldron
    part("plate_pauldron_" + k, V(p.x, .03, 2.66), "shoulder_" + k)
    prof = [(-.30, 2.52), (-.24, 2.70), (-.06, 2.80), (.16, 2.80), (.32, 2.68), (.36, 2.50)]
    rings = []
    for x, dz, q in ((s * .665, -.012, .96), (s * .72, .0, 1.), (s * .97, -.028, .98), (s * 1.035, -.090, .90)):
        out = [V(x, .03 + (y - .03) * q, z + dz) for y, z in prof]
        inn = [V(x, .03 + (y - .03) * q * .86, 2.45 + (z + dz - 2.45) * .80) for y, z in reversed(prof)]
        rings.append(out + inn)
    hull(rings, "shell", .008, [slab("y", -.10, .008), slab("y", .20, .008)], core="graphite", inset=.010)
    hull([[V(s * x, y, z) for y, z in ((-.080, 2.796 + q), (.185, 2.796 + q), (.185, 2.812 + q), (-.080, 2.812 + q))] for x, q in ((.715, 0), (.965, -.027), (1.02, -.075))], "slate", .003)
    screws([V(s * .88, y, z) for y, z in ((-.165, 2.732), (-.02, 2.785), (.12, 2.785), (.255, 2.708))], V(s * .1, 0, 1), .011)
    hull([[V(s * x, y, z) for x, z in ((1.012, 2.690), (1.060, 2.600), (1.075, 2.600), (1.030, 2.700))] for y in (-.07, .17)], "slate", .003)
    # bracket that carries it, bolted on the motor
    part("shoulder_" + k)
    for y in (-.10, .16):
        beam(V(p.x, y * .7 + .01, p.z + .15), V(p.x, y, 2.735), (.13, .034), (.10, .030), "graphite", up=Y, bevel=.004)
    return p


def _swivel(p, e):
    """Turning collar at the top of the upper arm: this is where the arm swings outwards."""
    d = (e - p).normalized()
    c = p.lerp(e, .30)
    lathe([(.090, -.045), (.142, -.040), (.150, -.030), (.150, -.006), (.140, -.003), (.140, .003), (.150, .006), (.150, .030), (.142, .040), (.090, .045)], c, d, "graphite", seg=72, angle=28)
    ring_of(screw, c + d * .040, d, .124, 12, r=.0075)


def _cannon(s):
    p = _shoulder(s)
    k = "L" if s > 0 else "R"
    part("part_arm_" + k, p, "shoulder_" + k)
    e = V(s * .93, .13, 2.03)
    _swivel(p + V(s * .03, 0, -.06), e)
    limb(p + V(s * .06, 0, -.10), e, [(0, .070, .100, .45), (.4, .086, .120, .42), (1, .070, .095, .45)], "shell2", up=Y, gaps=(.55,), bevel=.008)
    hub(e, X, .118, .240, fins=5)
    part("part_cannon", e, "part_arm_" + k)
    g = V(s * .93, .06, 1.96)
    limb(g + Y * .42, g - Y * .40, [(0, .100, .105, .4), (.12, .140, .160, .38), (.72, .145, .165, .38), (1, .105, .120, .4)], "shell", gaps=(.30, .66), cuts=[bit((.10, .26, .16), (s * 1.09, .02, 1.97))], bevel=.008, gap=.007, inset=.010)
    # recoil slide and long barrel
    own("recoil", g - Y * .40, "part_cannon")
    limb(g - Y * .38, g - Y * .66, [(0, .080, .092, .4), (1, .066, .076, .4)], "graphite", bevel=.006)
    barrel(g - Y * .64 + Z * .012, -Y, 1.34, .057, bore=.036, brake=True, shroud=(.03, .46, .080))
    for o in (-1, 1):
        rod(g + V(o * .058, -.60, -.082), g + V(o * .058, -.98, -.082), .018, "chrome", seg=28)
        disc(g + V(o * .058, -.98, -.082), Y, .024, .040, "graphite", seg=28)
    beam(g + V(0, -.965, -.030), g + V(0, -1.010, -.030), (.185, .165), (.185, .165), "graphite", bevel=.007)
    part("part_cannon")
    louvres(g + V(s * .118, -.04, .010), X * s, Z, .24, .13, 5, depth=.02)
    # round drum on the outside, feed bridge
    c = g + V(0, .10, -.215)
    disc(c, X, .165, .200, "slate", seg=80, bevel=.010)
    for o in (-1, 1):
        lathe([(.120, 0), (.115, .014), (.060, .016), (.052, .028), (0, .028)], c + X * o * .100, X * o, "graphite", seg=56, angle=28)
        ring_of(screw, c + X * o * .102, X * o, .142, 10, r=.0085)
    beam(g + V(0, .0, -.13), g + V(0, -.02, -.20), (.150, .20), (.140, .16), "graphite", up=Y, bevel=.006)
    optic(g + V(s * .0, -.415, .150), -Y, .030, depth=.12)
    beam(g + V(0, -.34, .125), g + V(0, -.20, .140), (.060, .060), (.060, .060), "graphite", bevel=.005)
    part("part_arm_" + k)
    ra, rb = V(s * .88, .270, 2.375), g + V(-s * .02, .335, .190)
    lug(V(s * .88, .13, 2.31), ra, X, .042, .033)
    part("part_cannon")
    lug(rb - Z * .090, rb, X, .042, .033)
    ram(RAMS, "ram_elbow_" + k, "part_arm_" + k, ra, "part_cannon", rb, .030, X, 1.11, 1.32)


def _driver(s):
    p = _shoulder(s)
    k = "L" if s > 0 else "R"
    part("part_arm_" + k, p, "shoulder_" + k)
    e = V(s * .95, .16, 1.98)
    _swivel(p + V(s * .03, 0, -.06), e)
    limb(p + V(s * .06, 0, -.10), e, [(0, .076, .110, .45), (.4, .094, .130, .42), (1, .076, .100, .45)], "shell2", up=Y, gaps=(.55,), bevel=.008)
    hub(e, X, .130, .260, fins=5)
    part("part_driver", e, "part_arm_" + k)
    g = V(s * .96, .10, 1.86)
    d = V(0, -1, -.16).normalized()
    u = V(0, -.16, 1).normalized()
    q = lambda f, x=0., z=0.: g + d * f + X * x + u * z  # noqa: E731
    # hammer housing
    limb(q(-.52), q(.36), [(0, .130, .130, .45), (.10, .186, .190, .40), (.80, .192, .198, .38), (1, .160, .165, .40)], "shell", up=u, gaps=(.72,), bevel=.009, gap=.010, inset=.012,
         cuts=[kit.beam(q(-.20, o * .192), q(.08, o * .192), (.05, .15), (.05, .15), "shell", up=u, bevel=0) for o in (-1, 1)])
    for o in (-1, 1):
        louvres(q(-.06, o * .176), X * o, u, .30, .13, 5, depth=.02)
    # leaders: two flanged rails above and below carry the front gate that guides the pile
    for w in (-1, 1):
        r0, r1 = q(-.30, 0, w * .222), q(1.02, 0, w * .222)
        beam(r0, r1, (.030, .062), (.030, .062), "graphite", up=u, bevel=.003)
        for h in (-.031, .031):
            beam(r0 + u * h, r1 + u * h, (.098, .014), (.098, .014), "graphite", up=u, bevel=.003)
        for f in (-.22, .22):
            beam(q(f - .045, 0, w * .180), q(f + .045, 0, w * .180), (.150, .060), (.150, .060), "slate", up=u, bevel=.005)
        for f in (.50, .62, .74, .86):                                          # lightening stiffeners
            beam(q(f, -.044, w * .222), q(f, .044, w * .222), (.012, .050), (.012, .050), "graphite", up=u, bevel=.001)
    lathe([(.150, 0), (.172, .02), (.172, .09), (.152, .11), (.152, .17), (.135, .185), (.112, .185), (.112, .02), (0, .02)], q(.36), d, "graphite", seg=80, angle=28)
    ring_of(screw, q(.45), d, .162, 12, r=.0105)
    m = frame(q(.98), q(1.10), u)
    gate = lambda r, z, k=.42: [m @ V(x_, y_, z) for x_, y_ in ((r * k, -r * 1.42), (r, -r * k), (r, r * k), (r * k, r * 1.42), (-r * k, r * 1.42), (-r, r * k), (-r, -r * k), (-r * k, -r * 1.42))]  # noqa: E731
    hull([gate(.172, 0), gate(.182, .012), gate(.182, .098), gate(.166, .115)], "slate", .005, [kit.rod(q(.8), q(1.3), .116, "slate", seg=64)])
    full_ring(q(.985), d, [(.092, 0), (.122, 0), (.122, .118), (.106, .130), (.092, .120)], "rubber", seg=64)
    screws([m @ V(x_ * .118, y_ * .158, .110) for x_ in (-1, 1) for y_ in (-1, 1)], d, .012)
    lathe([(.140, 0), (.126, -.05), (.070, -.080), (0, -.080)], q(-.52), d, "graphite", seg=64, angle=28)
    for i in range(3):                                                          # gas bottles that fire it, on the outside of the breech
        a = RAD(0 + (i - 1) * 40)
        c = q(-.44, s * .232 * math.cos(a), .232 * math.sin(a))
        lathe([(0, 0), (.022, .004), (.038, .022), (.038, .20), (.024, .24), (.012, .245), (.012, .275), (0, .275)], c, d, "slate", seg=36, angle=30)
        for f in (.05, .16):
            torus(c + d * f, d, .039, .005, "steel", seg=32, rseg=8)
    part("pile", q(.45), "part_driver")
    lathe([(.080, -.34), (.080, .62), (.104, .645), (.104, .72), (.085, .74), (0, .74)], q(.45), d, "steel", seg=64, angle=28)
    for f in (.12, .22, .32):                                                   # latch grooves, worn bright
        full_ring(q(.45 + f), d, [(.078, 0), (.0835, .004), (.0835, .020), (.078, .024)], "gunmetal", seg=64)
    # hexagonal breaker point, struck flat at the end
    m2 = frame(q(1.16), q(1.4), u)

    def hexa(r, z):
        return [m2 @ V(r * math.cos(RAD(60 * i)), r * math.sin(RAD(60 * i)), z) for i in range(6)]
    hull([hexa(.108, 0), hexa(.128, .030), hexa(.128, .150), hexa(.084, .330), hexa(.034, .430)], "steel", .006)
    full_ring(q(1.225), d, [(.120, 0), (.137, .006), (.137, .034), (.120, .040)], "gunmetal", seg=48)
    part("part_arm_" + k)
    ra, rb = V(s * .885, .275, 2.345), q(-.30, -s * .03, .258)
    lug(V(s * .885, .13, 2.30), ra, X, .046, .036)
    part("part_driver")
    lug(rb - u * .075, rb, X, .046, .036)
    ram(RAMS, "ram_elbow_" + k, "part_arm_" + k, ra, "part_driver", rb, .033, X, 1.48, 1.78)


def build():
    RAMS.clear()
    _pelvis()
    _torso()
    for s in (-1, 1):
        _leg(s)
    _cannon(-1)
    _driver(1)


def stand(P):
    """Weight on the right leg, cannon arm swung out to cover the flank, pile driver levelled."""
    pose(P, "body", (4, 0, -9))
    pose(P, "part_arm_R", (4, 24, -34))
    pose(P, "part_cannon", (-12, -20, 0))
    pose(P, "part_arm_L", (20, -8, 4))
    pose(P, "part_driver", (-24, 0, 0))
    pose(P, "pile", (0, 0, 0))
    pose(P, "head", (0, 0, -8))
    link(P, RAMS)


def _sever(P):
    """Cannon arm torn off below the shoulder: a stump stays on the motor, the rest falls with the cannon."""
    arm = P["part_arm_R"]
    p, e = V(-SH.x, SH.y, SH.z), V(-.93, .13, 2.03)
    d = (e - p).normalized()
    at = p.lerp(e, .48)
    stub = arm.copy()
    stub.data = arm.data.copy()
    stub.rotation_mode = "XYZ"
    C.scene.collection.objects.link(stub)
    P["stub_R"], PIV["stub_R"] = stub, PIV["part_arm_R"]
    rip(P, "stub_R", at, d, seed=4, jag=.060, n=24, curl=.014, deep=dict(graphite=.03, carbon=.05))
    rip(P, "part_arm_R", at + d * .010, -d, seed=9, jag=.030, n=22, curl=.030, deep=dict(steel=-.03))    # stops short of the swivel collar, which stays on the shoulder
    return at, d


_x = FOOT.x
DROP = V(0, .10, -.835)


def hurt(P):
    """Cannon arm gone and one knee broken: it kneels and fights on with the driver."""
    stand(P)
    at, d = _sever(P)
    pose(P, "pelvis", (0, 0, 0), DROP)
    pose(P, "thigh_R", (26, 0, 0))
    pose(P, "shin_R", (11, 0, 0))
    pose(P, "foot_R", (92, 0, 0))
    pose(P, "toes_R", (24, 0, 0))
    reach(P, ("thigh_L", "shin_L", "foot_L"), (HIP, KNEE, HOCK, FOOT), (FOOT.x, -.66, FOOT.z), Matrix.Translation(DROP), lift=RAD(-34))
    pose(P, "toes_L", (34, 0, 0))
    pose(P, "body", (10, -8, -10))
    pose(P, "head", (4, 0, -10))
    pose(P, "stub_R", (14, 14, 0))
    pose(P, "part_cannon", (45, 0, 0))
    pose(P, "shin_R", (10, 0, -5))
    e = V(-.93, .13, 2.03)
    P["ram_elbow_R_a"].parent = P["stub_R"]                                     # the ram came apart: barrel hangs from the shoulder, rod stays on the cannon
    lay(P, "part_arm_R", (-1.58, -1.355), (6, -89, -21), sink=.035)
    petals(P, "part_cannon", V(-.93, .125, 2.128), Z, X, .118, .185, 11, 4)
    x_ = d.cross(X).normalized()
    strut(P, "part_arm_R", [e - PIV["part_arm_R"] - d * .05, at - PIV["part_arm_R"] + d * .02, at - PIV["part_arm_R"] - d * .05 + x_ * .02, at - PIV["part_arm_R"] - d * .10 + x_ * .06], .030, "carbon")
    rip(P, "plate_pauldron_R", V(-.98, -.02, 2.66), V(-1, -.55, -.25), seed=3, jag=.07, n=16, curl=.05, deep={})
    burn(P, ["stub_R", "part_arm_R"], at, .42)
    burn(P, ["part_cannon"], V(-.93, .13, 2.15), .46)
    burn(P, ["shoulder_R", "plate_pauldron_R", "body"], V(-.86, -.10, 2.42), .80)
    burn(P, ["body"], V(-.60, -.42, 2.52), .50)
    burn(P, ["thigh_R", "shin_R"], V(-KNEE.x, KNEE.y - .05, KNEE.z), .48)
    cables(P, "thigh_R", V(-.56, -.24, 1.16), V(-1, .3, -.2), .15, .0085, 6, 12, 2., floor=.012)
    k = world(P, "shin_R")
    mound((k.x, k.y + .02), (.20, .25, 0), .065, .085, 150, 392, seed=2)
    f = world(P, "foot_R")
    mound((f.x, f.y + .25), (.17, .42, 0), .040, .07, seed=6)
    cables(P, "stub_R", at - d * .02, d + V(-.35, -.35, 0), .42, .0135, 12, 3, 2.6)
    cables(P, "part_arm_R", at + d * .05, -d, .26, .0125, 8, 8, 2.2, floor=.014)
    scatter((-1.25, -.95), 22, 1.05, (.02, .085), seed=5)
    flat_bits()
    link(P, [q for q in RAMS if q[0] != "ram_elbow_R"])
    P["ram_elbow_R_a"].rotation_euler = (RAD(-38), 0, 0)
    smoke(world(P, "stub_R", at - PIV["stub_R"]), 1.5, .07, .16, (.40, .55), 22.)


def move(P, t, T=1.24, step=.62):
    """Heavy walk: weight over the standing foot, one foot down at all times."""
    v = 2 * step / T
    y = -v * t
    ph = t / T
    sway = .10 * math.sin(2 * math.pi * ph)             # towards the foot that carries it
    bob = -.055 + .035 * math.cos(4 * math.pi * ph)
    d = V(sway, y, bob)
    rol = 2.6 * math.sin(2 * math.pi * ph)
    pose(P, "pelvis", (0, 0, 0), d)
    m = Matrix.Translation(d)
    duty = .62
    for n, o, s in (("L", 0., 1), ("R", .5, -1)):
        k = ph - o
        i, f = math.floor(k), k - math.floor(k)
        y0 = FOOT.y - v * T * (i + o + duty / 2)
        pts = [V(q.x * s, q.y, q.z) for q in (HIP, KNEE, HOCK, FOOT)]
        if f < duty:
            fy, fz, lift = y0, 0., 20 * max(0., (f / duty - .75) / .25)
        else:
            g = (f - duty) / (1 - duty)
            e = g - math.sin(2 * math.pi * g) / (2 * math.pi)
            fy, fz = y0 - v * T * e, .20 * math.sin(math.pi * g) ** 1.3
            lift = 20 * (1 - g) ** .8 + 16 * math.sin(math.pi * g) * (1 - g)
        reach(P, ("thigh_" + n, "shin_" + n, "foot_" + n), pts, (pts[3].x, fy, pts[3].z + fz + .07 * math.sin(RAD(max(0., lift)))), m, RAD(lift))
        pose(P, "toes_" + n, (-lift * (.95 if f < duty else .5), 0, 0))
    pose(P, "body", (4 + 1.2 * math.cos(4 * math.pi * ph), -rol, -6 - 6 * math.cos(2 * math.pi * ph)))
    pose(P, "part_arm_R", (5 + 3 * math.cos(2 * math.pi * ph), 20 + 2 * rol / 2.6, -16))
    pose(P, "part_cannon", (-11 - 3 * math.cos(2 * math.pi * ph), -17, 0))
    k = ease(1.0, 1.5, t) - ease(1.62, 1.72, t)
    pose(P, "part_arm_L", (20 - 24 * k - 4 * math.cos(2 * math.pi * ph), -8, 4))
    pose(P, "part_driver", (-24 - 8 * k, 0, 0))
    pose(P, "pile", (0, 0, 0), V(0, -1, -.16) * .26 * (ease(1.62, 1.70, t) - ease(1.95, 2.5, t)))
    pose(P, "head", (0, 0, 18 * math.sin(1.6 * t)))
    link(P, RAMS)


SPEC = dict(floating=False, scale=1.1, view=(-.72, -1, .02), view_hurt=(-.72, -1, .10), size=3.0, pose=stand, hurt=hurt, move=move, anim=dict(go=lambda t: V(0, -t, 0), extent=9), contacts=[(s * _x + o, y, .11) for s in (-1, 1) for o, y in ((.09, -.24), (-.09, -.24), (0, .20))],
            contacts_hurt=[(-KNEE.x, -.10, .17), (-KNEE.x, .42, .12), (-KNEE.x, .72, .10), (_x + .09, -.92, .11), (_x - .09, -.92, .11), (_x, -.50, .10), (-1.40, -1.36, .16), (-1.14, -1.38, .22), (-.86, -1.88, .18), (-.42, -2.62, .12)])
