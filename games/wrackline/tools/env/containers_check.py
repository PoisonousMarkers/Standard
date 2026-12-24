"""Does every container stand as if it had always been there? python containers_check.py [site ...]    (NumPy; exit 0: all well)

Reads the sites' files as the game does, containers.json and the drawn models, and asks of each place: is there floor under all
of it, does it touch nothing solid, drawn or another container, is its back against a wall if it is a kind that needs one, can a
person stand before it (`stand` + 0.35 m), and do its doors, drawers and lids have the room they need. With the layouts at hand
(SciPy for the flats) also: is it clear of doorways, lanes, routes and the machines' ways, and is the file what a rebuild writes.
"""
import collections, importlib, json, math, struct, sys
from functools import lru_cache
from pathlib import Path
import numpy as np
sys.path.insert(0, str(Path(__file__).resolve().parent))
from place import CONTAINERS, GAME, plain

SITES = ["causeway", "marigold", "pumphouse", "ponds", "cable-halls", "keelyard", "outfall", "flats"]
AT_WALL = {"crew_locker", "switch_cabinet", "tool_drawers", "chart_drawers", "wall_box", "medicine_box", "safe"}   # back flat against one
FREE = {"lightship's strongbox"}                     # one that stands loose on purpose: it fell out of her stern into the pit
PERSON, STEP, TALL = .35, .4, 1.8
SOFT = {"weed", "silt", "sand", "deep", "road", "floor", "seal"}   # things may stand in these: growth, sand, the skin of a floor


class Body:
    """A box turned about its upright axis; a ramp is one whose top slopes."""
    def __init__(b, x, z, w, d, y0, y1, yaw=0.0, kind="", ramp=None):
        b.x, b.z, b.w, b.d, b.y0, b.y1, b.yaw, b.kind, b.ramp = x, z, w / 2, d / 2, y0, y1, yaw, kind, ramp; a = math.radians(yaw); b.c, b.s = math.cos(a), math.sin(a)
    def local(b, p): d = np.asarray(p, float) - (b.x, b.z); return np.stack([d[..., 0] * b.c - d[..., 1] * b.s, d[..., 0] * b.s + d[..., 1] * b.c], -1)
    def world(b, p): p = np.asarray(p, float); return np.stack([b.x + p[..., 0] * b.c + p[..., 1] * b.s, b.z - p[..., 0] * b.s + p[..., 1] * b.c], -1)
    def holds(b, p, grow=0.0): q = np.abs(b.local(p)); return (q[..., 0] < b.w + grow) & (q[..., 1] < b.d + grow)
    def top(b, p):
        if not b.ramp: return np.full(np.asarray(p).shape[:-1], b.y1)
        ax, ya, yb = b.ramp; q = b.local(p); f = (q[..., 0] / b.w if ax == "x" else q[..., 1] / b.d) / 2 + .5; return ya + (yb - ya) * np.clip(f, 0, 1)
    def corners(b, grow=0.0): return b.world([(-b.w - grow, -b.d - grow), (b.w + grow, -b.d - grow), (b.w + grow, b.d + grow), (-b.w - grow, b.d + grow)])


def meet(a, b, give=0.0):
    """How deep two outlines are in each other from above (0: they don't touch)."""
    P, Q = a.corners(-give / 2), b.corners(-give / 2); deep = 9e9
    for ax in ((a.c, -a.s), (a.s, a.c), (b.c, -b.s), (b.s, b.c)):
        p, q = P @ ax, Q @ ax; o = min(p.max(), q.max()) - max(p.min(), q.min())
        if o <= 0: return 0.0
        deep = min(deep, o)
    return deep


