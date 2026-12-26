"""Stone outcrops and remnants of field boundaries on the Uplands approaches."""
from functools import lru_cache
import math
from typing import NamedTuple

import numpy as np

from kit import MATERIALS
from textures import Canvas, save, smooth

GRIT = "uplands_grit"

# X, Z, bearing of the bedding plane, scale, relative heights of neighbouring blocks.
# Leave the crest between the crossing and the fork open. The tall split tor on
# the north shoulder marks the descent to the junction of the two service roads.
TORS = [
    (-37, 150, -24, 1.05, (.29, .78, .56)),
    (24, 139, 32, 1.16, (.61, .95, .47, .28)),
    (-8, 109, -50, .94, (.44, .78)),
    (-75, 99, -22, 1.23, (.33, .88, 1, .48)),
    (73, 109, 37, .98, (.51, .87, .3)),
    (45, 86, 21, .85, (.36, .65)),
    (-48, 49, 24, 1.18, (.39, .91, .69)),
    (-65, 28, 16, 1.12, (.62, 1, .42, .26)),
    (60, 38, 56, 1.28, (.35, .71, 1, .71)),
    (72, 54, 35, .82, (.52, .28)),
    (-24, 4, -35, .89, (.63, .41)),
    (29, 7, 22, .97, (.34, .57, .31)),
    (-10, -29, 20, 1.47, (.41, 1.17, .97, .46)),
    (-16, -35, 28, .78, (.8, .51)),
    (18, -44, 19, .89, (.5, .88, .42)),
    (-34, -80, 8, 1.13, (.37, .76, 1)),
    (42, -48, -28, 1.08, (.95, .66, .49)),
    (31, -98, -14, 1.21, (.51, .87, .76, .4)),
    (-34, -119, -21, .96, (.3, .88, .62)),
    (-85, -143, 32, 1.19, (.32, .77, .44)),
    (92, -131, 31, 1.07, (.46, 1, .33)),
    (-138, -140, 44, 1.3, (.49, .98, .76, .27)),
    (143, -121, 42, 1.13, (.37, .95, .65)),
    (-168, -65, 63, .91, (.67, .36)),
    (165, -72, 63, .99, (.53, .83, .41)),
    (-125, 3, 31, 1.16, (.47, .91, .64)),
    (122, 7, -34, 1.36, (.41, 1, .71, .42)),
    (101, 52, -34, .91, (.28, .76, .4)),
    (-95, 44, 9, 1.12, (.51, .82, .42)),
    (-136, 52, -18, .81, (.56, .92)),
    (-166, 17, 45, 1.16, (.41, .92, .71)),
    (148, 38, 28, .98, (.46, .8, .37)),
    (-26, 192, 13, .94, (.62, .94, .37)),
    (54, 166, 11, 1.13, (.41, .85, .79)),
]

# Pairs follow the same field line with a gap for an old gateway.
# Centre, yaw and length in two-metre sections, south to north.
WALLS = [
    (-29, 122, -22, 5), (-15, 116, -22, 4),
    (31, 117, 22, 5), (46, 111, 22, 6),
    (-85, 84, 17, 6), (90, 85, -31, 5),
    (-128, 30, 82, 6), (-130, 14, 82, 4),
    (140, 64, 72, 4), (144, 53, 72, 6),
    (-82, 7, -11, 6), (-66, 10, -11, 4),
    (71, 15, 34, 5),
    (-32, -45, 17, 6), (-16, -50, 17, 5),
    (26, -78, -15, 5), (41, -74, -15, 4),
    (-21, -102, 72, 5), (12, -123, -36, 5),
    (-114, -117, 16, 6), (116, -115, -21, 5),
]


class Block(NamedTuple):
    x: float
    z: float
    yaw: float
    width: float
    depth: float
    height: float
    wall: bool

    def world(self, u, v):
        a = math.radians(self.yaw)
        c, s = math.cos(a), math.sin(a)
        return self.x + c*u + s*v, self.z - s*u + c*v

    def samples(self):
        u, v = np.meshgrid(np.linspace(-self.width/2, self.width/2, 11),
                           np.linspace(-self.depth/2, self.depth/2, 9))
        return self.world(u, v)


@lru_cache(None)
def blocks():
    rng = np.random.default_rng(894)
    pieces = []
    for x, z, yaw, scale, heights in TORS:
        widths = scale * rng.uniform(1.85, 3.24, len(heights))
        axis = Block(x, z, yaw, 0, 0, 0, False)
        u = -.5 * sum(widths)
        for w, h in zip(widths, heights):
            px, pz = axis.world(u + .5*w, rng.uniform(-.32, .32))
            pieces.append(Block(px, pz, yaw + rng.uniform(-9, 9), w + .3,
                                scale * rng.uniform(1.72, 2.68), scale * h * 2.85, False))
            u += w
    for x, z, yaw, count in WALLS:
        axis = Block(x, z, yaw, 0, 0, 0, True)
        courses = rng.integers(4, 7)
        for k in range(count):
            px, pz = axis.world(2*k - count + 1, 0.)
            lost = rng.integers(0, 3) if k in (0, count - 1) else 0
            pieces.append(Block(px, pz, yaw, 2., .72, .252 * (courses - lost), True))
    return tuple(pieces)


