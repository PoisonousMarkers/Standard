"""What people and machines of this world left on the open flats: fallen machines, sensor masts, cable runs, barriers, cargo pods.

The pieces are models of relic_models.py. Here they stand in small scenes, each with something that happened, and quiet ground between.
A scene says roughly where; `settle` looks for the nearest place round there where all of it fits: level enough, off the roads, creeks,
exits and machines' rounds, away from what stands already. So after a change of the ground a rebuild is enough.
"""
import math, sys
from functools import lru_cache
import numpy as np
import props
from kit import unit

M = sys.modules.get("__main__"); F = M if hasattr(M, "land") and hasattr(M, "write_land") else sys.modules.get("flats")
if F is None: import flats as F

props.SOLID += [f"relic_{q}" for q in "walker leg_torn hauler sentry pod pod_open pod_half dish pylon pylon_down barrier shield drone rig wave claw".split() if f"relic_{q}" not in props.SOLID]

# name: where about (plan x, z), turn, how far it may move, and its pieces (model, u, v, yaw) round that place
SCENES = dict(
    walker=(282, 98, 200, 34, [("walker", 0, 0, 0), ("leg_torn", 17, 5, 40), ("scrap", 6, -13, 30), ("scrap", -13, 6, 200)]),                  # the largest there was: it lost a leg, turned, and went down facing the way it came from
    # the drop line: a carrier let go of its pods one after another, each a little lower, and came down behind the last
    drop1=(596, 40, -28, 20, [("pod", 0, 0, 0)]), drop2=(640, 64, -30, 20, [("pod_half", 0, 0, 160), ("scrap", 4.6, 2.2, 0)]), drop3=(684, 90, -32, 20, [("pod_open", 0, 0, 180), ("scrap", 5.5, -4, 100)]), drop4=(727, 118, -26, 20, [("pod", 0, 0, 12)]),
    drop5=(768, 138, -30, 22, [("drone", 0, 0, 0), ("scrap", -7, 5, 60)]),
    relay=(478, 168, 150, 24, [("dish", 0, 0, 0), ("solar", 9, 3, 30), ("barrier", -5.5, -4, 70)]),                                                            # it listened to the bank, and still looks at the ground where the sea was
    lamp=(150, 118, 20, 24, [("mast", 0, 0, 0), ("solar", 6, 4.5, -10)]),                                                                                                                     # the one that is still lit, in the north west, where nothing else is
    # two who held a line toward the Barrage, and what came over it
    stand1=(498, 655, 180, 22, [("shield", 0, 0, 0), ("shield", -4.6, 1.5, 18), ("barrier", 4.7, .4, -12), ("sentry", 1.0, 5.6, 10)]), stand2=(262, 420, 95, 22, [("barrier", 0, 0, 0), ("barrier", 3.9, .8, -20), ("shield", -4.6, .6, 14)]),
    stand3=(640, 250, 200, 22, [("shield", 0, 0, 0), ("barrier", -4, -1.2, 24), ("scrap", 1.5, 3.6, 0)]), stand4=(735, 640, 0, 26, [("barrier", 0, 0, 0), ("barrier", 3.7, -.9, 16), ("barrier", -3.9, -.2, -8)]),
    rig=(70, 520, 60, 30, [("rig", 0, 0, 0), ("scrap", 5.5, 3.5, 40), ("barrier", -6.5, -2, 80)]), rig2=(800, 380, 200, 0, []),
    mule=(505, 470, 25, 24, [("hauler", 0, 0, 0)]), mule2=(332, 270, 250, 26, [("hauler", 0, 0, 0), ("scrap", -5, 2, 0)]), mule3=(600, 790, 100, 28, [("hauler", 0, 0, 0)]),
    chain=(610, 735, 12, 28, [("wave", 0, 0, 0)]), chain2=(60, 770, 70, 30, [("wave", 0, 0, 0), ("scrap", 3, 5, 0)]), chain3=(850, 610, 100, 30, [("wave", 0, 0, 0)]),
    claw=(455, 645, 30, 26, [("claw", 0, 0, 0), ("scrap", 3.5, -3.5, 0)]), claw2=(270, 800, 200, 30, [("claw", 0, 0, 0)]), claw3=(655, 780, 90, 0, []),
    gun=(395, 385, 210, 28, [("sentry", 0, 0, 0), ("scrap", 2.6, 2.8, 80)]), gun2=(190, 745, 330, 28, [("sentry", 0, 0, 0), ("barrier", 4.5, -1, 60)]), gun3=(860, 340, 250, 30, [("sentry", 0, 0, 0)]),
    lost=(55, 160, 80, 28, [("pod_half", 0, 0, 0), ("scrap", -4, 3, 0)]), lost2=(850, 760, 130, 28, [("pod", 0, 0, 0), ("mast_lean", 6.5, 3.5, 40)]), lost3=(150, 600, 20, 28, [("pod_open", 0, 0, 0)]),
    mast2=(560, 690, 80, 26, [("mast_lean", 0, 0, 0), ("barrier", 2, 4.5, 20)]), mast3=(700, 470, 200, 26, [("mast_dead", 0, 0, 0), ("solar", 7, 3, 60)]), mast4=(110, 420, 200, 26, [("mast_dead", 0, 0, 0)]), mast5=(405, 60, 0, 0, []))
