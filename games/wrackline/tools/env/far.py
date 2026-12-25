"""What lies beyond the Long Flats, and the map's own edges: python far.py [textures] [far_south ...]

`flats.py` calls `dam`, `edges` and `bank` for the walls that belong to the map itself, and `place` for the rest. The rest are
four models with no collision, one for each side, which the game treats as props: assets/models/env/far_<side>.glb, and
far_<side>_far.glb for more than 150 m away. There nothing may be thinner than about a pixel: `thin(d)` says how much that is.
Their own pictures are far_*.jpg, made here too: tall ones, so that weather runs down a whole wall and doesn't begin anew with
every panel.

Local coordinates of the flats: +x east, +z to the Barrage, 0 in the middle of the map, y = 0 the tide's zero. High water is +7.
"""
import math, sys
from functools import lru_cache
import numpy as np
import kit
from kit import Mesh, unit
from place import GAME

kit.MATERIALS.update(far_wall=(16, 32), far_steel=(16, 16), far_side=(16, 10), far_grass=(24, 24), far_town=(16, 12), far_roof=(8, 8), far_flats=(1, 1), far_hills=(1, 1), far_sea=(48, 48))
kit.METAL.add("far_steel")
kit.PLAIN.update(wrack=dict(color=(.0070, .0062, .0032), rough=.72), wet=dict(color=(.030, .032, .029), rough=.42), bark=dict(color=(.050, .046, .041), rough=.9), twig=dict(color=(.075, .068, .060), rough=.92),
                 far_brick=dict(color=(.105, .092, .082), rough=.9),
                 far_hill=dict(color=(.105, .108, .104), rough=.95), far_hill2=dict(color=(.185, .192, .195), rough=.95), far_hill3=dict(color=(.27, .28, .29), rough=.95))
CREST = 23.9                                                         # m up the picture of the wall is its crest: from there the soot runs down
SEA = 7.0                                                            # high water
smooth = lambda x, a=0.0, b=1.0: (lambda t: t * t * (3 - 2 * t))(np.clip((np.asarray(x, float) - a) / (b - a), 0, 1))
thin = lambda metres: metres * 2 * math.tan(math.radians(30)) / 1080   # a pixel at that distance, 60 degrees high on 1080 lines


# --- Drawing ----------------------------------------------------------------------------------------------------------------
class Skin(Mesh):
    """The same mesh, but `wall`, `side` and `plate` are long pictures that go from the foot of a wall to its crest. `side` is
    stretched to the height it has: its base is (foot, crest). shift: where along the picture a panel begins."""
    def __init__(s, m): s.__dict__ = m.__dict__; m.__dict__.setdefault("shift", 0.0)
    def face(s, pts, n, mat="concrete", base=0.0, style="wall", near=False):
        if mat not in ("wall", "plate", "side"): return Mesh.face(s, pts, n, mat, base, style, near)
        if len(parts := kit.convex(pts)) > 1:
            for p in parts: s.face(p, n, mat, base, style, near)
            return
        p = [np.asarray(q, float) for q in pts]; real = np.cross(p[1] - p[0], p[2] - p[0])
        if np.linalg.norm(real) < 1e-9 and len(p) > 3: real = np.cross(p[2] - p[0], p[3] - p[0])
        if np.linalg.norm(real) < 1e-9: return
        if real @ np.asarray(n, float) < 0: p, real = p[::-1], -real
        n = unit(real); P = np.array(p)
        if abs(n[1]) > .45 and mat == "wall" and P[:, 1].max() - P[:, 1].min() < 2 and P[:, 1].mean() < 0: return Mesh.face(s, pts, n, "silt", 0, "clean", near)
        w, h = dict(wall=(16, 32), plate=(16, 16), side=(16, 10))[mat]; k = len(p); name = dict(wall="far_wall", plate="far_steel", side="far_side")[mat]
        if mat == "side": base, crest = base; h = crest - base
        if abs(n[1]) > .9 and mat != "plate": return Mesh.face(s, pts, n, "cast", 0, "clean", near)
        if abs(n[1]) > .72: uv = np.c_[P[:, 0] / w, np.full(k, np.clip((P[:, 1].mean() - base) / h, .01, .99)) + P[:, 2] / h * .2]
        else: t = unit((n[2], 0, -n[0])); uv = np.c_[P @ t / w + s.shift, np.clip((P[:, 1] - base) / h, .002, .998)]
        s.raw(P, np.repeat(n[None], k, 0), uv, [i for j in range(1, k - 1) for i in (0, j, j + 1)], name, near)


def skin(k, prof, a, b, pitch, base, gap=.035, mat="wall", skip=(), rng=None):
    """A long wall along x that looks to -z, from its section [(z, y), ...] from the foot up: panels with joints that are closed.
    base: where the picture begins, one height or one for each piece of the section."""
    n = max(1, round((b - a) / pitch)); us = np.linspace(a, b, n + 1); rng = rng or k.rng; P = lambda u, p: (u, p[1], p[0]); sh = rng.uniform(0, 1, n)
    for j, (p, q) in enumerate(zip(prof, prof[1:])):
        d = np.array([q[0] - p[0], q[1] - p[1]], float); L = np.hypot(*d)
        if L < 1e-6: continue
        d /= L; out = np.array([-d[1], d[0]]); nrm = np.array((0, out[1], out[0])); e = d * min(gap, L * .2); back = -out * gap; joints = L > 1.5
        for i in range(n):
            if i in skip: continue
            k.shift = sh[i]; u0, u1 = us[i], us[i + 1]; g = gap if joints else .0; lifts = joints and mat != "side"; c0, c1 = np.array(p) + (e if lifts else 0), np.array(q) - (e if lifts else 0); r0, r1 = np.array(p) + back, np.array(q) + back
            kw = dict(mat=mat, base=base[j] if isinstance(base, list) else base)
            k.face([P(u0 + g, c0), P(u1 - g, c0), P(u1 - g, c1), P(u0 + g, c1)], nrm, **kw)
            if joints:
                k.face([P(u0, r0), P(u0 + g, c0), P(u0 + g, c1), P(u0, r1)], nrm - (1, 0, 0), **kw); k.face([P(u1, r0), P(u1 - g, c0), P(u1 - g, c1), P(u1, r1)], nrm + (1, 0, 0), **kw)
            if lifts:
                k.face([P(u0, r0), P(u1, r0), P(u1 - g, c0), P(u0 + g, c0)], nrm - np.array((0, d[1], d[0])), **kw); k.face([P(u0, r1), P(u1, r1), P(u1 - g, c1), P(u0 + g, c1)], nrm + np.array((0, d[1], d[0])), **kw)
    k.shift = 0.0


def bx(k, x0, x1, y0, y1, z0, z1, mat="wall", base=0.0, c=0.0, near=False, skip="b", style="clean"): k.box((x0, y0, z0), (x1, y1, z1), c if min(x1 - x0, y1 - y0, z1 - z0) > .45 else 0, mat, base, style, skip + ("sb" if near else ""), near)


def bar(k, a, b, w, mat="steel", near=False, d=None):
    """A square bar between two points."""
    a, b = np.asarray(a, float), np.asarray(b, float); t = unit(b - a); u = np.cross(t, (0, 1, 0) if abs(t[1]) < .9 else (0, 0, 1)); u = unit(u) * w / 2; v = unit(np.cross(u, t)) * (d or w) / 2; q = [(-1, -.7), (1, -.7), (0, 1.1)] if near else [(-1, -1), (1, -1), (1, 1), (-1, 1)]; c = len(q)      # what is seen from near only has three sides
    A, B = [a + u * i + v * j for i, j in q], [b + u * i + v * j for i, j in q]
    for i in range(c): j = (i + 1) % c; k.face([A[i], A[j], B[j], B[i]], u * (q[i][0] + q[j][0]) + v * (q[i][1] + q[j][1]), mat, near=near)


def rail(k, pts, h=1.05, post=2.0, w=.05, near=True, mat="steel", rows=2):
    """A handrail along points on the walkway."""
    P = [np.asarray(p, float) for p in pts]
    for a, b in zip(P, P[1:]):
        for r in range(rows): y = h * (rows - r) / rows; bar(k, a + (0, y, 0), b + (0, y, 0), w, mat, near)
        n = max(1, round(np.linalg.norm(b - a) / post))
        for i in range(n + 1): p = a + (b - a) * i / n; bar(k, p, p + (0, h, 0), w, mat, near)


def ladder(k, x, z, y0, y1, w=.5, out=.16, cage=True):
    """Against a face at z that looks to -z."""
    for sg in (-1, 1): bar(k, (x + sg * w / 2, y0, z - out), (x + sg * w / 2, y1 + 1.0, z - out), .06, near=True)
    for y in np.arange(y0 + .3, y1, .3): k.face([(x - w / 2, y, z - out), (x + w / 2, y, z - out), (x + w / 2, y + .036, z - out), (x - w / 2, y + .036, z - out)], (0, .5, -1), "steel", near=True)
    if not cage: return
    ys = np.arange(max(y0 + 2.5, y0), y1 + .9, 2.1); a = np.linspace(0, math.pi, 5); ring = [(x + .42 * math.cos(t), z - out - .62 * math.sin(t)) for t in a]
    for y in ys:
        for p, q in zip(ring, ring[1:]): bar(k, (p[0], y, p[1]), (q[0], y, q[1]), .05, near=True)
    for p in ring[1:-1]: bar(k, (p[0], ys[0], p[1]), (p[0], ys[-1], p[1]), .04, near=True)


def streak(k, x, z, y0, y1, w, rng, near=False):
    """Water that leaks at y1 and runs down a face at z that looks to -z: a few dark wet strands, no two as long."""
    for _ in range(1 if near else 1 + int(w > .4) + int(w > 1.2)):
        h = rng.uniform(.03, .11) * (1 + w * .5) / 2; u = x + rng.normal(0, w * .22); l = (y1 - y0) * rng.uniform(.35, 1.05); p = [(u, y1, h * .5), (u + rng.normal(0, .02), y1 - l * .3, h), (u + rng.normal(0, .05), y1 - l * .75, h * .7), (u + rng.normal(0, .06), y1 - l, .004)]
        for (a, ya, ha), (b, yb, hb) in zip(p, p[1:]): k.face([(a - ha, ya, z - .012), (a + ha, ya, z - .012), (b + hb, yb, z - .012), (b - hb, yb, z - .012)], (0, 0, -1), "wet", near=near)


def lampbox(k, x, y, z):
    """A bulkhead lamp on a bracket, on a face at z that looks to -z."""
    bx(k, x - .22, x + .22, y, y + .16, z - .34, z, "steel", c=.03, skip=""); bx(k, x - .15, x + .15, y - .05, y + .01, z - .29, z - .06, "lamp", skip="")


def slot(k, x, y, z, w, h, frame=.12, out=.10, grille=0):
    """A dark opening with a steel frame, on a face at z that looks to -z."""
    k.face([(x - w / 2, y, z - .015), (x + w / 2, y, z - .015), (x + w / 2, y + h, z - .015), (x - w / 2, y + h, z - .015)], (0, 0, -1), "seal")
    for x0, x1, y0, y1 in ((x - w / 2 - frame, x - w / 2, y - frame, y + h + frame), (x + w / 2, x + w / 2 + frame, y - frame, y + h + frame), (x - w / 2, x + w / 2, y + h, y + h + frame), (x - w / 2, x + w / 2, y - frame, y)): bx(k, x0, x1, y0, y1, z - out, z, "plate", base=y - 4, skip="s")
    for i in range(grille): u = x - w / 2 + w * (i + 1) / (grille + 1); bx(k, u - .03, u + .03, y, y + h, z - .07, z, "steel", skip="stb", near=True)


# --- The Barrage --------------------------------------------------------------------------------------------------------------
def bay_gate(k, f, a, b, base, rng, lift=0.0):
    """A lift gate between two piers: plate, girders and posts, seated on a sill; over it the dark slot it goes up into."""
    w = b - a; z = f + 3.0; y0, y1 = -3.9 + lift, 8.7 + lift; G = dict(mat="plate", base=-6.0)
    skin(k, [(f, base), (f, -4.6), (f + .5, -4.0), (f + 3.3, -3.9)], a, b, 9, base, rng=rng)
    skin(k, [(z, y0), (z, (y0 + y1) / 2), (z, y1)], a + .5, b - .5, 3.33, -6.0, .02, "plate", rng=rng)
    for i, y in enumerate((y0 + .05, y0 + 2.3, y0 + 4.7, y0 + 7.3, y0 + 10.1, y1 - .35)):   # girders, closer together where the water presses more
        bx(k, a + .3, b - .3, y, y + .36, z - .85, z, **G, skip="s"); bx(k, a + .3, b - .3, y - .12, y + .48, z - .95, z - .85, **G, skip="")
    n = 8
    for i in range(n + 1):
        x = a + .5 + (w - 1) * i / n; e = i in (0, n); t = .28 if e else .09; bx(k, x - t, x + t, y0, y1, z - (.80 if e else .55), z, **G, skip="bts" if not e else "bs")
    for i in range(0, n, 1):                                          # a few lost plates of the walkway along the second girder, and what hangs on it
        x0, x1 = a + .5 + (w - 1) * i / n, a + .5 + (w - 1) * (i + 1) / n
        if rng.uniform() < .8: bx(k, x0, x1 - .04, y0 + 7.66, y0 + 7.72, z - 1.5, z - .85, "steel")
    rail(k, [(a + .6, y0 + 7.7, z - 1.45), (b - .6, y0 + 7.7, z - 1.45)], 1.0, 2.6, .06)
    # over the gate: the slot, black, and the rods it hangs on
    k.face([(a, y1 - .2, f + 6), (b, y1 - .2, f + 6), (b, 11.5, f + 6), (a, 11.5, f + 6)], (0, 0, -1), "seal"); k.face([(a, y1, z), (b, y1, z), (b, y1, f + 6), (a, y1, f + 6)], (0, 1, 0), "seal")
    for x in (a + w * .2, a + w * .8):
        bx(k, x - .5, x + .5, y1 - .1, y1 + .8, z - .3, z + .3, "plate", base=-4, c=.12)
        for s_ in (-.2, .2): bar(k, (x + s_, y1 + .6, z), (x + s_, 12, z), .12, "steel")
    for x in (a + .16, b - .16):                                      # leaks along the seals
        if rng.uniform() < .75: streak(k, x + (.45 if x < (a + b) / 2 else -.45), f - .0, base + .6, -4.65, rng.uniform(.7, 1.6), rng)
    if rng.uniform() < .6: u = rng.uniform(a + 4, b - 4); streak(k, u, z - .02, y0 + .5, y0 + 4.6, .5, rng); streak(k, u, f, base + .5, -4.65, rng.uniform(.8, 1.8), rng)
    head(k, f, a, b, base, rng)


def head(k, f, a, b, base, rng, under=10.3):
    """The crest beam between two piers: it leans out over the wall on brackets."""
    skin(k, [(f + 3.2, under), (f + 1.1, under), (f + 1.1, 10.9), (f - .9, 12.4), (f - .9, 14.5), (f - .55, 15.0)], a, b, 9, base, rng=rng)
    n = 4
    for i in range(n):
        x = a + (b - a) * (i + .5) / n; k.prism([(f - .75, 10.9), (f + 1.2, 9.2), (f + 1.2, 11.2), (f - .75, 12.6)], "x", x - .35, x + .35, mat="wall", base=base)
        if i % 2: lampbox(k, x + .9, 11.45, f + .55) if rng.uniform() < .3 else None
    for x in np.arange(a + 1.5, b - 1, 4.5): bx(k, x - .11, x + .11, 12.55, 12.77, f - 1.25, f - .9, "steel", skip="bs"); streak(k, x, f - .9, 11.9 + .55, 12.55, .24, rng, True)      # scuppers


def bay_wall(k, f, a, b, base, rng, stair=0):
    """A closed bay: cast in lifts, with ribs, a row of openings of the gallery inside, and a drain."""
    w = b - a; F_ = f + 1.6
    skin(k, [(f, base), (f, -4.6), (F_, -3.6)], a, b, 9, base, rng=rng); skin(k, [(F_, -3.6), (F_, 1.2), (F_, 6.0), (F_, 10.3)], a, b, w / 3, base, rng=rng); head(k, f, a, b, base, rng)
    for i in (1, 2):
        x = a + w * i / 3; k.prism([(f + .1, -4.4), (F_ + .1, -4.4), (F_ + .1, 10.3), (f + 1.05, 10.3), (f + .35, -3.0)], "x", x - .6, x + .6, mat="wall", base=base)
    for i in range(3):
        c = a + w * (i + .5) / 3
        for j in (-1, 1):
            if stair and i == 1: continue
            slot(k, c + j * 2.0, 6.5, F_, 1.5, 1.05, grille=4)
            if rng.uniform() < .5: streak(k, c + j * 2.0 + rng.uniform(-.5, .5), F_, rng.uniform(.5, 3), 6.35, .35, rng)
    x = a + w * (.5 if not stair else 1 / 6); y = -1.2                  # the drain, its flap and what comes out of it
    k.lathe((x, y, F_), "z", [(-1.0, 1.02), (-1.0, .86), (-.2, .86)], 18, "far_steel"); k.lathe((x, y, F_), "z", [(0, 1.02), (-1.0, 1.02)], 18, "far_steel"); k.lathe((x, y, F_ - .2), "z", [(0, .87), (0, 0)], 18, "seal"); k.lathe((x, y, F_), "z", [(0, 1.35), (-.14, 1.35), (-.14, 1.0)], 18, "far_steel")
    streak(k, x, f, base + .4, -4.6, 1.9, rng); streak(k, x, F_, -3.5, y - .9, 1.2, rng)
    for y in (2.4, 2.75): bar(k, (a, y, F_ - .16), (b, y, F_ - .16), .16, "cable"); [bx(k, q - .05, q + .05, 2.2, 2.95, F_ - .28, F_, "steel", near=True) for q in np.arange(a + 1, b, 4.0)] if y < 2.5 else None
    if stair: stairs(k, a + w * .5, F_ - .02, -3.55, 14.9, rng)


