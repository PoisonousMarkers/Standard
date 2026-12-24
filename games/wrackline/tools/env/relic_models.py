"""What this world's machines left on the flats, as ready-made pieces: python relic_models.py [textures] [name ...]    (all without names)

Writes assets/models/env/relic_<name>.glb and, for the large ones, relic_<name>_far.glb. Shapes and the shared picture: relic_kit.py.
Where they stand and what happened there: relics.py. No collision box ends between .4 and .6 or between 2.2 and 2.4 m over the silt.
"""
import math, sys
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent))
from relic_kit import Kit, V, unit, texture

GAME = Path(__file__).resolve().parents[2]
MODELS, FAR = {}, set()
def model(far=False, seed=1):
    def add(f): MODELS[f.__name__] = (f, seed); far and FAR.add(f.__name__); return f
    return add


# --- Parts that several of them have ----------------------------------------------------------------------------------------------
TEN = [(0, 1), (.55, 1), (1, .45), (1, -.45), (.55, -1), (0, -1), (-.55, -1), (-1, -.45), (-1, .45), (-.55, 1)]      # (z, y) of a hull's frame, from the middle of the deck round by +z
EIGHT = [(.6, 1), (1, .55), (1, -.55), (.6, -1), (-.6, -1), (-1, -.55), (-1, .55), (-.6, 1)]
def ringx(x, w, h, shape=TEN, y=0.0, z=0.0): return np.array([(x, y + b * h, z + a * w) for a, b in shape])