SCENES = {k: v for k, v in SCENES.items() if v[4]}
LINE = [(626, 268 + 25.0 * i) for i in range(10)]; PARTED = 5             # the pylons from the Marigold's side toward the Keelyard; one has gone over
R = lambda n: f"relic_{n}"


def lying(name, x, z, yaw):
    """How deep to set a piece: on the middle of its ground, but no foot of it in the air."""
    a = math.radians(yaw); c, s = math.cos(a), math.sin(a); b = [q for q in props.boxes(R(name)) if q[0][1] - q[1][1] / 2 < .3]
    if not b: g = [F.G(x + u, z + v) for u in (-1.5, 0, 1.5) for v in (-1.5, 0, 1.5)]; return min(np.mean(g), min(g) + .10), max(g) - min(g)
    g = []
    for (cx, _, cz), (w, _, d), own in b:
        o = math.radians(own); e, f = math.cos(o), math.sin(o)
        for u in np.linspace(-w / 2, w / 2, 5):
            for v in np.linspace(-d / 2, d / 2, 4): p, q = cx + u * e + v * f, cz - u * f + v * e; g.append(F.G(x + p * c + q * s, z - p * s + q * c))
    y = min(float(np.median(g)), min(g) + .24)
    for _ in range(3):                                               # no height that misleads
        for (cx, cy, cz), (w, h, d), _o in props.boxes(R(name)):
            if max(w, d) < 1: continue
            t = y + cy + h / 2 - F.G(x + cx * c + cz * s, z - cx * s + cz * c); y -= t - .40 if .42 < t < .62 else t - 2.18 if 2.18 < t < 2.42 else 0
    return y, max(g) - min(g)


