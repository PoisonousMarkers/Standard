"""The approved Bulwark (style_c.heavy), written out again piece by piece for the game. Same numbers as the picture's own script, except:
- the leg from arm to foot stands 5 cm further in, because in the picture the lower leg runs through the tyre;
- louvres and amber radiators at the back and on the rear deck, which the picture doesn't have;
- a slim white lamp ring in the mast, a foot under the sight and a bar that joins the antennas to the mast.
Only what differs is built: the front left leg, the middle left leg, one wheel, one radiator, the hoses. write_out.py mirrors, moves or turns the rest."""
import math, kit, bpy, numpy as np, real as R, style_c as SC
from style_c import *            # noqa
from mathutils import Matrix, Vector
IN = .050
SC.LIB["rad_glass"] = dict(col="#D9700E", emit=1.0)
SC.LIB["lamp_ring"] = dict(col="#F2F6FF", emit=1.0)
GL = {"rad_glass": 1.0, "lamp_ring": 1.0}
def stencil(*a, **k): return None
def tiles(names, o, u, v, nu, nv, **kw):
    """_tiles, one call: every tile goes to the piece names(i, j) says; the studs of the missing one to the hull."""
    n0 = {}; made = []
    SC_hull, SC_rod, SC_disc, SC_box, SC_screw = SC.hull, SC.rod, SC.disc, SC.box, SC.screw
    skip = kw.get("skip", ()); order = [(i, j) for i in range(nu) for j in range(nv)]
    part("tmp"); T = kit.S.parts["tmp"]["objs"]; T.clear(); SC._tiles(o, u, v, nu, nv, **kw)
    O_, U_, V_ = Vector(o), Vector(u), Vector(v); n = U_.cross(V_).normalized(); M = Matrix((U_, V_, n)).transposed().inverted()
    for ob in list(T):
        c = M @ (sum((q.co for q in ob.data.vertices), Vector()) / len(ob.data.vertices) - O_); ij = (min(nu - 1, max(0, int(c.x * nu))), min(nv - 1, max(0, int(c.y * nv))))
        part("hull" if ij in skip else names(*ij)); kit.S.parts[kit.S.current]["objs"].append(ob)
    T.clear()
def ram(p1, p2, r, split=.58):
    """Ram of the leg, one piece: write_out.py ties its top to the hull, its foot to the shin and what is between by its place along the ram."""
    a, b = Vector(p1), Vector(p2); d = (b - a).normalized(); m = a.lerp(b, split); side = d.cross(V(1, 0, 0)).normalized(); up = d.cross(side)
    part(kit.S.current.replace("shin", "ram"))
    rod(a + d * r * 1.2, m, r, "graphite", seg=32)
    for q, w in ((a + d * r * 1.5, r * .9), (m - d * r * .5, r * 1.1)): disc(q, d, r * 1.16, w, "graphite", seg=32)
    lathe([(r * .9, 0), (r * .9, r * .4), (r * .62, r * .55), (r * .40, r * .55)], m, d, "gunmetal", seg=32)
    disc(a, side, r * .95, r * 1.1, "castiron", seg=28); disc(a, side, r * .45, r * 1.7, "steel", seg=20)
    for q in (a + d * r * 1.7, m - d * r * .6): rod(q, q + up * r * 1.6, r * .28, "steel", seg=6)
    rod(m - d * (m - a).length * .62, b - d * r, r * .5, "chrome", seg=28)
    disc(b, side, r * .95, r * 1.1, "castiron", seg=28); disc(b, side, r * .45, r * 1.7, "steel", seg=20)