TYPES = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
@lru_cache(None)
def mesh(path):
    """[(material, triangles [n, 3, 3])] of a GLB as it is drawn, without its `col_` boxes and its seaweed."""
    b = path.read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); body = b[28 + n:]; out = []
    def read(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; wide = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]; t = np.dtype(TYPES[a["componentType"]]); off = v.get("byteOffset", 0) + a.get("byteOffset", 0); step = v.get("byteStride", t.itemsize * wide)
        return np.ndarray((a["count"], wide), t, body, off, (step, t.itemsize)).copy()
    def walk(i, M):
        q = j["nodes"][i]
        if "matrix" in q: M = M @ np.array(q["matrix"], float).reshape(4, 4).T
        else:
            x, y, z, w = q.get("rotation", (0, 0, 0, 1)); R = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
            L = np.eye(4); L[:3, :3] = R * np.array(q.get("scale", (1, 1, 1)), float); L[:3, 3] = q.get("translation", (0, 0, 0)); M = M @ L
        if "mesh" in q and not q.get("name", "").startswith("col_"):
            for p in j["meshes"][q["mesh"]]["primitives"]:
                name = j["materials"][p["material"]].get("name", "") if "material" in p else ""
                P = read(p["attributes"]["POSITION"]).astype(float) @ M[:3, :3].T + M[:3, 3]; T = read(p["indices"]).ravel().astype(int).reshape(-1, 3)
                if name != "weed": out.append((name, P[T]))
        for c in q.get("children", []): walk(c, M)
    kids = {c for q in j["nodes"] for c in q.get("children", [])}
    for i in range(len(j["nodes"])):
        if i not in kids: walk(i, np.eye(4))
    return out


