"""The Long Flats between the sites: the ground of the whole map, what stands on it, the Barrage and the skip pylons.

`python build.py flats` writes the site's file and model like any other site, and also the land itself:
assets/sites/flats.height and flats.layers.png (formats in ENVIRONMENTS.md). `python flats.py` writes only the land.

Plan coordinates (0..900, the bank at z = 0) are used for everything that comes from the plan; `W` turns them into the
file's own, whose zero is the middle of the map. Heights are absolute: the tide's zero is Pumphouse Nine's ground.
"""
import json, math, sys
from functools import lru_cache
from pathlib import Path
import numpy as np
from scipy.interpolate import CubicSpline
from scipy.ndimage import gaussian_filter, map_coordinates
from place import Site
from kit import unit
from props import boxes, put
import dress as D
import hulks as K
import groundworks as GW
import far as FAR
import landform as LF

GAME = Path(__file__).resolve().parents[2]
SIZE, N = 900.0, 1025
STEP = SIZE / (N - 1)

# --- The plan ---------------------------------------------------------------------------------------------------------
SITES = dict(causeway=(450, 75, 5), marigold=(690, 215, 3), pumphouse=(215, 290, 0), ponds=(520, 385, -2), cable_halls=(280, 520, -4), keelyard=(660, 590, -6), outfall=(430, 775, -8))
BOUNDS = dict(causeway=(-60, 60, -30, 30), marigold=(-45, 45, -40, 40), pumphouse=(-45, 45, -40, 40), ponds=(-70, 70, -50, 50), cable_halls=(-60, 60, -48, 48), keelyard=(-70, 106, -50, 50), outfall=(-80, 80, -45, 45))
SKIPS = [(350, 200), (600, 310), (420, 610)]
BELLS = [(590, 650), (200, 560), (140, 330)]
CREEKS = [[(330, 262), (395, 330), (438, 415), (456, 436), (447, 449), (442, 464), (437.5, 480), (435.5, 496), (439, 512), (443, 530), (441, 548), (452, 568), (474, 612), (520, 690), (470, 745)],
          [(130, 385), (165, 480), (185, 590), (290, 640), (390, 690), (470, 745)],
          [(800, 320), (835, 450), (800, 560), (790, 670), (640, 700), (520, 690)]]
ROADS = [[(450, 75), (400, 150), (290, 235), (235, 262)], [(235, 312), (270, 400), (345, 452), (388, 455), (403, 458), (413, 466), (420, 479), (424.5, 494), (428.8, 511), (430, 525), (432, 600), (424, 690), (430, 735)],
         [(450, 75), (520, 200), (545, 330)], [(560, 430), (600, 500), (600, 530)], [(480, 92), (620, 165), (668, 190)], [(388, 455), (356, 486), (350, 540)]]
SHIPS = [(120, 170, 20, 70, 11), (760, 400, -35, 90, 16), (321, 744, 60, 60, 13), (560, 545, 15, 45, 9), (120, 680, -20, 75, 14)]     # x, z, turn (clockwise), length, beam

HULK = (463, 517, -122, 40, 9.6)                                     # the sixth, that the plan does not know: the ground was not made for her


# The place the whole map is measured by: from beside the works' road to the Barrage, the wreck to the left, the water winding away before you. Low
# banks, open water, and nothing there that was not set down on purpose
STAGE = (441, 524, 58, 104)                                          # its middle, and half its width and length


def staged(x, z, soft=.35):
    """1 in that place, 0 outside it, for places in the plan."""
    a, b, c, d = STAGE; return smooth((1 - np.hypot((x - a) / c, (z - b) / d)) / soft)


def W(x, z): return x - SIZE / 2, z - SIZE / 2
def smooth(x): x = np.clip(x, 0, 1); return x * x * (3 - 2 * x)


# --- The land ---------------------------------------------------------------------------------------------------------
def dseg(X, Z, pts):
    """Metres to a line through points."""
    D = np.full(X.shape, 1e9)
    for (ax, az), (bx, bz) in zip(pts, pts[1:]):
        t = np.clip(((X - ax) * (bx - ax) + (Z - az) * (bz - az)) / ((bx - ax) ** 2 + (bz - az) ** 2), 0, 1)
        D = np.minimum(D, np.hypot(X - ax - t * (bx - ax), Z - az - t * (bz - az)))
    return D


def curve(pts, step=4.0):
    """A smooth line through the points, one every `step` metres."""
    P = np.asarray(pts, float); s = np.r_[0, np.cumsum(np.sqrt(np.hypot(*np.diff(P[:, :2], axis=0).T)))]
    q = CubicSpline(s, P, bc_type="natural")(np.linspace(0, s[-1], 400)); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q[:, :2], axis=0).T))]
    u = np.linspace(0, d[-1], max(2, round(d[-1] / step) + 1)); return np.stack([np.interp(u, d, q[:, k]) for k in range(P.shape[1])], 1)


def noise(seed, metres):
    """Smooth noise, about -1..1, with lumps of this size."""
    s = metres / STEP / 2.6
    k = max(1, int(s / 3)); n = N // k + 8                       # big lumps on a coarse grid: quicker and the same
    a = gaussian_filter(np.random.default_rng(seed).normal(size=(n, n)), s / k, mode="wrap"); a /= a.std() * 2
    g = np.arange(N) / k + 3
    return a if k == 1 and n == N else map_coordinates(a, np.meshgrid(g, g, indexing="ij"), order=3 if k > 1 else 1)


def outside(X, Z, key, grow=0.0):
    """Metres outside a site's bounds, negative inside."""
    x, z, _ = SITES[key]; a, b, c, d = BOUNDS[key]
    dx, dz = np.maximum(x + a - X, X - x - b) - grow, np.maximum(z + c - Z, Z - z - d) - grow
    return np.where((dx > 0) & (dz > 0), np.hypot(np.maximum(dx, 0), np.maximum(dz, 0)), np.maximum(dx, dz))


@lru_cache(None)
def land():
    """Everything about the ground on the 1025 x 1025 grid, [z, x]: height and the amounts of sand, silt, deep and road."""
    g = np.linspace(0, SIZE, N); X, Z = np.meshgrid(g, g)
    warp = noise(11, 64) * 13 + noise(12, 24) * 3.5, noise(13, 64) * 13 + noise(14, 24) * 3.5
    stage = staged(X, Z); warp = warp[0] * (1 - stage), warp[1] * (1 - stage)
    h = np.interp(Z + 14 * np.sin(X / 95) + 9 * np.sin(X / 41 + 1), [0, 30, 75, 150, 215, 310, 385, 464, 520, 590, 656, 775, 880], [9, 7.6, 5, 3, 1.9, 0, -1.8, -3.4, -4.3, -5.6, -6.8, -7.8, -8.4])
    h = h + .22 * np.sin(X / 23 + Z / 61) * np.sin(Z / 19 - X / 77) + .16 * noise(1, 34) + .05 * noise(2, 9)
    away = np.min([outside(X, Z, k, 4) for k in SITES], 0)          # from the level ground of the nearest site
    road = np.min([dseg(X + noise(15, 40) * 1.5, Z + noise(16, 40) * 1.5, p) for p in ROADS], 0)
    onroad = smooth((8 - road) / 5)
    quiet = smooth(away / 14) * (1 - onroad)                        # where the ground may be rough

    # creeks: the plan's three, wandering, and the small gullies that feed them
    creek = np.full(X.shape, 1e9); wide = 1 + .25 * noise(17, 70);     run = np.full(X.shape, 1e9); wander = 2.1 * np.sin(X / 9.5 + Z / 12 + 1.6 * noise(41, 45)) + .8 * noise(42, 17)      # in its bed the water swings from side to side
    for p in CREEKS:
        q = curve(p, 6); d = dseg(X + warp[0], Z + warp[1], q); side = np.zeros_like(d); best = np.full(d.shape, 1e9)
        for (ax, az), (bx, bz) in zip(q, q[1:]):
            near = np.hypot(X + warp[0] - (ax + bx) / 2, Z + warp[1] - (az + bz) / 2); side = np.where(near < best, np.sign((bx - ax) * (Z + warp[1] - az) - (bz - az) * (X + warp[0] - ax)), side); best = np.minimum(best, near)
        run = np.where(d < creek, np.abs(d * side - wander), run); creek = np.minimum(creek, d)
    c = smooth(1.35 - creek / wide / (8 - 2.6 * stage)) * smooth((away + 2) / 12)
    c *= 1 - .55 * onroad
    near = smooth(1.5 - creek / 60)
    vein = np.abs(noise(18, 42) + .35 * noise(19, 15)); g1 = smooth(1 - vein / .10) * near * quiet * smooth(creek / 14) * (1 - stage)
    vein2 = np.abs(noise(20, 26)); g2 = smooth(1 - vein2 / .10) * smooth(1.2 - creek / 26) * quiet * (1 - stage)

    # sand ribs: long crests across the way the water runs, only where the ground is high and free
    sandy = smooth(.5 + .9 * noise(21, 70) + smooth(creek / 50) * .5 - .15)
    phase = (Z + 7 * noise(22, 34) + 2 * noise(23, 13)) * math.tau / 5.2
    wave = np.sin(phase) + .3 * np.sin(2 * phase + 1)
    ribs = wave * .075 * (.4 + .6 * smooth(noise(24, 40) + .6)) * sandy * quiet * (1 - c)
    bars = .28 * smooth(noise(25, 28) * 1.6 - .25) * sandy * quiet * (1 - c)      # low sandbanks

    h = h + ribs + bars + .6 * onroad * smooth((away + 6) / 10) * (1 - .7 * stage)
    h = np.maximum(h - 1.7 * c * (1 - .78 * stage) - .38 * g1 - .28 * g2, -9 + .1 * (c < .1) + .04 * noise(26, 12))

    # the sea digs round what stands in its way, and leaves the sand behind it
    scour = np.zeros_like(h)
    for x, z, a, L, b in SHIPS:
        ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a)); u, v = (X - x) * ca + (Z - z) * sa, -(X - x) * sa + (Z - z) * ca
        d = np.hypot(np.maximum(np.abs(u) - b * .42, 0), np.maximum(np.abs(v) - L * .42, 0)); inside = d <= 0
        scour = np.maximum(scour, np.where(inside, .1, np.exp(-((d - 2.5) / 2.6) ** 2)) * smooth(away / 10) * (1 - onroad))
        lee = np.exp(-((u - b * 1.15) / (b * .55)) ** 2 - (v / (L * .36)) ** 2); h += .7 * lee * smooth(away / 10) * (1 - onroad) * (1 - c)
    h -= .5 * scour * (1 - .7 * c)
    x, z, a, L, b = HULK; ca, sa = math.cos(math.radians(a)), math.sin(math.radians(a)); u, v = (X - x) * ca + (Z - z) * sa, -(X - x) * sa + (Z - z) * ca; ragged = .7 * noise(43, 7) + .35 * noise(44, 3)
    d = np.hypot(np.maximum(np.abs(u) - b * .40, 0), np.maximum(np.abs(v) - L * .44, 0)) + ragged; moat = np.exp(-((np.maximum(d, 1.2) - 1.2) / 1.9) ** 2) * smooth(away / 6) * (1 - onroad); lee = np.exp(-((u - b * .78) / 3.4) ** 2 - ((v - 3) / (L * .42)) ** 2) * (1 - c)
    h += .95 * lee * (1 - .15 * moat) * (.75 + .6 * noise(83, 9)) - .13 * moat * (1 - .7 * c); scour = np.maximum(scour, moat)

    for key, (x, z, y) in SITES.items():
        w = smooth(1 - outside(X, Z, key, 4) / 28); ok = 1 - smooth(c * 1.2) * (outside(X, Z, key, 4) > 0) * .85
        h = h * (1 - w * ok) + y * w * ok
    for key, (x, z, y) in SITES.items(): h[outside(X, Z, key, 4) <= 0] = y
    # The shape between the places (landform.py): bars, ledges of old mud, hollows, and the side creeks that cut through all of it
    k = LF.calm(X, Z, away, road, SHIPS + [HULK], [(x, z, 12) for x, z in SKIPS] + [(x, z + 24, 4) for x, z in SKIPS] + [(x + 5, z, 14) for x, z in BELLS] + [(x, z, 8) for x, z, _ in SHELTERS], [(g_, 2.5) for g_ in GROYNES])
    for x in {x for x, _ in SKIPS}: k = np.minimum(k, smooth((np.abs(X - x - 3.4) - 2.0) / 5) + (Z > dict(SKIPS)[x] + 30))      # under the skips' masts and cables
    real = []
    for p in CREEKS:                                                 # the beds' middles on the map: the land was bent by `warp`
        q = curve(p, 5.0); x = q.copy(); at_ = lambda a, e: float(a[int(np.clip(round(e[1] / STEP), 0, N - 1)), int(np.clip(round(e[0] / STEP), 0, N - 1))])
        for _ in range(14): x = x * .4 + .6 * (q - np.array([(at_(warp[0], e), at_(warp[1], e)) for e in x]))
        real.append(x)
    cut, bed, bank_ = LF.carve(X, Z, LF.rills(X, Z, creek, real, k, STEP), STEP); cut, bed = cut * (1 - stage), bed * (1 - stage)
    where = noise(61, 120); bold = .68 + .32 * smooth(where * 1.4 + .75); n1 = LF.stretched(62, X + warp[0] * .8, Z + warp[1] * .8, 52, 21, .16, STEP) + .10 * noise(63, 8)
    bar = smooth((n1 - .06) / .40) * (.80 + .20 * smooth((n1 - .3) / .8)); bar_h = bar * 1.45 * bold * (.85 + .3 * noise(64, 45))      # sand and shell
    n2 = noise(65, 40) + .16 * noise(66, 7); mud = smooth((noise(67, 105) + .15 - .1 * bar) / .30); ledge = (.50 * smooth((n2 - .02) / .085) + .55 * smooth((n2 - .40) / .10)) * mud      # old mud, worn back in steps
    levee = .75 * np.exp(-((creek / wide - 15.5) / 4.2) ** 2) * smooth(noise(68, 38) * 1.4 + .35)
    hollow = smooth((noise(69, 25) - .34) / .34) * (1 - smooth(bar * 2)) * (1 - smooth(ledge * 2))
    more = LF.fill(X, Z, (np.maximum(bar_h, np.maximum(ledge, levee)) * k > .55) | (cut > .6) | (c > .3), k, STEP, .34 * noise(72, 24) + .14 * noise(73, 8)) * (1 + .18 * noise(71, 11)); bar = np.maximum(bar, np.clip(more, 0, 1)); bar_h = np.maximum(bar_h, 1.3 * more)
    k = k * (1 - smooth(c * 1.5)); raised = np.maximum(np.maximum(bar_h, ledge), levee) * (1 - .78 * stage) * (1 - .92 * smooth(1 - bank_ / 3.2) * (cut < 2) * (cut > .02))
    deeper = np.maximum(cut - 1.9 * c, 0) * np.minimum(1, k + (c > .05) * smooth((away - 5) / 12) * (1 - onroad))
    h = h + k * (raised - .50 * hollow) - deeper; h = np.maximum(h, np.minimum(-9 + .04 * noise(26, 12), h + 1))
    bar, ledge, hollow, bed = bar * bold * k, smooth(ledge * 2) * k, hollow * k, bed * smooth(deeper / .25)
    # what the ebb left standing where the sand is nearly level: round pools, long ones between the ribs, and small ones, 5 to 15 cm deep
    lie = np.hypot(*np.gradient(gaussian_filter(h, 4), STEP)); level = (1 - .88 * stage) * smooth(1.2 - lie / .11) * smooth((away - 5) / 6) * (1 - onroad) * (1 - smooth(c * 4))
    zone = noise(30, 90); wetland = .45 * zone + .25 * smooth(1.4 - creek / 70)      # more of them in some parts of the flats, and near the creeks
    soaked = smooth((zone + .35 * smooth(1.3 - creek / 60) + .15 * noise(45, 22) + .02) / .30)      # where water stays at all: whole reaches of it, and whole reaches without
    pool = np.maximum(smooth((noise(28, 13) + wetland - .66) / .30), smooth((hollow - .45) / .4)) * level * (1 - smooth(bar * 3)) * (1 - bed)
    there = smooth((noise(31, 30) + wetland - .15) / .45) * level * smooth(sandy * 2)
    between = smooth((-.15 - wave) / .45) * there                   # the troughs fill to one level: water lies flat
    h = h + (np.maximum(ribs, ribs * 0 - .012) - ribs) * there
    puddle = smooth((noise(32, 6) + .6 * wetland - .95) / .25) * level
    h = h + (gaussian_filter(h, 5) - .10 - h) * pool - .05 * puddle; pool = np.maximum(pool, np.maximum(between, .85 * puddle))
    for _ in range(14):                                             # soft banks: nothing steeper than about 1 in 2
        s = np.hypot(*np.gradient(h, STEP)); w = gaussian_filter(np.maximum(smooth((s - .30 - .08 * k) / .12), 0), 1.0); h = h + (gaussian_filter(h, 1.4) - h) * np.clip(w * 1.6, 0, 1) * (away > 0)
    for _ in range(12):                                             # and no single step to stumble over
        s = np.zeros_like(h); a, b = np.abs(np.diff(h, axis=0)), np.abs(np.diff(h, axis=1)); s[1:] = a; s[:-1] = np.maximum(s[:-1], a); s[:, 1:] = np.maximum(s[:, 1:], b); s[:, :-1] = np.maximum(s[:, :-1], b)
        h = h + (gaussian_filter(h, .9) - h) * gaussian_filter((s > .43).astype(float), .8).clip(0, .5) * 1.6 * (away > 0)
    for i, (x, z) in enumerate(SKIPS):                              # level ground to board from
        d = np.maximum(np.abs(X - x), np.abs(Z - z)); y = float(h[(np.abs(X - x) < 4) & (np.abs(Z - z) < 4)].mean()); w = smooth(1 - (d - 5.5) / 9); h = h * (1 - w) + y * w
    slope = np.hypot(*np.gradient(h, STEP))

    flat = lambda k: smooth(1.6 - slope / k)                        # water does not lie on a slope
    stream = smooth((c - .22) / .3) * smooth((3.4 * wide * (1 + stage * (-.18 + .5 * noise(82, 15))) - run) / 1.1) * flat(.12); spit = smooth((c - .6) / .3) * (1 - stream)      # the creek itself, and the spits it leaves on its inner bends
    pools = smooth(pool * 1.9 - .35) * soaked; gully = .8 * smooth(g1 * 1.6 - .4) + .55 * smooth(g2 * 1.6 - .5)
    deep = np.maximum(np.maximum(pools, gully) * flat(.075) * (1 - onroad), stream); deep = np.maximum(deep, smooth(scour * 1.7 - .75) * flat(.11) * .95); deep = np.maximum(deep, smooth((bed - .35) / .4) * flat(.16) * (1 - onroad)); deep = np.maximum(deep, smooth(hollow * 2.2 - .9) * flat(.10))
    silt = np.clip(smooth((c - .05) / .3) * (1 - .75 * spit) + .8 * g1 + .6 * g2 + .9 * scour + smooth(1 - sandy * 1.6) + .5 * smooth(pool * 3) * soaked + .85 * ledge + .9 * smooth(cut / .35) * k, 0, 1)
    tides = (h + .10 * noise(33, 9)) / .62                          # each tide left a band of mud along its line
    silt = np.maximum(silt, .8 * smooth(np.sin(tides * math.tau) * 1.6 - .5) * smooth(noise(34, 60) + .5))
    silt = np.maximum(silt, .85 * smooth(1 - (away + 5 * noise(29, 16)) / 12) * smooth(noise(84, 34) * 1.6 + .55)); silt = np.maximum(silt, .9 * smooth((noise(46, 80) + .2 * noise(47, 14) - .28) / .22))      # and reaches of smooth mud, whole
    ebb = smooth(1.2 - creek / 9); silt = silt * (1 - stage) + stage * np.maximum(.9 * ebb, .55 * smooth(noise(80, 26) * 1.5 - .35)) * (1 - .9 * smooth(lee * 2)); deep = deep * (1 - stage) + stage * np.maximum(stream, deep * smooth(moat * 2) * smooth(noise(81, 6) * 1.6 + .3) * (1 - smooth(lee * 2.4)))      # one water to follow, and firm sand on both sides of it
    # what dries first: the backs of the banks, pale and full of broken shell. The road's ground, thin enough to stay soft underfoot
    dry = smooth((bars / .28 - .35) / .5) * (1 - soaked) + .8 * smooth((noise(48, 95) + .3 * noise(49, 20) - .45) / .3) * (1 - soaked); dry = np.clip(dry, 0, 1) * smooth((creek - 9) / 8) * (1 - scour) * smooth(away / 10); dry = np.maximum(dry, smooth((bar - .42) / .35) * (.45 + .55 * smooth(noise(70, 30) + .5)) * (1 - ledge)); silt = silt * (1 - .8 * dry) * (1 - .75 * smooth(bar * 2.2) * (1 - ledge))
    # the road: two wheel tracks in packed ground, with water in long stretches of them, and shoulders that the tide has frayed
    line = np.min([dseg(X, Z, p) for p in ROADS], 0); edge = line + .9 * noise(27, 5) + .5 * noise(50, 2.6); r = smooth((4.3 - edge) / 1.7) * smooth((away + 1) / 5) * (1 - .8 * smooth(c * 1.6))
    rut = np.exp(-((line - 1.25) / .50) ** 2) * smooth(away / 4) * smooth((away + 1) / 5); stands = smooth(noise(35, 14) * 1.5 + .25)
    shoulder = smooth((6.5 - edge) / 2.0) * (1 - r) * smooth(away / 6); silt = np.maximum(silt, .75 * shoulder)
    deep = np.maximum(deep * (1 - .9 * r), .85 * rut * stands); r = np.maximum(r * (1 - .55 * rut * (1 - stands)), .46 * dry * (road > 7))
    layers = np.zeros((N, N, 4)); left = np.ones_like(h)
    for i, a in ((3, r), (2, deep), (1, silt)): layers[..., i] = left * a; left = left * (1 - a)
    layers[..., 0] = left
    fresh = np.clip(np.maximum(bed, .8 * smooth(1 - bank_ / 3)) * smooth(cut / .3) + .5 * smooth(1.6 - creek / 14), 0, 1) * smooth((away - 2) / 6)
    # For what grows and what lies here (growth.py, relics.py): ask with field(name, x, z), 0..1 if not said otherwise
    #   bar     backs of sand and shell, up to 1.5 m over their surroundings, first dry: lyme grass and shell on top (> .7), things washed up at the foot (.1 to .3)
    #   ledge   steps of firm old mud, .5 and 1 m high: glasswort, cord grass, small cliffs at their rims
    #   bank    slopes of 1 in 5 and more, of creeks and bars: tufts that hang over, mussels low down. Nothing wide stands well here
    #   bed     the bottom of the side creeks, under water: only stones and what sank
    #   pool    standing water, a hand deep: weed, stones with a wet foot
    #   fresh   soft mud beside running water: weed, tracks, no heavy things
    #   calm    1 where the ground has its new shape, 0 where it was kept level: beside roads, places, exits, wrecks, posts' ways, shelters
    #   open    quiet reaches meant to stay empty (> .5): ripples, water, one large thing at most
    #   creek, road, away (from the places' bounds): metres. slope: rise over run. sandy, dry, soaked as before
    bank = smooth((slope - .16) / .16) * (away > 2); open_ = smooth((.12 - np.maximum(gaussian_filter(np.maximum(bar, ledge), 9), gaussian_filter(bank, 9))) / .06) * smooth((creek - 14) / 8) * smooth((away - 8) / 8)
    return dict(h=h, layers=layers, stage=stage, bar=bar, ledge=ledge, bank=bank, bed=bed, pool=np.clip(pool, 0, 1) * soaked, fresh=fresh, calm=k, open=open_, dry=dry, soaked=soaked, warp=warp, wander=wander, wide=wide, stands=stands, creek=creek, c=c, road=road, away=away, slope=slope, sandy=sandy)