def leg(k, y, lean):
    """k: F or M. The left leg; numbers of _heavy_leg."""
    sx = 1; ax = V(1, 0, 0); i = IN
    hip, knee, hub = V(.66, y, 1.12), V(.80 - i, y + lean * .50, 1.00), V(1.10, y + lean * .30, .44)
    part("bellows" if k == "F" else "drop"); bellows((.50, y, 1.12), (.60, y, 1.12), .150, 5)
    part("arm" + k)
    actuator(hip, ax, .165, .20, body="graphite", face="alu")
    a, q = V(.80 - i, y, 1.12), V(.80 - i, knee.y, knee.z)
    disc(a, ax, .150, .10, "graphite"); rod(a, q, .060, "carbon")
    pod(a.lerp(q, .02), a.lerp(q, .98), [(0, .055, .115, .45), (.5, .062, .12, .45), (1, .055, .10, .45)], "shell2", gaps=(.5,), core="graphite", bevel=.007)
    actuator(V(.87 - i, q.y, q.z), ax, .140, .19, body="graphite", face="alu")
    part("shin" + k)
    lk, lh = V(.955 - i, q.y, q.z), V(.955 - i, hub.y, hub.z)
    rod(lk, lh, .050, "carbon")
    pod(lk.lerp(lh, -.16), lk.lerp(lh, .70), [(0, .036, .075, .5), (.2, .045, .115, .5), (.75, .045, .095, .5), (1, .036, .07, .5)], "tile", up=(0, 1, 0), gaps=(.36,), core="graphite", bevel=.007)
    d = (lh - lk).normalized(); side = d.cross(ax).normalized()
    screws([lk.lerp(lh, t) + side * o + ax * .045 for t in (.02, .22, .55) for o in (-.05, .05)], ax, .010)
    ram(V(.70 - i, y + lean * .06, .98), V(.88 - i, hub.y + lean * .02, .60), .030)
    part("steer" + k)
    pod(lk.lerp(lh, .74), lk.lerp(lh, 1.08), [(0, .036, .075, .5), (.6, .042, .105, .5), (1, .036, .08, .5)], "graphite", up=(0, 1, 0), bevel=.006)
    lathe([(0, -.03), (.078, -.03), (.078, .0385), (.060, .0415), (.045, .0415), (.045, .058), (0, .058)], lh, ax, "graphite", seg=28)     # stub axle that carries the wheel
    if k == "F": part("wheel"); airless(hub, 1, .44, .27, spokes=26)
def hoses(k, y, lean, seed):
    """Four hoses. At the knee they run on a circle round the joint, so the half on the arm and the half on the shin slide along each other."""
    i = IN; ky, hy = y + lean * .50, y + lean * .30
    P = [V(.70 - i, y - .10, 1.24), V(.82 - i, y + lean * .2 - .08, 1.27), V(.90 - i, ky - .10, 1.17), V(.90 - i, ky - .17, .92), V(.90 - i, hy - .12, .62), V(.95 - i, hy - .05, .47)]
    rng = random.Random(seed); r, spread, L = .010, .012, []
    for n in range(4):                                             # the same random numbers as in the picture
        o = V(rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)) * spread
        pts = [p + o + V(rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)) * spread * .35 for p in P]; L.append((pts, r * rng.uniform(.75, 1.2), "cablejacket" if n % 4 else "rubber"))
    def spline(pts, a, b, step):
        Q = [pts[0] * 2 - pts[1]] + pts + [pts[-1] * 2 - pts[-2]]; out = []
        for m in range(int(round((b - a) / step)) + 1):
            t = a + m * step; j = min(int(t + 1e-9), len(pts) - 2); t -= j; p, q, c, e = Q[j:j + 4]
            out.append(.5 * ((2 * q) + (c - p) * t + (2 * p - 5 * q + 4 * c - e) * t * t + (3 * q - p - 3 * c + e) * t ** 3))
        return out
    import lowkit
    st = 1 / 4 if LIGHT else 1 / 8
    for nm, a, b, f in (("harm" + k, 0, 3, 1.0), ("hshin" + k, 2 + 1 / 4, 5, .86)):
        part(nm)
        for pts, rr, m in L:
            c = spline(pts, a, b, st); up = lowkit.square_to([q - p for p, q in zip(c, c[1:])])
            loft([(p, rr * f * (1.06 if LIGHT else 1), rr * f * (1.06 if LIGHT else 1)) for p in c], m, seg=6 if LIGHT else 10, axis_up=up)
        if not LIGHT:
            for t in (.5, 1.5, 2.5) if nm.startswith("harm") else (3.5, 4.5):
                c = spline(P, t, t + .1, .1); torus(c[0], c[1] - c[0], spread * 1.25 + r, r * .35, "polymer", seg=16, rseg=5)
