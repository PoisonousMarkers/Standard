"""High Staithe, the town on the car deck of a beached ferry: python staithe.py    (NumPy only)

Writes assets/models/town/staithe*.glb (what you see) and assets/town/staithe.json (what the game needs to know: what is
solid, the lamps, the places you can go to, who is where). Nothing is placed by hand in the game.

Metres, +Y up, the deck at y = 0. The bow, its ramp and the Flats are at -Z, the stern at +Z, the ship's sides at x = +-9.
A stall is drawn in its own space: x along its counter, z from the counter (0) back to the ship's side, customers at -z.

`since` says when a thing is there: "" always, "gun_bench 2" from level 2 of that workshop, "morale 10" from that much
morale. Each such group is a model of its own, so the town changes with what you bring home.
"""
from collections import defaultdict
from pathlib import Path
import importlib.util, json, math, random, sys
import numpy as np

HERE = Path(__file__).resolve()
sys.path.insert(0, str(HERE.parents[1] / "env"))
import kit  # noqa: E402
from kit import Mesh, unit  # noqa: E402

GAME = HERE.parents[2]
_spec = importlib.util.spec_from_file_location("town_textures", HERE.parent / "textures.py")    # tools/env has a textures.py too
_town = importlib.util.module_from_spec(_spec); _spec.loader.exec_module(_town); SIGNS = _town.SIGNS
HALF, BOW, STERN, HIGH = 9.0, -26.0, 22.0, 5.3   # the hall
SILT = -1.9                                      # height of the ground outside
AISLE = 4.7                                      # half the width that stays free between the stalls
POSTS = {1: (13.9, 7.3, .7, -5.9, -13.2, -20.9), -1: (13.9, 7.3, .7, -6.2, -15.4, -21.4)}  # where one stall ends and the next begins
FRAME = 3.2                                      # from one of the ship's frames to the next

# name: (picture, metres it covers, colour over it, metal). Boards run along `s.grain`, or upright.
WOODEN = {"wood": ("wood", 2), "green": ("green", 2), "cream": ("cream", 2)}
STEEL = {"hull_in": ("hull_in", 4, 0, "#f3e6cf"), "hull_green": ("hull_green", 4), "deck": ("deck", 4)}
CLOTH = {"awning": ("awning", 1, 2), "awning2": ("awning2", 1, 2), "rope": ("rope", .25, .25),
         "sail": ("cloth", .5, .5, "#d8ccb0"), "cloth_green": ("cloth", .5, .5, "#3f6a57"), "cloth_blue": ("cloth", .5, .5, "#5d7f92"),
         "cloth_red": ("cloth", .5, .5, "#8d5a48"), "cloth_straw": ("cloth", .5, .5, "#b39c70"), "leaf": ("cloth", .5, .5, "#6f8f55")}
FLAT = dict(black=("#1f2526", .55, 0), iron=("#3b3f40", .5, .7), brass=("#94723a", .35, .9), zinc=("#8c9390", .42, .8), soil=("#3a2d22", .95, 0),
            white=("#d9d6cb", .5, 0), slate=("#2b3336", .6, 0), water=("#39474a", .08, 0), toy=("#a3392c", .55, 0), mirror=("#c4cccb", .06, 1))
lin = lambda h: [((int(h[i:i + 2], 16) / 255 + .055) / 1.055) ** 2.4 for i in (1, 3, 5)]


