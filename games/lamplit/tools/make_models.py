#!/usr/bin/env python3
"""LAMPLIT: builds the harbour diorama's low-poly models with Blender's Python API
(the PyPI `bpy` module, Blender 5.x; needs a matching Python, e.g. 3.13) and exports
each one as binary glTF into assets/models/.

    python make_models.py <outdir>                  build + export + verify
    python make_models.py <outdir> --only star,boat build a subset
    python make_models.py --verify <outdir>         re-import and report only
    python make_models.py --preview <outdir> <png>  render a contact sheet (Cycles, CPU)

Setup once (no Blender install needed):
    uv venv /tmp/bpyenv --python 3.13 && uv pip install --python /tmp/bpyenv/bin/python bpy
    /tmp/bpyenv/bin/python games/lamplit/tools/make_models.py games/lamplit/assets/models

Conventions (engine / glTF axes): metres, +Y up, every model faces -Z (its "front":
house doors, the quay's water side, a boat's bow), +X is the model's right. Origin at
the base centre (y = 0 is the floor / the waterline), except where a builder says so
(wall-mounted lamps: the wall contact point; lantern_string: its left end).
The game (src/main.cpp) turns most props by 180 degrees so their fronts face the camera.

Node names are the contract with main.cpp:
    glow, glow_0, glow_1 ...   parts that light up (flames, lamp glass, windows). The game
                               gives each its own emissive material; they use the
                               "glow" (flames) or "glass" (windows) material here.
    walls, roof, hull          parts the game may tint per instance.
Everything else is static.

Blender works Z-up; the exporter's +Y-up conversion maps Blender (x, y, z) to glTF
(x, z, -y). So everything here is modelled in Blender axes with the front at Blender +Y
(which becomes glTF -Z). Colours are sRGB hex, converted to linear for Blender.
"""
import json
import math
import os
import random
import struct
import sys

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

# --------------------------------------------------------------------------
# palette (sRGB): warm night harbour
# --------------------------------------------------------------------------

STONE = "#7a746b"
STONE_DARK = "#56514b"
PAVING = "#8a8378"
IRON = "#2c2e33"
BRASS = "#b8873c"
WOOD = "#7a5536"
WOOD_DARK = "#4c3424"
CLAY = "#b8653a"
WAX = "#efe3c8"
ROPE = "#9c8564"
FLAME = "#ffb24a"
GLASS = "#3a4152"
PLASTER = "#d6c6a8"
TRIM = "#3d3530"
TILE_RED = "#8e4434"
SLATE = "#4a5568"
WHITE = "#e9e3d6"
RED = "#a83a30"
BRICK = "#9a5236"
GRASS = "#3a4a32"
ROCK = "#5c5850"
MOSS = "#4a5a3a"
PINE = "#2c4232"
BARK = "#4a3828"
HULL = "#2f6580"
HULL_RIM = "#c0503a"
SAIL = "#d9cdb0"
PAPER = "#e89a62"

# --------------------------------------------------------------------------
# helpers
# --------------------------------------------------------------------------


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def hex_rgb(h):
    h = h.lstrip("#")
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_material(name, color, emit=None, emit_strength=1.0, rough=0.85, metal=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*hex_rgb(color), 1.0)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Specular IOR Level"].default_value = 0.3
    if emit:
        bsdf.inputs["Emission Color"].default_value = (*hex_rgb(emit), 1.0)
        bsdf.inputs["Emission Strength"].default_value = emit_strength
    m.diffuse_color = (*hex_rgb(color), 1.0)
    return m


def T(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """Matrix from location, XYZ Euler rotation in degrees and scale."""
    r = Euler(tuple(math.radians(a) for a in rot), "XYZ").to_matrix().to_4x4()
    s = Matrix.Diagonal((*scale, 1.0))
    return Matrix.Translation(loc) @ r @ s


class Part:
    """One output node: a bmesh into which primitives are appended."""

    def __init__(self, model, name):
        self.model = model
        self.name = name
        self.bm = bmesh.new()
        self.mats = []  # material objects, index = slot

    def _slot(self, mat):
        if mat == "body" and self.name in self.model.mats:
            mat = self.name  # "walls" / "roof" parts default to their own material
        m = self.model.mats[mat]
        if m not in self.mats:
            self.mats.append(m)
        return self.mats.index(m)

    def _finish(self, verts, mat, smooth=False, jitter=0.0):
        verts = list(verts)
        if jitter:
            rnd = self.model.rnd
            for v in verts:
                v.co += Vector((rnd.uniform(-jitter, jitter), rnd.uniform(-jitter, jitter),
                                rnd.uniform(-jitter, jitter)))
        idx = self._slot(mat)
        faces = {f for v in verts for f in v.link_faces}
        for f in faces:
            f.material_index = idx
            f.smooth = smooth
        return verts

    def poly(self, pts, faces, mat, smooth=False, jitter=0.0, matrix=None):
        m = matrix or Matrix.Identity(4)
        vs = [self.bm.verts.new(m @ Vector(p)) for p in pts]
        for f in faces:
            self.bm.faces.new([vs[i] for i in f])
        return self._finish(vs, mat, smooth, jitter)

    # ---- primitives (Blender model space) ------------------------------

    def box(self, size, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), jitter=0.0):
        r = bmesh.ops.create_cube(self.bm, size=1.0, matrix=T(loc, rot, size))
        return self._finish(r["verts"], mat, False, jitter)

    def boxz(self, size, loc, mat="body", rot=(0, 0, 0), jitter=0.0):
        """Box standing on loc (loc z is its bottom)."""
        return self.box(size, (loc[0], loc[1], loc[2] + size[2] / 2), mat, rot, jitter)

    def frustum(self, bot, top, z0, z1, loc=(0, 0), mat="body", top_off=(0, 0), jitter=0.0):
        x, y = loc
        bw, bd = bot[0] / 2, bot[1] / 2
        tw, td = top[0] / 2, top[1] / 2
        ox, oy = top_off
        pts = [(x - bw, y - bd, z0), (x + bw, y - bd, z0), (x + bw, y + bd, z0), (x - bw, y + bd, z0),
               (x + ox - tw, y + oy - td, z1), (x + ox + tw, y + oy - td, z1),
               (x + ox + tw, y + oy + td, z1), (x + ox - tw, y + oy + td, z1)]
        faces = ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))
        return self.poly(pts, faces, mat, jitter=jitter)

    def cyl(self, r, depth, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), segs=8, r2=None,
            scale=(1, 1, 1), smooth=False):
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, cap_tris=False, segments=segs,
                                    radius1=r, radius2=r if r2 is None else r2, depth=depth,
                                    matrix=T(loc, rot, scale))
        return self._finish(res["verts"], mat, smooth)

    def limb(self, p0, p1, r0, r1=None, mat="body", segs=6, smooth=False):
        """Tapered prism from point p0 (radius r0) to p1 (radius r1)."""
        p0, p1 = Vector(p0), Vector(p1)
        d = p1 - p0
        q = Vector((0, 0, 1)).rotation_difference(d.normalized())
        m = Matrix.Translation((p0 + p1) / 2) @ q.to_matrix().to_4x4()
        res = bmesh.ops.create_cone(self.bm, cap_ends=True, cap_tris=False, segments=segs,
                                    radius1=r0, radius2=r0 if r1 is None else r1,
                                    depth=d.length, matrix=m)
        return self._finish(res["verts"], mat, smooth)

    def sphere(self, r, loc=(0, 0, 0), mat="body", segs=10, rings=6, scale=(1, 1, 1),
               rot=(0, 0, 0), smooth=True):
        res = bmesh.ops.create_uvsphere(self.bm, u_segments=segs, v_segments=rings, radius=r,
                                        matrix=T(loc, rot, scale))
        return self._finish(res["verts"], mat, smooth)

    def flame(self, loc, h, r, mat="glow", lean=(0.0, 0.0)):
        """Teardrop flame: a lathe that tapers to a point, base at loc."""
        prof = [(0.0, 0.0), (r * 0.75, h * 0.12), (r, h * 0.32), (r * 0.7, h * 0.6), (r * 0.25, h * 0.86),
                (0.0, h)]
        vs = self.lathe(prof, loc=loc, mat=mat, segs=7, smooth=True, cap_bottom=False, cap_top=False)
        if any(lean):
            for v in vs:
                t = (v.co.z - loc[2]) / h
                v.co.x += lean[0] * t * t
                v.co.y += lean[1] * t * t
        return vs

    def lathe(self, profile, loc=(0, 0, 0), mat="body", segs=12, rot=(0, 0, 0),
              cap_bottom=True, cap_top=True, smooth=False, jitter=0.0, phase=0.0):
        """Revolve a list of (radius, z) about the local Z axis. Radius 0 rows become a
        single pole vertex."""
        m = T(loc, rot)
        rings = []
        for rad, z in profile:
            if rad <= 1e-6:
                rings.append([self.bm.verts.new(m @ Vector((0.0, 0.0, z)))])
                continue
            ring = []
            for i in range(segs):
                a = 2 * math.pi * (i + phase) / segs
                ring.append(self.bm.verts.new(m @ Vector((rad * math.cos(a), rad * math.sin(a), z))))
            rings.append(ring)
        for a, b in zip(rings, rings[1:]):
            if len(a) == 1 and len(b) == 1:
                continue
            for i in range(segs):
                j = (i + 1) % segs
                if len(a) == 1:
                    self.bm.faces.new((a[0], b[i], b[j]))
                elif len(b) == 1:
                    self.bm.faces.new((a[i], b[0], a[j]))
                else:
                    self.bm.faces.new((a[i], a[j], b[j], b[i]))
        if cap_bottom and len(rings[0]) > 2:
            self.bm.faces.new(list(reversed(rings[0])))
        if cap_top and len(rings[-1]) > 2:
            self.bm.faces.new(rings[-1])
        return self._finish([v for r in rings for v in r], mat, smooth, jitter)

    def torus(self, R, r, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), segs=12, tube=4, arc=360.0,
              smooth=False):
        m = T(loc, rot)
        full = arc >= 360.0
        n = segs if full else segs + 1
        rings = []
        for i in range(n):
            a = math.radians(arc) * i / segs
            c, s = math.cos(a), math.sin(a)
            ring = []
            for k in range(tube):
                b = 2 * math.pi * k / tube + math.pi / tube
                rr = R + r * math.cos(b)
                ring.append(self.bm.verts.new(m @ Vector((rr * c, rr * s, r * math.sin(b)))))
            rings.append(ring)
        pairs = list(zip(rings, rings[1:])) + ([(rings[-1], rings[0])] if full else [])
        for a, b in pairs:
            for k in range(tube):
                j = (k + 1) % tube
                self.bm.faces.new((a[k], b[k], b[j], a[j]))
        if not full:
            self.bm.faces.new(list(reversed(rings[0])))
            self.bm.faces.new(rings[-1])
        return self._finish([v for r in rings for v in r], mat, smooth)

    def blob(self, r, loc=(0, 0, 0), mat="body", subdiv=2, scale=(1, 1, 1), noise=0.0, smooth=False,
             flatten_above=None):
        res = bmesh.ops.create_icosphere(self.bm, subdivisions=subdiv, radius=1.0)
        rnd = self.model.rnd
        for v in res["verts"]:
            n = v.co.normalized()
            k = 1.0 + rnd.uniform(-noise, noise)
            v.co = T(loc, (0, 0, 0), scale) @ (n * r * k)
            if flatten_above is not None and v.co.z > flatten_above:
                v.co.z = flatten_above
        return self._finish(res["verts"], mat, smooth)

    def extrude_y(self, poly, y0, y1, mat="body", jitter=0.0):
        """Polygon of (x, z) points (counter-clockwise seen from +Y) extruded from y0 to y1."""
        n = len(poly)
        pts = [(x, y0, z) for x, z in poly] + [(x, y1, z) for x, z in poly]
        faces = [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))]
        for i in range(n):
            j = (i + 1) % n
            faces.append((i, j, n + j, n + i))
        return self.poly(pts, faces, mat, jitter=jitter)

    def extrude_x(self, poly, x0, x1, mat="body"):
        """Polygon of (y, z) points extruded along X from x0 to x1."""
        n = len(poly)
        pts = [(x0, y, z) for y, z in poly] + [(x1, y, z) for y, z in poly]
        faces = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))]
        for i in range(n):
            j = (i + 1) % n
            faces.append((i, n + i, n + j, j))
        return self.poly(pts, faces, mat)

    def slab(self, a, b, y0, y1, t, mat="body", axis="y"):
        """Roof slab: a flat plate whose underside runs along the line a -> b (2D points in
        the plane across the extrusion axis), extruded from y0 to y1 along `axis`, with
        thickness t on the left of a -> b (the outside of a roof)."""
        a, b = Vector(a), Vector(b)
        d = (b - a).normalized()
        nrm = Vector((-d.y, d.x)) * t
        quad = [a, b, b + nrm, a + nrm]
        if axis == "y":
            return self.extrude_y([(p.x, p.y) for p in quad], y0, y1, mat)
        return self.extrude_x([(p.x, p.y) for p in quad], y0, y1, mat)

    def to_object(self, parent=None):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=1e-5)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            me.materials.append(m)
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        if parent is not None:
            ob.parent = parent
        return ob


