"""The pictures every place shares: python textures.py [name ...]    (NumPy and Pillow)

Everything repeats without a seam in u; all but the gradients (cast_low, hull) repeat in v as well. Colours are sRGB,
`_n` are tangent-space normals with green up, `_mr` has roughness in green and metal in blue. A dry, overcast day with damp
places: the game wets them further. Noise is made in frequency space, which repeats by itself.

The four layers of the ground are written twice: as above for pieces in the sites, and for the terrain as `<name>_t.png`
(colour, height in alpha: the higher of two layers shows first) and `<name>_tn.png` (normal, roughness in alpha).
"""
from pathlib import Path
import sys
import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parents[2] / "assets/textures/env"
sat = lambda x: np.clip(x, 0, 1)
mix = lambda a, b, t: a + (b - a) * t[..., None]
smooth = lambda x, a, b: (lambda t: t * t * (3 - 2 * t))(sat((x - a) / (b - a)))


class Canvas:
    """width x height metres in w x h pixels. Row 0 is the top; `z` is metres above the bottom."""

    def __init__(s, seed, w, h, width, height):
        s.rng, s.w, s.h, s.width, s.height = np.random.default_rng(seed), w, h, width, height
        fx = np.fft.rfftfreq(w, width / w)[None, :]
        fy = np.fft.fftfreq(h, height / h)[:, None]
        s.fx, s.fy = fx.astype("f4"), fy.astype("f4")
        s.z = ((h - 1 - np.arange(h)) + .5).reshape(-1, 1).astype("f4") * height / h
        s.x = (np.arange(w) + .5).reshape(1, -1).astype("f4") * width / w

    def noise(s, size, tall=1.0, slope=1.6):
        """Mean 0, deviation 1. `size`: metres of the largest blobs; `tall` under 1 draws them out upright; `slope`: more is softer."""
        f = np.sqrt((s.fx * size) ** 2 + (s.fy * size / tall) ** 2)
        shape = np.where(f < .7, 0, 1 / np.maximum(f, .7) ** slope)
        a = np.fft.irfft2(np.fft.rfft2(s.rng.standard_normal((s.h, s.w)).astype("f4")) * shape, s=(s.h, s.w)).astype("f4")
        return (a - a.mean()) / a.std()

    def specks(s, per_m2, r0, r1):
        """Round dots with radii in metres, as heights 0..1."""
        out = np.zeros((s.h, s.w), "f4")
        px = s.w / s.width
        for _ in range(int(per_m2 * s.width * s.height)):
            r = s.rng.uniform(r0, r1) * px
            cx, cy = s.rng.uniform(0, s.w), s.rng.uniform(0, s.h)
            n = int(r) + 2
            yy, xx = np.mgrid[-n:n + 1, -n:n + 1]
            ix, iy = (int(cx) + xx) % s.w, (int(cy) + yy) % s.h
            d = np.hypot(xx - cx % 1, yy - cy % 1) / r
            out[iy, ix] = np.maximum(out[iy, ix], sat(1 - d * d))
        return out

    def dots(s, x, z, r, wrap_v=True):
        """Round cones at places and with radii in metres: height 0..1, and which cone (a random number each)."""
        out, who = np.zeros((s.h, s.w), "f4"), np.zeros((s.h, s.w), "f4")
        px = s.w / s.width
        for cx, cy, q, k in zip(np.asarray(x) * px, s.h - np.asarray(z) * px, np.asarray(r) * px, s.rng.random(len(x))):
            n = int(q) + 2
            yy, xx = np.mgrid[-n:n + 1, -n:n + 1]
            iy = int(cy) + yy
            if not wrap_v and (iy[0, 0] < 0 or iy[-1, 0] >= s.h): continue
            iy, ix = iy % s.h, (int(cx) + xx) % s.w
            d = sat(1 - np.hypot(xx - cx % 1, yy - cy % 1) / q * (1 + .18 * np.sin(np.arctan2(yy, xx) * 2 + k * 40) + .10 * np.sin(np.arctan2(yy, xx) * 3 + k * 90)))
            up = d > out[iy, ix]
            out[iy[up], ix[up]], who[iy[up], ix[up]] = d[up], k
        return out, who

    def strands(s, x, z, angle, length, width, bend=.6, wrap_v=True):
        """Narrow fronds that grow from (x, z), the later ones over the earlier. angle 0 hangs down. Metres and radians.
        Gives how round (0 where there is none), a random number for each frond, and how far along it we are."""
        lie, who, far = (np.zeros((s.h, s.w), "f4") for _ in range(3))
        px = s.w / s.width
        x, z, angle, length, width = (np.broadcast_to(np.asarray(a, "f4"), np.shape(x)) for a in (x, z, angle, length, width))
        steps, sides = int(length.max() * px * 1.15) + 2, int(width.max() * px * 1.6) + 3
        t = np.linspace(0, 1, steps, dtype="f4")[None, :]
        k = np.linspace(-1, 1, sides, dtype="f4")[None, None, :]
        for i in range(0, len(x), 3000):
            a, L, W = angle[i:i + 3000, None], length[i:i + 3000, None], width[i:i + 3000, None]
            n = len(a)
            turn, wave, own = (s.rng.standard_normal((n, 1)).astype("f4") for _ in range(3))
            way = a + bend * turn * t + .35 * bend * np.sin(t * (7 + 2 * wave) + own * 9)
            u = x[i:i + 3000, None] + np.cumsum(np.sin(way), 1) * L / steps
            v = z[i:i + 3000, None] - np.cumsum(np.cos(way), 1) * L / steps
            wide = W / 2 * sat(t * 6 + .35) * sat((1 - t) * 5 + .25) * (1 + .35 * np.sin(t * L * 150 + own * 5))    # bladders
            iu = np.floor((u[..., None] + np.cos(way)[..., None] * wide[..., None] * k) * px).astype(np.int32) % s.w
            iv = s.h - 1 - np.floor((v[..., None] + np.sin(way)[..., None] * wide[..., None] * k) * px).astype(np.int32)
            ok = np.ones(iv.shape, bool) if wrap_v else (iv >= 0) & (iv < s.h)
            iv %= s.h
            put = lambda out, a: out.__setitem__((iv[ok], iu[ok]), np.broadcast_to(a, iv.shape)[ok])
            put(lie, np.sqrt(1.02 - k * k)), put(who, s.rng.random((n, 1, 1)).astype("f4") * .98 + .02), put(far, t[..., None])
        return lie, who, far

    def runs(s, starts, reach=1.2, size=.10, much=.6):
        """Water that ran down from these heights: 0..1, streaks of up to a few times `reach` metres."""
        out = np.zeros((s.h, s.w), "f4")
        bow = np.round(s.noise(1.5, .3, 2.2) * .012 * s.w / s.width).astype(int)
        col = (np.arange(s.w)[None, :] + bow) % s.w
        for z0 in starts:
            f = s.fx[0]
            line = lambda size, slope: (lambda a: (a - a.mean()) / a.std())(np.fft.irfft(np.fft.rfft(s.rng.standard_normal(s.w)) * np.where(f * size < .7, 0, 1 / np.maximum(f * size, .7) ** slope), s.w)).astype("f4")
            amount = sat(line(size, .8) * .5 + line(1.6, 1.5) * .5 - 1 + much)
            long = reach * (.25 + sat(line(size * .6, .6) * .5 + .5) * 1.4)
            d = (z0 - s.z) % s.height
            out = np.maximum(out, amount[col] * np.exp(-d / long[col]) * smooth(d, 0, .04))
        return sat(out)

    def normal(s, height, wrap_v=True):
        """`height` in metres."""
        px, py = s.width / s.w, s.height / s.h
        dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * px)
        dy = (np.roll(height, 1, 0) - np.roll(height, -1, 0)) / (2 * py)
        if not wrap_v:
            dy[[0, -1]] = 0
        n = np.stack([-dx, -dy, np.ones_like(dx)], -1)
        return n / np.linalg.norm(n, axis=-1, keepdims=True) * .5 + .5


