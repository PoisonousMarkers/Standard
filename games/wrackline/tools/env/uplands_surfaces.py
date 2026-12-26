"""Original dry ground, deeply fissured bark, paired needles and broadleaf litter."""
import numpy as np
from PIL import Image, ImageDraw

from textures import OUT, Canvas, save, sat, smooth


def material(name, c, rgb, height, rough, terrain=False):
    normal = c.normal(height)
    if terrain:
        low, high = np.percentile(height, (1, 99))
        depth = sat((height - low) / (high - low))
        normal[..., 2] = 1
        for suffix, picture, alpha in (("_t", rgb, depth), ("_tn", normal, rough)):
            layer = np.rint(sat(np.dstack([picture, alpha])) * 255).astype("u1")
            Image.fromarray(layer).save(OUT / f"uplands_{name}{suffix}.png")
    else:
        save("uplands_" + name, rgb, normal, sat(rough))


def ground():
    for i, (name, base) in enumerate([("meadow", (107, 112, 71)), ("litter", (94, 80, 59)),
                                      ("shale", (118, 116, 104))]):
        c = Canvas(42 + i, 1024, 1024, 6, 6)
        patch, clod, grain = c.noise(1.7), c.noise(.27), c.noise(.045)
        rough = .87 - .036 * grain
        value = 1 + .09 * patch + .086 * clod + .10 * grain
        rgb = value[..., None] * np.array(base, "f4") / 255
        height = .0025 * clod + .0007 * grain
        if name == "shale":
            seams = smooth(abs(c.noise(.8, 2) + .09 * grain), 0, .3)
            height += seams * .005
            rgb *= (.61 + .39 * seams)[..., None]
            rough -= .1 * seams
        else:
            blades = name == "meadow"
            count = 41000 if blades else 10500
            x, z = c.rng.uniform(0, 6, (2, count))
            angle = c.rng.uniform(0, 6.28, count)
            rise, who, tip = c.strands(x, z, angle, c.rng.uniform(.04, .17, count),
                                       .013 if blades else .045, bend=.29)
            hue = np.array([.62, .63, .32] if blades else [.54, .39, .20], "f4")
            leaf = hue * (.43 + .64 * who + .17 * tip + .08 * grain)[..., None]
            rgb += (leaf - rgb) * rise[..., None]
            height += rise * (.002 + .003 * who)
            rough -= .064 * rise
        material(name, c, rgb, height, rough, terrain=True)


def fir_spray():
    """One woody rachis, tiered side shoots and combs of current-year growth."""
    mask = Image.new("L", (512, 512))
    draw = ImageDraw.Draw(mask)
    rng = np.random.default_rng(473)
    draw.line((0, 256, 503, 256), 255, 9)
    for sign in (-1, 1):
        for x in range(5, 467, 22):
            t = x / 470
            length = (1 - t)**.55 * rng.uniform(.57, 1.10)
            dx = min(496-x, 56 + 108*length)
            dy = sign * (17 + 189*length)
            draw.line((x, 256, x+dx, 256+dy), 255, 6)
            for u in np.arange(0, 1, .028):
                a, b = x + dx*u, 256 + dy*u
                reach = rng.uniform(10, 38) * (1 - .65*u)
                for side in (-1, 1):
                    draw.line((a, b, min(506, a+reach*(.7+side)),
                               b+sign*reach*(.92-side*.5)), 255, int(rng.integers(3, 7)))
    return np.asarray(mask)


def vegetation():
    c = Canvas(85, 512, 1024, 1.8, 3.6)
    split, knot, fibre = c.noise(.14, .37), c.noise(.45, .42), c.noise(.036, .23)
    # Interrupt long fissures with smaller scaly plates of the outer bark.
    flakes = smooth(c.noise(.079, .12) + .31 * fibre, -.72, -.29)
    split += .41 * flakes - .17
    ridges = smooth(split + .45 * knot + .2 * fibre, -.98, .29)
    height = .014 * ridges + .003 * knot + .0018 * fibre + .0025 * flakes
    shade = .48 + .44 * ridges + .11 * knot + .075 * fibre + .14 * flakes
    rgb = shade[..., None] * np.array([.36, .297, .242])
    lichen = smooth(c.noise(.47) + .3 * fibre, 1, 1.7)
    rgb += (np.array([.50, .52, .38]) - rgb) * lichen[..., None]
    material("bark", c, rgb, height + .001 * lichen, .87 + .04 * fibre)
    for i, (name, tone) in enumerate([("pine", (.214, .281, .21)),
                                      ("hazel", (.24, .301, .163))]):
        c = Canvas(97 + i, 512, 512, 1.4, 1.4)
        patch, shadow, grain = c.noise(.54), c.noise(.18), c.noise(.04)
        n = 1000 if i else 2900
        x, z = c.rng.uniform(0, 1.4, (2, n))
        direction = c.rng.normal(0, .81, n)
        relief, tint, tip = c.strands(x, z, direction, c.rng.uniform(.047, .16, n),
                                      .055 if i else .013, bend=.24)
        light = .74 + .13 * patch + .155 * shadow + .082 * grain + relief * (.63 * tint + .25 * tip)
        height = .001 * shadow + .0018 * relief * (.5 + tint) + .00025 * grain
        rgb = light[..., None] * np.array(tone)
        rough = .82 - .13 * relief
        if name == "pine":
            rgba = np.dstack([np.rint(sat(rgb) * 255).astype("u1"), fir_spray()])
            Image.fromarray(rgba).save(OUT / "uplands_pine_cutout.png")
            save("uplands_pine", None, c.normal(height), sat(rough))
        else:
            material(name, c, rgb, height, rough)