class Shape(Mesh):
    """The kit's shapes with the town's materials."""

    def __init__(s, seed=1):
        super().__init__(seed, chunk=8.0)
        s.grain = "y"

    def _put(s, pts, n, mat, base, near, half=0.0):
        p = np.array(pts)
        if mat in WOODEN:
            w = WOODEN[mat][1]
            g = {"x": np.array([1., 0, 0]), "y": np.array([0, 1., 0]), "z": np.array([0, 0, 1.])}[s.grain]
            if abs(g @ n) > .8: g = np.array([1., 0, 0]) if abs(n[0]) < .8 else np.array([0, 0, 1.])
            v = unit(g - n * (g @ n)); u = np.cross(v, n)
            off = kit._hash(*(round(float(a), 2) for a in p[0]))       # not every plank starts alike
            uv = np.c_[p @ u / w + round(off * 8) / 8, p @ v / w + off]
        else:
            w = STEEL[mat][1] if mat in STEEL else CLOTH[mat][1] if mat in CLOTH else 1
            h = CLOTH[mat][2] if mat in CLOTH else w
            if abs(n[1]) > .72: uv = np.c_[p[:, 0] / w, -p[:, 2] / h]
            else: uv = np.c_[p @ unit((n[2], 0, -n[0])) / w, p[:, 1] / h]
        k = len(pts)
        s.raw(p, np.repeat(n[None], k, 0), uv, [i for j in range(1, k - 1) for i in (0, j, j + 1)], mat, near)

    def look(s, m, tex):
        if m in WOODEN or m in STEEL or m in CLOTH:
            q = (WOODEN.get(m) or STEEL.get(m) or CLOTH[m]); f = q[0]
            pbr = dict(baseColorTexture=tex(f + ".jpg"), metallicRoughnessTexture=tex(f + "_mr.jpg"), metallicFactor=0, roughnessFactor=1)
            if len(q) > 3: pbr["baseColorFactor"] = [*lin(q[3]), 1]
            d = dict(name=m, pbrMetallicRoughness=pbr, normalTexture=tex(f + "_n.jpg"))
            if m in CLOTH and m != "rope": d["doubleSided"] = True
            return d
        if m == "signs": return dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex("signs.jpg"), metallicRoughnessTexture=tex("signs_mr.jpg"), metallicFactor=0, roughnessFactor=1), normalTexture=tex("signs_n.jpg"))
        if m == "silt": return dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex("../env/silt.jpg"), metallicRoughnessTexture=tex("../env/silt_mr.jpg"), metallicFactor=0, roughnessFactor=1), normalTexture=tex("../env/silt_n.jpg"))
        if m == "day": return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.6, .68, .74, 1], metallicFactor=0, roughnessFactor=.3), emissiveFactor=[.72, .84, .95], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=1.6)))
        if m == "bulb": return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.9, .88, .82, 1], metallicFactor=0, roughnessFactor=.3), emissiveFactor=[1, .93, .82], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=5)))
        if m == "ember": return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.2, .05, .02, 1], metallicFactor=0, roughnessFactor=.9), emissiveFactor=[1, .42, .16], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=2.5)))
        c, r, metal = FLAT[m]
        return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[*lin(c), 1], metallicFactor=metal, roughnessFactor=r))

    # --- Pieces of joinery ---
    def plank(s, lo, hi, mat="wood", grain="x", c=.012, skip=""):
        was, s.grain = s.grain, grain
        s.box(lo, hi, c, mat, skip=skip); s.grain = was

    def beam(s, a, b, w=.09, mat="wood", c=.01):
        """A square timber from a to b, at any angle."""
        a, b = np.asarray(a, float), np.asarray(b, float); d = unit(b - a); up = np.array([0, 1., 0]) if abs(d[1]) < .9 else np.array([0, 0, 1.])
        x = unit(np.cross(up, d)); y = np.cross(d, x); L = np.linalg.norm(b - a); k = WOODEN[mat][1] if mat in WOODEN else 1
        for n, t in ((x, y), (y, x), (-x, y), (-y, x)):
            q = [a + n * w / 2 - t * w / 2, a + n * w / 2 + t * w / 2, b + n * w / 2 + t * w / 2, b + n * w / 2 - t * w / 2]
            uv = [(.03, 0), (.03 + w / k, 0), (.03 + w / k, L / k), (.03, L / k)]
            idx = (0, 1, 2, 0, 2, 3) if np.cross(q[1] - q[0], q[2] - q[0]) @ n > 0 else (0, 2, 1, 0, 3, 2)
            s.raw(q, [n] * 4, uv, idx, mat)
        for e, n in ((a, -d), (b, d)):
            q = [e + (x * i + y * j) * w / 2 for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            idx = (0, 1, 2, 0, 2, 3) if np.cross(q[1] - q[0], q[2] - q[0]) @ n > 0 else (0, 2, 1, 0, 3, 2)
            s.raw(q, [n] * 4, [(0, 0), (.04, 0), (.04, .04), (0, .04)], idx, mat)

    def sheet(s, f, nu, nv, mat, u=1.0, v=1.0, grain_uv=False):
        """A cloth: f(a, b) gives its points for a, b in 0..1. u, v: metres it is long. It is seen from both sides."""
        P = np.array([[f(i / nu, j / nv) for i in range(nu + 1)] for j in range(nv + 1)], float)
        du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); N = np.cross(du, dv); N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9)
        w, h = CLOTH[mat][1:3] if mat in CLOTH else (1, 1)
        uv = np.array([[(i / nu * u / w, j / nv * v / h) for i in range(nu + 1)] for j in range(nv + 1)])
        idx = [q for j in range(nv) for i in range(nu) for q in ((lambda a, b: (a, a + 1, b + 1, a, b + 1, b))(j * (nu + 1) + i, (j + 1) * (nu + 1) + i))]
        P, N, uv = P.reshape(-1, 3), N.reshape(-1, 3), uv.reshape(-1, 2)
        s.raw(P, N, uv, idx, mat); s.raw(P - N * .004, -N, uv, np.array(idx).reshape(-1, 3)[:, ::-1].reshape(-1), mat)

    def limb(s, rings, mat, sides=20, half=0.0):
        """A rounded body along a line: rings of (x, y, z, half its width, half its depth), depth along z. `half`: 1 for a flatter back."""
        R = np.array(rings, float); C = R[:, :3]; d = np.gradient(C, axis=0); z = np.array([0, 0, 1.0]); a = np.linspace(0, 2 * math.pi, sides + 1)
        side = np.cross(d, z); side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-9); deep = np.cross(side, d); deep /= np.linalg.norm(deep, axis=1, keepdims=True)
        out = np.sin(a) * np.where(np.sin(a) * deep[0, 2] > 0, 1 - .2 * half, 1)
        P = C[:, None] + side[:, None] * (np.cos(a)[None, :, None] * R[:, 3, None, None]) + deep[:, None] * (out[None, :, None] * R[:, 4, None, None])
        du = np.gradient(P, axis=1); du[:, 0] = du[:, -1] = (P[:, 1] - P[:, -2]) / 2; N = np.cross(du, np.gradient(P, axis=0)); n = np.linalg.norm(N, axis=-1, keepdims=True)
        N = np.where(n > 1e-9, N / np.maximum(n, 1e-9), 0); mid = P - C[:, None]; N *= np.sign((N * mid).sum(-1).sum()) or 1
        for j, e in ((0, -1), (-1, 1)): N[j][n[j, :, 0] < 1e-6] = unit(d[j]) * e                # a closed end
        long = np.r_[0, np.cumsum(np.linalg.norm(np.diff(C, axis=0), axis=1))]; w, h = ([q / 3 for q in CLOTH[mat][1:3]] if mat in CLOTH else (WOODEN[mat][1],) * 2 if mat in WOODEN else (1, 1))
        uv = np.stack([np.broadcast_to(a / (2 * math.pi) * round(max(1, 2 * math.pi * R[:, 3].max() / w) * 4) / 4, P.shape[:2]), np.broadcast_to((long / h)[:, None], P.shape[:2])], -1)
        k = sides + 1; idx = [q for j in range(len(R) - 1) for i in range(sides) for q in ((j * k + i, j * k + i + 1, (j + 1) * k + i + 1), (j * k + i, (j + 1) * k + i + 1, (j + 1) * k + i))]
        P, N, idx = P.reshape(-1, 3), N.reshape(-1, 3), np.array(idx); f = np.cross(P[idx[:, 1]] - P[idx[:, 0]], P[idx[:, 2]] - P[idx[:, 0]])
        if (f * N[idx].sum(1)).sum() < 0: idx = idx[:, ::-1]
        s.raw(P, N, uv.reshape(-1, 2), idx.reshape(-1), mat)

    def ball(s, at, r, mat="wood", sides=14): s.limb([(at[0], at[1] + r * -math.cos(b), at[2], r * math.sin(b), r * math.sin(b)) for b in np.linspace(0, math.pi, 9)], mat, sides)

    def sign(s, name, at, wide, facing="n", thick=.04, lean=0.0, frame="wood"):
        """A piece of the sheet of signs on a board, its middle at `at`. facing: n (to -z), s, or u (lying, read from -z)."""
        x, y, w, h = SIGNS[name]; high = wide * h / w; S = 2048
        u0, u1, v0, v1 = (x + 2) / S, (x + w - 2) / S, 1 - (y + h - 2) / S, 1 - (y + 2) / S
        a = np.asarray(at, float); up = np.array([0, math.cos(lean), math.sin(lean)]); n = np.array([0, math.sin(lean), -math.cos(lean)]); r = np.array([-1., 0, 0])
        if facing == "s": n, r, up = -n * (1, -1, 1), -r, up * (1, 1, -1)
        if facing == "u": n, up = np.array([0, 1., 0]), np.array([0, 0, 1.])
        q = [a + n * thick / 2 + r * i * wide / 2 + up * j * high / 2 for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        idx = (0, 1, 2, 0, 2, 3) if np.cross(q[1] - q[0], q[2] - q[0]) @ n > 0 else (0, 2, 1, 0, 3, 2)
        s.raw(q, [n] * 4, [(u0, v0), (u1, v0), (u1, v1), (u0, v1)], idx, "signs")
        if thick < .02: return
        for i, j, hw, hh in ((1, 0, 0, high), (-1, 0, 0, high), (0, 1, wide, 0), (0, -1, wide, 0)):       # a frame round it
            m = a + r * i * wide / 2 + up * j * high / 2; e = up * hh / 2 if i else r * (hw / 2 + .02); s.beam(m - e, m + e, thick + .012, frame)

    def ring(s, at, R, r, axis="x", mat="white", sides=22, thick=8):
        a = np.linspace(0, math.tau, sides, endpoint=False); at = np.asarray(at, float)
        e = {"x": lambda t: (0, math.cos(t), math.sin(t)), "y": lambda t: (math.cos(t), 0, math.sin(t)), "z": lambda t: (math.cos(t), math.sin(t), 0)}[axis]
        s.tube([at + R * np.array(e(t)) for t in a], r, thick, mat, closed=True)

    def coil(s, at, R=.28, r=.022, turns=5, layers=1, mat="rope"):
        """A rope laid down in a ring."""
        rng = random.Random(repr(at)); pts = []
        for i in range(turns * layers * 14):
            t = i / 14; k = R + r * 1.6 * math.sin(t * 2.1 + rng.random() * .3); pts.append((at[0] + k * math.cos(t * math.tau), at[1] + r + 2 * r * t / layers * .8, at[2] + k * math.sin(t * math.tau)))
        s.tube(pts, r, 6, mat)

    def bottle(s, x, y, z, h=.22, r=.035, mat="cloth_green"):
        s.lathe((x, y, z), "y", [(0, 0), (0, r), (h * .6, r), (h * .75, r * .4), (h, r * .4), (h, 0)], 10, mat)


class Town:
    def __init__(s):
        s.groups = defaultdict(lambda: Shape(3)); s.since = ""; s.frames = [(0, 0, 0, 0)]
        s.out = dict(solids=[], props=[], lamps=[], places=[], folk=[], signs=[]); s.rng = random.Random(7)

    @property
    def m(s): return s.groups[s.since]

    def at(s, x, y, z, yaw=0):
        s.frames.append((x, y, z, yaw)); s.stack()
        return s

    def stack(s):
        for g in s.groups.values(): g.stack = [(np.eye(3), np.zeros(3))]
        for g in s.groups.values(): g.push(*s.frames[-1])

    def __enter__(s): return s
    def __exit__(s, *a): s.frames.pop(); s.stack()

    def when(s, since):
        s.since = since; g = s.groups[since]; g.stack = [(np.eye(3), np.zeros(3))]; g.push(*s.frames[-1])

    def world(s, p):
        x, y, z, yaw = s.frames[-1]; a = math.radians(yaw); c, n = math.cos(a), math.sin(a)
        return [round(v, 3) for v in (x + c * p[0] + n * p[2], y + p[1], z - n * p[0] + c * p[2])]

    def put(s, kind, d):
        if s.since: d["since"] = s.since
        s.out[kind].append(d)

    def solid(s, lo, hi):
        a, b = np.array(s.world(lo)), np.array(s.world(hi)); s.put("solids", dict(lo=np.minimum(a, b).round(3).tolist(), hi=np.maximum(a, b).round(3).tolist()))

    def prop(s, model, x, y, z, yaw=0, tilt=(0, 0), scale=1, solid=None):
        d = dict(model=f"models/{model}.glb", at=s.world((x, y, z)), yaw=round((yaw + s.frames[-1][3]) % 360, 2))
        if tilt != (0, 0): d["tilt"] = list(tilt)       # degrees about its own x and z, before the yaw
        if scale != 1: d["scale"] = scale
        s.put("props", d)
        if solid: s.solid((x - solid[0] / 2, y, z - solid[2] / 2), (x + solid[0] / 2, y + solid[1], z + solid[2] / 2))

    def item(s, name, x, y, z, yaw=None, tilt=(0, 0), scale=1): s.prop("props/item_" + name, x, y, z, s.rng.uniform(-40, 40) if yaw is None else yaw, tilt, scale)

    def lamp(s, x, y, z, hang=None, power=7.0, radius=8.0, kind="lamp"):
        """A tin shade on a cable; `hang`: where the cable is tied."""
        m = s.m; hang = HIGH - .3 if hang is None else hang
        m.tube([(x, y + .16, z), (x, hang, z)], .008, 5, "black")
        m.lathe((x, y, z), "y", [(.17, 0), (.17, .035), (.12, .05), (.01, .19), (0, .195), (.012, .18), (.10, .045)], 18, "zinc")
        m.lathe((x, y - .01, z), "y", [(0, 0), (.012, .035), (.05, .046), (.09, .03)], 10, "bulb")
        s.put("lamps", dict(at=s.world((x, y - .06, z)), power=power, radius=radius, kind=kind))

    def person(s, who, x, z, yaw, does, y=0.0, role="", route=None):
        d = dict(who=who, at=s.world((x, y, z)), yaw=round((yaw + s.frames[-1][3]) % 360, 2), does=does)
        if role: d["role"] = role
        if route: d["route"] = [s.world((a, 0, b)) for a, b in route]
        s.put("folk", d)

    def place(s, key, name, page, stand, eye, look, wide=3.0, detail="", sound=""):
        """Where you can open a page. stand: in front of it; eye and look: the view while the page is open."""
        d = dict(key=key, name=name, page=page, at=s.world(stand), eye=s.world(eye), look=s.world(look), wide=wide)
        if detail: d["detail"] = detail
        s.put("places", d)


# ---------------------------------------------------------------------------------------------------------------- the ship
def ship(t):
    m = t.m
    for z in np.arange(BOW, STERN, 4.0):                              # in pieces, so that lights reach each of them well
        z1 = min(z + 4, STERN)
        for x in (-9, -4.5, 0, 4.5): m.face([(x, 0, z), (x, 0, z1), (x + 4.5, 0, z1), (x + 4.5, 0, z)], (0, 1, 0), "deck")
        for k in (-1, 1):
            for y0, y1, mat in ((0, 1.36, "hull_green"), (1.36, HIGH, "hull_in")): m.face([(k * HALF, y0, z), (k * HALF, y0, z1), (k * HALF, y1, z1), (k * HALF, y1, z)], (-k, 0, 0), mat)
            m.face([(0, HIGH, z), (0, HIGH, z1), (k * HALF, HIGH, z1), (k * HALF, HIGH, z)], (0, -1, 0), "hull_in")
    t.solid((-HALF - .5, -1, BOW), (HALF + .5, 0, STERN + .5))
    for k in (-1, 1): t.solid((k * HALF, 0, BOW), (k * (HALF + .5), HIGH, STERN))
    t.solid((-HALF, 0, STERN), (HALF, HIGH, STERN + .5)); t.solid((-HALF, HIGH, BOW), (HALF, HIGH + .5, STERN))
    frames = np.arange(BOW + FRAME, STERN - .5, FRAME)
    for i, z in enumerate(frames):
        for k in (-1, 1):
            m.box((k * HALF, 0, z - .012), (k * (HALF - .15), HIGH, z + .012), .004, "hull_in"); m.box((k * (HALF - .15), 0, z - .08), (k * (HALF - .165), HIGH - .3, z + .08), .004, "hull_in")
            m.prism([(k * (HALF - .2), HIGH - .3), (k * (HALF - 1.1), HIGH - .3), (k * (HALF - .2), HIGH - 1.2)], "z", z - .01, z + .01, "hull_in")
        m.box((-HALF, HIGH - .3, z - .012), (HALF, HIGH, z + .012), .004, "hull_in", skip="t"); m.box((-HALF, HIGH - .315, z - .09), (HALF, HIGH - .3, z + .09), .004, "hull_in")
    for k, zs in POSTS.items():                                       # posts that carry the deck above
        for z in zs:
            x = k * AISLE
            m.lathe((x, 0, z), "y", [(0, 0), (0, .17), (.03, .17), (.03, .085), (HIGH - .33, .085), (HIGH - .33, .16), (HIGH - .3, .16)], 16, "hull_green")
            m.lathe((x, .99, z), "y", [(i * .015, .098 if i % 2 == 0 else .116) for i in range(23)], 14, "rope")   # rope round it, where cars used to scrape
            t.solid((x - .1, 0, z - .1), (x + .1, 3, z + .1))
    for k in (-1, 1): m.box((k * (HALF + .03), -2.4, BOW), (k * (HALF + .25), HIGH + .25, STERN), .01, "hull_green")      # the ship's own thickness: it keeps the sun out
    m.box((-HALF - .25, HIGH + .03, BOW - .5), (HALF + .25, HIGH + .25, STERN + .25), .01, "hull_green"); m.box((-HALF, -2.4, STERN + .08), (HALF, HIGH, STERN + .3), .01, "hull_green")
    for x in (-2.4, 2.4): m.box((x - .012, HIGH - .22, BOW), (x + .012, HIGH, STERN), .004, "hull_in", skip="tns")
    for x, r, mat in ((-6.9, .07, "hull_green"), (-6.65, .045, "zinc"), (6.8, .09, "hull_in"), (7.1, .04, "brass")):        # pipes under the deck above
        m.tube([(x, HIGH - .42, BOW + .3), (x, HIGH - .42, STERN - .3)], r, 10, mat)
    for x in (-3.4, 3.5):                                             # a tray of cables
        m.box((x - .16, HIGH - .36, BOW + .2), (x + .16, HIGH - .34, STERN - .2), .004, "zinc")
        for i, r in enumerate((.018, .024, .014, .02)): m.tube([(x - .1 + i * .06, HIGH - .33 + r + .012 * math.sin(z * 1.3 + i), z) for z in np.arange(BOW + .2, STERN, 1.6)], r, 6, "black")
    for i, z in enumerate(np.arange(BOW + FRAME * 1.5, STERN - 1, FRAME)):   # portholes, with the grey day behind them
        for k in (-1, 1):
            m.ring((k * (HALF - .02), 3.75, z), .265, .035, "x", "brass", 24, 8)
            q = [(k * (HALF - .02), 3.75 + .23 * math.cos(a), z + .23 * math.sin(a)) for a in np.linspace(0, math.tau, 20, endpoint=False)]; m.face(q if k > 0 else q[::-1], (-k, 0, 0), "day")
    # Stern: a watertight door with a wheel, stairs to the cabins behind it, lockers for lifejackets.
    for x0, x1 in ((-9, -1), (1, 9)): m.face([(x0, 0, STERN), (x1, 0, STERN), (x1, HIGH, STERN), (x0, HIGH, STERN)], (0, 0, -1), "hull_in")
    m.face([(-1, 2.4, STERN), (1, 2.4, STERN), (1, HIGH, STERN), (-1, HIGH, STERN)], (0, 0, -1), "hull_in")
    for x0, x1, y0, y1 in ((-1.12, -.95, 0, 2.5), (.95, 1.12, 0, 2.5), (-1.12, 1.12, 2.35, 2.52)): m.box((x0, y0, STERN - .08), (x1, y1, STERN + .05), .02, "hull_green")
    m.box((-.95, .06, STERN - .02), (.95, 2.35, STERN + .06), .04, "hull_green")
    m.ring((0, 1.25, STERN - .12), .20, .018, "z", "brass"); m.tube([(-.2, 1.25, STERN - .12), (.2, 1.25, STERN - .12)], .012, 6, "brass"); m.tube([(0, 1.05, STERN - .12), (0, 1.45, STERN - .12)], .012, 6, "brass")
    m.sign("staithe", (0, 3.5, STERN - .06), 5.2, frame="green")
    # Bow: a wall round the opening, the ramp that is let down on the silt, its rams, and the visor folded up outside.
    W, H = 4.1, 4.3
    for k in (-1, 1):
        for y0, y1, mat in ((0, 1.36, "hull_green"), (1.36, HIGH, "hull_in")): m.face([(k * W, y0, BOW), (k * HALF, y0, BOW), (k * HALF, y1, BOW), (k * W, y1, BOW)], (0, 0, 1), mat)
        m.box((k * W, 0, BOW - .55), (k * (W + .35), HIGH, BOW + .12), .05, "hull_green"); t.solid((k * W, 0, BOW - .5), (k * HALF, HIGH, BOW))
        m.tube([(k * (W + .1), 2.9, BOW + .3), (k * 3.75, -.25, BOW - 5.2)], .07, 10, "zinc"); m.tube([(k * (W + .1), 2.9, BOW + .3), (k * 3.95, 1.5, BOW - 2.2)], .11, 12, "hull_green")
        m.face([(k * W, -2.4, BOW - .55), (k * 9.6, -2.4, BOW - .2), (k * 9.6, 9.5, BOW - .2), (k * W, 9.5, BOW - .55)], (0, 0, -1), "hull_green")
    m.face([(-W, H, BOW), (W, H, BOW), (W, HIGH, BOW), (-W, HIGH, BOW)], (0, 0, 1), "hull_in"); m.box((-W, H, BOW - .55), (W, H + .3, BOW + .12), .05, "hull_green")
    m.box((-W, H + .1, BOW - 3.6), (W, H + .5, BOW - .4), .1, "hull_green")
    end = BOW - 8.2; top = lambda z: SILT * (BOW - z) / (BOW - end)
    m.prism([(BOW, 0), (end, SILT + .04), (end - .3, SILT - .12), (BOW, -.35)], "x", -3.75, 3.75, "deck")
    for z in np.arange(BOW - .8, end, -.62): m.box((-3.5, top(z) - .02, z - .03), (3.5, top(z) + .035, z + .03), .01, "wood", skip="b")
    for k in (-1, 1): m.prism([(BOW, .16), (end, SILT + .2), (end, SILT - .1), (BOW, -.35)], "x", k * 3.75, k * 3.9, "hull_green")
    for z in (BOW - 1, BOW - 3.5, BOW - 6): t.solid((-4.2, top(z - 1.3) - .5, z - 1.3), (4.2, top(z) - .02, z + 1.2))
    t.solid((-4.3, -2, BOW - 2.6), (4.3, 4, BOW - 2.4))               # as far as you go without setting out
    for k in (-1, 1): t.solid((k * 4.0, -2, BOW - 2.6), (k * (W + .4), 4, BOW))


def outside(t):
    """What the bow looks out on: silt with pools, the way marked with stakes, the Flats beyond it."""
    m = t.m; g = np.linspace(-1, 1, 41); xs = np.sign(g) * (np.abs(g) ** 2.2 * 380 + np.abs(g) * 20); zs = BOW - np.linspace(0, 1, 41) ** 2.4 * 420
    rng = np.random.default_rng(4)
    ripple = lambda x, z: SILT - .08 + .10 * np.sin(x * .31 + np.sin(z * .17) * 2) * np.sin(z * .23) + .05 * np.sin(x * .9 + z * .6) - .22 * np.exp(-((x - 9 - 3 * np.sin(z * .1)) / 5) ** 2) - .20 * np.exp(-((x + 14 + 4 * np.sin(z * .07)) / 6) ** 2)
    P = np.array([[(x, ripple(x, z), z) for x in xs] for z in zs]); du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); N = np.cross(dv, du); N *= np.sign(N[..., 1:2]); N /= np.linalg.norm(N, axis=-1, keepdims=True)
    idx = [q for j in range(40) for i in range(40) for q in ((lambda a, b: (a, a + 1, b + 1, a, b + 1, b))(j * 41 + i, (j + 1) * 41 + i))]
    idx = np.array(idx).reshape(-1, 3); Q = P.reshape(-1, 3); up = np.cross(Q[idx[:, 1]] - Q[idx[:, 0]], Q[idx[:, 2]] - Q[idx[:, 0]])[:, 1] > 0
    idx = np.where(up[:, None], idx, idx[:, ::-1]); m.raw(Q, N.reshape(-1, 3), np.c_[Q[:, 0] / 6, -Q[:, 2] / 6], idx.reshape(-1), "silt")
    y = SILT - .17
    m.raw([(-380, y, BOW - 1), (380, y, BOW - 1), (380, y, BOW - 420), (-380, y, BOW - 420)], [(0, 1, 0)] * 4, [(0, 0), (1, 0), (1, 1), (0, 1)], (0, 1, 2, 0, 2, 3), "water")
    for i in range(16):
        for k in (-1, 1):
            z = BOW - 11 - i * 5.5 + rng.uniform(-.6, .6); x = k * (4.6 + .05 * i) + 2.2 * math.sin(i * .28); h = rng.uniform(1.5, 2.1); lean = rng.uniform(-.12, .12, 2)
            m.beam((x, SILT - .3, z), (x + lean[0], SILT + h, z + lean[1]), .10)
            if i < 15: m.tube([(x + (lean[0] * .8) * (1 - a) + a * (.05 * k + 2.2 * (math.sin((i + 1) * .28) - math.sin(i * .28))), SILT + h * .8 - .9 * a * (1 - a), z - a * 5.5) for a in np.linspace(0, 1, 6)], .014, 4, "rope")
    t.prop("env/prop_skiff", -8.5, SILT, BOW - 15, 65, (0, 8)); t.prop("env/prop_channel_buoy", 13, SILT - .1, BOW - 34, 20); t.prop("env/prop_wreck_ribs", -24, SILT, BOW - 60, 40)
    t.prop("env/landmark_shore_drum_far", 60, SILT, BOW - 210, 15); t.prop("env/prop_pots", 7, SILT, BOW - 11, 30); t.prop("env/prop_net_heap", 8.4, SILT, BOW - 12.4, 80); t.prop("env/prop_post_a", -13, SILT, BOW - 27, 0)