def stairs(k, x, z, y0, y1, rng, run=5.2):
    """A steel stair in flights up the wall: columns, landings, stringers, rails."""
    n = 6; h = (y1 - y0) / n; d = 1.0; zf = z - 2.35
    for sx in (-run / 2 - 1.1, run / 2 + 1.1):
        for zz in (zf + .1, z - .15): bar(k, (x + sx, y0 - .1, zz), (x + sx, y1 - .2, zz), .2, "far_steel")
    for i in range(n):
        s = 1 if i % 2 == 0 else -1; za = zf + (.1 if i % 2 else 1.2); a, b = np.array([x - s * run / 2, y0 + i * h, 0]), np.array([x + s * run / 2, y0 + (i + 1) * h, 0])
        for zz in (za, za + d): bar(k, a + (0, 0, zz), b + (0, 0, zz), .08, "far_steel", d=.34)
        for j in range(12): q = a + (b - a) * (j + .5) / 12; k.face([(q[0] - .16, q[1] + .07, za), (q[0] + .16, q[1] + .07, za), (q[0] + .16, q[1] + .07, za + d), (q[0] - .16, q[1] + .07, za + d)], (0, 1, 0), "steel", near=True)
        k.face([a + (0, -.05, za), b + (0, -.05, za), b + (0, -.05, za + d), a + (0, -.05, za + d)], (0, -1, 0), "seal"); k.face([a + (0, -.03, za), b + (0, -.03, za), b + (0, -.03, za + d), a + (0, -.03, za + d)], (0, 1, 0), "steel")
        for zz in (za, za + d): bar(k, a + (0, 1.0, zz), b + (0, 1.0, zz), .07, "steel"); [bar(k, a + (b - a) * t + (0, 0, zz), a + (b - a) * t + (0, 1.0, zz), .05, near=True) for t in (.05, .35, .65, .95)]
        e = x + s * (run / 2 + .6); y = y0 + (i + 1) * h; bx(k, e - .7, e + .7, y - .14, y, zf + .05, z, "far_steel", skip=""); o = e + s * .65; rail(k, [(o, y, z - .1), (o, y, zf + .1), (e - s * .6, y, zf + .1)], 1.0, 1.1, .055, False)


def mouth(k, f, a, b, hole, base, rng):
    """A turbine mouth: 17 x 15 x 9.4, sealed at the back by a shutter."""
    y0, y1, xa, xb, c = -8.25, 1.15, hole - 8.5, hole + 8.5, 2.2; Z = f + 1.1; kw = dict(mat="wall", base=base)
    foot = [(f, base), (f, -4.6), (Z, -3.5), (Z, y1)]; skin(k, foot, a, xa, 9, base, rng=rng); skin(k, foot, xb, b, 9, base, rng=rng); skin(k, [(Z, y1), (Z, 6.0), (Z, 10.3)], a, b, 9, base, rng=rng); head(k, f, a, b, base, rng)
    for sg in (-1, 1):
        x = hole + sg * 8.5; k.face([(x, y1, Z), (x - sg * c, y1, Z), (x, y1 - c, Z)], (0, 0, -1), **kw); k.face([(x - sg * c, y1, Z), (x, y1 - c, Z), (x, y1 - c, f + 15), (x - sg * c, y1, f + 15)], (-sg, -1, 0), **kw)
        for z0, z1 in ((Z, f + 5.5), (f + 5.5, f + 10), (f + 10, f + 15)): k.face([(x, y0, z0 + .03), (x, y0, z1 - .03), (x, y1 - c, z1 - .03), (x, y1 - c, z0 + .03)], (-sg, 0, 0), "concrete", base=y0); bx(k, x - .02 if sg < 0 else x - .16, x + .16 if sg < 0 else x + .02, y0, y1 - c, z1 - .5, z1 + .1, "plate", base=y0)
        k.face([(x, y0, f), (x, y0, Z), (x, -3.5, Z), (x, -4.6, f)], (-sg, 0, 0), "concrete", base=y0)
        k.prism([(x - sg * .0, y1 - c), (x - sg * c, y1), (x - sg * c, y1 + .5), (x + sg * .5, y1 - c + .2)] if sg < 0 else [(x, y1 - c), (x - c, y1), (x - c, y1 + .5), (x + .5, y1 - c + .2)], "z", Z - .35, Z + .1, mat="plate", base=-4); bx(k, min(x, x + sg * .5), max(x, x + sg * .5), -3.4, y1 - c + .2, Z - .35, Z, "plate", base=-4)
    bx(k, xa + c, xb - c, y1, y1 + .5, Z - .35, Z + .1, "plate", base=-4)
    k.face([(xa + c, y1, Z), (xb - c, y1, Z), (xb - c, y1, f + 15), (xa + c, y1, f + 15)], (0, -1, 0)); k.face([(xa, y0, f - 1.2), (xb, y0, f - 1.2), (xb, y0, f + 15), (xa, y0, f + 15)], (0, 1, 0), "deep"); k.face([(xa, y0, f - 1.2), (xb, y0, f - 1.2), (xb, y0 - 1.2, f - 1.2), (xa, y0 - 1.2, f - 1.2)], (0, 0, -1), base=y0 - .5)
    B = f + 14.9; q = np.array([hole, y0 + 4.5]); k.face([(xa, y0, B), (xb, y0, B), (xb, y1, B), (xa, y1, B)], (0, 0, -1), base=y0)
    k.lathe((hole, q[1], B - .1), "z", [(.1, 4.35), (-.9, 4.35), (-.9, 3.9), (-.35, 3.7), (-.35, 3.45), (.0, 3.4)], 28, "steel"); k.lathe((hole, q[1], B - .1), "z", [(-.02, 3.5), (-.02, 0)], 28, "seal")
    for i in range(9):                                                # the closed blades of the shutter
        t = i * math.tau / 9; u, v = np.array([math.cos(t), math.sin(t)]), np.array([-math.sin(t), math.cos(t)]); r = [u * .7 - v * .1, u * 3.42 - v * .95, u * 3.42 + v * 1.15, u * .9 + v * .32]; k.face([(hole + p[0], q[1] + p[1], B - .28 - .1 * (j in (1, 2))) for j, p in enumerate(r)], (0, 0, -1), "steel")
    k.lathe((hole, q[1], B - .1), "z", [(.0, .95), (-.7, .95), (-1.0, .6), (-1.0, 0)], 16, "steel")
    for j in range(6): slot(k, hole - 8 + 3.2 * j, 6.7, Z, 1.5, 1.05, grille=4)
    for y in (2.4, 2.75): bar(k, (a, y, Z - .16), (b, y, Z - .16), .16, "cable")
    for i in range(3): streak(k, rng.uniform(a + 1, b - 1), Z, 1.8, rng.uniform(4, 6.4), rng.uniform(.3, .8), rng)
    lampbox(k, hole, y1 + 1.0, Z)


def pier(k, f, x, base, rng, i):
    """9 x 12 x 27: three lifts with a dark joint between, a cut nose, and the sealed housing of the hoists on top."""
    w, y, z0, z1, c = 4.5, 18.6, f - 10, f + 6.4, 1.5; out = [(x - w, z1), (x - w, z0 + c), (x - w + c, z0), (x + w - c, z0), (x + w, z0 + c), (x + w, z1)]
    for p, q in zip(out, out[1:]):
        n = (q[1] - p[1], 0, -(q[0] - p[0]))
        for j, (ya, yb) in enumerate(((base, -1.0), (-1.0, 6.0), (6.0, 12.6))):
            k.shift = (i * .37 + j * .23 + p[1] * .11) % 1; e = .06; k.face([(p[0], ya + e, p[1]), (q[0], ya + e, q[1]), (q[0], yb - e, q[1]), (p[0], yb - e, p[1])], n, "wall", base)
    core = [(x + (p[0] - x) * .985, p[1] + .07) for p in out]
    for p, q in zip(core, core[1:]): k.face([(p[0], base, p[1]), (q[0], base, q[1]), (q[0], 13.4, q[1]), (p[0], 13.4, p[1])], (q[1] - p[1], 0, -(q[0] - p[0])), "seal")
    W2, D2 = w + .15, .6; y0, y1 = 13.0, y; kw = dict(mat="wall", base=base); k.shift = (i * .61) % 1
    k.prism([(z0 - D2, y0 + 1.0), (z0 - D2 + 1.0, y0), (z1 + 2, y0), (z1 + 2, y1), (z0 + 3.6, y1), (z0 - D2, y1 - 2.7)], "x", x - W2, x + W2, **kw)
    k.prism([(z0 + 4.4, y1), (z1 + 1, y1), (z1 + 1, y1 + .5), (z0 + 5.0, y1 + .5)], "x", x - w + .6, x + w - .6, **kw)
    # its face: a long dark slot with fins, and louvres in the flanks
    bx(k, x - w * .66, x + w * .66, y0 + 1.15, y0 + 2.35, z0 - D2 - .10, z0 - D2 + .2, "plate", base=4, c=.08, skip="s"); k.face([(x - w * .56, y0 + 1.4, z0 - D2 - .115), (x + w * .56, y0 + 1.4, z0 - D2 - .115), (x + w * .56, y0 + 2.1, z0 - D2 - .115), (x - w * .56, y0 + 2.1, z0 - D2 - .115)], (0, 0, -1), "seal")
    for j in range(9): u = x - w * .56 + w * 1.12 * (j + .5) / 9; bx(k, u - .035, u + .035, y0 + 1.4, y0 + 2.1, z0 - D2 - .2, z0 - D2 - .1, "steel", skip="s", near=True)
    for sg in (-1, 1):
        X = x + sg * W2
        for j in range(3): k.box((min(X, X + sg * .1), y0 + 1.5 + j * .75, z0 + 3.4), (max(X, X + sg * .1), y0 + 1.95 + j * .75, z0 + 7.2), 0, "seal", 4, skip="")
        for zz in (f - 2.6, f - .9): bx(k, x + sg * w - .02 if sg > 0 else x - w - .16, x + w + .16 if sg > 0 else x - w + .02, base, 12.5, zz - .16, zz + .16, "plate", base=-6)      # the rails of the stop logs
        bx(k, x + sg * 2.35 - .38, x + sg * 2.35 + .38, base, 8.0, z0 - .15, z0 + .1, "wall", base=base, c=.1)                       # rubbing strips
    if i % 3 != 1:
        lx = x + (.0 if i % 2 else .9); ladder(k, lx, z0, base + 3.2, 13.1); slot(k, lx, 13.0 - 2.9, z0, 1.0, 2.0, .1, .1) if False else None
    s = -1 if i % 2 else 1; cx = x + s * 1.35                         # its cable, from a box at head height up to the housing
    bar(k, (cx, base + 2.6, z0 - .07), (cx, y0 + .4, z0 - .07), .09, "cable"); bar(k, (cx + .14, base + 2.6, z0 - .07), (cx + .14, y0 + .4, z0 - .07), .06, "cable", True); bx(k, cx - .28, cx + .34, base + 1.75, base + 2.6, z0 - .15, z0, "plate", base=-9, c=.03, skip="s")
    for yy in np.arange(base + 3.4, y0, 1.6): bx(k, cx - .1, cx + .24, yy, yy + .07, z0 - .13, z0, "steel", near=True)
    for sg in (-1, 1): k.tube([(x + sg * 3.55 + .22 * math.cos(t), base + 3.4 + .30 * math.sin(t), z0 + .45 - .12) for t in np.linspace(0, math.tau, 7, endpoint=False)], .05, 3, "steel", True, closed=True)      # rings
    if i % 2 == 0: lampbox(k, x, y0 - .75, z0)
    for _ in range(int(rng.integers(1, 4))): streak(k, x + rng.uniform(-2, 2), z0, rng.uniform(1, 6), 12.5, rng.uniform(.2, .6), rng)
    k.shift = 0.0


def dam(m):
    """The Barrage: 25 piers with sealed housings, and between them lift gates, closed bays and the six turbine mouths."""
    import flats as F
    k = Skin(m); f, base = F.DAM["face"], F.DAM["low"]; P = F.piers(); holes = [x - 450 for x in F.DAM["mouths"]]; rng = np.random.default_rng(404); ends = [-450.0, *P, 450.0]; j = 0
    for p, q in zip(ends, ends[1:]):
        a, b = p if p == -450 else p + 4.5, 450.0 if q == 450 else q - 4.5
        if b - a < 1: continue
        hole = next((x for x in holes if abs(x - (a + b) / 2) < 2), None)
        if hole is not None: mouth(k, f, a, b, hole, base, rng); continue
        kind = "GGWGSGGWG"[j % 9]; j += 1
        if b - a < 20 or kind in "WS": bay_wall(k, f, a, b, base, rng, kind == "S" and b - a > 20)
        else: bay_gate(k, f, a, b, base, rng, 1.0 if j % 5 == 2 else 0.0)
    k.face([(-450, 15.0, f - .55), (450, 15.0, f - .55), (450, 15.0, f + 17), (-450, 15.0, f + 17)], (0, 1, 0)); k.face([(-450, -8, f + 17), (450, -8, f + 17), (450, 15.0, f + 17), (-450, 15.0, f + 17)], (0, 0, 1), "wall", base)
    for i, x in enumerate(P): pier(k, f, x, base, rng, i)
    hoist_house(k, f, base)


def hoist_house(k, f, base):
    """One long sealed block on three legs over the turbine mouths: from anywhere you can tell where the Outfall is."""
    c = 430 - 450; z0, z1 = f - 7.5, f + 13; kw = dict(mat="wall", base=base)
    for x in (c - 36, c, c + 36):
        k.box((x - 2.6, 18.4, z0 + 1.5), (x + 2.6, 30.4, z1 - 1), .7, **kw)
        for sg in (-1, 1): k.prism([(x + sg * 2.5, 30.2), (x + sg * 6.4, 30.2), (x + sg * 2.5, 26.3)], "z", z0 + 2.6, z1 - 2, **kw)
        slot(k, x, 20.2, z0 + 1.5, 1.3, 2.4); lampbox(k, x, 23.2, z0 + 1.5)
    r = 3.0; xs = [c - 46, c - 27, c - 9, c + 9, c + 27, c + 46]; sec = [(z0 + .8, 30.2), (z0, 31.0), (z0, 36.6), (z0 + r, 39.6), (z1 - r, 39.6), (z1, 36.6), (z1, 30.2)]
    for i, (a, b) in enumerate(zip(xs, xs[1:])): k.shift = i * .31; k.prism(sec, "x", a + .12, b - .12, **kw)
    k.prism([(p[0] + (.3 if p[0] < f else -.3), p[1] + (.3 if p[1] < 33 else -.3)) for p in sec], "x", xs[0] + .3, xs[-1] - .3, "seal", caps=False)
    for i in range(20): x = c - 40 + 4.1 * i; bx(k, x, x + 3.2, 33.0, 34.0, z0 - .12, z0 + .2, "plate", base=26, skip="s"); k.face([(x + .15, 33.15, z0 - .13), (x + 3.05, 33.15, z0 - .13), (x + 3.05, 33.85, z0 - .13), (x + .15, 33.85, z0 - .13)], (0, 0, -1), "seal")
    for x in (c - 31, c - 13, c + 5, c + 23): bx(k, x - 2, x + 2, 39.6, 40.7, f - 2, f + 4, "plate", base=30, c=.2); k.lathe((x + 1, 40.7, f + 1), "y", [(0, .7), (1.3, .7), (1.3, .9), (1.6, .9), (1.6, 0)], 12, "far_steel")
    bx(k, c - 46.2, c + 46.2, 31.6, 31.9, z0 - .55, z0, "plate", base=26, skip="s"); k.shift = 0.0


# --- The walls along the sides ----------------------------------------------------------------------------------------------------
# One letter for 18 m, from the bank to the Barrage: C caissons, P sheet piles, B broken down, R ribbed concrete by the bank
SIDES = {-1: "RRCCCCCCCBBCCCCCPPPPPPBCCCCCCCCBBBCCCPPPPPPPCCCCCCC", 1: "RRPPPPPPBBCCCCCCCBBBCCCCCCBCCPPPPPPPBBCCCCCBCCCCCCC"}
# What stands on or opens in some of the caissons: W a pump house on the crest with its pipes, O an old outlet, M a sensor mast on a bracket
EXTRA = {-1: {3: "O", 5: "W", 7: "M", 12: "O", 14: "W", 24: "M", 25: "O", 27: "W", 29: "O", 35: "O", 36: "M", 46: "W", 48: "O"}, 1: {11: "O", 12: "W", 14: "M", 15: "O", 21: "O", 22: "W", 24: "M", 25: "O", 28: "M", 39: "O", 40: "W", 42: "M", 45: "O", 47: "W", 48: "O"}}
def heel(g): return g - 7 * float(smooth(g, 2.5, 7.5))              # what is under the picture's foot: no weed where the sea hardly comes


def sections(side):
    """The training wall as (z0, z1, foot, top, broken) of the flats, and its letter."""
    import flats as F
    out = []; f = F.DAM["face"]
    for i, z in enumerate(np.arange(-450, f - 1, 18.0)):
        z1 = min(z + 18, f); g = [F.G(side * 440, q) for q in np.linspace(z, z1, 5)]; t = SIDES[side][i]; high = 7.6 - 1.5 * (side > 0) + (z + 450) / 900 * 3 - (1.0 if t == "P" else 0)
        out.append((z, z1, min(g) - .6, max(g) + (3.4 if t == "B" else high), t == "B", t))
    return out


def jag(k, line, y0, z, t, base, mat="wall", rng=None):
    """A wall across from z to z + t whose top is a broken line [(x, y), ...]."""
    for (xa, ya), (xb, yb) in zip(line, line[1:]):
        for zz, n in ((z, -1), (z + t, 1)): k.face([(xa, y0, zz), (xb, y0, zz), (xb, yb, zz), (xa, ya, zz)], (0, 0, n), mat, base)
        k.face([(xa, ya, z), (xb, yb, z), (xb, yb, z + t), (xa, ya, z + t)], (ya - yb, abs(xb - xa), 0), "concrete", style="clean")
    for (x, y), n in ((line[0], -1), (line[-1], 1)): k.face([(x, y0, z), (x, y0, z + t), (x, y, z + t), (x, y, z)], (n, 0, 0), mat, base)


def broken_line(rng, a, b, lo, hi, step=1.1):
    """A top that broke: shelves and falls between lo and hi."""
    x, y, out = a, rng.uniform(lo, hi), []
    while x < b - .3:
        out.append((x, y)); x2 = min(b, x + rng.uniform(.4, 1.7) * step); y2 = y + rng.uniform(-.25, .25) * (hi - lo) * .5
        out.append((x2, min(max(y2, lo), hi))) if x2 < b else None
        y = min(max(y2 + rng.choice((-1, 0, 1)) * rng.uniform(.1, .5) * (hi - lo), lo), hi); x = x2 + rng.uniform(.02, .22)
    out.append((b, y)); return out


