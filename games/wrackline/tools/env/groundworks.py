"""What the works left on the open flats: mooring blocks, caissons that were floated out and sunk, sheet pile, culverts, the road's edges.
Few pieces with a use, low enough to leave the horizon alone. The looks draw round their own foot, with the ground at y = 0."""
import math
import numpy as np
import dress as D
import castings
import hulks as K
from kit import unit
from pieces import spin


def hang(m, x0, x1, z0, z1, h, thick=4.0, near=True, seed=0):
    """Weed on the four sides of a block: from about two thirds of its height down, ragged along its upper rim."""
    r = m.rng; spots = []
    for (ax, az), (bx, bz), n in (((x0, z0), (x1, z0), (0, 0, -1)), ((x1, z0), (x1, z1), (1, 0, 0)), ((x1, z1), (x0, z1), (0, 0, 1)), ((x0, z1), (x0, z0), (-1, 0, 0))):
        L = math.hypot(bx - ax, bz - az); ph = r.uniform(0, 6.28); k = int(L * thick * .18)
        for i in range(k): f = r.uniform(0, 1); rim = h * (.56 + .16 * math.sin(f * L * 1.9 + ph) + .08 * math.sin(f * L * 4.7 + ph)); y = rim * r.uniform(.45, 1.0); spots.append(((ax + (bx - ax) * f, y, az + (bz - az) * f), n, .35 + .4 * (1 - y / h)))
    K.skirt(m, spots, (.45, 1.05), near=near)


def eye(m, x, y, z, r=.19, yaw=0):
    """A mooring eye: a bar bent over, on a plate with four bolts."""
    m.push(x, y, z, yaw); m.box((-.30, -.02, -.17), (.30, .035, .17), .0, "steel", near=True, skip="bns"); m.tube([(-r, .02, 0), (-r * .9, r * 1.2, 0), (0, r * 1.75, 0), (r * .9, r * 1.2, 0), (r, .02, 0)], .058, 3, "steel", True); m.pop()


def bars(m, x, y, z, n, wide):
    """Bent bars that stand out of a broken wall."""
    for i in range(n): p = np.array([x + wide * ((i + m.rng.uniform(.2, .8)) / n - .5), y, z]); l = m.rng.uniform(.4, .95); d = unit(np.array([0, 1, 0]) + m.rng.uniform(-.3, .3, 3)); m.tube([p, p + d * l * .6, p + d * l * .9 + (m.rng.uniform(-.2, .2), -.1, m.rng.uniform(-.2, .2))], .016, 3, "steel", True)


