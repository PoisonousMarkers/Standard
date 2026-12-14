#!/usr/bin/env python3
"""RELIEF: builds every low-poly model from scratch with Blender's Python API
(the PyPI `bpy` module) and exports each one as binary glTF.

    python make_models.py <outdir>                  build + export + verify
    python make_models.py <outdir> --only wick,bed  build a subset
    python make_models.py --verify <outdir>         re-import and report only
    python make_models.py --preview <outdir> <png>  render a contact sheet

Conventions (engine / glTF axes): metres, +Y up, every model faces -Z, +X is
the model's right. The origin is the floor contact point (base centre), except
where a model notes otherwise (tallow_arm: shoulder pivot; hatch: hinge line;
coat: wall peg; bell: rope attachment; cask_lid: its own base).

Blender works Z-up; the exporter's +Y-up conversion maps Blender (x, y, z) to
glTF (x, z, -y). So everything here is modelled in Blender axes with the front
at Blender +Y (which becomes glTF -Z) and Blender -Y as the back (glTF +Z).

Colours are written as sRGB hex (as in design.md) and converted to linear for
Blender; glTF colour factors are linear and the engine converts them back.
"""
import math
import os
import random
import struct
import json
import subprocess
import sys

import bpy
import bmesh
from mathutils import Matrix, Vector, Euler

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


def make_material(name, color, emit=None, emit_strength=1.0, alpha=None, rough=0.95):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes["Principled BSDF"]
    bsdf.inputs["Base Color"].default_value = (*hex_rgb(color), 1.0)
    bsdf.inputs["Metallic"].default_value = 0.0
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Specular IOR Level"].default_value = 0.2
    if emit:
        bsdf.inputs["Emission Color"].default_value = (*hex_rgb(emit), 1.0)
        bsdf.inputs["Emission Strength"].default_value = emit_strength
    if alpha is not None:
        bsdf.inputs["Alpha"].default_value = alpha
        m.surface_render_method = "BLENDED"
        try:
            m.blend_method = "BLEND"
        except Exception:
            pass
    m.diffuse_color = (*hex_rgb(color), 1.0 if alpha is None else alpha)
    return m


def T(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """Matrix from location, XYZ Euler rotation in degrees and scale."""
    r = Euler(tuple(math.radians(a) for a in rot), "XYZ").to_matrix().to_4x4()
    s = Matrix.Diagonal((*scale, 1.0))
    return Matrix.Translation(loc) @ r @ s


class Part:
    """One output object: a bmesh into which primitives are appended."""

    def __init__(self, model, name, origin=(0, 0, 0)):
        self.model = model
        self.name = name
        self.origin = Vector(origin)
        self.bm = bmesh.new()
        self.mats = []  # material objects, index = material slot

    def _slot(self, mat):
        m = self.model.mats[mat]
        if m not in self.mats:
            self.mats.append(m)
        return self.mats.index(m)

    def _finish(self, verts, mat, smooth=False, jitter=0.0):
        verts = list(verts)
        if self.origin.length:
            for v in verts:
                v.co -= self.origin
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

    # ---- primitives (all coordinates are Blender model space) ----------

    def box(self, size, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), smooth=False, jitter=0.0):
        r = bmesh.ops.create_cube(self.bm, size=1.0,
                                  matrix=T(loc, rot, size))
        return self._finish(r["verts"], mat, smooth, jitter)

    def frustum(self, bot, top, z0, z1, loc=(0, 0), mat="body", top_off=(0, 0),
                rot=(0, 0, 0), pivot=None, jitter=0.0, smooth=False):
        """Tapered box: bottom rect bot=(w,d) at z0, top rect top=(w,d) at z1,
        centred on loc=(x,y); top_off shifts the top rect. Optional rotation
        about pivot (defaults to the bottom centre)."""
        x, y = loc
        bw, bd = bot[0] / 2, bot[1] / 2
        tw, td = top[0] / 2, top[1] / 2
        ox, oy = top_off
        pts = [(x - bw, y - bd, z0), (x + bw, y - bd, z0), (x + bw, y + bd, z0), (x - bw, y + bd, z0),
               (x + ox - tw, y + oy - td, z1), (x + ox + tw, y + oy - td, z1),
               (x + ox + tw, y + oy + td, z1), (x + ox - tw, y + oy + td, z1)]
        m = Matrix.Identity(4)
        if any(rot):
            p = Vector(pivot if pivot else (x, y, z0))
            m = Matrix.Translation(p) @ T(rot=rot) @ Matrix.Translation(-p)
        vs = [self.bm.verts.new(m @ Vector(p)) for p in pts]
        for f in ((0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)):
            self.bm.faces.new([vs[i] for i in f])
        return self._finish(vs, mat, smooth, jitter)

    def cyl(self, r, depth, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), segs=8, r2=None,
            scale=(1, 1, 1), smooth=False, cap=True, jitter=0.0):
        r = bmesh.ops.create_cone(self.bm, cap_ends=cap, cap_tris=False, segments=segs,
                                  radius1=r, radius2=r if r2 is None else r2, depth=depth,
                                  matrix=T(loc, rot, scale))
        return self._finish(r["verts"], mat, smooth, jitter)

    def limb(self, p0, p1, r0, r1=None, mat="body", segs=6, smooth=False, spin=0.0, jitter=0.0):
        """Tapered prism from point p0 (radius r0) to p1 (radius r1)."""
        p0, p1 = Vector(p0), Vector(p1)
        d = p1 - p0
        q = Vector((0, 0, 1)).rotation_difference(d.normalized())
        m = Matrix.Translation((p0 + p1) / 2) @ q.to_matrix().to_4x4() @ T(rot=(0, 0, spin))
        r = bmesh.ops.create_cone(self.bm, cap_ends=True, cap_tris=False, segments=segs,
                                  radius1=r0, radius2=r0 if r1 is None else r1,
                                  depth=d.length, matrix=m)
        return self._finish(r["verts"], mat, smooth, jitter)

    def sphere(self, r, loc=(0, 0, 0), mat="body", segs=12, rings=8, scale=(1, 1, 1),
               rot=(0, 0, 0), smooth=True, jitter=0.0):
        res = bmesh.ops.create_uvsphere(self.bm, u_segments=segs, v_segments=rings, radius=r,
                                        matrix=T(loc, rot, scale))
        return self._finish(res["verts"], mat, smooth, jitter)

    def lathe(self, profile, loc=(0, 0, 0), mat="body", segs=12, rot=(0, 0, 0),
              cap_bottom=True, cap_top=True, smooth=False, jitter=0.0):
        """Revolve a list of (radius, z) about the local Z axis."""
        m = T(loc, rot)
        rings = []
        for rad, z in profile:
            ring = []
            for i in range(segs):
                a = 2 * math.pi * i / segs
                ring.append(self.bm.verts.new(m @ Vector((rad * math.cos(a), rad * math.sin(a), z))))
            rings.append(ring)
        for a, b in zip(rings, rings[1:]):
            for i in range(segs):
                j = (i + 1) % segs
                self.bm.faces.new((a[i], a[j], b[j], b[i]))
        if cap_bottom:
            self.bm.faces.new(list(reversed(rings[0])))
        if cap_top:
            self.bm.faces.new(rings[-1])
        return self._finish([v for r in rings for v in r], mat, smooth, jitter)

    def torus(self, R, r, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), segs=12, tube=4,
              arc=360.0, smooth=False):
        """Ring in the local XY plane (or a partial arc, open ends capped)."""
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

    def blob(self, r, loc=(0, 0, 0), mat="body", subdiv=2, scale=(1, 1, 1), bumps=(), smooth=False,
             noise=0.0):
        """Icosphere pushed out/in by a few gaussian bumps plus random noise."""
        res = bmesh.ops.create_icosphere(self.bm, subdivisions=subdiv, radius=1.0)
        rnd = self.model.rnd
        for v in res["verts"]:
            n = v.co.normalized()
            k = 1.0 + rnd.uniform(-noise, noise)
            for (d, amp, width) in bumps:
                dd = (n - Vector(d).normalized()).length
                k += amp * math.exp(-(dd / width) ** 2)
            v.co = T(loc, (0, 0, 0), scale) @ (n * r * k)
        return self._finish(res["verts"], mat, smooth)

    def to_object(self, parent=None):
        me = bpy.data.meshes.new(self.name)
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        for v in self.bm.verts:              # jitter must not push anything below the floor
            if -0.012 < v.co.z + self.origin.z < 0.0:
                v.co.z = -self.origin.z
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.mats:
            me.materials.append(m)
        ob = bpy.data.objects.new(self.name, me)
        ob.location = self.origin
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

    def part(self, name, origin=(0, 0, 0)):
        p = Part(self, name, origin)
        self.parts.append(p)
        return p

    def export(self, outdir):
        root = self.parts[0].to_object()
        for p in self.parts[1:]:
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
# characters
# --------------------------------------------------------------------------

