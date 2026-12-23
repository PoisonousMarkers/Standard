#!/usr/bin/env python3
"""Makes the stand-in models of the gun parts, every tier of them, and pictures of them on the guns.

    pip install bpy pillow
    python3 tools/gun_parts.py                 # assets/models/gun-parts/<id>.glb
    python3 tools/gun_parts.py --pictures DIR  # also a picture of every part on its gun, and one sheet

A finished model with the same file name simply takes the place of a stand-in. Lengths are metres in the
game's axes (x right, y up, the barrel along -z), measured from the slot in assets/data/gun_pieces.json.

The tier shows without a word: tier 1 is smaller and bare metal, tier 2 has the guns' white shell, tier 3 has white
trim on top, and each has as many blue marks as its number. Tier 4 parts are one of a kind.
"""
import argparse, functools, json, math, os, sys
import bpy, bmesh
from mathutils import Matrix, Vector

GAME = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GUNS = ("Halyard", "Scupper", "Bodkin")

# The guns' own paint is darker on the sides and underneath. Each colour here is what it is facing
# down, sideways and up (sRGB), measured on the three models.
PAINT = {
    "shell": ((98, 97, 92), (152, 150, 142), (215, 212, 201)),   # off-white ceramic
    "frame": ((15, 17, 19), (35, 36, 38), (53, 54, 57)),         # graphite
    "dark": ((8, 9, 10), (12, 14, 15), (16, 18, 19)),            # bores and gaps
    "glass": ((9, 22, 23), (15, 38, 39), (24, 58, 59)),
    "blue": ((30, 52, 78), (46, 78, 111), (62, 112, 156)),       # the strap's
    "light": ((60, 128, 148), (78, 167, 192), (102, 217, 249)),  # the charge lamps'
    "plain": ((46, 48, 50), (88, 91, 93), (128, 132, 134)),      # bare metal: tier 1
}
NAMES = list(PAINT)