LIGHT = False
def slats(c, w, h, n, normal, up, depth, material="graphite", back="polymer", slat_t=.0022):
    grille(c, w, h, n, normal=normal, up=up, depth=depth, material=material, back=back)
def radiator():
    """Amber radiator, 0.79 x 0.38 m, looking to the back (+Y): a dark tray with twelve glowing tubes."""
    part("rad"); y, z, w, h = 1.584, 1.27, .79, .38
    box((w, .012, h), (0, y - .016, z), "soot", bevel=0)
    for s in (-1, 1):
        box((.018, .024, h), (s * (w / 2 - .009), y - .010, z), "graphite", bevel=0); box((w - .036, .024, .012), (0, y - .010, z + s * (h / 2 - .006)), "graphite", bevel=0)
    box((.014, .026, h - .024), (0, y - .009, z), "graphite", bevel=0)
    k = (h - .030) / 10
    for i in range(10):
        q = z - h / 2 + .015 + k * (i + .5)
        for s in (-1, 1): rod((s * .0075, y - .012, q), (s * (w / 2 - .0185), y - .012, q), k * .43, "rad_glass", seg=20 if not LIGHT else 8)
def hull_piece():
    part("hull")
    half = [(0, .86), (.40, .86), (.56, 1.02), (.60, 1.24), (.44, 1.56), (0, 1.58)]
    def ring(y, sw, z0, z1): return [V(x * sw, y, z0 + (z - .86) / .72 * (z1 - z0)) for x, z in mirror(half)]
    tub = SC.hull([ring(-1.62, .62, .98, 1.26), ring(-1.20, 1, .86, 1.58), ring(1.30, 1, .86, 1.58), ring(1.60, .84, .96, 1.46)], "carbon", 0)
    # two recesses for the amber radiators
    KEEP[0](tub, kit.box((.80, .10, .39), (0, 1.612, 1.27), "graphite", bevel=0), kit.box((.80, .39, .10), (0, 1.008, 1.592), "graphite", bevel=0), bevel=0)
    (finish_hull if LIGHT else finish)(tub, .008)
    for s in (-1, 1):
        A = [V(s * .615, -1.18, 1.26), V(s * .615, 1.28, 1.26)]; B = [V(s * .462, -1.18, 1.575), V(s * .462, 1.28, 1.575)]
        o, u = (A[1], A[0] - A[1]) if s < 0 else (A[0], A[1] - A[0])
        nm = (lambda i, j: "side_R_1" if i < 2 else "side_R_2" if i < 5 else "side_R_3") if s < 0 else (lambda i, j: "side_L_3" if i < 2 else "side_L_2" if i < 5 else "side_L_1")
        tiles(nm, o, u, B[0] - A[0], 7, 1, skip={(4, 0)} if s < 0 else (), crack={(5, 0)} if s < 0 else {(2, 0)}, seed=4 + s)
        part("hull")
        box((.016, 2.44, .050), (s * .608, .05, 1.225), "glass", bevel=.004)
        for y in (-1.08, -.32, .10, .42, 1.18): box((.022, .035, .062), (s * .609, y, 1.225), "graphite", bevel=.003)
        for y0, w in ((-.33, .46), (.43, .42)):
            box((.018, w, .15), (s * .592, y0, 1.115), "shell2", rot=(0, s * -10, 0), bevel=.004)
            nn = V(s * math.cos(math.radians(10)), 0, -math.sin(math.radians(10)))
            screws([V(s * (.601 + dz * .176), y0 + dy, 1.115 + dz) for dy in (-w / 2 + .022, 0, w / 2 - .022) for dz in (-.055, .055)], nn, .008)
    F_ = lambda x: "front_1" if x > 0 else "front_2"              # 1 is the robot's left (+X here), 2 its right with the middle row
    tiles(lambda i, j: "front_1" if i == 2 else "front_2", V(-.375, -1.625, 1.27), (.75, 0, 0), V(0, .41, .32), 3, 2, crack={(0, 1)}, seed=8)
    tiles(lambda i, j: "front_1" if i == 1 else "front_2", V(-.23, -1.24, .868), (.46, 0, 0), V(0, -.33, .095), 2, 1, seed=9)
    for s in (-1, 1):
        part(F_(s)); q = [V(s * .588, -1.215, 1.262), V(s * .392, -1.600, 1.150), V(s * .300, -1.600, 1.250), V(s * .452, -1.215, 1.545)]
        n = V(s * .84, -.42, .36).normalized(); c = sum(q, Vector()) / 4
        SC.hull([[p + n * BACK for p in q], [p + n * .034 for p in q], [p + (c - p).normalized() * .02 + n * .048 for p in q]], "tile", .003)
        screws([p.lerp(c, .28) + n * .047 for p in q], n, .009)
    part("hull")
    box((.72, .05, .115), (0, -1.625, 1.135), "graphite", bevel=.008); box((.60, .012, .050), (0, -1.655, 1.150), "glass", bevel=.003)
    for x in (-.22, 0, .22): optic((x, -1.665, 1.150), (0, -1, 0), .020, depth=.02)
    for x in (-.30, .30):
        box((.05, .09, .07), (x, -1.67, 1.065), "steel", bevel=.008); torus((x, -1.725, 1.06), (1, 0, 0), .036, .012, "steel", seg=28); led((x, -1.651, 1.185), (0, -1, 0), "led_white", .007)
    tiles(lambda i, j: "front_1" if i > 1 else "front_2", V(-.42, -1.17, 1.585), (.84, 0, 0), V(0, .40, 0), 4, 1, t=.03, seed=11)
    part("hull")
    for s in (-1, 1): box((.10, .52, .035), (s * .47, .98, 1.575), "graphite", rot=(0, s * 40, 0), bevel=.005)
    box((.74, .06, .088), (0, 1.60, 1.014), "graphite", bevel=.008)
    # frames round both louvres
    part("frame")
    for s in (-1, 1):
        box((.020, .062, .432), (s * .412, 1.599, 1.271), "graphite", bevel=.004); box((.020, .450, .046), (s * .412, .983, 1.591), "graphite", bevel=.004)
    box((.804, .062, .018), (0, 1.599, 1.064), "graphite", bevel=.004)
    box((.804, .036, .046), (0, .776, 1.591), "graphite", bevel=.004); box((.844, .046, .016), (0, 1.578, 1.4765), "graphite", bevel=.004)
    box((.804, .014, .030), (0, 1.2185, 1.579), "graphite", bevel=.003)          # lip behind the roof louvre: no glow in the gap when it is closed
    screws([(x, .776, 1.6135) for x in (-.36, -.12, .12, .36)] + [(s * .412, y, 1.6135) for s in (-1, 1) for y in (.99, 1.19)], (0, 0, 1), .009)
    screws([(s * .412, 1.6295, z) for s in (-1, 1) for z in (1.09, 1.27, 1.45)], (0, 1, 0), .009)
    # louvres: the picture's own grilles, a closed plate behind them
    part("louvre_rear"); slats((0, 1.630, 1.272), .782, .374, 12, (0, 1, 0), (0, 0, 1), .030)
    box((.796, .004, .388), (0, 1.5985, 1.272), "graphite", bevel=0); rod((-.398, 1.6130, 1.468), (.398, 1.6130, 1.468), .0085, "steel", seg=12)
    part("louvre_roof")
    for s in (-1, 1): slats((s * .2, 1.0065, 1.612), .378, .390, 11, (0, 0, 1), (0, 1, 0), .024)
    box((.796, .404, .004), (0, 1.0065, 1.5855), "graphite", bevel=0); rod((-.398, .7985, 1.6000), (.398, .7985, 1.6000), .0085, "steel", seg=12)