def save(name, colour=None, normal=None, rough=None, metal=0.0):
    OUT.mkdir(parents=True, exist_ok=True)
    put = lambda a, end, q: Image.fromarray((sat(a) * 255 + .5).astype(np.uint8)).save(OUT / f"{name}{end}.jpg", quality=q, subsampling=0 if end == "_n" else 2)
    if colour is not None: put(colour, "", 86)
    if normal is not None: put(normal, "_n", 80)
    if rough is not None:
        m = np.broadcast_to(np.asarray(metal, "f4"), rough.shape)
        put(np.stack([np.ones_like(rough), rough, m], -1), "_mr", 82)
    if colour is not None:
        mean = (colour.reshape(-1, 3).mean(0) * 255).astype(int)
        print(f"{name:12s} mean #{mean[0]:02x}{mean[1]:02x}{mean[2]:02x}  roughness {rough.mean() if rough is not None else 0:.2f}")


def save_layer(name, c, rgb, h, rough):
    """The same ground for the terrain: half the size, with height and roughness in the alphas."""
    half = lambda a: (a[::2, ::2] + a[1::2, ::2] + a[::2, 1::2] + a[1::2, 1::2]) / 4
    lo, hi = np.percentile(h, (1, 99))
    n = c.normal(h)
    n[..., 2] = 1                                       # the terrain works it out
    for end, a, w in (("_t", rgb, sat((h - lo) / max(hi - lo, 1e-6))), ("_tn", n, rough)):
        a = np.round(sat(half(np.dstack([a, w]))) * 255).astype(np.uint8)
        a[..., 3] &= 0xFC
        Image.fromarray(a, "RGBA").save(OUT / f"{name}{end}.png", optimize=True)


