"""What the town is put together from: its materials, its shapes, and Town, which notes down what stands where."""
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
STEEL = {"hull_in": ("shell", 4, 0, "#c9c4b6"), "hull_green": ("hull_green", 4), "deck": ("deck", 4),
         "shell": ("shell", 2), "shell_old": ("shell", 2, 0, "#cfc8b8"), "shell_green": ("shell", 2, 0, "#6e857b"), "graphite": ("graphite", 1)}
CLOTH = {"awning": ("awning", 1, 2), "awning2": ("awning2", 1, 2), "rope": ("rope", .25, .25),
         "sail": ("cloth", .5, .5, "#d8ccb0"), "cloth_green": ("cloth", .5, .5, "#3f6a57"), "cloth_blue": ("cloth", .5, .5, "#5d7f92"),
         "cloth_red": ("cloth", .5, .5, "#8d5a48"), "cloth_straw": ("cloth", .5, .5, "#b39c70"), "leaf": ("cloth", .5, .5, "#6f8f55")}
FLAT = dict(black=("#1f2526", .55, 0), iron=("#3b3f40", .5, .7), brass=("#94723a", .35, .9), zinc=("#8c9390", .42, .8), soil=("#3a2d22", .95, 0),
            white=("#d9d6cb", .5, 0), slate=("#2b3336", .6, 0), water=("#39474a", .08, 0), toy=("#a3392c", .55, 0), mirror=("#c4cccb", .06, 1),
            gunmetal=("#6d7276", .38, .9), rubber=("#1c1f21", .9, 0), glass=("#0c1114", .08, 0), mark=("#4fa8dc", .5, 0))
