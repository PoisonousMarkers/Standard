"""What grows and lies on the open flats by itself: plants by their height above the tide, mussel beds, rocks and boulders.

layout() sets the boulders: props of plants.py with solids, in groups with stones round them. extras() writes assets/sites/flats.plants, where
every tussock stands (format in src/FlatsGrowth.h; src/FlatsGrowth.cpp draws them). Both ask flats.land() for the ground, so after a
change of it a rebuild is enough. Low to high: eelgrass and wrack where water stays; mussels on the lower banks; glasswort, then cord
grass on mud; sea purslane along the rims of the creeks and sea lavender behind it; marram on dry sand; reeds only at fresh water.
"""
import math, struct, sys
from functools import lru_cache
import numpy as np
from scipy.ndimage import distance_transform_edt, gaussian_filter, map_coordinates
from place import GAME

M = sys.modules.get("__main__"); F = M if hasattr(M, "land") and hasattr(M, "write_land") else sys.modules.get("flats")
if F is None: import flats as F
smooth = lambda x, a=0.0, b=1.0: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
hump = lambda x, a, b, c, d: smooth(x, a, b) * (1 - smooth(x, c, d))
#             seen to, level 1, 2 and 3 from (m), sway (rad), lies on the slope
KINDS = dict(cordgrass=(130, 8, 16, 46, .10, 0), marram=(140, 8, 16, 46, .11, 0), reeds=(200, 9, 22, 60, .065, 0), glasswort=(65, 8, 17, 34, .03, 0), purslane=(95, 8, 19, 46, .025, 1), lavender=(60, 8, 17, 34, .08, 0),
             eelgrass=(85, 9, 20, 42, 0, 1), wrack=(60, 9, 20, 34, 0, 1), mussels=(80, 12, 24, 42, 0, 1), cobbles=(80, 9, 24, 44, 0, 1), shells=(30, 9, 19, 26, 0, 1))
FRESH = [(520, 385, 70, 50), (430, 775, 80, 45), (215, 290, 45, 40)]      # the Ponds, the Outfall, the Pumphouse: x, z and half sizes in the plan


@lru_cache(None)
def fields():
    """What the plants go by, on the land's grid. Older ground without the new fields gets plain ones."""
    L = dict(F.land()); h = L["h"]; z = np.zeros_like(h); lay = L["layers"]
    for k in ("bar", "ledge", "bank", "bed", "pool", "fresh", "open"): L.setdefault(k, z)
    L["silt"], L["deep"], L["sand"] = lay[..., 1], lay[..., 2], lay[..., 0]
    g = np.linspace(0, F.SIZE, F.N); X, Z = np.meshgrid(g, g); L["X"], L["Z"] = X, Z
    L["tide"] = h + 2.4 * np.maximum(L["bar"], 0) + 2.0 * L["ledge"]                # how high a plant feels it stands: what lies above its surroundings falls dry sooner
    L["spring"] = np.max([1 - smooth(np.hypot(np.maximum(abs(X - x) - a, 0), np.maximum(abs(Z - q) - b, 0)), 8, 34) for x, q, a, b in FRESH], 0)
    s = gaussian_filter(h, 5); gz, gx = np.gradient(s); L["ebb"] = np.arctan2(-gx, -gz + .02)      # the way the water leaves
    edge = 2.2 * F.noise(200, 7) + 1.1 * F.noise(199, 2.8); L["free"] = smooth(L["away"] + edge, 2.4, 6.5) * smooth(L["road"] + .7 * edge, 4.6, 7.5) * ((L["away"] > 1.2) & (L["road"] > 4.4) & (np.abs(X - 450) < 436) & (Z > 5) & (Z < 868))
    return L