def wheel(k, c, axis, r=.55, w=.34, bare=False):
    """An airless wheel: a tread of blocks on a band, spokes, a drum with bolts."""
    a = unit(axis); c = np.asarray(c, float); u = unit(np.cross(a, (0, 1, 0) if abs(a[1]) < .9 else (1, 0, 0))); v = np.cross(a, u); d = lambda t: u * math.cos(t) + v * math.sin(t)
    k.turned(c, a, [(-w * .46, r * .74, "rubber"), (-w / 2, r * .80, "rubber"), (-w / 2, r * .90), (-w * .42, r * .955), (w * .42, r * .955), (w / 2, r * .90), (w / 2, r * .80), (w * .46, r * .74), (-w * .46, r * .74)], "rubber", 26)
    if k.far: k.drum(c - a * w * .3, c + a * w * .3, r * .74, "mech"); return
    n = 22
    for i in range(n if not bare else n // 2):
        for sg in (-1, 1): t = (i + (.25 if sg > 0 else 0)) * math.tau / n; p, q = c + a * sg * w * .02 + d(t) * r * .975, c + a * sg * w * .49 + d(t + .12) * r * .96; k.beam(p, q, r * .13, r * .09, "rubber", up=d(t))
    for i in range(12): t = i * math.tau / 12; k.beam(c + d(t) * r * .40, c + d(t + .22) * r * .75, w * .7, .018, "mech", up=np.cross(a, d(t)))
    k.hub(c, a, r * .44, w * 1.02, 3, "slate", 8, 18)


def leg(k, hip, knee, ankle, toe, s=1.0, out=(0, 0, 1), torn=(), toes=True, thigh=1.0, bare=(), foot_up=(0, 1, 0)):
    """A walker's leg: drums at the joints, clad thigh and shin, rams behind them, a foot with three toes. s: 1 for the largest."""
    hip, knee, ankle, toe, out = (np.asarray(q, float) for q in (hip, knee, ankle, toe, out)); d = unit(knee - hip); ax = unit(np.cross(d, unit(ankle - knee))); ax = ax if ax @ out > 0 else -ax; f = np.cross(d, ax)
    k.hub(hip, ax, .74 * s, 1.35 * s, 6); a = hip + d * .5 * s; e = hip + (knee - hip) * thigh
    k.limb(a, e - d * .42 * s * (thigh == 1), [(0, .40 * s, .60 * s), (.22, .52 * s, .74 * s), (.30, .52 * s, .74 * s), (.72, .46 * s, .60 * s), (.78, .45 * s, .58 * s), (1, .32 * s, .42 * s)], f, "shell", 8, .05 * s, .013, {(1, j): "slate" for j in range(8)}, bare, torn, bolts=.022 * s, caps=("mech", "black" if thigh < 1 else "mech"), ribs=.12 * s)
    if thigh < 1:                                                    # torn off: bones, hoses, a ram that hangs
        g = k.g; k.beam(e - d * .3, e + d * .75 * s, .22 * s, .30 * s, "mech", up=f, w2=.12 * s, h2=.2 * s)
        for i in range(9): t = g.uniform(0, 6.28); o = (ax * math.cos(t) * .26 + f * math.sin(t) * .34) * s; l = g.uniform(.6, 1.9) * s; k.tube([e + o - d * .3, e + o + d * l * .35, e + o * 1.5 + d * l * .6 - V(0, l * .25, 0), e + o * 1.9 + d * l * .6 - V(0, l * .8, 0)], g.uniform(.022, .05) * s, "rubber", 6, 4)
        k.ram(hip + f * .72 * s + d * .3, e + f * .62 * s - d * .2, .11 * s); return
    for sg in (-1, 1): k.ram(hip + d * .55 * s - f * .92 * s + ax * sg * .26 * s, knee - d * .35 * s - f * .62 * s + ax * sg * .22 * s, .115 * s)
    k.hub(knee, ax, .60 * s, 1.16 * s, 5); d2 = unit(ankle - knee); f2 = np.cross(d2, ax)
    k.limb(knee + d2 * .42 * s, ankle - d2 * .30 * s, [(0, .30 * s, .40 * s), (.14, .40 * s, .54 * s), (.50, .36 * s, .46 * s), (.55, .35 * s, .44 * s), (.92, .24 * s, .29 * s), (1, .20 * s, .24 * s)], f2, "shell", 8, .045 * s, .012, {(2, j): "slate" for j in range(8)}, bolts=.020 * s)
    k.plate([knee + ax * i * .34 * s + d2 * j * s - f2 * (.66 - .10 * abs(j)) * s for i, j in ((-1, -.34), (1, -.34), (1.1, .1), (.7, .62), (-.7, .62), (-1.1, .1))], -f2, .07 * s, .02, "slate", .024 * s)
    k.ram(knee + d2 * .55 * s + f2 * .60 * s, ankle - d2 * .1 * s + f2 * .34 * s, .095 * s); k.tube([knee + ax * .5 * s, knee + ax * .62 * s + d2 * .5 * s, knee + ax * .48 * s + d2 * 1.4 * s, ankle + ax * .36 * s - d2 * .3 * s], .045 * s, "rubber", 6, 5)
    k.hub(ankle, ax, .40 * s, .82 * s, 4, bolts=6); d3 = unit(toe - ankle); f3 = np.cross(d3, ax); k.limb(ankle + d3 * .3 * s, toe, [(0, .20 * s, .26 * s), (.3, .27 * s, .34 * s), (1, .22 * s, .22 * s)], f3, "slate", 8, .035 * s, .012)
    if not toes: return
    k.drum(toe - ax * .42 * s, toe + ax * .42 * s, .27 * s, "mech", .03, 16); up = unit(foot_up); fw = unit(d3 - up * (d3 @ up) + 1e-3 * ax); sd = np.cross(up, fw)
    for t, l in ((-38, 1.25), (0, 1.5), (38, 1.25), (180, .85)):
        t = math.radians(t); w = fw * math.cos(t) + sd * math.sin(t); p = toe + w * .22 * s; m = p + w * l * .5 * s + up * .10 * s; q = p + w * l * s - up * .16 * s; k.beam(p, m, .36 * s, .34 * s, "slate", up, .34 * s, .26 * s, .05 * s); k.beam(m, q, .30 * s, .24 * s, "steel", up, .12 * s, .06 * s, .03 * s); k.drum(m - np.cross(up, w) * .20 * s, m + np.cross(up, w) * .20 * s, .13 * s, "mech", .015, 10)


def fan(k, c, n, r, depth=.36, blades=5, broken=0, arm=None, gone=()):
    """A ducted rotor: a ring of pale plates over a dark duct, its motor on three stays."""
    c, x, y, z = k.frame(c, n, (1, 0, 0) if abs(unit(n)[0]) < .9 else (0, 0, 1)); m = 14; at = lambda t, q, h: c + (x * math.cos(t) + y * math.sin(t)) * q + z * h
    k.turned(c, z, [(-depth * .5, r * 1.02), (-depth * .5, r * .97), (depth * .45, r * .93), (depth * .5, r * 1.0)], "mech", 28); sec = [(1.02, -.5), (1.13, -.24), (1.15, .18), (1.05, .5), (.98, .53)]
    for i in range(m):
        if i in gone: k.beam(at((i + .5) * math.tau / m, r * 1.03, -.1), at((i + .5) * math.tau / m, r * 1.03, .1), .3, .03, "mech", up=x); continue
        a, b = i * math.tau / m, (i + 1) * math.tau / m
        for (r0, h0), (r1, h1) in zip(sec, sec[1:]): q = [at(a, r * r0, h0 * depth), at(b, r * r0, h0 * depth), at(b, r * r1, h1 * depth), at(a, r * r1, h1 * depth)]; k.plate(q, (q[0] + q[2]) / 2 - c + z * (h0 + h1) * .2, .022, .007, "slate" if i % 7 == 3 else "shell", gap=.006)
    k.turned(c, z, [(-depth * .55, 0), (-depth * .55, r * .10), (-depth * .2, r * .17), (depth * .3, r * .17), (depth * .55, r * .06), (depth * .55, 0)], "mech", 16)
    for i in range(3): t = i * math.tau / 3 + .4; k.beam(at(t, r * .1, -.12 * depth), at(t, r * .97, -.12 * depth), .06, .12, "mech", up=z)
    for i in range(blades):
        t = i * math.tau / blades; l = r * (.92 if i >= broken else k.g.uniform(.3, .6)); u = x * math.cos(t) + y * math.sin(t); w = np.cross(z, u); p = c + z * depth * .28; k.loft([[p + u * r * .15 - w * .05 - z * .02, p + u * r * .15 + w * .05 + z * .02, p + u * r * .15 + w * .05 + z * .035, p + u * r * .15 - w * .05 - z * .005], [p + u * l * .55 - w * .10 - z * .03, p + u * l * .55 + w * .08 + z * .03, p + u * l * .55 + w * .08 + z * .04, p + u * l * .55 - w * .10 - z * .02], [p + u * l - w * .06 - z * .01, p + u * l + w * .06 + z * .01, p + u * l + w * .06 + z * .02, p + u * l - w * .06]], "slate")


def aerial(k, p, l, lean=(0, 0, 0)): p = np.asarray(p, float); k.drum(p, p + V(0, .09, 0), .035, "mech", .01, 8); k.tube([p + V(0, .08, 0), p + V(0, l * .5, 0) + np.asarray(lean, float) * .3, p + V(0, l, 0) + np.asarray(lean, float)], .011, "rubber", 4)


# --- The large one --------------------------------------------------------------------------------------------------------------------
@model(True, 5)
def walker(k):
    """A walker of the largest kind on its side: deck to +z, belly and legs to -z. One leg still arches over the sand, one lies stretched out, one ends in a stump and one is gone."""
    Y = 1.62; g = k.g; k.push((0, Y, 0), 0, 100, 0)
    st = [(-5.0, 1.15, .75), (-4.2, 1.85, 1.30), (-2.75, 2.2, 1.68), (-2.05, 2.2, 1.72), (-.45, 2.28, 1.80), (1.1, 2.28, 1.80), (1.75, 2.2, 1.74), (3.2, 1.95, 1.45), (4.25, 1.25, .90)]; R = [ringx(x, w, h) for x, w, h in st]
    sl = {(2, j): "slate" for j in (0, 9, 3, 4, 5, 6)} | {(5, j): "slate" for j in (2, 3, 4, 5)} | {(0, 0): "slate", (0, 9): "slate", (7, 4): "slate", (7, 5): "slate", (3, 1): "slate", (4, 8): "slate"}
    k.clad(R, "shell", .06, .016, .018, skip={(3, 5), (4, 5), (3, 6)}, torn={(3, 4), (4, 6), (3, 7), (1, 5)}, other=sl, bare={(6, 6), (0, 3), (6, 0)}, bolts=.028, ribs=.24)
    for sg in (-.7, .7): k.beam((-3.6, -.9, sg), (3.2, -.9, sg), .16, .22, "mech")      # what shows through the hole: keel beams, a dead engine, tanks, trunks of cable
    k.turned((-.2, -.35, -.2), (1, 0, 0), [(-1.7, 0), (-1.7, .35), (-1.45, .62), (-.9, .62), (-.9, .72, "steel"), (-.7, .72), (-.7, .62), (.2, .62), (.2, .74, "steel"), (.4, .74), (.4, .58), (1.2, .50), (1.5, .22), (1.5, 0)], "mech", 20)
    for i in range(7): t = i * .62 - .5; k.tube([(-1.5, -.35 + .66 * math.sin(t), -.2 + .66 * math.cos(t)), (-.3, -.35 + .72 * math.sin(t + .2), -.2 + .72 * math.cos(t + .2)), (1.0, -.35 + .60 * math.sin(t), -.2 + .60 * math.cos(t))], .035, "steel", 6)
    for z in (-1.35, 1.2): k.drum((-1.9, -.4, z), (-.3, -.4, z), .34, "slate", .08, 14)
    for i in range(12): x = g.uniform(-1.8, 1.0); z = g.uniform(-1.3, .4); l = g.uniform(.5, 1.5); k.tube([(x, -1.0, z), (x + .1, -1.7, z + .1), (x + .2, -1.85 - l * .35, z + l * .5), (x + g.uniform(-.3, .3), -1.9 - l * .3, z + l)], g.uniform(.02, .045), "rubber", 6, 4)
    for x0, x1, z in ((-1.95, 1.7, .4),): k.tube([(x0, -1.5, z), (0, -1.45, z + .1), (x1, -1.55, z)], .07, "steel", 8)
    # the deck: a turret that has lost its gun, hatches, intakes, stacks, lifting eyes
    k.turned((-.2, 1.84, 0), (0, 1, 0), [(0, 1.05), (.10, 1.05, "edge2"), (.14, 1.0), (.14, .80), (.30, .80)], "mech", 28)
    for i in range(18): t = i * math.tau / 18; k.bolt((-.2 + math.cos(t) * .92, 1.98, math.sin(t) * .92), (0, 1, 0), .032)
    k.clad([[(-.2 + a * s, y, b * s * .82) for a, b in ((-1, -.5), (-.5, -1), (.6, -1), (1.15, -.35), (1.15, .35), (.6, 1), (-.5, 1), (-1, .5))] for y, s in ((2.14, 1.0), (2.42, 1.12), (2.95, .72))], "shell", .05, .014, .014, other={(0, j): "slate" for j in range(8)}, caps=("mech", "shell"), bare={(1, 2)}, bolts=.022); k.hatch((-.35, 2.95, 0), (0, 1, 0), (1, 0, 0), .5, .5); k.drum((.7, 2.5, 0), (1.25, 2.46, 0), .24, "mech", .04); k.drum((1.2, 2.46, 0), (1.42, 2.44, .02), .13, "steel", .02, 10)
    for sg in (-1, 1):
        k.vent((-3.45, 1.60, sg * .62), (-.17, 1, 0), (1, 0, 0), .8, .85, 6, .07); k.hatch((2.35, 1.72, sg * .55), (.12, 1, 0), (1, 0, 0), .62, .75); k.eyelet((1.42, 1.86, sg * .9), (0, 1, 0), (0, 0, 1), .10); k.eyelet((-2.4, 1.80, sg * .95), (0, 1, 0), (0, 0, 1), .10)
        k.turned((-4.35, 1.05, sg * .62), (-.45, .8, sg * .15), [(0, .26), (.75, .24), (.75, .30, "edge2"), (.98, .30), (.98, .22), (.3, .20), (.3, 0, "black")], "mech", 14)
    for x, j in ((.35, 1), (-1.2, 1), (2.5, 1)): k.vent((x, 1.42 if abs(x) < 2 else 1.18, -1.86 if abs(x) < 2 else -1.62), (0, .64, -.77), (0, 1, 0), .9, .42, 4, .05); k.hatch((x, 0, -2.36 if abs(x) < 2 else -2.16), (0, 0, -1), (0, 1, 0), .8, .7)
    for i in range(6): k.grip((3.0 - i * .0 + .0, -.9 + i * .34, -2.06 + .0), (3.4, -.9 + i * .34, -2.00), (.2, 0, -1), .018, .09)
    aerial(k, (-3.0, 1.75, .2), 1.6, (-.5, 0, .3)); k.pop()
    # head and neck
    k.bellows((4.1, Y - .1, .1), (5.2, 1.35, .35), .72, 5); k.push((6.35, 1.02, .55), 90 - 22, -13, 74); H = [(-1.25, .55, .50), (-.8, .92, .74), (.25, 1.02, .80), (.45, 1.02, .78), (1.1, .74, .50), (1.55, .40, .24)]      # local -z would be forward; here +z after the turn
    k.clad([[(a * w, b * h - .10 * (z > .9) , z) for a, b in EIGHT] for z, w, h in H], "shell", .05, .013, .015, other={(2, j): "slate" for j in range(8)} | {(3, 0): "slate", (4, 7): "slate", (1, 3): "slate"}, bare={(1, 1)}, bolts=.022, caps=("mech", "mech"), torn={(4, 3)})
    k.box((-.62, -.02, 1.14), (.62, .20, 1.44), .03, "mech"); 
    for x, r in ((-.42, .10), (-.14, .13), (.16, .08), (.42, .10)): k.turned((x, .09, 1.44), (0, 0, 1), [(0, r), (.12, r), (.12, r * .82), (.04, r * .78, "black"), (.04, 0)], "mech", 12)
    k.loft([[(-.72, .30, 1.0), (.72, .30, 1.0), (.72, .38, 1.0), (-.72, .38, 1.0)], [(-.60, .22, 1.72), (.60, .22, 1.72), (.60, .27, 1.72), (-.60, .27, 1.72)]], "slate"); aerial(k, (.5, .78, -.3), 1.1, (.2, 0, -.3)); aerial(k, (.35, .78, -.5), .7); k.pop()
    # legs
    leg(k, (2.9, 4.05, -.95), (4.7, 8.35, -3.3), (7.5, 4.35, -5.3), (8.5, .32, -6.3), 1.0, (1, 0, -1)); leg(k, (-2.9, 4.05, -.95), (-5.3, 7.5, -2.4), (-7, 4, -3), (-7, 1, -3), 1.0, (1, 0, -1), thigh=.52, torn={(4, j) for j in (1, 2, 5, 6)})
    leg(k, (-2.9, .15, -1.75), (-4.7, .95, -5.7), (-8.4, .62, -7.6), (-11.0, .45, -7.2), 1.0, (0, 1, 0), bare={(3, 2)}, foot_up=(.1, .8, -.5)); k.hub((2.9, .10, -1.7), (0, .3, -1), .70, 1.0, 5); 
    for i in range(7): a = g.uniform(-.5, .5); k.tube([(2.9 + a, .4, -2.0), (3.0 + a, .62, -2.6), (3.2 + a * 2, .1, -3.1), (3.4 + a * 3, .04, -3.4 - g.uniform(0, 1.0))], g.uniform(.03, .06), "rubber", 6, 4)
    for a, b, n in (((-4.4, 0, 1.75), (3.6, 0, 1.75), (0, 0, 1)), ((-1.9, .4, -1.75), (1.7, .4, -1.75), (0, 0, -1)), ((-6.9, 0, -7.55), (-5.3, 0, -6.6), (-.6, 0, -1))): k.weed(a, b, n, .9, .8)
    k.col(-.3, -.6, .15, 9.0, 4.5, 3.4); k.col(6.2, -.5, .5, 2.8, 2.65, 2.0, -20); k.col(-3.8, -.5, -3.9, 1.3, 2.0, 3.9, -65 + 90); k.col(-6.7, -.5, -6.75, 4.0, 1.65, 1.2, 27); k.col(-10.6, -.5, -7.3, 2.4, .9, 1.6); k.col(8.35, -.4, -6.15, .85, 3.2, .85); k.col(9.0, -.4, -6.6, 1.9, 1.25, 1.7)


@model(True, 6)
def leg_torn(k):
    """The leg it lost: hip drum torn out of its seat, knee bent, the foot in the air."""
    leg(k, (0, .62, 0), (4.2, 1.35, .5), (7.4, .55, -2.6), (9.2, 1.9, -3.3), 1.0, (0, 1, .2), bare={(1, 2), (3, 1)}, foot_up=(.6, .6, .3)); g = k.g
    for i in range(10): t = g.uniform(0, 6.28); r = g.uniform(.1, .5); l = g.uniform(.7, 1.8); p = V(-.1, .62 + r * math.sin(t), r * math.cos(t)); k.tube([p, p + V(-.4, .05, 0), V(p[0] - .6 - l * .4, .12, p[2] * 1.6), V(p[0] - .6 - l, .03, p[2] * 2.4)], g.uniform(.025, .055), "rubber", 6, 4)
    k.beam((-.9, .55, -.2), (0, .62, 0), .5, .42, "mech", w2=.6, h2=.7); k.weed((.8, 0, -.65), (3.4, 0, -.25), (0, 0, -1), 1.0, .8); k.weed((4.6, 0, .7), (6.8, 0, -1.4), (.7, 0, .7), .8, .8)
    k.col(2.3, -.4, .3, 4.8, 1.85, 1.3, -7); k.col(5.8, -.4, -1.05, 4.2, 1.6, 1.05, 44); k.col(8.4, .1, -3.0, 2.2, 1.95, 1.4, 20)


@model(True, 7)
def hauler(k):
    """A six-wheeled mule that went into a soft place nose first and was never pulled out."""
    k.push((0, .62, 0), 0, 0, -11); R = [ringx(x, w, h, EIGHT, y) for x, w, h, y in ((-2.25, .72, .30, .15), (-1.8, .98, .46, .08), (-.55, 1.02, .50, .05), (-.25, 1.02, .50, .05), (1.2, 1.0, .46, .02), (2.0, .82, .34, -.05), (2.4, .55, .20, -.1))]
    k.clad(R, "shell", .045, .013, .013, other={(2, j): "slate" for j in range(8)} | {(0, 7): "slate", (4, 3): "slate"}, bare={(3, 7), (4, 1)}, bolts=.02, torn={(1, 1)}, ribs=.1)
    k.hatch((1.55, .37, 0), (.35, 1, 0), (0, 0, 1), .8, .5); k.box((2.32, -.18, -.44), (2.52, -.02, .44), .02, "mech"); [k.drum((2.5, -.10, z), (2.57, -.10, z), .06, "steel", .01, 10) for z in (-.3, 0, .3)]
    # the bed: a frame of posts, one case still strapped in it
    for x in (-1.95, -.6):
        for z in (-.86, .86): k.beam((x, .45, z), (x, 1.42, z * 1.04), .09, .09, "mech", (1, 0, 0), c=.015)
    for z in (-.88, .88): k.beam((-2.0, 1.40, z), (-.5, 1.40, z), .08, .10, "slate", c=.015); k.beam((-1.95, .55, z), (-.6, 1.36, z), .05, .05, "steel")
    k.box((-1.85, .56, -.72), (-.75, 1.20, .12), .05, "slate"); k.vent((-1.3, .88, -.725), (0, 0, -1), (0, 1, 0), .5, .3, 4); 
    for x in (-1.6, -1.0): k.box((x - .04, .54, -.75), (x + .04, 1.225, .15), .008, "rubber")
    k.turned((-.9, .62, .5), (0, 1, 0), [(0, .24), (.12, .24, "edge2"), (.14, .16), (.3, .14)], "mech", 14)
    for i, x in enumerate((-1.65, -.1, 1.5)):
        for sg in (-1, 1):
            c = V(x, -.10 + .06 * i, sg * 1.42); k.hub((x, .10, sg * 1.02), (0, 0, 1), .22, .34, 3, bolts=6, n=16); k.beam((x, .10, sg * 1.14), c + V(.10, .03, -sg * .1), .16, .20, "shell", c=.03); k.ram((x - .32, .34, sg * 1.02), c + V(-.12, .16, -sg * .14), .05)
            if (i, sg) != (0, 1): wheel(k, c, (0, 0, 1), .56, .36, bare=(i == 2))
            else: k.drum(c - V(0, 0, .1), c + V(0, 0, .16), .14, "steel")
            k.plate([(x - .5, .60, sg * 1.10), (x + .5, .60, sg * 1.10), (x + .54, .56, sg * 1.64), (x - .54, .56, sg * 1.64)], (0, 1, 0), .04, .012, "shell", .018, back=True) if (i, sg) != (2, -1) else None
    aerial(k, (-2.0, .62, .7), 1.5, (-.3, 0, .1)); k.pop(); wheel(k, (-3.3, .12, 1.9), (.12, 1, .1), .56, .36); k.weed((-2.1, 0, -1.1), (1.9, 0, -1.1), (0, 0, -1), .7, .8); k.weed((-2.1, 0, 1.1), (1.9, 0, 1.1), (0, 0, 1), .7, .8)
    k.col(-1.15, -.6, 0, 2.6, 2.65, 3.2); k.col(1.25, -.6, 0, 2.3, 1.75, 3.2)


@model(True, 8)
def sentry(k):
    """A two-legged gun, sat down against its own back when the power went: knees up, one arm gone."""
    k.push((0, .60, .1), 0, 24, 6)
    k.clad([[(a * w, y, b * d) for a, b in ((-.5, -1), (.5, -1), (1, -.45), (1, .5), (.55, 1), (-.55, 1), (-1, .5), (-1, -.45))] for y, w, d in ((-.55, .42, .34), (-.3, .62, .50), (.35, .82, .62), (.45, .80, .60), (.85, .55, .42))], "shell", .04, .011, .012, other={(2, j): "slate" for j in range(8)} | {(1, 0): "slate", (3, 4): "slate"}, bare={(3, 7)}, torn={(1, 2)}, ribs=.08, bolts=.018)
    k.vent((0, .05, .60), (0, .1, 1), (0, 1, 0), .6, .34, 5); k.clad([[(a * w, .98 + b * h, z) for a, b in EIGHT] for z, w, h in ((-.62, .14, .06), (-.45, .22, .12), (.10, .24, .14), (.25, .16, .09))], "shell", .02, .007, .006, caps=("black", "mech")); k.box((-.12, .95, -.70), (.12, 1.0, -.6), .01, "mech")
    for sg in (-1, 1): k.hub((sg * .92, .48, 0), (1, 0, 0), .24, .40, 4, bolts=6, n=18)
    k.limb((-1.02, .40, -.1), (-1.25, -.35, -.55), [(0, .12, .15), (.3, .17, .20), (1, .13, .15)], (0, 0, 1), "shell", 8, .025, .008); k.drum((-1.25, -.3, -.4), (-1.3, -.55, -1.0), .17, "slate", .03); k.turned((-1.3, -.55, -1.0), (-.08, -.22, -.95), [(0, .13), (.2, .12), (.2, .07), (1.0, .06), (1.0, .09, "edge2"), (1.25, .09), (1.25, .05), (1.1, .045), (1.1, 0, "black")], "mech", 12)
    for i in range(5): a = i * .06; k.tube([(1.05, .45 + a, 0), (1.25, .5 + a, .05), (1.42, .1, .1 - a), (1.5 + a, -.3, .2)], .018, "rubber", 5, 4)
    aerial(k, (.4, .85, .3), .8, (.1, 0, .2)); aerial(k, (.28, .87, .32), .5); k.pop()
    for sg, kn, an, to in ((-1, (-.62, 1.34, -1.15), (-.72, .30, -1.62), (-.74, .10, -2.0)), (1, (.62, .62, -1.35), (1.05, .22, -2.35), (1.2, .16, -2.75))): leg(k, (sg * .42, .50, -.25), kn, an, to, .34, (sg, 0, 0))
    k.weed((-.8, 0, -.4), (-.8, 0, .7), (-1, 0, 0), .7, 1); k.weed((-.6, 0, .85), (.7, 0, .85), (0, 0, 1), .7, 1); k.col(0, -.4, .1, 2.0, 2.05, 1.5); k.col(0, -.4, -1.2, 1.7, 1.55, 1.1)


# --- What was dropped --------------------------------------------------------------------------------------------------------------------
def pod_hull(k, L=2.5, open_=(), torn=(), bare=(), x0=None, other={}):
    st = [-L, -L + .55, -L + .72, -.12, .12, L - .72, L - .55, L]; w = [1.02, 1.26, 1.28, 1.30, 1.30, 1.28, 1.26, 1.02]; st = [(x, v) for x, v in zip(st, w) if x0 is None or x >= x0]
    if x0 is not None: st = [(x0, 1.30)] + st
    k.clad([ringx(x, v, v * 1.02) for x, v in st], "shell", .05, .014, .016, open_, torn, {(i, j): "slate" for i in range(len(st) - 1) for j in range(10) if abs((st[i][0] + st[i + 1][0]) / 2) in (0, .635 + L - 1.27) or j in (2, 7) and i % 2 == 0 and len(st) > 6 and i in (2, 4) and False} | other, bolts=.022, bare=bare, ribs=.13, caps=("mech" if x0 is None else False, "mech"))


def pod_end(k, x, sg, door=True):
    """The end of a pod: a deep frame round a door with a wheel, four fingers to hold it by."""
    k.loft([ringx(x, 1.02, 1.04, EIGHT), ringx(x + sg * .16, .94, .96, EIGHT)], "slate"); k.loft([ringx(x + sg * .165, .84, .86, EIGHT), ringx(x + sg * .17, .84, .86, EIGHT)], "black")
    if door: k.plate(ringx(x + sg * .17, .80, .82, EIGHT), (sg, 0, 0), .06, .02, "shell", .024); k.turned((x + sg * .24, 0, 0), (sg, 0, 0), [(0, .26), (.06, .26, "edge2"), (.09, .20), (.09, 0)], "mech", 16); [k.beam((x + sg * .30, 0, 0), (x + sg * .30, .30 * math.sin(t), .30 * math.cos(t)), .04, .04, "steel", (sg, 0, 0)) for t in (.5, 2.6, 4.7)]
    for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)): k.beam((x - sg * .5, a * .98, b * .82), (x + sg * .20, a * .88, b * .74), .24, .18, "mech", (0, a, 0), .18, .13, .03)