def height(x, z):
    """The ground at places in the file's own coordinates, as the game draws it."""
    # Match TerrainData.surfaceHeight and Jolt across the (0, 0) to (1, 1) diagonal.
    h = land()["h"]
    def cell(p):
        t = np.clip((np.asarray(p, float) + SIZE / 2) / STEP, 0, N - 1)
        i = np.minimum(t.astype(int), N - 2)
        return i, t - i
    i, u = cell(x)
    j, v = cell(z)
    return (h[j, i] * (1 - np.maximum(u, v)) + h[j + 1, i + 1] * np.minimum(u, v)
            + h[j, i + 1] * np.maximum(0, u - v) + h[j + 1, i] * np.maximum(0, v - u))


def write_land():
    from PIL import Image
    import seams
    L = land(); out = GAME / "assets/sites"; h, layers = seams.lay(sys.modules[__name__], L["h"], L["layers"])
    np.clip(np.round((h + 16) / 32 * 65535), 0, 65535).astype("<u2").tofile(out / "flats.height")
    a = np.round(layers * 255).astype(np.uint8); Image.fromarray(a, "RGBA").save(out / "flats.layers.png", optimize=True)
    return L


@lru_cache(None)
def shelter():
    """Where the ground itself hides who crouches behind it: crests that stand a metre and more over the foot of their bank. [z, x]"""
    from scipy.ndimage import minimum_filter
    h = land()["h"]; return h - minimum_filter(h, 13) > 1.05


G = lambda x, z: float(height(x, z))
def field(name, x, z):
    """A field of `land()` at a place in the file's coordinates."""
    return float(land()[name][int(np.clip(round((z + SIZE / 2) / STEP), 0, N - 1)), int(np.clip(round((x + SIZE / 2) / STEP), 0, N - 1))])


def foot(x, z, w=0.0, d=0.0, yaw=0.0):
    """The lowest ground under a turned rectangle."""
    a = math.radians(yaw); return min(G(x + u * math.cos(a) + v * math.sin(a), z - u * math.sin(a) + v * math.cos(a)) for u in (-w / 2, 0, w / 2) for v in (-d / 2, 0, d / 2))


def spin(m, x, y, z, yaw=0.0, pitch=0.0, roll=0.0):
    """Like m.push, but it can lean too: roll about the piece's own z, then pitch about its x, then yaw."""
    a, b, c = (math.radians(k) for k in (yaw, pitch, roll))
    ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]); rx = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]]); rz = np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    R, t = m.stack[-1]; m.stack.append((R @ ry @ rx @ rz, R @ np.array([x, y, z], float) + t))


# --- Sheets: thin curved things from a grid of points, with holes. Ships are made of them -----------------------------------
class Sheet:
    """P[i, j] are points in the piece's own frame, `on` says which of the quads between them are there. `uv` in metres."""
    def __init__(s, P, on, uv, mat="hull", back="steel", thick=.07, flip=False, solid=(2, 2), bare=None):
        s.bare = bare; s.P, s.on, s.uv, s.mat, s.back, s.thick, s.flip, s.solid = np.asarray(P, float), np.asarray(on, bool), np.asarray(uv, float), mat, back, thick, flip, solid

    def draw(s, m, blocks=6):
        P, on = s.P, s.on; ni, nj = on.shape
        du = np.gradient(P, axis=0); dv = np.gradient(P, axis=1); n = np.cross(du, dv) * (-1 if s.flip else 1); n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
        rep = np.array({"hull": (16, 8), "steel": (4, 4), "concrete": (8, 8), "cast": (8, 8)}[s.mat]); back = np.array({"hull": (16, 8), "steel": (4, 4), "cast": (8, 8)}[s.back]); Q = P - n * s.thick
        for i0 in range(0, ni, blocks):                              # pieces short enough to be culled
            fr = [], [], [], []; fs = [], [], [], []; bk = [], [], [], []; ed = [], [], [], []
            for i in range(i0, min(i0 + blocks, ni)):
                for j in range(nj):
                    if not on[i, j]: continue
                    c = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                    for (pp, nn, uu, ii), pts, sg, r in ((fs, P, 1, np.array((4, 4))) if s.bare is not None and s.bare[i, j] else (fr, P, 1, rep), (bk, Q, -1, back)):
                        o = len(pp); pp += [pts[a] for a in c]; nn += [n[a] * sg for a in c]; uu += [s.uv[a] / r for a in c]; ii += [o, o + 1, o + 2, o, o + 2, o + 3] if (sg > 0) != s.flip else [o, o + 2, o + 1, o, o + 3, o + 2]
                    for a, b, (x, y) in ((c[0], c[1], (i, j - 1)), (c[1], c[2], (i + 1, j)), (c[2], c[3], (i, j + 1)), (c[3], c[0], (i - 1, j))):
                        if 0 <= x < ni and 0 <= y < nj and on[x, y]: continue
                        p, q, r, t = P[a], P[b], Q[b], Q[a]; k = unit(np.cross(q - p, r - q)); out = (p + q) / 2 - P[c[0]] * .25 - P[c[1]] * .25 - P[c[2]] * .25 - P[c[3]] * .25; o = len(ed[0])
                        if k @ out < 0: k = -k; tri = [o, o + 2, o + 1, o, o + 3, o + 2]
                        else: tri = [o, o + 1, o + 2, o, o + 2, o + 3]
                        ed[0].extend([p, q, r, t]); ed[1].extend([k] * 4); ed[2].extend([(0, 0), (.3, 0), (.3, .03), (0, .03)]); ed[3].extend(tri)
            for (pp, nn, uu, ii), mat in ((fr, s.mat), (fs, "steel"), (bk, s.back), (ed, "steel")):
                if pp: m.raw(pp, nn, uu, ii, mat)

    def solids(s, site, x, y, z, yaw, floor):
        """Boxes along the sheet: one for every patch of `solid` quads that is at least half there and not all under the ground."""
        a, b = s.solid; ni, nj = s.on.shape; A = math.radians(yaw); ca, sa = math.cos(A), math.sin(A)
        for i in range(0, ni, a):
            for j in range(0, nj, b):
                on = s.on[i:i + a, j:j + b]
                if on.mean() < .5: continue
                p = s.P[i:i + a + 1, j:j + b + 1].reshape(-1, 3); w = np.c_[p[:, 0] * ca + p[:, 2] * sa + x, p[:, 1] + y, -p[:, 0] * sa + p[:, 2] * ca + z]
                if w[:, 1].max() < min(floor(q[0], q[2]) for q in w[::max(1, len(w) - 1)]) - .1: continue
                e = s.P[min(i + a, ni)][min(j + b, nj)] + s.P[min(i + a, ni)][j] - s.P[i][min(j + b, nj)] - s.P[i][j]; e = np.array([e[0] * ca + e[2] * sa, -e[0] * sa + e[2] * ca])
                if np.linalg.norm(e) < .1: e = np.array([sa, ca])
                e /= np.linalg.norm(e); t = np.array([e[1], -e[0]]); u, v = w[:, [0, 2]] @ t, w[:, [0, 2]] @ e       # across, along
                lo, hi = np.array([u.min(), w[:, 1].min(), v.min()]), np.array([u.max(), w[:, 1].max(), v.max()])
                for k, least in ((0, .24), (1, .16)):
                    if hi[k] - lo[k] < least: c = (hi[k] + lo[k]) / 2; lo[k], hi[k] = c - least / 2, c + least / 2
                c = (lo + hi) / 2; at = t * c[0] + e * c[2]
                site.turn("wreck", "hull", at[0], at[1], hi[0] - lo[0], hi[2] - lo[2], hi[1] - lo[1], math.degrees(math.atan2(e[0], e[1])), lo[1], draw=False)


# --- Ships ----------------------------------------------------------------------------------------------------------------
def tilt(P, roll, pitch, at=(0, 0, 0)):
    a, b = math.radians(roll), math.radians(pitch); P = np.asarray(P, float)
    rz = np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]]); rx = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]])
    return P @ (rx @ rz).T + np.asarray(at, float)


class Hull:
    """Lines of a ship: t runs 0..1 from stern to bow (+z), g -1..1 from one rail under the keel to the other. A flat floor and a tight
    bilge amidships, a flare under the bow, and a stern that hangs over the rudder."""
    def __init__(s, length, beam, depth, bow=.30, stern=.16, sheer=1.6, rake=4.0, box=.36, counter=.55, fore=.40, nose=0.0):
        s.fore, s.nose = fore, nose          # how far her forefoot is cut up; half the width of a rounded stem
        s.L, s.B, s.H, s.bow, s.stern, s.sheer, s.rake, s.box, s.counter = length, beam, depth, bow, stern, sheer, rake, box, counter
    def half(s, t): return max(s.nose * .8, s._half(t))
    def _half(s, t): return s.B / 2 * (1 - max(0, (t - 1 + s.bow) / s.bow) ** 2.1 * .985) * (1 - (1 - s.counter) * max(0, 1 - t / s.stern) ** 2.2)
    def top(s, t): return s.H + s.sheer * max(0, (t - .55) / .45) ** 2 + .55 * s.sheer * max(0, (.25 - t) / .25) ** 2
    def keel(s, t): return s.H * .62 * max(0, 1 - t / (s.stern * .62)) ** 1.5 + s.fore * s.H * max(0, (t - .87) / .13) ** 2.4
    def section(s, t, g):
        """Points of one frame for an array of g."""
        b, y0, y1 = s.half(t), s.keel(t), s.top(t); fore, aft = max(0, (t - 1 + s.bow) / s.bow), max(0, 1 - t / s.stern); p = s.box + (1.42 - s.box) * fore ** .9 + (1.0 - s.box) * min(1, 1.5 * aft) ** .9
        a = np.linspace(0, math.pi / 2, 80); x, y = b * np.sin(a) ** p, 1 - np.cos(a) ** min(p, 1.05); y = y0 + (y1 - y0) * y; d = np.r_[0, np.cumsum(np.hypot(np.diff(x), np.diff(y)))]; d /= d[-1]
        X, Y = np.sign(g) * np.interp(np.abs(g), d, x), np.interp(np.abs(g), d, y); f = max(0, (t - .8) / .2) ** 2
        return np.stack([X, Y, (t - .5) * s.L + s.rake * f * (Y - y0) / s.H], -1)


class Barge(Hull):
    """The lines of a ramp ferry: a box with a rounded bilge, its bottom cut up toward both ends."""
    def half(s, t): return s.B / 2 * (1 - .05 * max(0, (t - .92) / .08) ** 2 - .04 * max(0, (.05 - t) / .05) ** 2)
    def top(s, t): return s.H + s.sheer * max(0, (t - .80) / .20) ** 1.5
    def keel(s, t): return .42 * s.H * max(0, (t - .82) / .18) ** 1.4 + .5 * s.H * max(0, (.14 - t) / .14) ** 1.4
    def section(s, t, g):
        b, y0, y1 = s.half(t), s.keel(t), s.top(t); q = np.array([(0, y0), (b - .5, y0), (b - .14, y0 + .14), (b, y0 + .5), (b, y1)]); d = np.r_[0, np.cumsum(np.hypot(*np.diff(q, axis=0).T))]; d /= d[-1]; g = np.asarray(g, float); a = np.abs(g)
        return np.stack([np.sign(g) * np.interp(a, d, q[:, 0]), np.interp(a, d, q[:, 1]), np.full(g.shape, (t - .5) * s.L)], -1)


def frame(m, lie):
    """What follows is drawn in the ship's own frame. m.stack.pop() ends it."""
    o = lie([(0., 0, 0)])[0]; R, t = m.stack[-1]; m.stack.append((R @ np.stack([lie([e])[0] - o for e in np.eye(3)], 1), R @ o + t))


