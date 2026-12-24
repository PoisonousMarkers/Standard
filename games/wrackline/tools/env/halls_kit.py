"""Parts of big halls and docks, for Cable Halls and Keelyard: what gives a wall of 60 m its rhythm (buttresses, louvres, gutters
and down pipes, pipe runs, trays), the great portal, frames whose roof fell, broken slabs, hanging weed, barnacles.

Most of it is drawn on a wall: `with On(m, at, "E") as o:` turns the mesh so that x runs along the wall, y is up and -z comes
out of it; o.u(z) is the place along it. Below 2.5 m nothing without a solid comes out more than 0.15 m.
"""
import math
import numpy as np
import kit
import dress as D
from kit import unit
from pieces import ragged, spin

kit.PLAIN.setdefault("shell", dict(color=(.17, .16, .135), rough=.95))
kit.PLAIN.setdefault("iron", dict(color=(.060, .043, .034), rough=.82))        # bars and small iron that has rusted through
kit.MATERIALS.setdefault("frond", (.5, .8)); kit.METAL.add("frond")      # hanging weed: the glossy picture of `weed` turned white against the sky
kit.MATERIALS.setdefault("timber", (2, 2))
YAW = dict(E=-90, W=90, N=0, S=180)


class On:
    """The face of a wall at x (E, W) or z (N, S), looking that way."""
    def __init__(s, m, at, facing): s.m, s.at, s.f = m, at, facing
    def u(s, w): return w if s.f in "EN" else -w
    def __enter__(s): s.m.push(*((s.at, 0, 0) if s.f in "EW" else (0, 0, s.at)), YAW[s.f]); return s
    def __exit__(s, *_): s.m.pop()


# --- On a wall ------------------------------------------------------------------------------------------------------------
def pier(m, u, w, prof, k=.14, base=0.0, back=.05, style="wall"):
    """A pier in front of a wall. prof: [(y, how far it comes out), ...] from the foot up; its two front edges are cut."""
    a = w / 2
    for (y0, d0), (y1, d1) in zip(prof, prof[1:]):
        kw = dict(base=base, style=style); n = (0, d0 - d1 + 1e-4, -(y1 - y0))
        if abs(y1 - y0) < 1e-6: m.face([(u - a, y0, -d0), (u + a, y0, -d0), (u + a, y1, -d1), (u - a, y1, -d1)], (0, 1, 0), base=base, style="clean"); continue
        m.face([(u - a + k, y0, -d0), (u + a - k, y0, -d0), (u + a - k, y1, -d1), (u - a + k, y1, -d1)], n, **kw)
        for sg in (-1, 1):
            m.face([(u + sg * (a - k), y0, -d0), (u + sg * a, y0, -d0 + k), (u + sg * a, y1, -d1 + k), (u + sg * (a - k), y1, -d1)], (sg, .1, -1), **kw)
            m.face([(u + sg * a, y0, -d0 + k), (u + sg * a, y0, back), (u + sg * a, y1, back), (u + sg * a, y1, -d1 + k)], (sg, 0, 0), **kw)
    y, d = prof[-1]; m.face([(u - a, y, back), (u - a, y, -d + k), (u - a + k, y, -d), (u + a - k, y, -d), (u + a, y, -d + k), (u + a, y, back)], (0, 1, 0), base=base, style="clean")


def buttress(m, u, H, w=1.2, d=.8, base=0.0):
    """Stepped out at the foot, leaning back to the wall's rim, a drip groove, two tie plates."""
    pier(m, u, w + .16, [(base, d + .08), (base + .34, d + .08), (base + .42, d)], .16, base)
    pier(m, u, w, [(base + .40, d), (base + 2.9, d), (base + 3.05, d - .1), (H - 1.1, d * .42), (H - 1.02, d * .42 + .09), (H - .36, d * .42 + .09), (H - .16, d * .42 - .06), (H + .02, d * .42 - .06)], .15, base)
    for y in (4.6, H - 2.0):
        z = -(d - .1 + (d * .42 - d + .1) * (y - base - 3.05) / (H - 1.1 - base - 3.05)); m.box((u - .2, y - .2, z - .05), (u + .2, y + .2, z + .08), 0, "steel", skip="s", near=True); m.lathe((u, y, z - .05), "z", [(-.07, 0), (-.07, .06), (0, .06)], 6, "iron", True)
    m.weed((u - w / 2 - .08, -d - .09), (u + w / 2 + .08, -d - .09), (0, -1), base, .5, 3)


