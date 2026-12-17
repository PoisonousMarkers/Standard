"""LAMPLIT model kit: shared geometry, material, baking and export code for
tools/make_models.py and the builder modules next to it (models_*.py).

A model is built from *parts* (one glTF node each). Geometry goes into a part through
primitives (boxes with chamfered edges, lathes, tubes, tiles, planks, masonry ...); every
primitive remembers a local frame and a random tone, which the procedural materials read
as the attributes "lpos" and "rnd": each plank gets its own grain along its own length and
each stone its own shade, with no UV work. On export the whole model is unwrapped into one
atlas, the materials are baked (Cycles, CPU) into three textures:

    base colour   sRGB, with part of the ambient occlusion multiplied in (the harbour is lit
                  by lamps that cast no shadows, so crevices have to carry their own shade)
    normal        tangent space, OpenGL / glTF convention
    ORM           R ambient occlusion, G roughness, B metallic (glTF packing)

and the parts are written as one binary glTF with the textures embedded as JPEG.

Axes: metres. Blender is Z-up; the exporter maps Blender (x, y, z) to glTF (x, z, -y).
Models are built in Blender axes with their front toward Blender +Y (glTF -Z).

Parts and the engine's contract (games/lamplit/src/main.cpp):
    <model>         the body: everything static, material "<model>_body"
    glow, glow_N    parts that light up. Their base colour texture is also their emissive
                    texture, so a lit window shows its curtains and a flame its gradient.
    walls/roof/hull parts the game tints per instance: baked as neutral detail, the colour
                    is the material's base colour factor (which the game replaces).
"""
import json
import math
import os
import random
import struct
import sys
import tempfile
import time

import bpy
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Vector, noise as mnoise

# Set by make_models.py from its command line.
RES_SCALE = 1.0      # multiplies every model's texture size
FAST = False         # few samples, for iterating on a shape
JPEG_QUALITY = 86
ALBEDO_LIFT = 1.7    # brightens the baked base colour's mid tones (c*g / (1 + (g-1)*c), linear):
                     # the harbour is lit by small lamps at night, and true-to-life stone and
                     # timber tones read as black there
TINT_LEVEL = 0.9     # tinted parts (walls / roof / hull): their neutral detail is scaled so its
                     # brighter areas (80th percentile) sit here, so the game's tint keeps its colour
VERBOSE = False


def log(*a):
    print(*a, flush=True)


# --------------------------------------------------------------------------
# small maths
# --------------------------------------------------------------------------