def caisson(k, L, g, y0, top, rng, i, ends):
    """18 m of a box that was floated here and sunk: its joints stand open, and no two settled alike."""
    b = heel(g); a, e = .14, L - .14
    prof = [(.0, y0), (.0, g + 1.25), (.75, g + 1.9), (.75, top - 1.5), (.2, top - .9), (.2, top - .1), (.45, top)]
    B = (min(b, g - .1), top); skin(k, prof, a, e, (e - a) / 2, B, mat="side", rng=rng); k.face([(a, top, .45), (e, top, .45), (e, top, 10), (a, top, 10)], (0, 1, 0), style="clean")
    for x, n in ((a, -1), (e, 1)):
        for (z0, ya), (z1, yb) in zip(prof, prof[1:]): k.face([(x, ya, z0), (x, ya, 3), (x, yb, 3), (x, yb, z1)], (n, 0, 0), "side", B)
        k.face([(x, y0, 3), (x, y0, 10), (x, top, 10), (x, top, 3)], (n, 0, 0), "side", B)
    k.face([(-.3, y0, 1.6), (.3, y0, 1.6), (.3, top - .3, 1.6), (-.3, top - .3, 1.6)], (0, 0, -1), "seal")
    if g < 3: wrack(k, a, e, [(.36, g + 1.565), (-.015, g + 1.25), (-.03, g + .2)], rng)
    for x in (L * .25, L * .75):                                      # timbers for ships that no longer come
        if rng.uniform() < .8: t0 = g + 2.1 + (rng.uniform(1, 3) if rng.uniform() < .3 else 0); bx(k, x - .19, x + .19, t0, top - 1.7, .42, .8, "plate", base=t0 - 3, c=.04, skip="s")
    for j in (0, 1, 3) if i % 3 else (0, 2):                            # where the box was filled: round covers
        x = 2.4 + j * 4.4; a_ = [(math.cos(t), math.sin(t)) for t in np.arange(7) * math.tau / 7 + .39]; k.lathe((x, top - 2.5, .76), "z", [(-.10, .37), (-.05, .48)], 7, "far_steel"); k.face([(x + .37 * c, top - 2.5 + .37 * d, .74) for c, d in a_], (0, 0, -1), "seal")
        if rng.uniform() < .55: streak(k, x + rng.uniform(-.15, .15), .75, max(g + 2, top - rng.uniform(4, 7)), top - 2.85, rng.uniform(.2, .5), rng)
    if i % 2: ladder(k, L * .5, .75, g + 2.0, top, cage=False); k.face([(L * .5 - .45, g + 2, .738), (L * .5 + .45, g + 2, .738), (L * .5 + .45, top - 1.5, .738), (L * .5 - .45, top - 1.5, .738)], (0, 0, -1), "seal")
    for x in ((1.6,) if i % 2 else (L - 1.6,)): k.tube([(x + .15 * math.cos(t), g + 3.4 + .19 * math.sin(t), .66) for t in np.linspace(0, math.tau, 6, endpoint=False)], .03, 3, "steel", True, closed=True); bx(k, x - .12, x + .12, g + 3.5, g + 3.72, .62, .75, "far_steel", near=True)
    # the wave wall at the back of the crest, bollards and what else was left up there
    h = 1.15; w0, w1 = a, e
    if rng.uniform() < .4: (w0, w1) = (a, e - rng.uniform(4, 11)) if rng.uniform() < .5 else (a + rng.uniform(4, 11), e)
    jag(k, [(w0, top + h * (.4 if w0 > a else 1)), (w0 + .9, top + h), (w1 - 1.1, top + h), (w1, top + h * (.55 if w1 < e else 1))], top - .1, 7.2, .45, b - 9)
    for x in (4.5, 13.5):
        if rng.uniform() < .7: k.lathe((x, top, 1.6), "y", [(0, .4), (.6, .22), (.64, .38), (.86, .30), (.86, 0)], 5, "far_steel")
    if rng.uniform() < .35: x = rng.uniform(5, 13); bar(k, (x, top, 6.6), (x + rng.uniform(-.8, .8), top + rng.uniform(3, 6), 6.6 + rng.uniform(-.3, .3)), .22, "far_steel")      # what is left of a lamp post
    if rng.uniform() < .22: x = rng.uniform(3, 12); bx(k, x, x + 2.6, top, top + 2.0, 4, 6.2, "wall", base=b - 9, c=.15)


def addition(k, kind, L, g, top, rng):
    """What the works built into their wall later: so that no hundred metres of it are alike."""
    b = heel(g)
    if kind == "W":                                                   # a pump house: a closed shell that leans out over the edge, on brackets, with its pipes down the face
        x0, x1 = 2.2, L - 2.6; h = 5.2; z = -.55
        for u0, u1 in ((x0, x0 + 4.4), (x0 + 4.46, x0 + 8.9), (x0 + 8.96, x1)): k.prism([(z + .7, top + .1), (z, top + .9), (z, top + h - 1.2), (z + 1.2, top + h), (6.4, top + h), (6.4, top + .1)], "x", u0, u1, mat="wall", base=top - 14)
        k.prism([(z + .8, top + .15), (z + .1, top + 1), (z + .1, top + h - 1.25), (z + 1.25, top + h - .1), (6.3, top + h - .1), (6.3, top + .15)], "x", x0 + .1, x1 - .1, mat="seal")
        for x in (x0 + .8, x0 + 4.4, x0 + 8.9, x1 - .8): k.prism([(.72, top - 2.6), (.72, top + .12), (z + .75, top + .12), (z + .75, top - .25)], "x", x - .22, x + .22, mat="plate", base=top - 9)
        slot(k, x0 + 6.6, top + 1.7, z, 2.6, 1.0, grille=5); slot(k, x0 + 2.2, top + 1.9, z, 1.6, .5)
        k.box((x1 - 2.6, top + 3.35, z - .05), (x1 - .7, top + 3.43, z + .02), 0, "lamp", skip="s")      # still on its battery
        for x in (x0 + 2.0, x0 + 2.9): k.tube([(x, top + .5, .30), (x, top - 1.0, .32), (x, g + 2.4, .40), (x, g + 1.75, .5)], .27, 8, "far_steel"); [bx(k, x - .36, x + .36, y, y + .14, .1, .74, "plate", base=y - 4) for y in np.arange(g + 3.0, top - .9, 2.1)]
        for x, w, u in ((x0 + 1.2, 1.7, .9), (x0 + 8.0, 2.6, 1.2)): bx(k, x, x + w, top + h - .02, top + h + u, 2.2, 4.4, "plate", base=top, c=.15)
        rail(k, [(x0 + 3.4, top + h, .75), (x0 + 7.6, top + h, .75)], 1.0, 2.1, .06); bar(k, (x1 - .5, top + h, 5.6), (x1 - .5, top + h + 5.5, 5.6), .16, "far_steel"); bar(k, (x1 - 1.3, top + h + 4.7, 5.6), (x1 + .3, top + h + 4.7, 5.6), .10, "far_steel")
        for x in rng.uniform(x0 + .5, x1 - .5, 5): streak(k, x, .73, max(g + 2.1, top - 6), top - .3, .6, rng)
    if kind == "O":                                                   # an outlet as high as a man, black inside, its flap hanging by one hinge
        x, y, R = L * .5 + rng.uniform(-3, 3), 0, 1.55; y = min(g + 2.2 + R, top - 1.3 - R); a = np.arange(8) * math.tau / 8 + math.tau / 16; P = [(x + R * math.cos(t), y + R * math.sin(t)) for t in a]; Q = [(x + (R + .42) * math.cos(t), y + (R + .42) * math.sin(t)) for t in a]
        k.face([(u, v, .715) for u, v in P], (0, 0, -1), "seal")
        for i in range(8):
            j = (i + 1) % 8; n = (math.cos((a[i] + math.pi / 8)), math.sin(a[i] + math.pi / 8)); kw = dict(mat="plate", base=y - 5)
            k.face([(*P[i], .28), (*P[j], .28), (*Q[j], .28), (*Q[i], .28)], (0, 0, -1), **kw); k.face([(*P[i], .28), (*P[j], .28), (*P[j], .74), (*P[i], .74)], (-n[0], -n[1], 0), **kw); k.face([(*Q[i], .28), (*Q[j], .28), (*Q[j], .76), (*Q[i], .76)], (n[0], n[1], 0), **kw)
        for u in (-.8, 0, .8): bar(k, (x + u, y - 1.25 + abs(u) * .3, .5), (x + u, y + 1.25 - abs(u) * .3, .5), .09, "far_steel")
        for u in (-.7, -.1, .5, .9): streak(k, x + u, .735, g + 1.95, y - R * .9 - .4, .9, rng); streak(k, x + u, -.0, g + .1, g + 1.2, 1.0, rng)
        if rng.uniform() < .6: c = x + R + 1.5; k.lathe((c, y - .2, .62), "z", [(0, 0), (0, 1.5), (.10, 1.5), (.10, 0)], 8, "far_steel"); bx(k, c - .2, c + .2, y - 1.2, y + 1.6, .50, .64, "plate", base=y - 5)
    if kind == "M":                                                   # a mast that listened to the machines: a bracket, a pole, three flat aerials
        x = L * .5 + rng.uniform(-5, 5); bx(k, x - .9, x + .9, top, top + 1.1, 2.2, 4.0, "plate", base=top - 4, c=.2); H = rng.uniform(9, 13); q = rng.uniform(-.5, .5); at = lambda t: np.array([x + q * t, top + 1 + H * t, 3.1])
        for t0, t1, w in ((0, .45, .42), (.45, .8, .30), (.8, 1, .16)): bar(k, at(t0), at(t1), w, "far_steel")
        for t, w in ((.62, 1.0), (.78, .8), (.90, .6)): p = at(t); bx(k, p[0] - w, p[0] - .15, p[1] - .7, p[1] + .7, 2.7, 2.85, "plate", base=p[1] - 6, skip=""); bx(k, p[0] + .15, p[0] + w * .8, p[1] - .5, p[1] + .9, 2.7, 2.85, "plate", base=p[1] - 6, skip="")


def wrack(k, a, b, over, rng, density=.52, high=.95):
    """Bladderwrack that grows on a ledge and hangs over its edge. over: (z, y) on the ledge, at the edge, and down the face."""
    P, N, U, I = [], [], [], []; (z0, y0), (z1, y1), (z2, y2) = over; x = a + .1; run = y1 - y2
    while x < b - .1:
        if rng.uniform() < .16: x += rng.uniform(.3, 1.3)              # where the sea keeps it clean
        for _ in range(int(rng.integers(3, 6))):
            f = rng.uniform(.0, .8); q = x + rng.normal(0, .10); w = rng.uniform(.042, .092); l = min(run, high * rng.uniform(.25, 1.0)); dx = rng.normal(0, .06); out = rng.uniform(.01, .05); u = rng.uniform(0, 1); o = len(P)
            row = [(q, y0 + (y1 - y0) * f + .015, z0 + (z1 - z0) * f), (q + dx * .3, y1 + .02, z1 - out), (q + dx, y1 - l * .55, z1 + (z2 - z1) * l * .55 / run - out * .8), (q + dx * 1.6, y1 - l, z1 + (z2 - z1) * l / run - .006)]
            for i, c in enumerate(row): ww = w * (.7, 1, 1.15, .25)[i]; P += [(c[0] - ww, c[1], c[2]), (c[0] + ww, c[1], c[2])]; N += [(0, .75, -.66) if i < 2 else (0, .25, -.97)] * 2; U += [(u, .125 - i * .022), (u + w / 8, .125 - i * .022)]
            for i in range(3): j = o + 2 * i; I += [j, j + 2, j + 1, j + 1, j + 2, j + 3]
        x += rng.uniform(.2, .8) / density * 4
    if P:
        e = np.cross(np.subtract(P[I[1]], P[I[0]]), np.subtract(P[I[2]], P[I[0]])); I = I if e @ np.array([0, .6, -1.0]) > 0 else [q for t in range(0, len(I), 3) for q in (I[t], I[t + 2], I[t + 1])]
        k.raw(P, N, U, I, "far_wall", True)


def sheetpile(k, L, g, y0, top, rng, i, lean):
    """Steel piles rammed side by side, a waling with tie bolts, a concrete cap where it still holds."""
    b = heel(g) - 1.0; n = round(L / 1.5); p = L / n; cap = lean[0] < .32 and rng.uniform() < .85; G = dict(mat="plate", base=b); off = lambda x: .15 + (lean[0] + (lean[1] - lean[0]) * x / L)      # how far its head has gone over
    for j in range(n):
        x = j * p; t = top - (.4 if cap else rng.uniform(-.1, .25) + (rng.uniform(.4, 1.6) if rng.uniform() < .12 else 0)); q = [(0, 0), (.42 * p, 0), (.5 * p, .42), (.92 * p, .42), (p, 0)]; k.shift = rng.uniform(0, 1) if j % 4 == 0 else k.shift
        for (xa, za), (xb, zb) in zip(q, q[1:]):
            f = lambda X, Z, y: (x + X, y, Z + off(x + X) * (y - y0) / (top - y0) - .15 * (1 - (y - y0) / (top - y0)) + .0); ny = np.array([zb - za, 0, -(xb - xa)])
            ym = (y0 + t) / 2; k.face([f(xa, za, y0), f(xb, zb, y0), f(xb, zb, t), f(xa, za, t)], ny if ny[2] < 0 else -ny, **G)
    zf = lambda x, y: off(x) * (y - y0) / (top - y0) - .15 * (1 - (y - y0) / (top - y0)); yw = top - 2.0
    for dy in (0, .42): z = zf(L / 2, yw); bx(k, 0, L, yw + dy, yw + dy + .14, z - .30, z, **G, skip="s")
    bx(k, 0, L, yw + .14, yw + .42, zf(L / 2, yw) - .12, zf(L / 2, yw), **G, skip="s")
    for x in np.arange(1.5, L, 3.0): z = zf(x, yw) - .12; bx(k, x - .2, x + .2, yw + .1, yw + .46, z - .12, z, **G, skip="s", near=True); bx(k, x - .07, x + .07, yw + .2, yw + .36, z - .3, z - .1, "steel", skip="s", near=True); streak(k, x, zf(x, yw) - .0, max(g + 1.5, yw - rng.uniform(1.5, 4)), yw, .3, rng, True)
    if cap: z = zf(L / 2, top); skin(k, [(z + .1, top - .75), (z - .28, top - .72), (z - .28, top - .06), (z - .2, top)], 0, L, L / 2, b, rng=rng); k.face([(0, top, z - .2), (L, top, z - .2), (L, top, z + 1.4), (0, top, z + 1.4)], (0, 1, 0), style="clean"); k.face([(0, top, z + 1.4), (L, top, z + 1.4), (L, top - .7, z + 1.4), (0, top - .7, z + 1.4)], (0, 0, 1), style="clean")
    d = top - .65; nx = 3                                              # the fill behind has sunk
    xs, zs = np.linspace(0, L, nx + 1), (.4, 2.5, 5, 7.5, 10); Y = [[d - (0 if j in (0, 4) else .25) + .22 * math.sin(x * .7 + z * 1.3 + i * 0) for j, z in enumerate(zs)] for x in xs]
    for a in range(nx):
        for c in range(4): q = [(xs[a], Y[a][c], zs[c]), (xs[a + 1], Y[a + 1][c], zs[c]), (xs[a + 1], Y[a + 1][c + 1], zs[c + 1]), (xs[a], Y[a][c + 1], zs[c + 1])]; k.face(q[:3], (0, 1, 0), "silt"); k.face([q[0], q[2], q[3]], (0, 1, 0), "silt")
    for x in rng.uniform(1, L - 1, int(rng.integers(1, 4))): bar(k, (x, d - .3, 2.2), (x + rng.uniform(-.4, .4), top + rng.uniform(.6, 2.2), 2.2 + rng.uniform(-.5, .5)), .2, "far_steel")      # soldier piles
    k.shift = 0.0


def breach(k, L, g, y0, top, rng, first, last, high):
    """The sea came through: the front of the box is down to a stump, its cells are open and full of what fell."""
    import flats as F
    b = heel(g); hi = top + .25; front = broken_line(rng, .1, L - .1, g + 2.55, hi); jag(k, front, y0, .15, .6, b)
    for x, y in front[2:-1:4]: F.bars(k, x, y - .15, .45, 1, ("x", .8), (rng.uniform(-.3, .3), 1, rng.uniform(-.5, .2)), rng.uniform(.7, 1.6), .022)
    for j, x in enumerate((.2, L / 3, 2 * L / 3, L - .8)):            # the walls between the cells, higher toward the back
        n = 5; zs = np.linspace(.7, 9.2, n + 1); ys = [top - .2 + rng.uniform(-.5, .6) + 2.6 * (q / 9) ** 1.6 * rng.uniform(.3, 1.2) for q in zs]
        for (za, ya), (zb, yb) in zip(zip(zs, ys), zip(zs[1:], ys[1:])):
            for X, s in ((x, -1), (x + .5, 1)): k.face([(X, y0, za), (X, y0, zb), (X, yb, zb), (X, ya, za)], (s, 0, 0), "wall", b)
            k.face([(x, ya, za), (x, yb, zb), (x + .5, yb, zb), (x + .5, ya, za)], (0, 1, -.3), "concrete", style="clean")
    back = broken_line(rng, .1, L - .1, top - .3, top + 2.4, 1.6); jag(k, back, y0, 9.2, .6, b)
    for j in range(3):                                                # the cells: silt, and lumps in it
        x0, x1 = .2 + j * L / 3 + .3, (j + 1) * L / 3 - .1; c = (x0 + x1) / 2; k.face([(x0 - .3, top - 1.1, .7), (x1 + .4, top - 1.1, .7), (x1 + .4, top - .5, 9.3), (x0 - .3, top - .5, 9.3)], (0, 1, -.05), "silt")
        for _ in range(int(rng.integers(1, 4))):
            r = rng.uniform(.6, 1.45); k.push(rng.uniform(x0 + .5, x1 - .5), top - 1.0 + rng.uniform(-.1, .5), rng.uniform(1.4, 8), rng.uniform(0, 360)); F.lump(k, r, r * rng.uniform(.7, 1.1), int(rng.integers(1e9)), sides=6); k.pop()
    slabs = [(rng.uniform(3, L - 3), rng.uniform(3, 6)) for _ in range(2)]
    for x, z in slabs:                                                # and pieces of its front and its deck, tipped into them
        F.spin(k, x, top - .4, z, rng.uniform(-40, 40), rng.uniform(-48, -20), rng.uniform(-14, 14)); w, h = rng.uniform(1.6, 2.6), rng.uniform(1.2, 2.2); k.box((-w, -.3, -h), (w, .22, h), .05, style="clean", skip=""); F.bars(k, 0, 0, h, 4, ("x", 1.5), (0, .1, 1), 1.0, .022); k.pop()
    for end, x, s in ((first, .1, 1), (last, L - .1, -1)):            # what still leans on the piece that stands
        if end: n = 6; pts = [(x + s * q * 5.2, max(top + .1, high - (high - top) * (q ** .7) + rng.uniform(-.5, .3) * (0 < q < 1))) for q in np.linspace(0, 1, n)]; pts = pts if s > 0 else pts[::-1]; jag(k, pts, top - 1.5, .75, .55, b); [F.bars(k, p[0], p[1] - .1, 1.0, 2, ("x", .6), (s * .8, .7, 0), 1.2, .022) for p in pts[1:-1]]