def louvre(m, u, y, w=2.2, h=1.5, gone=0):
    """An air inlet: a cast rim, blades in the dark, a sill the water runs off."""
    a, b = w / 2, h / 2; m.face([(u - a, y - b, -.012), (u + a, y - b, -.012), (u + a, y + b, -.012), (u - a, y + b, -.012)], (0, 0, -1), "seal")
    for sg in (-1, 1): m.box((u + sg * (a + .09) - .11, y - b - .1, -.17), (u + sg * (a + .09) + .11, y + b + .1, .02), .05, style="clean", skip="s")
    m.box((u - a - .2, y + b, -.24), (u + a + .2, y + b + .2, .02), .06, style="clean", skip="s"); m.prism([(.02, y - b), (-.30, y - b - .10), (-.30, y - b - .2), (.02, y - b - .2)], "x", u - a - .26, u + a + .26, style="clean")
    n = max(3, round(h / .19)); mid = max(1, round(w / 1.2))
    for i in range(n):
        if gone and i in (gone, gone + 1): continue
        yy = y - b + h * (i + .5) / n; tilt = .13 if gone and i == gone + 2 else .05
        for o, s_ in ((0, 1), (-.008, -1)): m.face([(u - a, yy - .06 - tilt * .2 + o, -.14), (u + a, yy - .06 - (tilt - .05) + o, -.14), (u + a, yy + .07 + o, -.02), (u - a, yy + .07 + o, -.02)], (0, s_, -s_), "steel")
    for i in range(1, mid): x = u - a + w * i / mid; m.box((x - .03, y - b, -.155), (x + .03, y + b, -.01), .01, "steel", skip="s")


def gutter(m, u0, u1, y, out=.10, lost=()):
    """A steel gutter under the rim, on brackets; the lengths numbered in `lost` came off."""
    for i, (a, b) in enumerate(D.segments(u0, u1, 3.0)):
        for c in (a + .25, (a + b) / 2): m.tube([(c, y + .2, 0), (c, y - .02, -out - .08), (c, y - .2, 0)], .018, 4, "iron", True)
        if i in lost: continue
        dip = m.rng.uniform(0, .03) + (.05 if i + 1 in lost or i - 1 in lost else 0); P = lambda x, yy, z: (x, yy - (dip if x > a + .1 else 0), z); g = .012
        for (z0, y0), (z1, y1), n in (((-out - .24, y + .1), (-out - .24, y - .08), (0, 0, -1)), ((-out - .24, y - .08), (-out + .02, y - .12), (0, -1, 0)), ((-out - .22, y + .1), (-out - .22, y - .07), (0, 0, 1))): m.face([P(a + g, y0, z0), P(b - g, y0, z0), P(b - g, y1, z1), P(a + g, y1, z1)], n, "steel")
        m.face([P(a, y, -out - .22), P(b, y, -out - .22), P(b, y, -out + .02), P(a, y, -out + .02)], (0, 1, 0), "silt", near=True)


def downpipe(m, u, y1, base=0.0, r=.085, broken=False):
    """From a hopper head down to a shoe over the ground, in collars; `broken`: a length is missing and the rest hangs."""
    z = -.10; m.prism([(u - .22, y1), (u + .22, y1), (u + .10, y1 - .42), (u - .10, y1 - .42)], "z", -.34, 0, "steel"); m.box((u - .26, y1 - .02, -.38), (u + .26, y1 + .07, 0), .02, "steel", skip="s")
    top, foot = [(u, y1 - .4, z), (u, base + (y1 - base) * .6, z)], [(u, base + .34, z), (u, base + .16, z - .04)]
    if broken:
        cut = base + (y1 - base) * .36; m.tube([*top, (u, cut + 1.3, z), (u + .06, cut + .5, z - .05)], r, 9, "steel"); m.tube([(u, cut - .5, z), *foot], r, 9, "steel")
    else: m.tube([*top, *foot], r, 9, "steel")
    for y in np.arange(base + .8, y1 - .7, 2.4): m.lathe((u, y, z), "y", [(-.05, 0), (-.05, r * 1.32), (.05, r * 1.32), (.05, 0)], 8, "steel", True); m.box((u - .17, y - .03, -.03), (u + .17, y + .03, .01), 0, "iron", skip="s", near=True)


def tray(m, u0, u1, y, n=5, out=.55, big=.05, sag=.05, near=False):
    """A cable ladder on brackets, over your head, with cables lying in it."""
    z0, z1 = -.08, -out
    for z in (z0, z1): m.box((u0, y - .05, z - .02), (u1, y + .05, z + .02), 0, "steel", skip="")
    for c in np.arange(u0 + .3, u1, .8): m.box((c - .02, y - .045, z1), (c + .02, y - .02, z0), 0, "steel", skip="ns", near=True)
    for c in np.arange(u0 + .5, u1, 2.4): m.prism([(0, y - .05), (-out - .04, y - .05), (-out - .04, y - .1), (0, y - .42)], "x", c - .03, c + .03, "steel")
    k = max(2, round((u1 - u0) / 2.4)); us = np.linspace(u0 - .05, u1 + .05, k + 1)
    for i in range(n):
        r = big * m.rng.uniform(.7, 1.15); z = z1 + .09 + (out - .22) * (i + .5) / n; m.tube([(c, y - .02 + r + (m.rng.uniform(0, sag) if m.rng.uniform() < .2 else 0), z + m.rng.uniform(-.018, .018)) for c in us], r, 6, "cable", near)


def pipe(m, path, r=.12, clips=3.0, near=False, sides=10):
    """A flanged pipe through points (rounded corners), with collars every `clips` metres."""
    P = [np.array(p, float) for p in path]; out = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]):
        q = min(r * 2.6, np.linalg.norm(b - a) * .45, np.linalg.norm(c - b) * .45); u, v = b + unit(a - b) * q, b + unit(c - b) * q
        for t in np.linspace(0, 1, 5): out.append((1 - t) ** 2 * u + 2 * t * (1 - t) * b + t * t * v)
    out.append(P[-1]); m.tube(out, r, sides, "steel", near)
    for a, b in zip(P, P[1:]):
        L = np.linalg.norm(b - a); d = (b - a) / max(L, 1e-6); n = int(L / clips)
        for i in range(n): c = a + d * L * (i + .5) / n; m.tube([c - d * .035, c + d * .035], r * 1.45, sides, "steel"); m.tube([c - d * .008, c + d * .008], r * 1.5, sides, "seal", True)