def margin(x, z):
    """Signed distance in metres from plant candidates to the nearest solid."""
    x, z = np.broadcast_arrays(x, z)
    result = np.full(x.shape, np.inf)
    for b in blocks():
        a = math.radians(b.yaw)
        c, s = math.cos(a), math.sin(a)
        dx, dz = x - b.x, z - b.z
        u = abs(c*dx - s*dz) - b.width/2
        v = abs(s*dx + c*dz) - b.depth/2
        dist = np.maximum(u, 0)**2 + np.maximum(v, 0)**2 - np.minimum(np.maximum(u, v), 0)**2
        np.minimum(result, dist, out=result)
    return np.sign(result) * np.sqrt(np.abs(result))


def populate(site, height):
    site.stonework = []
    for b in blocks():
        ground = height(*b.samples())
        base = float(ground.min()) - .32
        top = float(ground.mean()) + b.height
        site.turn("fieldwall" if b.wall else "tor", "concrete", b.x, b.z,
                  b.width, b.depth, top - base, b.yaw, base, draw=False)
        site.stonework.append((b, base, top))


def gritstone():
    # Iron staining, horizontal bedding cracks and small colonies of pale lichen.
    c = Canvas(307, 1024, 1024, 3.5, 3.5)
    grain, bed, stain = c.noise(.048), c.noise(1.5, 7), c.noise(1.25, .48)
    seam = 1 - smooth(abs(bed + .075 * grain), .01, .21)
    bloom = smooth(c.noise(.39) + .42 * grain - .55 * stain, 1.05, 1.77)
    shade = 1 + .073*grain + .064*bed + .105*stain - .3*seam
    color = shade[..., None] * np.array([.405, .383, .337], "f4")
    color += (np.array([.417, .444, .309]) - color) * bloom[..., None]
    relief = .00078*grain + .003*bed + .002*stain - .004*seam + .002*bloom
    save(GRIT, color, c.normal(relief), .81 + .05*grain + .08*bloom)


def slab(mesh, rng, x, width, depth, low, high, wall):
    # A clipped footprint and a broken shoulder. Layer ends recede at joints.
    a, b = width / 2, depth / 2
    edge = min(a, b, high - low)
    corners = rng.uniform(.12, .46, 8) * edge
    u = np.array([-a + corners[0], a - corners[1], a, a, a - corners[4], -a + corners[5], -a, -a])
    v = np.array([-b, -b, -b + corners[2], b - corners[3], b, b, b - corners[6], -b + corners[7]])
    bevel = edge * rng.uniform(.06, .19, 8)
    pitch = rng.uniform(-.05, .05)
    rings = []
    for y, inset in [(low, .62), (low + bevel, 0.), (high - bevel, 0.), (high, 1.)]:
        r = 1 - inset * bevel / max(a, b) + rng.uniform(-.035, .032, 8)
        lift = 0 if wall else u * pitch
        rings.append(np.column_stack((x + u*r, y + lift + rng.uniform(-.025, .025, 8)*edge, v*r)))
    # Give every triangle its own plane normal, but keep the grain continuous
    # around the broken edges and stagger the texture between strata.
    sides = np.arange(24)
    follow = sides + np.where(sides % 8 == 7, -7, 1)
    rim = np.arange(8)
    triangles = np.vstack((np.column_stack((sides, sides + 8, follow + 8)),
                           np.column_stack((sides, follow + 8, follow)),
                           np.column_stack((rim, (rim + 1) % 8, np.full(8, 33))),
                           np.column_stack((24 + rim, np.full(8, 32), 24 + (rim + 1) % 8))))
    points = np.vstack([*rings, rings[-1].mean(axis=0), rings[0].mean(axis=0)])
    path = np.r_[0., np.cumsum(np.hypot(np.diff(np.r_[u, u[0]]), np.diff(np.r_[v, v[0]])))]
    xyz = points[triangles]
    n = np.cross(xyz[:, 1] - xyz[:, 0], xyz[:, 2] - xyz[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    uv = np.stack([path[triangles % 8], xyz[..., 1]], axis=-1)
    for i in (7, 15, 23):
        uv[i, 2, 0] = path[-1]
        uv[i+24, 1:, 0] = path[-1]
    uv[-16:] = xyz[-16:][:, :, [0, 2]] * (1., -1.)
    uv = uv / 3.5 + rng.random(2)
    mesh.raw(xyz.reshape(-1, 3), np.repeat(n, 3, axis=0), uv.reshape(-1, 2),
             np.arange(xyz.size // 3), GRIT)


def draw(site, mesh):
    gritstone()
    MATERIALS[GRIT] = (3.5, 3.5)
    rng = np.random.default_rng(8125)
    for b, base, top in site.stonework:
        mesh.push(b.x, 0, b.z, b.yaw)
        if b.wall:
            count = round(b.height/.252)
            for row in range(count):
                edges = np.linspace(-1, 1, rng.integers(4, 6))
                edges[1:-1] += rng.uniform(-.14, .14, len(edges) - 2)
                high = top - .252 * (count - row - 1)
                low = base if row == 0 else high - .261
                for a, c in zip(edges, edges[1:]):
                    slab(mesh, rng, (a+c)/2, c-a+.012, (.8 - .028*row)*rng.uniform(.94, 1.06),
                         low, high + rng.uniform(-.009, .012), True)
        else:
            count = max(1, round(b.height/.78))
            cuts = np.linspace(top - b.height, top, count + 1)
            cuts[0] = base
            cuts[1:-1] += rng.uniform(-.17, .17, count - 1)
            for low, high in zip(cuts, cuts[1:]):
                slab(mesh, rng, rng.uniform(-.07, .07), b.width*rng.uniform(.95, 1.04),
                     b.depth*rng.uniform(.95, 1.04), low - .26, high, False)
        mesh.pop()