def srgb_to_linear(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def linear_to_srgb(c):
    return c * 12.92 if c <= 0.0031308 else 1.055 * (c ** (1 / 2.4)) - 0.055


def hex_rgb(h):
    """'#rrggbb' -> linear (r, g, b)."""
    h = h.lstrip("#")
    return tuple(srgb_to_linear(int(h[i:i + 2], 16) / 255.0) for i in (0, 2, 4))


def col(c):
    """Colour argument -> linear RGBA. Takes '#rrggbb' (sRGB) or a linear 3/4-tuple."""
    if isinstance(c, str):
        return (*hex_rgb(c), 1.0)
    c = tuple(c)
    return c if len(c) == 4 else (*c, 1.0)


def scale_col(c, k):
    r, g, b, a = col(c)
    return (r * k, g * k, b * k, a)


def T(loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """Matrix from location, XYZ Euler rotation in degrees and scale."""
    r = Euler(tuple(math.radians(a) for a in rot), "XYZ").to_matrix().to_4x4()
    s = Matrix.Diagonal((*scale, 1.0))
    return Matrix.Translation(loc) @ r @ s


def frame(origin, x, y, z):
    """4x4 from an origin and three axis vectors (columns)."""
    m = Matrix.Identity(4)
    for i, a in enumerate((x, y, z)):
        a = Vector(a)
        m[0][i], m[1][i], m[2][i] = a.x, a.y, a.z
    m[0][3], m[1][3], m[2][3] = origin[0], origin[1], origin[2]
    return m


def axis_frame(p0, p1):
    """Frame at p0 whose +Z runs toward p1."""
    p0, p1 = Vector(p0), Vector(p1)
    q = Vector((0, 0, 1)).rotation_difference((p1 - p0).normalized())
    return Matrix.Translation(p0) @ q.to_matrix().to_4x4()


GRAIN_PERM = {
    # lpos.x is the grain direction: which local axis becomes X (cyclic, stays right-handed)
    "x": Matrix(((1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1))),
    "y": Matrix(((0, 0, 1, 0), (1, 0, 0, 0), (0, 1, 0, 0), (0, 0, 0, 1))),
    "z": Matrix(((0, 1, 0, 0), (0, 0, 1, 0), (1, 0, 0, 0), (0, 0, 0, 1))),
}


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.unit_settings.system = "METRIC"
    return sc


def _outward(t, centre=None):
    """Winds every face of the temporary bmesh `t` to look away from `centre` (default: the
    mesh's own middle). For open shells, where recalc_face_normals can pick either side."""
    if centre is None:
        centre = Vector((0, 0, 0))
        for v in t.verts:
            centre += v.co
        centre /= max(1, len(t.verts))
    t.normal_update()
    for f in t.faces:
        if f.normal.dot(f.calc_center_median() - centre) < 0:
            f.normal_flip()


# --------------------------------------------------------------------------
# parts and primitives
# --------------------------------------------------------------------------


class Part:
    """One output node: a bmesh into which primitives are appended."""

    def __init__(self, model, name, index):
        self.model = model
        self.name = name
        self.index = index
        self.bm = bmesh.new()
        self.l_lpos = self.bm.loops.layers.float_vector.new("lpos")
        self.f_rnd = self.bm.faces.layers.float.new("rnd")
        self.f_pid = self.bm.faces.layers.int.new("part_id")
        self.mats = []  # material keys, index = slot

    # ---- plumbing ---------------------------------------------------------

    def _slot(self, key):
        if key not in self.model.mats:
            raise KeyError(f"{self.model.name}: no material '{key}' (have: {', '.join(self.model.mats)})")
        if key not in self.mats:
            self.mats.append(key)
        return self.mats.index(key)

    def absorb(self, src, mat, smooth=False, fr=None, exact=False, tone=None, matrix=None):
        """Moves the geometry of the temporary bmesh `src` into this part. `matrix` places it;
        `fr` is the frame whose X axis is the grain direction (default: `matrix`)."""
        if matrix is not None:
            bmesh.ops.transform(src, matrix=matrix, verts=src.verts)
        if fr is None:
            fr = matrix if matrix is not None else Matrix.Identity(4)
        # lpos is metric: drop any scale from the frame
        loc, rot, _ = fr.decompose()
        inv = (Matrix.Translation(loc) @ rot.to_matrix().to_4x4()).inverted()
        rnd = self.model.rnd
        off = Vector((0, 0, 0)) if exact else Vector((rnd.uniform(-40, 40), rnd.uniform(-40, 40),
                                                      rnd.uniform(-40, 40)))
        if tone is None:
            tone = rnd.random()
        idx = self._slot(mat)
        vmap = {}
        for v in src.verts:
            vmap[v] = self.bm.verts.new(v.co)
        out = []
        for f in src.faces:
            try:
                nf = self.bm.faces.new([vmap[v] for v in f.verts])
            except ValueError:
                continue  # degenerate / duplicate
            nf.material_index = idx
            nf.smooth = smooth
            nf[self.f_rnd] = tone
            nf[self.f_pid] = self.index
            for lp in nf.loops:
                lp[self.l_lpos] = (inv @ lp.vert.co) + off
            out.append(nf)
        src.free()
        return out

    @staticmethod
    def verts_of(faces):
        seen, out = set(), []
        for f in faces:
            for v in f.verts:
                if v not in seen:
                    seen.add(v)
                    out.append(v)
        return out

    def relocal(self, faces, fr, exact=True):
        """Recomputes lpos of `faces` in frame `fr` (after moving their vertices)."""
        inv = fr.inverted()
        for f in faces:
            for lp in f.loops:
                lp[self.l_lpos] = inv @ lp.vert.co

    # ---- primitives (Blender model space) ---------------------------------

    def box(self, size, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), bevel=None, jitter=0.0, grain=None,
            matrix=None, exact=False, tone=None, open_faces=""):
        """Box with chamfered edges. `bevel` None takes the model's default; 0 = sharp.
        `grain` 'x' / 'y' / 'z': the local axis the grain runs along (default: the longest).
        `matrix` (a rigid 4x4) replaces loc / rot. `open_faces`: faces to leave out, any of
        '+x -x +y -y +z -z' (hidden undersides and backs)."""
        m = matrix if matrix is not None else T(loc, rot)
        t = bmesh.new()
        bmesh.ops.create_cube(t, size=1.0, matrix=Matrix.Diagonal((*size, 1.0)))
        if jitter:
            rnd = self.model.rnd
            for v in t.verts:
                v.co += Vector((rnd.uniform(-jitter, jitter), rnd.uniform(-jitter, jitter),
                                rnd.uniform(-jitter, jitter)))
        if open_faces:
            dirs = {"+x": Vector((1, 0, 0)), "-x": Vector((-1, 0, 0)), "+y": Vector((0, 1, 0)),
                    "-y": Vector((0, -1, 0)), "+z": Vector((0, 0, 1)), "-z": Vector((0, 0, -1))}
            t.normal_update()
            kill = [f for f in t.faces if any(f.normal.dot(dirs[k]) > 0.9 for k in open_faces.split())]
            bmesh.ops.delete(t, geom=kill, context="FACES")
        b = self.model.bevel if bevel is None else bevel
        b = min(b, 0.45 * min(size))
        if b > 1e-5:
            edges = [e for e in t.edges if len(e.link_faces) == 2]
            bmesh.ops.bevel(t, geom=edges, offset=b, segments=1, profile=0.5, affect="EDGES",
                            clamp_overlap=True)
        if grain is None:
            grain = "xyz"[max(range(3), key=lambda i: size[i])]
        return self.absorb(t, mat, False, fr=m @ GRAIN_PERM[grain], exact=exact, tone=tone, matrix=m)

    def boxz(self, size, loc, mat="body", rot=(0, 0, 0), **kw):
        """Box standing on loc (loc z is its bottom)."""
        return self.box(size, (loc[0], loc[1], loc[2] + size[2] / 2), mat, rot, **kw)

    def poly(self, pts, faces, mat="body", smooth=False, matrix=None, fr=None, exact=False, tone=None,
             recalc=True):
        """Raw mesh from points and index tuples. For an open sheet pass recalc=False and wind
        the faces counter-clockwise seen from outside."""
        t = bmesh.new()
        vs = [t.verts.new(Vector(p)) for p in pts]
        for f in faces:
            t.faces.new([vs[i] for i in f])
        if recalc:
            bmesh.ops.recalc_face_normals(t, faces=t.faces)
        return self.absorb(t, mat, smooth, fr=fr, exact=exact, tone=tone, matrix=matrix)

    def extrude(self, outline, a0, a1, mat="body", plane="xz", bevel=None, grain=None, exact=False,
                tone=None, smooth=False):
        """Prism: a polygon of 2D points in `plane` ('xz' extrudes along Y, 'yz' along X,
        'xy' along Z) from a0 to a1 along the third axis, chamfered like a box."""
        n = len(outline)

        def p3(p, a):
            if plane == "xz":
                return (p[0], a, p[1])
            if plane == "yz":
                return (a, p[0], p[1])
            return (p[0], p[1], a)

        t = bmesh.new()
        lo = [t.verts.new(p3(p, a0)) for p in outline]
        hi = [t.verts.new(p3(p, a1)) for p in outline]
        t.faces.new(lo)
        t.faces.new(list(reversed(hi)))
        for i in range(n):
            j = (i + 1) % n
            t.faces.new((lo[i], hi[i], hi[j], lo[j]))
        bmesh.ops.recalc_face_normals(t, faces=t.faces)
        t.normal_update()
        b = self.model.bevel if bevel is None else bevel
        if b > 1e-5:
            edges = [e for e in t.edges if len(e.link_faces) == 2 and
                     e.link_faces[0].normal.angle(e.link_faces[1].normal, 0) > math.radians(30)]
            bmesh.ops.bevel(t, geom=edges, offset=b, segments=1, profile=0.5, affect="EDGES",
                            clamp_overlap=True)
        fr = Matrix.Identity(4) @ GRAIN_PERM[grain or {"xz": "y", "yz": "x", "xy": "z"}[plane]]
        return self.absorb(t, mat, smooth, fr=fr, exact=exact, tone=tone)

    def lathe(self, profile, loc=(0, 0, 0), mat="body", segs=32, rot=(0, 0, 0), cap_bottom=True,
              cap_top=True, smooth=True, phase=0.0, matrix=None, exact=False, tone=None, arc=360.0):
        """Revolves a list of (radius, z) about the local Z axis. Radius 0 rows become one
        pole vertex. lpos.x runs along the axis. Faces look away from the axis while the
        profile climbs (list it bottom to top); where it comes back down (the inside of a
        pot, after the rim) they look toward the axis, as they should."""
        m = matrix if matrix is not None else T(loc, rot)
        t = bmesh.new()
        full = arc >= 360.0
        n = segs if full else segs + 1
        rings = []
        for rad, z in profile:
            if rad <= 1e-6:
                rings.append([t.verts.new((0.0, 0.0, z))])
                continue
            ring = []
            for i in range(n):
                a = math.radians(arc) * (i + phase) / segs
                ring.append(t.verts.new((rad * math.cos(a), rad * math.sin(a), z)))
            rings.append(ring)
        cnt = segs if full else segs
        for a, b in zip(rings, rings[1:]):
            if len(a) == 1 and len(b) == 1:
                continue
            for i in range(cnt):
                j = (i + 1) % n
                if not full and i + 1 >= n:
                    continue
                if len(a) == 1:
                    t.faces.new((a[0], b[j], b[i]))
                elif len(b) == 1:
                    t.faces.new((a[i], a[j], b[0]))
                else:
                    t.faces.new((a[i], a[j], b[j], b[i]))
        if full and cap_bottom and len(rings[0]) > 2:
            t.faces.new(list(reversed(rings[0])))
        if full and cap_top and len(rings[-1]) > 2:
            t.faces.new(rings[-1])
        return self.absorb(t, mat, smooth, fr=m @ GRAIN_PERM["z"], exact=exact, tone=tone, matrix=m)

    def cyl(self, r, depth, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), segs=24, r2=None, bevel=None,
            smooth=True, matrix=None, exact=False, tone=None, caps=True):
        """Cylinder / cone frustum centred on loc, along local Z, with chamfered rims."""
        r2 = r if r2 is None else r2
        b = self.model.bevel if bevel is None else bevel
        b = min(b, 0.3 * depth, 0.5 * min(r, r2) if min(r, r2) > 0 else b)
        h = depth / 2
        if b > 1e-5 and caps:
            prof = [(r - b, -h), (r, -h + b), (r2, h - b), (r2 - b, h)]
        else:
            prof = [(r, -h), (r2, h)]
        return self.lathe(prof, loc=loc, mat=mat, segs=segs, rot=rot, smooth=smooth, matrix=matrix,
                          exact=exact, tone=tone, cap_bottom=caps, cap_top=caps)

    def limb(self, p0, p1, r0, r1=None, mat="body", segs=12, smooth=True, caps=True, tone=None):
        """Tapered rod from p0 (radius r0) to p1 (radius r1)."""
        p0, p1 = Vector(p0), Vector(p1)
        m = axis_frame(p0, p1)
        d = (p1 - p0).length
        return self.lathe([(r0, 0.0), (r0 if r1 is None else r1, d)], mat=mat, segs=segs, smooth=smooth,
                          matrix=m, cap_bottom=caps, cap_top=caps, tone=tone)

    def tube(self, pts, r, mat="body", segs=8, closed=False, smooth=True, caps=True, tone=None, twist=0.0):
        """Sweeps a circle of radius r (a number, or one per point) along a polyline.
        lpos.x is the length along the path, so rope and wood grain follow the curve."""
        pts = [Vector(p) for p in pts]
        n = len(pts)
        radii = list(r) if isinstance(r, (list, tuple)) else [r] * n
        tang = []
        for i in range(n):
            a = pts[i - 1] if (i > 0 or closed) else pts[i]
            b = pts[(i + 1) % n] if (i < n - 1 or closed) else pts[i]
            d = b - a
            tang.append(d.normalized() if d.length > 1e-9 else Vector((0, 0, 1)))
        # parallel transport
        up = Vector((0, 0, 1)) if abs(tang[0].z) < 0.9 else Vector((1, 0, 0))
        nrm = (up - tang[0] * up.dot(tang[0])).normalized()
        frames = []
        for i in range(n):
            if i > 0:
                q = tang[i - 1].rotation_difference(tang[i])
                nrm = (q @ nrm).normalized()
            frames.append((nrm.copy(), tang[i].cross(nrm).normalized()))
        t = bmesh.new()
        lay = t.loops.layers.float_vector.new("lp")
        rings, dist = [], [0.0]
        for i in range(1, n):
            dist.append(dist[-1] + (pts[i] - pts[i - 1]).length)
        for i in range(n):
            nx, ny = frames[i]
            ring = []
            for k in range(segs):
                a = 2 * math.pi * k / segs + twist * dist[i]
                ring.append(t.verts.new(pts[i] + (nx * math.cos(a) + ny * math.sin(a)) * radii[i]))
            rings.append(ring)
        pairs = [(i, i + 1) for i in range(n - 1)] + ([(n - 1, 0)] if closed else [])
        for i, j in pairs:
            for k in range(segs):
                k2 = (k + 1) % segs
                f = t.faces.new((rings[i][k], rings[i][k2], rings[j][k2], rings[j][k]))
                dj = dist[j] if j > i else dist[i] + (pts[j] - pts[i]).length
                rr = radii[i]
                vals = ((dist[i], k), (dist[i], k + 1), (dj, k + 1), (dj, k))
                for lp, (dd, kk) in zip(f.loops, vals):
                    lp[lay] = (dd, 2 * math.pi * rr * kk / segs, 0.0)
        if caps and not closed:
            f0 = t.faces.new(list(reversed(rings[0])))
            f1 = t.faces.new(rings[-1])
            for f, dd in ((f0, dist[0]), (f1, dist[-1])):
                for lp in f.loops:
                    lp[lay] = (dd, 0.0, 0.0)
        # absorb by hand: lpos comes from the path, not from a frame
        rnd = self.model.rnd
        off = Vector((rnd.uniform(-40, 40), rnd.uniform(-40, 40), 0.0))
        tone = rnd.random() if tone is None else tone
        idx = self._slot(mat)
        vmap = {v: self.bm.verts.new(v.co) for v in t.verts}
        out = []
        for f in t.faces:
            try:
                nf = self.bm.faces.new([vmap[v] for v in f.verts])
            except ValueError:
                continue
            nf.material_index = idx
            nf.smooth = smooth
            nf[self.f_rnd] = tone
            nf[self.f_pid] = self.index
            for lp, src in zip(nf.loops, f.loops):
                lp[self.l_lpos] = Vector(src[lay]) + off
            out.append(nf)
        t.free()
        return out

    def sphere(self, r, loc=(0, 0, 0), mat="body", segs=20, rings=12, scale=(1, 1, 1), rot=(0, 0, 0),
               smooth=True, exact=False, tone=None):
        t = bmesh.new()
        bmesh.ops.create_uvsphere(t, u_segments=segs, v_segments=rings, radius=r,
                                  matrix=Matrix.Diagonal((*scale, 1.0)))
        m = T(loc, rot)
        return self.absorb(t, mat, smooth, fr=m, exact=exact, tone=tone, matrix=m)

    def torus(self, R, r, loc=(0, 0, 0), mat="body", rot=(0, 0, 0), segs=32, tube=10, arc=360.0,
              smooth=True, matrix=None, tone=None):
        """Ring in the local XY plane."""
        m = matrix if matrix is not None else T(loc, rot)
        full = arc >= 360.0
        n = segs if full else segs + 1
        pts = [m @ Vector((R * math.cos(math.radians(arc) * i / segs), R * math.sin(math.radians(arc) * i / segs),
                           0.0)) for i in range(n)]
        return self.tube(pts, r, mat=mat, segs=tube, closed=full, smooth=smooth, tone=tone)

    def blob(self, r, loc=(0, 0, 0), mat="body", subdiv=3, scale=(1, 1, 1), noise=0.15, noise_scale=1.0,
             smooth=True, flatten_above=None, flatten_below=None, ridged=0.0, tone=None, exact=False):
        """A rock: an icosphere pushed in and out by coherent noise (in units of its radius),
        then scaled. `ridged` mixes in a ridged fractal for craggy faces."""
        t = bmesh.new()
        bmesh.ops.create_icosphere(t, subdivisions=subdiv, radius=1.0)
        rnd = self.model.rnd
        seed = Vector((rnd.uniform(-99, 99), rnd.uniform(-99, 99), rnd.uniform(-99, 99)))
        for v in t.verts:
            n = v.co.normalized()
            p = n * noise_scale + seed
            k = mnoise.fractal(p, 1.0, 2.0, 4) * noise
            if ridged:
                k += (abs(mnoise.noise(p * 1.7)) - 0.25) * ridged
            v.co = n * (1.0 + k)
            v.co = Vector((v.co.x * scale[0] * r, v.co.y * scale[1] * r, v.co.z * scale[2] * r))
            v.co += Vector(loc)
            if flatten_above is not None and v.co.z > flatten_above:
                v.co.z = flatten_above
            if flatten_below is not None and v.co.z < flatten_below:
                v.co.z = flatten_below
        return self.absorb(t, mat, smooth, fr=Matrix.Translation(loc), exact=exact, tone=tone)

    def flame(self, loc, h, r, mat="glow", lean=(0.0, 0.0), segs=16):
        """Teardrop flame: a lathe that tapers to a point, base at loc. lpos is exact:
        x = height above the base (the flame material's gradient runs along it)."""
        prof = [(0.0, 0.0), (r * 0.55, h * 0.05), (r * 0.9, h * 0.16), (r, h * 0.28), (r * 0.9, h * 0.42),
                (r * 0.66, h * 0.58), (r * 0.4, h * 0.74), (r * 0.18, h * 0.89), (0.0, h)]
        faces = self.lathe(prof, loc=loc, mat=mat, segs=segs, smooth=True, cap_bottom=False, cap_top=False,
                           exact=True)
        if any(lean):
            for v in self.verts_of(faces):
                t = (v.co.z - loc[2]) / h
                v.co.x += lean[0] * t * t
                v.co.y += lean[1] * t * t
        return faces

    def slab(self, a, b, y0, y1, t, mat="body", axis="y", bevel=None):
        """Roof slab: a plate whose underside runs along the line a -> b (2D points in the
        plane across the extrusion axis), extruded from y0 to y1 along `axis`, with thickness
        t on the left of a -> b (the outside of a roof)."""
        a, b = Vector(a), Vector(b)
        d = (b - a).normalized()
        nrm = Vector((-d.y, d.x)) * t
        quad = [tuple(a), tuple(b), tuple(b + nrm), tuple(a + nrm)]
        return self.extrude(quad, y0, y1, mat, plane="xz" if axis == "y" else "yz", bevel=bevel)

    # ---- assemblies -------------------------------------------------------

    def planks(self, origin, u, v, width, length, mat="wood", plank=0.14, thick=0.03, gap=0.006,
               jitter=0.004, bevel=None, vary=0.25, end_jitter=0.0, open_faces=""):
        """Boards laid side by side: they run along `v` (length), side by side along `u`
        (width), on the plane through `origin` (its near-left corner); their thickness
        goes along u x v."""
        u, v = Vector(u).normalized(), Vector(v).normalized()
        n = u.cross(v).normalized()
        origin = Vector(origin)
        rnd = self.model.rnd
        x = 0.0
        out = []
        while x < width - 1e-4:
            w = min(plank * (1 + rnd.uniform(-vary, vary)), width - x)
            if width - x - w < plank * 0.35:
                w = width - x
            ln = length - (rnd.uniform(0, end_jitter) if end_jitter else 0.0)
            c = origin + u * (x + w / 2) + v * (ln / 2) + n * (thick / 2 + rnd.uniform(-jitter, jitter))
            m = frame(c, u, v, n)
            out += self.box((max(w - gap, 0.004), ln, thick), mat=mat, matrix=m, bevel=bevel, grain="y",
                            open_faces=open_faces)
            x += w
        return out

    def masonry(self, origin, u, v, width, height, mat="stone", course=(0.26, 0.38), length=(0.45, 0.95),
                depth=0.25, gap=0.012, proud=0.015, jitter=0.006, bevel=0.012, stagger=True,
                open_faces="+y"):
        """A wall face of coursed stone blocks on the plane through `origin` (its lower-left
        corner) spanned by `u` (along the wall) and `v` (up); the face looks along u x v and
        the blocks reach `depth` behind it. (A wall facing Blender +Y: u = (-1, 0, 0),
        v = (0, 0, 1), origin at its +X end.) Each block's local +y is into the wall
        (open_faces '+y' leaves the hidden back out; add '-z' etc. for other hidden sides)."""
        u, v = Vector(u).normalized(), Vector(v).normalized()
        n = u.cross(v).normalized()
        origin = Vector(origin)
        rnd = self.model.rnd
        out = []
        z, row = 0.0, 0
        while z < height - 1e-4:
            h = min(rnd.uniform(*course), height - z)
            if height - z - h < course[0] * 0.5:
                h = height - z
            x = 0.0
            first = True
            while x < width - 1e-4:
                ln = rnd.uniform(*length)
                if first and stagger and row % 2:
                    ln *= 0.5
                first = False
                ln = min(ln, width - x)
                if width - x - ln < length[0] * 0.4:
                    ln = width - x
                p = rnd.uniform(0.0, proud)
                c = origin + u * (x + ln / 2) + v * (z + h / 2) - n * (depth / 2 - p)
                m = frame(c, u, -n, v)  # local x along the wall, y into the wall, z up
                out += self.box((max(ln - gap, 0.01), depth, max(h - gap, 0.01)), mat=mat, matrix=m,
                                bevel=bevel, jitter=jitter, grain="x", open_faces=open_faces)
                x += ln
            z += h
            row += 1
        return out

    def shingles(self, origin, u, v, width, length, mat="roof", tile=(0.24, 0.34), exposure=0.2,
                 thick=0.022, gap=0.006, jitter=0.006, kind="flat", stagger=True, lift=0.0, tone_rows=0.0):
        """Covers a roof slope with overlapping tiles. `origin` is the eave's left end,
        `u` runs along the eave, `v` up the slope; the outside is u x v. Kinds: 'flat'
        (plain tiles / slates), 'scale' (rounded lower end), 'pan' (curved clay pantiles)."""
        u, v = Vector(u).normalized(), Vector(v).normalized()
        n = u.cross(v).normalized()
        origin = Vector(origin)
        rnd = self.model.rnd
        tw, tl = tile
        tilt = math.atan2(thick, exposure)
        ct, st = math.cos(tilt), math.sin(tilt)
        vt = (v * ct + n * st).normalized()    # the tile's own length axis: nose down, tail up
        nt = (n * ct - v * st).normalized()
        rows = max(1, int(math.ceil(length / exposure)))
        out = []
        for j in range(rows):
            off = (tw / 2 if (stagger and j % 2) else 0.0)
            x = -off
            row_tone = rnd.random()
            while x < width - 1e-4:
                x0, x1 = max(x, 0.0), min(x + tw, width)
                x += tw
                w = x1 - x0
                if w < 0.02:
                    continue
                ln = min(tl, length - j * exposure + (tl - exposure))
                base = origin + u * (x0 + w / 2) + v * (j * exposure) + n * (lift + rnd.uniform(0, jitter))
                c = base + vt * (ln / 2) + nt * (thick / 2)
                m = frame(c, u, vt, nt)
                tone = None if not tone_rows else (row_tone * tone_rows + rnd.random() * (1 - tone_rows))
                if kind == "pan":
                    out += self._pantile(m, w - gap, ln, thick, mat, tone)
                elif kind == "scale":
                    out += self._scale_tile(m, w - gap, ln, thick, mat, tone)
                else:
                    out += self.box((w - gap, ln, thick), mat=mat, matrix=m, bevel=0.0, grain="y", tone=tone,
                                    open_faces="-z +y")
        return out

    def _scale_tile(self, m, w, ln, thick, mat, tone):
        hw = w / 2
        r = min(hw, ln * 0.5)
        pts = [(-hw, ln / 2), (-hw, -ln / 2 + r)]
        for i in range(1, 6):
            a = math.pi + math.pi * i / 6
            pts.append((hw * math.cos(a), -ln / 2 + r + r * math.sin(a)))
        pts += [(hw, -ln / 2 + r), (hw, ln / 2)]
        t = bmesh.new()
        top = [t.verts.new((x, y, thick / 2)) for x, y in pts]
        bot = [t.verts.new((x, y, -thick / 2)) for x, y in pts]
        t.faces.new(top)
        k = len(pts)
        for i in range(k - 1):
            t.faces.new((bot[i], bot[i + 1], top[i + 1], top[i]))
        _outward(t)
        return self.absorb(t, mat, False, fr=m @ GRAIN_PERM["y"], tone=tone, matrix=m)

    def _pantile(self, m, w, ln, thick, mat, tone, segs=5):
        """An S-curved clay tile: a raised roll along one side and a shallow pan."""
        hw = w / 2
        t = bmesh.new()
        prof = []
        for i in range(segs + 1):
            s = i / segs
            x = -hw + w * s
            z = thick * (0.5 + 1.6 * math.sin(math.pi * min(1.0, s / 0.45)) if s < 0.45
                         else 0.5 - 0.55 * math.sin(math.pi * (s - 0.45) / 0.55))
            prof.append((x, z))
        top0 = [t.verts.new((x, -ln / 2, z)) for x, z in prof]
        top1 = [t.verts.new((x, ln / 2, z)) for x, z in prof]
        bot0 = [t.verts.new((x, -ln / 2, z - thick)) for x, z in prof]
        for i in range(segs):
            t.faces.new((top0[i], top0[i + 1], top1[i + 1], top1[i]))
            t.faces.new((bot0[i], bot0[i + 1], top0[i + 1], top0[i]))  # the nose
        _outward(t, Vector((0.0, 0.0, -thick)))
        return self.absorb(t, mat, True, fr=m @ GRAIN_PERM["y"], tone=tone, matrix=m)

    def chain(self, p0, p1, link=0.05, r=0.008, mat="iron", segs=6):
        """A chain of oval links from p0 to p1."""
        p0, p1 = Vector(p0), Vector(p1)
        d = p1 - p0
        n = max(1, int(round(d.length / (link * 0.72))))
        m = axis_frame(p0, p1)
        out = []
        for i in range(n):
            c = (i + 0.5) / n * d.length
            pts = []
            for k in range(10):
                a = 2 * math.pi * k / 10
                x, z = link * 0.3 * math.cos(a), link * 0.5 * math.sin(a)
                p = Vector((x, 0, z + c)) if i % 2 == 0 else Vector((0, x, z + c))
                pts.append(m @ p)
            out += self.tube(pts, r, mat=mat, segs=segs, closed=True)
        return out

    def rope(self, pts, r=0.012, mat="rope", segs=8, smooth=True):
        """A rope along a polyline (the rope material twists its strands along lpos.x)."""
        return self.tube(pts, r, mat=mat, segs=segs, smooth=smooth)

    # ---- editing ----------------------------------------------------------

    def displace(self, faces, amount, scale=1.0, axis=None, octaves=3):
        """Pushes the vertices of `faces` along their normals (or `axis`) by coherent noise."""
        self.bm.normal_update()
        rnd = self.model.rnd
        seed = Vector((rnd.uniform(-99, 99), rnd.uniform(-99, 99), rnd.uniform(-99, 99)))
        for v in self.verts_of(faces):
            k = mnoise.fractal(v.co * scale + seed, 1.0, 2.0, octaves) * amount
            v.co += (Vector(axis) if axis is not None else v.normal) * k

    def to_object(self):
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        self.bm.free()
        ob = bpy.data.objects.new(self.name, me)
        bpy.context.scene.collection.objects.link(ob)
        for key in self.mats:
            me.materials.append(self.model.mats[key])
        return ob


