"""Style C: sealed near-future composite machines. Matt ceramic and graphite shells over a carbon structure."""
import math
import random

import bmesh

import kit
import real as R
from real import *  # noqa: F401,F403

paint("shell", "#B4B3AA", under="#3A3B3B", rough=.52, wear=.5, dust=.36, streak=.5, grain=.0012, bump=.03, rv=.12)
paint("shell2", "#A3A298", under="#3A3B3B", rough=.58, wear=.7, dust=.4, streak=.6, grain=.0012, bump=.04, rv=.14)
paint("graphite", "#2E3032", under="#5A5D5F", rough=.5, wear=.5, dust=.22, streak=.3, grain=.0012, bump=.04, rv=.12)
paint("tile", "#A9A79B", under="#57534B", rough=.66, wear=.8, dust=.7, streak=.65, grain=.004, bump=.09, rv=.16)
paint("grip", "#232426", under="#3A3B3C", rough=.72, wear=.2, dust=.18, streak=0, grain=.0011, bump=.5, rv=.08)
paint("mark", "#3B3D3E", under="#A3A298", rough=.6, wear=.3, dust=.3, streak=.2)
paint("coil", "#4E3528", under="#7A5038", rough=.5, metal=.8, wear=.3, dust=.6, streak=.4)


# ------------------------------------------------------------------------------------------------ local helpers
def hull(rings, material, bevel=.005, cuts=(), core=None, inset=.010, seg=2):
    """Solid through rings of points. cuts are thin boxes that open panel gaps; core shows through them."""
    def build(rr, m):
        bm = bmesh.new()
        vs = [[bm.verts.new(p) for p in r] for r in rr]
        n = len(vs[0])
        bm.faces.new(vs[0])
        bm.faces.new(vs[-1])
        for a, b in zip(vs, vs[1:]):
            for i in range(n):
                j = (i + 1) % n
                bm.faces.new((a[i], a[j], b[j], b[i]))
        return kit._finish(bm, m)
    rings = [[Vector(p) for p in r] for r in rings]
    if core:
        cs = [sum(r, Vector()) / len(r) for r in rings]
        inner = []
        for k, r in enumerate(rings):
            c = cs[k]
            shift = Vector()
            if k == 0:
                shift = (cs[1] - cs[0]).normalized() * inset
            if k == len(rings) - 1:
                shift = (cs[-2] - cs[-1]).normalized() * inset
            inner.append([c + (p - c) * max(.2, 1 - inset / max((p - c).length, 1e-4) * 1.25) + shift for p in r])
        finish(build(inner, core), .002)
    ob = build(rings, material)
    if cuts:
        cut(ob, *cuts, bevel=0)
    return finish(ob, bevel, seg)


def mirror(half):
    """Closed outline from its x >= 0 half, listed bottom to top."""
    return half + [(-x, z) for x, z in reversed(half) if x > 1e-6]


def slab(axis, at, t=.004, c=(0, 0, 0), size=8.0, m="shell"):
    """Cutting sheet of thickness t."""
    s, p = [size] * 3, list(c)
    i = "xyz".index(axis)
    s[i], p[i] = t, at
    return kit.box(s, p, m, bevel=0)


def bit(size, loc, m="shell", rot=(0, 0, 0)):
    return kit.box(size, loc, m, rot=rot, bevel=0)


def pod(p1, p2, secs, material, up=(0, 0, 1), bevel=.004, gaps=(), core=None, gap=.004, inset=.008):
    """Chamfered eight-sided shell along p1-p2. secs: (t, half width, half height, chamfer 0..1); gaps: t values."""
    a, b = Vector(p1), Vector(p2)
    m = frame(a, b, up)
    L = (b - a).length
    rings = []
    for t, w, h, c in secs:
        k = c * min(w, h)
        rings.append([m @ V(x, y, t * L) for x, y in ((w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k), (-w + k, -h))])
    cuts = []
    for t in gaps:
        q = m @ V(0, 0, t * L)
        d = (b - a).normalized() * gap / 2
        cuts.append(kit.beam(q - d, q + d, (1, 1), (1, 1), material, up=up, bevel=0))
    return hull(rings, material, bevel, cuts, core, inset)


def bellows(p1, p2, r, n=5, material="rubber"):
    a, b = Vector(p1), Vector(p2)
    L = (b - a).length
    prof = [(r * .7, 0)]
    for i in range(n):
        prof += [(r, (i + .3) / n * L), (r, (i + .6) / n * L), (r * .84, (i + .95) / n * L)]
    prof += [(r * .7, L)]
    lathe(prof, a, b - a, material, seg=36, angle=25)


def screws(pts, normal, r=.005, material="anodized"):
    for p in pts:
        screw(p, normal, r, material)


def led(loc, normal, m="led_green", r=.004):
    disc(loc, normal, r * 1.6, .003, "polymer", seg=16, bevel=0)
    disc(Vector(loc) + Vector(normal).normalized() * .001, normal, r, .003, m, seg=12, bevel=0)


def airless(loc, side, r, w, spokes=22):
    """Airless tyre on a sealed hub motor; `side` is +1 or -1 for the outboard x direction."""
    c, a = Vector(loc), V(side, 0, 0)
    lathe([(r * .83, -w / 2), (r * .95, -w / 2), (r * .985, -w * .40), (r * .985, w * .40), (r * .95, w / 2), (r * .83, w / 2), (r * .81, 0), (r * .83, -w / 2)],
          c, a, "rubber", seg=72, angle=30)
    m = frame(c, c + a)
    n = 40
    for i in range(n):
        for s in (-1, 1):
            t = 2 * math.pi * (i + (.0 if s > 0 else .5)) / n
            u, tan = V(math.cos(t), math.sin(t), 0), V(-math.sin(t), math.cos(t), 0)
            beam(m @ (u * r * .987 + V(0, 0, s * w * .03)), m @ (u * r * .965 + tan * r * .055 + V(0, 0, s * w * .49)),
                 (r * .075, r * .045), (r * .085, r * .05), "rubber", up=(m.to_3x3() @ u), bevel=r * .006)
    for i in range(spokes):
        t = 2 * math.pi * i / spokes
        P = [m @ V(q * math.cos(t + e), q * math.sin(t + e), 0) for q, e in ((r * .50, 0), (r * .62, .13), (r * .73, .13), (r * .835, 0))]
        for p, q in zip(P, P[1:]):
            beam(p, q, (w * .80, r * .016), (w * .80, r * .016), "polymer", up=(q - p).cross(a), bevel=0)
    lathe([(r * .47, -w * .44), (r * .52, -w * .44), (r * .52, w * .44), (r * .47, w * .44), (r * .47, -w * .44)], c, a, "graphite", seg=56)
    actuator(c, a, r * .47, w * .96, body="graphite", face="anodized", fins=False)