FACES = dict(n=(2, -1), s=(2, 1), w=(0, -1), e=(0, 1), u=(1, 1), d=(1, -1))     # which way a plate looks: axis, side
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
            if m == "hull_in": d.update(emissiveFactor=[.075, .070, .060], emissiveTexture=tex(f + ".jpg"))      # what the floor sends back to the deck above: no lamp shines upwards
            return d
        if m == "signs": return dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex("signs.jpg"), metallicRoughnessTexture=tex("signs_mr.jpg"), metallicFactor=0, roughnessFactor=1), normalTexture=tex("signs_n.jpg"),
                                     emissiveFactor=[1, 1, 1], emissiveTexture=tex("signs_e.jpg"), extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=1.6)))
        if m in ("light", "mark_light"): return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.8, .85, .9, 1], metallicFactor=0, roughnessFactor=.4), emissiveFactor=[.86, .94, 1] if m == "light" else [.18, .55, .95], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=5.0 if m == "light" else 2.5)))
        if m == "silt": return dict(name=m, pbrMetallicRoughness=dict(baseColorTexture=tex("../env/silt.jpg"), metallicRoughnessTexture=tex("../env/silt_mr.jpg"), metallicFactor=0, roughnessFactor=1), normalTexture=tex("../env/silt_n.jpg"))
        if m == "day": return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.6, .68, .74, 1], metallicFactor=0, roughnessFactor=.3), emissiveFactor=[.72, .84, .95], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=1.6)))
        if m == "bulb": return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.9, .88, .82, 1], metallicFactor=0, roughnessFactor=.3), emissiveFactor=[1, .93, .82], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=5)))
        if m == "ember": return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[.5, .47, .42, 1], metallicFactor=0, roughnessFactor=.9), emissiveFactor=[1, .87, .70], extensions=dict(KHR_materials_emissive_strength=dict(emissiveStrength=2.2)))
        c, r, metal = FLAT[m]
        return dict(name=m, pbrMetallicRoughness=dict(baseColorFactor=[*lin(c), 1], metallicFactor=metal, roughnessFactor=r))

    # --- Pieces of machine shell ---
    def plate(s, lo, hi, face="n", mat="shell", cut=.05, corners=(1, 1, 1, 1), slits=0, screws=False, bevel=.008, back=False):
        """A plate that looks to `face` (n -z, s +z, e +x, w -x, u, d), its corners cut at 45 degrees. lo, hi: the box it fills.
        corners: which are cut: low-low, high-low, high-high, low-high (along, up). slits: a short group of them near its foot. back: it is seen from behind too."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float); ax, side = FACES[face]; a, b = [k for k in ((0, 2) if ax == 1 else (2, 1) if ax == 0 else (0, 1))]
        n = np.zeros(3); n[ax] = side; front, rear = (hi[ax], lo[ax]) if side > 0 else (lo[ax], hi[ax]); wide, high = hi[a] - lo[a], hi[b] - lo[b]
        cut = min(cut, .4 * wide, .4 * high); bevel = min(bevel, .3 * abs(front - rear), .1 * min(wide, high))
        def outline(d):
            q = []
            for (u, v), k, first in zip(((0, 0), (1, 0), (1, 1), (0, 1)), corners, (1, 0, 1, 0)):
                U = hi[a] - d if u else lo[a] + d; V = hi[b] - d if v else lo[b] + d; c = (cut - .586 * d) * bool(k); su, sv = 1 - 2 * u, 1 - 2 * v
                e = [(U, V + sv * c), (U + su * c, V)]; q += [(U, V)] if not k else e if first else e[::-1]
            return q
        def at(p, z): o = np.zeros(3); o[a], o[b], o[ax] = p[0], p[1], z; return o
        O, I = outline(0), outline(bevel); mid = np.array([(lo[a] + hi[a]) / 2, (lo[b] + hi[b]) / 2])
        s.face([at(p, front) for p in I], n, mat)
        if back: s.face([at(p, rear) for p in O], -n, mat)
        for i in range(len(O)):
            j = (i + 1) % len(O); out = at((np.array(O[i]) + O[j]) / 2 - mid, 0); step = side * bevel
            s.face([at(O[i], front - step), at(O[j], front - step), at(I[j], front), at(I[i], front)], unit(out) + n, mat); s.face([at(O[i], rear), at(O[j], rear), at(O[j], front - step), at(O[i], front - step)], out, mat)
        if screws:
            d = cut * .5 + .035; e = {0: "x", 1: "y", 2: "z"}[ax]
            for u, v in ((lo[a] + d, lo[b] + d), (hi[a] - d, lo[b] + d), (hi[a] - d, hi[b] - d), (lo[a] + d, hi[b] - d)): s.lathe(at((u, v), front), e, [(side * .001, .008), (side * .001, 0)], 6, "gunmetal")
        for i in range(slits):
            u, v = lo[a] + cut + .06 + i * .035, lo[b] + max(.05, .12 * high); h = min(.09, .3 * high)
            s.face([at((u, v), front + side * .001), at((u + .014, v), front + side * .001), at((u + .014 + h * .35, v + h), front + side * .001), at((u + h * .35, v + h), front + side * .001)], n, "rubber")

    def plates(s, lo, hi, face="n", nu=2, nv=1, gap=.014, cut=.06, mats=("shell",) * 7 + ("shell_old",) * 3 + ("shell_green",), seed=0, thick=.03, slits=.3, frame="graphite", rows=None):
        """A wall of them on a dark frame: nu along, nv up (or `rows`: shares of the height). No two walls with another seed look alike."""
        lo, hi = np.minimum(lo, hi).astype(float), np.maximum(lo, hi).astype(float); ax, side = FACES[face]; a, b = (0, 2) if ax == 1 else (2, 1) if ax == 0 else (0, 1); r = random.Random(repr((seed, lo.round(2).tolist(), face)))
        L, H = lo.copy(), hi.copy()
        if side > 0: H[ax] -= thick
        else: L[ax] += thick
        if frame: s.box(L, H, .004, frame, skip="")
        rows = np.r_[0, np.cumsum(rows)] / sum(rows) if rows else np.linspace(0, 1, nv + 1); cols = np.linspace(0, 1, nu + 1)
        for j in range(len(rows) - 1):
            for i in range(nu):
                l, h = lo.copy(), hi.copy(); l[a], h[a] = lo[a] + (hi[a] - lo[a]) * cols[i] + gap / 2, lo[a] + (hi[a] - lo[a]) * cols[i + 1] - gap / 2; l[b], h[b] = lo[b] + (hi[b] - lo[b]) * rows[j] + gap / 2, lo[b] + (hi[b] - lo[b]) * rows[j + 1] - gap / 2
                if side > 0: l[ax] = hi[ax] - thick
                else: h[ax] = lo[ax] + thick
                k = tuple(int(r.random() < .45) for _ in range(4)); s.plate(l, h, face, r.choice(mats), cut, k, 3 if r.random() < slits and h[b] - l[b] > .3 else 0, r.random() < .5)

    def bar(s, lo, hi, mat="graphite", c=.012, skip=""): s.box(lo, hi, c, mat, skip=skip)

    def strip(s, a, b, face="d", w=.03, mat="light"):
        """A line of light let into a dark channel, from a to b along one axis; it shines to `face`."""
        a, b = np.minimum(a, b).astype(float), np.maximum(a, b).astype(float); ax, side = FACES[face]; g = np.array([w / 2] * 3); g[int(np.argmax(b - a))] = 0; g[ax] = .012; s.box(a - g * 1.7, b + g * 1.7, .004, "graphite", skip="")
        g2 = np.array([w / 2] * 3); g2[int(np.argmax(b - a))] = -.01; g2[ax] = 0; p = a.copy(); q = b.copy(); p[ax] = q[ax] = a[ax] + side * .0215; p -= g2; q += g2; o = [k for k in range(3) if k != ax]
        pts = []
        for u, v in ((0, 0), (1, 0), (1, 1), (0, 1)): z = p.copy(); z[o[0]] = q[o[0]] if u else p[o[0]]; z[o[1]] = q[o[1]] if v else p[o[1]]; pts.append(z)
        n = np.zeros(3); n[ax] = side; s.face(pts, n, mat)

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

    def ball(s, at, r, mat="gunmetal", sides=14): s.limb([(at[0], at[1] + r * -math.cos(b), at[2], r * math.sin(b), r * math.sin(b)) for b in np.linspace(0, math.pi, 9)], mat, sides)

    def sign(s, name, at, wide, facing="n", thick=.04, lean=0.0, frame="graphite"):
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
            m = a + r * i * wide / 2 + up * j * high / 2; e = up * hh / 2 if i else r * (hw / 2 + .02); s.beam(m - e, m + e, thick + .012, frame, .006)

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
        """A flat white light in a shell, on two thin wires; `hang`: where they are tied."""
        m = s.m; hang = HIGH - .3 if hang is None else hang; w, d = (.24, .11) if kind == "stall" else (.55, .16) if kind == "lamp" else (.36, .13)
        for k in (-1, 1): m.tube([(x + k * w * .75, y + .05, z), (x + k * w * .75, hang, z)], .004, 4, "black")
        m.plate((x - w, y + .01, z - d), (x + w, y + .06, z + d), "u", "shell", .05); m.box((x - w + .02, y - .012, z - d + .02), (x + w - .02, y + .012, z + d - .02), .008, "graphite", skip="")
        m.face([(x - w + .06, y - .013, z - d + .05), (x + w - .06, y - .013, z - d + .05), (x + w - .06, y - .013, z + d - .05), (x - w + .06, y - .013, z + d - .05)], (0, -1, 0), "light")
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


def shelf(m, x0, x1, y, z, deep=.32, light=False):
    """A graphite rail with a pale lip, on brackets. light: a line of it under the front edge."""
    m.box((x0, y, z - deep), (x1, y + .03, z), .006, "graphite", skip=""); m.plate((x0, y - .012, z - deep - .014), (x1, y + .036, z - deep), "n", "shell", .012, (1, 1, 0, 0))
    for x in np.linspace(x0 + .15, x1 - .15, max(2, int((x1 - x0) / 1.1))): m.prism([(z, y), (z - deep * .8, y), (z, y - .16)], "x", x - .008, x + .008, "gunmetal")
    if light: m.strip((x0 + .06, y - .013, z - deep + .05), (x1 - .06, y - .013, z - deep + .05), "d", .018)


def crate(m, x, y, z, w=.6, h=.38, d=.42, yaw=0, mat="shell"):
    """A sealed case: two halves of shell round a dark seam, with latches."""
    mat = {"wood": "shell_old", "green": "shell_green", "cream": "shell"}.get(mat, mat); c = min(.05, h * .16)
    m.push(x, y, z, yaw); m.box((-w / 2 + .012, .012, -d / 2 + .012), (w / 2 - .012, h - .006, d / 2 - .012), .01, "graphite")
    m.box((-w / 2, .02, -d / 2), (w / 2, h * .60, d / 2), c, mat, skip=""); m.box((-w / 2, h * .60 + .014, -d / 2), (w / 2, h, d / 2), c, mat, skip="")
    for k in (-1, 1):
        for i in (-.26, .26): m.box((i * w - .025, h * .60 - .035, k * (d / 2 + .004) - .006), (i * w + .025, h * .60 + .045, k * (d / 2 + .004) + .006), .004, "gunmetal")
        m.box((k * (w / 2 + .003) - .006, h * .36, -.07), (k * (w / 2 + .003) + .006, h * .46, .07), .004, "rubber")
    m.face([(-w * .40, h * .30, -d / 2 - .001), (-w * .40 + .07, h * .30, -d / 2 - .001), (-w * .40 + .07, h * .42, -d / 2 - .001), (-w * .40, h * .42, -d / 2 - .001)], (0, 0, -1), "mark"); m.pop()


def table(t, x, z, w, d, h=.78, yaw=0, mat="shell", solid=True):
    """A shell top on a dark frame with folded legs."""
    mat = {"wood": "shell", "green": "shell_green", "cream": "shell"}.get(mat, mat); m = t.m; m.push(x, 0, z, yaw)
    m.box((-w / 2 + .03, h - .055, -d / 2 + .03), (w / 2 - .03, h - .02, d / 2 - .03), .006, "graphite"); m.plate((-w / 2, h - .028, -d / 2), (w / 2, h, d / 2), "u", mat, .06)
    for i in (-1, 1):
        for j in (-1, 1): m.beam((i * (w / 2 - .07), 0, j * (d / 2 - .05)), (i * (w / 2 - .13), h - .05, j * (d / 2 - .12)), .045, "graphite")
        m.box((i * (w / 2 - .115) - .015, .20, -d / 2 + .09), (i * (w / 2 - .115) + .015, .24, d / 2 - .09), .004, "gunmetal")
    m.pop()
    if solid: r = (w, d) if yaw % 180 == 0 else (d, w); t.solid((x - r[0] / 2, 0, z - r[1] / 2), (x + r[0] / 2, h, z + r[1] / 2))


def stall(t, wide, back, sign, cloth, deep=4.1, walls=2.35, front="cream", gap=0.0, board=2.1):
    """Counter, back wall, sides, a canopy of three lames and a lit board. `gap`: metres at the +x end where the counter leaves a way through.
    back, front: the colour most of its plates have (shell, shell_old, shell_green); cloth: what hangs along the canopy's edge."""
    m = t.m; a = wide / 2; b = a - gap; of = lambda k: (k,) * 3 + ("shell",) * 4 + ("shell_old",) * 2
    m.plates((-a, 0, deep - .10), (a, 3.0, deep), "n", max(3, int(wide / 1.5)), 3, mats=of(back), seed=sign, rows=(1, 1, .55)); m.bar((-a, 2.98, deep - .16), (a, 3.08, deep + .02))
    for k in (-1, 1):
        x0, x1 = sorted((k * a - .035, k * a + .035)); m.bar((x0 + .02, 0, .95), (x1 - .02, walls, deep))
        for f, p, q in (("w", x0, x0 + .02), ("e", x1 - .02, x1)): m.plates((p, .02, .98), (q, walls - .01, deep - .02), f, 2, 2, mats=of(back), seed=sign + f, thick=.02, frame=None, rows=(1, .8))
        m.bar((k * a - .055, walls, .9), (k * a + .055, walls + .06, deep)); t.solid((k * a - .1, 0, 0), (k * a + .1, 2.6, deep + .3))
        m.bar((k * a - .06, 0, .02), (k * a + .06, 2.72, .14)); m.plate((k * a - .075, .25, .004), (k * a + .075, 2.2, .03), "n", "shell", .05); m.strip((k * a, 1.2, .0), (k * a, 2.05, .0), "n", .016)
        m.bar((k * a - .06, 0, .85), (k * a + .06, 3.45, .97)); m.beam((k * a, 2.25, .1), (k * a, 2.78, .85), .06, "graphite")
    if front:
        m.plates((-a + .06, .10, .05), (b - .06, .88, .13), "n", max(3, int(wide / 1.3)), 1, mats=of(front), seed=sign + "front", cut=.10, slits=.5)
        m.bar((-a, 0, .08), (b, .10, .60)); m.strip((-a + .15, .055, .07), (b - .15, .055, .07), "n", .022)                             # it seems to stand on light
        m.bar((-a - .03, .885, -.03), (b + .03, .925, .66)); m.plate((-a - .05, .925, -.06), (b + .05, .96, .68), "u", "shell", .07); m.box((-a + .1, .42, .15), (b - .1, .45, .62), .006, "graphite")
        t.solid((-a, 0, -.05), (b, 2.6, .68)); t.solid((-a, 0, deep - .1), (a, 3, deep + .3))
    # The canopy: three lames, each a little under the one behind it, like those on a shoulder
    for i in range(3):
        z1, z0, y1 = .98 - i * .62, .98 - (i + 1) * .62 - .10, 3.40 - i * .26; y0 = y1 - .30; n = max(2, int(wide / 1.55))
        for j in range(n):
            x0, x1 = -a - .12 + (wide + .24) * j / n + .008, -a - .12 + (wide + .24) * (j + 1) / n - .008; c = .09
            top = [(x0, y1, z1), (x1, y1, z1), (x1, y0 + .06 * c / .1, z0 + c), (x1 - c, y0, z0), (x0 + c, y0, z0), (x0, y0 + .06 * c / .1, z0 + c)]; nn = (0, .9, -.4)
            q = {0: "shell", 1: back if (i + j) % 3 == 0 else "shell"}.get(i % 2, "shell"); m.face(top, nn, q); m.face([(p[0], p[1] - .03, p[2]) for p in top], (0, -.9, .4), "graphite")
            for u, v in zip(top, top[1:] + top[:1]): m.face([u, v, (v[0], v[1] - .03, v[2]), (u[0], u[1] - .03, u[2])], np.cross(np.subtract(v, u), (0, 1, 0)) * (1 if np.cross(np.subtract(v, u), (0, 1, 0)) @ (np.add(u, v) / 2 - np.mean(top, 0)) > 0 else -1), q)
    m.bar((-a - .10, 2.50, -.86), (a + .10, 2.55, -.80)); m.strip((-a + .1, 2.495, -.83), (a - .1, 2.495, -.83), "d", .026)
    if cloth:
        for j in range(int(wide / 1.5)):                                                                                             # a short curtain in pieces: it is still a market
            x0 = -a + .1 + j * (wide - .2) / int(wide / 1.5); x1 = x0 + (wide - .2) / int(wide / 1.5) - .10; m.sheet(lambda u, v: (x0 + (x1 - x0) * u, 2.50 - .20 * v, -.79 + .012 * math.sin(u * 9 + j) * v), 8, 1, cloth, x1 - x0, .2)
    for k in (-1, 1): m.beam((k * a, 2.72, .08), (k * a, 2.53, -.83), .05, "graphite")
    m.sign(sign, (0, 3.72, .80), board, thick=.06, lean=-.06)
    for x in (-board * .4, board * .4): m.beam((x, 3.0, .9), (x, 3.62, .86), .05, "graphite")