# --------------------------------------------------------------------------------------------------------------- the stalls
def stall(t, wide, back, sign, cloth, deep=4.1, walls=2.35, front="cream", gap=0.0, board=2.1):
    """Counter, back wall, sides, awning and board. `gap`: metres at the +x end where the counter leaves a way through."""
    m = t.m; a = wide / 2; b = a - gap
    m.plank((-a, 0, deep - .06), (a, 3.0, deep), back, "y"); m.plank((-a, 2.96, deep - .14), (a, 3.06, deep + .02), "wood", "x")
    for k in (-1, 1):
        m.plank((k * a - .03, 0, .95), (k * a + .03, walls, deep), back, "y"); m.plank((k * a - .06, walls, .9), (k * a + .06, walls + .07, deep), "wood", "z"); t.solid((k * a - .1, 0, 0), (k * a + .1, 2.6, deep + .3))
        m.plank((k * a - .06, 0, .02), (k * a + .06, 2.72, .14), "wood", "y"); m.plank((k * a - .06, 0, .85), (k * a + .06, 3.45, .97), "wood", "y")
        m.beam((k * a, 2.25, .1), (k * a, 2.78, .85), .06)
    if front:
        m.plank((-a + .06, .08, .08), (b - .06, .90, .13), front, "y"); m.plank((-a, 0, .06), (b, .09, .15), "wood", "x"); m.plank((-a - .05, .90, -.06), (b + .05, .96, .68), "wood", "x", .015)
        m.plank((-a + .1, .42, .15), (b - .1, .45, .62), "wood", "x"); t.solid((-a, 0, -.05), (b, 2.6, .68)); t.solid((-a, 0, deep - .1), (a, 3, deep + .3))
    n = 26
    drop = lambda u, v: (-a - .12 + u * (wide + .24), 3.42 - .82 * v - .10 * math.sin(v * math.pi) - .02 * (1 - math.cos(u * math.tau * 5)) * v, .92 - 1.85 * v)
    m.sheet(drop, n, 7, cloth, wide + .24, 2.0)
    m.sheet(lambda u, v: (-a - .12 + u * (wide + .24), 2.60 - .02 * (1 - math.cos(u * math.tau * 5)) - v * (.15 + .07 * abs(math.sin(u * math.pi * wide * 2))), -.93 - .015 * v), int(wide * 12), 1, cloth, wide + .24, .22)
    m.beam((-a - .12, 2.585, -.92), (a + .12, 2.585, -.92), .045)
    for k in (-1, 1): m.beam((k * a, 2.72, .08), (k * a, 2.58, -.92), .05)
    m.sign(sign, (0, 3.72, .80), board, thick=.05, lean=-.06)
    for x in (-board * .4, board * .4): m.beam((x, 3.0, .9), (x, 3.62, .86), .05)