def chain(m, path, size=.42, r=.045):
    """Links on the ground, seen from near: six corners each, every other one on its edge."""
    P = np.asarray(path, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; n = int(d[-1] / (size * .74)); at = lambda u: np.array([np.interp(u, d, P[:, k]) for k in range(3)])
    for i in range(n):
        u = (i + .5) * d[-1] / n; c = at(u); t = unit(at(u + .1) - at(u - .1)); a = unit(np.cross(t, (0, 1, 0) if abs(t[1]) < .95 else (1, 0, 0))); w = a if i % 2 else np.cross(t, a)
        m.tube([c + t * size / 2 * j + w * size * .32 * v for j, v in ((-1, 0), (-.6, 1), (.6, 1), (1, 0), (.6, -1), (-.6, -1))], r, 3, "steel", True, closed=True)


@D.look("clump")
def clump(m, lo, hi, q):
    """A mooring block as it was lowered: battered sides, a cut rim, an eye on top. A high one is two of them, set down askew."""
    g = np.random.default_rng(q["seed"]); H = hi[1]; n = 2 if H > 1.8 else 1; h = H / n; a, b = hi[0], hi[2]; y = 0.0
    for i in range(n):
        spin(m, 0 if not i else g.uniform(-.16, .16), y, 0 if not i else g.uniform(-.12, .12), g.uniform(-5, 5) if i else 0, g.uniform(-1.6, 1.6) * (1 - .5 * i), g.uniform(-1.8, 1.8)); k = .14; bot = -.45 if not i else 0.02; a2, b2 = a - (.0 if not i else .12), b - (.0 if not i else .10)
        rings = [(1.0, bot), (.955, h - k), (.955 - k / a, h)]; P = [[(sx * a2 * f - math.copysign(.10, sx) * cx, yy, sz * b2 * f - math.copysign(.10, sz) * cz) for sx, sz, cx, cz in ((-1, -1, 1, 0), (1, -1, 1, 0), (1, -1, 0, 1), (1, 1, 0, 1), (1, 1, 1, 0), (-1, 1, 1, 0), (-1, 1, 0, 1), (-1, -1, 0, 1))] for f, yy in rings]
        for A, B in zip(P, P[1:]):
            for j in range(8):
                e = (j + 1) % 8; c = np.add(A[j], A[e]) / 2; m.face([A[j], A[e], B[e], B[j]], (c[0] / a, .35, c[2] / b), base=-y, style="block")
        m.face(P[-1], (0, 1, 0), "cast"); m.face(P[0], (0, -1, 0), style="clean") if i else None
        # The chain's fairlead sits flush with the battered face, even on a tilted block.
        side = 1 if (q["seed"] + i) % 2 else -1
        slope = .045*b2 / (h-k-bot)
        spin(m, 0, bot, side*b2, 0 if side == 1 else 180, -math.degrees(math.atan(slope)))
        yc = h*.55 - bot
        castings.plate(m, 0, yc, .66, .31, -.015, .037, cut=.075)
        castings.strip(m, 0, yc, .37, .14, .035, .044, "seal")
        for x in (-.25, .25): castings.tie(m, x, yc, .037)
        m.tube([(-.17, yc, .035), (-.13, yc, .106), (.13, yc, .106), (.17, yc, .035)], .033, 5, "steel", True)
        m.pop()
        if i == n - 1 and (H > 1.8 or q["seed"] % 2): eye(m, g.uniform(-.1, .1), h, 0, .19, g.uniform(0, 180))
        m.pop(); y += h
    hang(m, -a, a, -b, b, min(H, 1.35), 2.8)
    if q.get("line"):                                                # a ring by its near corner, and the wire that is still made fast to it
        x, z, r = a - 1.35, b - 1.05, .30; m.push(x, H - .01, z, 62); m.box((-.55, -.02, -.34), (.55, .05, .34), .02, "frame", skip="b"); m.tube([(r * math.sin(t), .05 + r * (1 - math.cos(t)) * .98, 0) for t in np.linspace(.35, math.tau - .35, 11)], .075, 7, "frame", True)
        for u in (-.42, .42): m.tube([(u, .04, 0), (u, .11, 0)], .06, 6, "frame", True)
        m.pop(); e = [(x, H + .24, z), (x - .5, H + .10, z - .16), (x - 1.3, H + .035, z - .42), (0, H + .03, -.15), (-a * .6, H + .03, -.5), (-a + .08, H + .035, -.72), (-a - .12, H - .14, -.8), (-a - .32, .35, -.95), (-a - 1.1, .06, -1.2), (-a - 3.0, .02, -1.0), (-a - 6.0, -.12, -1.9)]; m.tube(e, .038, 6, "cable")
    if q.get("chain"):
        t = g.uniform(0, 6.28); c, s_ = math.cos(t), math.sin(t); e = min(a / max(abs(c), .01), b / max(abs(s_), .01)); f = q["chain"]
        chain(m, [(0, H + .3, 0), (c * e * .7, H + .09, s_ * e * .7), (c * (e + .12), H - .12, s_ * (e + .12)), (c * (e + .22), .45, s_ * (e + .22)), (c * (e + .5), .09, s_ * (e + .5)), (c * (e + 1.6) - s_ * .5, .06, s_ * (e + 1.6) + c * .5), (c * (e + f), .02, s_ * (e + f))], .42, .045)


@D.look("caisson")
def caisson(m, lo, hi, q):
    """A caisson, floated out and sunk where the works wanted it: a long low box in bays, a rim that stands out, a sealed hatch. One bay is broken."""
    g = np.random.default_rng(q["seed"]); L, W, H = hi[0], hi[2], hi[1]; n = max(2, round(2 * L / 2.5)); us = np.linspace(-L, L, n + 1); bad = q["seed"] % (3 * n); spin(m, 0, 0, 0, 0, g.uniform(-.8, .8), g.uniform(-.8, .8)); top = H - .02
    o = [(-W + .10, -.4), (-W + .10, .18), (-W + .16, H - .34), (W - .16, H - .34), (W - .10, .18), (W - .10, -.4)]
    for a, b in ((0, bad), (bad + 1, n)) if bad < n else ((0, n),):                                # the whole length before and behind the broken bay
        if b <= a: continue
        m.prism(o, "x", us[a] + .012, us[b] - .012, base=0, style="block"); m.prism([(-W, H - .36), (-W, top - .07), (-W + .07, top), (W - .07, top), (W, top - .07), (W, H - .36)], "x", us[a] + .012, us[b] - .012, base=0, style="block")
        for i in range(a, b):
            u = us[i] + .5
            for sg in (-1, 1) if i % 2 == a % 2 else (): m.box((u - .15, .2, sg * (W - .09) - .05), (u + .15, H - .36, sg * (W - .09) + .05), 0, base=0, style="block", skip="bts" if sg < 0 else "btn")
            if i > a: x = us[i]; m.face([(x - .014, top + .005, -W), (x + .014, top + .005, -W), (x + .014, top + .005, W), (x - .014, top + .005, W)], (0, 1, 0), "seal", near=True); [m.face([(x - .014, H - .38, sg * (W + .005)), (x + .014, H - .38, sg * (W + .005)), (x + .014, top, sg * (W + .005)), (x - .014, top, sg * (W + .005))], (0, 0, sg), "seal", near=True) for sg in (-1, 1)]
            u = (us[i] + us[i + 1]) / 2
            if i % 2 == g.integers(2): m.box((u - .42, top - .01, -.42), (u + .42, top + .06, .42), .0, "steel")
            elif i == 0: eye(m, u, top, g.choice((-1, 1)) * W * .5, .14, 90)
    if bad < n:                                                      # broken in: a stump of its walls, bars over it
        e = .012; u0, u1 = us[bad], us[bad + 1]; t = H - .34 - g.uniform(.05, .3, 6)
        for sg in (-1, 1): D_ = [(u0 + e, -.4, sg * (W - .12)), (u1 - e, -.4, sg * (W - .12)), (u1 - e, t[1], sg * (W - .14)), ((u0 + u1) / 2, t[2] - .2, sg * (W - .14)), (u0 + e, t[0], sg * (W - .14))]; m.face(D_, (0, 0, sg), base=0, style="block"); m.face([(p[0], p[1], p[2] - sg * .3) for p in D_], (0, 0, -sg), base=0, style="block"); [m.face([a, b, (b[0], b[1], b[2] - sg * .3), (a[0], a[1], a[2] - sg * .3)], (0, 1, 0), style="clean") for a, b in ((D_[2], D_[3]), (D_[3], D_[4]))]; bars(m, (u0 + u1) / 2, t[2] - .25, sg * (W - .3), 3, (u1 - u0) * .8)
        m.face([(u0, .5, -W + .3), (u1, .42, -W + .3), (u1, .46, W - .3), (u0, .55, W - .3)], (0, 1, 0), "drift"); m.face([(u0 + e, .3, -W + .2), (u0 + e, .3, W - .2), (u0 + e, H - .35, W - .2), (u0 + e, H - .35, -W + .2)], (1, 0, 0), base=0, style="block"); m.face([(u1 - e, .3, -W + .2), (u1 - e, .3, W - .2), (u1 - e, H - .35, W - .2), (u1 - e, H - .35, -W + .2)], (-1, 0, 0), base=0, style="block")
    m.pop(); hang(m, -L, L, -W, W, H, 1.1)


@D.look("sheetpile")
def groyne(m, lo, hi, q):
    """A length of the works' older sea defence: cast panels side by side in a common foot, each with a cap that stands out and a waist
    drawn in. The sea has pushed them out of line, one broke off."""
    g = np.random.default_rng(q["seed"]); L, W, H = hi[0], hi[2], hi[1]; n = max(2, round(2 * L / 1.75)); us = np.linspace(-L, L, n + 1); spin(m, 0, 0, 0, 0, g.uniform(-1.6, 1.6), 0); bad = int(g.integers(3 * n)) if H > 1 else -1
    foot = min(.34, H - .02); m.prism([(-W, -.45), (-W, foot - .10), (-W + .12, foot), (W - .12, foot), (W, foot - .10), (W, -.45)], "x", -L, L, base=0, style="block")
    if H < 1: m.pop(); return hang(m, -L, L, -W, W, H, 1.2)
    for i in range(n):
        a, b = us[i] + .022, us[i + 1] - .022; h = H - (0 if i == n // 2 else abs(g.normal(0, .035))); z = g.normal(0, .014); w = W * .62; c = W - .05
        if i == bad:                                                  # broken off over its foot: a ragged stump, its bars bent over
            t = [foot + g.uniform(.12, .5) for _ in range(4)]; xs = np.linspace(a, b, 4)
            for sg in (-1, 1): m.face([(a, foot - .02, sg * w), (b, foot - .02, sg * w)] + [(x, y, sg * w) for x, y in zip(xs[::-1], t[::-1])], (0, 0, sg), base=0, style="block")
            for k in range(3): m.face([(xs[k], t[k], -w), (xs[k + 1], t[k + 1], -w), (xs[k + 1], t[k + 1], w), (xs[k], t[k], w)], (0, 1, 0), style="clean")
            for x, y, d in ((a, t[0], -1), (b, t[-1], 1)): m.face([(x, foot - .02, -w), (x, foot - .02, w), (x, y, w), (x, y, -w)], (d, 0, 0), base=0, style="block")
            bars(m, (a + b) / 2, min(t) - .04, 0, 4, (b - a) * .8); continue
        m.prism([(-w - .10 + z, foot - .03), (-w + z, foot + .16), (-w + z, h - .42), (-c + z, h - .27), (-c + z, h - .06), (-c + .06 + z, h), (c - .06 + z, h), (c + z, h - .06), (c + z, h - .27), (w + z, h - .42), (w + z, foot + .16), (w + .10 + z, foot - .03)], "x", a, b, base=0, style="block")
        if H > 2 and i % 2 == 0:                                      # where the panel was lifted by: two sockets
            for sg in (-1, 1): m.lathe(((a + b) / 2, h - .95, sg * (w - .012) + z), "z", [(sg * .03, .13), (sg * .03, .085), (-sg * .03, .085)], 8, "steel", True); m.face([((a + b) / 2 + .085 * math.cos(t), h - .95 + .085 * math.sin(t), sg * (w + .002) + z) for t in np.arange(6) * math.tau / 6], (0, 0, sg), "seal", near=True)
    m.pop(); hang(m, -L, L, -W, W, min(H, 1.5), 1.5)


@D.look("headwall")
def headwall(m, lo, hi, q):
    """The end of a culvert: a low cast wall beside the road with the pipe's mouth in it, looking to its -Z."""
    L, W, H = hi[0], hi[2], hi[1]; m.box((-L, -.6, -W), (L, H - .18, W), .05, base=0); m.box((-L - .08, H - .2, -W - .08), (L + .08, H, W + .08), .06, base=0, skip="")
    for sg in (-1, 1): m.prism([(-W - 1.7, -.5), (-W + .02, -.5), (-W + .02, H - .22), (-W - 1.7, .28)], "x", sg * L - .16, sg * L + .16, base=0, style="block")
    y = .28; m.lathe((0, y, -W), "z", [(-.18, .36), (-.18, .5), (.02, .56), (.03, .6)], 16, "cast"); m.lathe((0, y, -W), "z", [(-.17, .37), (.02, .37)], 16, "seal"); m.lathe((0, y, -W + .0), "z", [(-.015, 0), (-.015, .40)], 16, "seal")
    hang(m, -L, L, -W, W, H, 3)


# --- The road ------------------------------------------------------------------------------------------------------------------
SOFT = dict(road=("soft_road", "road"), deep=("soft_track", "road"), sand=("soft_sand", "sand"))      # the picture with the alpha, and whose grain it has


def soft_textures(folder):
    """The road, a pair of wheel tracks and a tongue of drained sand as pictures whose alpha ends them raggedly in the land: 8 x 8 m, along v, the tracks 1.15 m to each side."""
    from PIL import Image
    from scipy.ndimage import gaussian_filter
    n = 1024; rgb = np.asarray(Image.open(folder / "road.jpg").convert("RGB").resize((n, n), Image.LANCZOS)); g = np.random.default_rng(5)
    def noise(px): a = gaussian_filter(g.normal(size=(n, n)), px, mode="wrap"); return a / a.std()
    smooth = lambda x: (lambda q: q * q * (3 - 2 * q))(np.clip(x, 0, 1)); x = np.abs((np.arange(n) + .5) / n * 8 - 4)[None]; rag = .30 * noise(60) + .16 * noise(16) + .10 * noise(5) + .05 * noise(1.6)
    road = smooth((3.05 + rag - x) / .95); rut = smooth(1.25 - np.abs(x - 1.15 - .05 * noise(40)) / (.34 + .06 * noise(24))) * smooth(.62 + .45 * noise(50) + .2 * noise(9))
    worn = np.exp(-((x - 1.15) / .34) ** 2) * smooth(.75 + .35 * noise(70)); crown = np.exp(-(x / .55) ** 2) + .7 * np.exp(-((x - 2.1) / .4) ** 2); rgb = np.clip(rgb * (1 - .30 * worn + .16 * crown)[..., None], 0, 255).astype(np.uint8)
    grey = np.clip(rgb * .95, 0, 255).astype(np.uint8)
    sand = np.asarray(Image.open(folder / "sand.jpg").convert("RGB").resize((n, n), Image.LANCZOS)); bank = smooth((3.0 + 1.6 * rag - x) / 1.5) * smooth(.80 + .30 * noise(45) + .12 * noise(7))
    for name, c, a in (("soft_sand", np.clip(sand * 1.10, 0, 255).astype(np.uint8), .90 * bank), ("soft_road", rgb, .97 * road), ("soft_track", grey, .58 * rut)): Image.fromarray(np.dstack([c, np.round(a * 255).astype(np.uint8)]), "RGBA").save(folder / f"{name}.png", optimize=True)


def soft_look(m):
    """Lets the parts called road, deep and sand be blended with the land under them."""
    old = m.look
    def look(name, tex):
        if name not in SOFT: return old(name, tex)
        return dict(name=name, alphaMode="BLEND", pbrMetallicRoughness=dict(baseColorFactor=[1, 1, 1, .995], baseColorTexture=tex(SOFT[name][0] + ".png"), metallicRoughnessTexture=tex(SOFT[name][1] + "_mr.jpg"), metallicFactor=0, roughnessFactor=1), normalTexture=tex(SOFT[name][1] + "_n.jpg"))
    m.look = look


def strip(m, line, G, mat, across, up, free=lambda x, z: True, step=1.8, wide=lambda f: 1.0):
    """A strip of packed ground along a line of points (local x, z), as wide as its picture says: `across` metres to each side, `up` over the land."""
    d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]; n = max(4, int(d[-1] / step)); u = np.linspace(0, d[-1], n + 1); L = np.stack([np.interp(u, d, line[:, k]) for k in (0, 1)], 1); T = np.gradient(L, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); S = np.stack([-T[:, 1], T[:, 0]], 1)
    P = np.zeros((n + 1, len(across), 3)); ok = [free(*q) for q in L]
    for i in range(n + 1):
        for j, (x, h) in enumerate(zip(across, up)): a, b = L[i] + S[i] * x * wide(i / n); P[i, j] = a, G(a, b) + h, b
    N = K.norm(np.cross(np.gradient(P, axis=0), np.gradient(P, axis=1))); N *= np.where(N[..., 1:2] < 0, -1, 1); a = K.Pile()
    for i in range(n):
        if ok[i] and ok[i + 1]:
            for j in range(len(across) - 1): c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; a.add([P[e] for e in c], np.stack([N[e] for e in c]), [((4 + across[e[1]]) / 8, u[e[0]] / 8) for e in c])
    K.split(m, a, mat, 48)


def road(m, line, G, free):
    """The cart road between the works: packed ground with two worn tracks, a hand higher than the flats."""
    strip(m, line, G, "road", (-3.9, -2.4, -1.6, -1.15, -.7, .7, 1.15, 1.6, 2.4, 3.9), (.035, .07, .085, .045, .075, .075, .045, .085, .07, .035), free, 2.4)


def track(m, line, G):
    """What two wheels leave in wet sand."""
    strip(m, line, G, "deep", (-1.75, 0, 1.75), (.045,) * 3)


def tongue(m, line, G, wide=lambda f: 1.0, free=lambda x, z: True):
    """Drained sand that has lost its shine, along a line: a bank of a creek, or the back of a bar. What is wet beside it reads as water."""
    strip(m, line, G, "sand", (-3.9, -1.9, 0, 1.9, 3.9), (.035, .06, .07, .06, .035), free, 3.0, wide)