def habitats():
    """For each kind: how well it does, 0..1, on the grid."""
    L = fields(); n = F.noise; t, h, deep, silt, slope = L["tide"], L["h"], L["deep"], L["silt"], L["slope"]; dry = np.maximum(L["bar"], .8 * L["dry"]); wet = np.maximum(deep, L["pool"]); rag = .16 * n(201, 5) + .10 * n(202, 2.6); land = 1 - smooth(wet, .12, .4); out = {}
    mud = np.clip(np.maximum(silt * .9, L["ledge"]), 0, 1); rim = np.exp(-((slope - .17) / .09) ** 2) * (1 - L["bed"]) * smooth(gaussian_filter(L["bank"], 3), .06, .3)      # where a bank begins to fall
    out["marram"] = smooth(dry + .35 * n(203, 18) + rag, .62, .86) * smooth(t, -6.5, 0) * (1 - smooth(silt, .45, .8)) * land * (.55 + .45 * smooth(n(204, 7), -.3, .4))
    meadow = n(205, 46) + .45 * n(206, 15) + rag * 1.5
    out["cordgrass"] = smooth(meadow + .75 * (mud - .5) + .45 * L["ledge"] + .3 * L["fresh"] - .5 * dry, .34, .52) * hump(t, -6.4, -4.2, 2.6, 4.5) * land * (1 - smooth(slope, .42, .6))
    out["glasswort"] = smooth(n(207, 30) + .4 * n(208, 9) + rag * 1.6 + .6 * (mud - .4) - .5 * out["cordgrass"] - .4 * dry, .36, .62) * hump(t, -7.2, -5.0, 1.6, 3.4) * land
    out["purslane"] = smooth(1.1 * rim + .45 * n(209, 20) + rag + .25 * L["ledge"], .50, .74) * smooth(t, -2.6, -.6) * land * (1 - smooth(dry, .5, .8)) * (1 - smooth(slope, .36, .5))
    out["lavender"] = smooth(n(210, 34) + .4 * n(211, 10) + rag + .3 * L["ledge"] - .3 * dry, .30, .55) * smooth(t, -.8, .8) * land * (1 - .5 * out["cordgrass"])
    out["reeds"] = np.maximum(smooth(n(212, 17) + rag * 1.4 + .9 * L["spring"] + .5 * L["fresh"], 1.02, 1.20) * (L["spring"] > .02), smooth(n(212, 17) + rag * 1.4 - .02 * (L["Z"] - 12), .42, .60) * (L["Z"] < 45)) * (1 - smooth(dry, .35, .6)) * (1 - smooth(slope, .3, .45)) * smooth(L["away"], 2.5, 4) * smooth(L["road"], 6, 9)
    out["eelgrass"] = smooth(1.2 * hump(wet, .10, .35, .8, 1.05) + .55 * n(213, 26) + rag * 1.5, .78, 1.0) * (1 - smooth(h, -1.6, .2)) * (1 - smooth(slope, .07, .13))
    line = np.abs((h + .09 * n(214, 8) + .05 * n(215, 3)) / 1.24 % 1 - .5)                              # strand lines: where a tide stood longest it left what it carried
    out["wrack"] = np.maximum(smooth(.055 - line, 0, .03) * smooth(n(216, 24) + rag, .05, .35), .55 * smooth(.5 * L["fresh"] + .5 * n(217, 14) + rag, .42, .62)) * (1 - smooth(h, 3, 5)) * (1 - smooth(deep, .5, .8))
    out["mussels"] = smooth(.9 * L["bank"] * (1 - L["bed"] * .5) + .5 * n(218, 19) + rag * 1.4 + .25 * L["fresh"], 1.0, 1.25) * (1 - smooth(h, -3.4, -1.2)) * (1 - smooth(slope, .5, .7))
    out["cobbles"] = smooth(hump(L["bar"], .06, .18, .30, .48) * .8 + .55 * n(219, 16) + rag * 1.4 + .35 * L["bank"], .66, .92) * (1 - smooth(deep, .6, .9))
    out["shells"] = np.maximum(smooth(L["bar"] + .3 * n(220, 12) + rag, .72, .95) * .8, .5 * smooth(.05 - line, 0, .03) * smooth(n(221, 18), .1, .4))
    bare = dict(wrack=.35, mussels=.2, shells=.5, cobbles=.5)       # what still grows and lies in the place the map is measured by (F.STAGE): sand and water, hardly more
    return {k: v * L["free"] * (1 - .75 * smooth(L["open"], .4, .7)) * (1 - (1 - bare.get(k, .02)) * L["stage"]) for k, v in out.items()}


