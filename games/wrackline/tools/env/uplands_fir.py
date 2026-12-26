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

    def bough(self, root, out, side, length, rise, bend, sag, width, far, rng):
        """Two combs folding over one spine. Large splits cast actual gaps onto the floor."""
        def spine(t):
            curve = 4 * t * (1 - t)
            return root + t * (length * out + rise * UP) + curve * (bend * side - sag * UP)

        base = len(self.points)
        for f in (0., .49, 1.):
            self.vertex(spine(f), UP + f * out, length * f / 1.4, 0.)
        for sign in (-1, 1):
            wing = side * sign
            spread = width * rng.uniform(.74, 1.21)
            hang = rng.uniform(.42, 1.05)
            edge = []
            # The underside of the branch curls down at the sides. Offset opposing
            # ends so they don't form regular whorls when looking up through a tree.
            for i, t in enumerate((.15, .36, .56, .74)):
                f = t + rng.uniform(-.042, .042)
                w = spread * rng.uniform(.82, 1.12) * (1.18 - .19*i)
                drop = min(.93, hang * w * rng.uniform(.62, 1.39))
                sweep = rng.uniform(.11, .18)
                edge.append((f, w, drop, sweep))
            if far:
                edge = [edge[0], edge[2]]
            previous = base
            for i, (f, w, drop, sweep) in enumerate(edge):
                first = len(self.points)
                p = spine(f) + w*wing + sweep*length*out - drop*UP
                p[1] = max(p[1], min(1.02, root[1] - .18))
                uv = np.array([(f + sweep)*length / 1.4, sign*w / 1.4])
                if i and not far:
                    # Cut back toward the spine, keeping each notch between its tips.
                    notch = .54 * spine(.49) + .23 * (self.points[previous] + p)
                    uv_mid = .54 * np.array(self.uv[base+1]) + .23 * (np.array(self.uv[previous]) + uv)
                    self.vertex(notch + .07*UP, UP + .35*wing, *uv_mid)
                self.vertex(p, .72*UP + .59*out + (w / spread)*wing, *uv)
                for k in range(first, len(self.points)):
                    self.tris.extend((previous, k, base+1, base+1, k, previous))
                    previous = k
            self.tris.extend((previous, base+2, base+1, base+1, base+2, previous))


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
                (.93*h, .14), (h, .035)]], 6 if far else 12, True)
    if not far:
        for j in range(6):
            d = radial(j * 2.4)
            wood.limb([(UP * r * detail.uniform(.9, 2), r * .49),
                       (r * d + .07 * UP, .41 * r),
                       (r * detail.uniform(1.9, 3.1) * d - .52 * UP, .08 * r)], 4)
        # Shaded-out limbs die back below the live crown.
        for j in range(int(skirt * 1.25)):
            a = j * 2.4
            foot = bole(detail.uniform(.86, skirt + .2))
            d = radial(a) * detail.uniform(.32, 1.29)
            elbow = foot + d * .75 - .12 * UP
            wood.limb([(foot, .064), (elbow, .04), (foot + d, .023)], 3)
            if j % 3 == 1:
                wood.limb([(elbow, .027), (elbow + .34 * radial(a + .66) - .09 * UP, .007)], 3)

    # Spiral around the trunk in uneven cohorts, with longer side growth below
    # the leader. Leave the inner wood exposed only on the oldest limbs.
    count = round((h - skirt) * 3.8)
    for j in range(count):
        t = j / count
        a = j * 2.4 + layout.uniform(-.49, .49)
        out, side = radial(a), radial(a + math.pi / 2)
        foot = bole(skirt + (h - skirt) * t + layout.uniform(-.26, .26))
        length = reach * (1 - t) ** (.51 + .025 * index) * layout.uniform(.82, 1.27)
        bend = length * layout.uniform(-.09, .09)
        sag = length * layout.uniform(.012, .107)
        rise = .8 * t - .13 + layout.uniform(-.51, .37)
        rise = max(rise, 1.05 - foot[1])
        width = .27 + length * layout.uniform(.25, .39)
        root = foot
        if t < .49:
            root = foot + out * length * layout.uniform(.07, .22) - .095 * UP
            if not far:
                wood.limb([(foot, .043 + .012 * length), (root + .13 * out, .029)], 3)
        offset = (root - foot) @ out
        leaves.bough(foot if far else root, out, side, length if far else length - offset,
                     rise, bend, sag, width, far, layout)

    for j in range(5):
        f = j / 5
        a = j * 2.4
        leaves.bough(bole(h - 1.32 + f), radial(a), radial(a + math.pi / 2),
                     .78 - .69*f, .61, .045, .02, .43 - .26*f, far, layout)
    mesh = Mesh()
    wood.write(mesh, bark)
    leaves.write(mesh, pine)
    return mesh