def pod_gear(k, L=2.5, sides=(-1, 1)):
    """Skids under it, grab eyes, a vent, a small dead lamp glass, the rails its parachute gear ran in."""
    for z in (-.78, .78): k.beam((-L + .3, -1.42, z), (L - .3, -1.42, z), .18, .14, "mech", c=.03); [k.beam((x, -1.38, z), (x, -1.18, z * .92), .3, .14, "mech", (0, 0, 1)) for x in (-1.6, 0, 1.6)]
    for x in (-1.45, 1.45): [k.eyelet((x, 1.36, z), (0, 1, 0), (1, 0, 0), .09) for z in (-.45, .45)]
    for sg in sides: k.hatch((1.05, .0, sg * 1.35), (0, 0, sg), (0, 1, 0), .8, .7, "slate"); k.vent((-1.0, .1, sg * 1.35), (0, 0, sg), (0, 1, 0), .7, .42, 5); [k.grip((x, .55, sg * 1.33), (x + .3, .55, sg * 1.33), (0, 0, sg)) for x in (-.55, .28)]
    k.beam((-.9, 1.40, 0), (.9, 1.40, 0), .16, .07, "mech", c=.015); k.drum((0, 1.40, 0), (0, 1.52, 0), .15, "mech", .02)


@model(True, 9)
def pod(k):
    """A cargo pod as it came down: whole, nose a little deep, on one skid."""
    k.push((0, 1.20, 0), 0, 5, -3.5); pod_hull(k, bare={(4, 3)}); pod_end(k, 2.5, 1); pod_end(k, -2.5, -1); pod_gear(k); k.pop()
    for sg in (-1, 1): k.weed((-2.2, 0, sg * 1.33), (2.2, 0, sg * 1.33), (0, 0, sg), 1.0, .8)
    k.col(0, -.3, 0, 5.4, 2.92, 2.75)


