"""SKUA: four-motor gunship. Flies on three, falls on two."""
from rk import *
from rk import _swap as rk_swap
from r_gannet import cords, graft, optic, trail, _petal

M = {"FL": V(.98, -.80, .02), "FR": V(-.98, -.80, .02), "RL": V(.98, .84, .22), "RR": V(-.98, .84, .22)}   # the rear pair rides higher, out of the wash of the front pair
ROT = .455                                      # rotor radius
DROP = .085                                     # the motors hang this much lower than the stator hub, clear of the armoured rings
HALF = [(0, -.135), (.15, -.135), (.285, -.045), (.30, .005), (.215, .115), (.095, .160), (0, .160)]


def _body():
    part("body")
    st = [(-.86, .30, .22, -.035), (-.80, .42, .38, -.030), (-.52, .80, .80, -.012), (-.20, 1.0, 1.0, 0), (.26, 1.0, 1.0, 0), (.58, .82, .84, .01), (.76, .60, .56, .02), (.80, .52, .46, .02)]
    rings = [[V(p.x, p.y, p.z + dz) for p in outline(HALF, y, sx, sz)] for y, sx, sz, dz in st]
    cuts = [bit((2, .52, .034), (0, -.66, -.030)), slab("y", -.36, .005), slab("y", .12, .005), slab("y", .50, .005),
            bit((.005, .62, .3), (.118, -.12, .20)), bit((.005, .62, .3), (-.118, -.12, .20)),
            bit((.44, .30, .30), (0, .30, .235))]
    hull(rings, "shell", .006, cuts, core="glass", inset=.010, seg=3)
    # nose: three lenses behind the glass strip, chin intake
    for x in (-.060, 0, .060):
        optic((x, -.858, -.032), -Y, .0125, depth=.03)
    # rear deck: dark radiator spine between two raised slate shoulders
    prism([(.15, .080), (.45, .080), (.45, .118), (.42, .135), (.17, .148), (.15, .135)], .40, "graphite", bevel=.004)
    louvres((0, .30, .150), V(0, .06, 1), Y, .16, .22, 9, depth=.02)
    for s in (-1, 1):
        hull([[V(s * a, y, z) for a, z in ((.105, .118 + q), (.215, .080 + q * .6), (.222, .102 + q), (.200, .124 + q * 1.4), (.118, .150 + q * 1.8))] for y, q in ((.10, -.004), (.16, .008), (.40, .008), (.52, -.022))],
             "slate", .004, [slab("y", .27, .004)], core="graphite", inset=.005)
        screws([(s * .165, y, .158 - abs(y - .27) * .03) for y in (.18, .36)], (s * .25, 0, 1), .0060)
        # flank: intake, access panel, marks
        n = V(s * .80, 0, -.60).normalized()
        louvres(V(s * .222, -.02, -.090), n, V(s * .6, 0, .8), .26, .060, 4, depth=.022)
        nt = V(s * .79, 0, .61).normalized()
        ticks(V(s * .262, -.26, .056) + nt * .001, nt, V(-s * .6, 0, .8), 3, .010, .040, .010, slant=-s * .5)
        screws([V(s * .205, y, .122) for y in (-.32, -.16, .06)], V(s * .45, 0, 1), .0055)
        screws([V(s * .150, y, .137) for y in (-.32, .06)], V(s * .36, 0, 1), .0055)
        # tail fins
        a, b = V(s * .130, .60, .10), V(s * .285, .90, .40)
        hull([[a + V(0, -.12, 0), a + V(s * .012, 0, 0), a + V(0, .16, -.005), a + V(-s * .012, 0, 0)], [b + V(0, -.055, 0), b + V(s * .005, 0, 0), b + V(0, .065, 0), b + V(-s * .005, 0, 0)]],
             "slate", .002, [kit.box((.6, .5, .004), a.lerp(b, .62), "slate", rot=(-10, s * -20, 0), bevel=0)], core="graphite", inset=.002)
        beam(a - V(0, .10, .02), a + V(0, .15, -.02), (.044, .05), (.040, .04), "graphite", bevel=.004)
    # stern: exhaust louvres and status lamp
    louvres((0, .806, .022), Y, Z, .20, .075, 5, depth=.03)
    for s in (-1, 1):
        led((s * .135, .803, .02), Y, "led_red", .005)
    disc((0, -.02, .166), Z, .030, .012, "polymer")
    aerial((.05, .56, .125), .20, (0, .05))
    # belly: battery tray with two latches
    prism([(.10, -.130), (.14, -.168), (.50, -.160), (.58, -.115)], .30, "shell2", bevel=.005)
    for s in (-1, 1):
        box((.040, .016, .018), (s * .10, .115, -.152), "alu", bevel=.003)
    screws([(s * .12, y, -.166) for s in (-1, 1) for y in (.20, .32, .44)], -Z, .006)


