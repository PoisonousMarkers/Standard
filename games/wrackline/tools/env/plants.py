"""What grows and lies on the open flats, as models: python plants.py [textures] [models]    (NumPy, Pillow)

plant_growth.glb has every kind in three variants and four levels, as parts called "<kind>_<variant><level>", all out of one
picture (plant.png: a field for each kind of blade, leaf, shell; v runs from the root to the tip). src/FlatsGrowth.cpp draws them
by the thousand where `growth.py` put them. plant_boulder_<a..h>.glb are ordinary props: rock with a skirt of wrack.
Blades have both sides as triangles, because the game draws only fronts, and normals that lean to the sky, or grass flickers.
"""
import json, math, struct, sys
from pathlib import Path
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

GAME = Path(__file__).resolve().parents[2]
OUT, TEX = GAME / "assets/models/env", GAME / "assets/textures/env"
unit = lambda v: np.asarray(v, float) / max(np.linalg.norm(v), 1e-9)

# --- The picture ------------------------------------------------------------------------------------------------------------
W, H, FW, FH = 1024, 1024, 128, 256
hexa = lambda s: np.array([int(s[i:i + 2], 16) for i in (0, 2, 4)], float) / 255
# field: (column, row), then colours from the root to the tip, how much its streaks differ, roughness
FIELDS = dict(straw=((0, 0), ("29251d", "544a36", "7c7052", "938566"), .22, .85), olive=((1, 0), ("24231b", "40402d", "5b5a40", "7a7152"), .20, .80), reed=((2, 0), ("3b3730", "605a4f", "77715f", "807a6a"), .20, .80), plume=((3, 0), ("463d36", "5d514a", "72665c", "877b6e"), .30, .95),
              marram=((4, 0), ("302b20", "615b45", "7c795e", "968a6c"), .20, .80), glass=((5, 0), ("39322a", "4b3a33", "573d3b", "67504a"), .24, .60), leaf=((6, 0), ("2e2f28", "494b40", "67675a", "797565"), .20, .70), lavender=((7, 0), ("4a3d2e", "6d5b48", "857365", "948078"), .26, .92),
              eel=((0, 1), ("1c1b14", "29271a", "343020", "3e3725"), .30, .38), wrack=((1, 1), ("1a1910", "2a2717", "3a341f", "4c4229"), .24, .40), litter=((2, 1), ("3a3123", "5d4f38", "7d6c4c", "8a7854"), .30, .90), twig=((3, 1), ("1f1b14", "332c21", "453c2d", "4d4433"), .30, .95),
              shell=((4, 1), ("6b655d", "827b70", "938c80", "9a9385"), .16, .60), pebble=((5, 1), ("22231f", "32332f", "41423f", "4a4b47"), .42, .74), pale=((6, 1), ("2a2a25", "3c3d38", "4e4f4a", "585952"), .40, .78), warm=((7, 1), ("25231e", "35322b", "444038", "4d4840"), .42, .74))
CARPET = (0, 512, 512, 512)                                           # x, y, w, h: mussels side by side, 1.5 m across


def noise(g, h, w, s): a = gaussian_filter(g.normal(size=(h, w)), s, mode="wrap"); return a / max(a.std(), 1e-9)


def picture():
    g = np.random.default_rng(5); C, R = np.zeros((H, W, 3)), np.full((H, W), .8)
    for name, ((i, j), cols, vary, rough) in FIELDS.items():
        cols = np.array([hexa(c) for c in cols]); t = np.linspace(1, 0, FH)[:, None] * np.ones((1, FW)); T = np.linspace(0, 1, len(cols)); t = t + .06 * noise(g, FH, FW, (30, 2.5)); c = np.stack([np.interp(t, T, cols[:, k]) for k in range(3)], -1)
        streak = noise(g, FH, FW, (60, 1.6)) * .6 + noise(g, FH, FW, (14, .9)) * .4; blot = noise(g, FH, FW, 5)
        if name in ("shell", "pebble", "pale", "warm"): streak = noise(g, FH, FW, 9) * .7 + noise(g, FH, FW, 1.2) * .5
        c = c * (1 + vary * .55 * streak + .05 * blot)[..., None]; warm = noise(g, FH, FW, (40, 7)) * .045; c = c * np.stack([1 + warm, np.ones_like(warm), 1 - 1.4 * warm], -1)
        if name in ("straw", "olive", "marram", "reed"): m = np.clip(noise(g, FH, FW, (9, 2.2)) - 1.3, 0, 1)[..., None]; c = c * (1 - .45 * m)      # spots of rot
        if name == "wrack":                                          # bladders, in pairs beside a rib
            yy, xx = np.mgrid[:FH, :FW]
            for _ in range(60): x, y, r = g.uniform(0, FW), g.uniform(0, FH * .8), g.uniform(3, 6); d = np.hypot((xx - x), (yy - y) * .7) / r; k = np.clip(1 - d * d, 0, 1)[..., None]; c = c * (1 - k) + k * np.array((.46, .37, .17)) * (1.25 - .6 * d[..., None])
        C[j * FH:(j + 1) * FH, i * FW:(i + 1) * FW] = c; R[j * FH:(j + 1) * FH, i * FW:(i + 1) * FW] = rough
    # mussels: ellipses with a point, blue-black, a pale worn beak, over dark mud with threads and barnacles
    x0, y0, w, h = CARPET; c = np.array((.33, .305, .26)) * (1 + .22 * noise(g, h, w, 3))[..., None]; yy, xx = np.mgrid[:h, :w]
    bare = noise(g, h, w, 34)                                            # where the mud lies open between them
    for n in range(2600):
        x, y, a, L = g.uniform(0, w), g.uniform(0, h), g.uniform(0, 6.28), g.uniform(8, 14)
        if bare[int(y), int(x)] > .95: continue
        B = L * g.uniform(.42, .54); dx, dy = (xx[:28, :28] - 14), (yy[:28, :28] - 14); u, v = dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)
        d = np.hypot(u / L, v / (B * np.clip(.75 + .45 * u / L, .3, 1.2))); k = np.clip((1 - d) * 5, 0, 1)[..., None]; tone = g.uniform(.7, 1.25); base = np.array((.30, .31, .34)) if g.random() < .66 else np.array((.38, .345, .29)); s = base * tone * (.55 + .75 * np.clip(1 - d, 0, 1) + .25 * np.sin(d * 14) * .3)[..., None]
        s = s + np.clip(-u / L - .55, 0, 1)[..., None] * 1.1 * np.array((.46, .44, .41)); s = s * (1 - .45 * np.clip(v / B, 0, 1))[..., None]; X, Y = (np.arange(28) - 14 + int(x)) % w, (np.arange(28) - 14 + int(y)) % h; ii = np.ix_(Y, X); c[ii] = c[ii] * (1 - k) + s * k
    for n in range(900): x, y, r = g.uniform(3, w - 4), g.uniform(3, h - 4), g.uniform(.8, 2.4); m = np.hypot(xx - x, yy - y) < r; c[m] = np.array((.56, .54, .49)) * g.uniform(.7, 1.1)
    C[y0:y0 + h, x0:x0 + w] = c; R[y0:y0 + h, x0:x0 + w] = .42
    C = np.clip(C, 0, 1); Image.fromarray((C * 255).astype(np.uint8)).save(TEX / "plant.png", optimize=True)
    Image.fromarray((np.stack([np.zeros_like(R), R, np.zeros_like(R)], -1) * 255).astype(np.uint8)[::8, ::8]).save(TEX / "plant_mr.png", optimize=True)


