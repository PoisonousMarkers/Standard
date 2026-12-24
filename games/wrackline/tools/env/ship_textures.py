"""Marigold's two pictures: python ship_textures.py [cabin] [lightship]    (NumPy and Pillow)

`cabin`: painted plates from inside: 4 x 4 m, pale above, a dark dado to 1.2 m, seams with rivets, rust that breaks through at them and runs down.
`lightship`: her side, 16 m along and from 0.5 m under the ground to 7.5 m over it. No line of paint is left whole: what the tides scrubbed, chalked and
undermined is a wide ragged belt, and everything that ran down from her strake, ports and scuppers crosses it."""
import numpy as np
from textures import RUST, RUST_DARK, Canvas, crusted, drowned, mix, rgbf, rusted, sat, save, smooth


def cabin():
    c = Canvas(131, 1024, 1024, 4, 4); grain, cloud, blot, fine = c.noise(.05, slope=.8), c.noise(2.0), c.noise(.6), c.noise(.12, .3, 1.1)
    pale = rgbf(.415, .425, .385) + (cloud * .018 + blot * .010 + grain * .006)[..., None]
    dado = rgbf(.150, .172, .158) + (cloud * .010 + blot * .008 + grain * .006)[..., None]
    line = 1.2 + c.noise(3) * .004; low = smooth(line - c.z, -.004, .006); rgb = mix(pale, dado, low)
    grime = c.runs((3.15, 2.0), 1.2, .07, .55); rgb = rgb * (1 - .34 * grime)[..., None]                    # damp that ran down, and hands and boots
    rgb = mix(rgb, rgbf(.17, .155, .125), sat(smooth(.45 + .16 * c.noise(.8) + .08 * fine - c.z, -.2, .35)) * .75)
    rgb = mix(rgb, rgbf(.20, .19, .165), smooth(blot * .5 + fine * .5 + np.exp(-((c.z - 1.35) / .5) ** 2) * .7, .7, 2.2) * .5)
    h = grain * .00015 + c.noise(.9) * .0012; rust = smooth(c.noise(.7) * .5 + c.noise(.2, .1, 1.2) * .45 + c.noise(.08) * .3, 1.35, 2.2)
    for x0 in (.0, 2.0): h = h + (np.abs((c.x - x0 + 2) % 4 - 2) < .06) * .004
    rows = []
    for z0 in (1.0, 2.0, 3.0, 4.0):                                  # laps of the strakes: a step, a shadow under it, two rows of rivets
        d = c.z - z0; h = h + (d > 0) * (d < 1) * .003 * (int(z0) % 2); w = np.exp(-(d / .012) ** 2); rgb = rgb * (1 - .38 * w - .20 * np.exp(-np.clip(-d, 0, 9) / .03) * (d < 0))[..., None]; rows += [(x, z0 + e) for x in np.arange(.05, 4, .10) for e in (-.045, .045)]
        rust = np.maximum(rust, smooth(np.exp(-(d / .05) ** 2) * (.6 + .55 * c.noise(.35)), .75, 1.35))
    rows += [(x0 % 4, z) for x in (0, 2.0) for x0 in (x - .035, x + .035) for z in np.arange(.05, 4, .10)]
    heads, _ = c.dots([r[0] for r in rows], [r[1] % 4 for r in rows], [.013] * len(rows)); h = h + sat(heads * 2) * .005; rgb = rgb * (1 - .25 * np.exp(-((heads - .12) / .1) ** 2) * (heads > 0))[..., None]
    rgb = rusted(c, rgb, rust, grain, .15); run = c.runs((3.0, 2.0, 1.0), .5, .05, .15); rgb = mix(rgb, RUST * .85, run * .62)
    h = h - smooth(rust, .15, .4) * .0012                            # paint has come off there
    save("cabin", rgb, c.normal(h), sat(.46 + smooth(rust, .15, .4) * .38 + .06 * cloud - .14 * grime + .05 * fine), 0.0)


PORTS = (.8, 6.6, 14.9, 1.9, 4.9, 7.7, 15.2, 7.6, 1.1, 14.1, 11.1, 8.3)      # metres along where marigold.py has something that weeps (both sides)