COAT = "#2C3440"
COAT_DARK = "#222831"
WICK_SKIN = "#C8B8A0"
BRASS = "#3A3020"
GLASS = "#C8D0C8"


def build_wick(name="wick", left_arm=True):
    M = Model(name)
    M.mat("coat", COAT)
    M.mat("trousers", COAT_DARK)
    M.mat("boots", "#16181C")
    M.mat("skin", WICK_SKIN)
    M.mat("brass", BRASS)
    M.mat("glass", GLASS, alpha=0.3, rough=0.3)
    M.mat("flame", "#FFE0B0", emit="#FFE0B0")
    b = M.body
    for sx in (-1, 1):
        x = 0.1 * sx
        b.box((0.11, 0.25, 0.08), (x, 0.03, 0.04), "boots", jitter=0.004)
        b.frustum((0.12, 0.13), (0.15, 0.16), 0.08, 0.86, (x, 0.0), "trousers", jitter=0.004)
    # long coat: skirt, torso, shoulders, collar
    b.frustum((0.50, 0.33), (0.44, 0.27), 0.52, 0.96, (0, -0.005), "coat", jitter=0.006)
    b.frustum((0.44, 0.27), (0.47, 0.25), 0.96, 1.38, (0, 0), "coat", jitter=0.005)
    b.frustum((0.47, 0.25), (0.34, 0.19), 1.38, 1.44, (0, 0), "coat")
    b.frustum((0.20, 0.15), (0.17, 0.13), 1.42, 1.49, (0, -0.01), "coat")
    # coat front edge (a darker strip so it reads as a coat)
    b.box((0.025, 0.012, 0.86), (0.025, 0.142, 0.95), "trousers", rot=(2.5, 0, 0))
    # neck + faceless head
    b.cyl(0.045, 0.08, (0, 0, 1.48), "skin", segs=8)
    b.sphere(0.125, (0, 0.005, 1.605), "skin", segs=12, rings=8, scale=(0.92, 1.0, 1.16))
    # arms hang slightly forward, long pale hands
    for sx in ((-1, 1) if left_arm else (1,)):
        sh = Vector((0.275 * sx, 0.0, 1.38))
        el = Vector((0.30 * sx, 0.03, 1.07))
        wr = Vector((0.305 * sx, 0.06, 0.78))
        b.sphere(0.07, sh, "coat", segs=8, rings=5, smooth=False)
        b.limb(sh, el, 0.062, 0.055, "coat", segs=6)
        b.limb(el, wr, 0.055, 0.052, "coat", segs=6)
        b.limb(wr + Vector((0, 0, 0.02)), wr - Vector((0, -0.01, 0.17)), 0.034, 0.026, "skin",
               segs=5, spin=18)
    # chest lantern housing (frame), glass and flame are separate nodes
    cz, cy = 1.17, 0.19
    b.box((0.12, 0.12, 0.016), (0, cy, cz - 0.075), "brass")
    b.box((0.12, 0.12, 0.016), (0, cy, cz + 0.075), "brass")
    b.frustum((0.08, 0.08), (0.03, 0.03), cz + 0.083, cz + 0.105, (0, cy), "brass")
    for px in (-0.053, 0.053):
        for py in (-0.053, 0.053):
            b.box((0.012, 0.012, 0.15), (px, cy + py, cz), "brass")
    b.box((0.05, 0.06, 0.05), (0, 0.115, cz - 0.02), "brass")   # bracket into the coat
    b.limb((-0.2, 0.135, 1.36), (-0.04, cy - 0.05, cz + 0.1), 0.01, None, "brass", segs=4)
    b.limb((0.2, 0.135, 1.36), (0.04, cy - 0.05, cz + 0.1), 0.01, None, "brass", segs=4)
    g = M.part("glass", origin=(0, cy, cz))
    g.box((0.098, 0.098, 0.134), (0, cy, cz), "glass")
    f = M.part("flame", origin=(0, cy, cz - 0.01))
    f.box((0.07, 0.07, 0.07), (0, cy, cz - 0.01), "flame", rot=(0, 0, 45))
    return M


TALLOW_BODY = "#8A7E5A"
TALLOW_SKIN = "#B0A888"