def box(m, u, y, w=.6, h=.8, d=.14):
    """A junction box: its door, hinges and lever."""
    m.box((u - w / 2, y - h / 2, -d), (u + w / 2, y + h / 2, 0), .035, "steel", skip="s"); m.box((u - w / 2 + .06, y - h / 2 + .06, -d - .015), (u + w / 2 - .06, y + h / 2 - .06, -d + .01), .012, "steel", skip="s", near=True)
    for sg in (-1, 1): m.box((u + w / 2 - .02, y + sg * h * .28 - .05, -d - .01), (u + w / 2 + .03, y + sg * h * .28 + .05, -d + .05), .006, "iron", near=True)
    m.box((u - w / 2 + .09, y - .07, -d - .03), (u - w / 2 + .13, y + .07, -d), .005, "seal", near=True)


def bundle(m, u, y0, y1, n=4, r=.035, gap=.1, bend=None, clips=1.4):
    """Conduits side by side up a wall, with clamps across all of them. bend: (which way along the wall, how far) at the top."""
    for i in range(n):
        x = u + (i - (n - 1) / 2) * gap; q = r * (1.35 if i == 0 else 1)
        if not bend: m.tube([(x, y0, -.085), (x, y1, -.085)], q, 7, "steel"); continue
        y = y1 - (i if bend[0] < 0 else n - 1 - i) * gap; pipe(m, [(x, y0, -.085), (x, y, -.085), (u + bend[0] * bend[1], y, -.085)], q, 1e9, sides=7)
    for y in np.arange(y0 + .4, y1 - n * gap - .1, clips): m.box((u - (n + .6) * gap / 2, y - .035, -.145), (u + (n + .6) * gap / 2, y + .035, 0), .01, "steel", skip="s", near=True)


def rungs(m, u, y0, y1, w=.42, out=.14, step=.3):
    """Irons let into a wall to climb by."""
    for y in np.arange(y0 + .2, y1, step): m.tube([(u - w / 2, y, .02), (u - w / 2, y, -out), (u + w / 2, y - .008, -out), (u + w / 2, y, .02)], .0125, 5, "iron", True)


def ring_plate(m, u, y, r=.16):
    """A mooring ring on its plate."""
    m.box((u - .16, y - .16, -.04), (u + .16, y + .2, .01), .03, "steel", skip="s"); m.tube([(u - .05, y + .06, -.02), (u - .05, y + .06, -.10), (u + .05, y + .06, -.10), (u + .05, y + .06, -.02)], .025, 5, "iron")
    m.tube([(u + r * math.sin(t), y + .05 - r + r * math.cos(t), -.085 - .02 * math.cos(t)) for t in np.linspace(0, math.tau, 15)[:-1]], .026, 6, "iron", closed=True)


# --- What the tide left ---------------------------------------------------------------------------------------------------
def hanging(m, a, b, out, y, long=.45, density=9, near=True):
    """Bladderwrack that hangs over an edge or down a riser from a to b (x, z): tufts of narrow fronds, in patches, their ends
    ragged. `out`: away from the wall (x, z). density: fronds in a metre, about a third of what a full patch has."""
    a, b, o = np.asarray(a, float), np.asarray(b, float), unit((*out, 0))[:2]; L = np.linalg.norm(b - a); t = (b - a) / max(L, 1e-6); r = m.rng; n = int(L * density / 3.4)
    if n < 1: return
    ph = r.uniform(0, 6, 3); pos, nrm, uv, idx = [], [], [], []; flip = (t[0] * o[1] - t[1] * o[0]) > 0
    for i in range(n):
        s = (i + r.uniform(0, 1)) * L / n; thick = .5 + .35 * math.sin(s * 1.7 + ph[0]) + .25 * math.sin(s * 4.1 + ph[1]) + .2 * math.sin(s * .6 + ph[2])
        if r.uniform() > thick + .2: continue
        root = a + t * s; y0 = y + r.uniform(-.10, .015) - (r.uniform(0, .5) * long if r.uniform() < .35 else 0); size = long * max(.25, thick) * r.uniform(.55, 1.15); hue = r.uniform(0, 1)
        for j in range(r.integers(7, 13)):
            l = size * r.uniform(.45, 1.1); w = r.uniform(.009, .021); lean = r.normal(0, .11); p = root + t * r.normal(0, .035); e = r.uniform(.006, .035); c = len(pos); bow = r.uniform(-.03, .03)
            for f, ww, d in ((0, .6, .2), (.5, 1, 1)):
                q = p + t * (lean * l * f * (1 - .4 * f) + bow * f) + o * (e * d + .004)
                for sg in (-1, 1): k = q + t * sg * w * ww / 2; pos.append((k[0], y0 - l * f, k[1])); nrm.append(unit((o[0] + t[0] * sg * .6, .1, o[1] + t[1] * sg * .6))); uv.append((hue + sg * w, hue + f * l))
            q = p + t * (lean * l * .6) + o * (e * .6 + .004); pos.append((q[0], y0 - l, q[1])); nrm.append((o[0], .1, o[1])); uv.append((hue, hue + l))
            for A, B, C in ((0, 2, 3), (0, 3, 1), (2, 4, 3)): idx += [c + A, c + B, c + C] if flip else [c + A, c + C, c + B]
    if pos: m.raw(pos, nrm, uv, idx, "frond", near)