# --------------------------------------------------------------------------
# shader node graphs
# --------------------------------------------------------------------------


class G:
    """Helper for building shader node graphs. Sockets or Python values go anywhere."""

    def __init__(self, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.nt = self.m.node_tree
        self.n = self.nt.nodes
        self.l = self.nt.links
        self.bsdf = self.n["Principled BSDF"]
        self.bsdf.inputs["Specular IOR Level"].default_value = 0.5
        self._x = -300

    def node(self, t, **props):
        nd = self.n.new(t)
        nd.location = (self._x, 0)
        self._x -= 40
        for k, v in props.items():
            setattr(nd, k, v)
        return nd

    def val(self, sock, v):
        if isinstance(v, bpy.types.NodeSocket):
            self.l.new(v, sock)
        elif isinstance(v, str):
            sock.default_value = col(v)
        else:
            sock.default_value = v

    # coordinates and attributes
    def lpos(self):
        return self.node("ShaderNodeAttribute", attribute_type="GEOMETRY", attribute_name="lpos").outputs["Vector"]

    def rnd(self):
        return self.node("ShaderNodeAttribute", attribute_type="GEOMETRY", attribute_name="rnd").outputs["Fac"]

    def objpos(self):
        return self.node("ShaderNodeTexCoord").outputs["Object"]

    def normal(self):
        return self.node("ShaderNodeNewGeometry").outputs["Normal"]

    def mapping(self, vec, scale=(1, 1, 1), rot=(0, 0, 0), loc=(0, 0, 0)):
        mp = self.node("ShaderNodeMapping")
        self.l.new(vec, mp.inputs["Vector"])
        mp.inputs["Scale"].default_value = scale
        mp.inputs["Rotation"].default_value = rot
        mp.inputs["Location"].default_value = loc
        return mp.outputs["Vector"]

    def xyz(self, vec):
        s = self.node("ShaderNodeSeparateXYZ")
        self.l.new(vec, s.inputs[0])
        return s.outputs[0], s.outputs[1], s.outputs[2]

    def combine(self, x=0.0, y=0.0, z=0.0):
        c = self.node("ShaderNodeCombineXYZ")
        for sock, v in zip(c.inputs, (x, y, z)):
            self.val(sock, v)
        return c.outputs[0]

    def wall_coords(self):
        """(x + y, z, 0): a brick pattern that works on walls facing X as well as Y."""
        x, y, z = self.xyz(self.objpos())
        return self.combine(self.math("ADD", x, y), z, 0.0)

    def cyl_coords(self, radius=1.0):
        """(angle * radius, z, r): for towers and domes about the model's Z axis."""
        x, y, z = self.xyz(self.objpos())
        ang = self.math("ARCTAN2", y, x)
        return self.combine(self.math("MULTIPLY", ang, radius), z, 0.0)

    # textures
    def noise(self, vec, scale=5.0, detail=4.0, rough=0.5, distort=0.0, out="Fac"):
        nd = self.node("ShaderNodeTexNoise")
        if vec is not None:
            self.l.new(vec, nd.inputs["Vector"])
        self.val(nd.inputs["Scale"], scale)
        nd.inputs["Detail"].default_value = detail
        nd.inputs["Roughness"].default_value = rough
        nd.inputs["Distortion"].default_value = distort
        return nd.outputs[out]

    def voronoi(self, vec, scale=5.0, feature="F1", out="Distance", rand=1.0):
        nd = self.node("ShaderNodeTexVoronoi", feature=feature)
        if vec is not None:
            self.l.new(vec, nd.inputs["Vector"])
        self.val(nd.inputs["Scale"], scale)
        nd.inputs["Randomness"].default_value = rand
        return nd.outputs[out]

    def wave(self, vec, scale=5.0, distort=0.0, detail=2.0, dscale=1.0, direction="X", profile="SIN"):
        nd = self.node("ShaderNodeTexWave", wave_type="BANDS", wave_profile=profile)
        nd.bands_direction = direction
        if vec is not None:
            self.l.new(vec, nd.inputs["Vector"])
        self.val(nd.inputs["Scale"], scale)
        self.val(nd.inputs["Distortion"], distort)
        nd.inputs["Detail"].default_value = detail
        nd.inputs["Detail Scale"].default_value = dscale
        return nd.outputs["Fac"]

    def brick(self, vec, width=0.22, height=0.07, mortar=0.012, offset=0.5, smooth=0.15):
        """Brick pattern in the vector's XY plane, sizes in the vector's units. Returns the node
        (outputs 'Color': per-brick random grey, 'Fac': 1 in the mortar)."""
        nd = self.node("ShaderNodeTexBrick", offset=offset)
        self.l.new(vec, nd.inputs["Vector"])
        nd.inputs["Scale"].default_value = 1.0
        nd.inputs["Mortar Size"].default_value = mortar
        nd.inputs["Mortar Smooth"].default_value = smooth
        nd.inputs["Bias"].default_value = 0.0
        nd.inputs["Brick Width"].default_value = width
        nd.inputs["Row Height"].default_value = height
        nd.inputs["Color1"].default_value = (0, 0, 0, 1)
        nd.inputs["Color2"].default_value = (1, 1, 1, 1)
        nd.inputs["Mortar"].default_value = (0.5, 0.5, 0.5, 1)
        return nd

    # maths
    def math(self, op, a, b=0.0, clamp=False):
        nd = self.node("ShaderNodeMath", operation=op, use_clamp=clamp)
        self.val(nd.inputs[0], a)
        self.val(nd.inputs[1], b)
        return nd.outputs[0]

    def add(self, a, b):
        return self.math("ADD", a, b)

    def mul(self, a, b):
        return self.math("MULTIPLY", a, b)

    def sub(self, a, b):
        return self.math("SUBTRACT", a, b)

    def inv(self, a):
        return self.math("SUBTRACT", 1.0, a)

    def maprange(self, v, a, b, c=0.0, d=1.0, smooth=False):
        nd = self.node("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP" if smooth else "LINEAR", clamp=True)
        self.val(nd.inputs["Value"], v)
        self.val(nd.inputs["From Min"], a)
        self.val(nd.inputs["From Max"], b)
        self.val(nd.inputs["To Min"], c)
        self.val(nd.inputs["To Max"], d)
        return nd.outputs["Result"]

    def mix(self, fac, a, b, blend="MIX"):
        nd = self.node("ShaderNodeMix", data_type="RGBA", blend_type=blend, clamp_result=True, clamp_factor=True)
        self.val(nd.inputs[0], fac)
        self.val(nd.inputs[6], a)
        self.val(nd.inputs[7], b)
        return nd.outputs[2]

    def mixf(self, fac, a, b):
        nd = self.node("ShaderNodeMix", data_type="FLOAT", clamp_factor=True)
        self.val(nd.inputs[0], fac)
        self.val(nd.inputs[2], a)
        self.val(nd.inputs[3], b)
        return nd.outputs[0]

    def hsv(self, color, hue=0.5, sat=1.0, value=1.0):
        nd = self.node("ShaderNodeHueSaturation")
        self.val(nd.inputs["Hue"], hue)
        self.val(nd.inputs["Saturation"], sat)
        self.val(nd.inputs["Value"], value)
        self.val(nd.inputs["Color"], color)
        return nd.outputs["Color"]

    def ramp(self, v, stops, interp="LINEAR"):
        """stops: [(position, colour), ...] with colours as '#hex' or linear tuples."""
        nd = self.node("ShaderNodeValToRGB")
        self.val(nd.inputs[0], v)
        nd.color_ramp.interpolation = interp
        el = nd.color_ramp.elements
        while len(el) < len(stops):
            el.new(0.5)
        for e, (p, c) in zip(el, stops):
            e.position = p
            e.color = col(c)
        return nd.outputs["Color"]

    def ao(self, dist=0.06):
        nd = self.node("ShaderNodeAmbientOcclusion", samples=3)
        nd.inputs["Distance"].default_value = dist
        return nd.outputs["AO"]

    def bump(self, height, strength=0.3, dist=0.003, normal=None):
        nd = self.node("ShaderNodeBump")
        self.val(nd.inputs["Height"], height)
        nd.inputs["Strength"].default_value = strength
        nd.inputs["Distance"].default_value = dist
        if normal is not None:
            self.l.new(normal, nd.inputs["Normal"])
        return nd.outputs["Normal"]

    def out(self, color=None, rough=None, metal=None, normal=None, emit=None, emit_strength=None):
        names = (("Base Color", color), ("Roughness", rough), ("Metallic", metal), ("Normal", normal),
                 ("Emission Color", emit), ("Emission Strength", emit_strength))
        for nm, v in names:
            if v is not None:
                self.val(self.bsdf.inputs[nm], v)
        return self.m


# --------------------------------------------------------------------------
# materials
# --------------------------------------------------------------------------

_mat_count = [0]


def _name(kind):
    _mat_count[0] += 1
    return f"{kind}_{_mat_count[0]}"


def surface(color, *, color2=None, mottle=0.5, mottle_scale=2.5, tone=0.10, hue=0.0,
            grain=0.0, grain_stretch=(1.2, 24.0, 24.0), grain_color=None,
            speckle=0.0, speckle_scale=90.0, speckle_color="#0c0a08",
            wear=0.0, wear_color=None, wear_scale=4.0,
            rust=0.0, rust_color="#6e3a1e", rust_scale=5.0,
            moss=0.0, moss_color="#46552f",
            damp=0.0, damp_height=0.35,
            dirt=0.6, dirt_color="#17130f", dirt_dist=0.06,
            cracks=0.0, crack_scale=5.0,
            rough=0.8, rough_var=0.12, metal=0.0,
            bump=0.25, bump_scale=40.0, bump_dist=0.003,
            coords="lpos", name=None):
    """The general weathered surface: stone, plaster, wood, iron, clay, paint ...

    color / color2    base colour and a second tone it drifts to in broad patches (mottle)
    tone, hue         per-piece variation in value / hue (every primitive has its own "rnd")
    grain             streaks along each piece's own length (wood); grain_color darkens them
    speckle           fine dark flecks (stone, soot)
    wear              worn patches toward wear_color, and smoother
    rust              rusty patches that gather in crevices (kills metallic)
    moss              growth on faces that point up
    damp              darker, glossier band near the model's base (z < damp_height)
    dirt              grime where ambient occlusion is strong (crevices, joints, corners)
    cracks            thin dark cracks (plaster)
    rough, rough_var  roughness and its noise;  metal: metallic
    bump              strength of the fine surface relief (also from grain and cracks)
    coords            'lpos' (per piece) or 'object' (continuous over the model)
    """
    g = G(name or _name("surface"))
    v = g.lpos() if coords == "lpos" else g.objpos()
    obj = g.objpos()
    rnd = g.rnd()
    c = col(color)
    if color2 is not None:
        m = g.maprange(g.noise(v, mottle_scale, 5, 0.6), 0.32, 0.68, smooth=True)
        c = g.mix(g.mul(m, mottle), c, col(color2))
    # always a little broad value drift, so nothing is a flat fill
    drift = g.noise(v, mottle_scale * 3.3, 4, 0.6)
    c = g.mix(1.0, c, g.maprange(drift, 0.25, 0.75, 0.86, 1.08), blend="MULTIPLY")
    height = g.noise(v, bump_scale, 4, 0.6)
    r = g.add(rough, g.mul(g.sub(g.noise(v, mottle_scale * 4.1, 3, 0.6), 0.5), rough_var * 2))
    if grain > 0:
        gn = g.noise(g.mapping(v, scale=grain_stretch), 5.0, 5, 0.65, distort=0.8)
        gm = g.maprange(gn, 0.3, 0.72, smooth=True)
        c = g.mix(g.mul(gm, grain), c, col(grain_color) if grain_color else g.mix(1.0, c, (0.45, 0.42, 0.4, 1), "MULTIPLY"))
        fine = g.noise(g.mapping(v, scale=(grain_stretch[0] * 2, grain_stretch[1] * 4, grain_stretch[2] * 4)), 6.0, 3, 0.6)
        height = g.add(g.mul(height, 0.4), g.add(g.mul(gn, 0.9), g.mul(fine, 0.5)))
    if tone > 0 or hue > 0:
        c = g.hsv(c, hue=g.add(0.5, g.mul(g.sub(rnd, 0.5), hue)),
                  value=g.add(1.0, g.mul(g.sub(rnd, 0.5), tone * 2)))
    if speckle > 0:
        sp = g.maprange(g.noise(v, speckle_scale, 2, 0.5), 0.6, 0.7)
        c = g.mix(g.mul(sp, speckle), c, col(speckle_color))
    if wear > 0:
        wm = g.maprange(g.noise(v, wear_scale, 5, 0.7), 0.48, 0.66, smooth=True)
        wc = col(wear_color) if wear_color else g.mix(1.0, c, (1.5, 1.45, 1.4, 1), "MULTIPLY")
        c = g.mix(g.mul(wm, wear), c, wc)
        r = g.sub(r, g.mul(wm, wear * 0.15))
    metal_s = metal
    if rust > 0:
        crev = g.inv(g.ao(0.04))
        rm = g.maprange(g.add(g.noise(v, rust_scale, 6, 0.7), g.mul(crev, 0.5)), 0.58 - rust * 0.2, 0.8 - rust * 0.1,
                        smooth=True)
        rc = g.mix(g.noise(v, rust_scale * 6, 3, 0.6), scale_col(rust_color, 0.6), scale_col(rust_color, 1.5))
        c = g.mix(rm, c, rc)
        r = g.mixf(rm, r, 0.92)
        metal_s = g.mul(metal, g.inv(rm))
        height = g.add(height, g.mul(rm, 0.6))
    if cracks > 0:
        wv = g.mix(0.25, v, g.noise(v, crack_scale * 2, 3, 0.5, out="Color"))
        cd = g.voronoi(wv, crack_scale, "DISTANCE_TO_EDGE")
        gate = g.maprange(g.noise(v, crack_scale * 0.4, 3, 0.5), 0.45, 0.6)
        cm = g.mul(g.inv(g.maprange(cd, 0.0, 0.018)), gate)
        c = g.mix(g.mul(cm, cracks), c, (0.03, 0.025, 0.02, 1))
        height = g.sub(height, g.mul(cm, 3.0 * cracks))
    if moss > 0:
        _, _, nz = g.xyz(g.normal())
        up = g.maprange(nz, 0.15, 0.75, smooth=True)
        mm = g.mul(up, g.maprange(g.noise(obj, 2.2, 5, 0.65), 0.5 - 0.3 * moss, 0.72 - 0.3 * moss, smooth=True))
        mc = g.mix(g.noise(obj, 30.0, 3, 0.6), scale_col(moss_color, 0.6), scale_col(moss_color, 1.35))
        c = g.mix(mm, c, mc)
        r = g.mixf(mm, r, 0.97)
        height = g.add(height, g.mul(mm, 0.8))
    if damp > 0:
        _, _, oz = g.xyz(obj)
        dz = g.add(oz, g.mul(g.sub(g.noise(obj, 3.0, 4, 0.6), 0.5), damp_height * 0.9))
        dm = g.mul(g.inv(g.maprange(dz, 0.0, damp_height, smooth=True)), damp)
        c = g.mix(g.mul(dm, 0.55), c, g.mix(1.0, c, (0.35, 0.37, 0.36, 1), "MULTIPLY"))
        r = g.sub(r, g.mul(dm, 0.3))
    if dirt > 0:
        occ = g.inv(g.ao(dirt_dist))
        dn = g.maprange(g.noise(obj, 6.0, 4, 0.6), 0.2, 0.8, 0.5, 1.3)
        dmask = g.math("MULTIPLY", g.maprange(occ, 0.12, 0.7, smooth=True), g.mul(dn, dirt), clamp=True)
        c = g.mix(dmask, c, col(dirt_color))
        r = g.add(r, g.mul(dmask, 0.12))
    r = g.math("MAXIMUM", g.math("MINIMUM", r, 1.0), 0.04)
    return g.out(color=c, rough=r, metal=metal_s, normal=g.bump(height, bump, bump_dist))


def wood(color="#7a5536", *, dark=None, tone=0.2, grain=0.65, wear=0.0, wear_color=None, dirt=0.7, damp=0.0,
         moss=0.0, rough=0.78, bump=0.45, **kw):
    """Sawn timber: grain along each piece's length, every board its own shade."""
    return surface(color, color2=dark or scale_col(color, 0.7), mottle=0.5, mottle_scale=1.5, tone=tone, hue=0.03,
                   grain=grain, wear=wear, wear_color=wear_color, dirt=dirt, damp=damp, moss=moss, rough=rough,
                   rough_var=0.1, bump=bump, bump_scale=60.0, bump_dist=0.004, name=_name("wood"), **kw)


def painted_wood(color, *, chips=0.35, under="#6b5038", tone=0.08, dirt=0.6, rough=0.6, **kw):
    """Paint over wood: faint grain, chips and worn patches showing the timber."""
    return surface(color, color2=scale_col(color, 0.8), mottle=0.4, tone=tone, grain=0.18, wear=chips, wear_color=under,
                   wear_scale=7.0, dirt=dirt, rough=rough, bump=0.3, bump_scale=70.0, name=_name("paint"), **kw)


def stone(color="#7a746b", *, color2=None, tone=0.16, speckle=0.35, moss=0.0, damp=0.0, dirt=0.75, rough=0.9,
          bump=0.5, **kw):
    """Dressed stone blocks / paving: mottled, flecked, each block its own shade."""
    return surface(color, color2=color2 or scale_col(color, 0.72), mottle=0.6, mottle_scale=4.0, tone=tone, hue=0.02,
                   speckle=speckle, moss=moss, damp=damp, dirt=dirt, rough=rough, rough_var=0.1, bump=bump,
                   bump_scale=55.0, bump_dist=0.004, name=_name("stone"), **kw)


def rock(color="#5c5850", *, color2="#3f3d3a", moss=0.5, damp=0.6, damp_height=0.5, **kw):
    """Natural rock: continuous over the model, strata, moss on top, wet at the waterline."""
    return surface(color, color2=color2, mottle=0.8, mottle_scale=0.9, tone=0.0, speckle=0.3, speckle_scale=40.0,
                   moss=moss, damp=damp, damp_height=damp_height, dirt=0.8, dirt_dist=0.25, cracks=0.5, crack_scale=1.6,
                   rough=0.92, bump=0.9, bump_scale=9.0, bump_dist=0.03, coords="object", name=_name("rock"), **kw)


def plaster(color="#ffffff", *, cracks=0.35, dirt=0.55, damp=0.5, tone=0.0, stain="#b9b3a6", **kw):
    """Lime-washed wall: blotchy, cracked, grimy under sills and damp at the foot. For a part
    the game tints, leave the colour white: the tint is the material's colour factor."""
    return surface(color, color2=stain, mottle=0.3, mottle_scale=1.6, tone=tone, cracks=cracks, crack_scale=3.2,
                   dirt=dirt, dirt_dist=0.14, damp=damp, damp_height=0.5, rough=0.9, rough_var=0.08, bump=0.35,
                   bump_scale=28.0, bump_dist=0.004, coords="object", name=_name("plaster"), **kw)


def roof_tiles(color="#ffffff", *, tone=0.3, moss=0.25, dirt=0.7, hue=0.04, color2=None, **kw):
    """Clay tiles or slates (geometry from Part.shingles): every tile its own shade, moss and
    soot. White for a part the game tints."""
    return surface(color, color2=color2 or scale_col(color, 0.7), mottle=0.5, mottle_scale=6.0, tone=tone, hue=hue,
                   moss=moss, dirt=dirt, dirt_dist=0.05, rough=0.82, rough_var=0.12, bump=0.4, bump_scale=50.0,
                   name=_name("tiles"), **kw)


def iron(color="#2c2e33", *, rust=0.45, rough=0.5, metal=0.85, tone=0.04, dirt=0.4, **kw):
    """Wrought / cast iron: dark, a little rusty where water sits."""
    return surface(color, mottle=0.0, tone=tone, rust=rust, dirt=dirt, rough=rough, rough_var=0.18, metal=metal,
                   bump=0.3, bump_scale=45.0, bump_dist=0.002, name=_name("iron"), **kw)


def brass(color="#b8873c", *, tarnish=0.5, rough=0.32, **kw):
    """Brass / copper: polished on the open faces, dark tarnish in the creases."""
    return surface(color, color2=scale_col(color, 0.6), mottle=0.5, mottle_scale=5.0, tone=0.04, dirt=tarnish * 1.6,
                   dirt_color="#2a2416", dirt_dist=0.03, rough=rough, rough_var=0.2, metal=1.0, bump=0.12,
                   bump_scale=80.0, bump_dist=0.001, name=_name("brass"), **kw)


def clay(color="#b8653a", *, glaze=0.0, **kw):
    """Fired clay / terracotta; glaze 0..1 makes it glossy."""
    return surface(color, color2=scale_col(color, 0.75), mottle=0.6, mottle_scale=4.0, tone=0.08, speckle=0.2,
                   dirt=0.6, rough=0.85 - 0.6 * glaze, rough_var=0.1, bump=0.3, bump_scale=60.0, name=_name("clay"), **kw)


def wax(color="#efe3c8", **kw):
    return surface(color, color2=scale_col(color, 0.85), mottle=0.4, tone=0.05, dirt=0.35, dirt_color="#5a4a30",
                   rough=0.45, rough_var=0.08, bump=0.08, name=_name("wax"), **kw)


def cloth(color="#d9cdb0", *, weave=260.0, dirt=0.5, **kw):
    """Canvas / sailcloth / net: a woven bump, soft folds from the geometry."""
    g_mat = surface(color, color2=scale_col(color, 0.8), mottle=0.5, mottle_scale=3.0, tone=0.06, dirt=dirt,
                    rough=0.95, rough_var=0.03, bump=0.35, bump_scale=weave, bump_dist=0.002, name=_name("cloth"), **kw)
    return g_mat


def rope_mat(color="#9c8564", *, twist=120.0, **kw):
    """Laid rope: diagonal strands along the tube (Part.rope / Part.tube)."""
    g = G(_name("rope"))
    v = g.lpos()
    x, y, _ = g.xyz(v)
    ph = g.add(g.mul(x, twist), g.mul(y, twist * 1.6))
    strand = g.maprange(g.math("SINE", ph), -1.0, 1.0)
    fibre = g.noise(g.mapping(v, scale=(6.0, 60.0, 60.0)), 20.0, 3, 0.6)
    c = g.mix(strand, scale_col(color, 0.5), scale_col(color, 1.15))
    c = g.mix(g.mul(fibre, 0.4), c, scale_col(color, 0.7))
    occ = g.inv(g.ao(0.04))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.15, 0.7), 0.6, clamp=True), c, (0.02, 0.015, 0.01, 1))
    h = g.add(strand, g.mul(fibre, 0.3))
    return g.out(color=c, rough=0.95, metal=0.0, normal=g.bump(h, 0.8, 0.004))


