"""Baked placements and reusable near/far meshes. Every tree has a solid stem.
The smaller, pliable hazels are concealment and can be walked through.
"""
import math

import numpy as np

from kit import MATERIALS, Mesh
import uplands_surfaces as surfaces

# Height, root radius, lowest branch and outer reach of the lowest live bough.
FIRS = [(16.1, .39, 3.6, 3.5), (12.6, .31, 2.3, 2.83), (9.2, .22, 1.3, 2.38),
        (18.3, .43, 6.4, 3.88), (14.7, .34, 4.8, 2.61)]
BARK, PINE, HAZEL = "uplands_bark", "uplands_pine", "uplands_hazel"


def populate(s, l, height, step):
    rng = np.random.default_rng(7232)
    # Jittered cells leave room to pass between every pair of trunks.
    for shrub, space in ((False, 6.6), (True, 7.5)):
        xz = np.mgrid[-194:196:space, -209:211:space].reshape(2, -1)
        x, z = xz + rng.uniform(-.32 * space, .32 * space, xz.shape)
        i, j = np.rint((np.array([x, z]) + 450) / step).astype(int)
        wood, road, trail, away, slope = (l[k][j, i] for k in ("wood", "road", "trail", "away", "slope"))
        if shrub:
            verge = np.maximum(np.exp(-((road - 5) / 2) ** 2), np.exp(-((trail - 3) / 2) ** 2))
            chance = np.minimum(.9, .46 * wood + .75 * verge)
            clear = (road > 4.6) & (trail > 2.6) & (away > 2.3)
        else:
            chance = .88 * wood
            clear = (road > 5.3) & (trail > 3.1) & (away > 4.1)
        keep = clear & (slope < .29) & (rng.random(x.size) < chance)
        for a, b, y in zip(x[keep], z[keep], height(x[keep], z[keep])):
            angle = round(float(rng.uniform(-180, 180)), 2)
            if shrub:
                name = f"hazel_{rng.integers(3)}"
            else:
                index = rng.integers(len(FIRS))
                name = f"fir_{index}"
                h, r, _, _ = FIRS[index]
                s.at("trunk", "concrete", a, b, 1.48 * r, 1.48 * r, h * .78, y - .4, draw=False)
            s.props.append(dict(model=f"models/env/uplands_{name}.glb",
                                at=[round(float(v), 3) for v in (a, y, b)], yaw=angle))


def axis(angle):
    return np.array([math.cos(angle), 0., math.sin(angle)])


UP = np.array([0., 1., 0.])


def spray(m, center, outward, length, width, rise, rng, mat, far, pine):
    """A ragged, folded mass of foliage. The two shells meet at a scalloped hem."""
    n = (6 if far else 16) if pine else (7 if far else 18)
    side = np.cross(outward, UP)
    top = center + rise * UP - .25 * length * outward
    foot = center - .42 * rise * UP
    p = [top, foot]
    normals = [UP, -UP]
    uv = [(.45, .9), (.45, -.3)]
    indices = []
    for i in range(n):
        a = i * math.tau / n
        dx, dz = math.cos(a), math.sin(a)
        r = (.54 if i % 2 else 1.13) * rng.uniform(.85, 1.12)
        drop = (max(0., dx) ** 2 * .61 if pine else -.19) + rng.uniform(-.24, .26)
        hem = center + r * (length * dx * outward + width * dz * side) - rise * drop * UP
        radial = dx * outward + dz * side
        p.append(hem)
        normals.append(.8 * radial + .6 * UP)
        uv.append((.5 + dx * length / 1.4, .35 + dz * width / 1.4))
        j, k = 2 + i, 2 + (i + 1) % n
        indices.extend((0, k, j, 1, j, k))
    if not far:
        # Break the outline with small drooping leaf fans on the exposed branch ends.
        for i in range(0, n, 2):
            start = p[2 + i]
            ray = normals[2 + i] - .6 * UP
            across = np.cross(ray, UP)
            for sign in (-1, 1):
                reach = (.37 if pine else .23) * width
                tip = start + reach * (ray + sign * .68 * across - rng.uniform(.26, 1.1) * UP)
                root = start - .37 * reach * ray
                stem = root + .45 * reach * UP
                j = len(p)
                p.extend((root - .52 * reach * across, stem, root + .52 * reach * across, tip))
                normals.extend((ray - .6 * across, UP, ray + .6 * across, ray + .6 * UP))
                uv.extend(((.23, .4), (.33, .58), (.43, .4), (.29, .21)))
                indices.extend((j, j + 1, j + 3, j + 1, j + 2, j + 3,
                                j + 3, j + 1, j, j + 3, j + 2, j + 1))
    m.raw(p, normals, uv, indices, mat)


