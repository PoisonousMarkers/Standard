#!/usr/bin/env python3
"""Gives the robots' models a surface that holds up close to the camera.

    pip install numpy scipy pillow xatlas embreex
    python3 tools/robot_surface.py plain/locker.glb assets/models/stage-03/locker.glb   # about half a minute each
    python3 tools/robot_surface.py --check plain/locker.glb assets/models/stage-03/locker.glb
    python3 tools/robot_surface.py plain/locker.glb out.glb --maps DIR                  # also the maps as pictures

`plain` is the model as it comes from the model maker: painted with flat colours and colour swatches. A model this
tool has been over is refused, since its swatches are gone; the plain ones of today are in git, from before the
commit that added this file:

    git show 8caceca:games/wrackline/assets/models/stage-03/locker.glb > plain/locker.glb

Everything without a light in it gets a new unwrap and one set of maps for the whole robot: colour (JPEG), normal
(PNG, +Y up) and occlusion, roughness and metal in one (JPEG, half the size). What a texel looks like follows from
where it is on the machine at rest and which way it faces. Meshes that are the same shape (wheels, legs, arms) share
their part of the maps, also mirrored: the engine takes its tangents from the picture, so the light stays right.

Shapes, names, bones, weights and the glowing materials stay as they are; --check proves it. The same file in gives
the same file out. What a robot gets is in ROBOTS below: lengths there are metres.
"""
import argparse, functools, io, json, math, os, struct, sys, time, zlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(GAME, "assets/fonts/Inter-SemiBold.ttf")
MARK = "wracklineSurface"  # in asset.extras of a finished file
WORKERS = 3
# An ordinary glTF normal map at full strength.
NORMAL_SCALE = 1

# `unit` scales the small things (seams, bolts, chips): 1 for a machine of a metre. `panel` is the longest side of a
# plate. `silt` is how high the wet silt climbs. `seams` False: the model has its own plates, it is only weathered.
# `bolts` below 1: fewer, smaller and paler ones, for a machine whose texels are too coarse for small dark dots.
# `marks`: mesh, the way the face looks, place on the face (-1..1 to the right and up), height, text; a text of only
# '/' is stripes, one of only '|' is bars.
ROBOTS = {
    "locker": dict(unit=1.0, panel=0.36, silt=0.36, seams=True, wheel=0.6, louvred=[("part_pod_L", "left"), ("part_pod_R", "right")], marks=[
        ("part_pod_L", "left", (-0.56, 0.56), 0.085, "L-07"), ("part_pod_L", "left", (-0.56, 0.33), 0.02, "9 x 70  NET 41"),
        ("part_pod_R", "right", (0.56, 0.56), 0.085, "L-07"), ("part_pod_R", "right", (0.56, 0.33), 0.02, "9 x 70  NET 41"),
        ("part_pod_L", "top", (0.0, -0.62), 0.045, "//////"), ("part_pod_R", "top", (0.0, -0.62), 0.045, "//////"),
        ("part_pod_L", "top", (0.35, 0.55), 0.03, "02"), ("part_pod_R", "top", (-0.35, 0.55), 0.03, "03"),
        ("body_mount_case", "front", (-0.45, 0.1), 0.028, "||||"), ("body_mount_case", "back", (0.4, 0.1), 0.028, "K 114")]),
    "picker": dict(unit=0.75, panel=0.34, silt=0.28, seams=True, wheel=0.7, marks=[
        ("part_emitter_L", "left", (-0.62, 0.0), 0.032, "P-22"), ("part_emitter_R", "right", (0.62, 0.0), 0.032, "P-22"),
        ("part_emitter_L", "top", (0.0, 0.62), 0.02, "////"), ("part_emitter_R", "top", (0.0, 0.62), 0.02, "////"), ("body_mount_hull", "front", (-0.5, 0.0), 0.02, "||||")]),
    "lark": dict(unit=0.75, panel=0.26, silt=-1.0, seams=True, wheel=1.0, marks=[
        ("body_gun", "top", (0.0, 0.1), 0.02, "A-31"), ("body_gun", "top", (0.0, -0.55), 0.014, "////")]),
    "gantry": dict(unit=5.0, panel=1.9, silt=2.6, bolts=0.35, seams=True, wheel=0.7, dense={"leg": 1.5, "steer": 1.7, "strut": 1.1, "bridge": 0.85, "turret": 0.85}, marks=[
        ("body_mount_bridge", "top", (0.0, 0.0), 0.42, "////"), ("body_mount_turret", "round", (0.0, 0.1), 0.42, "G-01"), ("part_leg_FL", "front", (0.0, 0.3), 0.16, "||||"),
        ("body_mount_bridge", "back", (0.0, 0.1), 0.42, "////")]),
    "drover": dict(unit=1.0, panel=0.36, silt=0.75, seams=False, wheel=0.7, marks=[
        ("plate_hull_L", "left", (-0.35, 0.45), 0.055, "D-12"), ("plate_hull_R", "right", (0.35, 0.45), 0.055, "D-12"),
        ("plate_hull_F", "front", (0.58, 0.62), 0.03, "////")]),
    "bulwark": dict(unit=1.5, panel=0.6, silt=1.05, seams=False, wheel=0.6, dense={"gun": 1.6, "turret": 1.2}, marks=[
        ("plate_turret_L_1", "left", (-0.5, 0.0), 0.09, "B-04"), ("plate_turret_R_1", "right", (0.5, 0.0), 0.09, "B-04"),
        ("plate_front_1", "front", (0.0, 0.3), 0.05, "//////")]),
}
FACING = {"left": (-1, 0, 0), "right": (1, 0, 0), "front": (0, 0, -1), "back": (0, 0, 1), "top": (0, 1, 0)}

# Linear colours.
CERAMIC, GRAPHITE, RUBBER, STEEL = range(4)
KIND = {"Strike shell": CERAMIC, "Fired ceramic": CERAMIC, "Strike graph": GRAPHITE, "Flange": GRAPHITE, "Socket": GRAPHITE,
        "Bore": GRAPHITE, "Oxide": GRAPHITE, "Bore shadow": GRAPHITE, "Vane": STEEL, "Strike rubber": RUBBER, "Seal": RUBBER,
        "Strike rim": STEEL, "Machined": STEEL}
WET_SILT, DRY_SILT = np.array([0.105, 0.083, 0.060]), np.array([0.300, 0.255, 0.195])
STAIN, SALT = np.array([0.285, 0.225, 0.155]), np.array([0.70, 0.69, 0.65])
BODY, CORE = np.array([0.31, 0.275, 0.22]), np.array([0.060, 0.058, 0.056])  # what is under the ceramic's glaze
BARE = np.array([0.40, 0.41, 0.41])                                          # metal where the graphite is rubbed off


# ---- the file ----------------------------------------------------------------------------------------------------

TWINS = ("wheel", "fan", "arm", "shin", "steer", "fold", "strut", "leg", "skid", "duct")  # meshes that may share their part of the maps

TYPES = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(self, path):
        data = open(path, "rb").read()
        if data[:4] != b"glTF":
            sys.exit(f"{path} is no .glb file")
        n = struct.unpack("<I", data[12:16])[0]
        self.json, self.bin = json.loads(data[20:20 + n]), data[28 + n:]

    def accessor(self, i):
        a = self.json["accessors"][i]
        v = self.json["bufferViews"][a["bufferView"]]
        kind, width = np.dtype(TYPES[a["componentType"]]), WIDTH[a["type"]]
        at = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        assert v.get("byteStride", kind.itemsize * width) == kind.itemsize * width, "interleaved vertices"
        return np.frombuffer(self.bin, kind, a["count"] * width, at).reshape(-1, width)

    def image(self, i):
        v = self.json["bufferViews"][self.json["images"][i]["bufferView"]]
        at = v.get("byteOffset", 0)
        return Image.open(io.BytesIO(self.bin[at:at + v["byteLength"]]))

    def glows(self, material):
        return max(self.json["materials"][material].get("emissiveFactor", [0])) > 0


class Writer:
    """Collects the buffer of a new file."""
    def __init__(self):
        self.data, self.views, self.accessors = bytearray(), [], []

    def view(self, raw, target=None):
        self.data += b"\0" * (-len(self.data) % 4)
        v = {"buffer": 0, "byteOffset": len(self.data), "byteLength": len(raw)}
        if target:
            v["target"] = target
        self.data += raw
        self.views.append(v)
        return len(self.views) - 1

    def accessor(self, array, like, target=None):
        a = {k: like[k] for k in ("componentType", "type", "normalized") if k in like}
        a["count"] = len(array)
        if "min" in like:
            a["min"], a["max"] = (getattr(array, f)(0).astype(float).tolist() for f in ("min", "max"))
        a["bufferView"] = self.view(array.tobytes(), target)
        self.accessors.append(a)
        return len(self.accessors) - 1

    def save(self, path, doc):
        doc["bufferViews"], doc["accessors"] = self.views, self.accessors
        self.data += b"\0" * (-len(self.data) % 4)
        doc["buffers"] = [{"byteLength": len(self.data)}]
        text = json.dumps(doc, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        with open(path, "wb") as f:
            f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(self.data)))
            f.write(struct.pack("<I4s", len(text), b"JSON") + text)
            f.write(struct.pack("<I4s", len(self.data), b"BIN\0") + self.data)