def _missiles(s):
    part("part_missiles_" + ("L" if s > 0 else "R"), (s * .40, .0, -.05), "body")
    c = V(s * .405, .0, -.055)
    beam(V(s * .24, .0, -.02), V(s * .36, .0, -.035), (.16, .034), (.13, .030), "graphite", up=Z, bevel=.004)
    holes = [kit.rod(c + V(a * .0365, -.2, b * .0365), c + V(a * .0365, -.6, b * .0365), .0285, "shell", seg=40) for a in (-1, 1) for b in (-1, 1)]
    limb(c + Y * .25, c - Y * .255, [(0, .048, .046, .35), (.10, .076, .076, .28), (.93, .080, .080, .26), (1, .072, .072, .26)], "shell", gaps=(.22, .86), cuts=holes, core=None, bevel=.004)
    core = limb(c + Y * .235, c - Y * .235, [(0, .040, .040, .35), (.10, .068, .068, .28), (1, .070, .070, .26)], "graphite", core=None, bevel=0)
    cut(core, *[kit.rod(c + V(a * .0365, -.02, b * .0365), c + V(a * .0365, -.6, b * .0365), .0280, "shell", seg=40) for a in (-1, 1) for b in (-1, 1)], bevel=0)
    for a in (-1, 1):
        for b in (-1, 1):
            q = c + V(a * .0365, 0, b * .0365)
            full_ring(q - Y * .254, -Y, [(.0245, -.10), (.0245, .002), (.0265, .005), (.0295, .004), (.0295, -.10)], "gunmetal", seg=40)
            lathe([(.0215, 0), (.0215, .060), (.0195, .078), (.013, .094), (.005, .102), (0, .103)], q - Y * .135, -Y, "nose", seg=32, angle=40)
    n = V(s, 0, 0)
    screws([c + V(s * .078, y, z) for y in (-.155, .06) for z in (-.045, .045)], n, .0055)
    ticks(c + V(s * .0785, -.05, 0), n, Z, 3, .010, .036, .009, slant=.4)