#            metres between them, the lowest share that still grows, size
SPACING = dict(cordgrass=(.74, .9, 1.0), marram=(.86, .85, 1.0), reeds=(.78, .9, 1.0), glasswort=(.95, .85, 1.0), purslane=(.86, .9, 1.0), lavender=(.85, .75, 1.0), eelgrass=(1.05, .85, 1.0), wrack=(1.05, .7, 1.0), mussels=(.62, .9, 1.0), cobbles=(1.7, .7, 1.0), shells=(2.0, .7, 1.0))


def look_up(a, x, z): return map_coordinates(a, [z / F.STEP, x / F.STEP], order=1, mode="nearest")


@lru_cache(None)
def _tight(): return 2700


def blocked(s, grow=.10):
    """Cells of a third of a metre that something stands in."""
    n = _tight(); m = np.zeros((n, n), bool); q = n / F.SIZE
    def mark(x, z, w, d, yaw):
        a = math.radians(yaw); c, e = math.cos(a), math.sin(a); r = math.hypot(w, d) / 2 + .5; i0, i1 = int((x - r + 450) * q), int((x + r + 450) * q) + 1; j0, j1 = int((z - r + 450) * q), int((z + r + 450) * q) + 1; i0, j0 = max(i0, 0), max(j0, 0)
        if i1 <= i0 or j1 <= j0: return
        X, Z = np.meshgrid((np.arange(i0, min(i1, n)) + .5) / q - 450 - x, (np.arange(j0, min(j1, n)) + .5) / q - 450 - z); m[j0:min(j1, n), i0:min(i1, n)] |= (np.abs(X * c - Z * e) < w / 2 + grow) & (np.abs(X * e + Z * c) < d / 2 + grow)
    for q_ in s.solids:
        (a, y0, b), (c, y1, d) = q_["lo"], q_["hi"]
        if q_["name"] in ("edge", "bank", "dam") or y0 > F.G((a + c) / 2, (b + d) / 2) + 1.2: continue
        mark((a + c) / 2, (b + d) / 2, c - a, d - b, 0)
    for q_ in s.turned:
        (x, y, z), (w, t, d) = q_["at"], q_["size"]
        if y < F.G(x, z) + 1.2: mark(x, z, w, d, q_["yaw"])
    for x, z in F.SKIPS: mark(*F.W(x, z), 7, 8, 0)
    for x, z in F.BELLS: a, b = F.W(x, z); mark(a + 4, b, 15, 9, 0)
    for q_ in s.loots + s.things: mark(q_["at"][0], q_["at"][2], 1.8, 1.8, 0)
    return m


