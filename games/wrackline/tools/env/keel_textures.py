"""The two pictures of Keelyard alone: python keel_textures.py    the barge's side, and wet timber.    (NumPy and Pillow)

`barge` covers 16 m along the hull and 9 m up from its flat bottom. Water that left the scuppers has run down it at the
places in RUNS (metres along), from RUN_TOP down: keelyard.py puts its scuppers and fairleads over them.
"""
import numpy as np
from textures import RUST, RUST_DARK, Canvas, concrete, crusted, drowned, mix, rgbf, rusted, sat, save, smooth

RUNS, RUN_TOP = (1.1, 4.0, 9.9, 12.0), 6.15


def barge():
    c = Canvas(77, 4096, 2304, 16, 9)
    grain, cloud, blot = c.noise(.05, slope=.7), c.noise(3.2), c.noise(.7)
    drip = c.noise(.12, .05, 1.0)
    run = c.runs((2.0, 4.1, 6.2, 8.4), 1.6, .09, .5)
    dark = rgbf(.122, .131, .138) + (cloud * .012 + grain * .007 + blot * .008 - run * .028)[..., None]
    fade = smooth(c.noise(1.6, .5) * .6 + drip * .5, .4, 1.6)                                             # chalked paint
    dark = mix(dark, rgbf(.20, .208, .212), fade * .42)
    red = rgbf(.176, .083, .074) + (cloud * .016 + grain * .012 + blot * .012 - run * .045)[..., None]
    red = mix(red, rgbf(.225, .145, .130), sat(fade * .8))
    worn = smooth(c.noise(1.1, .8) * .55 + c.noise(.2) * .38 + drip * .30, .75, 1.6)                      # rubbed through, down in streaks
    line = 2.95 + c.noise(5) * .015
    band = smooth(line - c.z + drip * .02 * sat(c.noise(1.2)), -.015, .02)
    rgb = mix(dark, red, band * (1 - worn * .85))
    # the red ran down no further than the growth: under it the bottom paint is brown and black
    foot = smooth(1.25 + .22 * c.noise(1.8) + .10 * drip - c.z, -.35, .45)
    rgb = mix(rgb, rgbf(.085, .072, .058) + (cloud * .01 + grain * .012)[..., None], foot * .86)
    h = grain * .00025 + c.noise(1.5) * .0025
    # plates of 4 x 1.8 m, the upper lapped over the lower, and between the frames the sheet has sunk in a little
    frame = np.abs(((c.x + .5) % 1.0) - .5)
    h = h - (np.cos(np.minimum(frame / .5, 1) * np.pi) * -.5 + .5) * .0055 * (.6 + .4 * sat(c.noise(3)))
    for k, z0 in enumerate((.9, 2.7, 4.5, 6.3, 8.1)):
        w = np.exp(-((c.z - z0) / .014) ** 2)
        h, rgb = h + w * .005, rgb * (1 - (w * .30 + np.exp(-np.clip(z0 - c.z, 0, 9) / .05) * (c.z < z0) * .22)[..., None])
        d = np.abs(((c.x + 2.0 * (k % 2)) % 4.0) - 2.0); row = (c.z < z0) & (c.z > z0 - 1.8)
        w = np.exp(-(d / .012) ** 2) * row
        h, rgb = h + w * .004, rgb * (1 - (w * .28)[..., None])
    rust = smooth(c.noise(.8) * .55 + c.noise(.3, .05, 1.2) * .55 + c.noise(.10) * .25, 1.15, 2.1)
    rgb = rusted(c, rgb, rust, grain, .25)
    seams = c.runs((2.7, 4.5, 6.3, 8.1), .8, .06, -.05)
    rgb = mix(rgb, RUST * .8, seams * .7)
    # what ran out of the scuppers: rust at the edges, salt and lime in the middle, thinner the further down
    for i, x0 in enumerate(RUNS):
        d = (c.x - x0 + 8) % 16 - 8 + .006 * np.sin(c.z * 1.9 + i)
        down = (RUN_TOP - c.z).clip(0); on = c.z < RUN_TOP
        streaky = sat(.70 + .45 * c.noise(.05, .02, .8)) * sat(.8 + .5 * c.noise(.5, .15))
        for k in range(16):
            off, wide, long = c.rng.normal(0, .10), c.rng.uniform(.005, .022), c.rng.uniform(.7, 3.6)
            t = np.exp(-((d - off * (1 + .10 * down)) / (wide * (1 + down * .10))) ** 2) * on * np.exp(-(down / long) ** 1.5) * streaky
            rgb = mix(rgb, rgbf(.47, .47, .445) if k % 4 else RUST * 1.05, sat(t) * (c.rng.uniform(.25, .6) if k % 4 else .8))
        t = np.exp(-(d / .17) ** 2) * on * np.exp(-down / 2.0) * streaky
        rgb = mix(rgb, rgbf(.25, .228, .20), t * .38)
    r = .47 + smooth(rust, .15, .45) * .34 + cloud * .03 - run * .10 + fade * .12 + foot * .16
    # the belt of barnacles: crusts under the red, thin tongues of them into it, hardly a loose one above
    belt = 1 - smooth(c.z + .34 * c.noise(1.5) + .16 * c.noise(.4), 1.0, 2.0); rgb, h, r = crusted(c, rgb, h, r, sat(belt * sat(.50 + .26 * c.noise(1.0))), 2400, (.004, .012), .76, .010, .7)
    slime = smooth(.55 + .2 * c.noise(.9) + .1 * drip - c.z, -.2, .35)
    rgb = mix(rgb, rgb * rgbf(.62, .66, .46), slime * .8)
    live = smooth(rgb.mean(-1), .20, .34)                   # shells and salt stay as they are; paint is counted half as metal, or the low sun and the sky whiten it
    save("barge", rgb, c.normal(h, False), sat(.70 + .28 * r), .55 * (1 - live))