def bricks(color="#9a5236", color2="#6e3526", *, mortar="#a09886", size=(0.215, 0.07), joint=0.012, dirt=0.7,
           damp=0.4, coords="wall", radius=1.0, moss=0.0, soot=0.0, white=False):
    """Brickwork drawn on flat or round walls (no geometry per brick). coords 'wall': vertical
    walls facing X or Y; 'cyl': a tower / dome about the model's Z axis (give its radius).
    white=True bakes the bricks as neutral detail for a part the game tints."""
    g = G(_name("bricks"))
    v = g.wall_coords() if coords == "wall" else g.cyl_coords(radius)
    obj = g.objpos()
    bn = g.brick(v, size[0], size[1], joint)
    per = bn.outputs["Color"]                      # per-brick random grey
    mort = bn.outputs["Fac"]
    if white:
        base = g.mix(per, (0.55, 0.55, 0.55, 1), (1.0, 1.0, 1.0, 1))
    else:
        base = g.mix(per, col(color2), col(color))
    n = g.noise(obj, 14.0, 4, 0.6)
    base = g.mix(1.0, base, g.maprange(n, 0.2, 0.8, 0.78, 1.12), "MULTIPLY")
    c = g.mix(mort, base, col(mortar) if not white else (0.75, 0.75, 0.75, 1))
    r = g.mixf(mort, g.maprange(per, 0, 1, 0.78, 0.92), 0.97)
    h = g.add(g.mul(g.inv(mort), 1.0), g.mul(g.noise(obj, 90.0, 3, 0.6), 0.25))
    if soot > 0:
        _, _, oz = g.xyz(obj)
        sm = g.mul(g.maprange(g.noise(obj, 1.5, 4, 0.6), 0.35, 0.7, smooth=True), soot)
        c = g.mix(sm, c, (0.02, 0.018, 0.016, 1))
    if damp > 0:
        _, _, oz = g.xyz(obj)
        dz = g.add(oz, g.mul(g.sub(g.noise(obj, 3.0, 4, 0.6), 0.5), 0.4))
        dm = g.mul(g.inv(g.maprange(dz, 0.0, 0.5, smooth=True)), damp)
        c = g.mix(g.mul(dm, 0.5), c, g.mix(1.0, c, (0.35, 0.37, 0.36, 1), "MULTIPLY"))
        r = g.sub(r, g.mul(dm, 0.25))
    if moss > 0:
        mm = g.mul(mort, g.maprange(g.noise(obj, 2.0, 4, 0.6), 0.5, 0.7))
        c = g.mix(g.mul(mm, moss), c, col("#46552f"))
    if dirt > 0:
        occ = g.inv(g.ao(0.15))
        dmask = g.math("MULTIPLY", g.maprange(occ, 0.12, 0.7, smooth=True), dirt, clamp=True)
        c = g.mix(dmask, c, (0.012, 0.01, 0.008, 1))
    return g.out(color=c, rough=r, metal=0.0, normal=g.bump(h, 0.7, 0.006))


