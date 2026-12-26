"""Where a place meets the open ground: the flats run on through every place, and only its cast floors, trenches and rolled roads lie in them. Sand
has drifted over the rims of the floors, so that no straight line shows where one begins. The land under a floor lies a hand's width deeper."""
import importlib
from functools import lru_cache
import numpy as np
from scipy.ndimage import distance_transform_edt, map_coordinates

BARE = ("silt", "sand")                                          # what the flats themselves are made of: a place does not draw it
APRON = 2.6                                                       # m of cast floor round an open trench, whatever the plan says
LIP = 1.7                                                         # m of cast floor before a trench that runs out at the border of its place: under it the land falls to the bottom
LIP_DEPTH = .5
STEP = .2                                                         # m, the picture this is worked out on
smooth = lambda x: (lambda t: t * t * (3 - 2 * t))(np.clip(x, 0, 1))


def bare(s, x, z, kind):
    """Is the ground here the open land's own? kind: what the plan says it is made of. For floors that a place would draw (dress.ground)."""
    return kind in BARE and not any(a - APRON < x < b + APRON and c - APRON < z < d + APRON for a, b, c, d, _, _ in s.cuts)


def lips(s):
    """The floor outside the border before each trench that ends there: (x0, x1, z0, z1)."""
    sides = [[] for _ in range(4)]
    for a, b, c, d, _, roofed in s.cuts:
        if roofed: continue
        x, z = (max(a - APRON, s.x0), min(b + APRON, s.x1)), (max(c - APRON, s.z0), min(d + APRON, s.z1))
        if abs(a - s.x0) < .5: sides[0].append(z)
        if abs(b - s.x1) < .5: sides[1].append(z)
        if abs(c - s.z0) < .5: sides[2].append(x)
        if abs(d - s.z1) < .5: sides[3].append(x)

    # Neighbouring channels at Cable Halls share one slab.
    def join(spans):
        merged = []
        for a, b in sorted(spans):
            if merged and a <= merged[-1][1]: merged[-1][1] = max(b, merged[-1][1])
            else: merged.append([a, b])
        return merged

    return ([(s.x0 - LIP, s.x0, *z) for z in join(sides[0])] +
            [(s.x1, s.x1 + LIP, *z) for z in join(sides[1])] +
            [(*x, s.z0 - LIP, s.z0) for x in join(sides[2])] +
            [(*x, s.z1, s.z1 + LIP) for x in join(sides[3])])


def pictures(s, room=10.0):
    """What lies where in a place, on a fine grid with `room` metres round it: (x0, z0, metres inside a floor, metres from an open trench, in a dry room, in a road)."""
    x = np.arange(s.x0 - room, s.x1 + room, STEP) + STEP / 2; z = np.arange(s.z0 - room, s.z1 + room, STEP) + STEP / 2
    box = lambda a, b, c, d: (slice(*np.searchsorted(z, (c, d))), slice(*np.searchsorted(x, (a, b))))
    floor, road, trench, dry = (np.zeros((len(z), len(x)), bool) for _ in range(4))
    for a, b, c, d, k in s.floors: q = box(a, b, c, d); floor[q] = k not in BARE; road[q] = k == "road"
    for a, b, c, d, _, _ in s.cuts:
        trench[box(a, b, c, d)] = True; floor[box(max(a - APRON, s.x0), min(b + APRON, s.x1), max(c - APRON, s.z0), min(d + APRON, s.z1))] = True
    for q in lips(s): floor[box(*q)] = True
    for r in s.rooms:
        if abs(r["lo"][1]) < .3 and r["hi"][1] > 1.9: dry[box(r["lo"][0], r["hi"][0], r["lo"][2], r["hi"][2])] = True
    far = lambda m: distance_transform_edt(m) * STEP if (~m).any() else np.full(m.shape, 99.0)
    return x[0], z[0], far(floor) - far(~floor), far(~trench) if trench.any() else np.full(floor.shape, 99.0), dry & floor, far(road) - far(~road) if road.any() else np.full(road.shape, -99.0)