def rock_picture():
    """Granite, 3 m wide. The lower half goes by height (.3 m under the ground to 2.7 over it): slime and wrack stain, a rim of barnacles,
    rain streaks, clean stone; the upper half is stone seen from above."""
    g = np.random.default_rng(8); w, h = 1024, 2048; px = w / 3
    n = lambda s, seed: (lambda a: a / a.std())(gaussian_filter(np.random.default_rng(seed).normal(size=(h, w)), s, mode="wrap"))
    big, mid, fine, grain = n(120, 1), n(28, 2), n(6, 3), n(1.1, 4); H_ = .9 * mid + .5 * fine
    c = np.array((.395, .385, .365)) * (1 + .06 * big + .06 * mid + .05 * fine)[..., None]; q = n(1.6, 5); c = np.where((q > 1.1)[..., None], c * 1.28, c); c = np.where((n(1.5, 6) > 1.35)[..., None], c * .52, c); pink = np.clip(n(2.2, 7) - 1.1, 0, 1)[..., None]; c = c * (1 - pink) + pink * np.array((.46, .375, .335))
    for k in range(9):                                               # cracks and veins
        x, y, a = g.uniform(0, w), g.uniform(0, h), g.uniform(0, 3.14); L = int(g.uniform(300, 900)); t = np.arange(L); wob = np.cumsum(g.normal(0, .06, L)); X = (x + np.cumsum(np.cos(a + wob))).astype(int); Y = (y + np.cumsum(np.sin(a + wob))).astype(int); m = np.zeros((h, w)); m[Y % h, X % w] = 1; m = np.clip(gaussian_filter(m, 1.3, mode="wrap") * 4, 0, 1); H_ = H_ - 2.2 * m; c = c * (1 - .55 * m)[..., None]
    up = np.linspace(3, 0, h // 2)[:, None] - .3; up = np.vstack([np.full((h // 2, 1), 9.0), up]) * np.ones((1, w)); e = up + .10 * big + .07 * mid + .03 * fine
    lichen = np.clip(n(16, 9) + .4 * fine - 1.35, 0, .7)[..., None] * (up > 1.2)[..., None]; c = c * (1 - .5 * lichen) + .5 * lichen * np.array((.50, .50, .44))
    streaks = np.vstack([np.zeros((h // 2, w)), gaussian_filter(g.normal(size=(h // 2, w)), (90, 5), mode="wrap")]); streaks /= streaks[h // 2:].std(); c = c * (1 - .10 * np.clip(streaks, 0, 2) * (up < 8))[..., None]
    s = lambda a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((e - a) / (b - a), 0, 1))
    slime = (1 - s(.45, 1.05))[..., None]; c = c * (1 - .80 * slime) + .80 * slime * np.array((.125, .125, .075)) * (1 + .22 * fine)[..., None]; damp = (1 - s(.9, 1.7))[..., None]; c = c * (1 - .28 * damp)
    B = np.zeros((h, w)); band = (np.exp(-((e - .82) / .24) ** 2) * np.clip(.5 + .8 * n(20, 11), 0, 1.4)); pts = g.uniform(0, 1, (60000, 3)); yy, xx = np.mgrid[-5:6, -5:6]
    for a, b, k in pts:
        x, y = int(a * w), int(h // 2 + b * h / 2) % h
        if k > band[y, x] * .75 or y < h // 2 + 6 or y > h - 7: continue
        r = 1.6 + 2.6 * (k * 7.3 % 1); d = np.hypot(xx, yy) / r; f = np.clip(1 - d, 0, 1) * (1 - 1.3 * (d < .28)); X = (x + np.arange(-5, 6)) % w; ii = np.ix_(y + np.arange(-5, 6), X); B[ii] = np.maximum(B[ii], f)
    m = np.clip(B * 2.4, 0, 1)[..., None]; c = c * (1 - m) + m * np.array((.50, .48, .43)) * (.65 + .5 * B[..., None]); H_ = H_ + 2.5 * B
    rough = np.clip(.88 - .42 * slime[..., 0] - .12 * damp[..., 0] + .05 * fine, .3, .95)
    gx, gy = np.gradient(gaussian_filter(H_, .8, mode="wrap"))[::-1]; k = 2.4; N = np.stack([-gx * k, gy * k, np.ones_like(gx)], -1); N /= np.linalg.norm(N, axis=-1, keepdims=True)
    im = lambda a, name: Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).save(TEX / name, quality=90)
    im(c * .86, "plant_rock.jpg"); im(N * .5 + .5, "plant_rock_n.jpg"); im(np.stack([0 * rough, rough, 0 * rough], -1)[::2, ::2], "plant_rock_mr.jpg")


def uv(field, u, t):
    (i, j) = FIELDS[field][0]; return ((i * FW + 5 + np.asarray(u) * (FW - 10)) / W, (j * FH + 5 + (1 - np.asarray(t)) * (FH - 10)) / H)


# --- Shapes ------------------------------------------------------------------------------------------------------------------
class Tuft:
    def __init__(s, seed): s.P, s.N, s.U, s.I, s.g, s.seed = [], [], [], [], np.random.default_rng(seed), seed

    def dice(s, *which): s.g = np.random.default_rng((s.seed, *which))

    def add(s, P, N, U, I, both=False):
        o = sum(len(p) for p in s.P); I = np.asarray(I, int).reshape(-1, 3); s.P.append(np.asarray(P, float)); s.N.append(np.asarray(N, float)); s.U.append(np.asarray(U, float))
        if not both: P, N = s.P[-1], s.N[-1]; f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (f * N[I].mean(1)).sum(1) < 0; I = np.where(bad[:, None], I[:, ::-1], I)
        s.I.append(I + o)
        if both: s.I.append(I[:, ::-1] + o)

    def blade(s, path, wide, field, side=None, shape=(1, .95, .7, 0), u=None, t=(0, 1), up=.75, out=None):
        """A ribbon along `path`, `wide` across in its middle, that ends in a point where `shape` is 0."""
        P = np.asarray(path, float); n = len(P); d = np.gradient(P, axis=0); g = s.g; u = g.uniform(.08, .92) if u is None else u
        if side is None: a = g.uniform(0, math.tau); side = np.array([math.cos(a), 0, math.sin(a)])
        T = np.linspace(0, 1, n); w = np.interp(T, np.linspace(0, 1, len(shape)), shape) * wide / 2; Q, N, U, I = [], [], [], []
        for k in range(n):
            f = np.cross(side, d[k]); f = unit(f if f[1] >= 0 else -f); m = unit(f * (1 - up) + np.array([0, 1, 0]) * up + np.array([P[k][0], 0, P[k][2]]) * .5) if out is None else unit(np.asarray(out) + side * g.uniform(-.25, .25)); v = t[0] + (t[1] - t[0]) * T[k]
            for sg in ((-1, 1) if w[k] > 1e-6 else (0,)): Q.append(P[k] + side * w[k] * sg); N.append(m); U.append(uv(field, np.clip(u + sg * .06, 0, 1), v))
        o = np.concatenate([[0], np.cumsum(np.where(w > 1e-6, 2, 1))])   # where each cross-section begins: a pointed one has one corner
        for k in range(n - 1):
            a, b, wa, wb = o[k], o[k + 1], w[k] > 1e-6, w[k + 1] > 1e-6
            I += [(a, a + 1, b + 1), (a, b + 1, b)] if wa and wb else [(a, a + 1, b)] if wa else [(a, b + 1, b)] if wb else []
        s.add(Q, N, U, I, True)

    def dome(s, x, z, rx, rz, h, field, sides=7, rings=2, ragged=.2, y=-.02, span=.5, carpet=None):
        """A low mound with an uneven rim; carpet: metres across the picture of the mussels."""
        g = s.g; ph = g.uniform(0, 6.28, 3); P, N, U, I = [(x, y + h, z)], [(0, 1, 0)], [], []; u0 = g.uniform(.3, .7), g.uniform(.3, .7); o = g.uniform(.0, .12, 2)
        for i in range(1, rings + 1):
            f = i / rings
            for j in range(sides):
                a = j * math.tau / sides + .3 * i; e = 1 + ragged * (.6 * math.sin(2 * a + ph[0]) + .5 * math.sin(3 * a + ph[1]) + .4 * math.sin(5 * a + ph[2])) * f; r = f ** .8
                P.append((x + rx * r * e * math.cos(a), y + h * (1 - f ** 2.4) * (1 + (g.uniform(-.2, .2) if i < rings else 0)), z + rz * r * e * math.sin(a))); N.append(unit((math.cos(a) * f * .9, 1 - .35 * f, math.sin(a) * f * .9)))
        P = np.array(P)
        if carpet: x0, y0, w, h_ = CARPET; U = np.stack([(x0 + 6 + np.clip((P[:, 0] / carpet + .5) * .88 + o[0], 0, 1) * (w - 12)) / W, (y0 + 6 + np.clip((P[:, 2] / carpet + .5) * .88 + o[1], 0, 1) * (h_ - 12)) / H], 1)
        else: U = np.stack(uv(field, np.clip(u0[0] + (P[:, 0] - x) / (2 * rx) * span, 0, 1), np.clip(.25 + .75 * (P[:, 1] - y) / max(h, 1e-3), 0, 1)), 1)
        for j in range(sides): I.append((0, 1 + (j + 1) % sides, 1 + j))
        for i in range(rings - 1):
            for j in range(sides): a, b = 1 + i * sides + j, 1 + i * sides + (j + 1) % sides; I += [(a, b, b + sides), (a, b + sides, a + sides)]
        s.add(P, N, U, I)

    def stone(s, x, z, r, field, flat=.6, sides=6, step=1):
        """A pebble, its lower half in the ground. step: only every so many of its corners, for one far off."""
        g = s.g; a = np.arange(sides) * math.tau / sides + g.uniform(-.25, .25, sides); e = g.uniform(.8, 1.15, sides); q = g.uniform(.7, 1.0); t = g.uniform(0, 3.14); u0, v0 = g.uniform(.15, .85), g.uniform(.25, .95); top = g.uniform(-.15, .15, 2); lift = g.uniform(.85, 1.15, (2, sides))[:, ::step]; a, e = a[::step], e[::step]; sides = len(a); P, N, U, I = [], [], [], []
        for (y, k), up in zip(((-.12, 1.0), (.62, .74)), lift):
            for b, f, m in zip(a, e, up): p = np.array([math.cos(b) * f * k, 0, math.sin(b) * f * k * q]); P.append((x + r * (p[0] * math.cos(t) - p[2] * math.sin(t)), r * flat * y * m, z + r * (p[0] * math.sin(t) + p[2] * math.cos(t)))); N.append(unit((P[-1][0] - x, r * (.15 + y), P[-1][2] - z))); U.append(uv(field, np.clip(u0 + p[0] * .12, 0, 1), np.clip(v0 + p[2] * .06 - .12 * (1 - y), 0, 1)))
        P.append((x + r * top[0], r * flat, z + r * top[1])); N.append((0, 1, 0)); U.append(uv(field, u0, v0))
        for j in range(sides): B = (j + 1) % sides; I += [(j, j + sides, B + sides), (j, B + sides, B), (sides + j, 2 * sides, sides + B)]
        s.add(P, N, U, I)

    def mussel(s, at, L, d, n):
        """One shell: a wedge with a point, half open to the sky."""
        d = unit(d); n = unit(n); a = unit(np.cross(n, d)); d = np.cross(a, n); at = np.asarray(at, float); x0, y0, w, h = CARPET; q = s.g.uniform(.1, .9, 2); c = ((x0 + q[0] * w) / W, (y0 + q[1] * h) / H); P = [at - d * L * .5, at - a * L * .20 + d * L * .05, at + d * L * .5 - a * L * .10, at + d * L * .5 + a * L * .10, at + a * L * .20 + d * L * .05, at + n * L * .22 + d * L * .08]
        N = [unit(n - d), unit(n - a), unit(n + d - a * .4), unit(n + d + a * .4), unit(n + a), n]; U = [(c[0] + (.012 if k == 0 else 0) + .004 * k, c[1] + .003 * k) for k in range(6)]; s.add(P, N, U, [(5, k, (k + 1) % 5)[::-1] for k in range(5)])

    def done(s): P, N, U, I = np.vstack(s.P), np.vstack(s.N), np.vstack(s.U), np.vstack(s.I); return P, N / np.linalg.norm(N, axis=1, keepdims=True), U, I


def arc(root, a, lean, high, curve, n, droop=0.0):
    """Where a blade goes: from its root up `high` metres, leaning toward `a`, more at its end."""
    T = np.linspace(0, 1, n); out = high * (lean * T + curve * T ** 2.2); y = high * (T - .5 * droop * T ** 3); return np.stack([root[0] + out * math.cos(a), y + root[1], root[1 + 1] + out * math.sin(a)], 1)


def spot(g, r, power=.6): a, d = g.uniform(0, math.tau), r * g.uniform(0, 1) ** power; return a, np.array([d * math.cos(a), -.03, d * math.sin(a)])


# The four levels of a kind are one and the same clump: every blade, stone and shell comes from its own number (each()), so level 2 has
# some of those of level 1, at the same place and of the same size, only made of fewer triangles. Whoever walks up to it sees nothing
# move. So: count with each(), draw everything that the levels share before what only the near ones have, and never let a count or a
# level decide where something is.
def each(q, n, part=0):
    """0..n-1, each with dice of its own."""
    for i in range(n): q.dice(part, i); yield i


def litter(q, r, n, field="litter", L=(.15, .40), wide=.010):
    for _ in each(q, n, 9): a, p = spot(q.g, r, .4); b = a + q.g.uniform(-1.1, 1.1); l = q.g.uniform(*L); e = np.array([math.cos(b), 0, math.sin(b)]); q.blade([p + (0, .045, 0), p + e * l * .5 + (0, .055, 0), p + e * l + (0, .034, 0)], wide, field, side=np.array([-e[2], 0, e[0]]), up=.9)


def cordgrass(q, v, l):
    n, segs, wide = ((52, 3, .0092), (28, 3, .0165), (15, 2, .036), (6, 2, .095))[l]; r = (.30, .22, .36)[v]; tall = (.60, .48, .68)[v]
    for i in each(q, n):
        g = q.g; a, p = spot(g, r); f = np.hypot(p[0], p[2]) / r; high = tall * g.uniform(.55, 1.08) * (1 - .30 * f); q.blade(arc(p, a + g.normal(0, .8), .10 + .34 * f * g.uniform(.5, 1.3), high, g.uniform(.05, .38), segs + (l == 0 and i % 4 == 0)), wide * g.uniform(.65, 1.25), "olive" if g.random() < (.45, .30, .5)[v] else "straw", shape=(1, .9, .6, 0) if l < 2 else (1, 0))
    for _ in each(q, (5, 4, 2, 0)[l], 1): g = q.g; a, p = spot(g, r * .7); P = arc(p, a, .06, tall * g.uniform(1.05, 1.25), .10, 4); q.blade(P[[0, 2]], wide * .5, "straw", shape=(1, .7)); q.blade(P[[2, 3]], wide * .9, "litter", shape=(1, .3), t=(.3, .7))      # last summer's heads: a stiff stalk with a narrow ear
    litter(q, r * 1.35, (7, 3, 0, 0)[l])


def marram(q, v, l):
    n, segs, wide = ((56, 4, .0078), (30, 3, .0142), (18, 3, .026), (7, 2, .080))[l]; r = (.20, .15, .26)[v]; tall = (.85, .70, .95)[v]
    for i in each(q, n): g = q.g; a, p = spot(g, r); high = tall * g.uniform(.5, 1.05); q.blade(arc(p, a + g.normal(0, .5), .15, high, g.uniform(.35, .95), segs, g.uniform(.3, .8)), wide * g.uniform(.7, 1.25), "marram" if g.random() < .7 else "straw", shape=(1, .95, .7, 0) if l < 3 else (1, 0))
    litter(q, r * 1.9, (9, 4, 0, 0)[l])


def reeds(q, v, l):
    n = (14, 10, 17)[v] if l < 3 else (8, 6, 10)[v]; r = (.45, .34, .55)[v]; w = (.010, .013, .021, .042)[l]
    for i in each(q, n):
        g = q.g; a, p = spot(g, r, .5); high = g.uniform(1.25, 2.05) * (.9, 1.0, .85)[v]; b = .5 + g.normal(0, .5); P = arc(p, b, g.uniform(.0, .12), high, g.uniform(.02, .14), (4, 4, 2, 2)[l]); broken = g.random() < .16; bald = g.random() > .75
        if broken and l < 2: P[-1] = P[-2] + (P[-2] - P[-3]) * (1, -.55, 1) + (.15 * math.cos(b), 0, .15 * math.sin(b))
        for _ in range((2, 1, 1, 1)[l]): q.blade(P, w, "reed", shape=(1, .9, .6))
        for k in range((3, 3, 1, 0)[l]):                             # leaves, most of them blown to one side
            q.dice(1, i, k); g = q.g; t = g.uniform(.25, .9); o = np.array([np.interp(t, np.linspace(0, 1, len(P)), P[:, c]) for c in range(3)]); c = .5 + g.normal(0, .8); L = g.uniform(.25, .5); e = np.array([math.cos(c), 0, math.sin(c)]); path = [o, o + e * L * .45 + (0, L * .28, 0), o + e * L * .85 + (0, L * .10, 0), o + e * L + (0, -L * .18, 0)]
            q.blade(path if l == 0 else [path[0], path[1], path[3]], (.020, .024, .040)[l], "reed", side=unit((-e[2], .3, e[0])), shape=(.5, 1, .7, 0) if l == 0 else (.6, 1, 0), up=.6)
        if not broken and not bald:                                  # the plume, nodding
            o = P[-1]; d = np.array([math.cos(.5), 0, math.sin(.5)])
            for k in range((8, 8, 3, 1)[l]): q.dice(2, i, k); g = q.g; f = (k * 5 % 8 + .5) / 8; c = o - (0, .05 + .20 * (1 - f) - .10 * f, 0); L = (.17 - .07 * f) * g.uniform(.8, 1.2); e = unit(d * (.55 + .3 * g.random()) + (g.normal(0, .22), .55 + .5 * f, g.normal(0, .22))); end = c + e * L + d * L * .22 - (0, L * .16, 0); q.blade([c, c + e * L * .6, end] if l < 2 else [c - (0, .1, 0), end], (.011, .013, .034, .09)[l], "plume", shape=(.4, 1, 0) if l < 2 else (1, 0), t=(.2, 1), up=.6)
    litter(q, r * 1.3, (9, 6, 0, 0)[l], L=(.25, .6), wide=.014)


def glasswort(q, v, l):
    n = (24, 24, 14, 6)[l]; r = (.42, .34, .50)[v]; w = (.0066, .0078, .020, .048)[l]
    for i in each(q, n):
        g = q.g; a, p = spot(g, r, .55); high = g.uniform(.10, .24) * (1 - .3 * np.hypot(p[0], p[2]) / r); b = g.uniform(0, 6.28); P = arc(p, b, .12, high, .1, 2); q.blade(P, w * 1.2, "glass", shape=(1, .5) if l < 2 else (1, 0))
        for k in range((6, 5, 2, 1)[l]): q.dice(1, i, k); g = q.g; t = g.uniform(.18, .75); c = k * 2.4 + b; o = P[0] + (P[1] - P[0]) * t; L = high * (1 - t) * g.uniform(.75, 1.15); e = np.array([math.cos(c), 0, math.sin(c)]); q.blade([o, o + e * L * .42 + (0, L * .40, 0), o + e * L * .50 + (0, L, 0)] if l == 0 else [o, o + e * L * .5 + (0, L, 0)], w, "glass", shape=(.7, 1, .0) if l == 0 else (1, 0), t=(.3, 1))


def purslane(q, v, l):
    """A sprawling bush: brown stems that lie outward and turn up at their ends, mealy grey-green leaves all along them."""
    r = (.46, .36, .56)[v]; h = (.27, .22, .30)[v]; m, k, w, L0 = ((30, 11, .021, .062), (24, 9, .028, .076), (14, 5, .054, .115), (7, 3, .11, .19))[l]
    for i in each(q, m):
        g = q.g; a = i * 2.4 + g.normal(0, .3); f = .03 + .97 * ((i + 1) * .618034 % 1); e = np.array([math.cos(a), 0, math.sin(a)]); R = r * f * g.uniform(.75, 1.05); top = h * (1.05 - .62 * f * f) * g.uniform(.75, 1.1); P = np.array([e * r * .10 + (0, -.03, 0), e * R * .62 + (0, top * .42, 0), e * R + (0, top, 0)])
        if l < 2: q.blade(P, .009, "twig", shape=(1, .5))
        for n in range(k):
            q.dice(1, i, n); g = q.g; t = .22 + .78 * ((n * .618034 + .15 * g.random()) % 1); c = np.array([np.interp(t, (0, .5, 1), P[:, x]) for x in range(3)]) + g.normal(0, .016, 3); b = a + g.normal(0, 1.3); d = unit((math.cos(b), g.uniform(.1, .95), math.sin(b))); L = L0 * g.uniform(.7, 1.25)
            q.blade([c - d * L * .3, c + d * L * .25, c + d * L * .8] if l == 0 else [c - d * L * .4, c + d * L * .8], w, "leaf", side=unit(np.cross(d, (g.normal(), 1, g.normal()))), shape=(0, 1, 0) if l == 0 else (1, 0), t=(.05 + .55 * t, .35 + .65 * t), up=.55)
    for i in each(q, (9, 9, 3, 0)[l], 2): g = q.g; a = g.uniform(0, 6.28); p = np.array([math.cos(a) * r * .5, h * .7, math.sin(a) * r * .45]); q.blade(p + arc((0, 0, 0), a, .5, g.uniform(.10, .18), .3, 2), (.006, .007, .012, 0)[l], "lavender", shape=(1, .4))


def lavender(q, v, l):
    r = (.20, .15, .26)[v]
    for i in each(q, (10, 10, 5, 2)[l], 3): g = q.g; a, p = spot(g, r * .6); e = np.array([math.cos(a), 0, math.sin(a)]); L = g.uniform(.09, .17); q.blade([p + (0, .03, 0), p + e * L * .6 + (0, .075, 0), p + e * L + (0, .045, 0)], .034, "twig", side=np.array([-e[2], 0, e[0]]), shape=(.4, 1, 0), t=(.5, 1))
    for i in each(q, (8, 8, 8, 4)[l]):
        g = q.g; a, p = spot(g, r * .5); high = g.uniform(.24, .40); P = arc(p, a, .22, high, .18, 3); w = (.0042, .0052, .010, .028)[l]; q.blade(P if l < 2 else P[[0, 2]], w, "lavender", shape=(1, .6) if l < 3 else (1, 0))
        for k in range((11, 8, 3, 1)[l]):                            # the flat spray of dead flowers
            q.dice(1, i, k); g = q.g; t = g.uniform(.45, 1); o = P[0] + (P[-1] - P[0]) * t; c = g.uniform(0, 6.28); e = np.array([math.cos(c), 0, math.sin(c)]); L = g.uniform(.07, .13); top = o + e * L + (0, max(.03, high * 1.02 - o[1]) * g.uniform(.8, 1.1), 0); q.blade([o, top], w * .8, "lavender", shape=(1, .6)); f = np.array([-e[2], 0, e[0]])
            q.blade([top - e * .045, top + (0, .012, 0), top + e * .06 + (0, .006, 0)] if l == 0 else [top - e * .05, top + e * .08], (.0075, .0105, .020, .040)[l], "lavender", side=f, shape=(0, 1, 0) if l == 0 else (1, 0), t=(.55, 1), up=.6)


def eelgrass(q, v, l):
    """Ribbons that the ebb has combed one way (+z) and laid down wet."""
    n, segs, w = ((52, 5, .012), (40, 4, .015), (22, 4, .024), (12, 3, .040))[l]; rx, rz = ((.55, .60), (.40, .75), (.70, .55))[v]
    for i in each(q, n):
        g = q.g; x, z = g.uniform(-1, 1, 2); x, z = x * rx * math.sqrt(1 - .6 * z * z), z * rz - .25; L = g.uniform(.35, .85); T = np.linspace(0, 1, segs); a = g.normal(0, .20); ph = g.uniform(0, 6.28); amp = g.uniform(.01, .05); y = .010 + .016 * np.sin(T * 2.8) * g.uniform(.2, 1.3)
        q.blade(np.stack([x + L * T * math.sin(a) + amp * np.sin(T * 5 + ph), y, z + L * T * math.cos(a)], 1), w * g.uniform(.7, 1.25), "eel", side=np.array([math.cos(a), 0, -math.sin(a)]), shape=(.7, 1, 1, .8, 0), up=.8)


def frond(q, p, a, L, w, l, lift=.05, slope=0.0):
    """Bladderwrack: it forks, and forks again. slope: how fast the ground (or a stone) falls away along it."""
    g = q.g
    def go(p, a, L, w, depth, t, y):
        e = np.array([math.cos(a), 0, math.sin(a)]); m = p + e * L * .5 + (0, lift * .3 - slope * L * .5, 0); o = p + e * L + (0, -slope * L, 0); o[1] = max(o[1], y); last = depth == 0
        q.blade([p, m, o] if last else [p, o], w, "wrack", side=np.array([-e[2], .12, e[0]]), shape=(.8, 1.1, .0) if last else (.7, 1), t=(t, t + .33), up=.7)
        if not last:
            for sg in (-1, 1): go(o, a + sg * g.uniform(.25, .6), L * g.uniform(.65, .95), w * .85, depth - 1, t + .33, y)
    go(np.asarray(p, float), a, L, w, (2, 1, 0, 0)[l], .0, .012 + .02 * g.random())


def wrack(q, v, l):
    r = (.12, .09, .18)[v]
    for i in each(q, (14, 14, 9, 5)[l]): g = q.g; a, p = spot(g, r, .5); frond(q, p + (0, .042 + .012 * g.random(), 0), a + g.normal(0, .5), g.uniform(.10, .17) * (1, 1, 1.35, 1.9)[l], (.021, .024, .042, .075)[l], max(l - 1, 0), .05)


def mussels(q, v, l):
    """A clump: shells on their edge, side by side, thinner toward its rim, on a little of the mud that they hold."""
    rx, rz, h = ((.34, .27, .055), (.27, .33, .045), (.42, .26, .06))[v]; q.dice(5); q.dome(0, 0, rx, rz, h, "twig", (11, 11, 11, 7)[l], (2, 2, 1, 1)[l], .42, -.03, carpet=1.5)
    for i in each(q, (84, 60, 20, 0)[l]):
        g = q.g; a = g.uniform(0, 6.28); f = (g.uniform(0, 1) ** .55) * 1.35; y = max(.004, h * (1 - min(f, 1) ** 2.4) - .012); c = g.uniform(0, 6.28); q.mussel((math.cos(a) * rx * f, y, math.sin(a) * rz * f), g.uniform(.042, .072), (math.cos(c), g.uniform(-.1, .5), math.sin(c)), (math.cos(a) * .5 * f + g.normal(0, .45), 1, math.sin(a) * .5 * f + g.normal(0, .45)))
    if l < 2 and v == 0: q.dice(6); a = q.g.uniform(0, 6.28); frond(q, (math.cos(a) * rx * .6, h * .75, math.sin(a) * rz * .6), a, .11, .025, 0, .03, .2)


def cobbles(q, v, l):
    for i in each(q, 44):                                            # far off only those that are more than two or three points of the picture
        g = q.g; a, p = spot(g, (.95, .75, 1.15)[v], .62); r = .018 + .090 * g.uniform(0, 1) ** 2.6; field = ("pebble", "pale", "warm", "pebble")[int(g.integers(0, 4))]; flat = g.uniform(.45, .75)
        if r > (0, 0, .024, .048)[l]: q.stone(p[0], p[2], r, field, flat, 8 if r > .05 else 6, 1 if l < 2 or r > .05 and l < 3 else 2)


def shells(q, v, l):
    for i in each(q, (46, 46, 16, 6)[l]): g = q.g; a, p = spot(g, (.9, .7, 1.1)[v], .7); r = g.uniform(.010, .026); field = "shell" if g.random() < .7 else "pale"; q.stone(p[0], p[2], r, field, g.uniform(.35, .6), 4)
    for i in each(q, (7, 7, 0, 0)[l], 1): g = q.g; a, p = spot(g, .8, .7); q.mussel(p + (0, .04, 0), .06, (math.cos(a), .2, math.sin(a)), (g.normal(0, .3), 1, g.normal(0, .3)))


KINDS = [cordgrass, marram, reeds, glasswort, purslane, lavender, eelgrass, wrack, mussels, cobbles, shells]


# --- Boulders -----------------------------------------------------------------------------------------------------------------
def sphere(n):
    t = (1 + 5 ** .5) / 2; P = [unit(p) for p in ((-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1))]
    I = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(n):
        mid, J = {}, []
        def m(a, b):
            k = (min(a, b), max(a, b))
            if k not in mid: mid[k] = len(P); P.append(unit(P[a] + P[b]))
            return mid[k]
        for a, b, c in I: x, y, z = m(a, b), m(b, c), m(c, a); J += [(a, x, z), (b, y, x), (c, z, y), (x, y, z)]
        I = J
    return np.array(P), np.array(I)


BOULDERS = dict(a=(3.2, 2.3, 2.5), b=(2.4, 1.9, 1.2), c=(3.4, 1.9, 1.2), d=(1.8, 1.6, 1.2), e=(1.3, 1.0, .38), f=(.9, .7, .34), g=(2.7, 2.5, 2.5), h=(1.7, 1.2, .40))      # width, depth, height over the ground


def boulder(seed, w, d, h, sub=3):
    """A block that ice carried here and the sea has worn: planes with rounded edges, split along a joint, bedded in the sand."""
    g = np.random.default_rng(seed); D, I = sphere(sub if h > .5 else 2); big = h > .5; k = 15 if big else 13; n = [unit((math.cos(a), g.uniform(-.15, .30), math.sin(a))) for a in np.arange(7) * math.tau / 7 + g.uniform(-.35, .35, 7)] + [unit((g.normal(0, .22), 1, g.normal(0, .22))), np.array((0, -1.0, 0))] + [unit((math.cos(a), g.uniform(.6, 1.0), math.sin(a))) for a in g.uniform(0, 6.28, 3)]; c = np.r_[g.uniform(.84, 1.02, 7), .86, 1, g.uniform(.92, 1.08, 3)]
    q = np.maximum(D @ np.array(n).T, 0) / c; r = (q ** k).sum(1) ** (-1 / k)                            # a soft minimum: the planes meet in worn edges
    ph = g.uniform(0, 6.28, (6, 1)); F = g.normal(0, 1, (6, 3)) * np.array([1.6, 1.6, 3.2, 3.2, 6, 6])[:, None]; bump = (np.sin(F @ D.T + ph) * np.array([.035, .035, .022, .022, .012, .012])[:, None]).sum(0); P = D * (r * (1 + bump))[:, None]
    P -= (P.max(0) + P.min(0)) / 2; ext = np.ptp(P, axis=0); deep = .45 if big else .22; P = P * (np.array([w, h + deep, d]) / ext); P[:, 1] += (h - deep) / 2
    if h > 1.5: t = np.clip(P[:, 1] / h, 0, 1); a = g.uniform(0, 6.28); P[:, 0] = P[:, 0] * (1.04 - .24 * t) + .09 * w * t * math.cos(a); P[:, 2] = P[:, 2] * (1.04 - .24 * t) + .09 * d * t * math.sin(a)   # a high one stands on its broad end, not quite upright
    if big and g.random() < .6: u = unit((g.normal(), .1, g.normal())); t = P @ u - g.uniform(-.2, .2); P = P - (np.exp(-(t / .07) ** 2) * .10)[:, None] * D * (1, .6, 1)      # the joint
    N = np.zeros_like(P); f = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    for j in range(3): np.add.at(N, I[:, j], f)
    N /= np.linalg.norm(N, axis=1, keepdims=True); keep = P[I][:, :, 1].max(1) > -min(.32, deep); I = I[keep]; f = f[keep] / np.linalg.norm(f[keep], axis=1, keepdims=True); R = (w + d) / 4; reps = max(1, round(R * math.tau / 3)); th = np.arctan2(P[:, 2], P[:, 0]) / math.tau * reps
    out = [], [], [], []; seen = {}
    for t, fn in zip(I, f):
        top = fn[1] > .74; T0 = th[t[0]]
        for v in t:
            u = P[v][0] / 3 if top else th[v] - round((th[v] - T0) / reps) * reps; y = (.02 + .46 * np.clip((P[v][2] + 1.7) / 3.4, 0, 1)) if top else 1 - .5 * np.clip((P[v][1] + .3 + (0 if big else .50)) / 3, .003, .99); key = (v, top, round(u, 4))
            if key not in seen: seen[key] = len(out[0]); out[0].append(P[v]); out[1].append(N[v]); out[2].append((u, y))
            out[3].append(seen[key])
    return tuple(np.array(o) for o in out)


def skirt(seed, rock, w, d, h):
    """Wrack that hangs from the foot of a boulder, in clumps, thick on the sides where water stands, and lies on the sand before it."""
    P, N, _, I = rock; q = Tuft(seed + 100); g = q.g; I = I.reshape(-1, 3); A, B, C = P[I[:, 0]], P[I[:, 1]], P[I[:, 2]]; area = np.linalg.norm(np.cross(B - A, C - A), axis=1) / 2; mid = (A + B + C) / 3; n = N[I].mean(1); a = np.arctan2(mid[:, 2], mid[:, 0]); ph = g.uniform(0, 6.28, 2)
    top = min(.80, h * .60) * np.clip(.55 + .45 * np.sin(2 * a + ph[0]) + .30 * np.sin(5 * a + ph[1]), .05, 1.2); p = area * ((mid[:, 1] < top) & (mid[:, 1] > .02) & (n[:, 1] < .8)) + 1e-12; p /= p.sum()
    for i in g.choice(len(p), int(26 + 24 * (w + d)) if h > .5 else 30, p=p):
        o = unit((n[i][0], 0, n[i][2])); side = np.array([-o[2], 0, o[0]]); s = mid[i] + n[i] * .012; L = g.uniform(.20, .46) if h > .5 else g.uniform(.12, .24)
        for k in range(4):                                           # down the stone, then out over the sand
            b = side * g.normal(0, .3); e = unit(-np.array([0, 1.0, 0]) + b + o * max(0, n[i][1]) * .9); pts = [s + side * ((k - 1.5) * .032 + g.normal(0, .014)) + (0, g.normal(0, .03), 0)]
            for m in range(2):
                x = pts[-1] + e * L / 2 + o * .014
                if x[1] < .03: x = pts[-1] * (1, 0, 1) + (o + b) * L / 2 + (0, .022 + .006 * k, 0)
                pts.append(x)
            q.blade(pts, g.uniform(.018, .032), "wrack", side=side, shape=(.7, 1, .0), t=(g.uniform(0, .3), 1), out=unit(o + (0, .55, 0)))
    for _ in range(int(5 * (w + d)) if h > .5 else 6): b = g.uniform(0, 6.28); p = np.array([math.cos(b) * w * .52, .03, math.sin(b) * d * .52]); frond(q, p, b + g.normal(0, .7), g.uniform(.09, .15), .026, 1, .03)
    return q.done()


# --- Out ----------------------------------------------------------------------------------------------------------------------
def write(path, parts, materials):
    """parts: (name, material, P, N, U, I); materials: name -> pictures (colour, normal or None, roughness)."""
    bin_, views, acc, meshes, nodes, images, textures, mats = bytearray(), [], [], [], [], [], [], []; names = list(materials)
    def view(a):
        while len(bin_) % 4: bin_.append(0)
        views.append(dict(buffer=0, byteOffset=len(bin_), byteLength=a.nbytes)); bin_.extend(a.tobytes()); return len(views) - 1
    def tex(uri): images.append(dict(uri="../../textures/env/" + uri)); textures.append(dict(source=len(images) - 1, sampler=0)); return dict(index=len(textures) - 1)
    for m in names: c, n, r = materials[m]; mats.append(dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex(c), metallicRoughnessTexture=tex(r), metallicFactor=0, roughnessFactor=1), **(dict(normalTexture=tex(n)) if n else {})))
    for name, m, P, N, U, I in parts:
        P, N, U = (np.asarray(a, "<f4") for a in (P, N, U)); I = np.asarray(I).reshape(-1).astype("<u2" if len(P) < 65536 else "<u4"); a = len(acc)
        acc += [dict(bufferView=view(P), componentType=5126, count=len(P), type="VEC3", min=P.min(0).tolist(), max=P.max(0).tolist()), dict(bufferView=view(N), componentType=5126, count=len(N), type="VEC3"), dict(bufferView=view(U), componentType=5126, count=len(U), type="VEC2"), dict(bufferView=view(I), componentType=5123 if I.dtype == "<u2" else 5125, count=len(I), type="SCALAR")]
        meshes.append(dict(name=name, primitives=[dict(attributes=dict(POSITION=a, NORMAL=a + 1, TEXCOORD_0=a + 2), indices=a + 3, material=names.index(m))])); nodes.append(dict(name=name, mesh=len(meshes) - 1))
    while len(bin_) % 4: bin_.append(0)
    doc = dict(asset=dict(version="2.0", generator="wrackline tools/env/plants.py"), scene=0, scenes=[dict(nodes=list(range(len(nodes))))], nodes=nodes, meshes=meshes, materials=mats, accessors=acc, bufferViews=views, buffers=[dict(byteLength=len(bin_))], images=images, textures=textures, samplers=[dict(magFilter=9729, minFilter=9987, wrapS=10497, wrapT=10497)])
    j = json.dumps(doc, separators=(",", ":")).encode(); j += b" " * (-len(j) % 4); path.write_bytes(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(bin_)) + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(bin_), 0x004E4942) + bytes(bin_))