def build_tallow():
    M = Model("tallow")
    M.mat("body", TALLOW_BODY)
    M.mat("skin", TALLOW_SKIN)
    M.mat("dark", "#3A3428")
    M.mat("flame", "#E0A030", emit="#E0A030")
    b = M.body
    # one tall, shapeless, slightly lopsided body
    b.frustum((0.58, 0.47), (0.54, 0.43), 0.0, 0.18, (0, 0), "body", jitter=0.01)
    b.frustum((0.54, 0.43), (0.50, 0.40), 0.18, 0.75, (0, 0), "body", top_off=(0.01, 0), jitter=0.012)
    b.frustum((0.50, 0.40), (0.47, 0.37), 0.75, 1.22, (0.01, 0), "body", top_off=(-0.015, 0.01),
              jitter=0.012)
    b.frustum((0.47, 0.37), (0.30, 0.25), 1.22, 1.40, (-0.005, 0.01), "body", jitter=0.01)
    b.frustum((0.30, 0.25), (0.16, 0.14), 1.40, 1.44, (-0.005, 0.01), "body")
    # a slumped bulge on the left side where the other arm was
    b.sphere(0.12, (-0.22, 0.0, 1.30), "body", segs=8, rings=5, scale=(0.7, 1.2, 1.0), smooth=False)
    b.cyl(0.05, 0.06, (0, 0.01, 1.46), "skin", segs=8)
    b.sphere(0.155, (0.0, 0.02, 1.545), "skin", segs=12, rings=8, scale=(1.0, 0.96, 1.06),
             rot=(0, 6, 0))
    # niche around the chest flame
    b.box((0.11, 0.03, 0.11), (0, 0.19, 1.14), "dark")
    f = M.part("flame", origin=(0, 0.215, 1.14))
    f.box((0.07, 0.07, 0.07), (0, 0.215, 1.14), "flame", rot=(0, 0, 45))
    return M


def build_tallow_arm():
    """Her one arm with a ladle. Origin = shoulder pivot. In tallow.glb the
    shoulder is at glTF (0.22, 1.36, 0.0). The arm reaches forward (-Z) and
    down into a pot ~0.5 m in front of her."""
    M = Model("tallow_arm")
    M.mat("body", TALLOW_BODY)
    M.mat("skin", TALLOW_SKIN)
    M.mat("iron", "#4A4640")
    b = M.body
    sh = Vector((0, 0, 0))
    el = Vector((-0.03, 0.22, -0.20))
    wr = Vector((-0.10, 0.40, -0.10))
    b.sphere(0.075, sh, "body", segs=8, rings=5, smooth=False)
    b.limb(sh, el, 0.068, 0.058, "body", segs=6)
    b.sphere(0.058, el, "body", segs=6, rings=4, smooth=False)
    b.limb(el, wr, 0.058, 0.045, "body", segs=6)
    hand = wr + Vector((-0.02, 0.05, -0.01))
    b.box((0.07, 0.11, 0.05), hand, "skin", rot=(-10, 0, 12))
    # ladle: handle from the fist down to the bowl in the pot
    top = hand + Vector((0.0, -0.02, 0.06))
    bowl = Vector((-0.22, 0.52, -0.34))
    b.limb(top, bowl + Vector((0, 0, 0.04)), 0.009, 0.008, "iron", segs=5)
    b.lathe([(0.0, -0.045), (0.03, -0.04), (0.045, -0.015), (0.048, 0.0), (0.042, 0.0),
             (0.038, -0.012), (0.0, -0.02)], bowl, "iron", segs=8, cap_bottom=False, cap_top=False)
    return M


def build_snuff():
    M = Model("snuff")
    M.mat("smoke", "#141210", alpha=0.85)
    M.mat("core", "#A01808", emit="#A01808")
    b = M.body
    bumps = [((0.6, 0.2, 0.5), 0.18, 0.5), ((-0.5, -0.4, 0.3), 0.14, 0.55),
             ((0.0, 0.7, -0.2), 0.12, 0.45), ((-0.3, 0.3, 0.9), 0.16, 0.45),
             ((0.4, -0.6, -0.1), 0.10, 0.5), ((0, 0, -1), -0.25, 0.7)]
    b.blob(0.183, (0, 0, 0.18), "smoke", subdiv=3, scale=(1.1, 1.0, 1.02), bumps=bumps, noise=0.06)
    # a second, smaller lump slumped against it
    b.blob(0.10, (-0.14, 0.08, 0.10), "smoke", subdiv=2, bumps=[((0, 0, -1), -0.3, 0.6)], noise=0.1)
    # flatten the very bottom onto z=0
    zmin = min(v.co.z for v in b.bm.verts)
    for v in b.bm.verts:
        v.co.z -= zmin
        if v.co.z < 0.02:
            v.co.z = 0.0
    c = M.part("core", origin=(0.0, 0.0, 0.17))
    c.box((0.022, 0.022, 0.022), (0, 0, 0.17), "core", rot=(30, 20, 45))
    return M


def build_newcomer():
    """Crisp, more person-shaped traveller. Taller (1.85 m), faceless."""
    M = Model("newcomer")
    M.mat("cloth", "#E8E4DC")
    M.mat("shade", "#D6D2CA")
    M.mat("skin", "#F0ECE6")
    b = M.body
    for sx in (-1, 1):
        x = 0.105 * sx
        # shoe: sole + toe
        b.box((0.10, 0.26, 0.05), (x, 0.035, 0.025), "shade")
        b.frustum((0.10, 0.12), (0.085, 0.08), 0.05, 0.09, (x, 0.09), "shade")
        ank = Vector((x, -0.01, 0.09))
        kn = Vector((x * 0.98, 0.02, 0.50))
        hip = Vector((x * 0.95, 0.0, 0.93))
        b.limb(ank, kn, 0.052, 0.062, "cloth", segs=8)
        b.sphere(0.063, kn, "cloth", segs=8, rings=5, smooth=False)
        b.limb(kn, hip, 0.064, 0.085, "cloth", segs=8)
    # pelvis, waist, chest, shoulders
    b.frustum((0.34, 0.22), (0.31, 0.20), 0.86, 1.02, (0, 0), "cloth")
    b.frustum((0.31, 0.20), (0.36, 0.23), 1.02, 1.24, (0, 0.0), "cloth")
    b.frustum((0.36, 0.23), (0.42, 0.24), 1.24, 1.44, (0, 0.0), "cloth")
    b.frustum((0.42, 0.24), (0.30, 0.18), 1.44, 1.52, (0, 0.0), "cloth")
    b.box((0.32, 0.01, 0.02), (0, 0.121, 0.98), "shade")          # belt line
    b.frustum((0.17, 0.13), (0.14, 0.11), 1.50, 1.56, (0, -0.005), "shade")  # collar
    b.cyl(0.048, 0.10, (0, 0, 1.56), "skin", segs=10)
    b.sphere(0.118, (0, 0.01, 1.705), "skin", segs=16, rings=10, scale=(0.9, 1.0, 1.22))
    # satchel strap across the chest and a small bag on the right hip
    b.box((0.05, 0.012, 0.62), (0.0, 0.122, 1.22), "shade", rot=(0, 38, 0))
    b.box((0.05, 0.012, 0.62), (0.0, -0.122, 1.22), "shade", rot=(0, -38, 0))
    b.box((0.18, 0.08, 0.16), (0.24, 0.02, 0.92), "shade")
    for sx in (-1, 1):
        sh = Vector((0.235 * sx, 0.0, 1.46))
        el = Vector((0.27 * sx, 0.0, 1.17))
        wr = Vector((0.285 * sx, 0.04, 0.90))
        b.sphere(0.06, sh, "cloth", segs=8, rings=5, smooth=False)
        b.limb(sh, el, 0.055, 0.047, "cloth", segs=8)
        b.sphere(0.047, el, "cloth", segs=8, rings=4, smooth=False)
        b.limb(el, wr, 0.047, 0.038, "cloth", segs=8)
        b.box((0.035, 0.08, 0.11), wr + Vector((0.005 * sx, 0.005, -0.07)), "skin", rot=(4, 0, 0))
        b.box((0.02, 0.025, 0.05), wr + Vector((-0.005 * sx, 0.045, -0.04)), "skin", rot=(20, 0, 0))
    return M