@model(True, 10)
def pod_open(k):
    """One that burst: its side and half its roof are gone, frames and racks bare, the door lies in the sand."""
    g = k.g; k.push((0, 1.12, 0), 0, -8, 4); pod_hull(k, open_={(2, 6), (2, 7), (4, 7), (3, 7), (3, 6)}, torn={(2, 8), (4, 6), (4, 8), (3, 8), (1, 7)}, bare={(4, 9)}); pod_end(k, 2.5, 1); pod_end(k, -2.5, -1, False); pod_gear(k, sides=(1,))
    k.poly([(-1.9, -.86, -1.1), (1.9, -.86, -1.1), (1.9, -.86, 1.1), (-1.9, -.86, 1.1)], "mech", n=(0, 1, 0)); k.poly([(-2.0, -.9, 1.0), (2.0, -.9, 1.0), (2.0, .95, 1.0), (-2.0, .95, 1.0)], "mud", n=(0, 0, -1))
    for x in (-1.5, -.5, .5, 1.5): k.beam((x, -.86, .3), (x, .95, .3), .07, .07, "mech", (0, 0, 1)); k.beam((x, -.86, .95), (x, .95, .95), .07, .07, "mech", (0, 0, 1))
    for y in (-.25, .40): k.beam((-1.6, y, .3), (1.6, y, .3), .05, .09, "steel"); k.box((-1.55, y - .02, .3), (1.55, y + .02, .98), 0, "mech")
    for x, y, w in ((-1.0, -.22, .62), (.95, -.22, .7), (0, .43, .55)): k.box((x - w / 2, y, .36), (x + w / 2, y + .36, .92), .03, "slate" if y < 0 else "shell"); k.box((x - w / 2 - .01, y + .22, .35), (x + w / 2 + .01, y + .25, .93), 0, "black")
    for i in range(5): x = -1.4 + i * .7; k.tube([(x, 1.1, -.4), (x + .1, .7, -.7), (x + .2, .5 - g.uniform(0, .5), -.9)], .02, "rubber", 5, 4)
    k.pop(); k.push((-3.7, .10, -.7), 25, 0, 82); k.plate([(0, b * .82, a * .80) for a, b in EIGHT], (1, 0, 0), .07, .02, "shell", .024, back=True); k.turned((.07, 0, 0), (1, 0, 0), [(0, .26), (.06, .26), (.09, 0)], "mech", 16); k.pop()
    for x, z, y, t in ((-.6, -2.1, .10, 20), (.9, -2.5, .06, -35), (1.9, -1.9, .12, 70)): k.push((x, y, z), t, 8, -6); k.box((-.32, -.22, -.24), (.32, .20, .24), .03, "slate"); k.box((-.33, .06, -.25), (.33, .09, .25), 0, "black"); k.pop()
    k.weed((-2.2, 0, 1.3), (2.2, 0, 1.3), (0, 0, 1), 1.0, .9); k.col(0, -.3, .35, 5.3, 2.88, 2.0); k.col(0, -.3, -1.0, 4.4, .66, .7)


@model(True, 11)
def pod_half(k):
    """The front half of one that broke on landing, rolled on its side, full of sand."""
    k.push((-.6, .92, 0), 0, 38, -7); pod_hull(k, x0=-.55, torn={(0, j) for j in (0, 2, 3, 6, 8)}, bare={(1, 0)}, open_={(0, 7)}); pod_end(k, 2.5, 1); k.poly(ringx(.3, 1.2, 1.2), "black", n=(-1, 0, 0)); [k.beam((-.9 + k.g.uniform(-.3, .2), 1.18 * b, 1.18 * a), (.4, 1.18 * b, 1.18 * a), .07, .09, "mech", (0, b, a)) for a, b in TEN]
    for z in (-.78, .78): k.beam((-.6, -1.42, z), (2.2, -1.42, z), .18, .14, "mech", c=.03)
    k.hatch((1.05, .0, -1.35), (0, 0, -1), (0, 1, 0), .8, .7, "slate"); k.eyelet((1.45, 1.36, .45), (0, 1, 0), (1, 0, 0), .09); k.pop()
    k.weed((-.4, 0, -1.32), (1.6, 0, -1.32), (0, 0, -1), .9, 1); k.weed((-.4, 0, 1.32), (1.6, 0, 1.32), (0, 0, 1), .9, 1); k.col(.4, -.4, 0, 3.1, 2.52, 2.6)