def lightship():
    c = Canvas(171, 4096, 2048, 16, 8); c.z = c.z - .5; n = c.noise
    grain, cloud, blot, drip, fine = n(.05, slope=.7), n(3.0), n(.7), n(.12, .05, 1.0), n(.14, .6, 1.0)
    # the dark side: three coats, chalked where the rain stands on it, thinner over every frame
    rgb = rgbf(.128, .136, .140) + (cloud * .015 + grain * .007 + blot * .010)[..., None]
    chalk = smooth(n(1.5, .45) * .55 + drip * .45 + .25 * blot, .1, 1.5); rgb = mix(rgb, rgbf(.225, .232, .230), chalk * .50)
    old = smooth(n(.9, .8) * .6 + n(.22) * .4 + fine * .15, .95, 1.25); rgb = mix(rgb, rgbf(.150, .098, .076) + (grain * .010)[..., None], old * .72)      # primer where a coat came off in flakes
    # the bottom paint: whole in few places
    red = rgbf(.158, .082, .070) + (cloud * .013 + grain * .011 + blot * .013)[..., None]; red = mix(red, rgbf(.205, .140, .122), sat(chalk * .7 + .12 * drip))
    edge = 2.32 + n(5) * .05 + n(1.1, .8) * .10 + n(.3, .6) * .045 + fine * .022 + drip * .05
    gone = smooth(n(1.3, .9) * .62 + n(.28, .8) * .36 + fine * .16 + .75 * smooth(c.z, 1.5, 2.6), .52, .72)
    under = mix(rgbf(.118, .112, .102) + (grain * .012 + blot * .010)[..., None], rgbf(.142, .086, .060) + (grain * .014)[..., None], smooth(n(.5) * .7 + fine * .4, .2, .9))      # bare plate, brown already
    band = smooth(edge - c.z, -.012, .016); rgb = mix(rgb, mix(red, under, gone * .92), band)
    # the scum of a thousand tides, over the edge of the paint: a dark belt that ran, two pale lines in it
    belt = np.exp(-((c.z - 2.38 - .07 * blot) / .34) ** 2) * sat(.62 + .25 * n(.9) + .28 * drip); rgb = mix(rgb, rgbf(.082, .080, .060) + (grain * .007)[..., None], belt * .80)
    for at, much in ((2.66, .42), (2.18, .30)): d = c.z - at - n(3) * .025; rgb = mix(rgb, rgbf(.36, .355, .32), np.exp(-(d / .014) ** 2) * sat(.35 + .55 * n(.4)) * much)
    # her plates have sunk between the frames, each its own way: "hungry"
    k = np.floor(c.x / .5).astype(int); own = c.rng.uniform(.45, 1.35, (12, 32)); rows = np.array([.75, 1.6, 2.45, 3.3, 4.15, 9.0]); r_ = np.searchsorted(rows, c.z[:, 0]); lo = np.r_[-.35, rows][r_]; hi = np.minimum(rows[r_], 5.2); t = sat((c.z[:, 0] - lo) / (hi - lo))[:, None]
    f = (c.x / .5) % 1; sink = np.sin(np.pi * f) ** 1.4 * (4 * t * (1 - t)) ** .55 * own[r_][:, k[0]]; h = grain * .0003 - sink * .020 + n(1.4) * .0045 + n(.45) * .0012 - old * .0006 - band * gone * .0008
    dirt = sat(1 - sink * 1.4); rgb = rgb * (1 - .10 * dirt)[..., None]
    # laps of the strakes: soot above, a wet shadow and rust below
    rust = smooth(n(.8) * .55 + n(.3, .05, 1.2) * .5 + n(.10) * .24, 1.25, 2.2)
    for i, z0 in enumerate(rows[:5]): d = c.z - z0; w = np.exp(-(d / .012) ** 2); rgb = rgb * (1 - .34 * w - .26 * np.exp(-np.clip(-d, 0, 9) / .045) * (d < 0))[..., None]; h = h + w * .003; rust = np.maximum(rust, smooth(np.exp(-((d + .02) / .055) ** 2) * (.62 + .55 * n(.4)), .72, 1.4))
    rgb = rusted(c, rgb, rust, grain, .22)
    # what ran: soot and rust from under the rubbing strake and the laps, long tongues out of ports and scuppers, salt in the middle of them
    run = c.runs((3.55, 3.3, 2.45), 1.5, .08, .42); rgb = rgb * (1 - .40 * run)[..., None]
    rgb = mix(rgb, RUST * .80, c.runs((3.52, 3.28, 4.13, 2.44, 1.58), .85, .06, -.02) * .74)
    weep = np.zeros_like(h); pale = np.zeros_like(h); streaky = sat(.70 + .45 * n(.05, .02, .8)) * sat(.8 + .5 * n(.5, .15))
    for i, x0 in enumerate(PORTS):
        d = (c.x - x0 + 8) % 16 - 8 + .010 * np.sin(c.z * 2.3 + i); top = 2.72 if i % 3 else 3.5
        for j in range(13):
            off, wide, long = c.rng.normal(0, .13), c.rng.uniform(.006, .026), c.rng.uniform(.4, 2.1); start = top - (0 if i % 3 == 0 else c.rng.uniform(0, .35)); down = (start - c.z).clip(0); on = smooth(down, 0, .16); t = np.exp(-((d - off * (1 + .08 * down)) / (wide * (1 + .12 * down))) ** 2) * on * np.exp(-(down / long) ** 1.5) * streaky * c.rng.uniform(.4, .95)
            if j % 3: weep = np.maximum(weep, t)
            else: pale = np.maximum(pale, t)
    rgb = mix(rgb, RUST * .60 + RUST_DARK * .35, weep * .82); rgb = mix(rgb, rgbf(.38, .375, .345), pale * .55)
    r = .54 + smooth(rust, .15, .45) * .30 + cloud * .03 - run * .12 + chalk * .12 + band * .08 + old * .12
    c.z = c.z + .5; rgb, h, r = drowned(c, rgb, h, r, 1.80, .80); c.z = c.z - .5
    low = smooth(1.75 + .30 * n(1.5) + .16 * n(.4) + .08 * drip - c.z, -.45, .6); rgb = mix(rgb, rgb * rgbf(.70, .74, .50), low * .62)      # slime thins out upward: the red never ends in one line at its foot either
    crust = (1 - smooth(c.z + .30 * n(1.4) + .14 * n(.35), .95, 2.05)) * smooth(c.z, .05, .35) * sat(.44 + .30 * n(.9)); rgb, h, r = crusted(c, rgb, h, r, sat(crust), 2600, (.004, .012), .74)
    save("lightship", rgb, c.normal(h, False), sat(r), 0.0)


if __name__ == "__main__":
    import sys
    for f in (cabin, lightship):
        if len(sys.argv) < 2 or f.__name__ in sys.argv[1:]: f()