# ---- noise and small helpers -------------------------------------------------------------------------------------

LATTICE = np.random.default_rng(7).random((64, 64, 64)).astype(np.float32)


def noise(p, per_metre, seed=0):
    """Smooth value noise, 0..1; per_metre may differ by axis."""
    q = p * np.asarray(per_metre, np.float32) + np.array([seed * 7.31, seed * 3.17, seed * 5.77], np.float32)
    cell = np.floor(q)
    f = q - cell
    f = f * f * (3 - 2 * f)
    c = cell.astype(np.int32)
    x0, y0, z0 = (c[:, i] & 63 for i in range(3))
    x1, y1, z1 = (x0 + 1) & 63, (y0 + 1) & 63, (z0 + 1) & 63
    fx, fy, fz = f[:, 0], f[:, 1], f[:, 2]
    def along_x(y, z):
        a = LATTICE[x0, y, z]
        return a + (LATTICE[x1, y, z] - a) * fx
    low = along_x(y0, z0)
    low = low + (along_x(y1, z0) - low) * fy
    high = along_x(y0, z1)
    high = high + (along_x(y1, z1) - high) * fy
    return low + (high - low) * fz


def fbm(p, per_metre, octaves=3, seed=0):
    total, weight, w = 0.0, 0.0, 1.0
    for o in range(octaves):
        total = total + w * noise(p, np.asarray(per_metre) * 2.03 ** o, seed + 11 * o)
        weight, w = weight + w, w * 0.5
    return total / weight


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    colours = any(np.ndim(v) and np.shape(v)[-1] == 3 for v in (a, b))
    return a + (b - a) * (t[:, None] if colours else t)


def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def unit_rows(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-12)


# ---- the parts of the machine ------------------------------------------------------------------------------------

class Piece:
    """One primitive: a mesh's triangles of one material."""
    def __init__(self, glb, mesh, index):
        prim = glb.json["meshes"][mesh]["primitives"][index]
        at = prim["attributes"]
        self.mesh, self.index, self.name = mesh, index, glb.json["meshes"][mesh]["name"]
        self.P = glb.accessor(at["POSITION"]).astype(np.float64)
        self.N = unit_rows(glb.accessor(at["NORMAL"]).astype(np.float64))
        self.uv = glb.accessor(at["TEXCOORD_0"]).astype(np.float64)
        self.I = glb.accessor(prim["indices"]).reshape(-1, 3).astype(np.int64)
        self.material = glb.json["materials"][prim["material"]]
        self.twin = None         # (piece, vertex of that piece for each of ours, mirrored)
        self.new = None          # vertex sources, indices and uv after the unwrap
        self.spins = any(w in self.name for w in ("wheel", "fan", "barrels"))


def welded(P, I):
    """The triangles again on positions alone, and which connected lump each is in."""
    u, back = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    T = back.reshape(-1)[I]
    g = coo_matrix((np.ones(2 * len(T)), (np.r_[T[:, 0], T[:, 1]], np.r_[T[:, 1], T[:, 2]])), shape=(len(u), len(u)))
    return u, T, connected_components(g, False)[1][T[:, 0]]


def find_twins(pieces):
    """Meshes that are the same shape somewhere else, or mirrored, use the first one's picture."""
    by_mesh = {}
    for p in pieces:
        by_mesh.setdefault(p.mesh, []).append(p)
    firsts = []
    for own in by_mesh.values():
        if not any(w in own[0].name for w in TWINS):
            continue
        for first in firsts:
            if len(first) != len(own) or any(len(a.P) != len(b.P) or a.material is not b.material for a, b in zip(first, own)):
                continue
            low = lambda ps: np.min([p.P.min(0) for p in ps], 0)
            high = lambda ps: np.max([p.P.max(0) for p in ps], 0)
            centre, there = (low(own) + high(own)) / 2, (low(first) + high(first)) / 2
            size = np.linalg.norm(high(own) - low(own))
            if abs(size - np.linalg.norm(high(first) - low(first))) > 1e-3 * size:
                continue
            for flip in ((1, 1, 1), (-1, 1, 1), (1, 1, -1), (-1, 1, -1)):
                match = []
                for a, b in zip(first, own):
                    far, i = cKDTree(np.c_[(b.P - centre) * flip, b.N * flip * size]).query(np.c_[a.P - there, a.N * size], distance_upper_bound=0.04 * size, workers=WORKERS)
                    if not np.all(np.isfinite(far)) or np.abs((b.P[i] - centre) * flip - (a.P - there)).max() > 2e-3 * size:
                        break
                    match.append(i)
                if len(match) == len(own):
                    for a, b, i in zip(first, own, match):
                        b.twin = (a, i, np.prod(flip) < 0)
                    break
            if own[0].twin:
                break
        else:
            firsts.append(own)


class Rays:
    def __init__(self, glb, pieces):
        from embreex import rtcore_scene
        from embreex.mesh_construction import TriangleMesh
        self.scene = rtcore_scene.EmbreeScene()
        everything = [Piece(glb, m, i) for m, mesh in enumerate(glb.json["meshes"]) for i in range(len(mesh["primitives"]))]
        V = np.concatenate([p.P[p.I].reshape(-1, 3) for p in everything]).astype(np.float32)
        self.keep = TriangleMesh(self.scene, V, np.arange(len(V)).reshape(-1, 3).astype(np.int32))
        self.low, self.high = V.min(0), V.max(0)
        self.size = float(np.linalg.norm(self.high - self.low))

    def far(self, P, N, count, seed):
        """How far `count` rays from each point get (cosine spread), as (points, count)."""
        rng = np.random.default_rng(seed)
        a, z = rng.random((len(P), count)) * math.tau, np.sqrt(rng.random((len(P), count)))
        side = unit_rows(np.cross(N, np.where(np.abs(N[:, :1]) > 0.8, [[0, 1, 0]], [[1, 0, 0]])))
        up, r = np.cross(N, side), np.sqrt(1 - z * z)
        D = side[:, None] * (r * np.cos(a))[..., None] + up[:, None] * (r * np.sin(a))[..., None] + N[:, None] * (z + 0.02)[..., None]
        O = np.repeat(P + N * 2e-4 * self.size, count, 0)
        hit = self.scene.run(O.astype(np.float32), unit_rows(D.reshape(-1, 3)).astype(np.float32), query="DISTANCE")
        return np.minimum(np.asarray(hit, np.float64), 1e6).reshape(len(P), count)


def unwrap(pieces, rays, how, size):
    """New uv for every piece that is not a twin; what nobody can see gets few texels."""
    import xatlas
    atlas, parts = xatlas.Atlas(), []
    for p in pieces:
        if p.twin:
            continue
        T = p.P[p.I]
        N = unit_rows(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]))
        # The share of each triangle that can be seen, from points all over it; the small ones need fewer.
        big = np.linalg.norm(np.ptp(T, 1), axis=1) > 0.05 * rays.size
        seen, asked = np.zeros(len(T)), np.zeros(len(T))
        for k in range(32):
            i = np.nonzero(big if k > 5 else np.ones(len(T), bool))[0]
            if not len(i):
                break
            c = np.random.default_rng(k).dirichlet((0.8, 0.8, 0.8), len(i))
            seen[i] += (rays.far((T[i] * c[:, :, None]).sum(1), N[i], 24, 40 + k) > 0.6 * rays.size).any(1)
            asked[i] += 1
        seen /= asked
        for group, density in ((seen > 0.35, 1.0), ((seen > 0) & (seen <= 0.35), 0.6), (seen == 0, 0.45 if "pod" in p.name else 0.14)):  # a pod comes off
            if not group.any():
                continue
            used, I = np.unique(p.I[group], return_inverse=True)
            scale = density * (how["wheel"] if p.spins else next((v for k, v in how.get("dense", {}).items() if k in p.name), 1.0))
            atlas.add_mesh((p.P[used] * scale).astype(np.float32), I.reshape(-1, 3).astype(np.uint32), p.N[used].astype(np.float32))
            parts.append((p, used))
    charts, pack = xatlas.ChartOptions(), xatlas.PackOptions()
    charts.max_cost = 3.0
    pack.resolution, pack.padding, pack.bilinear, pack.rotate_charts = size, 5, True, True
    atlas.generate(charts, pack)
    if atlas.atlas_count != 1:
        pack.texels_per_unit = atlas.texels_per_unit * 0.9 / math.sqrt(atlas.atlas_count)
        pack.resolution = 0
        atlas.generate(charts, pack)
    shrink = np.array([atlas.width, atlas.height]) / max(atlas.width, atlas.height)
    collected = {}
    for k, (p, used) in enumerate(parts):
        source, I, uv = atlas[k]
        old = collected.setdefault(id(p), (p, [], [], []))
        old[2].append(I.astype(np.int64) + sum(len(s) for s in old[1]))
        old[1].append(used[source])
        old[3].append(uv.astype(np.float64) * shrink)
    for p, source, I, uv in collected.values():
        p.new = (np.concatenate(source), np.concatenate(I), np.concatenate(uv))
    for p in pieces:
        if p.twin:
            first, match, mirrored = p.twin
            source, I, uv = first.new
            p.new = (match[source], I[:, ::-1] if mirrored else I, uv)
    return atlas.chart_count, atlas.utilization


