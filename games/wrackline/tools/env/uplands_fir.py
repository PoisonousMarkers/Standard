"""Uplands grand firs. Build the same wood and foliage scaffold at both distances."""
import math

import numpy as np

from kit import Mesh, unit

UP = np.array([0., 1., 0.])


def radial(a):
    return np.array([math.cos(a), 0., math.sin(a)])


class Part:
    """Keep each material in one draw even where branches cross the kit's cell boundaries."""
    def __init__(self):
        self.points, self.normals, self.uv, self.tris = [], [], [], []

    def vertex(self, p, n, u, v):
        self.points.append(p)
        self.normals.append(unit(n))
        self.uv.append((u, v))

    def write(self, mesh, material):
        mesh.raw(self.points, self.normals, self.uv, self.tris, material)

    def limb(self, profile, sides, flare=False):
        """A taper along a shallow curve, with continuous grain and a fluted root collar."""
        line = unit(profile[-1][0] - profile[0][0])
        across = unit(np.cross(line, UP if abs(line[1]) < .86 else radial(0)))
        around = np.cross(line, across)
        length = 0.
        for i, (p, radius) in enumerate(profile):
            if i:
                length += np.linalg.norm(p - profile[i - 1][0])
            base = len(self.points)
            for j in range(sides + 1):
                a = j * math.tau / sides
                n = math.cos(a) * across + math.sin(a) * around
                bulge = 0.
                if flare:
                    bulge = (.055 + .12 * max(0., 1 - length / 2)) * math.cos(5*a + .13*length)
                self.vertex(p + radius * (1 + bulge) * n, n, j / sides, length / 3.6)
                if i and j:
                    k = base + j
                    q = k - sides - 1
                    self.tris.extend((q-1, q, k, q-1, k, k-1))
        if not flare:
            for j in range(1, sides - 1):
                self.tris.extend((base, base + j, base + j + 1))

    def needles(self, start, tip, width, roll, far, rng):
        """Split a shoot into drooping fingers. The three outer tips survive at distance."""
        span = np.linalg.norm(tip - start)
        line = (tip - start) / span
        left = unit(np.cross(line, UP))
        wing = left * math.cos(roll) + np.cross(line, left) * math.sin(roll)
        down = np.cross(line, wing)
        base = len(self.points)
        self.vertex(start, .52 * UP - line, 0., .4)
        self.vertex(tip, .6 * UP + line, span / 1.4, .4)
        # An asymmetric section with two outstretched wings and a short underskirt.
        # Narrow notches between the forked ends let light through from below.
        section = [(1., -.29), (.02, .91), (-1., -.25)]
        ring = []
        for i, (x, y) in enumerate(section):
            across = wing * x + down * y
            length = (.69, .48, .58)[i]
            if far:
                ring.append((length, 1.12 * across))
            else:
                prev = section[i-1]
                back = prev[0] * wing + prev[1] * down
                ring.extend(((rng.uniform(.28, .54), .37 * (across + back)),
                             (rng.uniform(.41, .64), .87 * across + .26 * back),
                             (rng.uniform(.36, .48), .43 * across + .06 * back),
                             (length + rng.uniform(-.08, .11), across)))
        for i, (f, d) in enumerate(ring):
            p = start + span * f * line + width * d
            self.vertex(p, .7 * UP + .65 * line + d, f * span / 1.4, .4 + width * (d @ wing) / 1.4)
            a, b = base + 2 + i, base + 2 + (i + 1) % len(ring)
            self.tris.extend((base, b, a, base + 1, a, b))


def tree(index, far, size, bark, pine):
    h, r, skirt, reach = size
    wood, leaves = Part(), Part()
    layout = np.random.default_rng(67 + index)
    detail = np.random.default_rng(301 + index)
    lean = radial(index * 2.4) * (.012, .038, .017, .026, .043)[index]

    def bole(y):
        return y * UP + lean * max(y, 0.) ** 2 / h

    wood.limb([(bole(y), r * scale) for y, scale in
               [(-.6, 1.46), (.12, 1.19), (1.1, .97), (.36*h, .78), (.71*h, .41),
                (.93*h, .14), (h, .035)]], 8 if far else 18, True)
    if not far:
        for j in range(6):
            d = radial(j * 2.4)
            wood.limb([(UP * r * detail.uniform(.9, 2), r * .49),
                       (r * d + .07 * UP, .41 * r),
                       (r * detail.uniform(1.9, 3.1) * d - .52 * UP, .08 * r)], 6)
        # Shaded-out limbs die back below the live crown.
        for j in range(int(skirt * 2)):
            a = j * 2.4
            foot = bole(detail.uniform(.86, skirt + .2))
            d = radial(a) * detail.uniform(.32, 1.29)
            elbow = foot + d * .75 - .12 * UP
            wood.limb([(foot, .064), (elbow, .04), (foot + d, .023)], 5)
            if j % 3 == 1:
                wood.limb([(elbow, .027), (elbow + .34 * radial(a + .66) - .09 * UP, .007)], 3)

    tiers = round((h - skirt) / .96)
    for tier in range(tiers):
        t = tier / tiers
        count = layout.integers(4, 7)
        phase = layout.uniform(0, math.tau)
        for j in range(count):
            if layout.random() < .19 - .12 * t:
                continue
            a = phase + (j + layout.uniform(-.22, .22)) * math.tau / count
            out, side = radial(a), radial(a + math.pi / 2)
            foot = bole(skirt + (h - skirt) * t + layout.uniform(-.32, .32))
            length = reach * (1 - t) ** (.68 + .06 * index) * layout.uniform(.69, 1.08)
            bend = length * layout.uniform(-.12, .12)
            sag = length * layout.uniform(.045, .16)
            rise = .79 * t - .23 + layout.uniform(-.26, .27)
            elbow = foot + .53 * length * out + bend * side + (.53 * rise - sag) * UP
            end = foot + length * out + rise * UP
            radius = .019 + .016 * length
            wood.limb([(foot, radius), (elbow, radius * .62), (end, .011)], 3 if far else 4)
            # Stagger paired side shoots along the two woody segments. Older branches
            # have a bare throat and pendulous tips, younger ones turn up into the light.
            for k, f in enumerate((.32, .46, .58, .71, .83)):
                root = foot + 2*f*(elbow - foot) if f < .5 else elbow + (2*f - 1)*(end - elbow)
                sign = -1 if k % 2 else 1
                spread = layout.uniform(.26, .46) * (1.38 - f)
                drop = layout.uniform(.02, .23) * (1 - t)
                size_m = .15 + length * .85
                tip = root + size_m * (layout.uniform(.22, .41)*out + sign*spread*side
                                       + (.19*t - drop)*UP)
                roll = sign * layout.uniform(-.39, .87)
                leaves.needles(root, tip, size_m * layout.uniform(.092, .166), roll, far, detail)
            tip = end + (.09 + length * .16) * out + (.17 + .13 * t) * UP
            leaves.needles(elbow + .31 * (end - elbow), tip, .065 + length * .106, .15, far, detail)

    # A few short, rising shoots around the leader close the crown without a cap.
    for j in range(7):
        f = j / 7
        start = bole(h - .94 + f * .85)
        tip = start + (.46 - .39*f) * radial(j*2.4) + (.62 - .29*f) * UP
        leaves.needles(start, tip, .2 - .13*f, .3, far, detail)
    mesh = Mesh()
    wood.write(mesh, bark)
    leaves.write(mesh, pine)
    return mesh