class Wreck:
    """What is left of a ship: sheets with holes, ribs, and how it lies. at: plan x, z; turn clockwise like the plan's."""
    def __init__(w, seed, at, turn, hull, roll=0, pitch=0, sink=1.6):
        w.seed = seed; w.rng = np.random.default_rng(seed); w.x, w.z = W(*at); w.yaw, w.hull, w.roll, w.pitch, w.sink = -turn, hull, roll, pitch, sink
        w.y = float(np.median([G(w.x + u * math.sin(math.radians(w.yaw)), w.z + u * math.cos(math.radians(w.yaw))) for u in np.linspace(-hull.L * .4, hull.L * .4, 9)])); w.sheets, w.bars, w.rails, w.extra = [], [], [], []; w.tide, w.weedy = 1.0, 1.9; w.dry, w.flat = max(0, sink - .5), False      # where the weed begins on the hull; flat: it lies on its side or back
    def lie(w, P, move=(0, 0, 0)): return tilt(np.asarray(P, float) - (0, w.sink, 0), w.roll, w.pitch, move)
    def world(w, p):
        a = math.radians(w.yaw); p = np.asarray(p, float); return np.stack([p[..., 0] * math.cos(a) + p[..., 2] * math.sin(a) + w.x, p[..., 1] + w.y, -p[..., 0] * math.sin(a) + p[..., 2] * math.cos(a) + w.z], -1)

    def skin(w, t0, t1, gone=(), torn=.0, girth=16, step=1.5, lie=None):
        """The plating from t0 to t1. gone: (t0, t1, g0, g1) open places; torn: the share of plates lost anywhere above the bilge."""
        h = w.hull; lie = lie or w.lie; n = max(4, 2 * round((t1 - t0) * h.L / step / 2)); T = np.linspace(t0, t1, n + 1); g = np.linspace(-1, 1, girth + 1); P = np.stack([h.section(t, g) for t in T]); on = np.ones((n, girth), bool)
        for i in range(0, n, 2):
            for j in range(0, girth, 2):
                tc, gc = (T[i] + T[min(i + 2, n)]) / 2, g[j + 1]
                if any(a <= tc <= b and c <= gc <= d for a, b, c, d in gone) or (abs(gc) > .5 and w.rng.uniform() < torn): on[i:i + 2, j:j + 2] = False
        ragged = on.copy()
        for i in range(n):                                           # single plates go missing along the edges
            for j in range(girth):
                e = [on[a, b] for a, b in ((i - 1, j), (i + 1, j), (i, j - 1), (i, j + 1)) if 0 <= a < n and 0 <= b < girth]
                if on[i, j] and not all(e) and w.rng.uniform() < .22: ragged[i, j] = False
        for i in range(1, n):                                        # and their corners are bent
            for j in range(1, girth):
                around = ragged[i - 1:i + 1, j - 1:j + 1]
                if around.any() and not around.all(): P[i, j] += (P[i + 1, j] - P[i - 1, j]) * w.rng.uniform(-.17, .17) + (P[i, j + 1] - P[i, j - 1]) * w.rng.uniform(-.17, .17)
        for t, end in ((0, t0 == 0), (1, t1 == 1)):                   # stem and sternpost close the ends
            if end and t: q = h.section(t, np.linspace(-1, 1, 21)); w.extra.append(("stem", lie(np.stack([q[10:, 0] * 0, q[10:, 1], q[10:, 2] + .06], -1)), h.half(t)))
            elif end: q = h.section(0, np.linspace(-1, 1, 17)); w.extra.append(("transom", lie(q), lie([(0, h.top(0), q[8, 2])])[0]))
        bare = np.repeat(np.repeat(w.rng.uniform(size=(n // 2 + 1, girth // 2)) < .07, 2, 0), 2, 1)[:n, :girth]
        uv = np.stack([P[..., 2] + 37 * w.rng.uniform(), (lambda d: np.clip(np.where(d > 0, .5 + d * 7.4 / max(h.H + h.sheer - w.dry, 8), .06 + .44 * np.exp(np.minimum(d, 0) / 1.1)), .05, 7.95))(P[..., 1] - w.dry)], -1)
        if w.flat:                                                   # seen from below: the picture follows the plates round the bilge
            mid = girth // 2; arc = np.concatenate([np.zeros((n + 1, 1)), np.cumsum(np.linalg.norm(np.diff(P[..., :2], axis=1), axis=2), 1)], 1); arc = np.abs(arc - arc[:, mid:mid + 1]); z_ = (arc / 1.05) % 2; uv[..., 1] = np.where(arc < 7.2, 1.35 + 1.05 * np.minimum(z_, 2 - z_), 1.6 + (arc - 6) * 1.5)
        w.sheets.append(Sheet(lie(P), ragged, uv, flip=True, bare=bare)); w.sheets[-1].t = T; w.sheets[-1].mid = lie(np.stack([(0, h.H * .55, (t - .5) * h.L) for t in T])); return T, ragged

    def ribs(w, t0, t1, every=1.5, share=(.55, 1.0), r=.13, solid=True, lie=None, inside=.16, lost=.0, both=False):
        """Frames: tubes along the sections, from the keel up to somewhere on each side. solid: they stop you."""
        h = w.hull; lie = lie or w.lie
        for t in np.arange(t0, t1, every / h.L):
            for sd in (-1, 1):
                if w.rng.uniform() < lost: continue
                g1 = w.rng.uniform(*share)
                for a, b, side, top in w.rails:
                    if side == sd and a - .01 <= t <= b + .01 and w.rng.uniform() < .6: g1 = max(g1, min(1, top + .012))
                g = np.linspace(0, g1, 7) * sd; p = h.section(t, g); c = np.array([0, h.H * .6, 0]); d = np.zeros_like(p); d[:, 0] = -np.sign(p[:, 0]) * inside * np.clip(np.abs(p[:, 0]) / (h.B * .3), 0, 1); d[:, 1] = inside * np.clip(1 - p[:, 1] / h.H, 0, 1); p = p + d
                if g1 < .93: p[-1] += (-sd * w.rng.uniform(0, .5), -.1, w.rng.uniform(-.4, .4))
                q = np.zeros_like(p); q[:, 0] = -np.sign(p[:, 0]) * np.clip(np.abs(p[:, 0]) / (h.B * .3), 0, 1); q[:, 1] = np.clip(1 - p[:, 1] / h.H, 0, 1) + .02; w.bars.append((lie(p), r, solid, lie(p + q) - lie(p)))
    def deck(w, t0, t1, drop=0.0, gone=(), step=1.5, across=6, lie=None, mat="steel", torn=0.0):
        h = w.hull; lie = lie or w.lie; n = max(2, 2 * round((t1 - t0) * h.L / step / 2)); T = np.linspace(t0, t1, n + 1); P = np.zeros((n + 1, across + 1, 3)); on = np.ones((n, across), bool)
        for i, t in enumerate(T):
            y = h.top(t) - drop; e = h.section(t, np.linspace(0, 1, 60)); b = np.interp(y, e[:, 1], e[:, 0]) - .05; z = np.interp(y, e[:, 1], e[:, 2]); u = np.linspace(-1, 1, across + 1); P[i] = np.stack([u * b, y + .12 * (1 - u * u), np.full(across + 1, z)], -1)
        for i in range(0, n, 2):
            for j in range(0, across, 2):
                tc, uc = (T[i] + T[min(i + 2, n)]) / 2, -1 + 2 * (j + 1) / across
                if any(a <= tc <= b and c <= uc <= d for a, b, c, d in gone) or w.rng.uniform() < torn: on[i:i + 2, j:j + 2] = False
        w.sheets.append(Sheet(lie(P), on, np.stack([P[..., 2], P[..., 0]], -1), mat, "steel", .10, flip=False)); return P
    def bulkhead(w, t, door=None, top=0.0, lie=None):
        """A wall across the ship. door: (from, to) in -1..1 across, open from below up to 2.6 m over the bilge."""
        h = w.hull; lie = lie or w.lie; e = h.section(t, np.linspace(0, 1, 60)); ys = np.linspace(e[0, 1] + .15, h.top(t) - top, 9); u = np.linspace(-1, 1, 9); P = np.stack([np.stack([u * (np.interp(y, e[:, 1], e[:, 0]) - .06), np.full(9, y), np.full(9, np.interp(y, e[:, 1], e[:, 2]))], -1) for y in ys]); on = np.ones((8, 8), bool)
        if door:
            for i in range(8):
                for j in range(8):
                    if door[0] <= (u[j] + u[j + 1]) / 2 <= door[1] and ys[i] < w.sink + 2.7: on[i, j] = False
        w.sheets.append(Sheet(lie(P), on, np.stack([P[..., 0], P[..., 1]], -1), "steel", "steel", .08, solid=(2, 1)))
    def rail(w, t0, t1, side, g, r=.12, lie=None):
        """A length of stringer that still holds the ribs together."""
        w.rails.append((t0, t1, side, g)); n = max(2, round((t1 - t0) * w.hull.L / 3)); w.bars.append(((lie or w.lie)([w.hull.section(t, np.array([g * side]))[0] - (side * .16, 0, 0) for t in np.linspace(t0, t1, n + 1)]), r, False, "rail"))
    def bar(w, pts, r=.1, solid=False, lie=None, shape=None): w.bars.append(((lie or w.lie)(pts), r, solid, shape))
    def line(w, t0, t1, g, out=0.0, lie=None, step=3.0):
        """Points along her side at g, `out` metres off it, and which way is out there."""
        h = w.hull; T = np.linspace(t0, t1, max(2, round((t1 - t0) * h.L / step)) + 1); P = np.array([h.section(t, np.array([g]))[0] for t in T]); e = .03; Q = np.array([(lambda a: (a[1] - a[0]))(h.section(t, np.array([g - e, g + e]))) for t in T]); n = np.stack([Q[:, 1], -Q[:, 0], np.zeros(len(T))], -1); n *= np.sign((n * (P - (0, h.H * .55, 0)))[:, :2].sum(1))[:, None]; n = K.norm(n); f = lie or w.lie; return f(P + n * out), f(P + n) - f(P)

    def peels(w, lie, items):
        """Plates bent out of the edge of a hole: (t, g, toward a(ft) f(ore) u(p) d(own), width, length, curl; less than 0 curls in)."""
        h = w.hull; e = .008
        def draw(m):
            for i, (t, g, way, wide, long, curl) in enumerate(items):
                S = lambda a, b: h.section(a, np.array([b]))[0]; p, fore, up = S(t, g), K.unit(S(t + e, g) - S(t - e, g)), K.unit(S(t, g + e * np.sign(g or 1)) - S(t, g - e * np.sign(g or 1))); n = np.cross(fore, up); n = K.unit(n if n @ (p - (0, h.H * .55, p[2])) > 0 else -n)
                d, r = dict(a=(-fore, up), f=(fore, up), u=(up, fore), d=(-up, fore))[way]; q = lie([p - r * wide / 2 + n * .05, p + r * wide / 2 + n * .05, p + d, p + n]); o = lie([p])[0]; K.peel(m, q[0], q[1], q[2] - o, (q[3] - o) * (1 if curl > 0 else -1), long, abs(curl), seed=w.seed * 50 + i, mat="hull" if i % 3 else "steel")
        w.extra.append(("call", draw))
    def solids(w, s):
        for f in getattr(w, "blocks", ()): f(s)
        for q in w.sheets: q.solids(s, w.x, w.y, w.z, w.yaw, G)
        for p, r, solid, _ in w.bars:
            if not solid: continue
            q = w.world(p)
            for a, b in zip(q, q[1:]):
                g = G(a[0], a[2])
                if max(a[1], b[1]) < g + .3 or min(a[1], b[1]) > g + 3: continue
                d = b - a; lean = math.hypot(d[0], d[2]); yaw = math.degrees(math.atan2(d[0], d[2])) if lean > .05 else 0; c = (a + b) / 2; s.turn("rib", "thin", c[0], c[2], 2 * r, lean + 2 * r, max(abs(d[1]), 2 * r), yaw, min(a[1], b[1]), draw=False)
    def draw(w, m):
        m.push(w.x, w.y, w.z, w.yaw); r = np.random.default_rng(w.seed + 70); over = lambda p: (lambda q: q[1] - G(q[0], q[2]))(w.world(p)); weed = []
        for q in w.sheets:
            if not hasattr(q, "mid"): q.draw(m); continue
            K.plating(m, q.P, q.on, q.uv, q.mid, q.bare, r, clear=over); ni, nj = q.on.shape
            for i in range(ni):                                      # the skirt: thick at the ground, thinning out to the line of the tides
                line_ = 1.5 + .55 * math.sin(i * .9 + w.seed) + .45 * math.sin(i * .37 + 2 * w.seed) + r.uniform(-.3, .3); line_ *= w.tide
                for j in range(nj):
                    if not q.on[i, j]: continue
                    a, b, c, d = q.P[i, j], q.P[i + 1, j], q.P[i + 1, j + 1], q.P[i, j + 1]; n = np.cross(b - a, d - a); size = np.linalg.norm(n); n = K.unit(n if n @ (a - q.mid[i]) > 0 else -n)
                    if n[1] > .45 or min(over(a), over(c)) > 3 * w.tide: continue
                    for _ in range(int(r.poisson(size * w.weedy))):
                        u, v = r.uniform(0, 1, 2); p = (a * (1 - u) + b * u) * (1 - v) + (d * (1 - u) + c * u) * v; h = over(p)
                        if .25 < h < line_ * 1.5 and r.uniform() < (1.0 if h < line_ * .75 else .28): weed.append((p, n, max(0, 1 - h / (line_ * 1.3))))
        K.skirt(m, weed)
        for p, r_, solid, how in w.bars:                             # frames behind whole plating are seen from near only
            if isinstance(how, np.ndarray): K.frame_bar(m, p, how, web=.18 + r_, t=.04, fl=.10 + r_ * .5, near=not solid)
            elif how == "rail": K.flat_bar(m, p, (0, 1, 0), .26, .07)
            elif how == "arch": K.frame_bar(m, p, np.stack([-np.gradient(p, axis=0)[:, 1] * 0, -np.ones(len(p)), np.zeros(len(p))], 1), web=.24 + r_ * .5, t=.07, fl=.16 + r_ * .5)
            elif how == "beam": K.frame_bar(m, p, np.repeat(np.array([[0, -1.0, 0]]), len(p), 0), web=.30, t=.05, fl=.18)
            else: m.tube(p, r_, 6, "frame")
        for kind, *a in w.extra:
            if kind == "stem" and w.hull.nose: h = w.hull; K.nose(m, a[0], h.nose, np.linspace(.6, 7.9, len(a[0])))
            elif kind == "stem": K.flat_bar(m, a[0], (1, 0, 0), .10 + 2 * a[1], .16, "frame")
            elif kind == "transom":
                q, c = a; out = K.Pile(); n = np.array(w.sheets[0].P[0, 8] - w.sheets[0].P[1, 8]); n = K.unit(n)
                for i in range(len(q) - 1): out.add([c, q[i], q[i + 1]], n, [((p[0]) / 16, (p[1]) / 8 + .5) for p in (c, q[i], q[i + 1])]); out.add([p - n * .04 for p in (c, q[i], q[i + 1])], -n, [(p[0] / 16, p[1] / 8 + .5) for p in (c, q[i], q[i + 1])])
                out.put(m, "wreck")
            else: a[0](m)
        m.pop(); w.sand(m)
    def sand(w, m):
        """The tides bank sand up against her lee side; on the other they dig."""
        a = math.radians(w.yaw); A = np.array([math.sin(a), math.cos(a)]); C = np.array([math.cos(a), -math.sin(a)])
        for q in w.sheets:
            if not hasattr(q, "mid"): continue
            Q = w.world(q.P); lee = 1
            for sg, k in ((lee, 1.0), (-lee, .4)):
                run, out = [], []
                for i in range(len(Q)):
                    e = (Q[i][:, [0, 2]] - (w.x, w.z)) @ C * sg; h = Q[i][:, 1] - np.array([G(x, z) for x, _, z in Q[i]]); ok = np.abs(h) < 1.6; ok[1:] &= True
                    if not ok.any(): run.append(None); continue
                    j = int(np.where(ok, e, -99).argmax()); on = q.on[min(i, q.on.shape[0] - 1), min(j, q.on.shape[1] - 1)]
                    run.append(Q[i][j][[0, 2]] - C * sg * .35 if on or q.on[max(i - 1, 0), min(j, q.on.shape[1] - 1)] else None)
                i = 0
                while i < len(run):
                    if run[i] is None: i += 1; continue
                    j = i
                    while j < len(run) and run[j] is not None: j += 1
                    n = j - i
                    if n > 3: f = np.arange(n); taper = np.clip(np.minimum(f, n - 1 - f) / 2.5, .1, 1); K.bank(m, run[i:j], [C * sg] * n, G, k * taper * (.36 + .05 * np.sin(f * .8)), taper * (1.7 + .5 * np.sin(f * .55 + 1)) * (.6 + .8 * k), "sand")
                    i = j


def guts(w, t0, t1, lie=None):
    """The inside of a ship that lies open: stringers, stubs of her lower deck, plates and pipes that came down, lines with weed on them."""
    h, L = w.hull, w.hull.L; lie = lie or w.lie; r = np.random.default_rng(w.seed + 31)
    def draw(m):
        low = lambda x, t: (lambda p: p[1] - (lambda q: q[1] - G(q[0], q[2]))(w.world(p)))(lie([(x, w.sink, (t - .5) * L)])[0])      # the ground there, in her own frame before she leans
        for sg in (-1, 1):
            a = t0
            while a < t1 - .03:                                       # her lower deck: a stringer along the frames, and what is left of its beams
                b = min(a + r.uniform(.05, .14), t1); P, n = w.line(a, b, sg * .70, -.36, lie, 1.5); K.flat_bar(m, P, n, .34, .05)
                for p, q in zip(P[::1], n[::1]):
                    if r.uniform() < .3: continue
                    d = -q * r.uniform(.5, 2.7) + np.array([0, r.uniform(-.35, .05), r.uniform(-.25, .25)]); K.flat_bar(m, [p, p + d * .6, p + d + (0, -.12 * np.linalg.norm(d), 0)], (0, 1, 0), .22, .05); S = K.Pile()
                    for k in (-1, 1): S.add([p, p - q * .55, p - (0, .6, 0)], (0, 0, k), [(0, 0), (.14, 0), (0, .14)])
                    S.put(m, "steel")
                b2 = b + r.uniform(.0, .05); a = b2
        W_ = lambda x, t, y: (lambda g: (g[0], g[1] - w.y + y, g[2]))((lambda q: (q[0], G(q[0], q[2]), q[2]))(w.world(np.array([x, 0, (t - .5) * L]))))
        a_ = math.radians(w.yaw); R = np.array([[math.cos(a_), 0, math.sin(a_)], [0, 1, 0], [-math.sin(a_), 0, math.cos(a_)]]); F = lambda x, t, y: np.array([x, G(*w.world(np.array([x, 0, (t - .5) * L]))[[0, 2]]) - w.y + y, (t - .5) * L])
        for t in np.arange(t0, t1, 4.5 / L):                          # her floors, standing out of the sand
            for sg in (-1, 1):
                if r.uniform() < .35: continue
                x0, x1 = sg * r.uniform(.2, 1.6), sg * h.B * r.uniform(.26, .40); K.flat_bar(m, [F(x0 + (x1 - x0) * f, t, .10 + .16 * f ** 2 + r.uniform(-.04, .04)) for f in (0, .35, .7, 1)], (0, 1, 0), .3, .05)
        for _ in range(int((t1 - t0) * L / 5)):                       # plates of her sides, flat in the sand
            t, x = r.uniform(t0, t1), r.uniform(-.38, .38) * h.B; p = F(x, t, .05); a, b = r.uniform(.6, 1.3), r.uniform(.5, .9); n = 7; m.push(*p, r.uniform(0, 180)); e = [(a * math.cos(k * math.tau / n) * r.uniform(.75, 1.1), b * math.sin(k * math.tau / n) * r.uniform(.75, 1.1)) for k in range(n)]; y = r.uniform(-.05, .16, n); m.face([(0, .08, 0), (e[0][0], y[0], e[0][1]), (e[1][0], y[1], e[1][1])], (0, 1, 0), "steel")
            for k in range(1, n): m.face([(0, .08, 0), (e[k][0], y[k], e[k][1]), (e[(k + 1) % n][0], y[(k + 1) % n], e[(k + 1) % n][1])], (0, 1, 0), "steel")
            m.pop()
        weed = []
        for _ in range(int((t1 - t0) * L / 4)):                       # pipes and lines along the sides, one end in the sand
            t, sg = r.uniform(t0, t1), r.choice((-1, 1)); x = sg * h.B * r.uniform(.30, .42); P, n = w.line(t, t + .01, sg * .80, -.3, lie); q = P[0]; e = F(x - sg * r.uniform(.4, 2.2), t + r.uniform(-.05, .05), .02); k = r.uniform()
            if k < .45: m.tube([q, (q + e) / 2 + (r.uniform(-.5, .5), r.uniform(-.2, .5), r.uniform(-.5, .5)), e], r.uniform(.04, .08), 6, "steel")
            else:
                c = [q + (e - q) * f - np.array([0, 4 * f * (1 - f) * .9, 0]) for f in np.linspace(0, 1, 9)]; m.tube(c, .03, 4, "cable"); weed += [(p - (0, .02, 0), (-sg, 0, r.uniform(-1, 1)), .5) for p in c[1:-1] for _ in range(2)]
        for _ in range(int((t1 - t0) * L * .7)):                      # weed over her stringers
            t, sg = r.uniform(t0, t1), r.choice((-1, 1)); P, n = w.line(t, t + .01, sg * .70, -.45, lie); weed.append((P[0] - (0, .1, 0), -n[0], .7))
        K.skirt(m, weed, (.35, 1.0))
    w.extra.append(("call", draw))


def fit(w, t0, t1, lie, hawse=0.0, screw=0.0, rudder=True, bilge=None):
    """What a hull carries outside: the bar of its keel, a rubbing strake, bilge keels, the pipes its chains come out of, rudder and screw."""
    h, L = w.hull, w.hull.L; r = np.random.default_rng(w.seed + 9)
    def keel(m): T = np.linspace(max(t0, .10), min(t1, .998), 24); K.flat_bar(m, lie([(0, h.keel(t) - .10, (t - .5) * L + (h.rake * 0)) for t in T]), (1, 0, 0), .5, .22, "hull")
    def strake(m):
        for sg in (-1, 1):
            for a, b in (lambda T: zip(T, T[1:]))(np.linspace(max(t0, .02), min(t1, .985), 7)):
                if whole(a, b, sg * .84): P, n = w.line(a, b, sg * .84, .07, lie); K.flat_bar(m, P, np.cross(K.norm(np.gradient(P, axis=0)), n), .24, .14)
            P, n = w.line(max(t0, .01), min(t1, .99), sg * .992, .02, lie); T = np.linspace(max(t0, .01), min(t1, .99), len(P)); run = []      # the cap of her bulwark, where there is one
            for i, t in enumerate([*T, 9]):
                if t < 2 and there(t, sg * .97): run.append(i)
                else:
                    if len(run) > 1: K.flat_bar(m, P[run], n[run], .30, .10)
                    run = []
        spots = []                                                   # rust that runs down from under both
        for q in w.sheets:
            if not hasattr(q, "mid"): continue
            ni, nj = q.on.shape
            for _ in range(int(ni * 1.1)):
                i, j = int(r.integers(ni)), int(r.integers(nj))
                if not q.on[i, j]: continue
                n = np.cross(q.P[i + 1, j] - q.P[i, j], q.P[i, j + 1] - q.P[i, j]); n = K.unit(n if n @ (q.P[i, j] - q.mid[i]) > 0 else -n)
                if abs(n[1]) < .55: spots.append((q.P[i, j] * .5 + q.P[i + 1, j] * .5 + n * .02, n, r.uniform(.7, 1.6), r.uniform(.07, .2)))
        K.runs(m, spots)
    def there(t, g):
        for q in w.sheets:
            if hasattr(q, "mid") and q.t[0] <= t <= q.t[-1]: ni, nj = q.on.shape; return bool(q.on[min(int((t - q.t[0]) / (q.t[-1] - q.t[0]) * ni), ni - 1), min(int((g + 1) / 2 * nj), nj - 1)])
        return False
    def whole(a, b, g): return all(there(t, g) for t in np.linspace(a, b, 9))
    w.extra += [("call", keel), ("call", strake)]
    if bilge:
        def keels(m):
            for sg in (-1, 1):
                if not whole(*bilge, sg * .5): continue
                P, n = w.line(*bilge, sg * .47, .0, lie); high = np.clip(np.minimum(np.arange(len(P)), np.arange(len(P))[::-1]) * .5, .06, 1) * .5; S = K.Pile()
                for i in range(len(P) - 1):
                    for d in (-1, 1): t = K.unit(np.cross(P[i + 1] - P[i], n[i])) * d; S.add([P[i] + t * .02, P[i + 1] + t * .02, P[i + 1] + n[i + 1] * high[i + 1] + t * .02, P[i] + n[i] * high[i] + t * .02], t, [(i, 0), (i + 1, 0), (i + 1, .1), (i, .1)])
                S.put(m, "steel"); K.flat_bar(m, P + n * high[:, None], n, .09, .09)
        w.extra.append(("call", keels))
    if hawse:
        def mouths(m):
            t = .955
            for sg in (-1, 1):
                if there(t, sg * .86): P, n = w.line(t - .004, t + .004, sg * .86, .03, lie); K.hawse(m, P[0], n[0], hawse); d = K.unit(np.cross(n[0], (0, 0, 1))); K.runs(m, [(P[0] + K.unit(np.cross(n[0], (0, 1, 0))) * o, n[0], q, .16) for o, q in ((-.3, 3.2), (.05, 4.2), (.34, 2.4))])
        w.hawse = w.world(w.line(.951, .959, .86 if there(.955, .86) else -.86, .25, lie)[0][0]); w.extra.append(("call", mouths))
    if t0 < .02:
        def stern(m):
            y0, y1 = .15, h.keel(0) + .5; z = lambda t: (t - .5) * L; q = lambda *p: lie([p])[0]
            K.flat_bar(m, lie([(0, y1, z(.0) + .8), (0, y0, z(.012) + .6), (0, y0 - .05, z(.09))]), (1, 0, 0), .34, .34)          # the frame that the screw turns in
            for sg in (-1, 1):
                if not screw: continue
                pass
            m.tube(lie([(0, h.H * .30, z(.10)), (0, h.H * .30, z(.045))]), .32, 10, "steel")
            if screw:
                o, a, b = q(0, h.H * .30, z(.045)), q(1, h.H * .30, z(.045)), q(0, h.H * .30, z(.045) + 1); X, Z = K.unit(a - o), K.unit(b - o); m.stack.append((m.stack[-1][0] @ np.stack([X, np.cross(Z, X), Z], 1), m.stack[-1][0] @ o + m.stack[-1][1])); K.screw(m, screw * 1.35); m.stack.pop()
            if rudder:                                               # a plate rudder with its arms, hard over
                R = [(0, y0 + .15, z(.004)), (0, y1 - .2, z(.004)), (0, y1 - .35, z(-.035)), (0, y0 + .5, z(-.040))]; sw = math.radians(24); c = R[0][2]; R = [(math.sin(sw) * (p[2] - c), p[1], c + math.cos(sw) * (p[2] - c)) for p in R]; R = lie(R); n = K.unit(np.cross(R[1] - R[0], R[2] - R[0])); S = K.Pile()
                for d in (-1, 1): S.add([p + n * .09 * d for p in R], n * d, [(0, .2), (0, .5), (.15, .5), (.15, .25)])
                S.put(m, "hull"); K.flat_bar(m, np.vstack([R, R[:1]]), n, .24, .10)
                for f in (.3, .62): K.flat_bar(m, [R[0] * (1 - f) + R[1] * f, R[3] * (1 - f) + R[2] * f], np.cross(R[1] - R[0], n), .16, .30)
        w.extra.append(("call", stern))


def forecastle(w, t0):
    """What makes a bow a ship's bow: an anchor home in its pipe, ports in the bulwark for the water to run off, bent rails, and the king
    posts of her first hatch with one derrick over the side."""
    h, L, lie = w.hull, w.hull.L, w.lie; r = np.random.default_rng(w.seed + 77)
    def draw(m):
        P, n = w.line(.951, .959, -.86, .08, lie); up = w.line(.955, .957, -.90, .08, lie)[0][0] - P[0]; K.anchor(m, P[0], n[0], up, 1.25)
        for sg in (-1, 1):
            for t in np.arange(t0 + .02, .95, .052):                  # the ports: a dark slot, a lip under it, what ran out of it
                q = [lie([h.section(a, np.array([g * sg]))[0]])[0] for a, g in ((t, .925), (t + .017, .925), (t + .017, .952), (t, .952))]; P, n = w.line(t, t + .017, sg * .94, 0, lie); m.face([p + n[0] * .10 for p in q], n[0], "seal"); K.flat_bar(m, [q[0] + n[0] * .10, q[1] + n[0] * .10], n[0], .22, .05); K.runs(m, [(q[0] * .6 + q[1] * .4 + n[0] * .09, n[0], r.uniform(1.5, 4), .22), (q[1] + n[0] * .09, n[0], r.uniform(.8, 2.5), .14)])
            P, n = w.line(t0 + .01, .985, sg * .995, .0, lie, 1.9); up = K.unit(lie([(0, 1, 0)])[0] - lie([(0., 0, 0)])[0]); tops = []
            for i, p in enumerate(P):                                 # rails: bent, a stretch of them gone
                if sg < 0 and 3 < i < 8 or sg > 0 and 9 < i < 12: tops.append(None); continue
                tops.append(p + up * 1.05 + n[i] * r.normal(.06, .16) + (0, 0, r.normal(0, .08))); m.tube([p, tops[-1]], .035, 4, "steel", True)
            for a, b in zip(tops, tops[1:]):
                if a is not None and b is not None: m.tube([a, b], .032, 4, "steel", True); m.tube([(a + up * -.5), (b + up * -.5)], .026, 4, "steel", True)
        frame(m, lie); z = (t0 + .03 - .5) * L; y = h.top(t0 + .03) - 1.3
        for sg in (-1, 1): m.lathe((sg * 3.6, y, z), "y", [(0, .44), (4.6, .40), (4.6, .47), (4.8, .47), (4.8, .36), (8.6, .30), (8.6, 0)], 10, "far_steel"); m.box((sg * 3.6 - .8, y - .1, z - .8), (sg * 3.6 + .8, y + .5, z + .8), .1, "far_steel")
        m.box((-4.3, y + 7.4, z - .35), (4.3, y + 8.1, z + .35), .08, "far_steel", skip=""); m.box((-.9, y + 8.1, z - .5), (.9, y + 8.3, z + .5), .02, "steel", skip="")
        a, b = np.array([3.6, y + .9, z - .6]), np.array([10.6, y - .5, z - 12.5]); m.tube([a, a * .5 + b * .5 + (0, .12, 0), b], .19, 7, "far_steel"); m.tube([b, b * .45 + np.array([3.6, y + 7.8, z]) * .55 - (0, .7, 0), (3.6, y + 7.8, z)], .05, 4, "cable"); e = b - (0, 4.2, 0); m.tube([b, e], .05, 4, "cable"); m.box(e - (.22, .7, .16), e + (.22, 0, .16), .06, "steel", skip="")
        a, b = np.array([-3.6, y + .9, z - .6]), np.array([-2.0, y + 8.2, z - 9.5]); m.tube([a, b], .19, 7, "far_steel"); m.tube([b, (-3.6, y + 7.8, z)], .05, 4, "cable")
        z = .455 * L; y = h.top(.955) - 1.1; m.box((-1.5, y, z - 1.0), (1.5, y + 1.0, z + .8), .1, "far_steel"); m.lathe((-1.9, y + 1.1, z), "x", [(0, 0), (0, .62), (3.8, .62), (3.8, 0)], 10, "far_steel"); m.tube([(0, y, z + 2.6), (.15, y + 4.4, z + 2.9)], .09, 5, "steel"); m.stack.pop()
    w.extra.append(("call", draw))


def decks(w, lie):
    """The deck of a ship that lies on her side is a wall: hatch coamings, a house, a winch, and the mast that points out over the sand."""
    h, L = w.hull, w.hull.L; Y = h.H - .25; r = np.random.default_rng(5)
    def draw(m):
        frame(m, lie)
        for t0, t1 in ((.30, .44), (.52, .66)):                        # the lower side of each coaming broke off when she fell
            z0, z1 = (t0 - .5) * L, (t1 - .5) * L; a, b = -.70 * w.hull.B / 2, .74 * w.hull.B / 2
            m.box((b - .06, Y, z0 - .1), (b + .10, Y + 1.0, z1 + .1), .02, "far_steel", skip="b"); m.box((b - .06, Y + .9, z0 - .1), (b + .34, Y + 1.0, z1 + .1), .02, "steel", skip="")
            for z in (z0, z1): m.prism([(b, Y), (b, Y + 1.0), (a + 4.4, Y + 1.0), (a + 3.2, Y + .12), (a, Y + .12), (a, Y)], "z", z - .06, z + .06, "far_steel")
            for k in range(3): z = z0 + (z1 - z0) * (k + .5) / 3; m.box((b - .55, Y + .4, z - .05), (b, Y + .5, z + .05), 0, "steel", skip="", near=True)
            for k in (1, 2): z = z0 + (z1 - z0) * k / 3; m.box((a + .2, Y + .1, z - .13), (b, Y + .42, z + .13), .02, "steel", skip="")      # the beams her covers lay on
        z = (.48 - .5) * L; m.lathe((.3, Y - .1, z), "y", [(0, .62), (.5, .62), (.5, .44), (6, .40), (6, .52), (6.3, .52), (6.3, .36), (13.5, .24), (13.5, 0)], 10, "far_steel"); m.box((-2.6, Y + 6.0, z - .22), (3.2, Y + 6.35, z + .22), .06, "far_steel", skip=""); m.box((-.5, Y + 11.0, z - .09), (1.1, Y + 11.16, z + .09), .02, "steel", skip="")
        for q, e in (((2.9, Y + .8, z + .6), (4.4, Y + 9.6, z + 7.8)), ((-2.2, Y + .8, z - .6), (-1.2, Y + 8.4, z - 9.0))): m.tube([q, e], .17, 7, "far_steel"); m.tube([e, (.3, Y + 12.8, z)], .04, 4, "cable")
        for q in ((5.6, 6.5), (5.6, -6.5), (-1.5, 9.5)): c = np.array([(q[0] - .3) / 2 + .3, Y + 5.6, z + q[1] / 2]); m.tube([(q[0], Y, z + q[1]), c, (.3, Y + 11.8, z)], .035, 4, "cable")
        for z_ in (z - 2.6, z + 2.4): m.box((-.4, Y, z_ - .5), (2.0, Y + .5, z_ + .5), .05, "far_steel"); m.lathe((-.3, Y + .85, z_), "x", [(0, 0), (0, .55), (.12, .55), (.12, .34), (2.0, .34), (2.0, .55), (2.12, .55), (2.12, 0)], 10, "steel")
        # the house, aft: two storeys, its windows in a row
        a, b, z0, z1 = -4.4, 4.6, (.055 - .5) * L, (.185 - .5) * L; m.box((a, Y, z0), (b, Y + 2.7, z1), .10, "cabin", base=Y, skip="b"); m.box((a - .25, Y + 2.7, z0 - .3), (b + .25, Y + 2.86, z1 + .9), .03, "far_steel", skip=""); m.box((a + 1.2, Y + 2.86, z0 + 1.2), (b - 1.0, Y + 5.3, z1 - .4), .10, "cabin", base=Y + 2.86, skip="b"); m.box((a + .8, Y + 5.3, z0 + .8), (b - .6, Y + 5.45, z1 + .1), .03, "far_steel", skip="")
        for k in range(5): x = a + 1.9 + k * 1.28; window(m, "z", (x, Y + 4.3, z1 - .4), 1, .95, .9)
        for k in range(4): window(m, "x", (b - 1.0, Y + 4.3, z0 + 2.0 + k * 1.35), 1, .8, .8); window(m, "x", (b, Y + 1.6, z0 + 1.2 + k * 1.7), 1, .5, .5)
        for x in (a + 1.6, a + 6.6): window(m, "z", (x, Y + 1.1, z1), 1, .8, 1.9)
        m.lathe((.2, Y + 2.8, z0 + .4), "y", [(0, 1.05), (4.6, 1.0), (4.6, 1.1), (4.9, 1.1), (4.9, .9), (4.4, .85), (4.4, 0)], 12, "far_steel"); m.stack.pop()
    w.extra.append(("call", draw))
    def solid(s):
        for lo, hi in (((-4.4, h.H - .5, (.055 - .5) * L), (4.6, h.H + 2.6, (.185 - .5) * L)), ((-3.2, h.H + 2.6, (.055 - .5) * L + 1.2), (3.6, h.H + 5.2, (.185 - .5) * L - .4))): hold(s, w, lie, lo, hi)
    w.blocks = [solid]


def hold(s, w, lie, lo, hi, name="wreck", kind="hull"):
    """A box in the ship's frame that stops people: its upright outline."""
    c = lie([(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]); a, b = c.min(0), c.max(0); m = w.world((a + b) / 2); s.turn(name, kind, m[0], m[2], b[0] - a[0], b[2] - a[2], b[1] - a[1], w.yaw, w.y + a[1], draw=False)


def window(m, axis, at, sign, wide, high):
    """A black pane in a frame that stands out: on a wall across `axis`, its middle at `at`."""
    x, y, z = at; e = .035 * sign; put = (lambda u, v, d: (x + d, v, u)) if axis == "x" else (lambda u, v, d: (u, v, z + d)); c = z if axis == "x" else x; n = (sign, 0, 0) if axis == "x" else (0, 0, sign)
    m.face([put(c - wide / 2, y - high / 2, e), put(c + wide / 2, y - high / 2, e), put(c + wide / 2, y + high / 2, e), put(c - wide / 2, y + high / 2, e)], n, "seal")
    for u0, u1, v0, v1 in ((-wide / 2 - .09, -wide / 2, -high / 2 - .09, high / 2 + .09), (wide / 2, wide / 2 + .09, -high / 2 - .09, high / 2 + .09), (-wide / 2, wide / 2, high / 2, high / 2 + .09), (-wide / 2, wide / 2, -high / 2 - .09, -high / 2)): m.box(put(c + u0, y + v0, 0), put(c + u1, y + v1, .09 * sign), 0, "steel", skip="")


def ferry(w, lie):
    """A dumb ferry with a ramp at her bow, that carried lorries between the works: high sides with walkways on them, a well between, a small
    bridge at the stern. The sea opened one side, and the well has filled with sand up to the ground outside."""
    h, L, B = w.hull, w.hull.L, w.hull.B; I = B / 2 - 1.15; back = .30; r = np.random.default_rng(12); gap = (.52, .63)
    w.skin(0, .97, [(0, 1, -.5, .5), (gap[0], gap[1], .5, 1)], 0, girth=14, lie=lie); w.ribs(gap[0] + .012, gap[1], 1.3, (.75, .97), .10, False, lie); w.deck(0, back, 0, lie=lie); w.bulkhead(back, (-.78, -.18), .0, lie)
    for sg in (-1, 1):
        for t0, t1 in (((back, .97),) if sg < 0 else ((back, gap[0] - .01), (gap[1] + .015, .97))):
            n = max(2, 2 * round((t1 - t0) * L / 4)); T = np.linspace(t0, t1, n + 1); P = np.array([[(sg * I, y if y < 4 else h.top(t), (t - .5) * L) for y in (.9, 3.0, 9)] for t in T]); D_ = np.array([[(sg * x, h.top(t) + .01, (t - .5) * L) for x in (I - .06, B / 2 + .04)] for t in T])
            w.sheets.append(Sheet(lie(P), np.ones((n, 2), bool), np.stack([P[..., 2], P[..., 1]], -1), "steel", "steel", .08, flip=sg > 0)); w.sheets.append(Sheet(lie(D_), np.ones((n, 1), bool), np.stack([D_[..., 2], D_[..., 0]], -1), "steel", "steel", .08, flip=sg < 0, solid=(4, 1)))
    w.peels(lie, [(gap[0], .74, "f", 2.0, 2.0, 1.6), (gap[0], .92, "f", 1.0, 1.5, 1.0), (gap[1], .70, "a", 1.6, 1.4, 1.2), (gap[1], .88, "a", 1.4, 2.0, 1.9)])
    def draw(m):
        frame(m, lie); H = h.H; z0 = -L / 2; bow = .97 * L - L / 2; D_ = lambda t: h.top(t)
        for sg in (-1, 1):
            for z in np.arange(z0 + back * L + 1.2, bow - 1, 2.6):   # stiffeners inside the well, bitts and fenders outside
                if sg > 0 and gap[0] - .02 < z / L + .5 < gap[1] + .02: continue
                m.box((sg * I - (.14 if sg > 0 else 0), 1.2, z - .06), (sg * I + (0 if sg > 0 else .14), H - .05, z + .06), 0, "steel", skip="b")
            for z0_, z1_ in (((-L / 2 + .4, bow),) if sg < 0 else ((-L / 2 + .4, gap[0] * L - L / 2 - .3), (gap[1] * L - L / 2 + .4, bow))):
                for y in (3.1, 4.1): m.box((sg * B / 2 - .02, y, z0_), (sg * B / 2 + sg * .16, y + .24, z1_), .05, "far_steel", skip="")
            for z in (-L * .10, L * .36): [m.lathe((sg * (B / 2 - .55), D_(z / L + .5), z + e), "y", [(0, .17), (.5, .17), (.5, .22), (.58, .22), (.58, 0)], 8, "steel", True) for e in (-.35, .35)]
            for z in np.arange(-L / 2 + .8, bow - 2, 1.9):           # her rails, on the outer side
                if sg > 0 and gap[0] - .03 < z / L + .5 < gap[1] + .02 or r.uniform() < .15: continue
                y = D_(z / L + .5); a = np.array([sg * (B / 2 - .12), y, z]); b = a + (sg * r.uniform(-.05, .15), 1.05, 0); m.tube([a, b], .03, 4, "steel", True); m.tube([b, b + (0, 0, 1.9)], .028, 4, "steel", True); m.tube([b - (0, .5, 0), b + (0, -.5, 1.9)], .024, 4, "steel", True)
            y = D_(.97); x0, x1 = sg * (I - .08), sg * (B / 2 + .05)   # the horns that the ramp hung on
            m.box((min(x0, x1), .6, bow - 1.3), (max(x0, x1), y + .1, bow + .08), .06, "far_steel", base=1.5, skip="b"); m.prism([(bow - 2.4, y), (bow + .1, y), (bow + .5, y + 2.5), (bow - .3, y + 2.5)], "x", x0 + sg * .28, x1 - sg * .28, "far_steel"); m.lathe(((x0 + x1) / 2 - .10, y + 2.35, bow + .25), "x", [(0, 0), (0, .42), (.06, .42), (.08, .33), (.12, .33), (.14, .42), (.20, .42), (.20, 0)], 12, "steel")
        m.box((-I - .3, 4.55, z0 + back * L - .15), (I + .3, 4.95, z0 + back * L + .12), .05, "far_steel", skip="")
        # the bridge: one pale box with black windows all round, over the deck
        a, b, c, d = -2.7, 2.7, z0 + 5.2, z0 + 11.2; y = H + .1; m.box((a, y, c), (b, y + 2.6, d), .10, "cabin", base=y - .4, skip="b"); m.box((a - .35, y + 2.6, c - .3), (b + .35, y + 2.78, d + .8), .04, "far_steel", skip="")
        for k in range(4): window(m, "z", (a + .95 + k * 1.17, y + 1.75, d), 1, .92, .95)
        for sg, x in ((-1, a), (1, b)): [window(m, "x", (x, y + 1.75, d - 1.0 - k * 1.25), sg, .92, .95) for k in range(3)]; window(m, "x", (x, y + 1.0, c + 1.0), sg, .75, 1.9)
        m.box((-1.5, y + 2.78, c + 1.2), (1.5, y + 3.3, c + 3.4), .08, "far_steel"); m.lathe((0, y + 3.3, c + 2.3), "y", [(0, .16), (4.6, .11), (4.6, 0)], 7, "far_steel"); m.box((-1.3, y + 6.2, c + 2.22), (1.3, y + 6.34, c + 2.38), .02, "steel", skip=""); m.box((-.75, y + 7.1, c + 2.2), (.75, y + 7.36, c + 2.4), .04, "steel", skip="")
        for sg in (-1, 1): m.lathe((sg * 2.9, H, z0 + 2.4), "y", [(0, .62), (2.9, .52), (2.9, .62), (3.15, .62), (3.15, .5), (2.8, .46), (2.8, 0)], 12, "far_steel"); m.box((sg * 3.6 - .5, H, z0 + 8), (sg * 3.6 + .5, H + .9, z0 + 9.6), .06, "far_steel")      # stacks, and the winches of the ramp
        m.stack.pop()
        # the ramp, as the sand has it: one long edge up, bars across for the wheels
        g = lambda x, z: (lambda p: G(p[0], p[2]) - w.y)(w.world((x, 0, z))); Z = np.linspace(bow - .5, bow + 7.2, 6); W2 = I - .25; X_, Z_ = np.meshgrid(np.linspace(-W2, W2, 7), np.linspace(Z[0], Z[-1], 9)); X_, Z_ = X_.ravel(), Z_.ravel(); g_ = np.array([g(a, b) for a, b in zip(X_, Z_)]); A = np.c_[np.ones(len(X_)), X_, Z_ - Z[0]]; fit_ = np.linalg.lstsq(A, g_, rcond=None)[0] + (0, .008, -.010); fit_[0] += max(0, (g_ - A @ fit_).max()) + .03      # a stiff plate: it lies on the highest places
        up = lambda x, z: float(fit_ @ (1, x, z - Z[0])); T = [[(x, up(x, z), z) for x in (-W2, W2)] for z in Z]
        for (a0, a1), (b0, b1) in zip(T, T[1:]): m.face([a0, a1, b1, b0], (0, 1, 0), "steel")
        for sg in (0, 1): [m.face([p[sg], q[sg], (q[sg][0], q[sg][1] - .4, q[sg][2]), (p[sg][0], p[sg][1] - .4, p[sg][2])], (2 * sg - 1, 0, 0), "steel") for p, q in zip(T, T[1:])]
        m.face([T[-1][0], T[-1][1], tuple(np.subtract(T[-1][1], (0, .4, 0))), tuple(np.subtract(T[-1][0], (0, .4, 0)))], (0, 0, 1), "steel")
        for z in np.arange(bow - .2, bow + 7, .62): K.flat_bar(m, [(x, up(x, z) + .02, z) for x in (-W2 + .2, 0, W2 - .2)], (0, 0, 1), .10, .05, near=True)
        for sg in (-1, 1): a = lie([(sg * (B / 2 - .55), h.top(.97) + 2.3, bow + .3)])[0]; b = np.array([sg * W2, g(sg * W2, bow + 6.2) + .1, bow + 6.2]); m.tube([a, a * .62 + b * .38 - (0, .55, 0), a * .3 + b * .7 - (0, .55, 0), b] if sg < 0 else [a, a - (0, 2.6, -.2), a - (0, 4.3, -.9), (a[0], g(a[0], a[2] + 2.2) + .04, a[2] + 2.2), (a[0] - 1, g(a[0] - 1, a[2] + 3) + .04, a[2] + 3)], .04, 5, "cable")
        for x, z, rx, rz, hh in ((-2.4, -6.6, 1.5, 2.4, .5), (2.2, 6, 1.6, 4.5, .45), (-2.6, 9, 1.2, 4, .35), (3.0, -4.5, 1.2, 2.6, .5)): drift_in(m, w, x, z, rx, rz, hh)
    w.extra.append(("call", draw))
    def solid(s):
        hold(s, w, lie, (-2.7, h.H, -L / 2 + 5.2), (2.7, h.H + 2.7, -L / 2 + 11.2))
        for sg in (-1, 1): hold(s, w, lie, (min(sg * I, sg * B / 2), .6, .94 * L - L / 2), (max(sg * I, sg * B / 2), h.top(.97), .972 * L - L / 2))
    w.blocks = [solid]


def drift_in(m, w, x, z, rx, rz, high, sides=10, rings=3):
    """Sand that lies against the inside of a hull, in her frame (she does not turn it with her lean)."""
    P, U, I = [], [], []
    for i in range(rings + 1):
        f = i / rings
        for j in range(sides): a = j * math.tau / sides; X, Z = x + rx * f * math.cos(a), z + rz * f * math.sin(a); p = w.world((X, 0, Z)); P.append((X, G(p[0], p[2]) - w.y + high * (1 - f * f) ** 1.2 - .04 * (i == rings), Z)); U.append((X / 8, -Z / 8))
    P = np.array(P); N = np.zeros_like(P)
    for i in range(rings):
        for j in range(sides):
            a, b = i * sides + j, i * sides + (j + 1) % sides
            for t in ((a, b, b + sides), (a, b + sides, a + sides)): k = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]]); t, k = (t, k) if k[1] > 0 else (t[::-1], -k); (I.extend(t), N.__setitem__(list(t), N[list(t)] + k)) if np.linalg.norm(k) > 1e-9 else None
    m.raw(P, K.norm(N + (0, 1e-6, 0)), U, I, "drift")


def collier_frames(w):
    """Her frames, each a hoop from the keel up both sides and over the hold. Under the bow they still stand; toward the stern each lies lower than
    the last, bent over and broken, until only their ends show. Stringers run from one to the next as far as they still hold."""
    h, L, r = w.hull, w.hull.L, w.rng; T = np.arange(.03, .735, 1.32 / L); hoops = []; lean = 0.0
    for k, t in enumerate(T):
        f = float(smooth((t - .02) / .60)); e, y1, y0 = h.half(t) - .16, h.top(t), h.keel(t); side = h.section(t, np.linspace(0, 1, 9)) * (1, 1, 1); side[:, 0] = np.maximum(side[:, 0] - .16, 0); u = np.linspace(math.pi / 2, 0, 7)[1:]
        half = np.concatenate([side, np.stack([side[-1, 0] * np.sin(u), y1 + 1.7 * np.cos(u) ** .85, np.full(6, side[-1, 2])], 1)]); p = np.concatenate([half[::-1] * (-1, 1, 1), half[1:]])      # from the ridge down to port, round and up again
        low = .30 + .70 * f + r.uniform(-.05, .05) * (1 - .5 * f); lean = .6 * lean + r.uniform(-.55, .4); y = p[:, 1] - y0; p[:, 1] = y0 + y * low; p[:, 2] += (lean * .35 - 2.6 * (1 - f)) * (y / h.H) ** 1.5; p[:, 0] += r.normal(0, .22) * (y / h.H) ** 2 + np.sign(p[:, 0]) * .55 * (1 - f) * np.sin(np.clip(y / h.H, 0, 1) * math.pi)
        hoops.append(p); n = len(p); a, b = 0, n
        if r.uniform() < .22 + .45 * (1 - f): a = int(r.integers(2, 9 - int(4 * f)))
        if r.uniform() < .22 + .45 * (1 - f): b = n - int(r.integers(2, 9 - int(4 * f)))
        if a == 0 and b == n and r.uniform() < .5: q = np.concatenate([p, p[1:3]]) if False else p
        In = -np.gradient(p, axis=0)[:, [1, 0, 2]] * (1, -1, 0); c = p[:, :2].mean(0); In *= np.sign(((c - p[:, :2]) * In[:, :2]).sum(1, keepdims=True) + 1e-9)
        size = float(r.uniform(.16, .30))
        for q in (slice(a, n // 2 + 1), slice(n // 2, b)):
            if q.stop - q.start > 2: w.bars.append((w.lie(p[q]), size, True, w.lie(p[q] + In[q]) - w.lie(p[q])))
    H = np.array(hoops); n = H.shape[1]
    for j, k0, k1 in ((5, 9, 99), (n - 6, 7, 99), (7, 2, 15), (n - 8, 0, 99), (2, 12, 99), (n - 3, 11, 17), (0, 13, 99), (10, 0, 11), (n - 11, 0, 13)):
        line_ = H[k0:k1, j].copy()
        if len(line_) > 2: line_[0] += (r.uniform(-.3, .3), -.35, -.5); w.bars.append((w.lie(line_), .12, False, "rail"))
    flat = lambda P: np.asarray(P, float)                            # what has come off her and lies in the sand beside her stern
    for x, z, yaw, l, up in ((7.4, -9.5, 24, 6.5, .9), (8.6, -13.0, -38, 4.2, .25), (6.2, -17.5, 62, 5.0, .5), (-7.5, -12, 15, 4.6, .4)):
        c, e = math.sin(math.radians(yaw)) * l / 2, math.cos(math.radians(yaw)) * l / 2; u = np.linspace(-1, 1, 6); q = w.world(np.stack([x + c * u, 0 * u, z + e * u], 1)); y = np.array([G(a, b) for a, _, b in q]) - w.y
        w.bars.append((np.stack([x + c * u, y + .02 + up * np.maximum(u, -.2) * .5 + .5 * (1 - u * u) * .4, z + e * u], 1), .2, False, "beam"))


@lru_cache(None)
def wrecks():
    """The five ships of the plan, no two alike. Names are only for the shots and the notes."""
    out = {}
    # the coaster, broken in two: you walk through the break, and into the fore hold
    x, z, a, L, b = SHIPS[0]; w = Wreck(1, (x, z), a, Hull(L, b, 7.2), 7, 0, 1.5)
    aft = lambda P: tilt(np.asarray(P, float) - (0, 2.6, 0), -11, 3, (-1.4, 0, -2.6)); fore = lambda P: tilt(np.asarray(P, float) - (0, 1.5, 0), 8, -2.5, (.6, .2, 1.6))
    w.skin(0, .44, [(.36, .44, .55, 1), (.40, .44, -1, -.5)], .02, lie=aft); w.skin(.52, 1, [(.52, .56, -1, -.55), (.64, .72, .42, .86), (.52, .60, .8, 1)], .03, lie=fore)
    w.ribs(.03, .44, 3.0, (.98, 1), .1, False, aft); w.ribs(.53, .93, 3.0, (.98, 1), .1, False, fore); w.ribs(.44, .47, 1.1, (.5, .8), .13, True, aft)
    w.deck(0, .26, .9, lie=aft); w.deck(.76, .97, .8, lie=fore); w.bulkhead(.26, (-.3, .3), .9, aft); w.bulkhead(.76, None, .8, fore)
    for t in (.29, .33, .37, .41): w.bar([(-b / 2 + .2, w.hull.top(t) - .4, (t - .5) * L), (b / 2 - .2, w.hull.top(t) - .4, (t - .5) * L)], .13, lie=aft, shape="beam")
    for t in (.56, .60, .64, .68, .72): w.bar([(-b / 2 + .2, w.hull.top(t) - .4, (t - .5) * L), (b / 2 - .2, w.hull.top(t) - .4, (t - .5) * L)], .13, lie=fore, shape="beam")
    fit(w, 0, .43, aft, screw=1.1); fit(w, .54, .97, fore, hawse=.4)
    out["coaster"] = w
    # the big one: a bow like a house, sixteen metres over the sand, and behind it nothing but frames
    x, z, a, L, b = SHIPS[1]; w = Wreck(2, (x, z), a, Hull(L, b, 13.4, sheer=4.4, rake=9.5, bow=.36, box=.30, fore=.13, nose=.42), -9, -1.6, 3.3)
    w.skin(.0, 1, [(.13, .29, -1, -.40), (.29, .40, -1, -.60), (.40, .60, -1, -.40), (.20, .57, .50, 1), (.0, .14, .72, 1), (.05, .10, .2, .5), (.17, .20, .62, 1), (.60, .66, -1, -.60), (.57, .61, .72, 1), (.30, .36, .36, 1), (.64, .69, .50, .66), (.925, .960, .50, .64)], .012, girth=24)
    w.tide, w.weedy = 1.9, 1.5; w.rail(.12, .36, -1, .985); w.rail(.48, .60, -1, .985); w.rail(.30, .60, 1, .985); w.rail(.12, .5, -1, .74); w.rail(.34, .60, 1, .74); w.ribs(.05, .62, 1.5, (.60, 1.0), .19, True, lost=.10); w.ribs(.62, .93, 4.4, (.98, 1), .12, False)
    w.deck(.68, .985, 1.2); w.bulkhead(.68, (-.45, -.05), 1.2); w.bulkhead(.14, None, 5.2)
    for t in (.16, .245, .33, .44, .52, .56, .6, .64): w.bar([(-b / 2 + .3, w.hull.H - 1.2, (t - .5) * L), (0, w.hull.H - .9, (t - .5) * L), (b / 2 - .3, w.hull.H - 1.3, (t - .5) * L)], .18, shape="beam")
    fit(w, .66, .985, w.lie, hawse=.72); fit(w, 0, .12, w.lie, rudder=False); guts(w, .15, .66); forecastle(w, .69)
    w.peels(w.lie, [(.604, .62, "a", 2.6, 3.4, 1.5), (.60, .84, "a", 2.0, 2.2, 1.1), (.598, .40, "a", 2.0, 2.4, -.9), (.664, -.70, "a", 2.4, 3.2, 1.3), (.665, -.88, "a", 1.8, 2.6, 1.9), (.602, -.36, "a", 1.8, 2.0, .7), (.668, .57, "u", 2.2, 1.7, 1.3), (.66, .52, "a", 1.4, 1.5, 1.0)])
    w.bar([(0, .3 + w.hull.keel(t), (t - .5) * L) for t in np.linspace(.12, .66, 8)], .3)
    out["giant"] = w
    # on its side: the deck stands like a wall and the bilge makes a roof
    x, z, a, L, b = SHIPS[2]; w = Wreck(3, (x, z), a, Hull(L, b, 7.6, rake=3, box=.27), 0, 0, 0); w.flat = True
    side = lambda P: tilt(np.asarray(P, float) - (0, 3.8, 0), 66, 1.5, (0, 3.6, 0)); w.skin(0, 1, [(.34, .47, -.12, .37), (.62, .74, -1, -.60), (.70, .80, .0, .25), (.13, .20, -.62, -.3), (.93, 1, .2, .7)], .05, lie=side)
    w.deck(.03, .24, .3, lie=side); w.deck(.24, .72, .3, [(.30, .44, -.7, .75), (.52, .66, -.7, .75)], lie=side); w.deck(.72, .97, .3, lie=side); w.ribs(.05, .95, 2.2, (.98, 1), .12, False, side); fit(w, 0, .985, side, screw=1.35, hawse=.4, bilge=(.26, .70)); decks(w, side)
    w.peels(side, [(.345, .10, "f", 2.0, 1.9, 1.4), (.342, .27, "f", 1.6, 1.3, .8), (.468, .02, "a", 1.8, 2.2, 1.2), (.466, .24, "a", 2.0, 1.2, 1.7), (.40, -.10, "u", 2.2, 1.2, 1.1), (.42, .36, "d", 2.4, 1.5, .9), (.705, .10, "f", 1.8, 1.4, 1.2), (.795, .16, "a", 1.8, 1.7, 1.4), (.75, .24, "d", 1.8, 1.0, 1.0), (.935, .40, "f", 1.8, 1.6, 1.2)])
    out["sleeper"] = w
    # the ramp ferry of the works: open from her bow to the bridge, the ramp down in the sand as on her last run
    x, z, a, L, b = SHIPS[3]; w = Wreck(4, (x, z), a, Barge(L, b, 4.7, sheer=.7), 0, 0, 0)
    ferry(w, lambda P: tilt(np.asarray(P, float) - (0, 1.55, 0), 4.0, .9)); out["ferry"] = w
    # hardly more than a skeleton, sunk by the stern
    x, z, a, L, b = SHIPS[4]; w = Wreck(5, (x, z), a, Hull(L, b, 8.2, sheer=2.0, bow=.36), 13, -3.2, 2.7)
    w.skin(0, 1, [(.14, .70, .40, 1), (.16, .60, -1, -.70), (.42, .52, -1, -.3), (.66, .74, -1, -.8), (.88, .94, .8, 1), (.0, .06, -1, -.8)], .07); w.rail(.14, .46, 1, .985); w.rail(.52, .70, 1, .985); w.rail(.2, .58, -1, .985); w.rail(.14, .40, 1, .8); w.ribs(.05, .90, 1.5, (.66, 1.0), .17, True, lost=.10)
    w.bar([(0, .3 + w.hull.keel(t), (t - .5) * L) for t in np.linspace(.06, .9, 10)], .32); w.deck(.86, .98, .7)
    fit(w, 0, .9, w.lie, rudder=True); guts(w, .14, .72)
    for t in (.12, .22, .34, .48, .60, .72): w.bar([(-b / 2 + .4, 7.4, (t - .5) * L), (0, 7.7, (t - .5) * L), (b / 2 - .4, 7.3, (t - .5) * L)], .14, shape="beam")
    out["bones"] = w
    # a small collier on the creek's bank, thirty paces from the works' road: her bow still stands, the rest is frames that sink into the sand
    x, z, a, L, b = HULK; w = Wreck(6, (x, z), a, Hull(L, b, 7.8, sheer=2.0, rake=1.7, bow=.36, nose=.55), -10, -5.2, 1.7); w.tide, w.weedy = 1.7, 2.6
    w.skin(0, 1, [(0, .30, -1, -.30), (0, .22, .58, 1), (0, .07, -1, 1), (.22, .46, .64, 1), (.46, .60, .74, 1), (.60, .67, .80, 1), (.67, .74, .90, 1), (.80, .85, .90, 1), (.30, .50, -1, -.42), (.50, .66, -1, -.60), (.62, .68, .86, 1), (.66, .70, -1, -.82)], .06, girth=18)
    w.extra = [e for e in w.extra if e[0] != "transom"]; collier_frames(w)
    w.bar([(0, .25 + w.hull.keel(t), (t - .5) * L) for t in np.linspace(.04, .72, 8)], .26); w.deck(.74, .97, .8)
    for t in (.68,): w.bar([(-b / 2 + .3, w.hull.top(t) - .5, (t - .5) * L), (0, w.hull.top(t) - .3, (t - .5) * L), (b / 2 - .3, w.hull.top(t) - .5, (t - .5) * L)], .12, shape="beam")
    fit(w, .72, .985, w.lie, hawse=.45); w.peels(w.lie, [(.465, .56, "f", 1.6, 1.6, 1.2), (.625, .74, "f", 1.4, 1.6, 1.0), (.505, -.52, "f", 1.6, 1.8, 1.4), (.665, -.70, "f", 1.4, 1.5, .8)])
    out["hulk"] = w
    return out


# --- The rest: walls at the edges, the Barrage, pylons, cover -------------------------------------------------------------------
DAM = dict(face=884 - 450, low=-9.2, sill=-8.25, top=14.5, pitch=36.0, first=322 - 450, mouths=(340, 376, 412, 448, 484, 520))    # local z of its foot, heights
def dam_solids(s):
    f, mouth = DAM["face"], [x - 450 for x in DAM["mouths"]]; at = -450
    for x in mouth + [450.0 + 8.5]:
        s.box("dam", "concrete", at, x - 8.5, f, f + 17, -10, DAM["top"], draw=False); at = x + 8.5
    for x in mouth:
        s.box("dam", "concrete", x - 8.5, x + 8.5, f, f + 17, DAM["sill"] + 9.4, DAM["top"], draw=False); s.box("dam", "concrete", x - 8.5, x + 8.5, f + 15, f + 17, -10, DAM["sill"] + 9.4, draw=False); s.box("dam_sill", "concrete", x - 8.5, x + 8.5, f - 1.2, f + 15, -10, DAM["sill"], draw=False)
    k = -9
    for x in piers():
        s.box("dam_pier", "concrete", x - 4.5, x + 4.5, f - 10, f + 2, -10, 18.6, draw=False)
def piers(): return [x for x in DAM["first"] + DAM["pitch"] * np.arange(-9, 17) if -450 < x < 450]


def edges():
    """The training walls along the sides, for each side its sections as (z0, z1, foot, top, broken). far.py says what they are and draws them."""
    return {q: [x[:5] for x in FAR.sections(q)] for q in (-1, 1)}


BANK = 17.5


# --- Skips ----------------------------------------------------------------------------------------------------------------------
def lines():
    """For each skip: its stop, the masts its cable hangs from (local x, z, height of the cable) and the anchors at both ends."""
    out = []
    for i, (px, pz) in enumerate(SKIPS):
        x, z = W(px, pz); y = G(x, z) + 15; masts = [(x, z, y)]; end = (-441.0 if i < 2 else -276.0); n = max(1, round((z - end - 12) / 78)); far = np.linspace(z, end + 14, n + 1)[1:]
        for q in far:
            for dq in (0, 6, -6, 12, -12):                            # not in a creek or on a road
                if field("creek", x, q + dq) > 13 and field("road", x + 3.4, q + dq) > 6: q = q + dq; break
            masts.append((x, float(q), G(x, q) + 15.5))
        out.append(dict(name=f"Skip {'ABC'[i]}", x=x, z=z, y=y, masts=masts, anchor=(z + 24.0, end)))
    return out


def mast(m, x, z, stop):
    """An 18 m mast at x + 3.4 with an arm over the cable at x. The one you board at has the blue band."""
    X = x + 3.4; g = foot(X, z, 2.4, 2.4); H = 18.0
    m.box((X - 1.2, g - .4, z - 1.2), (X + 1.2, g + 1.0, z + 1.2), .18, base=g)
    for sx in (-.85, .85):
        for sz in (-.85, .85): m.tube([(X + sx, g + .95, z + sz), (X + sx, g + 1.12, z + sz)], .07, 6, "steel", True)
    a, b = .78, .40; ks = [1.0, 5.2, 8.6, 9.8, 14.0, H - .8]; r = lambda y: a + (b - a) * (y - 1) / (H - 1.8)
    ring = lambda y, k=0: [(X + (r(y) - k) * p, g + y, z + (r(y) - k) * q) for p, q in ((-1, -.45), (-.45, -1), (.45, -1), (1, -.45), (1, .45), (.45, 1), (-.45, 1), (-1, .45))]
    for y0, y1 in zip(ks, ks[1:]):
        blue = stop and y0 == 8.6; A, B = ring(y0 + .02), ring(y1 - .02)
        for i in range(8):
            j = (i + 1) % 8; mid = (np.array(A[i]) + A[j]) / 2 - (X, g + y0, z); m.face([A[i], A[j], B[j], B[i]], (mid[0], 0, mid[2]), "blue" if blue else "concrete", base=g)
        J = ring(y1, .05)
        for i in range(8): j = (i + 1) % 8; mid = (np.array(A[i]) + A[j]) / 2 - (X, g + y0, z); C = ring(min(y1 + .02, H)); m.face([B[i], B[j], C[j], C[i]], (mid[0], 0, mid[2]), "seal")      # an open joint
    y = g + H - .8; top = (G(x, z) + 15.0) if stop else (G(x, z) + 15.5)
    m.box((X - .62, y - .5, z - .5), (X + .62, g + H, z + .5), .12, "steel", skip="")
    for dz in (-.26, .26):                                            # the arm, two plates and a brace below
        m.prism([(X + .4, y - .1), (X + .4, y + .5), (x - .55, y + .32), (x - .55, y + .05)], "z", z + dz - .06, z + dz + .06, "steel")
        m.tube([(X - .3, y - 2.6, z + dz * .6), (x + 1.3, y + .06, z + dz)], .06, 6, "steel")
    m.tube([(X + .1, y - 3.0, z), (X + .1, g + 1.4, z)], .04, 6, "steel")
    if stop:                                                         # known from far off: a rigger's platform round it and a black ball on its head
        r_ = 1.45; e = g + 14.0; P = [(X + r_ * p, z + r_ * q) for p, q in ((-1, -.45), (-.45, -1), (.45, -1), (1, -.45), (1, .45), (.45, 1), (-.45, 1), (-1, .45))]
        m.face([(a_, e, b_) for a_, b_ in P], (0, 1, 0), "steel"); m.face([(a_, e - .16, b_) for a_, b_ in P], (0, -1, 0), "steel")
        for (a0, b0), (a1, b1) in zip(P, P[1:] + P[:1]): m.face([(a0, e - .16, b0), (a1, e - .16, b1), (a1, e, b1), (a0, e, b0)], (a0 + a1 - 2 * X, 0, b0 + b1 - 2 * z), "steel"); m.tube([(a0, e + 1.05, b0), (a1, e + 1.05, b1)], .05, 4, "steel"); m.tube([(a0, e, b0), (a0, e + 1.05, b0)], .05, 4, "steel")
        for a0, b0 in P[::2]: m.tube([(X + (a0 - X) * .92, e - .1, z + (b0 - z) * .92), (X + (a0 - X) * .36, e - 1.5, z + (b0 - z) * .36)], .06, 4, "steel")
        m.lathe((X, g + H - .02, z), "y", [(0, .11), (1.0, .11), (1.02, .30), (1.3, .62), (1.75, .80), (2.2, .62), (2.48, .30), (2.55, 0)], 10, "steel")
    # hanger and clip: the clip holds the cable, .4 a side
    m.box((x - .07, top + .1, z - .16), (x + .07, y + .25, z + .16), .02, "steel", skip=""); m.box((x - .2, top - .16, z - .2), (x + .2, top + .2, z + .2), .05, "steel", skip="")
    for dz in (-.34, .34): m.lathe((x - .04, top + .16, z + dz), "x", [(0, 0), (0, .15), (.08, .15), (.08, 0)], 8, "steel")
    for dz in (-.13, .13): m.tube([(x - .24, top - .08, z + dz), (x + .24, top - .08, z + dz)], .025, 6, "steel", True)


def draw_lines(m):
    for q in lines():
        x = q["x"]
        for i, (_, z, y) in enumerate(q["masts"]): mast(m, x, z, i == 0)
        pts = [(q["anchor"][0], G(x, q["anchor"][0]) + 1.1)] + [(z, (G(x, z) + (15.0 if i == 0 else 15.5))) for i, (_, z, _y) in enumerate(q["masts"])] + [(q["anchor"][1], (G(x, -441) + 5.6) if q["anchor"][1] < -440 else G(x, q["anchor"][1]) + 1.1)]
        for (z0, y0), (z1, y1) in zip(pts, pts[1:]):
            L = abs(z1 - z0); n = max(3, round(L / 5)); sag = L * .022
            m_path = [(x, y0 + (y1 - y0) * f - 4 * sag * f * (1 - f), z0 + (z1 - z0) * f) for f in np.linspace(0, 1, n + 1)]
            for i in range(0, n, 5): m.tube(m_path[i:i + 6], .06, 5, "cable")
        for z in q["anchor"]:
            if z < -440: m.box((x - .7, G(x, z) + 4.9, z - 6), (x + .7, G(x, z) + 6.3, z - .1), .2, "steel", skip=""); continue
            g = foot(x, z, 3, 3); m.box((x - 1.5, g - .3, z - 1.5), (x + 1.5, g + 1.2, z + 1.5), .2, base=g); m.box((x - .22, g + 1.15, z - .5), (x + .22, g + 1.75, z + .5), .1, "steel"); D.fringe(m, (x - 1.5, g, z - 1.5), (x + 1.5, g + 1.2, z + 1.5))


# --- Cover -----------------------------------------------------------------------------------------------------------------------
def bars(m, x, y, z, n, along, out, length=.6, r=.014):
    """Like m.rebar with fewer faces: there are thousands of them out here."""
    o = np.asarray(out, float); ax = np.array([1, 0, 0]) if along[0] == "x" else np.array([0, 0, 1])
    for i in range(n): p = np.array([x, y, z]) + ax * along[1] * (i + m.rng.uniform(.2, .8)) / n; l = length * m.rng.uniform(.5, 1.2); d = unit(o + m.rng.uniform(-.25, .25, 3)); m.tube([p - d * .05, p + d * l * .55, p + d * l * .9 - (0, l * m.rng.uniform(.05, .4), 0)], r, 3, "steel", True)


def cut(faces, n, c):
    """A convex solid, a list of (points, broken), without what lies beyond the plane n.p = c. The new face counts as broken."""
    out, rim = [], []
    for P, b in faces:
        d = [p @ n - c for p in P]; Q = []
        for k in range(len(P)):
            p, q, a, e = P[k], P[(k + 1) % len(P)], d[k], d[(k + 1) % len(P)]
            if a <= 0: Q.append(p)
            if (a < 0 < e) or (e < 0 < a): x = p + (q - p) * a / (a - e); Q.append(x); rim.append(x)
        if len(Q) > 2: out.append((Q, b))
    if len(rim) > 2:
        mid = sum(rim) / len(rim); u = unit(np.cross(n, (.31, .9, .2))); v = np.cross(n, u); rim.sort(key=lambda p: math.atan2((p - mid) @ v, (p - mid) @ u)); out.append(([p for k, p in enumerate(rim) if np.linalg.norm(p - rim[k - 1]) > 1e-4], True))
    return out


def lump(m, r, h, seed, flat=.55, sides=8, stretch=1.0, near=False):
    """A piece of a cast wall or block: two or three level faces it was made with, and where it broke, rough planes with bars."""
    g = np.random.default_rng(seed); a, b = r * stretch * .97, r * .97; small = r < .95; low = -.4
    C = [np.array(p, float) for p in ((-a, low, -b), (a, low, -b), (a, h, -b), (-a, h, -b), (-a, low, b), (a, low, b), (a, h, b), (-a, h, b))]; F = [([C[k] for k in f], False) for f in ((0, 1, 2, 3), (4, 5, 6, 7), (0, 3, 7, 4), (1, 2, 6, 5), (3, 2, 6, 7))]
    t = g.uniform(0, 6.28); corners = g.permutation(4)
    for k in range(4):                                               # every corner is gone more or less; one of them far in
        s = math.pi / 4 + corners[k] * math.pi / 2 + g.uniform(-.35, .35); n = unit((math.cos(s) * b, g.uniform(.25, .7) if k < 2 else g.uniform(-.25, .5), math.sin(s) * a)); far = max(p @ n for p in C); F = cut(F, n, far - (abs(a * n[0]) + abs(b * n[2])) * (g.uniform(.34, .48) if k == 0 else g.uniform(.10, .30)))
    for _ in range(1 if small else 3):                               # and the edge of the top is chipped
        s = g.uniform(0, 6.28); n = unit((math.cos(s), g.uniform(.9, 1.8), math.sin(s))); far = max(p @ n for P, _ in F for p in P); F = cut(F, n, far - g.uniform(.06, .16) * r)
    area = lambda P: sum(np.linalg.norm(np.cross(P[k] - P[0], P[k + 1] - P[0])) for k in range(1, len(P) - 1)); biggest = max([area(P) for P, b_ in F if b_ and abs(np.cross(P[1] - P[0], P[2] - P[0])[1]) < .75 * np.linalg.norm(np.cross(P[1] - P[0], P[2] - P[0]))], default=0)
    for P, broken in F:
        size = area(P); n = np.cross(P[1] - P[0], P[2] - P[0]); mid = sum(P) / len(P); n = unit(n if n @ (mid - (0, h * .4, 0)) > 0 else -n)
        if len(P) > 3 and broken and not small:                      # a break is not flat
            c = mid + n * g.uniform(-.14, .05) * r
            for k in range(len(P)): p, q = P[k], P[(k + 1) % len(P)]; e = np.cross(p - c, q - c); m.face([c, p, q], e if e @ n > 0 else -e, base=0, style="wall", near=near)
        else: m.face(P, n, base=0, style="block", near=near)
        if broken and size == biggest and not small and h > 1.6: bars(m, mid[0], mid[1], mid[2], int(g.integers(2, 4)), (0, r * .7), n + (0, .2, 0), .45, .016)


@D.look("lump")
def lump_look(m, lo, hi, q): lump(m, (hi[2] - lo[2]) / 2 / .93, hi[1], q["seed"], stretch=(hi[0] - lo[0]) / (hi[2] - lo[2]), near=hi[1] < .5)


@D.look("cube")
def cube(m, lo, hi, q):
    """An armour block that the sea has thrown about: cut corners, a lifting eye."""
    h = hi[1]; g = np.random.default_rng(q["seed"]); spin(m, 0, 0, 0, 0, g.uniform(-3, 3), g.uniform(-3, 3)); m.box((lo[0], -.4, lo[2]), (hi[0], h, hi[2]), .22, base=0)
    if h > 1: m.tube([(-.2, h - .03, 0), (-.1, h + .14, 0), (.1, h + .14, 0), (.2, h - .03, 0)], .035, 4, "steel", True)
    m.pop()


@D.look("stump")
def stump(m, lo, hi, q):
    """What is left of a wall: a broken top with bars."""
    g = np.random.default_rng(q["seed"]); n = 5; xs = np.linspace(lo[0], hi[0], n + 1); t = hi[1] - np.r_[0, g.uniform(0, .5, n - 1), .1]; t[int(g.integers(1, n))] = hi[1]
    if g.uniform() < .5: t = t[::-1]
    for z, d in ((lo[2], -1), (hi[2], 1)):
        for i in range(n): m.face([(xs[i], -.4, z), (xs[i + 1], -.4, z), (xs[i + 1], t[i + 1], z), (xs[i], t[i], z)], (0, 0, d), style="block")
    for i in range(n): m.face([(xs[i], t[i], lo[2]), (xs[i + 1], t[i + 1], lo[2]), (xs[i + 1], t[i + 1], hi[2]), (xs[i], t[i], hi[2])], (0, 1, 0), style="clean")
    for x, y, d in ((lo[0], t[0], -1), (hi[0], t[-1], 1)): m.face([(x, -.4, lo[2]), (x, -.4, hi[2]), (x, y, hi[2]), (x, y, lo[2])], (d, 0, 0), style="block")
    if hi[1] > 1: bars(m, lo[0] + .3, hi[1] - .5, 0, 2, ("x", hi[0] - lo[0] - .6), (0, 1, 0), .9, .014)


@D.look("dolphin")
def dolphin(m, lo, hi, q):
    """A mooring post for ships: a fat eight sided pile with a steel collar and a bollard."""
    r, h = (hi[0] - lo[0]) / 2, hi[1]; o = [(r * math.cos((k + .5) * math.tau / 8) / .924, r * math.sin((k + .5) * math.tau / 8) / .924) for k in range(8)]
    for i in range(8):
        a, b = o[i], o[(i + 1) % 8]; n = (a[0] + b[0], 0, a[1] + b[1]); m.face([(a[0], -.4, a[1]), (b[0], -.4, b[1]), (b[0], h - .2, b[1]), (a[0], h - .2, a[1])], n, style="block"); m.face([(a[0], h - .2, a[1]), (b[0], h - .2, b[1]), (b[0] * .85, h, b[1] * .85), (a[0] * .85, h, a[1] * .85)], (n[0], 1, n[2]), style="clean")
    m.face([(p[0] * .85, h, p[1] * .85) for p in o], (0, 1, 0)); m.lathe((0, h - .75, 0), "y", [(0, r + .02), (0, r + .10), (.28, r + .10), (.28, r + .02)], 10, "steel"); m.lathe((0, h - .01, 0), "y", [(0, .3), (.3, .2), (.34, .36), (.42, .36), (.44, 0)], 8, "steel", True)


@D.look("boiler")
def boiler(m, lo, hi, q):
    """A ship's boiler, thrown clear and rusted: solid steel cover."""
    L, r = (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2; m.lathe((0, hi[1] - r, 0), "x", [(-L, 0), (-L, r * .72), (-L + .16, r * .93), (-L + .3, r), (L - .3, r), (L - .16, r * .93), (L, r * .72), (L, 0)], 14, "steel")
    for a in (.5, 1.7, 2.6): m.lathe((-L - .02, hi[1] - r + math.sin(a * 2.2) * r * .4, math.cos(a * 2.2) * r * .4), "x", [(0, .24), (.05, .24)], 12, "seal"); m.lathe((-L - .05, hi[1] - r + math.sin(a * 2.2) * r * .4, math.cos(a * 2.2) * r * .4), "x", [(0, .34), (.06, .34)], 12, "steel"); 
    m.lathe((-L - .04, hi[1] - r, 0), "x", [(.01, 0), (.01, .2)], 10, "seal")


@D.look("tilted")
def tilted_look(m, lo, hi, q):
    """A slab off the causeway or the dam, standing on its edge in the sand."""
    w, d, t, lean = q["slab"]; g = np.random.default_rng(q["seed"]); m.push(0, 0, 0, 0); spin(m, 0, q["mid"], 0, 0, lean, 0); n = 11; pts = []
    for i in range(n):
        a = i * math.tau / n + g.uniform(-.12, .12); c, s_ = math.cos(a), math.sin(a); k = min(w / 2 / max(abs(c), 1e-3), d / 2 / max(abs(s_), 1e-3)) * g.uniform(.88, 1.0); pts.append((c * k, s_ * k))
    for i in range(n):
        a, b = pts[i], pts[(i + 1) % n]; o = (a[0] + b[0], 0, a[1] + b[1]); m.face([(a[0], -t / 2, a[1]), (b[0], -t / 2, b[1]), (b[0], t / 2, b[1]), (a[0], t / 2, a[1])], o, style="clean")
        if i % 4 == 1: bars(m, (a[0] + b[0]) / 2, 0, (a[1] + b[1]) / 2, 3, ("x" if abs(o[2]) > abs(o[0]) else "z", .6), (o[0], .1, o[2]), .5)
    for y, up in ((t / 2, 1), (-t / 2, -1)): m.face([(p[0], y, p[1]) for p in pts], (0, up, 0), "floor" if up > 0 and g.uniform() < .5 else "cast")
    m.pop(); m.pop()


@D.look("marker")
def marker(m, lo, hi, q):
    """A marker post: a concrete foot, a steel pole, a plate on top that shows against the sky."""
    m.box((-.28, -.3, -.28), (.28, .32, .28), .07, base=0); m.tube([(0, .3, 0), (0, hi[1] - .1, 0)], .06, 6, "steel"); m.box((-.3, hi[1] - .75, -.05), (.3, hi[1], .05), .12, "steel", skip="")


@D.look("landing")
def landing(m, lo, hi, q):
    m.box(lo, hi, .1, base=q["g"])
    if q.get("bollard"):
        for x in (lo[0] + .5, hi[0] - .5): m.lathe((x, hi[1] - .01, (lo[2] + hi[2]) / 2), "y", [(0, .2), (.3, .13), (.34, .24), (.42, .24), (.44, 0)], 10, "steel")


@D.look("daymark")
def daymark(m, lo, hi, q):
    """The post beside a landing that shows a boat where to come: a tarred spar in a shoe, stayed, the blue band, two black cones on it."""
    y = lo[1]; H = 9.4; m.push((lo[0] + hi[0]) / 2, 0, (lo[2] + hi[2]) / 2, 0); m.lathe((0, y - .02, 0), "y", [(0, .34), (.10, .34), (.14, .25), (.9, .23), (.92, .17), (4.6, .155)], 8, "steel"); m.lathe((0, y + 4.6, 0), "y", [(0, .20), (1.1, .19)], 8, "blue"); m.lathe((0, y + 5.7, 0), "y", [(0, .15), (H - 5.7, .11), (H - 5.68, 0)], 8, "steel")
    for a, b in ((6.35, -1), (7.85, 1)): m.lathe((0, y + a, 0), "y", [(0, .74 if b < 0 else .10), (1.3, .10 if b < 0 else .74)], 10, "steel"); m.lathe((0, y + a + (0 if b < 0 else 1.3), 0), "y", [(0, .74), (0, 0)] if b > 0 else [(0, 0), (0, .74)], 10, "steel")
    for k in range(3): t = k * math.tau / 3 + .5; m.tube([(.17 * math.cos(t), y + 5.6, .17 * math.sin(t)), (.62 * math.cos(t), y + .02, .62 * math.sin(t))], .045, 4, "cable", True)
    for k in range(9): m.tube([(-.30, y + 1.1 + k * .42, 0), (.30, y + 1.1 + k * .42, 0)], .03, 4, "steel", True)
    m.pop()


@D.look("shelter_wall")
def shelter_wall(m, lo, hi, q): D.canopy_wall(m, lo, hi, q)


# --- Props: how they stand, and the stories they tell -----------------------------------------------------------------------------
# what stands along each road, in turn. "block": two mooring blocks, one on the other
ALONG = [("site_causeway_barrier", "prop_concrete_a", "relic_pod", "prop_bollard", "block", "prop_slab", "relic_pod_half"),
         ("prop_pipe_straight", "block", "hall_cable_coil", "relic_barrier", "hall_duct_covers", "prop_concrete_a", "prop_sinker_c", "prop_valve", "block", "prop_pipe_broken", "site_outfall_head", "prop_slab"),
         ("site_causeway_barrier", "prop_concrete_b", "prop_bollard", "block", "prop_slab", "prop_junction_box", "site_ponds_tank", "prop_pipe_bend"),
         ("site_keel_shores", "prop_concrete_f", "site_keel_shaft"),
         ("site_causeway_barrier", "prop_channel_buoy", "prop_concrete_a", "prop_sinker_a", "prop_sinker_b", "block"),
         ("prop_concrete_a", "relic_barrier", "prop_slab")]


@lru_cache(None)
def extent(name):
    """Half sizes along x and z, how deep it goes and how high, from its collision boxes."""
    b = boxes(name)
    if not b: return dict(prop_chain_run=(2, .3)).get(name, (.6, .5)) + (.12, .3)
    return max(abs(c[0]) + s[0] / 2 for c, s, _ in b), max(abs(c[2]) + s[2] / 2 for c, s, _ in b), -min(c[1] - s[1] / 2 for c, s, _ in b), max(c[1] + s[1] / 2 for c, s, _ in b)


def stand(s, name, px, pz, yaw=0.0, sink=.04, solid=True):
    """A ready-made model at a place in the plan, let into the ground so that no corner hangs in the air."""
    x, z = W(px, pz); w, d, deep, _ = extent(name); a = math.radians(yaw); c, n = math.cos(a), math.sin(a)
    g = [G(x + u * w * c + v * d * n, z - u * w * n + v * d * c) for u in (-1, 0, 1) for v in (-1, 0, 1)]
    y = min(float(np.mean(g)), min(g) + deep - .06) - sink
    for m, (e, _, f) in ((m, q) for _ in range(2) for m, q, _ in boxes(name) if max(q[0], q[2]) >= 1) if solid else ():      # no height that misleads: .42 to .62 goes down to a step, 2.2 to 2.4 to what one can see over
        top = y + m[1] + _ / 2 - G(x + m[0] * c + m[2] * n, z - m[0] * n + m[2] * c); y -= top - .40 if .42 < top < .62 else top - 2.18 if 2.18 < top < 2.42 else 0
    put(s, name, x, z, yaw, y, solid)


def group(s, px, pz, turn=0.0):
    """Puts things in a frame of its own round a place in the plan: go(name, u, v, yaw)."""
    a = math.radians(turn); c, n = math.cos(a), math.sin(a)
    def go(name, u, v, yaw=0.0, sink=.04, solid=True): stand(s, name, px + u * c + v * n, pz - u * n + v * c, turn + yaw, sink, solid)
    return go


def chain(s, a, b, slack=.06):
    """Heavy chain over the ground from one place in the plan to another, in whole lengths that hook into each other."""
    L = math.dist(a, b); n = max(1, round(L / 4.235)); yaw = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])); ux, uz = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    for i in range(n): stand(s, "prop_chain_run", a[0] + ux * 4.235 * (i + .5), a[1] + uz * 4.235 * (i + .5), yaw, slack * (.3 if i % 3 else .9), False)


def road_at(r, d, side, off):
    """A place `off` metres beside a road, d metres along it, and the yaw that looks along it."""
    for (ax, az), (bx, bz) in zip(ROADS[r], ROADS[r][1:]):
        L = math.hypot(bx - ax, bz - az)
        if d <= L or (bx, bz) == ROADS[r][-1]: break
        d -= L
    ux, uz = (bx - ax) / L, (bz - az) / L; return ax + ux * d - side * uz * off, az + uz * d + side * ux * off, -math.degrees(math.atan2(uz, ux))


def taken(s, x, z, r):
    """Is anything of ours within r of a place in the file's coordinates?"""
    return any(math.hypot(q["at"][0] - x, q["at"][2] - z) < r + max(extent(Path(q["model"]).stem)[:2]) for q in s.props if boxes(Path(q["model"]).stem))


def stories(s):
    """The clusters, each with something that happened. Near the bank people, in the middle wrecks and moorings, near the Barrage
    pipes, machines and broken concrete."""
    s.ruts = []                                                      # wheel tracks: lines in the plan
    T = lambda name, x, z, yaw=0, sink=.03: stand(s, name, x, z, yaw, sink, name in ("trace_tool_cart", "trace_lamp_stand"))
    # 1. The lost convoy: nine carriers and their pods that left the Causeway for Pumphouse Nine and met the tide. The last ones tried to turn round
    for d, sg, off, turn, name in ((50, 1, 6.0, 5, "relic_hauler"), (62, 1, 6.6, -10, "relic_pod"), (77, 1, 5.8, 3, "relic_pod_half"), (96, -1, 6.6, 24, "relic_hauler"), (112, 1, 5.9, -4, "relic_pod_open"), (124, 1, 9.5, 62, "relic_pod_half"),
                                   (133, -1, 6.4, 172, "relic_hauler"), (176, -1, 6.2, 14, "relic_pod"), (189, -1, 8.4, 74, "relic_hauler"), (206, 1, 6.0, -6, "relic_hauler"), (219, 1, 10.5, -52, "relic_pod")):
        x, z, yaw = road_at(0, d, sg, off); stand(s, name, x, z, yaw + turn, .06 if turn % 2 else .22)
        if name.endswith("hauler"): a = math.radians(yaw + turn); s.ruts.append([(x - 3 * math.cos(a), z + 3 * math.sin(a)), (x - 10 * math.cos(math.radians(yaw + turn * .5)), z + 10 * math.sin(math.radians(yaw + turn * .5))), road_at(0, d - 21, sg, 2.6)[:2]])
    x, z, yaw = road_at(0, 104, 1, 11); T("trace_meal", x, z, 30); T("trace_lamp_stand", x - 1.8, z + 1.2, 200)
    # 3. The old landing east of the Causeway: what is left of it in concrete
    for q in (("prop_bollard", 684.5, 24, 90), ("prop_slab", 690.5, 99, 95), ("prop_bollard", 680, 82, 180), ("prop_channel_buoy", 703, 92, 150)): stand(s, *q)
    chain(s, (691, 90), (700.5, 91.5))
    # 4. Wave breakers: a line that guarded the bank in the west, and one before the Barrage in the south east
    for (ax, az), (bx, bz), gaps in (((22, 226), (96, 252), (6, 12)), ((668, 852), (770, 858), (4, 11, 17))):
        L = math.dist((ax, az), (bx, bz)); n = int(L / 5.2)
        for i in range(n):
            if i in gaps: continue
            f = i / n; o = 1.5 * (-1) ** i + 1.1 * math.sin(i * 2.4); stand(s, "prop_wave_breaker", ax + (bx - ax) * f - (bz - az) / L * o, az + (bz - az) * f + (bx - ax) / L * o, i * 71 % 360, .04 + .30 * (i % 4 == 1) + .5 * (i % 7 == 3))
    # 5. The dead Drover west of the first creek, and the people of High Staithe who were taking it apart when the water came
    go = group(s, 306, 326, 20)
    for q in (("old_drover_hull", 0, 0, 0), ("old_bulwark_wheels", 3.4, 2.2, 40), ("trace_tool_cart", -4.6, -2.0, 160), ("trace_lamp_stand", 1.2, -2.7, 180), ("prop_slab", 6.5, -4.5, 30), ("relic_pod_open", -9, 5, 14), ("old_picker", 5.6, -1.0, 20)): go(*q)
    for q in (("old_shells", 2.0, -1.0, 10), ("old_shells", -1.4, 2.8, 120), ("trace_meal", -3.6, 4.0, 10), ("trace_plate_tally", -5.4, 2.6, 160)): go(*q, .02, False)
    s.ruts.append([(302, 325), (292, 322), (276, 318), (262, 312)])
    # 6. The anchor field between the Marigold and the big wreck: every chain leads from a sinker to what it held
    hub = (655, 338); stand(s, "prop_sinker_c", *hub, 20, .05)
    for ang, n, end, turn in ((12, 6, "prop_channel_buoy", 200), (80, 5, "prop_anchor", 95), (150, 5, "prop_anchor", 170), (228, 4, "prop_sinker_b", 0), (300, 6, "site_marigold_anchor", 40)):
        a = math.radians(ang); e = (hub[0] + math.cos(a) * (n * 4.235 + 1.7), hub[1] + math.sin(a) * (n * 4.235 + 1.7)); chain(s, (hub[0] + math.cos(a) * 1.5, hub[1] + math.sin(a) * 1.5), e); stand(s, end, e[0] + math.cos(a) * 1.4, e[1] + math.sin(a) * 1.4, -ang + turn - turn % 90, .08)
    for q in (("prop_anchor", 640, 376, 30), ("prop_anchor", 676, 389, 200), ("prop_sinker_a", 632, 316, 12), ("prop_channel_buoy", 690, 290, 60), ("prop_sinker_a", 688, 302, 80), ("prop_chain_pile", 641.6, 373.6, 0), ("prop_chain_pile", 633.6, 317.2, 0)): stand(s, *q)
    # 7. What the big wreck lost on its last few hundred metres: rudder, propeller, engine, boiler, one after the other
    for q in (("prop_rudder", 717, 340, 40, .1), ("prop_propeller", 707, 326, 130), ("prop_ship_engine", 721, 328, 65, .1), ("prop_boiler", 700, 344, 20, .25), ("site_keel_shaft", 712, 350, 62, .06), ("prop_boiler", 729, 308, 100, .1), ): stand(s, *q)
    # 8. Moorings between the Ponds and the Keelyard: a double row of sinkers, what still hangs on them, and one boat that sank at its place
    for i, (a, b) in enumerate((("prop_sinker_a", "prop_channel_buoy"), ("prop_sinker_b", None), ("prop_sinker_c", None), ("prop_sinker_a", None), ("prop_sinker_b", None))):
        x, z = 505 + i * 7.5, 480 + i * 13.5; stand(s, a, x, z, 40 * i, .06)
        if b: chain(s, (x + 1.2, z), (x + 13.6, z - 4.4)); stand(s, b, x + 16, z - 5.4, 150 + 20 * i, .08)
    for q in (("prop_anchor", 500, 522, 100), ): stand(s, *q)
    # 9. A row of old mooring posts for ships at the eastern edge, with a boat that broke loose
    for i in range(6): x, z = 868 + 4 * math.sin(i * 1.9), 560 + i * 21; s.turn("dolphin", "concrete", *W(x, z), 1.7, 1.7, 2.6, 17 * i, G(*W(x, z)))
    for q in (("prop_sinker_a", 875, 650, 0), ("prop_anchor", 850, 617, 210)): stand(s, *q)
    # 10. The pipe run, half dug out: from the Outfall's spare pipes to a pump that never ran. Along one side the spoil still lies
    line = [(562, 768), (604, 773), (650, 778), (684, 800), (706, 826)]; q = curve(line, 4.35); s.spoil = [tuple(p) for p in q]
    for i, (x, z) in enumerate(q):
        t = q[min(i + 1, len(q) - 1)] - q[max(i - 1, 0)]; yaw = -math.degrees(math.atan2(t[1], t[0])); f = i / len(q)
        if i in (9, 17, 18, 27): continue
        stand(s, "prop_pipe_broken" if i in (8, 16, 19, 26) else "prop_valve" if i == 23 else "prop_pipe_straight", x, z, yaw + (180 if i in (19, 28) else 0), .02 + .62 * max(0, math.sin(f * 9.2)) ** 2 * (i not in (8, 16, 19, 26, 23)))
    for a in (("prop_pump", 711, 827, 170), ("prop_junction_box", 712.5, 823, 80), ("prop_pipe_bend", 556.6, 767, 200), ("prop_pipe_straight", 584, 764, -8, .1), ("prop_pipe_straight", 585, 760.5, -3, .3), ("hall_duct_covers", 620, 770, 30), ("trace_tool_cart", 648, 773, 70), ("prop_grille", 702, 834, 10), ("prop_valve", 672, 800, 40)): stand(s, *a)
    T("trace_lamp_stand", 652, 774, 100); T("trace_plate_arrow", 610, 769.5, 200); s.ruts.append([(646, 772), (630, 769), (606, 767), (578, 757)])
    # 11. Machines that ended here, at the feet of the Barrage. One wheel is far too large for any of them; its track goes on to the wall
    go = group(s, 168, 812, 8)
    for a in (("old_gantry_wheel", 0, 0, 20, .1), ("old_drover_hull", 7, 5, 60), ("old_drover_hull", -6, 7, 200, .12), ("old_bulwark_wheels", 11, -4, 10), ("old_picker", 4, 8.4, 40), ("old_picker", -3, -6, 110), ("old_bulwark_wheels", -12, 0, 80, .1), ("prop_sluice_plate", 15, 4, 40), ("prop_slab", -13, 9, 70), ("prop_grille", 17, -9, 120)): go(*a)
    for a in (("old_shells", 5.0, 3.0, 0), ("old_shells", -4.4, 5.0, 70), ("old_shells", 9.2, 6.6, 150), ("old_shells", -9.4, 2.4, 220)): go(*a, .02, False)
    s.ruts.append([(168, 814), (173, 826), (170, 846), (176, 870)])
    # 12. Sluice plates and grilles that were meant for the Barrage, set down in a yard that nobody marked
    go = group(s, 236, 768, -20)
    for a in (("prop_sluice_plate", 0, 0, 4), ("prop_sluice_plate", 0, 3.0, 0, .1), ("prop_sluice_plate", .6, 6.2, -5, .3), ("prop_grille", 6, 1, 88), ("prop_grille", 8.6, 1.6, 95, .2), ("prop_junction_box", -6, -2, 30), ("prop_valve", 5, 8, 0), ("prop_valve", 7, 9.2, 50, .2), ("prop_pipe_bend", -5, 7, 140), ("site_outfall_flap", -10, 3, 100, .1)): go(*a)
    # 14. Things beside the shelters: someone waited there
    for q in (("trace_meal", 326.4, 104.6, 20), ("trace_plate_water", 333.6, 104.4, 180), ("trace_plate_tally", 585.8, 121.6, 100), ("trace_plate_arrow", 448.8, 264.6, 130), ("trace_plate_tally", 866, 484.4, 90), ("trace_cairn", 516, 595.6, 0), ("trace_meal", 704.4, 764.6, 80), ("trace_plate_water", 304.8, 381.4, 200)): T(*q)
    # 15. The ends of the sea cables, and what was left where they were being laid
    for q in (("prop_cable_end", 444.4, 438.4, 20), ("hall_cable_coil", 441, 446, 0, .1), ("hall_sheave", 433, 443, 60), ("prop_cable_end", 163, 299.5, 10), ("hall_cable_coil", 120, 272, 30, .3), ("hall_duct_covers", 389, 452, 70)): stand(s, *q)
    # 16. Loose concrete right under the Barrage in the middle and east: the crown blocks that came down
    for q in (("prop_wave_breaker", 590, 868, 20), ("prop_slab", 596, 862, 60, .1), ("prop_slab", 583, 871, 130), ("prop_grille", 577, 864, 30), ("prop_sluice_plate", 836, 842, 70, .1), ("prop_slab", 842, 849, 10), ("old_drover_hull", 829, 850, 100, .1), ("prop_pipe_broken", 848, 836, 200, .15)): stand(s, *q)
    stand(s, "prop_slab", 428, 827, 24, .2); stand(s, "prop_wave_breaker", 431.5, 829.5, 70, .3); stand(s, "prop_pipe_broken", 404, 824, 12, .2)      # where the infill leaves a gap
    # --- What stands in front of the pictures, and of a player who comes that way ---
    def front(ex, ez, tx, tz, ahead, right, name, yaw, sink=.1, solid=True):
        """A piece so many metres ahead and to the right of someone who looks from e to t; yaw 0 looks back at them."""
        dx, dz = tx - ex, tz - ez; L = math.hypot(dx, dz); dx, dz = dx / L, dz / L; px, pz = ex + dx * ahead - dz * right, ez + dz * ahead + dx * right
        if solid and field("road", *W(px, pz)) < 4.6 + max(extent(name)[:2]): print("  in the road:", name, round(px), round(pz), round(field("road", *W(px, pz)), 1))
        stand(s, name, px, pz, math.degrees(math.atan2(-dx, -dz)) + yaw, sink, solid)
    v = (811, 449, 768, 414); front(*v, 8.5, -3.6, "prop_anchor", 50, .15); front(*v, 6.6, -1.8, "prop_chain_pile", 0, .05, False)
    v = (541, 507, 560, 545); front(*v, 8, -3.4, "prop_sinker_a", 20, .15); front(*v, 6.4, -1.9, "prop_chain_pile", 40, .05, False)
    v = (560, 830, 430, 884); front(*v, 9.5, -4.6, "prop_pipe_broken", 54, .2); front(*v, 12, 4.5, "prop_junction_box", 24, .15)
    # 17. The place the map is measured by (STAGE): mooring blocks along the works' road, the nearest of them the one you look over
    for i, (x, z, w, d, h, a) in enumerate(((430.6, 464.2, 6.0, 4.2, 1.15, 24), (414.5, 494, 3.0, 2.6, 1.3, 12), (415.5, 533, 2.5, 2.2, 1.2, -8), (424.6, 547, 2.5, 2.2, 1.2, 5), (441.6, 571, 2.2, 2.0, 1.1, -12), (425.6, 583, 2.5, 2.2, 1.2, 9))): s.turn("clump", "concrete", *W(x, z), w, d, h, a, foot(*W(x, z), w, d, a), rise=1, seed=81 + 2 * i, chain=0, line=not i)
    for i, (x, z, w, a) in enumerate(((398, 541, 13, 4), (381, 552, 10.5, 9))): s.turn("caisson", "concrete", *W(x, z), w, 2.7, 1.3, a, foot(*W(x, z), w, 2.7, a), rise=1, seed=31 + i)
    v = (583, 668, 596, 648); front(*v, 6.5, 3.0, "prop_sinker_c", 30, .15); front(*v, 5.2, 1.7, "prop_chain_pile", 0, .05, False)
    v = (372, 662, 420, 740); front(*v, 9, 4.2, "prop_channel_buoy", 65, .1); front(*v, 7, 2.6, "prop_chain_pile", 20, .05, False)
    v = (120, 520, 280, 520); front(*v, 8.5, -3.6, "prop_boiler", 38, .2); front(*v, 11, 4.4, "prop_sinker_b", 10, .15)


SINGLE = dict(bank=("prop_concrete_a", "prop_stones_a", "prop_slab", "prop_concrete_b", "prop_stone_e", "prop_sinker_a", "prop_concrete_c"),          # only what stops a round: a boat's planks are no cover
              middle=("prop_sinker_c", "prop_stones_a", "prop_stone_e", "prop_stones_a", "prop_concrete_c"),
              dam=("prop_wave_breaker", "prop_concrete_c", "prop_pipe_broken", "prop_slab", "prop_concrete_b", "prop_valve", "prop_wave_breaker", "prop_concrete_a"))
TALL = dict(bank=("prop_concrete_d", "prop_concrete_e"), middle=("prop_concrete_f", "prop_concrete_d"), dam=("prop_concrete_f", "prop_concrete_e", "prop_concrete_d"))


@lru_cache(None)
def convoys():
    """The ways that convoys take over open ground, assets/data/deal_flats.json: they run beside the roads, and their first machine is set down on them."""
    t = "\n".join(l for l in (GAME / "assets/data/deal_flats.json").read_text().splitlines() if not l.lstrip().startswith("//")); return [np.array(r["way"], float)[:, ::2] for r in json.loads(t)["roads"]]


def convoy_way(x, z):
    """Metres from the nearest of them, in the file's coordinates."""
    d = np.full(np.shape(x), 1e9)
    for w in convoys():
        for a, b in zip(w, w[1:]): v = b - a; t = np.clip(((x - a[0]) * v[0] + (z - a[1]) * v[1]) / (v @ v), 0, 1); d = np.minimum(d, np.hypot(x - a[0] - t * v[0], z - a[1] - t * v[1]))
    return d


def footprint(q):
    """Points all over one of s.turned, from above."""
    (x, _, z), (w, _, d), a = q["at"], q["size"], math.radians(q["yaw"]); u, v = np.meshgrid(np.linspace(-w / 2, w / 2, 9), np.linspace(-d / 2, d / 2, 5)); return x + u * math.cos(a) + v * math.sin(a), z - u * math.sin(a) + v * math.cos(a)


def allowed(s, points):
    """Where cover off the roads may stand, for an array of places [n, 2] in the file's coordinates."""
    i = np.clip(np.round((points + 450) / STEP), 0, N - 1).astype(int); L = land(); at = lambda k: L[k][i[:, 1], i[:, 0]]; x, z = points.T
    ok = (at("away") > 9) & (at("road") > 9) & (at("c") < .5) & (at("bed") < .15) & (at("slope") < .30) & (np.abs(x) < 431) & (z > -434) & (z < DAM["face"] - 14) & (convoy_way(x, z) > 11) & (staged(x + 450, z + 450) < .05)
    for a, b, c, d in clear(): ok &= (np.abs(x - a) > c) | (np.abs(z - b) > d)
    return ok


def infill(s, rng, gap=27.2):
    """The rest: cover only where the next is further than `gap`, so that the stories stay apart and no crossing is bare. One piece at a time,
    low enough that the horizon stays free, and all of them set down with a purpose: the works laid mooring blocks and caissons square to
    the Barrage, by the bank lies what boats and the quay lost, under the Barrage what fell from it. Every seventh stands high."""
    kind = noise(31, 130); at_ = lambda x, z: float(kind[int((z + 450) / STEP), int((x + 450) / STEP)])
    g = np.arange(-436, 437, 2.5); X, Z = np.meshgrid(g, g); P = np.stack([X.ravel(), Z.ravel()], 1); free = allowed(s, P); D_ = np.full(len(P), 1e9)
    i = np.clip(np.round((P + 450) / STEP), 0, N - 1).astype(int); need = (land()["away"][i[:, 1], i[:, 0]] > 5) & (P[:, 1] < DAM["face"] - 6); D_[~need] = 0
    def cover(x, z, r): np.minimum(D_, np.hypot(P[:, 0] - x, P[:, 1] - z) - r, out=D_)
    for q in s.solids:
        if q["name"] in ("edge", "bank", "dam", "canopy_slab", "dam_sill"): continue
        (a, y0, b), (c, y1, d) = q["lo"], q["hi"]; h = G((a + c) / 2, (b + d) / 2)
        if y1 > h + 1.05 and y0 < h + .5: cover((a + c) / 2, (b + d) / 2, max(c - a, d - b) / 2)
    for q in s.turned:
        (x, y, z), (w, t, d) = q["at"], q["size"]; h = G(x, z)
        if y + t > h + 1.05 and y < h + .5 and max(w, d) > .7 and min(w, d) > .25: cover(x, z, max(w, d) / 2)
    from scipy.ndimage import distance_transform_edt
    D_ = np.minimum(D_, (distance_transform_edt(~shelter()) * STEP)[i[:, 1], i[:, 0]])      # banks and bars are cover too
    n = dict(bank=0, middle=0, dam=0); last = [2.5]
    def one(kind_, x, z, square, zone):
        """One piece of a group, if there is room for it."""
        k = int(((P[:, 0] - x) ** 2 + (P[:, 1] - z) ** 2).argmin())
        if not free[k] or D_[k] < 1.0: return False
        px, pz = x + 450, z + 450; seed = int(rng.integers(1, 1 << 30)); n[zone] += 1; i = n[zone]
        if kind_ == "tall":
            if i % 3 == 0 and zone == "dam": slab_on_edge(s, rng, x, z, square, seed, False)
            elif i % 3 == 1: stand(s, TALL[zone][i // 3 % len(TALL[zone])], px, pz, square + rng.uniform(-30, 30), .04)
            else: w, d = rng.uniform(2.3, 3.3), rng.uniform(2.0, 2.6); s.turn("clump", "concrete", x, z, w, d, 2.5, square, foot(x, z, w, d, square), rise=1, seed=seed)
            r_ = 1.4
        elif kind_ == "thing": name = SINGLE[zone][i % len(SINGLE[zone])]; stand(s, name, px, pz, rng.uniform(0, 360), rng.uniform(.03, .14)); r_ = max(extent(name)[:2])
        else:
            w, d = (rng.uniform(7.5, 14), rng.uniform(2.0, 2.7)) if kind_ == "long" else (rng.uniform(1.7, 3.5), rng.uniform(1.6, 2.3)); f = foot(x, z, w, d, square)
            if kind_ == "long" and G(x, z) - f > .7: w, d, kind_ = 3.2, 2.3, "low"; f = foot(x, z, w, d, square)
            s.turn("caisson" if kind_ == "long" else "clump", "concrete", x, z, w, d, 1.25 if kind_ == "long" else 1.2, square, f, rise=1, seed=seed, **({} if kind_ == "long" else dict(chain=rng.uniform(2.5, 4) if zone == "middle" and rng.uniform() < .12 else 0)))
            e = math.radians(square); r_ = 1.2
            last[0] = w
            for v in (-.38, 0, .38) if kind_ == "long" else (): cover(x + v * w * math.cos(e), z - v * w * math.sin(e), 1.2)
        cover(x, z, r_); return True
    # Long low caissons, as the works sank them, square to the Barrage: few and large, with quiet ground between. What else stands there
    # stands with one of them, close by its end: along from its end, across, degrees off
    WITH = [(("tall", 2.6, .5, 4),), (), (("low", 2.3, -.4, -6), ("thing", 6.0, 1.9, 0)), (("long", 6.6, 1.3, 5),), (), (("thing", 2.6, 1.6, 0),), (("tall", 2.7, -.3, -3), ("low", 5.9, .8, 12)), ()]
    for k in range(400):
        far = np.where(free, D_, -1); top = far.max()
        if top < gap: break
        c = np.flatnonzero(far > max(gap, top * .86)); x, z = P[c[int(rng.integers(len(c)))]]; px, pz = x + 450, z + 450
        zone = "bank" if pz + 25 * math.sin(px / 90) < 265 else "middle" if pz + 30 * math.sin(px / 70) < 640 else "dam"
        square = 7 + 9 * math.sin(px / 170) + rng.uniform(-4, 4) + 90 * (rng.uniform() < .4); e = math.radians(square); sg = rng.choice((-1, 1)); got = 0
        got = one("long", x, z, square, zone); half = last[0] / 2
        for kind_, u, v, off in WITH[k % len(WITH)] if got else (): one(kind_, x + sg * (half + u) * math.cos(e) + v * math.sin(e), z - sg * (half + u) * math.sin(e) + v * math.cos(e), square + off, zone)
        if not got: got = one("low", x, z, square, zone)
        if not got: cover(x, z, 4)
    print("  cover off the roads:", n, "pieces in", k, "places")


def slab_on_edge(s, rng, x, z, yaw, seed, big):
    """A slab of the causeway or the dam on its edge: boxes that follow its lean."""
    w, d, t, lean = rng.uniform(3.4, 5.6), 3.9 if big else 3.3, .5, rng.uniform(38, 62) if big else rng.uniform(24, 30); e_ = math.radians(lean); up = d / 2 * math.sin(e_); mid = (2.6 if big else 1.3) - up - t / 2 * math.cos(e_); n = 4; f = foot(x, z, 1, 1); c, r = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); first = True
    for j in range(n):                                               # pitch turns +z down: the low side is at +z
        v = d * ((j + .5) / n - .5); yc = mid - v * math.sin(e_); e = d / n / 2 * math.sin(e_) + t / 2 * math.cos(e_); q = v * math.cos(e_)
        if yc + e < .15: continue
        s.turn("slab_part", "concrete", x + q * r, z + q * c, w * .94, d / n * math.cos(e_) + t * math.sin(e_) * .6, 2 * e, yaw, f + yc - e, slab=(w, d, t, lean), mid=mid, seed=seed, draw=False, tilted=first, own=(x, z, f)); first = False


def clear():
    """Rectangles that nothing may stand in: x, z, half sizes."""
    out = []
    for x, z in SKIPS: a, b = W(x, z); out += [(a, b, 9, 11), (a, b + 24, 5, 5)]
    for x, z in BELLS: a, b = W(x, z); out.append((a + 4, b, 14, 12))
    for q in lines(): out += [(q["x"] + 2, z, 6, 5) for _, z, _y in q["masts"]] + [(q["x"], q["anchor"][1], 4, 5)]
    for x, z, a, L, b in SHIPS + [HULK]:
        c, s = abs(math.cos(math.radians(a))), abs(math.sin(math.radians(a))); out.append((*W(x, z), L / 2 * s + b / 2 * c + 5, L / 2 * c + b / 2 * s + 5))
    for a, b in GROYNES: out += [(*W(a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f), 9, 9) for f in np.linspace(0, 1, 8)]
    out += [(*W(x, z), 7, 7) for x, z, _ in SHELTERS]; out.append((-20, 412, 118, 26)); return out


SHELTERS = [(330, 110, "z"), (590, 118, "x"), (110, 455, "x"), (445, 270, "z"), (870, 480, "z"), (520, 600, "x"), (95, 790, "x"), (700, 760, "z"), (300, 385, "x")]
GROYNES = [((90, 60), (190, 92)), ((765, 62), (850, 150)), ((38, 335), (92, 420)), ((660, 432), (722, 500)), ((436, 205), (490, 285)), ((52, 596), (140, 622)), ((560, 850), (650, 800)), ((225, 838), (320, 800)), ((775, 765), (868, 800)), ((845, 200), (870, 290))]
CABLES = [[(262, 574), (258, 602), (214, 655), (196, 730), (214, 800), (222, 884)], [(265, 574), (266, 606), (222, 660), (207, 735), (228, 800), (234, 884)], [(268, 574), (275, 604), (234, 668), (216, 740), (238, 806), (242, 884)],
          [(344, 500), (372, 486), (392, 440), (420, 452), (448, 436)], [(170, 300), (128, 280), (70, 300), (4, 296)], [(766, 560), (800, 520), (850, 500), (897, 520)]]


def layout():
    write_land()
    s = Site("flats", "The Long Flats", 0, -450, 450, -450, 450, own_ground=False); s.holds_places = True; rng = np.random.default_rng(9); s.chunk = 48.0      # it is large and thin: with 24 m most parts would be nearly empty
    dam_solids(s)
    for sd, secs in edges().items():
        for z0, z1, y0, y1, low in secs: s.box("edge", "concrete", sd * 440.6, sd * 450, z0, z1, y0 - 1, y1 + (0 if low else .4), draw=False)
    s.box("bank", "concrete", -450, 450, -452, -446.5, 5, BANK, draw=False)
    for w in wrecks().values(): w.solids(s)
    # --- The ways out: a stop under a pylon with a cable to the shore, and a bell buoy with a landing ---
    for q in lines():
        x, z = q["x"], q["z"]; g = G(x, z)
        s.exit("Skip", q["name"], x - 2.4, z - 2.0, G(x - 2.4, z - 2.0), 0, (x, g, z)); s.exits[-1]["winch"] = [round(x + 3.4, 2), round(G(x + 3.4, z + 2.6), 2), round(z + 2.6, 2)]
        for _, mz, _y in q["masts"]:
            X = x + 3.4; f = foot(X, mz, 2.4, 2.4); s.at("mast_foot", "concrete", X, mz, 2.4, 2.4, 1.4, f - .4, draw=False); s.at("mast", "concrete", X, mz, 1.3, 1.3, 17, f + 1, draw=False)
        for az in q["anchor"]:
            if az > -440: f = foot(x, az, 3, 3); s.at("anchor", "concrete", x, az, 3, 3, 1.5, f - .3, draw=False)
    for i, (px, pz) in enumerate(BELLS):
        x, z = W(px, pz); bx, bz = x + 4.6, z; s.exit("Boat", f"Bell buoy {'ABC'[i]}", x, z, G(x, z), 0, (bx, G(bx, bz), bz)); lx = bx + 3.4
        for k, (dz, h) in enumerate(((0, 1.2), (2.7, .8), (3.9, .4))):          # beside the boat, with two steps up to it
            g = foot(lx, z + dz, 3.6, 4.2 if k == 0 else 1.2); s.at("landing", "concrete", lx, z + dz, 3.6, 4.2 if k == 0 else 1.2, h + .5, g - .5, g=g, bollard=k == 0)
            if k == 0: s.at("daymark", "thin", lx + 1.2, z - 1.45, .5, .5, 2.6, g + 1.2)
    stories(s)
    # --- Cover along the roads: something every 20 m, low and high turn about. Every road has its own things ---
    k = 0; marks = []
    for r, p in enumerate(ROADS):
        left = 14; own = ALONG[r]; turn = 0
        for (ax, az), (bx, bz) in zip(p, p[1:]):
            L = math.hypot(bx - ax, bz - az); d = left; yaw = -math.degrees(math.atan2(bz - az, bx - ax))
            while d < L:
                k += 1; sg = 1 if k % 2 else -1; ux, uz = (bx - ax) / L, (bz - az) / L; px, pz = ax + ux * d - sg * uz * 6.4, az + uz * d + sg * ux * 6.4; x, z = W(px, pz)
                if field("away", x, z) > 4 and not staged(px, pz) and convoy_way(x, z) > 5.5:
                    if not taken(s, x, z, 7):
                        name = own[turn % len(own)]; turn += 1
                        if name == "block": s.turn("clump", "concrete", x, z, 2.5, 2.2, 2.5, yaw + rng.uniform(-9, 9), foot(x, z, 2.5, 2.2, yaw), rise=1, seed=int(rng.integers(1, 1 << 30)))
                        else: stand(s, name, px, pz, yaw + rng.uniform(-24, 24) + 180 * (k % 3 == 0), .05)
                    if k % 2 == 0:
                        x, z = W(ax + ux * (d + 9) + sg * uz * 5.6, az + uz * (d + 9) - sg * ux * 5.6)
                        if field("away", x, z) > 4 and not staged(x + 450, z + 450) and not taken(s, x, z, 3): marks.append((x, z, yaw + 90))
                d += 20
            left = d - L
    d = max(np.arange(380, 520), key=lambda d: float(field("c", *W(*road_at(1, d, 1, 0)[:2]))))
    for r, d in ((1, d),):                                           # where a creek goes under a road: the ends of a culvert
        for sg in (-1, 1): px, pz, yaw = road_at(r, d, sg, 4.6); x, z = W(px, pz); s.turn("headwall", "concrete", x, z, 5.2, .7, 1.25, yaw + (0 if sg < 0 else 180), field("h", x, z) + .55, seed=1)
    for x, z, yaw in marks: s.turn("marker", "thin", x, z, .3, .3, 3.4, yaw, G(x, z))
    # --- Shelters: two walls and a slab, open at both ends, something to find in each ---
    # what stands in it against its far wall: metres from the middle along and across (1.7 is the wall), degrees off square, and if it is always there
    finds = [("stores_box", "tools", 1, 1.34, 3, 1), ("crew_locker", "ammunition", 1.3, 1.44, 0, 1), ("stores_box", "copper, tools", 1, 1.32, -3, 0), ("wood_crate", "any", 1, 1.28, 4, 1), ("cargo_box", "copper cable", 1.4, 1.06, 1, 1),
             ("steel_drum", "any", 1.3, 1.34, 12, 1), ("tool_drawers", "tools", 1, 1.44, 0, 0), ("sealed_case", "gun coils", 1, 1.30, 2, 1), ("medicine_box", "any", 1, 1.59, 0, 1)]
    for (px, pz, along), (piece, label, u, v, off, supply) in zip(SHELTERS, finds):
        x, z = W(px, pz); g = float(np.mean([G(x + a, z + b) for a in (-3, 0, 3) for b in (-3, 0, 3)])); f = foot(x, z, 7, 7) - .3; a, b = (6, 5) if along == "x" else (5, 6)
        for sg in (-1, 1):
            if along == "x": s.box("shelter_wall", "concrete", x - 3, x + 3, z + sg * 2.1 - .4, z + sg * 2.1 + .4, f, g + 3)
            else: s.box("shelter_wall", "concrete", x + sg * 2.1 - .4, x + sg * 2.1 + .4, z - 3, z + 3, f, g + 3)
        s.at("canopy_slab", "roof", x, z, a + .8, b + .8, .5, g + 3); s.room(f"Shelter {px} {pz}", x - a / 2, x + a / 2, z - b / 2, z + b / 2, g, g + 3)
        q = (x + u, z + v) if along == "x" else (x + v, z + u); s.loot(piece, *q, G(*q), off if along == "x" else 90 + off, 2 if label == "gun coils" else 1, label, supply)
        o = (x - 6.5, z + 2) if along == "x" else (x + 2, z - 6.5); s.turn("block_low", "concrete", *o, 2, .6, 1.2, 90 if along == "x" else 0, foot(*o, 2, 2))
    # --- Loot in the ships ---
    ships = wrecks()
    for name, label, u, v, w_, d_, h_ in (("giant", "Fore hold", 0, 27, 9, 11, 9), ("coaster", "After hold", 0, -25, 6, 9, 4), ("ferry", "Under the ferry's bridge", 0, -15.5, 7, 11, 3),):
        p = ships[name].world((u, 0, v)); g = G(p[0], p[2]); s.room(label, p[0] - w_ / 2, p[0] + w_ / 2, p[2] - d_ / 2, p[2] + d_ / 2, g, g + h_)
    for i, x in enumerate(DAM["mouths"]): s.room(f"Turbine mouth {i + 1}", x - 458.5, x - 441.5, DAM["face"] + 1, DAM["face"] + 15, DAM["sill"], DAM["sill"] + 9.4)
    for x, z, yaw, piece, tier, label, supply in ((-332.99, -268.85, 25, "sealed_case", 2, "gun coils", 1), (-322.6, -297.2, 156, "steel_drum", 1, "any", 1),                         # the coaster: her fore hold, behind a bulkhead
                                                  (323.56, -33.25, 28, "cargo_box", 2, "copper cable", 0), (297.71, -65.81, -32, "stores_box", 1, "tools", 1),                       # the giant
                                                  (-131.9, 301.5, -150, "steel_drum", 1, "any", 1), (108.06, 103.8, -16, "sealed_case", 2, "optics", 1), (-325.9, 241.28, 24, "wood_crate", 1, "copper, tools", 1)):   # the sleeper, the vault, the bones
        s.loot(piece, x, z, G(x, z), yaw, tier, label, supply)
    for x, z, yaw in ((-67.0, 448.2, -8), (39.6, 448.1, 9)): s.loot("sealed_case", x, z, max(DAM["sill"], G(x, z)), yaw, 2, "gun coils", True)      # at the back of two turbine mouths
    for item, n, px, pz in (("bandage", 2, 330, 112), ("bodkin_round", 24, 590, 119), ("bodkin_round", 24, 445, 268), ("bandage", 2, 520, 599), ("fog_pot", 1, 110, 454), ("decoy_bell", 1, 700, 758), ("stim", 1, 870, 482)): x, z = W(px, pz); s.thing(item, x, z, G(x, z), n)
    # --- Old groynes: lines of wall older than the machines, sinking into the sand towards one end ---
    for a, b in GROYNES:
        L = math.dist(a, b); yaw = -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])); d = 0.0
        while d < L - 3:
            w = rng.uniform(4.2, 7.5); f = (d + w / 2) / L; x, z = W(a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f); h = 2.5 if f < .3 else 1.25 if f < .85 else .38
            s.turn("sheetpile", "concrete", x, z, w, .9, h, yaw + rng.uniform(-1.5, 1.5), foot(x, z, w, .9, yaw), rise=1, seed=int(rng.integers(1, 1 << 30))); d += w + (rng.uniform(.05, .3) if rng.uniform() < .6 else rng.uniform(3.2, 6.5))
    infill(s, rng)
    # --- Machines: few. Larks over open ground, Pickers round wrecks ---
    air = lambda px, pz, y=9: (W(px, pz)[0], W(px, pz)[1], G(*W(px, pz)) + y)
    for i, r in enumerate((((330, 170), (395, 235), (320, 225)), ((605, 235), (640, 320), (570, 290)), ((130, 560), (165, 640), (95, 610)), ((800, 610), (845, 700), (780, 720)))):
        p = [air(*q) for q in r]; s.post(f"flats lark {i + 1}", "Lark", p[0][0], p[0][1], p[0][2], 0, [(a, y, b) for a, b, y in p[1:]])
    for i, r in enumerate((((150, 205), (143, 180), (160, 150)), ((330, 420), (362, 440), (380, 400)), ((745, 440), (720, 420), (735, 380)), ((560, 575), (540, 560), (535, 585)), ((345, 700), (322, 690), (310, 715)))):
        p = [(*W(*q), G(*W(*q))) for q in r]; s.post(f"flats picker {i + 1}", "Picker", p[0][0], p[0][1], p[0][2], 0, [(a, y, b) for a, b, y in p[1:]])
    for x in (376, 484): s.lamp(x - 450 + 8.38, DAM["sill"] + 4, DAM["face"] + 8, 7, 16, down=False, mount="wall", yaw=90)
    for q in s.turned:                                               # stood on the lowest ground, but as high as it says over the ground at its middle
        x, y, z = map(float, q["at"]); q["at"] = (x, y, z)
        if q.get("rise"): w, h, d = q["size"]; q["size"] = (w, h + max(0.0, G(x, z) - y), d)
    import growth, relics                                            # they ask this module for heights, so not at the top
    relics.layout(s); growth.layout(s); shots(s); FAR.place(s); return s