def shelf(m, x0, x1, y, z, deep=.32):
    m.plank((x0, y, z - deep), (x1, y + .035, z), "wood", "x")
    for x in np.linspace(x0 + .15, x1 - .15, max(2, int((x1 - x0) / 1.1))): m.beam((x, y - .02, z - deep + .05), (x, y - .22, z - .02), .035)


def crate(m, x, y, z, w=.6, h=.38, d=.42, yaw=0, mat="wood"):
    m.push(x, y, z, yaw)
    for k in range(3):
        a, b = h * k / 3 + .008, h * (k + 1) / 3 - .008
        for s in (-1, 1): m.plank((-w / 2, a, s * d / 2 - .01), (w / 2, b, s * d / 2 + .01), mat, "x", .004); m.plank((s * w / 2 - .01, a, -d / 2), (s * w / 2 + .01, b, d / 2), mat, "z", .004)
    for i in (-1, 1):
        for j in (-1, 1): m.plank((i * (w / 2 - .03) - .025, 0, j * (d / 2 - .03) - .025), (i * (w / 2 - .03) + .025, h, j * (d / 2 - .03) + .025), mat, "y", .004)
    m.plank((-w / 2, .005, -d / 2), (w / 2, .025, d / 2), mat, "x", .004); m.pop()


def table(t, x, z, w, d, h=.78, yaw=0, mat="wood", solid=True):
    m = t.m; m.push(x, 0, z, yaw); m.plank((-w / 2, h - .05, -d / 2), (w / 2, h, d / 2), mat, "x")
    for i in (-1, 1):
        for j in (-1, 1): m.plank((i * (w / 2 - .09) - .04, 0, j * (d / 2 - .09) - .04), (i * (w / 2 - .09) + .04, h - .05, j * (d / 2 - .09) + .04), mat, "y", .006)
        m.plank((i * (w / 2 - .09) - .02, .16, -d / 2 + .1), (i * (w / 2 - .09) + .02, .22, d / 2 - .1), mat, "z", .004)
    m.plank((-w / 2 + .1, .17, -.03), (w / 2 - .1, .23, .03), mat, "x", .004); m.pop()
    if solid: r = (w, d) if yaw % 180 == 0 else (d, w); t.solid((x - r[0] / 2, 0, z - r[1] / 2), (x + r[0] / 2, h, z + r[1] / 2))


def breaker(t):
    stall(t, 6.2, "green", "breaker", "awning2", front="green", gap=0); m = t.m
    for n, x, z in (("drover_core", -2.5, .3), ("picker_core", -2.15, .42), ("fan_motor", -1.75, .25), ("wheel_motor", -1.4, .40), ("copper_cable", 1.35, .30), ("bolts", 1.75, .38), ("shell_plate", 2.25, .28), ("wiring", 2.7, .42)): t.item(n, x, .96, z)
    # Scales, to weigh scrap with
    m.lathe((.95, .96, .36), "y", [(0, 0), (0, .10), (.03, .10), (.04, .02), (.30, .016), (.31, 0)], 14, "brass"); m.tube([(.70, 1.24, .36), (1.20, 1.28, .36)], .010, 6, "brass")
    for x, y in ((.70, 1.24), (1.20, 1.28)):
        m.lathe((x, y - .20, .36), "y", [(0, 0), (.005, .075), (.02, .085), (.018, .075), (.008, 0)], 14, "brass")
        for a in (0, 2.09, 4.18): m.tube([(x + .08 * math.cos(a), y - .18, .36 + .08 * math.sin(a)), (x, y, .36)], .002, 3, "brass")
    shelf(m, -2.9, 2.9, 1.55, 4.02, .42); shelf(m, -2.9, 2.9, 2.2, 4.02, .36)
    row = ["fan_motor", "pump_valve", "battery", "wheel_motor", "gun_coil", "capacitor_bank", "power_cell", "copper_cable", "pulse_emitter", "rocket_motor", "camera_glass", "ceramic_plate", "shell_plate", "wiring", "battery", "fan_motor"]
    for i, n in enumerate(row):
        t.item(n, -2.65 + i % 8 * .75, 1.585 if i < 8 else 2.235, 3.82, scale=1.25)
    # A half-stripped machine behind the counter, and what came off others
    t.prop("env/old_drover_hull", -1.75, .55, 2.95, 200); m.plank((-2.7, .5, 2.4), (-.8, .56, 3.5), "wood", "x"); [m.plank((x - .05, 0, z - .05), (x + .05, .5, z + .05), "wood", "y") for x in (-2.6, -.9) for z in (2.5, 3.4)]
    t.prop("env/old_bulwark_wheels", 1.9, .15, 3.0, 25); t.prop("env/prop_barrel_a", 2.65, .1, 1.45, 0); t.prop("env/old_shells", 1.7, .75, 3.15, 170); t.prop("env/old_picker", -2.2, 2.6, 3.8, 15)
    m.sign("prices", (-2.55, 1.62, 1.02), .62, lean=-.08); crate(m, .55, 0, 3.5, .7, .4, .5, 8); crate(m, .6, .4, 3.5, .6, .36, .45, -10); t.item("copper_cable", .6, .5, 3.5)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("breaker", -.1, 1.10, 180, "tend", role="breaker")
    t.place("breaker", "Breaker's yard", "Trade", (0, 0, -1.25), (-.3, 1.72, -1.35), (-.05, 1.40, 1.4), 3.0, "breaker")
    # Scrap in front of it
    t.prop("env/prop_tyres", 3.75, .12, .5, 20, solid=(1.2, 1, 1)); t.prop("env/old_gantry_wheel", -3.95, .3, .75, 90, solid=(1.1, 1.8, 1.2))


