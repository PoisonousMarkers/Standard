"""LOCKER in style C: low four-wheel rocket carrier, two nine-tube pods on a turning mount, amber core at the back."""
import math

import kit
import real as R
import style_c
from style_c import *  # noqa: F401,F403
from style_c import hull, mirror, slab, bit, pod, bellows, screws, airless, drum_sensor

paint("nose", "#8E8B80", under="#8A8B8C", rough=.5, wear=.3, dust=.5, streak=.1, grain=.0012, bump=.03, rv=.12)
LIB["core_glass"] = dict(col="#D9700E", emit=.42)
LIB["core_deep"] = dict(col="#8A3A06", emit=.22)
LIB["lamp"] = dict(col="#EAF2FF", emit=4)

_plain_build = R._build


def _build(m, scale):
    """Kit materials, plus amber glass: brighter where the eye looks straight in, dark at the edges, with a clear coat."""
    _plain_build(m, scale)
    if m.name in ("core_glass", "core_deep"):
        nt = m.node_tree
        b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
        b.inputs["Roughness"].default_value = .12
        b.inputs["Coat Weight"].default_value = 1
        lw, mp = nt.nodes.new("ShaderNodeLayerWeight"), nt.nodes.new("ShaderNodeMapRange")
        lw.inputs[0].default_value = .5
        e = LIB[m.name]["emit"]
        mp.inputs[1].default_value, mp.inputs[2].default_value = 0, .85
        mp.inputs[3].default_value, mp.inputs[4].default_value = e * 1.5, e * .15
        nt.links.new(lw.outputs["Facing"], mp.inputs[0])
        nt.links.new(mp.outputs[0], b.inputs["Emission Strength"])


R._build = _build

TILT = math.radians(20)
PIVOT = V(0, 0, .634)
F, U = V(0, -math.cos(TILT), math.sin(TILT)), V(0, math.sin(TILT), math.cos(TILT))
PX = .411                                       # pod centre, left and right
WHEEL = V(.502, .338, .180)


def _P(x, f, u):
    """Pod space (x, forward, up) to the world, tilted 20 degrees about the trunnion."""
    return PIVOT + V(x, 0, 0) + F * f + U * u


def _pb(size, at, m, cutter=False, bevel=.003, rx=0):
    rot = (-math.degrees(TILT) + rx, 0, 0)
    return kit.box(size, _P(*at), m, rot=rot, bevel=0) if cutter else box(size, _P(*at), m, rot=rot, bevel=bevel)


def _ring(cx, f, w, lo, hi, k):
    return [_P(cx + x, f, u) for x, u in ((w - k, lo), (w, lo + k), (w, hi - k), (w - k, hi), (-w + k, hi), (-w, hi - k), (-w, lo + k), (-w + k, lo))]