_g = (1 + 5 ** .5) / 2
_V = np.array([(-1, _g, 0), (1, _g, 0), (-1, -_g, 0), (1, -_g, 0), (0, -1, _g), (0, 1, _g), (0, -1, -_g), (0, 1, -_g), (_g, 0, -1), (_g, 0, 1), (-_g, 0, -1), (-_g, 0, 1)]) / math.hypot(1, _g)
_T = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]


def cobbles(m, at, mat="cast_low", near=True):
    """Stones the sea has rounded, half sunk. at: (x, y, z, size)."""
    r = m.rng; pos, nrm, uv, idx = [], [], [], []
    for x, y, z, d in at:
        a = r.uniform(0, math.tau); w = d / 2 * r.uniform(.7, 1.15, 3) * (1.15, .62, .9); R = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]); V = _V * r.uniform(.82, 1.12, (12, 1)) * w @ R.T; c = len(pos); o = r.uniform(0, 1, 2)
        pos += list(V + (x, y + w[1] * r.uniform(.05, .5), z)); nrm += [unit(v / (w * w).mean() ** .5 * (1, 1.4, 1)) for v in V]; uv += [(o[0] + v[0] / 4 + v[1] / 7, o[1] + v[2] / 4 + v[1] / 7) for v in V]; idx += [c + i for t in _T for i in t]
    if pos: P = np.array(pos); I = np.array(idx).reshape(-1, 3); N = np.array(nrm); e = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (e * N[I].sum(1)).sum(1) < 0; I[bad] = I[bad][:, ::-1]; m.raw(P, N, uv, I, mat, near)


def tress(m, spots, long=(.14, .42), wide=(.018, .05), per=6, near=True):
    """Wrack that holds on to plates and frames: narrow blades that hang close over each other. spots: (point, outward, how thick 0..1)."""
    r = m.rng; pos, nrm, uv, idx = [], [], [], []; F = (0, .3, .68, 1.0); W_ = (.55, 1.0, .72, 0)
    for p, n, k in spots:
        p, n = np.asarray(p, float), unit(n); down = np.array([0, -1.0, 0]); down = unit(down - n * (down @ n)); side = unit(np.cross(n, down)); hue = r.uniform(0, 1, 2)
        for j in range(max(1, int(round(per * (.35 + k) * r.uniform(.6, 1.3))))):
            l = r.uniform(*long) * (.55 + .6 * k); w = r.uniform(*wide); a = p + side * r.normal(0, .07) + down * r.normal(0, .05); lean, bow, off = r.normal(0, .13), r.uniform(-.03, .03), r.uniform(.006, .03); c = len(pos)
            for f, ww in zip(F, W_):
                q = a + down * l * f + side * (lean * l * f + bow * math.sin(3 * f)) + n * (off * (.4 + f) + .004)
                for sg in ((-1, 1) if ww else (0,)): pos.append(q + side * sg * w * ww / 2); nrm.append(unit(n + side * sg * .45 + (0, .08, 0))); uv.append((hue[0] + .1 * j + sg * w * ww / 2, hue[1] + l * f))
            idx += [q for a_, b_, c_ in ((0, 1, 3), (0, 3, 2), (2, 3, 5), (2, 5, 4), (4, 5, 6)) for q in (c + a_, c + b_, c + c_)]
    if not pos: return
    I = np.array(idx).reshape(-1, 3); P = np.array(pos); N = np.array(nrm); e = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); bad = (e * N[I[:, 0]]).sum(1) < 0; I[bad] = I[bad][:, ::-1]; m.raw(P, N, uv, I, "weed", near)


def barnacles(m, a, b, out, n, size=(.012, .035), clump=.16, near=True):
    """Clusters of shells on the piece of wall between corners a and b (x, y, z), mostly low down on it."""
    a, b = np.asarray(a, float), np.asarray(b, float); o = unit(out); r = m.rng; along = np.array([b[0] - a[0], 0, b[2] - a[2]]); L = np.linalg.norm(along); along = along / max(L, 1e-6); up = np.cross(o, along); up = up * (np.sign(up[1]) or 1); H = (b[1] - a[1]) / max(up[1], .2)
    pos, nrm, idx = [], [], []; left = n
    while left > 0:
        c = a + along * r.uniform(0, L) + up * H * r.uniform(0, 1) ** 1.5; k = int(min(left, r.integers(5, 26))); left -= k; far = clump * r.uniform(.5, 1.6)
        for _ in range(k):
            d = r.normal(0, far, 2); p = c + along * d[0] + up * d[1]
            if not (0 < (p - a) @ up < H and 0 < (p - a) @ along < L): continue
            q = r.uniform(*size); hgt = q * r.uniform(.6, 1.1); t0 = r.uniform(0, 1); s0 = len(pos)
            for j in range(5): t = (j + t0) * math.tau / 5; v = along * math.cos(t) + up * math.sin(t); pos += [p + v * q - o * .004, p + v * q * .42 + o * hgt]; nrm += [unit(v + o * .7)] * 2
            pos.append(p + o * hgt * .55); nrm.append(o)
            for j in range(5):
                e, f = s0 + 2 * j, s0 + 2 * ((j + 1) % 5)
                for tri in ((e, f, f + 1), (e, f + 1, e + 1), (e + 1, f + 1, s0 + 10)): w = np.cross(pos[tri[1]] - pos[tri[0]], pos[tri[2]] - pos[tri[0]]); idx += tri if w @ (nrm[tri[0]] if tri[2] != s0 + 10 else o) > 0 else tri[::-1]
    if pos: m.raw(pos, nrm, [(0, 0)] * len(pos), idx, "shell", near)


