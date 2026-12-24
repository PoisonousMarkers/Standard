"""The skin of the ships that lie on the flats, and of their frames: paint that has gone grey and brown, plates of different ages, rust in sheets
and in long runs under every seam. Painted over `hull` and `steel`, so that seams, rivets, boot top and growth stay where they are."""
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, zoom
from textures import OUT, sat, save

smooth = lambda x, a, b: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
load = lambda n: np.asarray(Image.open(OUT / f"{n}.jpg").convert("RGB"), "f4") / 255


def clouds(rng, shape, size, stretch=1.0):
    """Noise that tiles, about -1..1, with lumps of `size` pixels, `stretch` times as high as wide."""
    k = max(1, int(size / 6)); a = gaussian_filter(rng.normal(size=(max(4, shape[0] // k), max(4, shape[1] // k))), (size / k / 2.5 * stretch, size / k / 2.5), mode="wrap")
    a = np.asarray(Image.fromarray((a / a.std() / 2).astype("f4")).resize((shape[1], shape[0]), Image.BICUBIC)); return a


def runs(rng, H, W, count, longest, top):
    """Water has drawn rust downward: narrow streaks, dark where they begin. top(rng): the row where one starts."""
    out = np.zeros((H, W), "f4"); rows = np.arange(H)
    for _ in range(count):
        x, y = rng.integers(W), int(top(rng)) % H; n = int(longest * rng.uniform(.15, 1) ** 1.5) + 8; w = rng.uniform(1, 5); f = np.arange(n) / n; s = rng.uniform(.3, 1)
        drift = np.cumsum(rng.normal(0, .06, n)); X = np.arange(-9, 10); a = s * (1 - f)[:, None] ** 1.3 * np.exp(-((X[None] - drift[:, None]) / (w * (1 - .5 * f[:, None]))) ** 2)
        r = np.arange(y, min(H, y + n)); np.maximum.at(out, (r[:, None], (x + X)[None] % W), a[:len(r)])
    return out


def rusted(name, base, px, seams, bright, share, seed, low=0.0):
    """px: pixels to the metre. seams: rows where plates meet. share: how much of the paint is gone."""
    rng = np.random.default_rng(seed); rgb, n, mr = load(base), load(base + "_n") * 2 - 1, load(base + "_mr"); H, W = rgb.shape[:2]; c = lambda m, s=1.0: clouds(rng, (H, W), m * px, s)
    grain = rgb.mean(-1, keepdims=True); grain = grain / np.maximum(gaussian_filter(grain[..., 0], 12, mode="wrap")[..., None], 1e-3); hue = gaussian_filter(rgb, (9, 9, 0), mode="wrap")
    red = smooth(hue[..., 0] - hue[..., 2], .05, .10); green = smooth(hue[..., 1] - hue[..., 2], .012, .03) * smooth(np.arange(H)[:, None] / H, .80, .88)
    old = np.array((.192, .180, .162)) * bright; body = old * (1 + .16 * c(1.7)[..., None]) * (1 + .10 * c(.25, 5)[..., None]); boot = np.array((.175, .085, .068)) * (1 + .2 * c(.9)[..., None])
    body = body * (1 - red[..., None]) + boot * red[..., None]
    if len(seams) > 1:                                               # plates put in at different times
        for a, b in zip(seams, seams[1:]):
            x = int(rng.integers(0, 2 * px)); at = np.arange(x, x + W, W // max(1, round(W / (px * 4)))); [body.__setitem__((slice(a, b), np.arange(p, q) % W), body[a:b][:, np.arange(p, q) % W] * rng.uniform(.80, 1.18) * np.array((1, rng.uniform(.95, 1.02), rng.uniform(.90, 1.04)))) for p, q in zip(at, [*at[1:], x + W])]
    y = np.arange(H)[:, None]; under = np.max([np.exp(-np.maximum(y - s, 0) / (.45 * px)) * (y >= s - 4) for s in seams] or [np.zeros((H, 1))], 0)
    field = .55 * c(1.5) + .42 * c(.45, 1.5) + .26 * c(.12) + .15 * c(.035) + .30 * under + .45 * smooth(1 - y / H, .82, 1.0)
    cut = float(np.quantile(field[::4, ::4], 1 - share)); sheet = smooth(field, cut - .06, cut + .10); rim = np.exp(-((field - cut) / .10) ** 2)
    starts = lambda r: (seams[r.integers(len(seams))] + r.integers(-6, 7)) if seams and r.uniform() < .6 else r.integers(H)
    run = np.maximum(gaussian_filter(runs(rng, H, W, int(W / px * 34), 2.2 * px, starts), (2, .8), mode="wrap") * 1.2, 0)
    t = np.clip(.5 + .45 * c(.5) + .35 * c(.07), 0, 1)[..., None]; rust = (np.array((.108, .072, .054)) * (1 - t) + np.array((.232, .145, .094)) * t) * bright; light = np.clip(c(.16) - .55, 0, 1)[..., None]; rust = rust + light * np.array((.105, .058, .030))
    out = body * (1 - sheet[..., None]) + rust * sheet[..., None]; out = out * (1 - .35 * (rim * (1 - sheet))[..., None]); q = sat(run * .85)[..., None]; out = out * (1 - q) + np.array((.165, .098, .064)) * bright * q
    out = out * np.clip(grain, .55, 1.6); g = (green * low)[..., None]; out = out * (1 - g) + rgb * 1.5 * g
    pits = .5 * c(.05) + .5 * c(.02); gy, gx = np.gradient(gaussian_filter(sheet * (1 + .35 * pits), 1.0, mode="wrap")); nx, ny = n[..., 0] + gx * 2.2, n[..., 1] - gy * 2.2; k = np.sqrt(np.maximum(1 - np.minimum(nx * nx + ny * ny, .8), .04)); norm = np.dstack([nx, ny, k]) * .5 + .5
    rough = np.asarray(Image.fromarray(mr[..., 1]).resize((W, H), Image.BILINEAR)); rough = np.clip(rough * (1 - sheet) + .9 * sheet + .08 * run + .05, 0, 1)
    save(name, sat(out), norm, rough, 0.0)


if __name__ == "__main__":
    H = 2048; rusted("wreck", "hull", 256, [0, 510, 1022, 1534], .95, .46, 41, low=1.0); rusted("frame", "steel", 256, [], .88, .72, 43)