class Place:
    def __init__(p, key, drawn=True):
        p.key = key; p.data = d = plain(GAME / f"assets/sites/{key}.json"); p.bodies = []
        for q in d["solids"] + d["ramps"]:
            lo, hi = q["lo"], q["hi"]; p.bodies.append(Body((lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2, hi[0] - lo[0], hi[2] - lo[2], lo[1], hi[1], 0, q["kind"], (q["axis"], q["from"], q["to"]) if "axis" in q else None))
        for q in d["turned"]: (x, y, z), (w, h, dd) = q["at"], q["size"]; p.bodies.append(Body(x, z, w, dd, y - h / 2, y + h / 2, q["yaw"], q["kind"]))
        p.land = np.fromfile(GAME / "assets/sites/flats.height", "<u2").reshape(1025, 1025) / 65535 * 32 - 16 if key == "flats" else None
        p.loot = [p.container(l) for l in d["loot"]]; p.tris = None
        if drawn: p.draw()

    def container(p, l):
        w, h, dd = CONTAINERS[l["piece"]]["size"]; x, y, z = l["at"]; foot = y + CONTAINERS[l["piece"]].get("mount", 0); b = Body(x, z, w, dd, foot, foot + h, l["yaw"], l["piece"]); b.floor = y; b.label = l["label"]; return b

    def draw(p):
        """The drawn triangles near the containers only."""
        near = np.array([(b.x, b.z) for b in p.loot]); names, T = [], []
        def add(name, t):
            c = t.mean(1)[:, [0, 2]]; r = np.linalg.norm(t[:, :, [0, 2]] - c[:, None], axis=2).max(1); keep = (np.linalg.norm(c[:, None] - near[None], axis=2).min(1) < r + 1.6) if len(t) else np.zeros(0, bool)
            if keep.any(): T.append(t[keep]); names.extend([name] * int(keep.sum()))
        for f in p.data["models"]:
            for name, t in mesh(GAME / "assets" / f):
                for i in range(0, len(t), 20000): add(name, t[i:i + 20000])
        for q in p.data["props"]:
            if np.hypot(near[:, 0] - q["at"][0], near[:, 1] - q["at"][2]).min() > 22: continue
            a = math.radians(q["yaw"]); c, s = math.cos(a), math.sin(a); R = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
            for name, t in mesh(GAME / "assets" / q["model"]): add(Path(q["model"]).stem, t @ R.T + q["at"])
        p.names, p.tris = np.array(names), np.concatenate(T); p.lo, p.hi = p.tris.min(1), p.tris.max(1)

    def height(p, x, z):
        u, v = np.clip((np.asarray(x) + 450) / 900 * 1024, 0, 1023.999), np.clip((np.asarray(z) + 450) / 900 * 1024, 0, 1023.999); i, j = v.astype(int), u.astype(int); a, b = v - i, u - j; h = p.land
        return (h[i, j] * (1 - b) + h[i, j + 1] * b) * (1 - a) + (h[i + 1, j] * (1 - b) + h[i + 1, j + 1] * b) * a

    def floor(p, pts, y, up=STEP):
        """The highest thing to stand on under each point, no higher than y + up."""
        pts = np.asarray(pts, float); best = np.full(pts.shape[:-1], -99.0)
        if p.land is not None: h = p.height(pts[..., 0], pts[..., 1]); best = np.where(h <= y + up, h, best)
        for b in p.bodies:
            if b.y0 > y + up: continue
            t = b.top(pts); best = np.where(b.holds(pts, .001) & (t <= y + up) & (t > best), t, best)
        return best

    def full(p, pts, y0, y1, skip=None, others=True):
        """Which points have something solid between y0 and y1: None, or the first thing's kind."""
        for b in p.bodies + ([q for q in p.loot if q is not skip] if others else []):
            if b.y0 >= y1 or b.y1 <= y0: continue
            hit = b.holds(pts) & (b.top(pts) > y0)
            if hit.any(): return b.kind
        if p.land is not None and (p.height(pts[..., 0], pts[..., 1]) > y0 + .15).any(): return "the ground"
        return None

    def hidden(p, b):
        """Is a skin of mud or sand drawn over it, so that nobody sees it from above? (material, how high over its top) or None."""
        if p.tris is None: return None
        soft = np.isin(p.names, ["silt", "sand", "deep", "road"]); q = b.world((0, 0)); t = p.tris[soft & (p.lo[:, 0] <= q[0]) & (p.hi[:, 0] >= q[0]) & (p.lo[:, 2] <= q[1]) & (p.hi[:, 2] >= q[1]) & (p.lo[:, 1] > b.y1) & (p.hi[:, 1] < b.y1 + 2)]
        for a in t:
            e, f, d = (a[1] - a[0])[[0, 2]], (a[2] - a[0])[[0, 2]], q - a[0][[0, 2]]; k = e[0] * f[1] - e[1] * f[0]
            if abs(k) < 1e-9: continue
            u, v = (d[0] * f[1] - d[1] * f[0]) / k, (e[0] * d[1] - e[1] * d[0]) / k
            if u >= 0 and v >= 0 and u + v <= 1 and not any(b.y1 <= s.y0 < a[:, 1].mean() and s.holds(q) for s in p.bodies): return float(a[:, 1].mean()) - b.y1
        return None

    def behind(p, b):
        """How far the drawn wall is from its back where it is farthest, over nine points. Openings and gaps: 9."""
        if p.tris is None: return 0.0
        far = 0.0; d = b.world((0, 1.0)) - (b.x, b.z); d = np.array([d[0], 0, d[1]])
        for x in (-b.w * .8, .02, b.w * .8):
            for y in np.linspace(b.y0 + .12, b.y1 - .06, 3):
                q = b.world((x, b.d - .12)); o = np.array([q[0], y, q[1]]); e = o + d * .6; lo, hi = np.minimum(o, e) - .01, np.maximum(o, e) + .01
                t = p.tris[((p.hi >= lo) & (p.lo <= hi)).all(1)]; u, v = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]; h = np.cross(d, v); a = (u * h).sum(1); ok = np.abs(a) > 1e-9; t, u, v, h, a = t[ok], u[ok], v[ok], h[ok], a[ok]
                s = o - t[:, 0]; m = (s * h).sum(1) / a; r = np.cross(s, u); n = (r @ d) / a; k = (v * r).sum(1) / a; hit = k[(m >= -1e-6) & (n >= -1e-6) & (m + n <= 1 + 1e-6) & (k > 0) & (k < .6)]
                far = max(far, float(hit.min()) - .12 if len(hit) else 9.0)
        return far

    def touches(p, box, y0, y1, give=.02):
        """Drawn things inside a turned box: {name: how far in}. Clips the triangles that are near."""
        if p.tris is None: return {}
        lo, hi = box.corners().min(0), box.corners().max(0); near = np.where((p.hi[:, 0] > lo[0]) & (p.lo[:, 0] < hi[0]) & (p.hi[:, 2] > lo[1]) & (p.lo[:, 2] < hi[1]) & (p.hi[:, 1] > y0) & (p.lo[:, 1] < y1))[0]; out = {}
        for i in near:
            t = p.tris[i]; q = box.local(t[:, [0, 2]]); poly = [np.array([a[0], v[1], a[1]]) for a, v in zip(q, t)]
            for ax, l, h in ((0, -box.w + give, box.w - give), (1, y0 + give, y1 - give), (2, -box.d + give, box.d - give)):
                for sg, lim in ((1, h), (-1, -l)):
                    new = []
                    for a, b in zip(poly, poly[1:] + poly[:1]):
                        da, db = lim - sg * a[ax], lim - sg * b[ax]
                        if da >= 0: new.append(a)
                        if da * db < 0: new.append(a + (b - a) * da / (da - db))
                    poly = new
                    if not poly: break
                if not poly: break
            if poly:
                P = np.array(poly); deep = min(2 * box.w, 2 * box.d, y1 - y0, *(min((box.w - s * P[:, 0]).max(), (box.d - s * P[:, 2]).max()) for s in (1, -1)))
                out[p.names[i]] = max(out.get(p.names[i], 0), float(deep))
        return out