def ground(color="#3a4a32", color2="#4f5a36", *, dirt_color="#4a3f30", rock_color="#5c5850"):
    """Hillside: grass in two tones with bare earth patches; rock where it is steep."""
    g = G(_name("ground"))
    obj = g.objpos()
    n1 = g.noise(obj, 0.25, 5, 0.6)
    n2 = g.noise(obj, 2.5, 5, 0.65)
    n3 = g.noise(obj, 30.0, 3, 0.6)
    c = g.mix(g.maprange(n1, 0.35, 0.65, smooth=True), col(color), col(color2))
    c = g.mix(g.mul(g.maprange(n2, 0.55, 0.75, smooth=True), 0.7), c, col(dirt_color))
    c = g.mix(1.0, c, g.maprange(n3, 0.2, 0.8, 0.75, 1.2), "MULTIPLY")
    _, _, nz = g.xyz(g.normal())
    steep = g.inv(g.maprange(g.add(nz, g.mul(g.sub(n2, 0.5), 0.25)), 0.72, 0.86, smooth=True))
    rc = g.mix(g.noise(obj, 4.0, 5, 0.7), scale_col(rock_color, 0.6), scale_col(rock_color, 1.2))
    c = g.mix(steep, c, rc)
    occ = g.inv(g.ao(0.6))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.1, 0.7), 0.6, clamp=True), c, (0.01, 0.012, 0.008, 1))
    h = g.add(g.mul(n3, 0.6), g.mul(g.noise(obj, 6.0, 4, 0.6), 0.8))
    return g.out(color=c, rough=g.mixf(steep, 0.97, 0.9), metal=0.0, normal=g.bump(h, 0.7, 0.03))