def ribbed(k, L, g, y0, top, rng):
    b = heel(g); B = (b, top + .4); skin(k, [(0, y0), (0, g + 2.2), (1.0, g + 3.2), (1.0, top - 1.5), (.2, top - .7), (.2, top), (.6, top + .4)], 0, L, 9, B, mat="side", rng=rng); k.face([(0, top + .4, .6), (L, top + .4, .6), (L, top + .4, 10), (0, top + .4, 10)], (0, 1, 0), style="clean")
    for x in (0, 6, 12): k.prism([(0, y0), (1.1, y0), (1.1, top - 1.6), (.7, top - 1.6), (.0, g + 3)], "x", x + .1, x + 1.0, mat="side", base=B)
    for x in (0, L): k.face([(x, y0, 0), (x, y0, 10), (x, top + .4, 10), (x, top + .4, .6)], (-1 if x == 0 else 1, 0, 0), "side", B)


def edges(m):
    """The training walls along the west and the east side."""
    import flats as F
    for side in (-1, 1):
        S = sections(side); rng = np.random.default_rng(90 + side); k = Skin(m); lean = 0.0; n = len(S)
        for i, (z0, z1, y0, y1, low, t) in enumerate(S):
            L = z1 - z0; g = max(F.G(side * 440, q) for q in np.linspace(z0, z1, 5))
            # in the wall's own frame x runs along it and z away from the flats
            k.push(side * 440.45, 0, z0 if side < 0 else z1, side * 90); near = lambda j: S[j][5] if 0 <= j < n else "C"; before, after = (near(i - 1), near(i + 1)) if side < 0 else (near(i + 1), near(i - 1))
            if t == "C":
                k.pop(); a = math.radians(side * 90); u = L / 2; X, Z = side * 440.45 + u * math.cos(a), (z0 if side < 0 else z1) - u * math.sin(a); F.spin(k, X, rng.uniform(-.3, .12), Z, side * 90 + rng.uniform(-.35, .35), rng.uniform(-.2, 1.1), rng.uniform(-.55, .55)); k.stack.append((k.stack[-1][0], k.stack[-1][0] @ np.array([-u, 0, 0.]) + k.stack[-1][1]))
                caisson(k, L, g, y0 - .5, y1, rng, i, None); addition(k, EXTRA[side].get(i), L, g, y1, np.random.default_rng(700 + i * 2 + (side > 0))); k.pop()
            elif t == "P": new = float(np.clip(lean + rng.uniform(-.25, .28), 0, .7)) if after == "P" else .1; sheetpile(k, L, g, y0, y1, rng, i, (lean, new)); lean = new
            elif t == "B": hi = lambda q, d: next((S[j][3] for j in range(i, i + d * 9, d) if 0 <= j < n and not S[j][4]), y1); d = 1 if side < 0 else -1; breach(k, L, g, y0, y1, rng, before != "B", after != "B", max(hi(0, 1), hi(0, -1)) - .4)
            else: ribbed(k, L, g, y0, y1, rng)
            k.pop()


# --- The bank -----------------------------------------------------------------------------------------------------------------------
def bank(m):
    """The old sea wall behind the Causeway: an apron, a face that curves out into a lip against the waves, ribs, steps and drains."""
    import flats as F
    top = F.BANK; rng = np.random.default_rng(57); k = Skin(m)
    for i, x in enumerate(np.arange(-450, 450, 18.0)):
        gs = [F.G(q, -446) for q in np.linspace(x, x + 18, 5)]; g, y0 = max(gs), min(gs) - .6; b = heel(g); k.push(x + 18, 0, -446.45, 180); L = 18.0
        curve = [(1.35, top - 3.4), (1.25, top - 2.5), (.95, top - 1.75), (.45, top - 1.15), (-.15, top - .8), (-.15, top - .1), (.05, top)]
        skin(k, [(.0, y0), (.0, g + .9), (.45, g + 1.5), (.95, (g + 1.5 + top - 3.4) / 2), *curve], 0, L, 6, (b, top), mat="side", rng=rng); k.face([(0, top, .05), (L, top, .05), (L, top, 1.2), (0, top, 1.2)], (0, 1, 0)); k.face([(0, top, 1.2), (L, top, 1.2), (L, top - 1.0, 1.2), (0, top - 1.0, 1.2)], (0, 0, 1), "wall", b)
        k.prism([(.0, y0), (1.4, y0), (1.4, top - 1.7), (.5, top - 2.2), (.0, g + 4)], "x", -.55, .55, mat="side", base=(b, top))
        t = i % 5
        if t == 1:                                                    # a drain with its flap, and what it left on the wall
            x_ = 9; k.lathe((x_, g + 2.9, 1.0), "z", [(0, 1.0), (-.75, 1.0), (-.75, .82), (-.1, .82)], 14, "far_steel"); k.lathe((x_, g + 2.9, .8), "z", [(0, .84), (0, 0)], 14, "seal"); streak(k, x_, .42, g + .95, g + 2.1, 1.1, rng); streak(k, x_, .0, y0, g + .9, 1.5, rng)
        if t == 3:                                                    # steps, cut into the wall and closed off
            x_ = 8; k.face([(x_ - 1.6, g + 1.0, .3), (x_ + 1.6, g + 1.0, .3), (x_ + 1.6, top - 2.0, .5), (x_ - 1.6, top - 2.0, .5)], (0, 0, -1), "seal"); [bx(k, x_ - 1.9 if s < 0 else x_ + 1.6, x_ - 1.6 if s < 0 else x_ + 1.9, y0, top - 1.8, .0, 1.4, "wall", b) for s in (-1, 1)]; [bx(k, x_ - 1.6 + .32 * j - .03, x_ - 1.6 + .32 * j + .03, g + 1, top - 2, .22, .28, "steel", near=True) for j in range(11)]; [bx(k, x_ - 1.6, x_ + 1.6, y, y + .1, .2, .3, "steel") for y in (g + 1.6, (g + top) / 2, top - 2.5)]
        if t == 4: ladder(k, 9, .9, g + 1.6, top, cage=False)
        for q in rng.uniform(1, 17, 3): streak(k, q, .9, g + rng.uniform(1.5, 3), top - 3.4, rng.uniform(.2, .6), rng)
        k.pop()


# --- Trees --------------------------------------------------------------------------------------------------------------------------
# Real branches, no pictures of leaves: the twigs grow toward free places in a crown that the wind has shaped (Runions' space
# colonisation), and get their thickness from what they carry (da Vinci). Everybody who can see them stands on the flats, so a
# branch is a flat ribbon that looks there, and only the trunk is round.
def crown(rng, kind, h, n):
    """Places the twigs reach for. x is where the wind blows to. The windward side is cut low and close, the lee side streams out."""
    if kind == "thorn":                                               # a hawthorn on a sea bank
        u = rng.uniform(0, 1, n * 3); top = .50 + .50 * smooth(u, 0, .62) - .10 * smooth(u, .75, 1); low = .30 + .26 * u; v = 1 - rng.uniform(0, 1, n * 3) ** 1.7 * .92; wide = .30 * np.sqrt(np.clip(1 - ((u - .45) / .58) ** 2, .02, 1))
        a = rng.uniform(-1, 1, n * 3); P = np.c_[(-.20 + 1.02 * u) * h, (low + (top - low) * v * (1 - .35 * a * a)) * h, a * wide * h]
    elif kind == "ash":                                               # taller, behind the houses: a dome that leans
        a, b = rng.uniform(0, math.tau, n * 3), rng.uniform(-.75, 1, n * 3); r = rng.uniform(.35, 1, n * 3) ** .5; y = .62 + .37 * b * r; w = .30 * np.sqrt(1 - np.clip(b, -1, 1) ** 2 * .8) * r; P = np.c_[(w * np.cos(a) + .34 * (y - .35)) * h, y * h, w * np.sin(a) * h * .85]
    else:                                                             # scrub: wide and low, from many stems
        u = rng.uniform(-1, 1, n * 3); v = rng.uniform(.25, 1, n * 3); P = np.c_[(u * 1.15 + .35 * v) * h, v * h * np.sqrt(np.clip(1 - (u * .9) ** 2, .1, 1)) * (.75 + .25 * np.sin(u * 5 + h)), rng.uniform(-.7, .7, n * 3) * h]
    lumps = np.c_[rng.choice(P[:, 0], 9), rng.choice(P[:, 1], 9), rng.choice(P[:, 2], 9)]; gap = np.min([np.linalg.norm((P - q) / (h * .11), axis=1) for q in lumps], 0)      # holes in it: no crown is even
    return P[(gap > 1) | (rng.uniform(size=len(P)) < .15)][:n]


def grow(rng, kind, h, n, step):
    """(points, parent of each, radius of each): from the ground up."""
    from scipy.spatial import cKDTree
    A = crown(rng, kind, h, n); D = step * h; wind = np.array([1.0, 0, 0]); P, up = [], []; k = .30 if kind == "thorn" else .36; m = max(5, int(k * h / D)); bend = rng.uniform(.10, .30) if kind == "thorn" else rng.uniform(.02, .10); sway = rng.uniform(-1, 1, 3)
    for i in range(m + 1): t = i / m; P.append(np.array([h * (bend * t ** 1.5 * .7 + .012 * sway[2] * math.sin(5 * t)), -.15 + t * k * h, .04 * sway[1] * h * math.sin(2.5 * t)])); up.append(i - 1)      # the trunk: it leans before the wind
    alive = np.ones(len(A), bool); way = {0: np.array([0, 1.0, 0])}
    for it in range(160):
        if not alive.any() or len(P) > 3000: break
        d, near = cKDTree(np.array(P)).query(A[alive]); ok = d < h * (.60 if it < 25 else .30)
        if not ok.any(): break
        pull = {}
        for a, i in zip(A[alive][ok], near[ok]): v = a - P[i]; pull[i] = pull.get(i, 0) + v / max(np.linalg.norm(v), 1e-6)
        added = 0
        for i, v in pull.items():
            before = unit(P[i] - P[up[i]]) if up[i] >= 0 else np.array([0, 1.0, 0]); v = unit(unit(v) + .55 * before + .22 * wind * min(1, P[i][1] / h * 1.4) + rng.normal(0, .10, 3)); q = P[i] + v * D      # it keeps its way, or it would look like a crooked wire
            if up[i] >= 0 and np.linalg.norm(q - P[up[i]]) < .3 * D: continue
            P.append(q); up.append(int(i)); added += 1
        d, _ = cKDTree(np.array(P)).query(A); alive &= d > D * 1.3
        if not added: break
    P = np.array(P); up = np.array(up); tips = np.ones(len(P)); tips[up[up >= 0]] = 0; load = tips.copy()
    for i in range(len(P) - 1, -1, -1):
        if up[i] >= 0: load[up[i]] += load[i]
    r = load ** (1 / 1.9); return P, up, r / r.max() * h * (.030 if kind == "thorn" else .021)


def ribbon(out, a, b, wa, wb, look, tone):
    """One flat piece from a to b that shows itself to whoever looks along -look. wb 0: it ends in a point."""
    d = unit(b - a); s = np.cross(d, look); L = np.linalg.norm(s); s = s / L if L > .15 else unit(np.cross(d, look + (.4, .2, 0))); n = unit(look * .75 + np.array([0, .45, 0]) + s * .15)
    P, N, I = out[tone]; o = len(P); P += [a - s * wa / 2, a + s * wa / 2, b] if wb <= 0 else [a - s * wa / 2, a + s * wa / 2, b + s * wb / 2, b - s * wb / 2]; N += [n] * (len(P) - o); e = np.cross(P[o + 1] - P[o], P[o + 2] - P[o])
    for q in ((0, 1, 2), (0, 2, 3))[:1 if wb <= 0 else 2]: I.extend(o + j for j in (q if e @ look > 0 else q[::-1]))


def tree(k, x, y, z, kind, h, seed, least, look=(0, 0, 1), wind=(1, 0), twigs=3.0, n=600, step=.034):
    """least: metres, nothing thinner than this but the pointed ends. wind: where to, x and z."""
    rng = np.random.default_rng(seed); P, up, r = grow(rng, kind, h, n, step); wind = unit((wind[0], 0, wind[1])); R = np.array([[wind[0], 0, -wind[2]], [0, 1, 0], [wind[2], 0, wind[0]]]); P = P @ R.T + (x, y, z); look = unit(look)
    kids = np.bincount(up[up >= 0], minlength=len(P)); out = dict(bark=([], [], []), twig=([], [], [])); there = np.zeros(len(P), bool); todo = list(np.where(kids == 0)[0])
    while todo:                                                       # from the tips down; joints of a branch that only goes on can go
        i = todo.pop()
        if there[i] or up[i] < 0: continue
        there[i] = True; p = up[i]; run = 0
        while up[p] >= 0 and kids[p] == 1 and run < (2 if r[i] < .008 * h else 1): p = up[p]; run += 1
        wa, wb = max(2 * r[p] if kids[p] < 2 else min(2 * r[p], 2.7 * r[i]), least), max(2 * r[i], least); d = P[i] - P[p]; ribbon(out, P[p] - d * .05, P[i] + d * .05, wa, wb if kids[i] else least * .5, look, "bark" if r[i] > .006 * h else "twig"); todo.append(p)
    for i in np.where((r < .0046 * h) & there)[0]:                    # the last twigs, pointed
        if up[i] < 0: continue
        d = unit(P[i] - P[up[i]])
        for _ in range(rng.poisson(twigs * (1.6 if kids[i] == 0 else .55))): v = unit(d + rng.normal(0, .42, 3) + .25 * wind + (0, .18, 0)); ribbon(out, P[i] - d * rng.uniform(0, step * h), P[i] + v * h * rng.uniform(.04, .115), least * .8, least * .35, look, "twig")
    for tone, (p, nn, ii) in out.items():
        if p: k.raw(p, nn, np.zeros((len(p), 2)), ii, tone)


def brush(k, x, y, z, w, h, seed, least, look=(0, 0, 1), tone="twig", rods=70, lean=.25):
    """A thicket, or the head of a bare tree far off: rods that fan out of a few feet, as long as the crown lets them."""
    rng = np.random.default_rng(seed); look = unit(look); side = unit(np.cross((0, 1, 0), look)); out = {tone: ([], [], [])}; feet = rng.uniform(-.40, .40, max(4, int(w / h * 6))); bumps = rng.uniform(.72, 1.1, 9)
    for _ in range(rods):
        f = rng.choice(feet); a = rng.normal(0, .5) + lean * .4 + f * .9; s = math.sin(a); c = max(math.cos(a), .12); t = f + s * .32; dome = math.sqrt(max(.05, 1 - (t / .62) ** 2)) * np.interp(t, np.linspace(-.65, .65, 9), bumps); l = min(h * dome / c, w * .5) * rng.uniform(.62, 1.06); b = np.array([x, y - .1, z]) + side * f * w + look * rng.uniform(-.25, .25) * w
        q = b + side * s * l * .55 + np.array([0, c * l * .6, 0]); e = q + side * (s * .45 + lean * .3 + rng.normal(0, .08)) * l + np.array([0, c * l * .45, 0]); ribbon(out, b, q, least * 1.25, least, look, tone); ribbon(out, q, e, least, 0, look, tone)
        for _ in range(4): o = q + (e - q) * rng.uniform(-.8, .8); v = unit((e - q) / max(l, .1) + side * rng.normal(0, .8) + np.array([0, .1, 0])); ribbon(out, o, o + v * l * rng.uniform(.10, .28), least * .8, 0, look, tone)
    p, nn, ii = out[tone]; k.raw(p, nn, np.zeros((len(p), 2)), ii, tone)


def grass(k, pts, rng, high=.7, wide=.09, look=(0, 0, 1), per=3.0, mat="far_grass", wind=.35):
    """Coarse grass that shows over an edge: pointed blades in tufts along points (x, y, z)."""
    look = unit(look); side = unit(np.cross((0, 1, 0), look)); P, N, U, I = [], [], [], []
    for a, b in zip(pts, pts[1:]):
        a, b = np.asarray(a, float), np.asarray(b, float); L = np.linalg.norm(b - a)
        for f in rng.uniform(0, 1, rng.poisson(L * per)):
            c = a + (b - a) * f + look * rng.uniform(-.6, .2); s = high * rng.uniform(.5, 1.25) * (1.6 if rng.uniform() < .06 else 1)
            for _ in range(int(rng.integers(3, 6))):
                q = c + side * rng.normal(0, .16); t = q + (0, s * rng.uniform(.55, 1), 0) + side * s * (wind + rng.normal(0, .28)); w = side * wide * rng.uniform(.7, 1.3) / 2; o = len(P); P += [q - w - (0, .08, 0), q + w - (0, .08, 0), t]; N += [unit(look + (0, .9, 0))] * 3; g = rng.uniform(0, 1); U += [(g, 0), (g + .004, 0), (g, s / 24)]; I += [o, o + 1, o + 2] if np.cross(2 * w, t - q) @ look > 0 else [o, o + 2, o + 1]
    if P: k.raw(P, N, U, I, mat)


# --- Works and houses, for outlines ----------------------------------------------------------------------------------------------------
def lattice(k, a, b, wa, wb, n, w, t, mat="far_steel", sides=4):
    """A square lattice from a to b, wa and wb wide at its ends: posts w thick, braces t."""
    a, b = np.asarray(a, float), np.asarray(b, float); d = unit(b - a); u = unit(np.cross(d, (0, 0, 1) if abs(d[2]) < .8 else (1, 0, 0))); v = np.cross(d, u); c = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    at = lambda i, j: a + (b - a) * (i / n) + (u * c[j % 4][0] + v * c[j % 4][1]) * (wa + (wb - wa) * i / n) / 2
    for j in range(4): bar(k, at(0, j), at(n, j), w, mat)
    for i in range(n):
        for j in range(sides): bar(k, at(i, j + (i % 2)), at(i + 1, j + 1 - (i % 2)), t, mat); bar(k, at(i + 1, j), at(i + 1, j + 1), t, mat) if i % 2 or t > .3 else None


