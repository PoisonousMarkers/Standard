"""Fit the work clothes and finish the five material sheets on folk.py's skinned meshes.

Run on the original base meshes with python folk_finish.py INPUT_DIR OUTPUT_DIR [name ...].
The input can also be the original folk_*.glb files from 93c6173a. No body database needed.
Coordinates here are the game's, in metres, Y up and +Z towards the viewer.
"""
import argparse
import io
import json
from pathlib import Path
import struct

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

from folk import FOLK, rgb, unit


class Model:
    """Only the packed, single-buffer format written by folk.py. Keep all animation data verbatim."""
    def __init__(self, source):
        data = source.read_bytes()
        size = struct.unpack_from("<I", data, 12)[0]
        self.doc = doc = json.loads(data[20:20 + size])
        if doc["asset"]["generator"] != "folk.py":
            raise ValueError(f"Expected an unfinished folk.py model at {source}")
        self.views = []
        for view in doc["bufferViews"]:
            start = 28 + size + view["byteOffset"]
            self.views.append(data[start:start + view["byteLength"]])
        self.mesh = {}
        self.material = {}
        for p in doc["meshes"][0]["primitives"]:
            mat = doc["materials"][p["material"]]
            self.material[mat["name"]] = mat
            self.mesh[mat["name"]] = Mesh(self, p)
        bind = self.array(doc["skins"][0]["inverseBindMatrices"])
        self.joints = {doc["nodes"][i]["name"]: -m[12:15] for i, m in zip(doc["skins"][0]["joints"], bind)}

    def array(self, index):
        a = self.doc["accessors"][index]
        dtype = {5126: "<f4", 5121: "u1", 5123: "<u2"}[a["componentType"]]
        return np.frombuffer(self.views[a["bufferView"]], dtype).reshape(a["count"], -1).copy()

    def image(self, slot, pixels=None, quality=0):
        img = self.doc["images"][self.doc["textures"][slot["index"]]["source"]]
        if pixels is None:
            return np.array(Image.open(io.BytesIO(self.views[img["bufferView"]])).convert("RGB"), float)
        if "uri" in img:
            del img["uri"]
            img["bufferView"] = len(self.views)
            self.views.append(b"")
            self.doc["bufferViews"].append(dict(buffer=0))
        blob = io.BytesIO()
        im = Image.fromarray(np.clip(pixels, 0, 255).astype("u1"))
        if quality:
            im.save(blob, "JPEG", quality=quality, subsampling=0)
        else:
            im.save(blob, "PNG")
        img["mimeType"] = "image/jpeg" if quality else "image/png"
        self.views[img["bufferView"]] = blob.getvalue()

    def save(self, path):
        for mesh in self.mesh.values():
            mesh.pack(self)
        blob = bytearray()
        for view, data in zip(self.doc["bufferViews"], self.views):
            blob.extend(bytes(-len(blob) % 4))
            view.update(byteOffset=len(blob), byteLength=len(data))
            blob.extend(data)
        self.doc["asset"]["generator"] = "folk.py + folk_finish.py"
        self.doc["buffers"][0]["byteLength"] = len(blob)
        blob.extend(bytes(-len(blob) % 4))
        header = json.dumps(self.doc, separators=(",", ":")).encode()
        header += b" " * (-len(header) % 4)
        path.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(blob), len(header), b"JSON")
                         + header + struct.pack("<I4s", len(blob), b"BIN\0") + blob)


