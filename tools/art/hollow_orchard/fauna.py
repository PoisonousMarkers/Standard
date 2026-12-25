"""Animals. Every animal faces Blender -Y (glTF +Z), origin on the ground between the feet.

Bodies are built as unions of ellipsoids and round-cone limb chains, fused with a voxel remesh, relaxed and
decimated (so no limb can come apart from the body), then painted with object-space recipes (paint.py).

The fakes (hare, deer, rook, fox, songbird, bees) are "made": their paint is laid on a little too evenly
(even=True: faint strokes, every dab mirrored exactly left/right). The hint ladder is
    plain   looks normal
    _tell   exactly mirrored markings, a hairline seam, one small patch where the paint thins to clean geometry
    _reveal paint flaked off in large areas over clean, too-sharp pale geometry; an opening onto pale fibre
            and amber / teal-grey resin (copper wiring only in the rook)
Burr the dog is the one real animal: loose strong strokes, shaggy, asymmetric, no variants.
"""
import math
import os
import random

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

import common as K
import paint
import tools as TL
from common import mech_mats

D = bpy.data
AMBER = "#C98A2E"


# ----------------------------------------------------------------------------- extra paint masks (local)
def _patch_paint():
    """("fx_cell", scale, a, b, stretch, seed, mirror)  per-cell random value thresholded a..b (painted dabs)
       ("fx_patch", scale, a, b, stretch, seed, mirror) broad soft brush patches (low-detail noise)
       ("fx_attr", name, a, b)                          ramp of a per-vertex float (locks of hair, see locks())
       ("fx_hair", scale, a, b, seed)                   long strokes along each lock of hair
       ("fx_ell", centre, radii, soft)                  1 inside an axis-aligned ellipsoid
       ("fx_dir", (nx, ny, nz), a, b)                   ramp of position . direction
       ("fx_ndir", (nx, ny, nz), a, b)                  ramp of normal . direction
       ("fx_mspots", scale, size, stretch, seed)        mirrored voronoi dots with stretch"""
    if getattr(paint.G, "_fx", False):
        return
    orig = paint.G.mask

    def vec_dot(self, sock, d):
        vm = self.n.new("ShaderNodeVectorMath")
        vm.operation = "DOT_PRODUCT"
        self.l.new(sock, vm.inputs[0])
        vm.inputs[1].default_value = Vector(d).normalized()
        return vm.outputs["Value"]

    def mask(self, m):
        k = m[0]
        if k == "fx_cell":
            stretch = m[4] if len(m) > 4 else (1, 1, 1)
            seed = m[5] if len(m) > 5 else 0
            mirror = m[6] if len(m) > 6 else False
            vo = self.n.new("ShaderNodeTexVoronoi")
            vo.feature = "F1"
            vo.inputs["Scale"].default_value = m[1]
            vo.inputs["Randomness"].default_value = 1.0
            self.l.new(self.scaled_coords(stretch, mirror, (seed * 3.17 + 0.013, seed * 1.3, seed * 7.1)),
                       vo.inputs["Vector"])
            sep = self.n.new("ShaderNodeSeparateColor")
            self.l.new(vo.outputs["Color"], sep.inputs[0])
            return self.ramp(sep.outputs[0], m[2], m[3])
        if k == "fx_mspots":
            stretch = m[3] if len(m) > 3 else (1, 1, 1)
            seed = m[4] if len(m) > 4 else 0
            mirror = m[5] if len(m) > 5 else True
            vo = self.n.new("ShaderNodeTexVoronoi")
            vo.feature = "F1"
            vo.inputs["Scale"].default_value = m[1]
            vo.inputs["Randomness"].default_value = m[6] if len(m) > 6 else 0.9
            self.l.new(self.scaled_coords(stretch, mirror, (seed * 3.17 + 0.013, seed * 1.3, seed * 7.1)),
                       vo.inputs["Vector"])
            return self.ramp(vo.outputs["Distance"], m[2], m[2] * 0.6)
        if k == "fx_patch":
            stretch = m[4] if len(m) > 4 else (1, 1, 1)
            nz = self.noise(m[1], stretch, m[5] if len(m) > 5 else 0, detail=1.0,
                            mirror=m[6] if len(m) > 6 else False, distortion=0.8)
            return self.ramp(nz, m[2], m[3])
        if k == "fx_attr":
            at = self.n.new("ShaderNodeAttribute")
            at.attribute_name = m[1]
            return self.ramp(at.outputs["Fac"], m[2], m[3])
        if k == "fx_hair":
            # strokes running along a lock: noise over (stroke coordinate, a little of the way down); on bare skin
            # (no lock) long strokes down the body instead
            at = self.n.new("ShaderNodeAttribute")
            at.attribute_name = "fx_h"
            au = self.n.new("ShaderNodeAttribute")
            au.attribute_name = "fx_u"
            sd = m[4] if len(m) > 4 else 0
            cb = self.n.new("ShaderNodeCombineXYZ")
            self._in(cb.inputs[0], self.math("ADD", at.outputs["Fac"], sd * 1.7))
            self._in(cb.inputs[1], self.math("MULTIPLY", au.outputs["Fac"], 0.35))
            nz = self.n.new("ShaderNodeTexNoise")
            nz.inputs["Scale"].default_value = m[1]
            nz.inputs["Detail"].default_value = 1.0
            self.l.new(cb.outputs[0], nz.inputs["Vector"])
            sk = self.n.new("ShaderNodeAttribute")
            sk.attribute_name = "fx_sk"                     # position squeezed along the lie of the hair
            nk = self.n.new("ShaderNodeTexNoise")
            nk.inputs["Scale"].default_value = 85.0
            nk.inputs["Detail"].default_value = 1.0
            av = self.n.new("ShaderNodeVectorMath")
            av.inputs[1].default_value = (sd * 0.71, 0.3, 0.1)
            self.l.new(sk.outputs["Vector"], av.inputs[0])
            self.l.new(av.outputs[0], nk.inputs["Vector"])
            skin = self.math("ADD", self.math("MULTIPLY", nk.outputs["Fac"], 0.72), 0.14)    # calmer than the locks
            lock = self.ramp(at.outputs["Fac"], 0.0, 0.001)
            mx = self.math("ADD", self.math("MULTIPLY", nz.outputs["Fac"], lock),
                           self.math("MULTIPLY", skin, self.math("SUBTRACT", 1.0, lock)))
            return self.ramp(mx, m[2], m[3])
        if k == "fx_ell":
            c, rad, soft = m[1], m[2], m[3]
            a = self.n.new("ShaderNodeVectorMath")
            a.operation = "SUBTRACT"
            self.l.new(self.tc.outputs["Object"], a.inputs[0])
            a.inputs[1].default_value = c
            b = self.n.new("ShaderNodeVectorMath")
            b.operation = "DIVIDE"
            self.l.new(a.outputs[0], b.inputs[0])
            b.inputs[1].default_value = rad
            ln = self.n.new("ShaderNodeVectorMath")
            ln.operation = "LENGTH"
            self.l.new(b.outputs[0], ln.inputs[0])
            return self.ramp(ln.outputs["Value"], 1.0 + soft, 1.0)
        if k == "fx_dir":
            return self.ramp(vec_dot(self, self.tc.outputs["Object"], m[1]), m[2], m[3])
        if k == "fx_ndir":
            cmb = self.n.new("ShaderNodeCombineXYZ")
            for i in range(3):
                self.l.new(self.nrm.outputs[i], cmb.inputs[i])
            return self.ramp(vec_dot(self, cmb.outputs[0], m[1]), m[2], m[3])
        return orig(self, m)

    paint.G.mask = mask
    paint.G._fx = True


_patch_paint()


def _patch_uv():
    """Animals unwrap with a tighter smart-project angle (45 deg, not 66): at 66 deg the hare's chest, belly and
    forelegs fold into one self-overlapping island and belly paint lands on the forelegs as white flecks that read
    like the paint failing. Only models named in this module's MODELS are affected."""
    if getattr(paint, "_fauna_uv", False):
        return
    orig = paint.smart_uv

    def hair_uv(ob):
        """Every lock of hair is one clean ribbon in the atlas (root at the bottom, true size) instead of a scatter of
        single triangles, so the long strokes painted along it have room. Its underside shares a corner of the hidden
        root. The body is smart-projected as usual, at the same texel density."""
        me = ob.data
        lock = [d.value for d in me.attributes["fx_lock"].data]
        fn = [Vector(d.vector) for d in me.attributes["fx_n"].data]
        fv = [d.value for d in me.attributes["fx_v"].data]
        fl = [d.value for d in me.attributes["fx_l"].data]
        hair = [lock[p.vertices[0]] > 0.5 for p in me.polygons]
        for p, h in zip(me.polygons, hair):
            p.select = not h
        for v in me.vertices:
            v.select = lock[v.index] < 0.5
        for e in me.edges:
            e.select = lock[e.vertices[0]] < 0.5
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_mode(type="FACE")
        bpy.ops.uv.smart_project(angle_limit=math.radians(45), island_margin=0.003, area_weight=0.0,
                                 scale_to_bounds=False)
        bpy.ops.object.mode_set(mode="OBJECT")
        uv = me.uv_layers.active.data
        a3 = a2 = 0.0
        for p, h in zip(me.polygons, hair):
            if not h:
                q = [uv[i].uv for i in p.loop_indices]
                a2 += abs(sum(q[i].x * q[(i + 1) % len(q)].y - q[(i + 1) % len(q)].x * q[i].y for i in range(len(q)))) / 2
                a3 += p.area
        k = math.sqrt(a2 / max(a3, 1e-9))
        for p, h in zip(me.polygons, hair):
            if not h:
                continue
            back = sum((fn[i] for i in p.vertices), Vector()).dot(p.normal) < 0
            for li, vi in zip(p.loop_indices, p.vertices):
                x, y = fv[vi], fl[vi]
                if back:
                    x, y = x * 0.2, y * 0.12
                uv[li].uv = (3.0 + (lock[vi] * 0.2 + x) * k, y * k)     # clear of the body's islands (0..1)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.select_all(action="SELECT")
        bpy.ops.uv.pack_islands(rotate=True, margin=0.0025, shape_method="CONVEX", merge_overlap=True)
        bpy.ops.object.mode_set(mode="OBJECT")

    def smart_uv(ob):
        if ob.name not in MODELS:
            return orig(ob)
        C = bpy.context
        C.view_layer.objects.active = ob
        for o in C.view_layer.objects:
            o.select_set(o == ob)
        if ob.data.attributes.get("fx_n") is not None:
            return hair_uv(ob)
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(45), island_margin=0.003, area_weight=0.0,
                                 scale_to_bounds=False)
        try:
            bpy.ops.uv.pack_islands(rotate=True, margin=0.003, shape_method="CONCAVE")
        except Exception:
            bpy.ops.uv.pack_islands(rotate=True, margin=0.003)
        bpy.ops.object.mode_set(mode="OBJECT")

    paint.smart_uv = smart_uv
    bake = paint.bake_atlas

    def soft_normals(ob):
        """Locks of hair are lit mostly like the body under them (fx_n), so a coat reads as one soft mass."""
        me = ob.data
        at = me.attributes.get("fx_n")
        if at is None:
            return
        want = [Vector(d.vector) for d in at.data]
        cn = [Vector(c.vector) for c in me.corner_normals]
        out = [None] * len(cn)
        for p in me.polygons:
            for li, vi in zip(p.loop_indices, p.vertices):
                n, w = cn[li], want[vi]
                hair = w.length_squared > 0.25 and w.dot(p.normal) > 0
                out[li] = (n * 0.22 + w * 0.78).normalized() if hair else n
        me.normals_split_custom_set(out)

    def bake_atlas(ob, *a, **kw):
        """The painted per-vertex helpers (fx_*) are only for the bake: drop them so they never reach the GLB."""
        soft_normals(ob)
        out = bake(ob, *a, **kw)
        soft_normals(ob)
        for n in [x.name for x in ob.data.attributes if x.name.startswith("fx_")]:
            ob.data.attributes.remove(ob.data.attributes[n])
        return out

    paint.bake_atlas = bake_atlas
    paint._fauna_uv = True


_patch_uv()


def V(*a):
    return Vector(a[0]) if len(a) == 1 else Vector(a)


def mx(p, sx=-1):
    return (p[0] * sx, p[1], p[2])


def anyof(*masks):
    out = masks[0]
    for m in masks[1:]:
        out = ("max", out, m)
    return out


def allof(*masks):
    out = masks[0]
    for m in masks[1:]:
        out = ("mul", out, m)
    return out


def both(fn):
    """max of a mask built for the right and left side."""
    return ("max", fn(1), fn(-1))


def dab_layers(scale, amt, stretch=(1, 1, 1), mirror=False, seed=0, light="#f6dfb4", dark="#3a3046", mask=None,
               fine=1.7):
    """Hard-edged painted dabs: flat facets of warm light and cool shade (two sizes)."""
    out = []
    for (hexc, sc, a, b, sd, op) in (
            (light, scale, 0.70, 0.71, seed, amt * 0.9), (dark, scale, 0.27, 0.26, seed, amt),
            (light, scale * fine, 0.85, 0.86, seed + 3, amt * 0.8), (dark, scale * fine, 0.14, 0.13, seed + 3, amt * 0.8)):
        mk = ("fx_cell", sc, a, b, stretch, sd, mirror)
        out.append((hexc, ("mul", mask, mk) if mask else mk, op))
    return out


def fur(name, hexc, layers, real=False, scale=30.0, dab=None, stretch=(1, 0.35, 0.8), rough=0.92, seed=0,
        var=0.1, strokes=None, sheen=0.3, dab_mask=None, light="#f6dfb4", dark="#3a3046", **kw):
    """A painted coat. Made animals (real=False): faint strokes, dabs mirrored exactly in x.
    Real (Burr): loose strong strokes and dabs, nothing mirrored."""
    m = K.mat(name, hexc, rough=rough, sheen=sheen)
    d = (0.3 if real else 0.09) if dab is None else dab
    layers = list(layers)
    flakes = [l for l in layers if l[0] == "FLAKE"]
    layers = [l for l in layers if l[0] != "FLAKE"]
    layers += dab_layers(scale, d, stretch, mirror=not real, seed=seed, mask=dab_mask, light=light, dark=dark)
    layers += flakes
    paint.recipe(m, layers, var=var if real else var * 0.6, scale=scale * 0.25, streak=(1, 0.5, 1),
                 grain=0.1 if real else 0.05, grain_scale=scale * 5,
                 strokes=(0.42 if real else 0.3) if strokes is None else strokes, stroke_scale=scale * 0.45,
                 even=not real, **kw)
    return m


# painted hair on the locks of the made animals (calmer than Burr's): shade at the root, light at the tip, a few strokes
HAIR = [
    ("#f0d9ae", allof(("fx_attr", "fx_u", 0.55, 1.0), ("fx_attr", "fx_lock", 0.4, 0.6)), 0.3),
    ("#3a2418", allof(("fx_hair", 3.0, 0.45, 0.39), ("fx_attr", "fx_lock", 0.4, 0.6)), 0.25),
    ("#f0d9ae", allof(("fx_hair", 3.4, 0.57, 0.63, 9), ("fx_attr", "fx_lock", 0.4, 0.6)), 0.25),
]


FEATHER = [     # each covert: dark at the root, a soft pale edge at the tip, darker where it was drawn darker
    ("#0a0808", allof(("fx_attr", "fx_t", 0.5, 0.15), ("fx_attr", "fx_lock", 0.4, 0.6)), 0.2),
    ("#0a0808", allof(("fx_attr", "fx_u", 0.5, 0.0), ("fx_attr", "fx_lock", 0.4, 0.6)), 0.35),
    ("#c9c2b4", allof(("fx_attr", "fx_u", 0.72, 1.0), ("fx_attr", "fx_lock", 0.4, 0.6)), 0.22),
]