def foliage(color="#2c4232", color2="#3c5a3a"):
    """Pine needles / leaves: clumpy two-tone green, lighter toward the tips of each piece."""
    g = G(_name("foliage"))
    obj = g.objpos()
    v = g.lpos()
    rnd = g.rnd()
    n = g.noise(obj, 9.0, 4, 0.7)
    c = g.mix(g.maprange(n, 0.3, 0.7, smooth=True), col(color), col(color2))
    c = g.hsv(c, hue=g.add(0.5, g.mul(g.sub(rnd, 0.5), 0.05)), value=g.add(1.0, g.mul(g.sub(rnd, 0.5), 0.5)))
    occ = g.inv(g.ao(0.35))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.1, 0.75), 0.8, clamp=True), c, (0.004, 0.008, 0.005, 1))
    h = g.noise(g.mapping(v, scale=(8.0, 40.0, 40.0)), 12.0, 3, 0.7)
    return g.out(color=c, rough=0.95, metal=0.0, normal=g.bump(h, 0.8, 0.02))


def flame_mat(height, radius):
    """For glow parts made with Part.flame: white-hot core, amber body, red tip. The game
    multiplies this by the lamp's glow colour (base colour and emissive)."""
    g = G(_name("flame"))
    x, y, z = g.xyz(g.lpos())                      # x = height above the base (lathe: axis is lpos.x)
    t = g.maprange(x, 0.0, height)
    rad = g.maprange(g.math("SQRT", g.add(g.mul(y, y), g.mul(z, z))), 0.0, radius)
    core = g.ramp(t, [(0.0, (0.25, 0.3, 0.9, 1)), (0.1, (1.0, 0.95, 0.8, 1)), (0.45, (1.0, 0.9, 0.62, 1)),
                      (0.8, (1.0, 0.55, 0.22, 1)), (1.0, (0.85, 0.2, 0.05, 1))])
    edge = g.mix(g.maprange(rad, 0.55, 1.0, smooth=True), core, g.mix(1.0, core, (1.0, 0.62, 0.3, 1), "MULTIPLY"))
    return g.out(color=edge, rough=0.6, metal=0.0)


def ember_mat():
    """Glowing coals / a furnace mouth: mottled white-orange."""
    g = G(_name("ember"))
    obj = g.objpos()
    n = g.noise(obj, 14.0, 5, 0.7)
    c = g.ramp(n, [(0.25, (0.5, 0.12, 0.03, 1)), (0.5, (1.0, 0.5, 0.15, 1)), (0.72, (1.0, 0.92, 0.7, 1))])
    return g.out(color=c, rough=0.8, metal=0.0)


def window_mat(width, height, *, curtains=True, warm=1.0):
    """A window pane (glow part; make the pane with box(..., grain='x', exact=True) so lpos is
    x across, z up, origin at its centre). Drawn as the lit room seen through the glass:
    bright middle, gathered curtains at the sides, a pelmet across the top. Dark when the
    game has the lamp off, a cosy pattern when it is lit."""
    g = G(_name("window"))
    x, y, z = g.xyz(g.lpos())
    u = g.maprange(g.math("ABSOLUTE", x), 0.0, width / 2)      # 0 centre .. 1 side
    w = g.maprange(z, -height / 2, height / 2)                  # 0 sill .. 1 top
    # the room's glow: a soft lamp low in the middle
    d = g.math("SQRT", g.add(g.mul(u, g.mul(u, 0.8)), g.mul(g.sub(w, 0.35), g.mul(g.sub(w, 0.35), 1.2))))
    room = g.maprange(d, 0.0, 1.0, 1.0, 0.55, smooth=True)
    c = g.mix(room, (0.5, 0.36, 0.22, 1), (1.0, 0.93, 0.8, 1))
    if curtains:
        sway = g.mul(g.math("SINE", g.mul(w, 9.0)), 0.035)
        edge = g.add(0.56, g.add(g.mul(w, 0.22), sway))          # curtains gathered: wider at the top
        cm = g.maprange(u, g.sub(edge, 0.03), g.add(edge, 0.03), smooth=True)
        fold = g.maprange(g.math("SINE", g.mul(x, 150.0)), -1, 1, 0.45, 0.8)
        cc = g.mix(fold, (0.32, 0.16, 0.09, 1), (0.85, 0.52, 0.3, 1))
        c = g.mix(cm, c, cc)
        pel = g.maprange(w, 0.86, 0.9, smooth=True)
        c = g.mix(pel, c, (0.4, 0.2, 0.11, 1))
    occ = g.inv(g.ao(0.05))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.2, 0.9), 0.5, clamp=True), c, (0.1, 0.06, 0.04, 1))
    return g.out(color=c, rough=0.12, metal=0.0)


def lamp_glass(*, bands=0.0, band_scale=40.0, hot=0.5, axis="z"):
    """Glass of a lamp head (glow part): brightest at the mantle's height (`hot`, 0..1 up
    the part in object space is not known here, so it uses lpos.x along a lathe's axis or
    object Z bands). bands > 0 draws lens rings (a lighthouse lens)."""
    g = G(_name("lampglass"))
    v = g.lpos()
    obj = g.objpos()
    n = g.noise(obj, 25.0, 3, 0.6)
    c = g.mix(g.maprange(n, 0.3, 0.7), (0.82, 0.8, 0.75, 1), (1.0, 1.0, 1.0, 1))
    if bands > 0:
        _, _, oz = g.xyz(obj)
        b = g.maprange(g.math("SINE", g.mul(oz, band_scale)), -1, 1, 1.0 - bands, 1.0)
        c = g.mix(1.0, c, b, "MULTIPLY")
    occ = g.inv(g.ao(0.04))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.3, 0.9), 0.45, clamp=True), c, (0.25, 0.2, 0.15, 1))
    return g.out(color=c, rough=0.1, metal=0.0)


def paper_mat(color="#ffffff"):
    """Lantern paper (glow part): fibres, a brighter belly where the candle sits."""
    g = G(_name("paper"))
    v = g.lpos()
    obj = g.objpos()
    fib = g.noise(g.mapping(obj, scale=(40.0, 40.0, 6.0)), 8.0, 4, 0.7)
    c = g.mix(g.maprange(fib, 0.3, 0.7), scale_col(color, 0.72), col(color))
    occ = g.inv(g.ao(0.03))
    c = g.mix(g.math("MULTIPLY", g.maprange(occ, 0.2, 0.8), 0.6, clamp=True), c, (0.3, 0.14, 0.06, 1))
    return g.out(color=c, rough=0.85, metal=0.0, normal=g.bump(fib, 0.2, 0.002))


def flat(color, rough=0.7, metal=0.0):
    """A plain colour (rarely the right choice: prefer surface())."""
    g = G(_name("flat"))
    return g.out(color=col(color), rough=rough, metal=metal)


# --------------------------------------------------------------------------
# model
# --------------------------------------------------------------------------


class Model:
    """Collects parts and materials, then bakes and exports them.

    tex       atlas size in pixels (512 / 1024 / 2048); 0 = no textures, plain colour factors
    bevel     default chamfer of boxes and prisms, metres
    ground    z of the ground the model stands on (darkens its foot in the bake), or None
              for things that hang or float
    ao_dist   reach of the baked ambient occlusion, metres
    """

    def __init__(self, name, tex=1024, bevel=0.008, ground=0.0, ao_dist=0.6, smooth_angle=38.0):
        reset_scene()
        _mat_count[0] = 0
        self.name = name
        self.tex = tex
        self.bevel = bevel
        self.ground = ground
        self.ao_dist = ao_dist
        self.smooth_angle = smooth_angle
        self.rnd = random.Random(name)
        self.mats = {}
        self.density = {}     # material key -> texel density factor
        self.parts = []
        self.spec = {}        # part name -> export material spec
        self.body = self.part(name)

    def mat(self, key, material, density=1.0):
        """Registers an authoring material under `key` (use it as mat= in primitives)."""
        self.mats[key] = material
        if density != 1.0:
            self.density[key] = density
        return key

    def part(self, name, tint=None, glow=None, glow_strength=0.0, base=None, rough=None):
        """A new output node.
        tint   '#hex': the part is baked as neutral detail and this is its base colour factor
               (walls / roof / hull, which the game re-tints per instance)
        glow   '#hex' emissive colour: a part the game lights (name it glow / glow_N);
               glow_strength is its emissive strength in the file (the game drives it)
        base   '#hex' base colour factor of a glow part (its unlit colour)"""
        p = Part(self, name, len(self.parts))
        self.parts.append(p)
        self.spec[name] = {"tint": tint, "glow": glow, "glow_strength": glow_strength, "base": base}
        return p

    def glow_part(self, name="glow", color="#ffb24a", strength=6.0, base="#ffd9a0"):
        return self.part(name, glow=color, glow_strength=strength, base=base)

    # ---- export -----------------------------------------------------------

    def export(self, outdir, tex_dir=None):
        t0 = time.time()
        sc = bpy.context.scene
        res = max(64, int(self.tex * RES_SCALE))
        parts = [p for p in self.parts if len(p.bm.faces)]
        names = [p.name for p in parts]
        ids = {p.name: p.index for p in parts}
        objs = [p.to_object() for p in parts]
        ob = _join(objs, self.name + "_bake")
        _triangulate(ob)
        _shade(ob, self.smooth_angle)
        tris = len(ob.data.polygons)
        paths = None
        if self.tex:
            _unwrap(ob, res, self.density, {k: i for i, k in enumerate(_slot_keys(ob, self.mats))})
            tmp = tex_dir or tempfile.mkdtemp(prefix="lamplit_tex_")
            tinted = [ids[n] for n in names if self.spec.get(n, {}).get("tint")]
            glowing = [ids[n] for n in names if self.spec.get(n, {}).get("glow")]
            paths = _bake_all(ob, res, self.name, tmp, self.ground, self.ao_dist, tinted, glowing)
        out_objs = _split_parts(ob, names, ids, self.name)
        mats = _export_materials(out_objs, paths, self.name, self.spec)
        path = os.path.join(outdir, self.name + ".glb")
        bpy.context.view_layer.update()
        for o in bpy.context.scene.objects:
            o.select_set(o in out_objs)
        bpy.context.view_layer.objects.active = out_objs[0]
        bpy.ops.export_scene.gltf(
            filepath=path, export_format="GLB", export_yup=True, export_apply=True, use_selection=True,
            export_materials="EXPORT", export_image_format="AUTO", export_texcoords=bool(self.tex),
            export_normals=True,
            export_tangents=False, export_cameras=False, export_lights=False, export_animations=False,
            export_skins=False, export_morph=False, export_extras=False)
        _patch_glb(path, self.name, self.spec)
        log(f"exported {self.name}: {tris} tris, {res}px, {os.path.getsize(path) / 1024:.0f} KB, "
            f"{time.time() - t0:.0f}s")
        return path