rgbf = lambda *a: np.array(a, "f4")
CONCRETE = rgbf(.385, .374, .345)
STONE = rgbf(.33, .325, .31)
SILT = rgbf(.240, .227, .206)
WRACK_DARK, WRACK = rgbf(.045, .042, .026), rgbf(.165, .152, .070)       # bladderwrack, from the shade to the tips
SLIME = rgbf(.150, .158, .082)
SHELL = rgbf(.415, .395, .355)
RUST_DARK, RUST = rgbf(.125, .095, .078), rgbf(.255, .178, .128)


def spread(c, field, per_m2):
    """Random places (x, z), as many as `field` 0..1 says there."""
    n = int(per_m2 * c.width * c.height)
    x, z = c.rng.uniform(0, c.width, n), c.rng.uniform(0, c.height, n)
    keep = c.rng.random(n) < field[np.minimum(((c.height - z) * c.h / c.height).astype(int), c.h - 1), (x * c.w / c.width).astype(int)]
    return x[keep], z[keep]


def cracks(c, many, angle=0.0, spread=.35):
    """A few thin lines that wander, 0..1: mostly upright on walls, any way on floors."""
    n = round(many * c.width * c.height)
    long = c.rng.uniform(.5, 2.4, n)
    lie, _, far = c.strands(c.rng.uniform(0, c.width, n), c.rng.uniform(0, c.height, n), angle + c.rng.normal(0, spread, n), long, .009, .9)
    fork = c.strands(c.rng.uniform(0, c.width, n), c.rng.uniform(0, c.height, n), angle + c.rng.normal(0, spread * 2, n), long * .3, .006, 1.2)[0]
    line = np.maximum(lie * (1 - far * .6), fork * .5)
    return sat(line * (.55 + .5 * c.noise(.12)))


def concrete(c, boards=True, starts=(1, 3, 5, 7), damp=0.0, spalls=1.75):
    """Bare cast concrete: colour, height and roughness."""
    cloud, blot, grain = c.noise(5), c.noise(1.1), c.noise(.10, slope=.7)
    tone = cloud * .018 + blot * .017 + grain * .015
    h = grain * .00035 + blot * .0009
    wood = 0
    if boards:   # the marks of the formwork, boards of about 0.16 m, with a pour joint every 2 m
        n = round(c.width / .16)
        k = np.floor(c.x / c.width * n).astype(int)
        t = c.x / c.width * n - k
        edge = np.exp(-(np.minimum(t, 1 - t) / .05) ** 2)
        lift = np.floor((c.z + 1) % c.height / 2).astype(int)
        each = c.rng.standard_normal((8, n)).astype("f4")[lift, k]
        wood = c.noise(.035, .05, .9)
        tone = tone + each * .015 + wood * .009 - edge * .030 * (.6 + .4 * sat(blot))
        h = h + each * .0014 + wood * .00025 - edge * .0022 * (1 + .5 * blot)
        joint = np.exp(-(((c.z + 1) % 2 - 1) / .014) ** 2) * (.75 + .25 * c.noise(.4))
        tone, h = tone - joint * .075, h - joint * .004
        # holes of the tie rods
        gx, gy = (c.x + .6) % 1.6 - .8, (c.z + .5) % 2 - 1
        d = np.hypot(gx, gy)
        hole = sat(1 - (d / .032) ** 4)
        tone, h = tone - hole * .17 - np.exp(-((d - .045) / .012) ** 2) * .03, h - hole * .012
        tone = tone - np.exp(-(gx / .022) ** 2) * sat(-gy * 3) * sat(1 + gy / .6) * sat(c.noise(1.3) + .3) * .06
    pores = c.specks(60, .003, .012)
    line = cracks(c, .16 if boards else .22, 0 if boards else 1.0, .35 if boards else 1.6)
    tone, h = tone - pores * .10 - line * .13, h - pores * .0028 - line * .004
    rgb = CONCRETE + tone[..., None] * rgbf(1.0, .99, .95)
    # places where the skin came off and the stones show
    chip = c.noise(.8, slope=1.5) + c.noise(.12) * .13
    spall = smooth(chip, spalls + .55, spalls + .62) if spalls else np.zeros_like(h)
    stones, own = c.dots(*spread(c, sat(spall), 900), c.rng.uniform(.006, .017, int(900 * c.width * c.height)))
    rgb = mix(rgb, mix(CONCRETE * .74 + (grain * .02)[..., None], STONE * (.7 + own * .5)[..., None], smooth(stones, .05, .3)), spall * .95)
    h = h - spall * .014 + spall * smooth(stones, 0, .6) * .008
    # damp: large soft areas, and what ran down
    low = c.noise(4.2, .75, 2.0) * .8 + c.noise(1.0, .6) * .22 + damp
    wet = smooth(low, -.3, 1.0)
    run = c.runs(starts, 1.0, .09, .55)
    dirt = c.runs(starts, 1.7, .30, .75)
    dark = sat(wet * .72 + run * .95 + dirt * .5)
    rgb = rgb * (1 - dark[..., None] * rgbf(.47, .455, .43))
    lime = c.runs(starts, .7, .06, .02) * .5
    rgb = mix(rgb, rgbf(.47, .465, .435), lime)
    rust = c.runs(starts, .8, .07, -.25)
    rgb = mix(rgb, RUST * .95, rust * .8)
    r = .84 + grain * .02 - dark * .42 + line * .05 + spall * .1
    return rgb, h, r