# ----------------------------------------------------------------------------- fused organic bodies
class Blob:
    """Union of ellipsoids and round-cone chains, fused by a voxel remesh."""

    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.M = Matrix.Identity(4)

    def ell(self, c, r, rot=(0, 0, 0), seg=20):
        if isinstance(r, (int, float)):
            r = (r, r, r)
        bmesh.ops.create_uvsphere(self.bm, u_segments=seg, v_segments=seg // 2 + 2, radius=1.0,
                                  matrix=self.M @ K.T(c, rot, r))

    def ell2(self, c, r, rot=(0, 0, 0)):
        for sx in (1, -1):
            self.ell(mx(c, sx), r, (rot[0], rot[1] * sx, rot[2] * sx))

    def limb(self, pts, radii, sx=1.0, n=0, seg=14):
        """Round-cone chain through pts. sx squashes the cross-section in x (about the chain's mean x).
        n > 0 resamples the chain as a smooth spline with n samples per span."""
        pts = [Vector(p) for p in pts]
        radii = list(radii)
        if n:
            rr = TL.spline([Vector((r, 0, 0)) for r in radii], n)
            pts = TL.spline(pts, n)
            radii = [max(1e-4, v.x) for v in rr]
        cx = sum(p.x for p in pts) / len(pts)
        new = []
        for p, r in zip(pts, radii):
            ret = bmesh.ops.create_uvsphere(self.bm, u_segments=seg, v_segments=seg // 2 + 2, radius=r,
                                            matrix=Matrix.Translation(p))
            new += ret["verts"]
        for (p0, r0), (p1, r1) in zip(zip(pts, radii), zip(pts[1:], radii[1:])):
            d = p1 - p0
            if d.length < 1e-6:
                continue
            ret = bmesh.ops.create_cone(self.bm, cap_ends=True, segments=seg, radius1=r0, radius2=r1,
                                        depth=d.length, matrix=Matrix.Translation((p0 + p1) / 2) @ TL._basis(d))
            new += ret["verts"]
        for v in new:
            if sx != 1.0:
                v.co.x = cx + (v.co.x - cx) * sx
            v.co = self.M @ v.co

    def limb2(self, pts, radii, **kw):
        for s in (1, -1):
            self.limb([mx(p, s) for p in pts], radii, **kw)

    def mesh(self, material, voxel=0.005, smooth=5, tris=12000, sym=True, fur_amp=0.0, fur_freq=40.0,
             fur_stretch=(1, 0.3, 1), seed=1, factor=0.5):
        ob = K.obj_from_bm(self.name, self.bm, material)
        md = ob.modifiers.new("r", "REMESH")
        md.mode = "VOXEL"
        md.voxel_size = voxel
        md.adaptivity = 0.0
        md.use_smooth_shade = True
        ob = K.bake(ob, self.name)
        if smooth:
            md = ob.modifiers.new("s", "SMOOTH")
            md.factor = factor
            md.iterations = smooth
            ob = K.bake(ob, self.name)
        if fur_amp:
            ob.data.update()
            off = Vector((seed * 13.1, seed * 7.7, seed * 3.3))
            st = Vector(fur_stretch)
            vs = ob.data.vertices
            cos = [(v.co.copy(), v.normal.copy()) for v in vs]
            new = []
            for co, nr in cos:
                p = Vector(((abs(co.x) if sym else co.x) * st.x, co.y * st.y, co.z * st.z)) * fur_freq + off
                new.extend(co + nr * (noise.noise(p) * fur_amp))
            vs.foreach_set("co", new)
            ob.data.update()
        t = K.tri_count(ob)
        if t > tris:
            md = ob.modifiers.new("d", "DECIMATE")
            md.ratio = tris / t
            if sym:
                md.use_symmetry = True
                md.symmetry_axis = "X"
            ob = K.bake(ob, self.name)
        ob.data.materials.clear()
        if material is not None:
            ob.data.materials.append(material)
        K.set_smooth(ob, True)
        return ob


def ear(name, length, width, outer, inner, M, cup0=2.4, cup1=0.7, thick=0.004, base=0.55, peak=0.42, bend=0.0,
        nu=10, nv=8, point=2.2):
    """Cupped ear with thickness: the opening faces local -Y, the tip is at local +Z.
    width = widest half-width; base = half-width at the root as a fraction; cup0/cup1 = roll angle (rad) of the
    cross-section at root and tip; point: 1 = straight-sided triangle, 2+ = rounded tip."""
    bm = bmesh.new()
    rim = bm.verts.layers.float.new("fx_rim")      # 0 in the middle, 1 at the edge and tip (for a painted edge)
    rows = []
    for i in range(nu + 1):
        u = i / nu
        if u < peak:
            w = base + (1 - base) * math.sin(u / peak * math.pi / 2)
        else:
            w = 1.0 - ((u - peak) / (1 - peak)) ** point
        w = max(w, 0.02) * width
        phi = cup0 + (cup1 - cup0) * min(1.0, u * 1.6)
        R = w / math.sin(min(phi, math.pi / 2))
        row = []
        for j in range(nv + 1):
            v = j / nv * 2 - 1
            a = v * phi
            row.append(bm.verts.new((R * math.sin(a), -R * (1 - math.cos(a)) + bend * u * u * length, u * length)))
            row[-1][rim] = max(abs(v), ((u - 0.6) / 0.4) if u > 0.6 else 0.0)
        rows.append(row)
    for i in range(nu):
        for j in range(nv):
            bm.faces.new((rows[i][j], rows[i + 1][j], rows[i + 1][j + 1], rows[i][j + 1]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    # make the original surface the outside (normals away from the opening)
    cen = sum((f.calc_center_median() for f in bm.faces), Vector()) / len(bm.faces)
    f0 = rows[nu // 2][nv // 2].link_faces[0]
    if f0.normal.y < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    ob = K.obj_from_bm(name, bm, inner)
    ob.data.materials.append(outer)
    md = ob.modifiers.new("so", "SOLIDIFY")
    md.thickness = thick
    md.offset = -1.0
    md.material_offset = 1
    md.material_offset_rim = 0
    ob = K.bake(ob, name)
    ob.data.transform(M)
    K.set_smooth(ob, True, 70)
    return ob


def eye(body, name, origin, direction, r, material, sink=0.55):
    """Eyeball set into the head: ray-cast from origin along direction, sink the ball into the surface.
    Returns (object, centre, outward normal)."""
    direction = Vector(direction).normalized()
    loc, nrm = K.surface_point(body, Vector(origin) - direction * 0.3, direction)
    if loc is None:
        raise RuntimeError(f"{name}: eye ray missed")
    c = loc - nrm * r * sink
    return K.sphere(name, r, loc=c, material=material, seg=16, rings=10), c, nrm


def eye_mat(name, iris, pupil="#0d0b0a", real=False):
    return K.mat(name, iris, rough=0.08)


def eye_layers(c, n, r, pupil="#0d0b0a", pupil_r=0.62, glint=True, up=(0, 0, 1), fwd=(0, -1, 0)):
    """Painted pupil and a small highlight on an eyeball at c facing n."""
    c, n = Vector(c), Vector(n)
    L = [(pupil, ("sphere", tuple(c + n * r * 0.95), r * pupil_r, r * 0.06), 1.0)]
    if glint:
        g = c + (n + Vector(up) * 0.55 + Vector(fwd) * 0.35).normalized() * r
        L.append(("#fff6e2", ("sphere", tuple(g), r * 0.2, r * 0.05), 1.0))
    return L


def rim_layers(c, n, r, dark="#241a14", pale=None, sink=0.55, w=0.22):
    """Dark eyelid line painted on the coat round the eye (and an optional soft pale ring outside it)."""
    c, n = Vector(c), Vector(n)
    s = tuple(c + n * r * sink)
    rv = r * math.sqrt(max(0.05, 1 - sink * sink))
    L = []
    if pale:
        L.append((pale[0], ("sphere", s, rv * pale[1], rv * 0.9), pale[2]))
    L.append((dark, ("sphere", s, rv * (1 + w), rv * 0.12), 0.9))
    return L


def mirror_obj(ob, name):
    me = ob.data.copy()
    me.transform(Matrix.Diagonal((-1, 1, 1, 1)))
    me.flip_normals()
    o = K.link(D.objects.new(name, me))
    return o


# ----------------------------------------------------------------------------- the paint failing
def thin_layers(center, radius, seed=0, scale=60.0, solid=0.55, edge="#4a3a2c"):
    """Paint worn through to clean gridded geometry around `center`: a solid core with a ragged edge."""
    core = ("sphere", center, radius * solid, radius * 0.08)
    rag = ("mul", ("sphere", center, radius, radius * 0.12), ("noise", 2.6 / radius, 0.46, 0.5, (1, 1, 1), seed))
    blot = ("max", core, rag)
    rim = ("max", ("sphere", center, radius * solid * 1.12, radius * 0.1),
           ("mul", ("sphere", center, radius * 1.1, radius * 0.12),
            ("noise", 2.6 / radius, 0.43, 0.47, (1, 1, 1), seed)))
    return [(edge, rim, 0.5), ("FLAKE", blot, scale)]


def facet(ob, center, radius, grid):
    """Too-sharp geometry: inside a sphere the smooth surface is dissolved into a few large flat facets (limited
    dissolve, then triangulated) and shaded flat. `grid` sets the dissolve angle: coarser grid, bigger facets.
    (Snapping vertices to a lattice, as before, folded the mesh and left black non-manifold slivers.)"""
    center = Vector(center)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    inside = set(f for f in bm.faces if all((v.co - center).length < radius for v in f.verts))
    if not inside:
        bm.free()
        return
    edges = [e for e in bm.edges if all(f in inside for f in e.link_faces)]
    verts = [v for v in bm.verts if all(f in inside for f in v.link_faces)]
    ang = math.radians(min(40.0, 12.0 + grid * 600.0))
    res = bmesh.ops.dissolve_limit(bm, angle_limit=ang, use_dissolve_boundaries=False, verts=verts, edges=edges,
                                   delimit=set())
    new = [f for f in res["region"] if f.is_valid]
    region = [f for f in bm.faces if all((v.co - center).length < radius for v in f.verts)]
    tri = bmesh.ops.triangulate(bm, faces=list(set(new) | set(region)), quad_method="BEAUTY", ngon_method="BEAUTY")
    for f in tri["faces"]:
        f.smooth = False
    for f in bm.faces:
        if all((v.co - center).length < radius for v in f.verts):
            f.smooth = False
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()


def fibres(name, base, out, rnd, n=10, length=0.05, r=0.0016, spread=0.5, copper=0):
    """Pale fibre strands (and, for the rook only, copper wire) spilling from an opening."""
    m = mech_mats()
    amber = K.mat("mech_amber", AMBER, rough=0.3)
    objs = []
    out = Vector(out).normalized()
    for i in range(n):
        d = (out + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * spread).normalized()
        L = length * rnd.uniform(0.6, 1.2)
        p0 = Vector(base) + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * length * 0.25
        bend = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-0.4, -1.4))) * L * 0.35
        pts = [p0 - out * L * 0.3, p0 + d * L * 0.5 + bend * 0.3, p0 + d * L + bend]
        mm = m["copper"] if i < copper else m["bone"]
        objs.append(TL.sweep(f"{name}_f{i}", TL.spline(pts, 4), r, mm, sides=5))
    return objs


def seam(body, point, normal, name, r=0.0012, color="#2f241b", n=56, reach=0.5):
    """A hairline seam ringing one limb (or the neck): rays cast outward from `point` (on the limb's axis) in the
    plane normal to `normal` find that limb's own surface, so the ring never jumps to a neighbouring leg."""
    point, axis = Vector(point), Vector(normal).normalized()
    u = axis.orthogonal().normalized()
    v = axis.cross(u)
    pts = []
    for i in range(n):
        a = 2 * math.pi * i / n
        d = u * math.cos(a) + v * math.sin(a)
        ok, loc, nrm, _ = body.ray_cast(point, d, distance=reach)
        if ok:
            pts.append(loc + d * r * 0.4)
    pts.append(pts[0])
    return TL.sweep(name, pts, r, K.mat(name + "_m", color, rough=0.9), sides=4)


# ----------------------------------------------------------------------------- hare
def hare_body(variant="plain"):
    tell = variant in ("tell", "reveal")
    reveal = variant == "reveal"
    b = Blob("hare_body")
    # spine: rump -> loin -> shoulders
    b.limb([(0, 0.135, 0.118), (0, 0.04, 0.165), (0, -0.06, 0.218), (0, -0.118, 0.258)],
           [0.104, 0.097, 0.08, 0.064], sx=0.84, n=3)
    # neck and head
    b.limb([(0, -0.12, 0.27), (0, -0.148, 0.33), (0, -0.168, 0.368)], [0.069, 0.06, 0.05], n=2)
    b.ell((0, -0.13, 0.25), (0.058, 0.055, 0.075), rot=(20, 0, 0))   # full chest
    b.ell((0, -0.186, 0.381), (0.044, 0.066, 0.048), rot=(16, 0, 0))
    b.limb([(0, -0.21, 0.381), (0, -0.244, 0.369), (0, -0.262, 0.36)], [0.041, 0.035, 0.026], sx=0.9)
    b.ell2((0.024, -0.208, 0.352), (0.023, 0.034, 0.028))           # cheeks
    b.ell2((0.013, -0.264, 0.35), (0.015, 0.016, 0.014))            # whisker pads
    # haunches, knees, long hind feet
    b.ell2((0.068, 0.088, 0.105), (0.046, 0.108, 0.1), rot=(-12, 0, 0))
    b.ell2((0.084, 0.004, 0.072), (0.03, 0.055, 0.055))
    b.limb2([(0.08, 0.105, 0.024), (0.086, 0.0, 0.019), (0.088, -0.072, 0.014)], [0.023, 0.019, 0.014])
    # forelegs: shoulder, elbow, wrist, paw
    b.limb2([(0.044, -0.098, 0.222), (0.048, -0.092, 0.142), (0.046, -0.114, 0.052), (0.046, -0.124, 0.017),
             (0.046, -0.15, 0.013)], [0.041, 0.025, 0.0155, 0.015, 0.013])
    # tail
    b.ell((0, 0.228, 0.122), (0.03, 0.036, 0.042), rot=(25, 0, 0))

    spine_tail = (0, 0.235, 0.13)
    L = [
        ("#b78a52", ("fx_patch", 13, 0.52, 0.6, (1, 0.6, 1), 3, True), 0.5),           # broad brush patches
        ("#6d4c2c", ("fx_patch", 14, 0.54, 0.62, (1, 0.6, 1), 8, True), 0.45),
        ("#b9814a", ("z", 0.20, 0.08), 0.55),                                          # rusty flanks and legs
        ("#a8733f", ("sphere", (0, -0.13, 0.31), 0.06, 0.05), 0.7),                    # rusty nape
        ("#6a5136", allof(("nz", 0.15, 0.85), ("y", -0.2, -0.05)), 0.7),               # darker grizzled back
        ("#2b2119", allof(("nz", 0.0, 0.7), ("fx_cell", 200, 0.2, 0.14, (1, 0.18, 0.6), 2, tell)), 0.35),  # ticking
        ("#d9b98a", allof(("nz", 0.0, 0.7), ("fx_cell", 200, 0.84, 0.9, (1, 0.18, 0.6), 2, tell)), 0.25),
        ("#f1e8d6", anyof(allof(("nz", -0.1, -0.6), ("z", 0.2, 0.12), ("z", 0.07, 0.1), ("y", -0.085, -0.06)),
                          allof(("ax", 0.03, 0.018), ("z", 0.19, 0.12), ("y", -0.06, 0.0))), 1.0),         # belly
        ("#e9d9bc", allof(("z", 0.035, 0.012), ("y", -0.05, -0.1)), 0.6),              # pale front paws
        ("#f1e8d6", ("sphere", spine_tail, 0.05, 0.02), 1.0),                          # tail: white under...
        ("#1d1815", allof(("sphere", spine_tail, 0.055, 0.015), ("nz", 0.1, 0.55)), 1.0),   # ...black on top
        ("#ead9b8", ("fx_ell", (0, -0.24, 0.336), (0.03, 0.04, 0.014), 0.5), 0.9),    # chin
        ("#d8b98c", both(lambda s: ("sphere", (s * 0.03, -0.205, 0.35), 0.016, 0.02)), 0.6),   # pale cheek
    ]
    body = b.mesh(None, voxel=0.0035, smooth=6, tris=13000, fur_amp=0.0006, fur_freq=50)
    objs = [body]

    # eyes: big, set on the sides of the head, amber with a dark pupil
    em = K.mat("hare_eye", "#7a4c18", rough=0.08)
    eL = []
    er = 0.0145
    for s in (1, -1):
        e, c, n = eye(body, f"hare_eye{s}", (s * 0.04, -0.196, 0.397), (-s, 0, 0), er, em, sink=0.5)
        objs.append(e)
        eL += eye_layers(c, n, er, pupil_r=0.78)
        L += rim_layers(c, n, er, pale=("#dcc49a", 1.7, 0.45), sink=0.5)
    paint.recipe(em, [("#5a3510", ("z", 0.5, 0.0), 0.0)] + eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)

    # nose and split lip
    nm = K.mat("hare_nose", "#7d5a50", rough=0.5)
    paint.recipe(nm, [], var=0.03, grain=0.0, strokes=0.1, even=True)
    loc, nrm = K.surface_point(body, (0, -0.5, 0.36), (0, 1, 0))
    objs.append(K.sphere("hare_nose", 0.008, loc=loc + Vector((0, 0.004, 0)), scale=(1.25, 0.7, 0.8), material=nm,
                         seg=10, rings=6))
    L.append(("#4a342c", ("fx_ell", (0, loc.y + 0.004, 0.349), (0.0022, 0.012, 0.01), 0.6), 0.8))

    # paint failing
    thin = []
    if variant == "tell":
        thin += thin_layers((0.088, -0.074, 0.016), 0.014, seed=3, scale=260)          # a hind toe
    if reveal:
        thin += thin_layers((0.075, 0.1, 0.14), 0.075, seed=4, scale=70)
        thin += thin_layers((-0.035, -0.2, 0.385), 0.034, seed=9, scale=120)
        thin += thin_layers((0.05, -0.12, 0.08), 0.03, seed=5, scale=120)
    fm = fur("hare_fur", "#94703f", L + thin, scale=45, stretch=(1, 0.4, 0.7), seed=3, dab=0.0)
    body.data.materials.append(fm)

    # ears: long, cupped, black tips, pale inside
    eo = fur("hare_ear_out", "#8d6c45", [("#1d1815", ("z", 0.512, 0.525), 1.0)]
             + (thin_layers((0.03, -0.15, 0.49), 0.03, seed=2, scale=120) if reveal else []), scale=85, seed=5)
    ei = fur("hare_ear_in", "#d9b9a0", [("#e9d6c0", ("ax", 0.02, 0.04), 0.5), ("#1d1815", ("z", 0.517, 0.528), 1.0)],
             scale=120, seed=6, dab=0.06)
    for s in (1, -1):
        M = K.T((s * 0.02, -0.155, 0.402), (-10, s * 10, s * 38))
        objs.append(ear(f"hare_ear{s}", 0.145, 0.025, eo, ei, M, cup0=2.6, cup1=0.8, thick=0.0035, base=0.45,
                        peak=0.5, bend=-0.07))

    if variant == "tell":
        objs.append(seam(body, (0, -0.135, 0.3), (0, -0.5, 0.86), "hare_seam", r=0.00045, color="#6e5034"))
    if reveal:
        rnd = random.Random(7)
        m = mech_mats()
        amber = K.mat("mech_amber", AMBER, rough=0.3)
        facet(body, (0.075, 0.1, 0.14), 0.05, 0.016)
        cen = Vector((0.07, -0.01, 0.2))
        K.recess_faces(body, lambda c, n: c.x > 0.03 and (c - cen).length < 0.036, 0.03, m["dark"], m["bone"],
                       inset=0.003)
        objs.append(K.sphere("hare_resin", 0.02, loc=(0.045, -0.018, 0.2), scale=(0.7, 1.2, 1.0), material=amber))
        objs.append(K.sphere("hare_resin2", 0.012, loc=(0.05, 0.006, 0.212), material=m["resin"]))
        objs += fibres("hare_fib", (0.06, -0.01, 0.195), (1, -0.1, -0.2), rnd, n=12, length=0.04, r=0.0012)
        objs.append(seam(body, (0, -0.135, 0.3), (0, -0.5, 0.86), "hare_seam", r=0.0009))
    return objs