def _join(objs, name):
    vl = bpy.context.view_layer
    for o in vl.objects:
        o.select_set(False)
    for o in objs:
        o.select_set(True)
    vl.objects.active = objs[0]
    if len(objs) > 1:
        bpy.ops.object.join()
    ob = vl.objects.active
    ob.name = name
    ob.data.name = name
    return ob


def _triangulate(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY", ngon_method="BEAUTY")
    bm.to_mesh(ob.data)
    bm.free()


def _shade(ob, angle):
    me = ob.data
    smooth = np.zeros(len(me.polygons), dtype=bool)
    me.polygons.foreach_get("use_smooth", smooth)
    # faces flagged flat become smooth faces with all their edges sharp, so one rule holds
    me.set_sharp_from_angle(angle=math.radians(angle))
    if not smooth.all():
        sharp = np.zeros(len(me.edges), dtype=bool)
        attr = me.attributes.get("sharp_edge")
        if attr is None:
            attr = me.attributes.new("sharp_edge", "BOOLEAN", "EDGE")
        attr.data.foreach_get("value", sharp)
        flat_edges = set()
        for p in me.polygons:
            if not smooth[p.index]:
                for ek in p.edge_keys:
                    flat_edges.add(ek)
        if flat_edges:
            for e in me.edges:
                if tuple(sorted(e.vertices)) in flat_edges or tuple(e.vertices) in flat_edges:
                    sharp[e.index] = True
            attr.data.foreach_set("value", sharp)
        me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), dtype=bool))
    me.update()


def _slot_keys(ob, mats):
    inv = {m.name: k for k, m in mats.items()}
    return [inv.get(s.material.name, s.material.name) for s in ob.material_slots]


def _unwrap(ob, res, density, slot_index):
    vl = bpy.context.view_layer
    for o in vl.objects:
        o.select_set(False)
    vl.objects.active = ob
    ob.select_set(True)
    if not ob.data.uv_layers:
        ob.data.uv_layers.new(name="UVMap")
    margin = 3.0 / res
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=margin, area_weight=0.0,
                             scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    if density:
        me = ob.data
        uv = me.uv_layers.active.data
        fac = {slot_index[k]: f for k, f in density.items() if k in slot_index}
        for p in me.polygons:
            f = fac.get(p.material_index)
            if f is not None:
                for li in p.loop_indices:
                    uv[li].uv = uv[li].uv * f
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    try:
        bpy.ops.uv.pack_islands(rotate=True, margin=margin, shape_method="AABB", margin_method="FRACTION")
    except TypeError:
        bpy.ops.uv.pack_islands(rotate=True, margin=margin)
    bpy.ops.object.mode_set(mode="OBJECT")


def _principled(mat):
    for n in mat.node_tree.nodes:
        if n.type == "BSDF_PRINCIPLED":
            return n


def _output(mat):
    for n in mat.node_tree.nodes:
        if n.type == "OUTPUT_MATERIAL" and n.is_active_output:
            return n


def _route(mat, inp_name, scalar):
    """Drives the material output with an emission of one Principled input (for baking it)."""
    nt = mat.node_tree
    b = _principled(mat)
    out = _output(mat)
    em = nt.nodes.new("ShaderNodeEmission")
    em.name = "__bake_emit"
    sock = b.inputs[inp_name]
    if sock.is_linked:
        nt.links.new(sock.links[0].from_socket, em.inputs["Color"])
    else:
        v = sock.default_value
        em.inputs["Color"].default_value = (v, v, v, 1) if scalar else tuple(v)
    old = out.inputs["Surface"].links[0].from_socket
    nt.links.new(em.outputs["Emission"], out.inputs["Surface"])
    return old


def _restore(mat, old):
    nt = mat.node_tree
    nt.links.new(old, _output(mat).inputs["Surface"])
    em = nt.nodes.get("__bake_emit")
    if em:
        nt.nodes.remove(em)


def _image(name, res, non_color):
    im = bpy.data.images.new(name, res, res, alpha=False, float_buffer=False)
    im.colorspace_settings.name = "Non-Color" if non_color else "sRGB"
    return im


def _bake(ob, kind, image, samples):
    sc = bpy.context.scene
    sc.cycles.samples = samples
    sc.cycles.use_denoising = False
    for slot in ob.material_slots:
        nt = slot.material.node_tree
        tn = nt.nodes.get("__bake_target") or nt.nodes.new("ShaderNodeTexImage")
        tn.name = "__bake_target"
        tn.image = image
        for n in nt.nodes:
            n.select = False
        tn.select = True
        nt.nodes.active = tn
    for o in bpy.context.view_layer.objects:
        o.select_set(False)
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bk = sc.render.bake
    bk.margin = 8
    bk.margin_type = "EXTEND"
    bk.use_clear = True
    bk.target = "IMAGE_TEXTURES"
    if kind == "NORMAL":
        bk.normal_space = "TANGENT"
        bpy.ops.object.bake(type="NORMAL", normal_space="TANGENT", margin=8)
    else:
        bpy.ops.object.bake(type=kind, margin=8)


def _pixels(im):
    w, h = im.size
    a = np.empty(w * h * 4, dtype=np.float32)
    im.pixels.foreach_get(a)
    return a.reshape(h, w, 4)


def _blur3(a):
    p = np.pad(a, 1, mode="edge")
    return (p[:-2, :-2] + p[:-2, 2:] + p[2:, :-2] + p[2:, 2:] +
            2 * (p[:-2, 1:-1] + p[2:, 1:-1] + p[1:-1, :-2] + p[1:-1, 2:]) + 4 * p[1:-1, 1:-1]) / 16