def drum_sensor(loc, r, h):
    """Panoramic sensor: a black glass ring between two caps."""
    lathe([(r * 1.04, 0), (r * 1.06, h * .10), (r * 1.02, h * .20), (0, h * .20)], loc, (0, 0, 1), "graphite", seg=56)
    lathe([(r * .97, h * .18), (r * .97, h * .72)], loc, (0, 0, 1), "glass", seg=56)
    lathe([(r * 1.02, h * .72), (r * 1.05, h * .78), (r * .98, h * .95), (r * .80, h), (0, h * 1.02)], loc, (0, 0, 1), "shell", seg=56)
    ring_of(screw, Vector(loc) + V(0, 0, h * .97), (0, 0, 1), r * .72, 6, r=r * .045)


# ------------------------------------------------------------------------------------------------ fighter
def _leg(sx, sy):
    hip, knee, hub = V(sx * .315, sy * .42, .87), V(sx * .43, sy * .80, .72), V(sx * .60, sy * .67, .25)
    ax = V(sx, 0, 0)
    bellows((sx * .20, sy * .42, .87), (sx * .27, sy * .42, .87), .088)
    actuator(hip, ax, .098, .115, body="graphite", face="alu")
    a, k = V(sx * .405, sy * .42, .87), V(sx * .405, sy * .80, .72)
    disc(a, ax, .088, .066, "graphite")
    rod(a, k, .036, "carbon", seg=28)
    d = (k - a)
    pod(a.lerp(k, .10), a.lerp(k, .90), [(0, .034, .058, .5), (.10, .040, .075, .5), (.55, .042, .070, .5), (1, .033, .048, .5)], "shell",
        gaps=(.62,), core="graphite", bevel=.005)
    # knee
    actuator(V(sx * .455, k.y, k.z), ax, .078, .115, body="graphite", face="alu")
    lk, lh = V(sx * .535, k.y, k.z), V(sx * .535, hub.y, hub.z)
    disc(lk, ax, .072, .045, "graphite")
    rod(lk, lh, .026, "carbon", seg=24)
    pod(lk.lerp(lh, .13), lk.lerp(lh, .72), [(0, .022, .060, .5), (.15, .028, .066, .5), (.7, .027, .052, .5), (1, .021, .038, .5)], "shell",
        up=(0, sy, 0), gaps=(.30,), core="graphite", bevel=.005)
    pod(lk.lerp(lh, .77), lk.lerp(lh, 1.0), [(0, .020, .040, .5), (.5, .022, .052, .5), (1, .022, .058, .5)], "graphite", up=(0, sy, 0))
    n = ax
    for t, o in ((.20, .03), (.20, -.03), (.66, .024), (.66, -.024)):
        screw(lk.lerp(lh, t) + V(sx * .028, o * .9, -o * .3 * sy), n, .0052)
    screws([a.lerp(k, t) + V(sx * .042, 0, o) for t in (.18, .52, .68) for o in (-.034, .034)], n, .0052)
    airless(hub, sx, .25, .135)
    # sealed conduit to the knee and wheel
    loom([V(sx * .33, sy * .50, .955), V(sx * .37, sy * .62, .93), V(sx * .39, sy * .74, .83), V(sx * .43, sy * .87, .74), V(sx * .50, sy * .86, .60),
          V(sx * .50, sy * .77, .40), V(sx * .53, sy * .70, .28)], n=3, r=.006, spread=.006, seed=3)
    led(k + V(sx * .115, 0, .0), n, "led_green", .0035)


def fighter():
    """1.7 m wheel-legged gun platform."""
    part("body")
    half = [(0, .725), (.15, .725), (.245, .80), (.265, .87), (.255, .925), (.175, 1.02), (0, 1.03)]

    def ring(y, sw, zs, zo=0):
        return [V(x * sw, y, .87 + (z - .87) * zs + zo) for x, z in mirror(half)]
    cuts = [slab("z", .872, .036), slab("y", -.40), slab("y", .40), slab("y", -.10, c=(0, 0, 1.4), size=1.05), slab("y", .22, c=(0, 0, 1.4), size=1.05)]
    cuts += [bit((.004, .50, .4), (s * .150, .06, 1.10)) for s in (-1, 1)]
    hull([ring(-.66, .62, .42, -.01), ring(-.60, .82, .70), ring(-.36, 1, 1), ring(.36, 1, 1), ring(.60, .82, .70), ring(.66, .62, .42, -.01)], "shell",
         .006, cuts, core="glass", inset=.007)
    # belly skid and battery hatch
    prism([(-.50, .73), (-.42, .695), (.42, .695), (.50, .73)], .28, "graphite", bevel=.006)
    for sy in (-1, 1):
        # end faces: intake at both ends, tow eye, small cameras in the glass band
        box((.24, .010, .046), (0, sy * .672, .835), "graphite", bevel=.003)
        grille((0, sy * .684, .835), .20, .032, 4, normal=(0, sy, 0), depth=.012)
        for x in (-.075, 0, .075):
            optic((x, sy * .664, .874), (0, sy, 0), .011, depth=.012)
        box((.05, .05, .018), (0, sy * .655, .785), "alu", bevel=.004)
        torus((0, sy * .685, .785), (1, 0, 0), .020, .006, "steel", seg=24)
        for sx in (-1, 1):
            _leg(sx, sy)
            led((sx * .115, sy * .668, .834), (0, sy, 0), "led_green" if sx > 0 else "led_white", .0035)
    for sx in (-1, 1):
        # side battery hatch and cooling louvres between the legs
        n = V(sx, 0, 0)
        box((.012, .34, .072), (sx * .252, 0, .806), "shell2", rot=(0, sx * 26, 0), bevel=.003)
        nn = V(sx * math.cos(math.radians(26)), 0, -math.sin(math.radians(26)))
        c = V(sx * .2585, 0, .803)
        up = nn.cross(V(0, 1, 0)) * sx
        screws([c + V(0, y, 0) + up * z for y in (-.155, 0, .155) for z in (-.026, .026)], nn, .0045)
        stencil("BATT 52V  LIFT 2P", c + nn * .0002 + V(0, .07, 0), .013, "mark", normal=nn)
        nt = V(sx * .80, 0, .60).normalized()
        grille(V(sx * .2195, .055, .984) + nt * .004, .20, .055, 5, normal=nt, up=V(-sx * .60, 0, .80), depth=.012)
        stencil("C-114", V(sx * .2195, -.235, .984) + nt * .002, .026, "mark", normal=nt, up=V(-sx * .60, 0, .80))
    screws([(x, y, 1.029) for x in (-.13, .13) for y in (-.37, -.13, .25, .37)], (0, 0, 1), .005)

    # turret
    part("turret")
    disc((0, .02, 1.036), (0, 0, 1), .205, .022, "graphite", seg=64)
    ring_of(screw, (0, .02, 1.046), (0, 0, 1), .190, 20, r=.0045)
    disc((0, .02, 1.058), (0, 0, 1), .172, .030, "rubber", seg=64)
    th = [(0, 1.066), (.105, 1.066), (.150, 1.125), (.150, 1.180), (.095, 1.270), (0, 1.275)]

    def tr(y, sw, z0, z1):
        return [V(x * sw, y, z0 + (z - 1.066) / .209 * (z1 - z0)) for x, z in mirror(th)]
    slot = bit((.074, .60, .080), (0, -.46, 1.168))
    cuts = [slab("y", -.13, c=(0, 0, 1.4), size=1.5), slab("y", .19, c=(0, 0, 1.4), size=1.5), slot, slab("z", 1.126, .005)]
    hull([tr(-.40, .66, 1.105, 1.225), tr(-.34, .82, 1.085, 1.245), tr(-.10, 1, 1.066, 1.275), tr(.26, 1, 1.066, 1.275), tr(.38, .80, 1.080, 1.235), tr(.43, .58, 1.10, 1.205)],
         "shell", .005, cuts, core=None)
    # core built separately so the gun slot stays open
    for s in (-1, 1):
        beam((s * .066, -.33, 1.165), (s * .078, .34, 1.165), (.050, .085), (.060, .105), "carbon", bevel=.004)
    beam((0, .02, 1.165), (0, .38, 1.165), (.16, .15), (.14, .11), "carbon", bevel=.004)
    grille((0, .437, 1.152), .12, .055, 5, normal=(0, 1, 0), depth=.012)
    for s in (-1, 1):
        nt = V(s, 0, 0)
        box((.006, .16, .040), (s * .150, .10, 1.153), "graphite", bevel=.002)
        screws([(s * .153, .10 + y, 1.153 + z) for y in (-.070, .070) for z in (-.013, .013)], nt, .0038)
        optic((s * .128, -.352, 1.158), (0, -1, 0), .017, depth=.03)
        disc((s * .128, -.33, 1.158), (0, 1, 0), .022, .04, "graphite")
    # coil gun recessed in the slot
    z = 1.168
    pod((0, -.10, z), (0, -.62, z), [(0, .030, .034, .4), (1, .028, .032, .4)], "graphite", bevel=.003)
    for i in range(9):
        y = -.455 - i * .050
        for s in (-1, 1):
            box((.010, .034, .050), (s * .0275, y, z), "coil", bevel=.003)
        box((.050, .034, .008), (0, y, z + .031), "coil", bevel=.002)
    for sz in (-1, 1):
        beam((0, -.40, z + sz * .038), (0, -1.02, z + sz * .036), (.030, .014), (.026, .012), "carbon", bevel=.002)
    rod((0, -.60, z), (0, -.98, z), .021, "gunmetal", seg=32)
    b = pod((0, -.92, z), (0, -1.06, z), [(0, .034, .046, .4), (.25, .038, .050, .4), (1, .036, .047, .4)], "graphite", bevel=0)
    cut(b, kit.rod((0, -1.0, z), (0, -1.2, z), .0125, "graphite", seg=28), *[bit((.2, .016, .034), (0, y, z)) for y in (-.955, -.985, -1.015)], bevel=.002)
    disc((0, -1.02, z), (0, 1, 0), .012, .01, "soot" if "soot" in LIB else "polymer", bevel=0)
    # panoramic sensor, antennas, lift eyes
    part("sensor")
    disc((0, .13, 1.285), (0, 0, 1), .075, .03, "graphite", seg=48)
    rod((0, .13, 1.29), (0, .13, 1.395), .034, "carbon", seg=32)
    drum_sensor((0, .13, 1.385), .068, .105)
    loom([(.03, .19, 1.285), (.045, .19, 1.33), (.036, .17, 1.375), (.03, .15, 1.39)], n=2, r=.004, spread=.003)
    for s, h in ((-1, .40), (1, .34)):
        lathe([(.013, 0), (.013, .02), (.009, .035), (.006, .09)], (s * .075, .345, 1.243), (0, 0, 1), "polymer", seg=20)
        rod((s * .075, .345, 1.30), (s * .075, .352, 1.30 + h), .0032, "polymer", seg=10)
    for s in (-1, 1):
        torus((s * .07, -.05, 1.283), (0, 1, 0), .014, .0045, "steel", seg=20)