class Room:
    """Where nothing is yet: the grid of the land, true where a piece may stand."""
    def __init__(r, s):
        g = np.linspace(-450, 450, F.N); X, Z = np.meshgrid(g, g); r.free = F.allowed(s, np.stack([X.ravel(), Z.ravel()], 1)).reshape(F.N, F.N); r.g = g
        for q in s.solids:
            if q["name"] not in ("edge", "bank", "dam"): r.block((q["lo"][0] + q["hi"][0]) / 2, (q["lo"][2] + q["hi"][2]) / 2, q["hi"][0] - q["lo"][0], q["hi"][2] - q["lo"][2], 0, 2.6)
        for q in s.turned: r.block(q["at"][0], q["at"][2], q["size"][0], q["size"][2], q["yaw"], 2.6)
        for q in s.props: r.block(q["at"][0], q["at"][2], 1.6, 1.6, 0, 1.2)
        for p in s.posts:
            if p["kind"] == "Lark": continue
            way = [(q[0], q[2]) for q in (p["route"] or [p["at"]])]; [r.line(a, b, 5.0) for a, b in zip(way, way[1:] + way[:1])]
        for way in F.CABLES: w = [F.W(*p) for p in way]; [r.line(a, b, 1.6) for a, b in zip(w, w[1:])]
        for way in s.ruts: w = [F.W(*p[:2]) for p in way]; [r.line(a, b, 2.4) for a, b in zip(w, w[1:])]
        for q in [e["at"] for e in s.exits] + [e["board"] for e in s.exits] + [l["at"] for l in s.loots] + [t["at"] for t in s.things]: r.block(q[0], q[2], 8, 8, 0, 3)
    def cells(r, x, z, R_): i = slice(*np.searchsorted(r.g, (z - R_, z + R_))); j = slice(*np.searchsorted(r.g, (x - R_, x + R_))); return i, j
    def mask(r, x, z, w, d, yaw, more):
        i, j = r.cells(x, z, math.hypot(w, d) / 2 + more + 1); X, Z = np.meshgrid(r.g[j] - x, r.g[i] - z); a = math.radians(yaw); u, v = X * math.cos(a) - Z * math.sin(a), X * math.sin(a) + Z * math.cos(a); return (i, j), (np.abs(u) < w / 2 + more) & (np.abs(v) < d / 2 + more)
    def block(r, *a): k, m = r.mask(*a); r.free[k] &= ~m
    def line(r, a, b, more): L = math.dist(a, b); r.block((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, L, .1, -math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), more)
    def ok(r, *a): k, m = r.mask(*a); return bool(m.any() and r.free[k][m].all())
    def feet(r, name, x, z, yaw):
        """The outline of a piece as turned rectangles."""
        a = math.radians(yaw); c, s = math.cos(a), math.sin(a); return [(x + q[0] * c + q[2] * s, z - q[0] * s + q[2] * c, e[0], e[2], yaw + own) for q, e, own in props.boxes(R(name))] or [(x, z, 3.0, 3.0, yaw)]
    def fits(r, name, x, z, yaw, more=1.3): return all(r.ok(*f, more) for f in r.feet(name, x, z, yaw))


def settle(r, x, z, turn, far, pieces):
    """The best place near (x, z): [(name, x, z, yaw)], or nothing."""
    best = None
    for rad in np.arange(0, far + .1, 2.0):
        if best and best[0] < rad * .10: break
        for a in np.linspace(0, math.tau, max(1, int(rad * 2.2)), endpoint=False):
            for dt in (0, 25, -25, 60, -60):
                cx, cz, t = x + rad * math.cos(a), z + rad * math.sin(a), math.radians(turn + dt); c, s = math.cos(t), math.sin(t); put = [(n, cx + u * c + v * s, cz - u * s + v * c, turn + dt + yw) for n, u, v, yw in pieces]
                if not all(r.fits(*q) for q in put): continue
                cost = rad * .10 + abs(dt) * .012 + sum(max(0, lying(*q)[1] - .25) * (3 if q[0] != "scrap" else 1) for q in put)
                if best is None or cost < best[0]: best = cost, put
    return best


def stand(s, r, name, x, z, yaw):
    y = lying(name, x, z, yaw)[0]; props.put(s, R(name), x, z, yaw, y); s.relics.append((name, x, y, z, yaw)); [r.block(*f, 1.0) for f in r.feet(name, x, z, yaw)]