# --------------------------------------------------------------------------
# props
# --------------------------------------------------------------------------


def build_lantern():
    """Small hand lantern ~0.21 m. The game adds the flame: centre it at
    glTF (0, 0.075, 0)."""
    M = Model("lantern")
    M.mat("brass", BRASS)
    M.mat("glass", GLASS, alpha=0.3, rough=0.3)
    b = M.body
    b.box((0.12, 0.12, 0.02), (0, 0, 0.01), "brass")
    b.box((0.06, 0.06, 0.012), (0, 0, 0.026), "brass")             # wick holder
    for px in (-0.053, 0.053):
        for py in (-0.053, 0.053):
            b.box((0.012, 0.012, 0.125), (px, py, 0.0825), "brass")
    b.box((0.12, 0.12, 0.01), (0, 0, 0.15), "brass")
    b.frustum((0.11, 0.11), (0.04, 0.04), 0.155, 0.176, (0, 0), "brass")
    b.torus(0.011, 0.0035, (0, 0, 0.19), "brass", rot=(90, 0, 0), segs=10, tube=4)
    b.box((0.03, 0.002, 0.016), (0, 0.061, 0.03), "brass")             # name tag plate on the front
    g = M.part("glass", origin=(0, 0, 0.0825))
    g.box((0.098, 0.098, 0.124), (0, 0, 0.0825), "glass")
    return M


def build_oil_can():
    """Dented tin oil can, ~0.28 m with spout; spout points forward (-Z)."""
    M = Model("oil_can")
    M.mat("tin", "#6A6458")
    M.mat("dark", "#2E2B26")
    b = M.body
    b.lathe([(0.0, 0.0), (0.075, 0.0), (0.078, 0.01), (0.078, 0.12), (0.072, 0.135),
             (0.04, 0.165), (0.03, 0.17)], (0, 0, 0), "tin", segs=12, cap_bottom=True, cap_top=True,
            jitter=0.0025)
    b.cyl(0.02, 0.02, (0, 0, 0.18), "dark", segs=8)
    b.limb((0, 0.02, 0.16), (0, 0.12, 0.27), 0.012, 0.005, "tin", segs=6)
    b.torus(0.055, 0.007, (0, -0.075, 0.14), "dark", rot=(90, 0, 90), segs=8, tube=4, arc=180)
    b.lathe([(0.079, 0.03), (0.081, 0.03), (0.081, 0.04), (0.079, 0.04)], (0, 0, 0), "dark",
            segs=12, cap_bottom=False, cap_top=False)
    return M


WOOD_BED = "#2A2018"


def build_bed():
    """Frame only. 1.9 along X, 0.8 wide, slat deck top at 0.40 (mattress sits
    there); headboard at +X rises to 0.82, footboard at -X to 0.52."""
    M = Model("bed")
    M.mat("wood", WOOD_BED)
    b = M.body
    L, W = 1.9, 0.8
    hx, hy = L / 2 - 0.03, W / 2 - 0.03
    for x, top in ((hx, 0.82), (-hx, 0.52)):
        for y in (-hy, hy):
            b.box((0.06, 0.06, top), (x, y, top / 2), "wood", jitter=0.003)
    for y in (-hy, hy):
        b.box((L - 0.06, 0.04, 0.10), (0, y, 0.32), "wood", jitter=0.003)
    for x in (-hx, hx):
        b.box((0.04, W - 0.06, 0.10), (x, 0, 0.32), "wood")
    for i in range(7):
        x = -0.78 + i * 0.26
        b.box((0.09, W - 0.1, 0.02), (x, 0, 0.39), "wood", jitter=0.003)
    # headboard planks and top rail, footboard rail
    b.box((0.035, W - 0.06, 0.06), (hx, 0, 0.79), "wood")
    for y in (-0.21, 0.0, 0.21):
        b.box((0.025, 0.17, 0.36), (hx, y, 0.58), "wood", jitter=0.003)
    b.box((0.035, W - 0.06, 0.06), (-hx, 0, 0.49), "wood")
    return M


def build_mattress():
    """1.85 (X) x 0.12 x 0.75. Coloured clean (#C8C4B8); tint it
    (0.53, 0.54, 0.555) for the dusty #6A6A66 ones."""
    M = Model("mattress")
    M.mat("ticking", "#C8C4B8")
    M.mat("seam", "#A8A498")
    b = M.body
    # a slab subdivided so the top can sag a little
    r = bmesh.ops.create_grid(b.bm, x_segments=8, y_segments=4, size=1.0)
    top = r["verts"]
    for v in top:
        x, y = v.co.x, v.co.y
        sag = 0.012 * (1 - x * x) * (1 - y * y) + b.model.rnd.uniform(0, 0.004)
        v.co = Vector((x * 1.85 / 2, y * 0.75 / 2, 0.12 - sag))
    edges = [e for e in b.bm.edges if e.is_boundary]
    ext = bmesh.ops.extrude_edge_only(b.bm, edges=edges)
    new = [e for e in ext["geom"] if isinstance(e, bmesh.types.BMVert)]
    for v in new:
        v.co.z = 0.0
        v.co.x *= 0.985
        v.co.y *= 0.97
    bottom_edges = [e for e in b.bm.edges if e.is_boundary]
    bmesh.ops.holes_fill(b.bm, edges=bottom_edges, sides=0)
    b._finish(list(b.bm.verts), "ticking")
    b.box((1.80, 0.004, 0.012), (0, 0.375 * 0.985, 0.06), "seam")
    b.box((1.80, 0.004, 0.012), (0, -0.375 * 0.985, 0.06), "seam")
    return M