def turret():
    part("turret"); ty = -.10
    disc((0, ty, 1.612), (0, 0, 1), .50, .05, "graphite", seg=80); ring_of(screw, (0, ty, 1.636), (0, 0, 1), .47, 28, r=.010); disc((0, ty, 1.655), (0, 0, 1), .43, .05, "rubber", seg=80)
    th = [(0, 1.68), (.30, 1.68), (.44, 1.80), (.42, 1.90), (.24, 2.07), (0, 2.08)]
    def tr(y, sw, z0, z1): return [V(x * sw, y, z0 + (z - 1.68) / .40 * (z1 - z0)) for x, z in mirror(th)]
    core = SC.hull([tr(-.62, .55, 1.74, 1.96), tr(-.30, .97, 1.685, 2.06), tr(.50, .97, 1.685, 2.06), tr(.80, .72, 1.75, 2.00)], "carbon", 0)
    cut(core, bit((.21, .60, .20), (0, -.60, 1.86)), bevel=.006)
    for s in (-1, 1):
        L = "L" if s > 0 else "R"; a, b = V(s * .452, -.30, 1.815), V(s * .452, .50, 1.815); c = V(s * .262, -.30, 2.075); o, u = (b, a - b) if s < 0 else (a, b - a)
        tiles(lambda i, j: f"turret_{L}_1", o, u, c - a, 3, 1, t=.05, crack={(0, 0)} if s < 0 else (), seed=20 + s)
        part(f"turret_{L}_2")
        q = [V(s * .130, -.660, 1.750), V(s * .250, -.640, 1.800), V(s * .425, -.330, 1.800), V(s * .400, -.330, 1.93), V(s * .240, -.62, 1.93), V(s * .130, -.645, 1.965)]
        n = V(s * .80, -.60, .10).normalized(); SC.hull([[p for p in q], [p + n * .045 for p in q]], "tile", .005); screw(V(s * .335, -.475, 1.865) + n * .046, n, .010)
        part("turret"); box((.012, .36, .060), (s * .436, .10, 1.745), "graphite", rot=(0, s * 38, 0), bevel=.003)
        part("launcher")
        for k in range(3):
            d = V(s * .85, -.35, .45).normalized(); p = V(s * .36, .60 + k * .072, 1.86 + k * .004)
            b_ = kit.rod(p, p + d * .13, .031, "graphite", seg=28); cut(b_, kit.rod(p + d * .04, p + d * .2, .024, "graphite", seg=28), bevel=.002)
        box((.05, .25, .09), (s * .345, .67, 1.845), "graphite", rot=(0, s * -20, 0), bevel=.006)
    part("turret"); grille((0, .805, 1.88), .40, .15, 6, normal=(0, 1, .0), depth=.03)
    box((.12, .20, .062), (.250, -.16, 2.069), "graphite", bevel=.004)                # foot under the sight
    part("gun"); z = 1.86
    actuator((-.15, -.40, z), (-1, 0, 0), .075, .07, body="graphite", fins=False); actuator((.15, -.40, z), (1, 0, 0), .075, .07, body="graphite", fins=False)
    pod((0, -.22, z), (0, -.98, z), [(0, .085, .095, .35), (.6, .085, .098, .35), (1, .066, .080, .35)], "shell2", gaps=(.52, .80), core="graphite", bevel=.005)
    part("barrel")
    for s in (-1, 1):
        beam((s * .036, -.95, z), (s * .030, -2.42, z), (.026, .105), (.022, .080), "graphite", bevel=.004); beam((s * .0205, -.95, z), (s * .0185, -2.44, z), (.006, .046), (.006, .040), "copper", bevel=.001)
    for i in range(9):
        y = -1.06 - i * .150; h = .072 - i * .0017; b_ = pod((0, y + .024, z), (0, y - .024, z), [(0, .062, h, .35), (1, .062, h, .35)], "anodized", bevel=0); cut(b_, bit((.030, .2, .056), (0, y, z)), bevel=.003)
        for s in (-1, 1):
            for e in (.030, -.030): screw((s * .062, y, z + e), (s, 0, 0), .007)
    for s in (-1, 1): rod((s * .045, -.98, z + .082), (s * .038, -2.26, z + .066), .010, "cablejacket", seg=14)
    m = pod((0, -2.36, z), (0, -2.50, z), [(0, .058, .062, .4), (.3, .068, .074, .4), (1, .064, .070, .4)], "graphite", bevel=0); cut(m, bit((.030, .4, .048), (0, -2.45, z)), bevel=.004)
    part("sight")
    SC.hull([[V(.27 + x * .085, y, 2.10 + zz * h) for x, zz in ((-1, 0), (1, 0), (1, .7), (.75, 1), (-.75, 1), (-1, .7))] for y, h in ((-.34, .15), (-.10, .17), (.02, .13))], "shell2", .006, [slab("y", -.17, .004)], core="graphite")
    box((.135, .010, .095), (.27, -.342, 2.182), "glass", bevel=.004); optic((.24, -.350, 2.185), (0, -1, 0), .032, depth=.03); optic((.305, -.350, 2.185), (0, -1, 0), .020, depth=.03)
    part("mast")
    lathe([(.06, 0), (.06, .02), (.035, .05), (.030, .24)], (-.10, .42, 2.07), (0, 0, 1), "graphite", seg=40); drum_sensor((-.10, .42, 2.30), .095, .15)
    loom([(-.05, .50, 2.07), (-.045, .48, 2.16), (-.075, .455, 2.28)], n=3, r=.006, spread=.006)
    for x, h in ((.30, .52), (-.32, .46)):
        lathe([(.024, 0), (.024, .03), (.014, .06), (.010, .14)], (x, .62, 2.0), (0, 0, 1), "polymer", seg=20); rod((x, .62, 2.12), (x, .63, 2.10 + h), .005, "polymer", seg=10)
    beam((-.336, .62, 2.022), (.316, .62, 2.022), (.036, .030), (.036, .030), "graphite", bevel=.004); beam((-.10, .39, 2.074), (-.10, .625, 2.032), (.13, .022), (.10, .022), "graphite", bevel=.004)
    # the lamp ring sits in front of the black glass
    lathe([(.0926, .066), (.0945, .068), (.0945, .082), (.0926, .084)], (-.10, .42, 2.30), (0, 0, 1), "lamp_ring", seg=56, angle=80)
