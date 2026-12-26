"""A place as data: what is solid, where things stand, and what each piece is, so that `dress.py` can give it its looks.

Site-local metres, +X east, +Y up, +Z toward the Barrage, y = 0 the site's own ground. See ENVIRONMENTS.md for the file.
"""
import json, math
from pathlib import Path

GAME = Path(__file__).resolve().parents[2]
def plain(path): return json.loads("\n".join(l for l in Path(path).read_text().splitlines() if not l.lstrip().startswith("//")))
CONTAINERS = plain(GAME / "assets/data/containers.json")     # what can be opened and searched: sizes, names, where one stands before it
def rows(k, v):
    """One entry of a site's file, as text: a list of things has a line for each."""
    line = lambda v: json.dumps(v, separators=(", ", ": "))
    return f'  "{k}": ' + ("[\n" + ",\n".join("    " + line(e) for e in v) + "\n  ]" if isinstance(v, list) and v and isinstance(v[0], dict) else line(v))
r3 = lambda v: [round(float(x), 3) + 0.0 for x in v]


class Site:
    def __init__(s, key, name, ground, x0, x1, z0, z1, floor=-2.6, own_ground=True):
        s.key, s.name, s.datum, s.own_ground = key, name, ground, own_ground
        s.x0, s.x1, s.z0, s.z1, s.floor = x0, x1, z0, z1, floor
        s.solids, s.turned, s.cuts, s.walls, s.floors = [], [], [], [], []
        s.posts, s.loots, s.things, s.exits, s.lamps, s.rooms, s.shots, s.props = [], [], [], [], [], [], [], []
        s.routes, s.zones, s.lanes, s.upper = [], [], [], []       # for check.py only

    # --- Solids. kinds: ground concrete thin walk roof hull small ramp. `name` picks the looks; draw=False has none of its own ---
    def box(s, name, kind, x0, x1, z0, z1, y0, y1, **k):
        s.solids.append(dict(name=name, kind=kind, lo=(min(x0, x1), y0, min(z0, z1)), hi=(max(x0, x1), y1, max(z0, z1)), **k))

    def at(s, name, kind, x, z, w, d, h, y=0, **k): s.box(name, kind, x - w / 2, x + w / 2, z - d / 2, z + d / 2, y, y + h, **k)

    def turn(s, name, kind, x, z, w, d, h, yaw, y=0, **k):
        """A box turned `yaw` degrees counterclockwise from above; y is its foot."""
        s.turned.append(dict(name=name, kind=kind, at=(x, y, z), size=(w, h, d), yaw=yaw, **k))

    def ramp(s, name, x0, x1, z0, z1, ya, yb, axis, base=None):
        """The top runs from ya at the low end of `axis` to yb at its high end."""
        lo = min(ya, yb) - .4 if base is None else base
        s.solids.append(dict(name=name, kind="ramp", lo=(x0, lo, z0), hi=(x1, max(ya, yb), z1), ramp=(axis, ya, yb)))

    def cut(s, x0, x1, z0, z1, y, roofed=False): s.cuts.append((x0, x1, z0, z1, y, roofed))

    def low(s, x, z, along="x", n=2, y=0): s.at("block_low", "concrete", x, z, n if along == "x" else .6, .6 if along == "x" else n, 1.2, y)
    def high(s, x, z, along="x", n=2, y=0): s.at("block_high", "concrete", x, z, n if along == "x" else .8, .8 if along == "x" else n, 2.5, y)
    def pad(s, x, z, w=4, d=4, h=1.0, y=0): s.at("pad", "concrete", x, z, w, d, h, y)
    def drum(s, x, z, axis="x", y=0): s.at("cable_drum", "concrete", x, z, 1.2 if axis == "x" else 2.4, 2.4 if axis == "x" else 1.2, 2.4, y, axis=axis)
    def rack(s, x, z, along="z", n=4, y=0): s.at("cable_rack", "thin", x, z, 1.0 if along == "z" else n, n if along == "z" else 1.0, 2.4, y, along=along)
    def canopy(s, x, z, w=6, d=5, along="x"):
        """Two concrete walls and a slab: cover from above, open at both ends."""
        for sg in (-1, 1):
            if along == "x": s.at("canopy_wall", "concrete", x, z + sg * (d / 2 - .4), w, .8, 3)
            else: s.at("canopy_wall", "concrete", x + sg * (d / 2 - .4), z, .8, w, 3)
        a, b = (w, d) if along == "x" else (d, w)
        s.at("canopy_slab", "roof", x, z, a + .8, b, .5, 3)

    def wall(s, name, x0, x1, z0, z1, h, doors=(), t=.6, y=0, kind="concrete", foot=None):
        """A straight wall centred on its line. doors: (position along the wall, width, height, sill). foot: ground beside it, if not y."""
        alongx = abs(x1 - x0) > abs(z1 - z0)
        a0, a1 = (min(x0, x1), max(x0, x1)) if alongx else (min(z0, z1), max(z0, z1))
        c = z0 if alongx else x0
        def put(a, b, ya, yb):
            if b - a < .01 or yb - ya < .01: return
            if alongx: s.box(name, kind, a, b, c - t / 2, c + t / 2, ya, yb, draw=False)
            else: s.box(name, kind, c - t / 2, c + t / 2, a, b, ya, yb, draw=False)
        at, holes = a0, []
        for p, w, dh, *sill in sorted(doors):
            sill = sill[0] if sill else 0
            put(at, p - w / 2, y, y + h), put(p - w / 2, p + w / 2, y + dh, y + h), put(p - w / 2, p + w / 2, y, y + sill)
            at = p + w / 2
            holes.append((p - w / 2, p + w / 2, y + sill, y + dh))
        put(at, a1, y, y + h)
        s.walls.append(dict(name=name, kind=kind, axis="x" if alongx else "z", at=c, t=t, a0=a0, a1=a1, y0=y, y1=y + h, holes=holes, base=y if foot is None else foot))

    def surface(s, x0, x1, z0, z1, mat):
        """What the level ground is made of here. The last one that covers a place counts; elsewhere it is `silt`."""
        s.floors.append((x0, x1, z0, z1, mat))

    # --- What stands in it ---
    def loot(s, piece, x, z, y=0, yaw=0, tier=1, label="", supply=False):
        """A container (containers.json); any yaw. y: the floor, also under one that hangs on a wall. supply: only some of these are there in a raid."""
        k = CONTAINERS[piece]; w, h, d = k["size"]; c, n = abs(math.cos(math.radians(yaw))), abs(math.sin(math.radians(yaw))); w, d = w * c + d * n, w * n + d * c      # for check.py: the upright outline of a turned one
        s.at(piece, "loot", x, z, w, d, h, y + k.get("mount", 0))   # the game's own piece brings its body: not written as a solid
        s.loots.append(dict(piece=piece, at=(x, y, z), yaw=round(yaw, 2), tier=tier, label=label, **(dict(supply=True) if supply else {})))
    def post(s, id, kind, x, z, y=0, yaw=0, route=()):
        """route: more places (x, z) or (x, y, z) to walk to and back round from."""
        full = [(x, y, z), *[(p[0], y, p[1]) if len(p) == 2 else tuple(p) for p in route]]
        s.posts.append(dict(id=id, kind=kind, at=(x, y, z), yaw=yaw, route=full if route else []))
    def thing(s, item, x, z, y=0, count=1): s.things.append(dict(item=item, count=count, at=(x, y, z)))
    def exit(s, kind, name, x, z, y=0, yaw=0, board=None): s.exits.append(dict(kind=kind, name=name, at=(x, y, z), yaw=yaw, board=board or (x, y, z)))
    def lamp(s, x, y, z, intensity=6, radius=14, color=(.86, .93, 1.0), down=True, mount="ceiling", yaw=0):
        """A steady dim lamp. mount: ceiling, wall (yaw: the way it looks, 0 = -Z) or none."""
        s.lamps.append(dict(at=(x, y, z), color=color, intensity=intensity, radius=radius, down=down, mount=mount, yaw=yaw))
    def room(s, name, x0, x1, z0, z1, y0, y1, mood="dark"): s.rooms.append(dict(name=name, lo=(x0, y0, z0), hi=(x1, y1, z1), mood=mood))
    def shot(s, name, eye, look, fov=60, minute=8): s.shots.append(dict(name=name, eye=eye, look=look, fov=fov, minute=minute))

    # --- The ground it brings ---
    def grid(s):
        xs = sorted({s.x0, s.x1, *[c[0] for c in s.cuts], *[c[1] for c in s.cuts]}); zs = sorted({s.z0, s.z1, *[c[2] for c in s.cuts], *[c[3] for c in s.cuts]})
        def level(x, z):
            """(floor, roofed) of the trench here, or None on level ground."""
            hit = next((c for c in s.cuts if c[0] < x < c[1] and c[2] < z < c[3]), None)
            return None if hit is None else hit[4:]
        return xs, zs, level

    def ground(s):
        if not s.own_ground: return
        xs, zs, level = s.grid()
        out = []
        for i in range(len(xs) - 1):
            run = None
            for j in range(len(zs) - 1):
                key = level((xs[i] + xs[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2)
                if run and run[2] == key: run[1] = zs[j + 1]
                else: run = [zs[j], zs[j + 1], key]; out.append((xs[i], xs[i + 1], run))
        for xa, xb, (za, zb, key) in out:
            g = lambda ya, yb: dict(name="ground", kind="ground", lo=(xa, ya, za), hi=(xb, yb, zb))
            if key is None: yield g(s.floor, 0)
            else:
                yield g(s.floor, key[0])
                if key[1]: yield g(-.3, 0)
        # Aprons bridge the depression beyond open trenches, outside the site's own grid.
        import seams
        for xa, xb, za, zb in seams.lips(s):
            yield dict(name="ground", kind="ground", lo=(xa, -seams.LIP_DEPTH, za), hi=(xb, 0, zb))

    def all(s): return list(s.ground()) + s.solids

    # --- The file ---
    def data(s, models):
        out = dict(name=s.name, ground=s.datum, bounds=[s.x0, s.x1, s.z0, s.z1], own_ground=s.own_ground, solids=[], ramps=[], turned=[], models=models, props=s.props)
        if getattr(s, "holds_places", False): out["holds_places"] = True      # the land has the other places' ground in it (seams.py)
        for q in s.all():
            if q["kind"] == "loot": continue
            d = dict(kind=q["kind"], lo=r3(q["lo"]), hi=r3(q["hi"]))
            if "ramp" in q: out["ramps"].append(dict(d, axis=q["ramp"][0], **{"from": q["ramp"][1], "to": q["ramp"][2]}))
            else: out["solids"].append(d)
        for q in s.turned: out["turned"].append(dict(kind=q["kind"], at=r3((q["at"][0], q["at"][1] + q["size"][1] / 2, q["at"][2])), size=r3(q["size"]), yaw=round(q["yaw"], 2)))
        fix = lambda d: {k: (r3(v) if k in ("at", "lo", "hi", "eye", "look", "board", "color") else [r3(p) for p in v] if k == "route" else v) for k, v in d.items() if k != "mount"}
        if getattr(s, "start", None): out["start"] = dict(at=r3(s.start["at"]), yaw=s.start["yaw"])      # where the player begins: the Causeway
        for k, v in dict(lamps=s.lamps, rooms=s.rooms, posts=s.posts, loot=s.loots, things=s.things, exits=s.exits, shots=s.shots).items(): out[k] = [fix(d) for d in v]
        return out

    def write(s, models):
        path = GAME / "assets/sites" / f"{s.key}.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("{\n" + ",\n".join(rows(k, v) for k, v in s.data(models).items()) + "\n}\n")
        return path