def fir(index, far):
    m = Mesh()
    h, r, skirt, reach = FIRS[index]
    m.lathe((0, 0, 0), "y", [(-.58, r * 1.45), (.32, r * 1.08), (h * .35, r * .8),
                              (h * .77, r * .38), (h, .015)], 6 if far else 12, BARK)
    if not far:
        rng = np.random.default_rng(27 + index)
        for i in range(7):
            d = axis(i * 2.4)
            m.tube([UP * r * rng.uniform(1, 2), r * d, 2.4 * r * d - UP * .55], r * .39, 7, BARK)
        for i in range(int(skirt * 1.55)):
            y = rng.uniform(.9, skirt)
            d = axis(i * 2.4)
            m.tube([UP * y, UP * (y - .15) + .58 * d, UP * (y - .08) + rng.uniform(.66, 1.2) * d],
                   .042, 5, BARK)
    # The same whorls and missing branches are retained across the detail switch.
    layout = np.random.default_rng(67 + index)
    rng = np.random.default_rng(301 + index)
    tiers = int((h - skirt) / 1.05)
    for i in range(tiers):
        t = i / tiers
        y = skirt + (h - skirt) * t
        for j in range(5):
            if layout.random() < .14:
                continue
            out = axis(i * 2.4 + math.tau * j / 5 + layout.uniform(-.3, .3))
            length = reach * (1 - .83 * t) ** .77 * layout.uniform(.78, 1.06)
            foot = UP * (y + layout.uniform(-.3, .3))
            end = foot + length * out + (.52 * t - .18) * UP
            if not far:
                m.tube([foot, .5 * (foot + end) - .2 * UP, end], .046 + length * .009, 5, BARK)
            spray(m, .53 * foot + .47 * end, out, .58 * length, .32 * length,
                  .53 + .13 * length, rng, PINE, far, True)
            # Split the end into two drooping sprays to break the straight edge of each bough.
            for sign in (-1, 1):
                twig = .8 * out + sign * .6 * np.cross(out, UP)
                center = foot + .69 * (end - foot) + .21 * length * twig
                spray(m, center, twig, .35 * length, .15 * length,
                      .22 + .12 * length, rng, PINE, True, True)
    spray(m, UP * (h - 1.25), axis(0), .61, .58, 1.5, rng, PINE, far, True)
    return m


def _hazel_shoot(m, start, tip, heading, size, rng, far):
    """Alternate broad blades along a shoot. At distance a wider blade covers two."""
    from kit import unit
    p, normals, uv, triangles = [], [], [], []
    for j in range(8):
        angle = heading + (-1 if j % 2 else 1) * rng.uniform(.58, 1.46)
        out = axis(angle)
        length = size * rng.uniform(.17, .26)
        tilt = rng.uniform(-.68, .48) + .06 * j
        roll = rng.uniform(-.64, .64)
        u, v = rng.random(2)
        if far and j not in (0, 3, 4, 7):
            continue
        root = start + (tip - start) * (.11 + .127 * j)
        side = np.cross(out, UP)
        across = unit(side + roll * UP)
        n = unit(UP - .55 * tilt * out - .48 * roll * side + .22 * out)
        k = len(p)
        ray = length * (out + tilt * UP)
        p.extend((root, root + ray))
        normals.extend((n, unit(n + .45 * out)))
        uv.extend(((u, v), (u, v + .2)))
        # Rounded shoulders, narrow point and an arch along the vein.
        sections = ((.44, .79),) if far else ((.21, .36), (.59, .4))
        for t, width in sections:
            mid = root + t * ray + length * t * (1 - t) * .67 * UP
            edge = length * width * across
            p.extend((mid - edge, mid + edge))
            normals.extend((unit(n - .32 * side), unit(n + .32 * side)))
            uv.extend(((u - .08, v + .2 * t), (u + .08, v + .2 * t)))
        faces = [(0, 3, 2), (2, 3, 1)] if far else [(0, 3, 2), (2, 3, 4), (4, 3, 5), (4, 5, 1)]
        for a, b, c in faces:
            triangles.extend((k + a, k + b, k + c, k + c, k + b, k + a))
    m.raw(p, normals, uv, triangles, HAZEL)


def hazel(index, far):
    m = Mesh()
    rng = np.random.default_rng(941 + index)
    h, reach = ((.87, .71), (1.39, 1.03), (1.87, .94))[index]
    # Coppice stems lean apart from a common stool, with shorter ones on the outside.
    for i in range(6):
        a = 2.4 * i + rng.uniform(-.37, .37)
        out = axis(a)
        foot = .085 * out - .28 * UP
        spread = .14 + .13 * i
        crown = reach * spread * out + h * (.82 - .065 * i + rng.uniform(-.07, .07)) * UP
        bend = .48 * crown + .085 * axis(a + 1.35)
        m.tube([foot, bend, crown], .023, 3, BARK)
        for j, sign in enumerate((-1, 1, 0)):
            angle = a + sign * rng.uniform(.65, 1.27)
            start = bend + (.16 + .42 * j) * (crown - bend)
            tip = start + axis(angle) * rng.uniform(.22, .42) + UP * h * rng.uniform(.09, .24)
            if not far:
                m.tube([start, tip], .009, 3, BARK)
            _hazel_shoot(m, start, tip, angle, .94 + .07 * index, rng, far)
    return m


def models(folder):
    surfaces.ground()
    surfaces.vegetation()
    MATERIALS[BARK] = (1.8, 3.6)
    for key, maker, count in (("fir", fir, len(FIRS)), ("hazel", hazel, 3)):
        for index in range(count):
            for far in (False, True):
                suffix = "_far" if far else ""
                maker(index, far).write(folder / f"uplands_{key}_{index}{suffix}.glb")