def layout(s):
    """Its solids and props."""
    s.relics, s.pylons, s.scars = [], [], []; r = Room(s); where = {}
    for i, (px, pz) in enumerate(LINE):                              # the line first: it has the least choice
        x, z = F.W(px, pz); q = settle(r, x, z, 90, 9, [("pylon_down" if i == PARTED else "pylon", 0, 0, 0)])
        if q is None: s.pylons.append(None); print("  no room for pylon", i); continue
        n, x, z, yaw = q[1][0]; yaw = 90 if i != PARTED else 90 + 35; stand(s, r, n, x, z, yaw); s.pylons.append(s.relics[-1])
    a, b = s.pylons[PARTED - 1], s.pylons[PARTED + 1]
    for q, sg in ((a, 1), (b, -1)):                                  # the two ends of what parted
        if q:
            best = next(((x, z) for d in (7, 8.5, 10, 6) for o in (0, 1.5, -1.5, 3) for x, z in ((q[1] + o, q[3] + sg * d),) if r.fits("cable_end", x, z, -90 * sg, .3)), None)
            if best: stand(s, r, "cable_end", *best, -90 * sg); s.pylons.append(("end", *s.relics[-1][1:], sg, q))
    for key, (px, pz, turn, far, pieces) in SCENES.items():
        x, z = F.W(px, pz); q = settle(r, x, z, turn, far, pieces)
        if q is None: q = settle(r, x, z, turn, far + 12, pieces[:1])   # better the main piece alone than nothing
        if q is None: print("  no room for", key); continue
        for p in q[1]: stand(s, r, *p)
        where[key] = q[1]; o = q[1][0]; short = len(q[1]) < len(pieces); d = math.hypot(o[1] - x, o[2] - z)
        if q[0] > 3.5 or short: print(f"  {key}: {d:.0f} m from its place, cost {q[0]:.1f}{', without its small things' if short else ''}")
    s.where = where
    if "lamp" in where: n, x, z, yaw = where["lamp"][0]; s.lamp(x, F.G(x, z) + 9.0, z, 1.6, 9, down=False, mount="none")
    print("  relics:", len(s.relics), "pieces in", len(where) + 1, "scenes")
    def shot(name, key, back, side, up=1.7, to=1.4, fov=62, i=0):
        if key in where: _, x, z, yaw = where[key][i]; a = math.radians(yaw); c, n = math.cos(a), math.sin(a); e = (x + side * c + back * n, z - side * n + back * c); s.shot(name, (e[0], F.G(*e) + up, e[1]), (x, F.G(x, z) + to, z), fov, 9)
    shot("relic walker", "walker", -19, 8, to=3); shot("relic walker deck", "walker", 14, -9, to=2.4); shot("relic walker near", "walker", -6.5, -1.5, to=1.8); shot("relic walker far", "walker", -70, 75, to=2, fov=50); shot("relic drone", "drop5", 9, 9); shot("relic pod open", "drop3", -8, 3); shot("relic pod", "drop1", 5, 4.5); shot("relic drop line", "drop1", 16, -30, 3.0, 1, 60)
    shot("relic dish", "relay", -11, 4, to=2.4); shot("relic lamp", "lamp", -11, 5, to=4); shot("relic shields", "stand1", 8.5, 3); shot("relic barriers", "stand2", -7, -3); shot("relic rig", "rig", 8, 9, to=2.4); shot("relic mule", "mule", 5, 6, to=.9); shot("relic chain", "chain", 9, 5, to=.6); shot("relic claw", "claw", 5.5, -4); shot("relic gun", "gun", -6, 2.5, to=.9); shot("relic half", "lost", -4, -6)
    p = [q for q in s.pylons[:len(LINE)] if q]; x, z = p[2][1], p[2][3]; s.shot("relic line", (x - 4.5, F.G(x - 4.5, z - 9) + 1.7, z - 9), (p[4][1], F.G(p[4][1], p[4][3]) + 1.8, p[4][3]), 62, 9)
    e = next((q for q in s.pylons if q and q[0] == "end"), None)
    if e: s.shot("relic parted", (e[1] + 3.5, F.G(e[1] + 3.5, e[3] - 2.5) + 1.7, e[3] - 2.5), (e[1], e[2] + .3, e[3] + 2), 62, 9)