def shots(s):
    def at(name, px, pz, qx, qz, up=1.7, to=1.7, fov=60, minute=9): a, b = W(px, pz), W(qx, qz); s.shot(name, (a[0], G(*a) + up, a[1]), (b[0], G(*b) + to if abs(b[0]) < 450 and abs(b[1]) < 450 else to, b[1]), fov, minute)
    def by(name, ship, e, q, up=1.7, to=3.0, fov=62, minute=9):      # round a wreck: (across, along) in her own frame
        w = wrecks()[ship]; a, b = w.world((e[0], 0, e[1])), w.world((q[0], 0, q[1])); at(name, a[0] + 450, a[2] + 450, b[0] + 450, b[2] + 450, up, to, fov, minute)
    at("down the road", 484, 130, 526, 230, to=1.4, fov=62, minute=9); at("groyne", 774, 104, 812, 108, to=1.6, minute=9)
    at("road to the dam", 372, 172, 300, 300, to=2.5, minute=5); at("skip", 381, 238, 351, 200, to=8.6, fov=66, minute=8); by("giant", "giant", (13, 66), (-1, 40), to=6.4, fov=72); at("mouth", 505, 862, 484, 890, to=3, fov=70, minute=9); by("inside the giant", "giant", (0, -8), (0, 30), to=5, fov=75)
    by("coaster", "coaster", (25, -25), (0, 3), minute=4.4); by("sleeper", "sleeper", (-26, 14), (0, -4), to=5, fov=66, minute=10); by("ferry", "ferry", (13, 37), (0, 2), to=2.4); by("bones", "bones", (33, 24), (0, -4), to=3.2, minute=14); at("barrage", 560, 830, 430, 884, to=8, fov=70, minute=11); at("spot", 437, 457, 445, 560, up=2.6, to=2.0, fov=50); at("creek", 402, 484, 424, 560, up=2.7, to=.2, fov=62, minute=12)
    at("bell", 576, 672, 595, 648, to=4, fov=64, minute=16); at("high from the bank", 450, 14, 450, 500, up=34, to=0, fov=62, minute=9)
    walk = ((845, 380, 893, 420), (420, 545, 455, 600), (424, 470, 405, 540), (425, 505, 447, 523), (868, 520, 893, 470), (455, 500, 452, 523), (150, 455, 190, 600), (835, 480, 800, 600), (380, 300, 432, 420), (650, 320, 760, 400), (820, 700, 895, 640), (300, 850, 450, 880))
    for i, q in enumerate(walk): at(f"walk {i}", *q, to=1.2, fov=64, minute=9)
    between = ((345, 330, 300, 300), (250, 130, 200, 200), (70, 540, 120, 600), (150, 260, 60, 330), (560, 160, 560, 260), (640, 480, 720, 500), (790, 250, 760, 330), (860, 420, 820, 520), (800, 760, 720, 800), (100, 750, 200, 830), (330, 600, 250, 660), (500, 640, 560, 720))
    for i, q in enumerate(between): at(f"open {i}", *q, to=1.0, fov=66, minute=9)