PLANT, ROCK = ("plant.png", None, "plant_mr.png"), ("plant_rock.jpg", "plant_rock_n.jpg", "plant_rock_mr.jpg")


def models():
    parts = []
    for k, f in enumerate(KINDS):
        n = []
        for v in range(3):
            for l in range(4): q = Tuft(1000 * k + 10 * v); f(q, v, l); P, N, U, I = q.done(); parts.append((f"{f.__name__}_{'abc'[v]}{l}", "plant", P, N, U, I)); n.append(len(I))
        print(f"  {f.__name__:10} triangles, by level: " + "   ".join(" ".join(map(str, n[i:i + 4])) for i in (0, 4, 8)))
    write(OUT / "plant_growth.glb", parts, dict(plant=PLANT))
    for i, (k, (w, d, h)) in enumerate(BOULDERS.items()):
        rock = boulder(40 + i, w, d, h); s = skirt(40 + i, rock, w, d, h); write(OUT / f"plant_boulder_{k}.glb", [("rock", "rock", *rock), ("skirt", "plant", *s)], dict(rock=ROCK, plant=PLANT)); print(f"  boulder {k}: {len(rock[3]) // 3} + {len(s[3])}")


if __name__ == "__main__":
    what = sys.argv[1:] or ["textures", "models"]
    if "textures" in what: picture(); rock_picture()
    if "models" in what: models()