def build_chair(name, color):
    """Seat top at 0.45, 0.45 x 0.45; back on glTF +Z (behind the sitter, who
    faces -Z); back top at 1.05."""
    M = Model(name)
    M.mat("wood", color)
    b = M.body
    s = 0.45 / 2 - 0.025
    j = 0.004
    b.box((0.45, 0.45, 0.05), (0, 0, 0.425), "wood", jitter=j)
    for x in (-s, s):
        b.box((0.04, 0.04, 0.40), (x, s, 0.20), "wood", jitter=j)       # front legs (Blender +Y)
        b.box((0.045, 0.045, 1.05), (x, -s, 0.525), "wood", jitter=j)   # back legs / posts
    b.box((0.45, 0.05, 0.10), (0, -s, 0.98), "wood", jitter=j)          # top rail
    b.box((0.40, 0.03, 0.06), (0, -s, 0.76), "wood", jitter=j)
    for x in (-0.1, 0.1):
        b.box((0.04, 0.025, 0.42), (x, -s, 0.71), "wood", jitter=j)     # back slats
    b.box((0.40, 0.025, 0.03), (0, s, 0.12), "wood")                    # stretchers
    b.box((0.40, 0.025, 0.03), (0, -s, 0.12), "wood")
    for x in (-s, s):
        b.box((0.025, 0.40, 0.03), (x, 0, 0.2), "wood")
    return M


def build_desk():
    M = Model("desk")
    M.mat("wood", "#4A3A28")
    M.mat("dark", "#2A2016")
    b = M.body
    b.box((1.6, 0.7, 0.04), (0, 0, 0.78), "wood", jitter=0.003)
    b.box((1.55, 0.65, 0.06), (0, 0, 0.73), "wood")
    # drawer pedestal on the right (+X), legs on the left
    b.box((0.45, 0.62, 0.70), (0.55, 0, 0.35), "wood")
    for z in (0.15, 0.36, 0.57):
        b.box((0.40, 0.012, 0.17), (0.55, 0.316, z), "wood", jitter=0.002)
        b.box((0.06, 0.012, 0.015), (0.55, 0.325, z + 0.03), "dark")
    for y in (-0.29, 0.29):
        b.box((0.05, 0.05, 0.70), (-0.75, y, 0.35), "wood", jitter=0.003)
    b.box((0.95, 0.02, 0.36), (-0.25, -0.31, 0.52), "wood")   # back modesty panel
    b.box((0.55, 0.012, 0.10), (-0.20, 0.316, 0.65), "wood")  # shallow centre drawer
    return M


def build_lectern():
    """0.5 x 1.1 x 0.4; the reading slope faces -Z (reader stands on the -Z
    side): low edge 0.93 at -Z, high edge 1.10 at +Z, 20 degrees."""
    M = Model("lectern")
    M.mat("wood", "#3E2E20")
    b = M.body
    b.box((0.42, 0.34, 0.06), (0, 0, 0.03), "wood", jitter=0.003)
    b.box((0.34, 0.28, 0.03), (0, 0, 0.075), "wood")
    b.frustum((0.16, 0.14), (0.12, 0.10), 0.09, 0.86, (0, 0), "wood", jitter=0.003)
    b.frustum((0.12, 0.10), (0.40, 0.30), 0.86, 0.94, (0, 0), "wood")
    # slanted top (rotated about X: front, Blender +Y, is low)
    ang = 20
    h = math.tan(math.radians(ang)) * 0.37
    b.box((0.5, 0.40, 0.04), (0, 0, 0.94 + h / 2), "wood", rot=(-ang, 0, 0), jitter=0.002)
    b.box((0.46, 0.02, 0.03), (0, 0.205, 0.94 + 0.02), "wood")   # book ledge
    return M


def build_clock():
    """Tall case 0.5 x 1.8 x 0.25, face on -Z. The face is a separate emissive
    node 'face' (0.36 x 0.36), centred at glTF (0, 1.45, -0.115); its surface is
    at z = -0.125. Hands are left to the game."""
    M = Model("clock")
    M.mat("case", "#2A1C12")
    M.mat("dark", "#140D08")
    M.mat("face", "#C8C0A0", emit="#C8C0A0")
    b = M.body
    j = 0.003
    b.box((0.50, 0.25, 0.18), (0, 0, 0.09), "case", jitter=j)       # plinth
    b.box((0.46, 0.22, 0.04), (0, 0, 0.20), "case")
    b.box((0.38, 0.20, 0.96), (0, -0.01, 0.70), "case", jitter=j)   # trunk
    b.box((0.18, 0.01, 0.56), (0, 0.091, 0.72), "dark")             # trunk door / pendulum window
    b.box((0.46, 0.22, 0.04), (0, 0, 1.20), "case")
    b.box((0.48, 0.23, 0.46), (0, -0.005, 1.45), "case", jitter=j)  # hood
    b.box((0.40, 0.01, 0.40), (0, 0.11, 1.45), "dark")              # bezel
    b.box((0.50, 0.25, 0.04), (0, 0, 1.70), "case")
    b.frustum((0.46, 0.22), (0.12, 0.18), 1.72, 1.80, (0, 0), "case")  # pediment
    f = M.part("face", origin=(0, 0.115, 1.45))
    f.box((0.36, 0.02, 0.36), (0, 0.115, 1.45), "face")
    return M


def build_stove():
    """Iron range 1.2 x 0.9 x 0.7. Firebox glow is a separate emissive node
    'firebox' (0.5 wide x 0.3 high) on the -Z face, centred at glTF
    (0, 0.42, -0.345). Top surface at 0.9 for the pot."""
    M = Model("stove")
    M.mat("iron", "#1C1C1C")
    M.mat("rim", "#2C2A28")
    M.mat("fire", "#FF5A10", emit="#FF5A10")
    b = M.body
    for x in (-0.54, 0.54):
        for y in (-0.29, 0.29):
            b.frustum((0.08, 0.08), (0.06, 0.06), 0.0, 0.10, (x, y), "iron")
    b.box((1.16, 0.66, 0.74), (0, 0, 0.47), "iron", jitter=0.003)
    b.box((1.20, 0.70, 0.04), (0, 0, 0.87), "rim")
    b.box((1.20, 0.70, 0.04), (0, 0, 0.12), "rim")
    for x in (-0.3, 0.3):
        b.cyl(0.13, 0.012, (x, 0.0, 0.894), "iron", segs=12)
    # firebox: frame around the opening, bars across it
    b.box((0.62, 0.02, 0.05), (0, 0.34, 0.595), "rim")
    b.box((0.62, 0.02, 0.05), (0, 0.34, 0.245), "rim")
    for x in (-0.285, 0.285):
        b.box((0.05, 0.02, 0.40), (x, 0.34, 0.42), "rim")
    for x in (-0.15, 0.0, 0.15):
        b.box((0.02, 0.02, 0.30), (x, 0.34, 0.42), "iron")
    # towel rail along the front
    b.box((1.0, 0.02, 0.02), (0, 0.34, 0.78), "rim")
    for x in (-0.48, 0.48):
        b.box((0.02, 0.01, 0.02), (x, 0.335, 0.78), "rim")
    f = M.part("firebox", origin=(0, 0.335, 0.42))
    f.box((0.5, 0.01, 0.3), (0, 0.335, 0.42), "fire")
    return M