class Model:
    def __init__(self, name):
        reset_scene()
        self.name = name
        self.rnd = random.Random(name)
        self.mats = {}
        self.parts = []
        self.body = self.part(name)

    def mat(self, key, color, **kw):
        self.mats[key] = make_material(f"{self.name}_{key}", color, **kw)

    def glow_mat(self, color=FLAME, key="glow"):
        self.mat(key, "#ffd9a0", emit=color, emit_strength=6.0, rough=0.5)

    def glass_mat(self):
        self.mat("glass", GLASS, emit="#ffb050", emit_strength=0.0, rough=0.2)

    def part(self, name):
        p = Part(self, name)
        self.parts.append(p)
        return p

    def export(self, outdir):
        root = self.parts[0].to_object()
        for p in self.parts[1:]:
            if len(p.bm.verts):
                p.to_object(parent=root)
        path = os.path.join(outdir, self.name + ".glb")
        bpy.ops.export_scene.gltf(
            filepath=path, export_format="GLB", export_yup=True, export_apply=True,
            use_selection=False, export_materials="EXPORT", export_texcoords=False,
            export_normals=True, export_cameras=False, export_lights=False,
            export_animations=False, export_skins=False, export_morph=False,
            export_extras=False)
        return path


# --------------------------------------------------------------------------
# lamp tiers
# --------------------------------------------------------------------------


def build_match_pot():
    """Tier 1: a squat clay pot of matches, one of them burning. Origin: pot base."""
    M = Model("match_pot")
    M.mat("clay", CLAY, rough=0.9)
    M.mat("wood", "#d8b585", rough=0.8)
    M.mat("head", "#b8302a", rough=0.7)
    M.glow_mat()
    b = M.body
    b.lathe([(0.13, 0.0), (0.19, 0.05), (0.215, 0.15), (0.2, 0.26), (0.15, 0.32), (0.165, 0.35),
             (0.155, 0.37)], mat="clay", segs=12, smooth=True)
    b.cyl(0.14, 0.02, loc=(0, 0, 0.355), mat="head", segs=12)  # red sand of spent heads
    b.torus(0.205, 0.018, loc=(0, 0, 0.2), mat="clay", segs=12, tube=4)
    rnd = M.rnd
    for i in range(6):
        a = i / 6 * 2 * math.pi + 0.3
        x, y = 0.07 * math.cos(a), 0.07 * math.sin(a)
        tip = (x * 2.2 + rnd.uniform(-0.02, 0.02), y * 2.2, 0.56 + rnd.uniform(-0.04, 0.03))
        b.limb((x, y, 0.3), tip, 0.012, mat="wood", segs=4)
        b.sphere(0.022, loc=tip, mat="head", segs=6, rings=4, scale=(1, 1, 1.3))
    # the burning one stands straight up in the middle
    b.limb((0, 0, 0.3), (0.0, 0.0, 0.64), 0.013, mat="wood", segs=4)
    b.sphere(0.02, loc=(0, 0, 0.645), mat="head", segs=6, rings=4)
    M.part("glow").flame((0, 0, 0.63), 0.2, 0.06, lean=(0.015, 0.0))
    return M


def build_candle_shelf():
    """Tier 2: a wall shelf of three candles. Wall-mounted: origin at the wall, bottom centre;
    the shelf stands out toward the front."""
    M = Model("candle_shelf")
    M.mat("wood", WOOD, rough=0.8)
    M.mat("wax", WAX, rough=0.6)
    M.glow_mat()
    b = M.body
    b.boxz((0.9, 0.24, 0.045), (0, 0.12, 0.24), mat="wood")
    b.boxz((0.94, 0.03, 0.06), (0, 0.235, 0.215), mat="wood")
    for x in (-0.32, 0.32):  # brackets
        b.poly([(x - 0.025, 0.0, 0.0), (x + 0.025, 0.0, 0.0), (x + 0.025, 0.0, 0.24), (x - 0.025, 0.0, 0.24),
                (x - 0.025, 0.2, 0.24), (x + 0.025, 0.2, 0.24)],
               [(0, 1, 2, 3), (3, 2, 5, 4), (0, 3, 4), (1, 5, 2), (0, 4, 5, 1)], mat="wood")
    g = M.part("glow")
    for x, h in ((-0.27, 0.2), (0.0, 0.3), (0.26, 0.15)):
        b.cyl(0.042, h, loc=(x, 0.13, 0.285 + h / 2), mat="wax", segs=8)
        b.sphere(0.02, loc=(x + 0.035, 0.15, 0.285 + h * 0.8), mat="wax", segs=5, rings=4, scale=(1, 1, 1.6))
        b.limb((x, 0.13, 0.285 + h), (x, 0.13, 0.285 + h + 0.03), 0.005, mat="wood", segs=4)
        g.flame((x, 0.13, 0.285 + h + 0.015), 0.11, 0.032)
    # a little brass candle snuffer on the shelf end
    b.limb((0.4, 0.1, 0.285), (0.4, 0.1, 0.33), 0.006, mat="wood", segs=4)
    return M


def build_oil_lamp():
    """Tier 3: a brass oil lamp hung from a scrolled iron wall bracket. Wall-mounted:
    origin at the wall plate's bottom centre; the lamp hangs 0.42 m out from the wall."""
    M = Model("oil_lamp")
    M.mat("iron", IRON, rough=0.55, metal=0.6)
    M.mat("brass", BRASS, rough=0.35, metal=1.0)
    M.mat("glass", "#e9d0a0", emit=FLAME, emit_strength=4.0, rough=0.2)
    b = M.body
    b.boxz((0.1, 0.025, 0.26), (0, 0.0125, 0.25), mat="iron")
    # bracket arm with a scroll under it
    b.limb((0, 0.02, 0.48), (0, 0.42, 0.5), 0.016, mat="iron", segs=6)
    pts = []
    for i in range(9):
        a = math.pi * 0.5 + i / 8 * math.pi * 1.4
        pts.append((0, 0.16 + 0.11 * math.cos(a) * (1 - i / 14), 0.39 + 0.09 * math.sin(a) * (1 - i / 14)))
    for p0, p1 in zip(pts, pts[1:]):
        b.limb(p0, p1, 0.011, mat="iron", segs=5)
    b.limb((0, 0.02, 0.3), pts[0], 0.011, mat="iron", segs=5)
    b.sphere(0.022, loc=(0, 0.42, 0.52), mat="brass", segs=6, rings=4)
    # chain and lamp
    b.limb((0, 0.42, 0.49), (0, 0.42, 0.42), 0.007, mat="iron", segs=4)
    b.lathe([(0.0, 0.33), (0.06, 0.345), (0.03, 0.39), (0.012, 0.42)], loc=(0, 0.42, 0), mat="brass", segs=8,
            smooth=True)
    b.lathe([(0.0, 0.12), (0.035, 0.125), (0.085, 0.16), (0.085, 0.19), (0.06, 0.205)], loc=(0, 0.42, 0),
            mat="brass", segs=10, smooth=True)
    M.part("glow").lathe([(0.055, 0.2), (0.075, 0.24), (0.07, 0.29), (0.045, 0.335)], loc=(0, 0.42, 0),
                         mat="glass", segs=10, smooth=True)
    for k in range(4):  # cage wires
        a = k * math.pi / 2 + math.pi / 4
        c, s = math.cos(a), math.sin(a)
        b.limb((0.06 * c, 0.42 + 0.06 * s, 0.2), (0.082 * c, 0.42 + 0.082 * s, 0.26), 0.006, mat="brass", segs=4)
        b.limb((0.082 * c, 0.42 + 0.082 * s, 0.26), (0.05 * c, 0.42 + 0.05 * s, 0.34), 0.006, mat="brass", segs=4)
    return M