# ---- the bake ----------------------------------------------------------------------------------------------------

class Texels:
    """Everything known about each covered texel, as flat arrays."""


def rasterise(pieces, size, swatches, unit):
    t = Texels()
    own = [p for p in pieces if not p.twin]
    P, N, UV, OLD, I, piece = [], [], [], [], [], []
    base = 0
    for k, p in enumerate(own):
        source, tri, uv = p.new
        P.append(p.P[source]); N.append(p.N[source]); UV.append(uv * size); OLD.append(p.uv[source])
        I.append(tri + base); piece.append(np.full(len(tri), k))
        base += len(source)
    P, N, UV, OLD, I, piece = (np.concatenate(a) for a in (P, N, UV, OLD, I, piece))
    A = UV[I]
    low = np.clip(np.floor(A.min(1) - 0.5).astype(int), 0, size - 1)
    span = np.clip(np.ceil(A.max(1) + 0.5).astype(int), 1, size) - low
    e1, e2 = A[:, 1] - A[:, 0], A[:, 2] - A[:, 0]
    area = e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]
    area = np.where(np.abs(area) < 1e-9, 1e-9, area)
    owner = np.full(size * size, -1, np.int32)
    B1, B2 = np.zeros(size * size, np.float32), np.zeros(size * size, np.float32)
    cells = span[:, 0] * span[:, 1]
    batches = np.cumsum(cells) // 6_000_000
    for b in np.unique(batches):
        tri = np.nonzero(batches == b)[0]
        n = cells[tri]
        which = np.repeat(tri, n)
        inside = np.arange(len(which)) - np.repeat(np.cumsum(n) - n, n)
        x, y = low[which, 0] + inside % span[which, 0], low[which, 1] + inside // span[which, 0]
        dx, dy = x + 0.5 - A[which, 0, 0], y + 0.5 - A[which, 0, 1]
        b1 = (dx * e2[which, 1] - dy * e2[which, 0]) / area[which]
        b2 = (dy * e1[which, 0] - dx * e1[which, 1]) / area[which]
        ok = (b1 >= -1e-4) & (b2 >= -1e-4) & (b1 + b2 <= 1.0001)
        to = y[ok] * size + x[ok]
        owner[to], B1[to], B2[to] = which[ok], b1[ok], b2[ok]
    t.size, t.at = size, np.nonzero(owner >= 0)[0]
    t.tri = owner[t.at]
    b1, b2 = B1[t.at][:, None], B2[t.at][:, None]
    blend = lambda V: (V[I[t.tri, 0]] * (1 - b1 - b2) + V[I[t.tri, 1]] * b1 + V[I[t.tri, 2]] * b2)
    t.P, t.N = blend(P).astype(np.float32), unit_rows(blend(N)).astype(np.float32)
    # Metres along u and v for one texel.
    d1, d2 = P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]
    du = (d1 * e2[:, 1:] - d2 * e1[:, 1:]) / area[:, None]
    dv = (d2 * e1[:, :1] - d1 * e2[:, :1]) / area[:, None]
    lengths = np.stack([np.linalg.norm(du, axis=1), np.linalg.norm(dv, axis=1)], 1)
    t.texel = np.median(lengths[t.tri].max(1))
    t.metres = np.clip(lengths, 0.2 * t.texel, 8 * t.texel)[t.tri].astype(np.float32)
    # Lumps, kinds and flat colours.
    t.tris, t.points, t.owners = I, P, own
    lump, kind, colour, metal, rough = (np.zeros(len(I), int), np.zeros(len(I), int), np.zeros((len(I), 3)), np.zeros(len(I)), np.zeros(len(I)))
    lumps, start = 0, 0
    for p in own:
        n = len(p.new[1])
        s = slice(start, start + n)
        _, _, l = welded(P, I[s])
        l = np.unique(l, return_inverse=True)[1]
        lump[s] = l + lumps
        lumps += l.max() + 1
        pbr = p.material["pbrMetallicRoughness"]
        if "baseColorTexture" in pbr:
            c = OLD[I[s]].mean(1) % 1.0
            h, w = swatches.shape[:2]
            colour[s] = swatches[(c[:, 1] * h).astype(int) % h, (c[:, 0] * w).astype(int) % w]
            bright, spread = colour[s].mean(1), np.ptp(colour[s], axis=1)
            blue_green = colour[s][:, 1] > 1.6 * colour[s][:, 0]
            colour[s] = np.where(blue_green[:, None], bright[:, None], colour[s])  # no blue on a robot: a pale lens
            kind[s] = np.where(bright > 0.12, CERAMIC, GRAPHITE)
            if "wheel" in p.name:
                kind[s] = np.where(bright > 0.12, STEEL, RUBBER)
            metal[s], rough[s] = np.where(kind[s] == GRAPHITE, 0.3, 0.0), 0.62
        else:
            colour[s] = pbr.get("baseColorFactor", [1, 1, 1])[:3]
            if p.material["name"] == "Fired ceramic":
                colour[s] *= 1.2  # closer to the other plates
            kind[s] = KIND.get(p.material["name"], GRAPHITE)
            metal[s], rough[s] = pbr.get("metallicFactor", 1) * 0.8, pbr.get("roughnessFactor", 1)
        start += n
    # What is called rubber but is as big as a box of the frame is painted like the frame.
    whole = np.bincount(lump, np.linalg.norm(np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]), axis=1) / 2)[lump]
    boxes = (kind == RUBBER) & (whole > 0.12 * unit * unit) & ~np.array([p.spins for p in own])[piece]
    kind[boxes], colour[boxes] = GRAPHITE, colour[boxes] * 1.9
    t.lump_of, t.kind_of, t.piece_of = lump, kind, piece
    t.lump, t.kind, t.colour = lump[t.tri], kind[t.tri], colour[t.tri].astype(np.float32)
    t.metal, t.rough, t.spins = metal[t.tri].astype(np.float32), rough[t.tri].astype(np.float32), np.array([p.spins for p in own])[piece[t.tri]]
    return t


def edge_distance(t, unit):
    """How far each texel is from the nearest sharp outward edge of its own lump."""
    u, back = np.unique(np.round(t.points, 5), axis=0, return_inverse=True)
    T = back.reshape(-1)[t.tris]
    V = u[T]
    N = unit_rows(np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0]))
    middle = V.mean(1)
    E = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]])
    tri = np.tile(np.arange(len(T)), 3)
    key = (t.lump_of[tri].astype(np.int64) * len(u) + E.min(1)) * len(u) + E.max(1)
    order = np.argsort(key, kind="stable")
    same = np.nonzero(key[order][1:] == key[order][:-1])[0]
    a, b, e = tri[order[same]], tri[order[same + 1]], E[order[same]]
    sharp = np.einsum("ij,ij->i", N[a], N[b]) < math.cos(math.radians(36))  # the sides of a round thing are no edges
    outward = np.einsum("ij,ij->i", N[a], middle[b] - middle[a]) < 0
    a, e = a[sharp & outward], e[sharp & outward]
    long = np.linalg.norm(u[e[:, 0]] - u[e[:, 1]], axis=1)
    n = np.maximum((long / (4e-3 * unit)).astype(int), 1) + 1
    which = np.repeat(np.arange(len(e)), n)
    f = (np.arange(len(which)) - np.repeat(np.cumsum(n) - n, n)) / np.repeat(n - 1, n)
    points = u[e[which, 0]] * (1 - f[:, None]) + u[e[which, 1]] * f[:, None]
    away = 1000.0  # lumps far apart in a fourth direction
    reach = 0.05 * unit
    d, _ = cKDTree(np.c_[points, t.lump_of[a[which]] * away]).query(np.c_[t.P, t.lump * away], distance_upper_bound=reach, workers=WORKERS)
    return np.minimum(d, reach).astype(np.float32)