# --- Gear that stands -----------------------------------------------------------------------------------------------------------------------
def mast_top(k, y, lamp):
    """The upper mast from y up: a tube in a sleeve, cross arms, sensor heads, a cap that may still have power."""
    k.turned((0, y, 0), (0, 1, 0), [(0, .17), (.35, .17, "edge2"), (.38, .12), (3.4, .105), (3.4, .15, "edge2"), (3.44, .15), (3.6, .15), (3.6, .085), (6.2, .07), (6.2, 0)], "mech", 12)
    for h, l, t in ((3.5, 1.15, 20), (4.6, .8, 110)):
        a = math.radians(t); d = V(math.cos(a), 0, math.sin(a))
        for sg in (-1, 1):
            e = d * sg * l + V(0, y + h, 0); k.beam((0, y + h, 0), e, .07, .10, "slate", c=.015); k.beam(V(0, y + h - .42, 0), e * V(.7, 1, .7) + V(0, -.02, 0), .035, .035, "steel"); k.push(e, -t + (0 if sg > 0 else 180))
            if (h, sg) in ((3.5, 1), (4.6, -1)): k.clad([[(x, b * r, c * r) for c, b in EIGHT] for x, r in ((-.02, .14), (.08, .22), (.46, .22), (.54, .15))], "shell", .018, .006, .005, caps=("mech", "black")); k.turned((.54, 0, 0), (1, 0, 0), [(0, .14), (.10, .15), (.10, .12), (.02, .10, "black"), (.02, 0)], "mech", 12)
            else: k.plate([(.05, b * .42, c * .30) for c, b in EIGHT], (1, 0, 0), .06, .015, "shell", .012, back=True); k.beam((0, 0, 0), (.06, 0, 0), .16, .16, "mech")
            k.pop()
    k.turned((0, y + 6.2, 0), (0, 1, 0), [(0, .13), (.10, .15, "edge2"), (.13, .12), (.13, .09, "lamp" if lamp else "black"), (.30, .09, "mech"), (.30, .14, "edge2"), (.36, .13), (.40, 0)], "mech", 12)
    for i in range(9): k.grip((-.09, y + .7 + i * .3, .10), (.09, y + .7 + i * .3, .10), (0, 0, 1), .012, .10)


def mast_foot(k, H=2.7, seed=0, sunk=0.0):
    k.clad([[(a * w, y, b * w) for a, b in EIGHT] for y, w in ((-.4, .62), (.35, .62), (.50, .46), (1.5, .40), (1.62, .40), (H, .24))], "shell", .035, .012, .011, other={(3, j): "slate" for j in range(8)} | {(0, j): "slate" for j in range(8)}, bolts=.016, bare={(2, 1)} if seed else (), caps=(False, "mech"))
    k.hatch((0, 1.0, -.445), (0, .06, -1), (0, 1, 0), .34, .62); k.vent((.445, 1.05, 0), (1, .06, 0), (0, 1, 0), .30, .34, 4, .035)
    for i in range(3):
        a = i * math.tau / 3 + .5; d = V(math.cos(a), 0, math.sin(a)); k.beam(d * .5 + V(0, .28, 0), d * 1.55 + V(0, .06 - sunk, 0), .16, .14, "mech", c=.02); k.ram(d * .42 + V(0, 1.15, 0), d * 1.3 + V(0, .16, 0), .05); k.turned(d * 1.6 + V(0, -.12, 0), (0, 1, 0), [(0, .26), (.18, .26, "edge2"), (.21, .20), (.30, .08), (.30, 0)], "mech", 12)


@model(True, 12)
def mast(k, lit=True):
    """A sensor mast that something still feeds."""
    mast_foot(k); mast_top(k, 2.6, lit); k.tube([(.3, .5, .3), (.8, .15, .7), (1.6, .03, 1.1), (2.7, .02, 1.0)], .035, "rubber", 6, 4); k.weed((-.6, 0, -.64), (.6, 0, -.64), (0, 0, -1), .6, 1.2, (.2, .4)); k.weed((-.6, 0, .64), (.6, 0, .64), (0, 0, 1), .6, 1.2, (.2, .4)); k.col(0, -.3, 0, 1.3, 9.0, 1.3)


@model(True, 12)
def mast_dead(k): mast(k, False)


@model(True, 13)
def mast_lean(k):
    """Another whose foot was washed out: it hangs over, its stays slack."""
    k.push((0, -.12, 0), 0, 0, -21); mast_foot(k, seed=1); mast_top(k, 2.6, False); k.pop(); t = math.radians(21); k.tube([(1.9, 5.2, 0), (.3, 2.6, .8), (-1.6, .5, 1.5), (-2.6, .03, 1.8)], .016, "steel", 4, 5); k.tube([(1.9, 5.2, 0), (2.2, 2.2, -.5), (2.7, .3, -.9), (3.6, .02, -1.2)], .016, "steel", 4, 5); k.weed((-.6, 0, -.6), (.7, 0, -.6), (0, 0, -1), .7, 1.2, (.2, .4)); k.col(.25, -.3, 0, 1.6, 2.85, 1.3)


@model(True, 14)
def dish(k):
    """A relay dish on its yoke, looking at the ground: some of its petals are gone, its feed hangs."""
    k.clad([[(a * w, y, b * w) for a, b in EIGHT] for y, w in ((-.5, 1.15), (.30, 1.15), (.52, .92), (1.25, .80), (1.4, .80), (2.55, .52))], "shell", .05, .014, .015, other={(0, j): "slate" for j in range(8)} | {(3, j): "slate" for j in range(8)}, bolts=.022, bare={(2, 3)}, caps=(False, "mech")); k.hatch((0, .90, -.93), (0, .16, -1), (0, 1, 0), .6, .6); k.vent((.75, 1.95, 0), (1, .24, 0), (0, 1, 0), .5, .5, 5)
    k.turned((0, 2.55, 0), (0, 1, 0), [(0, .62), (.12, .62, "edge2"), (.16, .58), (.16, .45), (.40, .45), (.40, 0)], "mech", 22); [k.beam((sg * .55, 2.85, .1), (sg * .62, 3.75, -.1), .22, .5, "slate", (0, 0, 1), .2, .36, .04) for sg in (-1, 1)]; k.beam((-.55, 2.92, .1), (.55, 2.92, .1), .5, .18, "mech"); k.hub((0, 3.7, -.1), (1, 0, 0), .32, 1.5, 6)
    k.push((0, 3.7, -.1), 0, -36, 7); R = 2.6; m = 14; f = lambda t, r: V(math.cos(t) * r * R, math.sin(t) * r * R, -.42 - 1.0 * r * r * .9 + .0); gone = {(2, 4), (2, 5), (1, 5), (2, 10)}      # it looks to -z
    k.turned((0, 0, 0), (0, 0, -1), [(-.55, .25), (-.35, .55), (.30, .50), (.42, .34)], "mech", 18)
    for i in range(3):
        for j in range(m):
            r0, r1 = (.13, .42, .72, 1.0)[i:i + 2]; a, b = j * math.tau / m, (j + 1) * math.tau / m; q = [f(a, r0), f(b, r0), f(b, r1), f(a, r1)]
            if (i, j) in gone: continue
            k.plate(q, (0, 0, -1), .035, .010, "slate" if i == 1 and j % 7 == 2 else "shell", gap=.012, back=True)
    for j in range(m): a = j * math.tau / m; [k.beam(f(a, p) + V(0, 0, .06), f(a, q) + V(0, 0, .06), .05, .14, "mech", (0, 0, 1), h2=.07) for p, q in ((.12, .42), (.42, .72), (.72, 1.0))]
    k.tube([f(j * math.tau / m, .72) + V(0, 0, .12) for j in range(m + 1)], .035, "mech", 6); k.tube([f(j * math.tau / m, 1.0) + V(0, 0, .05) for j in range(m + 1)], .03, "mech", 6)
    for a in (.6, 2.7, 4.8): k.tube([f(a, .8), V(math.cos(a) * .12, math.sin(a) * .12, -2.55)], .032, "steel", 6)
    k.turned((0, 0, -2.4), (0, 0, -1), [(-.25, 0), (-.25, .10), (-.1, .19), (.25, .19, "edge2"), (.30, .14), (.30, 0)], "shell", 14); k.pop(); k.ram((0, 3.0, .75), (0, 4.0, .55), .08)
    k.weed((-1.1, 0, -1.18), (1.1, 0, -1.18), (0, 0, -1), .8, 1); k.weed((1.18, 0, -1.1), (1.18, 0, 1.1), (1, 0, 0), .8, 1); k.col(0, -.4, 0, 2.4, 3.6, 2.4)


def pylon_(k, seed=0):
    k.clad([[(a * w, y, b * d) for a, b in EIGHT] for y, w, d in ((-.5, .55, .50), (.25, .55, .50), (.42, .40, .36), (1.8, .30, .27), (1.95, .30, .27), (3.05, .22, .22))], "shell", .032, .012, .010, other={(0, j): "slate" for j in range(8)} | {(3, j): "slate" for j in range(8)}, bolts=.015, bare={(2, 5)} if seed else (), caps=(False, "mech"))
    k.beam((0, 2.72, 0), (0, 3.22, -.02), .34, .34, "mech", (0, 0, 1), c=.04); k.beam((0, 3.18, -.62), (0, 3.18, .62), .20, .22, "slate", c=.03)
    for z in (-.45, .45):                                            # the clamps: the cable runs along x
        k.turned((-.24, 3.46, z), (1, 0, 0), [(0, .155), (0, .215), (.03, .235), (.45, .235), (.48, .215), (.48, .155)], "mech", 16); k.box((-.18, 3.18, z - .16), (.18, 3.34, z + .16), .02, "mech"); [k.bolt((x, 3.58, z + sg * .2), (0, 1, sg * .3), .024) for x in (-.14, .14) for sg in (-1, 1)]
    k.hatch((0, 1.05, -.365), (0, .06, -1), (0, 1, 0), .26, .5); [k.grip((.33, .9 + i * .32, -.1), (.33, .9 + i * .32, .1), (1, 0, 0), .012, .08) for i in range(6)]


@model(True, 15)
def pylon(k): pylon_(k); k.weed((-.5, 0, -.54), (.5, 0, -.54), (0, 0, -1), .6, 1.2, (.2, .4)); k.col(0, -.4, 0, 1.12, 4.0, 1.05)