def house(k, x, y, z, w, d, h, yaw, roof=.42, ruin=0.0, rng=None, stacks=1, wing=0, mat="far_town"):
    """A gabled house, w along its ridge. ruin: how much of the roof is gone, from one end."""
    k.push(x, y, z, yaw); t = h + d / 2 * roof * 2 * .5; W2, D2 = w / 2, d / 2; H = h + D2 * roof * 1.7; o = .35; kw = dict(mat=mat, base=0)
    k.shift = 0
    for s in (-1, 1): k.face([(-W2, -3, s * D2), (W2, -3, s * D2), (W2, h, s * D2), (-W2, h, s * D2)], (0, 0, s), **kw); k.face([(s * W2, -3, -D2), (s * W2, -3, D2), (s * W2, h, D2), (s * W2, H, 0), (s * W2, h, -D2)], (s, 0, 0), **kw)
    e = W2 + o - ruin * w; f = 1.0 + o / D2
    if e > -W2 + 1:
        for s in (-1, 1): k.face([(-W2 - o, H, 0), (e, H, 0), (e, H - (H - h) * f, s * D2 * f), (-W2 - o, H - (H - h) * f, s * D2 * f)], (0, D2, s * (H - h)), "far_roof"); k.face([(-W2 - o, H - .12, 0), (e, H - .12, 0), (e, H - (H - h) * f - .12, s * D2 * f), (-W2 - o, H - (H - h) * f - .12, s * D2 * f)], (0, -D2, -s * (H - h)), "seal")
    if ruin:                                                          # bare rafters
        for q in np.arange(max(e, -W2) + .5, W2, 1.6): [bar(k, (q, H, 0), (q, h, s * D2), .24, "steel") for s in (-1, 1) if rng is None or rng.uniform() < .75]
        q = max(e, -W2); q1 = q + (W2 - q) * (rng.uniform(.35, 1.0) if rng is not None else 1); bar(k, (q, H, 0), (q1, H - (.35 if q1 < W2 - .1 else 0), 0), .24, "steel")
    if wing: k.pop(); house(k, x + W2 * .4, y, z + D2 + 1.2, d * .8, w * .42, h * .72, yaw + 90, roof, 0, rng, 0); k.push(x, y, z, yaw)      # a lower part toward the sea
    for i in range(stacks): q = (-W2 + .8) if i == 0 else W2 - .8; bx(k, q - .55, q + .55, h - .5, H + 1.5, -.4, .4, "far_town"); bx(k, q - .4, q - .1, H + 1.5, H + 2.0, -.15, .15, "steel"); bx(k, q + .1, q + .4, H + 1.5, H + 2.0, -.15, .15, "steel")
    k.pop()


def shed(k, x, y, z, w, d, h, yaw, bays=4, rng=None):
    """Works with a saw-tooth roof."""
    k.push(x, y, z, yaw); W2, D2 = w / 2, d / 2; b = w / bays; rise = b * .45
    for s in (-1, 1): k.face([(-W2, -3, s * D2), (W2, -3, s * D2), (W2, h, s * D2), (-W2, h, s * D2)], (0, 0, s), "far_town", 0); k.face([(s * W2, -3, -D2), (s * W2, -3, D2), (s * W2, h, D2), (s * W2, h, -D2)], (s, 0, 0), "far_town", 0)
    for i in range(bays):
        x0, x1 = -W2 + i * b, -W2 + (i + 1) * b
        for s in (-1, 1): k.face([(x0, h, s * D2), (x1, h, s * D2), (x0 + b * .12, h + rise, s * D2)], (0, 0, s), "far_town", 0)
        k.face([(x0, h, -D2), (x0, h, D2), (x0 + b * .12, h + rise, D2), (x0 + b * .12, h + rise, -D2)], (-1, .1, 0), "seal")
        if rng is None or rng.uniform() < .8: k.face([(x0 + b * .12, h + rise, -D2), (x0 + b * .12, h + rise, D2), (x1, h, D2), (x1, h, -D2)], (.4, 1, 0), "far_roof")
    k.pop()


def stack(k, x, y, z, h, r, broken=0.0, rng=None):
    """A brick chimney, wider at the foot, with a collar; or what is left of one."""
    t = h * (1 - broken); R = lambda q: r * (1.35 - .5 * q / h); k.lathe((x, y, z), "y", [(-3, R(0)), (h * .3, R(h * .3)), (h * .6, R(h * .6)), *([(t, R(t))] if broken else [(h - 3.2, R(h - 3.2)), (h - 2.6, R(h) + .45), (h - 1.2, R(h) + .5), (h - 1.0, R(h) + .1), (h, R(h))])], 12, "far_brick")
    k.lathe((x, y, z), "y", [(t, R(t)), (t - .05, 0)], 12, "seal")
    for q in (.33, .52, .72):
        if q * h < t: k.lathe((x, y, z), "y", [(q * h, R(q * h) + .1), (q * h + .35, R(q * h) + .1)], 12, "far_steel")
    if broken:                                                       # it broke off at a slant, course by course
        n = 12; A = [(math.cos(i * math.tau / n), math.sin(i * math.tau / n)) for i in range(n)]; g = rng or np.random.default_rng(3); H_ = [t + 2.3 + 2.0 * c + g.uniform(-.5, .5) for c, _ in A]; r1, r0 = R(t), R(t) - .45
        for i in range(n):
            (c, s), (c1, s1), h0, h1 = A[i], A[(i + 1) % n], H_[i], H_[(i + 1) % n]; q = lambda rr, cc, ss, yy: (x + rr * cc, y + yy, z + rr * ss); w0 = max(h0, h1) - .35
            k.face([q(r1, c, s, t), q(r1, c1, s1, t), q(r1, c1, s1, h0), q(r1, c, s, h0)], (c + c1, 0, s + s1), "far_brick"); k.face([q(r0, c, s, t), q(r0, c1, s1, t), q(r0, c1, s1, h0), q(r0, c, s, h0)], (-c - c1, 0, -s - s1), "far_brick"); k.face([q(r1, c, s, h0), q(r1, c1, s1, h0), q(r0, c1, s1, h0), q(r0, c, s, h0)], (0, 1, 0), "far_brick")
            k.face([q(r1, c1, s1, min(h0, h1)), q(r0, c1, s1, min(h0, h1)), q(r0, c1, s1, max(h0, h1)), q(r1, c1, s1, max(h0, h1))], (s1 * (1 if h0 < h1 else -1), 0, -c1 * (1 if h0 < h1 else -1)), "far_brick")


def silos(k, x, y, z, n, r, h, yaw, w):
    """A row of joined concrete cells with a gallery on top and a head house at one end."""
    k.push(x, y, z, yaw)
    for i in range(n):
        for s in (-1, 1): k.shift = i * .27; c = (i - (n - 1) / 2) * 2 * r; pts = [(c + r * 1.02 * math.cos(t), s * r + r * 1.02 * math.sin(t)) for t in np.linspace(0, math.tau, 13)]; [k.face([(p[0], -3, p[1]), (q[0], -3, q[1]), (q[0], h, q[1]), (p[0], h, p[1])], (p[0] + q[0] - 2 * c, 0, p[1] + q[1] - 2 * s * r), "wall", h - CREST) for p, q in zip(pts, pts[1:])]
    L = n * r; bx(k, -L - .3, L + .3, h, h + .7, -2 * r - .3, 2 * r + .3, "wall", h - 20); bx(k, -L, L, h + .7, h + 4.6, -2.6, 2.6, "far_town", h + .5); k.prism([(-3, h + 4.6), (3, h + 4.6), (0, h + 6.2)], "x", -L - .3, L + .3, "far_roof", 0)
    bx(k, L - 1, L + 7, -3, h + 13, -4.4, 4.4, "wall", h + 13 - CREST); bx(k, L - 1.4, L + 7.4, h + 13, h + 13.6, -4.8, 4.8, "wall", h - 10); bx(k, L + 1, L + 4, h + 13.6, h + 16, -1.6, 1.6, "far_steel")
    for q in range(4): bx(k, L + .6 + q * 1.6, L + 1.4 + q * 1.6, h + 6, h + 8.4, 4.35, 4.45, "seal", skip="")
    a, b = np.array([-L, h + 2.4, 0]), np.array([-L - 34, 5.0, 14.0]); lattice(k, a, b, 2.8, 2.8, 12, w * 1.3, w); k.face([a + (0, -1.3, -1.3), a + (0, -1.3, 1.3), b + (0, -1.3, 1.3), b + (0, -1.3, -1.3)], (0, -1, 0), "seal"); k.face([a + (0, 1.4, -1.6), a + (0, 1.4, 1.6), b + (0, 1.4, 1.6), b + (0, 1.4, -1.6)], (0, 1, 0), "far_roof")
    for t in (.4, .75): q = a + (b - a) * t; [bar(k, (q[0] + s * 1.2, -3, q[2]), q + (0, -1.2, 0), w * 1.6, "far_steel") for s in (-2, 2)]
    k.pop(); k.shift = 0


def dock_crane(k, x, y, z, yaw, h, jib, reach, w):
    """A level luffing crane on a portal. jib: degrees over the horizon."""
    k.push(x, y, z, yaw); g = 5.0
    for a in (-1, 1):
        for b in (-1, 1): bar(k, (a * 4.2, -.5, b * 3.6), (a * 2.2, g + 4, b * 2.2), w * 2.4, "far_steel")
        bar(k, (a * 4.0, .6, -3.6), (a * 4.0, .6, 3.6), w * 2.2, "far_steel")
    bx(k, -3, 3, g + 3.4, g + 4.4, -3, 3, "far_steel"); k.lathe((0, g + 4.4, 0), "y", [(0, 2.1), (.9, 2.1)], 12, "far_steel"); bx(k, -2.6, 2.6, g + 5.3, g + 9.2, -6.2, 2.6, "far_steel", c=.3, skip=""); bx(k, 1.2, 2.7, g + 5.8, g + 8.3, 2.6, 4.2, "far_steel", skip=""); bx(k, 1.3, 2.75, g + 6.8, g + 8.0, 3.9, 4.25, "seal", skip="")
    t = math.radians(jib); foot = np.array([0, g + 7.0, 2.6]); tip = foot + (0, reach * math.sin(t), reach * math.cos(t)); lattice(k, foot, tip, 2.2, .7, 9, w * 1.35, w); top = np.array([0, h, -2.0])
    for a in (-1, 1): bar(k, (a * 2, g + 9.2, 1.8), top, w * 1.6, "far_steel"); bar(k, (a * 2, g + 9.2, -5.6), top, w * 1.6, "far_steel")
    bar(k, top, tip, w * .8, "steel"); bar(k, top, foot + (tip - foot) * .55, w * .8, "steel"); hook = tip - (0, reach * .35, 0); bar(k, tip, hook, w * .7, "steel"); bx(k, hook[0] - .4, hook[0] + .4, hook[1] - 1.2, hook[1], hook[2] - .3, hook[2] + .3, "far_steel", skip=""); k.pop()


def holder(k, x, y, z, r, h, w, n=14):
    """The guide frame of a gas holder, its bell sunk to the ground."""
    p = [np.array([x + r * math.cos(a), y, z + r * math.sin(a)]) for a in np.linspace(0, math.tau, n, endpoint=False)]
    for i, q in enumerate(p):
        s = p[(i + 1) % n]; bar(k, q - (0, 2, 0), q + (0, h, 0), w * 2.2, "far_steel")
        for f in (1 / 3, 2 / 3, 1): bar(k, q + (0, h * f, 0), s + (0, h * f, 0), w * 1.5, "far_steel")
        if i % 7 != 3: bar(k, q + (0, h / 3, 0), s + (0, h * 2 / 3, 0), w * .8, "far_steel"); bar(k, s + (0, h * 2 / 3, 0), q + (0, h, 0), w * .8, "far_steel")
    k.lathe((x, y, z), "y", [(-2, r * .93), (4.6, r * .93), (5.6, r * .8), (6.4, r * .4), (6.7, 0)], 20, "far_steel")


def tank_tower(k, x, y, z, h, r, w):
    for a in np.linspace(0, math.tau, 6, endpoint=False):
        c, s = math.cos(a), math.sin(a); c2, s2 = math.cos(a + math.tau / 6), math.sin(a + math.tau / 6); q = lambda f, c, s: (x + r * (1.25 - .35 * f) * c, y + h * f, z + r * (1.25 - .35 * f) * s); bar(k, q(-.1, c, s), q(1, c, s), w * 2.0, "far_steel")
        for f in (0, .5): bar(k, q(f, c, s), q(f + .5, c2, s2), w * .9, "far_steel"); bar(k, q(f + .5, c, s), q(f + .5, c2, s2), w * 1.2, "far_steel")
    k.lathe((x, y + h, z), "y", [(-1.8, r * .3), (0, r), (.3, r * 1.12), (.6, r), (r * 1.25, r), (r * 1.25 + .2, r * 1.06), (r * 1.8, 0)], 16, "far_steel"); bar(k, (x, y - 2, z), (x, y + h, z), w * 2.4, "far_steel")


def pylon(k, x, y, z, yaw, h, w, lean=0.0, arms=3):
    """A lattice tower of a power line."""
    import flats as F
    F.spin(k, x, y - 1, z, yaw, 0, lean); a = .62 * h; lattice(k, (0, 0, 0), (0, a, 0), h * .17, h * .055, 5, w * 1.5, w); lattice(k, (0, a, 0), (0, h, 0), h * .055, .6, 5, w * 1.2, w * .8)
    for i in range(arms):
        yy = a + (h - a) * (.12 + .32 * i); r = h * (.17 - .025 * i)
        for s in (-1, 1): bar(k, (0, yy + h * .035, 0), (s * r, yy, 0), w, "far_steel"); bar(k, (0, yy - .2, 0), (s * r, yy, 0), w * 1.1, "far_steel"); bar(k, (s * r, yy, 0), (s * r, yy - h * .045, 0), w * 1.1, "steel")
    k.pop()


def hulk(k, x, y, z, yaw, L, B, H, roll, w, house_=True, seed=1, gone=0.0):
    """A wreck for its outline: plates from the lines of flats.Hull, a deckhouse, masts, and ribs where plates are missing."""
    import flats as F
    rng = np.random.default_rng(seed); hull = F.Hull(L, B, H, sheer=H * .28, rake=H * .7); F.spin(k, x, y - H * .22, z, yaw, rng.uniform(-3, 3), roll); T = np.linspace(0, 1, 15); g = np.linspace(-1, 1, 9); P = np.array([hull.section(t, g) for t in T])
    for i in range(14):
        for j in range(8):
            t = (T[i] + T[i + 1]) / 2; up = abs(g[j] + g[j + 1]) / 2 > .55
            if up and gone and .15 < t < .15 + gone and rng.uniform() < .93: continue
            q = [P[i, j], P[i + 1, j], P[i + 1, j + 1], P[i, j + 1]]; c = np.mean(q, 0); n = c - np.array([0, H * .75, c[2]])
            for s, m_ in ((1, "far_steel"), (-1, "seal")): k.face(q[:3], n * s, m_ if m_ == "seal" else "plate", base=-1); k.face([q[0], q[2], q[3]], n * s, m_ if m_ == "seal" else "plate", base=-1)
    if gone:
        for t in np.arange(.16, .15 + gone, 2.6 / L): [[bar(k, a, b, w * 1.6, "far_steel") for a, b in zip(s, s[1:])] for s in (hull.section(t, np.linspace(.45, rng.uniform(.8, 1), 4)), hull.section(t, -np.linspace(.45, rng.uniform(.8, 1), 4)))]
    deck = [hull.section(t, np.array([-1.0, 1.0])) for t in np.linspace(.15 + gone if gone else .02, .97, 7)]
    for a, b in zip(deck, deck[1:]): d = np.array([0, H * .1, 0]); k.face([a[0] - d, a[1] - d, b[1] - d], (0, 1, 0), "far_steel"); k.face([a[0] - d, b[1] - d, b[0] - d], (0, 1, 0), "far_steel")
    if house_:
        zz = -L * .30; t = hull.top(.2) - H * .1; bx(k, -B * .36, B * .36, t, t + H * .42, zz - L * .09, zz + L * .07, "plate", c=.2); bx(k, -B * .30, B * .30, t + H * .42, t + H * .72, zz - L * .04, zz + L * .06, "plate", c=.2); k.lathe((0, t + H * .4, zz - L * .06), "y", [(0, B * .10), (H * .8, B * .09), (H * .8, 0)], 10, "far_steel"); bx(k, -B * .31, B * .31, t + H * .52, t + H * .64, zz + L * .06, zz + L * .062, "seal", skip="")
        for q, hh in ((.10, 1.5), (.34, 1.25)): b = hull.top(.6); bar(k, (0, b - 1, L * q), (rng.uniform(-1, 1), b + H * hh, L * q - rng.uniform(0, 2)), w * 2, "far_steel"); bar(k, (0, b + H * .5, L * q), (B * .2, b + H * .9, L * q + L * .13), w * 1.3, "far_steel")
    k.pop()


def fort(k, x, y, z, yaw, w, h=17.0, rng=None):
    """An old lookout on four raking legs, with a gallery."""
    k.push(x, y, z, yaw)
    for a in (-1, 1):
        for b in (-1, 1): bar(k, (a * 7, -2, b * 7), (a * 3, h, b * 3), 1.1, "wall")
    for f, s in ((.35, 5.6), (.7, 4.2)): [bar(k, (a * s, h * f, b * s), (c * s, h * f, d * s), w * 1.8, "far_steel") for a, b, c, d in ((-1, -1, 1, -1), (1, -1, 1, 1), (1, 1, -1, 1), (-1, 1, -1, -1))]
    bx(k, -6.2, 6.2, h, h + .7, -6.2, 6.2, "far_steel", skip=""); bx(k, -5, 5, h + .7, h + 6.4, -5, 5, "plate", h - 6, c=1.2, skip="b"); bx(k, -3, 1, h + 6.4, h + 8.4, -2, 2, "plate", h - 6, c=.4)
    for s in (-1, 1): [bx(k, q - .7, q + .7, h + 2.8, h + 4.0, s * 5.03 - .03, s * 5.03 + .03, "seal", skip="") for q in (-2.6, 0, 2.6)]; [k.box((s * 5.03 - .03, h + 2.8, q - .7), (s * 5.03 + .03, h + 4.0, q + .7), 0, "seal", skip="") for q in (-2.6, 0, 2.6)]
    for a, b, c, d in ((-1, -1, 1, -1), (1, -1, 1, 1), (1, 1, -1, 1), (-1, 1, -1, -1)): bar(k, (a * 6.1, h + 1.8, b * 6.1), (c * 6.1, h + 1.8, d * 6.1), w, "steel")
    bar(k, (2.5, h + 6.4, 1), (2.5, h + 13, 1), w * 1.4, "steel"); k.pop()