kit.PLAIN.setdefault("lime", dict(color=(.092, .087, .073), rough=.9))        # old shells and what lime leaves


def crust(m, spots, size=(.012, .034), near=True):
    """Barnacles in clumps that one sees from across a dock: cones cut off at their mouths, big ones in the middle of a clump, small ones
    round it. spots: (point of the skin's own coordinates -> (place, normal), how far it reaches along and up, how many)."""
    r = m.rng; P, N, U, I, M = [], [], [], [], []
    for at, wide, high, n in spots:
        for _ in range(n):
            a, b = r.normal(0, .42, 2); f = math.exp(-3.2 * (a * a + b * b)); q = at(a * wide * .62, b * high * .62)
            if q is None: continue
            p, o = np.asarray(q[0], float), unit(q[1]); s = (size[0] + (size[1] - size[0]) * r.uniform(0, 1) ** 1.4 * (.3 + .7 * f)); h = s * r.uniform(.55, .95)
            u = unit(np.cross((0, 1, 0) if abs(o[1]) < .9 else (1, 0, 0), o)); v = np.cross(o, u); t0 = r.uniform(0, 6.28); big = s > .024; k = 5 if big else 4; tip = p + (u * r.normal(0, .25) + v * r.normal(0, .25)) * s; i0 = len(P); c = r.uniform(.06, .44), r.uniform(.56, .94)
            D_ = [u * math.cos(t0 + j * math.tau / k) + v * math.sin(t0 + j * math.tau / k) for j in range(k)]
            P += [p + d * s * r.uniform(.85, 1.1) - o * .004 for d in D_]; N += [unit(d + o * .5) for d in D_]; U += [(c[0] + s * .5 * math.cos(j * 1.2566), c[1] + s * .5 * math.sin(j * 1.2566)) for j in range(k)]
            if not big: P.append(tip + o * h); N.append(o); U.append(c); I += [(i0 + j, i0 + (j + 1) % k, i0 + k) for j in range(k)]; M += [0 if r.uniform() < .55 else 1] * k; continue
            P += [tip + d * s * .44 + o * h for d in D_] + [tip + o * h * .45]; N += [unit(d * .5 + o) for d in D_] + [o]; U += [(c[0] + s * .22 * math.cos(j * 1.2566), c[1] + s * .22 * math.sin(j * 1.2566)) for j in range(k)] + [c]; M += ([1, 1, 0] if r.uniform() < .7 else [0, 0, 0]) * k
            for j in range(k): e = (j + 1) % k; I += [(i0 + j, i0 + e, i0 + k + e), (i0 + j, i0 + k + e, i0 + k + j), (i0 + k + j, i0 + k + e, i0 + 2 * k)]
    if not P: return
    A, B, J = np.array(P), np.array(N), np.array(I); f = np.cross(A[J[:, 1]] - A[J[:, 0]], A[J[:, 2]] - A[J[:, 0]]); bad = (f * B[J].sum(1)).sum(1) < 0; J[bad] = J[bad][:, ::-1]
    M = np.array(M); U = np.array(U)
    for c in range(0, len(J), 1500):
        for w, mat in enumerate(("bits", "lime")):
            K = J[c:c + 1500][M[c:c + 1500] == w]
            if len(K): ids, inv = np.unique(K, return_inverse=True); m.raw(A[ids], B[ids], U[ids], inv.reshape(-1, 3), mat, near)


def crusts_on(m, a, b, out, n, low=.05, high=.6, big=.4, each=20, size=(.012, .032)):
    """crust() on a flat wall along its foot from a to b (x, y, z): n clumps, most of them low."""
    a, b, o = np.asarray(a, float), np.asarray(b, float), unit(out); r = m.rng; L = np.linalg.norm(b - a); t = (b - a) / max(L, 1e-6); up = np.array([0, 1.0, 0]); S = []
    for _ in range(n):
        s, y, w = r.uniform(0, L), low + (high - low) * r.uniform(0, 1) ** 1.7, big * r.uniform(.35, 1.2)
        S.append(((lambda u, v, s=s, y=y: (a + t * (s + u) + up * (y + v), o) if 0 < s + u < L and y + v > .0 else None), w, w * r.uniform(.4, .8), int(each * w / big * r.uniform(.7, 1.3))))
    crust(m, S, size)