# ----------------------------------------------------------------------------- deer (a fallow-type doe)
def hoof(name, p, material, r=0.022, h=0.04, lean=-0.012, M=None):
    """Small cloven hoof: two tapered toes."""
    objs = []
    for s in (1, -1):
        bm = bmesh.new()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=8, radius1=r, radius2=r * 0.72, depth=h,
                              matrix=Matrix.Translation((0, 0, h / 2)))
        for v in bm.verts:
            v.co.x = v.co.x * 0.5 + s * r * 0.5
            v.co.y = v.co.y * 1.25 + (lean if v.co.z < h / 2 else 0.0)
            if v.co.z < h / 2 and v.co.y < 0:
                v.co.y *= 1.25
        bm.transform((M or Matrix.Identity(4)) @ Matrix.Translation(p))
        ob = K.obj_from_bm(f"{name}{s}", bm, material)
        K.set_smooth(ob, True, 50)
        objs.append(ob)
    return objs


def aim_matrix(p, axis, face):
    """Frame at p with local +Z along `axis` and local -Y turned toward `face` (used to set ears)."""
    z = Vector(axis).normalized()
    y = -Vector(face)
    y = (y - z * y.dot(z)).normalized()
    x = y.cross(z).normalized()
    return Matrix(((x.x, y.x, z.x, p[0]), (x.y, y.y, z.y, p[1]), (x.z, y.z, z.z, p[2]), (0, 0, 0, 1)))


def deer_body(variant="plain"):
    """Grazing doe, proportions taken off the storybook mockup: high rounded croup sloping down to low withers, deep
    body, slender neck, head down in the grass; the right legs a stride apart, the left ones carrying her."""
    tell = variant in ("tell", "reveal")
    reveal = variant == "reveal"
    b = Blob("deer_body")
    # trunk: one unbroken line from the croup down to the withers, deep ribcage, tucked flank
    b.limb([(0, 0.35, 0.79), (0, 0.25, 0.795), (0, 0.1, 0.735), (0, -0.08, 0.675), (0, -0.23, 0.645),
            (0, -0.33, 0.625)], [0.115, 0.147, 0.172, 0.19, 0.182, 0.15], sx=0.67, n=3)
    b.ell((0, -0.36, 0.565), (0.075, 0.09, 0.13), rot=(24, 0, 0))    # breast
    # neck, sweeping down to the grass: deep at the base, laterally flat
    b.limb([(0, -0.29, 0.67), (0, -0.41, 0.545), (0, -0.53, 0.43), (0, -0.625, 0.34)],
           [0.145, 0.1, 0.07, 0.057], sx=0.76, n=3)
    # head: modelled level (as an alert head) about its skull centre, then pitched down to graze
    HC = Vector((0, -0.665, 0.29))
    Mh = Matrix.Translation(HC) @ Matrix.Rotation(math.radians(66), 4, "X") @ Matrix.Scale(1.1, 4)

    def hp(p):
        return tuple(Mh @ Vector(p))

    def hd(d):
        return tuple((Mh.to_3x3() @ Vector(d)).normalized())

    b.M = Mh
    b.ell((0, 0, 0), (0.061, 0.088, 0.068), rot=(24, 0, 0))                     # skull
    b.limb([(0, -0.035, -0.008), (0, -0.13, -0.05), (0, -0.2, -0.074)], [0.056, 0.039, 0.028], sx=0.82)
    b.ell((0, -0.06, -0.058), (0.03, 0.075, 0.032), rot=(26, 0, 0))             # jaw
    b.ell2((0.029, 0.0, -0.034), (0.022, 0.048, 0.04))                        # cheek / masseter
    b.ell2((0.041, -0.03, 0.026), (0.018, 0.032, 0.016), rot=(20, 0, 0))        # brow over the eye
    b.M = Matrix.Identity(4)
    # forelegs: shoulder blade, upper arm, elbow, forearm, knee (carpus), cannon, fetlock, pastern
    LX = 0.082
    fore = {}
    for s in (1, -1):
        step = -0.2 if s == -1 else 0.0             # the right foreleg a stride ahead
        b.ell(mx((0.082, -0.255, 0.635), s), (0.05, 0.1, 0.155), rot=(20, 0, 0))

        def st(p, step=step):                        # swing the leg forward about the shoulder
            k = max(0.0, (0.6 - p[2]) / 0.6)
            return (p[0], p[1] + step * k, p[2])
        up = [st((LX, -0.27, 0.6)), st((LX + 0.004, -0.205, 0.48)), st((LX, -0.185, 0.36)), st((LX, -0.175, 0.25))]
        lo = [st((LX, -0.175, 0.25)), st((LX, -0.165, 0.16)), st((LX, -0.16, 0.085)), st((LX, -0.185, 0.045))]
        ur = [0.07, 0.056, 0.035, 0.027]
        lr = [0.027, 0.0175, 0.022, 0.02]
        fore[s] = (up, lo)
        if reveal and s == 1:
            # the knee is pushed back the wrong way: forearm angles back to it, cannon comes forward to the hoof
            KN = (LX, -0.075, 0.265)
            b.limb([mx(p, s) for p in up[:3]] + [KN], ur[:3] + [0.032])
        else:
            b.limb([mx(p, s) for p in up + lo[1:]], ur + lr[1:], n=2)
    # hind legs: big smooth haunch, stifle, gaskin, hock, cannon, fetlock, pastern
    HX = 0.082
    b.ell2((0.072, 0.29, 0.725), (0.062, 0.145, 0.18), rot=(-16, 0, 0))
    hind = {1: [(HX, 0.29, 0.66), (HX + 0.004, 0.26, 0.55), (HX, 0.375, 0.455), (HX, 0.47, 0.37), (HX, 0.492, 0.22),
                (HX, 0.505, 0.09), (HX, 0.483, 0.045)],
            -1: [(HX, 0.27, 0.66), (HX + 0.004, 0.2, 0.55), (HX, 0.265, 0.45), (HX, 0.335, 0.355), (HX, 0.29, 0.215),
                 (HX, 0.25, 0.09), (HX, 0.222, 0.045)]}
    for s in (1, -1):
        h = hind[s]
        b.limb([mx(p, s) for p in h], [0.105, 0.083, 0.048, 0.029, 0.019, 0.023, 0.02], n=2)
        b.limb([mx((HX, h[2][1] + 0.0, 0.53), s), mx((HX, h[3][1] + 0.012, 0.382), s)], [0.036, 0.021])  # hamstring
    # tail, hanging close down the rump
    b.limb([(0, 0.43, 0.84), (0, 0.468, 0.785), (0, 0.474, 0.65)], [0.024, 0.028, 0.013], sx=0.85, n=3)
    body = b.mesh(None, voxel=0.0065, smooth=16, tris=17000)
    objs = [body]

    hoof_m = K.mat("deer_hoof", "#2a2420", rough=0.45)
    paint.recipe(hoof_m, [("#5b5048", ("nz", 0.5, 1.0), 0.4)], var=0.04, strokes=0.15, even=True)
    for s in (1, -1):
        if not (reveal and s == 1):
            p = fore[s][1][-1]
            objs += hoof(f"deer_hoofF{s}", (s * LX, p[1] - 0.004, 0.0), hoof_m, r=0.023, h=0.043)
        objs += hoof(f"deer_hoofH{s}", (s * HX, hind[s][-1][1] - 0.004, 0.0), hoof_m, r=0.023, h=0.043)

    nose = Vector(hp((0, -0.226, -0.08)))
    coat = ("z", 0.42, 0.5)
    hk = [Vector(mx(hind[s][3], s)) + Vector((0, 0.02, 0.0)) for s in (1, -1)]
    L = [
        # broad brush patches, the same on both flanks (she is made): sunlit chestnut, deep red-brown shade
        ("#b56a34", ("fx_patch", 5.5, 0.5, 0.58, (1, 0.8, 1), 3, True), 0.55),
        ("#7a3f20", ("fx_patch", 6.5, 0.53, 0.6, (1, 0.8, 1), 9, True), 0.5),
        ("#c27a40", both(lambda s: ("fx_ell", (s * 0.12, -0.05, 0.66), (0.08, 0.13, 0.085), 0.7)), 0.45),   # ribs
        ("#c27a40", both(lambda s: ("fx_ell", (s * 0.12, -0.29, 0.62), (0.07, 0.055, 0.12), 0.7)), 0.45),   # shoulder
        ("#bd7239", both(lambda s: ("fx_ell", (s * 0.12, 0.31, 0.72), (0.08, 0.085, 0.13), 0.7)), 0.4),     # haunch
        ("#6e381d", both(lambda s: ("fx_ell", (s * 0.12, -0.165, 0.57), (0.09, 0.022, 0.12), 0.9)), 0.5),   # behind it
        ("#6e381d", both(lambda s: ("fx_ell", (s * 0.12, 0.155, 0.64), (0.09, 0.025, 0.11), 0.9)), 0.45),   # flank fold
        ("#7d4423", allof(("nz", 0.55, 0.95), ("z", 0.74, 0.84)), 0.45),                      # darker back
        ("#f4ead6", allof(("nz", -0.12, -0.42), ("z", 0.64, 0.56), ("y", -0.17, -0.135), ("y", 0.17, 0.12),
                          ("z", 0.40, 0.44)), 1.0),                                                    # belly
        ("#e8d6b4", allof(("z", 0.53, 0.48), ("z", 0.26, 0.38), ("y", -0.4, -0.36),
                          both(lambda s: allof(("fx_ndir", (-s, 0, 0), 0.5, 0.8), ("x", 0.0, s * 0.01)))), 0.7),                # inner legs
        ("#8a6a4c", ("z", 0.3, 0.12), 0.5),                                                   # greyer shanks
        ("#f6eedd", allof(("fx_ell", (0, 0.45, 0.7), (0.088, 0.1, 0.17), 0.12), ("ny", 0.35, 0.55)), 1.0),  # rump edge
        ("#33231a", anyof(*[("sphere", tuple(h), 0.03, 0.02) for h in hk]), 0.8),            # dark point of hock
        ("#33241b", allof(("ax", 0.03, 0.025), ("y", 0.452, 0.462), ("z", 0.62, 0.64)), 0.95),   # dark tail
        ("#eee2ca", allof(("sphere", hp((0, 0.0, -0.08)), 0.055, 0.04), ("fx_ndir", hd((0, 0, -1)), 0.2, 0.7)), 0.7),
        ("#e9dbc2", ("sphere", hp((0, -0.17, -0.106)), 0.026, 0.022), 0.85),                   # chin
        ("#5a3a28", ("sphere", hp((0, -0.2, -0.07)), 0.036, 0.03), 0.75),                      # dusky muzzle
        ("#241c19", ("sphere", tuple(nose), 0.024, 0.01), 1.0),                                 # nose
        ("#6d3d22", allof(("sphere", hp((0, -0.09, 0.02)), 0.07, 0.03), ("ax", 0.03, 0.012)), 0.45),  # face blaze
    ]
    if tell:   # summer spots, but in a perfect lattice, mirrored exactly: barely there
        L.append(("#e9dcc0", allof(("fx_mspots", 15, 0.19, (1, 1, 1), 4, True, 0.0),
                                   ("z", 0.66, 0.74), ("y", -0.26, -0.18), ("y", 0.4, 0.3), ("nz", 0.98, 0.7)), 0.34))
    em = K.mat("deer_eye", "#2a1a10", rough=0.06)
    eL = []
    er = 0.0155
    for s in (1, -1):
        e, c, n = eye(body, f"deer_eye{s}", hp((s * 0.05, -0.045, 0.024)), hd((-s, 0.12, 0)), er, em, sink=0.62)
        objs.append(e)
        eL += eye_layers(c, n, er, pupil="#0a0807", pupil_r=0.8, up=hd((0, 0.7, 0.7)), fwd=hd((0, -1, 0)))
        L += rim_layers(c, n, er, pale=("#d9b68a", 1.9, 0.35), sink=0.62, w=0.4)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)

    hock = Vector(hind[1][3])
    thin = []
    if variant == "tell":
        thin += thin_layers((HX, hock.y + 0.02, hock.z + 0.008), 0.032, seed=3, scale=110)   # point of the hock
    if reveal:
        thin += thin_layers((0.11, 0.3, 0.73), 0.18, seed=4, scale=34)               # haunch
        thin += thin_layers((LX + 0.01, -0.12, 0.31), 0.1, seed=6, scale=60, solid=0.75)   # round the bad knee
        thin += thin_layers(hp((-0.045, -0.05, 0.0)), 0.07, seed=9, scale=60)         # cheek
        thin += thin_layers((0.06, -0.43, 0.56), 0.09, seed=12, scale=50)            # neck
    fm = fur("deer_fur", "#8c4f27", L + thin, scale=26, stretch=(1, 0.5, 0.7), seed=2, dab=0.0, strokes=0.34)
    body.data.materials.append(fm)

    # ears: narrow upright leaves, dark along the edges
    edge = [("#3a281e", ("fx_attr", "fx_rim", 0.5, 0.85), 0.9)]
    eo = fur("deer_ear_out", "#7c4a2b", edge, scale=40, seed=5)
    ei = fur("deer_ear_in", "#a67c5a", edge, scale=40, seed=6, dab=0.05)
    for s in (1, -1):
        M = aim_matrix(hp((s * 0.036, 0.048, 0.036)), (s * 0.42, -0.32, 1.0), (s * 0.75, -0.75, 0.0))
        objs.append(ear(f"deer_ear{s}", 0.145, 0.03, eo, ei, M, cup0=2.5, cup1=0.75, thick=0.005, base=0.45,
                        peak=0.45, bend=-0.03, point=1.8))

    if tell:
        g0, g1 = Vector(hind[1][2]), hock
        objs.append(seam(body, tuple(g0.lerp(g1, 0.45)), tuple(g1 - g0), "deer_seam", r=0.0018 if reveal else 0.0009,
                         color="#5e3c22"))      # round the left gaskin
    if reveal:
        rnd = random.Random(5)
        m = mech_mats()
        amber = K.mat("mech_amber", AMBER, rough=0.3)
        facet(body, (0.11, 0.3, 0.73), 0.14, 0.045)
        # the left foreleg bends backwards at the knee on a clean ball joint: the cannon comes forward to the hoof
        jc = Vector(KN)
        objs.append(K.ico("deer_joint", 0.034, loc=jc, material=m["bone"], sub=1, smooth=False))
        c1 = K.torus("deer_collar", 0.034, 0.006, loc=(0, 0, 0.034), material=m["resin"], seg=16, rseg=6)
        c1.data.transform(Matrix.Translation(jc) @ TL._basis(Vector(fore[1][0][2]) - jc, up=(1, 0, 0)))
        objs.append(c1)
        objs.append(K.cyl("deer_pin", 0.009, 0.009, 0.086, loc=jc - Vector((0.043, 0, 0)), rot=(0, 90, 0),
                          material=amber, seg=8))
        foot = Vector((LX, -0.235, 0.045))
        d = (foot - jc).normalized()
        Mleg = Matrix.Translation(jc) @ TL._basis(d, up=(1, 0, 0))
        span = (foot - jc).length
        lb = Blob("deer_shank")
        lb.M = Mleg
        lb.limb([(0, 0, 0.045), (0, 0.0, span * 0.5), (0, 0.0, span * 0.84), (0, 0.0, span)],
                [0.028, 0.021, 0.026, 0.023])
        shank = lb.mesh(fm, voxel=0.006, smooth=4, tris=1500, sym=False)
        objs.append(shank)
        c2 = K.torus("deer_collar2", 0.024, 0.0055, loc=(0, 0, 0.045), material=m["resin"], seg=16, rseg=6)
        c2.data.transform(Mleg)
        objs.append(c2)
        objs += hoof("deer_hoofR", (LX, foot.y - 0.004, 0.0), hoof_m, r=0.023, h=0.043)
        objs += fibres("deer_fib", jc + Vector((0, 0.02, 0.01)), (0, 0.6, -0.5), rnd, n=7, length=0.05, r=0.0022,
                       spread=0.4)
    return objs