def room(t, wide, back, sign, deep=4.1, walls=2.5, board=1.7):
    """Open to the aisle: back wall, sides, a beam across the front with a line of light in it, and the board on that. back: as in stall."""
    m = t.m; a = wide / 2; of = lambda k: (k,) * 3 + ("shell",) * 4 + ("shell_old",) * 2
    m.plates((-a, 0, deep - .10), (a, 3.0, deep), "n", max(3, int(wide / 1.4)), 3, mats=of(back), seed=sign, rows=(1, 1, .5)); m.bar((-a, 2.96, deep - .16), (a, 3.06, deep + .02)); t.solid((-a, 0, deep - .1), (a, 3, deep + .3))
    m.bar((-a, .0, .0), (a, .02, deep - .06), "rubber", .004); n = max(3, int(wide / 1.1))
    for i in range(n):                                                 # a raised floor of plates
        for j in range(3): m.plate((-a + .02 + (wide - .04) * i / n + .006, .012, .03 + (deep - .15) * j / 3 + .006), (-a + .02 + (wide - .04) * (i + 1) / n - .006, .035, .03 + (deep - .15) * (j + 1) / 3 - .006), "u", "graphite", .07, tuple(int((i + j + k) % 3 == 0) for k in range(4)))
    m.strip((-a + .2, .018, -.004), (a - .2, .018, -.004), "n", .014)
    for k in (-1, 1):
        x0, x1 = sorted((k * a - .035, k * a + .035)); m.bar((x0 + .02, 0, .5), (x1 - .02, walls, deep))
        for f, p, q in (("w", x0, x0 + .02), ("e", x1 - .02, x1)): m.plates((p, .02, .52), (q, walls - .01, deep - .02), f, 2, 2, mats=of(back), seed=sign + f, thick=.02, frame=None, rows=(1, .8))
        m.bar((k * a - .055, walls, .45), (k * a + .055, walls + .06, deep)); m.bar((k * a - .07, 0, .02), (k * a + .07, 3.15, .16)); m.plate((k * a - .085, .3, .004), (k * a + .085, 2.5, .03), "n", "shell", .06, slits=0); t.solid((k * a - .1, 0, 0), (k * a + .1, 2.6, deep + .3))
        m.prism([(k * a, 2.55), (k * (a - .5), 3.02), (k * a, 3.02)], "z", .05, .13, "graphite")
    m.bar((-a - .2, 3.0, .02), (a + .2, 3.17, .18)); n = max(3, int(wide / 1.3))
    for i in range(n): m.plate((-a - .2 + (wide + .4) * i / n + .008, 3.0, -.01), (-a - .2 + (wide + .4) * (i + 1) / n - .008, 3.19, .03), "n", back if i % 4 == 1 else "shell", .05, (1, 1, 0, 0))
    m.strip((-a + .15, 2.99, .10), (a - .15, 2.99, .10), "d", .03); m.sign(sign, (0, 3.44, .02), board, thick=.06)