class Mesh:
    def __init__(self, model, primitive):
        self.indices = [primitive["attributes"][k] for k in ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0")]
        self.indices.append(primitive["indices"])
        self.v, self.n, self.uv, self.j, self.w, triangles = map(model.array, self.indices)
        self.t = triangles.reshape(-1, 3).astype(int)
        self.parts = []

    def add(self, v, t, uv, binding):
        normal = np.zeros_like(v, dtype=float)
        a, b, c = v[t].transpose(1, 0, 2)
        faces = unit(np.cross(b - a, c - a))
        for i in t.T:
            np.add.at(normal, i, faces)
        j, w = (np.broadcast_to(q, (len(v), 4)) for q in binding)
        self.parts.append((v, unit(normal), uv, j, w, t))

    def pack(self, model):
        pieces = [(self.v, self.n, self.uv, self.j, self.w, self.t), *self.parts]
        offsets = np.cumsum([0] + [len(p[0]) for p in pieces[:-1]])
        fields = [np.concatenate(col) for col in list(zip(*pieces))[:-1]]
        fields.append(np.concatenate([p[-1] + offset for p, offset in zip(pieces, offsets)]).reshape(-1))
        if len(fields[0]) > 65536 or not all(np.isfinite(x).all() for x in fields):
            raise ValueError("Invalid mesh or index overflow")
        for index, field in zip(self.indices, fields):
            a = model.doc["accessors"][index]
            dtype = model.array(index).dtype
            a["count"] = len(field)
            if "min" in a:
                a.update(min=field.min(0).tolist(), max=field.max(0).tolist())
            model.views[a["bufferView"]] = field.astype(dtype).tobytes()


# Jaw breadth, cheek relief, nose projection, brow slope, sweep of the part, sleeve padding (mm).
CUT = {
    "breaker":  (5, 2, 3, -3, 1, 10), "gunsmith": (-2, 3, 1, 2, -1, 5),
    "chandler": (2, 3, 2, 3, 1, 6),   "smith": (1, 1, 4, -2, -1, 7),
    "netmaker": (-2, 2, 3, 1, -1, 4), "winchman": (4, 3, 1, -2, 1, 12),
    "operator": (-3, 2, 0, 3, 1, 4),  "boatman": (2, 1, 5, -3, -1, 11),
    "sitter": (3, 1, 2, -1, 1, 8),    "sitter2": (-1, 2, 3, 3, -1, 5),
    "mother": (1, 2, 0, 1, 1, 4),     "lad": (-3, 1, -1, 2, -1, 6),
    "cook": (3, 3, 0, 2, 1, 5),       "carrier": (2, 2, 4, -1, -1, 10),
    "sweeper": (-2, 1, 3, 2, 1, 6),   "girl": (-2, 3, 1, 1, 1, 5),
    "oldman": (-3, 1, 5, 3, -1, 5),   "singer": (1, 3, 1, 3, -1, 6),
    "cass": (1, 2, -1, 1, 1, 3),      "ames": (-4, 1, 3, -3, 1, 2),
}


def deform(mesh, warp):
    # Transform normals by the inverse transpose, preserving hard edges and the sewn UV splits.
    v = mesh.v.astype(float)
    jacobian = np.stack([(warp(v + d) - warp(v - d)) / .0002 for d in np.eye(3) * .0001], axis=1)
    mesh.n = unit(np.linalg.solve(jacobian, mesh.n[..., None])[..., 0])
    mesh.v = warp(v)


def tailor(model, name, eye):
    jaw, cheek, nose, _, _, padding = CUT[name]
    def portrait(v):
        x, y, z = ((v - eye) * 1000).T
        def field(cx, cy, cz, a, b, c):
            return np.exp(-((abs(x) - cx) / a)**2 - ((y - cy) / b)**2 - ((z - cz) / c)**2)
        chin = field(47, -78, -19, 25, 26, 43)
        bone = field(43, -30, 0, 19, 15, 25)
        tip = field(0, -34, 29, 13, 18, 21)
        change = np.c_[np.tanh(x / 23) * (chin * jaw + bone * cheek * .6),
                       bone * .6, tip * nose + bone * cheek]
        return v + change * .001
    for key in ("skin", "hair"):
        deform(model.mesh[key], portrait)

    joints = model.joints
    def sleeves(v):
        out = v.copy()
        for s in ("L", "R"):
            shoulder = joints["arm_" + s]
            axis = joints["fore_" + s] - shoulder
            t = np.clip(((v - shoulder) @ axis) / (axis @ axis), 0, 1)
            radial = v - shoulder - t[:, None] * axis
            r = np.linalg.norm(radial, axis=1)
            puff = np.sin(np.pi * t)**2 * np.exp(-((r - .061) / .046)**4)
            out += unit(radial) * (.001 * padding * puff)[:, None]
        return out
    for key in ("cloth", "gear"):
        deform(model.mesh[key], sleeves)



def noise(rng, shape, radius):
    a = gaussian_filter(rng.standard_normal(shape), radius, mode="wrap")
    return a / max(a.std(), 1e-6)


def complexion(model, name, rng):
    look = FOLK[name]
    skin = model.material["skin"]["pbrMetallicRoughness"]
    slot = skin["baseColorTexture"]
    base = model.image(slot)
    n = len(base)
    y, x = np.mgrid[:n, :n] / n
    x, y = (x - .5) * 300, (.4 - y) * 300
    separation = abs(model.mesh["eye"].v[:, 0]).mean() * 1000
    dx = abs(x) - separation
    def wash(mask, colour):
        base[:] += mask[..., None] * (np.array(colour) - base)
    def spot(a, b, w, h):
        return np.exp(-((abs(x) - a) / w)**2 - ((y - b) / h)**2)
    tone = np.array(rgb(look["skin"]))
    # The face chart also carries hands at top left and the nape along its bottom edge.
    face = np.clip((95 - abs(x)) / 20, 0, 1) * np.clip((142 + y) / 26, 0, 1)
    shade = tone * [.58, .49, .47]
    wash(.36 * spot(separation, 10, 21, 10), shade)
    crease = y - 10 + .021 * dx**2
    wash(.30 * np.exp(-(crease/1.35)**2 - (dx/14)**4), shade)
    wash(.18 * spot(10, -40, 5, 4) + .26 * spot(0, -88, 16, 5), shade)
    wash(.21 * spot(39, -25, 18, 10) + .19 * spot(0, -26, 5, 15), tone * [1.18, 1.12, 1.04])
    wash(.24 * spot(52, -55, 19, 16) + .35 * spot(0, -119, 54, 14), shade)
    if look.get("old"):
        for i in range(3):
            crow = y + 1 + i * 3 - (.22 - i * .26) * (dx - 16)
            wash(.29 * np.exp(-crow**2 / 1.2 - ((dx - 21) / 7)**2), shade)
        wash(.24 * np.exp(-((abs(x) - 19 + (y + 51) * .48) / 2)**2 - ((y + 54) / 14)**2), shade)
    grain = noise(rng, x.shape, .55)
    if look.get("stubble"):
        wash(.48 * np.clip(grain - 1, 0, 1) * (spot(32, -78, 25, 23) + spot(55, -51, 13, 25)), tone * .3)
    base *= 1 + (face * (.017 * grain + .022 * noise(rng, x.shape, 4)))[..., None]
    # Feather the painted brow into a tapered arch with individually inclined hairs.
    arch = 23 + CUT[name][3] * dx / 18 - .012 * (dx - 2)**2
    arch += .8 * np.tanh(x / 10) * CUT[name][4]
    width = 15 if name == "cass" else 20
    hair = np.array(rgb(look["hair"]))
    wash(.8 * np.exp(-((y - 22) / 6)**4 - (dx / 21)**8), tone)
    mass = np.clip(1 - (dx / width)**2, 0, 1)
    depth = (2.1 if look["sex"] == "female" else 3.2) * mass**.55 + .3
    stroke = np.sin(3 * dx - 1.5 * (y - arch))
    wash((.85 + .13 * stroke) * np.exp(-((y - arch) / depth)**2) * np.minimum(1, mass * 5), hair * .76)
    model.image(slot, base)
    skin["roughnessFactor"] = .56
    iris = model.material["eye"]["pbrMetallicRoughness"]
    slot = iris["baseColorTexture"]
    a = model.image(slot)
    y, x = np.mgrid[:len(a), :len(a)] / len(a) - .5
    radius, angle = np.hypot(x, y), np.arctan2(y, x)
    fibres = .10 * np.sin(47 * angle + 18 * radius) + .08 * np.cos(73 * angle)
    ring = np.exp(-((radius - .18) / .058)**4)
    a *= (1 + ring * (fibres - .7 * y) - .32 * np.clip(-y * 3, 0, 1))[..., None]
    shine = np.exp(-((x + .076)**2 + (y + .084)**2) / .00057)
    model.image(slot, a + (243 - a) * shine[..., None])
    iris["roughnessFactor"] = .37


def strands(model, name, eye, rng):
    mesh = model.mesh["hair"]
    mat = model.material["hair"]
    pbr = mat["pbrMetallicRoughness"]
    # Keep the tint. Each lock now has a root, a satin ridge and a grain along its length.
    y, x = np.mgrid[:256, :256] / 256
    fibre = noise(rng, x.shape, (24, .65))
    locks = noise(rng, x.shape, (50, 5))
    grain = .08 * fibre + .11 * locks
    a = (192 + 195 * grain + 34 * np.sin(np.pi * y)**2)[..., None]
    model.image(pbr["baseColorTexture"], a * [1.02, 1, .97], 94)
    model.image(mat["normalTexture"], 127.5 + 127.5 * unit(np.stack(
        [-np.gradient(grain, axis=1) * 4, np.gradient(grain, axis=0), np.ones_like(x)], -1)), 94)
    mat["normalTexture"]["scale"] = .72
    pbr["roughnessFactor"] = .67
    side = CUT[name][4]
    x, y, z = (mesh.v - eye).T
    mesh.uv = np.c_[x * 6 + z * 4 + side * y * 2, .5 + y * 4]
    look = FOLK[name]
    # Follow the actual crown in radial sections. Leave clearance for hats, visors and headphones.
    center = eye + [0, .032, -.077]
    style = look["hair_style"]
    short = style == "short"
    # Use the source silhouette for volume. Small, unequal locks break up its reflection.
    count = {"short": 24, "bun": 32, "long": 34, "full": 28}[style]
    part = side * (.35 if style == "bun" else .17)
    start = .43 if look.get("hat") else 1.33
    for i in range(count):
        a = (i + rng.uniform(-.31, .31)) * 2 * np.pi / count
        if look.get("hat") and np.cos(a) > .55:
            continue
        if "headset" in look.get("kit", "") and abs(np.cos(a)) < .28:
            continue
        finish = np.interp(np.cos(a), [-1, -.4, .16, .55, 1], [-.94, -.69, -.15, .23, .23])
        finish += rng.uniform(-.135, .065)
        u = np.linspace(0, 1, 13)
        lat = finish + (start + rng.uniform(-.17, .13) - finish) * (1-u)
        sweep = side * {"short": .28, "full": .81, "long": .66, "bun": .48}[style]
        if style in ("bun", "long"):
            sweep -= .68 * np.tanh(4 * np.sin(a - part))
        lon = a + (sweep + rng.uniform(-.09, .09)) * (1-u)**1.5
        lon += .075 * np.sin(2*np.pi*u + a + rng.uniform(-.8, .8))
        direction = np.c_[np.sin(lon) * np.cos(lat), np.sin(lat), np.cos(lon) * np.cos(lat)]
        path, kept, bindings = [], [], []
        for j, d in enumerate(direction):
            hit = surface(mesh, center, d)
            if hit is None or hit[0] < .052:
                if path:
                    break
                continue
            point = center + d * hit[0]
            if path and np.linalg.norm(point - path[-1]) > .043:
                break  # The ray reached the bun or a plait across open air.
            path.append(point)
            bindings.append(hit[1])
            kept.append(j)
        if len(path) < 4:
            continue
        path = np.array(path)
        d = direction[kept]
        across = unit(np.cross(d, np.gradient(path, axis=0)))
        t = np.linspace(0, 1, len(path))
        width = (.007 if short else .011) * rng.uniform(.65, 1.27) * (.08 + np.sin(t*np.pi)**.72)
        height = width * (.22 if look.get("hat") else .37)
        path -= d * (.0032 * (1 - np.sin(t * np.pi))**2)[:, None]
        arc = np.linspace(0, 2 * np.pi, 6, endpoint=False)
        v = (path[:, None] + across[:, None] * (width[:, None] * np.cos(arc))[..., None]
             + d[:, None] * (height[:, None] * np.sin(arc) - .001)[..., None])
        uv = np.stack(np.meshgrid(.5 + .43 * np.cos(arc), t), -1)
        joints, weights = (np.repeat(q, 6, axis=0) for q in zip(*bindings))
        cap = np.array([[0, j, j+1] for j in range(1, 5)])
        triangles = np.vstack([strip(len(path), 6), cap[:, ::-1], cap + 6*(len(path)-1)])
        mesh.add(v.reshape(-1, 3), triangles, uv.reshape(-1, 2), (joints, weights))


def strip(rows, columns):
    a = np.arange((rows - 1) * columns)
    b = a + 1 - columns * (a % columns == columns - 1)
    return np.vstack([np.c_[a, b, b + columns], np.c_[a, b + columns, a + columns]])


def surface(mesh, origin, direction, limit=np.inf):
    """Outermost intersection and the interpolated joint weights there."""
    if not hasattr(mesh, "rays"):
        a, b, c = mesh.v[mesh.t].transpose(1, 0, 2)
        mesh.rays = a, b - a, c - a
    a, e, f = mesh.rays
    h = np.cross(direction, f)
    dot = lambda x, y: np.sum(x * y, axis=-1)
    det = dot(e, h)
    inv = np.divide(1., det, out=np.zeros_like(det), where=abs(det) > 1e-11)
    q = np.cross(origin - a, e)
    u, v = dot(origin - a, h) * inv, dot(direction, q) * inv
    dist = np.where((u >= 0) & (v >= 0) & (u + v <= 1), dot(f, q) * inv, 0)
    dist[dist > limit] = 0
    i = dist.argmax()
    if dist[i] <= 0:
        return None
    ids = mesh.t[i]
    weights = mesh.w[ids] * np.array([1 - u[i] - v[i], u[i], v[i]])[:, None]
    summed = np.bincount(mesh.j[ids].ravel(), weights.ravel(), minlength=4)
    joints = np.argsort(-summed)[:4]
    return dist[i], (joints, summed[joints] / summed[joints].sum())



# Gear atlas cells. The last two squares are reserved for webbing and waxed leather.
SHELL, MARKED, CALM, PANEL, GRAPHITE, POUCH, STEEL, RUBBER = range(8)
GLASS, RIM, GREEN, BONE, WEB, HIDE = 9, 10, 12, 13, 14, 15


def finish_materials(model, rng):
    mat = model.material["gear"]["pbrMetallicRoughness"]
    slot, factors = mat["baseColorTexture"], mat["metallicRoughnessTexture"]
    albedo, mr = model.image(slot), model.image(factors)
    # The source packs one 32 px factor tile per 128 px paint tile.
    scale = len(albedo) // len(mr)
    mr = mr.repeat(scale, axis=0).repeat(scale, axis=1)
    # Match player-armour/src/style_c.py and armour.py. Keep the existing markings.
    c = len(albedo) // 4
    for i, colour, rough, metal in (
        (SHELL, "#b4b3aa", .52, 0), (MARKED, "#b4b3aa", .52, 0),
        (CALM, "#a3a298", .58, 0), (PANEL, "#b4b3aa", .52, 0),
        (GRAPHITE, "#2e3032", .50, 0), (STEEL, "#888b89", .39, .84),
        (RUBBER, "#232426", .72, 0), (GLASS, "#06080b", .10, 0),
        (RIM, "#777975", .48, .35), (GREEN, "#5e6a55", .58, 0),
        (WEB, "#1c1d1e", .90, 0), (HIDE, "#563c2b", .66, 0)):
        y, x = divmod(i, 4)
        area = np.s_[y*c:y*c+c, x*c:x*c+c]
        tile = albedo[area]
        if i < 4:
            tile *= np.array(rgb(colour)) / [214, 211, 202]
        else:
            tile[:] = rgb(colour)
        mr[area] = [255, 255 * rough, 255 * metal]
    y, x = np.mgrid[:len(albedo), :len(albedo)]
    edge = np.maximum(abs(x % c - c/2), abs(y % c - c/2)) / c
    grain = noise(rng, x.shape, .68)
    chips = np.clip((edge - .38) * 12, 0, 1) * np.clip(grain - 1.03, 0, 1) * (y < c)
    albedo *= (1 - .57 * chips + .027 * grain + .035 * noise(rng, x.shape, 6))[..., None]
    mr[..., 1] += 9 * grain + 18 * chips
    model.image(slot, albedo, 95)
    model.image(factors, mr, 93)


def gear_uv(uv, cell):
    # Keep the full worn surface on small fittings too.
    return (np.array([cell % 4, cell // 4]) + .06 + .88 * np.asarray(uv)) / 4


class Mount:
    """A rigid cluster follows one sample of the underlying jacket. Dimensions are in mm."""
    def __init__(self, model, x, y, back=False):
        self.gear = model.mesh["gear"]
        self.forward = np.array([0., 0., -1. if back else 1.])
        self.right = np.array([self.forward[2], 0., 0.])
        self.up = np.array([0., 1., 0.])
        origin = model.joints["chest"] + [x / 1000, y / 1000, 0]
        cloth = model.mesh["cloth"]
        distance, self.binding = surface(cloth, origin, self.forward)
        # Follow the tangent of the chest so the outside edge does not hang in space.
        slopes = []
        for axis in (self.right, self.up):
            hits = [surface(cloth, origin + axis * delta, self.forward) for delta in (-.022, .022)]
            slopes.append(np.clip((hits[1][0] - hits[0][0]) / .044, -.6, .6) if all(hits) else 0)
        self.at = origin + self.forward * distance
        self.right = unit(self.right + self.forward * slopes[0])
        self.forward = unit(np.cross(self.right, self.up + self.forward * slopes[1]))
        self.up = np.cross(self.forward, self.right)

    def piece(self, outline, x, y, z, thickness, cell, bevel=1.5, tilt=0):
        angle = np.deg2rad(tilt)
        a, b = np.cos(angle), np.sin(angle)
        shape = np.asarray(outline, float)
        span = np.maximum(abs(shape).max(0), 1)
        inset = min(bevel, thickness * .45, span.min() * .45)
        rings = []
        for depth, shrink in ((z, 0), (z + thickness - inset, 0), (z + thickness, inset)):
            q = shape * (1 - shrink / span)
            u, v = (q @ np.array([[a, b], [-b, a]])).T
            rings.append(self.at + ((x + u[:, None]) * self.right + (y + v[:, None]) * self.up
                                     + depth * self.forward) * .001)
        n = len(shape)
        fan = np.array([[0, i, i+1] for i in range(1, n-1)])
        sides = strip(3, n)
        # Split the broad face from the chamfer for a flat reflection.
        t = np.vstack((sides, fan[:, ::-1] + 3*n, fan + 4*n))
        uv = gear_uv(.5 + shape / span * [.5, -.5], cell)
        self.gear.add(np.vstack([*rings, rings[0], rings[-1]]), t, np.tile(uv, (5, 1)), self.binding)

    def box(self, x, y, z, w, h, depth, cell, tilt=0, corner=5):
        w, h = w/2, h/2
        k = min(corner, w*.65, h*.65)
        self.piece([(-w+k,-h), (w-k,-h), (w,-h+k), (w,h-k), (w-k,h), (-w+k,h), (-w,h-k), (-w,-h+k)],
                   x, y, z, depth, cell, tilt=tilt)

    def disc(self, x, y, z, r, depth, cell):
        a = np.arange(16) * np.pi / 8
        self.piece(r * np.c_[np.cos(a), np.sin(a)], x, y, z, depth, cell)


def shoulder_strap(model, x, width, cell):
    """Webbing over the shoulder. Bind both edges independently where the clavicle turns."""
    center = model.joints["chest"] + [x * .001, .009, 0]
    cloth = model.mesh["cloth"]
    angles = np.linspace(-.54, np.pi + .51, 49)
    points, bindings, uv = [], [], []
    for i, a in enumerate(angles):
        d = np.array([0, np.sin(a), np.cos(a)])
        for k, (fraction, rise) in enumerate(((-.5, -.004), (-.5, .004), (-.4, .006),
                                              (.4, .006), (.5, .004), (.5, -.004))):
            flare = np.sign(x) * .015 * max(d[1], 0)**6
            origin = center + [fraction * width * .001 + flare, 0, 0]
            limit = (model.joints["neck"][1] - center[1] + .01) / max(d[1], .01)
            hit = surface(cloth, origin, d, limit)
            if hit is None:
                raise ValueError(f"Unfitted shoulder strap at {x} mm, row {i}, edge {k}")
            if i in (0, len(angles)-1):
                rise -= .008
            elif rise > 0:
                rise += .003 * max(d[1], 0)**6
            points.append(origin + (hit[0] + rise) * d)
            bindings.append(hit[1])
            uv.append([fraction + .5, i / (len(angles)-1)])
    # A section runs from the underside up the left edge and down the right edge.
    j, w = map(np.array, zip(*bindings))
    cap = np.array([[0, k, k+1] for k in range(1, 5)])
    triangles = np.vstack([strip(len(angles), 6), cap[:, ::-1], cap + 6*(len(angles)-1)])
    model.mesh["gear"].add(np.array(points), triangles, gear_uv(uv, cell), (j, w))


def slider(model, x, y, width, trim):
    fitting = Mount(model, x, y)
    fitting.box(0, 0, 3, width+10, 32, 10, trim, corner=6)
    fitting.box(0, 0, 13, width, 23, 3, WEB)
    fitting.box(0, 0, 16, width+3, 6, 3, RIM)


def equipment(model, name):
    # The ribcage joint sits low. Measure from there to the collar on this particular build.
    chest = (model.joints["neck"][1] - model.joints["chest"][1]) * 1000
    if name in ("breaker", "gunsmith", "smith", "cook"):
        for x in (-84, 84):
            shoulder_strap(model, x, 24, HIDE if name != "cook" else BONE)
            slider(model, x, chest * .56, 24, STEEL)
    if name in ("carrier", "boatman"):
        for x in (-93, 93):
            shoulder_strap(model, x, 42, GRAPHITE)
    if name in ("sweeper", "girl", "sitter", "lad"):
        x = 91 if name != "sitter" else -91
        shoulder_strap(model, x, 31, GREEN if name in ("girl", "lad") else HIDE)
        slider(model, x, chest * .62, 31, GRAPHITE if name == "lad" else STEEL)
    if name == "carrier":
        p = Mount(model, 0, chest*.31, back=True)
        p.box(0, 0, -9, 232, 255, 63, GRAPHITE, corner=28)
        p.box(0, 24, 53, 211, 172, 24, PANEL, corner=27)
        p.box(0, -78, 51, 196, 55, 22, GREEN)
        for x in (-74, 74):
            p.box(x, 0, 68, 24, 242, 13, WEB)
            p.box(x, -52, 81, 34, 29, 6, STEEL)
            p.box(x, -52, 87, 24, 14, 3, RUBBER)
    elif name == "boatman":
        for x in (-91, 91):
            p = Mount(model, x, chest*.31)
            p.box(0, 0, -12, 92, 203, 44, GREEN, corner=28)
            p.box(0, 16, 31, 80, 139, 10, CALM, corner=20)
            p.box(0, -31, 41, 83, 25, 6, WEB)
            p.box(0, -31, 47, 35, 19, 5, STEEL)
    elif name in ("winchman", "operator"):
        # Winch pendant and radio speaker share a sealed case.
        p = Mount(model, 85, chest*.44)
        p.box(0, 0, -8, 66, 109, 28, GRAPHITE, corner=10)
        p.box(0, 3, 20, 57, 88, 5, CALM)
        if name == "operator":
            for y in range(0, 33, 8):
                p.box(0, y, 25, 37, 4, 2, RUBBER)
            p.box(14, 71, 5, 8, 54, 9, RUBBER, -7)
            p.disc(-10, -23, 25, 11, 7, GRAPHITE)
        else:
            for y in (-19, 19):
                p.disc(0, y, 25, 16, 5, STEEL)
                p.disc(0, y, 30, 12, 6, GREEN if y > 0 else GRAPHITE)
    elif name in ("gunsmith", "smith", "breaker", "cook"):
        p = Mount(model, 0, -80 if name == "breaker" else chest*.23)
        p.box(0, -8, -10, 131, 96, 19, HIDE if name != "cook" else GREEN)
        if name == "gunsmith":
            for x in range(-44, 45, 22):
                p.box(x, 18, 9, 13, 58, 12, STEEL)
                p.box(x, 49, 10, 10, 12, 10, RIM)
                p.box(x, 0, 19, 21, 42, 6, WEB)
        elif name == "breaker":
            for x in (-30, 30):
                p.box(x, 22, 9, 17, 84, 12, STEEL)
                p.box(x, 61, 8, 39, 16, 14, STEEL)
                for sign in (-1, 1):
                    p.box(x + sign*14, 74, 8, 11, 19, 14, STEEL)
            p.box(0, -4, 20, 114, 34, 7, GRAPHITE)
        elif name == "smith":
            p.box(-21, 21, 8, 12, 124, 7, STEEL)
            for y in (48, 74):
                p.box(1, y, 15, 58, 9, 7, RIM)
                p.box(25, y+5, 15, 9, 18, 8, STEEL)
            p.box(0, -10, 20, 116, 44, 6, GRAPHITE)
        else:
            for x in (-22, 22):
                p.box(x, 18, 9, 8, 77, 7, STEEL)
                p.disc(x, 62, 9, 14, 7, BONE)
            p.box(0, -5, 16, 120, 62, 6, BONE)
            p.box(0, 18, 22, 118, 6, 2, GREEN)
        for x in (-54, 54):
            p.disc(x, -41, 9, 4, 3, STEEL)

    elif name == "netmaker":
        p = Mount(model, -78, chest*.31)
        # Wound netting shuttle with a forked end.
        p.box(0, 0, -7, 49, 143, 15, HIDE)
        p.box(0, 0, 8, 29, 128, 8, BONE)
        for x in (-12, 12):
            p.box(x, 74, 8, 6, 28, 8, BONE)
        for y in range(-30, 36, 7):
            p.box(0, y, 16, 36, 7, 5, GREEN, -9)
        p.box(0, -27, 21, 52, 21, 4, WEB)
    elif name in ("chandler", "oldman", "ames", "girl"):
        p = Mount(model, -76 if name in ("chandler", "oldman") else 75, chest*.32)
        # Tally book, chalk, duplicate inventory slips and the apprentice's punches.
        w = 73 if name == "oldman" else 91
        p.box(0, 0, -7, w, 94, 16, GRAPHITE)
        if name == "girl":
            for i in range(3):
                p.box(i*22-22, 20, 9, 12, 84-i*9, 10, STEEL)
                p.box(i*22-22, 61-i*4.5, 9, 16, 8, 12, RIM)
        elif name == "oldman":
            for x in (-15, 0, 15):
                p.box(x, 19, 9, 10, 63+x*.65, 8, BONE)
        else:
            for i in range(3):
                p.box(0, 22-i*7, 9+i*3, 72, 82, 3, BONE if i != 1 else RIM, 4-i*4)
            if name == "chandler":
                p.box(-32, 21, 15, 9, 98, 7, GREEN)
        p.box(0, -11, 18, w, 69, 6, HIDE if name != "ames" else GRAPHITE)
        p.box(0, 17, 24, w-6, 7, 3, WEB)
    elif name == "sweeper":
        p = Mount(model, 90, chest*.26)
        p.box(0, 0, -9, 80, 112, 23, GRAPHITE)
        for i in range(5):
            p.box(i*12-24, 28, 14, 11, 53, 11, BONE, 6-i*3)
        p.box(0, -10, 14, 70, 41, 18, GREEN)
        p.box(0, -34, 15, 28, 41, 13, HIDE)
        p.box(0, -20, 32, 72, 16, 4, STEEL)
    elif name in ("singer", "sitter2"):
        p = Mount(model, -70, chest*.33)
        if name == "singer":
            # Tuning fork, caught under two loops.
            p.box(0, 0, -6, 49, 111, 12, WEB)
            for x in (-12, 12):
                p.box(x, 27, 6, 6, 63, 7, STEEL)
            p.box(0, -4, 6, 30, 8, 7, STEEL)
            p.box(0, -26, 6, 7, 46, 7, STEEL)
        else:
            p.box(0, 0, -6, 49, 156, 12, WEB)
            for x in (-11, 11):
                p.box(x, 0, 6, 11, 155, 10, HIDE)
                p.disc(x, 80, 6, 7, 10, BONE)
        for y in (-29, 14):
            p.box(0, y, 12, 48, 11, 8, GREEN)
    elif name in ("cass", "mother", "lad", "sitter"):
        p = Mount(model, -65 if name == "lad" else 66, chest*.34)
        if name == "cass":
            # A folded boat to match PERHAPS.
            p.piece([(-28, 0), (28, 0), (16, 14), (-16, 14)], 0, 0, -6, 13, GREEN, tilt=180)
            p.piece([(-17, 0), (2, 0), (2, 25)], 0, 0, -5, 12, BONE)
            p.piece([(5, 0), (20, 0), (5, 18)], 0, 0, -5, 12, HIDE)
        elif name == "sitter":
            p.disc(0, 0, -7, 34, 19, GRAPHITE)
            p.disc(0, 0, 12, 29, 4, STEEL)
            p.disc(0, 0, 16, 25, 3, BONE)
            p.box(5, 6, 19, 4, 23, 2, GRAPHITE, -39)
            p.disc(0, 0, 21, 5, 2, GRAPHITE)
        else:
            # The Reeves have salvaged two halves of the same clasp.
            p.box(0, 0, -7, 59, 32, 15, GREEN)
            for x in (-17, 17):
                p.box(x, 0, 8, 13, 25, 5, STEEL)
            p.box(0, 0, 13, 37, 8, 3, BONE, 15 if name == "lad" else -15)


def fabric(model, rng):
    # Bake contact into the cloth chart in bind pose. Sample the hardware surfaces,
    # including the backs of the plates, so a broad pocket casts one continuous shadow.
    gear = model.mesh["gear"]
    samples = []
    for v, t in [(gear.v, gear.t)] + [(p[0], p[-1]) for p in gear.parts]:
        a, b, c = v[t].transpose(1, 0, 2)
        count = np.ceil(np.linalg.norm(np.cross(b-a, c-a), axis=1) / .000048).astype(int)
        s, u = rng.random((2, count.sum(), 1))
        k = np.sqrt(s)
        samples.extend([v, (1-k)*a.repeat(count, 0) + k*((1-u)*b.repeat(count, 0) + u*c.repeat(count, 0))])
    tree = cKDTree(np.vstack(samples))
    mat = model.material["cloth"]
    slot = mat["pbrMetallicRoughness"]["baseColorTexture"]
    cloth = model.mesh["cloth"]
    base = model.image(slot)
    h, w = base.shape[:2]
    shade = np.zeros((h, w))
    a, b, c = cloth.v[cloth.t].transpose(1, 0, 2)
    count = np.ceil(np.linalg.norm(np.cross(b-a, c-a), axis=1) / .000035).astype(int)
    u, v = rng.random((2, count.sum()))
    k = np.sqrt(u)
    bary = np.c_[1-k, k*(1-v), k*v]
    def sample(field):
        return np.einsum("ij,ijk->ik", bary, field[cloth.t].repeat(count, axis=0))
    d = tree.query(sample(cloth.v), distance_upper_bound=.043)[0]
    x, y = (sample(cloth.uv) * [w, h]).astype(int).T
    keep = (x >= 0) & (x < w) & (y >= 0) & (y < h-40)
    np.maximum.at(shade, (y[keep], x[keep]), np.exp(-(d[keep] / .019)**2))
    contact = gaussian_filter(shade, (2, 5))
    y, x = np.ogrid[:h, :w]
    twill = .017 * np.sin((x + y*2)*1.56)
    weave = .034 * ((x % 13 == 0) | (y % 8 == 0))
    base *= (1 + twill + weave - .48 * np.minimum(1, contact * 2.4))[..., None]
    model.image(slot, base, 94)
    mat["pbrMetallicRoughness"]["roughnessFactor"] = .78


def finish(source, dest, name):
    model = Model(source)
    eye = model.mesh["eye"].v.mean(0)
    rng = np.random.default_rng(1 + list(FOLK).index(name))
    tailor(model, name, eye)
    complexion(model, name, rng)
    strands(model, name, eye, rng)
    finish_materials(model, rng)
    equipment(model, name)
    fabric(model, rng)
    model.save(dest)
    return sum(model.doc["accessors"][mesh.indices[-1]]["count"] // 3 for mesh in model.mesh.values())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("dest", type=Path)
    parser.add_argument("names", nargs="*")
    args = parser.parse_args()
    args.dest.mkdir(parents=True, exist_ok=True)
    for name in args.names or FOLK:
        filename = f"folk_{name}.glb"
        finish(args.source / filename, args.dest / filename, name)
        print(filename, flush=True)