def drape(m, pts, r, sides=4, bury=.35, mat="cable"):
    """A cable over the ground, here and there under it. pts: local (x, z)."""
    q = curve(pts, 4.2); ph = m.rng.uniform(0, 6.28); path = []
    for i, (x, z) in enumerate(q): x, z = x + .5 * math.sin(i * .37 + ph), z + .5 * math.cos(i * .29 + ph); path.append((x, G(x, z) + r * (1 - 2 * bury * (.5 + .9 * math.sin(i * .21 + ph) ** 3)), z))
    for i in range(0, len(path) - 1, 7): m.tube(path[i:i + 8], r, sides, mat)
    return path


def roads(m):
    """The cart roads, each a line rounded where it bends."""
    for p in ROADS:
        q = [np.array(p[0], float)]
        for a, b in zip(p, p[1:]): L = math.dist(a, b); n = max(2, int(L / 2.1)); q += [np.add(a, np.subtract(b, a) * i / n) for i in range(1, n + 1)]
        q = np.array(q)
        for _ in range(12): q[1:-1] = (q[:-2] + q[1:-1] * 2 + q[2:]) / 4
        GW.road(m, q - SIZE / 2, G, lambda x, z: field("away", x, z) > 1.0 and field("c", x, z) < .6)


def tongues(m):
    """Drained sand beside the creeks, so that their water shines between dull banks, and on the backs of the bars."""
    L = land(); at = lambda a, x, z: float(a[int(np.clip(round(z / STEP), 0, N - 1)), int(np.clip(round(x / STEP), 0, N - 1))]); rng = np.random.default_rng(77)
    free = lambda x, z: field("away", x, z) > 3 and field("road", x, z) > 5
    for p in CREEKS:
        q = curve(p, 4.0); X = q.copy()                              # the bed's middle on the map: the land was bent by `warp`
        for _ in range(12): X = X * .4 + .6 * (q - np.array([(at(L["warp"][0], *e), at(L["warp"][1], *e)) for e in X]))
        T = np.gradient(X, axis=0); T /= np.linalg.norm(T, axis=1, keepdims=True); S = np.stack([-T[:, 1], T[:, 0]], 1)
        for sg in (-1, 1):
            off = np.array([at(L["wander"], *e) + sg * (3.0 * at(L["wide"], *e) + 3.5 + .9 * math.sin(i * .37 + sg)) for i, e in enumerate(X)]); off = np.where(sg * off < 5.0, sg * 5.0, off); line = X + S * off[:, None]
            GW.tongue(m, line[1:-1] - SIZE / 2, G, free=free)
    P = []                                                           # the bars: long tongues that point down to the Barrage, in the dry reaches
    for _ in range(6000):
        x, z = rng.uniform(20, 880), rng.uniform(20, 850)
        if at(L["dry"], x, z) < .55 or field("away", *W(x, z)) < 14 or at(L["road"], x, z) < 14 or any(math.hypot(x - a, (z - b) * .6) < 26 for a, b in P): continue
        P.append((x, z)); h = rng.uniform(16, 34); a = rng.normal(.1, .3); b = rng.uniform(-.25, .25); u = np.linspace(-1, 1, 15); line = np.stack([x + h * (u * math.sin(a) + b * u * u), z + h * u * math.cos(a)], 1); w = rng.uniform(1.0, 1.9)
        GW.tongue(m, line - SIZE / 2, G, lambda f: w * math.sin(math.pi * min(1, .04 + f * .92)) ** .6, free)