# ------------------------------------------------------------------------------------------------ scout
def _stack(outline, levels, material, **kw):
    """Blended body: the same plan outline scaled at each level (z, sx, sy, y shift)."""
    return hull([[V(x * sx, y * sy + dy, z) for x, y in outline] for z, sx, sy, dy in levels], material, **kw)


def scout():
    """1.1 m twin ducted-fan aircraft."""
    z = .30
    X, Rd = .292, .208
    half = [(0, -.36), (.10, -.352), (.30, -.262), (.47, -.165), (.553, -.03), (.553, .075), (.46, .215), (.27, .262), (.12, .300), (0, .305)]
    plan = half + [(-x, y) for x, y in reversed(half) if x > 1e-6]
    part("body")
    holes = lambda r: [kit.rod((s * X, 0, z - .4), (s * X, 0, z + .4), r, "shell", seg=72) for s in (-1, 1)]  # noqa: E731
    lv = [(z - .056, .90, .84, .0), (z - .042, .97, .945, 0), (z - .010, 1, 1, 0), (z + .008, 1, 1, 0), (z + .044, .965, .94, 0), (z + .060, .90, .85, 0)]
    # dark core with the same holes, then the shell with gaps over it
    core = _stack(plan, [(a + (.006 if a < z else -.006), b * .985, c * .982, d) for a, b, c, d in lv], "glass", bevel=0)
    cut(core, *holes(Rd + .004), bevel=.002)
    cuts = holes(Rd + .002)
    cuts += [bit((3, .30, .017), (0, -.33, z), "shell")]                                       # sensor strip along the leading edge
    cuts += [bit((.0035, 2, .5), (s * .062, 0, z)) for s in (-1, 1)] + [bit((.0035, .2, .5), (s * X, s2 * .30, z)) for s in (-1, 1) for s2 in (-1, 1)]
    cuts += [bit((.12, .0035, .4), (s * .53, .02, z)) for s in (-1, 1)] + [bit((.12, .0035, .2), (0, y, z + .10)) for y in (-.17, .06)]
    _stack(plan, lv, "shell", bevel=.0035, cuts=cuts)
    for s in (-1, 1):
        c = V(s * X, 0, z)
        # duct: lip, wall, stators, rotor and motor
        lathe([(Rd + .001, .054), (Rd + .008, .061), (Rd + .003, .066), (Rd - .009, .061), (Rd - .017, .042), (Rd - .017, -.056), (Rd - .010, -.064), (Rd + .003, -.061),
               (Rd + .001, -.052), (Rd + .001, .054)], c, (0, 0, 1), "graphite", seg=96, angle=30)
        ring_of(screw, c + V(0, 0, .0625), (0, 0, 1), Rd - .001, 24, r=.0026)
        rotor(c + V(0, 0, .030), Rd - .020, blades=5, pitch=.50, chord=.26, phase=.3 + s * .2)
        lathe([(.012, -.074), (.030, -.066), (.040, -.045), (.040, .010), (.034, .016)], c, (0, 0, 1), "anodized", seg=40)
        for k in range(7):
            a = k * 2 * math.pi / 7 + .2
            u = V(math.cos(a), math.sin(a), 0)
            beam(c + u * .036 + V(0, 0, -.030), c + u * (Rd - .015) + V(0, 0, -.030), (.0035, .042), (.003, .034), "carbon", bevel=0)
        # control vanes in the slipstream
        for y in (-.075, 0, .075):
            L = math.sqrt((Rd - .02) ** 2 - y * y)
            pod(c + V(-L, y, -.080), c + V(L, y, -.080), [(0, .0035, .022, .9), (1, .0035, .022, .9)], "carbon", up=(0, s * .25, 1), bevel=0)
        for t in (-1, 1):
            box((.018, .19, .026), c + V(t * (Rd - .012), 0, -.077), "graphite", bevel=.003)
            disc(c + V(t * (Rd - .012) + t * .010, 0, -.080), (t, 0, 0), .010, .005, "alu", bevel=0)
        # wing-tip fin, status LED
        hull([[V(s * (.545 + dx), y, zz) for y, dx in ((y0, 0), ((y0 + y1) / 2, .004), (y1, 0), ((y0 + y1) / 2, -.004))]
              for zz, y0, y1 in ((z - .03, -.02, .10), (z + .085, .055, .125))], "graphite", .001)
        led((s * .5535, -.012, z + .012), (s, 0, 0), "led_red" if s > 0 else "led_green", .0035)
        # landing foot
        for y in (-.13, .15):
            beam((s * .075, y, z - .04), (s * .125, y * 1.15, .035), (.010, .022), (.007, .014), "carbon", up=(0, 1, 0), bevel=.002)
        rod((s * .125, -.19, .030), (s * .125, .215, .030), .0065, "carbon", seg=16)
        for y in (-.155, .175):
            rod((s * .125, y - .03, .028), (s * .125, y + .03, .028), .011, "rubber", seg=20)
        screws([(s * a, b, z + .0615) for a, b in ((.078, -.225), (.078, .215), (.047, -.150), (.047, .040), (.047, -.19), (.047, .08))], (0, 0, 1), .0032)
        screws([(s * a, b, z - .0555) for a, b in ((.075, -.235), (.075, .20), (.30, -.222), (.49, -.09), (.49, .10), (.30, .214))], (0, 0, -1), .0036)
        box((.085, .040, .003), (s * .125, -.262, z - .0555), "shell2", bevel=.001)
        stencil("NO STEP", (s * .30, .2165, z - .0560), .011, "mark", normal=(0, 0, -1), up=(0, 1, 0))
        stencil("LK-21", (s * .30, .247, z + .046), .018, "mark", normal=(0, .55, .83), up=(0, -.83, .55))
    # spine: battery hatch with latch, intake, antenna blade
    part("spine")
    hull([[V(x * w, y, z + .052 + h * q) for x, q in ((1, 0), (.72, 1), (-.72, 1), (-1, 0))] for y, w, h in ((-.255, .030, .006), (-.17, .052, .034), (.15, .052, .040), (.245, .036, .012))],
         "shell", .003, [slab("y", -.09, .003), slab("y", .12, .003)], core="graphite", inset=.004)
    box((.040, .014, .005), (0, .095, z + .0935), "graphite", bevel=.001)
    grille((0, -.205, z + .083), .050, .030, 4, normal=(0, -.50, .86), up=(0, .86, .50), depth=.006)
    prism([(.16, z + .085), (.215, z + .068), (.235, z + .15), (.205, z + .15)], .004, "graphite", bevel=.001)
    # underside: flush sensor window, stabilised camera behind it, belly intake
    part("belly")
    pod((0, -.20, z - .062), (0, .19, z - .062), [(0, .034, .010, .6), (.12, .052, .026, .6), (.85, .052, .026, .6), (1, .036, .012, .6)], "graphite", gaps=(.45,), bevel=.003)
    lathe([(.043, 0), (.043, .010), (.034, .026), (.018, .034), (0, .036)], (0, -.115, z - .084), (0, 0, -1), "glass", seg=48)
    torus((0, -.115, z - .086), (0, 0, 1), .044, .0035, "alu", seg=40)
    ring_of(screw, (0, -.115, z - .0865), (0, 0, -1), .0505, 8, r=.0024)
    grille((0, .06, z - .0885), .060, .070, 6, normal=(0, 0, -1), up=(0, 1, 0), depth=.006)
    for x in (-.024, .024):
        optic((x, .145, z - .0885), (0, 0, -1), .009, depth=.012)