def grid(x0, x1, z0, z1, n=9, m=9): return np.stack(np.meshgrid(np.linspace(x0, x1, n), np.linspace(z0, z1, m)), -1).reshape(-1, 2)


def judge(p, i):
    """What is wrong with place i, and its measures."""
    b = p.loot[i]; k = CONTAINERS[b.kind]; o = k["opening"]; stand = o.get("stand", .75); wrong = []; hung = "mount" in k; flats = p.key == "flats"
    say = lambda *a: wrong.append(" ".join(str(q) for q in a))
    # the floor
    loose = flats or any(q.ramp and q.y0 < b.y0 < q.y1 + .3 and meet(q, b) > .02 for q in p.bodies)      # on sand and slopes it settles in
    if hung:
        f = p.floor(b.world([(0, -b.d - .3)]), b.floor)
        if abs(f[0] - b.floor) > .03: say("floor under it at", round(float(f[0]), 2), "not", b.floor)
        sunk = 0.0
    else:
        f = p.floor(b.world(grid(-b.w + .01, b.w - .01, -b.d + .01, b.d - .01)), b.y0) - b.y0; mid = p.floor(b.world([(0, 0)]), b.y0)[0] - b.y0; sunk = float(f.min())
        if abs(mid) > (.03 if loose else .005): say(f"its middle is {mid:+.2f} m off the ground")
        if f.min() < (-.12 if loose else -.02) or f.max() > (.14 if loose else .02): say(f"the ground under it goes {f.min():+.2f} .. {f.max():+.2f}")
    # solids, what is drawn, other containers
    for q in p.bodies:
        if q.y0 < b.y1 - .01 and (q.y1 if not q.ramp else max(q.ramp[1:])) > b.y0 + (.15 if loose else .05):
            deep = meet(b, q, .004)
            if deep > .004 and not (q.ramp and (q.top(b.corners()) <= b.y0 + (.15 if loose else .05)).all()): say("in a solid,", q.kind, f"{deep:.2f} m")
    for name, deep in p.touches(b, b.y0 + .06 if not hung else b.y0, b.y1).items():
        if name not in SOFT and deep > .035: say("in the drawn", name, f"{deep:.2f} m")
    for j, q in enumerate(p.loot):
        if j != i and q.y0 < b.y1 and q.y1 > b.y0 and meet(b, q) > 0: say("in container", j)
    # its back
    gap = None
    if b.kind in AT_WALL and b.label not in FREE:
        ways = []
        for y in ([b.y0 + .1, (b.y0 + b.y1) / 2, b.y1 - .05] if not hung else [b.floor + .9, b.floor + 1.3, b.floor + 1.8]):
            for x in (-b.w + .03, 0, b.w - .03):
                steps = np.arange(-.02, 1.0, .004); pts = b.world(np.stack([np.full(len(steps), x), b.d + steps], -1)); hit = np.zeros(len(steps), bool)
                for q in p.bodies:
                    if q.y0 < y < q.y1 and q.kind not in ("small",): hit |= q.holds(pts, 1e-4)
                ways.append(steps[hit.argmax()] if hit.any() else 9.0)
        gap = float(max(ways)); seen = p.behind(b)
        if seen > .045: say(f"the drawn wall is {seen:.2f} m behind it" if seen < 9 else "no drawn wall behind all of it")
        if gap > (.006 if hung else .024): say(f"its back is {gap:.2f} m off a wall" if gap < 9 else "no wall behind all of it")
    # someone before it: a strip as wide as a person, up to the far side of them
    r = PERSON; strip = b.world(grid(-r, r, -b.d - stand - r, -b.d - .02, 9, 15)); f = p.floor(b.world(grid(-r * .7, r * .7, -b.d - stand - r * .7, -b.d - stand + r * .7, 5, 5)), b.floor)
    if np.median(f) < b.floor - .35 or f.min() < b.floor - .6: say("no floor to stand on before it")
    got = p.full(strip, b.floor + STEP, b.floor + TALL, b)
    if got and not p.full(strip, b.floor + STEP, b.floor + (1.2 if o["low"] else 1.5), b): got = None     # a low ceiling: one kneels or stoops
    if got: say("no room to stand before it:", got)
    # its own parts
    for q in o["parts"]:
        s = q.get("slide", [0, 0, 0])
        if q["node"] == "drawer": pts = b.world(grid(-b.w + .03, b.w - .03, -b.d + s[2] - .03, -b.d - .02)); a0, a1 = b.y0 + .1, b.y1
        elif q["node"] == "door":
            h = q["hinge"]; R = 2 * abs(h[0]) + .02; t = np.radians(np.linspace(4, q["degrees"], 24))[:, None]; rr = np.linspace(.05, R, 14)[None]; sg = -math.copysign(1, h[0])
            pts = b.world(np.stack([h[0] + sg * rr * np.cos(t), np.minimum(h[2] - rr * np.sin(t), -b.d - .005)], -1).reshape(-1, 2)); a0, a1 = b.y0 + .1, b.y1
        elif q["node"] == "lid" and b.kind == "steel_drum":                                                 # over its side, then it leans there
            got = p.full(b.world(grid(.31, .44, -.27, .27)), b.y0 + .06, b.y1, b)
            if got: say("no room beside it for its lid:", got)
            pts = b.world(grid(-.3, .3, -.3, .3) + (.58, 0)); a0, a1 = b.y1 - .02, b.y1 + .12
        elif q["node"] == "lid": pts = b.world(grid(-b.w + .02, b.w - .02, -b.d + .02, b.d - .02)); a0, a1 = b.y1 + .02, b.y1 + .6
        else: continue
        got = p.full(pts, a0, a1, b)
        if got: say(f"no room for its {q['node']}:", got)
        lo, hi = pts.min(0), pts.max(0)
        if q["node"] in ("drawer", "door"):
            box = Body(*b.world((0, -b.d - .16)), b.w * 1.7, .26, 0, 1, b.yaw)
            for name, deep in p.touches(box, a0 + .1, a1).items():
                if name not in SOFT and deep > .04: say(f"drawn {name} before its {q['node']}")
    return wrong, dict(gap=gap, sunk=sunk, hidden=p.hidden(b))