def build_street_lamp():
    """Tier 4: a cast-iron street lamp, 3.4 m. The glass lantern head is the glow part."""
    M = Model("street_lamp")
    M.mat("iron", IRON, rough=0.5, metal=0.7)
    M.mat("glass", "#f2d9a8", emit="#ffc070", emit_strength=5.0, rough=0.2)
    b = M.body
    b.lathe([(0.24, 0.0), (0.24, 0.08), (0.18, 0.14), (0.15, 0.4), (0.11, 0.48), (0.07, 0.56)], mat="iron",
            segs=8)
    b.cyl(0.06, 2.3, loc=(0, 0, 0.56 + 1.15), mat="iron", segs=8, r2=0.045)
    for z, r in ((0.75, 0.075), (1.6, 0.06), (2.75, 0.07)):
        b.cyl(r, 0.06, loc=(0, 0, z), mat="iron", segs=8)
    # scrolls under the head
    for sx in (-1, 1):
        pts = []
        for i in range(8):
            a = i / 7 * math.pi * 1.3
            pts.append((sx * (0.05 + 0.16 * math.sin(a) * (1 - i / 16)), 0, 2.62 + 0.16 * (1 - math.cos(a)) * 0.8))
        for p0, p1 in zip(pts, pts[1:]):
            b.limb(p0, p1, 0.014, mat="iron", segs=4)
    b.cyl(0.05, 0.12, loc=(0, 0, 2.86), mat="iron", segs=8)
    b.frustum((0.16, 0.16), (0.3, 0.3), 2.9, 2.96, mat="iron")
    M.part("glow").frustum((0.22, 0.22), (0.34, 0.34), 2.96, 3.3, mat="glass")
    for cx in (-1, 1):  # frame corners
        for cy in (-1, 1):
            b.limb((cx * 0.115, cy * 0.115, 2.96), (cx * 0.175, cy * 0.175, 3.3), 0.012, mat="iron", segs=4)
    b.frustum((0.42, 0.42), (0.05, 0.05), 3.3, 3.48, mat="iron")
    b.frustum((0.4, 0.4), (0.4, 0.4), 3.29, 3.33, mat="iron")
    b.sphere(0.04, loc=(0, 0, 3.52), mat="iron", segs=6, rings=4)
    b.limb((0, 0, 3.52), (0, 0, 3.64), 0.01, mat="iron", segs=4)
    return M


def build_lantern_string():
    """Tier 5: a rope strung 3.0 m across with two paper lanterns. Origin: the rope's left
    end; the right end is at x = +3.0, the rope sags 0.45 m. glow_0 / glow_1 are the lanterns."""
    M = Model("lantern_string")
    M.mat("rope", ROPE, rough=0.9)
    M.mat("cap", "#3c2a22", rough=0.7)
    M.mat("paper", PAPER, emit="#ff9a50", emit_strength=4.0, rough=0.7)
    b = M.body
    L, sag = 3.0, 0.45

    def rope(t):
        return (L * t, 0.0, -sag * math.sin(math.pi * t))

    n = 10
    pts = [rope(i / n) for i in range(n + 1)]
    for p0, p1 in zip(pts, pts[1:]):
        b.limb(p0, p1, 0.011, mat="rope", segs=4)
    for k, t in enumerate((1 / 3, 2 / 3)):
        x, _, z = rope(t)
        top = z - 0.12
        b.limb((x, 0, z), (x, 0, top), 0.006, mat="rope", segs=4)
        b.cyl(0.07, 0.04, loc=(x, 0, top - 0.02), mat="cap", segs=10)
        g = M.part(f"glow_{k}")
        k_ = 1.4  # lanterns read from across the harbour
        prof = [(0.07 * k_, top - 0.04), (0.13 * k_, top - 0.09 * k_), (0.15 * k_, top - 0.17 * k_),
                (0.13 * k_, top - 0.25 * k_), (0.07 * k_, top - 0.3 * k_)]
        g.lathe(prof, loc=(x, 0, 0), mat="paper", segs=10, smooth=True)
        for i in range(5):  # ribs
            t = (i + 0.5) / 5
            b.torus((0.07 + 0.08 * math.sin(math.pi * t)) * k_ + 0.005, 0.007,
                    loc=(x, 0, top - 0.04 - 0.26 * k_ * t), mat="cap", segs=10, tube=3)
        b.cyl(0.07 * k_, 0.04, loc=(x, 0, top - 0.32 * k_), mat="cap", segs=10)
        b.limb((x, 0, top - 0.34 * k_), (x, 0, top - 0.46 * k_), 0.012, r1=0.03, mat="cap", segs=5)
    return M


def build_beacon():
    """Tier 6: a tar-fire brazier on a stone plinth (2.5 m). glow = the fire."""
    M = Model("beacon")
    M.mat("stone", STONE, rough=0.95)
    M.mat("iron", IRON, rough=0.6, metal=0.6)
    M.glow_mat("#ff8030")
    b = M.body
    # plinth of blocks
    rnd = M.rnd
    for row in range(3):
        z0 = row * 0.22
        w = 1.1 - row * 0.1
        b.boxz((w, w, 0.21), (rnd.uniform(-0.01, 0.01), rnd.uniform(-0.01, 0.01), z0), mat="stone", jitter=0.012)
    b.boxz((0.86, 0.86, 0.06), (0, 0, 0.66), mat="stone")
    # tripod
    top = 1.75
    for k in range(3):
        a = k * 2 * math.pi / 3 + math.pi / 2
        c, s = math.cos(a), math.sin(a)
        b.limb((0.34 * c, 0.34 * s, 0.72), (0.2 * c, 0.2 * s, top), 0.04, mat="iron", segs=5)
        b.sphere(0.05, loc=(0.34 * c, 0.34 * s, 0.74), mat="iron", segs=6, rings=4)
    b.torus(0.27, 0.025, loc=(0, 0, 1.2), mat="iron", segs=10, tube=4)
    # basket: rings and straps
    rings = [(0.2, top), (0.34, top + 0.17), (0.46, top + 0.36)]
    for r, z in rings:
        b.torus(r, 0.03, loc=(0, 0, z), mat="iron", segs=12, tube=4)
    for k in range(8):
        a = k * math.pi / 4
        c, s = math.cos(a), math.sin(a)
        b.limb((0.2 * c, 0.2 * s, top), (0.34 * c, 0.34 * s, top + 0.17), 0.02, mat="iron", segs=4)
        b.limb((0.34 * c, 0.34 * s, top + 0.17), (0.48 * c, 0.48 * s, top + 0.42), 0.02, mat="iron", segs=4)
    b.cyl(0.2, 0.05, loc=(0, 0, top), mat="iron", segs=10)
    # coals / logs
    for k in range(5):
        a = k * 2 * math.pi / 5
        b.limb((0.32 * math.cos(a), 0.32 * math.sin(a), top + 0.12), (-0.1 * math.cos(a), -0.1 * math.sin(a),
                                                                      top + 0.36), 0.05, mat="iron", segs=5)
    g = M.part("glow")
    g.blob(0.3, loc=(0, 0, top + 0.28), mat="glow", subdiv=1, scale=(1, 1, 0.45), noise=0.15)
    g.flame((0.0, 0.0, top + 0.3), 0.75, 0.24, lean=(0.04, 0.0))
    g.flame((0.17, 0.08, top + 0.28), 0.5, 0.14, lean=(0.06, 0.02))
    g.flame((-0.15, -0.1, top + 0.28), 0.55, 0.15, lean=(-0.03, 0.03))
    g.flame((-0.05, 0.18, top + 0.28), 0.42, 0.12)
    return M