def drain(m, x, z0, z1, y=0.0, w=.17, gone=()):
    """A slot drain along z between cast kerb stones, its grid in lengths of 1.5 m, flush with the floor; `gone`: lengths that are missing."""
    m.face([(x - w, y + .004, z0), (x + w, y + .004, z0), (x + w, y + .004, z1), (x - w, y + .004, z1)], (0, 1, 0), "seal")
    for a, b in D.segments(z0, z1, 3.0):
        for e in (-1, 1): m.box((x + e * w, y - .04, a + .006), (x + e * (w + .16), y + .014 + m.rng.uniform(0, .006), b - .006), 0, "cast", skip="b")
    for i, (a, b) in enumerate(D.segments(z0, z1, 1.5)):
        if i in gone: continue
        for e in (-w + .02, 0, w - .02): m.box((x + e - .018, y - .01, a + .01), (x + e + .018, y + .015, b - .01), 0, "steel", skip="b", near=True)
        for z in np.arange(a + .06, b - .05, .125): m.face([(x - w, y + .013, z), (x + w, y + .013, z), (x + w, y + .013, z + .055), (x - w, y + .013, z + .055)], (0, 1, 0), "steel", near=True)


# --- What broke -----------------------------------------------------------------------------------------------------------
def beam(m, pts, h, w, put, broken=(False, True), bars=7, c=.07, long=.9, base=-9.0, mat="concrete"):
    """A beam along pts (a, y) in the plane that put(a, y, k) makes of them, h thick and w wide; a broken end is rough, with bars."""
    P = [np.array(p, float) for p in pts]; r = m.rng; n = len(P); two = lambda v: unit((*v, 0))[:2]; T = [two(P[min(i + 1, n - 1)] - P[max(i - 1, 0)]) for i in range(n)]; side = lambda t: np.array([-t[1], t[0]])
    sec = [(-w / 2 + c, -h / 2), (0, -h / 2), (w / 2 - c, -h / 2), (w / 2, -h / 2 + c), (w / 2, 0), (w / 2, h / 2 - c), (w / 2 - c, h / 2), (0, h / 2), (-w / 2 + c, h / 2), (-w / 2, h / 2 - c), (-w / 2, 0), (-w / 2, -h / 2 + c)]; rings = []
    for i in range(n):
        k = 1 / max(.6, float(two(P[i] - P[i - 1]) @ T[i])) if 0 < i < n - 1 else 1.0; end = (i == 0 and broken[0]) or (i == n - 1 and broken[1]); sg = -1 if i == 0 else 1
        rings.append([(P[i] + side(T[i]) * v * k + T[i] * sg * (r.uniform(-.38, .16) * h if end else 0), kk) for kk, v in sec])
    q = lambda e: np.array(put(e[0][0], e[0][1], e[1]), float); o0 = np.array(put(0, 0, 0), float); way = lambda a, y, k: np.array(put(a, y, k), float) - o0; kw = dict(mat=mat, base=base, style="clean")
    for i in range(n - 1):
        nn = side(two(P[i + 1] - P[i]))
        for j in range(12):
            e = (j + 1) % 12; N = way(*(nn * (sec[j][1] + sec[e][1]) / 2 / h), (sec[j][0] + sec[e][0]) / 2 / w); A, B, C, E = q(rings[i][j]), q(rings[i][e]), q(rings[i + 1][e]), q(rings[i + 1][j]); m.face([A, B, C], N, **kw); m.face([A, C, E], N, **kw)
    for i, f in ((0, broken[0]), (n - 1, broken[1])):
        t = T[i] * (-1 if i == 0 else 1); R = [q(e) for e in rings[i]]; mid = [q((P[i] + t * r.uniform(-.25, .12) * h + side(t) * v, k)) for v, k in ((-h * .2, -w * .2), (h * .2, w * .15))] if f else [np.mean(R, 0)]
        for j in range(12): A, B = R[j], R[(j + 1) % 12]; m.face([A, B, min(mid, key=lambda z: np.linalg.norm(z - (A + B) / 2))], way(*t, 0), **kw)
        if not f: continue
        for A in R: m.face([A, *mid], way(*t, 0), **kw) if min(np.linalg.norm(A - z) for z in mid) > .42 * h else None
        for _ in range(bars):
            k, v = r.uniform(-.38, .38) * w, r.choice((-1, 1)) * h * r.uniform(.2, .38); p = q((P[i] - t * .3 * h + side(t) * v, k)); d = unit(way(*t, 0) + r.uniform(-.28, .28, 3)); l = long * r.uniform(.5, 1.5); e = r.uniform(-.35, .35, 3) * l
            m.tube([p, p + d * (.3 * h + l * .35), p + d * (.3 * h + l * .75) + e * .4 + (0, -.10 * l, 0), p + d * (.3 * h + l) + e + (0, -.42 * l * r.uniform(.2, 1), 0)], .017, 4, "iron", l < .8)