# ------------------------------------------------------------------------------------------------ rocket pod
def _rocket_pod(s):
    part("pod_L" if s > 0 else "pod_R")
    cx, W, LO, HI = s * PX, .264, -.222, .240
    n, t = V(s, 0, 0), V(0, 0, 0)
    tubes = [(cx + a * .1535, .004 + b * .1470) for a in (-1, 0, 1) for b in (-1, 0, 1)]
    holes = [kit.rod(_P(x, .185, u), _P(x, .6, u), .0665, "shell", seg=48) for x, u in tubes]
    cuts = holes + [
        _pb((2, .0035, 2), (cx, .175, 0), "shell", True), _pb((2, .0035, 2), (cx, -.215, 0), "shell", True),      # panel gaps round the body
        _pb((.05, .20, .150), (cx + s * W, -.030, .060), "shell", True),                                         # recess for the service hatch
    ]
    hull([_ring(cx, -.372, W - .060, -.054, HI - .060, .046), _ring(cx, -.345, W - .034, -.080, HI - .034, .050), _ring(cx, -.215, W, -.147, HI, .050),
          _ring(cx, -.060, W, LO, HI, .050), _ring(cx, .322, W, LO, HI, .050), _ring(cx, .336, W - .012, LO + .012, HI - .012, .046)], "shell", .005, cuts)
    # dark inner body behind the gaps, with the same nine bores
    i = .010
    inner = [_ring(cx, -.360, W - .068, -.044, HI - .068, .046), _ring(cx, -.340, W - .044, -.070, HI - .044, .046), _ring(cx, -.215, W - i, -.147 + i, HI - i, .046), _ring(cx, -.060, W - i, LO + i, HI - i, .046),
             _ring(cx, .322, W - i, LO + i, HI - i, .046)]
    core = hull(inner, "graphite", 0)
    cut(core, *[kit.rod(_P(x, .185, u), _P(x, .6, u), .0665, "graphite", seg=48) for x, u in tubes],
        _pb((.05, .20, .150), (cx + s * W, -.030, .060), "graphite", True), bevel=0)
    # muzzle block: dark, bolted into the shell, nine through holes
    front = [_ring(cx, f, W - i, LO + i, HI - i, .042) for f, i in ((.318, .014), (.380, .014), (.396, .024))]
    hull(front, "graphite", .003, [kit.rod(_P(x, .25, u), _P(x, .6, u), .0655, "graphite", seg=48) for x, u in tubes])
    for x, u in tubes:
        c = _P(x, .396, u)
        lathe([(.0595, -.200), (.0595, .002), (.0615, .009), (.0665, .010), (.0695, .006), (.0695, -.004), (.0655, -.006), (.0655, -.200), (.0595, -.200)], c, F, "graphite", seg=56, angle=28)
        torus(c + F * .008, F, .0640, .0032, "gunmetal", seg=56, rseg=8)
        disc(c - F * .198, F, .060, .004, "polymer", bevel=0)
        for d in (.030, .150):
            torus(c - F * d, F, .0592, .0022, "polymer", seg=40, rseg=6)
        lathe([(.0475, -.195), (.0475, -.125), (.0465, -.122), (.0465, -.116), (.0475, -.113), (.0455, -.094), (.038, -.074), (.026, -.058), (.0135, -.049)], c + F * .012, F, "nose", seg=40, angle=40)
        lathe([(.0135, -.050), (.0125, -.043), (.007, -.039), (0, -.038)], c + F * .012, F, "anodized", seg=24)
    screws([_P(cx + a * .0768, .396, .004 + b * .0735) for a in (-1, 1) for b in (-1, 1)], F, .0062)
    screws([_P(cx + a * .0768, .396, u) for a in (-1, 1) for u in (LO + .043, HI - .043)] + [_P(cx + a * .222, .396, .004 + b * .0735) for a in (-1, 1) for b in (-1, 1)], F, .0045)
    # outside: service hatch with louvres, set into its recess
    X = cx + s * W
    _pb((.012, .188, .138), (X - s * .010, -.030, .060), "shell2", bevel=.004)
    screws([_P(X - s * .004, -.030 + a * .080, .060 + b * .055) for a in (-1, 1) for b in (-1, 1)], n, .0052)
    grille(_P(X + s * .001, -.055, .060), .085, .070, 5, normal=n, up=U, depth=.010)
    _pb((.010, .030, .050), (X - s * .002, .038, .060), "graphite", bevel=.003)
    screws([_P(X, a, b) for a in (.205, .300) for b in (-.150, .165)] + [_P(X, a, .165) for a in (-.190, .150)] + [_P(X - s * .034 * (-.215 - a) / .13, a, b) for a, b in ((-.240, .135), (-.320, .120), (-.240, -.050))] + [_P(X, a, -.150) for a in (.150, .020)], n, .0052)
    # latches over the front panel gap, lift eyes, top panel
    for b in (-.045, .085):
        _pb((.012, .060, .024), (X + s * .003, .175, b), "graphite", bevel=.003)
        screws([_P(X + s * .009, .175 + a, b) for a in (-.020, .020)], n, .0040)
    for f in (-.170, .245):
        c = _P(cx, f, HI)
        beam(c - F * .020, c + F * .020, (.030, .008), (.030, .008), "graphite", up=U, bevel=.002)
        torus(c + U * .012, V(1, 0, 0), .015, .0045, "steel", seg=24)
    screws([_P(cx + a * .180, f, HI) for a in (-1, 1) for f in (.205, .300, .145, -.185)] + [_P(cx + a * .165, f, HI - .034 * (-.215 - f) / .13) for a in (-1, 1) for f in (-.245, -.320)], U, .0050)
    grille(_P(cx, -.02, HI + .001), .200, .070, 5, normal=U, up=F, depth=.010)
    # back: dark blast door with louvres, hinges and the umbilical plug
    B = -F
    hull([_ring(cx, f, w, a, b, .040) for f, w, a, b in ((-.360, .186, -.032, HI - .078), (-.384, .186, -.032, HI - .078), (-.390, .178, -.024, HI - .086))], "graphite", .003)
    for a in (-1, 1):
        grille(_P(cx + a * .080, -.3915, .067), .122, .116, 6, normal=B, up=U, depth=.012)
        _pb((.050, .022, .020), (cx + a * .100, -.386, HI - .076), "alu", bevel=.004)
    screws([_P(cx + a, -.390, b) for a in (-.166, 0, .166) for b in (-.012, .144)], B, .0055)