def build_lighthouse():
    """Tier 7: a striped lighthouse, 9 m. glow = the lantern room glass (lens at y 7.75)."""
    M = Model("lighthouse")
    M.mat("white", WHITE, rough=0.8)
    M.mat("red", RED, rough=0.8)
    M.mat("iron", IRON, rough=0.5, metal=0.6)
    M.mat("stone", STONE, rough=0.95)
    M.mat("glass", "#fff0c8", emit="#fff0c8", emit_strength=6.0, rough=0.1)
    b = M.body
    b.lathe([(1.35, 0.0), (1.35, 0.5), (1.15, 0.62)], mat="stone", segs=10)
    r0, r1, z0, z1 = 1.05, 0.66, 0.6, 7.0
    bands = 6
    for i in range(bands):
        za = z0 + (z1 - z0) * i / bands
        zb = z0 + (z1 - z0) * (i + 1) / bands
        ra = r0 + (r1 - r0) * i / bands
        rb = r0 + (r1 - r0) * (i + 1) / bands
        b.lathe([(ra, za), (rb, zb)], mat="white" if i % 2 == 0 else "red", segs=14, smooth=True)
    # door with a little hood, and two windows (dark)
    b.boxz((0.6, 0.2, 1.15), (0, 1.0, 0.6), mat="iron")
    b.extrude_y([(-0.42, 1.75), (0.42, 1.75), (0.0, 2.05)], 0.85, 1.25, mat="red")
    for z, ang in ((3.4, 0.0), (5.2, 0.0)):
        rr = r0 + (r1 - r0) * (z - z0) / (z1 - z0)
        b.boxz((0.26, 0.12, 0.42), (0, rr - 0.02, z), mat="iron")
        b.boxz((0.34, 0.16, 0.05), (0, rr, z - 0.04), mat="white")
    # gallery and railing
    b.cyl(1.0, 0.16, loc=(0, 0, 7.08), mat="stone", segs=14)
    b.lathe([(0.66, 6.7), (0.98, 7.0)], mat="stone", segs=14, cap_bottom=False, cap_top=False)
    for k in range(14):
        a = k * 2 * math.pi / 14
        b.limb((0.94 * math.cos(a), 0.94 * math.sin(a), 7.16), (0.94 * math.cos(a), 0.94 * math.sin(a), 7.62),
               0.018, mat="iron", segs=4)
    b.torus(0.94, 0.025, loc=(0, 0, 7.62), mat="iron", segs=14, tube=4)
    b.torus(0.94, 0.015, loc=(0, 0, 7.4), mat="iron", segs=14, tube=3)
    # lantern room
    b.cyl(0.6, 0.18, loc=(0, 0, 7.25), mat="iron", segs=10)
    M.part("glow").lathe([(0.5, 7.34), (0.5, 8.12)], mat="glass", segs=10, phase=0.5)
    for k in range(10):
        a = k * 2 * math.pi / 10
        b.limb((0.52 * math.cos(a), 0.52 * math.sin(a), 7.34), (0.52 * math.cos(a), 0.52 * math.sin(a), 8.12),
               0.022, mat="iron", segs=4)
    b.lathe([(0.66, 8.1), (0.66, 8.18), (0.52, 8.4), (0.26, 8.6), (0.0, 8.68)], mat="red", segs=10, smooth=True)
    b.sphere(0.1, loc=(0, 0, 8.76), mat="iron", segs=8, rings=5)
    b.limb((0, 0, 8.8), (0, 0, 9.15), 0.018, mat="iron", segs=4)
    return M


def build_star_kiln():
    """Tier 8: the star kiln, a brick beehive kiln with a brass sky-cannon that fires new
    stars. glow = the furnace mouth and the muzzle (one part)."""
    M = Model("star_kiln")
    M.mat("brick", BRICK, rough=0.9)
    M.mat("stone", STONE, rough=0.95)
    M.mat("brass", BRASS, rough=0.3, metal=1.0)
    M.glow_mat("#ffe0a8")
    b = M.body
    b.frustum((2.7, 2.7), (2.5, 2.5), 0.0, 0.32, mat="stone", jitter=0.01)
    b.lathe([(1.1, 0.32), (1.12, 0.8), (1.02, 1.35), (0.8, 1.85), (0.5, 2.18), (0.3, 2.3), (0.3, 2.36)],
            mat="brick", segs=14, smooth=True)
    # brick courses
    for z, r in ((0.7, 1.13), (1.25, 1.05)):
        b.torus(r, 0.035, loc=(0, 0, z), mat="brick", segs=14, tube=4)
    # arched mouth at the front (Blender +Y): stone frame and the furnace glow
    arch = [(-0.38, 0.32)] + [(0.38 * math.cos(a), 0.78 + 0.38 * math.sin(a))
                             for a in [math.pi * i / 8 for i in range(0, 9)]] + [(-0.38, 0.32)]
    arch = [(0.38, 0.32)] + arch[1:-1] + [(-0.38, 0.32)]
    glow = M.part("glow")
    glow.extrude_y(arch, 0.9, 1.1, mat="glow")
    # frame: an arch ring as boxes
    for i in range(8):
        a0, a1 = math.pi * i / 8, math.pi * (i + 1) / 8
        am = (a0 + a1) / 2
        cx, cz = 0.465 * math.cos(am), 0.78 + 0.465 * math.sin(am)
        b.box((0.2, 0.3, 0.2), loc=(cx, 1.08, cz), rot=(0, -math.degrees(am), 0), mat="stone")
    for sx in (-1, 1):
        b.boxz((0.18, 0.3, 0.48), (sx * 0.465, 1.08, 0.32), mat="stone")
    # armillary rings around the dome
    b.torus(1.32, 0.04, loc=(0, 0, 1.2), rot=(18, 0, 0), mat="brass", segs=20, tube=4)
    b.torus(1.25, 0.035, loc=(0, 0, 1.25), rot=(0, -24, 30), mat="brass", segs=20, tube=4)
    for k in range(4):
        a = k * math.pi / 2 + math.pi / 4
        b.limb((1.2 * math.cos(a), 1.2 * math.sin(a), 0.32), (1.28 * math.cos(a), 1.28 * math.sin(a), 1.0),
               0.035, mat="brass", segs=5)
    # sky-cannon chimney: tilted up toward the front-right
    p0 = Vector((0.0, 0.0, 2.2))
    d = Vector((0.35, 0.45, 1.0)).normalized()
    p1 = p0 + d * 1.6
    b.limb(p0, p1, 0.22, 0.17, mat="brass", segs=10, smooth=True)
    for t in (0.15, 0.55, 0.9):
        q = p0 + d * 1.6 * t
        b.limb(q - d * 0.04, q + d * 0.04, 0.24 - t * 0.05, mat="brass", segs=10)
    b.limb(p1, p1 + d * 0.32, 0.17, 0.34, mat="brass", segs=10, smooth=True)
    glow.limb(p1 + d * 0.30, p1 + d * 0.33, 0.3, mat="glow", segs=10)
    # a little star finial on the dome
    b.limb((0, 0, 2.36), (-0.4, -0.2, 2.9), 0.02, mat="brass", segs=4)
    star(b, (-0.4, -0.2, 2.98), 0.1, "brass", depth=0.04)
    return M


def star(part, loc, r, mat, depth=0.25, points=4, inner=0.32, rot=(90, 0, 0)):
    """Spiky star in the local XZ plane (front/back apexes along Y)."""
    pts = []
    n = points * 2
    for i in range(n):
        a = math.pi / 2 + i * 2 * math.pi / n
        rr = r if i % 2 == 0 else r * inner
        pts.append((rr * math.cos(a), 0.0, rr * math.sin(a)))
    pts.append((0, depth * r / 0.5 if depth > 1 else depth, 0))
    pts.append((0, -(depth * r / 0.5 if depth > 1 else depth), 0))
    faces = []
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n))
        faces.append((j, i, n + 1))
    m = Matrix.Translation(loc)
    return part.poly(pts, faces, mat, matrix=m)


def build_star():
    """A fired star: a four-pointed sparkle, 1 m across, centred on its origin (it hangs in
    the sky). The whole thing is glow."""
    M = Model("star")
    M.glow_mat("#fff2d0")
    g = M.part("glow")
    star(g, (0, 0, 0), 0.5, "glow", depth=0.12, points=4, inner=0.2)
    # smaller diagonal points
    star(g, (0, 0, 0), 0.24, "glow", depth=0.08, points=4, inner=0.3)
    for v in g.bm.verts[-10:]:
        x, z = v.co.x, v.co.z
        c, s = math.cos(math.pi / 4), math.sin(math.pi / 4)
        v.co.x, v.co.z = x * c - z * s, x * s + z * c
    return M


# --------------------------------------------------------------------------
# the set
# --------------------------------------------------------------------------


def quay(M, steps=False):
    """Quay block: 4 m along X, 8 m deep; the water side (front, Blender +Y) is a wall of
    dressed stone with a coping, the top (y 0.9) is paved. Extends 0.7 m below the water."""
    M.mat("stone", STONE, rough=0.95)
    M.mat("paving", PAVING, rough=0.9)
    M.mat("iron", IRON, rough=0.55, metal=0.5)
    b = M.body
    rnd = M.rnd
    W, D, top = 4.0, 8.0, 0.9
    front = D / 2
    b.boxz((W, D - 0.3, top - 0.05 + 0.7), (0, -0.15, -0.7), mat="stone")
    # wall courses on the water side
    z = -0.7
    for row, hgt in enumerate((0.45, 0.42, 0.38)):
        x = -W / 2 + (0.0 if row % 2 == 0 else 0.35)
        if row % 2:
            b.boxz((0.35, 0.3, hgt - 0.02), (-W / 2 + 0.175, front - 0.15, z), mat="stone", jitter=0.008)
        while x < W / 2 - 0.05:
            ln = min(rnd.uniform(0.6, 1.05), W / 2 - x)
            b.boxz((ln - 0.03, 0.3, hgt - 0.03), (x + ln / 2, front - 0.15 + rnd.uniform(-0.01, 0.02), z),
                   mat="stone", jitter=0.01)
            x += ln
        z += hgt
    # coping stones
    x = -W / 2
    while x < W / 2 - 0.05:
        ln = min(rnd.uniform(0.8, 1.2), W / 2 - x)
        b.boxz((ln - 0.03, 0.5, 0.16), (x + ln / 2, front - 0.17, top - 0.16), mat="stone", jitter=0.006)
        x += ln
    # paving
    nx, ny = 5, 9
    tw, td = W / nx, (D - 0.45) / ny
    for i in range(nx):
        for j in range(ny):
            off = 0.5 * tw if j % 2 else 0.0
            cx = -W / 2 + tw * (i + 0.5) + off
            w = tw
            if cx + tw / 2 > W / 2:
                w = W / 2 - (cx - tw / 2)
                cx = W / 2 - w / 2
            if j % 2 and i == 0:
                b.boxz((off - 0.03, td - 0.03, 0.06), (-W / 2 + off / 2, -D / 2 + td * (j + 0.5), top - 0.06),
                       mat="paving", jitter=0.004)
            b.boxz((w - 0.03, td - 0.03, 0.06 + rnd.uniform(-0.01, 0.01)),
                   (cx, -D / 2 + td * (j + 0.5), top - 0.06), mat="paving", jitter=0.004)
    # bollard and mooring ring
    bx = 1.0 if not steps else -1.2
    b.lathe([(0.17, 0.0), (0.15, 0.1), (0.12, 0.35), (0.16, 0.45), (0.17, 0.5), (0.0, 0.53)],
            loc=(bx, front - 0.35, top), mat="iron", segs=10, smooth=True)
    b.torus(0.12, 0.02, loc=(-bx, front + 0.03, 0.2), rot=(90, 0, 0), mat="iron", segs=10, tube=4)
    b.boxz((0.08, 0.06, 0.08), (-bx, front, 0.3), mat="iron")
    if steps:
        # stairs down to the water along the wall, in front of it
        n = 6
        for k in range(n):
            h = top - (k + 1) * top / (n + 0.5)
            x0 = -1.5 + k * 0.55
            b.boxz((0.55, 0.9, h + 0.7), (x0 + 0.275, front + 0.45, -0.7), mat="stone", jitter=0.006)
        b.boxz((0.25, 0.9, top + 0.7), (-1.5 - 0.125, front + 0.45, -0.7), mat="stone")
    return M