def shade(t, rays, unit):
    """(open sky, open close by), 0..1: from rays at some of the texels, spread to all of them."""
    rng = np.random.default_rng(3)
    some = rng.choice(len(t.at), min(220_000, len(t.at)), replace=False)
    far = rays.far(t.P[some].astype(np.float64), t.N[some].astype(np.float64), 40, 5)
    wide = np.clip(far / (0.22 * rays.size), 0, 1).mean(1)
    near = np.clip(far / (0.06 * unit), 0, 1).mean(1)
    w = 0.02 * rays.size
    d, i = cKDTree(np.c_[t.P[some], t.N[some] * w]).query(np.c_[t.P, t.N * w], k=9, workers=WORKERS)
    k = (0.02 + near[i]) / (d + 1e-4 * rays.size)  # what is inside another part says little about its neighbours
    k /= k.sum(1, keepdims=True)
    return (wide[i] * k).sum(1).astype(np.float32), (near[i] * k).sum(1).astype(np.float32)


class Face:
    """One flat side of a lump (or the outside of a round one) with its own right and up, in metres."""
    def __init__(self, texels, x, y, normal, up, name, kind, wraps=False):
        self.i, self.x, self.y, self.normal, self.up, self.name, self.kind, self.wraps = texels, x, y, normal, up, name, kind, wraps
        self.box = (x.min(), y.min(), x.max(), y.max())
        self.w, self.h = self.box[2] - self.box[0], self.box[3] - self.box[1]


def find_faces(t, smallest):
    V = t.points[t.tris]
    cross = np.cross(V[:, 1] - V[:, 0], V[:, 2] - V[:, 0])
    area = np.linalg.norm(cross, axis=1) / 2
    N = unit_rows(cross)
    order = np.argsort(t.lump, kind="stable")
    starts = np.searchsorted(t.lump[order], np.arange(t.lump_of.max() + 2))
    by_lump = np.argsort(t.lump_of, kind="stable")
    tri_starts = np.searchsorted(t.lump_of[by_lump], np.arange(t.lump_of.max() + 2))
    faces, rounds = [], []
    for l in range(t.lump_of.max() + 1):
        tri, texels = by_lump[tri_starts[l]:tri_starts[l + 1]], order[starts[l]:starts[l + 1]]
        if area[tri].sum() < smallest ** 2 or len(texels) < 400 or t.owners[t.piece_of[tri[0]]].spins:
            continue
        name = t.owners[t.piece_of[tri[0]]].name
        n, a, all_of_it = N[tri], area[tri], area[tri].sum()
        ways = []  # the directions its flat sides look, most area first
        left = a.copy()
        while left.max() > 0:
            d = n[np.argmax(np.where(left > 0, [left[np.abs(n @ n[k]) > 0.999].sum() if left[k] > 0 else 0 for k in range(len(n))], 0))] if len(n) < 200 else n[np.argmax(left)]
            on = (n @ d > 0.995) & (left > 0)
            ways.append((left[on].sum(), d))
            left[on] = 0
            if len(ways) > 24:
                break
        flat = sum(w for w, _ in sorted(ways, key=lambda q: -q[0])[:6]) / all_of_it
        axis = max((np.eye(3)[k] for k in range(3)), key=lambda e: a[(np.abs(n @ e) < 0.12) | (np.abs(n @ e) > 0.97)].sum())
        sides = np.abs(n @ axis) < 0.12
        P, M = t.P[texels], t.N[texels]
        if flat < 0.62 and a[sides].sum() > 0.25 * all_of_it and len(ways) > 9:  # round
            c = (V[tri].reshape(-1, 3).min(0) + V[tri].reshape(-1, 3).max(0)) / 2
            u = np.cross(axis, [0, 0, 1.0]) if abs(axis[2]) < 0.9 else np.array([1.0, 0, 0])
            v = np.cross(axis, u)
            q = P - c
            r = np.hypot(q @ u, q @ v)
            on = np.abs(M @ axis) < 0.3
            R = float(r[on].max()) if on.any() else 0
            on &= r > 0.8 * R
            if on.sum() > 300:
                faces.append(Face(texels[on], -np.arctan2(q[on] @ u, q[on] @ v) * R, q[on] @ axis, None, axis, name, t.kind[texels[0]], True))
            for s in (1, -1):
                cap = M @ axis * s > 0.97
                if cap.sum() > 300:
                    rounds.append((texels[cap], np.arctan2(q[cap] @ u, q[cap] @ v), r[cap], float(r[cap].max()), float(r[cap].min()), t.kind[texels[0]]))
            continue
        for _, d in sorted(ways, key=lambda q: -q[0])[:10]:
            on = M @ d > 0.985
            if on.sum() < 300:
                continue
            # Up is the machine's up, or forward on a flat top: along the lump's own edges, which may lean.
            up = np.array([0, 1.0, 0]) if abs(d[1]) < 0.75 else np.array([0, 0, -1.0])
            along = max((e * np.sign(e @ up) for w, e in ways if abs(e @ d) < 0.3 and w > 0.02 * all_of_it), key=lambda e: e @ up, default=up)
            up = along if along @ up > 0.75 else up
            up = unit_rows(up - d * (up @ d))
            right = np.cross(up, d)
            f = Face(texels[on], (P[on] @ right), (P[on] @ up), d, up, name, t.kind[texels[0]])
            if min(f.w, f.h) > 0.25 * smallest and max(f.w, f.h) > smallest:
                faces.append(f)
    return faces, rounds


def split(box, longest, rng, inner=(False,) * 4):
    """Cuts a side into plates: (x0, y0, x1, y1) and which of the four sides are seams."""
    x0, y0, x1, y1 = box
    w, h = x1 - x0, y1 - y0
    if max(w, h) <= longest or min(w, h) < 0.12 * longest:
        return [(box, inner)]
    l, b, r, o = inner
    f = rng.choice([0.5, 0.5, 0.42, 0.58, 0.36, 0.64]) if max(w, h) < 2.4 * longest else rng.choice([0.45, 0.5, 0.55])
    if w >= h:
        m = x0 + w * f
        return split((x0, y0, m, y1), longest, rng, (l, b, True, o)) + split((m, y0, x1, y1), longest, rng, (True, b, r, o))
    m = y0 + h * f
    return split((x0, y0, x1, m), longest, rng, (l, b, r, True)) + split((x0, m, x1, y1), longest, rng, (l, True, r, o))


def rounded_box(x, y, cx, cy, hx, hy, r):
    qx, qy = np.abs(x - cx) - hx + r, np.abs(y - cy) - hy + r
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def segment_distance(x, y, points):
    best = np.full(len(x), 1e9, np.float32)
    for (ax, ay), (bx, by) in zip(points[:-1], points[1:]):
        dx, dy = bx - ax, by - ay
        s = np.clip(((x - ax) * dx + (y - ay) * dy) / max(dx * dx + dy * dy, 1e-12), 0, 1)
        best = np.minimum(best, np.hypot(x - ax - s * dx, y - ay - s * dy))
    return best


@functools.lru_cache(None)
def stencil(text):
    """A mark as it is sprayed through a plate: white on black, 128 high, with bridges in the round letters."""
    high = 128
    if set(text) <= set("/|"):
        n = len(text)
        im = Image.new("L", (int(high * 0.62 * n), high), 0)
        d = ImageDraw.Draw(im)
        for k in range(n):
            x, lean = k * high * 0.62, high * 0.35 if text[0] == "/" else 0
            d.polygon([(x, high), (x + lean, 0), (x + lean + high * 0.27, 0), (x + high * 0.27, high)], fill=255)
        return np.asarray(im, np.float32) / 255
    font = ImageFont.truetype(FONT, int(high * 1.25))
    x0, y0, x1, y1 = font.getbbox(text)
    im = Image.new("L", (x1 - x0, y1 - y0), 0)
    d = ImageDraw.Draw(im)
    d.text((-x0, -y0), text, font=font, fill=255)
    at = 0.0
    for ch in text:
        wide = font.getlength(ch)
        if ch in "0689OBDPRQA4":
            d.rectangle([at + wide / 2 - 7, 0, at + wide / 2 + 6, y1 - y0], fill=0)
        at += wide
    im = im.resize((max(int(im.width * high / im.height), 1), high), Image.LANCZOS)
    return np.asarray(im, np.float32) / 255


class Work:
    """What the plates, bolts, cracks and marks leave behind, per texel."""
    def __init__(self, n):
        zero = lambda: np.zeros(n, np.float32)
        self.height, self.gap, self.hole, self.bolt, self.crack, self.broken, self.mark, self.drip = (zero() for _ in range(8))
        self.tone = np.ones(n, np.float32)
        self.seam = np.full(n, 1.0, np.float32)  # metres to the nearest seam