# ------------------------------------------------------------------------------------------------ heavy
def _tiles(o, u, v, nu, nv, material="tile", t=.045, gap=.012, skip=(), crack=(), seed=1):
    """Grid of thick chamfered ceramic tiles on the parallelogram o, o+u, o+v. Outward normal is u x v."""
    o, u, v = Vector(o), Vector(u), Vector(v)
    n = u.cross(v).normalized()
    uu, vv = u / nu, v / nv
    gu, gv = u.normalized() * gap / 2, v.normalized() * gap / 2
    rng = random.Random(seed)
    for i in range(nu):
        for j in range(nv):
            a = o + uu * i + vv * j
            base = [a + gu + gv, a + uu - gu + gv, a + uu + vv - gu - gv, a + vv + gu - gv]
            c = sum(base, Vector()) / 4
            if (i, j) in skip:                       # tile gone: studs and torn adhesive on the backing
                for q in base:
                    p = q.lerp(c, .30)
                    rod(p, p + n * .024, .009, "steel", seg=14)
                    disc(p, n, .022, .006, "rubber", bevel=0)
                box((.10, .02, .06), c + n * .006, "rubber", rot=(10, 20, 40), bevel=.004)
                continue
            k = t * rng.uniform(.95, 1.05)
            ch = .014
            top = [q + (c - q).normalized() * ch * 1.4 + n * k for q in base]
            mid = [q + n * (k - ch) for q in base]
            cuts = []
            if (i, j) in crack:
                su, sv = u.normalized(), v.normalized()
                w, h = uu.length, vv.length
                P = [c - su * w * .10 + sv * h * .7, c - su * w * .02 + sv * h * .16, c - su * w * .20 - sv * h * .05, c + su * w * .06 - sv * h * .22, c - su * w * .04 - sv * h * .7]
                for p, q in zip(P, P[1:]):
                    d = (q - p).normalized() * .004
                    cuts.append(kit.beam(p - d, q + d, (.007, .3), (.005, .3), material, up=n, bevel=0))
                corner = c + su * w * .5 + sv * h * .5
                cuts.append(kit.ball(corner + n * k * .7, min(w, h) * .30, material, scale=(1, .8, 1.1), rot=(20, 35, 10), seg=9))
                cuts.append(kit.ball(P[2] + n * k * 1.1, .035, material, seg=7))
            hull([base, mid, top], material, .003, cuts)
            for q in (top[0].lerp(top[2], .12), top[2].lerp(top[0], .12)):
                if not cuts:
                    disc(q, n, .013, .004, "graphite", seg=20, bevel=0)
                    screw(q + n * .001, n, .0075, "anodized")