def slabs(s, X, Z):
    """How far inside the nearest slab of an old road each point is, metres, less than 0 outside. A slab lies by itself in the sand, a little turned."""
    best = np.full(X.shape, -99.0)
    for q in s.turned:
        if q["name"] != "road_slab": continue
        a = np.radians(q["yaw"]); dx, dz = X - q["at"][0], Z - q["at"][2]; u, v = dx * np.cos(a) - dz * np.sin(a), dx * np.sin(a) + dz * np.cos(a)
        best = np.maximum(best, np.minimum(q["size"][0] / 2 - abs(u), q["size"][2] / 2 - abs(v)))
    return best


@lru_cache(None)
def places():
    """The other sites' plans. Each brings looks of its own under names that the flats use too, so those are put back."""
    import dress; keep = dict(dress.LOOKS); out = {k: importlib.import_module(k).layout() for k in ("causeway", "marigold", "pumphouse", "ponds", "cable_halls", "keelyard", "outfall")}
    dress.LOOKS.clear(); dress.LOOKS.update(keep); return out


def lay(F, h, layers):
    """The land as the game draws it: h and layers of F.land(), with every place in it. They stay as they are for whoever asks where things stand."""
    h, layers = h.copy(), layers.copy(); g = np.linspace(-F.SIZE / 2, F.SIZE / 2, F.N)
    for key, (px, pz, y) in F.SITES.items():
        s = places()[key]; ox, oz = px - F.SIZE / 2, pz - F.SIZE / 2
        j = np.flatnonzero((g > ox + s.x0 - 9) & (g < ox + s.x1 + 9)); i = np.flatnonzero((g > oz + s.z0 - 9) & (g < oz + s.z1 + 9)); X, Z = np.meshgrid(g[j] - ox, g[i] - oz); at = np.ix_(i, j)
        x0, z0, floor, trench, dry, road = pictures(s); look = lambda a: map_coordinates(a.astype(float), [(Z - z0) / STEP, (X - x0) / STEP], order=1, mode="nearest"); f, t, d, r = look(floor), look(trench), look(dry), look(road)
        inside = (X >= s.x0 - .5) & (X <= s.x1 + .5) & (Z >= s.z0 - .5) & (Z <= s.z1 + .5); lump = (.6 * F.noise(91, 7) + .4 * F.noise(92, 3.2))[at]
        over = np.clip(.030 + .075 * lump - .055 * np.maximum(f, 0), -.12, .085)                 # over a floor's rim, and no farther than a few steps
        over = np.where(f < 0, np.maximum(over, 0) * smooth(1 + f / 4) - .012 * smooth(-f / 2), over); over = np.where((d > .4) & (f > .5), -.12, over)
        e = slabs(s, X, Z); sand = .098 + .035 * (.5 * lump + .5 * F.noise(94, 2.2)[at]) - .11 * np.maximum(e, 0)     # a slab's top is at .03 to .055: sand on its rim, here and there half over it
        over = np.where((e > -1.8) & (f < .3), np.maximum(over, np.where(e > 0, sand, sand * smooth(1 + e / 1.8))) - .10 * smooth((e - .9) / .5) * (lump < .3), over)
        over = np.minimum(over, -.06 + .06 * (t - 1.4) + .04 * lump)                            # it has run out before a trench, in no straight line either
        near = np.maximum.reduce([np.zeros_like(X)] + [smooth(1.4 - np.hypot(np.maximum(np.maximum(a - X, X - b), 0), np.maximum(np.maximum(c - Z, Z - d_), 0)) / 3) for a, b, c, d_ in lips(s)])      # up to such a floor the land comes in level
        new = np.where(inside | (f > -4) & (np.abs(h[at] - y) < .06), y + over, h[at] * (1 - near) + (y + over) * near); new = np.where((t < 1.35) & inside, y - 4.0, new); h[at] = new
        old = layers[at]; k = (smooth((r + 1.1 * F.noise(93, 5)[at]) / 1.6 + .3) * (r > -3) * inside)[..., None]; layers[at] = old * (1 - k) + np.array((0, 0, 0, 1.0)) * k
    return h, layers