def plant(m, x, y, z, r=.15, n=26, long=.6, hang=0.0, line=0.0):
    """Leaves from a pot whose earth is at y. r: how wide they start; line: half the length of a trough along z; hang: how far they fall over its edge."""
    g = random.Random(repr((round(x, 2), round(z, 2))))
    for i in range(n):
        a, l = g.uniform(0, 6.28), g.uniform(.45, 1) * long; e = np.array([math.cos(a), 0, math.sin(a)]); p = np.array([x, y - .02, z + g.uniform(-line, line)]) + e * r * g.random(); mid = p + e * l * .22 + np.array([0, l * (.62 if g.random() > hang else .22), 0]); q = p + e * l * .50 + np.array([0, l if mid[1] - p[1] > .4 * l else -l * .9, 0])
        s = np.array([-e[2], 0, e[0]]) * (.03 + .035 * l); f = unit(e * .6 + (0, .8, 0)); uv = [(0, 0), (.1, .1), (0, .2), (-.1, .1)]
        for k, idx in ((1, (0, 1, 2, 0, 2, 3)), (-1, (0, 2, 1, 0, 3, 2))): m.raw([p, mid + s, q, mid - s], [f] * 4, uv, idx, "leaf")


def stool(m, x, y, z, yaw=0, h=.45):
    """To sit on: a shell seat with a pad of cloth on a graphite foot."""
    m.push(x, y, z, yaw); m.lathe((0, 0, 0), "y", [(0, 0), (0, .19), (.02, .19), (.035, .15), (.05, .035), (h - .08, .035), (h - .06, .13)], 8, "graphite"); m.lathe((0, h - .062, 0), "y", [(0, .13), (.006, .19), (.034, .20), (.044, .19), (.044, .16)], 8, "shell"); m.lathe((0, h - .02, 0), "y", [(0, .17), (.014, .165), (.02, .15), (.02, 0)], 8, "cloth_green"); m.pop()