def bolts(w, i, x, y, places, r, texel, up=None, raised=False, dark=1.0):
    for bx, by in places:
        near = np.abs(x - bx) < 5 * r
        if up is not None:
            near &= (y < by + 5 * r) & (y > by - 40 * r)
        else:
            near &= np.abs(y - by) < 5 * r
        k = np.nonzero(near)[0]
        if not len(k):
            continue
        dx, dy = x[k] - bx, y[k] - by
        d, soft = np.hypot(dx, dy), max(texel, 0.14 * r)
        to = i[k]
        head = 1 - smooth(r - soft, r, d)
        angle = np.arctan2(dy, dx)
        hexagon = d * np.cos((angle + bx * 40) % (math.pi / 3) - math.pi / 6)
        if raised:
            w.height[to] += 0.35 * r * (1 - smooth(0.80 * r - soft, 0.80 * r + soft, hexagon))
            w.gap[to] = np.maximum(w.gap[to], dark * 0.55 * np.exp(-((d - 1.05 * r) / (0.25 * r + 0.5 * texel)) ** 2))
        else:
            ring = np.exp(-((d - 1.12 * r) / (0.20 * r + 0.4 * texel)) ** 2)
            w.height[to] -= 0.22 * r * ring + 0.30 * r * (1 - smooth(0.42 * r - soft, 0.42 * r + soft, hexagon))
            w.gap[to] = np.maximum(w.gap[to], dark * np.maximum(0.8 * ring, 0.9 * (1 - smooth(0.42 * r - soft, 0.42 * r + soft, hexagon))))
        w.bolt[to] = np.maximum(w.bolt[to], head)
        if up is not None:
            below = np.clip(-dy, 0, None)
            w.drip[to] = np.maximum(w.drip[to], 0.8 * np.exp(-(dx / (0.75 * r)) ** 2) * np.exp(-below / (14 * r)) * (dy < 0))


def on_face(f, wanted):
    """Where a mark on this face has its middle: (x, y, half width, half height) for each."""
    out = []
    for name, way, (fx, fy), high, text in wanted:
        if f.name == name and way != "round" and not f.wraps and f.normal @ np.array(FACING[way]) > 0.8:
            picture = stencil(text)
            out.append(((f.box[0] + f.box[2]) / 2 + fx * f.w / 2, (f.box[1] + f.box[3]) / 2 + fy * f.h / 2, high * picture.shape[1] / picture.shape[0] / 2, high / 2))
    return out


def plates(t, w, faces, how, seed):
    """Seams, bolts, hatches, vents, cracks and broken corners."""
    unit, texel = how["unit"], t.texel
    mm = 1e-3 * unit
    gap = max(3.4 * mm, 1.55 * texel)
    for number, f in enumerate(faces):
        rng = np.random.default_rng(zlib.crc32(f"{seed} {f.name} {number}".encode()))
        ceramic, i, x, y = f.kind == CERAMIC, f.i, f.x, f.y
        if f.kind not in (CERAMIC, GRAPHITE):
            continue
        steep = f.wraps and abs(f.up[1]) > 0.8 or not f.wraps and abs(f.normal[1]) < 0.75
        hidden = not f.wraps and f.normal[1] < -0.8
        wide = f.w * f.h
        cut = how["seams"] and not hidden
        rects = split(f.box, how["panel"] * (1.0 if ceramic else 1.25), rng, (f.wraps, False, f.wraps, False)) if cut else [(f.box, (False,) * 4)]
        special = rng.permutation(len(rects))
        busy = on_face(f, how["marks"])
        louvred = any(f.name == n and not f.wraps and f.normal @ np.array(FACING[way]) > 0.8 for n, way in how.get("louvred", ()))
        for order, ((x0, y0, x1, y1), inner) in enumerate(rects):
            k = np.nonzero((x >= x0) & (x <= x1) & (y >= y0) & (y <= y1))[0]
            if len(k) < 60:
                continue
            to, px, py, pw, ph = i[k], x[k], y[k], x1 - x0, y1 - y0
            least = min(pw, ph)
            if cut:
                edges = [px - x0, py - y0, x1 - px, y1 - py]
                d = np.min([e if s else np.full(len(k), 1.0) for e, s in zip(edges, inner)], 0).astype(np.float32)
                w.seam[to] = np.minimum(w.seam[to], d)
                depth = 2.6 * mm if ceramic else 1.4 * mm
                w.height[to] -= depth * (1 - smooth(0.35 * gap, gap, d)) + 0.7 * mm * (1 - smooth(gap, gap + 6 * mm, d))
                w.gap[to] = np.maximum(w.gap[to], 1 - smooth(0.45 * gap, 1.05 * gap, d))
                # No two plates sit quite the same.
                lean = rng.normal(0, 0.006 if ceramic else 0.004, 2)
                w.height[to] += (px - (x0 + x1) / 2) * lean[0] + (py - (y0 + y1) / 2) * lean[1]
                w.tone[to] *= 1 + rng.normal(0, 0.035 if ceramic else 0.10)
                if steep and inner[3]:
                    w.drip[to] = np.maximum(w.drip[to], np.exp(-(y1 - py) / (70 * mm)))
            what = special[order] % 6 if cut else 9
            taken = any(mx - mw < x1 and mx + mw > x0 and my - mh < y1 and my + mh > y0 for mx, my, mw, mh in busy)
            large = least > 110 * mm and not taken
            if cut and large and what == 1:  # a hatch
                m = 26 * mm
                s = rounded_box(px, py, (x0 + x1) / 2, (y0 + y1) / 2, pw / 2 - m, ph / 2 - m, 12 * mm)
                w.height[to] -= 1.8 * mm * np.exp(-(s / (0.8 * gap)) ** 2)
                w.gap[to] = np.maximum(w.gap[to], 0.9 * np.exp(-(s / (0.62 * gap)) ** 2))
                w.tone[to] *= np.where(s < 0, 0.965, 1.0)
                w.seam[to] = np.minimum(w.seam[to], np.abs(s))
                lx, ly = x1 - m - 20 * mm, (y0 + y1) / 2
                latch = rounded_box(px, py, lx, ly, 8 * mm, 15 * mm, 7 * mm)
                w.height[to] -= 2.2 * mm * (1 - smooth(-2 * mm, 1 * mm, latch))
                w.hole[to] = np.maximum(w.hole[to], 0.8 * (1 - smooth(-1.5 * mm, 0.5 * mm, latch)))
                for hy in (y0 + m + 0.22 * (ph - 2 * m), y1 - m - 0.22 * (ph - 2 * m)):
                    hinge = rounded_box(px, py, x0 + m, hy, 6 * mm, 13 * mm, 3 * mm)
                    on = 1 - smooth(-1.5 * mm, 0.5 * mm, hinge)
                    w.height[to] += 2.2 * mm * on
                    w.bolt[to] = np.maximum(w.bolt[to], on)
            elif cut and large and what == 3 and least > 150 * mm and not louvred:  # a vent
                n, step = 4, 15 * mm
                cy = y0 + 38 * mm + 1.5 * step
                for s in range(n):
                    slot = rounded_box(px, py, x1 - 32 * mm - 0.15 * pw, y0 + 34 * mm + s * step, 0.15 * pw, 3.4 * mm, 3.4 * mm)
                    on = 1 - smooth(-max(1.2 * mm, 0.5 * texel), max(1.0 * mm, 0.5 * texel), slot)
                    w.height[to] -= 3.5 * mm * on
                    w.hole[to] = np.maximum(w.hole[to], on)
            elif cut and large and not ceramic and what in (0, 4):  # a pocket milled into the frame
                m = 24 * mm
                s = rounded_box(px, py, (x0 + x1) / 2, (y0 + y1) / 2, pw / 2 - m, ph / 2 - m, 10 * mm)
                w.height[to] -= 2.4 * mm * (1 - smooth(-3 * mm, 1 * mm, s))
                w.gap[to] = np.maximum(w.gap[to], 0.45 * np.exp(-(s / (3 * mm)) ** 2))
            if cut and least > 62 * mm:  # bolts in the corners, and between them on long sides
                m = 17 * mm if ceramic else 13 * mm
                xs, ys = [x0 + m, x1 - m], [y0 + m, y1 - m]
                places = [(a, b) for a in xs for b in ys] if least > 105 * mm else [(xs[0], ys[0]), (xs[1], ys[1])]
                between = (170 if ceramic else 95) * mm * (1 if how.get("bolts", 1) == 1 else 2.2)
                for side, low, high in ((0, x0, x1), (1, y0, y1)):
                    n = int((high - low - 2 * m) / between)
                    for s in range(1, n + 1):
                        v = low + m + (high - low - 2 * m) * s / (n + 1)
                        places += [(v, ys[0]), (v, ys[1])] if side == 0 else [(xs[0], v), (xs[1], v)]
                bolts(w, to, px, py, places, max((6.2 if ceramic else 4.6) * mm * (1 if how.get("bolts", 1) == 1 else 0.6), 1.3 * texel), texel, f.up if steep else None, raised=not ceramic, dark=how.get("bolts", 1))
            if not ceramic or least < 90 * mm or hidden:
                continue
            luck = rng.random()
            if luck < (0.36 if how["seams"] else 0.45):  # a hairline crack from an edge inwards
                side = rng.integers(4)
                along = rng.uniform(0.2, 0.8)
                start = [(x0, y0 + ph * along), (x1, y0 + ph * along), (x0 + pw * along, y0), (x0 + pw * along, y1)][side]
                turn = [0, math.pi, math.pi / 2, -math.pi / 2][side] + rng.uniform(-0.5, 0.5)
                lines, step = [], 0.055 * least + 6 * mm
                def walk(at, turn, n):
                    line = [at]
                    for s in range(n):
                        turn += rng.normal(0, 0.55)
                        long = step * rng.uniform(0.5, 1.4)
                        line.append((line[-1][0] + math.cos(turn) * long, line[-1][1] + math.sin(turn) * long))
                        if len(lines) < 2 and s > 1 and rng.random() < 0.2:
                            lines.append(None)
                            walk(line[-1], turn + rng.choice([-0.9, 0.9]), int(rng.integers(2, 5)))
                    lines.append(line)
                walk(start, turn, int(rng.integers(7, 13)))
                for line in filter(None, lines):
                    c = segment_distance(px, py, line)
                    fade = np.clip(1.15 - np.hypot(px - start[0], py - start[1]) / (step * 12), 0.45, 1)
                    thin = max(1.0 * mm, 0.78 * texel)
                    on = np.exp(-(c / thin) ** 2) * fade
                    w.crack[to] = np.maximum(w.crack[to], on)
                    w.height[to] -= 0.8 * mm * on
                r = rng.uniform(9, 17) * mm  # and a flake gone where it began
                d = np.hypot(px - start[0], py - start[1]) + 7 * mm * (fbm(t.P[to], 60 / unit, 2, 5) - 0.5)
                w.broken[to] = np.maximum(w.broken[to], 1 - smooth(r - 1.5 * mm, r + 0.5 * mm, d))
                w.height[to] -= 1.6 * mm * (1 - smooth(r - 6 * mm, r + 0.5 * mm, d))
            elif luck < 0.55 and wide > 0.02 * unit * unit:  # a corner knocked off
                cx, cy = rng.choice([x0, x1]), rng.choice([y0, y1])
                r = rng.uniform(16, 30) * mm
                n = 22 * mm * (fbm(t.P[to], 38 / unit, 3, 9) - 0.5)
                d = (np.abs(px - cx) + np.abs(py - cy)) * 0.75 + n
                w.broken[to] = np.maximum(w.broken[to], 1 - smooth(r - 1.2 * mm, r + 0.4 * mm, d))
                w.height[to] -= 2.0 * mm * (1 - smooth(r - 7 * mm, r + 0.5 * mm, d))