def build_quay():
    return quay(Model("quay"))


def build_quay_steps():
    """quay with stone steps down to the water in front of its wall (front +0.9 m)."""
    return quay(Model("quay_steps"), steps=True)


def build_pier():
    """Wooden pier, 2 m wide and 8 m long (along Z), deck at y 0.78. Origin: footprint centre."""
    M = Model("pier")
    M.mat("wood", WOOD, rough=0.85)
    M.mat("dark", WOOD_DARK, rough=0.9)
    M.mat("iron", IRON, rough=0.55, metal=0.5)
    b = M.body
    rnd = M.rnd
    L, Wd, deck = 8.0, 2.0, 0.78
    y = -L / 2
    while y < L / 2 - 0.05:
        w = 0.24
        b.boxz((Wd + rnd.uniform(-0.04, 0.06), w - 0.03, 0.06), (rnd.uniform(-0.03, 0.03), y + w / 2, deck - 0.06),
               mat="wood", jitter=0.008)
        y += w
    for sx in (-0.7, 0.0, 0.7):
        b.boxz((0.14, L, 0.16), (sx, 0, deck - 0.22), mat="dark")
    for k in range(5):
        py = -L / 2 + 0.2 + k * (L - 0.4) / 4
        for sx in (-0.92, 0.92):
            b.cyl(0.11, 1.95, loc=(sx, py, -0.8 + 0.975), mat="dark", segs=7)
        b.boxz((Wd + 0.1, 0.14, 0.16), (0, py, deck - 0.24), mat="dark")
        if k < 4:
            ny = py + (L - 0.4) / 4
            b.limb((-0.92, py, 0.0), (-0.92, ny, deck - 0.2), 0.045, mat="dark", segs=4)
            b.limb((0.92, py, deck - 0.2), (0.92, ny, 0.0), 0.045, mat="dark", segs=4)
    # end bollards and a ladder
    for sx in (-0.75, 0.75):
        b.lathe([(0.1, 0.0), (0.08, 0.3), (0.11, 0.36), (0.0, 0.38)], loc=(sx, L / 2 - 0.3, deck), mat="iron",
                segs=8)
    for sx in (0.5, 0.85):
        b.limb((sx, L / 2 + 0.05, -0.4), (sx, L / 2 + 0.05, deck + 0.4), 0.025, mat="iron", segs=4)
    for k in range(5):
        z = -0.25 + k * 0.25
        b.limb((0.5, L / 2 + 0.05, z), (0.85, L / 2 + 0.05, z), 0.018, mat="iron", segs=4)
    return M


def window(M, root, glass, x, z, ww, wh, wall_y, shutters=None, arch=False):
    """A window on a front wall at y = wall_y: trim frame, sill, mullions and a glass part."""
    t = 0.06
    glass.boxz((ww, 0.04, wh), (x, wall_y - 0.01, z), mat="glass")
    root.boxz((ww + 2 * t, 0.07, t), (x, wall_y + 0.02, z - t), mat="trim")       # sill
    root.boxz((ww + 0.24, 0.12, 0.05), (x, wall_y + 0.05, z - t - 0.02), mat="trim")
    root.boxz((ww + 2 * t, 0.06, t), (x, wall_y + 0.02, z + wh), mat="trim")      # lintel
    for sx in (-1, 1):
        root.boxz((t, 0.06, wh), (x + sx * (ww / 2 + t / 2), wall_y + 0.02, z), mat="trim")
    root.boxz((0.03, 0.04, wh), (x, wall_y + 0.025, z), mat="trim")               # mullion
    root.boxz((ww, 0.04, 0.03), (x, wall_y + 0.025, z + wh * 0.55), mat="trim")    # transom
    if shutters:
        for sx in (-1, 1):
            root.boxz((ww * 0.5, 0.04, wh + 0.06), (x + sx * (ww * 0.75 + t + 0.02), wall_y + 0.02, z - 0.03),
                      mat=shutters)


def door(M, root, x, wall_y, w=0.72, h=1.42, z0=0.3):
    root.boxz((w, 0.06, h), (x, wall_y + 0.0, z0), mat="trim")
    root.boxz((w + 0.16, 0.08, 0.1), (x, wall_y + 0.02, z0 + h), mat="trim")
    for sx in (-1, 1):
        root.boxz((0.08, 0.08, h), (x + sx * (w / 2 + 0.04), wall_y + 0.02, z0), mat="trim")
    root.boxz((w + 0.3, 0.38, z0), (x, wall_y + 0.19, 0.0), mat="trim")  # step
    root.sphere(0.025, loc=(x + w * 0.32, wall_y + 0.05, z0 + h * 0.5), mat="trim", segs=6, rings=4)


def house_base(M, w, d, h, wall_col, roof_col, trim_col=TRIM, shutter_col=None):
    M.mat("walls", wall_col, rough=0.92)
    M.mat("roof", roof_col, rough=0.8)
    M.mat("trim", trim_col, rough=0.8)
    if shutter_col:
        M.mat("shutter", shutter_col, rough=0.8)
    M.glass_mat()
    walls = M.part("walls")
    roof = M.part("roof")
    # stone plinth
    M.body.boxz((w + 0.08, d + 0.08, 0.3), (0, 0, 0), mat="trim")
    return walls, roof


def gable_front(M, walls, roof, w, d, h, pitch, oh=0.18, roof_t=0.12):
    rh = (w / 2) * math.tan(math.radians(pitch))
    walls.extrude_y([(-w / 2, 0.3), (w / 2, 0.3), (w / 2, h), (0, h + rh), (-w / 2, h)], -d / 2, d / 2)
    # slabs: underside along the wall slope, extended by the overhang
    c, s = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    for sx in (-1, 1):
        a = (sx * (w / 2 + oh * c), h - oh * s)
        bpt = (0.0, h + rh + 0.0)
        if sx < 0:
            roof.slab(a, bpt, -d / 2 - oh, d / 2 + oh, roof_t)
        else:
            roof.slab(bpt, a, -d / 2 - oh, d / 2 + oh, roof_t)
    # ridge cap
    roof.box((0.14, d + 2 * oh, 0.1), loc=(0, 0, h + rh + roof_t * 0.9), mat="roof")
    return rh


def gable_side(M, walls, roof, w, d, h, pitch, oh=0.2, roof_t=0.12):
    rh = (d / 2) * math.tan(math.radians(pitch))
    walls.extrude_x([(-d / 2, 0.3), (d / 2, 0.3), (d / 2, h), (0, h + rh), (-d / 2, h)], -w / 2, w / 2)
    c, s = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    for sy in (-1, 1):
        a = (sy * (d / 2 + oh * c), h - oh * s)
        bpt = (0.0, h + rh)
        if sy < 0:
            roof.slab(a, bpt, -w / 2 - oh * 0.7, w / 2 + oh * 0.7, roof_t, axis="x")
        else:
            roof.slab(bpt, a, -w / 2 - oh * 0.7, w / 2 + oh * 0.7, roof_t, axis="x")
    roof.box((w + 1.4 * oh, 0.14, 0.1), loc=(0, 0, h + rh + roof_t * 0.9), mat="roof")
    return rh


def chimney(part, x, y, z0, z1, mat="trim", size=0.36):
    part.boxz((size, size, z1 - z0), (x, y, z0), mat=mat)
    part.boxz((size + 0.1, size + 0.1, 0.08), (x, y, z1), mat=mat)
    part.boxz((0.12, 0.12, 0.12), (x - 0.06, y, z1 + 0.08), mat=mat)


def build_house_a():
    """Tall narrow gable-front house, cream plaster, red tiles. glow_0 ground window,
    glow_1/glow_2 upper windows, glow_3 attic."""
    M = Model("house_a")
    w, d, h = 2.4, 2.8, 3.5
    walls, roof = house_base(M, w, d, h, PLASTER, TILE_RED, shutter_col="#3f6a63")
    rh = gable_front(M, walls, roof, w, d, h, 52)
    b = M.body
    fy = d / 2
    door(M, b, -0.55, fy)
    glass = [M.part(f"glow_{i}") for i in range(4)]
    window(M, b, glass[0], 0.5, 0.75, 0.6, 0.78, fy)
    window(M, b, glass[1], -0.55, 2.2, 0.5, 0.78, fy, shutters="shutter")
    window(M, b, glass[2], 0.55, 2.2, 0.5, 0.78, fy, shutters="shutter")
    window(M, b, glass[3], 0.0, h + 0.25, 0.4, 0.55, fy)
    b.boxz((w + 0.06, 0.08, 0.08), (0, fy + 0.02, 1.9), mat="trim")  # floor band
    chimney(b, 0.55, -0.6, h, h + rh + 0.4)
    return M