def _part_masks(ob, res, groups):
    """Atlas masks (res x res bool, row 0 = v 0) of the texels of groups of parts:
    groups = {key: set of part ids}. Returns {key: (core, grown)}; `grown` also covers the
    bake margin around the parts' UV islands."""
    from PIL import Image, ImageDraw, ImageFilter
    me = ob.data
    n = len(me.polygons)
    pid = np.zeros(n, dtype=np.int32)
    me.attributes["part_id"].data.foreach_get("value", pid)
    start = np.zeros(n, dtype=np.int32)
    me.polygons.foreach_get("loop_start", start)
    uv = np.zeros(len(me.loops) * 2, dtype=np.float32)
    me.uv_layers.active.data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2) * res
    grow = max(3, res // 128 + 1) | 1
    out = {}
    for key, ids in groups.items():
        im = Image.new("L", (res, res), 0)
        d = ImageDraw.Draw(im)
        for f in np.nonzero(np.isin(pid, list(ids)))[0]:
            a = start[f]
            d.polygon([(float(uv[a + k][0]), float(uv[a + k][1])) for k in range(3)], fill=255, outline=255)
        out[key] = (np.asarray(im) > 0, np.asarray(im.filter(ImageFilter.MaxFilter(grow))) > 0)
    return out


def _bake_all(ob, res, name, tmp, ground, ao_dist, tinted=None, glowing=None):
    sc = bpy.context.scene
    world = sc.world or bpy.data.worlds.new("w")
    sc.world = world
    world.light_settings.distance = ao_dist
    plane = None
    if ground is not None:
        bm = bmesh.new()
        bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=200.0)
        me = bpy.data.meshes.new("__ground")
        bm.to_mesh(me)
        bm.free()
        plane = bpy.data.objects.new("__ground", me)
        plane.location.z = ground - 0.001
        sc.collection.objects.link(plane)
    mats = [s.material for s in ob.material_slots]
    col_im = _image(name + "_col", res, False)
    rgh = _image(name + "_rgh", res, True)
    met = _image(name + "_met", res, True)
    ao_res = max(64, res // 2)             # occlusion is soft: half size, a third of the bake time
    ao = _image(name + "_ao", ao_res, True)
    nrm = _image(name + "_nrm", res, True)
    t0 = time.time()
    s_col = 4 if FAST else 12       # the colour graphs sample ambient occlusion for grime
    for img, inp, scalar, smp in ((col_im, "Base Color", False, s_col), (rgh, "Roughness", True, max(2, s_col // 2)),
                                  (met, "Metallic", True, 2)):
        olds = [(m, _route(m, inp, scalar)) for m in mats]
        tp = time.time()
        _bake(ob, "EMIT", img, smp)
        if VERBOSE:
            log(f"    {inp}: {time.time() - tp:.1f}s")
        for m, o in olds:
            _restore(m, o)
    tp = time.time()
    _bake(ob, "NORMAL", nrm, 1 if FAST else 2)
    if VERBOSE:
        log(f"    normal: {time.time() - tp:.1f}s")
    tp = time.time()
    _bake(ob, "AO", ao, 8 if FAST else 40)
    if VERBOSE:
        log(f"    ao: {time.time() - tp:.1f}s")
    if plane is not None:
        bpy.data.objects.remove(plane)
    a_ao = _blur3(_pixels(ao)[..., 0])
    if ao_res != res:
        a_ao = _blur3(np.repeat(np.repeat(a_ao, res // ao_res, axis=0), res // ao_res, axis=1))[:res, :res]
    a_col = _pixels(col_im)
    # part of the occlusion goes into the base colour: the lamps cast no shadows
    a_col[..., :3] *= (0.55 + 0.45 * np.clip(a_ao, 0, 1) ** 1.2)[..., None]
    # brightness: glow parts stay as painted, tinted parts are levelled, the rest is lifted
    groups = {f"tint{i}": {i} for i in (tinted or ())}
    if glowing:
        groups["glow"] = set(glowing)
    masks = _part_masks(ob, res, groups) if groups else {}
    rgb = np.clip(a_col[..., :3], 0, 1)
    lifted = rgb * ALBEDO_LIFT / (1 + (ALBEDO_LIFT - 1) * rgb)
    for key, (core, grown) in masks.items():
        if key != "glow" and core.any():
            lum = (rgb[..., 0] * 0.2126 + rgb[..., 1] * 0.7152 + rgb[..., 2] * 0.0722)[core]
            k = TINT_LEVEL / max(float(np.percentile(lum, 80)), 1e-3)
            lifted[grown] = np.clip(rgb[grown] * k, 0, 1)
        else:
            lifted[grown] = rgb[grown]
    a_col[..., :3] = lifted
    col_im.pixels.foreach_set(a_col.ravel())
    orm = np.ones((res, res, 4), dtype=np.float32)
    orm[..., 0] = np.clip(a_ao * 0.85 + 0.15, 0, 1)
    orm[..., 1] = np.clip(_pixels(rgh)[..., 0], 0.04, 1)
    orm[..., 2] = np.clip(_pixels(met)[..., 0], 0, 1)
    orm_im = _image(name + "_orm", res, True)
    orm_im.pixels.foreach_set(orm.ravel())
    paths = {}
    sc.render.image_settings.quality = JPEG_QUALITY
    for im, key in ((col_im, "basecolor"), (orm_im, "orm"), (nrm, "normal")):
        p = os.path.join(tmp, f"{name}_{key}.jpg")
        im.filepath_raw = p
        im.file_format = "JPEG"
        im.save(filepath=p, quality=JPEG_QUALITY)
        paths[key] = p
    for im in (rgh, met, ao, col_im, orm_im, nrm):
        bpy.data.images.remove(im)
    if VERBOSE:
        log(f"  baked {name} at {res}px in {time.time() - t0:.0f}s")
    return paths


def _split_parts(ob, names, ids, model_name):
    """The baked mesh back into one object per part (the first is the root)."""
    out = []
    for nm in names:
        me = ob.data.copy()
        bm = bmesh.new()
        bm.from_mesh(me)
        lay = bm.faces.layers.int.get("part_id")
        kill = [f for f in bm.faces if f[lay] != ids[nm]]
        bmesh.ops.delete(bm, geom=kill, context="FACES")
        bm.to_mesh(me)
        bm.free()
        for a in ("lpos", "rnd", "part_id"):
            if a in me.attributes:
                me.attributes.remove(me.attributes[a])
        me.name = nm
        o = bpy.data.objects.new(nm, me)
        bpy.context.scene.collection.objects.link(o)
        if out:
            o.parent = out[0]
        out.append(o)
    bpy.data.objects.remove(ob)
    return out


def _gltf_settings_group():
    name = "glTF Material Output"
    if name in bpy.data.node_groups:
        return bpy.data.node_groups[name]
    ng = bpy.data.node_groups.new(name, "ShaderNodeTree")
    ng.interface.new_socket("Occlusion", in_out="INPUT", socket_type="NodeSocketFloat")
    return ng


def _export_materials(objs, paths, model_name, spec):
    imgs = {}
    for k, p in (paths or {}).items():
        im = bpy.data.images.load(p)
        im.colorspace_settings.name = "sRGB" if k == "basecolor" else "Non-Color"
        imgs[k] = im
    grp = _gltf_settings_group()
    out = []
    for i, o in enumerate(objs):
        sp = spec[o.name]
        suffix = "body" if o.name == model_name else o.name
        m = bpy.data.materials.new(f"{model_name}_{suffix}")
        m.use_nodes = True
        nt = m.node_tree
        bb = _principled(m)
        if not imgs:      # tex = 0: plain colours only (the star)
            if sp["glow"]:
                bb.inputs["Emission Color"].default_value = (*hex_rgb(sp["glow"]), 1.0)
                bb.inputs["Emission Strength"].default_value = 1.0
            o.data.materials.clear()
            o.data.materials.append(m)
            out.append(m)
            continue
        tc = nt.nodes.new("ShaderNodeTexImage")
        tc.image = imgs["basecolor"]
        to = nt.nodes.new("ShaderNodeTexImage")
        to.image = imgs["orm"]
        tn = nt.nodes.new("ShaderNodeTexImage")
        tn.image = imgs["normal"]
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nm = nt.nodes.new("ShaderNodeNormalMap")
        go = nt.nodes.new("ShaderNodeGroup")
        go.node_tree = grp
        nt.links.new(tc.outputs["Color"], bb.inputs["Base Color"])
        nt.links.new(to.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bb.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bb.inputs["Metallic"])
        nt.links.new(sep.outputs["Red"], go.inputs["Occlusion"])
        nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bb.inputs["Normal"])
        if sp["glow"]:
            # exported with the texture; _patch_glb sets the factor and strength
            nt.links.new(tc.outputs["Color"], bb.inputs["Emission Color"])
            bb.inputs["Emission Strength"].default_value = 1.0
        o.data.materials.clear()
        o.data.materials.append(m)
        out.append(m)
    return out


def read_glb(path):
    with open(path, "rb") as fh:
        data = fh.read()
    n = struct.unpack_from("<I", data, 12)[0]
    js = json.loads(data[20:20 + n])
    rest = data[20 + n:]
    return js, rest


def write_glb(path, js, rest):
    body = json.dumps(js, separators=(",", ":")).encode("utf-8")
    body += b" " * ((4 - len(body) % 4) % 4)
    total = 12 + 8 + len(body) + len(rest)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<4sII", b"glTF", 2, total))
        fh.write(struct.pack("<I4s", len(body), b"JSON"))
        fh.write(body)
        fh.write(rest)


def _patch_glb(path, model_name, spec):
    """Sets what Blender's exporter can't express the way the game wants it: colour factors
    of tinted parts, and glow parts whose emissive strength is zero in the file but which
    still carry their emissive texture."""
    js, rest = read_glb(path)
    for m in js.get("materials", []):
        part = m["name"][len(model_name) + 1:]
        if part == "body":
            part = model_name
        sp = spec.get(part)
        if not sp:
            continue
        pbr = m.setdefault("pbrMetallicRoughness", {})
        if sp["tint"]:
            pbr["baseColorFactor"] = [*hex_rgb(sp["tint"]), 1.0]
        if sp["glow"]:
            if sp["base"]:
                pbr["baseColorFactor"] = [*hex_rgb(sp["base"]), 1.0]
            if "baseColorTexture" in pbr:
                m["emissiveTexture"] = dict(pbr["baseColorTexture"])
            s = float(sp["glow_strength"])
            ext = m.setdefault("extensions", {})
            if s > 0:
                m["emissiveFactor"] = list(hex_rgb(sp["glow"]))
                ext["KHR_materials_emissive_strength"] = {"emissiveStrength": s}
                used = js.setdefault("extensionsUsed", [])
                if "KHR_materials_emissive_strength" not in used:
                    used.append("KHR_materials_emissive_strength")
            else:
                m["emissiveFactor"] = [0.0, 0.0, 0.0]
                ext.pop("KHR_materials_emissive_strength", None)
            if not ext:
                m.pop("extensions", None)
    write_glb(path, js, rest)


# --------------------------------------------------------------------------
# verification: names, bounds and budgets against the game's contract
# --------------------------------------------------------------------------


def glb_info(path):
    js, _ = read_glb(path)
    lo, hi = [1e9] * 3, [-1e9] * 3
    tris = 0
    nodes = []
    for n in js.get("nodes", []):
        if "mesh" not in n:
            continue
        nodes.append(n["name"])
        for prim in js["meshes"][n["mesh"]]["primitives"]:
            acc = js["accessors"][prim["attributes"]["POSITION"]]
            for i in range(3):
                lo[i] = min(lo[i], acc["min"][i])
                hi[i] = max(hi[i], acc["max"][i])
            tris += js["accessors"][prim["indices"]]["count"] // 3
    prims = sum(len(m["primitives"]) for m in js.get("meshes", []))
    tex = 0
    for im in js.get("images", []):
        tex += 1
    return {"nodes": nodes, "min": lo, "max": hi, "tris": tris, "prims": prims, "images": tex,
            "materials": [m["name"] for m in js.get("materials", [])], "kb": os.path.getsize(path) / 1024}


# --------------------------------------------------------------------------
# preview renders (Cycles, CPU) of exported files: what the engine receives
# --------------------------------------------------------------------------


def preview(glb, png, lit=True, view=(0.62, 1.0, 0.42), res=(1000, 800), samples=48, glow_colors=None,
            fov=30.0):
    """Renders an exported model on a dark quay-stone floor under moonlight, its glow parts
    lit the way the game lights them. `view`: direction from the model to the camera in
    Blender axes (+Y is the model's front)."""
    sc = reset_scene()
    bpy.ops.import_scene.gltf(filepath=glb)
    obs = [o for o in sc.objects if o.type == "MESH"]
    pts = [o.matrix_world @ Vector(c) for o in obs for c in o.bound_box]
    mn = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    mx = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    ctr = (mn + mx) / 2
    size = (mx - mn).length
    for o in obs:
        if not o.name.startswith("glow"):
            continue
        for slot in o.material_slots:
            b = _principled(slot.material)
            if b is None:
                continue
            gc = (glow_colors or {}).get(o.name) or (glow_colors or {}).get("*")
            if lit:
                b.inputs["Emission Strength"].default_value = 4.0
                if gc:
                    # emissive = glow colour x texture, as the engine does it
                    nt = slot.material.node_tree
                    link = b.inputs["Emission Color"].links
                    src = link[0].from_socket if link else None
                    mixn = nt.nodes.new("ShaderNodeMix")
                    mixn.data_type = "RGBA"
                    mixn.blend_type = "MULTIPLY"
                    mixn.inputs[0].default_value = 1.0
                    mixn.inputs[7].default_value = (*hex_rgb(gc), 1.0)
                    if src is not None:
                        nt.links.new(src, mixn.inputs[6])
                    else:
                        mixn.inputs[6].default_value = (1, 1, 1, 1)
                    nt.links.new(mixn.outputs[2], b.inputs["Emission Color"])
            else:
                b.inputs["Emission Strength"].default_value = 0.0
    # floor
    bm = bmesh.new()
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=max(size * 40, 30))
    me = bpy.data.meshes.new("floor")
    bm.to_mesh(me)
    bm.free()
    floor = bpy.data.objects.new("floor", me)
    floor.location = (ctr.x, ctr.y, min(mn.z, 0.0) - 0.002)
    sc.collection.objects.link(floor)
    fm = bpy.data.materials.new("floor")
    fm.use_nodes = True
    fb = _principled(fm)
    fb.inputs["Base Color"].default_value = (0.03, 0.033, 0.04, 1)
    fb.inputs["Roughness"].default_value = 0.85
    me.materials.append(fm)
    # world: a dim night sky
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    bg = w.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.16, 0.2, 0.3, 1)
    bg.inputs[1].default_value = 0.5

    def sun(energy, color, rx, rz, angle=3.0):
        ld = bpy.data.lights.new("s", "SUN")
        ld.energy = energy
        ld.color = color
        ld.angle = math.radians(angle)
        lo = bpy.data.objects.new("s", ld)
        lo.rotation_euler = (math.radians(rx), 0, math.radians(rz))
        sc.collection.objects.link(lo)

    sun(3.6, (0.85, 0.9, 1.0), 55, 215, 6.0)   # moon, from the front left
    sun(1.1, (1.0, 0.8, 0.6), 66, 140, 12.0)   # warm fill from the front right, as from lamps on the quay
    sun(0.8, (0.6, 0.7, 1.0), 70, 20)          # rim from behind
    cam_d = bpy.data.cameras.new("cam")
    cam_d.lens_unit = "FOV"
    cam_d.angle = math.radians(fov)
    cam = bpy.data.objects.new("cam", cam_d)
    sc.collection.objects.link(cam)
    d = Vector(view).normalized()
    radius = size * 0.5
    vfov = 2 * math.atan(math.tan(math.radians(fov) / 2) * min(1.0, res[1] / res[0]))
    dist = radius / math.sin(vfov / 2) * 1.02
    cam.location = ctr + d * dist
    cam.rotation_euler = (ctr - cam.location).to_track_quat("-Z", "Y").to_euler()
    cam_d.clip_end = dist * 4 + 100
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.cycles.samples = 12 if FAST else samples
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 6
    sc.view_settings.view_transform = "AgX"
    try:
        sc.view_settings.look = "AgX - Medium High Contrast"
    except TypeError:
        pass
    sc.render.image_settings.file_format = "PNG"
    sc.render.filepath = png
    bpy.ops.render.render(write_still=True)
    return png