@model(True, 16)
def pylon_down(k):
    """One that went over when the cable parted: it lies on its arm."""
    k.push((-1.3, .16, 0), 0, 0, -88); pylon_(k, 1); k.pop(); k.push((-1.55, -.12, 0), 10, 0, -9); k.box((-.75, -.5, -.72), (.42, .16, .72), .05, "slate"); [k.beam((.1 + .1 * i, .1, -.4 + .26 * i), (.35 + .1 * i, .34, -.42 + .27 * i), .035, .035, "steel") for i in range(4)]; k.pop(); k.weed((-1.0, 0, -.5), (1.3, 0, -.4), (0, 0, -1), .5, 1.2, (.2, .4)); k.col(.35, -.3, 0, 3.4, 1.0, .9)


@model(False, 17)
def cable_end(k):
    """Where the cable parted: jacket split, the armour wires sprung out like a brush, dull cores."""
    g = k.g; k.tube([(-2.2, -.05, .1), (-1.2, .08, .02), (-.4, .16, 0), (0, .20, 0)], .15, "rubber", 12, 4); [k.turned((x, .10, .02), (1, .08, 0), [(0, .15), (.01, .175), (.09, .175), (.10, .15)], "mech", 12) for x in (-1.1, -.5)]
    for i in range(20): t = i * math.tau / 20; d = V(0, math.sin(t), math.cos(t)); l = g.uniform(.35, .85); q = g.uniform(.15, .7); k.tube([V(-.05, .20, 0) + d * .13, V(l * .4, .21, 0) + d * (.13 + q * .15), V(l * .8, max(.03, .2 + d[1] * q * .5), d[2] * (.1 + q * .55))], .012, "rubber", 4)
    for i in range(3): t = i * math.tau / 3 + .3; d = V(0, math.sin(t), math.cos(t)) * .06; l = g.uniform(.5, .9); k.tube([V(-.1, .2, 0) + d, V(l * .5, .2, 0) + d * 1.4, V(l, .06, d[2] * 4)], .045, "rubber", 8, 3); k.tube([V(l, .06, d[2] * 4), V(l + .12, .045, d[2] * 4.6)], .024, "steel", 6)
    k.col(-1.0, -.3, .02, 2.0, .62, .4)


def bar_seg(k, L, dead=False):
    prof = [(-.32, 0), (-.32, .16), (-.21, .34), (-.17, 1.06), (-.10, 1.18), (.10, 1.18), (.17, 1.06), (.21, .34), (.32, .16), (.32, 0)]; xs = (-L, -L + .16, -.12, .12, L - .16, L)
    k.clad([[(x, y - (.35 if y == 0 else 0), z * 1.0) for z, y in prof] for x in xs], "shell", .03, .010, .011, other={(0, j): "slate" for j in range(9)} | {(2, j): "slate" for j in range(9)} | {(4, j): "slate" for j in range(9)}, bare={(1, 2)} if dead else (), bolts=.015)
    for x in (-L * .55, L * .55): [k.box((x - .22, .60, sg * .195 - .015), (x + .22, .74, sg * .195 + .015), .01, "black") for sg in (-1, 1)]; k.beam((x, 1.20, -.0), (x + .001, 1.235, 0), .16, .1, "mech")
    for sg in (-1, 1): [k.drum((sg * (L + .05), y - .06, 0), (sg * (L + .05), y + .06, 0), .055, "steel", .01, 10) for y in (.45, .85)]; k.box((sg * L - .03, .4, -.05), (sg * L + .06, .92, .05), .01, "mech")


@model(False, 18)
def barrier(k): bar_seg(k, 1.5, True); k.weed((-1.4, 0, -.34), (1.4, 0, -.34), (0, 0, -1), .55, 1, (.15, .4)); k.weed((-1.4, 0, .34), (1.4, 0, .34), (0, 0, 1), .55, 1, (.15, .4)); k.col(0, -.3, 0, 3.05, 1.5, .62)


@model(False, 19)
def shield(k):
    """A shield for whoever stood behind it: a bent wall of thick plates with a slot to look out of, on rams that dug it in. It looks to -z."""
    X = (-1.35, -.62, .62, 1.35); Zz = (.32, 0, 0, .32); Yy = (-.4, .55, 1.42, 1.62, 2.42); lean = lambda y: .10 * max(y - .5, 0); q = lambda i, j: V(X[i], Yy[j], Zz[i] + lean(Yy[j]) - .05)
    for i in range(3):
        for j in range(4):
            c = [q(i, j), q(i + 1, j), q(i + 1, j + 1), q(i, j + 1)]; n = unit(np.cross(c[3] - c[0], c[1] - c[0])); n = n if n[2] < 0 else -n
            if j == 2 and i == 1:
                for a, b in ((-.60, -.44), (.44, .60)): k.box((a, 1.42, .08), (b, 1.62, .24), .01, "mech")
                continue
            back = [p - n * .13 for p in c]; k.loft([back, c], "mech"); k.plate(c, n, .05, .018, "slate" if j in (0, 2) else "shell", .022 if j in (1, 3) else 0, gap=.010)
    for x in (-.62, .62): k.beam((x, -.2, .20), (x * 1.0, 2.36, .40), .14, .12, "mech", (0, 0, 1), c=.02); k.beam((x, .05, .3), (x, .02, 1.35), .16, .14, "mech", c=.02); k.ram((x, 1.45, .36), (x, .16, 1.22), .06); k.turned((x, -.1, 1.4), (0, 1, 0), [(0, .24), (.17, .24, "edge2"), (.20, .18), (.20, 0)], "mech", 12)
    for y, a in ((.42, .18), (1.36, .24), (1.76, .28), (2.30, .33)): k.beam((-.62, y, a), (-1.28, y, a + .28), .06, .10, "mech"); k.beam((.62, y, a), (1.28, y, a + .28), .06, .10, "mech"); k.beam((-.62, y, a), (.62, y, a), .06, .10, "mech")
    k.beam((-.62, .95, .34), (.62, .95, .34), .1, .12, "mech"); k.box((-.4, .62, .24), (.1, 1.02, .46), .02, "slate"); k.tube([(.1, .8, .4), (.4, .6, .5), (.62, .3, .45)], .02, "rubber", 5, 4); [k.grip((x - .12, 2.05, .24), (x + .12, 2.05, .24), (0, 0, 1)) for x in (-.3, .3)]
    k.weed((-.6, 0, -.05), (.6, 0, -.05), (0, 0, -1), .6, 1.2, (.2, .4)); k.col(0, -.3, .14, 2.72, 2.82, .66); [k.col(x, -.3, .95, .3, .65, .9) for x in (-.62, .62)]


# --- Things that came down or were left ---------------------------------------------------------------------------------------------------------
@model(True, 20)
def drone(k):
    """A carrier drone that came in too low: nose in the sand, tail up, one rotor torn off and lying by."""
    k.push((0, 1.18, 0), 0, 0, -10); st = [(-3.0, .35, .22, .15), (-2.3, .75, .46, .08), (-.9, 1.05, .66, 0), (-.6, 1.05, .67, 0), (1.0, 1.0, .62, -.03), (1.9, .78, .48, -.08), (2.7, .42, .26, -.16), (3.05, .20, .12, -.2)]
    k.clad([ringx(x, w, h, TEN, y) for x, w, h, y in st], "shell", .04, .012, .013, other={(2, j): "slate" for j in range(10)} | {(4, 0): "slate", (4, 9): "slate", (5, 0): "slate", (5, 9): "slate"}, bare={(3, 8), (1, 1)}, torn={(3, 2), (5, 3)}, open_=()) if False else k.clad([ringx(x, w, h, TEN, y) for x, w, h, y in st], "shell", .04, .012, .013, (), {(3, 2), (5, 3)}, {(2, j): "slate" for j in range(10)} | {(4, 0): "slate", (4, 9): "slate", (5, 0): "slate", (5, 9): "slate"}, True, ("mech", "mech"), .02, .1, {(3, 8), (1, 1)})
    k.hatch((.2, .66, -.30), (0, 1, 0), (1, 0, 0), .45, .7); k.vent((-1.6, .60, .3), (-.14, 1, 0), (1, 0, 0), .45, .7, 6); k.vent((-1.6, .60, -.3), (-.14, 1, 0), (1, 0, 0), .45, .7, 6); aerial(k, (-.4, .68, .4), .9, (-.2, 0, 0))
    for sg in (-1, 1): k.loft([[(-3.0, .25, sg * .22), (-2.1, .45, sg * .4), (-2.1, .45, sg * .47), (-3.0, .25, sg * .29)], [(-3.5, 1.35, sg * .72), (-2.95, 1.40, sg * .76), (-2.95, 1.40, sg * .80), (-3.5, 1.35, sg * .76)]], "slate")
    for x, sg, on in ((-1.75, -1, 1), (-1.75, 1, 1), (1.6, -1, 1), (1.6, 1, 0)):
        c = V(x + (.5 if x > 0 else -.55), .22, sg * 2.95); a = V(x, .05, sg * .8); e = a + (c - a) * (.50 if on else .42); k.hub(a, (1, 0, 0), .26, .6, 4, bolts=6, n=18)
        k.limb(a, e, [(0, .20, .14), (.25, .27, .19), (1, .19, .13)], (0, 1, 0), "shell", 8, .03, .01, caps=("mech", "black"), other={(0, j): "slate" for j in range(8)})
        if on: fan(k, c, (.06 * sg, 1, .10 * sg), 1.28, .40, 5, 2 if x > 0 else 0, gone=(3,) if x > 0 else ())
        else: [k.tube([e, e + V(0, -.1, .3), e + V(.1 * i, -.5, .5 + .1 * i)], .025, "rubber", 5, 4) for i in range(4)]
    k.beam((-.9, -.74, 0), (1.2, -.74, 0), .5, .16, "mech"); [k.beam((x, -.7, sg * .3), (x, -1.12, sg * .62), .1, .1, "mech") for x in (-.8, .9) for sg in (-1, 1)]; k.pop()
    fan(k, (3.7, .13, 3.6), (.16, 1, -.10), 1.28, .40, 5, 3, gone=(0, 1, 2)); k.weed((-.6, 0, -.9), (1.9, 0, -.8), (0, 0, -1), .8, .8); k.weed((-.6, 0, .9), (1.9, 0, .8), (0, 0, 1), .8, .8)
    k.col(.2, -.4, 0, 3.6, 2.55, 2.1); k.col(-2.2, .6, 0, 1.6, 1.95, 1.2); k.col(2.55, -.4, 0, 1.2, 1.6, 1.4); k.col(2.1, -.3, -2.9, 2.6, 1.0, 2.6); [k.col(-2.3, 1.1, sg * 2.95, 2.8, .75, 2.8) for sg in (-1, 1)]


