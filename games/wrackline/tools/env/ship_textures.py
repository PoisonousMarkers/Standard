"""The picture of Marigold's rooms: python ship_textures.py    painted plates from inside: 4 x 4 m, pale above, a dark dado to 1.2 m,
seams with rivets, rust that breaks through at them and runs down.    (NumPy and Pillow)"""
import numpy as np
from textures import RUST, Canvas, mix, rgbf, rusted, sat, save, smooth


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


if __name__ == "__main__": cabin()
