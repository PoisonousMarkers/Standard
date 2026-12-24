"""The shape of the open flats between the places: tidal creeks that branch, bars of sand and shell, ledges of old mud, hollows.

flats.land() asks `shape` for it, on its own grid and in plan metres. Everything fades out where something stands that was set down
for the old, level ground: `calm` is 0 there and 1 where the ground may do as it likes."""
import math
import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates

smooth = lambda x: (lambda t: t * t * (3 - 2 * t))(np.clip(x, 0, 1))
# Places in the plan with things that were set down for level ground: x, z, radius
KEEP = [(306, 326, 13), (168, 812, 18), (236, 772, 13), (655, 338, 9), (390.6, 477.6, 3), (415, 446, 4), (711, 826, 6)]
# The ways the Pickers walk
WALKED = [((150, 205), (143, 180), (160, 150)), ((330, 420), (362, 440), (380, 400)), ((745, 440), (720, 420), (735, 380)), ((560, 575), (540, 560), (535, 585)), ((345, 700), (322, 690), (310, 715))]
# Smaller creeks of their own, away from the plan's three: they run down to the Barrage and end where they meet something
OWN = [[(48, 120), (62, 178), (40, 236), (58, 300)], [(40, 440), (30, 520), (46, 600), (30, 690), (60, 760), (140, 840)], [(306, 24), (262, 110), (206, 150), (196, 208)], [(560, 40), (585, 110), (560, 165), (575, 235)], [(812, 60), (770, 130), (800, 210), (782, 300)],
       [(880, 330), (866, 400), (840, 440)], [(300, 420), (322, 445), (300, 470)], [(860, 660), (836, 730), (770, 742), (740, 800), (690, 850)], [(560, 720), (590, 742), (640, 735), (672, 700)], [(270, 690), (262, 740), (300, 780), (330, 850)], [(560, 262), (588, 275), (640, 268)], [(390, 40), (372, 100), (345, 150)], [(720, 480), (780, 500), (834, 500)]]


def calm(X, Z, away, road, ships, level, lines):
    k = smooth((away - 5) / 12) * smooth((road - 8.8) / 6)
    for x, z, r in list(KEEP) + list(level): k = np.minimum(k, smooth((np.hypot(X - x, Z - z) - r) / 9))
    for x, z, a, L, b in ships:
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); u, v = (X - x) * c + (Z - z) * s, -(X - x) * s + (Z - z) * c
        k = np.minimum(k, smooth((np.hypot(np.maximum(np.abs(u) - b / 2, 0), np.maximum(np.abs(v) - L / 2, 0)) - 6) / 10))
    from flats import dseg
    for p, r in [(q + (q[0],), 3.5) for q in WALKED] + list(lines): k = np.minimum(k, smooth((dseg(X, Z, p) - r) / 6))
    return k * smooth((np.minimum(X, 900 - X) - 13) / 12) * smooth((Z - 6) / 14) * smooth((np.where((X > 322) & (X < 538), 862, 873) - Z) / 12)