def _heavy_leg(sx, y, lean):
    ax = V(sx, 0, 0)
    hip = V(sx * .66, y, 1.12)
    knee = V(sx * .80, y + lean * .50, 1.00)
    hub = V(sx * 1.10, y + lean * .30, .44)
    bellows((sx * .50, y, 1.12), (sx * .60, y, 1.12), .150, 5)
    actuator(hip, ax, .165, .20, body="graphite", face="alu")
    a, k = V(sx * .80, y, 1.12), V(sx * .80, knee.y, knee.z)
    disc(a, ax, .150, .10, "graphite")
    rod(a, k, .060, "carbon")
    pod(a.lerp(k, .02), a.lerp(k, .98), [(0, .055, .115, .45), (.5, .062, .12, .45), (1, .055, .10, .45)], "shell2", gaps=(.5,), core="graphite", bevel=.007)
    actuator(V(sx * .87, k.y, k.z), ax, .140, .19, body="graphite", face="alu")
    lk, lh = V(sx * .955, k.y, k.z), V(sx * .955, hub.y, hub.z)
    rod(lk, lh, .050, "carbon")
    pod(lk.lerp(lh, -.16), lk.lerp(lh, .70), [(0, .036, .075, .5), (.2, .045, .115, .5), (.75, .045, .095, .5), (1, .036, .07, .5)], "tile", up=(0, 1, 0),
        gaps=(.36,), core="graphite", bevel=.007)
    pod(lk.lerp(lh, .74), lk.lerp(lh, 1.08), [(0, .036, .075, .5), (.6, .042, .105, .5), (1, .036, .08, .5)], "graphite", up=(0, 1, 0), bevel=.006)
    d = (lh - lk).normalized()
    side = d.cross(ax).normalized()
    screws([lk.lerp(lh, t) + side * o + ax * .045 for t in (.02, .22, .55) for o in (-.05, .05)], ax, .010)
    cylinder(V(sx * .70, y + lean * .06, .98), V(sx * .88, hub.y + lean * .02, .60), .030, barrel="graphite")
    airless(hub, sx, .44, .27, spokes=26)
    loom([V(sx * .70, y - .10, 1.24), V(sx * .82, y + lean * .2 - .08, 1.27), V(sx * .90, k.y - .10, 1.17), V(sx * .90, k.y - .17, .92), V(sx * .90, hub.y - .12, .62), V(sx * .95, hub.y - .05, .47)],
         n=4, r=.010, spread=.012, seed=int(y * 10) + 9)