# ------------------------------------------------------------------------------------------------ chassis
def _corner(sx, sy):
    """Folding arm with its motor between the wheels, damper, mudguard and wheel."""
    part("fold")
    ax = V(sx, 0, 0)
    hip, hub = V(sx * .386, sy * .088, .292), V(sx * .386, sy * WHEEL.y, WHEEL.z)
    disc(hip - ax * .035, ax, .064, .05, "graphite")
    disc(hip, ax, .056, .046, "graphite")
    actuator(hip + ax * .088, ax, .066, .120, body="graphite", face="graphite")
    rod(hip, hub, .020, "carbon", seg=24)
    pod(hip.lerp(hub, .10), hip.lerp(hub, .80), [(0, .019, .036, .5), (.2, .022, .044, .5), (.7, .022, .040, .5), (1, .018, .030, .5)], "shell", up=(0, 0, 1),
        gaps=(.55,), core="graphite", bevel=.004)
    disc(hub, ax, .058, .044, "graphite")
    disc(hub - ax * .024, ax, .040, .010, "alu")
    ring_of(screw, hub - ax * .029, -ax, .031, 6, r=.0040)
    screws([hip.lerp(hub, q) - ax * .022 + V(0, 0, o) for q, o in ((.24, .016), (.24, -.016), (.66, .0))], -ax, .0045)
    cylinder(V(sx * .372, sy * .405, .322), hub.lerp(hip, .14) + V(-sx * .012, 0, .028), .0125, barrel="graphite")
    loom([V(sx * .335, sy * .19, .325), V(sx * .365, sy * .215, .318), V(sx * .372, sy * .275, .272), V(sx * .362, sy * .325, .235), V(sx * .366, sy * .340, .195)], n=3, r=.0048, spread=.005,
         seed=5 + sx + 2 * sy)
    # mudguard: thin ceramic arch on two dark brackets
    path = [(.158, .356), (.196, .384), (.396, .384), (.478, .342), (.512, .284)]
    rings = []
    for i, (y, z) in enumerate(path):
        p0, p1 = path[max(0, i - 1)], path[min(len(path) - 1, i + 1)]
        ty, tz = p1[0] - p0[0], p1[1] - p0[1]
        k = math.hypot(ty, tz)
        ny, nz = -tz / k, ty / k
        h = .021 / max(.2, math.cos(math.atan2(tz, ty) - math.atan2(path[i][1] - p0[1], path[i][0] - p0[0])) if i else 1)
        x0, x1, c = .414, .591, .013
        sec = [(x0, 0), (x1, -.016), (x1, h - c), (x1 - c * 1.6, h), (x0 + c, h), (x0, h - c * .7)]
        rings.append([V(sx * x, sy * (y + ny * o), z + nz * o) for x, o in sec])
    hull(rings, "shell", .0035, [bit((.3, .0035, .2), (sx * .5, sy * .345, .39))])
    box((.150, .16, .010), (sx * .505, sy * .32, .381), "graphite", bevel=0)
    for y in (.235, .365):
        beam((sx * .325, sy * y, .340), (sx * .428, sy * y, .381), (.026, .012), (.026, .010), "graphite", bevel=.002)
    screws([(sx * x, sy * y, .4045) for x in (.440, .562) for y in (.220, .322, .372)], (0, 0, 1), .0048)
    part("wheel_" + ("F" if sy < 0 else "R") + ("L" if sx > 0 else "R"))
    airless((sx * WHEEL.x, sy * WHEEL.y, WHEEL.z), sx, WHEEL.z, .165)