def crumbs(m, x, z, r, n, size=(.1, .4)):
    """Loose lumps that lie on the ground: four sided, cut off on top, low enough to walk over."""
    for _ in range(n):
        a, d = m.rng.uniform(0, 6.28), r * math.sqrt(m.rng.uniform(.2, 1)); X, Z = x + d * math.cos(a), z + d * math.sin(a); w, y = m.rng.uniform(*size), G(X, Z); h = min(.22, w * m.rng.uniform(.4, .7)); t = m.rng.uniform(0, 1.6) + np.arange(4) * math.tau / 4 + m.rng.uniform(-.3, .3, 4)
        A = [(X + w * .6 * math.cos(k), y - .03, Z + w * .6 * math.sin(k)) for k in t]; k_ = m.rng.uniform(.5, .8); C = [(X + (p[0] - X) * k_, y + h * m.rng.uniform(.8, 1.1), Z + (p[2] - Z) * k_) for p in A]
        for i in range(4): j = (i + 1) % 4; m.face([A[i], A[j], C[j], C[i]], (A[i][0] + A[j][0] - 2 * X, .2, A[i][2] + A[j][2] - 2 * Z), style="clean", near=True)
        m.face(C, (0, 1, 0), near=True)


def drift(m, x, z, rx, rz, h, yaw, mat="silt", near=True):
    """A drift that follows the ground under it."""
    rep = 8; sides, rings = 11, 3; ph = m.rng.uniform(0, 6.28, 2); P, U, I = [], [], []; c, s_ = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    for i in range(rings + 1):
        f = i / rings
        for j in range(sides):
            a = j * math.tau / sides; e = 1 + .16 * math.sin(2 * a + ph[0]) + .1 * math.sin(3 * a + ph[1]); u, v = rx * f * e * math.cos(a), rz * f * e * math.sin(a); X, Z = x + u * c + v * s_, z - u * s_ + v * c; P.append((X, G(X, Z) + h * (1 - f * f) ** 1.7 - .03 * (i == rings), Z)); U.append((X / rep, -Z / rep))
    P = np.array(P); n = np.zeros_like(P)
    for i in range(rings):
        for j in range(sides):
            a, b = i * sides + j, i * sides + (j + 1) % sides
            for t in ((a, b, b + sides), (a, b + sides, a + sides)):
                k = np.cross(P[t[1]] - P[t[0]], P[t[2]] - P[t[0]])
                if k[1] < 0: t, k = t[::-1], -k
                if np.linalg.norm(k) > 1e-9: I += t; n[list(t)] += k
    n += (0, 1e-6, 0); n[-sides:] = 0, 1, 0                         # upright at the rim, so that the shine of the wet land goes on over it
    m.raw(P, n / np.linalg.norm(n, axis=1, keepdims=True), U, I, mat, near)