def rings(t, w, rounds, how):
    """A circle of bolts and turned grooves on the ends of round things."""
    mm = 1e-3 * how["unit"]
    for i, angle, r, R, inside, kind in rounds:
        if R < 50 * mm or kind == RUBBER:
            continue
        at = R - 14 * mm
        n = max(int(math.tau * at / (75 * mm)), 6)
        a = (angle * n / math.tau + 0.5) % 1.0 - 0.5
        bolts(w, i, a * math.tau * at / n, r - at, [(0.0, 0.0)], max(4.6 * mm, 1.8 * t.texel), t.texel, raised=True)
        for groove in (R - 26 * mm, 0.5 * R):
            if groove > inside:
                g = np.exp(-((r - groove) / max(1.4 * mm, 0.7 * t.texel)) ** 2)
                w.height[i] -= 0.9 * mm * g
                w.gap[i] = np.maximum(w.gap[i], 0.7 * g)


def marks(t, w, faces, wanted, sky):
    for name, way, (fx, fy), high, text in wanted:
        # The biggest side that can be seen; "round" is the front of a drum.
        fits = [f for f in faces if f.name == name and (f.wraps if way == "round" else not f.wraps and f.normal @ np.array(FACING[way]) > 0.8)]
        if not fits:
            print(f"  no face for the mark '{text}' on {name}")
            continue
        f = max(fits, key=lambda q: q.w * q.h * sky[q.i].mean() ** 2)
        picture = stencil(text)
        wide = high * picture.shape[1] / picture.shape[0]
        cx = 0.0 if f.wraps else (f.box[0] + f.box[2]) / 2 + fx * f.w / 2
        cy = (f.box[1] + f.box[3]) / 2 + fy * f.h / 2
        x, y = f.x - cx, f.y - cy
        k = np.nonzero((np.abs(x) < wide / 2) & (np.abs(y) < high / 2))[0]
        if not len(k):
            continue
        at = np.stack([(0.5 - y[k] / high) * picture.shape[0] - 0.5, (x[k] / wide + 0.5) * picture.shape[1] - 0.5])
        soft = ndimage.gaussian_filter(picture, max(0.4 * t.texel / high * 128, 0.6))
        w.mark[f.i[k]] = np.maximum(w.mark[f.i[k]], ndimage.map_coordinates(soft, at, order=1, mode="constant"))