def _case():
    part("case")
    half = [(0, .138), (.235, .138), (.318, .205), (.326, .262), (.318, .300), (.262, .358), (0, .362)]

    def ring(y, sw, zs, zo=0):
        return [V(x * sw, y, .262 + (z - .262) * zs + zo) for x, z in mirror(half)]
    cuts = [slab("z", .268, .026), bit((1.4, .0035, .5), (0, -.300, .52)), bit((1.4, .0035, .5), (0, .300, .52))]
    hull([ring(-.478, .74, .52), ring(-.448, .87, .76), ring(-.330, 1, 1), ring(.330, 1, 1), ring(.448, .87, .76), ring(.478, .74, .52)], "shell", .006, cuts,
         core="glass", inset=.007)
    prism([(-.36, .142), (-.30, .112), (.30, .112), (.36, .142)], .34, "graphite", bevel=.005)
    for sy in (-1, 1):
        n = V(0, sy, 0)
        # ends: intake below the glass band, three cameras in it, tow eyes
        box((.300, .012, .044), (0, sy * .480, .2305), "graphite", bevel=.003)
        grille((0, sy * .4915, .2305), .250, .028, 3, normal=n, depth=.012)
        for x in ((-.085, 0, .085) if sy < 0 else (-.085, .085)):
            optic((x, sy * .4835, .268), n, .0115, depth=.014)
        for s in (-1, 1):
            box((.036, .040, .030), (s * .188, sy * .474, .222), "alu", bevel=.004)
            torus((s * .188, sy * .500, .222), (1, 0, 0), .015, .0052, "steel", seg=24)
            screws([(s * .205, sy * .481, .293), (s * .120, sy * .481, .293)], n, .0045)
        for sx in (-1, 1):
            _corner(sx, sy)
            part("case")
    # deck: battery hatch in front of the mount, two flush louvres behind it
    box((.170, .100, .006), (0, -.385, .3592), "shell2", bevel=.002)
    screws([(a * .072, -.385 + b * .038, .3630) for a in (-1, 1) for b in (-1, 1)], (0, 0, 1), .0045)
    box((.046, .018, .008), (0, -.408, .3650), "graphite", bevel=.002)
    for s in (-1, 1):
        grille((s * .165, .395, .3635), .100, .050, 5, normal=(0, 0, 1), up=(0, 1, 0), depth=.008)
        screws([(s * x, y, .3605) for x in (.225,) for y in (-.40, -.33, -.27, .27, .33, .40)], (0, 0, 1), .0048)