def build_pot():
    """Cauldron, 0.5 across, 0.4 high, origin at its base (sits on the stove)."""
    M = Model("pot")
    M.mat("iron", "#2A2A2A")
    M.mat("soup", "#3A3020")
    b = M.body
    prof = [(0.0, 0.0), (0.12, 0.0), (0.20, 0.04), (0.245, 0.13), (0.25, 0.22), (0.23, 0.32),
            (0.215, 0.37), (0.235, 0.385), (0.235, 0.40), (0.205, 0.40), (0.195, 0.37)]
    b.lathe(prof, (0, 0, 0), "iron", segs=14, cap_bottom=True, cap_top=False, jitter=0.002)
    b.cyl(0.2, 0.005, (0, 0, 0.33), "soup", segs=14)
    for x in (-0.25, 0.25):
        b.torus(0.03, 0.007, (x, 0, 0.35), "iron", rot=(90, 0, 0), segs=8, tube=4)
    return M


def barrel(b, radius, height, mat, hoop, segs=16, bulge=0.06, hoops=(0.12, 0.88), z0=0.0,
           cap_top=True):
    rr = radius * (1 - bulge)
    prof = [(0.0, z0), (rr, z0)]
    for k in range(1, 6):
        t = k / 6
        prof.append((rr + (radius - rr) * math.sin(math.pi * t), z0 + height * t))
    prof.append((rr, z0 + height))
    if cap_top:
        prof.append((0.0, z0 + height))
    b.lathe(prof, (0, 0, 0), mat, segs=segs, cap_bottom=False, cap_top=False)
    for t in hoops:
        rad = rr + (radius - rr) * math.sin(math.pi * t) + 0.004
        b.lathe([(rad, z0 + height * t - 0.02), (rad, z0 + height * t + 0.02)], (0, 0, 0), hoop,
                segs=segs, cap_bottom=False, cap_top=False)


def build_drum_pale():
    """0.7 x 1.0 x 0.7 pale oil drum with a bung on top."""
    M = Model("drum_pale")
    M.mat("drum", "#B8B49A")
    M.mat("hoop", "#7A7662")
    b = M.body
    barrel(b, 0.345, 0.985, "drum", "hoop", segs=16, bulge=0.05, hoops=(0.08, 0.5, 0.92))
    b.cyl(0.045, 0.02, (0.18, 0.05, 0.99), "hoop", segs=8)
    b.box((0.08, 0.04, 0.05), (0, 0.34, 0.25), "hoop")   # tap stub on the front
    return M


def build_cask_black():
    """0.45 x 0.57 x 0.45 body; the lid (cask_lid.glb) sits on top at
    y = 0.57, total 0.6."""
    M = Model("cask_black")
    M.mat("cask", "#0C0C0E")
    M.mat("hoop", "#1E1E22")
    b = M.body
    barrel(b, 0.222, 0.57, "cask", "hoop", segs=14, bulge=0.08, hoops=(0.12, 0.88))
    return M


def build_cask_lid():
    """Lid for cask_black, 0.42 across, 0.03 thick, origin at its underside
    centre; six brass tally marks on top."""
    M = Model("cask_lid")
    M.mat("cask", "#0C0C0E")
    M.mat("tally", "#B09040")
    b = M.body
    b.cyl(0.21, 0.025, (0, 0, 0.0125), "cask", segs=14)
    b.cyl(0.035, 0.012, (0, 0.10, 0.031), "cask", segs=8)          # knob
    for i in range(6):
        x = -0.1 + i * 0.04
        b.box((0.012, 0.11, 0.004), (x, -0.04, 0.027), "tally", rot=(0, 0, 4 if i < 5 else 50))
    return M


def build_lamp_cage():
    """Open iron cage for the great Lamp: 1.7 across, 2.0 high, origin at its
    base (stand it on the plinth top, y = 1.0). The Lamp sphere (r 0.7) fits
    inside with its centre at y = 1.2 above the cage origin."""
    M = Model("lamp_cage")
    M.mat("iron", "#24221F")
    b = M.body
    R = 0.83
    n = 8
    for i in range(n):
        a = 2 * math.pi * (i + 0.5) / n
        x, y = R * math.cos(a), R * math.sin(a)
        b.box((0.04, 0.04, 1.86), (x, y, 0.99), "iron", rot=(0, 0, math.degrees(a)), jitter=0.004)
        # inward-curling top tips
        x2, y2 = 0.62 * math.cos(a), 0.62 * math.sin(a)
        b.limb((x, y, 1.92), (x2, y2, 1.975), 0.02, 0.016, "iron", segs=4)
        # feet
        b.box((0.08, 0.08, 0.06), (x, y, 0.03), "iron", rot=(0, 0, math.degrees(a)))
    for z, rr in ((0.07, R), (0.95, R), (1.92, R)):
        b.torus(rr, 0.024, (0, 0, z), "iron", segs=16, tube=4)
    b.torus(0.62, 0.02, (0, 0, 1.975), "iron", segs=16, tube=4)
    return M


def build_plinth():
    M = Model("plinth")
    M.mat("stone", "#3A3A3A")
    M.mat("stone_dark", "#2E2E2E")
    b = M.body
    b.box((1.2, 1.2, 0.14), (0, 0, 0.07), "stone_dark", jitter=0.008)
    b.box((1.08, 1.08, 0.08), (0, 0, 0.18), "stone", jitter=0.006)
    b.frustum((0.92, 0.92), (0.86, 0.86), 0.22, 0.86, (0, 0), "stone", jitter=0.01)
    b.box((1.04, 1.04, 0.06), (0, 0, 0.89), "stone", jitter=0.006)
    b.box((1.16, 1.16, 0.08), (0, 0, 0.96), "stone_dark", jitter=0.006)
    return M