# ----------------------------------------------------------------------------- fox
def fox_body(variant="plain"):
    tell = variant in ("tell", "reveal")
    reveal = variant == "reveal"
    b = Blob("fox_body")
    # lean trunk: deep narrow ribcage, tucked waist, small hips
    b.limb([(0, 0.2, 0.375), (0, 0.06, 0.38), (0, -0.1, 0.385), (0, -0.2, 0.39)], [0.088, 0.082, 0.09, 0.086],
           sx=0.8, n=3)
    b.ell((0, -0.11, 0.342), (0.072, 0.135, 0.108))                                       # ribcage
    b.ell((0, -0.235, 0.345), (0.06, 0.065, 0.095), rot=(25, 0, 0))                     # breast
    b.limb([(0, -0.22, 0.405), (0, -0.29, 0.47), (0, -0.33, 0.512)], [0.08, 0.07, 0.061], sx=0.9, n=2)
    b.ell((0, -0.37, 0.54), (0.064, 0.07, 0.057), rot=(12, 0, 0))                      # broad skull
    b.limb([(0, -0.41, 0.532), (0, -0.475, 0.508), (0, -0.516, 0.497)], [0.041, 0.026, 0.0165], sx=0.88)
    b.ell2((0.05, -0.362, 0.505), (0.031, 0.042, 0.04), rot=(0, 25, 0))                 # cheek ruffs
    b.ell((0, -0.44, 0.496), (0.023, 0.05, 0.017), rot=(14, 0, 0))                     # jaw
    # forelegs: slender
    b.ell2((0.055, -0.2, 0.35), (0.034, 0.06, 0.085), rot=(15, 0, 0))
    b.limb2([(0.063, -0.2, 0.31), (0.066, -0.168, 0.23), (0.063, -0.186, 0.09), (0.063, -0.19, 0.03),
             (0.063, -0.226, 0.019)], [0.04, 0.029, 0.0175, 0.018, 0.0165])
    # hind legs: thigh, stifle forward, hock back, long foot
    b.ell2((0.054, 0.18, 0.33), (0.045, 0.092, 0.115), rot=(-15, 0, 0))
    b.limb2([(0.066, 0.17, 0.3), (0.07, 0.142, 0.215), (0.068, 0.232, 0.115), (0.067, 0.224, 0.03),
             (0.067, 0.19, 0.019)], [0.054, 0.039, 0.019, 0.0175, 0.0165])
    # brush
    b.limb([(0, 0.265, 0.38), (0, 0.39, 0.315), (0, 0.53, 0.255), (0, 0.66, 0.225), (0, 0.74, 0.215)],
           [0.04, 0.07, 0.082, 0.06, 0.02], n=3)
    body = b.mesh(None, voxel=0.0045, smooth=6, tris=12500, fur_amp=0.001, fur_freq=30, fur_stretch=(1, 0.3, 0.8))
    objs = [body]

    white = "#f3ecdd"
    L = [
        ("#d98a45", ("fx_patch", 9, 0.52, 0.6, (1, 0.55, 1), 3, True), 0.5),                   # broad brush patches
        ("#9a4518", ("fx_patch", 10, 0.54, 0.61, (1, 0.55, 1), 8, True), 0.5),
        ("#d9813a", allof(("z", 0.4, 0.3), ("nz", 0.5, -0.3)), 0.5),                           # brighter flanks
        ("#8f4a22", allof(("nz", 0.4, 0.95), ("y", -0.3, -0.2), ("y", 0.5, 0.3)), 0.5),        # darker back
        ("#8c7a6a", allof(("fx_ell", (0, 0.2, 0.32), (0.2, 0.09, 0.1), 0.6), ("nz", 0.6, -0.2)), 0.3),    # grey haunch
        (white, anyof(allof(("nz", -0.2, -0.75), ("z", 0.36, 0.26), ("y", 0.0, -0.1)),
                      allof(("fx_ell", (0, -0.29, 0.38), (0.05, 0.075, 0.11), 0.5), ("ny", 0.1, -0.5))), 1.0),
        ("#e9dcc6", allof(("nz", -0.3, -0.8), ("y", -0.05, 0.05), ("z", 0.33, 0.27)), 0.8),       # pale belly, aft
        (white, allof(("fx_ell", (0, -0.45, 0.486), (0.06, 0.1, 0.022), 0.3), ("nz", 0.5, 0.0)), 1.0),   # chin, lips
        (white, both(lambda s: ("fx_ell", (s * 0.05, -0.38, 0.483), (0.025, 0.04, 0.018), 0.5)), 0.9),    # cheeks
        (white, ("y", 0.645, 0.685), 1.0),                                                    # tail tip
        ("#3a2a22", allof(("y", 0.38, 0.56), ("nz", 0.5, 0.9), ("y", 0.645, 0.6)), 0.3),       # dusky brush top
        ("#16110f", allof(("z", 0.19, 0.1), ("y", 0.38, 0.31)), 1.0),                         # black stockings
        ("#2a1a14", allof(("z", 0.24, 0.17), ("y", -0.1, -0.16), ("ny", 0.2, -0.4)), 0.8),     # dark fronts of forelegs
        ("#16110f", ("fx_ell", (0, -0.528, 0.498), (0.018, 0.016, 0.016), 0.25), 1.0),          # nose
        ("#4a2c1c", both(lambda s: ("fx_ell", (s * 0.022, -0.462, 0.513), (0.008, 0.035, 0.012), 0.6)), 0.6),  # tear lines
    ]
    em = K.mat("fox_eye", "#a8691c", rough=0.08)
    eL = []
    er = 0.0088
    for s in (1, -1):
        e, c, n = eye(body, f"fox_eye{s}", (s * 0.04, -0.42, 0.554), (-s, 0.5, -0.1), er, em, sink=0.5)
        objs.append(e)
        eL += eye_layers(c, n, er, pupil_r=0.6)
        L += rim_layers(c, n, er, dark="#1f1512", sink=0.5, w=0.35)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)

    thin = []
    if variant == "tell":
        thin += thin_layers((0, 0.73, 0.215), 0.03, seed=3, scale=160)                 # tip of the brush
    if reveal:
        thin += thin_layers((0.06, -0.415, 0.565), 0.085, seed=4, scale=70, solid=0.7)
        thin += thin_layers((0.03, 0.62, 0.25), 0.12, seed=7, scale=50)
        thin += thin_layers((0.08, -0.2, 0.2), 0.06, seed=5, scale=80)
    fm = fur("fox_fur", "#c2642a", L + HAIR + thin, scale=30, stretch=(1, 0.4, 0.7), seed=4, dab=0.0)
    body.data.materials.append(fm)

    eo = fur("fox_ear_out", "#1d1715", [("#c2642a", ("z", 0.615, 0.59), 1.0)]
             + (thin_layers((0.045, -0.37, 0.64), 0.05, seed=2, scale=90) if reveal else []), scale=90, seed=5)
    ei = fur("fox_ear_in", "#7a5a46", [("#e6d6bd", ("fx_attr", "fx_rim", 0.35, 0.75), 0.8), ("#2a1d18", ("z", 0.625, 0.65), 0.85)],
             scale=40, seed=6, dab=0.0)
    for s in (1, -1):
        M = K.T((s * 0.046, -0.352, 0.572), (-10, s * 16, s * 20))
        objs.append(ear(f"fox_ear{s}", 0.09, 0.04, eo, ei, M, cup0=1.7, cup1=0.7, thick=0.006, base=0.95,
                        peak=0.2, bend=-0.03, point=1.35))
    rnd = random.Random(3)
    # fluff: cheek ruffs, chest, brush  (mirrored exactly: made things are symmetrical)
    def half(fn):
        return lambda c, n: c.x > 0.004 and fn(c, n)
    tree = tree_of(body)
    for args, kw in (
            ((0.026, 0.13, 0.027, half(lambda c, n: 0.31 < c.y < 0.7 and not (reveal and c.z > 0.27 and c.y > 0.5)),
              lambda c: (c.x * 1.5, 1, -0.32)), dict(lift=0.07, curl=0.12)),                         # brush
            ((0.022, 0.05, 0.022, half(lambda c, n: (c - Vector((0.055, -0.35, 0.5))).length < 0.05 and n.x > 0.2),
              (0.35, 0.75, -0.6)), dict(lift=0.16, curl=0.1)),                                       # cheek ruff
            ((0.0225, 0.085, 0.022, half(lambda c, n: 0.29 < c.z < 0.45 and c.y < -0.24 and n.y < 0.1),
              lambda c: (c.x * 3, 0.1, -1)), dict(lift=0.06, curl=0.1)),                             # bib
            ((0.032, 0.075, 0.034, half(lambda c, n: c.y > 0.17 and c.y < 0.29 and 0.22 < c.z < 0.4 and n.y > 0.2
                                        and not reveal), (0, 0.3, -1)), dict(lift=0.08, curl=0.1))):  # breeches
        sp, ln, wd, wh, fl = args
        objs += twin_locks(locks("fox_locks", body, tree, fm, rnd, sp, ln, wd, wh, fl, cols=2, rows=2, jitter=0.07,
                                 spread=0.12, root=0.2, **kw))

    if tell:
        objs.append(seam(body, (0, 0.3, 0.37), (0, 0.8, -0.45), "fox_seam", r=0.0014 if reveal else 0.0007, color="#6a3414"))
    if reveal:
        m = mech_mats()
        amber = K.mat("mech_amber", AMBER, rough=0.3)
        facet(body, (0.06, -0.42, 0.55), 0.06, 0.018)
        facet(body, (0.03, 0.62, 0.25), 0.09, 0.03)
        rnd = random.Random(11)
        cen = Vector((0.07, -0.07, 0.35))
        K.recess_faces(body, lambda c, n: c.x > 0.03 and (c - cen).length < 0.05, 0.035, m["dark"], m["bone"],
                       inset=0.004)
        objs.append(K.sphere("fox_resin", 0.026, loc=(0.03, -0.06, 0.345), scale=(0.7, 1.2, 1.0), material=amber))
        objs.append(K.sphere("fox_resin2", 0.015, loc=(0.036, -0.09, 0.36), material=m["resin"]))
        objs += fibres("fox_fib", (0.05, -0.07, 0.34), (1, 0, -0.3), rnd, n=12, length=0.055, r=0.0016)
    return objs




# ----------------------------------------------------------------------------- birds
def blade(name, p0, p1, w, material, thick=0.003, up=(0, 0, 1), taper=0.45):
    """A flight feather: flat tapered slat from p0 to p1."""
    return TL.bar(name, p0, p1, w, thick, material, bevel=thick * 0.3, up=up, taper=taper)


def bird_legs(name, material, hip, heel, foot, r, toe=0.04, back=0.022, spread=28, ground=0.0):
    """Two legs: shank, backward heel joint, scaly tarsus, three toes forward and one back with claws."""
    objs = []
    for s in (1, -1):
        h, k, f = Vector(mx(hip, s)), Vector(mx(heel, s)), Vector(mx(foot, s))
        objs.append(TL.sweep(f"{name}_leg{s}", [h, k, f], [r * 1.25, r * 1.1, r], material, sides=6))
        for i, a in enumerate((-spread, 0, spread, 180)):
            L = back if a == 180 else toe * (1.0 if a == 0 else 0.86)
            ang = math.radians(a + s * 6 * (1 if a != 180 else 0))
            d = Vector((math.sin(ang), -math.cos(ang), 0))
            z = ground + r * 0.75
            pts = [f, Vector((f.x, f.y, z)) + d * L * 0.3, Vector((f.x, f.y, z)) + d * L * 0.8,
                   Vector((f.x, f.y, ground + r * 0.1)) + d * L * 1.12]
            objs.append(TL.sweep(f"{name}_toe{s}{i}", pts, [r * 0.9, r * 0.8, r * 0.65, r * 0.12], material, sides=5))
    return objs


def plume_mat(name, hexc, layers, scale=120.0, real=False, rough=0.5, **kw):
    """Feather paint: overlapping scale-shaped dabs (mirrored: made)."""
    return fur(name, hexc, layers, real=real, scale=scale, stretch=(1, 0.45, 0.8), rough=rough, sheen=0.0, **kw)