def _pod(k, c):
    s, f = (1 if c.x > 0 else -1), (-1 if c.y < 0 else 1)
    root = V(s * .235, -.27 if f < 0 else .28, .010)
    flat = V(c.x - root.x, c.y - root.y, 0).normalized()
    tip = c - flat * .54
    d = (tip - root).normalized()
    part("arm_" + k, root, "body")
    # boom: clamp collar, tapered shell over a carbon spar, cooling block with fins
    rod(root - d * .06, root + d * .05, .070, "graphite", seg=40)
    for i in range(5):
        torus(root + d * (.052 + i * .011), d, .064, .0055, "rubber", seg=40, rseg=8)
    rod(root, tip + d * .03, .032, "carbon", seg=28)
    limb(root + d * .11, tip + d * .02, [(0, .060, .050, .55), (.12, .078, .060, .55), (.80, .056, .044, .55), (1, .046, .034, .55)], "shell", gaps=(.30, .72), bevel=.005)
    side = d.cross(Z).normalized()
    nu = side.cross(d).normalized()
    q = root + d * .33
    for o in (-1, 1):
        screws([(root + d * .11).lerp(tip + d * .02, t) + side * o * .028 + nu * h for t, h in ((.20, .0575), (.62, .0475))], nu, .0055)
    box_c = root + d * .29 - Z * .060
    beam(box_c - d * .085, box_c + d * .085, (.082, .026), (.082, .026), "anodized", bevel=.003)
    for i in range(9):
        e = box_c + d * (-.072 + i * .018) - Z * .020
        beam(e - side * .037, e + side * .037, (.005, .026), (.005, .026), "anodized", bevel=0)
    loom([root + d * .02 - Z * .055 + side * .03, root + d * .12 - Z * .075 + side * .045, root + d * .26 - Z * .070 + side * .050, root + d * .37 - Z * .058 + side * .030, tip + flat * .06 - Z * .042 + side * .02], n=3, r=.0055, spread=.006, seed=len(k) + int(c.x * 7))
    # ring: carbon hoop, armoured cowl on the outside
    part("ring_" + k, c, "arm_" + k)
    full_ring(c, Z, [(.478, -.050), (.492, -.058), (.512, -.050), (.518, .030), (.508, .052), (.490, .058), (.474, .046), (.470, 0)], "carbon", seg=128)
    a0 = DEG(math.atan2(d.y, d.x))

    def swell(t, r, h):                          # thick and high at the shoulder, thin where it ends
        e = max(0., math.sin(math.pi * min(1, max(0, t)))) ** .7
        return (.500 + (r - .500) * (.35 + .80 * e), h * (.50 + .62 * e) + .004)
    arc_shell(c, Z, [(.500, -.070), (.522, -.092), (.566, -.050), (.590, .010), (.570, .058), (.520, .098), (.500, .086), (.512, .0)], a0 - 104, a0 + 104, "shell", seg=60, bevel=.0035, core="graphite", inset=.008,
              gaps=(a0 - 58, a0 + 58), gap=.007, shape=swell)
    u = d.copy()
    u.z = 0
    u.normalize()
    w = Z.cross(u)
    # slate shoulder cap with two marks, bolts along the lip
    hull([[c + u * (.592 + q) + w * (o * wd) + Z * zz for o in (-1, 1)] + [c + u * (.606 + q) + w * (o * wd * .8) + Z * zz for o in (1, -1)] for zz, wd, q in ((-.052, .080, -.022), (.012, .115, .0), (.062, .090, -.022))], "slate", .003)
    for o in (-1, 1):
        tick(c + u * .6045 + w * o * .030 + Z * .010, u, Z, .012, .046, "markpale", slant=.5)
    for o in (-84, -38, 38, 84):
        a = RAD(a0 + o)
        q = V(math.cos(a), math.sin(a), 0)
        e = math.sin(math.pi * (o + 104) / 208) ** .7
        screws([c + q * (.500 + .046 * (.35 + .8 * e)) + Z * (.080 * (.50 + .62 * e))], (q * .75 + Z).normalized(), .0060)
    beam(c - flat * .57 - Z * .004, c - flat * .468 - Z * .004, (.15, .075), (.13, .060), "graphite", bevel=.006)
    # stator arms carry the motor below the disc
    for i in range(3):
        a = RAD(a0 + 180 + 120 * i)
        u = V(math.cos(a), math.sin(a), 0)
        beam(c + u * .06 - Z * (.080 + DROP * .7), c + u * .476 - Z * .025, (.018, .070), (.012, .046), "carbon", bevel=.004)
    m = c - Z * DROP
    part("motor_" + k, m - Z * .10, "ring_" + k)
    motor(m - Z * .110, Z, .118, .150, fins=20)
    lathe([(.112, 0), (.108, -.020), (.080, -.055), (.040, -.074), (0, -.078)], m - Z * .186, Z, "shell2", seg=56)
    ring_of(screw, m - Z * .212, -Z, .094, 6, r=.0055)
    lathe([(.030, 0), (.030, .045 + DROP), (.050, .050 + DROP), (.050, .058 + DROP)], m - Z * .040, Z, "steel", seg=32)
    part("rotor_" + k, c, "ring_" + k)
    blades(c + Z * .022, ROT, 5, chord=.21, sweep=.34, pitch=.42, cw=s * f)
    lathe([(.070, -.020), (.078, -.012), (.078, .026), (.060, .046), (.026, .060), (0, .062)], c + Z * .008, Z, "graphite", seg=48)
    ring_of(screw, c + Z * .036, Z, .064, 5, r=.0055)


G = V(0, -.16, -.235)                           # gun pivot