def cast():
    """Concrete above the weed, 8 x 8 m."""
    c = Canvas(11, 2048, 2048, 8, 8)
    rgb, h, r = concrete(c)
    save("cast", rgb, c.normal(h), r)


def barnacles(c, field, clusters, many, wrap_v=False):
    """Crusts of them where `field` allows: height 0..1 and a number for each shell."""
    x, z = spread(c, field, clusters)
    n = c.rng.integers(many // 5, many, len(x)); wide = c.rng.uniform(.03, .13, len(x))
    i = np.repeat(np.arange(len(x)), n)
    d = np.abs(c.rng.standard_normal(len(i))) * wide[i]; a = c.rng.uniform(0, 6.283, len(i))
    return c.dots(x[i] + d * np.cos(a), z[i] + d * np.sin(a) * 1.2, c.rng.uniform(.005, .013, len(i)) * (1.25 - d / wide[i] * .25), wrap_v)


def drowned(c, rgb, h, r, top, full):
    """What the sea left, from the ground up: silt, bladderwrack, barnacles, slime, and damp with old tide marks above it.
    `full`: the wrack is dense below this height, and the slime ends about `top`."""
    drip = c.noise(.10, .06, 1.0)
    edge = full + (top - full) * (.62 + .30 * c.noise(2.4, .5) + .16 * drip)
    # damp that climbs above the weed, and the marks of the tides in it
    climb = smooth(top * 1.18 + .25 * c.noise(1.8) + .10 * drip - c.z, -.25, .7)
    rgb = rgb * (1 - climb[..., None] * rgbf(.36, .34, .36))
    r = r - climb * .22
    for mark, much in ((top + .10, .5), (top * .86, .35)):
        d = c.z - mark - c.noise(1.6, 1, 2.2) * .035
        line = np.exp(-(d / .016) ** 2) * sat(.6 + .5 * c.noise(.5)) + sat(1 - d / .22) * (d > 0) * .25
        rgb = mix(rgb, rgbf(.43, .42, .38) * (.85 + .15 * climb)[..., None], sat(line) * much * .55)
    # slime: a thin wet film with a soft edge that runs
    film = smooth(edge - c.z, -.30, .55) * sat(.80 + .22 * c.noise(.5) + .16 * drip)
    slick = c.noise(.06, .12, 1.0)
    rgb = mix(rgb, mix(rgb * rgbf(.62, .66, .42), SLIME * (.82 + .16 * slick + .14 * c.noise(.45))[..., None], sat(film * 1.25 - .12)), film * .92)
    h = h + film * (.002 + slick * .0009)
    r = r + (.40 - r) * film
    # bladderwrack, hanging, the upper over the lower
    clump = c.noise(.9, .8) * .30 + c.noise(.25) * .16
    grow = sat(smooth((edge - .16 - c.z) / max(top - full, .3) * .8 + clump, .16, .70))
    x, z = spread(c, np.broadcast_to(grow, h.shape), 1500)
    order = np.argsort(z + c.rng.normal(0, .10, len(z))); x, z = x[order], z[order]
    size = sat(.45 + .55 * (top - z) / top) * min(1, .55 + top * .15)
    lie, who, far = c.strands(x, z, c.rng.normal(0, .22, len(x)), c.rng.uniform(.10, .36, len(x)) * size, c.rng.uniform(.008, .021, len(x)), .55, False)
    there = lie > 0
    body = mix(np.broadcast_to(WRACK_DARK, rgb.shape), WRACK * (.65 + .7 * who)[..., None], sat(.10 + .62 * far ** 1.4 + .25 * (lie - .6)) * (.45 + .55 * who))
    body = body * (.72 + .34 * lie + .10 * c.noise(.7))[..., None] * (.62 + .38 * smooth(c.z, .0, 1.2))[..., None]
    rgb = mix(rgb, body, there * sat(.80 + .3 * grow))
    h = h + there * (.002 + lie * .0015 + who * .0012)
    r = np.where(there, .54 - lie * .10 + who * .08, r)
    # barnacles: dull crusts, thick at the foot and thinner upward
    where = sat(c.noise(.8) * .55 + .35) * smooth(c.z, .02, .25) * sat((top * .92 - c.z) / (top * .92)) ** 1.6
    d, own = barnacles(c, np.broadcast_to(where, h.shape), 16, 50)
    crust = smooth(d, .02, .16)
    tone = SHELL * ((.50 + .42 * own) * (.70 + .5 * smooth(d, .05, .45)) * (1 - .80 * smooth(d, .62, .80)) * (.92 + .10 * c.noise(.04, slope=.6)))[..., None]
    rgb, h, r = mix(rgb, tone, crust), h + crust * .004 + smooth(d, .0, .6) * .008 * (1 - .8 * smooth(d, .62, .8)), r + (.74 - r) * crust
    # silt at the foot, thrown up and left in the folds
    ragged = c.noise(1.6) * .05 + c.noise(.3) * .035
    silt = smooth(.17 + ragged - c.z, -.03, .13)
    dust = sat(smooth(.7 - c.z + ragged * 4, 0, .7) * .22 * (1 - lie * .5))
    rgb = mix(rgb, SILT * (.86 + .09 * c.noise(.4) + .05 * c.noise(.04, slope=.7))[..., None], sat(silt * .94 + dust))
    return rgb, h * (1 - silt * .8), r + (.45 - r) * silt


def cast_low():
    """Concrete from the ground up. 16 m wide; the lower half of the picture is 0 to 4 m of big walls (weed to 3 m), the
    upper half the same of loose pieces (weed to 1.4 m). Both end in the bare concrete of `cast`."""
    halves = []
    for seed, top, full in ((22, 1.18, .30), (21, 2.75, .85)):       # row 0 is the top of the picture
        c = Canvas(seed, 4096, 1024, 16, 4)
        rgb, h, r = concrete(c, starts=(1, 3))
        rgb, h, r = drowned(c, rgb, h, r, top, full)
        halves.append((rgb, c.normal(h, False), r))
    save("cast_low", *(np.concatenate([a, b]) for a, b in zip(*halves)))


def floor():
    """Wet yard and hall floors: slabs of 4 m, a film of silt and water in the low places, 8 x 8 m."""
    c = Canvas(31, 2048, 2048, 8, 8)
    rgb, h, r = concrete(c, boards=False, starts=(), spalls=2.0)
    slab = c.rng.standard_normal((2, 2)).astype("f4")[(c.z // 4).astype(int) % 2, (c.x // 4).astype(int) % 2]
    rgb = rgb * (.80 + slab * .05)[..., None]
    near = np.minimum(np.abs((c.x + 2) % 4 - 2), np.abs((c.z + 2) % 4 - 2))
    joint = np.exp(-(near / .013) ** 2)
    low = c.noise(3.4, slope=2.3) * .70 + c.noise(1.1, slope=2) * .20 + c.noise(.12) * .05 - sat(1 - near / .5) * -.25
    film = smooth(low, -.35, 1.45)                                     # silt, thin at its edge
    water = smooth(low + c.noise(.35) * .06, .30, .62)                # and still wet in the middle
    wear = c.noise(.5, slope=1.2)
    h = h - joint * .007
    rgb = rgb - (joint * .15 * (1 - film * .5))[..., None]
    rgb = mix(rgb, SILT * (.92 + .07 * c.noise(.5) + .07 * c.noise(.05, slope=.7) + .05 * wear)[..., None], film * .62)
    rgb = rgb * (1 - water * .30)[..., None]
    h = mix(h[..., None], (c.noise(.2, slope=1.6) * .0003)[..., None], water * .85)[..., 0]
    r = (r - .10) * (1 - film * .25)
    r = r + (.13 + .05 * wear * sat(wear) - r) * water * .92
    # tufts in the joints and what the sea dropped
    grow = sat(sat(1 - near / .035) * (c.noise(.8) > 1.1) * 1.6 + smooth(c.noise(1.2) + c.noise(.25) * .25, 2.4, 2.7))
    x, z = spread(c, grow, 2200)
    lie, who, far = c.strands(x, z, c.rng.uniform(0, 6.28, len(x)), c.rng.uniform(.03, .13, len(x)), c.rng.uniform(.007, .013, len(x)), 1.2)
    there = lie > 0
    rgb = mix(rgb, mix(np.broadcast_to(WRACK_DARK, rgb.shape), WRACK * .9, sat(who * .6 + far * .3)) * (.7 + .3 * lie)[..., None], there * .92)
    bits = c.dots(*spread(c, np.full_like(h, 1), 5), c.rng.uniform(.004, .012, 400))[0]
    rgb = mix(rgb, SHELL * .9, smooth(bits, .1, .3) * .8)
    save("floor", rgb, c.normal(h + there * lie * .004 + bits * .003), np.where(there, .4, sat(r)))


def rusted(c, rgb, rust, grain, bright=.8):
    """Rust with a dark heart and a scraped, bright edge."""
    core = smooth(rust, .35, .9)
    rim = np.exp(-((rust - .16) / .09) ** 2) * sat(c.noise(.25) * .8 + .2)
    rgb = mix(rgb, rgbf(.37, .375, .37), rim * bright * .7)
    return mix(rgb, mix(RUST * (1 + grain * .16)[..., None], RUST_DARK * (1 + grain * .2)[..., None], sat(core * .9 + c.noise(.3) * .22)), smooth(rust, .18, .38) * .93)


def steel():
    """Painted steel that lay in the sea, 4 x 4 m: scraped, dull rust, salt."""
    c = Canvas(41, 1024, 1024, 4, 4)
    cloud, grain = c.noise(2.0), c.noise(.05, slope=.7)
    run, down = c.runs((1.2, 2.5, 3.8), .5, .05, .45), c.noise(.20, .06, 1.2)
    rgb = rgbf(.180, .184, .180) + (cloud * .016 + grain * .009 + c.noise(.5) * .010 - run * .05)[..., None]
    scratch = np.zeros_like(cloud)
    n = 170
    lie, who, _ = c.strands(c.rng.uniform(0, 4, n), c.rng.uniform(0, 4, n), c.rng.choice([0, 1.57], n) + c.rng.normal(0, .5, n), c.rng.uniform(.03, .35, n), .005, .12)
    rgb = mix(rgb, rgbf(.31, .315, .31), (lie > 0) * (.25 + .4 * who))
    rust = smooth(c.noise(.55) * .70 + down * .45 + c.noise(.09) * .28 + c.noise(1.7) * .35, 1.0, 2.0)
    rgb = rusted(c, rgb, rust, grain)
    rgb = mix(rgb, RUST * .8, c.runs((.6, 1.9, 3.1), .35, .04, -.05) * .6)
    salt = sat(c.runs((1.0, 2.2, 3.5), .4, .06, .1) * .5 + smooth(c.noise(.4) + grain * .3, 1.5, 2.6) * .35)
    rgb = mix(rgb, rgbf(.42, .42, .405), salt * .7)
    eaten = smooth(rust, .15, .45)
    save("steel", rgb, c.normal(grain * .00025 - eaten * .0014 + eaten * c.noise(.03, slope=.6) * .0005 + c.noise(.8) * .0012), sat(.48 + eaten * .34 + cloud * .04 + salt * .2 - run * .12), sat(.45 - eaten * .45 - salt * .3))


def hull():
    """Ship side from the keel up, 16 x 8 m: barnacles and weed, a worn band of brown red, then dark plates."""
    c = Canvas(51, 4096, 2048, 16, 8)
    grain, cloud = c.noise(.05, slope=.7), c.noise(3.0)
    run = c.runs((2.1, 4.1, 6.1, 7.9), 1.2, .10, .45)
    rgb = rgbf(.142, .149, .153) + (cloud * .013 + grain * .008 + c.noise(.6) * .008 - run * .035)[..., None]
    worn = smooth(c.noise(1.1, .7) * .6 + c.noise(.2) * .35 + c.noise(.05) * .15, .55, 1.3)
    red = rgbf(.158, .094, .083) + (cloud * .012 + grain * .010 + c.noise(.5) * .010 - run * .03)[..., None]
    rgb = mix(rgb, red, smooth(2.45 - c.z + c.noise(4) * .02, -.02, .02) * (1 - worn * .75))
    h = grain * .0003 + c.noise(1.4) * .0040
    for a, step in ((np.broadcast_to(c.x, h.shape), 4), (np.broadcast_to(c.z, h.shape), 2)):          # welded plates
        w = np.exp(-(((a + step / 2) % step - step / 2) / .016) ** 2)
        h, rgb = h + w * .004, rgb - (w * .025)[..., None]
    rust = smooth(c.noise(.8) * .62 + c.noise(.3, .05, 1.2) * .5 + c.noise(.10) * .22, 1.2, 2.2)
    rgb = rusted(c, rgb, rust, grain, .5)
    rgb = mix(rgb, RUST * .85, c.runs((2.0, 4.0, 6.0, 7.6), .9, .07, -.1) * .75)
    salt = c.runs((3.4, 5.0, 6.8, 7.8), 1.1, .05, .02) * .55 * smooth(c.z, 1.6, 4)
    rgb = mix(rgb, rgbf(.40, .40, .385), salt)
    r = .50 + smooth(rust, .15, .45) * .32 + cloud * .03 - run * .12 + salt * .2
    rgb, h, r = drowned(c, rgb, h, r, 1.7, .45)
    save("hull", rgb, c.normal(h, False), sat(r), 0.0)


def cable():
    """Black sea cable: u runs round it, v along it, 1 x 2 m."""
    c = Canvas(61, 512, 1024, 1, 2)
    wind = np.sin((c.z * 34 + c.x * 1) * 2 * np.pi)
    each = c.rng.standard_normal(68).astype("f4")[np.floor(c.z * 34 + c.x).astype(int) % 68]
    silt = smooth(c.noise(.5) + c.noise(.1) * .4 - wind * .25, .5, 1.9)
    slime = smooth(c.noise(.45) + c.noise(.08) * .3, .7, 1.7)
    rgb = rgbf(.058, .060, .060) + (wind * .010 + each * .006 + c.noise(.03, slope=.7) * .008)[..., None]
    rgb = mix(mix(rgb, SILT * .72, silt * .55), SLIME * .75, slime * .75)
    d, own = barnacles(c, (c.noise(.4) > 1.0).astype("f4") * .8, 16, 30, True)
    crust = smooth(d, .05, .2)
    rgb = mix(rgb, SHELL * ((.5 + .4 * own) * (1 - .5 * smooth(d, .72, .9)))[..., None], crust)
    save("cable", rgb, c.normal(wind * .0014 + crust * .004), .34 + silt * .28 + slime * .04 + crust * .4)


# --- The ground: a seabed that was under water this morning ------------------------------------------------------------
WATER = rgbf(.74, .755, .745)                                # what standing water does to the colour under it


def seabed(name, c, rgb, h, rough, level, shells=6, stones=3, scraps=.25, sites=None):
    """Adds what lies about, fills the hollows below `level` (metres, a field) with water, and writes both kinds of files."""
    n = int(shells * 64)
    bits, own = c.dots(c.rng.uniform(0, 8, n), c.rng.uniform(0, 8, n), c.rng.uniform(.004, .015, n))
    rgb, h = mix(rgb, SHELL * (.70 + .45 * own)[..., None], smooth(bits, .08, .3) * .9), h + smooth(bits, 0, .5) * .005
    n = int(stones * 64)
    rock, own = c.dots(c.rng.uniform(0, 8, n), c.rng.uniform(0, 8, n), c.rng.uniform(.008, .032, n) * c.rng.uniform(.4, 1, n))
    on = smooth(rock, .05, .2)
    rgb, h, rough = mix(rgb, STONE * (.42 + .5 * own)[..., None], on), h + np.sqrt(rock) * .014, rough + (.55 - rough) * on
    if scraps:                                              # weed the tide dropped: small heaps, combed one way
        heap = smooth(c.noise(.9) * .85 + c.noise(.2) * .3, 2.05 - scraps * 2, 2.5 - scraps * 2)
        x, z = spread(c, heap, 1500)
        lie, who, far = c.strands(x, z, c.rng.normal(.6, .9, len(x)), c.rng.uniform(.06, .26, len(x)), c.rng.uniform(.007, .015, len(x)), 1.3)
        there = lie > 0
        rgb = mix(rgb, mix(np.broadcast_to(WRACK_DARK, rgb.shape), WRACK * .95, sat(who * .7 + far * .2)) * (.65 + .4 * lie)[..., None], there * .95)
        h, rough = h + there * (.004 + lie * .005), np.where(there, .40, rough)
    deep = level - h                                        # metres of water
    damp = smooth(deep, -.012, .0)
    rgb = rgb * (1 - .26 * damp)[..., None]
    rough = rough + (.32 - rough) * damp * .8
    wet = smooth(deep, .0, .0022)
    rgb = mix(rgb, rgb * WATER * (1 - .35 * smooth(deep, 0, .02))[..., None], wet)
    rough = rough + (.05 - rough) * wet
    h = h + np.maximum(deep, 0) * wet
    rough = sat(rough)
    save(name, *((rgb, c.normal(h), rough) if sites is None else sites(rgb, h, rough)))
    save_layer(name, c, rgb, h, rough)
    print(f"{'':12s} {100 * (wet > .5).mean():.0f}% under water")


def tones(c, big=.055, small=.035):
    return 1 + big * 1.4 * c.noise(3.2) + small * c.noise(.5) + .045 * c.noise(.03, slope=.6)


def worm_casts(c, per_m2, r0=.010, r1=.024):
    """Little coiled piles, in groups."""
    x, z = spread(c, sat(c.noise(1.2) * .6 + .3), per_m2)
    d, own = c.dots(x, z, c.rng.uniform(r0, r1, len(x)))
    return d * (.75 + .25 * np.sin(d * 24 + own * 9)), own


def sand():
    """Ripples left by the ebb, 0.15 to 0.2 m apart, with water in the hollows."""
    c = Canvas(71, 2048, 2048, 8, 8)
    phase = c.z * 5 + c.noise(2.6, slope=2.3) * .62 + c.noise(.7, slope=2) * .07       # crests join and part
    p = (phase % 1)
    w = np.where(p < .66, smooth(p, 0, .66), 1 - smooth(p, .66, 1))                    # a long back and a steep front
    strong = .30 + .70 * smooth(c.noise(2.4), -1.1, .4)
    h = w * .026 * strong + c.noise(1.8, slope=2) * .0045 + c.noise(.045) * .0007
    casts, _ = worm_casts(c, 5)
    rgb = rgbf(.296, .278, .254) * (tones(c) * (.80 + .27 * w * strong + .10 * casts))[..., None]
    h = h + casts * .008
    level = .0055 + c.noise(2.8, slope=2) * .0050
    seabed("sand", c, rgb, h, .80 - .10 * (1 - w) + .03 * c.noise(.3), level, 7, 2, .10)


def silt():
    """Smooth grey mud with a film on it, rills that drained it, casts and shallow pans of water."""
    c = Canvas(72, 2048, 2048, 8, 8)
    vein = np.abs(c.noise(1.5, 1.6, 1.9)) + .12 * np.abs(c.noise(.35))
    rill = np.exp(-(vein / .085) ** 2) * smooth(c.noise(2), -1, .5)
    casts, _ = worm_casts(c, 16)
    faint = np.sin((c.z * 7 + c.noise(2.2, slope=2.2) * .7) * 2 * np.pi) * smooth(c.noise(1.7), .1, 1.2)
    h = c.noise(1.5, slope=2) * .0060 + c.noise(.22, slope=1.6) * .0011 - rill * .010 + casts * .010 + faint * .0032 + c.noise(.04) * .0004
    rgb = rgbf(.256, .246, .228) * (tones(c, .06, .045) * (1 - .10 * rill + .16 * casts + .05 * faint))[..., None]
    seabed("silt", c, rgb, h, .46 + .05 * c.noise(.6) + casts * .2, -.0050 + c.noise(2.6, slope=2) * .0025, 5, 3, .13)


def deep():
    """Channels and pools: still water over dark mud, and a few banks and stones that stand out of it."""
    c = Canvas(73, 2048, 2048, 8, 8)
    lump = c.noise(1.4, slope=1.8)
    h = lump * .010 + c.noise(.18, slope=1.5) * .0022 + c.noise(.05) * .0006
    rgb = rgbf(.225, .212, .186) * tones(c, .05, .05)[..., None]
    seabed("deep", c, rgb, h, .36 + .05 * c.noise(.4), .0085 + 0 * h, 2, 3, .10)


def road():
    """The way for machines: packed silt and stones, 8 x 8 m. For the sites with two worn tracks along v; the terrain's
    ways go in any direction, so there the prints lie across each other and the tracks are painted as water."""
    c = Canvas(74, 2048, 2048, 8, 8)
    track = np.exp(-((np.abs(c.x - 4) - 1.15) / .30) ** 2)
    gravel, own = c.dots(*spread(c, sat(.45 + .45 * c.noise(.9)), 170), c.rng.uniform(.006, .026, 170 * 64))
    prints = np.zeros_like(gravel)
    for a, b in ((.9, 2.2), (2.3, 1.9), (0, 2.6)):          # old tyre prints, half trodden away
        k = np.array([round(8 * np.cos(a)), round(8 * np.sin(a))]) * 6 / 8
        band = smooth(c.noise(2.4), .4, 1.1)
        prints = np.maximum(prints, band * (np.sin((c.x * k[0] + c.z * k[1]) * 2 * np.pi) > 0))
    pack = c.noise(1.3, slope=1.8)
    rgb = rgbf(.272, .262, .243) * (tones(c, .05, .06) * (1 + .02 * prints))[..., None]
    rgb = mix(rgb, STONE * (.45 + .60 * own)[..., None], smooth(gravel, .06, .25) * .92)
    h = pack * .0065 + smooth(gravel, 0, .7) * .009 + prints * .0016 + c.noise(.05) * .0008

    def tracks(rgb, h, rough):
        lugs = track * np.sin(c.z * 8 * 2 * np.pi) * .5
        return rgb * (1 - .26 * track + .05 * lugs)[..., None], c.normal(h * (1 - .6 * track) - track * .020 + lugs * .008), sat(rough + (.34 - rough) * track * .8)
    seabed("road", c, rgb, h, .72 + .05 * c.noise(.5), -.0068 + c.noise(2.2, slope=2) * .0022, 2, 5, 0, tracks)


def weed():
    """For real blades: v runs along the frond, dark at the root, 1 x 1 m."""
    c = Canvas(81, 512, 512, 1, 1)
    s, t = c.noise(.05, .12, 1.0), c.noise(.022, .10, .9)
    rgb = mix(np.broadcast_to(WRACK_DARK * 1.1, (512, 512, 3)), WRACK * .95, sat(.42 + s * .20 + c.noise(.3, .5) * .22))
    save("weed", rgb, c.normal(s * .0018 + t * .0010), .36 + s * .04)


ALL = [cast, cast_low, floor, steel, hull, cable, sand, silt, deep, road, weed]
if __name__ == "__main__":
    for f in ALL:
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]: f()