def rook_body(variant="plain"):
    tell = variant in ("tell", "reveal")
    reveal = variant == "reveal"
    b = Blob("rook_body")
    b.ell((0, 0.01, 0.165), (0.062, 0.115, 0.07), rot=(-28, 0, 0))
    b.limb([(0, -0.02, 0.178), (0, -0.056, 0.2), (0, -0.088, 0.246), (0, -0.108, 0.288)],
           [0.062, 0.06, 0.044, 0.037], sx=0.92, n=3)                               # breast into the neck, one line
    b.ell((0, -0.11, 0.303), (0.033, 0.042, 0.034), rot=(10, 0, 0))                # peaked crown
    b.limb([(0, -0.128, 0.296), (0, -0.156, 0.286)], [0.027, 0.017])              # bare face
    b.ell2((0.036, 0.03, 0.112), (0.028, 0.04, 0.056), rot=(18, 0, 0))            # shaggy "trousers"
    b.limb([(0, 0.09, 0.128), (0, 0.15, 0.1)], [0.04, 0.022])
    body = b.mesh(None, voxel=0.003, smooth=5, tris=5400, fur_amp=0.0006, fur_freq=60, fur_stretch=(1, 0.4, 0.8))
    objs = [body]
    blue, violet = "#2c3a6e", "#43305f"
    L = [
        # gloss laid on in long soft strokes that follow the feathers, not in flecks
        ("#26305a", allof(("nz", -0.1, 0.8), ("fx_patch", 14, 0.46, 0.6, (1, 0.45, 0.8), 1, True)), 0.6),
        ("#352a4c", allof(("nz", -0.4, 0.6), ("fx_patch", 16, 0.52, 0.64, (1, 0.45, 0.8), 6, True)), 0.5),
        ("#3f4a72", allof(("nz", 0.45, 1.0), ("fx_patch", 34, 0.55, 0.63, (1, 0.25, 0.7), 3, True)), 0.4),
        ("#0b0a0d", ("nz", -0.1, -0.7), 0.6),
        ("#c9c3b4", ("fx_ell", (0, -0.152, 0.287), (0.03, 0.026, 0.024), 0.3), 1.0),                   # bare face
        ("#8f887a", allof(("fx_ell", (0, -0.152, 0.287), (0.03, 0.026, 0.024), 0.3),
                          ("fx_cell", 500, 0.3, 0.29, (1, 1, 1), 2, True)), 0.5),
    ]
    em = K.mat("rook_eye", "#191310", rough=0.05)
    eL = []
    er = 0.0062
    for s in (1, -1):
        e, c, n = eye(body, f"rook_eye{s}", (s * 0.03, -0.125, 0.303), (-s, 0.25, 0), er, em, sink=0.45)
        objs.append(e)
        eL += eye_layers(c, n, er, pupil="#050404", pupil_r=0.75)
        L += rim_layers(c, n, er, dark="#060507", sink=0.45, w=0.3)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)
    thin = []
    BACK = Vector((0, 0.02, 0.232))
    if variant == "tell":
        thin += thin_layers((0, -0.105, 0.337), 0.016, seed=3, scale=260)             # crown
    if reveal:
        thin += thin_layers((0.03, -0.09, 0.3), 0.04, seed=4, scale=150)
        thin += thin_layers((0.04, 0.05, 0.12), 0.045, seed=8, scale=130)
    fm = plume_mat("rook_plume", "#15141a", L + FEATHER + thin, scale=45, seed=2, dab=0.0, strokes=0.2,
                   rough=0.36)
    body.data.materials.append(fm)

    # beak: long, straight, pale horn at the base
    bk = K.mat("rook_beak", "#34353a", rough=0.4)
    paint.recipe(bk, [("#b3ad9f", ("y", -0.185, -0.158), 0.9), ("#141316", ("y", -0.2, -0.218), 0.8),
                      ("#17161a", ("fx_ell", (0, -0.185, 0.2815), (0.03, 0.04, 0.0012), 0.4), 0.8)],
                 var=0.05, strokes=0.2, even=True, stroke_scale=120)
    objs.append(TL.sweep("rook_beak", [(0, -0.145, 0.29), (0, -0.172, 0.285), (0, -0.198, 0.277), (0, -0.216, 0.268)],
                         [0.0145, 0.0115, 0.0075, 0.0015], bk, sides=8, squash=1.15))

    # wings and tail: separate overlapping plates and slats
    wm = plume_mat("rook_wing", "#121116", [
        ("#26305a", ("fx_patch", 15, 0.46, 0.6, (1, 0.35, 0.8), 4, True), 0.6),
        ("#352a4c", ("fx_patch", 17, 0.54, 0.64, (1, 0.35, 0.8), 9, True), 0.5)] + FEATHER
        + (thin_layers((0.075, 0.07, 0.165), 0.05, seed=5, scale=110) if reveal else [])
        + (thin_layers((0.03, 0.245, 0.06), 0.016, seed=5, scale=240) if variant == "tell" else []),
        scale=45, seed=7, dab=0.0, strokes=0.2, rough=0.38)
    for s in (1, -1):
        w = K.sphere(f"rook_wing{s}", 1.0, loc=(s * 0.05, 0.03, 0.172), scale=(0.019, 0.118, 0.056),
                     rot=(-29, 0, s * 5), material=wm, seg=14, rings=9)
        objs.append(w)
        for i in range(4):
            p0 = Vector((s * (0.066 - i * 0.004), 0.07 + i * 0.012, 0.165 - i * 0.012))
            p1 = Vector((s * (0.05 - i * 0.012), 0.2 + i * 0.016, 0.098 - i * 0.004))
            objs.append(blade(f"rook_prim{s}{i}", p0, p1, 0.034 - i * 0.003, wm, up=(s * 0.9, 0, 0.45)))
        if s > 0:        # rows of broad overlapping coverts, the same on both wings
            objs += twin_locks(locks("rook_cov", w, tree_of(w), wm, random.Random(8), 0.022, 0.062, 0.033,
                                     lambda c, n: n.x > 0.05 and c.y < 0.13, (0.1, 0.86, -0.5), lift=0.05, curl=0.0, cols=4,
                                     rows=2, jitter=0.04, spread=0.1, round_tip=True))
    for i in range(5):
        a = (i - 2) * 9
        p1 = Vector((math.sin(math.radians(a)) * 0.16, 0.115 + math.cos(math.radians(a)) * 0.16,
                     0.05 - abs(i - 2) * 0.003))
        objs.append(blade(f"rook_tail{i}", (math.sin(math.radians(a)) * 0.02, 0.115, 0.108 - abs(i - 2) * 0.002), p1,
                          0.036, wm, thick=0.0035, taper=0.75))
    lm = K.mat("rook_leg", "#26231f", rough=0.5)
    paint.recipe(lm, [("#4a463f", ("fx_cell", 700, 0.6, 0.62, (1, 1, 0.3), 1, True), 0.5)], var=0.05, strokes=0.1,
                 even=True)
    objs += bird_legs("rook", lm, (0.036, 0.03, 0.09), (0.036, 0.05, 0.056), (0.036, 0.018, 0.007), 0.0048,
                      toe=0.042, back=0.024)
    if tell:
        objs.append(seam(body, (0, -0.09, 0.25), (0, -0.6, 0.8), "rook_seam", r=0.001 if reveal else 0.0005,
                         color="#474c60"))
    if reveal:
        # a hatch stands open in its back; copper wiring inside (the only copper in any animal)
        m = mech_mats()
        rnd = random.Random(4)
        top, _ = K.surface_point(body, (0, BACK.y, 1.0), (0, 0, -1))
        hw, hl = 0.026, 0.042
        # a clean, square-section frame round the opening, laid on the surface before it is cut
        ring = []
        corners = [(-hw, -hl), (hw, -hl), (hw, hl), (-hw, hl)]
        for k in range(4):
            (x0, y0), (x1, y1) = corners[k], corners[(k + 1) % 4]
            for i in range(6):
                t = i / 6
                q, _ = K.surface_point(body, (x0 + (x1 - x0) * t, top.y + y0 + (y1 - y0) * t, 1.0), (0, 0, -1))
                if q is not None:
                    ring.append(q + Vector((0, 0, 0.0012)))
        ring.append(ring[0])
        panel = K.recess_faces(body, lambda c, n: abs(c.x) < hw and abs(c.y - top.y) < hl and n.z > 0.2,
                               0.034, m["dark"], m["bone"], inset=0.002)
        objs.append(TL.sweep("rook_frame", ring, 0.0028, m["bone"], sides=4))
        # the hatch: a clean plate, painted black on top, bare pale underneath, swung up on its rear hinge
        zr = K.surface_point(body, (0, top.y + hl + 0.007, 1.0), (0, 0, -1))[0].z
        lid_bone = K.box("rook_hatch", (2 * hw + 0.004, 2 * hl + 0.004, 0.004), loc=(0, top.y, zr - 0.001),
                         material=m["bone"], bevel=0.0008, seg=1)
        lid_top = K.box("rook_hatch_top", (2 * hw + 0.002, 2 * hl + 0.002, 0.0025), loc=(0, top.y, zr + 0.002),
                        material=fm, bevel=0.0008, seg=1)
        hinge = Vector((0, top.y + hl + 0.002, zr + 0.0005))
        R = Matrix.Translation(hinge) @ Matrix.Rotation(math.radians(-118), 4, "X") @ Matrix.Translation(-hinge)
        for o in (lid_bone, lid_top):
            o.data.transform(R)
            objs.append(o)
        objs.append(K.cyl("rook_hinge", 0.003, 0.003, 2 * hw, loc=hinge + Vector((-hw, 0, 0)), rot=(0, 90, 0),
                          material=m["resin"], seg=8))
        c0 = Vector((0, top.y, top.z - 0.022))
        objs.append(K.box("rook_block", (0.03, 0.03, 0.012), loc=c0 + Vector((0, 0.018, -0.006)), material=m["resin"],
                          bevel=0.002))
        objs.append(TL.sweep("rook_coil", TL.helix(c0 + Vector((-0.016, -0.02, 0.0)), c0 + Vector((0.016, -0.02, 0.0)),
                                                   0.009, 7), 0.0016, m["copper"], sides=5))
        for i in range(7):
            x0 = -0.015 + i * 0.005
            p0 = c0 + Vector((x0, -0.03, -0.004))
            p1 = c0 + Vector((x0 * 0.6 + rnd.uniform(-0.004, 0.004), 0.0, 0.016 + rnd.uniform(0, 0.014)))
            p2 = c0 + Vector((x0, 0.03, -0.002))
            objs.append(TL.sweep(f"rook_wire{i}", TL.spline([p0, p1, p2], 5), 0.0013, m["copper"], sides=5))
        for i in range(3):
            p0 = c0 + Vector((-0.012 + i * 0.012, -0.01, 0.0))
            p1 = p0 + Vector((rnd.uniform(-0.01, 0.01), -0.035, 0.05 + rnd.uniform(0, 0.02)))
            p2 = p1 + Vector((rnd.uniform(-0.015, 0.015), -0.03, -0.012))
            objs.append(TL.sweep(f"rook_loose{i}", TL.spline([p0, p1, p2], 5), 0.0012, m["copper"], sides=5))
        facet(body, (0.03, -0.09, 0.3), 0.03, 0.012)
    return objs


def songbird_body(variant="plain"):
    tell = variant == "tell"
    b = Blob("songbird_body")
    b.ell((0, 0.0, 0.062), (0.03, 0.043, 0.034), rot=(-24, 0, 0))
    b.ell((0, -0.02, 0.066), (0.029, 0.03, 0.032))                                 # round breast
    b.ell((0, -0.033, 0.094), (0.0225, 0.025, 0.0225))                             # head
    b.limb([(0, 0.03, 0.055), (0, 0.055, 0.047)], [0.018, 0.009])
    body = b.mesh(None, voxel=0.0016, smooth=5, tris=3200, fur_amp=0.0003, fur_freq=120)
    objs = [body]
    red = "#d8642a"
    L = [
        ("#efe6d4", ("nz", 0.0, -0.6), 1.0),                                                         # pale belly
        ("#9aa2a6", anyof(("fx_ell", (0, -0.03, 0.078), (0.036, 0.04, 0.04), 0.25)), 0.7),            # grey edge
        (red, allof(("fx_ell", (0, -0.04, 0.078), (0.034, 0.034, 0.034), 0.18), ("ny", 0.25, -0.1)), 1.0),   # breast, face
        ("#e98a45", allof(("fx_ell", (0, -0.045, 0.084), (0.026, 0.026, 0.026), 0.3), ("ny", 0.2, -0.2),
                          ("fx_patch", 60, 0.44, 0.62, (1, 1, 0.6), 2, True)), 0.4),                  # sunlit strokes
        ("#b04a1c", allof(("fx_ell", (0, -0.04, 0.07), (0.032, 0.034, 0.026), 0.2), ("ny", 0.2, -0.1),
                          ("fx_patch", 70, 0.5, 0.65, (1, 1, 0.6), 7, True)), 0.3),
        ("#efe6d4", allof(("z", 0.056, 0.048), ("nz", 0.2, -0.3)), 1.0),
    ]
    em = K.mat("songbird_eye", "#120e0c", rough=0.05)
    eL = []
    er = 0.0036
    for s in (1, -1):
        e, c, n = eye(body, f"songbird_eye{s}", (s * 0.02, -0.042, 0.099), (-s, 0.2, 0), er, em, sink=0.4)
        objs.append(e)
        eL += eye_layers(c, n, er, pupil="#050404", pupil_r=0.8)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)
    thin = thin_layers((0.0, 0.118, 0.03), 0.012, seed=3, scale=400) if tell else []
    fm = plume_mat("songbird_plume", "#7b6747", L + (thin_layers((0.02, -0.03, 0.115), 0.008, seed=2, scale=500)
                                                    if tell else []), scale=100, seed=2, dab=0.0, strokes=0.3, rough=0.8)
    body.data.materials.append(fm)
    wm = plume_mat("songbird_wing", "#6d5a3e", [("#57472f", ("fx_patch", 55, 0.5, 0.58, (1, 0.35, 0.8), 4, True), 0.5),
                                                ("#93805c", ("fx_patch", 70, 0.56, 0.62, (1, 0.35, 0.8), 5, True), 0.45)] + FEATHER
                   + thin, scale=130, seed=7, dab=0.0, strokes=0.25, rough=0.8)
    for s in (1, -1):
        objs.append(K.sphere(f"songbird_wing{s}", 1.0, loc=(s * 0.0245, 0.012, 0.066), scale=(0.0055, 0.04, 0.02),
                             rot=(-26, 0, s * 6), material=wm, seg=12, rings=8))
        if s > 0:
            w = objs[-1]
            objs += twin_locks(locks("songbird_cov", w, tree_of(w), wm, random.Random(8), 0.0088, 0.024, 0.0135,
                                     lambda c, n: n.x > 0.05 and -0.016 < c.y < 0.045, (0.1, 0.88, -0.46), lift=0.05, curl=0.0, cols=3,
                                     rows=2, jitter=0.04, spread=0.12, round_tip=True))
        for i in range(2):
            p0 = Vector((s * (0.029 - i * 0.003), 0.025, 0.064 - i * 0.006))
            p1 = Vector((s * (0.016 - i * 0.006), 0.075 + i * 0.006, 0.043))
            objs.append(blade(f"songbird_prim{s}{i}", p0, p1, 0.014, wm, thick=0.0015, up=(s * 0.9, 0, 0.45)))
    for i in range(5):      # a short fan, a little cocked down and dished so it reads from the side
        a = (i - 2) * 8
        sa = math.sin(math.radians(a))
        objs.append(blade(f"songbird_tail{i}", (sa * 0.006, 0.046, 0.05 + abs(i - 2) * 0.001),
                          (sa * 0.062, 0.046 + math.cos(math.radians(a)) * 0.062, 0.027 + abs(i - 2) * 0.003),
                          0.019, wm, thick=0.0022, taper=0.85, up=(-sa * 1.2, 0, 1)))
    bk = K.mat("songbird_beak", "#2f2a26", rough=0.4)
    paint.recipe(bk, [], var=0.03, strokes=0.1, even=True)
    objs.append(TL.sweep("songbird_beak", [(0, -0.052, 0.094), (0, -0.062, 0.0925), (0, -0.071, 0.0905)],
                         [0.0052, 0.0034, 0.0006], bk, sides=6))
    lm = K.mat("songbird_leg", "#6b4d3a", rough=0.6)
    paint.recipe(lm, [], var=0.04, strokes=0.1, even=True)
    objs += bird_legs("songbird", lm, (0.013, 0.008, 0.04), (0.013, 0.02, 0.026), (0.013, 0.004, 0.003), 0.0013,
                      toe=0.016, back=0.01)
    if tell:
        objs.append(seam(body, (0, -0.028, 0.08), (0, -0.55, 0.83), "songbird_seam", r=0.00013, color="#8a3f1c"))
    return objs