def _gun():
    part("gun_yaw", (0, -.12, -.15), "body")
    disc((0, -.12, -.146), Z, .150, .024, "graphite", seg=72)
    ring_of(screw, (0, -.12, -.160), -Z, .136, 16, r=.0048)
    disc((0, -.12, -.166), Z, .118, .022, "rubber", seg=64)
    for s in (-1, 1):
        prism([(-.215, -.170), (-.030, -.170), (-.055, -.225), (-.105, -.285), (-.205, -.285), (-.232, -.235)], .026, "shell2", at=s * .104, bevel=.004)
        disc((s * .122, G.y, G.z), X, .036, .014, "graphite")
        ring_of(screw, (s * .130, G.y, G.z), X * s, .024, 5, r=.0040)
    part("gun", G, "gun_yaw")
    limb(G + Y * .20, G - Y * .20, [(0, .056, .056, .5), (.15, .078, .078, .45), (.85, .078, .074, .45), (1, .060, .060, .5)], "graphite", bevel=.005)
    limb(G - Y * .175, G - Y * .56, [(0, .058, .068, .45), (.22, .070, .080, .45), (.85, .052, .062, .45), (1, .044, .052, .45)], "shell", gaps=(.40, .78), bevel=.004)
    for s in (-1, 1):
        for i in range(4):
            box((.004, .040, .012), G + V(s * .0655, -.345 - i * .001, -.030 + i * .020), "graphite", bevel=.001)
        barrel(G + V(s * .026, -.54, .004), -Y, .54, .0195, bore=.0125, material="gunmetal", brake=True)
        rod(G + V(s * .026, -.56, -.034), G + V(s * .026, -.822, -.034), .0085, "steel", seg=20)
    for y, w_ in ((-.62, .052), (-.80, .046)):
        beam(G + V(0, y, -.012), G + V(0, y - .034, -.012), (.108, w_ + .032), (.108, w_ + .032), "graphite", bevel=.005)
        screws([G + V(o * .046, y - .017, -.012 + (w_ + .032) / 2) for o in (-1, 1)], Z, .0050)
    # sight beside the gun: lamp and camera in one hood
    limb(G + V(.126, .02, -.012), G + V(.126, -.24, -.012), [(0, .022, .034, .5), (.2, .034, .046, .5), (1, .036, .050, .45)], "shell", bevel=.004)
    eye(G + V(.126, -.244, .010), -Y, .0165)
    optic(G + V(.126, -.246, -.034), -Y, .013, depth=.02)
    beam(G + V(.06, -.04, -.01), G + V(.10, -.04, -.01), (.06, .05), (.06, .05), "graphite", bevel=.003)
    # flexible feed chute from the tray to the breech
    P = [V(-.05, .13, -.150), V(-.085, .07, -.205), V(-.092, .0, -.262), V(-.080, -.07, -.280), V(-.055, -.12, -.262)]
    pts = []
    for i in range(34):
        t = i / 33 * (len(P) - 1)
        a = min(len(P) - 2, int(t))
        p0, p1, p2, p3 = P[max(0, a - 1)], P[a], P[a + 1], P[min(len(P) - 1, a + 2)]
        w = t - a
        pts.append(.5 * ((2 * p1) + (p2 - p0) * w + (2 * p0 - 5 * p1 + 4 * p2 - p3) * w * w + (3 * p1 - p0 - 3 * p2 + p3) * w ** 3))
    for p, q in zip(pts, pts[1:]):
        beam(p, p + (q - p) * .72, (.060, .024), (.060, .024), "gunmetal", up=X, bevel=.0012)


def _mask():
    """Slate nose armour: two plates with a ridge between them, so the nose reads as armour and not as a cockpit."""
    st = [(-.815, .42, .38, -.030), (-.70, .56, .54, -.025), (-.52, .80, .80, -.012), (-.30, .94, .94, -.003)]
    for s in (-1, 1):
        rings = []
        for y, sx, sz, dz in st:
            q = [V(s * x * sx, y, z * sz + dz) for x, z in ((.050, .160), (.095, .160), (.215, .115), (.262, .052))]
            n = [V(s * .05, 0, 1), V(s * .28, 0, .96), V(s * .62, 0, .78), V(s * .8, 0, .6)]
            rings.append([p + u * .013 for p, u in zip(q, n)] + [p - u * .006 for p, u in zip(q[::-1], n[::-1])])
        hull(rings, "slate", .0025, [slab("y", -.605, .006), slab("y", -.440, .006), bit((.075, .012, .5), (s * .10, -.36, .1)), bit((.075, .012, .5), (s * .10, -.385, .1)), bit((.075, .012, .5), (s * .10, -.335, .1))], core="graphite", inset=.003)
        screws([V(s * .115, -.55, .137), V(s * .150, -.48, .140)], V(s * .4, 0, 1), .0055)
    hull([[V(x * k, y, z) for x, z in ((-.026, z0 - .02), (.026, z0 - .02), (.014, z0 + h), (-.014, z0 + h))] for y, z0, h, k in ((-.80, .030, .012, .5), (-.62, .096, .034, 1.), (-.34, .150, .032, 1.), (-.24, .158, .010, .7))], "graphite", .002)