def timber():
    """Baulks that lie wet the whole year: 2 x 2 m, the grain along u, a joint every 25 cm."""
    c = Canvas(91, 1024, 1024, 2, 2)
    f = lambda size, slope: np.asarray(c.noise(size, 1, slope))
    long = np.fft.irfft2(np.fft.rfft2(c.rng.standard_normal((c.h, c.w)).astype("f4")) * (1 / np.maximum(np.sqrt((c.fx * 1.4) ** 2 + (c.fy * .06) ** 2), .5) ** 1.3), s=(c.h, c.w)).astype("f4")
    long = (long - long.mean()) / long.std()
    row = np.floor(c.z / .25).astype(int) % 8; own = c.rng.random(8)[row] * np.ones_like(long)
    rgb = rgbf(.150, .122, .092) * (.72 + .5 * own)[..., None] + (long * .022 + f(.4, 1.6) * .010)[..., None]
    split = smooth(long, 1.25, 1.9)
    rgb = rgb * (1 - .7 * split)[..., None]
    joint = np.exp(-(((c.z + .125) % .25 - .125) / .007) ** 2) * np.ones_like(long)
    rgb = rgb * (1 - .8 * joint)[..., None]
    green = smooth(f(.7, 1.6) * .6 + f(.1, 1.0) * .3, .5, 1.5)
    rgb = mix(rgb, rgbf(.105, .112, .060), green * .6)
    save("timber", rgb, c.normal(long * .0016 - split * .004 - joint * .008), sat(.62 - .1 * green + .08 * f(.2, 1.4) * .3), 0.0)


def riser():
    """A step of the dock, 1 m high and 8 m long: wrack on its lower half, shells at its foot. Rough, or the sky whitens it."""
    c = Canvas(91, 4096, 512, 8, 1); rgb, h, r = concrete(c, starts=(1,), damp=.25, spalls=1.5); rgb, h, r = drowned(c, rgb, h, r, 1.02, .60)
    dark = smooth(.20 - rgb.mean(-1), -.02, .05)            # wrack: counted as metal, which only means that it mirrors less of the white sky
    save("riser", rgb * (1 - .25 * dark[..., None]), c.normal(h, False), .62 + .32 * sat(r), dark * .7)


def frond():
    """Wrack in dark places, 1 x 1 m, the fronds along v: counted as metal, or the sky turns it white."""
    c = Canvas(93, 512, 512, 1, 1); n = 1300; lie, who, far = c.strands(c.rng.uniform(0, 1, n), c.rng.uniform(0, 1, n), c.rng.normal(0, .16, n), c.rng.uniform(.16, .44, n), c.rng.uniform(.010, .024, n), .35); s = c.noise(.012, .06, .7)
    rgb = mix(np.broadcast_to(rgbf(.036, .036, .020), lie.shape + (3,)), mix(rgbf(.062, .062, .032), rgbf(.128, .122, .056), sat(far * .9 + .3 * (who - .5))) * (.70 + .40 * lie + .05 * s)[..., None], (lie > 0) * 1.0)
    save("frond", rgb, c.normal(lie * .0026 + who * .0020 * (lie > 0)), .72 + .06 * who, np.full_like(s, .85))


if __name__ == "__main__":
    import sys
    for f in (barge, timber, riser, frond):
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]: f()