# ----------------------------------------------------------------------------- bees
def bee(name, M, mats, clean=False, wing_up=35.0, wing_back=25.0, legs=True):
    """One honeybee, ~19 mm (drawn half as big again as life so it reads), front toward local -Y."""
    objs = []
    seg = 6 if clean else 10
    fuzz, dark, amber, wing, eye_m = mats
    objs.append(K.sphere(name + "_th", 0.0037, loc=(0, 0, 0), scale=(1, 1.05, 0.95), material=fuzz, seg=seg, rings=max(4, seg - 3),
                         smooth=not clean))
    objs.append(K.sphere(name + "_hd", 0.0026, loc=(0, -0.0052, -0.0004), scale=(1.15, 0.8, 1.0), material=dark, seg=seg,
                         rings=max(4, seg - 3), smooth=not clean))
    for s in (1, -1):
        objs.append(K.sphere(f"{name}_ey{s}", 0.0014, loc=(s * 0.0021, -0.0057, 0.0002), scale=(0.7, 0.8, 1.25),
                             material=eye_m, seg=6, rings=4, smooth=not clean))
    # abdomen: banded
    prof = [(0.0, 0.0), (0.0026, 0.0006), (0.0034, 0.0022), (0.0036, 0.004), (0.0034, 0.0058), (0.0028, 0.0076),
            (0.0018, 0.0092), (0.0, 0.0104)]
    ab = K.lathe(name + "_ab", prof, seg=seg, material=amber, smooth=not clean)
    ab.data.materials.append(dark)
    for p in ab.data.polygons:
        z = p.center.z
        band = int(z / 0.0018)
        p.material_index = 1 if (band % 2 == 1 or z > 0.0088) else 0
    ab.data.transform(K.T((0, 0.0028, -0.0006), (-90 - 12, 0, 0)))
    objs.append(ab)
    # wings: two pairs, flat
    for s in (1, -1):
        for j, (L, W, back) in enumerate(((0.0112, 0.0038, wing_back), (0.0078, 0.003, wing_back + 22))):
            bm = bmesh.new()
            bmesh.ops.create_circle(bm, cap_ends=True, segments=8, radius=1.0)
            for v in bm.verts:
                v.co = Vector(((v.co.x + 1.0) * L / 2, v.co.y * W * (0.6 + 0.4 * (v.co.x + 1) / 2), 0))
            w = K.obj_from_bm(f"{name}_w{s}{j}", bm, wing, smooth=False)
            R = (Matrix.Translation((s * 0.0014, 0.0006 + j * 0.0012, 0.003))
                 @ Matrix.Rotation(math.radians(-s * back), 4, "Z")
                 @ Matrix.Rotation(math.radians(-s * wing_up), 4, "Y")
                 @ Matrix.Diagonal((s, 1, 1, 1)))
            w.data.transform(R)
            if s == -1:
                w.data.flip_normals()
            objs.append(w)
    if legs:
        for s in (1, -1):
            for j, y in enumerate((-0.002, 0.0003, 0.0025)):
                pts = [(s * 0.002, y, -0.0025), (s * 0.004, y + (j - 1) * 0.0012, -0.0042),
                       (s * 0.0036, y + (j - 1) * 0.002 + 0.0012, -0.0066)]
                objs.append(TL.sweep(f"{name}_lg{s}{j}", pts, [0.00045, 0.0004, 0.0002], dark, sides=3))
            objs.append(TL.sweep(f"{name}_an{s}", [(s * 0.001, -0.0068, 0.001), (s * 0.002, -0.0092, 0.0022),
                                                   (s * 0.0027, -0.011, 0.0008)], 0.00025, dark, sides=3))
    for o in objs:
        o.data.transform(M)
    return objs


def bee_mats(clean=False):
    if clean:
        c = K.mat("bee_clean", "#E9E4D8", rough=0.55)
        paint.recipe(c, [("FLAKE", ("z", -9, -8), 420.0)], var=0.0, grain=0.0, strokes=0.0, ao=0.5, lift=0.1)
        w = K.mat("bee_clean_wing", "#cfe0dd", rough=0.3)
        paint.recipe(w, [], var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)
        return (c, c, c, w, c)
    fuzz = K.mat("bee_fuzz", "#b98a34", rough=1.0, sheen=0.5)
    paint.recipe(fuzz, [("#e0b65a", ("nz", 0.2, 0.9), 0.6), ("#6e4d1c", ("fx_cell", 1500, 0.3, 0.32, (1, 1, 1), 1, False), 0.5)],
                 var=0.0, grain=0.0, strokes=0.0, ao=0.5, lift=0.2)
    dark = K.mat("bee_dark", "#2a1c12", rough=0.5)
    paint.recipe(dark, [], var=0.0, grain=0.0, strokes=0.0, ao=0.4)
    amber = K.mat("bee_amber", "#dd9a2c", rough=0.5)
    paint.recipe(amber, [("#f2c45a", ("nz", 0.3, 0.9), 0.5)], var=0.0, grain=0.0, strokes=0.0, ao=0.4)
    wing = K.mat("bee_wing", "#e9eee6", rough=0.2)
    paint.recipe(wing, [], var=0.0, grain=0.0, strokes=0.0, ao=0.15, lift=0.0)
    eye_m = K.mat("bee_eye", "#120d0a", rough=0.15)
    paint.recipe(eye_m, [], var=0.0, grain=0.0, strokes=0.0, ao=0.2)
    return (fuzz, dark, amber, wing, eye_m)


BEE_S = 1.25   # bees are drawn ~1.9x life so they read at a first-person distance


def build_bees():
    rnd = random.Random(12)
    mats = bee_mats()
    objs = []
    spots = [(0.0, 0.0, 0.2), (0.07, -0.03, 0.245), (-0.06, 0.02, 0.17), (0.03, 0.06, 0.125), (-0.045, -0.05, 0.265),
             (0.085, 0.035, 0.175), (-0.09, 0.05, 0.235)]
    for i, p in enumerate(spots):
        M = K.T(p, (rnd.uniform(-25, 15), rnd.uniform(-20, 20), rnd.uniform(0, 360)), (BEE_S,) * 3)
        objs += bee(f"bee{i}", M, mats, wing_up=rnd.uniform(15, 60), wing_back=rnd.uniform(5, 40))
    return objs


def build_bees_frozen():
    """Stopped dead in the air on the corners of a hexagon, every one facing the same way, wings level;
    on three of them the paint has gone to clean geometry."""
    objs = []
    mats, cmats = bee_mats(), bee_mats(clean=True)
    R = 0.085
    spots = [(0.0, 0.0, 0.2)] + [(R * math.cos(math.radians(60 * k + 90)), 0.0, 0.2 + R * math.sin(math.radians(60 * k + 90)))
                                 for k in range(6)]
    for i, p in enumerate(spots):
        clean = i in (1, 3, 5)
        objs += bee(f"bee{i}", K.T(p, (0, 0, 35), (BEE_S,) * 3), cmats if clean else mats, clean=clean, wing_up=0.0, wing_back=12.0,
                    legs=not clean)
    return objs


# ----------------------------------------------------------------------------- Burr (the one real animal)
# One look shared by every pose: _burr_head() adds the head to a Blob through a head matrix, _burr_dress() paints the
# coat, sets the eyes, nose and ears and grows the locks of hair. A pose only builds the trunk, legs and tail and says
# where its chest, socks and tail are (the `zones` dict).
BURR_HEAD_SCALE = 1.12


def _burr_head_matrix(HP, yaw=0.0, roll=0.0, pitch=0.0):
    """Head frame: muzzle along local -Y. yaw turns toward his left (+x), pitch > 0 tips the nose down."""
    return (Matrix.Translation(HP) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
            @ Matrix.Rotation(math.radians(roll), 4, "Y") @ Matrix.Rotation(math.radians(pitch), 4, "X")
            @ Matrix.Scale(BURR_HEAD_SCALE, 4))


def _tone(p, seed=0.0):
    """Slow, broad drift of value over the coat (0 dark .. 1 pale): the same field colours the skin and the locks, so
    neighbouring locks belong together and the coat never breaks up into blotches."""
    q = Vector((p.x * 4.2 + seed, p.y * 4.2 + 3.1, p.z * 3.0 - 1.7))
    return 0.5 + 0.85 * noise.noise(q)