def build_house_b():
    """Wide side-gable cottage, pale blue, slate roof with a dormer. glow_0/glow_1 ground
    windows, glow_2 dormer."""
    M = Model("house_b")
    w, d, h = 3.1, 2.6, 2.5
    walls, roof = house_base(M, w, d, h, "#9fb4bd", SLATE)
    rh = gable_side(M, walls, roof, w, d, h, 40)
    b = M.body
    fy = d / 2
    door(M, b, 0.0, fy)
    glass = [M.part(f"glow_{i}") for i in range(3)]
    window(M, b, glass[0], -0.95, 0.9, 0.62, 0.8, fy)
    window(M, b, glass[1], 0.95, 0.9, 0.62, 0.8, fy)
    # dormer on the front slope
    dz = h + 0.15
    dw, dd, dh = 0.9, 1.0, 0.75
    dy = fy - 0.35
    walls.extrude_y([(-dw / 2, dz), (dw / 2, dz), (dw / 2, dz + dh), (0, dz + dh + 0.35), (-dw / 2, dz + dh)],
                    dy - dd, dy)
    for sx in (-1, 1):
        a = (sx * (dw / 2 + 0.12), dz + dh - 0.08)
        bpt = (0.0, dz + dh + 0.37)
        if sx < 0:
            roof.slab(a, bpt, dy - dd, dy + 0.12, 0.09)
        else:
            roof.slab(bpt, a, dy - dd, dy + 0.12, 0.09)
    window(M, b, glass[2], 0.0, dz + 0.12, 0.44, 0.5, dy)
    chimney(b, -1.1, -0.3, h, h + rh + 0.45, size=0.4)
    chimney(b, 1.15, 0.2, h, h + rh + 0.3, size=0.32)
    return M


def build_house_c():
    """Brick house with a stepped (Dutch) gable to the front. glow_0 ground, glow_1/2 first
    floor, glow_3 the round attic window."""
    M = Model("house_c")
    w, d, h = 2.6, 2.8, 3.3
    walls, roof = house_base(M, w, d, h, "#b06a4e", "#5a3a32", trim_col="#e0d6c2")
    rh = gable_front(M, walls, roof, w, d - 0.3, h, 55)
    b = M.body
    fy = d / 2
    # front wall slab with the stepped gable outline, standing proud of the roof
    steps = 4
    poly = [(-w / 2, 0.3), (w / 2, 0.3), (w / 2, h)]
    for k in range(steps):
        x = w / 2 - (k + 1) * (w / 2) / (steps + 0.5)
        z = h + (k + 1) * (rh + 0.3) / steps
        poly += [(x + (w / 2) / (steps + 0.5), z), (x, z)]
    poly = poly[:-1]
    top = poly[-1][1]
    right = poly[2:]
    left = [(-x, z) for x, z in reversed(right)]
    walls.extrude_y(poly[:2] + right + left, fy - 0.3, fy)
    for x, z in right[1::2]:
        b.boxz((0.3, 0.34, 0.06), (x - 0.1, fy - 0.15, z), mat="trim")
        b.boxz((0.3, 0.34, 0.06), (-(x - 0.1), fy - 0.15, z), mat="trim")
    b.boxz((0.5, 0.34, 0.08), (0, fy - 0.15, top), mat="trim")
    door(M, b, 0.6, fy)
    glass = [M.part(f"glow_{i}") for i in range(4)]
    window(M, b, glass[0], -0.5, 0.8, 0.62, 0.85, fy)
    window(M, b, glass[1], -0.55, 2.05, 0.5, 0.8, fy)
    window(M, b, glass[2], 0.55, 2.05, 0.5, 0.8, fy)
    # round window
    glass[3].cyl(0.22, 0.04, loc=(0, fy - 0.01, h + 0.55), rot=(90, 0, 0), mat="glass", segs=12)
    b.torus(0.24, 0.04, loc=(0, fy + 0.02, h + 0.55), rot=(90, 0, 0), mat="trim", segs=12, tube=4)
    b.boxz((0.03, 0.04, 0.44), (0, fy + 0.02, h + 0.33), mat="trim")
    chimney(b, -0.5, -0.9, h, h + rh + 0.2, mat="walls")
    return M


def build_house_d():
    """Timber-framed side-gable house with a jettied upper floor. glow_0/glow_1 ground,
    glow_2/glow_3 upper floor."""
    M = Model("house_d")
    w, d, h1, h = 2.9, 2.5, 1.75, 3.2
    M.mat("walls", "#e2d4b4", rough=0.92)
    M.mat("roof", "#6e4a3a", rough=0.8)
    M.mat("trim", "#3a2a20", rough=0.8)
    M.glass_mat()
    walls, roof = M.part("walls"), M.part("roof")
    b = M.body
    b.boxz((w + 0.08, d + 0.08, 0.3), (0, 0, 0), mat="trim")
    walls.boxz((w, d, h1 - 0.3), (0, 0, 0.3))
    jet = 0.25
    walls.extrude_x([(-d / 2, h1), (d / 2 + jet, h1), (d / 2 + jet, h), (0, h + 1.1), (-d / 2, h)], -w / 2, w / 2)
    # roof over the jettied section
    pitch = math.degrees(math.atan2(1.1, d / 2 + jet))
    c, s = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    for sy, half in ((-1, d / 2), (1, d / 2 + jet)):
        pitch_s = math.atan2(1.1, half)
        a = (sy * (half + 0.2 * math.cos(pitch_s)), h - 0.2 * math.sin(pitch_s))
        bpt = (0.0, h + 1.1)
        if sy < 0:
            roof.slab(a, bpt, -w / 2 - 0.15, w / 2 + 0.15, 0.12, axis="x")
        else:
            roof.slab(bpt, a, -w / 2 - 0.15, w / 2 + 0.15, 0.12, axis="x")
    roof.box((w + 0.3, 0.14, 0.1), loc=(0, 0, h + 1.1 + 0.11), mat="roof")
    fy, uy = d / 2, d / 2 + jet
    # timber frame on the front
    b.boxz((w + 0.04, 0.06, 0.14), (0, fy + 0.02, h1 - 0.14), mat="trim")
    b.boxz((w + 0.04, 0.06, 0.12), (0, uy + 0.02, h1), mat="trim")
    b.boxz((w + 0.04, 0.06, 0.12), (0, uy + 0.02, h - 0.12), mat="trim")
    for x in (-w / 2 + 0.04, -0.3, 0.3, w / 2 - 0.04):
        b.boxz((0.1, 0.06, h - h1), (x, uy + 0.02, h1), mat="trim")
    for x in (-w / 2 + 0.04, w / 2 - 0.04):
        b.boxz((0.1, 0.06, h1 - 0.3), (x, fy + 0.02, 0.3), mat="trim")
    for x0, x1 in ((-0.3, -w / 2 + 0.05), (0.3, w / 2 - 0.05)):
        b.limb((x0, uy + 0.04, h1 + 0.1), (x1, uy + 0.04, h - 0.15), 0.04, mat="trim", segs=4)
    for x in (-1.1, -0.5, 0.5, 1.1):  # jetty brackets
        b.limb((x, fy, h1 - 0.45), (x, uy - 0.02, h1 - 0.02), 0.04, mat="trim", segs=4)
    door(M, b, 0.95, fy, h=1.3)
    glass = [M.part(f"glow_{i}") for i in range(4)]
    window(M, b, glass[0], -0.75, 0.75, 0.7, 0.7, fy)
    window(M, b, glass[1], 0.05, 0.75, 0.42, 0.7, fy)
    window(M, b, glass[2], -0.9, h1 + 0.35, 0.6, 0.72, uy)
    window(M, b, glass[3], 0.9, h1 + 0.35, 0.6, 0.72, uy)
    chimney(b, 0.9, -0.4, h, h + 1.25, size=0.38)
    return M


def build_boat():
    """Small fishing boat, 3.4 m, bow toward the front. Origin at the waterline, centre.
    Part "hull" can be tinted per instance."""
    M = Model("boat")
    M.mat("paint", HULL, rough=0.6)
    M.mat("rim", HULL_RIM, rough=0.6)
    M.mat("wood", WOOD, rough=0.8)
    M.mat("sail", SAIL, rough=0.9)
    hull = M.part("hull")
    b = M.body
    # sections along Y: (y, half-beam, gunwale z, keel z)
    secs = [(-1.6, 0.52, 0.42, -0.12), (-1.1, 0.66, 0.38, -0.24), (-0.4, 0.74, 0.36, -0.3), (0.3, 0.72, 0.37, -0.3),
            (0.9, 0.6, 0.42, -0.26), (1.4, 0.36, 0.5, -0.18), (1.72, 0.04, 0.6, -0.02)]
    outer, inner = [], []
    for y, hb, g, k in secs:
        o = [(-hb, y, g), (-hb * 0.92, y, (g + k) * 0.35), (-hb * 0.45, y, k * 0.9), (0, y, k),
             (hb * 0.45, y, k * 0.9), (hb * 0.92, y, (g + k) * 0.35), (hb, y, g)]
        t = 0.06
        ih = max(hb - t, 0.01)
        fl = k + 0.12
        i = [(-ih, y, g), (-ih * 0.9, y, max((g + k) * 0.35, fl)), (-ih * 0.4, y, fl), (0, y, fl),
             (ih * 0.4, y, fl), (ih * 0.9, y, max((g + k) * 0.35, fl)), (ih, y, g)]
        outer.append(o)
        inner.append(i)
    n = len(outer[0])
    pts, faces = [], []

    def idx(s, k, inn):
        return (s * 2 + (1 if inn else 0)) * n + k

    for s in range(len(secs)):
        pts += outer[s] + inner[s]
    for s in range(len(secs) - 1):
        for k in range(n - 1):
            faces.append((idx(s, k, 0), idx(s + 1, k, 0), idx(s + 1, k + 1, 0), idx(s, k + 1, 0)))
            faces.append((idx(s, k, 1), idx(s, k + 1, 1), idx(s + 1, k + 1, 1), idx(s + 1, k, 1)))
        faces.append((idx(s, 0, 0), idx(s, 0, 1), idx(s + 1, 0, 1), idx(s + 1, 0, 0)))
        faces.append((idx(s, n - 1, 0), idx(s + 1, n - 1, 0), idx(s + 1, n - 1, 1), idx(s, n - 1, 1)))
    for s in (0, len(secs) - 1):
        ring = [idx(s, k, 0) for k in range(n)] + [idx(s, k, 1) for k in reversed(range(n))]
        faces.append(tuple(ring))
    hull.poly(pts, faces, "paint")
    # rim strake and stem
    for s in range(len(secs) - 1):
        for side in (0, n - 1):
            p0, p1 = Vector(outer[s][side]), Vector(outer[s + 1][side])
            b.limb(p0 + Vector((0, 0, 0.01)), p1 + Vector((0, 0, 0.01)), 0.045, mat="rim", segs=4)
    b.limb((0, 1.72, 0.62), (0, 1.62, -0.1), 0.04, mat="rim", segs=4)
    # floorboards, thwarts, mast, boom, furled sail, oars
    b.boxz((0.8, 2.4, 0.03), (0, -0.1, -0.2), mat="wood")
    for y in (-0.9, 0.45):
        b.boxz((1.3, 0.22, 0.05), (0, y, 0.2), mat="wood")
    b.boxz((0.9, 0.3, 0.05), (0, -1.45, 0.3), mat="wood")
    b.limb((0, 0.45, -0.18), (0, 0.45, 2.6), 0.045, 0.03, mat="wood", segs=6)
    b.limb((0, 0.45, 0.75), (0, -1.5, 0.85), 0.03, mat="wood", segs=5)
    for i in range(5):
        t = i / 4
        y = 0.4 - 1.8 * t
        b.sphere(0.12 - 0.03 * t, loc=(0.0, y, 0.84 + 0.05 * t), mat="sail", segs=6, rings=4,
                 scale=(1, 2.0, 1), smooth=True)
    b.limb((0, 0.45, 2.55), (0, -1.5, 0.88), 0.008, mat="wood", segs=3)
    for sx in (-1, 1):
        b.limb((sx * 0.25, -0.5, 0.28), (sx * 0.55, 0.9, 0.42), 0.025, mat="wood", segs=4)
        b.box((0.03, 0.38, 0.12), loc=(sx * 0.57, 1.0, 0.43), rot=(0, 0, -sx * 12), mat="wood")
    # a coil of rope and a net bundle at the stern
    b.torus(0.16, 0.035, loc=(0.25, -1.2, -0.1), mat="sail", segs=10, tube=4)
    b.blob(0.22, loc=(-0.2, -1.1, 0.0), mat="rim", subdiv=1, scale=(1.1, 1.0, 0.55), noise=0.15)
    return M