def lift_bridge(k, x, y, z, span, h, mat="far_hill"):
    """A railway bridge whose middle was lifted for ships: two lattice towers, wheels and counterweights at their heads, and the span that
    jammed on its way down with one end lower. It runs along z; its middle is at z."""
    d = 13.0; half = span / 2; at = lambda u, v, q: np.array([x + u, y + v, z + q]); low, high = .50 * h, .60 * h
    def truss(a, b, deep, n, w, t):                                  # two sides and their feet: chords, posts, one brace in each field
        a, b = np.asarray(a, float), np.asarray(b, float); up = np.array([0, deep, 0]); f = np.linspace(0, 1, n + 1)
        for u in (-4.2, 4.2):
            o = np.array([u, 0, 0]); P = [a + (b - a) * q + o for q in f]; T = [p + up * (.62 + .38 * math.sin(math.pi * q)) for p, q in zip(P, f)]
            bar(k, P[0], P[-1], w, mat); [bar(k, p, q, w, mat) for p, q in zip(T, T[1:])]; [bar(k, p, q, t, mat) for p, q in zip(P, T)]; [bar(k, P[i] if i % 2 else T[i], T[i + 1] if i % 2 else P[i + 1], t, mat) for i in range(n)]
        k.face([a + (-5, 0, 0), a + (5, 0, 0), b + (5, 0, 0), b + (-5, 0, 0)], (0, -1, 0), mat); k.face([a + (-5, .8, 0), a + (5, .8, 0), b + (5, .8, 0), b + (-5, .8, 0)], (0, 1, 0), mat); [k.face([a + (u, -.6, 0), b + (u, -.6, 0), b + (u, 1.2, 0), a + (u, 1.2, 0)], (u, 0, 0), mat) for u in (-5, 5)]
    for s, end in ((-1, low), (1, high)):
        c = s * (half + d / 2)
        for u in (-5.5, 5.5):                                        # a tower: upright toward the span, raking behind
            f0, f1, b0, b1 = at(u, -4, s * half), at(u, h, s * half), at(u, -4, s * (half + d * 1.35)), at(u * .9, h, s * (half + d * .8)); bar(k, f0, f1, 2.5, mat); bar(k, b0, b1, 2.3, mat); n = 7
            for i in range(n): p, q = i / n, (i + 1) / n; bar(k, f0 + (f1 - f0) * p, b0 + (b1 - b0) * q, 1.25, mat) if i % 2 else bar(k, b0 + (b1 - b0) * p, f0 + (f1 - f0) * q, 1.25, mat); bar(k, f0 + (f1 - f0) * q, b0 + (b1 - b0) * q, 1.35, mat)
        bx(k, x - 7.5, x + 7.5, y + h, y + h + 2.6, z + c - 9, z + c + 9, mat, skip=""); bx(k, x - 3, x + 3, y + h + 2.6, y + h + 7, z + c + s * 2 - 3, z + c + s * 2 + 3, mat)
        for u in (-6.4, 6.4): k.lathe((x + u - .6, y + h + 3.4, z + s * (half + 1.0)), "x", [(0, 0), (0, 4.6), (1.2, 4.6), (1.2, 0)], 18, mat)
        w0 = h - (end - 16) - 13; bx(k, x - 5, x + 5, y + w0, y + w0 + 11, z + s * (half + 4.2) - 2.6, z + s * (half + 4.2) + 2.6, "seal", skip=""); bar(k, at(0, w0 + 11, s * (half + 4.2)), at(0, h, s * (half + 4.2)), 1.3, mat); bar(k, at(0, end + 9, s * (half - 1.5)), at(0, h, s * (half - 1.5)), 1.3, mat)
        for j in range(3): a = half + d * 1.35 + j * 46; truss(at(0, 15 - 1.2 * j, s * a), at(0, 13.8 - 1.2 * j, s * (a + 45)), 8.5, 6, 1.7, 1.2); bx(k, x - 5, x + 5, y - 5, y + 14 - 1.2 * j, z + s * (a + 45) - 1.8, z + s * (a + 45) + 1.8, mat)
        bx(k, x - 9, x + 9, y - 6, y + 4, z + min(s * (half - 4), s * (half + d * 1.5)), z + max(s * (half - 4), s * (half + d * 1.5)), mat)
    truss(at(0, low, -half + 1), at(0, high, half - 1), 14.0, 10, 2.0, 1.35); bx(k, x - 4, x + 4, y + (low + high) / 2 + 14.6, y + (low + high) / 2 + 20, z - 4, z + 4, mat)


def grain_terminal(k, x, y, z, side, mat="far_hill"):
    """Cells in a row with a gallery and a head house, and the conveyor that ran down to a ship that lay at the bank."""
    for i in range(9): k.lathe((x, y - 4, z + i * 13.0), "y", [(0, 7.0), (50, 7.0), (50.6, 6), (50.6, 0)], 14, mat)
    a, b = z - 7, z + 111; bx(k, x - 4, x + 4, y + 46.6, y + 55, a, b, mat, skip=""); bx(k, x - 7.5, x + 7.5, y - 4, y + 74, b - 2, b + 15, mat); bx(k, x - 4, x + 4, y + 74, y + 79, b + 2, b + 9, mat)
    for i in range(5): bx(k, x - side * 7.6 - .1, x - side * 7.6 + .1, y + 57 + (i % 2) * 7, y + 60 + (i % 2) * 7, b + i * 2.6, b + 1.5 + i * 2.6, "seal", skip="")
    p, q = np.array([x, y + 62, z + 118.0]), np.array([x - side * 92, y + 17, z + 150.0]); lattice(k, p, q, 5.5, 5.5, 12, 1.5, 1.05, mat); bar(k, p + (0, 1, 0), q + (0, 1, 0), 4.2, mat, d=4.0)
    for t in (.3, .58, .84): c = p + (q - p) * t; [bar(k, (c[0] + s * 1.5, y - 8, c[2] + s * 5), c - (0, 2, 0), 1.3, mat) for s in (-1, 1)]
    bx(k, q[0] - 5, q[0] + 5, y - 8, y + 24, q[2] - 6, q[2] + 6, mat, skip="")


# --- The four sides ------------------------------------------------------------------------------------------------------------------
@lru_cache(None)
def waves(seed): r = np.random.default_rng(seed); return r.uniform(0, 6.28, 12), r.uniform(-1, 1, 12), r.uniform(.5, 1.5, 12)
def wavy(x, size, seed):
    """Smooth and uneven, about -1..1, along a line."""
    p, a, f = waves(seed); return sum(a[i] * math.sin(x / size * math.tau * f[i] * (1 + i * .28) + p[i]) / (1 + i * .35) for i in range(12)) / 2.2


def shore(x, z):
    """The ground behind the bank: a road, a slope with a wall in it, gardens, then the land behind the town."""
    d = -450 - z; q = 17.3 + 5.6 * float(smooth(d, 13 + 3 * wavy(x, 160, 3), 40 + 8 * wavy(x, 210, 4))) + 11 * float(smooth(d, 60, 215)) + (.5 * wavy(x + d, 55, 5) + 1.8 * wavy(x, 260, 6)) * float(smooth(d, 14, 60)); return q
RIDGES = [(-690, 47, 13, 330, 11), (-820, 66, 18, 470, 12), (-960, 92, 24, 640, 13)]      # z, height, how uneven, over how far, seed
def ridge(i, x): z, h, u, over, seed = RIDGES[i]; return h + u * wavy(x, over, seed) + u * .22 * wavy(x, over / 5, seed + 20)


def ground(k, f, xs, zs, mat, uv, flip=False):
    """A sheet of land: f(x, z) is its height."""
    nx, nz = len(xs), len(zs); P = np.array([[(x, f(x, z), z) for x in xs] for z in zs], float); du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); N = np.cross(dv, du); N *= np.sign(N[..., 1:2]); N /= np.linalg.norm(N, axis=2, keepdims=True); N += (0, 1.3 if mat == "far_hills" else 0, 0); N /= np.linalg.norm(N, axis=2, keepdims=True)
    if mat in ("far_hills", "far_grass"):                             # rain water stands on what looks up: a hillside must not, or it has white puddles all over
        d = np.stack([-P[..., 0], P[..., 0] * 0, -P[..., 2]], -1); d /= np.linalg.norm(d, axis=2, keepdims=True); e = N * (1.6, 0, 1.6) + d * .9; e /= np.linalg.norm(e, axis=2, keepdims=True); w_ = np.clip((np.abs(P[..., 2:3]) - 462) / 12, 0, 1) if mat == "far_grass" else np.ones(P.shape[:2] + (1,)); N = N * (1 - w_) + (e * .56 + (0, .83, 0)) * w_; N /= np.linalg.norm(N, axis=2, keepdims=True)
    U = np.array([uv(*p) for p in P.reshape(-1, 3)]); I = []
    for j in range(nz - 1):
        for i in range(nx - 1):
            a, b, c, d = j * nx + i, j * nx + i + 1, (j + 1) * nx + i + 1, (j + 1) * nx + i; t = np.cross(P[j, i + 1] - P[j, i], P[j + 1, i] - P[j, i]); I += [a, b, c, a, c, d] if t[1] > 0 else [a, c, b, a, d, c]
    k.raw(P.reshape(-1, 3), N.reshape(-1, 3), U, I, mat)


def woods(k, line, rng, high, step, look, mat="far_hill", bare=.35):
    """A wood on the skyline, too far for branches: a dark mass between the stems, and over it the rods of bare crowns of all
    sizes, close together, with gaps where the wood ends."""
    look = unit(look); P, N, I = [], [], []; pts = [np.asarray(p, float) for p in line]; s = np.r_[0, np.cumsum([np.linalg.norm(b - a) for a, b in zip(pts, pts[1:])])]; at = lambda q: np.array([np.interp(q, s, [p[i] for p in pts]) for i in range(3)]); side = unit(pts[-1] - pts[0]); n_ = unit(look * .5 + (0, 1.0, 0)); L = s[-1]
    env = lambda q: high * (.80 + .15 * math.sin(q / 31 + L) + .10 * math.sin(q / 11 + 2 * L)) * min(1, .30 + min(q, L - q) / (2.2 * high))
    def tri(a, b, c): o = len(P); P.extend((a, b, c)); N.extend([n_] * 3); I.extend((o, o + 1, o + 2) if np.cross(b - a, c - a) @ look > 0 else (o, o + 2, o + 1))
    q = 0.0; low = at(0) - (0, 1.5, 0); up = np.array([0, 1.0, 0])
    while q < L:                                                      # the mass under the crowns, down to the ground wherever that is
        d = rng.uniform(1.6, 3.4) * step / .55; a, b = at(q), at(min(L, q + d)); ha, hb = env(q) * rng.uniform(.52, .72), env(q + d) * rng.uniform(.52, .72); tri(a - up * 4, b - up * 4, b + up * hb); tri(a - up * 4, b + up * hb, a + up * ha); q += d
    q = 0.0
    while q < L:                                                      # the crowns: a dome with a frayed edge
        h = env(q) * rng.uniform(.62, 1.22); w = h * rng.uniform(.62, 1.05); c = at(q) + up * h * .52 + side * .05 * h; m = 7; A = np.linspace(-1.9, 1.9, m); R = [np.array([math.sin(a) * w * .42, math.cos(a) * h * .37]) * rng.uniform(.78, 1.12) for a in A]; X = [c + side * r[0] + up * r[1] for r in R]
        for a, b in zip(X, X[1:]): tri(c, a, b)
        for _ in range(max(4, int(8.5 / step))): a = rng.normal(0, .85); u = side * math.sin(a) * w * .5 + up * math.cos(a) * h * .47; b = c + u * rng.uniform(.4, .75); e = unit(u + side * h * rng.normal(.06, .16)); o = unit(np.cross(e, look)) * step * rng.uniform(.38, .72); tri(b - o, b + o, c + u * rng.uniform(.78, .98) + side * h * rng.normal(.02, .04))
        q += w * rng.uniform(.36, .85)
    k.raw(P, N, np.zeros((len(P), 2)), I, mat)


NEAR_TREES = [(-392, 11, "thorn", 6.4), (-371, 17, "thorn", 7.6), (-364, 9, "scrub", 2.0), (-181, 12, "scrub", 2.4), (-166, 16, "thorn", 8.6), (-151, 21, "thorn", 6.8), (-139, 13, "scrub", 1.8), (-61, 19, "thorn", 7.4), (-49, 12, "scrub", 2.2),
              (62, 14, "thorn", 8.2), (75, 20, "thorn", 9.4), (88, 12, "scrub", 2.6), (97, 17, "thorn", 6.6), (186, 15, "scrub", 2.6), (201, 13, "thorn", 7.0), (303, 18, "thorn", 8.8), (317, 12, "thorn", 6.2), (328, 20, "scrub", 2.8), (408, 15, "thorn", 7.9), (424, 11, "scrub", 2.2),
              (-262, 52, "ash", 13), (-205, 66, "ash", 15), (-20, 58, "ash", 14), (22, 70, "ash", 16.5), (131, 64, "ash", 13.5), (262, 55, "ash", 14.5), (372, 60, "ash", 13)]      # local x, metres behind the bank, kind, height


def south(k, far):
    """The old shore: the road on the sea wall, wind-bent thorns, a small port with its works, the town up the slope, hills."""
    rng = np.random.default_rng(301); w = .30 if far else .15; xs = np.r_[np.linspace(-1150, -480, 15), np.linspace(-450, 450, 31 if far else 61), np.linspace(480, 1150, 15)]; g = lambda x, y, z: (x / 24, -z / 24)
    ground(k, shore, xs, [-447.6, -452, -459, -465, -470, -476, -483, -492, -505, -525, -555, -600, -650, -700], "far_grass", g)
    k.face([(-450, 17.42, -449.2), (450, 17.42, -449.2), (450, 17.42, -458.5), (-450, 17.42, -458.5)], (0, 1, 0), "cast"); k.face([(-450, 17.42, -449.2), (450, 17.42, -449.2), (450, 17.2, -449.2), (-450, 17.2, -449.2)], (0, 0, 1), "concrete", style="clean")
    # --- hills, each farther one paler: the haze is painted, for the fog of the game ends sooner
    for i, (z, h, u, over, seed) in enumerate(RIDGES):
        X = np.linspace(-1300, 1300, 66 - 8 * i); f = lambda x, q, i=i, z=z: 20 + (ridge(i, x) - 20) * float(smooth(q, z + 95 + 20 * i, z)) if q > z else ridge(i, x) - (z - q) * .5
        ground(k, f, X, np.linspace(z + 95 + 20 * i, z, 6).tolist() + [z - 30], "far_hills", lambda x, y, q, i=i, z=z: (.02 + .96 * (x + 1300) / 2600, (2 - i + .06 + .86 * float(np.clip((z + 95 + 20 * i - q) / (95 + 20 * i), 0, 1))) / 3))
        for _ in range((9, 7, 5)[i]): a = rng.uniform(-1150, 950); b = a + rng.uniform(70, 300); woods(k, [(x, float(np.interp(x, X, [ridge(i, e) for e in X])) - 1.5, z + 3) for x in np.linspace(a, b, 40)], rng, (9, 9, 8)[i], (.55, .7, .9)[i], (0, 0, 1), ("far_hill", "far_hill2", "far_hill3")[i])
    pylons_ = [(-560, -742), (-330, -752), (-95, -738), (140, -750), (370, -744), (600, -752)]
    for x, z in pylons_: pylon(k, x, shore(x, -690) + 14 if False else ridge(1, x) * .55 + 14, z, 8, 40, .5)
    # --- trees
    for i, (x, d, kind, h) in enumerate(NEAR_TREES):
        z = -450 - d; y = shore(x, z)
        if kind == "scrub": brush(k, x, y, z, h * 2.6, h, 700 + i, .15 if far else .075, rods=30 if far else 60)
        else: tree(k, x, y, z, kind, h, 700 + i, (.15 if far else .075) * (1.65 if kind == "ash" else 1), wind=(1, -.35 + .1 * (i % 3)), twigs=1.2 if far else 2.3, n=(260 if far else 460) + 260 * (kind == "ash"))
    for a, b, d in ((-450, -335, 27), (-205, -110, 30), (40, 130, 26), (270, 330, 25), (365, 450, 28)):      # hedges behind them
        for x in np.arange(a, b, 4.6):
            z = -450 - d - rng.uniform(-2, 4)
            if rng.uniform() < .85: brush(k, x + rng.uniform(-1, 1), shore(x, z), z, rng.uniform(4.5, 7), rng.uniform(1.4, 3.1), int(rng.integers(1e6)), .16 if far else .085, rods=14 if far else 24)
    if not far:
        for d, a, b, high in ((9.6, -450, 450, .55), (19, -450, -190, .8), (19, 60, 450, .8), (31, -450, 450, .9)): X = np.arange(a, b, 6.0); grass(k, [(x, shore(x, -450 - d), -450 - d) for x in X], rng, high, .10, per=1.5)
    # --- the road on the wall: a rail that is mostly there, lamps that aren't lit, a lookout
    for a, b in ((-446, -402), (-396, -231), (-214, -58), (55, 118), (131, 266), (280, 446)):
        for y in (1.05, .55): bar(k, (a, 17.4 + y, -448.6), (b, 17.4 + y, -448.6), .13 if far else .07, "far_steel")
        for x in np.arange(a, b + .1, 3.0 if not far else 6.0): bar(k, (x, 17.0, -448.6), (x + rng.normal(0, .05), 18.5, -448.6), .15 if far else .09, "far_steel")
    for x in np.arange(-430, 440, 43.0):
        if abs(x) < 40 or rng.uniform() < .22: continue
        l = rng.normal(0, .35) if rng.uniform() < .75 else 2.2; q = 25.2; bar(k, (x, 17.2, -459.4), (x + l, q, -459.4), w * 1.15, "far_steel"); bar(k, (x + l, q, -459.4), (x + l * 1.1, q + .5, -457.2), w * .9, "far_steel"); bx(k, x + l * 1.1 - .2, x + l * 1.1 + .2, q + .36, q + .58, -457.4, -456.2, "far_steel", skip="")
    # --- the port, west of the gate: quay wall, sheds, cranes on their rails
    Q = -472.0; bx(k, -334, -236, 14, 21.6, Q - 26, Q, "wall", 21.6 - CREST, skip="b"); bx(k, -334.4, -235.6, 21.6, 22.1, Q - 1.2, Q + .3, "wall", 0, skip="b"); [bx(k, x - .3, x + .3, 17, 21.6, Q, Q + .35, "plate", 12) for x in np.arange(-330, -238, 7.0)]
    dock_crane(k, -316, 22, Q - 6, 24, 31, 52, 25, w * 1.25); dock_crane(k, -262, 22, Q - 6, -58, 30, 24, 27, w * 1.25)
    house(k, -292, 22, Q - 17, 34, 13, 8.5, 0, .55, 0, rng, 0); shed(k, -247, 22, Q - 34, 40, 20, 7, 0, 5, rng); stack(k, -224, 21, Q - 40, 47, 1.75); stack(k, -352, 24, Q - 52, 40, 1.6, .42)
    silos(k, 226, 21, -505, 4, 4.3, 27, 0, w * 1.3); tank_tower(k, 344, 25, -528, 25, 5.2, w * 1.3); holder(k, 168, 25, -545, 17, 27, w * 1.1); mast_h = 64; lattice(k, (-122, 27, -548), (-122, 27 + mast_h, -548), 5.4, .9, 14, w * 1.7, w); bar(k, (-122, 27 + mast_h, -548), (-122, 34 + mast_h, -548), w * 1.4, "steel")
    for q in (.62, .8): bx(k, -123.4, -120.6, 27 + mast_h * q, 27.5 + mast_h * q, -549.4, -546.6, "far_steel", skip="")
    # --- the town: rows along the slope, and gaps in them
    for row, (d, n) in enumerate(((47, 30), (72, 26), (104, 26), (142, 22))):
        for x in np.linspace(-440, 440, n) + rng.uniform(-6, 6, n):
            z = -450 - d - rng.uniform(-5, 5)
            if rng.uniform() < (.45, .30, .25, .2)[row] or (row < 2 and (-345 < x < -210 or 195 < x < 260 or 145 < x < 192 or 330 < x < 358 or -132 < x < -112)): continue
            m = int(rng.choice((1, 1, 2, 3))); yaw = rng.normal(0, 6) + (90 if m == 1 and rng.uniform() < .4 else 0); h, d_ = rng.uniform(4.8, 6.6), rng.uniform(6.2, 7.8)
            for q in range(m):                                        # one, or a short row that steps with the hill
                wd = rng.uniform(5.5, 9.5); X = x + (q - (m - 1) / 2) * 8.2; ruin = rng.uniform(.3, 1.0) if rng.uniform() < .24 else 0; house(k, X, shore(X, z), z + rng.uniform(-.3, .3), wd if m == 1 else 8.2, d_, h + rng.uniform(-.7, .7), yaw, rng.uniform(.52, .70), ruin, rng, int(rng.integers(0, 3)), 1 if m == 1 and rng.uniform() < .5 else 0)
    y = shore(44, -566); house(k, 45, y, -566, 24, 10, 6.8, 0, .95, .42, rng, 0, mat="cast"); [bx(k, q - .55, q + .55, y + 2, y + 5.6, -561, -560.94, "seal", skip="") for q in (36, 40, 44, 48, 52)]; [bx(k, q - .5, q + .5, y - 3, y + 5.4, -561, -560.1, "cast", y) for q in (34, 38, 42, 46, 50, 54, 56.6)]; bx(k, 24.6, 32.4, y - 3, y + 23, -570, -562.2, "cast", y + 4); bx(k, 24.2, 32.8, y + 22.6, y + 23.4, -570.4, -561.8, "wall", y)
    for q in (25, 28.5, 32): [bx(k, q - .5, q + .5, y + 23.4, y + 24.9, z - .5, z + .5, "wall", y) for z in (-569.8, -562.4)]
    for q in (26.9, 30.1): bx(k, q - .75, q + .75, y + 15.5, y + 20, -562.2, -562.1, "seal", skip="")
    for sx in (-1, 1): bx(k, 28.5 + sx * 3.9 - .5, 28.5 + sx * 3.9 + .5, y - 3, y + 17, -562.4, -561.4, "cast", y)
    bar(k, (28.5, y + 23, -566), (28.7, y + 31, -566), w * 1.5, "steel")