def gunsmith(t):
    stall(t, 6.0, "wood", "gunsmith", "awning", front="green"); m = t.m
    for y in (1.42, 2.02): m.plank((-2.7, y, 3.93), (2.7, y + .09, 4.0), "black", "x")
    for y in (1.42, 2.02): m.box((-2.7, y, 3.90), (2.7, y + .08, 4.02), .01, "slate")
    for g, x, y in (("halyard", -1.75, 2.16), ("scupper", .05, 2.16), ("sprat", 1.75, 2.18), ("longshore", -1.55, 1.56), ("windlass", .55, 1.56)):
        t.prop("stage-03/" + g, x, y, 3.84, 90)
        for d in (-.18, .2): m.beam((x + d, y - .10, 4.0), (x + d, y - .08, 3.8), .025, "wood")
    t.prop("stage-03/bodkin", 1.75, 1.62, 3.84, 90); t.prop("stage-03/fid", 2.3, 1.62, 3.84, 90)
    m.box((-2.05, .96, .1), (-.85, .966, .58), .002, "cloth_green"); t.prop("stage-03/gaff", -1.45, 1.03, .34, 90, (0, 90))
    t.prop("props/item_longshore_round", .5, .96, .3, 20); t.prop("props/item_longshore_round", .62, .96, .36, 35); t.item("gun_barrels", 1.15, .96, .36); t.item("weapon_drawing", 1.75, .96, .32, 10); t.item("tools", 2.35, .96, .4); t.item("gun_coil", -2.45, .96, .4); t.item("camera_glass", -.35, .96, .28)
    table(t, 1.7, 3.35, 2.2, .7, .86); t.item("tools", 1.0, .86, 3.4); t.item("gun_barrels", 1.6, .86, 3.4); t.item("bolts", 2.2, .86, 3.25)
    for i in range(4): crate(m, -2.35 + i % 2 * .72, (i // 2) * .34, 3.55, .64, .32, .42, 3 * i - 4, "green")
    m.sign("map", (-2.35, 1.62, 1.03), .95, lean=-.06)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("gunsmith", .1, 1.10, 180, "tend", role="gunsmith")
    t.place("gunsmith", "Gunsmith", "Trade", (0, 0, -1.25), (-.2, 1.72, -1.35), (.1, 1.40, 1.4), 3.0, "gunsmith")


def chandler(t):
    stall(t, 6.0, "cream", "chandler", "awning", front="wood"); m = t.m
    for y in (1.0, 1.55, 2.1): shelf(m, -2.85, 2.85, y, 4.02, .36)
    things = ["tinned_food", "medicine", "tinned_food", "books", "tools", "tinned_food", "medicine", "books", "tinned_food", "battery"]
    for r, y in enumerate((1.035, 1.585, 2.135)):
        for i in range(10):
            n = things[(i * 3 + r * 2) % 10]; x = -2.6 + i * .575
            if n in ("tinned_food", "medicine"):
                for k in range(3): t.item(n, x - .12 + .13 * k, y, 3.82 + .05 * (k % 2), scale=1.15)
            else: t.item(n, x, y, 3.84, scale=1.3)
    for i, x in enumerate((-2.55, 2.35, 1.85)): m.coil((x, .96, .32), .16, .018, 4, 2)
    t.prop("env/town_oil_lamp", -1.95, .96, .34, 10); t.prop("env/town_boots", 1.35, .96, .34, -15); t.prop("props/gadget_decoy_bell", -1.5, .96, .40, 0); t.prop("props/gadget_fog_pot", .95, .96, .4, 0)
    t.prop("env/town_crate_goods", -2.4, 0, -.55, 6, solid=(.7, .6, .5)); t.prop("env/town_crate_goods", -1.6, 0, -.5, -4, solid=(.7, .6, .5)); t.prop("env/prop_barrel_a", 2.55, .1, -.5, 40, solid=(.6, 1, .6))
    for i, x in enumerate(np.linspace(-2.2, 2.2, 6)):                  # what hangs along the front of the awning
        if i in (1, 4): m.ring((x, 2.28, -.2), .24, .05, "z", "white"); [m.tube([(x + .24 * math.cos(a + d), 2.28 + .24 * math.sin(a + d), -.2) for d in (-.16, -.05, .05, .16)], .054, 8, "cloth_green") for a in (.78, 2.35, 3.93, 5.5)]
        else: m.tube([(x, 2.6, -.2)] + [(x + .13 * math.sin(a), 2.32 + .20 * math.cos(a), -.2 + .02 * math.sin(3 * a)) for a in np.linspace(0, math.tau * 3, 66)], .016, 6, "rope")
    crate(m, -2.3, 0, 3.3, .7, .42, .5, 5); crate(m, 2.2, 0, 3.2, .7, .42, .5, -8); crate(m, 2.25, .42, 3.2, .6, .36, .45, 7)
    t.lamp(-.75, 2.42, .30, 3.0, 2.6, kind="stall"); t.lamp(1.5, 2.5, 2.2, 4.8, 5.5, 7, kind="stall"); t.person("chandler", -.1, 1.10, 180, "tend", role="chandler")
    t.place("chandler", "Ship's chandler", "Trade", (0, 0, -1.25), (-.3, 1.72, -1.35), (-.05, 1.40, 1.4), 3.0, "chandler")


# ------------------------------------------------------------------------------------------------------------ the workshops
def room(t, wide, back, sign, deep=4.1, walls=2.5, board=1.7):
    """Open to the aisle: back wall, sides, a beam across the front with the board on it."""
    m = t.m; a = wide / 2
    m.plank((-a, 0, deep - .06), (a, 3.0, deep), back, "y"); m.plank((-a, 2.96, deep - .14), (a, 3.06, deep + .02), "wood", "x"); t.solid((-a, 0, deep - .1), (a, 3, deep + .3))
    m.plank((-a, .0, .0), (a, .035, deep - .06), "wood", "x", .01)                                    # a wooden floor on the deck
    for k in (-1, 1):
        m.plank((k * a - .03, 0, .5), (k * a + .03, walls, deep), back, "y"); m.plank((k * a - .06, walls, .45), (k * a + .06, walls + .07, deep), "wood", "z"); m.plank((k * a - .07, 0, .02), (k * a + .07, 3.15, .16), "wood", "y"); t.solid((k * a - .1, 0, 0), (k * a + .1, 2.6, deep + .3))
        m.beam((k * a, 2.5, .09), (k * (a - .55), 3.02, .09), .07)
    m.plank((-a - .2, 3.0, 0), (a + .2, 3.17, .18), "wood", "x"); m.sign(sign, (0, 3.42, .02), board, thick=.05)


def gun_bench(t):
    room(t, 5.6, "wood", "gun_bench"); m = t.m
    t.prop("props/home_gun_bench", -1.15, .035, 3.45, 180, solid=(2.3, 1.05, .85)); t.prop("props/home_upgrade_table", 1.45, .035, 3.45, 180, solid=(1.8, 1, .8))
    t.prop("stage-03/halyard", -1.2, 1.09, 3.35, 90, (0, 90)); m.box((-1.9, 1.036, 3.12), (-.5, 1.043, 3.56), .002, "cloth_green")
    t.prop("env/town_stool", -.1, .035, 2.4, 20); t.lamp(-1.1, 2.35, 3.0, 4.8, 5.5, 6, kind="room"); t.lamp(1.4, 2.35, 3.0, 4.8, 5.5, 6, kind="room"); crate(m, -2.35, .035, 1.4, .6, .36, .42, 90, "green"); crate(m, -2.35, .395, 1.4, .6, .36, .42, 86, "green")
    t.when("gun_bench 2"); m = t.m                                    # a drill, and drawers for sights and magazines
    m.box((2.15, .035, 1.15), (2.7, .30, 1.75), .03, "hull_green"); m.lathe((2.5, .3, 1.45), "y", [(0, .06), (1.35, .06)], 14, "zinc"); m.box((2.15, 1.35, 1.27), (2.68, 1.72, 1.63), .05, "hull_green"); m.lathe((2.24, 1.0, 1.45), "y", [(0, .012), (.12, .02), (.35, .035)], 10, "zinc")
    m.lathe((2.3, .82, 1.45), "y", [(0, .02), (0, .17), (.04, .17), (.04, 0)], 18, "iron"); t.solid((2.1, 0, 1.1), (2.7, 1.8, 1.8)); shelf(m, -2.6, -.2, 2.35, 4.02, .3)
    for i in range(6): m.box((-2.5 + i * .37, 2.385, 3.76), (-2.17 + i * .37, 2.60, 3.99), .01, "green"); m.box((-2.38 + i * .37, 2.46, 3.745), (-2.29 + i * .37, 2.49, 3.765), .004, "brass")
    t.when("gun_bench 3"); m = t.m                                    # a lathe, for barrels
    m.box((-2.72, .035, 1.95), (-2.15, .7, 2.95), .03, "hull_green"); m.lathe((-2.43, .95, 1.98), "z", [(0, 0), (0, .2), (.32, .2), (.32, .06), (.36, .06), (.36, 0)], 18, "hull_green"); m.tube([(-2.43, .95, 2.3), (-2.43, .95, 2.85)], .025, 10, "zinc"); m.box((-2.52, .7, 2.78), (-2.33, 1.02, 2.93), .02, "iron"); m.box((-2.6, .7, 1.95), (-2.26, .78, 2.95), .01, "zinc"); t.solid((-2.75, 0, 1.9), (-2.1, 1.2, 3))
    t.when("")
    t.person("smith", -1.15, 2.62, 0, "bench", y=.035, role="gun_bench")
    t.place("gun_bench", "Gun bench", "Build", (0, 0, -.9), (.75, 1.75, .35), (-1.0, 1.25, 3.1), 2.6, "gun_bench"); t.place("upgrade_table", "Gun levels", "Upgrades", (1.45, 0, 1.6), (.35, 1.72, 1.35), (1.4, 1.05, 3.4), 1.5, "")


def torso(m, x, y, z):
    """A cloth-covered one, stuffed, to the measure of the player's body, so that the player's vests fit it. y: of its soles."""
    m.limb([(x, y + a, z + c, w, d) for a, w, d, c in ((.93, 0, 0, -.01), (.932, .10, .07, -.01), (.96, .150, .100, -.01), (1.02, .158, .108, -.01), (1.10, .143, .100, -.015), (1.18, .140, .100, -.02),
            (1.28, .160, .118, -.02), (1.36, .172, .120, -.02), (1.42, .165, .105, -.01), (1.47, .115, .080, 0), (1.505, .070, .066, 0), (1.55, .058, .060, -.005), (1.552, 0, 0, -.005))], "cloth_straw", 28)
    m.lathe((x, y + 1.545, z - .005), "y", [(0, .066), (.006, .07), (.018, .07), (.024, .062), (.024, 0)], 20, "wood")
    for k in (-1, 1): m.tube([(x + k * w, y + a, z - .01) for a, w in ((.96, .151), (1.02, .159), (1.10, .144), (1.18, .141), (1.28, .161))], .003, 5, "cloth_red")    # its seams


def lay_figure(t, x, z, arms, legs, vest):
    """A turned wooden one with a cloth body on a round foot, wearing real parts: models/looks and the player's vests, which
    are drawn as they were made, on a body with its arms held out. So its joints are where the player's are."""
    m = t.m; y = .035 + .055
    m.lathe((x, .035, z), "y", [(0, 0), (0, .33), (.012, .34), (.036, .34), (.055, .32), (.055, 0)], 32, "wood")
    m.tube([(x, y, z + .20), (x, y + 1.02, z + .20), (x, y + 1.06, z + .17), (x, y + 1.06, z + .06)], .012, 8, "iron"); m.lathe((x, y, z + .20), "y", [(0, 0), (0, .035), (.012, .035), (.016, .014)], 14, "iron")
    torso(m, x, y, z); by = lambda rings: [(x + a, y + b, z + c, w, d) for a, b, c, w, d in rings]
    m.limb(by([(0, 1.565, -.005, .045, .045), (0, 1.585, -.02, .040, .042), (0, 1.60, -.03, .052, .060), (0, 1.63, -.035, .070, .082), (0, 1.68, -.035, .079, .094), (0, 1.73, -.03, .076, .092), (0, 1.77, -.025, .060, .074), (0, 1.79, -.025, .036, .046), (0, 1.797, -.025, 0, 0)]), "wood", 24)
    for k in (-1, 1):
        joint = lambda a, b, c, r: (m.ball((x + k * a, y + b, z + c), r), [m.lathe((x + k * a, y + b, z + c - r - .002 if e < 0 else z + c + r - .004), "z", [(0, 0), (0, .010), (.006, .010), (.006, 0)], 10, "brass") for e in (-1, 1)])
        joint(.206, 1.414, 0, .052); joint(.434, 1.218, 0, .037); joint(.67, 1.015, 0, .026); joint(.105, .925, 0, .060); joint(.105, .507, 0, .046); joint(.105, .085, .018, .030)
        bar = lambda a, b, f: m.limb([(x + k * (a[0] + (b[0] - a[0]) * u), y + a[1] + (b[1] - a[1]) * u, z + a[2] + (b[2] - a[2]) * u, r, r) for u, r in f], "wood", 18)
        bar((.206, 1.414, 0), (.434, 1.218, 0), ((.12, 0), (.121, .032), (.2, .043), (.5, .044), (.8, .035), (.879, .028), (.88, 0)))
        bar((.434, 1.218, 0), (.67, 1.015, 0), ((.09, 0), (.091, .028), (.2, .036), (.45, .035), (.8, .025), (.919, .021), (.92, 0)))
        bar((.67, 1.015, 0), (.79, .905, -.005), ((.10, 0), (.101, .018), (.3, .027), (.6, .030), (.85, .024), (.97, .012), (1.0, 0)))
        bar((.105, .925, 0), (.105, .507, 0), ((.10, 0), (.101, .050), (.2, .066), (.45, .064), (.8, .049), (.919, .040), (.92, 0)))
        bar((.105, .507, .008), (.105, .085, .018), ((.08, 0), (.081, .034), (.2, .040), (.4, .040), (.75, .029), (.939, .024), (.94, 0)))
        m.limb([(x + k * .105, y + b, z + c, w, d) for b, c, w, d in ((0, -.055, 0, 0), (.001, -.055, .040, .118), (.02, -.055, .045, .125), (.04, -.043, .042, .106), (.056, -.005, .034, .060), (.068, .014, .026, .032), (.0685, .014, 0, 0))], "wood", 20)
    for part in (f"looks/arms_{arms}", f"looks/legs_{legs}", f"stage-03/{vest}"): t.prop(part, x, y, z)
    t.solid((x - .72, 0, z - .3), (x + .72, 1.9, z + .3))


def net_loft(t):
    room(t, 5.6, "wood", "net_loft"); m = t.m
    for k, (x0, x1, y, z) in enumerate(((-2.6, 1.4, 4.35, 1.2), (-1.0, 2.6, 4.5, 2.4))):               # nets drying under the deck above
        n = 12
        for i in range(n + 1):
            u = i / n; m.tube([(x0 + (x1 - x0) * u, y - .95 * math.sin(math.pi * v) * (.7 + .3 * math.sin(u * 5 + k)) - .1, z + (v - .5) * 1.5) for v in np.linspace(0, 1, 9)], .006, 3, "leaf")
        for j in range(9):
            v = j / 8; m.tube([(x0 + (x1 - x0) * u, y - .95 * math.sin(math.pi * v) * (.7 + .3 * math.sin(u * 5 + k)) - .1, z + (v - .5) * 1.5) for u in np.linspace(0, 1, 13)], .006, 3, "leaf")
    table(t, -1.2, 3.3, 2.4, .9, .84); m.lathe((-2.2, .93, 3.35), "x", [(0, 0), (0, .09), (1.1, .09), (1.1, 0)], 14, "cloth_green"); m.lathe((-2.15, .92, 3.12), "x", [(0, 0), (0, .08), (1.0, .08), (1.0, 0)], 14, "sail")
    m.box((-.85, .84, 3.05), (-.15, .855, 3.6), .004, "cloth_blue"); t.prop("props/bandage_roll", -.45, .92, 3.5, 20); t.prop("props/bandage_roll", -.28, .92, 3.42, 60); t.prop("env/prop_net_heap", 1.9, .2, 1.3, 30)
    shelf(m, -.1, 2.7, 1.5, 4.02, .4); shelf(m, -.1, 2.7, 2.05, 4.02, .4)
    for i in range(9): m.lathe((.12 + (i % 5) * .5, 1.62 + .55 * (i // 5), 3.66), "z", [(0, 0), (0, .085), (.33, .085), (.33, 0)], 12, ["cloth_green", "sail", "cloth_blue", "cloth_straw", "cloth_red"][(i * 2) % 5])
    t.prop("env/town_stool", -.25, .035, 2.35, 15); t.lamp(-.3, 2.5, 2.5, 4.8, 4.2, 6.5, kind="room")
    t.when("net_loft 1"); t.prop("env/hall_oilskins", 1.4, .13, 3.35, 180)
    t.when("net_loft 2"); m = t.m                                     # a tailor's dummy with a vest on it
    m.lathe((2.15, .035, 2.35), "y", [(0, 0), (0, .2), (.02, .205), (.035, .19), (.05, .035), (.12, .028), (.40, .022), (.44, .032), (.48, .022), (.99, .022)], 22, "wood"); torso(m, 2.15, .085, 2.35); t.prop("stage-03/vest_50", 2.15, .085, 2.35); t.solid((1.9, 0, 2.1), (2.4, 1.8, 2.6))
    t.when("net_loft 3"); t.prop("env/town_net_rack", -2.3, .035, 1.35, 90, solid=(.6, 1.9, 2.4)); t.prop("env/town_boots", .6, .035, 2.9, 170); t.prop("env/town_boots", 1.05, .035, 2.95, 190)
    t.when("")
    t.person("netmaker", -1.2, 2.6, 0, "bench", y=.035, role="net_loft"); t.place("net_loft", "Net loft", "Workshops", (0, 0, -.9), (.8, 1.75, .3), (-.9, 1.3, 3.0), 2.6, "net_loft")


def winch_room(t):
    room(t, 5.6, "green", "winch_room"); m = t.m
    # The town's winch: a drum of cable, its motor, and hooks from the deck above
    for k in (-1, 1): m.box((-1.0 + k * .78 - .08, .035, 2.4), (-1.0 + k * .78 + .08, 1.05, 3.6), .05, "slate"); m.lathe((-1.0 + k * .68, .95, 3.0), "x", [(-.05, 0), (-.05, .62), (.05, .62), (.05, 0)], 30, "hull_green")
    m.lathe((-1.65, .95, 3.0), "x", [(0, .30), (1.3, .30)], 24, "iron")
    for i in range(20): m.ring((-1.62 + i * .065, .95, 3.0), .34, .032, "x", "rope", 24, 6)
    m.lathe((-.16, .95, 3.0), "x", [(0, .10), (.12, .10), (.12, .22), (.62, .22), (.66, .18), (.66, 0)], 20, "hull_green"); m.box((-.05, .035, 2.8), (.5, .75, 3.2), .03, "slate"); t.solid((-1.9, 0, 2.35), (.55, 1.6, 3.7))
    for x, z in ((1.3, 2.6), (2.1, 3.1)): m.tube([(x, 5.0, z), (x, 2.55, z)], .010, 5, "zinc"); m.tube([(x, 2.55, z), (x + .05, 2.45, z), (x + .07, 2.34, z), (x, 2.28, z), (x - .06, 2.33, z)], .018, 6, "zinc")
    m.coil((1.5, .035, 1.4), .32, .028, 5, 2); m.coil((2.2, .035, 2.0), .26, .022, 5, 2); t.prop("env/hall_sheave", 1.7, .1, 3.5, 185); t.lamp(-.9, 2.5, 2.5, 4.8, 6, 6.5, kind="room")
    t.when("winch_room 1"); table(t, -2.2, 1.35, 1.0, .6, .84, 90); t.item("rocket_motor", -2.2, .84, 1.1); t.item("tools", -2.2, .84, 1.6)
    t.when("winch_room 2"); t.prop("env/hall_drain_pump", 2.2, .3, 3.3, 180, solid=(1.2, 1.8, 1))
    t.when("winch_room 3"); m = t.m
    m.lathe((-1.65, 2.35, 3.55), "x", [(0, .16), (1.3, .16)], 18, "iron"); [m.ring((-1.6 + i * .065, 2.35, 3.55), .19, .03, "x", "rope", 18, 6) for i in range(19)]; [m.box((x - .04, 2.1, 3.3), (x + .04, 2.6, 4.02), .01, "slate") for x in (-1.72, -.28)]
    t.when("")
    t.person("winchman", .95, 2.35, 60, "stand", y=.035, role="winch_room"); t.place("winch_room", "Winch room", "Workshops", (0, 0, -.9), (-.5, 1.75, .1), (.75, 1.25, 2.9), 2.6, "winch_room")


def radio_room(t):
    room(t, 5.6, "green", "radio_room"); m = t.m
    m.plank((-2.6, .78, 3.2), (1.4, .84, 4.0), "wood", "x"); [m.plank((x - .04, 0, 3.25), (x + .04, .78, 3.95), "wood", "y") for x in (-2.55, -.6, 1.35)]; t.solid((-2.7, 0, 3.15), (1.45, .9, 4.1))
    # The big set
    m.box((-1.5, .84, 3.42), (-.1, 1.55, 3.95), .05, "white"); m.box((-1.43, .92, 3.40), (-.17, 1.47, 3.43), .01, "slate")
    for x in (-1.2, -.78): m.sign("dial", (x, 1.28, 3.39), .26, thick=.012)
    for i in range(6): m.lathe((-1.3 + i * .2, 1.0, 3.40), "z", [(0, .03), (-.035, .026), (-.035, 0)], 12, "cloth_green" if i == 2 else "black")
    for i in range(9): m.box((-.52 + i * .035, 1.1, 3.39), (-.505 + i * .035, 1.42, 3.402), .001, "black")
    for i in range(4): m.lathe((-1.3 + i * .06, 1.09, 3.40), "z", [(0, .01), (-.008, 0)], 8, "bulb")
    m.sign("chart", (-1.9, 2.05, 3.98), 1.25); m.sign("tides", (.62, 2.0, 3.98), .72); t.prop("env/town_radio", .55, .84, 3.65, 175); t.item("books", 1.1, .84, 3.7, scale=1.3); t.item("ledger_page", -1.9, .84, 3.5); t.prop("env/town_kettle", -2.25, .84, 3.65, 200)
    m.tube([(-.35, 1.55, 3.8), (-.3, 3.2, 3.85), (-.2, HIGH, 3.9)], .010, 5, "zinc"); m.tube([(-.2, 1.5, 3.9), (.1, 1.2, 3.97), (.5, 1.35, 3.97)], .010, 5, "black")
    t.prop("env/town_stool", -.8, .035, 2.78, 0); t.lamp(-.6, 2.45, 2.9, 4.8, 5.5, 6.5, kind="room")
    t.when("radio_room 1"); t.prop("env/hall_switch_cabinet_a", 2.1, .13, 3.5, 180, solid=(1.2, 2.1, .8))
    t.when("radio_room 2"); m = t.m; m.sign("map", (.0, 2.58, 3.97), 1.0); t.prop("env/hall_test_desk", 2.15, .13, 1.6, -90, solid=(.9, 1.2, 1.8))
    t.when("radio_room 3"); t.prop("env/hall_tide_board", -2.35, .13, 1.7, 90, solid=(.4, 1.9, 1.6))
    t.when("")
    t.person("operator", -.8, 2.80, 0, "sit_work", y=.035, role="radio_room"); t.place("radio_room", "Radio room", "Workshops", (0, 0, -.9), (.95, 1.72, .5), (-.7, 1.2, 3.2), 2.6, "radio_room")


def boathouse(t):
    m = t.m; w = 7.6; a = w / 2
    m.plank((-a, 0, 4.04), (a, 3.0, 4.1), "green", "y"); t.solid((-a, 0, 4), (a, 3, 4.4)); m.sign("boathouse", (0, 3.42, .02), 1.7, thick=.05); m.plank((-a - .2, 3.0, 0), (a + .2, 3.17, .18), "wood", "x")
    for k in (-1, 1): m.plank((k * a - .07, 0, .02), (k * a + .07, 3.15, .16), "wood", "y"); m.beam((k * a, 2.4, .09), (k * (a - .6), 3.02, .09), .07); m.plank((k * a - .03, 0, 1.6), (k * a + .03, 2.4, 4.1), "green", "y"); t.solid((k * a - .1, 0, 0), (k * a + .1, 2.5, 4.3))
    # A boat on trestles, planked by hand
    def hull(u, v, off=0.0):                                          # u along, v from the keel up over one side to the other
        bow = max(0.0, (u - .35) / .65); half = .72 * (1 - bow ** 2.6) * (.86 + .14 * min(1, u / .3)) - off; s = 2 * v - 1; top = .62 + .22 * bow ** 2; k = abs(s) ** .55
        return (-2.2 + 4.4 * u, .72 + (off) + (top - off) * abs(s) ** 1.7 + .16 * bow ** 3, 2.55 + math.copysign(half * k, s))
    m.sheet(lambda u, v: hull(u, v), 22, 14, "sail", 4.4, 2.2)
    for v in (0, 1): m.tube([hull(u, v) for u in np.linspace(0, 1, 18)], .035, 6, "cloth_green")
    q = [hull(0, v) for v in np.linspace(0, 1, 13)]; c = np.mean(q, 0); [m.face([c, q[i], q[i + 1]], (-1, 0, 0), "wood") for i in range(12)]; [m.face([c, q[i], q[i + 1]], (1, 0, 0), "wood") for i in range(12)]
    for u in (.25, .55): p = hull(u, 0), hull(u, 1); m.plank((p[0][0] - .12, 1.12, p[0][2] + .06), (p[0][0] + .12, 1.155, p[1][2] - .06), "wood", "z")
    for x in (-1.2, 1.0):
        m.plank((x - .06, .56, 1.95), (x + .06, .74, 3.15), "wood", "z")
        for z in (2.05, 3.05): m.beam((x - .25, 0, z), (x, .62, z), .07); m.beam((x + .25, 0, z), (x, .62, z), .07)
    t.solid((-2.3, 0, 1.8), (2.25, 1.6, 3.3))
    for y, k in ((2.1, 1), (1.8, -1)): m.tube([(-1.3 * k, y, 3.95), (1.0 * k, y, 3.95)], .022, 8, "wood"); m.box((1.0 * k, y - .07, 3.93), (1.55 * k, y + .07, 3.96), .01, "wood" if k > 0 else "cloth_green")
    m.ring((2.6, 2.0, 3.94), .30, .065, "z", "white"); m.coil((-3.1, 0, 1.0), .30, .026, 5, 2); t.prop("env/prop_barrel_a", 3.3, .1, 1.05, 0); crate(m, -3.2, 0, 3.5, .7, .42, .5, 4); t.lamp(-.2, 2.7, 1.7, 4.8, 7, 7.5, kind="room")
    t.when("boathouse 2"); m = t.m                                    # a motor for it
    m.box((-2.52, 1.25, 2.38), (-2.22, 1.72, 2.72), .06, "white"); m.box((-2.44, .62, 2.48), (-2.32, 1.25, 2.62), .03, "slate"); m.box((-2.60, .48, 2.50), (-2.24, .62, 2.60), .03, "slate")
    t.when("boathouse 3"); t.prop("env/prop_skiff", .4, 3.3, 3.2, 90 - 90, (180, 0)); m = t.m; [m.tube([(x, 5.0, 3.2), (x, 3.4, 3.2)], .012, 5, "rope") for x in (-1.0, 1.7)]
    t.when("")
    t.person("boatman", .9, 1.35, 0, "sand", role="boathouse"); t.place("boathouse", "Boathouse", "Workshops", (0, 0, -.9), (2.3, 1.75, -.2), (.1, 1.1, 2.5), 3.2, "boathouse")


def stores(t):
    """What is yours: shelves, a rack for the kit, a bunk."""
    room(t, 5.6, "cream", "storage", board=2.0); m = t.m
    for x0, x1 in ((-2.65, -.2),):
        for y in (.25, .95, 1.65, 2.3): m.plank((x0, y, 3.35), (x1, y + .04, 4.0), "wood", "x")
        for x in (x0 + .04, x1 - .04):
            for z in (3.4, 3.96): m.plank((x - .035, 0, z - .035), (x + .035, 2.6, z + .035), "wood", "y")
    t.solid((-2.7, 0, 3.3), (-.15, 2.6, 4.1)); r = random.Random(2)
    for j, y in enumerate((.29, .99, 1.69)):
        for i in range(3): crate(m, -2.2 + i * .78, y, 3.68, .66, .36 + .1 * r.random(), .5, r.uniform(-4, 4), r.choice(["wood", "green", "wood"]))
    for n, x, y in (("copper_cable", -2.2, 2.34), ("tools", -1.6, 2.34), ("battery", -1.05, 2.34), ("books", -.55, 2.34)): t.item(n, x, y, 3.7, scale=1.4)
    # The bunk
    m.plank((.2, .38, 3.0), (2.55, .46, 4.0), "wood", "x"); [m.plank((x - .04, .035, z - .04), (x + .04, .75 if x > 2 else .6, z + .04), "wood", "y") for x in (.25, 2.5) for z in (3.05, 3.95)]
    m.box((.27, .46, 3.06), (2.46, .60, 3.95), .05, "sail"); m.box((.24, .58, 3.03), (1.85, .66, 3.98), .035, "cloth_green"); m.box((1.95, .59, 3.2), (2.42, .74, 3.85), .06, "sail"); t.solid((.2, 0, 3), (2.6, .8, 4)); m.sign("map", (1.35, 1.85, 3.98), 1.1)
    t.prop("props/loot_case", -1.9, .035, 1.35, 90, solid=(.8, .8, 1.2)); t.prop("env/town_boots", 2.3, .035, 2.6, 160); table(t, 2.3, 1.5, 1.0, .55, .8, 90); t.prop("env/town_oil_lamp", 2.3, .8, 1.25, 0); t.item("ledger_page", 2.3, .8, 1.6, 90); t.lamp(-.6, 2.5, 2.4, 4.8, 6, 6.5, kind="room")
    t.place("stores", "Your stores", "Storage", (0, 0, -.9), (.9, 1.72, -.7), (-1.0, 1.25, 3.3), 2.6, ""); t.place("ledger", "Pages you found", "Ledger", (1.45, 0, 1.55), (1.15, 1.62, 1.15), (2.3, .85, 1.6), .8)


def fitting(t):
    """Armour to choose from on two wooden figures, helmets on a shelf, and a mirror: where you would change how you look."""
    room(t, 5.0, "green", "fitting"); m = t.m
    lay_figure(t, -1.55, 2.45, "heavy", "heavy", "vest_75"); lay_figure(t, -.10, 3.10, "light", "light", "vest_50")
    # The mirror: a cabin's, in a frame of its own
    m.plank((.75, .12, 3.52), (.84, 2.12, 3.60), "wood", "y"); m.plank((1.66, .12, 3.52), (1.75, 2.12, 3.60), "wood", "y"); m.plank((.75, 2.12, 3.50), (1.75, 2.22, 3.62), "wood", "x"); m.plank((.75, .12, 3.52), (1.75, .22, 3.60), "wood", "x")
    m.box((.84, .22, 3.55), (1.66, 2.12, 3.575), .004, "mirror"); [m.plank((x - .05, .035, 3.2), (x + .05, .12, 3.95), "wood", "z") for x in (.80, 1.70)]; t.solid((.7, 0, 3.3), (1.8, 2.2, 3.9))
    shelf(m, -2.3, .3, 1.95, 4.02, .32)
    for i, name in enumerate(("runner", "rigger", "breacher", "watcher")):                      # each on a turned block; a helmet's own height is where it is worn
        x = -2.0 + i * .66; m.lathe((x, 1.985, 3.82), "y", [(0, 0), (0, .085), (.012, .09), (.022, .085), (.032, .03), (.07, .026), (.085, .05), (.13, .066), (.19, .066), (.22, 0)], 18, "wood"); t.prop(f"looks/helmet_{name}", x, 2.05 - 1.53, 3.84, (-14, -5, 6, 14)[i])
    table(t, 2.0, 1.7, 1.2, .6, .82, 90)
    for i, mat in enumerate(("cloth_green", "sail", "cloth_blue", "cloth_straw")): m.lathe((1.98, .82, 1.32 + i * .24), "y", [(0, 0), (0, .06), (.10, .06), (.10, .05), (.095, 0)], 14, "zinc"); m.lathe((1.98, .905, 1.32 + i * .24), "y", [(0, .05), (.006, .048), (.006, 0)], 14, mat)
    t.lamp(-1.0, 3.05, 1.9, 4.8, 5.5, 6.5, kind="room"); t.lamp(1.3, 2.6, 1.8, 4.8, 3.4, 6, kind="room")
    t.place("fitting", "Fitting stand", "Looks", (0, 0, .9), (-.75, 1.66, -1.35), (-1.36, 1.30, 2.6), 2.6, "")


def notices(t):
    """What the town asks for, on a board in the middle of the way."""
    m = t.m
    for x in (-1.15, 1.15): m.plank((x - .06, 0, -.06), (x + .06, 2.72, .06), "wood", "y"); m.plank((x - .09, 0, -.4), (x + .09, .1, .4), "wood", "z")
    m.plank((-1.09, .85, -.03), (1.09, 2.1, .03), "green", "x"); m.beam((-1.35, 2.64, -.26), (-1.35, 2.86, 0), .05); m.beam((1.35, 2.64, -.26), (1.35, 2.86, 0), .05)
    for k in (-1, 1): m.face([(-1.4, 2.62, .30 * k), (1.4, 2.62, .30 * k), (1.4, 2.88, 0), (-1.4, 2.88, 0)], (0, 1, k), "cream"); m.face([(-1.4, 2.61, .30 * k), (1.4, 2.61, .30 * k), (1.4, 2.87, 0), (-1.4, 2.87, 0)], (0, -1, -k), "cream")
    m.sign("notices", (0, 2.32, -.05), .9, thick=.03); m.sign("notices", (0, 2.32, .05), .9, "s", thick=.03); r = random.Random(4)
    for side, f in ((-1, "n"), (1, "s")):
        for i in range(8): m.sign(f"paper{(i * 3 + (side > 0)) % 4}", (-.82 + (i % 4) * .54 + r.uniform(-.05, .05), 1.78 - (i // 4) * .52 + r.uniform(-.05, .05), side * (.036 + .002 * i)), .30 + .04 * r.random(), f, thick=.004)
    t.solid((-1.25, 0, -.25), (1.25, 2.6, .25)); t.lamp(0, 3.25, -1.5, None, 3.5, 8); t.lamp(0, 3.25, 1.5, None, 9, 8)
    t.place("notices", "What the town asks for", "Contracts", (0, 0, -1.2), (-.5, 1.62, -2.7), (0, 1.55, 0), 2.4); t.place("notices_back", "What the town asks for", "Contracts", (0, 0, 1.2), (.5, 1.62, 2.7), (0, 1.55, 0), 2.4)


def mess(t):
    """The stove, a long table, tea."""
    m = t.m
    m.lathe((0, 0, 1.6), "y", [(0, 0), (.04, .42), (.10, .40), (.14, .34), (.62, .36), (.66, .42), (.72, .42), (.74, .13), (.80, .10), (4.9, .10)], 22, "iron"); [m.tube([(.3 * math.cos(a), .0, 1.6 + .3 * math.sin(a)), (.36 * math.cos(a), .16, 1.6 + .36 * math.sin(a))], .03, 6, "iron") for a in (.8, 2.4, 3.9, 5.5)]
    m.box((-.14, .24, 1.215), (.14, .50, 1.25), .01, "iron"); m.box((-.10, .28, 1.205), (.10, .44, 1.22), .004, "ember"); m.box((-.75, .0, .85), (.75, .02, 2.35), .005, "slate"); t.solid((-.5, 0, 1.1), (.5, 2, 2.1)); t.prop("env/town_kettle", .05, .74, 1.42, 20)
    t.put("lamps", dict(at=t.world((0, .40, .95)), power=1.1, radius=3.5, kind="stove"))
    for x in (-2.1, 2.1):
        table(t, x, -.2, 2.2, .85, .76, 90)
        for k in (-1, 1): m.plank((x + k * .78 - .15, .42, -1.2), (x + k * .78 + .15, .46, .8), "wood", "z"); [m.plank((x + k * .78 - .12, 0, z - .03), (x + k * .78 + .12, .42, z + .03), "wood", "y") for z in (-1.0, .6)]
        t.solid((x - .95, 0, -1.25), (x + .95, .5, .85))
        for i in range(4): m.lathe((x + .2 * (-1) ** i, .76, -.9 + i * .42), "y", [(0, 0), (0, .035), (.09, .04), (.088, .034), (.02, .03), (.02, 0)], 10, ["white", "cloth_green", "white", "cloth_blue"][i])
    t.prop("env/trace_meal", -2.05, .90, -.35, 80); t.item("books", 2.15, .76, .25); m.bottle(2.0, .76, -.6); m.bottle(-2.2, .76, .55, .26, .04, "cloth_straw")
    t.prop("env/town_barrel_table", 3.2, 0, 2.2, 0, solid=(.8, .9, .8)); t.lamp(-2.1, 2.5, -.2, None, 7, 8); t.lamp(2.1, 2.5, -.2, None, 7, 8)
    t.place("mess", "Round the stove", "Skills", (0, 0, -1.8), (-.6, 1.62, -2.6), (.1, 1.05, 1.4), 1.6)      # what you learned out there is told here


def life(t):
    """Who is about, and what makes it a place people live in. More of it as morale rises."""
    m = t.m
    for z in (-19, -10.2): t.lamp(0, 3.7, z, None, 18, 13)
    t.lamp(0, 3.7, -1.5, None, 18, 13)
    t.person("sitter", -2.88, 16.9, 90, "sit"); t.person("cook", .75, 19.0, 60, "stand"); t.person("carrier", 1.7, -3, 0, "walk", route=[(1.7, -4), (1.7, -20), (1.2, 4), (2.4, 7), (1.8, -4)])
    # washing on a line over the way, tubs with herbs, flags: with morale
    def bunting(z0, z1, x0, x1, y=4.55, sag=.5, n=17):
        f = lambda a: np.array([x0 + (x1 - x0) * a, y - sag * 4 * a * (1 - a), z0 + (z1 - z0) * a]); t.m.tube([f(a) for a in np.linspace(0, 1, 14)], .008, 4, "rope")
        for i in range(n):
            a, b = f((i + .18) / n), f((i + .82) / n); c = (a + b) / 2 - np.array([0, .30, 0]); mat = ["cloth_green", "sail", "cloth_blue", "sail", "cloth_straw"][i % 5]
            nrm = unit(np.cross(b - a, c - a)); [t.m.raw([a + e * .002, b + e * .002, c + e * .002], [e] * 3, [(0, .5), (.5, .5), (.25, 0)], q, mat) for e, q in ((nrm, (0, 1, 2)), (-nrm, (0, 2, 1)))]
    def tub(x, z):
        r = random.Random(x * 7 + z); t.m.lathe((x, 0, z), "y", [(0, 0), (0, .24), (.40, .30), (.40, .27), (.36, .26), (.36, 0)], 14, "green"); t.solid((x - .3, 0, z - .3), (x + .3, .9, z + .3))
        for i in range(26):
            a, l = r.uniform(0, 6.28), r.uniform(.25, .6); p = np.array([x + .16 * math.cos(a) * r.random(), .36, z + .16 * math.sin(a) * r.random()]); q = p + np.array([.35 * l * math.cos(a), l, .35 * l * math.sin(a)]); w = .05
            s = np.array([-math.sin(a), 0, math.cos(a)]) * w; mid = (p + q) / 2 + np.array([0, .04, 0]); n = unit((math.cos(a) * .6, .8, math.sin(a) * .6))
            t.m.raw([p, mid + s, q, mid - s], [n] * 4, [(0, 0), (.1, .1), (0, .2), (-.1, .1)], (0, 1, 2, 0, 2, 3), "leaf"); t.m.raw([p, mid + s, q, mid - s], [n] * 4, [(0, 0), (.1, .1), (0, .2), (-.1, .1)], (0, 2, 1, 0, 3, 2), "leaf")
    t.when("morale 5"); bunting(-20, -14, -4.6, 4.6); bunting(-14, -7, 4.6, -4.6); t.person("sweeper", -2.2, -8, 90, "walk", route=[(-2.0, -8), (-2.0, -20), (-1.0, -22), (-1.8, -12), (-2.2, 3.5)])
    t.when(""); t.person("girl", -1.5, 1.6, 150, "talk"); t.person("oldman", -2.3, .8, -40, "talk")
    t.when("morale 10"); bunting(-7, 0, -4.6, 4.6); bunting(0, 6, 4.6, -4.6); [tub(x, z) for x, z in ((-4.2, -5.9), (4.25, 7.05), (-4.25, 6.95))]; t.lamp(-2.3, 3.4, 6.6, None, 6, 8)
    t.when("morale 25"); bunting(12, 20, -4.6, 4.6); [tub(x, z) for x, z in ((4.25, -8.2), (-4.2, 13.2), (4.2, 13.3))]; t.person("mother", 2.88, 16.7, -90, "sit"); t.person("lad", 2.88, 15.8, -90, "sit"); t.lamp(2.3, 3.4, -14.5, None, 6, 8)
    t.when("morale 50"); t.person("singer", 1.3, 13.6, 200, "talk"); t.person("sitter2", -2.88, 16.0, 90, "sit"); [tub(x, z) for x, z in ((-3.9, 21.2), (3.9, 21.2))]
    t.when("")
    t.place("out", "To the Flats", "Out", (0, 0, BOW + 1.6), (-2.4, 1.8, BOW + 5.0), (1.2, .7, BOW - 8), 6.5)
    m.sign("ways_out", (-3.3, 3.0, BOW + .2), 1.1, "s"); m.sign("ways_out", (3.3, 3.0, BOW + .2), 1.1, "s")


def toy_boat(m, x, y, z, yaw=0):
    """PERHAPS, 40 cm of her: Cass Tully's, whittled from one piece and painted with what was left in the tin. x along her, the bow at +x."""
    m.push(x, y, z, yaw); a = np.linspace(-1, 1, 15); wide = .062 * np.clip(1 - np.clip((a + .25) / 1.25, 0, 1) ** 2.4, 0, 1) * np.where(a < -.25, 1 - .28 * ((-.25 - a) / .75) ** 2, 1); rail = .078 + .016 * a ** 2 + .008 * a; keel = .012 + .030 * np.clip(a, 0, 1) ** 3
    rows = [np.c_[a * .2, h * rail + (1 - h) * keel, side * w * wide] for side, hs in ((1, (1, .75, .4, .1, 0)), (-1, (0, .1, .4, .75, 1))) for h, w in zip(hs, (1, .97, .80, .42, 0) if side > 0 else (0, .42, .80, .97, 1))]
    P = np.array(rows); du, dv = np.gradient(P, axis=1), np.gradient(P, axis=0); N = np.cross(du, dv); N /= np.maximum(np.linalg.norm(N, axis=-1, keepdims=True), 1e-9); N[:, :, :] = np.where((N * (P - [0, .07, 0])).sum(-1, keepdims=True) < 0, -N, N)
    k = len(a); f = np.array([q for j in range(len(P) - 1) for i in range(k - 1) for q in ((j * k + i, j * k + i + 1, (j + 1) * k + i + 1), (j * k + i, (j + 1) * k + i + 1, (j + 1) * k + i))]); V, n = P.reshape(-1, 3), N.reshape(-1, 3)
    def put(V, n, f, mat): c = np.cross(V[f[:, 1]] - V[f[:, 0]], V[f[:, 2]] - V[f[:, 0]]); back = (c * n[f].sum(1)).sum(1) < 0; f = f.copy(); f[back] = f[back][:, ::-1]; m.raw(V, n, V[:, :2] * 2, f.reshape(-1), mat)
    put(V, n, f, "toy")
    stern = P[:, 0]; put(np.r_[stern, [[-.2, .055, 0]]], np.tile([-1., 0, 0], (len(P) + 1, 1)), np.array([(i, i + 1, len(P)) for i in range(len(P) - 1)] + [(len(P) - 1, 0, len(P))]), "toy")
    D = np.concatenate([np.c_[a * .2, rail - .006, wide], np.c_[a * .2, rail - .006, -wide]]); put(D, np.tile([0, 1., 0], (2 * k, 1)), np.array([q for i in range(k - 1) for q in ((i, i + 1, k + i + 1), (i, k + i + 1, k + i))]), "sail")
    for side in (1, -1): m.tube([(x_, y_, side * w) for x_, y_, w in zip(a * .2, rail, wide)], .004, 6, "white")
    m.box((-.12, .070, -.030), (-.04, .118, .030), .006, "white"); m.box((-.127, .116, -.036), (-.033, .124, .036), .003, "toy"); m.tube([(.035, .07, 0), (.035, .33, 0)], .0045, 7, "brass"); m.tube([(.033, .115, 0), (-.115, .135, 0)], .003, 6, "brass")
    m.sheet(lambda u, v: (.030 - u * .14 * (1 - v), .145 + .17 * v + .012 * (1 - v) * u, .016 * math.sin(math.pi * u) * (1 - v)), 6, 6, "sail", .14, .17); m.tube([(.035, .325, 0), (.185, .10, 0)], .0015, 4, "rope"); m.pop()


def more(t):
    """Those who came later. They stand at the end of the list, so that nobody before them changes."""
    with t.at(AISLE, 0, -9.4, 90):                                     # at her grandmother's, between the barrel and her boat
        crate(t.m, 1.22, 0, -.68, .50, .42, .34, 4); t.m.plank((.96, .42, -.86), (1.48, .438, -.50), "wood", "x", .004); toy_boat(t.m, 1.22, .432, -.68, -6); t.solid((.96, 0, -.86), (1.48, .6, -.50)); t.person("cass", 1.86, -.74, 270, "talk")
    t.when("act 3"); t.person("ames", -1.25, 18.75, 128, "sit"); t.when("")
    t.prop("env/town_stool", -1.25, 0, 18.75, 128, solid=(.4, .45, .4))


def build():
    t = Town(); ship(t); outside(t)
    # Right side (x > 0), from the stern to the bow, then the left. yaw turns a stall's customers' side to the aisle.
    for f, side, z in ((radio_room, 1, 10.6), (gun_bench, 1, 4.0), (gunsmith, 1, -2.6), (chandler, 1, -9.4), (breaker, 1, -17.2),
                       (stores, -1, 10.6), (net_loft, -1, 4.0), (winch_room, -1, -2.6), (boathouse, -1, -10.9)):
        with t.at(side * AISLE, 0, z, 90 * side): f(t)
    with t.at(0, 0, 10.2): notices(t)
    with t.at(0, 0, 17.0): mess(t)
    life(t)
    with t.at(-AISLE, 0, 17.2, -90): fitting(t)
    more(t)
    kit.TEXTURES = "../../textures/town/"
    out = t.out; out["places"].sort(key=lambda p: p["key"] == "ledger"); models = []
    for since, m in t.groups.items():
        if not m.parts: continue
        name = "staithe" + ("_" + since.replace(" ", "_") if since else ""); m.write(GAME / f"assets/models/town/{name}.glb"); d = dict(model=f"models/town/{name}.glb")
        if since: d["since"] = since
        models.append(d); print(f"{name:28s} {m.triangles():7d} triangles")
    out["models"] = models; out["start"] = dict(at=[.35, 0, 7.0], yaw=0); out["back"] = dict(at=[0, 0, BOW + 3.2], yaw=180); out["hall"] = dict(lo=[-HALF, -.5, BOW], hi=[HALF, HIGH, STERN]); out["name"] = "High Staithe"
    del out["signs"]
    p = GAME / "assets/town/staithe.json"; p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text("{\n" + ",\n".join(f'  {json.dumps(k)}: ' + ("[\n    " + ",\n    ".join(json.dumps(e) for e in v) + "\n  ]" if isinstance(v, list) else json.dumps(v)) for k, v in out.items()) + "\n}\n")
    print({k: len(v) for k, v in out.items()})


if __name__ == "__main__": build()
