"""The twelve WRACKLINE guns of the weapon sheet, style C.

Drawn in the game's own metres: Blender y is the game file's Z (front is negative), Blender z is its Y. So every number can
be compared with model-needs/*.json. Pieces the game swaps or moves are parts of their own (body, bolt or slide, barrel,
magazine, sight, stock). The charging handles stand at the front of their grooves, so that there is room to pull them back. Long guns: bore at z .052, trigger hand at (.151, -.087), the same as the Halyard and the Scupper.
"""
import math

import bpy  # noqa: F401  (has to load before bmesh)
import bmesh

import kit
import real as R
from real import *  # noqa: F401,F403
import style_c
from style_c import _slot, bit, hull, led, pod, screws, slab  # noqa: F401

R.LIB["hullcase"] = dict(col="#3B2A22", rough=.48, dust=.15, rv=.12, grain=.001, bump=.03)      # waxed brown case of a shell
R.LIB["bore"] = dict(col="#0B0C0D", rough=.75, dust=.15, rv=.1)
K = 1.35            # the Halyard picture is .80 m long, the game's Halyard 1.08 m: details grow with it
BORE = .052


# ------------------------------------------------------------------------------------------------ shapes
def inset(pts, d):
    """Outline moved inward by d, with mitred corners."""
    n = len(pts)
    area = sum(pts[i][0] * pts[(i + 1) % n][1] - pts[(i + 1) % n][0] * pts[i][1] for i in range(n))
    sg = 1 if area > 0 else -1
    out = []
    for i in range(n):
        (ax, ay), (bx, by), (cx, cy) = pts[i - 1], pts[i], pts[(i + 1) % n]
        l1, l2 = math.hypot(bx - ax, by - ay), math.hypot(cx - bx, cy - by)
        n1, n2 = (-(by - ay) / l1 * sg, (bx - ax) / l1 * sg), (-(cy - by) / l2 * sg, (cx - bx) / l2 * sg)
        k = max(.35, 1 + n1[0] * n2[0] + n1[1] * n2[1])
        out.append((bx + (n1[0] + n2[0]) * d / k, by + (n1[1] + n2[1]) * d / k))
    return out


def side(material, pts, w, cuts=(), ch=.010, deep=.012, bevel=.004, at=0.0):
    """Body seen from the side, w wide, its long edges chamfered: ch into the outline over the last `deep` of the width."""
    a, b = [(x, z) for x, z in inset(pts, ch)], pts
    rings = [[(at + x, y, z) for y, z in r] for x, r in ((-w / 2, a), (-w / 2 + deep, b), (w / 2 - deep, b), (w / 2, a))]
    ob = hull(rings, material, bevel=0)
    if cuts:
        cut(ob, *cuts, bevel=0)
    return finish(ob, bevel, 3)


def gap(y, t=.003, m="shell"):
    return slab("y", y, t, m=m)


def tube(y0, y1, r, m="graphite", z=BORE, bore=0, cuts=(), seg=48, lip=.0015, bevel=.0015):
    """Smooth tube along the barrel from y0 forward to y1."""
    L = y0 - y1
    d = kit.lathe([(r - lip, 0), (r, lip), (r, L - lip), (r - lip, L)], (0, y0, z), (0, -1, 0), m, seg=seg)
    cs = list(cuts)
    if bore:
        cs.append(kit.rod((0, y1 + min(L * .8, .06), z), (0, y1 - .02, z), bore, m, seg=32))
        cs.append(kit.rod((0, y1 + .0030, z), (0, y1 - .0010, z), bore * .98, m, r2=bore * 1.55, seg=32))
    return cut(d, *cs, bevel=bevel) if cs else finish(d, bevel)


def liner(y0, y1, r, bore, z=BORE):
    """Steel barrel inside a muzzle piece, bored through, dark at the bottom."""
    lathe([(r, 0), (r, y0 - y1 - .0008), (r - .0008, y0 - y1), (bore, y0 - y1), (bore, 0), (r, 0)], (0, y0, z), (0, -1, 0), "steel", seg=36)
    disc((0, y1 + (y0 - y1) * .55, z), (0, 1, 0), bore * 1.02, .001, "bore", seg=32, bevel=0)


def pmap(pts, k, dy, dz):
    return [(y * k + dy, z * k + dz) for y, z in pts]


def capsule(p, q, u, w, up, down, m="graphite"):
    """One clean cutter with round ends from p to q (centres of the ends), w wide, reaching `up` along u and `down` against it."""
    p, q, u = Vector(p), Vector(q), Vector(u).normalized()
    d = (q - p).normalized()
    t = d.cross(u)
    rim = [c + (d * math.cos(a) + t * math.sin(a)) * w / 2 for c, a0 in ((p, math.pi / 2), (q, -math.pi / 2)) for a in [a0 + math.pi * i / 10 for i in range(11)]]
    bm = bmesh.new()
    lo, hi = [bm.verts.new(v - u * down) for v in rim], [bm.verts.new(v + u * up) for v in rim]
    bm.faces.new(lo)
    bm.faces.new(hi)
    n = len(lo)
    for i in range(n):
        bm.faces.new((lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]))
    return kit._finish(bm, m)


def gripside(pts, x, t, n=11, hole=(), lean=-24):
    """Moulded grip panels on both sides: a rim, and inside it two sets of crossing grooves. pts: outline (y, z)."""
    y0, y1, z0, z1 = min(p[0] for p in pts), max(p[0] for p in pts), min(p[1] for p in pts), max(p[1] for p in pts)
    for s in (-1, 1):
        base = kit.prism(pts, t * .7, "grip", at=s * x, bevel=0)
        cut(base, *[kit.prism(h, .2, "grip", bevel=0) for h in hole], bevel=t * .2) if hole else finish(base, t * .2)
        inner = kit.prism(inset(pts, (y1 - y0) * .10), t, "grip", at=s * (x + t * .35), bevel=0)
        cs, step = [kit.prism(h, .2, "grip", bevel=0) for h in hole], (z1 - z0) / n
        for k in range(-3, n + 4):
            for a in (lean, -lean):
                cs.append(bit((t * .9, (y1 - y0) * 3, step * .20), (s * (x + t * .95), (y0 + y1) / 2, z0 + (k + .5) * step), "grip", rot=(a, 0, 0)))
        cut(inner, *cs, bevel=0)


def trigger(P, w, zt, k):
    """Curved trigger with the safety blade standing proud in its middle."""
    bow = [(-.040, zt + .016), (-.052, zt + .016), (-.0535, zt + .004), (-.0555, zt - .006), (-.0590, zt - .015), (-.0620, zt - .020), (-.0580, zt - .0225), (-.0530, zt - .016),
           (-.0495, zt - .007), (-.0470, zt), (-.040, zt + .003)]
    for m, wide, d in (("alu", w, 0), ("gunmetal", w * .34, -.0016)):
        finish(kit.prism(P([(y + (d if y < -.0505 else 0), z) for y, z in bow]), wide, m, bevel=0), .0008 * k)


def hand(k=K, dy=.124, dz=-.0317, w=.034, trig=True):
    """Trigger, magazine catch and grip of the Halyard, moved to where the game's hand is."""
    P = lambda pts: pmap(pts, k, dy, dz)  # noqa: E731
    ribs = [kit.beam((-.1, *q), (.1, *q), (.0035, .0035), (.0035, .0035), "graphite", bevel=0) for q in P([(-.0148 + .00165 * i, -.0330 - .0105 * i) for i in range(5)])]
    side("graphite", P([(.030, .018), (-.022, .018), (-.012, -.020), (.002, -.105), (.012, -.112), (.052, -.104), (.056, -.094), (.040, -.030)]), w * k, ribs,
         ch=.006 * k, deep=.009 * k, bevel=.004 * k)
    gripside(P([(.0265, -.010), (-.0035, -.010), (.0085, -.0925), (.0455, -.0870)]), w * k * .492, .0034 * k)
    side("rubber", P([(.0015, -.0900), (.0036, -.1062), (.0126, -.1150), (.0514, -.1068), (.0548, -.0965), (.0535, -.0880)]), w * k * .99, ch=.0055 * k, deep=.009 * k, bevel=.0012)
    for s in (-1, 1):                                   # what holds the panels
        for q in P([(.0135, -.0135), (.0275, -.0850)]):
            screw((s * (w * k * .492 + .0025 * k), *q), (s, 0, 0), .0034 * k, "anodized")
    if trig:
        trigger(P, .008 * k, .008, k)


def selector(y, z, x, k=K):
    for s in (-1, 1):
        disc((s * x, y, z), (s, 0, 0), .0100 * k, .0030 * k, "gunmetal", seg=32)
        disc((s * x, y, z), (s, 0, 0), .0078 * k, .0065 * k, "anodized", seg=28)
        beam((s * (x + .0032 * k), y, z), (s * (x + .0032 * k), y - .024 * k, z + .003 * k), (.0040 * k, .0085 * k), (.0032 * k, .0050 * k), "steel", bevel=.0012)
        for i in range(3):
            box((.0012 * k, .0012 * k, .0055 * k), (s * (x + .0052 * k), y - (.0125 + .0032 * i) * k, z + .0016 * k), "gunmetal", bevel=0)


GUARD = pmap([(-.026, .006), (-.088, .008), (-.080, -.022), (-.030, -.025)], K, .124, -.0317)
# underside of every long gun's lower receiver around the guard, from the front to the back
MID = [(.000, -.072), (.094, -.078), (.108, -.040)]


def guard():
    return kit.prism(GUARD, .3, "graphite", bevel=0)


def port(y, z, x, L=.060, h=.0185):
    """What sits in the ejection port that portcut() opened on the right side: a sunk frame, the bolt in it, dark space in front of the bolt."""
    f = _rrect(y, z, L - .0002, h - .0002, -(x - .0044), .0062, "graphite")
    cut(f, _rrect(y - L * .005, z, L - .0062, h - .0052, -x, .05, "graphite"), bevel=.0006)
    box((.0010, L * .96, h * .94), (-(x - .0074), y, z), "bore", bevel=0)
    b, e = y + L * .5 - .003, y - L * .16                # bolt from b forward to its face e
    n = kit.box((.0040, b - e, h - .0062), (-(x - .0062), (b + e) / 2, z), "steel", bevel=0)
    cut(n, *[bit((.0016, .0011, h), (-(x - .0042), e + L * (.10 + .045 * i), z), "steel") for i in range(3)], bit((.0018, (b - e) * .34, h * .16), (-(x - .0042), e + (b - e) * .74, z), "steel"), bevel=.0006)
    box((.0016, L * .20, h * .20), (-(x - .0040), e + L * .075, z + h * .10), "gunmetal", bevel=.0004)      # the claw
    box((.0040, .0030, h - .0060), (-(x - .0062), y - L * .5 + .0050, z), "gunmetal", bevel=.0004)          # mouth of the chamber
    c, d = y + L * .5 + .0012, max(.0055, h * .30)
    hull([[(-(x - .001 + t), c + a, z + q) for a, q in ((.001, -h * .50), (.001, h * .42), (d * 2.0, h * .28), (d * 2.0, -h * .36))] for t in (0, .0012)]
         + [[(-(x + d), c + a, z + q) for a, q in ((.0014, -h * .40), (.0014, h * .33), (d * 1.0, h * .27), (d * 1.0, -h * .34))]], "graphite", bevel=.0009)


def _rrect(y, z, L, h, x, t, m="shell"):
    """Rounded plate or cutter standing across x, L long and h high, t thick, centred at x."""
    r, p = h * .26, []
    for cy, cz, a0 in ((L / 2 - r, h / 2 - r, 0), (-L / 2 + r, h / 2 - r, 90), (-L / 2 + r, -h / 2 + r, 180), (L / 2 - r, -h / 2 + r, 270)):
        p += [(y + cy + r * math.cos(math.radians(a0 + 18 * i)), z + cz + r * math.sin(math.radians(a0 + 18 * i))) for i in range(6)]
    return kit.prism(p, t, m, at=x, bevel=0)


def portcut(y, z, x, L=.060, h=.0185):
    return [_rrect(y, z, L, h, -(x + .001), .0172)]


def seam(y, x, z0, z1, t=.0012, d=.0011):
    """Shallow line around the sides of a slide: a joint, not a break."""
    return [bit((d * 2, t, z1 - z0), (s * x, y, (z0 + z1) / 2), "shell") for s in (-1, 1)] + [bit((x * 2, t, d * 2), (0, y, z1), "shell")]