def rills(X, Z, creek, real, free, step):
    """Side creeks as lines with a half width and a depth at each point: [(points [n, 2], half widths, depths)]."""
    rng = np.random.default_rng(1207); n = len(X); at = lambda a, x, z: float(a[int(np.clip(round(z / step), 0, n - 1)), int(np.clip(round(x / step), 0, n - 1))]); out = []; used = []
    up = np.gradient(gaussian_filter(np.minimum(creek, 90), 6), step)
    clear = lambda x, z, r, own: all(math.hypot(x - a, z - b) > r for q in used if q is not own for a, b in q)
    def grow(x, z, head, length, w, d, parent, order):
        """Walks away from the mouth, swinging from side to side, and sends out its own branches."""
        pts, s, ph, k = [(x, z)], 0.0, rng.uniform(0, 6.28), rng.uniform(17, 26); swing = rng.uniform(.65, 1.05)
        while s < length:
            t = head + swing * math.sin(s / k * math.tau * .62 + ph) - swing * math.sin(ph) * max(0, 1 - s / 14); x += 2 * math.cos(t); z += 2 * math.sin(t); s += 2
            if not (16 < x < 884 and 12 < z < 856) or at(free, x, z) < .25: break
            if s > 16 and at(creek, x, z) < 15 or s > 10 and not clear(x, z, 15 if order else 13, parent): break
            head += rng.normal(0, .05) + (.05 if order == 0 else 0) * math.sin(math.atan2(at(up[0], x, z), at(up[1], x, z)) - head); pts.append((x, z))
        if s < 16: return
        P = np.array(pts); f = np.linspace(0, 1, len(P)); out.append((P, .5 + (w - .5) * (1 - f) ** .8, .22 + (d - .22) * (1 - f) ** .7)); own = P[::2]; used.append(own)
        if order < 2:
            i = int(rng.uniform(8, 13)); sg = rng.choice((-1, 1))
            while i < len(P) - 5: t = P[i + 1] - P[i - 1]; g = 1 - f[i]; grow(*P[i], math.atan2(t[1], t[0]) + sg * rng.uniform(.75, 1.25), length * rng.uniform(.35, .6) * (.5 + .5 * g), w * (.35 + .4 * g), d * (.45 + .4 * g), own, order + 1); sg = -sg; i += int(rng.uniform(8, 16))
    from flats import curve
    for p in OWN:
        q = curve(p, 2.0); f = np.linspace(0, 1, len(q)); u = np.arange(len(q)); a, b, e = rng.uniform(0, 6.28, 3); t = np.gradient(q, axis=0); t /= np.linalg.norm(t, axis=1, keepdims=True); swing = (5.2 * np.sin(u / 7.4 + a + 1.1 * np.sin(u / 23 + b)) + 2.2 * np.sin(u / 3.3 + e)) * smooth(np.minimum(f, 1 - f) * 8)
        q = q + np.stack([-t[:, 1], t[:, 0]], 1) * swing[:, None]; out.append((q, (.5 + 2.9 * smooth(f * 1.7) * smooth((1.06 - f) * 7)) * (1 + .28 * np.sin(u / 9.7 + b) + .16 * np.sin(u / 4.1)), .30 + 1.0 * smooth(f * 2.2) * smooth((1.04 - f) * 5))); used.append(q[::2])
    for q, own in [(o[0], w) for o, w in zip(out, used)]:
        for i in range(9, len(q) - 8, 11): t = q[i + 1] - q[i - 1]; grow(*q[i], math.atan2(t[1], t[0]) + (1 if (i - 9) // 11 % 2 else -1) * rng.uniform(.8, 1.3), rng.uniform(30, 85), 1.7, .9, own, 1)
    for q in real:                                                   # and those of the plan's creeks
        for i in range(6, len(q) - 4, 6):
            for sg in (-1, 1):
                if rng.uniform() < .30: continue
                t = q[i + 1] - q[i - 1]; grow(*q[i], math.atan2(t[1], t[0]) + sg * rng.uniform(1.0, 1.7), rng.uniform(60, 140), rng.uniform(2.0, 3.2), rng.uniform(1.0, 1.5), None, 0)
    return out


def carve(X, Z, lines, step, reach=3.4):
    """How deep the side creeks cut, in metres, how near their bed is (1 in it), and how near their banks."""
    cut, bed, near = np.zeros_like(X), np.zeros_like(X), np.full_like(X, 99.0); n = len(X)
    for P, w, d in lines:
        for (a, b), w0, w1, d0, d1 in zip(zip(P, P[1:]), w, w[1:], d, d[1:]):
            r = max(w0, w1) + max(d0, d1) * reach + 6; j = slice(max(0, int((min(a[0], b[0]) - r) / step)), int((max(a[0], b[0]) + r) / step) + 2); i = slice(max(0, int((min(a[1], b[1]) - r) / step)), int((max(a[1], b[1]) + r) / step) + 2); x, z = X[i, j], Z[i, j]; e = b - a
            t = np.clip(((x - a[0]) * e[0] + (z - a[1]) * e[1]) / (e @ e), 0, 1); D = np.hypot(x - a[0] - t * e[0], z - a[1] - t * e[1]); W = w0 + (w1 - w0) * t; H = d0 + (d1 - d0) * t
            cut[i, j] = np.maximum(cut[i, j], H * smooth(1 - (D - W) / (H * reach))); bed[i, j] = np.maximum(bed[i, j], smooth(1.5 - D / W)); near[i, j] = np.minimum(near[i, j], np.maximum(D - W, 0))
    return cut, bed, near


def stretched(noise_seed, X, Z, along, across, turn, step):
    """Noise with lumps that are longer one way: bars lie across the way the ebb runs."""
    rng = np.random.default_rng(noise_seed); c, s = np.cos(turn), np.sin(turn); u, v = X * c + Z * s, -X * s + Z * c; q = 6; m = int(1500 * q / across) + 40; k = int(1500 * q / along) + 40
    a = gaussian_filter(rng.normal(size=(m, k)), q / 2.6, mode="wrap"); a /= a.std() * 2
    return map_coordinates(a, [(v + 700) / across * q % (m - 1), (u + 700) / along * q % (k - 1)], order=1, mode="nearest")


def fill(X, Z, there, free, step, rough, gap=23.0):
    """Bars of their own where nothing else is within `gap` metres: low crescents, their steep side toward the Barrage. 0..1."""
    from scipy.ndimage import distance_transform_edt
    rng = np.random.default_rng(88); out = np.zeros_like(X); d = distance_transform_edt(~there) * step
    for _ in range(60):
        i = int(np.where(free > .85, d, 0).argmax()); j = np.unravel_index(i, X.shape)
        if d[j] < gap or free[j] < .85: break
        x, z = X[j] + rng.uniform(-4, 4), Z[j] + rng.uniform(-4, 4); a, L, w = rng.normal(.16, .4), rng.uniform(17, 27), rng.uniform(6, 8.5); c, s = math.cos(a), math.sin(a); u, v = (X - x) * c + (Z - z) * s, -(X - x) * s + (Z - z) * c; v = v + rng.uniform(.006, .016) * u * u
        r = np.sqrt((u / L) ** 2 + (v / np.where(v > 0, w * .75, w * 1.35)) ** 2) + rough; out = np.maximum(out, smooth((1 - r) * 1.7) * rng.uniform(.8, 1)); d = np.minimum(d, np.hypot(np.maximum(np.abs(u) - L * .8, 0), v))
    return out