def build_buoy():
    """A channel buoy, 1.5 m: a red and white float with an iron cage on top. Origin at the
    waterline (it sits 0.35 m deep)."""
    M = Model("buoy")
    M.mat("red", "#b8402e", rough=0.6)
    M.mat("white", WHITE, rough=0.7)
    M.mat("iron", IRON, rough=0.55, metal=0.5)
    b = M.body
    b.lathe([(0.0, -0.35), (0.3, -0.3), (0.45, -0.1), (0.48, 0.1), (0.42, 0.25)], mat="red", segs=12,
            smooth=True, cap_top=False)
    b.lathe([(0.42, 0.25), (0.3, 0.42), (0.0, 0.46)], mat="white", segs=12, smooth=True, cap_bottom=False)
    b.torus(0.48, 0.04, loc=(0, 0, 0.1), mat="iron", segs=14, tube=4)
    for k in range(3):
        a = k * 2 * math.pi / 3
        b.limb((0.22 * math.cos(a), 0.22 * math.sin(a), 0.38), (0.08 * math.cos(a), 0.08 * math.sin(a), 1.1), 0.025,
               mat="iron", segs=4)
    b.torus(0.15, 0.02, loc=(0, 0, 0.75), mat="iron", segs=10, tube=4)
    b.cyl(0.1, 0.12, loc=(0, 0, 1.15), mat="red", segs=8)
    b.lathe([(0.12, 1.21), (0.0, 1.38)], mat="iron", segs=8)
    return M


def build_crate():
    """A 0.62 m slatted fish crate."""
    M = Model("crate")
    M.mat("wood", "#9a7048", rough=0.85)
    M.mat("dark", WOOD_DARK, rough=0.9)
    b = M.body
    s = 0.62
    b.boxz((s - 0.06, s - 0.06, s - 0.04), (0, 0, 0.02), mat="dark")
    for k in range(3):
        z = 0.03 + k * (s - 0.06) / 3
        hh = (s - 0.06) / 3 - 0.03
        for rot in (0, 90):
            for side in (-1, 1):
                if rot == 0:
                    b.boxz((s - 0.04, 0.03, hh), (0, side * (s / 2 - 0.03), z), mat="wood", jitter=0.004)
                else:
                    b.boxz((0.03, s - 0.04, hh), (side * (s / 2 - 0.03), 0, z), mat="wood", jitter=0.004)
    for cx in (-1, 1):
        for cy in (-1, 1):
            b.boxz((0.07, 0.07, s), (cx * (s / 2 - 0.035), cy * (s / 2 - 0.035), 0), mat="dark")
    for k in range(4):
        b.boxz((0.13, s - 0.04, 0.025), (-s / 2 + 0.1 + k * 0.14, 0, s - 0.025), mat="wood", jitter=0.003)
    return M


def build_barrel():
    """A 0.9 m barrel with iron hoops."""
    M = Model("barrel")
    M.mat("wood", "#8a6038", rough=0.85)
    M.mat("iron", IRON, rough=0.6, metal=0.5)
    b = M.body
    prof = [(0.26, 0.0), (0.31, 0.2), (0.33, 0.45), (0.31, 0.7), (0.26, 0.9)]
    b.lathe(prof, mat="wood", segs=14, smooth=True)
    for z, r in ((0.08, 0.28), (0.24, 0.315), (0.66, 0.315), (0.82, 0.28)):
        b.cyl(r + 0.012, 0.045, loc=(0, 0, z), mat="iron", segs=14)
    b.cyl(0.23, 0.02, loc=(0, 0, 0.9), mat="iron", segs=14)
    return M


def build_rope_coil():
    """A coil of mooring rope, 0.7 m across."""
    M = Model("rope_coil")
    M.mat("rope", ROPE, rough=0.95)
    b = M.body
    for k in range(4):
        b.torus(0.28 - k * 0.035, 0.04, loc=(0, 0, 0.04 + k * 0.06), mat="rope", segs=14, tube=5, smooth=True)
    b.limb((0.25, 0.0, 0.25), (0.55, 0.15, 0.04), 0.04, mat="rope", segs=5)
    return M


def build_rock_outcrop():
    """The lighthouse's rock: ~7 x 7 m, flat top at y 1.6 for the lighthouse (r 1.6 m around
    the origin); reaches 0.6 m under the water. Mossy faces point up."""
    M = Model("rock_outcrop")
    M.mat("rock", ROCK, rough=0.95)
    M.mat("moss", MOSS, rough=1.0)
    b = M.body
    b.blob(3.1, loc=(0, 0, -0.6), subdiv=2, scale=(1.0, 1.05, 0.75), noise=0.12, mat="rock", flatten_above=1.6)
    b.blob(1.8, loc=(1.9, 2.0, -0.6), subdiv=2, scale=(1.2, 0.9, 0.6), noise=0.18, mat="rock")
    b.blob(1.5, loc=(-2.2, 1.6, -0.6), subdiv=2, scale=(1.0, 1.1, 0.55), noise=0.2, mat="rock")
    b.blob(1.2, loc=(2.6, -1.4, -0.5), subdiv=1, scale=(1.0, 1.0, 0.8), noise=0.2, mat="rock")
    b.blob(0.6, loc=(0.8, 3.6, -0.2), subdiv=1, scale=(1.0, 1.0, 0.7), noise=0.25, mat="rock")
    b.blob(0.45, loc=(-1.0, 3.3, -0.2), subdiv=1, scale=(1.0, 1.0, 0.8), noise=0.25, mat="rock")
    # moss on faces that point up
    moss = b._slot("moss")
    b.bm.normal_update()
    for f in b.bm.faces:
        if f.normal.z > 0.8 and f.calc_center_median().z > 0.6:
            f.material_index = moss
    # stone steps up the front
    for k in range(4):
        b.boxz((0.9, 0.45, 0.4), (0.0, 2.7 - k * 0.42, -0.3 + k * 0.42), mat="rock", jitter=0.02)
    return M


def build_hill():
    """Backdrop hill behind the town: 44 m wide, 14 m deep. Its front (low) edge sits at
    y 0.9 (the quay top); it rises to ~7 m at the back. A flat terrace for the star kiln is
    at model (x, z) = (7, 9.5) in glTF axes (Blender (7, -9.5)), height 6.0 (with the game's
    180 degree turn: 7 m to the left of the hill's origin, 9.5 m behind its front edge).
    Pines grow on it (part of this model)."""
    M = Model("hill")
    M.mat("grass", GRASS, rough=1.0)
    M.mat("rock", ROCK, rough=0.95)
    M.mat("needles", PINE, rough=1.0)
    M.mat("bark", BARK, rough=1.0)
    b = M.body
    rnd = M.rnd
    W, D = 44.0, 14.0
    nx, ny = 22, 8
    terrace = Vector((7.0, -9.5))
    TERRACE_H = 6.0  # a knoll, so the kiln shows over the roofs

    def height(x, y):
        t = -y / D  # 0 at the front, 1 at the back
        h = 0.9 + 6.2 * (t ** 1.2)
        h += 1.2 * math.sin(x * 0.35) * t + 0.8 * math.sin(x * 0.17 + 1.3) * t
        dist = (Vector((x, y)) - terrace).length
        if dist < 2.4:
            h = TERRACE_H
        elif dist < 5.0:
            k = (dist - 2.4) / 2.6
            h = TERRACE_H + (h - TERRACE_H) * k * k * (3 - 2 * k)
        return h

    grid = []
    for j in range(ny + 1):
        row = []
        for i in range(nx + 1):
            x = -W / 2 + W * i / nx + (rnd.uniform(-0.6, 0.6) if 0 < i < nx else 0)
            y = -D * j / ny + (rnd.uniform(-0.4, 0.4) if 0 < j < ny else 0)
            z = height(x, y) + (rnd.uniform(-0.25, 0.25) if j > 0 else 0)
            if j == 0:
                z = 0.9
            row.append((x, y, z))
        grid.append(row)
    pts = [p for row in grid for p in row]
    faces = []
    for j in range(ny):
        for i in range(nx):
            a = j * (nx + 1) + i
            faces.append((a, a + nx + 2, a + 1))
            faces.append((a, a + nx + 1, a + nx + 2))
    # skirt down to y 0 along the front so no gap shows
    base = len(pts)
    pts += [(x, y, 0.0) for (x, y, z) in grid[0]]
    for i in range(nx):
        faces.append((base + i, i, i + 1, base + i + 1))
    b.poly(pts, faces, "grass")
    b.bm.normal_update()
    rock = b._slot("rock")
    for f in b.bm.faces:
        if f.normal.z < 0.8:
            f.material_index = rock
    # a few boulders
    for k in range(8):
        x = rnd.uniform(-20, 20)
        y = rnd.uniform(-12, -2)
        b.blob(rnd.uniform(0.4, 0.9), loc=(x, y, height(x, y) - 0.1), subdiv=1, scale=(1.3, 1.0, 0.7),
               noise=0.2, mat="rock")
    # pines, mostly toward the back and in small groups; none on the terrace
    placed = 0
    while placed < 26:
        x = rnd.uniform(-21, 21)
        y = rnd.uniform(-13.2, -3.5)
        if (Vector((x, y)) - terrace).length < 5.5:
            continue
        if y > -6 and rnd.random() < 0.7:
            continue
        pine(b, (x, y, height(x, y) - 0.15), rnd.uniform(0.75, 1.35), rnd)
        placed += 1
    return M