def handle(y, z, x, k=K):
    """Charging handle, the piece that jumps back: a scooped tab with a serrated face, its stem standing in the groove."""
    old = S.current
    part("bolt", (0, y, z), "body")
    for s in (-1, 1):
        box((.0090, .026 * k, .0056), (s * (x - .0030), y + .003 * k, z), "steel", bevel=.0006)
        t = kit.prism([(s * (x + .0010), y - .0105 * k), (s * (x + .0085 * k), y - .0085 * k), (s * (x + .0095 * k), y - .0040 * k), (s * (x + .0070 * k), y + .0090 * k), (s * (x + .0010), y + .0100 * k)],
                      .0100 * k, "anodized", axis="z", at=z, bevel=0)
        cut(t, *[bit((.0030 * k, .0014 * k, .03), (s * (x + (.0093 - .0016 * i) * k), y - (.0010 - .0034 * i) * k, z), "anodized") for i in range(3)], bevel=.0008)
    S.current = old


def groove(y0, y1, z, h, x, sides=(-1, 1)):
    """Deep slot with round ends for a charging handle; its floor is dark."""
    h = .0076
    for s in sides:
        box((.0010, abs(y1 - y0) + h, h * 1.5), (s * (x - .0074), (y0 + y1) / 2, z), "bore", bevel=0)
    return [capsule((s * x, y0, z), (s * x, y1, z), (s, 0, 0), h, .01, .0076, "shell") for s in sides]


def pad(y, z0, z1, w=.052, t=.0245):
    """Rubber butt pad whose back is at y: grooved, on a thin bolted plate."""
    f, h = y - t, z1 - z0
    cs = [bit((.2, .0055, .0032), (0, 0, 0), "rubber") for _ in range(9)]
    out = [(f + .003, z0), (f + .003, z1), (f + t * .72, z1 - .005), (y - .0012, z1 - h * .22), (y, (z0 + z1) / 2), (y - .0012, z0 + h * .22), (f + t * .78, z0 + .002)]
    for i, c in enumerate(cs):
        z = z0 + h * (.12 + .095 * i)
        c.data.transform(Matrix.Translation((0, y, z)))
    side("rubber", out, w, cs, ch=.005, deep=.007, bevel=.0014)
    side("gunmetal", [(f, z0 - .0004), (f, z1 + .0004), (f + .0036, z1 + .0004), (f + .0036, z0 - .0004)], w * 1.01, ch=.0008, deep=.002, bevel=.0006)


def ammo(pts, r, x, cx=0.0):
    """Row of rounds lying across behind the windows: round heads with rim and primer on the right, bullet tips on the left. pts are (y, z)."""
    for y, z in pts:
        rod((cx - x, y, z), (cx + x - .001, y, z), r, "brass", seg=20)
        c = V(cx - x, y, z)
        kit.lathe([(r * .98, -.0002), (r * .98, .0004), (r * .80, .0009), (r * .50, .0009), (r * .48, .0003), (0, .0003)], c, (-1, 0, 0), "brass", seg=20)
        disc(c - V(.0005, 0, 0), (-1, 0, 0), r * .42, .0007, "copper", seg=16, bevel=0)
        lathe([(r * .98, -.001), (r * .84, .0002), (r * .80, .0004), (r * .74, r * .30), (r * .52, r * .58), (r * .22, r * .74), (0, r * .76)], (cx + x - .0008, y, z), (1, 0, 0), "copper", seg=20, angle=50)


def line(a, b, n):
    return [(a[0] + (b[0] - a[0]) * i / (n - 1), a[1] + (b[1] - a[1]) * i / (n - 1)) for i in range(n)]


def boxmag(pts, w, win=None, n=5, r=.0046, ribs=(), foot=None):
    """Straight magazine with a framed window of round heads. win: ((y, z) top, (y, z) bottom)."""
    cs = [capsule((s * w / 2, y - d / 2, z), (s * w / 2, y + d / 2, z), (s, 0, 0), .0036, .01, .0026, "shell2") for y, z, d in ribs for s in (-1, 1)]
    if win:
        cs.append(_slot(*win[0], *win[1], r * 3.2, m="shell2"))
    side("shell2", pts, w, cs, ch=.004, deep=.006, bevel=.0022)
    if win:
        (y0, z0), (y1, z1) = win
        a = math.degrees(math.atan2(y1 - y0, z0 - z1))
        box((w * .62, r * 3.3, abs(z1 - z0) + r * 3.3), (0, (y0 + y1) / 2, (z0 + z1) / 2), "glass", rot=(a, 0, 0), bevel=0)
        ammo(line(win[0], win[1], n), r, w * .43)
        d = V(0, y1 - y0, z1 - z0).normalized()
        for s in (-1, 1):
            u, c0, c1 = V(s, 0, 0), V(s * w / 2, y0, z0), V(s * w / 2, y1, z1)
            f = capsule(c0, c1, u, r * 4.6, .0007, .0030, "graphite")
            cut(f, capsule(c0, c1, u, r * 3.0, .01, .01), bevel=.0006)
    if foot:
        prism(foot, w * 1.12, "rubber", bevel=.0018)
        ys, zs = [p[0] for p in foot], [p[1] for p in foot]
        lean = math.degrees(math.atan2(foot[1][1] - foot[0][1], foot[1][0] - foot[0][0]))
        lean = (lean + 90) % 180 - 90
        for s in (-1, 1):
            box((.0012, (max(ys) - min(ys)) * .62, (max(zs) - min(zs)) * .16), (s * w * .56, (min(ys) + max(ys)) / 2, (min(zs) + max(zs)) / 2), "gunmetal", rot=(lean, 0, 0), bevel=0)


