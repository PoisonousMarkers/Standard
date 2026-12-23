"""The pictures every place shares: python textures.py [name ...]    (NumPy and Pillow)

Everything repeats without a seam in u; all but the gradients (cast_low, hull) repeat in v as well. Colours are sRGB,
`_n` are tangent-space normals with green up, `_mr` has roughness in green and metal in blue. Dry: the game wets them.
Noise is made in frequency space, which repeats by itself.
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


CONCRETE = np.array((.420, .412, .385), "f4")
SILT = np.array((.41, .355, .285), "f4")
WEED = np.array((.110, .125, .080), "f4")
MOSS = np.array((.215, .225, .115), "f4")
SHELL = np.array((.66, .63, .56), "f4")
RUST = np.array((.33, .20, .125), "f4")


def concrete(c, boards=True):
    """Bare cast concrete: colour, height and roughness."""
    cloud, blot, grain = c.noise(5), c.noise(1.3), c.noise(.12, slope=.7)
    runs = c.noise(.45, .035, 1.2)
    tone = cloud * .030 + blot * .020 + grain * .016 - sat(runs - .5) * .045 + sat(-runs - 1.1) * .035
    h = grain * .00035 + blot * .0008
    if boards:   # the marks of the formwork, 0.15 m boards, with a pour joint every 2 m
        n = round(c.width / .16)
        k = np.floor(c.x / c.width * n).astype(int)
        t = c.x / c.width * n - k
        edge = np.exp(-(np.minimum(t, 1 - t) / .045) ** 2)
        each = c.rng.standard_normal(n).astype("f4")[k]
        tone = tone + each * .011 - edge * .022
        h = h + each * .0010 - edge * .0016
        joint = np.exp(-(((c.z + 1) % 2 - 1) / .018) ** 2)
        tone, h = tone - joint * .05, h - joint * .003
        # holes of the tie rods
        gx, gy = (c.x + .6) % 1.6 - .8, (c.z + .5) % 2 - 1
        d = np.hypot(gx, gy)
        hole = sat(1 - (d / .034) ** 4)
        tone, h = tone - hole * .15, h - hole * .012
        tone = tone - np.exp(-(gx / .03) ** 2) * sat(-gy) * (gy > -.7) * .035
    pores = c.specks(55, .003, .011)
    tone, h = tone - pores * .09, h - pores * .0025
    rgb = CONCRETE + tone[..., None] * np.array((1.0, 1.0, .96), "f4")
    rusty = sat(runs * .7 + c.noise(2.2) * .6 - 1.75) * .55
    rgb = mix(rgb, RUST + tone[..., None], rusty)
    return rgb, h, .80 + blot * .03 + grain * .02 - sat(runs) * .05


def cast():
    """Concrete above the weed, 8 x 8 m."""
    c = Canvas(11, 2048, 2048, 8, 8)
    rgb, h, r = concrete(c)
    white = sat(c.noise(.5, .05, 1.2) - 1.5) * .35     # lime that ran out of the joints
    save("cast", mix(rgb, np.array((.56, .55, .51), "f4"), white), c.normal(h), r)


def drowned(c, rgb, h, r, top, full):
    """Weed, moss, barnacles and silt from the ground up. `full`: weed is dense below this height, gone at `top`."""
    ragged = c.noise(1.6) * .5 + c.noise(.35) * .32 + c.noise(.5, .1, 1.2) * .4
    reach = sat((top - c.z) / (top - full))
    weed = smooth(reach + ragged * .22 * (1.2 - reach), .42, .72)
    strand = c.noise(.07, .16, 1.0)
    tuft = c.noise(.28, .5, 1.3)
    moss = sat(c.noise(.8) * .5 + .35) * weed
    green = WEED + (strand * .030 + tuft * .020)[..., None]
    green = mix(green, MOSS + (strand * .05)[..., None], moss * .55)
    rgb = mix(rgb, rgb * np.array((.72, .75, .66), "f4"), smooth(reach + ragged * .2, .08, .5))      # damp stain above it
    rgb = mix(rgb, green, weed * .94)
    h = h + weed * (.010 + strand * .0045 + tuft * .004)
    where = sat(c.noise(.7) * .8 + .15) * smooth(c.z, .1, .5) * sat((top + .7 - c.z) / 1.2)
    shells = np.zeros_like(h)
    for r0, r1, n in ((.007, .013, 240), (.012, .021, 90)):
        d = c.specks(n, r0, r1)
        ring = sat(d * 2.2) * (1 - .8 * smooth(d, .8, .95))
        shells = np.maximum(shells, ring * (where > .32))
        h = h + d * (where > .32) * r1 * .8
    rgb = mix(rgb, SHELL + (c.noise(.05, slope=.6) * .05)[..., None], shells * .9)
    silt = smooth(.30 - c.z + ragged * .07, .0, .14)
    rgb = mix(rgb, SILT + (c.noise(.4) * .022)[..., None], silt * .9)
    r = r + weed * -.12 + shells * .05 - silt * .08
    return rgb, h * (1 - silt * .7), r


def cast_low():
    """Concrete from the ground up. 16 m wide; the lower half of the picture is 0 to 4 m of big walls (weed to 3 m), the
    upper half the same of loose pieces (weed to 1.4 m). Both end in the bare concrete of `cast`."""
    halves = []
    for seed, top, full in ((22, 1.45, .55), (21, 3.3, 1.5)):       # row 0 is the top of the picture
        c = Canvas(seed, 4096, 1024, 16, 4)
        rgb, h, r = concrete(c)
        rgb, h, r = drowned(c, rgb, h, r, top, full)
        halves.append((rgb, c.normal(h, False), r))
    save("cast_low", *(np.concatenate([a, b]) for a, b in zip(*halves)))


def floor():
    """Wet yard and hall floors: slabs of 4 m, silt in the low places, 8 x 8 m."""
    c = Canvas(31, 2048, 2048, 8, 8)
    rgb, h, r = concrete(c, boards=False)
    rgb = rgb * .93
    joint = np.maximum(*(np.exp(-((((a + 2) % 4) - 2) / .014) ** 2) for a in (np.broadcast_to(c.x, h.shape), np.broadcast_to(c.z, h.shape))))
    crack = np.exp(-(np.abs(c.noise(3.0, slope=1.9)) / .012) ** 2) * (c.noise(2.5) > .5)
    low = c.noise(2.6, slope=1.9) * .6 + c.noise(.6) * .25
    silt = smooth(low + joint * .8, .15, 1.0)
    h = h - joint * .006 - crack * .004 + silt * .003 + silt * c.noise(.08, slope=1.2) * .0006
    rgb = rgb - ((joint * .13 + crack * .10) * (1 - silt * .6))[..., None]
    rgb = mix(rgb, SILT * .92 + (c.noise(.5) * .020 + c.noise(.05, slope=.7) * .012)[..., None], silt * .78)
    moss = smooth(c.noise(1.1) + joint * .9, 1.1, 1.9)
    rgb = mix(rgb, MOSS * .75 + (c.noise(.06) * .03)[..., None], moss * .6)
    save("floor", rgb, c.normal(h), sat(r - silt * .10 - .04))


def steel():
    """Painted steel with rust, 4 x 4 m."""
    c = Canvas(41, 1024, 1024, 4, 4)
    cloud, grain, runs = c.noise(2.0), c.noise(.05, slope=.7), c.noise(.22, .05, 1.2)
    rgb = np.array((.205, .225, .235), "f4") + (cloud * .018 + grain * .012 - sat(runs) * .03)[..., None]
    rust = smooth(c.noise(.6) * .7 + runs * .55 + c.noise(.1) * .25, 1.15, 1.9)
    rgb = mix(rgb, RUST * .95 + (grain * .045)[..., None], rust * .9)
    save("steel", rgb, c.normal(grain * .00025 - rust * .0012 + c.noise(.8) * .0012), .56 + rust * .3 + cloud * .03, sat(.55 - rust * .55))


def hull():
    """Ship side from the keel up, 16 x 8 m: barnacles and weed, a band of dull red, then dark plates."""
    c = Canvas(51, 4096, 2048, 16, 8)
    grain, cloud, runs = c.noise(.05, slope=.7), c.noise(3.0), c.noise(.3, .035, 1.2)
    rgb = np.array((.165, .175, .185), "f4") + (cloud * .016 + grain * .010 - sat(runs) * .03)[..., None]
    wavy = c.noise(4) * .02
    rgb = mix(rgb, np.array((.215, .105, .095), "f4") + (cloud * .02 + grain * .014 - sat(runs) * .03)[..., None], smooth(2.45 - c.z + wavy, -.02, .02))
    h = grain * .0003 + c.noise(1.4) * .0035
    for a, step in ((np.broadcast_to(c.x, h.shape), 4), (np.broadcast_to(c.z, h.shape), 2)):          # welded plates
        w = np.exp(-(((a + step / 2) % step - step / 2) / .016) ** 2)
        h, rgb = h + w * .004, rgb - (w * .02)[..., None]
    rust = smooth(runs * .8 + c.noise(.8) * .6, 1.25, 2.1)
    rgb = mix(rgb, RUST * 1.05 + (grain * .05)[..., None], rust * .85)
    salt = sat(c.noise(.35, .03, 1.2) - 1.35) * .5 * smooth(c.z, 2, 5)
    rgb = mix(rgb, np.array((.52, .52, .50), "f4"), salt)
    r = .55 + rust * .3 + cloud * .02
    rgb, h, r = drowned(c, rgb, h, r, 1.9, .5)
    save("hull", rgb, c.normal(h, False), r, 0.0)


def cable():
    """Black sea cable: u runs round it, v along it, 2 m."""
    c = Canvas(61, 512, 512, 1, 2)
    wind = np.sin((c.z * 34 + c.x * 1) * 2 * np.pi)
    silt = smooth(c.noise(.5) + c.noise(.1) * .4, .5, 1.8)
    rgb = np.array((.070, .072, .072), "f4") + (wind * .012 + c.noise(.03, slope=.7) * .010)[..., None]
    rgb = mix(rgb, SILT * .75, silt * .55)
    rgb = mix(rgb, WEED * 1.1, smooth(c.noise(.35), 1.0, 1.8) * .8)
    save("cable", rgb, c.normal(wind * .0012), .42 + silt * .3)


def ground(name, seed, base, height, spread, rough):
    c = Canvas(seed, 2048, 2048, 8, 8)
    h, tone = height(c)
    rgb = np.array(base, "f4") + ((c.noise(3) * .5 + c.noise(.7) * .3 + tone) * spread + c.noise(.02, slope=.5) * .012)[..., None] * np.array((1, .96, .88), "f4")
    shell = c.specks(5, .004, .014)
    rgb = mix(rgb, SHELL, (shell > .2) * .7)
    save(name, rgb, c.normal(h + shell * .004), sat(rough + tone * .03 + c.noise(.4) * .02))


def ribbed(c):
    # crests that join and part: a wave whose phase wanders, 0.125 m apart
    phase = c.z * 7.5 + c.noise(2.4, slope=2.4) * .55 + c.noise(.6, slope=2) * .06
    w = np.sin(phase * 2 * np.pi)
    crest = np.sign(w) * np.abs(w) ** .8
    strength = .55 + .45 * smooth(c.noise(2.2), -.8, .6)
    return (crest * .011 * strength + c.noise(.05) * .0008), crest * strength * 1.1


def worms(c):
    casts = c.specks(6, .012, .035)
    return c.noise(1.2, slope=1.9) * .006 + casts * .012 + c.noise(.05) * .0007, c.noise(.25) * .3 - casts * .5


def clods(c):
    lumps = np.abs(c.noise(.35, slope=1.8))
    return -lumps * .012 + c.noise(.06) * .001, -lumps * .5 + .3


def sand(): ground("sand", 71, (.535, .485, .410), ribbed, .030, .86)
def silt(): ground("silt", 72, (.445, .390, .315), worms, .026, .62)
def deep(): ground("deep", 73, (.225, .200, .165), clods, .026, .34)


def road():
    """The way for machines: packed silt and stones with two worn tracks along v, 8 x 8 m."""
    c = Canvas(74, 2048, 2048, 8, 8)
    stones = c.specks(110, .010, .035)
    track = np.exp(-((np.abs(c.x - 4) - 1.15) / .33) ** 2)
    lugs = track * np.sin(c.z * 8 * 2 * np.pi) * .5
    rgb = np.array((.375, .345, .300), "f4") + (c.noise(2.5) * .016 + c.noise(.3) * .014 - track * .055 + lugs * .012)[..., None]
    show = stones * (1 - track * .8)
    rgb = mix(rgb, np.array((.36, .355, .34), "f4") + (c.noise(.05) * .05)[..., None], sat(show * 3) * .75)
    save("road", rgb, c.normal(show * .012 - track * .02 + lugs * .008 + c.noise(.5) * .004), .78 - track * .16)


def weed():
    """For fringes of real blades: dark olive, 1 x 1 m."""
    c = Canvas(81, 512, 512, 1, 1)
    s = c.noise(.05, .1, 1.0)
    rgb = mix(WEED + (s * .03)[..., None], MOSS + (s * .04)[..., None], sat(c.noise(.4) * .4 + .3))
    save("weed", rgb, c.normal(s * .002), .5 + s * .04)


ALL = [cast, cast_low, floor, steel, hull, cable, sand, silt, deep, road, weed]
if __name__ == "__main__":
    for f in ALL:
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]: f()