def flat_y(side, e, z):
    """The flats that go on beyond the side walls, e metres from the middle of the map outward."""
    import flats as F
    q = float(np.clip(z, -448, 432)); near = F.G(side * 436, q); d = e - 448; h = near + .5 * wavy(z + e * .6, 190, 31 + side) * float(smooth(d, 10, 60)) - .8 * float(smooth(d, 20, 120)) - (float(np.clip((z - 432) / 300, 0, 1)) * 2); return h + (17 - h) * float(smooth(z, -452, -560)) + (11 - h) * float(smooth(d + 26 * wavy(z, 240, 41 + side), 455, 520))


def beyond(k, far, side):
    """West and east: more flats, what stands and lies on them, and another shore."""
    rng = np.random.default_rng(500 + side); w = .30 if far else .20; X = lambda e: side * e; Y = lambda e, z: flat_y(side, e, z); look = (-side, 0, .0)
    es = [449.5, 458, 475, 500, 535, 580, 640, 710, 790, 860, 900, 930, 960, 990, 1030]; zs = np.linspace(-640, 1250, 48 if far else 72); ground(k, lambda x, z: Y(abs(x), z), [X(e) for e in es], zs, "far_flats", lambda x, y, z: (float(np.clip((abs(x) - 449.5) / 580, .002, .998)), (z + 640) / 1890 if side < 0 else 1 - (z + 640) / 1890))
    # the other shore: a sea bank, woods, houses, and a rise behind it
    top = lambda z: 30 + 13 * wavy(z, 380, 61 + side) + 3 * wavy(z, 70, 63 + side); ground(k, lambda x, z: 11 + (top(z) - 11) * float(smooth(abs(x), 1000, 1120)), [X(e) for e in (1000, 1035, 1070, 1100, 1125, 1160)], np.linspace(-640, 1250, 60), "far_hills", lambda x, y, z: (.02 + .96 * (z + 640) / 1890, (1.06 + .86 * float(np.clip((abs(x) - 1000) / 125, 0, 1))) / 3))
    for e, hh, n, m in ((965, 8.5, 9, "far_hill"), (1120, 9, 9, "far_hill2")):
        for _ in range(n): a = rng.uniform(-600, 1000); b = a + rng.uniform(50, 260); woods(k, [(X(e), (Y(e, z) if e < 1000 else top(z)) - .5, z) for z in np.linspace(a, b, 10)], rng, hh, .6, look, m)
    # --- a line of pylons that walks out from the shore; some have gone down
    a, b = ((560, -430), (850, 420)) if side < 0 else ((520, 330), (900, -330)); n = 7; pts = [(a[0] + (b[0] - a[0]) * i / (n - 1) + rng.uniform(-6, 6), a[1] + (b[1] - a[1]) * i / (n - 1)) for i in range(n)]; yaw = math.degrees(math.atan2(side * (b[0] - a[0]), b[1] - a[1]))
    for i, (e, z) in enumerate(pts):
        if i == 4: pylon(k, X(e), Y(e, z) - 1.0, z, yaw, 43, w * 1.25, 62)
        else: pylon(k, X(e), Y(e, z), z, yaw, 43, w * 1.25, float(rng.normal(0, 1.6)) + (9 if i == 2 else 0))
    # --- wrecks, lookouts, poles of old fish weirs, dolphins
    hulks_ = [(530, -205, 62, 88, 14, 11, 9, .0), (655, 120, -28, 120, 18, 14, -13, .35), (575, 345, 100, 60, 10, 8, 17, .5)] if side < 0 else [(545, -120, -66, 96, 15, 12, -11, .3), (690, 90, 25, 130, 19, 15, 7, 0), (560, 235, 80, 52, 9, 7, -20, .5)]
    for i, (e, z, yw, L, B, H, roll, gone) in enumerate(hulks_): hulk(k, X(e), Y(e, z), z, yw, L, B, H, roll, w, gone < .45, 40 + i, gone)
    for e, z, yw in ((610, -20, 20), (642, 14, 38), (603, 38, 8)) if side < 0 else ((625, -262, 15), (590, 180, 40)): fort(k, X(e), Y(e, z), z, yw, w)
    for a, b in (((470, 60), (560, 140)), ((500, -330), (590, -300)), ((480, 250), (500, 330))):
        m = int(math.dist(a, b) / 3.2)
        for i in range(m):
            if rng.uniform() < .28: continue
            f = i / m; e, z = a[0] + (b[0] - a[0]) * f + rng.normal(0, .3), a[1] + (b[1] - a[1]) * f; y = Y(e, z); bar(k, (X(e), y - .5, z), (X(e) + rng.normal(0, .3), y + rng.uniform(1.6, 3.6), z + rng.normal(0, .3)), w * 1.1, "steel")
    if side < 0:                                                      # a railway bridge with its span stuck half way up, and a grain terminal north of it
        lift_bridge(k, X(1000), 11, -52, 118, 92); grain_terminal(k, X(1050), 14, 128, side)
    else:                                                             # a works with columns, tanks and flares on the east shore, and its jetty
        for i in range(9): z = 60 + i * 17 + rng.uniform(-4, 4); h = rng.uniform(18, 52); k.lathe((X(1000 + rng.uniform(-14, 14)), 10, z), "y", [(0, rng.uniform(1.6, 3.2)), (h, rng.uniform(1.2, 2.2)), (h + 1.5, 0)], 8, "far_hill")
        for i in range(5): z = -160 + i * 36; k.lathe((X(995), 10, z), "y", [(0, 13), (13, 13), (16, 0)], 16, "far_hill")
        stack(k, X(1006), 10, 232, 82, 2.6); lattice(k, (X(985), 10, 20), (X(985), 84, 20), 7, 1.6, 12, .9, .6, "far_hill")
        for i in range(13): e = 760 + i * 17; y = Y(e, -30); [bar(k, (X(e), y - 1, -30 + s), (X(e), 8.6, -30 + s * .7), .7, "far_steel") for s in (-3, 3)]
        bx(k, X(758), X(966), 8.4, 9.6, -33, -27, "far_steel", skip=""); dock_crane(k, X(790), 9.4, -30, 90, 28, 38, 24, .5)
    for a in np.linspace(-560, 1000, 26):                             # houses along that shore
        if rng.uniform() < .5: e = rng.uniform(975, 1000); house(k, X(e), 11, a, rng.uniform(9, 18), 8, rng.uniform(5, 7), 90 + rng.normal(0, 12), .55, 0, rng, 1)


def north(k, far):
    """Behind the Barrage: the sea, held 16 m over the flats. And what stands on the crest, too thin for the map's own model."""
    import flats as F
    rng = np.random.default_rng(909); f = F.DAM["face"]; w = .32 if far else .16; y = 9.0; P = F.piers()
    X, Z = [-1350, -900, -600, -300, 0, 300, 600, 900, 1350], [f + 16.9, 520, 620, 800, 1050, 1390]; ground(k, lambda x, z: y, X, Z, "far_sea", lambda x, y_, z: (x / 48, -z / 48))
    # --- the crest: a road with a kerb and rails, a lamp at each pier, few of them lit
    for a, b in zip([-450, *P], [*P, 450]):
        a, b = a + 4.7, b - 4.7
        if b - a < 3: continue
        for zz in (f - .35, f + 16.4):
            bx(k, a, b, 15.0, 15.45, zz - .2, zz + .2, "wall", 15.5 - CREST)
            if rng.uniform() < .12 and zz < f: continue
            for q in (16.25,) if far else (16.25, 15.85): bar(k, (a, q, zz), (b, q, zz), w * .72, "far_steel")
            for x in np.linspace(a, b, 7 if far else 11): bar(k, (x, 15.4, zz), (x, 16.3, zz), w * .8, "far_steel")
    for i, x in enumerate(P):
        z = f - 6.2; bar(k, (x, 18.9, z + 4), (x, 25.4, z + 4), w * 1.2, "far_steel"); bar(k, (x, 25.4, z + 4), (x, 25.9, z + 2.4), w, "far_steel"); bx(k, x - .22, x + .22, 25.7, 25.95, z + 1.3, z + 2.5, "far_steel", skip="")
        if i in (3, 8, 12, 17, 22): bx(k, x - .17, x + .17, 25.62, 25.7, z + 1.45, z + 2.35, "lamp", skip="")
        for s in (-1, 1): bar(k, (x + s * 3.7, 19.9, z + 5), (x + s * 3.7, 19.9, f + 5), w * .72, "far_steel"); [bar(k, (x + s * 3.7, 18.9, q), (x + s * 3.7, 19.95, q), w * .8, "far_steel") for q in np.linspace(z + 5, f + 5, 3 if far else 5)]
        if i % 4 == 1: bx(k, x - 1.7, x + 1.7, 19, 21.2, f - 3, f + 1, "plate", 12, c=.25); k.lathe((x + .9, 21.2, f - 1), "y", [(0, .5), (1.2, .5), (1.3, .7), (1.6, 0)], 8, "far_steel")
    # --- a gantry crane that ran along the crest with the stop logs, and one that lost its footing
    for x, b in ((160, 0), (-232, 1)):
        for s in (-1, 1):
            for zz in (f + 1.4, f + 14.6): bar(k, (x + s * 6, 15.2, zz), (x + s * 4.4, 31, zz), .75, "far_steel"); bx(k, x + s * 6 - 1.6, x + s * 6 + 1.6, 15.2, 16.0, zz - .5, zz + .5, "far_steel", skip="")
            bar(k, (x + s * 5.2, 23, f + 1.4), (x + s * 5.2, 23, f + 14.6), .5, "far_steel"); bar(k, (x + s * 6, 16, f + 1.4), (x + s * 5.2, 23, f + 14.6), w, "far_steel")
        for zz in (f + 1.4, f + 14.6): bar(k, (x - 5.2, 23, zz), (x + 5.2, 23, zz), .45, "far_steel"); bar(k, (x - 6, 16, zz), (x + 5.2, 23, zz), w * 1.2, "far_steel"); bar(k, (x + 5.2, 23, zz), (x - 4.4, 31, zz), w * 1.2, "far_steel")
        for s in (-1, 1): bx(k, x + s * 3.6 - .45, x + s * 3.6 + .45, 31, 33, f - 11, f + 19, "far_steel", skip="")
        bx(k, x - 3.4, x + 3.4, 33, 36.2, f + 3 - 6 * b, f + 9 - 6 * b, "plate", 24, c=.3); bx(k, x + 4.4, x + 6.6, 28.6, 31, f - 1, f + 2, "plate", 24, c=.2)
        for s in (-1, 1): bar(k, (x + s * .8, 33, f - 6.5), (x + s * .8, 24.5 - 2 * b, f - 6.5), w * .8, "steel")
        bx(k, x - 1.5, x + 1.5, 23.7 - 2 * b, 24.6 - 2 * b, f - 6.9, f - 6.1, "far_steel", skip="")
        bar(k, (x + 3.6, 33, f + 18), (x + 3.6, 37, f + 12), w, "steel")
    # --- control towers
    for x, h in ((-308, 41), (268, 46)):
        bx(k, x - 3.6, x + 3.6, 14.8, h - 6, f + 3, f + 11, "wall", h - 6 - CREST, c=.8); k.prism([(x - 3.6, h - 8), (x + 3.6, h - 8), (x + 6, h - 5), (x - 6, h - 5)], "z", f + 1.4, f + 12.6, mat="wall", base=h - 28); bx(k, x - 6, x + 6, h - 5, h - 3.7, f + .6, f + 13.4, "wall", h - 28); bx(k, x - 5.4, x + 5.4, h - 3.7, h - 1.4, f + 1.2, f + 12.8, "seal"); [bx(k, q - .16, q + .16, h - 3.7, h - 1.4, f + 1.0, f + 1.25, "far_steel") for q in np.linspace(x - 5.4, x + 5.4, 7)]
        bx(k, x - 6.6, x + 6.6, h - 1.4, h, f, f + 14, "wall", h - CREST, c=.4, skip=""); bx(k, x - 2, x + 2.4, h, h + 1.8, f + 5, f + 10, "plate", h - 8, c=.2); bar(k, (x - 3.4, h, f + 7), (x - 3.4, h + 9, f + 7), w * 1.5, "steel"); [bar(k, (x - 3.4 - q, h + 9 - 1.4 * i, f + 7), (x - 3.4 + q, h + 9 - 1.4 * i, f + 7), w, "steel") for i, q in enumerate((.8, 1.3))]
        for q in (20, 25, 30): slot(k, x, q, f + 3, 1.0, 1.6)
        lampbox(k, x, 34, f + 1.4) if False else bx(k, x - .9, x + .9, h - 5.45, h - 5.3, f + 1.6, f + 1.9, "lamp", skip="")
    # --- in the water: dolphins, marks, a breakwater with a light, a ship that waits for nobody
    for i in range(14):
        x, z = -420 + i * 66 + rng.uniform(-10, 10), f + 60 + 36 * (i % 3) + rng.uniform(-6, 6); [bar(k, (x + 2.2 * math.cos(t), y - 1, z + 2.2 * math.sin(t)), (x + .6 * math.cos(t), y + 7.5, z + .6 * math.sin(t)), .75, "far_steel") for t in np.linspace(0, math.tau, 5, endpoint=False)]; k.lathe((x, y + 7, z), "y", [(0, 1.5), (1.2, 1.5), (1.2, 0)], 8, "wall", base=0) if False else bx(k, x - 1.4, x + 1.4, y + 6.8, y + 8, z - 1.4, z + 1.4, "far_steel", skip="")
    pts = [(-760, 900), (-420, 868), (-120, 872), (60, 890)]
    for (xa, za), (xb, zb) in zip(pts, pts[1:]): n = 14; [k.face([(xa + (xb - xa) * i / n, y - 1, za + (zb - za) * i / n - 9), (xa + (xb - xa) * (i + 1) / n, y - 1, za + (zb - za) * (i + 1) / n - 9), (xa + (xb - xa) * (i + 1) / n, y + 5 + .8 * math.sin(i * 1.7 + 1.7), za + (zb - za) * (i + 1) / n), (xa + (xb - xa) * i / n, y + 5 + .8 * math.sin(i * 1.7), za + (zb - za) * i / n)], (0, .6, -1), "far_hill") for i in range(n)]
    k.lathe((60, y, 890), "y", [(-1, 7), (5.5, 6.4), (5.5, 2.9), (24, 2.1), (24, 3), (25, 3), (25, 1.7), (28.5, 1.7), (28.5, 2.2), (30.8, 0)], 12, "far_hill"); hulk(k, 330, y - 3, 760, 74, 150, 22, 17, 2, .5, True, 77)


MODELS = {"far_south": south, "far_west": lambda k, far: beyond(k, far, -1), "far_east": lambda k, far: beyond(k, far, 1), "far_north": north}
def build(names=None):
    for n in names or MODELS:
        for far in (False, True):
            k = Skin(Mesh(7, 1e6)); MODELS[n](k, far); path = GAME / f"assets/models/env/{n}{'_far' if far else ''}.glb"; k.write(path); print(f"{path.stem}: {k.triangles()} triangles, {len(k.parts)} materials, {path.stat().st_size / 1e6:.1f} MB")