BACK = .012                                                        # the side plates of the nose float this far off the hull
KEEP = [None]                                                      # the real cut, for the two recesses
def build():
    SC.stencil = stencil; KEEP[0] = KEEP[0] or R.cut
    hull_piece(); turret(); radiator()
    leg("F", -1.02, -1); leg("M", .02, .45)
    for k, y, l in (("F", -1.02, -1), ("M", .02, .45), ("B", 1.06, 1)): hoses(k, y, l, int(y * 10) + 9)
    for n in ("drop", "tmp"):
        if n in kit.S.parts:
            for o in list(kit.S.parts[n]["objs"]): bpy.data.objects.remove(o)
            kit.S.parts[n]["objs"].clear()
NEED = ["hull", "frame", "louvre_rear", "louvre_roof", "rad", "bellows", "turret", "launcher", "gun", "barrel", "sight", "mast", "wheel"] + [f"side_{s}_{i}" for s in "LR" for i in(1, 2, 3)] + ["front_1", "front_2"] + [f"turret_{s}_{i}" for s in "LR" for i in(1, 2)] \
     + [p + k for k in "FM" for p in("arm", "shin", "steer", "ram")] + [p + k for k in "FMB" for p in("harm", "hshin")]
COPIES = dict(wheel=6, rad=2, bellows=6, armF=4, shinF=4, steerF=4, ramF=4, armM=2, shinM=2, steerM=2, ramM=2, harmF=2, hshinF=2, harmM=2, hshinM=2, harmB=2, hshinB=2)