def paint(t, w, edge, sky, close, how, rays):
    """The maps from everything known: colour, roughness, metal, occlusion, and the height for the normals."""
    unit, P, N = how["unit"], t.P, t.N
    mm = 1e-3 * unit
    f = 1 / unit
    y = P[:, 1]
    colour, metal, rough = t.colour.astype(np.float32).copy(), t.metal.copy(), t.rough.copy()
    ceramic, graphite, rubber, steel = (t.kind == k for k in range(4))
    broad, middle, fine = fbm(P, 3.1 * f, 3, 1), fbm(P, 14 * f, 3, 2), fbm(P, 75 * f, 2, 3)
    grain = noise(P, min(0.3 / t.texel, 420 * f), 4)
    still = ~t.spins

    # The clean surface.
    warm = np.array([1.0, 0.955, 0.87], np.float32)
    colour[ceramic] *= np.array([1.0, 0.97, 0.92], np.float32)
    colour[ceramic] *= (0.95 + 0.10 * middle[ceramic] + 0.05 * (fine[ceramic] - 0.5))[:, None]
    colour[ceramic] = mix(colour[ceramic], colour[ceramic] * warm * 0.95, smooth(0.45, 0.75, broad[ceramic]))
    dark = ~ceramic
    colour[dark] *= (0.72 + 0.42 * middle[dark] + 0.28 * fine[dark])[:, None]
    colour *= w.tone[:, None]
    rough[ceramic] = 0.40 + 0.20 * middle[ceramic] + 0.10 * (fine[ceramic] - 0.5)
    rough[graphite] = 0.40 + 0.22 * middle[graphite] + 0.14 * (fine[graphite] - 0.5)
    rough[steel] = 0.30 + 0.25 * middle[steel]
    rough[rubber] = 0.74 + 0.14 * fine[rubber]
    metal[graphite], metal[steel], metal[rubber], metal[ceramic] = 0.35, 0.75, 0.0, 0.0
    height = w.height + mm * (0.10 * (fine - 0.5) + 0.05 * (grain - 0.5) * graphite + 0.35 * (middle - 0.5) * ceramic)

    # Marks: thin, worn, and gone where the plate is broken.
    ink = w.mark * smooth(0.18, 0.42, 0.55 * fine + 0.45 * middle)
    colour = mix(colour, np.where(ceramic[:, None], np.array([0.050, 0.055, 0.062]), np.array([0.42, 0.41, 0.38])).astype(np.float32), 0.88 * ink)
    rough = mix(rough, 0.62, ink)

    # Seams, slots, bolts and cracks.
    black = np.array([0.018, 0.018, 0.019], np.float32)
    colour = mix(colour, black, 0.92 * np.maximum(w.gap, w.hole))
    rough = mix(rough, 0.85, w.gap)
    colour = mix(colour, np.array([0.085, 0.088, 0.092], np.float32), how.get("bolts", 1) * w.bolt * (1 - w.gap))
    metal, rough = mix(metal, 0.6, w.bolt * (1 - w.gap)), mix(rough, 0.42, w.bolt * (1 - w.gap))
    colour = mix(colour, np.array([0.075, 0.066, 0.055], np.float32), 0.88 * w.crack)

    # Edges: ceramic chips down to its body and then its dark core, graphite rubs down to bare metal.
    corner = np.minimum(edge, np.where(ceramic, w.seam, 1.0) + 8 * mm)
    uneven = 0.55 * fbm(P, 26 * f, 3, 21) + 0.45 * fbm(P, 7 * f, 2, 22)
    reach = np.maximum((uneven - 0.56) * 85 * mm, 0)
    soft = max(0.6 * mm, 0.75 * t.texel)
    chip = np.where(ceramic, 1 - smooth(reach - 1.3 * soft, reach + 0.7 * soft, corner), 0) * smooth(0, 1.5 * soft, reach)
    chip = np.maximum(chip, w.broken * ceramic)
    deep = np.where(ceramic, 1 - smooth(0.55 * reach - 2 * soft - 0.6 * mm, 0.55 * reach - 0.6 * mm, corner), 0) * smooth(2 * mm, 2 * mm + 2 * soft, reach)
    deep = np.maximum(deep, w.broken * smooth(0.46, 0.56, fbm(P, 45 * f, 2, 23)))
    colour = mix(colour, (BODY * 1.0).astype(np.float32), chip)
    colour = mix(colour, CORE.astype(np.float32), 0.92 * deep)
    rough = mix(rough, 0.78, chip)
    height -= 0.9 * mm * chip * (corner < 0.03 * unit) + 0.5 * mm * deep
    polish = 1 - smooth(0.5 * mm, 9 * mm, edge)  # hands and weather take the edge off the glaze
    colour = np.where(ceramic[:, None], mix(colour, np.minimum(colour * 1.10, 0.8), polish * (1 - chip)), colour)
    rub = np.where(graphite | steel, (1 - smooth(0.6 * mm, 4.5 * mm, edge - 7 * mm * (uneven - 0.5))) * smooth(0.36, 0.60, uneven), 0)
    scratch = noise(P @ np.array([[0.8, 0.1, 0.6], [-0.1, 1, 0.1], [-0.6, 0.1, 0.8]], np.float32), np.array([9, min(330, 0.22 / t.texel / f), 12]) * f, 31) * noise(P, 6 * f, 32)
    rub = np.maximum(rub, np.where((graphite | steel) & still, 0.26 * smooth(0.62, 0.74, scratch), 0))
    rub *= 1.0 if how["seams"] else 0.45  # the finer models have edges enough
    colour, metal, rough = mix(colour, BARE.astype(np.float32), 0.78 * rub), mix(metal, 0.92, rub), mix(rough, 0.33, rub)

    # Water has run down from the seams and bolts, and off the top edges.
    wall = 1 - smooth(0.55, 0.85, np.abs(N[:, 1]))
    runs = smooth(0.42, 0.78, 0.65 * noise(P, np.array([75, 2.6, 75]) * f, 41) + 0.35 * noise(P, np.array([190, 7, 190]) * f, 42))
    old = smooth(0.40, 0.75, noise(P, np.array([22, 1.5, 22]) * f, 43))
    stain = wall * still * np.clip(0.95 * w.drip * runs + 0.38 * old * runs, 0, 1)
    colour = mix(colour, np.where(ceramic[:, None], STAIN, STAIN * 0.75).astype(np.float32), np.where(ceramic, 0.62, 0.42).astype(np.float32) * stain)
    rough = mix(rough, 0.68, 0.7 * stain)

    # Silt: thick and wet near the ground and in corners, a dry film higher up, splashes in between.
    corner_dirt = smooth(0.35, 0.95, 1 - close) * smooth(0.02, 0.22, sky)  # none where two parts touch: one may come off
    lift = 0.30 * (broad - 0.5) + 0.22 * (middle - 0.5)
    if how["silt"] > 0:
        level = np.clip(1 - y / how["silt"], -3, 1)
        splash = smooth(0.0, 0.62, level + lift + 0.20 * (N[:, 1] < -0.4) + 0.35 * (corner_dirt - 0.3))
        drops = smooth(0.76, 0.80, noise(P, 95 * f, 51) * 0.55 + noise(P, 42 * f, 52) * 0.45 + 0.16 * np.clip(level, -1, 1))
    else:
        level = np.zeros_like(y) - 1
        splash, drops = np.zeros_like(y), np.zeros_like(y)
    ledge = smooth(0.75, 0.95, N[:, 1])
    film = still * np.where(rubber | steel | (graphite & (not how["seams"])), 0.55, 1.0) * (0.62 * corner_dirt * (0.45 + 0.55 * smooth(0.25, 0.7, broad)) * (0.8 + 0.4 * fine) + 0.15 * ledge * smooth(0.40, 0.75, middle))
    cover = np.maximum(np.maximum(splash * (0.35 + 0.65 * smooth(0.30, 0.62, fine * 0.5 + middle * 0.5 + 0.55 * level)), 0.55 * drops * smooth(-0.5, 0.1, level)), film)
    if t.spins.any():
        for k, p in enumerate(t.owners):
            if "wheel" not in p.name:
                continue
            on = np.nonzero(t.piece_of[t.tri] == k)[0]
            c = (p.P.min(0) + p.P.max(0)) / 2
            r = np.hypot(P[on, 1] - c[1], P[on, 2] - c[2]) / (np.ptp(p.P[:, 1]) / 2)
            tread = smooth(0.70, 0.95, r)
            cover[on] = np.clip(0.10 + 0.34 * tread + 0.40 * corner_dirt[on] + 0.9 * (middle[on] - 0.52), 0.03, 0.88) * (1 - 0.6 * (edge[on] < 1.2 * mm))
            level[on] = 0.15 + 0.35 * tread
    wet = smooth(0.05, 0.55, level + 0.4 * (broad - 0.5) + 0.35 * corner_dirt)
    silt_tone = np.where(t.spins, 0.55, 1.0)  # a tyre stays the darkest thing on a machine
    silt = mix(np.broadcast_to(DRY_SILT.astype(np.float32), colour.shape), WET_SILT.astype(np.float32), wet) * ((0.80 + 0.40 * fine) * silt_tone)[:, None]
    cover = np.clip(cover * (1 - 0.35 * w.bolt), 0, 0.94).astype(np.float32)
    colour = mix(colour, silt.astype(np.float32), cover)
    rough = mix(rough, mix(np.full(len(y), 0.90, np.float32), 0.48, wet), cover)
    metal = metal * (1 - cover)
    height += 0.9 * mm * smooth(0.35, 0.9, cover) * (0.5 + fine)

    # Salt: a pale edge where the wet ended, and under what stayed damp.
    crust = smooth(0.50, 0.68, 0.5 * fbm(P, 30 * f, 3, 61) + 0.5 * fbm(P, 9 * f, 2, 62))
    if how["silt"] > 0:
        band = np.exp(-((y - how["silt"] * (1.02 + 0.30 * (broad - 0.5))) / (0.16 * how["silt"])) ** 2)
    else:
        band = 0.35 * smooth(0.5, 0.7, broad)
    bloom = still * crust * np.clip(0.75 * band + 0.55 * w.drip * wall + 0.35 * smooth(0.2, 0.5, corner_dirt), 0, 1) * (1 - cover)
    colour = mix(colour, SALT.astype(np.float32), np.where(ceramic, 0.45, 0.15).astype(np.float32) * bloom)
    rough, metal = mix(rough, 0.88, bloom), metal * (1 - 0.7 * bloom)

    occlusion = np.clip(0.30 + 0.70 * sky ** 0.8, 0, 1) * np.clip(0.45 + 0.55 * close / 0.8, 0, 1) * (1 - 0.6 * np.maximum(w.gap, w.hole))
    loose = np.array([p.name.startswith(("part_", "plate_", "weak_")) for p in t.owners])[t.piece_of[t.tri]]
    covered = loose * (1 - smooth(0.02, 0.20, sky))  # what touches the machine now is in the open once it is off
    occlusion = np.maximum(occlusion, 0.7 * covered)
    colour *= mix(0.86 + 0.14 * np.clip(close / 0.7, 0, 1), 1.0, covered)[:, None]
    return colour, np.clip(rough, 0.2, 1), np.clip(metal, 0, 1), np.clip(occlusion, 0, 1), height


def normals(t, height):
    """Slope of the height along u and v; the picture's v runs down and +Y is up."""
    n = t.size
    H, on = np.zeros(n * n, np.float32), np.zeros(n * n, bool)
    H[t.at], on[t.at] = height, True
    def slope(step, room):
        ahead, behind = t.at + step, t.at - step
        a = room[1] & on[np.clip(ahead, 0, n * n - 1)]
        b = room[0] & on[np.clip(behind, 0, n * n - 1)]
        up = np.where(a, H[np.clip(ahead, 0, n * n - 1)], height)
        down = np.where(b, H[np.clip(behind, 0, n * n - 1)], height)
        return (up - down) / np.maximum(a.astype(np.float32) + b, 1)
    x, y = t.at % n, t.at // n
    du = slope(1, (x > 0, x < n - 1)) / t.metres[:, 0]
    dv = slope(n, (y > 0, y < n - 1)) / t.metres[:, 1]
    steep = np.maximum(np.hypot(du, dv) / 1.1, 1)
    return unit_rows(np.stack([-du / steep, dv / steep, np.ones_like(du)], 1))


def picture(t, values, nearest):
    """Flat values as an image, with the gaps between the charts filled from the nearest texel."""
    flat = np.zeros((t.size * t.size, values.shape[1]), np.float32)
    flat[t.at] = values
    return np.clip(flat[nearest] * 255 + 0.5, 0, 255).astype(np.uint8).reshape(t.size, t.size, -1)