def layout(key):
    try: return importlib.import_module(key.replace("-", "_")).layout()
    except ImportError as e: print(f"{key}: no layout ({e})"); return None


def against(p, s):
    """What the layout knows and the file doesn't: doorways, lanes, routes, the machines' ways."""
    out = collections.defaultdict(list); ways = [("route", (q[0], q[2] if len(q) > 2 else 0, q[1])) for r in s.routes for q in r[2]] + [("post " + m["id"], q) for m in s.posts for q in [m["at"], *m["route"]] if m["kind"] != "Lark"] + [("way out", e["board"]) for e in s.exits] + [("thing", t["at"]) for t in s.things]
    for i, b in enumerate(p.loot):
        for what, q in ways:
            d = np.abs(b.local((q[0], q[2]))) - (b.w, b.d); d = math.hypot(*np.maximum(d, 0)); need = {"route": .5, "thing": .12}.get(what, .9 if what != "way out" else 1.2)
            if abs(q[1] - b.floor) < 1 and d < need: out[i].append(f"{d:.2f} m from a {what}")
        for w in s.walls + getattr(s, "steel", []) + getattr(s, "plain", []):
            for a0, a1, y0, y1 in w["holes"]:
                if y0 > b.y1 or y1 < b.y0 or a1 - a0 < .7 or y1 - y0 < 1.6: continue
                c, r = (a0 + a1) / 2, w["t"] / 2 + .8; q = Body(c, w["at"], a1 - a0, 2 * r, 0, 1) if w["axis"] == "x" else Body(w["at"], c, 2 * r, a1 - a0, 0, 1)
                if meet(b, q) > .02: out[i].append(f"in a doorway of {w['name']}")
        for x0, x1, z0, z1 in s.lanes:
            if -.5 < b.floor < .5 and meet(b, Body((x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0, 0, 1)) > 0: out[i].append("in a lane")
    a = json.loads(json.dumps(s.data(p.data["models"])["loot"]))
    if a != p.data["loot"]: out[-1].append("the file is not what a rebuild writes: python containers_put.py " + p.key)
    return out


def main(keys):
    bad = 0; kinds = collections.Counter(); per = {}; supply = 0; n = 0
    for key in keys:
        p = Place(key); s = layout(key); more = against(p, s) if s else {}; c = collections.Counter()
        for i, (l, b) in enumerate(zip(p.data["loot"], p.loot)):
            wrong, m = judge(p, i); wrong += more.get(i, []); c[b.kind] += 1; n += 1; supply += bool(l.get("supply"))
            print(f"{key:12}{i:3} {b.kind:15}{'supply' if l.get('supply') else '':7}T{l['tier']} {l['label'][:26]:27}" + (f"wall {m['gap'] * 100:3.0f} cm  " if m["gap"] is not None and m["gap"] < 9 else " " * 13) + ("; ".join(wrong) if wrong else "ok") + (f"   (the model draws a skin of mud {m['hidden']:.1f} m over it)" if m["hidden"] else "")); bad += bool(wrong)
        for q in more.get(-1, []): print(f"{key:12} {q}"); bad += 1
        kinds += c; per[key] = c
    print(f"\n{'':16}" + "".join(f"{k[:11]:>12}" for k in keys) + f"{'all':>6}")
    for k in CONTAINERS: print(f"{k:16}" + "".join(f"{per[q][k] or '':>12}" for q in keys) + f"{kinds[k]:>6}")
    print(f"{n} places, {supply} of them supply places; {bad} not well"); return bad


if __name__ == "__main__": sys.exit(1 if main(sys.argv[1:] or SITES) else 0)