def build_coat():
    """A coat hanging from a wall peg, 0.35 x 0.9 x 0.1. Origin = where the
    peg meets the wall (top of the coat, wall at z = 0); the coat hangs below
    (y 0.05 .. -0.88) and stands out toward -Z. Hang on a south wall with no
    rotation."""
    M = Model("coat")
    M.mat("coat", "#22252B")
    M.mat("peg", "#3A2A1E")
    b = M.body
    yb = 0.0       # Blender y = 0 is the wall plane; the coat is at y > 0 (glTF -Z)
    b.limb((0, yb, 0.0), (0, 0.11, 0.025), 0.012, 0.01, "peg", segs=6)
    # collar/hood bunched over the peg, shoulders, body narrowing, open hem
    b.frustum((0.14, 0.07), (0.07, 0.05), -0.08, 0.04, (0, 0.06), "coat", jitter=0.004)
    b.frustum((0.29, 0.09), (0.16, 0.08), -0.24, -0.06, (0, 0.05), "coat", jitter=0.005)
    b.frustum((0.32, 0.085), (0.29, 0.09), -0.62, -0.24, (0, 0.048), "coat", jitter=0.006)
    b.frustum((0.34, 0.07), (0.32, 0.085), -0.88, -0.62, (0, 0.042), "coat", jitter=0.004)
    for sx in (-1, 1):
        b.limb((0.125 * sx, 0.05, -0.12), (0.138 * sx, 0.055, -0.66), 0.033, 0.028, "coat", segs=5,
               jitter=0.002)
    b.box((0.012, 0.004, 0.62), (0.02, 0.094, -0.48), "peg")     # front opening line, dark
    return M


def build_bell():
    """Wall bracket with a small bell. Origin = the rope attachment point under
    the bell (the rope hangs down from here). The bell's mouth faces down; the
    bracket reaches back to a wall plate at glTF z = +0.4 (so hung over the
    rope at z 4.5 it meets the south wall's inner face at z 4.9). Top of the
    bracket is 0.42 above the origin."""
    M = Model("bell")
    M.mat("bronze", "#6A5A3A")
    M.mat("iron", "#24221F")
    b = M.body
    prof = [(0.11, 0.05), (0.10, 0.065), (0.08, 0.09), (0.07, 0.14), (0.068, 0.20), (0.05, 0.235),
            (0.0, 0.245)]
    b.lathe([(0.0, 0.05)] + prof, (0, 0, 0), "bronze", segs=12, cap_bottom=False, cap_top=False)
    b.cyl(0.006, 0.07, (0, 0, 0.035), "iron", segs=5)                  # clapper shaft
    b.sphere(0.018, (0, 0, 0.01), "iron", segs=6, rings=4, smooth=False)
    b.box((0.03, 0.03, 0.06), (0, 0, 0.27), "iron")                    # crown
    b.box((0.04, 0.44, 0.03), (0, -0.20, 0.315), "iron")               # arm back to the wall
    b.box((0.03, 0.03, 0.10), (0, 0.0, 0.33), "iron")
    b.limb((0, -0.40, 0.15), (0, -0.16, 0.30), 0.012, 0.012, "iron", segs=4)   # brace
    b.box((0.14, 0.02, 0.30), (0, -0.40, 0.27), "iron")                # wall plate
    return M


def build_hatch():
    """Floor hatch 1.2 x 0.06 x 1.2. Origin on the hinge line: the north
    (-Z) edge, bottom face, x centre. The hatch extends from z = 0 to +1.2
    (south) and y = 0 .. 0.06. Rotate about X (negative angle lifts the south
    edge up in a right-handed, Y-up frame)."""
    M = Model("hatch")
    M.mat("wood", "#3A2A1A")
    M.mat("iron", "#1E1C1A")
    b = M.body
    n = 6
    w = 1.2 / n
    for i in range(n):
        x = -0.6 + w * (i + 0.5)
        b.box((w - 0.008, 1.2, 0.045), (x, -0.6, 0.0225), "wood", jitter=0.003)
    for y in (-0.15, -1.05):
        b.box((1.12, 0.10, 0.008), (0, y, 0.049), "wood")          # cross battens (thin)
    for x in (-0.35, 0.35):
        b.box((0.06, 0.28, 0.006), (x, -0.14, 0.048), "iron")      # hinge straps
        b.cyl(0.015, 0.10, (x, -0.016, 0.015), "iron", rot=(0, 90, 0), segs=6)
    b.box((0.12, 0.12, 0.005), (0, -1.0, 0.0475), "iron")          # ring plate
    b.torus(0.05, 0.007, (0, -1.0, 0.052), "iron", segs=12, tube=4, rot=(0, 0, 0))
    # flatten the ring so the whole thing stays within 0.06
    return M


def build_ladder():
    """0.5 wide x 2.2 high x 0.08 deep, flat in the XY plane (glTF)."""
    M = Model("ladder")
    M.mat("wood", "#3A2A1E")
    b = M.body
    for x in (-0.22, 0.22):
        b.box((0.06, 0.08, 2.2), (x, 0, 1.1), "wood", jitter=0.004)
    for i in range(7):
        z = 0.25 + i * 0.3
        b.cyl(0.02, 0.40, (0, 0, z), "wood", rot=(0, 90, 0), segs=6)
    return M


def build_table():
    """Kitchen table 1.8 x 0.75 x 0.9."""
    M = Model("table")
    M.mat("wood", "#45382A")
    b = M.body
    for i in range(4):
        y = -0.45 + 0.225 * (i + 0.5)
        b.box((1.8, 0.222, 0.05), (0, y, 0.725), "wood", jitter=0.003)
    for x in (-0.8, 0.8):
        for y in (-0.37, 0.37):
            b.frustum((0.06, 0.06), (0.075, 0.075), 0.0, 0.70, (x, y), "wood", jitter=0.003)
    for y in (-0.37, 0.37):
        b.box((1.54, 0.03, 0.10), (0, y, 0.65), "wood")
    for x in (-0.8, 0.8):
        b.box((0.03, 0.66, 0.10), (x, 0, 0.65), "wood")
    b.box((1.54, 0.04, 0.04), (0, 0, 0.12), "wood")
    return M


BUILDERS = {
    "wick": lambda: build_wick("wick", True),
    "wick_onearm": lambda: build_wick("wick_onearm", False),
    "tallow": build_tallow,
    "tallow_arm": build_tallow_arm,
    "snuff": build_snuff,
    "newcomer": build_newcomer,
    "lantern": build_lantern,
    "oil_can": build_oil_can,
    "bed": build_bed,
    "mattress": build_mattress,
    "chair": lambda: build_chair("chair", "#3A2A1E"),
    "chair_clean": lambda: build_chair("chair_clean", "#6A4A2A"),
    "desk": build_desk,
    "lectern": build_lectern,
    "clock": build_clock,
    "stove": build_stove,
    "pot": build_pot,
    "drum_pale": build_drum_pale,
    "cask_black": build_cask_black,
    "cask_lid": build_cask_lid,
    "lamp_cage": build_lamp_cage,
    "plinth": build_plinth,
    "coat": build_coat,
    "bell": build_bell,
    "hatch": build_hatch,
    "ladder": build_ladder,
    "table": build_table,
}