def heavy():
    """2.6 m six-wheel-legged carrier with a rail gun."""
    part("body")
    # carbon tub
    half = [(0, .86), (.40, .86), (.56, 1.02), (.60, 1.24), (.44, 1.56), (0, 1.58)]

    def ring(y, sw, z0, z1):
        return [V(x * sw, y, z0 + (z - .86) / .72 * (z1 - z0)) for x, z in mirror(half)]
    hull([ring(-1.62, .62, .98, 1.26), ring(-1.20, 1, .86, 1.58), ring(1.30, 1, .86, 1.58), ring(1.60, .84, .96, 1.46)], "carbon", .008)
    # armour tiles: upper flanks, lower flanks, glacis and roof
    for s in (-1, 1):
        A = [V(s * .615, -1.18, 1.26), V(s * .615, 1.28, 1.26)]
        B = [V(s * .462, -1.18, 1.575), V(s * .462, 1.28, 1.575)]
        o, u = (A[1], A[0] - A[1]) if s < 0 else (A[0], A[1] - A[0])
        _tiles(o, u, B[0] - A[0], 7, 1, skip={(4, 0)} if s < 0 else (), crack={(5, 0)} if s < 0 else {(2, 0)}, seed=4 + s)
        # hull-side band: glass sensor strip, tie-downs, hatches
        box((.016, 2.44, .050), (s * .608, .05, 1.225), "glass", bevel=.004)
        for y in (-1.08, -.32, .10, .42, 1.18):
            box((.022, .035, .062), (s * .609, y, 1.225), "graphite", bevel=.003)
        for y0, w in ((-.33, .46), (.43, .42)):
            box((.018, w, .15), (s * .592, y0, 1.115), "shell2", rot=(0, s * -10, 0), bevel=.004)
            nn = V(s * math.cos(math.radians(10)), 0, -math.sin(math.radians(10)))
            screws([V(s * (.601 + dz * .176), y0 + dy, 1.115 + dz) for dy in (-w / 2 + .022, 0, w / 2 - .022) for dz in (-.055, .055)], nn, .008)
    # glacis tiles
    lo, hi = V(-.375, -1.625, 1.27), V(-.44, -1.215, 1.59)
    _tiles(lo, (.75, 0, 0), V(0, .41, .32), 3, 2, crack={(0, 1)}, seed=8)
    _tiles(V(-.23, -1.24, .868), (.46, 0, 0), V(0, -.33, .095), 2, 1, seed=9)
    # nose flanks
    for s in (-1, 1):
        q = [V(s * .588, -1.215, 1.262), V(s * .392, -1.600, 1.150), V(s * .300, -1.600, 1.250), V(s * .452, -1.215, 1.545)]
        n = V(s * .84, -.42, .36).normalized()
        c = sum(q, Vector()) / 4
        hull([q, [p + n * .034 for p in q], [p + (c - p).normalized() * .02 + n * .048 for p in q]], "tile", .003)
        screws([p.lerp(c, .28) + n * .047 for p in q], n, .009)
    # nose: sensor strip, tow points, cameras
    box((.72, .05, .115), (0, -1.625, 1.135), "graphite", bevel=.008)
    box((.60, .012, .050), (0, -1.655, 1.150), "glass", bevel=.003)
    for x in (-.22, 0, .22):
        optic((x, -1.665, 1.150), (0, -1, 0), .020, depth=.02)
    for x in (-.30, .30):
        box((.05, .09, .07), (x, -1.67, 1.065), "steel", bevel=.008)
        torus((x, -1.725, 1.06), (1, 0, 0), .036, .012, "steel", seg=28)
        led((x, -1.651, 1.185), (0, -1, 0), "led_white", .007)
    # roof deck: panels and radiator
    _tiles(V(-.42, -1.17, 1.585), (.84, 0, 0), V(0, .40, 0), 4, 1, t=.03, seed=11)
    for s in (-1, 1):
        grille((s * .22, .98, 1.612), .34, .46, 11, normal=(0, 0, 1), up=(0, 1, 0), depth=.030, material="graphite")
        box((.10, .52, .035), (s * .47, .98, 1.575), "graphite", rot=(0, s * 40, 0), bevel=.005)
    screws([(x, y, 1.613) for x in (-.40, -.04, .04, .40) for y in (.74, 1.22)], (0, 0, 1), .009)
    # rear: big radiator louvres, power hatch
    grille((0, 1.612, 1.27), .62, .24, 8, normal=(0, 1, .0), depth=.04)
    box((.74, .06, .10), (0, 1.60, 1.06), "graphite", bevel=.008)
    for i, (y, lean) in enumerate(((-1.02, -1), (.02, .45), (1.06, 1))):
        for s in (-1, 1):
            _heavy_leg(s, y, lean)

    # turret
    part("turret")
    ty = -.10
    disc((0, ty, 1.612), (0, 0, 1), .50, .05, "graphite", seg=80)
    ring_of(screw, (0, ty, 1.636), (0, 0, 1), .47, 28, r=.010)
    disc((0, ty, 1.655), (0, 0, 1), .43, .05, "rubber", seg=80)
    th = [(0, 1.68), (.30, 1.68), (.44, 1.80), (.42, 1.90), (.24, 2.07), (0, 2.08)]

    def tr(y, sw, z0, z1):
        return [V(x * sw, y, z0 + (z - 1.68) / .40 * (z1 - z0)) for x, z in mirror(th)]
    core = hull([tr(-.62, .55, 1.74, 1.96), tr(-.30, .97, 1.685, 2.06), tr(.50, .97, 1.685, 2.06), tr(.80, .72, 1.75, 2.00)], "carbon", 0)
    cut(core, bit((.21, .60, .20), (0, -.60, 1.86)), bevel=.006)
    for s in (-1, 1):
        a, b = V(s * .452, -.30, 1.815), V(s * .452, .50, 1.815)
        c = V(s * .262, -.30, 2.075)
        o, u = (b, a - b) if s < 0 else (a, b - a)
        _tiles(o, u, c - a, 3, 1, t=.05, crack={(0, 0)} if s < 0 else (), seed=20 + s)
        # cheek tiles either side of the gun
        p0, p1, p2 = V(s * .125, -.655, 1.755), V(s * .262, -.640, 1.79), V(s * .125, -.655, 1.955)
        q = [V(s * .130, -.660, 1.750), V(s * .250, -.640, 1.800), V(s * .425, -.330, 1.800), V(s * .400, -.330, 1.93), V(s * .240, -.62, 1.93), V(s * .130, -.645, 1.965)]
        n = V(s * .80, -.60, .10).normalized()
        hull([[p for p in q], [p + n * .045 for p in q]], "tile", .005)
        screw(V(s * .335, -.475, 1.865) + n * .046, n, .010)
        box((.012, .36, .060), (s * .436, .10, 1.745), "graphite", rot=(0, s * 38, 0), bevel=.003)
        # smoke or decoy tubes at the rear corners
        for k in range(3):
            d = V(s * .85, -.35, .45).normalized()
            p = V(s * .36, .60 + k * .072, 1.86 + k * .004)
            b_ = kit.rod(p, p + d * .13, .031, "graphite", seg=28)
            cut(b_, kit.rod(p + d * .04, p + d * .2, .024, "graphite", seg=28), bevel=.002)
        box((.05, .25, .09), (s * .345, .67, 1.845), "graphite", rot=(0, s * -20, 0), bevel=.006)
    grille((0, .805, 1.88), .40, .15, 6, normal=(0, 1, .0), depth=.03)
    # rail gun
    part("gun")
    z = 1.86
    actuator((-.15, -.40, z), (-1, 0, 0), .075, .07, body="graphite", fins=False)
    actuator((.15, -.40, z), (1, 0, 0), .075, .07, body="graphite", fins=False)
    pod((0, -.22, z), (0, -.98, z), [(0, .085, .095, .35), (.6, .085, .098, .35), (1, .066, .080, .35)], "shell2", gaps=(.52, .80), core="graphite", bevel=.005)
    for s in (-1, 1):
        beam((s * .036, -.95, z), (s * .030, -2.42, z), (.026, .105), (.022, .080), "graphite", bevel=.004)
        beam((s * .0205, -.95, z), (s * .0185, -2.44, z), (.006, .046), (.006, .040), "copper", bevel=.001)
    for i in range(9):
        y = -1.06 - i * .150
        h = .072 - i * .0017
        b_ = pod((0, y + .024, z), (0, y - .024, z), [(0, .062, h, .35), (1, .062, h, .35)], "anodized", bevel=0)
        cut(b_, bit((.030, .2, .056), (0, y, z)), bevel=.003)
        for s in (-1, 1):
            screw((s * .062, y, z + .030), (s, 0, 0), .007)
            screw((s * .062, y, z - .030), (s, 0, 0), .007)
    for s in (-1, 1):
        rod((s * .045, -.98, z + .082), (s * .038, -2.26, z + .066), .010, "cablejacket", seg=14)
    m = pod((0, -2.36, z), (0, -2.50, z), [(0, .058, .062, .4), (.3, .068, .074, .4), (1, .064, .070, .4)], "graphite", bevel=0)
    cut(m, bit((.030, .4, .048), (0, -2.45, z)), bevel=.004)
    # sight head and mast
    part("sensor")
    hull([[V(.27 + x * .085, y, 2.10 + zz * h) for x, zz in ((-1, 0), (1, 0), (1, .7), (.75, 1), (-.75, 1), (-1, .7))] for y, h in ((-.34, .15), (-.10, .17), (.02, .13))], "shell2", .006,
         [slab("y", -.17, .004)], core="graphite")
    box((.135, .010, .095), (.27, -.342, 2.182), "glass", bevel=.004)
    optic((.24, -.350, 2.185), (0, -1, 0), .032, depth=.03)
    optic((.305, -.350, 2.185), (0, -1, 0), .020, depth=.03)
    lathe([(.06, 0), (.06, .02), (.035, .05), (.030, .24)], (-.10, .42, 2.07), (0, 0, 1), "graphite", seg=40)
    drum_sensor((-.10, .42, 2.30), .095, .15)
    loom([(-.05, .50, 2.07), (-.045, .48, 2.16), (-.075, .455, 2.28)], n=3, r=.006, spread=.006)
    for x, h in ((.30, .52), (-.32, .46)):
        lathe([(.024, 0), (.024, .03), (.014, .06), (.010, .14)], (x, .62, 2.0), (0, 0, 1), "polymer", seg=20)
        rod((x, .62, 2.12), (x, .63, 2.10 + h), .005, "polymer", seg=10)
    stencil("CARRIER 06", (0, 1.632, 1.06), .045, "mark", normal=(0, 1, 0))


# ------------------------------------------------------------------------------------------------ weapons
def _side(material, pts, w, cuts=(), bevel=.003, taper=1.0, at=0.0):
    ob = kit.prism(pts, w, material, at=at, bevel=0, taper=taper)
    if cuts:
        cut(ob, *cuts, bevel=0)
    return finish(ob, bevel, 3)


def _slot(y0, z0, y1, z1, h, w=.2, m="graphite"):
    """Round-ended slot cutter through x."""
    a, b = V(0, y0, z0), V(0, y1, z1)
    d = (b - a).normalized()
    n = V(0, -d.z, d.y)
    pts = []
    for c, s0 in ((b, -90), (a, 90)):
        for k in range(9):
            t = math.radians(s0 + k * 22.5)
            q = c + d * math.cos(t) * h / 2 + n * math.sin(t) * h / 2
            pts.append((q.y, q.z))
    return kit.prism(pts, w, m, bevel=0)