def build():
    _body()
    _mask()
    for k, c in M.items():
        _pod(k, c)
    _gun()
    for s in (-1, 1):
        _missiles(s)


def fly(P, lost=()):
    for s in "LR":
        ob = P["part_missiles_" + s]
        ob.scale = (1.42, 1.42, 1.42)
    """Hover: rotors blurred, gun tracking down and to one side."""
    for k, c in M.items():
        if k in lost:
            continue
        spin(P, "rotor_" + k, Z, 24 * (1 if c.x * c.y > 0 else -1), phase=17 * len(k) + c.x * 40 + c.y * 25)
    pose(P, "gun_yaw", (0, 0, 14))
    pose(P, "gun", (9, 0, 0))
    pose(P, "body", (4, 3, 0))


SAVED = {}


def _mend(P):
    """Undoes _wreck: anim.py runs through the whole move once to frame it, and then starts again from the whole machine."""
    if SAVED:
        for n, (me, kids) in SAVED.items():
            P[n].data = me
            for o in list(P[n].children):
                if o not in kids:
                    D.objects.remove(o)
        SAVED.clear()


def snap(P, name, c, axis, ends, prof, seed=1, n=16, jag=.030, curl=.014, deep=None, liner=0., ribs="alu"):
    """Breaks a ring open between two angles (degrees). ends: (a0, a1). prof(a) gives the outline of the cowl there as (radius, height) points.
    Every plate fails on its own line and is peeled outward; inner layers stick out (deep: {material: metres}), the hoop called "liner" bends out of line,
    and a former and a few stringers stand bare in the wound."""
    ob, piv = P[name], PIV[name]
    c0, ax = Vector(c), Vector(axis).normalized()
    ref = (X - ax * X.dot(ax)).normalized()
    yy = ax.cross(ref)
    u_ = lambda a: ref * math.cos(RAD(a)) + yy * math.sin(RAD(a))  # noqa: E731
    loc = c0 - piv
    r = random.Random(seed)
    deep = deep or {}
    off = [deep.get(m.name.split(".")[0], 0.) for m in ob.data.materials]
    a0, a1 = ends
    out = []
    spoke = min(p[0] for p in prof(a0)) * .8

    def keep(b0, b1, mats=None):                    # the ring between two angles less than 180 apart, going up
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        if mats is not None:
            far = lambda f: (lambda w: (w - ax * w.dot(ax)).length)(f.calc_center_median() - loc)  # noqa: E731
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if off[f.material_index] != mats or .07 < far(f) < spoke], context="FACES")     # the spokes in the gap went with it
        for no in (-ax.cross(u_(b0)), ax.cross(u_(b1))):
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=loc, plane_no=no, clear_outer=True)
        return bm
    back = 30
    m = (a1 + back + a0 - back + 360) / 2
    out += [keep(a1 + back, m), keep(m, a0 - back + 360)]
    grafts = []
    for a, sg in ((a0, 1), (a1, -1)):
        u = u_(a)
        t = ax.cross(u) * sg                        # the way the broken end points
        pr = prof(a)
        rm, zm = sum(p[0] for p in pr) / len(pr), sum(p[1] for p in pr) / len(pr)
        mid = loc + u * rm + ax * zm
        for o in sorted(set(off)):
            k = max(7, n // 2) if o else n          # hoops and cores break in bigger pieces than sheet metal
            lean = r.uniform(-.5, .5), r.uniform(-.5, .5)
            for i in range(k):
                b0, b1 = (2 * math.pi * (i + (r.uniform(-.0, .0))) / k, 2 * math.pi * (i + 1) / k)
                w0, w1 = u * math.cos(b0) + ax * math.sin(b0), u * math.cos(b1) + ax * math.sin(b1)
                wm = (w0 + w1).normalized()
                hit = r.uniform(-1, 1) * (1.5 if r.random() < .35 else .6) + lean[0] * wm.dot(u) + lean[1] * wm.dot(ax)
                q = mid + t * (o + jag * hit * (.55 if o else 1.))
                sl = (t + (w1 - w0).normalized() * r.choice((-1, 1)) * (r.uniform(.1, .6) if o else r.uniform(.15, 1.25)) + wm * r.uniform(-.3, .3)).normalized()
                bm = keep(a - back, a + 60, o) if sg > 0 else keep(a - 60, a + back, o)
                fl = t.cross(w1 - w0).dot(wm)       # which side of a wedge plane is inside
                n0, n1 = t.cross(w0), t.cross(w1)
                if n0.dot(wm) > 0:
                    n0 = -n0
                if n1.dot(wm) > 0:
                    n1 = -n1
                w = curl * 2.4
                for co, no in ((mid, -(n0 * -1)), (mid, -(n1 * -1)), (q, sl)):
                    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=co, plane_no=no, clear_outer=True)
                for h in (.3, .65, 1.):
                    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=q - t * w * h, plane_no=sl)
                pet = r.uniform(-.35, 1.2) if o == 0 else 0.
                for v in bm.verts:
                    h = min(1., max(0., 1 + (v.co - q).dot(sl) / w))
                    if h > 0:
                        e = (v.co - mid) - t * (v.co - mid).dot(t)
                        if e.length > 1e-4:
                            v.co += e.normalized() * curl * pet * h * h
                    h = (v.co - mid).dot(t) + .03
                    if o and h > 0:                  # the bare hoop is dragged inward and down
                        v.co += (-u * .8 - ax * .6) * min(.05, h * h * 5. * liner)
                out.append(bm)
        # former: the section of the cowl as a pierced plate, knocked askew
        def ring(k, d, tip):
            res = []
            for rr, zz in pr:
                p = u * ((rr - rm) * k) + ax * ((zz - zm) * k)
                res.append(c0 + u * rm + ax * zm + p + t * (d + tip[0] * p.dot(u) + tip[1] * p.dot(ax)))
            return res
        bm = bmesh.new()
        for d, tip in ((-.030, (.25, -.10)), (.030, (.55 * sg, .45))):
            A = [[bm.verts.new(p) for p in ring(k, d + e, tip)] for k, e in ((.86, 0), (.52, 0), (.52, .006), (.86, .006))]
            for i in range(len(pr)):
                if d > 0 and i in (2, 3):            # the outer former has lost a piece
                    continue
                j = (i + 1) % len(pr)
                for p, q in zip(A, A[1:] + A[:1]):
                    bm.faces.new((p[i], p[j], q[j], q[i]))
        # stringers run through the formers and end bent, each at its own length
        for i, (rr, zz) in enumerate(pr[::2] + pr[1:2]):
            p0 = c0 + u * (rm + (rr - rm) * .80) + ax * (zm + (zz - zm) * .80)
            e = ((p0 - c0) - t * (p0 - c0).dot(t) - u * rm - ax * zm).normalized()
            s_ = t.cross(e)
            L, bd, tw = r.uniform(.05, .125), r.uniform(-.8, 1.1), r.uniform(-.4, .4)
            rows = []
            for j in range(6):
                h = -.05 + (L + .05) * j / 5
                g = max(0., h) / .10
                p = p0 + t * h + (e * bd * .035 + s_ * tw * .03) * g * g
                ss = (s_ + e * tw * g).normalized()
                ww = .008 * (1 - .35 * (j == 5))
                z_ = .008 * r.uniform(-1, 1) if j == 5 else 0
                rows.append([bm.verts.new(p + ss * x_ * ww + e * y_ * .0016 + t * z_ * x_) for x_, y_ in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
            for p, q in zip(rows, rows[1:]):
                for j in range(4):
                    bm.faces.new((p[j], p[(j + 1) % 4], q[(j + 1) % 4], q[j]))
            bm.faces.new(rows[0])
            bm.faces.new(rows[-1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        grafts.append(bm)
    rk_swap(ob, out)
    for bm in grafts:
        graft(P, name, bm, (ribs,))


def cowl(a):
    """Outline of the armoured cowl of the right front ring at the angle a, as built in _pod."""
    c = M["FR"]
    root = V(-.235, -.27, .010)
    a0 = DEG(math.atan2(c.y - root.y, c.x - root.x)) % 360
    e = max(0., math.sin(math.pi * min(1, max(0, (a - a0 + 104) / 208)))) ** .7
    return [(.500 + (r - .500) * (.35 + .80 * e), h * (.50 + .62 * e) + .004) for r, h in [(.500, -.070), (.522, -.092), (.566, -.050), (.590, .010), (.570, .058), (.520, .098), (.500, .086), (.512, .0)]]


def _wreck(P):
    """What the hit did to the right front motor: a quarter of the ring gone, blades snapped, cables out."""
    if SAVED:
        return
    for n in ("motor_FR", "ring_FR", "rotor_FR", "arm_FR"):
        SAVED[n] = (P[n].data, list(P[n].children))
        P[n].data = P[n].data.copy()
    c = M["FR"]
    a0, a1 = 197, 287
    snap(P, "ring_FR", c, Z, (a0, a1), cowl, seed=4, deep={"graphite": .016, "carbon": .050}, liner=1.)
    # two long tongues of skin, peeled back
    for a, sg, k, h, w, L, cu, sd in ((a0, 1, 1., .035, .070, .10, 100, 2), (a1, -1, 1., -.020, .075, .115, 82, 7), (a1, -1, .93, .075, .055, .07, 60, 11)):
        u = V(math.cos(RAD(a)), math.sin(RAD(a)), 0)
        R_ = max(p[0] for p in cowl(a))
        _petal(P, "ring_FR", c + u * (R_ * k - .004) + Z * h, Z.cross(u) * sg, (u + Z * h * 9).normalized(), w, L, cu, sd, "shell", weld=True)
    bite(P, "rotor_FR", c, Z, 80, 215, seed=6)
    bend(P, "ring_FR", c + V(.05, -.36, 0), V(.35, -1, 0), 22, V(1, .35, 0), .20)
    burn(P, ["motor_FR", "ring_FR", "rotor_FR", "arm_FR"], c + V(-.24, -.08, -.03 - DROP * .5), .52)
    cords(P, "ring_FR", c + V(-.50, -.14, 0), V(.29, -.96, -.1), 7, .28, .0052, 3, .030)
    cords(P, "motor_FR", c - Z * (.12 + DROP) + V(-.09, -.07, 0), V(-.75, -.6, .15), 6, .24, .0056, 5, .022, 1.2)


def hurt(P):
    """One motor shot out: it hangs on three, leaning into the hole and slowly turning."""
    fly(P, lost=("FR",))
    pose(P, "body", (4, 16, -20))
    pose(P, "arm_FR", (0, 6, 0))
    _wreck(P)
    pose(P, "rotor_FR", (9, -7, 20), (0, 0, -.02))
    trail(world(P, "motor_FR", (0, 0, .10)), (.10, .30, 1), 1.9, .085, .46, (.20, .95, 0), 46., 4.)


def move(P, t):
    """Hover and track, lose the right front motor at 1.3 s, sag into the hole, catch itself on three, start to turn."""
    hit = 1.3
    if t < hit:
        _mend(P)
    fly(P, lost=("FR",) if t >= hit else ())
    for k, c in M.items():
        if k == "FR" and t >= hit:
            if P["rotor_FR"].animation_data:
                P["rotor_FR"].animation_data_clear()
            _wreck(P)
            P["rotor_FR"].rotation_mode = "XYZ"
            pose(P, "rotor_FR", (0, 0, 500 * (1 - math.exp(-(t - hit) * 1.8))))
        else:
            spin(P, "rotor_" + k, Z, 24 * (1 if c.x * c.y > 0 else -1), t * 24 * 96 * (1 if c.x * c.y > 0 else -1))
    a = spring(t - hit, .9, 2.6)
    e = max(0., t - hit)
    drop = .55 * (1 - math.exp(-2.2 * e)) - .18 * ease(.5, 1.6, e)
    pose(P, "body", (5 + 1.2 * math.sin(t * 2.1) - 6 * a, 1.5 * math.sin(t * 1.7 + 1) + 13 * a, 4 * math.sin(t * .9) - 34 * e * ease(0, .8, e)), (.05 * math.sin(t * 1.3) - .10 * a, 0, .05 * math.sin(t * 1.9) - drop))
    pose(P, "gun_yaw", (0, 0, 14 + 16 * math.sin(t * 1.4) + 20 * a))
    pose(P, "gun", (9 + 5 * math.sin(t * 1.1) - 4 * a, 0, 0))


SPEC = dict(floating=True, scale=.8, view=(-.50, -1, .16), view_hurt=(-.72, -1, .34), size=2.9, ground=-3.2, pose=fly, hurt=hurt, move=move, anim=dict(replay=1))