# --- Pictures -----------------------------------------------------------------------------------------------------------------
def shrink(a, n=2): return np.asarray(a)[:len(a) // n * n].reshape(len(a) // n, n, a.shape[1] // n, n, -1).mean((1, 3)).squeeze()


def put(T, name, rgb, normal, rough, metal=0.0, small=1):
    """Normal and roughness may be smaller than the colour: nobody stands close to these."""
    T.save(name, rgb); T.save(name, None, shrink(normal, small) if small > 1 else normal, shrink(rough, small) if small > 1 else rough, metal if np.isscalar(metal) or small == 1 else shrink(metal, small))


def soaked(c, high):
    """How much of the wall is weed. It goes into the metal: a wet dark thing mirrors the sky as brightly as pale concrete does,
    and only a metal mirrors in its own colour. So weed stays as dark and as green as it is."""
    return smooth(high + .55 * c.noise(1.2) + .25 * c.noise(.18) - c.z, -.5, 1.1) * np.clip(.72 + .24 * c.noise(.9, .8) + .16 * c.noise(.16), 0, 1) * .94


def tex_wall(T):
    """Concrete from the ground up, 16 x 32 m: weed and barnacles, the band the tides darken, and what ran down from above."""
    c = T.Canvas(41, 2048, 4096, 16, 32); half = T.concrete(T.Canvas(42, 2048, 2048, 16, 16), starts=(1, 3, 7, 11, 15), spalls=1.9); rgb, h, r = (np.concatenate([a, a]) for a in half)      # it repeats upward too
    # high water is 16 m over the lowest foot: under it the wall is dark, with a mark for each stand of the tide
    line = 16.0 + .25 * c.noise(3.5, 1, 2.2) + .10 * c.noise(.12, .05, 1.0); damp = smooth(line - c.z, -.4, 2.6); deep = smooth(12.5 - c.z + .5 * c.noise(2.5), 0, 9); fade = damp * .50 + deep * .26
    rgb = rgb * (1 - fade[..., None] * np.array([.86, .82, .88], "f4")); r = r - damp * .16
    for z, much in ((16.05, .8), (14.6, .35), (13.4, .5), (11.7, .3), (9.8, .4), (8.1, .3)):
        d = c.z - z - c.noise(2.6, 1, 2.2) * .07; band = np.exp(-(d / .035) ** 2) * np.clip(.45 + .55 * c.noise(.7), 0, 1) + np.clip(1 + d / .5, 0, 1) * (d < 0) * .18; rgb = T.mix(rgb, rgb * 1.35 + .03, np.clip(band, 0, 1) * much)
    film = smooth(9.5 + 1.6 * c.noise(2.2, .5) + .8 * c.noise(.14, .05, 1.0) - c.z, -1.2, 3.2) * np.clip(.55 + .3 * c.noise(.8, .5), 0, 1); rgb = T.mix(rgb, T.SLIME * (.62 + .10 * c.noise(.3)[..., None]), film * .55); r = r + (.5 - r) * film * .6
    # long runs: soot and rain from the crest, lime from the joints, a little rust
    def runs(z0s, reach, size, much): return c.runs(z0s, reach, size, much)
    soot = np.maximum(runs((23.8,), 6.5, .45, .85), runs((23.7, 21.5), 3.0, .16, .5)); rgb = rgb * (1 - soot[..., None] * .62); r = r - soot * .18
    lime = np.maximum(runs((19.4, 14.0), 2.6, .10, .18), runs((23.4, 17.2), 4.0, .22, -.05)) * smooth(c.z, 6, 13); rgb = T.mix(rgb, np.array([.50, .495, .47], "f4"), lime * .62)
    rust = np.maximum(runs((21.6, 17.2), 2.4, .09, -.18), runs((14.0, 11.0), 1.6, .07, -.1)); rgb = T.mix(rgb, T.RUST * .85, rust * .75)
    rgb = rgb * (1 + .07 * c.noise(7, .5, 2.2) + .04 * c.noise(2.2))[..., None]
    rgb, h, r = T.drowned(c, rgb, h, r, 5.6, 3.0)
    put(T, "far_wall", rgb, c.normal(h, False), r, soaked(c, 4.9), 2)


def tex_steel(T):
    """Plates that the tides wash, 16 x 16 m: the paint is nearly gone, darker and crusted below, runs from every seam."""
    c = T.Canvas(43, 2048, 2048, 16, 16); cloud, blot, grain = c.noise(4), c.noise(.9), c.noise(.12, slope=.7); base = np.array([.150, .152, .150], "f4") * (1 + .10 * cloud + .10 * blot + .06 * grain)[..., None]
    eaten = smooth(c.noise(1.6) * .6 + c.noise(.35) * .45 + c.noise(.09, slope=.7) * .22 + .35 * smooth(9 - c.z, 0, 6), .35, 1.0); rustc = T.mix(np.broadcast_to(T.RUST_DARK * .92, base.shape), T.RUST * (.86 + .14 * c.noise(.2))[..., None], np.clip(.42 + .33 * c.noise(.5), 0, 1))
    rgb = T.mix(base, rustc, eaten * .82); run = c.runs((2.3, 4.7, 7.3, 10.1, 13.8, 15.8), 1.5, .12, .5); rgb = T.mix(rgb, T.RUST_DARK * .7, run * .6); lime = c.runs((4.7, 10.1, 13.8), 1.1, .07, -.1); rgb = T.mix(rgb, np.array([.34, .335, .32], "f4"), lime * .45)
    r = .58 + .16 * eaten - run * .12 + grain * .02; h = eaten * .0016 + grain * .0004; dark = smooth(8.5 + .5 * cloud - c.z, 0, 6); rgb = rgb * (1 - .40 * dark[..., None]); rgb, h, r = T.drowned(c, rgb, h, r, 3.2, 1.3)
    put(T, "far_steel", rgb, c.normal(h, False), r, soaked(c, 2.9), 2)


def tex_side(T):
    """The same for the walls along the sides, 16 x 10 m, stretched from the foot of each to its crest: high water goes over them."""
    c = T.Canvas(45, 2048, 1280, 16, 10); big = T.Canvas(46, 2048, 2048, 16, 16); rgb, h, r = (a[-1280:] for a in T.concrete(big, starts=(2.4, 4.8, 7.2, 9.4), spalls=1.8)); damp = smooth(8.4 + .8 * c.noise(3, .6) + .3 * c.noise(.12, .05, 1.0) - c.z, -1.0, 5.5)
    rgb = rgb * (1 - damp[..., None] * np.array([.52, .49, .54], "f4")); r = r - damp * .14; film = smooth(5.6 + 1.3 * c.noise(2.0, .5) + .6 * c.noise(.14, .05, 1.0) - c.z, -1, 2.6) * np.clip(.55 + .3 * c.noise(.8, .5), 0, 1); rgb = T.mix(rgb, T.SLIME * (.58 + .1 * c.noise(.3)[..., None]), film * .6)
    for z, much in ((8.2, .5), (7.0, .4), (5.7, .45), (4.6, .3)): d = c.z - z - c.noise(2.6, 1, 2.2) * .07; band = np.exp(-(d / .03) ** 2) * np.clip(.45 + .55 * c.noise(.7), 0, 1); rgb = T.mix(rgb, rgb * 1.35 + .03, np.clip(band, 0, 1) * much)
    soot = np.maximum(c.runs((9.7,), 3.6, .40, .85), c.runs((9.7, 7.3), 1.8, .14, .5)); rgb = rgb * (1 - soot[..., None] * .62); lime = c.runs((9.2, 7.2, 4.8), 1.8, .12, .1) * smooth(c.z, 3, 6); rgb = T.mix(rgb, np.array([.47, .465, .44], "f4"), lime * .55); rust = c.runs((9.3, 7.2), 1.8, .08, -.12); rgb = T.mix(rgb, T.RUST * .8, rust * .75)
    rgb = rgb * (1 + .08 * c.noise(5, .6, 2.2))[..., None]; rgb, h, r = T.drowned(c, rgb, h, r, 4.3, 2.2); put(T, "far_side", rgb, c.normal(h, False), r, soaked(c, 3.8), 2)


def tex_grass(T):
    """Coarse winter grass from some way off, 24 x 24 m: tussocks, lying over with the wind, bare earth between."""
    c = T.Canvas(47, 1024, 1024, 24, 24); clump, fine = c.noise(1.1, 1, 1.3), c.noise(.22, 1, .9); lie = c.noise(.5, 2.2, 1.0); t = clump * .5 + fine * .35 + lie * .35; base = T.mix(np.broadcast_to(np.array([.098, .096, .066], "f4"), (1024, 1024, 3)), np.array([.255, .238, .172], "f4"), np.clip(.45 + .28 * t, 0, 1)); base = T.mix(base, np.array([.11, .118, .070], "f4"), np.clip(c.noise(6) * .5, 0, .6)); base = T.mix(base, np.array([.115, .100, .085], "f4"), smooth(c.noise(3.2), 1.1, 1.8) * .8)
    put(T, "far_grass", base, c.normal(t * .05), .86 + .05 * fine)


def tex_town(T):
    """The wall of a house, 16 x 12 m: storeys of 3 m, dark windows, some boarded, plaster that comes off."""
    c = T.Canvas(48, 1024, 768, 16, 12); rgb, h, r = T.concrete(c, False, (3, 6, 9, 11.9)) if False else (np.broadcast_to(np.array([.43, .42, .385], "f4"), (768, 1024, 3)) * (1 + .12 * c.noise(4) + .07 * c.noise(.8) + .05 * c.noise(.15))[..., None], c.noise(.2) * .002, .85 + .03 * c.noise(1)); brick = smooth(c.noise(1.1) + .5 * c.noise(.3), 1.25, 1.7) * .8; low = smooth(c.noise(5) + .3 * c.noise(.7), .3, 1.6); rgb = T.mix(rgb, np.array([.205, .175, .155], "f4") * (1 + .18 * c.noise(.12)[..., None]), brick); run = c.runs((2.6, 5.6, 8.6, 11.8), 1.4, .2, .7); rgb = rgb * (1 - .45 * run[..., None]) * (1 - .22 * low[..., None]); x, z = np.broadcast_to(c.x, (768, 1024)), np.broadcast_to(c.z, (768, 1024))
    for i in range(5):
        for j in range(4):
            cx, cz = 1.6 + 3.2 * i, 1.6 + 3 * j
            if c.rng.uniform() < .12: continue
            w, q = .56, .88; inside = (abs(x - cx) < w) & (abs(z - cz) < q); rim = (abs(x - cx) < w + .12) & (abs(z - cz) < q + .12) & ~inside; rgb = np.where(rim[..., None], rgb * .75 + .12, rgb); kind = c.rng.uniform(); rgb = np.where(inside[..., None], np.array([.012, .013, .014]) if kind < .7 else np.array([.10, .088, .072]) * (1 + .15 * np.sign(np.sin(z * 22)))[..., None], rgb); r = np.where(inside, .35 if kind < .7 else .9, r)
    put(T, "far_town", rgb.astype("f4"), c.normal(h), np.broadcast_to(r, (768, 1024)).astype("f4"))


def tex_roof(T):
    """Slates in courses, 8 x 8 m, moss, some gone."""
    c = T.Canvas(49, 1024, 1024, 8, 8); row = np.floor(c.z / .25).astype(int) % 32; col = np.floor((c.x + (row % 2) * .16) / .32).astype(int) % 25; each = c.rng.standard_normal((32, 25)).astype("f4")[row, col]; edge = np.exp(-(((c.z % .25) - .02) / .02) ** 2); rgb = np.array([.105, .110, .116], "f4") * (1 + .16 * each + .10 * c.noise(2) - .45 * edge)[..., None]; moss = smooth(c.noise(.9) + .4 * c.noise(.12), .55, 1.3); rgb = T.mix(rgb, np.array([.098, .102, .060], "f4"), moss * .7); gone = c.rng.uniform(size=(32, 25))[row, col] < .025; rgb = np.where(gone[..., None], .015, rgb); put(T, "far_roof", rgb.astype("f4"), c.normal(-edge * .008 + each * .001), .55 + .2 * moss)


def tex_hills(T):
    """Three depths of hills, one over the other: fields with hedges, woods and bare tops. The farthest, on top... is the palest."""
    out = []
    for i, (haze, seed) in enumerate(((.22, 50), (.46, 51), (.68, 52))):
        c = T.Canvas(seed, 2048, 256, 2600, 130); warp = c.noise(500, .5) * 26; x, z = c.x + warp, c.z * 2.6 + c.noise(380, .5) * 20; cell = np.floor(x / 118).astype(int) * 7 + np.floor((z + 31 * np.sin(np.floor(x / 118))) / 70).astype(int) * 13; tone = np.random.default_rng(seed).uniform(-1, 1, 997).astype("f4")[cell % 997]; fx, fz = (x / 118) % 1, ((z + 31 * np.sin(np.floor(x / 118))) / 70) % 1; hedge = np.maximum(np.exp(-(np.minimum(fx, 1 - fx) / .030) ** 2), np.exp(-(np.minimum(fz, 1 - fz) / .055) ** 2)) * np.clip(.7 + .5 * c.noise(40), 0, 1)
        base = np.array([.160, .158, .112], "f4") * (1 + .24 * tone + .10 * c.noise(60) + .08 * c.noise(12))[..., None]; wood = smooth(c.noise(210, .7) + .25 * c.noise(30), .35, .7); base = T.mix(base, np.array([.070, .068, .058], "f4") * (1 + .3 * c.noise(9))[..., None], np.maximum(hedge * .8, wood * .85)); base = T.mix(base, np.array([.150, .130, .105], "f4") * (1 + .15 * c.noise(25))[..., None], smooth(c.z, 85, 125) * .7); out.append(T.mix(base, np.array([.40, .415, .43], "f4"), np.full(tone.shape, haze, "f4")))
    rgb = np.concatenate(out[::-1][::1]); rgb = np.concatenate([out[2], out[1], out[0]]); n = np.zeros(rgb.shape, "f4") + np.array([.5, .5, 1], "f4"); put(T, "far_hills", rgb, n, np.full(rgb.shape[:2], .92, "f4"))


def tex_flats(T):
    """The flats beyond the walls as one picture, 580 x 1890 m, u away from the map: banks of sand, mud, creeks that branch, pools."""
    c = T.Canvas(53, 1024, 3328, 580, 1890); sand = np.array([.205, .195, .172], "f4"); mud = np.array([.110, .105, .092], "f4"); wet = np.array([.045, .046, .043], "f4"); big = c.noise(260); rgb = T.mix(np.broadcast_to(mud, (3328, 1024, 3)), sand, smooth(big * .6 + c.noise(60) * .4 + c.noise(14) * .15, -.7, .8)); ribs = np.sin((c.z + 9 * c.noise(70) + 3 * c.noise(20)) / 7.5 * math.tau); rgb = rgb * (1 + .10 * ribs * smooth(big, -.4, .6) + .07 * c.noise(3))[..., None]
    warp = 60 * c.noise(300, 1, 2.2) + 14 * c.noise(60, 1, 2.0); main = np.abs(c.x - 250 - 95 * np.sin(c.z / 310) - warp * .8) / 11; second = np.abs(c.x - 90 - 40 * np.sin(c.z / 170 + 2) - warp * .5) / 5 + 3 * smooth(np.abs(c.z - 700), 300, 700); near = np.exp(-(np.minimum(main * 11, second * 5) / 75) ** 2); vein = np.abs(c.noise(110, 1, 2.0) + .22 * c.noise(26, 1, 1.8)) / (.05 + .05 * near); vein2 = np.abs(c.noise(48, 1, 2.0)) / .055 + 3 * (1 - near); d = np.minimum(np.minimum(main, second), np.minimum(vein + 1.2 * (1 - near), vein2)); water = smooth(1.0 - d, 0, .5); bankc = smooth(2.4 - d, 0, 1.4); pool = smooth(c.noise(26, .6, 1.8) + .5 * c.noise(200), 1.0, 1.25)
    rgb = T.mix(rgb, mud * .8, bankc * .75); lie = np.maximum(water, pool); rgb = T.mix(rgb, wet, lie * .92); h = -bankc * .9 - water * .5 + .06 * ribs + .10 * c.noise(6); put(T, "far_flats", rgb, c.normal(h * (1 - lie)), .62 - .16 * bankc - (.62 - .10 - .16 * bankc) * lie + .02 * c.noise(4) * (1 - lie))


def tex_sea(T):
    """Grey water with a short chop, 48 x 48 m."""
    c = T.Canvas(54, 1024, 1024, 48, 48); w = 0
    for i in range(46): a = c.rng.normal(.5, .55); n = c.rng.integers(5, 34); kx, kz = round(n * math.cos(a)), round(n * math.sin(a)); w = w + np.sin((c.x * kx + c.z * kz) / 48 * math.tau + c.rng.uniform(0, 6.28) + .8 * c.noise(9)) / max(6, math.hypot(kx, kz)) * 1.0
    foam = smooth(w / w.std() + .5 * c.noise(.6), 2.3, 3.2) * smooth(c.noise(10), .2, 1); rgb = T.mix(np.broadcast_to(np.array([.040, .050, .052], "f4"), (1024, 1024, 3)) * (1 + .15 * c.noise(12))[..., None], np.array([.40, .42, .42], "f4"), foam * .8); put(T, "far_sea", rgb, c.normal(w * .26), .16 + .5 * foam)


TEXTURES = dict(wall=tex_wall, steel=tex_steel, side=tex_side, grass=tex_grass, town=tex_town, roof=tex_roof, hills=tex_hills, flats=tex_flats, sea=tex_sea)
def textures(names=None):
    import textures as T
    T.OUT = GAME / "assets/textures/env"
    for n in names or TEXTURES: TEXTURES[n](T)


# --- In the map -----------------------------------------------------------------------------------------------------------------
def shots(s):
    import flats as F
    def at(name, px, pz, qx, qz, up=1.7, to=1.7, fov=60, minute=9): a, b = F.W(px, pz), F.W(qx, qz); s.shot(name, (a[0], F.G(*a) + up, a[1]), (b[0], (F.G(*b) if abs(b[0]) < 450 and abs(b[1]) < 450 else 0) + to, b[1]), fov, minute)
    at("trees", 500, 120, 535, -10, up=2.5, to=23, fov=28, minute=9); at("port", 330, 150, 170, 0, up=1.7, to=24, fov=40, minute=9); at("town", 700, 330, 640, 0, up=1.7, to=26, fov=40, minute=9); at("wall near", 24, 474, 6, 462, to=3, minute=9); at("breach near", 868, 520, 893, 500, to=3, minute=9); at("bank near", 250, 30, 235, 4, to=5, minute=9); at("east wall", 846, 560, 892, 640, to=4, minute=9); at("over the west wall", 150, 520, -200, 480, up=16, to=0, minute=9); at("crest", 640, 740, 560, 890, up=14, to=14, minute=9)
def place(s):
    for n in MODELS: s.props.append(dict(model=f"models/env/{n}.glb", at=[0.0, 0.0, 0.0], yaw=0.0))
    shots(s)


if __name__ == "__main__":
    a = sys.argv[1:]
    if "textures" in a: textures([x for x in a if x in TEXTURES])
    if a != ["textures"]: build([x for x in a if x in MODELS])