# sand that lies against a piece: x, z, half sizes, height, turn, in its own frame. The wind and the ebb come from about its +z
DRIFTS = dict(walker=((-.4, 2.5, 5.4, 1.7, .62, 0), (6.6, 1.9, 2.0, 1.1, .42, -20), (-1.0, -2.3, 3.0, 1.0, .30, 6), (-7.2, -5.9, 2.8, .9, .34, 24), (8.6, -6.4, 1.8, 1.4, .30, 0), (-4.6, 1.2, 1.6, 1.5, .5, 60)), leg_torn=((2.4, .95, 2.8, .9, .40, -6), (5.9, -.3, 2.0, .8, .32, 42), (.2, -.9, 1.3, .7, .3, 0)),
              hauler=((1.6, 0, 1.7, 1.9, .55, 0), (-.4, 1.7, 2.6, .8, .36, 0), (-1.4, -1.6, 1.6, .7, .28, 0), (-3.3, 1.9, .9, .8, .22, 0)), sentry=((0, .95, 1.4, .8, .42, 0), (-.9, .1, .7, 1.0, .3, 0), (.9, .2, .7, 1.0, .3, 0)),
              pod=((0, 1.5, 3.2, 1.0, .58, 0), (2.6, .2, 1.1, 1.7, .5, 0), (-1.0, -1.45, 2.2, .7, .34, 0)), pod_open=((-.2, 1.5, 3.2, .9, .5, 0), (.2, -1.0, 2.2, .8, .40, 4), (-2.8, 0, .9, 1.4, .42, 0)), pod_half=((.8, 1.4, 1.9, .8, .5, 0), (-.6, 0, 1.3, 1.1, .46, 0), (.8, -1.4, 1.8, .7, .36, 0), (2.4, 0, .8, 1.3, .4, 0)),
              mast=((.3, .6, 1.3, 1.0, .26, 0),), mast_dead=((.3, .6, 1.3, 1.0, .26, 0),), mast_lean=((-.4, .4, 1.4, 1.1, .36, 0), (1.0, -.2, .8, 1.0, .2, 0)), dish=((.2, 1.3, 1.9, .8, .46, 0), (-1.3, 0, .7, 1.4, .3, 0)), pylon=((.1, .6, 1.1, .7, .28, 0),), pylon_down=((-1.4, 0, 1.3, 1.1, .34, 0), (.8, .5, 1.6, .6, .26, 0)), cable_end=((-1.6, 0, .9, .5, .18, 0),),
              barrier=((.2, .55, 1.9, .6, .30, 0), (-.8, -.5, 1.0, .4, .18, 0)), shield=((0, -.4, 1.7, .6, .36, 0), (.6, 1.4, .7, .5, .14, 0)), drone=((2.6, 0, 1.6, 1.5, .55, 0), (3.6, 3.7, 1.7, 1.5, .24, 0), (1.9, -2.9, 1.6, 1.4, .30, 0), (.4, .9, 1.8, .7, .3, 0)), rig=((-.2, 1.7, 2.6, .7, .34, 0), (-.4, -1.6, 2.2, .6, .26, 0), (2.2, 0, .7, .9, .28, 0)),
              wave=((-3.9, 1.3, 2.4, .9, .5, 9), (.2, 1.6, 2.4, .9, .46, -16), (4.6, 1.8, 2.4, .9, .46, 4), (-2.0, -.7, 1.6, .6, .3, 9)), solar=((-2.1, .3, 1.0, .8, .24, 0), (2.1, .3, 1.1, .9, .30, 0), (1.9, 2.3, .9, .9, .12, 30)), claw=((.1, .4, 1.6, 1.4, .34, 0),), scrap=((0, .1, .9, .6, .10, 20),))
# where one came along the ground before it lay still: from here to there in its own frame, half its width
SCARS = dict(pod=((-19, 2.2), (-3, 0), 1.0), pod_open=((-23, -2.5), (-3.2, 0), 1.1), pod_half=((-14, 1.5), (-1.8, 0), 1.1), drone=((-26, 3), (-2, .2), .9), walker=((-15, 6), (-5, 1.5), 2.0), hauler=((-13, 1), (-2.6, 0), 1.3), leg_torn=((9, 4), (3, 1.4), .8), claw=((9, 1), (2, 0), .9))