def links(m, path, size=.62, r=.065):
    """A stud chain along a line in the air: every other link stands on its edge."""
    P = np.asarray(path, float); d = np.r_[0, np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))]; n = int(d[-1] / (size * .72)); at = lambda u: np.array([np.interp(u, d, P[:, k]) for k in range(3)])
    for i in range(n):
        c = at((i + .5) * d[-1] / n); t = unit(at((i + .5) * d[-1] / n + .1) - at((i + .5) * d[-1] / n - .1)); a = unit(np.cross(t, (0, 1, 0))); b = np.cross(t, a); w = a if i % 2 else b
        m.tube([c + t * size / 2 * u + w * size * .3 * v for u, v in ((-1, -.45), (-1, .45), (-.62, 1), (.62, 1), (1, .45), (1, -.45), (.62, -1), (-.62, -1))], r, 3, "steel", closed=True)


def ruts(m, line):
    """Two wheel tracks that the tide has not quite taken."""
    q = curve(line, 2.0); GW.track(m, np.asarray(q, float) - SIZE / 2, G)


def extras(s, m):
    """Everything that is more than a box with a look."""
    import growth, relics; relics.extras(s, m); growth.extras(s, m)
    GW.soft_textures(GAME / "assets/textures/env"); GW.soft_look(m); FAR.dam(m); FAR.edges(m); FAR.bank(m); draw_lines(m); roads(m); tongues(m)
    for w in wrecks().values(): w.draw(m)
    for q in s.turned:
        if q.get("tilted"): x, z, f = q["own"]; m.push(x, f, z, q["yaw"]); tilted_look(m, None, None, q); m.pop()
    big = wrecks()["giant"]; p = big.hawse; q = [big.world((u, 0, v)) for u, v in ((9.2, 49), (11.0, 52), (9.0, 55), (10.6, 58), (7.6, 61.4))]; line = []      # its anchor chain, still out: it falls, lies in a heap, and goes on over the sand
    for k in np.linspace(0, 1, 14): e = p + (q[0] - p) * k; line.append((e[0], max(G(e[0], e[2]) + .09, p[1] + (G(q[0][0], q[0][2]) - p[1]) * (1 - (1 - k) ** 2.6)), e[2]))
    for a, b in zip(q, q[1:]): line += [(x, G(x, z) + .08, z) for x, z in (np.array(a)[[0, 2]] + (np.array(b) - a)[[0, 2]] * k for k in (.25, .5, .75, 1))]
    links(m, line, .86, .085)
    for i, c in enumerate(CABLES): drape(m, [W(*p) for p in c], .24 if i < 3 else .16)
    rng = np.random.default_rng(31)
    for q in s.turned:                                               # sand against the lee of things, weed and crumbs round them
        if q["name"] not in ("clump", "caisson", "sheetpile", "headwall", "lump", "cube", "stump", "dolphin", "boiler", "block_low", "block_high") and not q.get("tilted") or q["size"][1] < .5 and not q.get("tilted"): continue
        x, z = (q["at"][0], q["at"][2]) if not q.get("tilted") else q["own"][:2]; w, _, d = q["size"]; r = max(w, d) / 2; g = G(x, z)
        if q["name"] in ("lump", "cube", "boiler", "dolphin") or q.get("tilted"):
            if rng.uniform() < .8 and r > .95:
                a = np.radians(q["yaw"])
                for _ in range(int(rng.integers(0, 3))):               # clumps, not a hedge
                    sg = rng.choice((-1, 1)); L = rng.uniform(.6, 1.3); u = rng.uniform(-w / 2, w / 2 - L); side = lambda v: (x + v * math.cos(a) + sg * d / 2 * math.sin(a), z - v * math.sin(a) + sg * d / 2 * math.cos(a)); A, B = side(u), side(u + L); m.weed(A, B, (sg * math.sin(a), sg * math.cos(a)), min(G(*A), G(*B)), .24, 4)
        if rng.uniform() < .07 and r > .9: crumbs(m, x, z, r + 2.2, 5)
    for q in s.props:                                                # the props sit in the same sand: a drift on the lee side, weed at the foot
        name = Path(q["model"]).stem; w, d, _, high = extent(name); x, _, z = q["at"]; b = boxes(name)
        if not b or name.startswith("trace") or w < .7: continue
        if max(w, d) < 1.5 and rng.uniform() < .4: continue
        a = math.radians(q["yaw"]); c_, n_ = math.cos(a), math.sin(a); sg = 1 if c_ > 0 else -1; L = max(w, d)
        if abs(c_) > .5: hx, hz, lx = x + sg * (d + .35) * n_, z + sg * (d + .35) * c_, w
        else: sg = -1 if n_ > 0 else 1; hx, hz, lx = x + sg * (w + .35) * c_, z - sg * (w + .35) * n_, d
        if high > .9 and name not in ("prop_wave_breaker", "prop_anchor"):
            for sd in (-1, 1):
                if rng.uniform() < .5: continue
                e = rng.uniform(.5, .95) * w; u = rng.uniform(-w, w - e); f = lambda v: (x + v * c_ + sd * d * .96 * n_, z - v * n_ + sd * d * .96 * c_); A, B = f(u), f(u + e); m.weed(A, B, (sd * n_, sd * c_), min(G(*A), G(*B)), .26, 4)
    for line in s.ruts: ruts(m, line)
    for i, (x, z) in enumerate(s.spoil):                             # what was dug out beside the pipe run
        if i % 2 == 0 and i not in (8, 18): X, Z = W(x + 1.5, z - 3.2); drift(m, X, Z, rng.uniform(2.6, 3.8), rng.uniform(1.0, 1.5), rng.uniform(.32, .42), rng.uniform(-14, 14) - 14, "drift", False); crumbs(m, X, Z, 2, 2)
    m.limit = 0; m.growth = [q for i, q in enumerate(m.growth) if i % 9 == 4 and (i % 2 or q[3] > .5)]; m.worn, new = m.worn[::2], m.worn[1::2]      # weed grows by itself only at some feet: the budget goes to the wrecks
    m.wear = 0                                                       # every other block has plain edges, for the same reason
    for at, _, (lo, hi, c, base, style, gone, near) in new: m.stack.append(at); m.box(lo, hi, c, "concrete", base, style, "".join(k for k, v in dict(w=(0, 0), e=(0, 1), b=(1, 0), t=(1, 1), n=(2, 0), s=(2, 1)).items() if v in gone), near); m.stack.pop()
    m.wear = 1.0
    for sd, secs in edges().items():                                  # where the side walls are down: lumps in front
        for z0, z1, y0, y1, low in secs:
            if low:
                for z in np.arange(z0 + 2, z1, 3.6): x = sd * (439.2 - rng.uniform(0, .5)); m.push(x, G(x, z), z, rng.uniform(0, 360)); lump(m, rng.uniform(.7, 1.3), rng.uniform(.6, 1.1), int(rng.integers(1e9)), sides=7); m.pop()