def surface(source, target, size, maps):
    began = time.time()
    robot = os.path.splitext(os.path.basename(source))[0]
    if robot not in ROBOTS:
        sys.exit(f"'{robot}' is none of {', '.join(ROBOTS)}")
    how, glb = ROBOTS[robot], Glb(source)
    doc = glb.json
    if MARK in doc["asset"].get("extras", {}):
        sys.exit(f"{source} has its surface already; start from the plain model (see the top of this file)")
    pieces = [Piece(glb, m, i) for m, mesh in enumerate(doc["meshes"]) for i, p in enumerate(mesh["primitives"]) if not glb.glows(p["material"])]
    find_twins(pieces)
    rays = Rays(glb, pieces)
    charts, used = unwrap(pieces, rays, how, size)
    swatches = to_linear(np.asarray(glb.image(0).convert("RGB"), np.float32) / 255)
    t = rasterise(pieces, size, swatches, how["unit"])
    print(f"{robot}: {charts} charts, {used:.0%} of the maps used, {t.texel * 1000:.1f} mm a texel, {time.time() - began:.0f} s")
    edge = edge_distance(t, how["unit"])
    sky, close = shade(t, rays, how["unit"])
    w = Work(len(t.at))
    faces, rounds = find_faces(t, 0.10 * how["unit"])
    plates(t, w, faces, how, robot)
    if how["seams"]:
        rings(t, w, rounds, how)
    marks(t, w, faces, how["marks"], sky)
    colour, rough, metal, occlusion, height = paint(t, w, edge, sky, close, how, rays)
    covered = np.zeros(size * size, bool)
    covered[t.at] = True
    r, c = ndimage.distance_transform_edt(~covered.reshape(size, size), return_distances=False, return_indices=True)
    nearest = (r * size + c).reshape(-1)
    images = {
        "colour": Image.fromarray(picture(t, to_srgb(colour), nearest)),
        "normal": Image.fromarray(picture(t, normals(t, height) * 0.5 + 0.5, nearest)),
        "surface": Image.fromarray(picture(t, np.stack([occlusion, rough, metal], 1), nearest)).resize((size // 2, size // 2), Image.BOX),
    }

    # The new file: everything as it was, but for the vertices of these pieces and the pictures.
    out, done = Writer(), {}
    def carry(i, target=None):
        if i not in done:
            done[i] = out.accessor(glb.accessor(i), doc["accessors"][i], target)
        return done[i]
    fresh = {(p.mesh, p.index): p for p in pieces}
    new = json.loads(json.dumps(doc))
    for m, mesh in enumerate(new["meshes"]):
        for k, prim in enumerate(mesh["primitives"]):
            p = fresh.get((m, k))
            if not p:
                prim["attributes"] = {a: carry(i, 34962) for a, i in prim["attributes"].items()}
                prim["indices"] = carry(prim["indices"], 34963)
                continue
            vertex, I, uv = p.new
            for a, i in prim["attributes"].items():
                values = uv.astype("<f4") if a == "TEXCOORD_0" else glb.accessor(i)[vertex]
                prim["attributes"][a] = out.accessor(values, doc["accessors"][i], 34962)
            wide = len(vertex) > 65535
            prim["indices"] = out.accessor(I.reshape(-1, 1).astype("<u4" if wide else "<u2"), {"componentType": 5125 if wide else 5123, "type": "SCALAR"}, 34963)
    for skin in new.get("skins", []):
        skin["inverseBindMatrices"] = carry(skin["inverseBindMatrices"])
    new["images"], new["textures"] = [], []
    for name, image in images.items():
        data = io.BytesIO()
        if name == "normal":
            image.save(data, "PNG", optimize=False, compress_level=9)
        else:
            image.save(data, "JPEG", quality=93 if name == "colour" else 90, subsampling=0)
        new["images"].append({"bufferView": out.view(data.getvalue()), "mimeType": "image/png" if name == "normal" else "image/jpeg", "name": f"{robot} {name}"})
        new["textures"].append({"sampler": 0, "source": len(new["images"]) - 1})
        if maps:
            os.makedirs(maps, exist_ok=True)
            image.save(os.path.join(maps, f"{robot}-{name}.png"))
    for i, material in enumerate(new["materials"]):
        if glb.glows(i):
            continue
        material["pbrMetallicRoughness"] = {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 2}, "metallicFactor": 1, "roughnessFactor": 1}
        material["normalTexture"], material["occlusionTexture"] = {"index": 1, "scale": NORMAL_SCALE}, {"index": 2}
    new["asset"].setdefault("extras", {})[MARK] = 1
    out.save(target, new)
    print(f"{robot}: {os.path.getsize(source) / 1e6:.1f} MB before, {os.path.getsize(target) / 1e6:.1f} MB now, {time.time() - began:.0f} s")


# ---- the check ---------------------------------------------------------------------------------------------------

def check(old_path, new_path):
    """Everything the game relies on is as it was."""
    a, b = Glb(old_path), Glb(new_path)
    wrong = []
    def same(what, x, y):
        if x != y:
            wrong.append(what)
    same("nodes (names, places, children)", a.json["nodes"], b.json["nodes"])
    same("scenes", a.json["scenes"], b.json["scenes"])
    same("materials (names)", [m["name"] for m in a.json["materials"]], [m["name"] for m in b.json["materials"]])
    same("glowing materials", [m for i, m in enumerate(a.json["materials"]) if a.glows(i)], [m for i, m in enumerate(b.json["materials"]) if b.glows(i)])
    same("mesh names", [m["name"] for m in a.json["meshes"]], [m["name"] for m in b.json["meshes"]])
    for x, y in zip(a.json["skins"], b.json["skins"]):
        same("bones", x["joints"], y["joints"])
        same("bind pose", a.accessor(x["inverseBindMatrices"]).tobytes(), b.accessor(y["inverseBindMatrices"]).tobytes())
    most = 0.0
    for x, y in zip(a.json["meshes"], b.json["meshes"]):
        same(f"{x['name']}: materials", [p["material"] for p in x["primitives"]], [p["material"] for p in y["primitives"]])
        for k, (p, q) in enumerate(zip(x["primitives"], y["primitives"])):
            at = f"{x['name']} {k}"
            get = lambda g, r, n: g.accessor(r["attributes"][n]) if n != "I" else g.accessor(r["indices"]).reshape(-1, 3).astype(int)
            P, Q, I, J = get(a, p, "POSITION"), get(b, q, "POSITION"), get(a, p, "I"), get(b, q, "I")
            same(f"{at}: bounding box", (P.min(0).tolist(), P.max(0).tolist()), (Q.min(0).tolist(), Q.max(0).tolist()))
            same(f"{at}: triangles", len(I), len(J))
            # Every corner with its normal, bones and weights.
            whole = lambda g, r: {v.tobytes() for v in np.concatenate([np.ascontiguousarray(get(g, r, n)).view(np.uint8).reshape(len(get(g, r, n)), -1) for n in ("POSITION", "NORMAL", "JOINTS_0", "WEIGHTS_0")], 1)}
            same(f"{at}: corners, normals, bones, weights", whole(a, p), whole(b, q))
            size = lambda V, T: float(np.linalg.norm(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]).astype(np.float64), axis=1).sum() / 2)
            if abs(size(P, I) - size(Q, J)) > 1e-4 * size(P, I):
                wrong.append(f"{at}: surface area")
            def facing(g, r, V, T):  # do the triangles look the way their normals do?
                return np.mean(np.einsum("ij,ij->i", np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]), get(g, r, "NORMAL")[T].sum(1)) >= 0)
            if facing(b, q, Q, J) < facing(a, p, P, I) - 0.002:
                wrong.append(f"{at}: triangles turned over")
            weights = get(b, q, "WEIGHTS_0").sum(1)
            most = max(most, float(np.abs(weights - 1).max()))
            uv = b.accessor(q["attributes"]["TEXCOORD_0"])
            if not b.glows(q["material"]) and (uv.min() < 0 or uv.max() > 1):
                wrong.append(f"{at}: uv outside the picture")
    meshes, prims = len(b.json["meshes"]), sum(len(m["primitives"]) for m in b.json["meshes"])
    print(f"{os.path.basename(new_path)}: {meshes} meshes, {prims} parts, {len(b.json['skins'][0]['joints'])} bones, {len(b.json['materials'])} materials, "
          f"weight sums within {most:.1e} of 1, {os.path.getsize(old_path) / 1e6:.2f} -> {os.path.getsize(new_path) / 1e6:.2f} MB: " + ("the same" if not wrong else "DIFFERENT"))
    for w in wrong:
        print("  not the same: " + w)
    return not wrong


if __name__ == "__main__":
    args = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    args.add_argument("plain")
    args.add_argument("out")
    args.add_argument("--check", action="store_true", help="only compare the two files")
    args.add_argument("--size", type=int, default=2048)
    args.add_argument("--maps", help="a folder for the maps as pictures")
    a = args.parse_args()
    if a.check:
        sys.exit(0 if check(a.plain, a.out) else 1)
    surface(a.plain, a.out, a.size, a.maps)