# expected glTF-axis sizes (x, y, z) for the check; None = not specified
EXPECTED = {
    "wick": (None, 1.75, None), "wick_onearm": (None, 1.75, None),
    "tallow": (None, 1.70, None), "newcomer": (None, 1.85, None),
    "snuff": (0.45, None, None), "lantern": (None, 0.20, None),
    "bed": (1.9, None, 0.8), "mattress": (1.85, 0.12, 0.75),
    "chair": (0.45, None, 0.45), "chair_clean": (0.45, None, 0.45),
    "desk": (1.6, 0.8, 0.7), "lectern": (0.5, 1.1, 0.4), "clock": (0.5, 1.8, 0.25),
    "stove": (1.2, 0.9, 0.7), "drum_pale": (0.7, 1.0, 0.7), "cask_black": (0.45, 0.57, 0.45),
    "lamp_cage": (1.7, 2.0, 1.7), "plinth": (1.2, 1.0, 1.2), "coat": (0.35, 0.9, None),
    "hatch": (1.2, 0.06, 1.2), "ladder": (0.5, 2.2, 0.08), "table": (1.8, 0.75, 0.9),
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
    rows = []
    bad = 0
    for name in names:
        path = os.path.join(outdir, name + ".glb")
        reset_scene()
        bpy.ops.import_scene.gltf(filepath=path)
        lo = [1e9] * 3
        hi = [-1e9] * 3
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
                g = (w.x, w.z, -w.y)          # Blender -> glTF axes
                for i in range(3):
                    lo[i] = min(lo[i], g[i])
                    hi[i] = max(hi[i], g[i])
            t = ob.matrix_world.translation
            nodes.append(f"{ob.name}@({t.x:.3f},{t.z:.3f},{-t.y:.3f})")
        j = glb_json(path)
        mats = []
        for m in j.get("materials", []):
            s = m["name"]
            if m.get("alphaMode") == "BLEND":
                s += "[BLEND a=%.2f]" % m["pbrMetallicRoughness"]["baseColorFactor"][3]
            if any(m.get("emissiveFactor", [0, 0, 0])):
                s += "[EMIT]"
            mats.append(s)
        size = [hi[i] - lo[i] for i in range(3)]
        exp = EXPECTED.get(name)
        status = "ok"
        if exp:
            for i, e in enumerate(exp):
                if e is not None and abs(size[i] - e) > max(0.02, 0.03 * e):
                    status = "SIZE MISMATCH (expected %s)" % (exp,)
                    bad += 1
                    break
        if tris > 3000:
            status += " TOO MANY TRIS"
            bad += 1
        kb = os.path.getsize(path) / 1024
        print(f"{name:12s} {kb:6.1f} KB {tris:5d} tris  size {size[0]:.3f} x {size[1]:.3f} x {size[2]:.3f}"
              f"  min ({lo[0]:.3f},{lo[1]:.3f},{lo[2]:.3f}) max ({hi[0]:.3f},{hi[1]:.3f},{hi[2]:.3f})  {status}")
        print(f"{'':12s} nodes: {', '.join(nodes)}")
        print(f"{'':12s} materials: {', '.join(mats)}")
        rows.append((name, tris, size))
    print(f"\n{len(names)} models checked, {bad} problems")
    return bad


# --------------------------------------------------------------------------
# preview contact sheet
# --------------------------------------------------------------------------


def render_row(outdir, names, png, spacing, res, engine):
    """Import the named models side by side (lifted so each one's lowest point
    is on the ground) and render them with an auto-framed orthographic camera
    looking at their fronts (glTF -Z = Blender +Y)."""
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
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.05, 0.05, 0.06, 1)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    cam.data.type = "ORTHO"
    aspect = res[0] / res[1]
    cam.data.ortho_scale = max(span * 1.06, height * 1.45 * aspect)
    target = Vector((0, 0, height * 0.45))
    cam.location = target + Vector((0.25, 1.0, 0.22)).normalized() * 30.0
    cam.data.clip_end = 100.0
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    sc.camera = cam
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (math.radians(50), 0, math.radians(150))
    sc.collection.objects.link(sun)
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.render.filepath = png
    sc.render.image_settings.file_format = "PNG"
    sc.render.engine = engine
    if engine == "CYCLES":
        sc.cycles.device = "CPU"
        sc.cycles.samples = 24
        sc.cycles.use_denoising = False
    else:
        sc.display.shading.light = "STUDIO"
        sc.display.shading.color_type = "MATERIAL"
    bpy.ops.render.render(write_still=True)


def preview(outdir, png, engine):
    """Contact sheet: characters, then three rows of props (each row framed
    to fit, so scale differs between rows). Workbench needs an OpenGL/EGL
    context; on a headless box without one pass CYCLES (CPU)."""
    tmp = png + ".tmp"
    os.makedirs(tmp, exist_ok=True)
    shots = [
        (["newcomer", "snuff", "tallow", "tallow_arm", "wick_onearm", "wick"], 0.45, (1600, 560)),
        (["lamp_cage", "plinth", "clock", "stove", "desk", "table", "bed", "ladder"], 0.3, (1600, 360)),
        (["chair", "chair_clean", "lectern", "drum_pale", "cask_black", "mattress", "hatch", "coat"], 0.2,
         (1600, 300)),
        (["lantern", "oil_can", "cask_lid", "pot", "bell"], 0.12, (1600, 260)),
    ]
    files = []
    for i, (names, sp, res) in enumerate(shots):
        f = os.path.join(tmp, f"row{i}.png")
        render_row(outdir, list(reversed(names)), f, sp, res, engine)
        files.append(f)
    # stack the rows into one image
    imgs = [bpy.data.images.load(f) for f in files]
    w = max(im.size[0] for im in imgs)
    h = sum(im.size[1] for im in imgs)
    import numpy as np
    out = np.zeros((h, w, 4), dtype=np.float32)
    y = 0
    for im in reversed(imgs):           # Blender images are stored bottom-up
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


# --------------------------------------------------------------------------


def main(argv):
    if argv and argv[0] == "--verify":
        outdir = argv[1]
        names = sorted(n[:-4] for n in os.listdir(outdir) if n.endswith(".glb"))
        sys.exit(1 if verify(outdir, names) else 0)
    if argv and argv[0] == "--preview":
        engine = argv[3] if len(argv) > 3 else "BLENDER_WORKBENCH"
        preview(argv[1], argv[2], engine)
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