def _controls(zt=.008):
    """Trigger with a lightening hole, selector and magazine release, shared by both weapons."""
    t = kit.prism([(-.040, zt + .016), (-.052, zt + .016), (-.053, zt - .002), (-.060, zt - .020), (-.056, zt - .021), (-.047, zt - .006), (-.040, zt + .002)], .007, "alu", bevel=0)
    finish(t, .001)
    for s in (-1, 1):
        disc((s * .0215, .008, .036), (s, 0, 0), .0085, .005, "anodized", seg=28)
        beam((s * .0245, .008, .036), (s * .0245, -.016, .039), (.004, .008), (.003, .005), "anodized", bevel=.001)


def _grip():
    """Hand-stop grip with moulded texture panels."""
    _side("graphite", [(.030, .018), (-.022, .018), (-.012, -.020), (.002, -.105), (.012, -.112), (.052, -.104), (.056, -.094), (.040, -.030)], .034, bevel=.007, taper=.86)
    for s in (-1, 1):
        prism([(.026, -.006), (-.008, -.006), (.006, -.092), (.046, -.086)], .003, "grip", at=s * .0165, bevel=.001)
    prism([(.012, -.111), (.052, -.103), (.052, -.109), (.012, -.117)], .030, "rubber", bevel=.002)


def rifle():
    """0.80 m bullpup with the optic built into the sealed upper."""
    part("weapon")
    # upper shell in off-white composite
    up = [(.330, .030), (.330, .074), (.300, .090), (.110, .098), (.070, .116), (-.110, .116), (-.150, .092), (-.300, .086), (-.312, .074), (-.312, .040), (-.120, .032), (.060, .032)]
    cuts = [slab("y", .185, .0022, m="shell"), slab("y", -.128, .0022, m="shell"), _slot(-.165, .064, -.285, .061, .0125, m="shell")]
    cuts += [bit((.010, .085, .012), (s * .026, .060, .070), "shell") for s in (-1, 1)]
    _side("shell", up, .044, cuts, bevel=.0045, taper=.80)
    prism([(.285, .042), (.285, .074), (.10, .088), (.06, .104), (-.10, .104), (-.145, .084), (-.278, .076), (-.278, .046)], .031, "graphite", bevel=.002)
    # lower receiver, one piece from hand guard to butt
    lo = [(.330, .030), (.060, .031), (-.120, .031), (-.312, .038), (-.306, .018), (-.170, .008), (-.105, .010), (-.092, -.030), (-.022, -.034), (-.012, -.006), (.040, -.004), (.062, .000),
          (.070, -.012), (.150, -.016), (.160, .000), (.215, -.004), (.300, -.040), (.330, -.044)]
    guard = kit.prism([(-.026, .006), (-.088, .008), (-.080, -.022), (-.030, -.025)], .2, "graphite", bevel=0)
    cl = [guard, slab("y", .188, .0022, m="graphite"), _slot(.225, .012, .285, -.006, .020)] + [_slot(-.185 - k * .034, .022, -.200 - k * .034, .024, .007) for k in range(3)]
    _side("graphite", lo, .042, cl, bevel=.004, taper=.84)
    _grip()
    _controls()
    # butt pad and cheek riser
    prism([(.330, -.046), (.330, .076), (.343, .072), (.346, .010), (.341, -.044)], .038, "rubber", bevel=.004)
    for z in (-.028, -.008, .012, .032, .052):
        box((.036, .002, .003), (0, .3432, z), "rubber", bevel=0)
    pod((0, .290, .092), (0, .150, .098), [(0, .015, .006, .6), (.5, .017, .008, .6), (1, .014, .005, .6)], "rubber", bevel=.002)
    # cassette magazine behind the grip, with a window of round heads
    m = kit.prism([(.079, .010), (.145, .010), (.150, -.105), (.143, -.116), (.090, -.110), (.084, -.100)], .028, "shell2", bevel=0)
    cut(m, *[bit((.004, .040, .003), (s * .014, .114, z), "shell2") for s in (-1, 1) for z in (-.092, -.084, -.076)], _slot(.118, -.030, .121, -.064, .011, m="shell2"), bevel=.0025)
    box((.018, .024, .052), (0, .119, -.047), "glass", bevel=0)
    for k in range(5):
        rod((-.011, .119, -.030 - k * .0085), (.011, .119, -.030 - k * .0085), .0034, "brass", seg=14)
    prism([(.086, -.106), (.146, -.112), (.147, -.120), (.087, -.114)], .032, "rubber", bevel=.002)
    # ejection port and charging handle
    for s in (-1, 1):
        box((.003, .058, .015), (s * .0208, .215, .058), "polymer", bevel=.001)
        box((.003, .036, .009), (s * .0215, .208, .058), "steel", bevel=.001)
        box((.004, .064, .003), (s * .0215, .215, .0675), "graphite", bevel=.0008)
        disc((s * .021, .250, .058), (1, 0, 0), .003, .006, "steel", seg=12, bevel=0)
        box((.010, .017, .008), (s * .024, .030, .070), "anodized", bevel=.0015)
        for k in range(3):
            box((.011, .0014, .0085), (s * .0245, .025 + k * .005, .070), "polymer", bevel=0)
    # integrated optic: hooded front window, rear eyepiece, sealed laser window
    pod((0, .085, .121), (0, -.128, .121), [(0, .015, .012, .5), (.08, .018, .016, .5), (.92, .019, .018, .5), (1, .018, .016, .5)], "graphite", gaps=(.32,), gap=.0018, bevel=.003)
    box((.026, .003, .023), (0, -.1290, .122), "lensblue", bevel=.0008)
    disc((0, .0875, .122), (0, 1, 0), .0105, .004, "glass", seg=36)
    torus((0, .0880, .122), (0, 1, 0), .0115, .0022, "rubber", seg=32)
    for s in (-1, 1):
        for y in (.055, -.095):
            screw((s * .0185, y, .121), (s, 0, 0), .0032)
        disc((s * .0195, -.030, .121), (s, 0, 0), .009, .006, "anodized", seg=28)
        led((s * .0190, .025, .124), (s, 0, 0), "led_green", .0012)
        screws([(s * .0213, y, z) for y, z in ((.312, .064), (.312, -.020), (.200, .078), (.172, .078), (-.140, .070), (-.300, .048), (-.115, .045), (.050, .046), (.174, .012), (-.150, .020))], (s, 0, 0), .0034)
        stencil("HALYARD 6.5 CT", (s * .0222, -.040, .062), .0085, "mark", normal=(s, 0, 0))
        stencil("SAFE  FIRE", (s * .0215, .012, .0225), .0042, "steel", normal=(s, 0, 0))
        disc((s * .021, .300, .004), (s, 0, 0), .0065, .004, "steel", seg=24)
    # cooled barrel visible through the vents, muzzle device
    rod((0, -.12, .062), (0, -.330, .062), .0105, "gunmetal", seg=32)
    lathe([(.018, 0), (.019, .004), (.019, .012), (.0125, .018), (.0115, .040), (.0115, .052)], (0, -.310, .062), (0, -1, 0), "gunmetal", seg=40)
    d = kit.rod((0, -.355, .062), (0, -.452, .062), .0165, "graphite", seg=40)
    ports = [bit((.060, .0065, .011), (0, -.385 - k * .017, .062), "graphite") for k in range(3)] + [bit((.0065, .0065, .030), (0, -.385 - k * .017, .076), "graphite") for k in range(3)]
    cut(d, kit.rod((0, -.40, .062), (0, -.50, .062), .0062, "graphite", seg=28), *ports, bevel=.0012)
    rod((0, -.37, .062), (0, -.440, .062), .0075, "steel", seg=24)
    # sling loop and hand stop under the fore end
    prism([(-.235, .016), (-.262, .020), (-.254, -.006), (-.243, -.008)], .022, "graphite", bevel=.003)
    torus((0, .318, -.052), (1, 0, 0), .010, .0024, "steel", seg=24)