# --- Checks: python flats.py check ------------------------------------------------------------------------------------------
def tide(t):
    e = lambda x: x * x * (3 - 2 * x)
    return 2 - 11 * e(t / 4) if t < 4 else -9 if t < 13 else -9 + 16 * e((t - 13) / 12)


def check():
    """Walks the land with everything that stands on it, on every second point of the height grid (1.76 m)."""
    import heapq
    from scipy.ndimage import distance_transform_edt
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import dijkstra
    global write_land
    keep, write_land = write_land, lambda: None; s = layout(); write_land = keep; L = land(); h = L["h"]; ok = True
    def say(good, *a):
        nonlocal ok
        ok &= bool(good); print("ok  " if good else "BAD ", *a)
    # solids on the fine grid: what stops a walker (over .4 and under 1.6 m), and what gives cover (1.1 m and more)
    stop, hide, g = np.zeros((N, N), bool), np.zeros((N, N), bool), np.linspace(-450, 450, N); wrong = []
    def put(x0, x1, z0, z1, y0, y1, yaw=0, c=None, kind="", name=""):
        r = .35 if name not in ("edge", "dam", "bank") else 0; cx, cz = (x0 + x1) / 2, (z0 + z1) / 2; hw, hd = (x1 - x0) / 2, (z1 - z0) / 2; R = math.hypot(hw, hd) + r + 1; i = slice(*np.searchsorted(g, (cz - R, cz + R))); j = slice(*np.searchsorted(g, (cx - R, cx + R)))
        if not (g[i].size and g[j].size): return
        X, Z = np.meshgrid(g[j] - cx, g[i] - cz); a = math.radians(yaw); u, v = X * math.cos(a) - Z * math.sin(a), X * math.sin(a) + Z * math.cos(a); m = (np.abs(u) < hw + r) & (np.abs(v) < hd + r); G_ = h[i, j]
        stop[i, j] |= m & (y1 > G_ + .4) & (y0 < G_ + 1.6); hide[i, j] |= m & (y1 > G_ + 1.05) & (y0 < G_ + .5) & (kind != "thin")
        if name not in ("wreck", "rib", "slab_part", "canopy_slab", "dam", "dam_sill", "landing") and not (name == "prop" and max(x1 - x0, z1 - z0) < 1):
            t = y1 - G(cx, cz)
            if .45 < t < .6 or 2.2 < t < 2.4: wrong.append((name, round(t, 2), round(cx), round(cz)))
    for q in s.solids: put(q["lo"][0], q["hi"][0], q["lo"][2], q["hi"][2], q["lo"][1], q["hi"][1], 0, kind=q["kind"], name=q["name"])
    for q in s.turned: (x, y, z), (w, t, d) = q["at"], q["size"]; put(x - w / 2, x + w / 2, z - d / 2, z + d / 2, y, y + t, q["yaw"], kind=q["kind"], name=q["name"])
    say(len(wrong) < 12, len(wrong), "pieces with a height that misleads (.45 to .6, 2.2 to 2.4)", wrong[:6])
    # the ground itself
    for k, (x, z, y) in SITES.items(): inside = outside(*np.meshgrid(g + 450, g + 450), k, 3.9) <= 0; say(np.abs(h[inside] - y).max() < 1e-6, k, "level at", y, "| solids inside:", int((stop & (outside(*np.meshgrid(g + 450, g + 450), k, 1) <= 0)).sum()))
    st = np.maximum(np.abs(np.diff(h, axis=0))[:, :-1], np.abs(np.diff(h, axis=1))[:-1]); road = L["road"][:-1, :-1]; print("     steepest step in .88 m: roads", st[road < 3].max().round(2), " round sites", st[(L["away"] > -4)[:-1, :-1] & (L["away"] < 12)[:-1, :-1]].max().round(2), " anywhere", st.max().round(2)); say(st[road < 3].max() < .2, "machines can use the roads"); say(st.max() < .5, "nothing too steep to walk")
    say(stop[(L["road"] < 2.4) & (L["away"] > 0)].mean() < .002, "roads free of solids")
    hit = [w for w in ((q, float(convoy_way(*footprint(q)).min())) for q in s.turned if q["at"][1] + q["size"][1] / 2 > G(q["at"][0], q["at"][2]) - .2) if w[1] < 1.6]; say(not hit, "the convoys' ways free of solids", *[(q["name"], [round(v) for v in q["at"]], round(d, 1)) for q, d in hit[:6]])
    # walking
    k = 2; H, S = h[::k, ::k], stop[::k, ::k]; n = len(H); step = STEP * k; idx = np.arange(n * n).reshape(n, n); r, c, w = [], [], []; free = ~S
    for di, dj in ((1, 0), (0, 1), (1, 1), (1, -1), (2, 1), (1, 2), (2, -1), (1, -2)):
        a = idx[:n - di, max(0, -dj):n - max(0, dj)]; b = idx[di:, max(0, dj):n + min(0, dj)]; a, b = a.ravel(), b.ravel(); D_ = math.hypot(di, dj) * step; up = np.abs(H.ravel()[a] - H.ravel()[b]); q = free.ravel()[a] & free.ravel()[b] & (up / D_ < .8); t = np.hypot(D_, up)[q] / 4.4
        r += [a[q], b[q]]; c += [b[q], a[q]]; w += [t, t]
    M = coo_matrix((np.concatenate(w), (np.concatenate(r), np.concatenate(c))), shape=(n * n, n * n)).tocsr()
    fi = np.argwhere(free)
    def node(x, z): p = ((z + 450) / step, (x + 450) / step); q = fi[np.abs(fi - p).sum(1).argmin()]; return int(idx[tuple(q)])
    keys = list(SITES); at = [node(*W(*SITES[q][:2])) for q in keys]; D_ = dijkstra(M, indices=at); names = [q[:9].ljust(9) for q in keys]; print("     seconds from site to site; to the skips; to the bells")
    for i, q in enumerate(names): print("    ", q, [int(round(D_[i][e])) if np.isfinite(D_[i][e]) else None for e in at], [round(D_[i][node(*W(*e))]) for e in SKIPS], [round(D_[i][node(*W(*e))]) for e in BELLS])
    plan = dict(marigold=65, pumphouse=74, ponds=73, cable_halls=111, keelyard=127, outfall=162)
    far = D_[0]; reach = np.isfinite(far) & free.ravel(); say(all(np.isfinite(D_[0][e]) for e in at + [node(*W(*e)) for e in SKIPS + BELLS]), "every site, skip and bell can be walked to at low water"); inner = np.zeros((n, n), bool); e = int(12 / step); inner[e:-int(18 / step), e:-e] = True; say((free & inner).ravel()[~reach].sum() / (free & inner).sum() < .004, f"{(free & inner).ravel()[~reach].sum()} of {(free & inner).sum()} open places are shut in")
    for l in s.loots + [dict(label=e["name"], at=e["at"]) for e in s.exits] + [dict(label=t["item"], at=t["at"]) for t in s.things] + [dict(label=p["id"], at=p["at"]) for p in s.posts if p["kind"] != "Lark"]:
        q = node(l["at"][0], l["at"][2]); i, j = divmod(q, n); gap = math.hypot(i * step - 450 - l["at"][2], j * step - 450 - l["at"][0])
        if not np.isfinite(far[q]) or gap > 2.6: say(False, "can't get at", l["label"], [round(v, 1) for v in l["at"]], round(gap, 1))
    # the last call home: the latest minute to start from each site and still wade in no deeper than .7 m
    ts = np.linspace(13, 25, 2401); lv = np.array([tide(t) for t in ts]); mm = lambda t: f"{int(t)}:{int(t * 60) % 60:02d}"; ip, ix, da = M.indptr, M.indices, M.data / 60; fl = np.interp(H.ravel() + .7, lv, ts, right=25)
    for name, sp in (("light", 1.0), ("30 kg", .88)):
        T = np.zeros(n * n); T[at[0]] = fl[at[0]]; Q = [(-T[at[0]], at[0])]
        while Q:
            l, a = heapq.heappop(Q); l = -l
            if l < T[a]: continue
            for e in range(ip[a], ip[a + 1]):
                b = ix[e]; v = min(l - da[e] / sp, fl[b])
                if v > T[b] + 1e-6: T[b] = v; heapq.heappush(Q, (-v, b))
        print("     last call home,", name, {q: mm(T[e]) for q, e in zip(keys, at)})
    # cover
    hide |= shelter(); d = distance_transform_edt(~hide) * STEP; off = (L["away"] > 4) & (np.abs(np.meshgrid(g, g)[0]) < 436) & (np.abs(np.meshgrid(g, g)[1] + 8) < 430); i = np.unravel_index(np.where(off, d, 0).argmax(), d.shape); print(f"     to the nearest cover: median {np.median(d[off]):.0f} m, 95% within {np.percentile(d[off], 95):.0f} m, farthest {d[i]:.0f} m at plan {g[i[1]] + 450:.0f}, {g[i[0]] + 450:.0f}"); say(np.percentile(d[off], 95) < 22, "no crossing is bare")
    print("     dry at", {t: f"{(h > tide(t)).mean():.0%}" for t in (2, 3, 13, 16.4, 18.5, 21, 24)}, "| posts", len(s.posts), "loot", len(s.loots), "solids", len(s.solids) + len(s.turned))
    print("all well" if ok else "SOMETHING IS WRONG"); return ok


if __name__ == "__main__":
    sys.modules["flats"] = sys.modules["__main__"]                    # far.py asks for this module by its name
    if sys.argv[1:] == ["check"]: sys.exit(not check())
    L = write_land(); print("height", L["h"].min().round(2), L["h"].max().round(2), "steepest", L["slope"].max().round(2), "over .4:", f"{(L['slope'] > .4).mean():.2%}")