def grown(s):
    """All of them: kind -> array of (x, z in the plan, yaw, scale, tone, variant)."""
    L = fields(); H = habitats(); full = blocked(s); near = distance_transform_edt(~full) * F.SIZE / _tight(); out = {}; free = lambda x, z: ~full[np.clip((z * 3).astype(int), 0, _tight() - 1), np.clip((x * 3).astype(int), 0, _tight() - 1)]
    for i, (k, (gap, _, size)) in enumerate(SPACING.items()):
        g = np.random.default_rng(700 + i); n = int(F.SIZE / gap); X, Z = np.meshgrid(np.arange(n) + .5, np.arange(n) + .5); x, z = ((X + g.uniform(-.46, .46, X.shape)) * gap).ravel(), ((Z + g.uniform(-.46, .46, X.shape)) * gap).ravel(); p = look_up(H[k], x, z)
        if k == "wrack": d = near[np.clip((z * 3).astype(int), 0, _tight() - 1), np.clip((x * 3).astype(int), 0, _tight() - 1)]; p = np.maximum(p, .60 * (d > 0) * smooth(1.5 - d, 0, 1) * (look_up(L["h"], x, z) < 2.5) * (look_up(L["away"], x, z) > 1) * look_up(L["free"], x, z))      # it gathers at the foot of whatever stands in the way
        keep = (g.uniform(size=len(p)) < p ** .8) & (p > .06); x, z, p = x[keep], z[keep], p[keep]; keep = free(x, z); x, z, p = x[keep], z[keep], p[keep]; m = len(x)
        yaw = g.uniform(0, math.tau, m); big = size * (.62 + .40 * p) * g.uniform(.80, 1.22, m)
        if k == "mussels":                                           # beds, not single clumps: they touch in the middle and break up at the rim
            b = look_up(F.noise(241, 2.6) + .45 * F.noise(242, 1.1), x, z) + .9 * (p - .75); keep = b > .15 + g.normal(0, .10, m); rim = smooth(b, .1, .9); big = (.42 + 1.15 * rim) * g.uniform(.72, 1.25, m); keep |= g.uniform(size=m) < .05
            x, z, p, yaw, big = x[keep], z[keep], p[keep], yaw[keep], np.where(b > .15, big, .4)[keep]; m = len(x)
        if k == "eelgrass": yaw = look_up(np.unwrap(L["ebb"]), x, z) * 0 + L["ebb"][np.clip((z / F.STEP).astype(int), 0, F.N - 1), np.clip((x / F.STEP).astype(int), 0, F.N - 1)] + g.normal(0, .22, m)
        if k == "reeds": yaw = g.normal(0, .35, m)
        out[k] = np.stack([x, z, yaw, big, np.clip(.5 + .30 * look_up(F.noise(231 + i, 11), x, z) + g.normal(0, .16, m), 0, 1), g.integers(0, 3, m)], 1)
    for q in getattr(s, "boulders", []):                             # round the boulders: cobble in their lee, wrack and mussels at their feet
        x, z, r, big, seed = q; g = np.random.default_rng(seed); low = F.field("h", x, z)
        for k, many, r0, r1, sz in (("cobbles", 5 if big else 2, .9, 2.0, 1.0), ("wrack", 9 if big else 3, .95, 1.5, 1.1), ("mussels", 4 if big and low < -1.5 else 0, .95, 1.3, .9), ("shells", 2, 1.0, 2.0, 1.0)):
            a = g.uniform(0, math.tau, many); d = r * g.uniform(r0, r1, many) + .25; X, Z = x + 450 + d * np.cos(a), z + 450 + d * np.sin(a); keep = free(X, Z) & (look_up(L["free"], X, Z) > .5)
            out[k] = np.vstack([out[k], np.stack([X, Z, g.uniform(0, math.tau, many), sz * g.uniform(.75, 1.2, many), g.uniform(.2, .8, many), g.integers(0, 3, many)], 1)[keep]])
    settled(out, L["h"]); return out


WIDE = dict(eelgrass=.9, wrack=.3, mussels=.45, cobbles=1.15, shells=1.1, purslane=.5)      # m from the middle to the rim, for what lies


def settled(plants, h, most=.06):
    """What lies is one flat piece. Over a dip or on the rim of a creek it gets smaller until no part of it hangs more than `most` over the land, or goes."""
    k_ = .45                                                        # as in FlatsGrowth.cpp, which leans it
    for k, wide in WIDE.items():
        p = plants[k]; x, z = p[:, 0], p[:, 1]; y = look_up(h, x, z); gx, gz = (look_up(h, x + k_, z) - look_up(h, x - k_, z)) / 2 / k_, (look_up(h, x, z + k_) - look_up(h, x, z - k_)) / 2 / k_
        for _ in range(4):
            r = wide * p[:, 3]; over = np.max([y + (gx * math.cos(a) + gz * math.sin(a)) * r - look_up(h, x + r * math.cos(a), z + r * math.sin(a)) for a in np.arange(12) * math.tau / 12], 0); p[:, 3] *= np.where(over > most, np.clip(most / np.maximum(over, 1e-6), .5, .95), 1)
        plants[k] = p[(over <= most * 1.3) & (p[:, 3] > .3)]