@model(True, 21)
def rig(k):
    """A rig that took cores out of the seabed, left in the middle of a hole: tracks, a box of instruments, a derrick with the string still down."""
    k.push((0, .60, 0), 0, 0, 2)
    for sg in (-1, 1):                                               # tracks
        z = sg * 1.12; o = [(-1.95, .02), (-1.6, .34), (1.6, .34), (1.98, .05), (1.7, -.42), (-1.65, -.42)]; P = o + [o[0]]; k.loft([[(a, b, z - .20) for a, b in o], [(a, b, z + .20) for a, b in o]], "rubber")
        for (a0, b0), (a1, b1) in zip(P, P[1:]):
            L = math.hypot(a1 - a0, b1 - b0); m = max(1, round(L / .20)); n = V(b0 - b1, a1 - a0, 0) / L
            for i in range(m): f = (i + .5) / m; k.beam((a0 + (a1 - a0) * f, b0 + (b1 - b0) * f, z - .24), (a0 + (a1 - a0) * f, b0 + (b1 - b0) * f, z + .24), .09, .07, "mech", n)
        for x in (-1.2, -.6, 0, .6, 1.2): k.drum((x, -.22, z + sg * .16), (x, -.22, z + sg * .25), .19, "mech", .02, 14)
        k.plate([(-1.3, -.06, z + sg * .23), (1.3, -.06, z + sg * .23), (1.6, .16, z + sg * .23), (1.2, .30, z + sg * .23), (-1.2, .30, z + sg * .23), (-1.55, .14, z + sg * .23)], (0, 0, sg), .05, .014, "shell", .018); k.plate([(-1.9, .38, z - .27), (1.9, .38, z - .27), (1.9, .38, z + .30), (-1.9, .38, z + .30)], (0, 1, 0), .04, .012, "shell", .016)
    k.clad([ringx(x, .86, h, EIGHT, .42) for x, h in ((-2.0, .30), (-1.8, .42), (-.2, .44), (.0, .44), (1.7, .40), (1.95, .28))], "shell", .035, .012, .012, other={(2, j): "slate" for j in range(8)}, bolts=.018, bare={(3, 7)})
    k.clad([[(x, 1.42 + b * h, a * .72) for a, b in EIGHT] for x, h in ((-1.85, .48), (-1.62, .58), (-.75, .58), (-.62, .58), (-.38, .46))], "shell", .035, .012, .012, other={(2, j): "slate" for j in range(8)}, bolts=.018, torn={(1, 0)}, ribs=.08); k.vent((-1.2, 1.45, -.77), (0, 0, -1), (0, 1, 0), .5, .42, 5); k.hatch((-1.15, 1.42, .765), (0, 0, 1), (0, 1, 0), .62, .8); aerial(k, (-1.5, 2.0, .3), 1.6, (-.3, 0, .1)); k.box((-.36, 1.15, -.42), (-.28, 1.65, .42), .02, "black")
    for x, z in ((.45, -.5), (.45, .5), (.95, -.5), (.95, .5)): k.beam((x, .82, z), (x, 1.15, z), .06, .06, "mech")      # the rack of cores
    for i in range(4): [k.drum((.2, .95 + j * .15, -.42 + i * .28), (1.25, .95 + j * .15, -.42 + i * .28), .062, "steel" if (i + j) % 3 else "slate", .01, 8) for j in range(2)]
    # the derrick over the bow
    B = V(2.15, .30, 0); T = V(2.62, 6.9, 0); d = unit(T - B); k.hub((1.9, .62, 0), (0, 0, 1), .24, 1.2, 5, n=16); w0, w1 = .34, .20; sec = 9; C = lambda f, a, b: B + (T - B) * f + V(1, 0, 0) * a * (w0 + (w1 - w0) * f) + V(0, 0, 1) * b * (w0 + (w1 - w0) * f)
    for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)): k.beam(C(0, a, b), C(1, a, b), .085, .085, "slate", (0, 0, 1))
    for i in range(sec):
        f, e = i / sec, (i + 1) / sec
        for (a, b), (c, d_) in (((-1, -1), (1, -1)), ((1, -1), (1, 1)), ((1, 1), (-1, 1)), ((-1, 1), (-1, -1))): p, q = ((a, b), (c, d_)) if i % 2 else ((c, d_), (a, b)); k.beam(C(f, *p), C(e, *q), .045, .045, "mech"); k.beam(C(e, a, b), C(e, c, d_), .045, .045, "mech")
    k.box(T - V(.34, .10, .30), T + V(.34, .16, .30), .03, "shell"); k.drum(T + V(0, .30, -.12), T + V(0, .30, .12), .30, "mech", .03, 18); k.tube([T + V(-.3, .3, 0), V(1.7, 3.5, 0), V(1.1, .95, 0)], .018, "steel", 4); k.turned((1.15, .98, -.35), (0, 0, 1), [(0, .26), (.05, .26), (.05, .16), (.65, .16), (.65, .26), (.70, .26)], "mech", 14)
    k.turned(B + d * 3.0, -d, [(0, .16), (.1, .26, "edge2"), (.7, .26), (.8, .14), (.8, .06, "steel"), (4.3, .06)], "slate", 12); k.ram((1.2, .95, .55), B + d * 2.1 + V(0, 0, .3), .075); k.ram((1.2, .95, -.55), B + d * 2.1 + V(0, 0, -.3), .075); k.pop()
    for x, z in ((-1.5, -2.3), (-1.5, 2.3), (1.3, -2.3), (1.3, 2.3)): s = np.sign(z); k.beam((x, .62, s * .9), (x, .72, z), .16, .18, "slate", c=.03); k.ram((x, .85, z), (x, .02, z), .075, .5); k.turned((x, -.1, z), (0, 1, 0), [(0, .30), (.16, .30, "edge2"), (.19, .24), (.26, .1), (.26, 0)], "mech", 12)
    k.weed((-1.6, 0, -1.40), (1.6, 0, -1.40), (0, 0, -1), .5, .8, (.15, .4)); k.weed((-1.6, 0, 1.40), (1.6, 0, 1.40), (0, 0, 1), .5, .8, (.15, .4)); k.col(-1.05, -.3, 0, 1.9, 2.92, 2.8); k.col(.95, -.3, 0, 2.1, 1.85, 2.8); k.col(2.35, -.3, 0, .8, 7.6, .8); [k.col(x, -.2, z, .5, 1.12, 1.0) for x in (-1.5, 1.3) for z in (-1.95, 1.95)]


@model(True, 22)
def wave(k):
    """Three lengths of a wave-power chain, dry: drums that worked against each other on rams, bent where the ebb left them."""
    p = V(-5.6, .32, .6); a = -.16; R = .88
    for i in range(3):
        L = 3.1; d = V(math.cos(a), (-.03, .02, .05)[i], math.sin(a)); q = p + d * L; x, y = None, None; c, u, v, n = k.frame(p, d, (0, 1, 0)); ro = math.radians((6, -14, 20)[i]); m = 12
        ring = lambda f, r: [p + d * L * f + (u * math.cos(t * math.tau / m + ro) + v * math.sin(t * math.tau / m + ro)) * r for t in range(m)]
        k.clad([ring(f, r * R) for f, r in ((0, .60), (.09, .94), (.20, 1), (.26, 1), (.70, 1), (.76, 1), (.91, .94), (1, .60))], "shell", .035, .012, .012, other={(j, t): "slate" for j in (2, 4) for t in range(m)}, bolts=.018, bare={(3, 2)} if i == 1 else (), torn={(3, 3), (3, 4)} if i == 2 else (), ribs=.12)
        up = p + d * L * .45 + V(0, R + .03, 0)
        if i == 0: k.hatch(up, (0, 1, 0), d, .5, .6)
        if i == 1: k.turned(up - V(0, .04, 0), (0, 1, 0), [(0, .24), (.14, .22, "edge2"), (.18, .12), (.34, .10), (.34, 0)], "mech", 14)
        if i < 2:
            a2 = a + (.42, -.30)[i]; e = V(math.cos(a2), 0, math.sin(a2)); q2 = q + unit(d + e) * .62; k.bellows(q, q2, .44, 4); s_ = np.cross(unit(d + e), (0, 1, 0))
            for t in (-1, 1): k.ram(q - d * .28 + s_ * t * .72 + V(0, .22, 0), q2 + e * .28 + s_ * t * .72 + V(0, .22, 0), .085); 
            k.ram(q - d * .28 + V(0, .74, 0), q2 + e * .28 + V(0, .74, 0), .085); p = q2; a = a2
        k.weed(p - d * .0 + s_ * R * .9 * V(1, 0, 1) if i else p + V(0, -.3, -R), (p + d * L) + (s_ * R * .9 if i else V(0, -.3, -R)), s_ if i else (0, 0, -1), .75, .7, (.2, .5)); mid = p + d * L / 2 if i == 2 else (q - d * L / 2); k.col(mid[0], -.4, mid[2], L + .35, 1.62, 1.72, -math.degrees(math.atan2(d[2], d[0])))
    k.tube([q, q + V(.6, -.1, .1), q + V(1.6, -.28, .5), q + V(3.0, -.30, .2)], .07, "rubber", 8, 5)