# ------------------------------------------------------------------------------------------------ mount, lamp and core
def _turret():
    part("turret")
    c = V(0, .0, 0)
    disc((0, 0, .366), (0, 0, 1), .215, .016, "graphite", seg=72)
    ring_of(screw, (0, 0, .3735), (0, 0, 1), .200, 24, r=.0042)
    disc((0, 0, .380), (0, 0, 1), .180, .018, "rubber", seg=72)
    disc((0, 0, .392), (0, 0, 1), .165, .012, "graphite", seg=72)
    # pedestal and head: dark structure, ceramic cap and cheeks
    prism([(-.215, .396), (.165, .396), (.150, .470), (.125, .800), (-.120, .800), (-.225, .745), (-.255, .600)], .150, "graphite", bevel=.008)
    side = [(-.262, .588), (-.205, .470), (-.150, .440), (.060, .440), (.060, .490), (-.110, .505), (-.170, .560), (-.200, .690), (-.240, .700)]
    for s in (-1, 1):
        prism(side, .012, "shell", axis="x", at=s * .080, bevel=.003)
        screws([(s * .086, y, z) for y, z in ((-.222, .585), (-.165, .482), (.035, .465), (-.215, .680))], (s, 0, 0), .0042)
        # trunnion: sealed tilt motor, bellows and mounting plate on the pod
        ax = V(s, 0, 0)
        disc((s * .083, 0, .634), ax, .094, .018, "graphite", seg=56)
        ring_of(screw, V(s * .092, 0, .634), ax, .084, 12, r=.0040)
        bellows((s * .088, 0, .634), (s * .134, 0, .634), .074, 3)
        disc((s * .141, 0, .634), ax, .092, .014, "alu", seg=56)
        # pod harness
        loom([V(s * .070, -.14, .775), V(s * .096, -.165, .800), V(s * .122, -.150, .800), V(s * .140, -.120, .775), V(s * .152, -.10, .745)], n=3, r=.0046, spread=.005, seed=8 + s)
    # pedestal front: louvre, cable run up to the lamp
    n = V(0, -.98, -.19).normalized()
    pf = V(0, -.2365, .505)
    up = V(0, -.19, .98).normalized()
    box((.110, .010, .120), pf, "graphite", rot=(11, 0, 0), bevel=.003)
    grille(pf + n * .008 + up * .008, .078, .070, 5, normal=n, up=up, depth=.010)
    screws([pf + n * .005 + V(a * .047, 0, 0) + up * b for a in (-1, 1) for b in (-.050, .050)], n, .0036)
    for s in (-1, 1):
        loom([V(s * .105, -.135, .395), V(s * .100, -.165, .420), V(s * .092, -.205, .455), V(s * .070, -.248, .520), V(s * .058, -.252, .580), V(s * .050, -.235, .610)], n=3, r=.0046, spread=.004, seed=21 + s)
    cap = [(0, .792), (.082, .792), (.086, .812), (.062, .846), (0, .848)]

    def cr(y, sw, z0, z1):
        return [V(x * sw, y, z0 + (z - .792) / .056 * (z1 - z0)) for x, z in mirror(cap)]
    hull([cr(-.262, .82, .716, .748), cr(-.235, .95, .736, .782), cr(-.130, 1, .794, .846), cr(.110, 1, .794, .846), cr(.150, .84, .792, .828)], "shell", .004,
         [slab("y", -.055, .0035)], core="graphite", inset=.005)
    screws([(a * .045, y, .8455) for a in (-1, 1) for y in (-.105, -.080, -.030)], (0, 0, 1), .0040)
    part("sensor")
    disc((0, .045, .850), (0, 0, 1), .044, .012, "graphite", seg=40)
    drum_sensor((0, .045, .855), .038, .062)
    # round lamp in a deep hood
    part("lamp")
    z = .648
    lathe([(.050, .0), (.066, .004), (.066, .020), (.061, .024), (.061, .032), (.066, .036), (.066, .050), (.061, .054), (.061, .062), (.069, .068), (.070, .104), (.066, .110), (.058, .110),
           (.054, .098), (.054, .080), (.050, 0)], (0, -.238, z), (0, -1, 0), "graphite", seg=64, angle=28)
    lathe([(.0545, .088), (.046, .080), (.040, .078), (.040, .070), (.0545, .070), (.0545, .088)], (0, -.238, z), (0, -1, 0), "alu", seg=56, angle=60)
    disc((0, -.314, z), (0, -1, 0), .0405, .006, "lamp", seg=48, bevel=0)
    torus((0, -.319, z), (0, 1, 0), .0405, .0028, "anodized", seg=48)
    ring_of(screw, (0, -.3475, z), (0, -1, 0), .062, 8, start=.39, r=.0030)

    # power core: amber glass cell in a dark cage, on its own rails behind the mount
    part("core")
    y0, zc = .215, .594
    box((.200, .060, .220), (0, .165, zc), "carbon", bevel=.004)
    frame_ = kit.box((.262, .120, .300), (0, y0 + .035, zc), "graphite", bevel=0)
    cut(frame_, kit.box((.214, .10, .252), (0, y0 + .070, zc), "graphite", bevel=0), kit.box((.4, .050, .205), (0, y0 + .040, zc), "graphite", bevel=0), bevel=.005)
    box((.222, .062, .258), (0, y0 + .030, zc), "core_deep", bevel=.010)
    for i in range(5):
        x = (i - 2) * .0425
        rod((x, y0 + .058, zc - .124), (x, y0 + .058, zc + .124), .0178, "core_glass", seg=32)
    for h in (-.052, .052):
        box((.236, .012, .014), (0, y0 + .084, zc + h), "graphite", bevel=.003)
        for s in (-1, 1):
            box((.012, .070, .014), (s * .1245, y0 + .055, zc + h), "graphite", bevel=.003)
    screws([(s * .119, y0 + .095, zc + h) for s in (-1, 1) for h in (-.137, -.090, 0, .090, .137)] + [(0, y0 + .095, zc + h) for h in (-.138, .138)], (0, 1, 0), .0048)
    box((.075, .024, .020), (0, y0 + .070, zc + .158), "alu", bevel=.004)
    for s in (-1, 1):
        beam((s * .070, .10, .425), (s * .070, y0 + .080, .425), (.022, .026), (.022, .020), "graphite", bevel=.003)
        loom([V(s * .085, y0 + .055, .450), V(s * .095, y0 + .075, .425), V(s * .110, y0 + .065, .392), V(s * .130, y0 + .030, .372), V(s * .150, y0 + .0, .360)], n=3, r=.005, spread=.005, seed=14 + s)


def locker():
    """1.36 m rocket carrier."""
    _case()
    _turret()
    for s in (-1, 1):
        _rocket_pod(s)