def write(plants, name="flats"):
    b = bytearray(b"WLPL" + struct.pack("<II", 2, len(KINDS)))
    for k, (*f, lies) in KINDS.items(): b += struct.pack("<16s5fII", k.encode(), *f, lies, len(plants[k]))
    for k in KINDS:
        p = plants[k]; r = np.zeros(len(p), dtype=[("x", "<u2"), ("z", "<u2"), ("yaw", "u1"), ("scale", "u1"), ("tone", "u1"), ("variant", "u1")])
        r["x"], r["z"] = np.round(np.clip(p[:, 0] / F.SIZE, 0, 1) * 65535), np.round(np.clip(p[:, 1] / F.SIZE, 0, 1) * 65535); r["yaw"] = np.floor(p[:, 2] / math.tau % 1 * 256); r["scale"] = np.clip(np.round(p[:, 3] * 100), 1, 255); r["tone"] = np.round(p[:, 4] * 255); r["variant"] = p[:, 5]; b += r.tobytes()
    (GAME / f"assets/sites/{name}.plants").write_bytes(bytes(b)); return len(b)


# --- Boulders --------------------------------------------------------------------------------------------------------------------
SIZES = dict(a=(3.2, 2.3, 2.5), b=(2.4, 1.9, 1.2), c=(3.4, 1.9, 1.2), d=(1.8, 1.6, 1.2), e=(1.3, 1.0, .38), f=(.9, .7, .34), g=(2.7, 2.5, 2.5), h=(1.7, 1.2, .40))
# What the ice let fall together: model, metres along and across, degrees
GROUPS = [(("a", 0, 0, 0), ("b", 3.4, 1.2, 40), ("e", -2.6, 1.5, 80), ("h", 1.2, 2.6, 10), ("f", 4.6, -.8, 0)), (("c", 0, 0, 0), ("d", 2.9, .9, 60), ("h", -2.7, -.6, 30), ("f", 1.0, -2.1, 0), ("e", 4.4, 2.2, 120)), (("g", 0, 0, 0), ("d", -2.9, .7, 20), ("e", 2.2, 1.4, 45), ("f", .4, 2.4, 0)),
          (("b", 0, 0, 0), ("h", 2.4, -.7, 70), ("f", -1.9, 1.0, 0)), (("d", 0, 0, 0), ("e", 1.8, .9, 30), ("f", 1.1, -1.7, 0), ("h", -2.3, .4, 100)), (("a", 0, 0, 0), ("c", 1.4, 3.3, 12), ("d", -3.4, 1.4, 50), ("e", 3.0, .9, 0), ("f", -1.4, 3.0, 0), ("h", 4.0, 3.6, 60))]


def put_boulder(s, k, x, z, yaw, seed):
    """One of them, let into the ground, its top as high over the ground at its middle as the rules want it."""
    w, d, h = SIZES[k]; a = math.radians(yaw); c, n = math.cos(a), math.sin(a); y = F.G(x, z); s.props.append(dict(model=f"models/env/plant_boulder_{k}.glb", at=[round(x, 3), round(y, 3), round(z, 3)], yaw=round(yaw % 360, 2))); f = F.foot(x, z, w, d, yaw) - .3
    if h > 2: parts = ((.88, 0, 1.75), (.70, 0, h))
    elif h > 1: parts = ((.86, 0, h),)
    elif w > 1: parts = ((.80, 0, h - .04),)
    else: parts = ()
    for q, _, top in parts: s.turn("boulder", "concrete", x, z, w * q, d * q, y + top - f, yaw, f, draw=False)
    s.boulders.append((x, z, max(w, d) / 2, h > 1, seed))