def furrow(m, a, b, wide, g):
    """The two banks that something heavy pushed up on its way: low, broken, highest where it stopped."""
    a, b = np.array(a, float), np.array(b, float); L = np.linalg.norm(b - a); t = (b - a) / L; n = np.array([-t[1], t[0]]); ph = g.uniform(0, 6.28, 4); bow = g.uniform(-1, 1) * L * .04
    for sg in (-1, 1):
        k = max(6, int(L / .8)); P, U, I = [], [], []; prof = ((-.62, -.03), (-.34, .62), (-.05, 1.0), (.26, .5), (.62, -.03))
        for i in range(k + 1):
            f = i / k; h = (.06 + .20 * f) * (.62 + .38 * math.sin(f * L * .9 + ph[0] + sg)) * (1 if math.sin(f * L * .37 + ph[1] * sg) > -.72 else .25) * min(1, f * 5, (1 - f) * 6 + .15); w = (.45 + .55 * f) * (1 + .25 * math.sin(f * L * 1.3 + ph[2])); c = a + t * L * f + n * (sg * (wide * (.86 + .14 * f) + .12 * math.sin(f * L * .7 + ph[3])) + bow * 4 * f * (1 - f))
            for o, y in prof: p = c + n * sg * o * w; P.append((p[0], F.G(*p) + (h * y if y > 0 else -.03), p[1])); U.append((p[0] / 8, -p[1] / 8))
        P = np.array(P); N = np.zeros_like(P); q = len(prof)
        for i in range(k):
            for j in range(q - 1):
                for tr in ((i * q + j, i * q + j + 1, (i + 1) * q + j + 1), (i * q + j, (i + 1) * q + j + 1, (i + 1) * q + j)):
                    c = np.cross(P[tr[1]] - P[tr[0]], P[tr[2]] - P[tr[0]])
                    if c[1] < 0: tr, c = tr[::-1], -c
                    I += tr; N[list(tr)] += c
        N += (0, 1e-6, 0); N[::q] = N[q - 1::q] = 0, 1, 0; m.raw(P, N / np.linalg.norm(N, axis=1, keepdims=True), U, I, "silt", False)


def extras(s, m):
    """What is drawn beside the models: the cables, the sand against things, the scars they left."""
    for q, e in zip(s.pylons[:len(LINE)], s.pylons[1:len(LINE)]):
        if not q or not e or "pylon_down" in (q[0], e[0]): continue
        for o in (-.45, .45): a, b = V(q[1] + o, q[2] + 3.46, q[3]), V(e[1] + o, e[2] + 3.46, e[3]); m.tube([a + (b - a) * f - (0, .42 * 4 * f * (1 - f) * (1.0 if o < 0 else 1.25), 0) for f in np.linspace(0, 1, 13)], .135, 8, "cable")
    for q in s.pylons[len(LINE):]:                                   # from the last clamp down to the end that lies there
        _, x, y, z, yaw, sg, p = q; g = lambda u, w: V(u, F.G(u, w) + .10, w)
        a, b = V(p[1] - .45, p[2] + 3.46, p[3] + sg * .2), V(x, y + .02, z - sg * 2.15); c = b - (0, 0, sg * 1.6); c = g(c[0], c[2]); m.tube([a, a + V(0, -.12, sg * .7), a * .72 + c * .28 + V(0, -.05, 0), a * .4 + c * .6 + V(0, -.25, 0), c + V(0, .05, 0), b], .135, 8, "cable")
        a = V(p[1] + .45, p[2] + 3.46, p[3] + sg * .2); path = [a, a + V(0, -.2, sg * .55), a + V(.2, -1.6, sg * 1.1)]; path += [g(p[1] + .8, p[3] + sg * 2.0), g(p[1] + 1.9, p[3] + sg * 3.6), g(p[1] + 1.6, p[3] + sg * 5.6), g(p[1] + 3.0, p[3] + sg * 7.0)]; m.tube(path, .135, 8, "cable")
    for i, (name, x, y, z, yaw) in enumerate(s.relics):
        a = math.radians(yaw); c, n = math.cos(a), math.sin(a); at = lambda u, v: (x + u * c + v * n, z - u * n + v * c); g = np.random.default_rng(i + 900)
        for u, v, rx, rz, h, t in DRIFTS.get(name, ()): F.drift(m, *at(u, v), rx * g.uniform(.9, 1.15), rz * g.uniform(.9, 1.2), h * g.uniform(.85, 1.1), yaw + t, "silt", False)
        if name in SCARS: p, q, w = SCARS[name]; furrow(m, at(*p), at(*q), w, g)


def V(*a): return np.array(a, float)