@model(True, 23)
def solar(k):
    """A field panel that followed the sun: one post has sunk, two panes are gone."""
    k.push((0, 0, 0), 0, 0, 7)
    for x, y in ((-2.1, 0), (2.1, -.1)): k.clad([[(x + a * w, h, b * w) for a, b in EIGHT] for h, w in ((-.8, .34), (.35, .34), (.5, .22), (1.55, .17))], "shell", .028, .010, .009, other={(0, j): "slate" for j in range(8)}, caps=(False, "mech"), bolts=.013); k.hub((x, 1.68, 0), (1, 0, 0), .20, .42, 4, bolts=6, n=16)
    k.drum((-3.3, 1.68, 0), (3.3, 1.68, 0), .09, "mech", .01, 12); k.push((0, 1.68, 0), 0, -34, 0)
    for i in range(6):
        x = -2.75 + i * 1.1; k.beam((x, .10, -1.35), (x, .10, 1.35), .07, .10, "mech")
        for j in (-1, 1):
            c = V(x, .17, j * .72)
            if (i, j) in ((4, -1), (1, 1)): [k.beam(c + V(a * .5, .02, -.64), c + V(a * .5, .02, .64), .05, .05, "slate") for a in (-1, 1)]; continue
            k.box(c - V(.52, .0, .66), c + V(.52, .05, .66), .012, "slate")
            if k.far: k.poly([c + V(a * .48, .06, b * .62) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))], "black", n=(0, 1, 0)); continue
            for a in range(4):
                for b in range(5): m = c + V(-.36 + a * .24, .05, -.48 + b * .24); k.plate([m + V(s * .112, 0, t * .112) for s, t in ((-.75, -1), (.75, -1), (1, -.75), (1, .75), (.75, 1), (-.75, 1), (-1, .75), (-1, -.75))], (0, 1, 0), .014, .003, "rubber")
    k.pop(); k.ram((-.1, .35, .3), (0, 1.3, .55), .06); k.box((-2.4, .62, -.42), (-1.8, 1.15, -.20), .03, "slate"); k.tube([(-1.8, .8, -.3), (-1.0, .3, -.2), (0, .05, -.1), (1.8, .2, -.2)], .025, "rubber", 6, 4); k.pop()
    k.push((1.9, .05, 2.3), 34, 5, -4); k.box((-.52, -.02, -.66), (.52, .03, .66), .012, "slate"); k.pop(); k.col(-2.1, -.4, 0, .75, 3.0, .75); k.col(2.1, -.4, 0, .75, 3.0, .75); k.col(0, .75, .35, 6.6, 1.85, 1.0)


@model(True, 24)
def claw(k):
    """A crane's grab that was let go: four curved fingers round a drum of rams, its block on top, half shut in the sand."""
    k.push((0, -.05, 0), 0, 9, 12); k.clad([[(a * w, y, b * w) for a, b in EIGHT] for y, w in ((1.45, .42), (1.62, .60), (2.15, .62), (2.25, .62), (2.6, .40))], "shell", .035, .011, .012, other={(2, j): "slate" for j in range(8)}, bolts=.018, bare={(1, 2)}); k.drum((0, 1.0, 0), (0, 1.5, 0), .30, "mech", .04)
    for i in range(4):
        t = i * math.tau / 4 + .4; d = V(math.cos(t), 0, math.sin(t)); s_ = V(-d[2], 0, d[0]); o = (.0, .14, .05, .30)[i]; P = [d * .52 + V(0, 1.72, 0), d * (1.18 + o) + V(0, 1.55 + o * .4, 0), d * (1.42 + o * 1.2) + V(0, .95 + o * .3, 0), d * (1.25 + o * 1.3) + V(0, .32 + o * .2, 0), d * (.72 + o * 1.2) + V(0, -.28 + o * .25, 0)]
        k.hub(P[0], s_, .19, .50, 3, bolts=6, n=16); k.hub(P[1], s_, .17, .44, 3, bolts=6, n=14)
        for a, b, w, h, w2, h2, m in ((P[0], P[1], .30, .24, .28, .24, "slate"), (P[1], P[2], .34, .30, .40, .34, "shell"), (P[2], P[3], .40, .34, .34, .26, "shell"), (P[3], P[4], .34, .26, .10, .07, "steel")): k.beam(a, b, w, h, "mech", d, w2, h2, .03); n_ = np.cross(unit(b - a), s_); n_ = n_ if n_ @ (d + V(0, .3, 0)) > 0 else -n_; m != "steel" and k.plate([a + s_ * w * .42 + n_ * h * .5, a - s_ * w * .42 + n_ * h * .5, b - s_ * w2 * .42 + n_ * h2 * .5, b + s_ * w2 * .42 + n_ * h2 * .5], n_, .035, .01, m, .015)
        k.ram(V(0, 1.15, 0) + d * .22, P[2] - d * .12 + V(0, .1, 0), .07)
    for sg in (-1, 1): k.plate([(sg * .16, 2.6 + b * .5, a * .34) for a, b in ((-1, 0), (1, 0), (1, .9), (.55, 1.5), (-.55, 1.5), (-1, .9))], (sg, 0, 0), .05, .014, "slate", .018, back=True)
    k.drum((-.13, 2.98, 0), (.13, 2.98, 0), .27, "mech", .03, 18); k.pop(); top = V(-.65, 3.15, .45); k.tube([top, top + V(-.2, .28, .1), top + V(-.7, -.6, .5), (-1.9, .9, 1.3), (-2.3, .04, 1.6), (-3.2, .03, 1.5), (-3.9, .03, 2.2), (-3.2, .05, 3.0), (-2.2, .05, 2.6)], .032, "steel", 6, 5)
    k.weed((-1.0, 0, -1.3), (1.0, 0, -1.3), (0, 0, -1), .5, 1, (.15, .4)); k.col(-.1, -.3, .1, 2.6, 2.85, 2.6)


@model(False, 25)
def scrap(k):
    """Plates and small parts that lie flat: nothing to trip over."""
    g = k.g
    for x, z, y, t, p, r, w, h, m in ((0, 0, .06, 20, 7, -5, 1.3, .9, "shell"), (1.5, -.8, .03, 65, -4, 6, .9, .6, "slate"), (-1.3, 1.0, .10, -30, 14, 4, 1.0, .8, "shell"), (.8, 1.4, .02, 110, 3, -7, .7, .5, "shell"), (-1.9, -.7, .02, 50, -5, 3, .55, .5, "slate")): k.push((x, y, z), t, p, r); c = .18 * w; k.plate([(-w / 2 + c, 0, -h / 2), (w / 2, 0, -h / 2), (w / 2, 0, h / 2 - c), (w / 2 - c, 0, h / 2), (-w / 2, 0, h / 2), (-w / 2, 0, -h / 2 + c)], (0, 1, 0), .045, .014, m, .02, back=True); k.pop()
    k.drum((.3, .02, -1.5), (1.2, .08, -1.7), .09, "steel", .015, 10); k.tube([(-.6, .03, -.9), (-.2, .04, -1.2), (.2, .03, -.9), (.7, .02, -1.1), (1.1, .03, -.4)], .03, "rubber", 6, 4); wheel(k, (-.4, .05, 2.3), (.06, 1, .05), .42, .26) if False else None
    for i in range(8): p = V(g.uniform(-2.2, 2), .01, g.uniform(-1.8, 1.8)); k.push(p, g.uniform(0, 360)); k.box((-.07, -.02, -.04), (.07, .05, .04), .008, "mech"); k.pop()


def make(name):
    f, seed = MODELS[name]; out = GAME / "assets/models/env"; k = Kit(seed); f(k); k.write(out / f"relic_{name}.glb"); t = k.triangles(), 0
    if name in FAR: q = Kit(seed, True); f(q); q.write(out / f"relic_{name}_far.glb"); t = t[0], q.triangles()
    P = np.vstack([p for v in k.out.values() for p, _, _ in v]); print(f"relic_{name}: {t[0]} triangles, far {t[1]}, {np.round(P.min(0), 1)} to {np.round(P.max(0), 1)}")


if __name__ == "__main__":
    a = sys.argv[1:]
    if "textures" in a or not a: texture(GAME / "assets/textures/env"); a = [q for q in a if q != "textures"]; a = a or ([] if len(sys.argv) > 1 else [])
    for n in a or (MODELS if "textures" not in sys.argv[1:] else ()): make(n)