def torso(m, x, y, z):
    """A dark one without a face, to the measure of the player's body, so that the player's vests fit it. y: of its soles."""
    m.limb([(x, y + a, z + c, w, d) for a, w, d, c in ((.93, 0, 0, -.01), (.932, .10, .07, -.01), (.96, .150, .100, -.01), (1.02, .158, .108, -.01), (1.10, .143, .100, -.015), (1.18, .140, .100, -.02),
            (1.28, .160, .118, -.02), (1.36, .172, .120, -.02), (1.42, .165, .105, -.01), (1.47, .115, .080, 0), (1.505, .070, .066, 0), (1.55, .058, .060, -.005), (1.552, 0, 0, -.005))], "graphite", 28)
    m.lathe((x, y + 1.545, z - .005), "y", [(0, .066), (.006, .07), (.018, .07), (.024, .062), (.024, 0)], 20, "gunmetal")
    for k in (-1, 1): m.tube([(x + k * w, y + a, z - .01) for a, w in ((.96, .151), (1.02, .159), (1.10, .144), (1.18, .141), (1.28, .161))], .003, 5, "gunmetal")    # its seams


def lay_figure(t, x, z, arms, legs, vest):
    """A figure of graphite with gunmetal joints on an eight-sided foot, wearing real parts: models/looks and the player's vests, which
    are drawn as they were made, on a body with its arms held out. So its joints are where the player's are."""
    m = t.m; y = .035 + .055
    m.lathe((x, .035, z), "y", [(0, 0), (0, .31), (.022, .31), (.022, .34), (.045, .34), (.055, .33), (.055, 0)], 8, "shell")
    m.tube([(x, y, z + .20), (x, y + 1.02, z + .20), (x, y + 1.06, z + .17), (x, y + 1.06, z + .06)], .012, 8, "gunmetal"); m.lathe((x, y, z + .20), "y", [(0, 0), (0, .035), (.012, .035), (.016, .014)], 14, "gunmetal")
    torso(m, x, y, z); by = lambda rings: [(x + a, y + b, z + c, w, d) for a, b, c, w, d in rings]
    m.limb(by([(0, 1.565, -.005, .045, .045), (0, 1.585, -.02, .040, .042), (0, 1.60, -.03, .052, .060), (0, 1.63, -.035, .070, .082), (0, 1.68, -.035, .079, .094), (0, 1.73, -.03, .076, .092), (0, 1.77, -.025, .060, .074), (0, 1.79, -.025, .036, .046), (0, 1.797, -.025, 0, 0)]), "graphite", 24)
    for k in (-1, 1):
        joint = lambda a, b, c, r: (m.ball((x + k * a, y + b, z + c), r), [m.lathe((x + k * a, y + b, z + c - r - .002 if e < 0 else z + c + r - .004), "z", [(0, 0), (0, .010), (.006, .010), (.006, 0)], 10, "graphite") for e in (-1, 1)])
        joint(.206, 1.414, 0, .052); joint(.434, 1.218, 0, .037); joint(.67, 1.015, 0, .026); joint(.105, .925, 0, .060); joint(.105, .507, 0, .046); joint(.105, .085, .018, .030)
        bar = lambda a, b, f: m.limb([(x + k * (a[0] + (b[0] - a[0]) * u), y + a[1] + (b[1] - a[1]) * u, z + a[2] + (b[2] - a[2]) * u, r, r) for u, r in f], "graphite", 18)
        bar((.206, 1.414, 0), (.434, 1.218, 0), ((.12, 0), (.121, .032), (.2, .043), (.5, .044), (.8, .035), (.879, .028), (.88, 0)))
        bar((.434, 1.218, 0), (.67, 1.015, 0), ((.09, 0), (.091, .028), (.2, .036), (.45, .035), (.8, .025), (.919, .021), (.92, 0)))
        bar((.67, 1.015, 0), (.79, .905, -.005), ((.10, 0), (.101, .018), (.3, .027), (.6, .030), (.85, .024), (.97, .012), (1.0, 0)))
        bar((.105, .925, 0), (.105, .507, 0), ((.10, 0), (.101, .050), (.2, .066), (.45, .064), (.8, .049), (.919, .040), (.92, 0)))
        bar((.105, .507, .008), (.105, .085, .018), ((.08, 0), (.081, .034), (.2, .040), (.4, .040), (.75, .029), (.939, .024), (.94, 0)))
        m.limb([(x + k * .105, y + b, z + c, w, d) for b, c, w, d in ((0, -.055, 0, 0), (.001, -.055, .040, .118), (.02, -.055, .045, .125), (.04, -.043, .042, .106), (.056, -.005, .034, .060), (.068, .014, .026, .032), (.0685, .014, 0, 0))], "graphite", 20)
    for part in (f"looks/arms_{arms}", f"looks/legs_{legs}", f"stage-03/{vest}"): t.prop(part, x, y, z)
    t.solid((x - .72, 0, z - .3), (x + .72, 1.9, z + .3))