def locks(name, body, tree, material, rnd, spacing, length, width, where, flow, lift=0.2, curl=0.15, cols=4, rows=3,
          jitter=0.12, tone=0.0, spread=0.16, tip=0.5, root=1.0,
          round_tip=False):
    """Broad overlapping locks, each one flat brush-stroke of hair: a ribbon a few columns wide that is draped over the
    body (so it hugs the form), swells in the middle and ends in a ragged, uneven tip. Roots are spread by dart
    throwing (`spacing`, a number or a function of the root), so there are neither gaps nor clots.
    root < 1 softens the shade painted at the roots (short hair on the face must not look like scales).
    Painted through per-vertex floats: fx_u root..tip, fx_t tone of the lock, fx_h stroke coordinate across the lock."""
    me = body.data
    bm = bmesh.new()
    lu = bm.verts.layers.float.new("fx_u")
    lt = bm.verts.layers.float.new("fx_t")
    lh = bm.verts.layers.float.new("fx_h")
    ln = bm.verts.layers.float_vector.new("fx_n")
    li = bm.verts.layers.float.new("fx_lock")
    lv = bm.verts.layers.float.new("fx_v")
    ll = bm.verts.layers.float.new("fx_l")
    polys = [p for p in me.polygons if where(p.center, p.normal)]
    if not polys:
        return K.obj_from_bm(name, bm, material)
    roots = []
    cell = {}
    big = 0.05
    for p in rnd.choices(polys, weights=[p.area for p in polys], k=len(polys) * 2):
        c = p.center
        sp = spacing(c) if callable(spacing) else spacing
        key = (int(c.x // big), int(c.y // big), int(c.z // big))
        near = [q for i in (-1, 0, 1) for j in (-1, 0, 1) for k in (-1, 0, 1)
                for q in cell.get((key[0] + i, key[1] + j, key[2] + k), ())]
        if any((q - c).length_squared < sp * sp for q in near):
            continue
        cell.setdefault(key, []).append(c.copy())
        roots.append((c.copy(), p.normal.copy()))
    for c, nrm in roots:
        locks.count = lock_id = locks.count + 1
        f = Vector(flow(c) if callable(flow) else flow).normalized()
        f = (f + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * jitter)
        t = f - nrm * f.dot(nrm)
        if t.length < 0.12:
            t = nrm.orthogonal()
        t.normalize()
        k = rnd.uniform(0.78, 1.25)
        L = (length(c) if callable(length) else length) * k
        w = (width(c) if callable(width) else width) * rnd.uniform(0.8, 1.2) * 0.5
        lf = lift * rnd.uniform(0.6, 1.35)
        tn = max(0.02, min(1.0, _tone(c) + tone + rnd.uniform(-spread, spread)))
        hs = rnd.uniform(0, 50)
        bend = rnd.uniform(-1, 1) * 0.35
        # march over the skin
        path = []
        p, n, d = c - t * L * 0.1, nrm, t
        for i in range(rows + 1):
            u = i / rows
            q = tree.find_nearest(p)
            if q[0] is not None and (p - q[0]).dot(q[1]) < 0.5 * L:
                n = (n * 0.45 + q[1] * 0.55).normalized()
                base = q[0]
            else:
                base = p
            if (p - base).length > 0.35 * L:      # the skin has turned away: hang free, falling back toward it
                base = p
                d = (d - n * 0.4).normalized()
            side = d.cross(n).normalized()
            h = -min(0.004, w * 0.2) + w * 0.35 * min(1.0, u * 3) + lf * L * u * u
            path.append((base + n * h + Vector((0, 0, -1)) * (curl * L * u * u * 0.5), side, n))
            f2 = (d + side * bend * 0.5 / rows + Vector((0, 0, -1)) * curl * 0.5)
            d = f2 - n * f2.dot(n) * 0.85
            d.normalize()
            p = base + d * L / rows
        shape = (0.6, 1.0, 0.82)
        top, back = [], []
        for i in range(rows):
            u = i / rows
            ww = w * TL_interp(shape, u * rows / max(1, rows - 1) * (len(shape) - 1))
            q, side, n = path[i]
            r = []
            for j in range(cols + 1):
                v = j / cols * 2 - 1
                vv = bm.verts.new(q + side * (v * ww) + n * (w * 0.34 * (1 - v * v)))
                vv[lu], vv[lt], vv[lh] = max(u, 0.26 * (1 - root)), tn, hs + v
                vv[ln] = (n + side * v * 0.25).normalized()
                vv[li], vv[lv], vv[ll] = lock_id, v * ww, u * L
                r.append(vv)
            top.append(r)
        # ragged tip: the columns run on to different lengths, notched between
        q0, q1 = path[-2][0], path[-1][0]
        side, n = path[-1][1], path[-1][2]
        ends = []
        main = rnd.uniform(-0.35, 0.35)
        for j in range(cols + 1):
            v = j / cols * 2 - 1
            reach = 1.0 - abs(v - main) * 0.75
            if j % 2 == 0 and cols > 2:
                reach *= tip
            reach = max(0.08, reach + rnd.uniform(-0.1, 0.1))
            if round_tip:                       # a feather: a clean rounded end
                reach = 0.45 + 0.55 * math.sqrt(max(0.0, 1 - v * v))
            vv = bm.verts.new(q0.lerp(q1, reach) + side * (v * w * (0.82 - 0.5 * reach)) + n * (w * 0.2 * (1 - v * v)))
            vv[lu], vv[lt], vv[lh] = (rows - 1 + reach) / rows, tn, hs + v
            vv[ln] = (n + side * v * 0.25).normalized()
            vv[li], vv[lv], vv[ll] = lock_id, v * w * (0.82 - 0.5 * reach), (rows - 1 + reach) / rows * L
            ends.append(vv)
        top.append(ends)
        for a, b in zip(top, top[1:]):
            for j in range(cols):
                bm.faces.new((a[j], a[j + 1], b[j + 1], b[j]))
        # flat underside, so the lock is closed (the game culls back faces)
        for a, b in zip(top[:-2], top[1:-1]):
            bm.faces.new((a[cols], a[0], b[0], b[cols]))
        bm.faces.new([top[-2][cols], top[-2][0]] + ends)
        bm.faces.new(list(reversed(top[0])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    ob = K.obj_from_bm(name, bm, material)
    K.set_smooth(ob, True, 62)
    return ob


locks.count = 0


def tree_of(ob):
    from mathutils.bvhtree import BVHTree
    return BVHTree.FromPolygons([v.co for v in ob.data.vertices], [p.vertices for p in ob.data.polygons])


def twin_locks(ob):
    """[ob, its exact mirror image]: the made animals' hair and feathers are the same on both sides. Both sides share
    the same strokes in the atlas, too."""
    o = mirror_obj(ob, ob.name + "_m")
    for d in o.data.attributes["fx_n"].data:
        d.vector.x = -d.vector.x
    return [ob, o]


def TL_interp(vals, x):
    i = min(len(vals) - 2, max(0, int(x)))
    return vals[i] + (vals[i + 1] - vals[i]) * min(1.0, max(0.0, x - i))


def _drop_ear(name, Mh, s, material, length=0.165, width=0.05, out=0.0, swing=0.0):
    """A big soft hanging ear: folds over at the root, hangs beside the cheek, broad low down with a round end. Lens
    shaped in section and smooth all over, so it looks like thick velvet and not like a flap of card."""
    pts = [Vector(p) for p in ((s * 0.056, 0.03, 0.032), (s * 0.078, 0.026, 0.041), (s * (0.095 + out), 0.018, 0.022),
                               (s * (0.105 + out), 0.006 + swing * 0.3, -0.024),
                               (s * (0.09 + out), -0.002 + swing, 0.047 - length))]
    path = TL.spline(pts, 3)
    n = len(path) - 1
    nv = 8
    bm = bmesh.new()
    rim = bm.verts.layers.float.new("fx_rim")
    lu = bm.verts.layers.float.new("fx_u")
    front, back = [], []
    for i, p in enumerate(path):
        u = i / n
        d = (path[min(n, i + 1)] - path[max(0, i - 1)]).normalized()
        across = Vector((0, 1, 0.12))
        across = (across - d * across.dot(d)).normalized()
        nrm = d.cross(across) * s
        w = width * (0.36 + 0.64 * math.sin(min(1.0, u / 0.68) * math.pi / 2) ** 1.3)
        if u > 0.6:
            w *= math.sqrt(max(0.02, 1 - ((u - 0.6) / 0.403) ** 2.2))
        th = 0.011 * (1 - 0.35 * u)
        f, b = [], []
        for j in range(nv + 1):
            v = math.sin((j / nv * 2 - 1) * math.pi / 2)
            q = (p + across * (v * w) - nrm * (v * v * w * 0.5)
                 + nrm * (0.007 * math.sin(2.6 * v + 6 * u + s) * u))
            t = th * math.sqrt(max(0.0, 1 - v * v)) * min(1.0, (1 - u) * 6 + 0.15)
            f.append(bm.verts.new(q + nrm * t))
            b.append(f[-1] if j in (0, nv) else bm.verts.new(q - nrm * t))
            for vv in (f[-1], b[-1]):
                vv[rim] = max(abs(v), (u - 0.8) / 0.2 if u > 0.8 else 0)
                vv[lu] = u
        front.append(f)
        back.append(b)
    for i in range(n):
        for j in range(nv):
            bm.faces.new((front[i][j], front[i + 1][j], front[i + 1][j + 1], front[i][j + 1]))
            bm.faces.new((back[i][j + 1], back[i + 1][j + 1], back[i + 1][j], back[i][j]))
    bm.faces.new(front[0] + back[0][nv - 1:0:-1])
    bmesh.ops.pointmerge(bm, verts=front[n] + back[n][1:nv], merge_co=path[-1])
    bmesh.ops.dissolve_degenerate(bm, dist=1e-6, edges=bm.edges)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = K.obj_from_bm(name, bm, material)
    ob.data.transform(Mh)
    K.set_smooth(ob, True)
    return ob


def _burr_head(b, Mh):
    """Broad, soft wolfhound head: round skull, deep square muzzle, full bearded jaw, cheeks."""
    b.M = Mh
    b.ell((0, 0.004, 0.004), (0.086, 0.09, 0.076))
    b.limb([(0, -0.05, -0.014), (0, -0.12, -0.03), (0, -0.166, -0.034)], [0.062, 0.054, 0.045], sx=0.98)
    b.ell((0, -0.105, -0.068), (0.05, 0.078, 0.04))                               # jaw and beard
    b.ell2((0.031, -0.135, -0.043), (0.03, 0.045, 0.034))                          # moustache
    b.ell2((0.05, -0.012, -0.034), (0.04, 0.056, 0.047))                           # cheeks
    b.ell2((0.034, -0.052, 0.046), (0.024, 0.026, 0.014), rot=(0, 18, 0))           # brows, sloping down and out: kind
    b.ell((0, 0.02, 0.046), (0.044, 0.055, 0.032))                                  # crown
    b.M = Matrix.Identity(4)


def _burr_paw(b, x, y, z=0.028, r=0.031):
    """Four toes at the front of a paw whose leg ends at (x, y, z); all his paws point along -Y."""
    for i in (-1.5, -0.5, 0.5, 1.5):
        b.ell((x + i * r * 0.47, y - r * (0.72 - 0.16 * abs(i)), z - r * 0.22), (r * 0.27, r * 0.62, r * 0.6), seg=12)
    return [(x + i * r * 0.47, y - r * 0.95, z + r * 0.05) for i in (-1, 0, 1)]


def _burr_body_mesh(b):
    return b.mesh(None, voxel=0.006, smooth=7, tris=8000, sym=False, fur_amp=0.004, fur_freq=16,
                  fur_stretch=(1, 1, 0.3), seed=4)


def _burr_dress(body, Mh, rnd, zones):
    """Paint, eyes, nose, ears and the shaggy coat for a Burr body whose head sits in frame Mh.
    zones: chest=(centre, radii) pale bib; socks=mask of pale feet; region(c, n) -> "coat" (long locks), "ruff" (the
    longest, on chest and neck), "leg" (short feathering), "tail" or None (bare paint); flow(c) = the lie of the hair;
    beard_flow in the head frame; floor = lowest z a lock may reach."""
    objs = [body]
    Mi = Mh.inverted()
    HPv = Mh.to_translation()
    tree = tree_of(body)

    def hp(p):
        return tuple(Mh @ Vector(p))

    def hd(d):
        return (Mh.to_3x3() @ Vector(d)).normalized()

    at = body.data.attributes.new("fx_t", "FLOAT", "POINT")
    at.data.foreach_set("value", [max(0.02, min(1.0, _tone(v.co))) for v in body.data.vertices])
    at = body.data.attributes.new("fx_u", "FLOAT", "POINT")
    at.data.foreach_set("value", [0.3] * len(body.data.vertices))
    face = ("fx_ell", hp((0, -0.13, -0.035)), (0.1, 0.11, 0.075), 0.35)
    cream = "#e2d3b6"
    lit = ("fx_attr", "fx_u", 0.4, 1.0)
    L = [
        ("#332d2b", ("fx_attr", "fx_t", 0.46, 0.12), 0.7),                                    # dark clumps
        ("#8e8379", ("fx_attr", "fx_t", 0.5, 0.95), 0.75),                                     # warm pale clumps
        ("#3f3a36", allof(("nz", 0.3, 0.95), zones.get("saddle", ("z", 0.0, 0.01))), 0.45),    # cooler, darker saddle
        ("#d3bd9a", allof(("fx_ell",) + tuple(zones["chest"]) + (0.7,), ("ny", 0.25, -0.3)), 0.85),   # chest
        ("#c2ad8d", zones["socks"], 0.75),                                                    # paws
        ("#2e2723", anyof(*[("fx_ell", g, (0.0026, 0.028, 0.03), 0.5) for g in zones["toes"]]), 0.7),    # between his toes
        ("#d2c1a4", face, 0.88),                                                              # muzzle
        ("#c9bca4", both(lambda s: ("sphere", hp((s * 0.032, -0.062, 0.054)), 0.018, 0.018)), 0.7),   # brows
        ("#b09f86", ("fx_ell", hp((0, -0.06, 0.055)), (0.03, 0.05, 0.03), 0.6), 0.6),           # forehead
        ("#3a322c", ("fx_attr", "fx_u", 0.3, 0.0), 0.24),                                      # shade under each lock
        (cream, allof(lit, ("fx_attr", "fx_t", 0.25, 0.9)), 0.34),                            # lit tips
        ("#38302a", ("fx_hair", 2.6, 0.46, 0.4), 0.32),                                       # long strokes in the lock
        (cream, ("fx_hair", 3.4, 0.56, 0.63, 9), 0.34),
    ]
    em = K.mat("burr_eye", "#2c1a0e", rough=0.08)
    eL = []
    er = 0.0175
    eyes_c = []
    for s in (1, -1):
        e, c, n = eye(body, f"burr_eye{s}", hp((s * 0.044, -0.082, 0.016)), hd((-s * 0.72, 0.9, -0.1)), er, em, sink=0.45)
        objs.append(e)
        eyes_c.append(c)
        eL += eye_layers(c, n, er, pupil="#0a0706", pupil_r=0.8, up=hd((0, 0, 1)), fwd=hd((0, -1, 0)))
        L.append(("#4b423b", ("sphere", tuple(c + n * er * 0.3 + hd((-s * 0.7, -0.5, -0.5)) * 0.011), 0.013, 0.014), 0.7))
        L += rim_layers(c, n, er, dark="#26201c", sink=0.45, w=0.42)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.15, lift=0.0)
    L.append(("#2b2420", allof(("fx_ell", hp((0, -0.15, -0.058)), (0.075, 0.055, 0.0045), 0.6),
                               ("inv", ("fx_attr", "fx_h", 0.5, 0.6))), 0.75))                     # line of the mouth
    fm = fur("burr_fur", "#5c5450", L, real=True, scale=26, stretch=(1, 1, 0.25), seed=6, dab=0.0, strokes=0.09,
             var=0.05)
    body.data.materials.append(fm)

    nm = K.mat("burr_nose", "#1b1816", rough=0.32)
    paint.recipe(nm, [("#57504b", ("fx_ndir", tuple(hd((0, -0.35, 1))), 0.6, 0.95), 0.7),
                      ("#050404", both(lambda s: ("sphere", hp((s * 0.0125, -0.2225, -0.0235)), 0.0055, 0.002)), 1.0)],
                 var=0.03, strokes=0.12)
    nose = K.sphere("burr_nose", 0.019, loc=(0, -0.2055, -0.0145), scale=(1.3, 0.88, 0.98), material=nm, seg=14, rings=9)
    for v in nose.data.vertices:                    # wide on top, narrow below
        if v.co.z < -0.017:
            v.co.x *= 1 - 0.35 * min(1.0, (-0.017 - v.co.z) / 0.019)
    nose.data.transform(Mh)
    objs.append(nose)

    # ears: big soft dark drop ears; the right one hangs a little further back (he is not symmetrical)
    eo = fur("burr_ear", "#3b3430", [("#292422", ("fx_attr", "fx_u", 0.55, 0.1), 0.5),
                                     ("#564b40", ("fx_attr", "fx_rim", 0.7, 1.0), 0.6),
                                     ("#3f3731", ("fx_patch", 20, 0.52, 0.6, (1, 1, 0.3), 2), 0.5)],
             real=True, scale=26, stretch=(1, 1, 0.3), seed=9, dab=0.0, strokes=0.2, var=0.05)
    ears = zones.get("ears", ((0.0, 0.0), (0.004, 0.012)))
    for s, (out, swing) in zip((1, -1), ears):
        objs.append(_drop_ear(f"burr_ear{s}", Mh, s, eo, length=0.168 if s > 0 else 0.16, out=out, swing=swing))

    # ------------------------------------------------------------------ the coat
    def on_head(c):
        if c.z < zones.get("paws_below", -1.0):            # lying: the forepaws under his chin are not his beard
            return False
        q = Mi @ c
        return q.length < 0.1 or (q.y < 0.04 and (c - HPv).length < 0.3 and q.z > -0.13)

    def eyes_clear(c, d):
        return min((c - e).length for e in eyes_c) > d

    region, flow = zones["region"], zones["flow"]

    def zone(k):
        return lambda c, n: not on_head(c) and region(c, n) == k

    def hflow(fn):
        return lambda c: hd(fn(Mi @ c))

    def hw(fn):
        return lambda c, n: on_head(c) and eyes_clear(c, 0.021) and fn(Mi @ c, (Mi.to_3x3() @ n).normalized())

    sg = lambda x: math.copysign(min(1.0, abs(x) * 40), x)
    # strokes on the bare skin follow the lie of the hair too (on the face: back from the nose, out over the cheeks)
    sk = body.data.attributes.new("fx_sk", "FLOAT_VECTOR", "POINT")
    val = []
    for v in body.data.vertices:
        c = v.co
        if on_head(c):
            q = Mi @ c
            f, o = hd((q.x * 3, 1.0, -0.15 - abs(q.x) * 4)), HPv
        else:
            f = Vector((0, 0.25, -1)) if v.normal.z < 0.6 and c.z > 0.07 else Vector((0, 1, -0.1))
            f.normalize()
            val.extend(c - f * (c.dot(f) * 0.9))
            continue
        f = (f - v.normal * f.dot(v.normal))
        f = f.normalized() if f.length > 1e-3 else Vector((0, 0, -1))
        val.extend(c - f * ((c - o).dot(f) * 0.9))
    sk.data.foreach_set("vector", val)
    bf = zones.get("beard_flow", (0, -0.3, -1))
    sp = zones.get("spacing", 1.0)
    H = [
        locks("burr_coat", body, tree, fm, rnd, 0.0305 * sp, 0.15, 0.03, zone("coat"), flow, lift=0.05, curl=0.1,
              cols=2, spread=0.1, jitter=0.17),
        locks("burr_ruff", body, tree, fm, rnd, 0.0295 * sp, 0.15, 0.031, zone("ruff"), flow, lift=0.12, curl=0.25,
              cols=2, tone=0.14, spread=0.1, jitter=0.2),
        locks("burr_leg", body, tree, fm, rnd, 0.0225 * sp, 0.064, 0.019, zone("leg"), flow, lift=0.13, curl=0.1, cols=2,
              rows=2, tone=0.22),
        locks("burr_tail", body, tree, fm, rnd, 0.027 * sp, 0.09, 0.03, zone("tail"), zones["tail_flow"], lift=0.2, curl=0.2,
              cols=2, rows=2),
        # skull and cheeks
        locks("burr_head", body, tree, fm, rnd, 0.0195, 0.08, 0.022,
              hw(lambda q, n: q.y > -0.035 and n.y > -0.7 and not (q.z > 0.055 and abs(q.x) < 0.035)
                 and not (-0.03 < q.y < 0.06 and -0.07 < q.z < 0.035 and abs(q.x) > 0.05)),
              hflow(lambda q: (sg(q.x) * 0.35, 0.6, -0.8)), lift=0.1, curl=0.1, cols=2, rows=2, tone=0.1, root=0.35),
        # the tuft on his crown: loose hair standing up and falling back and to one side
        locks("burr_tuft", body, tree, fm, rnd, 0.0125, 0.072, 0.0135,
              hw(lambda q, n: q.z > 0.05 and -0.06 < q.y < 0.05 and abs(q.x) < 0.045),
              hflow(lambda q: (q.x * 18 + 0.2, 0.25 if q.y > -0.03 else -0.15, 0.8)), lift=0.42, curl=0.45, cols=2,
              rows=2, jitter=0.4, tone=0.4, root=0.35),
        # moustache: from the bridge of the muzzle down over the lip
        locks("burr_muzzle", body, tree, fm, rnd, 0.0122, 0.07, 0.0165,
              hw(lambda q, n: (-0.19 < q.y < -0.06 and -0.064 < q.z < 0.016 or -0.07 < q.y < -0.025 and -0.09 < q.z < 0.0)
                 and abs(n.x) > 0.25),
              hflow(lambda q: (sg(q.x) * 0.25, 0.1 if q.y > -0.15 else -0.12, -1)), lift=0.09, curl=0.1, cols=2, rows=2,
              tone=0.35, root=0.12),
        # beard
        locks("burr_beard", body, tree, fm, rnd, 0.0135, 0.074, 0.016,
              hw(lambda q, n: q.y < -0.05 and q.z < -0.055 and n.z < zones.get("beard_n", 0.3)),
              hflow(lambda q: bf), lift=0.12, curl=zones.get("beard_curl", 0.45), cols=2, rows=2, tone=0.32, root=0.3),
        locks("burr_brow", body, tree, fm, rnd, 0.0115, 0.042, 0.0115,
              hw(lambda q, n: 0.036 < q.z < 0.07 and q.y < -0.045 and 0.012 < abs(q.x) < 0.058),
              hflow(lambda q: (sg(q.x) * 0.9, -0.35, 0.05)), lift=0.25, curl=0.15, cols=2, rows=2, tone=0.42,
              root=0.2),
    ]
    # a lock may rest on the ground but never poke through it (that would also lift the whole model)
    floor = min(v.co.z for v in body.data.vertices) + zones.get("floor", 0.004)
    for t in H:
        for v in t.data.vertices:
            if v.co.z < floor:
                v.co.z = floor
    if os.environ.get("BURR_COUNT"):
        print("locks", {t.name: K.tri_count(t) for t in H}, "body", K.tri_count(body))
    return objs + H


def build_burr():
    """Sitting, head turned to his left-front."""
    rnd = random.Random(21)
    b = Blob("burr_body")
    # sitting: rump on the ground, back sloping up to the shoulders
    b.ell((0.01, 0.23, 0.17), (0.15, 0.17, 0.165))
    b.limb([(0.01, 0.2, 0.2), (0.005, 0.07, 0.37), (0, -0.06, 0.52), (0, -0.115, 0.6)], [0.15, 0.15, 0.142, 0.118],
           sx=0.86, n=3)
    b.ell((0, -0.125, 0.46), (0.108, 0.115, 0.16), rot=(-12, 0, 0))                # deep chest
    b.limb([(0, -0.11, 0.63), (0, -0.15, 0.735), (0.01, -0.18, 0.8)], [0.095, 0.078, 0.072], n=2)
    # head, turned to his left-front (toward +x) and tipped a little
    Mh = _burr_head_matrix((0.015, -0.2, 0.83), yaw=32, roll=7, pitch=6)
    _burr_head(b, Mh)
    # forelegs: long, straight, big paws
    b.ell2((0.1, -0.125, 0.5), (0.056, 0.085, 0.125), rot=(10, 0, 0))
    for s, dx in ((1, 0.012), (-1, 0.0)):
        b.limb([(s * 0.1, -0.135, 0.45), (s * 0.108, -0.1, 0.33), (s * 0.1 + dx, -0.165, 0.075),
                (s * 0.1 + dx, -0.185, 0.034), (s * 0.1 + dx, -0.245, 0.028)], [0.062, 0.047, 0.031, 0.036, 0.031])
    # hind legs folded under: thigh, knee forward, hock on the ground, long foot
    b.ell2((0.135, 0.13, 0.17), (0.07, 0.155, 0.135), rot=(-18, 0, 0))
    for s in (1, -1):
        b.limb([(s * 0.16, 0.0, 0.2), (s * 0.158, 0.19, 0.055), (s * 0.155, 0.03, 0.034), (s * 0.158, -0.05, 0.027)],
               [0.062, 0.038, 0.031, 0.03])
    toes = [_burr_paw(b, s * 0.1 + (0.012 if s > 0 else 0.0), -0.245, 0.028, 0.032) for s in (1, -1)]
    toes += [_burr_paw(b, s * 0.158, -0.05, 0.027, 0.031) for s in (1, -1)]
    # tail lying curled round to his left
    b.limb([(0.02, 0.37, 0.1), (0.12, 0.5, 0.045), (0.26, 0.54, 0.03), (0.37, 0.47, 0.028), (0.41, 0.4, 0.024)],
           [0.045, 0.034, 0.028, 0.022, 0.012], n=3)
    body = _burr_body_mesh(b)
    def region(c, n):
        if c.z < 0.1 and c.y > 0.36:
            return "tail" if n.z > -0.3 and c.x < 0.38 else None
        if c.y < -0.03 and c.z < 0.3:                      # forelegs (and the hind feet beside them)
            return "leg" if c.z > 0.06 and abs(c.x) < 0.17 else None
        if c.z < 0.06:
            return None
        if c.y < -0.1 and n.y < -0.25 or c.z > 0.62:
            return "ruff"
        return "coat" if n.z > -0.7 else None

    def flow(c):
        if c.y < -0.1 and c.z > 0.28:
            return (c.x * 1.5, -0.12, -1)
        if c.z < 0.3 and c.y > 0.0:                        # over the haunch: forward to the knee, down behind
            return (c.x * 1.2, 0.35 if c.y > 0.15 else -0.25, -1)
        return (c.x * 1.2, 0.42, -1)
    zones = dict(
        toes=sum(toes, []),
        chest=((0, -0.2, 0.42), (0.11, 0.1, 0.22)),
        socks=("z", 0.15, 0.03),
        saddle=("y", -0.12, 0.0),
        region=region, flow=flow, tail_flow=lambda c: (0.75, 0.3 if c.x < 0.2 else -0.3, -0.35),
    )
    return _burr_dress(body, Mh, rnd, zones)


def burr_stand_body(b):
    """Standing on all four, relaxed: deep chest, tucked waist, long straight forelegs, well-bent hocks, tail low
    with a slight upward curl. Returns the head matrix. (rig_burr.py places its bones on these joints: forelegs at
    x = +-0.09, hind legs at x = +-0.105.)"""
    z = 0.05     # trunk lift over the sitting proportions: long legs
    # trunk: back line from croup to withers (a slight rise over the loin), deep ribcage, small hips
    b.limb([(0, 0.33, 0.56 + z), (0, 0.18, 0.6 + z), (0, 0.02, 0.605 + z), (0, -0.13, 0.615 + z)],
           [0.083, 0.085, 0.098, 0.11], sx=0.82, n=3)
    b.ell((0, 0.27, 0.53 + z), (0.096, 0.12, 0.098))                                    # hips / croup
    b.ell((0, -0.125, 0.475 + z), (0.102, 0.165, 0.158), rot=(-5, 0, 0))                # deep ribcage
    b.ell((0, 0.09, 0.56 + z), (0.08, 0.12, 0.07), rot=(-16, 0, 0))                     # waist, tucked up
    b.ell((0, -0.245, 0.5 + z), (0.08, 0.07, 0.11), rot=(22, 0, 0))                     # forechest
    # neck rising to the head (carried high, nose a touch down, glancing to his left)
    b.limb([(0, -0.16, 0.6 + z), (0, -0.25, 0.7 + z), (0.004, -0.32, 0.79 + z)], [0.096, 0.078, 0.068], n=2)
    Mh = _burr_head_matrix((0.008, -0.365, 0.83 + z), yaw=7, roll=4, pitch=10)
    _burr_head(b, Mh)
    # forelegs: shoulder, upper arm back to the elbow at brisket depth, straight long forearm, pastern, paw
    b.ell2((0.083, -0.17, 0.5 + z), (0.05, 0.085, 0.13), rot=(14, 0, 0))
    for s, dy in ((1, 0.0), (-1, -0.025)):           # his right fore is a little ahead
        b.limb([(s * 0.088, -0.22, 0.47 + z), (s * 0.092, -0.14 + dy, 0.35), (s * 0.09, -0.15 + dy, 0.11),
                (s * 0.09, -0.163 + dy, 0.042), (s * 0.09, -0.215 + dy, 0.028)], [0.056, 0.043, 0.027, 0.029, 0.026])
    # hind legs: muscular thigh, stifle forward, long gaskin back to a well-let-down hock, near-vertical metatarsus
    b.ell2((0.097, 0.255, 0.45 + z), (0.06, 0.12, 0.13), rot=(-14, 0, 0))
    b.ell2((0.103, 0.24, 0.29), (0.036, 0.075, 0.046), rot=(-44, 0, 0))                # second thigh (gaskin)
    for s, dy in ((1, 0.0), (-1, 0.03)):
        b.limb([(s * 0.1, 0.27, 0.47 + z), (s * 0.106, 0.18, 0.33), (s * 0.105, 0.37 + dy, 0.14),
                (s * 0.105, 0.352 + dy, 0.042), (s * 0.105, 0.3 + dy, 0.028)], [0.058, 0.04, 0.026, 0.028, 0.026])
    b.toes = [_burr_paw(b, s * 0.09, -0.215 + dy, 0.028, 0.029) for s, dy in ((1, 0.0), (-1, -0.025))]
    b.toes += [_burr_paw(b, s * 0.105, 0.3 + dy, 0.028, 0.028) for s, dy in ((1, 0.0), (-1, 0.03))]
    # tail hanging low between the hocks, a slight upward curve at the tip
    b.limb([(0, 0.37, 0.57 + z), (0, 0.45, 0.5 + z), (0.004, 0.5, 0.38 + z), (0.016, 0.5, 0.27 + z * 0.5),
            (0.045, 0.455, 0.2)], [0.038, 0.03, 0.024, 0.018, 0.011], n=3)
    return Mh


def build_burr_stand():
    rnd = random.Random(22)
    b = Blob("burr_body")
    Mh = burr_stand_body(b)
    body = _burr_body_mesh(b)
    def region(c, n):
        if c.y > 0.395 and abs(c.x) < 0.075 and c.z > 0.18:
            return "tail" if n.y > -0.6 else None
        if c.z < 0.4:
            if c.z < 0.075:
                return None
            return "leg"
        if c.y < -0.17 and (n.y < -0.1 or c.z < 0.52) or c.y < -0.2 and c.z > 0.62:
            return "ruff"
        return "coat" if n.z > -0.8 else None

    def flow(c):
        if c.z < 0.4:
            return (0, 0.45, -1)
        if c.y < -0.2:
            return (c.x * 1.5, 0.15 if c.z > 0.6 else 0.0, -1)
        side = max(-1.0, min(1.0, c.x * 14))
        return (side * 0.35, 0.62, -0.25 - 0.75 * abs(side))
    zones = dict(
        toes=sum(b.toes, []),
        chest=((0, -0.27, 0.5), (0.11, 0.1, 0.2)),
        socks=("z", 0.14, 0.03),
        saddle=("z", 0.6, 0.64),
        region=region, flow=flow, tail_flow=lambda c: (0.1, 0.35, -1),
    )
    return _burr_dress(body, Mh, rnd, zones)


def build_burr_lie():
    """Lying down, sphinx-like with his hips rolled a little onto his right; head resting on his forepaws."""
    rnd = random.Random(23)
    b = Blob("burr_body")
    b.limb([(0.01, 0.31, 0.22), (0.005, 0.15, 0.27), (0, -0.02, 0.3), (0, -0.16, 0.3)], [0.12, 0.112, 0.12, 0.12],
           sx=0.86, n=3)
    b.ell((0, -0.1, 0.19), (0.11, 0.2, 0.155), rot=(-4, 0, 0))                          # ribcage on the ground
    b.ell((0.02, 0.27, 0.165), (0.13, 0.14, 0.13))                                       # haunch, rolled to his right
    b.ell((0, -0.24, 0.2), (0.08, 0.07, 0.1), rot=(20, 0, 0))                           # forechest
    # neck reaching forward and down to the head laid on the paws
    b.limb([(0, -0.16, 0.3), (0.0, -0.24, 0.26), (0.01, -0.3, 0.2)], [0.1, 0.085, 0.072], n=2)
    Mh = _burr_head_matrix((0.012, -0.33, 0.165), yaw=7, roll=-9, pitch=-3)
    _burr_head(b, Mh)
    # forelegs stretched out in front: elbow under the chest, forearms on the ground, paws together under his chin
    for s, dy, dx in ((1, 0.0, 0.0), (-1, -0.025, 0.006)):
        b.ell((s * 0.09, -0.15, 0.13), (0.055, 0.09, 0.08), rot=(30, 0, 0))
        b.limb([(s * 0.092, -0.17, 0.15), (s * 0.1, -0.12, 0.05), (s * (0.088 + dx), -0.3 + dy, 0.034),
                (s * (0.072 + dx), -0.43 + dy, 0.03), (s * (0.066 + dx), -0.5 + dy, 0.028)],
               [0.055, 0.042, 0.03, 0.033, 0.029])
    # hind legs folded: his left one tucked along the flank, his right one sprawled a little out to the side
    b.ell((0.125, 0.2, 0.15), (0.075, 0.15, 0.11), rot=(-8, 0, 8))
    b.limb([(0.12, 0.27, 0.2), (0.15, 0.08, 0.08), (0.16, 0.33, 0.035), (0.165, 0.18, 0.03), (0.165, 0.11, 0.028)],
           [0.058, 0.042, 0.03, 0.032, 0.029])
    b.ell((-0.11, 0.21, 0.13), (0.07, 0.14, 0.1), rot=(0, 0, -14))
    b.limb([(-0.11, 0.27, 0.17), (-0.17, 0.1, 0.07), (-0.2, 0.34, 0.035), (-0.215, 0.21, 0.03), (-0.22, 0.14, 0.028)],
           [0.055, 0.04, 0.03, 0.032, 0.029])
    toes = [_burr_paw(b, 0.066, -0.5, 0.028, 0.031), _burr_paw(b, -0.072, -0.525, 0.028, 0.031),
            _burr_paw(b, 0.165, 0.11, 0.028, 0.031), _burr_paw(b, -0.22, 0.14, 0.028, 0.031)]
    # tail laid round to his left on the ground
    b.limb([(0.0, 0.38, 0.2), (0.07, 0.48, 0.07), (0.19, 0.49, 0.034), (0.29, 0.42, 0.03), (0.33, 0.32, 0.026)],
           [0.042, 0.032, 0.026, 0.02, 0.011], n=3)
    body = _burr_body_mesh(b)
    def region(c, n):
        if c.y > 0.37 and c.z < 0.16:
            return "tail" if n.z > -0.3 else None
        if c.z < 0.05 or n.z < -0.5:
            return None
        if c.y < -0.2 and c.z < 0.1 or c.z < 0.09:
            return "leg" if n.z < 0.8 and c.y > -0.35 else None
        if c.y < -0.17:
            return "ruff"
        return "coat"

    def flow(c):
        side = max(-1.0, min(1.0, c.x * 10))
        if c.y < -0.12 and c.z > 0.17:                     # neck: back from the head toward the shoulders
            return (side * 0.45, 0.75, -0.5 * abs(side))
        if c.y < -0.2:
            return (side * 0.5, 0.25, -1)
        return (side * 0.55, 0.7, -0.2 - 0.6 * abs(side))
    zones = dict(
        toes=sum(toes, []),
        chest=((0, -0.26, 0.2), (0.1, 0.1, 0.14)),
        socks=anyof(("fx_ell", (0.07, -0.47, 0.03), (0.045, 0.08, 0.05), 0.5),
                    ("fx_ell", (-0.072, -0.5, 0.03), (0.045, 0.08, 0.05), 0.5),
                    ("fx_ell", (0.165, 0.14, 0.03), (0.04, 0.08, 0.05), 0.5),
                    ("fx_ell", (-0.22, 0.17, 0.03), (0.04, 0.08, 0.05), 0.5)),
        saddle=("z", 0.24, 0.3),
        region=region, flow=flow, tail_flow=lambda c: (0.75, 0.15, -0.35),
        paws_below=0.067, beard_n=-0.1, beard_curl=0.1, beard_flow=(0, -0.9, -0.35),
        floor=0.003,
    )
    return _burr_dress(body, Mh, rnd, zones)


MODELS = {
    "hare": dict(build=lambda: hare_body("plain"), group="animals", head=(0, -0.19, 0.4),
                 note="Brown hare, alert sit. ~0.5 m to ear tips.", cam=dict(view=(1.0, -1.1, 0.35))),
    "hare_tell": dict(build=lambda: hare_body("tell"), group="animals", head=(0, -0.19, 0.4),
                      note="Subtle: ticking is an exact mirror, hairline seam round the neck, one toe's paint "
                           "thins to clean geometry.", cam=dict(view=(1.0, -1.1, 0.35))),
    "hare_reveal": dict(build=lambda: hare_body("reveal"), group="animals", head=(0, -0.19, 0.4),
                        note="Reveal: paint flaked from haunch, ear and cheek over faceted pale geometry; "
                             "flank open on pale fibre and amber resin.", cam=dict(view=(1.3, -0.7, 0.4))),
    "deer": dict(build=lambda: deer_body("plain"), group="animals", head=(0, -0.7, 0.2),
                 note="Fallow-type doe, plain warm brown, grazing with her head in the grass and the near "
                      "foreleg a step forward. ~0.95 m at the croup.",
                 cam=dict(view=(1.0, -1.0, 0.25))),
    "deer_tell": dict(build=lambda: deer_body("tell"), group="animals", head=(0, -0.7, 0.2),
                      note="Subtle: faint summer spots along the back in a perfect, mirrored lattice; a hairline "
                           "seam round the right gaskin; paint thinning on the point of the hock.", cam=dict(view=(1.0, -1.0, 0.25))),
    "deer_reveal": dict(build=lambda: deer_body("reveal"), group="animals", head=(0, -0.7, 0.2),
                        note="Reveal: the right foreleg bends backwards at the knee on a clean pale ball joint, "
                             "the cannon angled forward to the hoof; paint gone from the haunch, neck, cheek and "
                             "round the knee.", cam=dict(view=(1.0, -1.0, 0.25))),
    "fox": dict(build=lambda: fox_body("plain"), group="animals", head=(0, -0.42, 0.535),
                note="Red fox, standing: lean, deep-chested, tucked waist. ~1.25 m nose to brush tip.", cam=dict(view=(1.0, -1.0, 0.3))),
    "fox_tell": dict(build=lambda: fox_body("tell"), group="animals", head=(0, -0.42, 0.535),
                     note="Subtle: seam where the brush joins, the brush tip's paint thins.",
                     cam=dict(view=(1.0, -1.0, 0.3))),
    "fox_reveal": dict(build=lambda: fox_body("reveal"), group="animals", head=(0, -0.42, 0.535),
                       note="Reveal: half the face and the brush are bare faceted geometry; flank open on fibre "
                            "and amber resin.", cam=dict(view=(1.0, -1.0, 0.3))),
    "rook": dict(build=lambda: rook_body("plain"), group="animals", head=(0, -0.13, 0.29),
                 note="Rook: glossy black, bare pale face. ~0.45 m beak to tail.", cam=dict(view=(1.0, -1.1, 0.3))),
    "rook_tell": dict(build=lambda: rook_body("tell"), group="animals", head=(0, -0.13, 0.29),
                      note="Subtle: hairline seam round the neck, paint thinning on the crown and a tail tip.",
                      cam=dict(view=(1.0, -1.1, 0.3))),
    "rook_reveal": dict(build=lambda: rook_body("reveal"), group="animals", head=(0, -0.13, 0.29),
                        note="Reveal: a hatch stands open in its back on copper wiring (the only copper in an "
                             "animal); paint gone from cheek, wing and thigh.", cam=dict(view=(0.9, 0.55, 0.75))),
    "songbird": dict(build=lambda: songbird_body("plain"), group="animals", head=(0, -0.035, 0.09),
                     note="Robin-type songbird for the windbreak, 14 cm.", cam=dict(view=(1.0, -1.1, 0.3))),
    "songbird_tell": dict(build=lambda: songbird_body("tell"), group="animals", head=(0, -0.035, 0.09),
                          note="Subtle: neck seam, tail tip and crown thinning to clean geometry.",
                          cam=dict(view=(1.0, -1.1, 0.3))),
    "bees": dict(build=build_bees, group="animals", ground=False, tex=512,
                 note="Seven honeybees in a loose cluster (drawn ~1.9x life). Origin 0.2 m below the cluster.",
                 cam=dict(view=(1.0, -1.2, 0.35))),
    "bees_frozen": dict(build=build_bees_frozen, group="animals", ground=False, tex=512,
                        note="Reveal: the bees hang dead still on a hexagon, all facing one way, wings level; "
                             "three are bare clean geometry.", cam=dict(view=(0.55, -1.3, 0.2))),
    "burr": dict(build=build_burr, group="animals", head=(0.03, -0.24, 0.82),
                 note="Burr: old grey shaggy wolfhound-lurcher, sitting, head turned. The one real animal: "
                      "loose strokes, asymmetric, no variants.", cam=dict(view=(1.0, -1.1, 0.3))),
    "burr_stand": dict(build=build_burr_stand, group="animals", head=(0.01, -0.4, 0.83),
                       note="Burr standing on all four, relaxed, head up looking ahead, tail low with a slight curl. "
                            "Same coat and head as `burr`; the base mesh for burr_rigged (rig_burr.py).",
                       cam=dict(view=(1.0, -1.1, 0.3))),
    "burr_lie": dict(build=build_burr_lie, group="animals", head=(0.02, -0.4, 0.14),
                     note="Burr lying down, sphinx-like with his hips rolled a little to his right, head resting on "
                          "his forepaws, tail laid round to his left.", cam=dict(view=(1.0, -1.1, 0.45))),
}