def broken_slab(m, a, b, t, top="floor", bars=8, long=.7, seed=None):
    """A piece of roof around the origin, about 2a by 2b (x, z), its top at t: broken all round, bars out of its sides."""
    r = m.rng if seed is None else np.random.default_rng(seed); pts = []; C = [(-a, -b), (a, -b), (a, b), (-a, b)]
    for (x0, z0), (x1, z1) in zip(C, C[1:] + C[:1]):
        k = max(2, round(math.hypot(x1 - x0, z1 - z0) / .55))
        for i in range(k): f = (i + (r.uniform(-.2, .2) if i else r.uniform(.02, .12))) / k; pts.append(np.array([x0 + (x1 - x0) * f, z0 + (z1 - z0) * f]) * r.uniform(.86, 1.0, 2))
    n = len(pts); mid = [p * r.uniform(.94, 1.07) for p in pts]; low = [p * r.uniform(.90, 1.04) for p in pts]; ym = t * r.uniform(.35, .65, n); at = lambda p, y, i: (p[i][0], y[i], p[i][1])
    for i in range(n):
        j = (i + 1) % n; o = (pts[i][0] + pts[j][0], 0, pts[i][1] + pts[j][1])
        for p, y0, q, y1 in ((low, [0] * n, mid, ym), (mid, ym, pts, [t] * n)): A, B, E, F = at(p, y0, i), at(p, y0, j), at(q, y1, j), at(q, y1, i); m.face([A, B, E], o, base=-9, style="clean"); m.face([A, E, F], o, base=-9, style="clean")
        m.face([at(pts, [t] * n, i), at(pts, [t] * n, j), (0, t, 0)], (0, 1, 0), top, base=-9); m.face([at(low, [0] * n, i), at(low, [0] * n, j), (0, 0, 0)], (0, -1, 0), base=-9)
    for i in r.choice(n, min(bars, n), False):
        o = unit((mid[i][0] / a, 0, mid[i][1] / b)); p = np.array([mid[i][0], ym[i], mid[i][1]]); l = long * r.uniform(.4, 1.3); m.tube([p - o * .1, p + o * l * .5 + (0, r.uniform(-.05, .08), 0), p + o * l * .8 + (r.uniform(-.2, .2) * l, -.18 * l, r.uniform(-.2, .2) * l), p + o * l + (r.uniform(-.3, .3) * l, -.5 * l * r.uniform(0, 1), r.uniform(-.3, .3) * l)], .015, 4, "iron", l < .5)


def debris(m, x, z, rx, rz, h, n, y=0.0, size=(.18, .75), yaw=0.0):
    """Lumps of broken concrete heaped round (x, z), the big ones in the middle. Over 0.4 m only where a solid stands."""
    r = m.rng; ca, sa = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for i in range(n):
        q, a = math.sqrt(r.uniform(0, 1)), r.uniform(0, math.tau); u, v = q * rx * math.cos(a), q * rz * math.sin(a); w = (size[0] + (size[1] - size[0]) * r.uniform(0, 1) ** 1.6 * (1.1 - q * .7)) * r.uniform(.7, 1.3, 3) * (1, .6, .8); yy = y + h * (1 - q * q) * r.uniform(.5, 1)
        spin(m, x + u * ca + v * sa, yy, z - u * sa + v * ca, r.uniform(0, 360), r.uniform(-28, 28), r.uniform(-28, 28)); lump(m, w, max(w) < .3); m.pop()


def lump(m, w, near=False):
    """A broken piece: a box whose corners moved."""
    r = m.rng; c = np.array([[x, y, z] for x in (-.5, .5) for y in (0, 1) for z in (-.5, .5)]) * w + r.uniform(-.16, .16, (8, 3)) * w; mid = c.mean(0)
    for f in ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)):
        p = c[list(f)]; o = p.mean(0) - mid; e = p.mean(0) + unit(o) * r.uniform(-.03, .09) * min(w)
        for i in range(4): m.face([p[i], p[(i + 1) % 4], e], o, base=-9, style="clean", near=near)