def layout(s):
    """Boulders in groups, on ground of their own: not on roads, ways, level places or what others set down."""
    s.boulders = []; L = fields(); g = np.random.default_rng(88); rows = np.arange(-425, 426, 3.0); X, Z = np.meshgrid(rows, rows); P = np.stack([X.ravel(), Z.ravel()], 1) + g.uniform(-1.2, 1.2, (X.size, 2)); at = lambda k: look_up(L[k], P[:, 0] + 450, P[:, 1] + 450)
    ok = F.allowed(s, P) & (at("road") > 13) & (at("away") > 13) & (at("slope") < .20) & (at("bed") < .05) & (at("deep") < .5) & (at("c") < .2) & (at("open") < .6)
    if "calm" in L: ok &= at("calm") > .85
    D = np.full(len(P), 1e9)
    for q in s.solids:
        if q["name"] not in ("edge", "bank", "dam"): D = np.minimum(D, np.hypot(np.maximum(np.maximum(q["lo"][0] - P[:, 0], P[:, 0] - q["hi"][0]), 0), np.maximum(np.maximum(q["lo"][2] - P[:, 1], P[:, 1] - q["hi"][2]), 0)))
    for q in s.turned: D = np.minimum(D, np.hypot(q["at"][0] - P[:, 0], q["at"][2] - P[:, 1]) - max(q["size"][0], q["size"][2]) / 2)
    for q in s.props + s.things + s.loots: D = np.minimum(D, np.hypot(q["at"][0] - P[:, 0], q["at"][2] - P[:, 1]) - 1.0)
    for q in s.posts:
        for r in [q["at"], *q["route"]]: D = np.minimum(D, np.hypot(r[0] - P[:, 0], r[2] - P[:, 1]) - 4.0)
    ok &= D > 8.5; taste = .5 * F.noise(240, 60) + .5 * hump(L["bar"], .03, .15, .5, .8) + .3 * L["ledge"]; score = look_up(taste, P[:, 0] + 450, P[:, 1] + 450) + g.uniform(0, .35, len(P)); score[~ok] = -9; apart = np.full(len(P), 1e9); n = 0
    while n < 34:
        i = int(np.where(apart > 46, score, -9).argmax())
        if score[i] < -5 or apart[i] <= 46: break
        x, z = P[i]; turn = g.uniform(0, 360); a = math.radians(turn); c, e = math.cos(a), math.sin(a); apart = np.minimum(apart, np.hypot(P[:, 0] - x, P[:, 1] - z)); group = GROUPS[n % len(GROUPS)]
        for k, u, v, yaw in group: put_boulder(s, k, float(x + u * c + v * e), float(z - u * e + v * c), turn + yaw + g.uniform(-12, 12), int(g.integers(1, 1 << 30)))
        n += 1
    from scipy.spatial import cKDTree                                 # lone stones, half sunk, some along the foot of the bars
    ok2 = ok & (D > 4); low = np.flatnonzero(ok2); g.shuffle(low); many = 0; kept = [(x, z) for x, z, *_ in s.boulders]
    for i in low[:2500]:
        if many >= 130: break
        x, z = P[i]
        if look_up(taste, np.array([x + 450]), np.array([z + 450]))[0] < .12 or min(math.hypot(x - a, z - b) for a, b in kept) < 7 + 9 * g.random(): continue
        put_boulder(s, "efh"[int(g.integers(0, 3))], float(x), float(z), g.uniform(0, 360), int(g.integers(1, 1 << 30))); kept.append((x, z)); many += 1
    print(f"  boulders: {n} groups and {many} lone stones"); views(s)


def views(s):
    """Pictures from where somebody stands, at the thickest of some kinds, and by the boulders."""
    H = habitats(); L = fields()
    for k, back in dict(cordgrass=30, marram=30, reeds=9, purslane=5, eelgrass=5, cobbles=5).items():
        a = gaussian_filter(H[k], 6) * (L["away"] > 9); j, i = np.unravel_index(int(a.argmax()), a.shape); x, z = F.W(i * F.STEP, j * F.STEP); y = F.G(x, z)
        for t in np.arange(2.0, 8.3, .5):                            # from a side with nothing in the way
            p = x + back * math.sin(t), z + back * math.cos(t)
            if abs(p[0]) < 430 and -430 < p[1] < 420 and F.field("away", *p) > 2 and F.G(*p) + 1.7 > y + .6: break
        s.shot(f"growth {k}", (p[0], F.G(*p) + 1.65, p[1]), (x, y + (1.3 if k == "reeds" else .3), z), 60, 9)
    for n, (x, z, r, big, _) in enumerate([q for q in s.boulders if q[3]][:9:4]): s.shot(f"growth boulder {n}", (x + 6, F.G(x + 6, z + 5) + 1.7, z + 5), (x, F.G(x, z) + .8, z), 60, 9)


def extras(s, m):
    """The plants are not in the land's model but in a file of their own."""
    p = grown(s); n = write(p); print("  growth: " + ", ".join(f"{len(v)} {k}" for k, v in p.items()) + f"; {n / 1e6:.2f} MB")