def paint_picture():
    cell, height = 16, 64
    image = bpy.data.images.new("Gun part paint", cell * 8, height)
    pixels = []
    for y in range(height):
        up = min(max((y / (height - 1) - 0.06) / 0.88, 0.0), 1.0) * 2.0 - 1.0  # the ends stay clear of the next mip
        for x in range(cell * 8):
            low, side, high = PAINT[NAMES[min(x // cell, len(NAMES) - 1)]]
            a, b, t = (low, side, up + 1.0) if up < 0.0 else (side, high, up ** 1.5)
            pixels += [(p + (q - p) * t) / 255.0 for p, q in zip(a, b)] + [1.0]
    image.pixels = pixels
    image.pack()
    return image


class Part:
    """Closed pieces put together into one mesh."""

    def __init__(self, tier=4):
        self.bm = bmesh.new()
        self.shell = "plain" if tier == 1 else "shell"

    def _add(self, points, faces, mats, bevel=0.0, turn=None, about=(0, 0, 0)):
        piece = bmesh.new()
        verts = [piece.verts.new(p) for p in points]
        for f, m in zip(faces, mats):
            piece.faces.new([verts[i] for i in f]).material_index = NAMES.index(self.shell if m == "shell" else m)
        bmesh.ops.recalc_face_normals(piece, faces=piece.faces)
        if bevel > 0.0:
            edges = [e for e in piece.edges if e.calc_face_angle(0.0) > 0.5]
            bmesh.ops.bevel(piece, geom=edges, offset=bevel, segments=1, affect="EDGES", profile=0.5, clamp_overlap=True, material=-1)
        if turn:
            axis, degrees = turn
            bmesh.ops.rotate(piece, verts=piece.verts, cent=about, matrix=Matrix.Rotation(math.radians(degrees), 3, axis))
        mesh = bpy.data.meshes.new("piece")
        piece.to_mesh(mesh)
        piece.free()
        self.bm.from_mesh(mesh)
        bpy.data.meshes.remove(mesh)

    def box(self, lo, hi, mat, bevel=0.0015, turn=None):
        (a, b, c), (d, e, f) = lo, hi
        points = [(x, y, z) for x in (a, d) for y in (b, e) for z in (c, f)]
        faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
        self._add(points, faces, [mat] * 6, bevel, turn, tuple((p + q) / 2 for p, q in zip(lo, hi)))

    def both(self, lo, hi, mat, bevel=0.0015, turn=None):  # and the same on the left
        self.box(lo, hi, mat, bevel, turn)
        self.box((-hi[0], lo[1], lo[2]), (-lo[0], hi[1], hi[2]), mat, bevel, turn)

    def plate(self, outline, x0, x1, mat, bevel=0.002):  # an outline of (y, z), x0 to x1 thick
        n = len(outline)
        points = [(x0, y, z) for y, z in outline] + [(x1, y, z) for y, z in outline]
        faces = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)]
        self._add(points, faces, [mat] * len(faces), bevel)

    def turned(self, profile, at=(0.0, 0.0), sides=28, axis="z", start=0.0):
        """Turned round an axis: (place on it, radius, colour of the stretch that ends here). `at`: the other two."""
        points, faces, mats, rings = [], [], [], []
        for place, r, _ in profile:
            if r <= 0.0:
                rings.append([len(points)])
                points.append(self._on(axis, place, 0.0, 0.0, at))
                continue
            rings.append(list(range(len(points), len(points) + sides)))
            for k in range(sides):
                t = math.tau * k / sides + start
                points.append(self._on(axis, place, r * math.cos(t), r * math.sin(t), at))
        for i in range(1, len(profile)):
            a, b, mat = rings[i - 1], rings[i], profile[i][2]
            for k in range(sides):
                m = (k + 1) % sides
                f = (a[0], b[k], b[m]) if len(a) == 1 else (a[k], b[0], a[m]) if len(b) == 1 else (a[k], b[k], b[m], a[m])
                faces.append(f)
                mats.append(mat)
        self._add(points, faces, mats)

    @staticmethod
    def _on(axis, place, u, v, at):
        if axis == "z":
            return (at[0] + u, at[1] + v, place)
        if axis == "x":
            return (place, at[0] + u, at[1] + v)
        return (at[0] + u, place, at[1] + v)

    def disc(self, x, y, z, r, thick, mat, sides=14, both=True):  # a round plate on the side
        for s in (1, -1) if both else (1,):
            self.turned([(s * (x - 0.004), 0, mat), (s * (x - 0.004), r, mat), (s * (x + thick - 0.0008), r, mat), (s * (x + thick), r - 0.0008, mat), (s * (x + thick), 0, mat)], (y, z), sides, "x")

    def loft(self, stations, mats, cut=0.006):
        """Boxes with cut corners through (y, middle z, half width, half depth); a colour for each stretch, and both ends."""
        points, faces, colours = [], [], []
        for y, z, w, d in stations:
            points += [(p, y, z + q) for p, q in ((-w + cut, -d), (w - cut, -d), (w, -d + cut), (w, d - cut), (w - cut, d), (-w + cut, d), (-w, d - cut), (-w, -d + cut))]
        for i in range(len(stations) - 1):
            for k in range(8):
                faces.append((8 * i + k, 8 * i + (k + 1) % 8, 8 * i + 8 + (k + 1) % 8, 8 * i + 8 + k))
                colours.append(mats[i])
        faces += [tuple(range(8)), tuple(range(8 * len(stations) - 8, 8 * len(stations)))]
        self._add(points, faces, colours + [mats[0], mats[-1]])

    def shorten(self, axis, a, b, by):
        """What lies between a and b gets shorter by `by` metres, and all past b moves up with it. Below zero: longer."""
        for v in self.bm.verts:
            t = min(max((v.co[axis] - a) / (b - a), 0.0), 1.0)
            v.co[axis] += t * by * (1 if a > b else -1)

    def rings(self, tier, z, r, step=0.012, sides=28):
        """The tier in blue: that many rings round a barrel, from z ahead."""
        for k in range(tier):
            a, b = z - step * k, z - step * k - 0.0045
            self.turned([(a, r - 0.003, "blue"), (a, r, "blue"), (b, r, "blue"), (b, r - 0.003, "blue"), (a, r - 0.003, "blue")], sides=sides)

    def bars(self, tier, x, y, z, step, size=(0.004, 0.014)):
        """The tier in blue: that many bars on both sides. step: (y, z) from one to the next, size: half of (y, z)."""
        for k in range(tier):
            v, w = y + step[0] * k, z + step[1] * k
            self.both((x - 0.002, v - size[0], w - size[1]), (x + 0.0014, v + size[0], w + size[1]), "blue", 0.0004)

    def object(self, name, material):
        mesh = bpy.data.meshes.new(name)
        self.bm.transform(Matrix(((1, 0, 0, 0), (0, 0, -1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))  # Blender's axes
        self.bm.to_mesh(mesh)
        self.bm.free()
        colours = [p.material_index for p in mesh.polygons]
        mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
        mesh.set_sharp_from_angle(angle=math.radians(32))
        uv = mesh.uv_layers.new(name="UVMap")
        normals = [Vector(n.vector) for n in mesh.corner_normals]
        for p in mesh.polygons:
            for i in p.loop_indices:
                uv.data[i].uv = ((colours[p.index] + 0.5) / 8.0, 0.06 + 0.88 * (normals[i].z * 0.5 + 0.5))
            p.material_index = 0
        mesh.materials.append(material)
        thing = bpy.data.objects.new(name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        return thing


def bore(z, outer, inner, mat="frame", deep=0.045):  # the front end of a barrel, with a real hole
    return [(z + 0.002, outer, mat), (z, outer - 0.002, mat), (z, inner, mat), (z + deep, inner, "dark"), (z + deep, 0, "dark")]


# --- Halyard ----------------------------------------------------------------------------------

def halyard_barrel_long(tier):  # half as thin again as the standard one, and much longer
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.turned([(0.05, 0, "dark"), (0.05, 0.021, "frame"), (-0.004, 0.021, "frame"), (-0.004, 0.028, "shell"), (-0.006, 0.030, "shell"), (-0.040, 0.030, "shell"),
              (-0.043, 0.027, "shell"), (-0.043, 0.0225, "dark"), (-0.047, 0.0225, "dark"), (-0.047, 0.0245, "frame"), (-0.072, 0.0165, "frame"), (-0.236, 0.0165, "frame"),
              (-0.240, 0.0235, trim)] + bore(-0.318, 0.0235, 0.011, trim))
    for z in (-0.105, -0.142, -0.179, -0.216)[:2 if tier == 1 else 4]:
        p.turned([(z + 0.004, 0.015, "frame"), (z + 0.004, 0.0198, "frame"), (z - 0.004, 0.0198, "frame"), (z - 0.004, 0.015, "frame"), (z + 0.004, 0.015, "frame")])
    for z in (-0.258, -0.276, -0.294):  # the brake's slots
        p.box((-0.0245, -0.007, z - 0.0045), (0.0245, 0.007, z + 0.0045), "dark", 0)
    p.rings(tier, -0.0095, 0.0308, 0.0095)
    if tier == 1:
        p.shorten(2, -0.080, -0.236, 0.09)
    return p


def halyard_barrel_muffled(tier):  # one fat white tube
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.turned([(0.05, 0, "dark"), (0.05, 0.021, "frame"), (-0.004, 0.021, "frame"), (-0.004, 0.027, "frame"), (-0.020, 0.027, "frame"), (-0.032, 0.038, "frame"), (-0.044, 0.038, "frame"),
              (-0.044, 0.036, "dark"), (-0.048, 0.036, "dark"), (-0.048, 0.0405, "shell"), (-0.050, 0.0425, "shell"), (-0.128, 0.0425, "shell"), (-0.128, 0.039, "dark"), (-0.132, 0.039, "dark"),
              (-0.132, 0.0425, "shell"), (-0.300, 0.0425, "shell"), (-0.302, 0.0405, "shell"), (-0.302, 0.036, "dark"), (-0.306, 0.036, "dark"), (-0.306, 0.039, trim), (-0.326, 0.037, trim),
              (-0.338, 0.028, trim), (-0.338, 0.010, trim), (-0.290, 0.010, "dark"), (-0.290, 0, "dark")], sides=32)
    for k in range(6):  # long dark grooves round the front half
        a = math.radians(30 + 60 * k)
        x, y = 0.0405 * math.cos(a), 0.0405 * math.sin(a)
        p.box((x - 0.0027, y - 0.0035, -0.285), (x + 0.0027, y + 0.0035, -0.150), "dark", 0, ("Z", math.degrees(a)))
    p.rings(tier, -0.062, 0.0433, sides=32)
    if tier == 1:
        p.shorten(2, -0.135, -0.290, 0.10)
    return p


def halyard_barrel_brake(tier):  # a square block with ports that blow up and sideways
    p = Part(tier)
    p.turned([(0.05, 0, "dark"), (0.05, 0.021, "frame"), (-0.070, 0.021, "frame")] + bore(-0.198, 0.017, 0.011))
    p.turned([(-0.002, 0.020, "shell"), (-0.002, 0.0285, "shell"), (-0.004, 0.0300, "shell"), (-0.052, 0.0300, "shell"), (-0.054, 0.0285, "shell"), (-0.054, 0.020, "shell"), (-0.002, 0.020, "shell")])
    p.box((-0.031, -0.026, -0.190), (0.031, 0.030, -0.064), "frame", 0.006)
    if tier > 1:
        p.both((0.029, -0.022, -0.184), (0.0345, 0.024, -0.070), "shell", 0.003)
    if tier == 3:
        p.box((-0.024, 0.027, -0.184), (0.024, 0.0345, -0.070), "shell", 0.003)
    out, up = (0.0352, 0.0352) if tier == 3 else (0.0352, 0.0307) if tier == 2 else (0.0317, 0.0307)
    for z in (-0.092, -0.127, -0.162):
        p.both((out - 0.006, -0.013, z - 0.008), (out, 0.015, z + 0.008), "dark", 0)
        p.box((-0.017, up - 0.006, z - 0.008), (0.017, up, z + 0.008), "dark", 0)
    p.rings(tier, -0.012, 0.0308)
    if tier == 1:
        p.shorten(2, -0.060, -0.190, 0.03)
    return p


def halyard_magazine_long(tier):  # slim, nearly twice as deep, swept back
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    way = [(0.030, 0.000), (-0.060, 0.000), (-0.120, 0.004), (-0.170, 0.012), (-0.215, 0.023)]
    p.loft([(y, z, 0.026, 0.0425) for y, z in way], ["shell"] * 4)
    p.loft([(-0.211, 0.022, 0.030, 0.048), (-0.215, 0.023, 0.031, 0.049), (-0.231, 0.028, 0.031, 0.049), (-0.236, 0.029, 0.027, 0.045)], [trim] * 3)
    for y, z in ((-0.030, 0.0), (-0.055, 0.0), (-0.080, 0.001), (-0.105, 0.003), (-0.130, 0.0055), (-0.155, 0.009))[:4 if tier == 1 else 6]:  # a lamp for every few rounds
        p.disc(0.026, y, z + 0.016, 0.0068, 0.0009, "dark")
        p.disc(0.026, y, z + 0.016, 0.0048, 0.0016, "light", 10)
    for y, z in ((-0.172, 0.0125), (-0.183, 0.015), (-0.194, 0.0178)):
        p.both((0.024, y - 0.002, z - 0.030), (0.0272, y + 0.002, z + 0.026), "frame", 0)
    p.both((0.024, -0.150, -0.034), (0.0268, -0.020, -0.028), "frame", 0)
    p.bars(tier, 0.0262, -0.030, -0.014, (-0.014, 0.0), (0.004, 0.009))
    if tier == 1:
        p.shorten(1, -0.112, -0.205, 0.055)
    return p


def halyard_magazine_heavy():  # short and wide, with three big rounds showing
    p = Part()
    p.loft([(0.030, 0.004, 0.034, 0.046), (-0.012, 0.004, 0.034, 0.046)], ["frame"])
    p.loft([(-0.008, 0.006, 0.040, 0.050), (-0.014, 0.006, 0.046, 0.056), (-0.092, 0.006, 0.046, 0.056), (-0.098, 0.006, 0.041, 0.051)], ["shell"] * 3, 0.010)
    p.loft([(-0.096, 0.006, 0.043, 0.053), (-0.100, 0.006, 0.047, 0.057), (-0.118, 0.006, 0.047, 0.057), (-0.122, 0.006, 0.043, 0.053)], ["frame"] * 3, 0.010)
    for z in (-0.027, 0.006, 0.039):
        p.disc(0.046, -0.053, z, 0.0145, 0.0012, "dark", 18)
        p.disc(0.046, -0.053, z, 0.0105, 0.0026, "frame", 18)
        p.disc(0.046, -0.053, z, 0.0045, 0.0034, "light", 10)
    p.both((0.044, -0.084, -0.036), (0.0472, -0.078, 0.048), "blue", 0.0005)
    return p


def halyard_sight_magnified(tier):  # a long scope with a big front glass
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    y = 0.043
    p.turned([(0.132, 0, "glass"), (0.132, 0.022, "glass"), (0.138, 0.024, "frame"), (0.138, 0.029, "frame"), (0.134, 0.031, "frame"), (0.092, 0.031, "frame"), (0.084, 0.023, "frame"),
              (-0.060, 0.023, "frame"), (-0.092, 0.035, trim), (-0.146, 0.035, trim), (-0.149, 0.033, trim), (-0.149, 0.030, trim), (-0.139, 0.029, "dark"), (-0.136, 0.018, "glass"), (-0.135, 0, "glass")], (0, y))
    p.box((-0.016, -0.004, -0.060), (0.016, 0.010, 0.080), "frame", 0.002)
    for z in (-0.040, 0.060):  # rings that hold it
        p.turned([(z - 0.010, 0.021, "frame"), (z - 0.010, 0.0265, "frame"), (z + 0.010, 0.0265, "frame"), (z + 0.010, 0.021, "frame"), (z - 0.010, 0.021, "frame")], (0, y), 20)
        p.box((-0.012, 0.004, z - 0.010), (0.012, 0.026, z + 0.010), "frame", 0.001)
    p.box((-0.0285, y - 0.017, -0.022), (0.0285, y + 0.0265, 0.042), "shell", 0.006)
    p.turned([(y + 0.022, 0, "frame"), (y + 0.022, 0.012, "frame"), (y + 0.037, 0.012, "frame"), (y + 0.039, 0.010, "frame"), (y + 0.039, 0, "frame")], (0, 0.010), 18, "y")
    p.disc(0.028, y + 0.002, 0.010, 0.011, 0.009, "frame", 18)
    p.bars(tier, 0.0285, y - 0.008, 0.032, (0.0, -0.013), (0.0085, 0.0028))
    if tier == 1:
        p.shorten(2, -0.055, -0.098, 0.030)
        p.shorten(2, 0.086, 0.130, 0.025)
    return p


def halyard_sight_open(tier):  # a low rail with two posts: nothing to look through but air
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.box((-0.013, -0.004, -0.092), (0.013, 0.007, 0.096), "frame", 0.002)
    for z in (-0.050, 0.030) if tier == 1 else (-0.050, -0.030, -0.010, 0.010, 0.030):
        p.box((-0.015, 0.004, z - 0.004), (0.015, 0.010, z + 0.004), "frame", 0.001)
    p.box((-0.0165, 0.004, -0.088), (0.0165, 0.012, -0.066), "shell", 0.002)       # front: two ears and a thin post
    for s in (1, -1):
        p.box((s * 0.0145 - 0.0022, 0.008, -0.087), (s * 0.0145 + 0.0022, 0.046, -0.067), trim, 0.001, ("Z", -8 * s))
    p.box((-0.0014, 0.008, -0.079), (0.0014, 0.0340, -0.075), "light", 0)
    p.box((-0.0165, 0.004, 0.062), (0.0165, 0.012, 0.092), "shell", 0.002)         # rear: a ring
    p.box((-0.004, 0.008, 0.074), (0.004, 0.021, 0.081), "frame", 0.001)
    ring = [(0.0725, 0.0105, trim), (0.0725, 0.0155, trim), (0.0825, 0.0155, trim), (0.0825, 0.0105, trim), (0.0725, 0.0105, trim)]
    p.bars(tier, 0.0130, 0.0018, 0.050, (0.0, -0.016), (0.0035, 0.0045))
    p.turned(ring, (0, 0.034), 22)
    return p


# --- Scupper ----------------------------------------------------------------------------------

def scupper_front(p, front):  # what the standard barrel has too: tube, vented side shells, a block below
    p.turned([(0.030, 0, "dark"), (0.030, 0.0405, "frame"), (-0.236, 0.0405, "frame")] + front)
    p.both((0.030, -0.040, -0.219), (0.054, 0.050, -0.029), "shell", 0.005)
    for k in range(6):
        z = -0.192 + 0.027 * k
        p.both((0.052, -0.021, z - 0.0045), (0.0560, 0.021, z + 0.0045), "dark", 0, ("X", 12))
    p.box((-0.034, -0.079, -0.183), (0.034, -0.036, -0.064), "frame", 0.006)


def scupper_barrel_choke(tier):  # the front narrows like a bottle
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    scupper_front(p, [(-0.240, 0.0365, "dark"), (-0.246, 0.0365, "dark"), (-0.246, 0.0485, "shell"), (-0.249, 0.0515, "shell"), (-0.292, 0.0515, "shell"), (-0.295, 0.0485, "shell"), (-0.295, 0.044, "dark"),
                      (-0.299, 0.044, "dark"), (-0.299, 0.049, trim), (-0.314, 0.049, trim), (-0.366, 0.031, trim), (-0.370, 0.034, "frame")] + bore(-0.394, 0.034, 0.021))
    for k in range(10):  # ribs to turn it by
        a = math.tau * (k + 0.5) / 10
        x, y = 0.0508 * math.cos(a), 0.0508 * math.sin(a)
        p.box((x - 0.0016, y - 0.005, -0.287), (x + 0.0016, y + 0.005, -0.255), "frame", 0, ("Z", math.degrees(a)))
    p.bars(tier, 0.0545, 0.031, -0.050, (0.0, -0.030), (0.004, 0.010))
    if tier == 1:
        p.shorten(2, -0.314, -0.366, 0.030)
    return p


def scupper_barrel_short(tier):  # a stub, open wide
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.turned([(0.030, 0, "dark"), (0.030, 0.0405, "frame"), (-0.012, 0.0405, "frame"), (-0.012, 0.050, "shell"), (-0.016, 0.054, "shell"), (-0.074, 0.054, "shell"), (-0.078, 0.050, "shell"), (-0.078, 0.042, "dark"),
              (-0.084, 0.042, "dark"), (-0.084, 0.0455, "frame"), (-0.120, 0.0455, "frame"), (-0.124, 0.050, trim)] + bore(-0.134, 0.050, 0.034, trim, 0.040))
    for k in range(8):
        a = math.tau * k / 8
        x, y = 0.0525 * math.cos(a), 0.0525 * math.sin(a)
        p.box((x - 0.0024, y - 0.0065, -0.064), (x + 0.0024, y + 0.0065, -0.028), "dark", 0, ("Z", math.degrees(a)))
    p.rings(tier, -0.088, 0.0465, 0.0105)
    if tier == 1:
        p.shorten(2, -0.026, -0.070, -0.10)
    return p


def scupper_magazine_slug():  # a flat box, not a drum: four long slugs side by side
    p = Part()
    p.box((-0.030, -0.030, -0.070), (0.030, 0.012, 0.052), "frame", 0.004)
    p.box((-0.043, -0.084, -0.098), (0.043, -0.014, 0.064), "shell", 0.008)
    p.box((-0.0455, -0.090, -0.102), (0.0455, -0.079, 0.068), "frame", 0.003)
    p.box((-0.036, -0.068, -0.103), (0.036, -0.026, -0.092), "frame", 0.003)
    for k in range(4):
        z = -0.074 + 0.038 * k
        p.disc(0.043, -0.047, z, 0.0158, 0.0010, "dark", 18)
        p.disc(0.043, -0.047, z, 0.0120, 0.0024, "frame", 18)
        p.disc(0.043, -0.047, z, 0.0050, 0.0034, "light", 10)
    p.both((0.041, -0.024, -0.088), (0.0440, -0.019, 0.054), "blue", 0.0005)
    return p


def scupper_magazine_large(tier):  # two drums in one case
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    back, ahead = (-0.068, 0.000, 0.077), (-0.103, -0.128, 0.066) if tier > 1 else (-0.092, -0.098, 0.050)  # y, z, radius
    away = math.atan2(ahead[0] - back[0], ahead[1] - back[1])
    lean = math.acos((back[2] - ahead[2]) / math.hypot(ahead[0] - back[0], ahead[1] - back[1]))
    outline = []
    for (y, z, r), a, b in ((ahead, away - lean, away + lean), (back, away + lean, away - lean + math.tau)):
        outline += [(y + r * math.sin(a + (b - a) * k / 9), z + r * math.cos(a + (b - a) * k / 9)) for k in range(10)]
    p.plate(outline, -0.064, 0.064, "shell", 0.004)
    p.box((-0.032, -0.030, -0.052), (0.032, 0.012, 0.050), "frame", 0.004)
    for (y, z, r), shots in ((back, 5), (ahead, 4 if tier > 1 else 3)):
        p.disc(0.064, y, z, r - 0.012, 0.004, trim, 24)
        p.disc(0.064, y, z, r - 0.022, 0.0055, "frame" if tier == 3 else "shell", 20)
        p.disc(0.064, y, z, 0.011, 0.010, "frame", 6)
        for k in range(shots):
            a = math.tau * k / shots + 0.4
            q = r - 0.036
            p.disc(0.0675, y + q * math.sin(a), z + q * math.cos(a), 0.0078, 0.0032, "dark", 8)
            p.disc(0.0675, y + q * math.sin(a), z + q * math.cos(a), 0.0045, 0.0042, "light", 6)
    p.bars(tier, 0.0640, -0.052, -0.070, (0.012, 0.0), (0.0038, 0.0065))
    return p


def scupper_stock_heavy(tier):  # a solid block down to a thick pad
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.plate([(-0.040, -0.150), (-0.040, -0.002), (-0.122, -0.002), (-0.122, -0.040), (-0.074, -0.150)], -0.027, 0.027, "shell", 0.005)
    p.both((0.025, -0.092, -0.088), (0.0285, -0.058, -0.016), "frame", 0.001)
    p.bars(tier, 0.0270, -0.051, -0.028, (0.0, -0.032), (0.0035, 0.011))
    p.box((-0.056, -0.128, -0.009), (0.056, 0.106, 0.008), trim, 0.004)
    p.box((-0.050, -0.122, 0.006), (0.050, 0.100, 0.030), "frame", 0.007)
    for k in range(7):
        y = -0.098 + 0.029 * k
        p.box((-0.0505, y - 0.003, 0.012), (0.0505, y + 0.003, 0.0312), "dark", 0)
    if tier > 1:  # plates beside the gun
        p.both((0.044, -0.012, -0.075), (0.056, 0.092, -0.004), "shell", 0.004)
        p.both((0.054, 0.016, -0.052), (0.0572, 0.064, -0.028), "frame", 0.001)
    else:
        p.shorten(2, 0.008, 0.0305, 0.012)
    return p


def scupper_stock_folding(tier):  # only thin bars
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.box((-0.022, -0.056, -0.176), (0.022, -0.042, -0.120), "shell", 0.003)
    p.turned([(-0.026, 0, "frame"), (-0.026, 0.009, "frame"), (0.026, 0.009, "frame"), (0.026, 0, "frame")], (-0.052, -0.128), 14, "x")
    slope = math.degrees(math.atan2(0.034, 0.140))
    for s in (1, -1):
        p.box((s * 0.015 - 0.0045, -0.071, -0.136), (s * 0.015 + 0.0045, -0.062, 0.012), trim, 0.002, ("X", slope))
    p.box((-0.0185, -0.076, -0.060), (0.0185, -0.066, -0.050), "frame", 0.001)
    for s in (1, -1):  # an open frame against the shoulder
        p.box((s * 0.020 - 0.0045, -0.094, 0.002), (s * 0.020 + 0.0045, 0.078, 0.014), trim, 0.002)
    for y, colour in ((-0.092, "frame"), (-0.040, "frame"), (0.074, "frame")):
        p.box((-0.0245, y - 0.005, 0.0015), (0.0245, y + 0.005, 0.0145), colour, 0.002)
    p.box((-0.014, 0.020, -0.006), (0.014, 0.044, 0.008), "shell", 0.003)
    p.box((-0.0245, 0.028, 0.002), (0.0245, 0.036, 0.013), "frame", 0.002)
    p.bars(tier, 0.0220, -0.049, -0.164, (0.0, 0.014), (0.0045, 0.0035))
    return p


# --- Bodkin -----------------------------------------------------------------------------------

def bodkin_barrel_long(tier):
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.turned([(0.026, 0, "dark"), (0.026, 0.0125, "frame"), (-0.098, 0.0125, "frame"), (-0.098, 0.0105, "dark"), (-0.101, 0.0105, "dark"), (-0.101, 0.0165, "shell"), (-0.103, 0.0180, "shell"),
              (-0.136, 0.0180, "shell"), (-0.138, 0.0165, "shell")] + bore(-0.146, 0.0145, 0.0075, trim, 0.03), sides=24)
    p.box((-0.0055, -0.0225, -0.096), (0.0055, -0.009, 0.001), trim, 0.002)
    for z in (-0.111, -0.121, -0.131):
        p.box((-0.0186, -0.005, z - 0.0026), (0.0186, 0.005, z + 0.0026), "dark", 0)
    p.rings(tier, -0.068, 0.0134, 0.0095, 24)
    if tier == 1:
        p.shorten(2, -0.004, -0.066, 0.045)
    return p


def bodkin_barrel_muffled(tier):
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    p.turned([(0.026, 0, "dark"), (0.026, 0.0125, "frame"), (-0.010, 0.0125, "frame"), (-0.018, 0.023, "frame"), (-0.028, 0.023, "frame"), (-0.028, 0.0215, "dark"), (-0.031, 0.0215, "dark"), (-0.031, 0.0245, "shell"),
              (-0.0325, 0.026, "shell"), (-0.080, 0.026, "shell"), (-0.080, 0.0235, "dark"), (-0.083, 0.0235, "dark"), (-0.083, 0.026, "shell"), (-0.170, 0.026, "shell"), (-0.172, 0.0245, "shell"), (-0.172, 0.0215, "dark"),
              (-0.175, 0.0215, "dark"), (-0.175, 0.0235, trim), (-0.188, 0.0225, trim), (-0.196, 0.016, trim), (-0.196, 0.007, trim), (-0.166, 0.007, "dark"), (-0.166, 0, "dark")], sides=28)
    for k in range(6):
        a = math.radians(30 + 60 * k)
        x, y = 0.0247 * math.cos(a), 0.0247 * math.sin(a)
        p.box((x - 0.0018, y - 0.0022, -0.160), (x + 0.0018, y + 0.0022, -0.094), "dark", 0, ("Z", math.degrees(a)))
    p.rings(tier, -0.038, 0.0266, 0.0105)
    if tier == 1:
        p.shorten(2, -0.084, -0.168, 0.070)
    return p


LEAN = -0.26  # the grip leans: metres back for each metre up


def bodkin_magazine_long(tier):
    p = Part(tier)
    trim = "shell" if tier == 3 else "frame"
    at = lambda y: LEAN * y
    p.loft([(0.080, at(0.080) - 0.002, 0.013, 0.021), (0.002, at(0.002), 0.013, 0.021)], ["frame"], 0.004)
    p.loft([(y, at(y), w, d) for y, w, d in ((0.004, 0.017, 0.026), (0.000, 0.020, 0.029), (-0.008, 0.020, 0.029), (-0.012, 0.0175, 0.0265))], ["frame"] * 3, 0.004)
    p.loft([(y, at(y), 0.0175, 0.0255) for y in (-0.010, -0.070)], ["shell"], 0.005)
    p.loft([(y, at(y), w, d) for y, w, d in ((-0.067, 0.019, 0.028), (-0.070, 0.022, 0.031), (-0.082, 0.022, 0.031), (-0.086, 0.019, 0.028))], [trim] * 3, 0.005)
    for y in (-0.022, -0.034, -0.046, -0.058)[:2 if tier == 1 else 4]:
        p.disc(0.0175, y, at(y) + 0.008, 0.0042, 0.0008, "dark", 12)
        p.disc(0.0175, y, at(y) + 0.008, 0.0028, 0.0014, "light", 8)
    p.bars(tier, 0.0176, -0.022, -0.006, (-0.012, 0.003), (0.003, 0.005))
    if tier == 1:
        p.shorten(1, -0.038, -0.066, 0.022)
    return p


def bodkin_magazine_breaker():  # a fat block under the grip
    p = Part()
    at = lambda y: LEAN * y
    p.loft([(0.080, at(0.080) - 0.002, 0.013, 0.021), (0.002, at(0.002), 0.013, 0.021)], ["frame"], 0.004)
    p.loft([(y, at(y), w, d) for y, w, d in ((0.005, 0.021, 0.032), (0.000, 0.025, 0.037), (-0.006, 0.027, 0.040), (-0.034, 0.027, 0.040), (-0.038, 0.024, 0.037))], ["frame", "frame", "shell", "shell"], 0.007)
    p.loft([(y, at(y), w, d) for y, w, d in ((-0.036, 0.025, 0.038), (-0.039, 0.0285, 0.0415), (-0.049, 0.0285, 0.0415), (-0.052, 0.025, 0.038))], ["frame"] * 3, 0.007)
    for z in (-0.012, 0.015):
        p.disc(0.027, -0.020, z, 0.0105, 0.0008, "dark", 16)
        p.disc(0.027, -0.020, z, 0.0078, 0.0018, "frame", 16)
        p.disc(0.027, -0.020, z, 0.0034, 0.0026, "light", 8)
    return p


TIERED = [halyard_barrel_long, halyard_barrel_muffled, halyard_barrel_brake, halyard_magazine_long, halyard_sight_magnified, halyard_sight_open,
          scupper_barrel_choke, scupper_barrel_short, scupper_magazine_large, scupper_stock_heavy, scupper_stock_folding,
          bodkin_barrel_long, bodkin_barrel_muffled, bodkin_magazine_long]
SPECIAL = [halyard_magazine_heavy, scupper_magazine_slug, bodkin_magazine_breaker]
PARTS = {make.__name__ + {1: "_1", 2: "", 3: "_3"}[tier]: functools.partial(make, tier) for make in TIERED for tier in (1, 2, 3)} | {make.__name__: make for make in SPECIAL}


def empty():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def build(name, make):
    empty()
    material = bpy.data.materials.new("Gun part")
    if not material.node_tree:
        material.use_nodes = True
    nodes = material.node_tree
    shader = next(n for n in nodes.nodes if n.type == "BSDF_PRINCIPLED")
    picture = nodes.nodes.new("ShaderNodeTexImage")
    picture.image = paint_picture()
    nodes.links.new(picture.outputs["Color"], shader.inputs["Base Color"])
    shader.inputs["Roughness"].default_value = 0.87  # as the guns
    shader.inputs["Metallic"].default_value = 0.0
    thing = make().object(name, material)
    path = os.path.join(GAME, "assets/models/gun-parts", name + ".glb")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=True, export_animations=False)
    points = [v.co for v in thing.data.vertices]
    lo = [min(p[i] for p in points) for i in range(3)]
    hi = [max(p[i] for p in points) for i in range(3)]
    thing.data.calc_loop_triangles()
    size = (hi[0] - lo[0], hi[2] - lo[2], hi[1] - lo[1])
    print("PART %-26s %5d triangles  %.3f x %.3f x %.3f m (width, height, length)  front z %.3f, back z %.3f, y %.3f to %.3f" % (name, len(thing.data.loop_triangles), *size, -hi[1], -lo[1], lo[2], hi[2]))


def on_gun(gun, pieces, fitted, apart, picture, view, middle=None):
    """One picture. fitted: slot to part id, None: the standard one. apart: slots whose standard part is pulled off."""
    empty()
    scene = bpy.context.scene
    bpy.ops.import_scene.gltf(filepath=os.path.join(GAME, "assets/models/stage-03", gun.lower() + ".glb"))
    body = next(o for o in bpy.data.objects if o.type == "MESH" and o.data.materials)
    for o in list(bpy.data.objects):
        if o.type == "MESH" and o is not body:
            bpy.data.objects.remove(o)
    body.modifiers.clear()
    mesh = bmesh.new()
    mesh.from_mesh(body.data)
    mesh.transform(body.matrix_world)
    body.parent, body.matrix_world = None, Matrix()
    bmesh.ops.remove_doubles(mesh, verts=mesh.verts, dist=0.00001)
    pull = {"barrel": Vector((0, 0.09, 0)), "magazine": Vector((0, 0, -0.09)), "sight": Vector((0, 0, 0.06)), "stock": Vector((0, -0.07, 0))}
    left, gone = set(mesh.verts), []
    while left:
        piece, todo = set(), [left.pop()]
        while todo:
            v = todo.pop()
            piece.add(v)
            for e in v.link_edges:
                o = e.other_vert(v)
                if o in left:
                    left.discard(o)
                    todo.append(o)
        at = [(min(v.co[i] for v in piece) + max(v.co[i] for v in piece)) / 2 for i in range(3)]
        at = (at[0], at[2], -at[1])
        for slot, s in pieces.items():
            if any(all(a <= c <= b for a, c, b in zip(lo, at, hi)) for lo, hi in s["standard"]):
                if fitted.get(slot):
                    gone += piece
                elif slot in apart:
                    for v in piece:
                        v.co += pull[slot]
    bmesh.ops.delete(mesh, geom=gone, context="VERTS")
    mesh.to_mesh(body.data)
    for slot, part in fitted.items():
        if not part:
            continue
        bpy.ops.import_scene.gltf(filepath=os.path.join(GAME, "assets/models/gun-parts", part + ".glb"))
        x, y, z = pieces[slot]["at"]
        bpy.context.selected_objects[0].location += Vector((x, -z, y))
    scene.render.engine = "BLENDER_WORKBENCH"
    shading = scene.display.shading
    shading.light, shading.color_type, shading.show_cavity = "STUDIO", "TEXTURE", True
    scene.view_settings.view_transform = "Standard"
    scene.render.film_transparent = True
    scene.render.resolution_x, scene.render.resolution_y = 1000, 540
    around, above, wide = view
    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.type, camera.data.ortho_scale = "ORTHO", wide
    a, b = math.radians(around), math.radians(above)
    d = Vector((-math.sin(a) * math.cos(b), math.cos(a) * math.cos(b), math.sin(b)))
    middle = Vector(middle) if middle else {"Halyard": Vector((0, 0.08, 0)), "Scupper": Vector((0, 0.03, 0)), "Bodkin": Vector((0, 0.12, -0.06))}[gun]
    camera.location = middle + d * 3
    camera.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = picture
    bpy.ops.render.render(write_still=True)


def pictures(folder):
    from PIL import Image, ImageDraw, ImageFont
    pieces = {k.capitalize(): v for k, v in json.load(open(os.path.join(GAME, "assets/data/gun_pieces.json"))).items()}
    mods = json.load(open(os.path.join(GAME, "assets/data/gun_mods.json")))["mods"]
    work = os.path.join(folder, "single")
    os.makedirs(work, exist_ok=True)
    wide = {"Halyard": 1.42, "Scupper": 1.26, "Bodkin": 0.66}
    jobs = []
    for gun in GUNS:
        jobs.append((gun, "%s: standard" % gun, {}, (), gun.lower() + "_standard"))
        jobs.append((gun, "%s: standard parts pulled off" % gun, {}, tuple(pieces[gun]), gun.lower() + "_apart"))
        jobs += [(gun, "%s: %s" % (gun, m["name"].lower()), {m["slot"]: m["id"]}, (), m["id"]) for m in mods if m["gun"] == gun.upper()]
    near = [("halyard_barrel_long", (150, 25, 0.5), (0, 0.5, 0.05)), ("halyard_barrel_muffled", (150, 25, 0.5), (0, 0.55, 0.05)), ("halyard_sight_magnified", (30, 25, 0.5), (0, 0, 0.16)),
            ("halyard_sight_open", (20, 22, 0.35), (0, 0, 0.16)), ("halyard_magazine_long", (55, -10, 0.6), (0, -0.25, -0.12)), ("halyard_magazine_heavy", (55, -10, 0.6), (0, -0.25, -0.1)),
            ("scupper_barrel_choke", (150, 20, 0.6), (0, 0.35, 0.03)), ("scupper_barrel_short", (150, 20, 0.6), (0, 0.2, 0.03)), ("scupper_magazine_large", (130, -10, 0.6), (0, 0.15, -0.06)),
            ("scupper_magazine_slug", (130, -10, 0.6), (0, 0.15, -0.04)), ("scupper_stock_heavy", (40, 10, 0.6), (0, -0.38, 0)), ("scupper_stock_folding", (40, 10, 0.6), (0, -0.38, 0))]
    for name, view, middle in near:  # close by, to look for gaps
        m = next(m for m in mods if m["id"] == name)
        gun = m["gun"].capitalize()
        on_gun(gun, pieces[gun], {m["slot"]: name}, (), os.path.join(work, name + "_near.png"), view, middle)
    for gun, _, fitted, apart, name in jobs:
        on_gun(gun, pieces[gun], fitted, apart, os.path.join(work, name + "_side.png"), (90, 0, wide[gun]))
        on_gun(gun, pieces[gun], fitted, apart, os.path.join(work, name + "_turned.png"), (128, 18, wide[gun]))
    font = next((ImageFont.truetype(f, 26) for f in ("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",) if os.path.exists(f)), None) or ImageFont.load_default(26)
    for kind in ("side", "turned"):
        rows = max(sum(j[0] == g for j in jobs) for g in GUNS)
        sheet = Image.new("RGB", (3 * 800, rows * 432), (126, 132, 136))
        draw = ImageDraw.Draw(sheet)
        for column, gun in enumerate(GUNS):
            for row, job in enumerate(j for j in jobs if j[0] == gun):
                one = Image.open(os.path.join(work, job[4] + "_%s.png" % kind)).convert("RGBA").resize((800, 432))
                sheet.paste(one, (column * 800, row * 432), one)
                draw.text((column * 800 + 18, row * 432 + 10), job[1], (245, 245, 240), font)
        sheet.save(os.path.join(folder, "all-parts-%s.jpg" % kind), quality=88)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--pictures")
    parser.add_argument("--only", help="part of an id")
    options = parser.parse_args()
    for name, make in PARTS.items():
        if not options.only or options.only in name:
            build(name, make)
    if options.pictures:
        pictures(options.pictures)