def shotgun():
    """0.70 m wide-bore version of the same family, fed from a six-chamber rotary cassette."""
    part("weapon")
    up = [(.265, .026), (.265, .072), (.235, .088), (.080, .094), (-.170, .094), (-.205, .080), (-.205, .030), (.060, .030)]
    cuts = [slab("y", .062, .0022, m="shell"), slab("y", -.105, .0022, m="shell")] + [bit((.010, .090, .013), (s * .029, -.015, .072), "shell") for s in (-1, 1)]
    _side("shell", up, .054, cuts, bevel=.005, taper=.80)
    prism([(.222, .038), (.222, .070), (.08, .084), (-.150, .084), (-.176, .072), (-.176, .040)], .038, "graphite", bevel=.002)
    # skeleton butt frame
    lo = [(.265, .028), (.060, .030), (-.205, .030), (-.205, .012), (-.105, .010), (-.092, -.030), (-.022, -.034), (-.012, -.006), (.045, -.006), (.110, .000), (.235, -.050), (.265, -.054)]
    guard = kit.prism([(-.026, .006), (-.088, .008), (-.080, -.022), (-.030, -.025)], .2, "graphite", bevel=0)
    stock = kit.prism([(.125, .012), (.240, .012), (.240, -.034), (.225, -.036)], .2, "graphite", bevel=0)
    _side("graphite", lo, .046, [guard, stock], bevel=.0045, taper=.84)
    _grip()
    _controls()
    prism([(.265, -.056), (.265, .074), (.281, .070), (.286, .008), (.279, -.054)], .044, "rubber", bevel=.005)
    for z in (-.038, -.018, .002, .022, .042):
        box((.041, .002, .003), (0, .2820, z), "rubber", bevel=0)
    # rotary cassette under the barrel, in front of the trigger
    c = V(0, -.163, .000)
    b = kit.lathe([(.036, -.048), (.043, -.044), (.043, .044), (.036, .048)], c, (0, -1, 0), "shell2", seg=56)
    fl = []
    m = frame(c, c + V(0, -1, 0))
    for k in range(6):
        a = k * math.pi / 3 + math.pi / 6
        q = m @ V(math.cos(a) * .0495, math.sin(a) * .0495, 0)
        fl.append(kit.rod(q + V(0, .030, 0), q - V(0, .10, 0), .0115, "shell2", seg=24))
        a -= math.pi / 6
        q = m @ V(math.cos(a) * .0265, math.sin(a) * .0265, .05)
        fl.append(kit.rod(q + V(0, .012, 0), q - V(0, .10, 0), .0098, "shell2", seg=28))
    cut(b, *fl, bevel=.0015)
    for k in range(6):
        a = k * math.pi / 3
        q = m @ V(math.cos(a) * .0265, math.sin(a) * .0265, .040)
        disc(q, (0, -1, 0), .0092, .008, "brass" if k != 2 else "polymer", seg=24, bevel=.001)
    disc(c + V(0, -.050, 0), (0, 1, 0), .011, .008, "anodized", seg=28)
    ring_of(screw, c + V(0, -.054, 0), (0, -1, 0), .0065, 3, r=.0018)
    for y in (.052, -.056):                      # yokes carrying the cassette
        prism([(-.030, .034), (.030, .034), (.034, .012), (.012, -.012), (-.012, -.012), (-.034, .012)], .006, "graphite", axis="y", at=c.y + y, bevel=.0015)
    # wide barrel with heat shield and choke
    zb = .058
    rod((0, -.18, zb), (0, -.400, zb), .0150, "gunmetal", seg=40)
    sh = kit.lathe([(.0205, 0), (.0235, 0), (.0235, .175), (.0205, .175), (.0205, 0)], (0, -.200, zb), (0, -1, 0), "graphite", seg=48)
    vents = []
    for k in range(6):
        for t in range(4):
            a = t * math.pi / 2 + math.pi / 4 * 0
            p = V(math.cos(a) * .022, -.222 - k * .026, zb + math.sin(a) * .022)
            vents.append(kit.box((.012 if t % 2 else .02, .016, .02 if t % 2 else .010), p, "graphite", bevel=0))
    cut(sh, *vents, bevel=.0008)
    d = kit.lathe([(.0195, 0), (.0215, .004), (.0215, .050), (.0195, .054)], (0, -.374, zb), (0, -1, 0), "gunmetal", seg=48)
    cut(d, kit.rod((0, -.385, zb), (0, -.50, zb), .0118, "gunmetal", seg=36), *[bit((.0035, .030, .1), (x, -.424, zb), "gunmetal") for x in (-.016, .016)], bevel=.0012)
    prism([(-.198, .034), (-.305, .034), (-.300, .018), (-.225, .012), (-.198, .014)], .030, "graphite", bevel=.004, taper=.86)
    # rail, low reflex sight, charging handle, port, screws
    rail((0, .045, .094), (0, -.165, .094), (0, 0, 1))
    pod((0, -.020, .108), (0, -.078, .108), [(0, .015, .006, .5), (1, .015, .006, .5)], "graphite", bevel=.0015)
    f = kit.box((.032, .008, .032), (0, -.066, .127), "graphite", bevel=0)
    cut(f, bit((.025, .05, .024), (0, -.066, .128), "graphite"), bevel=.0012)
    box((.025, .002, .024), (0, -.067, .128), "lensblue", bevel=0)
    for s in (-1, 1):
        box((.011, .019, .009), (s * .029, -.036, .072), "anodized", bevel=.0015)
        for k in range(3):
            box((.012, .0014, .0095), (s * .0295, -.042 + k * .006, .072), "polymer", bevel=0)
        box((.003, .066, .019), (s * .0255, .110, .056), "gunmetal", bevel=.001)
        box((.004, .072, .003), (s * .0265, .110, .0675), "graphite", bevel=.0008)
        screws([(s * .0258, y, z) for y, z in ((.245, .060), (.170, .064), (.040, .046), (.075, .044), (-.090, .044), (-.120, .044), (-.192, .066))], (s, 0, 0), .0036)
        screws([(s * .0225, y, z) for y, z in ((.112, .010), (.252, -.040), (.252, .012), (-.112, .020))], (s, 0, 0), .0034)
        stencil("SCUPPER 23 MM", (s * .0272, -.150, .058), .0085, "mark", normal=(s, 0, 0))
    torus((0, .262, -.064), (1, 0, 0), .010, .0026, "steel", seg=24)