def pine(part, loc, s, rnd):
    x, y, z = loc
    part.cyl(0.1 * s, 0.9 * s, loc=(x, y, z + 0.45 * s), mat="bark", segs=5, r2=0.08 * s)
    ph = rnd.random()
    for k, (r, z0, z1) in enumerate(((1.0, 0.6, 1.9), (0.8, 1.4, 2.7), (0.55, 2.2, 3.6))):
        part.lathe([(r * s, z0 * s), (r * 0.75 * s, (z0 + 0.15) * s), (0.0, z1 * s)], loc=(x, y, z),
                   mat="needles", segs=6, jitter=0.05 * s, phase=k * 0.3 + ph)


def build_pine():
    """A low-poly pine, ~3.6 m."""
    M = Model("pine")
    M.mat("needles", PINE, rough=1.0)
    M.mat("bark", BARK, rough=1.0)
    b = M.body
    pine(b, (0, 0, 0), 1.0, M.rnd)
    return M


BUILDERS = {
    "match_pot": build_match_pot,
    "candle_shelf": build_candle_shelf,
    "oil_lamp": build_oil_lamp,
    "street_lamp": build_street_lamp,
    "lantern_string": build_lantern_string,
    "beacon": build_beacon,
    "lighthouse": build_lighthouse,
    "star_kiln": build_star_kiln,
    "star": build_star,
    "quay": build_quay,
    "quay_steps": build_quay_steps,
    "pier": build_pier,
    "house_a": build_house_a,
    "house_b": build_house_b,
    "house_c": build_house_c,
    "house_d": build_house_d,
    "boat": build_boat,
    "buoy": build_buoy,
    "crate": build_crate,
    "barrel": build_barrel,
    "rope_coil": build_rope_coil,
    "rock_outcrop": build_rock_outcrop,
    "hill": build_hill,
    "pine": build_pine,
}

# --------------------------------------------------------------------------
# verification
# --------------------------------------------------------------------------


def glb_json(path):
    with open(path, "rb") as fh:
        data = fh.read()
    n = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + n])


def verify(outdir, names):
    bad = 0
    total_kb = 0.0
    for name in names:
        path = os.path.join(outdir, name + ".glb")
        reset_scene()
        bpy.ops.import_scene.gltf(filepath=path)
        lo, hi = [1e9] * 3, [-1e9] * 3
        tris = 0
        nodes = []
        dg = bpy.context.evaluated_depsgraph_get()
        for ob in bpy.context.scene.objects:
            if ob.type != "MESH":
                continue
            me = ob.evaluated_get(dg).to_mesh()
            me.calc_loop_triangles()
            tris += len(me.loop_triangles)
            for v in me.vertices:
                w = ob.matrix_world @ v.co
                g = (w.x, w.z, -w.y)
                for i in range(3):
                    lo[i] = min(lo[i], g[i])
                    hi[i] = max(hi[i], g[i])
            nodes.append(ob.name)
        j = glb_json(path)
        mats = []
        for m in j.get("materials", []):
            s = m["name"]
            if any(m.get("emissiveFactor", [0, 0, 0])):
                s += "[EMIT]"
            mats.append(s)
        size = [hi[i] - lo[i] for i in range(3)]
        status = "ok"
        if tris > 5000:
            status = "TOO MANY TRIS"
            bad += 1
        kb = os.path.getsize(path) / 1024
        total_kb += kb
        print(f"{name:15s} {kb:6.1f} KB {tris:5d} tris  size {size[0]:.2f} x {size[1]:.2f} x {size[2]:.2f}"
              f"  min ({lo[0]:.2f},{lo[1]:.2f},{lo[2]:.2f}) max ({hi[0]:.2f},{hi[1]:.2f},{hi[2]:.2f})  {status}")
        print(f"{'':15s} nodes: {', '.join(nodes)}")
        print(f"{'':15s} materials: {', '.join(mats)}")
    print(f"\n{len(names)} models checked, {total_kb:.0f} KB, {bad} problems")
    return bad


# --------------------------------------------------------------------------
# preview contact sheet (Cycles on the CPU: no GPU / EGL needed)
# --------------------------------------------------------------------------


def render_row(outdir, names, png, spacing, res, samples):
    reset_scene()
    sc = bpy.context.scene
    x = 0.0
    height = 0.0
    for n in names:
        before = set(sc.objects)
        bpy.ops.import_scene.gltf(filepath=os.path.join(outdir, n + ".glb"))
        new = [o for o in sc.objects if o not in before]
        pts = [c.matrix_world @ v.co for c in new if c.type == "MESH" for v in c.data.vertices]
        mnx, mxx = min(p.x for p in pts), max(p.x for p in pts)
        mnz, mxz = min(p.z for p in pts), max(p.z for p in pts)
        for o in new:
            if o.parent is None:
                o.location.x += x - mnx
                o.location.z -= mnz
        height = max(height, mxz - mnz)
        x += (mxx - mnx) + spacing
    span = x - spacing
    for o in sc.objects:
        if o.parent is None:
            o.location.x -= span / 2
    world = bpy.data.worlds.new("w")
    sc.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.02, 0.025, 0.05, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 1.0
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    cam.data.type = "ORTHO"
    aspect = res[0] / res[1]
    cam.data.ortho_scale = max(span * 1.06, height * 1.3 * aspect)
    target = Vector((0, 0, height * 0.48))
    cam.location = target + Vector((0.35, 1.0, 0.35)).normalized() * 60.0
    cam.data.clip_end = 200.0
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.camera = cam
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 2.2
    sun.data.color = (0.75, 0.82, 1.0)
    sun.rotation_euler = (math.radians(50), 0, math.radians(150))
    sc.collection.objects.link(sun)
    fill = bpy.data.objects.new("fill", bpy.data.lights.new("fill", "SUN"))
    fill.data.energy = 0.8
    fill.data.color = (1.0, 0.8, 0.6)
    fill.rotation_euler = (math.radians(60), 0, math.radians(-40))
    sc.collection.objects.link(fill)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.filepath = png
    sc.render.image_settings.file_format = "PNG"
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True  # OIDN (bundled with bpy): a clean, small PNG
    sc.view_settings.view_transform = "Standard"
    bpy.ops.render.render(write_still=True)


SHEET = [
    (["street_lamp", "beacon", "lighthouse", "star_kiln"], 0.8, (1800, 520)),
    (["match_pot", "candle_shelf", "oil_lamp", "lantern_string", "star", "crate", "barrel", "rope_coil"], 0.25,
     (1800, 300)),
    (["house_a", "house_b", "house_c", "house_d", "boat", "buoy", "pine"], 0.4, (1800, 420)),
    (["quay", "quay_steps", "pier", "rock_outcrop"], 0.8, (1800, 380)),
    (["hill"], 0.5, (1800, 300)),
]


def preview(outdir, png, samples=16):
    import numpy as np
    tmp = png + ".tmp"
    os.makedirs(tmp, exist_ok=True)
    files = []
    for i, (names, sp, res) in enumerate(SHEET):
        f = os.path.join(tmp, f"row{i}.png")
        render_row(outdir, list(reversed(names)), f, sp, res, samples)
        files.append(f)
    imgs = [bpy.data.images.load(f) for f in files]
    w = max(im.size[0] for im in imgs)
    h = sum(im.size[1] for im in imgs)
    out = np.zeros((h, w, 4), dtype=np.float32)
    y = 0
    for im in reversed(imgs):  # Blender images are stored bottom-up
        a = np.array(im.pixels[:], dtype=np.float32).reshape(im.size[1], im.size[0], 4)
        out[y:y + im.size[1], :im.size[0]] = a
        y += im.size[1]
    sheet = bpy.data.images.new("sheet", w, h, alpha=True)
    sheet.pixels = out.ravel()
    sheet.filepath_raw = png
    sheet.file_format = "PNG"
    sheet.save()
    for f in files:
        os.remove(f)
    os.rmdir(tmp)
    print("wrote", png)


def main(argv):
    if argv and argv[0] == "--verify":
        outdir = argv[1]
        names = sorted(n[:-4] for n in os.listdir(outdir) if n.endswith(".glb"))
        sys.exit(1 if verify(outdir, names) else 0)
    if argv and argv[0] == "--preview":
        preview(argv[1], argv[2], int(argv[3]) if len(argv) > 3 else 16)
        return
    if not argv:
        print(__doc__)
        sys.exit(2)
    outdir = argv[0]
    names = list(BUILDERS)
    if "--only" in argv:
        names = argv[argv.index("--only") + 1].split(",")
    os.makedirs(outdir, exist_ok=True)
    for n in names:
        BUILDERS[n]().export(outdir)
        print("exported", n)
    sys.exit(1 if verify(outdir, names) else 0)


if __name__ == "__main__":
    main(sys.argv[1:])