# --- The great portal ---------------------------------------------------------------------------------------------------
def great_portal(m, u, w, h, deep=.9, t=.6, side=1.05, head=.95, c=1.25, open_to=None, base=0.0, lamps=True, splay=.22):
    """A chamfered frame that stands out of the wall (its face at z = 0, t thick) round an opening w wide and h high. Above
    open_to it is closed: a shutter that stuck half way, and the dark behind it."""
    a = w / 2; prof = lambda e, up, cut: [(u - a - e, base), (u - a - e, h + up - cut), (u - a - e + cut, h + up), (u + a + e - cut, h + up), (u + a + e, h + up - cut), (u + a + e, base)]
    k = .1; co = c * .85; W = [(-1, 0), (-.7, .7), (0, 1), (.7, .7), (1, 0)]                  # which way each of the five sides looks from the middle
    rings = [(prof(side, head, co), .02), (prof(side, head, co), -deep + k), (prof(side - k, head - k, co), -deep), (prof(splay + k * .5, splay + k * .5, c), -deep), (prof(splay, splay, c), -deep + k * .6), (prof(.02, .02, c), -.02), (prof(0, 0, c), t + .01)]
    look = [lambda d: (*d, 0), lambda d: (*d, -1), lambda d: (0, 0, -1), lambda d: (-d[0], -d[1], -1), lambda d: (-d[0], -d[1], -.1), lambda d: (-d[0], -d[1], 0)]
    for (p, z0), (q, z1), f in zip(rings, rings[1:], look):
        for i in range(5): m.face([(*p[i], z0), (*p[i + 1], z0), (*q[i + 1], z1), (*q[i], z1)], f(W[i]), base=base)
    for sg in (-1, 1):                                       # the corners the square hole in the wall leaves open
        m.prism([(u + sg * a, h), (u + sg * (a - c), h), (u + sg * a, h - c)], "z", .02, t - .01, style="clean")
        m.weed((u + sg * a, -deep - .02), (u + sg * (a + side), -deep - .02), (0, -1), base, .7, 5); m.weed((u + sg * (a + side + .01), -deep), (u + sg * (a + side + .01), 0), (sg, 0), base, .6, 5)
        x0, x1 = sorted((u + sg * (a + splay + .06), u + sg * (a + side - .12))); m.box((x0, base + 3.99, -deep - .003), (x1, base + 4.01, -deep + .05), 0, "seal", near=True)
    if open_to:
        y = open_to; z = t * .5; m.face([(u - a, y, z), (u + a, y, z), (u + a, h - c, z), (u + a - c, h, z), (u - a + c, h, z), (u - a, h - c, z)], (0, 0, -1), "seal")
        m.face([(u - a, y, t), (u + a, y, t), (u + a, h, t), (u - a, h, t)], (0, 0, 1), style="clean"); m.box((u - a, y - .02, z - .18), (u + a, y + .24, t + .02), .03, "steel", skip="")
        for i in range(7): yy = y + .24 + i * .17; d = .05 * (i % 2) + (.05 if i == 4 else 0); m.box((u - a + .06, yy, z - .12 - d), (u + a - .06, yy + .15, z - .05), .025, "steel", skip="s")
        for sg in (-1, 1): m.box((u + sg * (a - .06) - .08, base + .02, z - .2), (u + sg * (a - .06) + .08, h - c, z + .06), .02, "steel", skip="")
        m.lathe((u - a + .3, h - .62, z - .3), "x", [(0, 0), (0, .28), (w - .6, .28), (w - .6, 0)], 14, "steel")        # the roller it hung from
        for x in (-a * .55, a * .5): m.tube([(u + x, h - .8, z - .42), (u + x + .03, y + 1.6, z - .3), (u + x + .02, y + 1.35, z - .22)], .018, 4, "iron")
    if lamps:
        q = c * .5; spin(m, u + a - q + .13, h - q + .13, -deep * .55, 0, 0, -45); m.box((-.62, -.03, -.08), (.62, .06, .08), .02, "steel", skip="t"); m.box((-.55, -.055, -.05), (.55, -.02, .05), .01, "lamp", skip="t"); m.pop()
        m.box((u - a - .06, h - c - .14, -deep * .55 - .26), (u - a + .1, h - c - .02, -deep * .55 + .26), .02, "steel", skip="w"); m.box((u - a - .02, h - c - .17, -deep * .55 - .2), (u - a + .07, h - c - .13, -deep * .55 + .2), .01, "lamp", skip="t")


def parapet(m, u0, u1, y0, tops, t=.6):
    """The broken rim of a wall (its face at z = 0, t thick): from y0 up to tops, evenly spaced, and bars out of the low places."""
    ragged(m, u0, u1, 0, t, y0, tops, "clean", -9); us = np.linspace(u0, u1, len(tops)); hi = max(tops); r = m.rng
    for u, y in zip(us, tops):
        if y > hi - .25: continue
        for _ in range(2 if hi - y < .8 else 4): p = np.array([u + r.uniform(-.3, .3), y - .05, t * r.choice((.2, .8))]); d = unit((r.uniform(-.5, .5), 1, r.uniform(-.5, .4))); l = r.uniform(.3, 1.1); m.tube([p - d * .1, p + d * l * .55, p + d * l * .8 + (r.uniform(-.2, .2), -.05, r.uniform(-.2, .2)), p + d * l + (r.uniform(-.5, .5) * l, -.35 * l, r.uniform(-.4, .4) * l)], .014, 4, "iron", l < .5)


def coping(m, u0, u1, y, t=.6, out=.09, high=.3, step=3.0, gone=()):
    """Cast stones along the top of a wall, each a little out of line."""
    for i, (a, b) in enumerate(D.segments(u0, u1, step)):
        if i not in gone: e = m.rng.uniform(-.015, .015); m.box((a + .012, y - high + .1, -out + e), (b - .012, y + .1, t + out + e), .06, style="clean", skip="")


def by_the_way(m, routes, near=5.0, rest=.15, room=0, seed=9):
    """Wrack and silt cost the same wherever they are, and there is only so much of both: thick along the ways, a little elsewhere."""
    g = np.random.default_rng(seed); W_ = [np.array([(p[0], p[1]) for p in r[2]], float) for r in routes]
    def far(c): return min(np.linalg.norm(c - (a + (b - a) * np.clip((c - a) @ (b - a) / max((b - a) @ (b - a), 1e-9), 0, 1))) for w in W_ for a, b in zip(w, w[1:]))
    m.growth = [q for q in m.growth if q[4] > 8.5 or min(far(np.asarray(q[0])[[0, 2]] * (1 - k) + np.asarray(q[1])[[0, 2]] * k) for k in (0, .25, .5, .75, 1)) < near and (np.linalg.norm(q[1] - q[0]) > 1.4 or g.random() < .5) or g.random() < rest]
    if room: m.worn = [(at, .10, box) for at, _, box in m.worn]      # the room is for the wrack, not for chips
    if room: m.limit = sum(sum(len(i) for i in v[3]) // 3 for v in m.parts.values()) + 66 * len(m.worn) + room      # counted dearer than it is: about a third of it is drawn