def railtop(y0, y1, z=.1243, w=.030):
    """Sight rail, its top at z + .0087, with sloped end stops and its bolts in the slots. The rifles share one, .133 up."""
    rail((0, y0, z), (0, y1, z), (0, 0, 1), w=w)
    for y, d in ((y0, 1), (y1, -1)):
        prism([(y - d * .001, z - .002), (y - d * .001, z + .0080), (y + d * .0030, z + .0080), (y + d * .0120, z + .0010), (y + d * .0120, z - .002)], w * .80, "anodized", bevel=.0009)
    n = int(abs(y1 - y0) / .010)
    for i in (1, n // 2, n - 2):
        y = y0 + (y1 - y0) * (i + 1.0) / n
        screw((0, y, z + .0038), (0, 0, 1), .0030, "steel")


def reflex(y, z, k=1.35):
    """Low open sight standing on z: a clamped base, a hooded window with a coated glass, two adjusters."""
    side("graphite", [(y + .042 * k, z + .0015 * k), (y + .042 * k, z + .0105 * k), (y + .037 * k, z + .0145 * k), (y - .022 * k, z + .0145 * k), (y - .026 * k, z + .0110 * k), (y - .026 * k, z + .0015 * k)],
         .031 * k, ch=.0030 * k, deep=.0045 * k, bevel=.0012)
    hood = [(y + .012 * k, z + .0125 * k), (y - .0060 * k, z + .0455 * k), (y - .0250 * k, z + .0470 * k), (y - .0265 * k, z + .0440 * k), (y - .0265 * k, z + .0125 * k)]
    side("graphite", hood, .0360 * k, [bit((.0285 * k, .2, .0265 * k), (0, y, z + .0295 * k), "graphite")], ch=.0032 * k, deep=.0034 * k, bevel=.0010)
    box((.0285 * k, .0024, .0270 * k), (0, y - .0190 * k, z + .0295 * k), "lensblue", rot=(-6, 0, 0), bevel=0)
    for s in (-1, 1):                                   # clamp jaws on the rail, their cross bolts, adjuster, lamp
        box((.0050 * k, .040 * k, .0100 * k), (s * .0135 * k, y + .012 * k, z - .0010 * k), "anodized", bevel=.0010)
        disc((s * .0165 * k, y + .024 * k, z + .0005 * k), (s, 0, 0), .0046 * k, .0034 * k, "steel", seg=6, bevel=.0004)
        lathe([(.0050 * k, 0), (.0050 * k, .0030 * k), (.0042 * k, .0036 * k), (0, .0036 * k)], (s * .0155 * k, y - .012 * k, z + .0078 * k), (s, 0, 0), "anodized", seg=24)
        box((.0008, .0075 * k, .0010 * k), (s * (.0155 * k + .0037 * k), y - .012 * k, z + .0078 * k), "polymer", bevel=0)
        led((s * .0156 * k, y + .010 * k, z + .0085 * k), (s, 0, 0), "led_green", .0013 * k)
    box((.0120 * k, .0100 * k, .0030 * k), (0, y + .0300 * k, z + .0150 * k), "polymer", bevel=.0008)


def boxsight(w0, h0, c, y0=.1450, y1=-.1050):
    """The maker's sealed box sight: hooded front glass, eye cup, side drum, slim panels let into the sides, two bolted clamps."""
    W, H = w0 + .0055, h0 + .0070
    m = pod((0, y0, c), (0, y1, c), [(0, w0, h0, .5), (.08, w0 + .0040, h0 + .0050, .5), (.92, W, H, .5), (1, W - .0010, H - .0010, .42)], "graphite", bevel=0)
    f = y1 + (y0 - y1) * .32
    cs = [slab("y", y0 - (y0 - y1) * .32, .0024, m="graphite"), kit.prism([(x, c + z) for x, z in style_c.mirror([(0, -H + .0040), (W - .0040 - H * .36, -H + .0040), (W - .0040, -H + .0040 + H * .36), (W - .0040, H - .0040 - H * .36), (W - .0040 - H * .36, H - .0040), (0, H - .0040)])], .034, "graphite", axis="y", at=y1 + .005, bevel=0)]
    for s in (-1, 1):
        cs += [capsule((s * (W - .0016), y1 + .060 - i * .0110, c - H * .28), (s * (W - .0016), y1 + .060 - i * .0110, c + H * .28), (s, 0, 0), .0045, .01, .0022) for i in range(3)]
    cut(m, *cs, bevel=.0020)
    box(((W - .0060) * 2, .0030, (H - .0060) * 2), (0, y1 + .0200, c), "lensblue", bevel=0)
    for z in (-1, 1):
        box((W * 1.5, .0030, .0014), (0, y1 + .0120, c + z * (H - .0048)), "polymer", bevel=0)
    lathe([(w0 * .60, 0), (w0 * .92, .0012), (w0 * .95, .0070), (w0 * .80, .0110), (w0 * .66, .0110), (w0 * .60, .0040), (w0 * .60, 0)], (0, y0 - .0010, c + .0010), (0, 1, 0), "rubber", seg=40, angle=30)
    disc((0, y0 + .0030, c + .0010), (0, 1, 0), w0 * .62, .0020, "glass", seg=36)
    box((W * .80, .060, .0022), (0, y1 + .110, c + H + .0002), "polymer", bevel=.0008)
    for y in (.098, -.030):
        side("anodized", [(y + .0130, .1310), (y + .0130, .1405), (y + .0090, c - H + .0030), (y - .0090, c - H + .0030), (y - .0130, .1405), (y - .0130, .1310)], .0370, ch=.0020, deep=.0040, bevel=.0010)
        for s in (-1, 1):
            disc((s * .0190, y, .1345), (s, 0, 0), .0046, .0040, "steel", seg=6, bevel=.0005)
    for s in (-1, 1):
        q = V(s * (W - .0014), .010, c)
        d = kit.lathe([(.0126, 0), (.0126, .0062), (.0116, .0074), (0, .0074)], q, (s, 0, 0), "anodized", seg=48)
        cut(d, *[kit.rod(q + V(-s * .001, math.cos(a) * .0131, math.sin(a) * .0131), q + V(s * .02, math.cos(a) * .0131, math.sin(a) * .0131), .0010, "anodized", seg=8) for a in [math.pi * i / 12 for i in range(24)]], bevel=0)
        box((.0008, .0016, .0070), (q.x + s * .0076, q.y, q.z + .0070), "shell", bevel=0)
        led((s * (w0 + .0048), y0 - .061, c + .0040), (s, 0, 0), "led_green", .0016)
        screw((s * (W - .0006), y1 + .029, c - H * .30), (s, 0, 0), .0034, "anodized")
        screw((s * (w0 + .0039), y0 - .033, c - H * .20), (s, 0, 0), .0034, "anodized")


def irons(y0, y1, z, k=1.0, w=.030):
    """Folding sights: behind a ring in a hinged leaf with a click drum, in front a post between two wings."""
    for y, d in ((y0, 1), (y1, -1)):
        side("graphite", [(y - .0150 * k, z - .001), (y - .0150 * k, z + .0070 * k), (y - .0080 * k, z + .0110 * k), (y + .0080 * k, z + .0110 * k), (y + .0150 * k, z + .0070 * k), (y + .0150 * k, z - .001)],
             w, ch=.0022 * k, deep=.0035 * k, bevel=.0010)
        for s in (-1, 1):
            disc((s * w * .50, y, z + .0060 * k), (s, 0, 0), .0036 * k, .0024 * k, "steel", seg=24, bevel=.0005)
            box((.0008, .0052 * k, .0010 * k), (s * (w * .50 + .0012 * k), y, z + .0060 * k), "polymer", rot=(30, 0, 0), bevel=0)
    # rear leaf
    c = z + .0250 * k
    leaf = kit.prism([(-.0060 * k, z + .008 * k), (.0060 * k, z + .008 * k), (.0075 * k, c - .0125 * k), (.0130 * k, c - .0050 * k), (.0130 * k, c + .0060 * k), (.0075 * k, c + .0120 * k),
                      (-.0075 * k, c + .0120 * k), (-.0130 * k, c + .0060 * k), (-.0130 * k, c - .0050 * k), (-.0075 * k, c - .0125 * k)], .0062 * k, "graphite", axis="y", at=y0, bevel=0)
    cut(leaf, kit.rod((0, y0 - .05, c), (0, y0 + .05, c), .0082 * k, "graphite", seg=36), bevel=.0010)
    torus((0, y0, c), (0, 1, 0), .0074 * k, .0014 * k, "anodized", seg=36)
    for s in (-1, 1):
        lathe([(.0050 * k, 0), (.0050 * k, .0030 * k), (.0042 * k, .0038 * k), (0, .0038 * k)], (s * .0125 * k, y0, c), (s, 0, 0), "anodized", seg=20)
    # front wings and post
    for s in (-1, 1):
        o = [(y1 + .0085 * k, z + .008 * k), (y1 + .0060 * k, z + .0300 * k), (y1 + .0020 * k, z + .0380 * k), (y1 - .0050 * k, z + .0380 * k), (y1 - .0110 * k, z + .0150 * k), (y1 - .0110 * k, z + .008 * k)]
        t = kit.prism(o, .0036 * k, "graphite", at=s * w * .37, bevel=0)
        cut(t, capsule((s * w * .37, y1 - .0014 * k, z + .0160 * k), (s * w * .37, y1 - .0004 * k, z + .0270 * k), (1, 0, 0), .0052 * k, .02, .02), bevel=.0009)
    lathe([(.0052 * k, 0), (.0052 * k, .0022 * k), (.0030 * k, .0030 * k), (.0024 * k, .0090 * k), (.0016 * k, .0120 * k), (.0016 * k, .0165 * k)], (0, y1, z + .0110 * k), (0, 0, 1), "steel", seg=24)


def name(s, y, z, x, size=.0115):
    for q in (-1, 1):
        stencil(s, (q * x, y, z), size, "mark", normal=(q, 0, 0))


def pins(pts, x, r=.0045):
    for s in (-1, 1):
        screws([(s * x, y, z) for y, z in pts], (s, 0, 0), r)


def ring(y, z):
    torus((0, y, z), (1, 0, 0), .0130, .0031, "steel", seg=24)


def cassette(c, r, L, n, m="shell2"):
    """Rotary cassette with n chambers along the barrel, the Scupper's in any size: fluted shell, two dark retaining bands. The shells point
    forward: blunt noses in the chambers in front, brass heads behind, and a window over each shows its brass foot and ribbed case."""
    c = Vector(c)
    k = r / .043
    b = kit.lathe([(r - .007 * k, -L / 2), (r, -L / 2 + .004 * k), (r, L / 2 - .004 * k), (r - .007 * k, L / 2)], c, (0, -1, 0), m, seg=72)
    f = frame(c, c + V(0, -1, 0))
    R0, cr = .0265 * k, min(.0098 * k, .0265 * k * math.sin(math.pi / n) * .80)
    cs, mid, fr = [], [], V(0, -1, 0)
    for i in range(n):
        a = i * 2 * math.pi / n - math.pi / 2 + math.pi / n
        u = f.to_3x3() @ V(math.cos(a), math.sin(a), 0)
        cs.append(kit.rod(c + u * r * 1.17 - V(0, L * .26, 0), c + u * r * 1.17 + V(0, L * .22, 0), .0105 * k, m, seg=28))      # flute between two chambers
        a -= math.pi / n
        u = f.to_3x3() @ V(math.cos(a), math.sin(a), 0)
        q = c + u * R0
        cs.append(kit.rod(q + V(0, L * .7, 0), q - V(0, L * .7, 0), cr, m, seg=28))
        cs.append(capsule(c + u * r + V(0, L * .205, 0), c + u * r - V(0, L * .215, 0), u, cr * 1.15, .01, r - R0, m))
        mid.append((q, u))
    cut(b, *cs, bevel=.0011)
    for y in (L * .355, -L * .385):                     # bands
        w = .0070 * k
        g = kit.lathe([(r - .002, -w / 2), (r + .0007 * k, -w / 2), (r + .0007 * k, w / 2), (r - .002, w / 2)], c + V(0, y, 0), (0, -1, 0), "graphite", seg=72)
        finish(g, .0006)
        ring_of(lambda p, ax: screw(p, (p - c - V(0, y, 0)), .0019 * k, "anodized"), c + V(0, y, 0), (0, -1, 0), r + .0004 * k, n, math.pi / 2)
    s = cr * .955
    for q, u in mid:
        back = q + V(0, L / 2 - .0040 * k, 0)
        lathe([(0, .0010), (s * .42, .0010), (s * .46, 0), (s * .86, 0), (s, .0012), (s, .0030 * k), (s * .92, .0036 * k), (s * .92, .0052 * k), (s, .0058 * k), (s, L * .34)], back, fr, "brass", seg=32)
        disc(back - V(0, .0004, 0), fr, s * .38, .0010, "copper", seg=18, bevel=0)
        case = [(s * .985, L * .34)]
        for j in range(9):
            y = L * (.355 + .052 * j)
            case += [(s * .985, y), (s * .93, y + L * .010), (s * .93, y + L * .026), (s * .985, y + L * .036)]
        case += [(s * .985, L - .0125 * k), (s * .86, L - .0095 * k), (s * .52, L - .0092 * k), (s * .40, L - .0112 * k), (0, L - .0112 * k)]
        lathe(case, back, fr, "hullcase", seg=32, angle=25)
        for j in range(3):                              # fold of the closed mouth
            t = V(0, 0, 1) * math.cos(j * math.pi / 3) + V(1, 0, 0) * math.sin(j * math.pi / 3)
            p = back + fr * (L - .0093 * k)
            beam(p - t * s * .74, p + t * s * .74, (.0008 * k, .0006 * k), (.0008 * k, .0006 * k), "bore", up=fr, bevel=0)
    for e in (1, -1):
        lathe([(.0125 * k, 0), (.0125 * k, .0030 * k), (.0100 * k, .0048 * k), (.0046 * k, .0048 * k), (.0040 * k, .0030 * k), (0, .0030 * k)], c - V(0, e * (L / 2 - .001), 0), (0, -e, 0), "anodized", seg=36)


# ------------------------------------------------------------------------------------------------ pistols, bore at z .036
def _pframe(front, w=.040, rear=.050, top=.0135, fat=0.0, hole=(), see=()):
    """Pistol frame, guard and grip in one piece, with its catches. The hand is at (.013, -.061). hole: cutters, see: outlines of openings in the grip panels."""
    f = fat
    g = kit.prism([(-.024, -.011), (-.076, -.009), (-.070, -.039), (-.022, -.042)], .2, "graphite", bevel=0)
    pts = [(rear, top), (front, top), (front + .004, -.006), (-.088, -.010), (-.080, -.048), (-.0220, -.0515), (-.0072 - f, -.0560), (.008 - f, -.116), (.056 + f, -.110),
           (.034 + f, -.022), (rear + .004, -.006)]
    ribs = [kit.beam((-.1, y, z), (.1, y, z), (.0024, .0024), (.0024, .0024), "graphite", bevel=0)
            for y, z in [(-.0132 - f + .00245 * i, -.0550 - .0100 * i) for i in range(5)] + [(.0420 + f + .00245 * i, -.0530 - .0100 * i) for i in range(5)]]
    slots_ = [bit((.2, .0040, .0055), (0, y, -.0092), "graphite") for y in ([front + .018 + .009 * i for i in range(int((-.092 - front - .018) / .009) + 1)] if front < -.112 else [])]
    side("graphite", pts, w, [g, *hole, *ribs, *slots_], ch=.005, deep=.008, bevel=.0022)
    trigger(lambda q: [(y * .82 + .0028, z * 1.3 - .0060) for y, z in q], .0080, .006, .8)
    gripside([(.0290 + f * .8, -.029), (-.0050 - f * .8, -.029), (.0133 - f * .8, -.1070), (.0480 + f * .8, -.1020)], w * .490, .0026, 13, hole=see)
    for s in (-1, 1):
        for y, z in ((.0112, -.0335), (.0312, -.0990)):
            screw((s * (w * .490 + .0019), y, z), (s, 0, 0), .0024, "anodized")
        disc((s * w * .500, -.0135, -.0215), (s, 0, 0), .0044, .0036, "anodized", seg=24, bevel=.0008)              # magazine catch
        disc((s * w * .500, -.0135, -.0215), (s, 0, 0), .0026, .0046, "gunmetal", seg=20, bevel=.0005)
        beam((s * w * .505, -.0060, .0075), (s * w * .505, -.0400, .0072), (.0028, .0062), (.0024, .0044), "anodized", bevel=.0008)      # slide stop
        for i in range(4):
            box((.0008, .0010, .0040), (s * (w * .505 + .0015), -.0100 - .0026 * i, .0075), "gunmetal", bevel=0)
        disc((s * w * .500, -.0600, .0040), (s, 0, 0), .0040, .0030, "gunmetal", seg=24, bevel=.0006)              # takedown pin
        box((.0012, .0050, .0010), (s * (w * .500 + .0014), -.0600, .0040), "polymer", rot=(35, 0, 0), bevel=0)


def _psights(y0, y1, z, w=.026, front=True):
    """Notch behind, post in front, both dovetailed into the slide. Pale dots, no lamp."""
    b = kit.prism([(y0 + .0075, z - .002), (y0 + .0075, z + .0090), (y0 + .0055, z + .0104), (y0 - .0030, z + .0104), (y0 - .0100, z + .0020), (y0 - .0100, z - .002)], w * .92, "graphite", bevel=0)
    cut(b, bit((.0064, .06, .0070), (0, y0, z + .0092), "graphite"), bevel=.0008)
    for x in (-w * .27, w * .27):
        disc((x, y0 + .0076, z + .0055), (0, 1, 0), .0013, .0008, "shell", seg=14, bevel=0)
    if not front:
        return
    prism([(y1 + .0070, z - .002), (y1 + .0060, z + .0098), (y1 + .0020, z + .0102), (y1 - .0090, z + .0010), (y1 - .0090, z - .002)], .0056, "graphite", bevel=.0007)
    box((w * .60, .0100, .0020), (0, y1, z + .0003), "graphite", bevel=.0006)
    disc((0, y1 + .0066, z + .0070), (0, 1, .1), .0013, .0010, "shell", seg=14, bevel=0)


def pfoot(w, d=0.0, drop=0.0, m="shell2"):
    """Foot of a pistol magazine under the grip: collar, shell with a finger lip and two milled lines, rubber sole."""
    side("graphite", [(.0085 - d, -.1140), (.0560 + d, -.1085), (.0580 + d, -.1145), (.0095 - d, -.1200)], w * .94, ch=.003, deep=.005, bevel=.0012)
    o = [(.0062 - d, -.1190), (.0588 + d, -.1130), (.0618 + d, -.1190), (.0608 + d, -.1290 - drop), (.0080 - d, -.1350 - drop), (.0000 - d, -.1330 - drop), (.0010 - d, -.1260)]
    t = V(0, .0526 + 2 * d, .0060).normalized()
    cs = [capsule(V(s * w / 2, .0240 + d, -.1240 - drop * .5 - .0036 * i) - t * .010, V(s * w / 2, .0240 + d, -.1240 - drop * .5 - .0036 * i) + t * .012, (s, 0, 0), .0016, .01, .0011, m) for i in range(2) for s in (-1, 1)]
    side(m, o, w, cs, ch=.0035, deep=.006, bevel=.0014)
    side("rubber", [(.0010 - d, -.1325 - drop), (.0600 + d, -.1283 - drop), (.0592 + d, -.1318 - drop), (.0080 - d, -.1378 - drop), (.0012 - d, -.1362 - drop)], w * .95, ch=.002, deep=.004, bevel=.0009)
    for s in (-1, 1):
        screw((s * (w / 2 - .0002), .0530 + d, -.1215 - drop * .5), (s, 0, 0), .0018, "anodized")


def chamber(y, L, z, h, x=.0200):
    """What shows in a pistol's port: the claw that pulls the case out, and the seam of the chamber."""
    box((.0016, L * .42, h * .30), (-x, y + L * .24, z - h * .08), "gunmetal", bevel=.0005)
    box((.0022, .0022, h * .44), (-x, y + L * .04, z - h * .08), "gunmetal", bevel=.0005)
    box((.0010, .0009, h * .96), (-x, y - L * .06, z), "polymer", bevel=0)


def _serrate(y0, n, z, h, x, d=.0065):
    return [bit((.006, .0028, h), (s * x, y0 - i * d, z), "shell", rot=(14, 0, 0)) for i in range(n) for s in (-1, 1)]


def bodkin():
    """0.27 m service pistol: the smallest member of the family."""
    part("body")
    _pframe(-.128)
    selector(.032, .004, .0205, .62)
    pins([(-.108, .003)], .0200, .0028)
    # fixed front block that holds the swappable barrel
    pod((0, -.1290, .036), (0, -.1545, .036), [(0, .0235, .0225, .45), (.7, .0235, .0225, .45), (1, .020, .019, .45)], "graphite", bevel=.0014)
    for s in (-1, 1):
        disc((s * .0236, -.1405, .0300), (s, 0, 0), .0046, .0024, "gunmetal", seg=24, bevel=.0006)
        beam((s * .0246, -.1405, .0300), (s * .0246, -.1405, .0450), (.0022, .0058), (.0020, .0040), "anodized", up=(0, 1, 0), bevel=.0007)
    part("slide", (0, .006, .033), "body")
    sl = [(.0495, .0150), (.0495, .0530), (.0400, .0635), (-.1130, .0635), (-.1265, .0560), (-.1265, .0150)]
    side("shell", sl, .050, _serrate(.036, 5, .036, .030, .0255) + _serrate(-.0835, 3, .036, .026, .0255) + [bit((.03, .044, .016), (-.020, -.030, .058), "shell")], ch=.007, deep=.009, bevel=.0025)
    prism([(.044, .0125), (.044, .052), (.036, .058), (-.110, .058), (-.121, .052), (-.121, .0125)], .037, "graphite", bevel=.001)
    box((.012, .040, .010), (-.014, -.030, .0555), "steel", bevel=.001)
    chamber(-.030, .040, .0555, .010)
    _psights(.037, -.112, .0635)
    pins([(-.108, .042), (-.072, .042)], .0246, .0026)
    name("BODKIN 9", -.036, .034, .0252, .0066)
    part("barrel", (0, -.154, .036), "body")
    tube(-.150, -.166, .0135, "gunmetal", z=.036)
    tube(-.162, -.211, .0170, "graphite", z=.036, bore=.0062, cuts=[bit((.06, .0045, .009), (0, -.177 - i * .010, .036), "graphite") for i in range(3)])
    part("magazine", (0, .030, -.115), "body")
    pfoot(.044)


def fid():
    """0.32 m heavy pistol: one square barrel block, six fat rounds showing in the grip."""
    part("body")
    win = _slot(.0155, -.042, .0325, -.098, .0135)
    d = V(0, .0170, -.0560).normalized()
    n = V(0, d.z, -d.y)
    see = [[tuple((V(0, y, z) + d * a + n * b).yz) for a, b in q] for y, z, q in ((.0155, -.042, [(-.0085, .0040), (-.0085, -.0040), (-.0055, -.0082), (.0642, -.0082), (.0672, -.0040), (.0672, .0040), (.0642, .0082), (-.0055, .0082)]),)]
    _pframe(-.112, w=.050, rear=.060, fat=.004, hole=[win], see=see)
    selector(.040, .003, .0255, .7)
    pins([(-.098, .003)], .0250, .0032)
    part("slide", (0, .006, .040), "body")
    sl = [(.0600, .0150), (.0600, .0610), (.0460, .0760), (-.0560, .0760), (-.0560, .0150)]
    side("shell", sl, .062, _serrate(.043, 5, .0405, .033, .0318, .0078) + [bit((.034, .050, .020), (-.026, -.018, .070), "shell")], ch=.009, deep=.011, bevel=.003)
    prism([(.054, .0125), (.054, .060), (.042, .070), (-.052, .070), (-.052, .0125)], .047, "graphite", bevel=.001)
    box((.014, .046, .012), (-.017, -.018, .0665), "steel", bevel=.001)
    chamber(-.018, .046, .0665, .012, .0240)
    _psights(.046, -.044, .0760, .032, False)
    pins([(-.045, .024), (-.045, .047)], .0308, .0032)
    name("FID .50", -.010, .036, .0312, .0075)
    part("barrel", (0, -.062, .044), "body")
    # thick square barrel: shell-white sleeve over a dark core, dark muzzle block
    fl = [bit((.012, .110, .0075), (s * .031, -.128, .044), "shell") for s in (-1, 1)]
    b = [(-.0605, .0145), (-.0605, .0735), (-.2000, .0735), (-.2000, .0145)]
    side("shell", b, .058, fl, ch=.008, deep=.010, bevel=.0025)
    box((.050, .148, .048), (0, -.130, .044), "graphite", bevel=.002)
    side("graphite", [(-.2035, .0140), (-.2035, .0745), (-.2510, .0745), (-.2580, .0690), (-.2580, .0195), (-.2510, .0140)], .0600,
         [kit.rod((0, -.190, .044), (0, -.30, .044), .0090, "graphite", seg=32)]
         + [kit.prism([(-.2170 - i * .0165, .0320), (-.2205 - i * .0165, .0590), (-.2290 - i * .0165, .0590), (-.2255 - i * .0165, .0320)], .2, "graphite", bevel=0) for i in range(2)], ch=.0065, deep=.008, bevel=.0014)
    pins([(-.2095, .0220), (-.2095, .0660)], .0298, .0026)
    lathe([(.0092, 0), (.0135, 0), (.0135, .0012), (.0118, .0022), (.0092, .0010), (.0092, 0)], (0, -.2575, .044), (0, -1, 0), "gunmetal", seg=40)
    liner(-.19, -.250, .0125, 0.0090, .044)
    box((.010, .150, .006), (0, -.136, .0755), "graphite", bevel=.001)
    prism([(-.2290, .0735), (-.2300, .0850), (-.2340, .0855), (-.2460, .0745)], .0052, "graphite", bevel=.0008)
    for y in (-.070, -.200):
        screw((0, y, .0783), (0, 0, 1), .0026, "anodized")
    pins([(-.076, .026), (-.188, .026)], .0288, .0030)
    part("magazine", (0, .030, -.115), "body")
    a = math.degrees(math.atan2(.017, .056))
    box((.034, .026, .084), (0, .0238, -.070), "glass", rot=(a, 0, 0), bevel=0)
    ammo(line((.0165, -.0445), (.0318, -.0955), 6), .0048, .0222)
    pfoot(.054, .004, .002)


def kedge():
    """0.38 m quiet pistol: a short white slide behind one long fat tube."""
    part("body")
    _pframe(-.150, w=.042, rear=.052, hole=[bit((.2, .10, .02), (0, -.1370, .0200), "graphite")])
    selector(.034, .004, .0215, .62)
    pins([(-.136, .003)], .0210, .0028)
    part("slide", (0, .006, .038), "body")
    sl = [(.0540, .0150), (.0540, .0560), (.0420, .0690), (-.0700, .0690), (-.0840, .0600), (-.0840, .0150)]
    side("shell", sl, .054, _serrate(.040, 6, .040, .032, .0275) + [bit((.03, .038, .016), (-.021, -.024, .064), "shell")], ch=.008, deep=.010, bevel=.0028)
    prism([(.048, .0125), (.048, .055), (.038, .063), (-.068, .063), (-.078, .056), (-.078, .0125)], .040, "graphite", bevel=.001)
    box((.012, .034, .010), (-.0146, -.024, .0610), "steel", bevel=.001)
    chamber(-.024, .034, .0610, .010, .0206)
    _psights(.040, -.060, .0690)
    name("KEDGE 9 Q", -.036, .036, .0272, .0068)
    part("barrel", (0, -.090, .041), "body")
    z = .0425
    tube(-.082, -.100, .0200, "gunmetal", z=z)
    kn = kit.lathe([(.0240, 0), (.0255, .0015), (.0255, .0125), (.0240, .0140)], (0, -.0860, z), (0, -1, 0), "anodized", seg=60)
    cut(kn, *[kit.rod(V(math.cos(t) * .0263, -.080, z + math.sin(t) * .0263), V(math.cos(t) * .0263, -.110, z + math.sin(t) * .0263), .0011, "anodized", seg=8) for t in [2 * math.pi * i / 30 for i in range(30)]], bevel=0)
    bands = [(.0250, 0), (.0275, .003), (.0275, .038), (.0262, .0395), (.0262, .0415), (.0275, .043), (.0275, .190), (.0262, .1915), (.0262, .1935), (.0275, .195), (.0275, .2155), (.0240, .2200),
             (.0195, .2200), (.0170, .2175), (0, .2175)]
    t0 = kit.lathe(bands, (0, -.1000, z), (0, -1, 0), "graphite", seg=80)
    cs = []
    for i in range(6):
        t = math.pi / 3 * i
        u = V(math.cos(t), 0, math.sin(t))
        cs.append(capsule(V(0, -.156, z) + u * .0275, V(0, -.276, z) + u * .0275, u, .0072, .01, .0013))
        cs.append(kit.beam(V(0, -.3080, z) + u * .032, V(0, -.3400, z) + u * .032, (.0066, .0140), (.0066, .0140), "graphite", up=u, bevel=0))
    cs.append(kit.rod((0, -.300, z), (0, -.340, z), .0072, "graphite", seg=32))
    cut(t0, *cs, bevel=.0009)
    disc((0, -.3030, z), (0, 1, 0), .0074, .001, "polymer", seg=28, bevel=0)
    for i in range(4):
        t = math.pi / 2 * i + math.pi / 4
        screw((.0128 * math.cos(t), -.3172, z + .0128 * math.sin(t)), (0, -1, 0), .0018, "anodized")
        u = V(math.cos(t), 0, math.sin(t))
        screw(V(0, -.1210, z) + u * .0270, u, .0020, "anodized")
    part("magazine", (0, .030, -.115), "body")
    pfoot(.046)


def sprat():
    """0.45 m machine pistol: a box with a long magazine through the grip."""
    part("body")
    _pframe(-.216, w=.046, rear=.098, top=.004)
    # square off-white receiver
    up = [(.1060, .004), (.1060, .0700), (.0900, .0860), (-.2000, .0860), (-.2240, .0720), (-.2240, .004)]
    cs = [gap(.052, .0024), gap(-.126, .0024)] + groove(-.010, -.100, .062, .011, .031) + portcut(.012, .034, .0310, .044, .0150) + [_slot(-.146 - i * .024, .030, -.146 - i * .024, .056, .009, m="shell") for i in range(3)]
    side("shell", up, .062, cs, ch=.010, deep=.011, bevel=.003)
    prism([(.099, .010), (.099, .068), (.086, .080), (-.196, .080), (-.216, .069), (-.216, .010)], .046, "graphite", bevel=.001)
    selector(.034, .000, .0235, .7)
    port(.012, .034, .0310, .044, .0150)
    handle(-.088, .062, .031, .80)
    pins([(.092, .018), (.066, .018), (.066, .064), (.040, .064), (-.112, .018), (-.140, .070), (-.212, .018)], .0308, .0033)
    name("SPRAT 9 A", -.072, .032, .0312, .0082)
    # rear cap with sling ring, short stop for the other hand
    prism([(.106, .010), (.106, .070), (.113, .064), (.115, .040), (.113, .014)], .050, "rubber", bevel=.003)
    rod((0, .108, .022), (0, .1165, .022), .0062, "gunmetal", seg=24)
    box((.0070, .0090, .0090), (0, .1185, .022), "steel", bevel=.0015)
    torus((0, .1290, .0200), (1, 0, 0), .0095, .0021, "steel", seg=32)
    side("graphite", [(-.150, .006), (-.206, .006), (-.200, -.016), (-.178, -.062), (-.156, -.066), (-.150, -.056)], .036, ch=.005, deep=.008, bevel=.003)
    rail((0, .076, .0860), (0, -.110, .0860), (0, 0, 1), w=.024)
    reflex(-.010, .0947, .86)
    part("barrel", (0, -.226, .040), "body")
    tube(-.222, -.242, .0165, "gunmetal", z=.040)
    tube(-.238, -.335, .0200, "graphite", z=.040, bore=.0065,
         cuts=[bit((.06, .012, .0085), (0, -.260 - i * .020, .040), "graphite") for i in range(3)] + [bit((.0085, .012, .06), (0, -.260 - i * .020, .040), "graphite") for i in range(3)])
    liner(-.24, -.325, .0090, 0.0065, .040)
    part("magazine", (0, .030, -.115), "body")
    boxmag([(.012, -.100), (.050, -.094), (.0880, -.240), (.0800, -.250), (.0520, -.244), (.0460, -.236)], .032, ((.0420, -.132), (.0620, -.208), ), 9, .0036, foot=[(.044, -.240), (.088, -.248), (.090, -.260), (.046, -.252)])
    prism([(.004, -.1160), (.058, -.1100), (.061, -.1190), (.007, -.1250)], .046, "rubber", bevel=.002)


# ------------------------------------------------------------------------------------------------ rifles, collar r .021, rail top .133
def seat(y, r=.027):
    """Barrel collar every rifle shares: a seat of 21 mm radius."""
    lathe([(r - .002, 0), (r, .002), (r, .012), (.021, .017), (.021, .024)], (0, y + .004, BORE), (0, -1, 0), "gunmetal", seg=48)


def gaff():
    """0.90 m carbine: thin, plain, wire stock. The magazine sits in front of the grip."""
    part("body")
    up = [(.2350, .010), (.2350, .0880), (.2050, .1080), (.1600, .1243), (-.0560, .1243), (-.0880, .1000), (-.2250, .0930), (-.2400, .0800), (-.2400, .0240), (-.0900, .010)]
    cs = [gap(-.0900)] + groove(.056, -.030, .096, .012, .028) + portcut(-.026, .056, .0280) + [_slot(-.116 - i * .036, .058, -.134 - i * .036, .057, .013, m="shell") for i in range(3)]
    side("shell", up, .056, cs, ch=.010, deep=.011, bevel=.004)
    prism([(.228, .018), (.228, .086), (.20, .100), (.155, .115), (-.052, .115), (-.082, .092), (-.220, .085), (-.232, .076), (-.232, .030), (-.09, .018)], .039, "graphite", bevel=.001)
    lo = [(.2350, .009), (-.0900, .009), (-.2400, .0230), (-.2340, .0020), (-.1300, -.0140), (-.1160, -.0440), (-.0040, -.0440)] + MID + [(.205, -.034), (.2350, -.014)]
    side("graphite", lo, .050, [guard()], ch=.007, deep=.009, bevel=.0035)
    side("graphite", [(-.0060, .004), (-.1140, .004), (-.1180, -.0500), (-.0020, -.0500)], .078, ch=.006, deep=.010, bevel=.003)     # well, 68 mm inside
    hand()
    selector(.170, -.014, .0255, 1.1)
    port(-.026, .056, .0280)
    handle(-.014, .096, .028)
    railtop(.146, -.042)
    pins([(.222, .024), (.222, .080), (-.074, .024), (-.074, .090), (-.106, .080), (-.226, .034)], .0278, .0042)
    pins([(-.018, -.030), (-.102, -.030)], .0388, .0042)
    name("GAFF 6.5", .130, .052, .0282, .0110)
    part("sight", (0, .050, .133), "body")
    irons(.128, -.026, .133)
    part("barrel", (0, -.262, BORE), "body")
    seat(-.240, .024)
    rod((0, -.22, BORE), (0, -.345, BORE), .0112, "gunmetal", seg=36)
    tube(-.326, -.376, .0165, "graphite", bore=.0075, cuts=[bit((.06, .0065, .012), (0, -.342 - i * .013, BORE), "graphite") for i in range(2)])
    part("magazine", (0, -.060, -.045), "body")
    boxmag([(-.0160, -.040), (-.1040, -.040), (-.1080, -.1200), (-.0200, -.1200)], .064, ((-.0585, -.0690), (-.0603, -.1010)), 4, .0048, foot=[(-.0160, -.1185), (-.1120, -.1185), (-.1120, -.1300), (-.0160, -.1300)])
    part("stock", (0, .235, .040), "body")
    side("graphite", [(.2300, -.012), (.2300, .0840), (.2560, .0800), (.2620, .0700), (.2620, .0020), (.2560, -.006)], .048, ch=.005, deep=.008, bevel=.003)
    for s in (-1, 1):
        x = s * .0165
        P = [V(x, .250, .068), V(x, .300, .070), V(x, .440, .076), V(x, .495, .078), V(x, .507, .066), V(x, .509, .0), V(x, .507, -.066), V(x, .495, -.074), V(x, .440, -.054), V(x, .300, -.004), V(x, .250, .010)]
        cable(P, .0056, "gunmetal", res=8)
    for y, z in ((.300, .033),):
        rod((0, y, .070), (0, y, -.004), .0045, "gunmetal", seg=16)
    pod((0, .470, .079), (0, .330, .073), [(0, .024, .013, .6), (.5, .025, .014, .6), (1, .022, .012, .6)], "rubber", bevel=.003)
    pad(.5245, -.086, .092, .048, .022)
    ring(.268, -.012)


def longshore():
    """1.30 m long rifle: thin barrel, big scope, solid stock."""
    part("body")
    up = [(.2500, .010), (.2500, .0960), (.2200, .1120), (.1750, .1243), (-.0600, .1243), (-.1050, .1000), (-.3420, .0880), (-.3560, .0760), (-.3560, .0240), (-.1050, .010)]
    cs = [gap(-.1080)] + groove(.180, .096, .096, .013, .034, (-1,)) + portcut(-.030, .056, .0340, .074, .0210) + [_slot(-.140, .062, -.312, .058, .0150, m="shell")]
    side("shell", up, .068, cs, ch=.011, deep=.012, bevel=.004)
    prism([(.243, .018), (.243, .092), (.215, .104), (.17, .116), (-.056, .116), (-.10, .092), (-.336, .080), (-.348, .070), (-.348, .030), (-.10, .018)], .046, "graphite", bevel=.001)
    lo = [(.2500, .009), (-.1050, .009), (-.3560, .0230), (-.3500, .0000), (-.1500, -.0180), (-.1300, -.0460), (-.0040, -.0460)] + MID + [(.205, -.036), (.2500, -.022)]
    side("graphite", lo, .058, [guard()] + [_slot(-.196 - i * .044, .004, -.214 - i * .044, .0055, .0095) for i in range(3)], ch=.008, deep=.010, bevel=.0035)
    side("graphite", [(-.0060, .004), (-.1260, .004), (-.1300, -.0520), (-.0020, -.0520)], .080, ch=.006, deep=.010, bevel=.003)
    hand()
    selector(.176, -.014, .0300, 1.1)
    port(-.030, .056, .0340, .074, .0210)
    # straight-pull bolt with a round knob
    part("bolt", (0, .100, .096), "body")
    for s in (-1,):
        box((.010, .036, .0056), (s * .0310, .106, .096), "steel", bevel=.0006)
        box((.0085, .026, .0120), (s * .0385, .105, .096), "anodized", bevel=.002)
        rod((s * .040, .105, .096), (s * .070, .113, .088), .0048, "steel", seg=18)
        ball((s * .074, .114, .087), .0095, "anodized")
    part("body")
    railtop(.146, -.042)
    pins([(.234, .026), (.234, .084), (-.092, .026), (-.092, .088), (-.124, .082), (-.342, .036), (.070, .026)], .0338, .0046)
    pins([(-.018, -.032), (-.114, -.032)], .0398, .0046)
    name("LONGSHORE 8.6", .176, .036, .0342, .0130)
    # folded two-leg rest under the fore end
    box((.050, .034, .018), (0, -.330, -.006), "graphite", bevel=.003)
    for s in (-1, 1):
        rod((s * .021, -.336, -.010), (s * .021, -.480, -.004), .0070, "gunmetal", seg=20)
        rod((s * .021, -.470, -.0045), (s * .021, -.560, -.001), .0052, "steel", seg=18)
        ball((s * .021, -.564, -.001), .0092, "rubber")
    part("barrel", (0, -.378, BORE), "body")
    seat(-.356)
    rod((0, -.33, BORE), (0, -.720, BORE), .0125, "gunmetal", r2=.0105, seg=40)
    tube(-.366, -.440, .0180, "graphite")
    tube(-.694, -.776, .0190, "graphite", bore=.0085, cuts=[bit((.07, .010, .017), (0, -.716 - i * .019, BORE), "graphite", rot=(18, 0, 0)) for i in range(3)])
    liner(-.70, -.765, .0110, 0.0085, BORE)
    part("magazine", (0, -.065, -.045), "body")
    boxmag([(-.0140, -.042), (-.1180, -.042), (-.1230, -.1280), (-.0200, -.1280)], .066, ((-.0675, -.0745), (-.0697, -.1050)), 3, .0064, foot=[(-.0140, -.1265), (-.1270, -.1265), (-.1270, -.1390), (-.0140, -.1390)])
    part("stock", (0, .250, .040), "body")
    st = [(.2530, .004), (.2530, .0930), (.2900, .0860), (.5000, .0860), (.5000, -.0920), (.4600, -.0960), (.3700, -.0500), (.2900, -.0300)]
    side("shell", st, .060, [_slot(.304, .014, .392, -.004, .036, m="shell"), gap(.448)], ch=.010, deep=.012, bevel=.005)
    prism([(.262, .012), (.262, .084), (.49, .078), (.49, -.080), (.46, -.082), (.438, -.060), (.438, .046), (.29, .052)], .042, "graphite", bevel=.001)
    pod((0, .470, .104), (0, .310, .104), [(0, .022, .012, .6), (.5, .024, .014, .6), (1, .020, .011, .6)], "rubber", bevel=.003)
    for y in (.345, .435):
        rod((0, y, .078), (0, y, .100), .0055, "steel", seg=18)
    pins([(.270, .070), (.270, .016), (.478, .066), (.478, -.070), (.430, -.060)], .0298, .0046)
    pad(.5245, -.096, .086, .056)
    ring(.420, -.092)
    part("sight", (0, .050, .133), "body")
    z = .1880
    lathe([(.0230, 0), (.0280, .003), (.0280, .034), (.0250, .040), (.0250, .060), (.0195, .072), (.0195, .215), (.0250, .235), (.0370, .268), (.0370, .345), (.0385, .347), (.0385, .356), (.0350, .356), (.0340, .335), (0, .335)],
          (0, .2060, z), (0, -1, 0), "graphite", seg=64, angle=28)
    lathe([(.0335, 0), (.022, .006), (.010, .009), (0, .0095)], (0, -.1310, z), (0, -1, 0), "lensblue", seg=48, angle=80)
    disc((0, .2065, z), (0, 1, 0), .0205, .002, "glass", seg=40)
    torus((0, .2060, z), (0, 1, 0), .0235, .0040, "rubber", seg=40)
    def drum(q, u, r, h):
        q, u = Vector(q), Vector(u)
        f = frame(q, q + u)
        lathe([(r * 1.10, -.002), (r * 1.10, .0022), (r * .98, .0030)], q, u, "graphite", seg=48)
        d = kit.lathe([(r * .96, .0028), (r, .0036), (r, h - .0012), (r - .0012, h), (0, h)], q, u, "anodized", seg=60)
        cut(d, *[kit.rod(f @ V(math.cos(a) * r * 1.03, math.sin(a) * r * 1.03, h * .42), f @ V(math.cos(a) * r * 1.03, math.sin(a) * r * 1.03, h * 1.2), .0011, "anodized", seg=8) for a in [math.pi * i / 13 for i in range(26)]], bevel=0)
        for i in range(12):
            a = math.pi * i / 6
            p = f @ V(math.cos(a) * r * 1.02, math.sin(a) * r * 1.02, .0004)
            box((.0009, .0009, .0009) if i % 3 else (.0014, .0014, .0014), p, "shell", bevel=0)
        disc(q + u * h, u, r * .34, .0012, "steel", seg=6, bevel=.0003)

    kr = kit.lathe([(.0262, 0), (.0274, .0012), (.0274, .0128), (.0262, .0140)], (0, .1620, z), (0, -1, 0), "anodized", seg=72)
    cut(kr, *[kit.rod((math.cos(a) * .0282, .17, z + math.sin(a) * .0282), (math.cos(a) * .0282, .13, z + math.sin(a) * .0282), .0013, "anodized", seg=8) for a in [math.pi * i / 18 for i in range(36)]], bevel=0)
    beam((-.024, .1550, z + .012), (-.0335, .1550, z + .0175), (.0070, .0075), (.0050, .0060), "anodized", up=(0, 1, 0), bevel=.0010)
    for y in (-.0720, -.1290):
        lathe([(.0368, 0), (.0374, .0008), (.0374, .0032), (.0368, .0040)], (0, y, z), (0, -1, 0), "anodized", seg=64)
    for y in (.108, .014):
        lathe([(.0196, -.0095), (.0238, -.0095), (.0246, -.0080), (.0246, .0080), (.0238, .0095), (.0196, .0095), (.0196, -.0095)], (0, y, z), (0, 1, 0), "anodized", seg=48)
        side("anodized", [(y + .0100, .1310), (y + .0100, .1400), (y + .0070, .1660), (y - .0070, .1660), (y - .0100, .1400), (y - .0100, .1310)], .0300, [capsule((0, y, .1500), (0, y, .1560), (1, 0, 0), .0060, .05, .05)], ch=.0022, deep=.0050, bevel=.0010)
        for s in (-1, 1):
            box((.0080, .0165, .0110), (s * .0252, y, z), "anodized", bevel=.0011)          # split of the ring, two bolts through it
            box((.0084, .0170, .0008), (s * .0252, y, z), "polymer", bevel=0)
            for d in (-.0045, .0045):
                screw((s * .0258, y + d, z + .0052), (0, 0, 1), .0021, "steel")
            disc((s * .0155, y, .1360), (s, 0, 0), .0052, .0040, "steel", seg=6, bevel=.0005)
    drum((0, .0600, z + .0190), (0, 0, 1), .0135, .0175)
    for s in (-1, 1):
        drum((s * .0190, .0600, z), (s, 0, 0), .0120, .0135)
        led((s * .0252, .1850, z), (s, 0, 0), "led_green", .0015)


def keelson():
    """1.15 m heavy rifle: the Halyard's layout with more metal and a ribbed barrel."""
    part("body")
    up = [(.5000, .012), (.5000, .0800), (.4600, .1020), (.2100, .1100), (.1700, .1243), (-.0760, .1243), (-.1260, .1080), (-.3700, .1000), (-.3900, .0840), (-.3900, .0300), (-.1500, .0120)]
    cs = [gap(.2950), gap(-.1240)] + [_slot(-.170, z, -.350, z - .002, .0135, m="shell") for z in (.078, .050)] + groove(.070, -.034, .106, .010, .043) + portcut(.2520, .058, .0430, .070, .0210)
    side("shell", up, .086, cs, ch=.013, deep=.015, bevel=.005)
    prism([(.49, .020), (.49, .076), (.455, .094), (.21, .102), (.165, .116), (-.072, .116), (-.122, .100), (-.366, .092), (-.380, .080), (-.380, .036), (-.15, .020)], .060, "graphite", bevel=.001)
    # bolted side plates, the part that says heavy
    for s in (-1, 1):
        side("shell2", [(.1980, .0240), (.1980, .0800), (.1760, .0900), (-.0700, .0900), (-.1000, .0760), (-.1000, .0360), (-.0800, .0240)], .008, ch=.005, deep=.004, bevel=.0015, at=s * .0450)
    lo = [(.5000, .011), (-.1500, .011), (-.3900, .0290), (-.3840, -.0060), (-.2000, -.0240), (-.0100, -.0260)] + MID + [(.1950, -.0400), (.2060, -.0600), (.3240, -.0640), (.3380, -.0440), (.3900, -.0440), (.4600, -.0960), (.5000, -.1000)]
    cl = [guard(), gap(.2960, m="graphite"), _slot(.386, -.018, .456, -.044, .026)] + [_slot(-.205 - i * .046, .000, -.225 - i * .046, .0025, .0095) for i in range(3)]
    side("graphite", lo, .080, cl, ch=.010, deep=.013, bevel=.004)
    hand(w=.036)
    selector(.076, -.010, .0405, 1.25)
    port(.2520, .058, .0430, .070, .0210)
    handle(-.020, .106, .0405, 1.2)
    railtop(.146, -.042)
    pins([(.476, .070), (.476, .024), (.420, .090), (.318, .094), (.318, .026), (-.142, .092), (-.374, .046), (-.142, .026)], .0428, .0050)
    pins([(.182, .036), (.182, .076), (-.084, .040), (-.084, .072), (.085, .036)], .0488, .0050)
    pins([(.476, -.080), (.350, -.028), (-.170, -.004)], .0398, .0048)
    name("KEELSON 8.6", .010, .060, .0493, .0135)
    pod((0, .450, .113), (0, .250, .121), [(0, .024, .009, .6), (.5, .026, .012, .6), (1, .021, .008, .6)], "rubber", bevel=.003)
    pad(.5245, -.102, .084, .070)
    ring(.482, -.112)
    side("graphite", [(-.250, -.012), (-.300, -.006), (-.290, -.050), (-.268, -.054)], .044, ch=.005, deep=.008, bevel=.003)
    part("barrel", (0, -.414, BORE), "body")
    seat(-.390, .031)
    rod((0, -.36, BORE), (0, -.570, BORE), .0155, "gunmetal", seg=40)
    prof = [(.0165, 0)]
    for i in range(10):
        y = .003 + i * .0122
        prof += [(.0165, y), (.0285, y + .0008), (.0285, y + .0058), (.0165, y + .0066)]
    lathe(prof + [(.0165, .126)], (0, -.420, BORE), (0, -1, 0), "graphite", seg=56, angle=25)
    b = [(-.5560, .0260), (-.5560, .0780), (-.6200, .0780), (-.6260, .0740), (-.6260, .0300), (-.6200, .0260)]
    side("graphite", b, .054, [kit.rod((0, -.56, BORE), (0, -.66, BORE), .0088, "graphite", seg=32)] + [bit((.09, .011, .030), (0, -.576 - i * .021, BORE), "graphite") for i in range(2)], ch=.007, deep=.010, bevel=.002)
    liner(-.55, -.615, .0130, 0.0088, BORE)
    part("magazine", (0, .266, -.045), "body")
    boxmag([(.2200, -.052), (.3100, -.056), (.3220, -.2020), (.3130, -.2140), (.2400, -.2060), (.2320, -.1940)], .068, ((.2690, -.088), (.2745, -.150)), 5, .0062,
           ribs=[(.279, -.172 - i * .010, .052) for i in range(3)], foot=[(.2330, -.2010), (.3170, -.2110), (.3190, -.2230), (.2340, -.2130)])
    part("sight", (0, .050, .133), "body")
    boxsight(.0240, .0210, .1630)


def donkey():
    """1.20 m belt gun: belt box on the left, carry handle, two-leg rest."""
    part("body")
    up = [(.3000, .010), (.3000, .1040), (.2760, .1243), (-.1000, .1243), (-.1300, .1120), (-.3000, .1060), (-.3200, .0900), (-.3200, .0140), (-.1300, .0100)]
    cs = [gap(.1720), gap(-.1240)] + groove(.146, .026, .100, .013, .048) + portcut(-.062, .058, .0490, .066, .0200) + [capsule((-.049, .101 + i * .015, .043), (-.049, .110 + i * .015, .069), (-1, 0, 0), .0062, .01, .0100, "shell") for i in range(4)] + [_slot(-.158 - i * .046, .086, -.158 - i * .046, .046, .0150, m="shell") for i in range(4)]
    side("shell", up, .098, cs, ch=.013, deep=.016, bevel=.005)
    prism([(.292, .018), (.292, .098), (.27, .116), (-.096, .116), (-.126, .104), (-.296, .098), (-.312, .086), (-.312, .022), (-.13, .018)], .072, "graphite", bevel=.001)
    lo = [(.3000, .009), (-.1300, .009), (-.3200, .0130), (-.3140, -.0160), (-.1300, -.0300), (-.0060, -.0340)] + MID + [(.2100, -.0440), (.3000, -.0340)]
    side("graphite", lo, .088, [guard()], ch=.010, deep=.013, bevel=.004)
    hand(w=.037)
    selector(.190, -.016, .0445, 1.25)
    handle(.040, .100, .048, 1.45)
    railtop(.146, -.042)
    pins([(.284, .026), (.284, .092), (.188, .092), (.188, .026), (.154, .026), (-.108, .026), (-.142, .026), (-.304, .026)], .0488, .0052)
    pins([(.280, -.020), (-.140, -.014), (-.290, -.004)], .0438, .0050)
    name("DONKEY 6.5 B", .040, .054, .0492, .0140)
    # port on the right (the slots behind it let the hot gas out), feed tray on the left
    port(-.062, .058, .0490, .066, .0200)
    box((.020, .096, .012), (.0560, -.085, .0880), "graphite", bevel=.003)
    box((.016, .096, .008), (.0540, -.085, .0500), "graphite", bevel=.002)
    # carry handle, folded to the right so the sight line stays open
    for y, z in ((-.146, .1108), (-.276, .1064)):
        box((.036, .034, .0060), (-.022, y, z + .0010), "graphite", rot=(1.9, 0, 0), bevel=.0014)
        for d in (-.0115, .0115):
            screw((-.0085, y + d, z + .0040), (0, 0, 1), .0028, "anodized")
        beam((-.022, y, .106), (-.060, y, .1640), (.020, .014), (.016, .012), "graphite", up=(0, 1, 0), bevel=.003)
    pod((0 - .062, -.120, .1660), (0 - .062, -.302, .1660), [(0, .0125, .0125, .6), (.1, .0150, .0150, .6), (.9, .0150, .0150, .6), (1, .0125, .0125, .6)], "grip", bevel=.003)
    # front hand
    side("graphite", [(-.1880, -.016), (-.2540, -.012), (-.2480, -.040), (-.2320, -.1240), (-.1960, -.1280), (-.1900, -.116)], .046, ch=.007, deep=.011, bevel=.004)
    prism([(-.196, -.127), (-.232, -.123), (-.232, -.132), (-.196, -.136)], .040, "rubber", bevel=.002)
    part("stock", (0, .300, .040), "body")
    st = [(.3030, -.030), (.3030, .0960), (.3600, .0900), (.5000, .0900), (.5000, -.1000), (.4500, -.1040), (.3800, -.0400)]
    h = kit.prism([(.350, .040), (.452, .040), (.452, -.060), (.440, -.062), (.350, .000)], .3, "graphite", bevel=0)
    side("graphite", st, .064, [h], ch=.009, deep=.012, bevel=.005)
    side("shell", [(.3300, .0560), (.3300, .0960), (.3500, .1040), (.4940, .1040), (.4940, .0560)], .072, ch=.009, deep=.012, bevel=.004)
    pins([(.344, .068), (.480, .068)], .0358, .0050)
    pins([(.476, -.076), (.476, .024)], .0318, .0050)
    pad(.5245, -.106, .102, .068)
    ring(.420, -.082)
    part("magazine", (0, -.085, -.045), "body")
    c = V(.0560, -.0850, -.1060)
    bx = kit.box((.104, .150, .140), c, "shell2", bevel=0)
    cut(bx, *[bit((.008, .100, .004), (c.x + s * .052, -.085, -.140 - i * .010), "shell2") for i in range(3) for s in (-1, 1)],
        _slot(-.128, -.076, -.042, -.076, .022, m="shell2"), bevel=.007)
    box((.080, .108, .030), (c.x, -.085, -.076), "glass", bevel=0)
    ammo([(-.126 + i * .0137, -.076) for i in range(7)], .0056, .0470, c.x)
    box((.110, .156, .014), (c.x, -.085, -.1780), "rubber", bevel=.004)
    box((.096, .120, .012), (c.x - .004, -.085, -.0330), "graphite", bevel=.003)
    # belt from the box up into the tray
    P = [V(.080, 0, -.030), V(.092, 0, .000), V(.092, 0, .032), V(.080, 0, .058), V(.060, 0, .069), V(.040, 0, .070)]
    d = [0]
    for a, b in zip(P, P[1:]):
        d.append(d[-1] + (b - a).length)
    n = 9
    for i in range(n):
        t = d[-1] * i / (n - 1)
        j = max(k for k in range(len(d) - 1) if d[k] <= t + 1e-9)
        q = P[j].lerp(P[j + 1], (t - d[j]) / (d[j + 1] - d[j]))
        lathe([(.0058, 0), (.0058, .052), (.0036, .058), (.0036, .062)], (q.x, -.052, q.z), (0, -1, 0), "brass", seg=18)
        lathe([(.0036, 0), (.0034, .008), (.0012, .020)], (q.x, -.114, q.z), (0, -1, 0), "copper", seg=18)
        for y in (-.066, -.090):
            disc((q.x, y, q.z), (0, 1, 0), .0071, .010, "gunmetal", seg=20, bevel=.0008)
    part("barrel", (0, -.344, BORE), "body")
    seat(-.320, .034)
    rod((0, -.30, BORE), (0, -.640, BORE), .0145, "gunmetal", seg=40)
    vents = []
    for i in range(6):
        for t in range(6):
            a = t * math.pi / 3 + (math.pi / 6 if i % 2 else 0)
            q = V(math.cos(a) * .034, -.366 - i * .032, BORE + math.sin(a) * .034)
            vents.append(kit.rod(q - V(math.cos(a), 0, math.sin(a)) * .012, q + V(math.cos(a), 0, math.sin(a)) * .012, .0088, "graphite", seg=20))
    sh = kit.lathe([(.0280, 0), (.0340, 0), (.0340, .222), (.0280, .222), (.0280, 0)], (0, -.340, BORE), (0, -1, 0), "graphite", seg=56)
    cut(sh, *vents, bevel=.001)
    lathe([(.0200, 0), (.0360, .002), (.0360, .016), (.0200, .024)], (0, -.556, BORE), (0, -1, 0), "gunmetal", seg=48)
    c2 = kit.lathe([(.0170, 0), (.0185, .003), (.0185, .030), (.0265, .074), (.0265, .078)], (0, -.598, BORE), (0, -1, 0), "graphite", seg=48)
    cut(c2, kit.rod((0, -.62, BORE), (0, -.72, BORE), .0115, "graphite", seg=32), *[bit((.08, .034, .0065), (0, -.648, BORE), "graphite"), bit((.0065, .034, .08), (0, -.648, BORE), "graphite")], bevel=.0012)
    # rest, folded back under the shroud
    box((.052, .026, .020), (0, -.552, .010), "graphite", bevel=.003)
    for s in (-1, 1):
        rod((s * .026, -.550, .004), (s * .030, -.420, -.004), .0085, "gunmetal", seg=20)
        rod((s * .030, -.430, -.0035), (s * .032, -.345, -.009), .0064, "steel", seg=18)
        ball((s * .032, -.340, -.009), .0110, "rubber")
    part("sight", (0, .050, .133), "body")
    reflex(.045, .133, 1.35)


def halyard():
    """1.08 m assault rifle, the Halyard of style_c.rifle() in the game's metres, with its swapped pieces apart."""
    part("body")
    up = [(.5000, .010), (.5000, .0690), (.4620, .0920), (.2150, .1040), (.1700, .1243), (-.0820, .1243), (-.1340, .0960), (-.3900, .0870), (-.4080, .0710), (-.4080, .0240), (-.1400, .0110)]
    cs = [gap(.3040), gap(-.1360), _slot(-.190, .057, -.352, .053, .0165, m="shell")] + groove(.070, -.034, .098, .013, .032) + portcut(.2480, .054, .0320)
    side("shell", up, .064, cs, ch=.012, deep=.013, bevel=.0045)
    prism([(.49, .018), (.49, .066), (.455, .084), (.21, .096), (.165, .116), (-.078, .116), (-.13, .088), (-.386, .079), (-.398, .067), (-.398, .030), (-.14, .019)], .043, "graphite", bevel=.001)
    lo = [(.5000, .009), (-.1400, .010), (-.4080, .0230), (-.4020, -.0020), (-.2100, -.0180), (-.0100, -.0220)] + MID + [(.1950, -.0360), (.2060, -.0540), (.3240, -.0580), (.3380, -.0380), (.3900, -.0380), (.4600, -.0880), (.5000, -.0920)]
    cl = [guard(), gap(.3050, m="graphite"), _slot(.386, -.014, .456, -.038, .026)] + [_slot(-.215 - i * .046, .001, -.235 - i * .046, .0035, .0095) for i in range(3)]
    side("graphite", lo, .060, cl, ch=.008, deep=.010, bevel=.0038)
    hand()
    selector(.135, .000, .0305, 1.2)
    port(.2480, .054, .0320)
    handle(-.020, .098, .032, 1.15)
    railtop(.146, -.072)
    pins([(.480, .062), (.480, .022), (.424, .080), (.322, .084), (.290, .082), (.290, .026), (-.150, .080), (-.392, .040), (-.118, .030)], .0318, .0046)
    pins([(.480, -.070), (.350, -.024), (-.180, -.002)], .0298, .0044)
    name("HALYARD 6.5 CT", .020, .056, .0322, .0115)
    for s in (-1, 1):
        led((s * .0322, .428, .058), (s, 0, 0), "led_green", .0017)
        disc((s * .0298, .4840, -.030), (s, 0, 0), .0066, .0055, "steel", seg=24)
    pod((0, .455, .098), (0, .262, .108), [(0, .021, .008, .6), (.5, .023, .011, .6), (1, .019, .007, .6)], "rubber", bevel=.003)
    pad(.5245, -.094, .073, .054)
    ring(.482, -.104)
    side("graphite", [(-.300, -.010), (-.340, -.004), (-.330, -.042), (-.312, -.046)], .032, ch=.004, deep=.007, bevel=.003)
    part("barrel", (0, -.414, BORE), "body")
    seat(-.408)
    rod((0, -.39, BORE), (0, -.470, BORE), .0150, "gunmetal", seg=40)
    tube(-.448, -.554, .0222, "graphite", bore=.0085, seg=56, lip=.0022,
         cuts=[bit((.08, .0085, .0150), (0, -.482 - i * .021, BORE), "graphite") for i in range(3)] + [bit((.0085, .0085, .04), (0, -.482 - i * .021, BORE + .02), "graphite") for i in range(3)])
    liner(-.45, -.540, .0105, 0.0085, BORE)
    part("magazine", (0, .266, -.045), "body")
    boxmag([(.2200, -.046), (.3080, -.050), (.3180, -.1680), (.3090, -.1800), (.2380, -.1740), (.2300, -.1620)], .046, ((.2672, -.076), (.2717, -.122)), 5, .0046,
           ribs=[(.2775, -.142 - i * .010, .050) for i in range(3)], foot=[(.2310, -.1700), (.3130, -.1780), (.3150, -.1900), (.2320, -.1820)])
    part("sight", (0, .050, .133), "body")
    boxsight(.0205, .0165, .1610)


# ------------------------------------------------------------------------------------------------ shotguns, barrel slot y -.150
def windlass():
    """0.95 m automatic shotgun: big flat drum under the middle, short fat barrel."""
    part("body")
    up = [(.2620, .010), (.2620, .1000), (.2350, .1160), (.1800, .1243), (-.1200, .1243), (-.1600, .1100), (-.1740, .0960), (-.1740, .0080), (-.1200, .0060)]
    cs = [gap(.0820), gap(-.0800)] + groove(.058, -.046, .098, .014, .043) + portcut(-.030, .056, .0440, .078, .0260)
    side("shell", up, .088, cs, ch=.012, deep=.014, bevel=.005)
    prism([(.255, .018), (.255, .096), (.23, .108), (.175, .116), (-.116, .116), (-.154, .103), (-.166, .092), (-.166, .016)], .064, "graphite", bevel=.001)
    lo = [(.2620, .009), (-.1200, .005), (-.1740, .0070), (-.2300, .0040), (-.4100, -.0060), (-.4100, -.0340), (-.2700, -.0420), (-.2360, -.0200), (-.0200, -.0200)] + MID + [(.2050, -.0400), (.2620, -.0260)]
    side("graphite", lo, .070, [guard()] + [_slot(-.330 - i * .030, -.018, -.342 - i * .030, -.0175, .0100) for i in range(2)], ch=.008, deep=.011, bevel=.004)
    # stop for the front hand
    side("graphite", [(-.2620, -.034), (-.3240, -.030), (-.3180, -.058), (-.3020, -.1180), (-.2720, -.1220), (-.2640, -.110)], .044, ch=.006, deep=.010, bevel=.004)
    prism([(-.272, -.121), (-.302, -.117), (-.302, -.126), (-.272, -.130)], .038, "rubber", bevel=.002)
    hand(w=.036)
    selector(.186, -.014, .0355, 1.2)
    port(-.030, .056, .0440, .078, .0260)
    handle(-.028, .098, .043, 1.45)
    railtop(.130, -.120)
    pins([(.246, .024), (.246, .092), (.098, .092), (.098, .024), (.066, .026), (-.066, .026), (-.096, .096), (-.158, .026)], .0438, .0050)
    pins([(-.250, -.012), (-.396, -.018)], .0348, .0046)
    name("WINDLASS 23", .172, .056, .0442, .0125)
    reflex(-.020, .133, 1.35)
    part("magazine", (0, -.125, 0), "body")
    c = V(0, -.1260, -.1080)
    r = .0960
    d = kit.lathe([(r - .010, -.041), (r, -.033), (r, .033), (r - .010, .041)], c, (1, 0, 0), "shell2", seg=72)
    cs, seen = [], []
    for i in range(12):                          # twelve shell heads around the rim, one window each
        a = math.pi / 6 * i + math.pi / 12
        q = c + V(0, math.cos(a), math.sin(a)) * .0730
        cs.append(kit.rod(q - V(.06, 0, 0), q + V(.06, 0, 0), .0100, "shell2", seg=28))
        seen.append(q)
    cs += [kit.lathe([(.034, 0), (.034, .02)], c + V(s * .037, 0, 0), (s, 0, 0), "shell2", seg=48) for s in (-1, 1)]
    cut(d, *cs, bevel=.002)
    for q in seen:
        rod(q - V(.0365, 0, 0), q + V(.0365, 0, 0), .0096, "polymer", seg=24)
        lathe([(.0088, 0), (.0088, .0010), (.0078, .0018), (.0042, .0018), (.0040, .0008), (0, .0008)], q - V(.0365, 0, 0), (-1, 0, 0), "brass", seg=28)
        disc(q - V(.0374, 0, 0), (-1, 0, 0), .0034, .0008, "copper", seg=18, bevel=0)
        lathe([(.0088, 0), (.0088, .0008), (.0076, .0020), (.0044, .0021), (.0034, .0010), (0, .0010)], q + V(.0365, 0, 0), (1, 0, 0), "hullcase", seg=28)      # closed mouths on the left
    for s in (-1, 1):
        lathe([(.0320, 0), (.0320, .007), (.0290, .010), (.012, .010), (.010, .006), (0, .006)], c + V(s * .0360, 0, 0), (s, 0, 0), "graphite", seg=48)
        ring_of(screw, c + V(s * .0455, 0, 0), (s, 0, 0), .0205, 3, r=.0036)
    torus(c, (1, 0, 0), r + .0005, .0050, "rubber", seg=72)
    side("graphite", [(-.0620, .004), (-.1900, .004), (-.1960, -.0080), (-.1780, -.0270), (-.0740, -.0270), (-.0560, -.0080)], .0980, ch=.006, deep=.009, bevel=.003)     # saddle over the rim: here the shells turn and rise
    part("barrel", (0, -.150, BORE), "body")
    lathe([(.0400, 0), (.0430, .003), (.0430, .016), (.0360, .022)], (0, -.1700, BORE), (0, -1, 0), "gunmetal", seg=56)
    rod((0, -.17, BORE), (0, -.470, BORE), .0200, "gunmetal", seg=40)
    sh = kit.lathe([(.0330, 0), (.0390, 0), (.0390, .250), (.0330, .250), (.0330, 0)], (0, -.1860, BORE), (0, -1, 0), "graphite", seg=56)
    vs = []
    for t in range(8):
        a = t * math.pi / 4
        for y0, y1 in ((-.215, -.290), (-.322, -.397)):
            q = V(math.cos(a) * .037, (y0 + y1) / 2, BORE + math.sin(a) * .037)
            vs.append(kit.beam(q + V(0, .0375, 0), q - V(0, .0375, 0), (.0115, .022), (.0115, .022), "graphite", up=(math.cos(a), 0, math.sin(a)), bevel=0))
    cut(sh, *vs, bevel=.0012)
    m = kit.lathe([(.0370, 0), (.0405, .004), (.0405, .056), (.0370, .062)], (0, -.4350, BORE), (0, -1, 0), "gunmetal", seg=56)
    cut(m, kit.rod((0, -.45, BORE), (0, -.55, BORE), .0170, "gunmetal", seg=40), *[bit((.0055, .040, .12), (x, -.492, BORE), "gunmetal") for x in (-.024, .024)], bevel=.0015)
    part("stock", (0, .262, .050), "body")
    lathe([(.0270, 0), (.0270, .012), (.0215, .016), (.0215, .130), (.0255, .134), (.0255, .165)], (0, .2620, .0640), (0, 1, 0), "graphite", seg=48, angle=28)
    for i in range(6):
        disc((0, .290 + i * .0165, .0640), (0, 1, 0), .0245, .0070, "gunmetal", seg=48)
    side("graphite", [(.4300, .0960), (.4300, -.0880), (.4040, -.0880), (.2700, -.0240), (.2620, .0080), (.2860, .0060), (.3960, -.0480), (.4020, .0300), (.4020, .0960)], .050, ch=.006, deep=.010, bevel=.004)
    side("shell", [(.4280, .0660), (.4280, .1040), (.2920, .1040), (.2820, .0960), (.2820, .0800), (.3860, .0780), (.3980, .0660)], .058, ch=.0055, deep=.011, bevel=.004)
    pins([(.418, -.066), (.418, .040)], .0248, .0046)
    pad(.4530, -.094, .098, .060)
    ring(.410, -.100)


def bollard():
    """1.00 m heavy shotgun: one thick smooth barrel, five shells, a solid stock."""
    part("body")
    up = [(.2620, .008), (.2620, .1060), (.2200, .1220), (-.0600, .1243), (-.1500, .1060), (-.1680, .0920), (-.1680, .0060), (-.0600, .0060)]
    cs = [gap(.0500)] + groove(.176, .076, .096, .013, .040) + portcut(-.044, .056, .0410, .080, .0265) + [kit.rod((0, -.0750, -.0560), (0, -.24, -.0560), .0672, "shell", seg=72)]
    side("shell", up, .082, cs, ch=.014, deep=.016, bevel=.006)
    prism([(.255, .016), (.255, .100), (.215, .114), (-.056, .116), (-.146, .099), (-.160, .088), (-.160, .014)], .056, "graphite", bevel=.001)
    lo = [(.2620, .007), (-.0600, .005), (-.0660, -.0120), (-.0140, -.0300)] + MID + [(.2050, -.0420), (.2620, -.0400)]
    side("graphite", lo, .066, [guard()], ch=.008, deep=.011, bevel=.004)
    hand(w=.036)
    selector(.190, -.014, .0335, 1.2)
    port(-.044, .056, .0410, .080, .0265)
    handle(.092, .096, .040, 1.45)
    pins([(.246, .024), (.246, .094), (.066, .024), (.034, .094), (-.070, .092), (-.150, .024), (-.150, .086)], .0408, .0050)
    name("BOLLARD 23 L", .160, .056, .0412, .0125)
    # yokes that carry the cassette, and the bar for the front hand under the barrel
    for s in (-1, 1):
        rod((s * .0430, -.0660, .0020), (s * .0430, -.2310, .0020), .0052, "gunmetal", seg=24)
    for y, t in ((-.0680, .012), (-.2280, .024)):
        prism([(-.030, t), (.030, t), (.0500, .009), (.0500, -.006), (.0440, -.020), (.020, -.074), (-.020, -.074), (-.0440, -.020), (-.0500, -.006), (-.0500, .009)], .012, "graphite", axis="y", at=y, bevel=.003)
    side("graphite", [(-.2200, .004), (-.4320, -.0020), (-.4400, -.0100), (-.4340, -.0300), (-.3000, -.0480), (-.2340, -.0500), (-.2200, -.0400)], .056,
         [_slot(-.292 - i * .046, -.018, -.310 - i * .046, -.0172, .0110) for i in range(3)], ch=.008, deep=.012, bevel=.004)
    # hooded ring sunk into the smooth top line; the ramp on the barrel brings the front post up to it
    side("graphite", [(.0740, .1160), (.0740, .1250), (.0640, .1290), (.0480, .1300), (.0420, .1430), (.0220, .1430), (.0140, .1290), (.0000, .1268), (.0000, .1160)], .0340,
         [kit.rod((0, .10, .1345), (0, -.05, .1345), .0082, "graphite", seg=36)], ch=.0035, deep=.006, bevel=.0014)
    torus((0, .0420, .1345), (0, 1, 0), .0074, .0017, "anodized", seg=36)
    pins([(.0610, .1235), (.0080, .1232)], .0168, .0026)
    for s in (-1, 1):
        lathe([(.0052, 0), (.0052, .004), (.0044, .005), (0, .005)], (s * .0165, .032, .1345), (s, 0, 0), "anodized", seg=24)
    part("magazine", (0, -.145, 0), "body")
    cassette((0, -.1480, -.0560), .0640, .138, 5)
    part("barrel", (0, -.150, BORE), "body")
    b = kit.lathe([(.0350, 0), (.0375, .004), (.0375, .026), (.0360, .030), (.0360, .300), (.0375, .312), (.0400, .316), (.0400, .378), (.0370, .384)], (0, -.1640, BORE), (0, -1, 0), "graphite", seg=72)
    cut(b, kit.rod((0, -.48, BORE), (0, -.60, BORE), .0160, "graphite", seg=40), kit.rod((0, -.534, BORE), (0, -.60, BORE), .0240, "graphite", r2=.0240, seg=40), bevel=.002)
    torus((0, -.4760, BORE), (0, 1, 0), .0378, .0016, "steel", seg=64)
    rib = kit.box((.0100, .3480, .0120), (0, -.3500, .0935), "graphite", bevel=0)
    cut(rib, *[capsule(V(0, -.2060 - i * .0290, .0925), V(0, -.2210 - i * .0290, .0925), (1, 0, 0), .0060, .05, .05) for i in range(11)], bevel=.0008)
    ramp = kit.prism([(-.4400, .0980), (-.4940, .1200), (-.5000, .1345), (-.5050, .1345), (-.5080, .1200), (-.5230, .0980)], .0080, "graphite", bevel=0)
    finish(ramp, .0012)
    disc((0, -.4990, .1330), (0, 1, .1), .0016, .0010, "shell", seg=14, bevel=0)
    part("stock", (0, .262, .040), "body")
    st = [(.2650, .010), (.2650, .1020), (.3000, .0960), (.4280, .0920), (.4280, -.0060), (.3400, .0000)]
    side("shell", st, .070, [gap(.392)], ch=.013, deep=.015, bevel=.006)
    side("graphite", [(.2650, .008), (.2650, -.0400), (.3000, -.0440), (.3900, -.0960), (.4280, -.0980), (.4280, -.0090), (.3400, -.0030)], .060, [_slot(.336, -.034, .392, -.052, .026)], ch=.008, deep=.012, bevel=.005)
    pins([(.280, .086), (.280, .024), (.412, .078), (.412, .008)], .0348, .0050)
    pins([(.280, -.026), (.412, -.082)], .0298, .0048)
    pad(.4530, -.102, .094, .064)
    ring(.396, -.106)


def scupper():
    """0.94 m shotgun, the Scupper of style_c.shotgun() in the game's metres, with its swapped pieces apart."""
    part("body")
    up = [(.2620, .010), (.2620, .1000), (.2300, .1160), (.1800, .1243), (-.1050, .1243), (-.1500, .1060), (-.1620, .0940), (-.1620, .0080), (-.0600, .0080)]
    cs = [gap(.0980), gap(-.0880)] + groove(.073, -.043, .098, .014, .038) + portcut(-.036, .055, .0380, .076, .0255) + [kit.rod((0, -.0745, -.0510), (0, -.24, -.0510), .0632, "shell", seg=72)]
    side("shell", up, .076, cs, ch=.012, deep=.014, bevel=.005)
    prism([(.255, .018), (.255, .096), (.226, .108), (.175, .116), (-.101, .116), (-.144, .099), (-.154, .090), (-.154, .016)], .054, "graphite", bevel=.001)
    lo = [(.2620, .009), (-.0600, .007), (-.0660, -.0120), (-.0140, -.0280)] + MID + [(.2050, -.0400), (.2620, -.0340)]
    side("graphite", lo, .062, [guard()], ch=.008, deep=.011, bevel=.004)
    hand()
    selector(.186, -.014, .0315, 1.2)
    port(-.036, .055, .0380, .076, .0255)
    handle(-.028, .098, .038, 1.3)
    railtop(.140, -.110)
    pins([(.246, .024), (.246, .090), (.114, .092), (.114, .024), (.082, .026), (-.072, .026), (-.104, .092), (-.150, .024)], .0378, .0048)
    name("SCUPPER 23 MM", .178, .054, .0382, .0115)
    reflex(-.020, .133, 1.35)
    for s in (-1, 1):
        led((s * .0382, .2350, .056), (s, 0, 0), "led_green", .0017)
    # yokes that carry the cassette, and the plate for the front hand under the barrel
    for s in (-1, 1):
        rod((s * .0410, -.0680, .0036), (s * .0410, -.2240, .0036), .0042, "gunmetal", seg=24)
    for y, t in ((-.0700, .012), (-.2220, .012)):
        prism([(-.028, t), (.028, t), (.0475, .008), (.0475, -.006), (.0420, -.018), (.018, -.066), (-.018, -.066), (-.0420, -.018), (-.0475, -.006), (-.0475, .008)], .010, "graphite", axis="y", at=y, bevel=.003)
    plate = [(-.2150, .006), (-.3660, .000), (-.3740, -.0080), (-.3680, -.0240), (-.2900, -.0400), (-.2260, -.0420), (-.2150, -.0340)]
    side("graphite", plate, .050, [_slot(-.2460, -.0135, -.2660, -.0130, .0100), kit.box((.2, .2, .2), (0, -.3920, 0), "graphite", bevel=0)], ch=.008, deep=.011, bevel=.0015)
    for s in (-1, 1):
        screw((s * .0250, -.2800, -.0180), (s, 0, 0), .0036, "anodized")
    box((.032, .012, .020), (0, -.2930, -.0190), "gunmetal", bevel=.001)          # the tongue between plate and tip
    box((.030, .050, .048), (0, .284, .050), "gunmetal", bevel=.003)              # what a stock slides on
    part("foretip", (0, -.2930, 0), "body")          # comes off with the short barrels, so no hand rest reaches past the muzzle
    side("graphite", plate, .050, [_slot(-.3160, -.0140, -.3420, -.0135, .0100), kit.box((.2, .2, .2), (0, -.1945, 0), "graphite", bevel=0)], ch=.008, deep=.011, bevel=.0015)
    part("magazine", (0, -.145, 0), "body")
    cassette((0, -.1460, -.0510), .0600, .134, 6)
    part("barrel", (0, -.150, BORE), "body")
    lathe([(.0330, 0), (.0350, .003), (.0350, .014), (.0310, .019)], (0, -.1580, BORE), (0, -1, 0), "gunmetal", seg=56)
    prism([(-.0230, .0115), (.0230, .0115), (.0270, .0180), (.0270, .0280), (-.0270, .0280), (-.0270, .0180)], .0120, "graphite", axis="y", at=-.2220, bevel=.0014)      # foot of this barrel on the front yoke
    rod((0, -.16, BORE), (0, -.450, BORE), .0190, "gunmetal", seg=40)
    sh = kit.lathe([(.0270, 0), (.0320, 0), (.0320, .238), (.0270, .238), (.0270, 0)], (0, -.1760, BORE), (0, -1, 0), "graphite", seg=56)
    vs = []
    for i in range(6):
        for t in range(6):
            a = t * math.pi / 3 + math.pi / 6 * 0
            q = V(math.cos(a) * .030, -.206 - i * .035, BORE + math.sin(a) * .030)
            vs.append(kit.beam(q + V(0, .0100, 0), q - V(0, .0100, 0), (.0130, .020), (.0130, .020), "graphite", up=(math.cos(a), 0, math.sin(a)), bevel=0))
    cut(sh, *vs, bevel=.0010)
    m = kit.lathe([(.0310, 0), (.0335, .004), (.0335, .070), (.0310, .076)], (0, -.4110, BORE), (0, -1, 0), "gunmetal", seg=56)
    cut(m, kit.rod((0, -.425, BORE), (0, -.55, BORE), .0160, "gunmetal", seg=40), *[bit((.0050, .044, .12), (x, -.484, BORE), "gunmetal") for x in (-.021, .021)], bevel=.0015)
    part("stock", (0, .441, 0), "body")
    st = [(.2650, .010), (.2650, .0960), (.3000, .0900), (.4280, .0860), (.4280, .0020), (.3400, .0060)]
    side("shell", st, .064, [gap(.392), kit.box((.031, .10, .049), (0, .270, .050), "shell", bevel=0)], ch=.012, deep=.014, bevel=.005)
    # an open frame below: one strut from the grip to the foot of the pad
    side("graphite", [(.2650, .008), (.2650, -.0340), (.2900, -.0360), (.3960, -.0920), (.4280, -.0940), (.4280, .0000), (.3400, .0040)], .048,
         [kit.prism([(.3080, -.0060), (.4080, -.0100), (.4080, -.0700), (.3960, -.0700), (.3060, -.0240)], .2, "graphite", bevel=0)], ch=.007, deep=.010, bevel=.004)
    pins([(.280, .080), (.280, .024), (.412, .072), (.412, .014)], .0318, .0048)
    pins([(.276, -.022), (.418, -.082)], .0238, .0044)
    pad(.4525, -.098, .088, .058)
    ring(.396, -.102)


# file name: builder, printed kind, tier, length in the weapon plan, wear size
GUNS = {
    "halyard": (halyard, "assault rifle", 2, 1.08, .30), "scupper": (scupper, "shotgun", 1, .94, .28),
    "bodkin": (bodkin, "pistol", 1, .27, .13), "gaff": (gaff, "carbine", 1, .90, .27),
    "sprat": (sprat, "machine pistol", 2, .45, .16), "fid": (fid, "heavy pistol", 2, .32, .14),
    "longshore": (longshore, "long rifle", 3, 1.30, .30), "windlass": (windlass, "automatic shotgun", 3, .95, .28), "donkey": (donkey, "belt gun", 3, 1.20, .30),
    "keelson": (keelson, "heavy rifle", 4, 1.15, .30), "bollard": (bollard, "heavy shotgun", 4, 1.00, .28), "kedge": (kedge, "quiet pistol", 4, .38, .14),
}
