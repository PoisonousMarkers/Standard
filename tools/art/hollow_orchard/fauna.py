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

    def smart_uv(ob):
        if ob.name not in MODELS:
            return orig(ob)
        C = bpy.context
        C.view_layer.objects.active = ob
        for o in C.view_layer.objects:
            o.select_set(o == ob)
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


def tufts(name, body, material, rnd, n, length, width, where=None, flow=(0, 0.4, -1), lift=0.35, curl=0.3,
          sides=3, segs=3, jitter=0.35):
    """Locks of fur: tapered curved spikes rooted in the body surface, lying along `flow` (a vector or a
    function of the root point), lifted off the surface by `lift` and drooping by `curl`."""
    me = body.data
    polys = [p for p in me.polygons if not where or where(p.center, p.normal)]
    bm = bmesh.new()
    if not polys:
        return K.obj_from_bm(name, bm, material)
    for p in rnd.choices(polys, weights=[p.area for p in polys], k=n):
        c = p.center.copy()
        nrm = p.normal.copy()
        f = Vector(flow(c) if callable(flow) else flow).normalized()
        f = (f + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * jitter).normalized()
        t = f - nrm * f.dot(nrm)
        if t.length < 0.15:
            t = nrm.orthogonal()
        t.normalize()
        d0 = (t + nrm * lift).normalized()
        L = length * rnd.uniform(0.6, 1.25)
        w = width * rnd.uniform(0.7, 1.2)
        side = d0.cross(nrm).normalized()
        pts = []
        for i in range(segs + 1):
            u = i / segs
            pts.append(c - nrm * w * 0.6 + d0 * (L * u) + Vector((0, 0, -1)) * (curl * L * u * u)
                       - d0 * (w * 0.5))
        rings = []
        for i, q in enumerate(pts[:-1]):
            u = i / segs
            rr = w * (1 - u * 0.55)
            upv = side.cross(d0).normalized()
            rings.append([bm.verts.new(q + (side * math.cos(2 * math.pi * k / sides)
                                            + upv * math.sin(2 * math.pi * k / sides) * 0.55) * rr)
                          for k in range(sides)])
        tip = bm.verts.new(pts[-1])
        for i in range(len(rings) - 1):
            for k in range(sides):
                bm.faces.new((rings[i][k], rings[i][(k + 1) % sides], rings[i + 1][(k + 1) % sides], rings[i + 1][k]))
        for k in range(sides):
            bm.faces.new((rings[-1][k], rings[-1][(k + 1) % sides], tip))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = K.obj_from_bm(name, bm, material)
    K.set_smooth(ob, True, 75)
    return ob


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
    b.limb([(0, -0.12, 0.27), (0, -0.148, 0.33), (0, -0.168, 0.368)], [0.06, 0.05, 0.045], n=2)
    b.ell((0, -0.186, 0.38), (0.042, 0.066, 0.046), rot=(16, 0, 0))
    b.limb([(0, -0.215, 0.378), (0, -0.25, 0.366), (0, -0.272, 0.357)], [0.039, 0.032, 0.023], sx=0.88)
    b.ell2((0.024, -0.208, 0.352), (0.023, 0.034, 0.028))           # cheeks
    b.ell2((0.012, -0.272, 0.35), (0.013, 0.014, 0.012))            # whisker pads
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
        ("#b9814a", ("z", 0.20, 0.08), 0.55),                                          # rusty flanks and legs
        ("#a8733f", ("sphere", (0, -0.13, 0.31), 0.06, 0.05), 0.7),                    # rusty nape
        ("#6a5136", allof(("nz", 0.15, 0.85), ("y", -0.2, -0.05)), 0.7),               # darker grizzled back
        ("#2b2119", allof(("nz", 0.0, 0.7), ("fx_cell", 330, 0.17, 0.16, (1, 0.22, 0.7), 2, tell)), 0.6),  # ticking
        ("#d9b98a", allof(("nz", 0.0, 0.7), ("fx_cell", 330, 0.86, 0.87, (1, 0.22, 0.7), 2, tell)), 0.5),
        ("#f1e8d6", anyof(allof(("nz", -0.1, -0.6), ("z", 0.2, 0.12), ("z", 0.07, 0.1), ("y", -0.085, -0.06)),
                          allof(("ax", 0.03, 0.018), ("z", 0.19, 0.12), ("y", -0.06, 0.0))), 1.0),         # belly
        ("#e9d9bc", allof(("z", 0.035, 0.012), ("y", -0.05, -0.1)), 0.6),              # pale front paws
        ("#f1e8d6", ("sphere", spine_tail, 0.05, 0.02), 1.0),                          # tail: white under...
        ("#1d1815", allof(("sphere", spine_tail, 0.055, 0.015), ("nz", 0.1, 0.55)), 1.0),   # ...black on top
        ("#ead9b8", ("fx_ell", (0, -0.24, 0.336), (0.03, 0.04, 0.014), 0.5), 0.9),    # chin
        ("#d8b98c", both(lambda s: ("sphere", (s * 0.03, -0.205, 0.35), 0.016, 0.02)), 0.6),   # pale cheek
    ]
    body = b.mesh(None, voxel=0.0035, smooth=6, tris=13000, fur_amp=0.0012, fur_freq=70)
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
    fm = fur("hare_fur", "#94703f", L + thin, scale=110, stretch=(1, 0.25, 0.7), seed=3, dab=0.05)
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


def deer_body(variant="plain"):
    """Grazing doe (as in the storybook mockup): head down in the grass, one foreleg a step forward."""
    tell = variant in ("tell", "reveal")
    reveal = variant == "reveal"
    b = Blob("deer_body")
    # trunk: rump, loin (tucked up), deep ribcage, chest
    b.limb([(0, 0.42, 0.79), (0, 0.18, 0.80), (0, -0.1, 0.765), (0, -0.31, 0.77)], [0.15, 0.138, 0.178, 0.158],
           sx=0.86, n=3)
    b.ell((0, -0.1, 0.70), (0.15, 0.26, 0.155))                      # belly depth under the ribs
    b.ell((0, -0.39, 0.74), (0.1, 0.1, 0.145), rot=(20, 0, 0))       # breast
    b.ell((0, -0.25, 0.885), (0.055, 0.14, 0.045), rot=(-4, 0, 0))   # withers
    b.ell((0, 0.4, 0.86), (0.1, 0.12, 0.07), rot=(10, 0, 0))         # croup
    # neck, sweeping down to the grass: deep at the base, laterally flat
    b.limb([(0, -0.35, 0.8), (0, -0.465, 0.665), (0, -0.545, 0.535), (0, -0.59, 0.43)],
           [0.155, 0.124, 0.1, 0.082], sx=0.8, n=3)
    # head: modelled level (as an alert head) about its skull centre, then pitched down to graze
    HC = Vector((0, -0.605, 0.33))
    Mh = Matrix.Translation(HC) @ Matrix.Rotation(math.radians(42), 4, "X") @ Matrix.Scale(1.2, 4)

    def hp(p):
        return tuple(Mh @ Vector(p))

    def hd(d):
        return tuple((Mh.to_3x3() @ Vector(d)).normalized())

    b.M = Mh
    b.ell((0, 0, 0), (0.07, 0.095, 0.078), rot=(24, 0, 0))                     # skull
    b.limb([(0, -0.04, -0.008), (0, -0.135, -0.063), (0, -0.195, -0.092)], [0.062, 0.05, 0.039], sx=0.8)
    b.ell((0, -0.075, -0.075), (0.036, 0.075, 0.036), rot=(28, 0, 0))           # jaw
    b.ell2((0.04, 0.005, -0.048), (0.028, 0.058, 0.052))                        # cheek / masseter
    b.ell2((0.047, -0.03, 0.03), (0.02, 0.032, 0.018), rot=(20, 0, 0))          # brow over the eye
    b.M = Matrix.Identity(4)
    # forelegs: shoulder blade, upper arm, elbow, forearm, knee (carpus), cannon, fetlock, pastern
    LX = 0.1
    fore = {}
    for s in (1, -1):
        step = -0.07 if s == -1 else 0.0            # the near-left foreleg a step forward
        b.ell(mx((LX - 0.004, -0.33, 0.73), s), (0.056, 0.105, 0.15), rot=(18, 0, 0))

        def st(p, step=step):                        # swing the leg forward about the shoulder
            k = max(0.0, (0.69 - p[2]) / 0.69)
            return (p[0], p[1] + step * k, p[2])
        up = [st((LX, -0.37, 0.69)), st((LX + 0.004, -0.29, 0.575)), st((LX, -0.32, 0.45)), st((LX, -0.33, 0.33))]
        lo = [st((LX, -0.33, 0.33)), st((LX, -0.332, 0.2)), st((LX, -0.336, 0.1)), st((LX, -0.36, 0.05))]
        ur = [0.068, 0.058, 0.04, 0.033]
        lr = [0.033, 0.024, 0.029, 0.026]
        fore[s] = (up, lo)
        if reveal and s == 1:
            # the knee is pushed back the wrong way: forearm angles back to it, cannon comes forward to the hoof
            KN = (LX, -0.225, 0.335)
            b.limb([mx(p, s) for p in up[:3]] + [KN], ur[:3] + [0.034])
        else:
            b.limb([mx(p, s) for p in up + lo[1:]], ur + lr[1:])
    # hind legs: thigh, stifle, gaskin, hock, cannon, fetlock, pastern
    HX = 0.1
    b.ell2((0.09, 0.39, 0.73), (0.07, 0.145, 0.2), rot=(-14, 0, 0))
    b.limb2([(HX, 0.33, 0.65), (HX + 0.005, 0.27, 0.55), (HX, 0.45, 0.385), (HX, 0.425, 0.215),
             (HX, 0.405, 0.1), (HX, 0.375, 0.05)], [0.082, 0.064, 0.036, 0.025, 0.029, 0.026])
    b.limb2([(HX, 0.36, 0.49), (HX, 0.455, 0.4)], [0.034, 0.023])           # hamstring to the point of hock
    # tail
    b.limb([(0, 0.55, 0.845), (0, 0.588, 0.79), (0, 0.598, 0.71)], [0.036, 0.032, 0.019], sx=0.8)
    body = b.mesh(None, voxel=0.0065, smooth=6, tris=17000, fur_amp=0.0022, fur_freq=30, fur_stretch=(1, 0.3, 0.6))
    objs = [body]

    hoof_m = K.mat("deer_hoof", "#2a2420", rough=0.45)
    paint.recipe(hoof_m, [("#5b5048", ("nz", 0.5, 1.0), 0.4)], var=0.04, strokes=0.15, even=True)
    for s in (1, -1):
        if not (reveal and s == 1):
            p = fore[s][1][-1]
            objs += hoof(f"deer_hoofF{s}", (s * LX, p[1] - 0.006, 0.0), hoof_m, r=0.028, h=0.05)
        objs += hoof(f"deer_hoofH{s}", (s * HX, 0.37, 0.0), hoof_m, r=0.028, h=0.05)

    rump = (0, 0.58, 0.8)
    nose = Vector(hp((0, -0.222, -0.088)))
    L = [
        ("#b8875c", allof(("z", 0.8, 0.6), ("nz", 0.5, -0.2)), 0.5),                          # warmer lower flanks
        ("#7d5536", allof(("nz", 0.45, 0.95), ("z", 0.78, 0.9)), 0.5),                         # darker back
        ("#5a3d27", allof(("ax", 0.035, 0.012), ("nz", 0.5, 0.9), ("z", 0.8, 0.9)), 0.55),    # dorsal line
        ("#f0e5cf", allof(("nz", -0.15, -0.7), ("z", 0.8, 0.66), ("y", -0.32, -0.2)), 1.0),    # belly
        ("#e3cfab", allof(("z", 0.55, 0.4), ("nax", 0.6, 0.2), ("ax", 0.12, 0.08)), 0.5),     # inner legs
        ("#e8d6b6", ("z", 0.26, 0.08), 0.3),                                                  # paler shanks
        ("#f3ead8", allof(("sphere", rump, 0.13, 0.05), ("ny", 0.2, 0.6), ("z", 0.68, 0.74)), 0.95),   # rump patch
        ("#4e3624", allof(("ax", 0.03, 0.016), ("y", 0.57, 0.6), ("ny", 0.1, 0.5), ("z", 0.74, 0.8)), 0.8),  # tail top
        ("#eee2ca", allof(("sphere", hp((0, 0.03, -0.09)), 0.07, 0.04), ("fx_ndir", hd((0, 0, -1)), 0.1, 0.6)), 0.7),
        ("#f1e6d0", ("sphere", hp((0, -0.15, -0.115)), 0.035, 0.025), 0.95),                  # chin
        ("#f1e6d0", ("sphere", hp((0, -0.1, -0.1)), 0.03, 0.025), 0.8),
        ("#e6d2ae", allof(("sphere", hp((0, -0.165, -0.06)), 0.06, 0.01),
                          ("fx_dir", hd((0, -1, 0)), (Vector(hp((0, -0.15, 0))) - Vector()).dot(Vector(hd((0, -1, 0)))),
                           (Vector(hp((0, -0.16, 0))) - Vector()).dot(Vector(hd((0, -1, 0))))),
                          ("inv", ("fx_dir", hd((0, -1, 0)),
                                   (Vector(hp((0, -0.178, 0)))).dot(Vector(hd((0, -1, 0)))),
                                   (Vector(hp((0, -0.188, 0)))).dot(Vector(hd((0, -1, 0))))))), 0.6),  # muzzle band
        ("#2a211d", ("sphere", tuple(nose), 0.03, 0.012), 1.0),                                 # nose
        ("#6d4a30", allof(("sphere", hp((0, -0.09, 0.03)), 0.06, 0.03), ("ax", 0.03, 0.012)), 0.45),  # face blaze
    ]
    if tell:   # summer spots, but in a perfect lattice, mirrored exactly: barely there
        L.append(("#e9dcc0", allof(("fx_mspots", 15, 0.19, (1, 1, 1), 4, True, 0.0),
                                   ("z", 0.72, 0.78), ("y", -0.3, -0.2), ("y", 0.46, 0.36), ("nz", 0.98, 0.7)), 0.42))
    em = K.mat("deer_eye", "#2a1a10", rough=0.06)
    eL = []
    er = 0.0145 * 1.2
    for s in (1, -1):
        e, c, n = eye(body, f"deer_eye{s}", hp((s * 0.05, -0.045, 0.03)), hd((-s, 0.12, 0)), er, em, sink=0.68)
        objs.append(e)
        eL += eye_layers(c, n, er, pupil="#0a0807", pupil_r=0.8, up=hd((0, 0, 1)), fwd=hd((0, -1, 0)))
        L += rim_layers(c, n, er, pale=("#dcc097", 1.9, 0.4), sink=0.68, w=0.35)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)

    thin = []
    if variant == "tell":
        thin += thin_layers((HX, 0.458, 0.39), 0.032, seed=3, scale=110)             # point of the hock
    if reveal:
        thin += thin_layers((0.11, 0.37, 0.77), 0.19, seed=4, scale=34)              # haunch
        thin += thin_layers((LX + 0.01, -0.27, 0.38), 0.1, seed=6, scale=60, solid=0.75)   # round the bad knee
        thin += thin_layers(hp((-0.05, -0.06, 0.0)), 0.07, seed=9, scale=60)          # cheek
        thin += thin_layers((0.06, -0.46, 0.7), 0.09, seed=12, scale=50)             # neck
    fm = fur("deer_fur", "#a46b40", L + thin, scale=75, stretch=(1, 0.28, 0.5), seed=2, dab=0.04)
    body.data.materials.append(fm)

    # ears: large leaves held out and up
    eo = fur("deer_ear_out", "#9a643c", [("#5a3e2a", ("ax", 0.0, 0.0), 0.0)], scale=60, seed=5)
    ei = fur("deer_ear_in", "#ecdcc4", [("#c9a98c", ("ax", 0.2, 0.1), 0.5)], scale=80, seed=6, dab=0.07)
    for s in (1, -1):
        M = Mh @ K.T((s * 0.054, 0.035, 0.05), (-20, s * 48, s * 36))
        objs.append(ear(f"deer_ear{s}", 0.17, 0.044, eo, ei, M, cup0=2.5, cup1=0.6, thick=0.005, base=0.4,
                        peak=0.45, bend=-0.05, point=1.7))

    if tell:
        objs.append(seam(body, (HX, 0.36, 0.47), (0, 0.18, -0.165), "deer_seam", r=0.0018 if reveal else 0.0009,
                         color="#5e3c22"))      # round the right gaskin
    if reveal:
        rnd = random.Random(5)
        m = mech_mats()
        amber = K.mat("mech_amber", AMBER, rough=0.3)
        facet(body, (0.11, 0.37, 0.77), 0.15, 0.045)
        # the right foreleg bends backwards at the knee on a clean ball joint: the cannon comes forward to the hoof
        jc = Vector((LX, -0.225, 0.335))
        objs.append(K.ico("deer_joint", 0.036, loc=jc, material=m["bone"], sub=1, smooth=False))
        objs.append(K.torus("deer_collar", 0.03, 0.007, loc=jc + Vector((0, 0.0, 0.032)), material=m["resin"],
                            seg=16, rseg=6))
        objs.append(K.cyl("deer_pin", 0.009, 0.009, 0.09, loc=jc - Vector((0.045, 0, 0)), rot=(0, 90, 0),
                          material=amber, seg=8))
        foot = Vector((LX, -0.42, 0.05))
        d = (foot - jc).normalized()
        Mleg = Matrix.Translation(jc) @ TL._basis(d, up=(1, 0, 0))
        span = (foot - jc).length
        lb = Blob("deer_shank")
        lb.M = Mleg
        lb.limb([(0, 0, 0.05), (0, 0.0, span * 0.5), (0, 0.0, span * 0.84), (0, 0.0, span)],
                [0.03, 0.024, 0.029, 0.026])
        shank = lb.mesh(fm, voxel=0.006, smooth=4, tris=1500, sym=False)
        objs.append(shank)
        c2 = K.torus("deer_collar2", 0.025, 0.006, loc=(0, 0, 0.05), material=m["resin"], seg=16, rseg=6)
        c2.data.transform(Mleg)
        objs.append(c2)
        objs += hoof("deer_hoofR", (LX, foot.y - 0.006, 0.0), hoof_m, r=0.028, h=0.05)
        objs += fibres("deer_fib", jc + Vector((0, 0.02, 0.01)), (0, 0.6, -0.5), rnd, n=7, length=0.05, r=0.0022,
                       spread=0.4)
    return objs


# ----------------------------------------------------------------------------- fox
def fox_body(variant="plain"):
    tell = variant in ("tell", "reveal")
    reveal = variant == "reveal"
    b = Blob("fox_body")
    # lean trunk: deep narrow ribcage, tucked waist, small hips
    b.limb([(0, 0.2, 0.375), (0, 0.06, 0.38), (0, -0.1, 0.385), (0, -0.2, 0.39)], [0.077, 0.064, 0.08, 0.078],
           sx=0.82, n=3)
    b.ell((0, -0.11, 0.348), (0.07, 0.13, 0.102))                                       # ribcage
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
    b.ell2((0.054, 0.175, 0.33), (0.042, 0.082, 0.1), rot=(-15, 0, 0))
    b.limb2([(0.066, 0.17, 0.3), (0.07, 0.125, 0.212), (0.068, 0.232, 0.11), (0.067, 0.222, 0.03),
             (0.067, 0.188, 0.019)], [0.046, 0.033, 0.019, 0.0175, 0.0165])
    # brush
    b.limb([(0, 0.265, 0.38), (0, 0.39, 0.315), (0, 0.53, 0.255), (0, 0.66, 0.225), (0, 0.74, 0.215)],
           [0.04, 0.07, 0.082, 0.06, 0.02], n=3)
    body = b.mesh(None, voxel=0.0045, smooth=6, tris=15000, fur_amp=0.002, fur_freq=55, fur_stretch=(1, 0.3, 0.8))
    objs = [body]

    white = "#f3ecdd"
    L = [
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
    fm = fur("fox_fur", "#c2642a", L + thin, scale=70, stretch=(1, 0.28, 0.7), seed=4, dab_mask=("z", 0.12, 0.22),
             dab=0.06)
    body.data.materials.append(fm)

    eo = fur("fox_ear_out", "#1d1715", [("#c2642a", ("z", 0.615, 0.59), 1.0)]
             + (thin_layers((0.045, -0.37, 0.64), 0.05, seed=2, scale=90) if reveal else []), scale=90, seed=5)
    ei = fur("fox_ear_in", "#efe4d2", [("#5a4436", ("z", 0.6, 0.63), 0.5), ("#2a211d", ("z", 0.63, 0.66), 0.9)],
             scale=110, seed=6, dab=0.07)
    for s in (1, -1):
        M = K.T((s * 0.046, -0.352, 0.572), (-14, s * 18, s * 22))
        objs.append(ear(f"fox_ear{s}", 0.086, 0.037, eo, ei, M, cup0=1.5, cup1=0.5, thick=0.005, base=0.95,
                        peak=0.2, bend=-0.03, point=1.35))
    rnd = random.Random(3)
    # fluff: cheek ruffs, chest, brush  (mirrored exactly: made things are symmetrical)
    def half(fn):
        return lambda c, n: c.x > 0.004 and fn(c, n)
    tf = tufts("fox_tuft", body, fm, rnd, 50, 0.055, 0.014,
               where=half(lambda c, n: 0.33 < c.y < 0.67 and (c - Vector((0, c.y, 0.25))).length > 0.03),
               flow=(0, 1, -0.25), lift=0.3, curl=0.15)
    t2 = tufts("fox_tuft2", body, fm, rnd, 12, 0.03, 0.009,
               where=half(lambda c, n: (c - Vector((0.058, -0.36, 0.495))).length < 0.04 and n.x > 0.3),
               flow=(0.5, 0.6, -0.7), lift=0.3, curl=0.1)
    t3 = tufts("fox_tuft3", body, fm, rnd, 10, 0.035, 0.01,
               where=half(lambda c, n: (c - Vector((0, -0.27, 0.33))).length < 0.08 and n.y < -0.3),
               flow=(0, -0.2, -1), lift=0.25, curl=0.1)
    for t in (tf, t2, t3):
        objs += [t, mirror_obj(t, t.name + "_m")]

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
    b.ell((0, -0.055, 0.178), (0.052, 0.06, 0.062))
    b.limb([(0, -0.072, 0.225), (0, -0.098, 0.268), (0, -0.11, 0.29)], [0.047, 0.04, 0.037], n=2)
    b.ell((0, -0.11, 0.303), (0.033, 0.042, 0.034), rot=(10, 0, 0))                # peaked crown
    b.limb([(0, -0.128, 0.296), (0, -0.156, 0.286)], [0.027, 0.017])              # bare face
    b.ell2((0.036, 0.03, 0.112), (0.028, 0.04, 0.056), rot=(18, 0, 0))            # shaggy "trousers"
    b.limb([(0, 0.09, 0.128), (0, 0.15, 0.1)], [0.04, 0.022])
    body = b.mesh(None, voxel=0.003, smooth=5, tris=7000, fur_amp=0.0012, fur_freq=90, fur_stretch=(1, 0.4, 0.8))
    objs = [body]
    blue, violet = "#2c3a6e", "#43305f"
    L = [
        (blue, allof(("nz", 0.2, 0.9), ("fx_cell", 110, 0.55, 0.6, (1, 0.5, 0.8), 1, True)), 0.4),   # gloss
        (violet, allof(("nz", -0.2, 0.6), ("fx_cell", 90, 0.7, 0.74, (1, 0.5, 0.8), 6, True)), 0.35),
        ("#5a6690", allof(("nz", 0.5, 1.0), ("fx_cell", 200, 0.86, 0.87, (1, 0.4, 0.8), 3, True)), 0.4),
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
    fm = plume_mat("rook_plume", "#15141a", L + thin, scale=130, seed=2, light="#4a5478", dark="#060508", dab=0.2,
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
        (blue, allof(("nz", 0.1, 0.8), ("fx_cell", 70, 0.52, 0.57, (1, 0.35, 0.8), 4, True)), 0.45),
        (violet, ("fx_cell", 60, 0.76, 0.8, (1, 0.35, 0.8), 9, True), 0.3),
        ("#59658f", ("fx_cell", 150, 0.88, 0.89, (1, 0.3, 0.8), 5, True), 0.4)]
        + (thin_layers((0.075, 0.07, 0.165), 0.05, seed=5, scale=110) if reveal else [])
        + (thin_layers((0.03, 0.245, 0.06), 0.016, seed=5, scale=240) if variant == "tell" else []),
        scale=100, seed=7, light="#465078", dark="#050507", dab=0.2, rough=0.33)
    for s in (1, -1):
        w = K.sphere(f"rook_wing{s}", 1.0, loc=(s * 0.05, 0.03, 0.172), scale=(0.014, 0.118, 0.052),
                     rot=(-29, 0, s * 5), material=wm, seg=14, rings=9)
        objs.append(w)
        for i in range(4):
            p0 = Vector((s * (0.066 - i * 0.004), 0.07 + i * 0.012, 0.165 - i * 0.012))
            p1 = Vector((s * (0.05 - i * 0.012), 0.2 + i * 0.016, 0.098 - i * 0.004))
            objs.append(blade(f"rook_prim{s}{i}", p0, p1, 0.034 - i * 0.003, wm, up=(s * 0.9, 0, 0.45)))
        for i in range(3):
            p0 = Vector((s * 0.068, -0.05 + i * 0.045, 0.2 - i * 0.018))
            p1 = p0 + Vector((s * 0.004, 0.085, -0.05))
            objs.append(blade(f"rook_cov{s}{i}", p0, p1, 0.05, wm, up=(s * 0.95, 0, 0.3), taper=0.6))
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
    body = b.mesh(None, voxel=0.0016, smooth=5, tris=3200, fur_amp=0.0006, fur_freq=200)
    objs = [body]
    red = "#d8642a"
    L = [
        ("#efe6d4", ("nz", 0.0, -0.6), 1.0),                                                         # pale belly
        ("#9aa2a6", anyof(("fx_ell", (0, -0.03, 0.078), (0.036, 0.04, 0.04), 0.25)), 0.7),            # grey edge
        (red, allof(("fx_ell", (0, -0.04, 0.078), (0.034, 0.034, 0.034), 0.18), ("ny", 0.25, -0.1)), 1.0),   # breast, face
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
                                                    if tell else []), scale=330, seed=2, dab=0.08, rough=0.8)
    body.data.materials.append(fm)
    wm = plume_mat("songbird_wing", "#6d5a3e", [("#57472f", ("fx_cell", 420, 0.3, 0.33, (1, 0.25, 0.8), 4, True), 0.4),
                                                ("#93805c", ("fx_cell", 520, 0.85, 0.86, (1, 0.25, 0.8), 5, True), 0.4)]
                   + thin, scale=420, seed=7, dab=0.07, rough=0.8)
    for s in (1, -1):
        objs.append(K.sphere(f"songbird_wing{s}", 1.0, loc=(s * 0.0245, 0.012, 0.066), scale=(0.0055, 0.04, 0.02),
                             rot=(-26, 0, s * 6), material=wm, seg=12, rings=8))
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


def _burr_head(b, Mh):
    """Long wolfhound head: skull, tapering muzzle, bearded jaw, brows, occiput."""
    b.M = Mh
    b.ell((0, 0, 0), (0.066, 0.086, 0.068))
    b.limb([(0, -0.065, -0.012), (0, -0.165, -0.03), (0, -0.205, -0.034)], [0.047, 0.037, 0.03], sx=0.9)
    b.ell((0, -0.13, -0.052), (0.03, 0.075, 0.03))                                  # jaw and beard
    b.ell2((0.03, -0.06, 0.04), (0.02, 0.028, 0.016))                               # brows
    b.ell((0, 0.02, 0.045), (0.04, 0.05, 0.03))                                     # occiput
    b.M = Matrix.Identity(4)


def _burr_body_mesh(b):
    return b.mesh(None, voxel=0.006, smooth=6, tris=10500, sym=False, fur_amp=0.006, fur_freq=22,
                  fur_stretch=(1, 1, 0.35), seed=4)


def _burr_dress(body, Mh, rnd, zones):
    """Paint, eyes, nose, ears and shaggy locks for a Burr body whose head sits in frame Mh.
    zones: chest=(centre, radii) pale bib; socks=mask of pale feet; coat/legs/chest_tufts/tail = where(c, n) filters
    for the locks (tail also takes tail_flow); n_* override lock counts; floor = lowest z a lock may reach."""
    objs = [body]
    Mi = Mh.inverted()
    HPv = Mh.to_translation()

    def hp(p):
        return tuple(Mh @ Vector(p))

    def hd(d):
        return (Mh.to_3x3() @ Vector(d)).normalized()

    pale, darkc = "#c9c3b5", "#68645f"
    L = [
        (darkc, ("noise", 5.0, 0.45, 0.65, (1, 1, 0.5), 3), 0.45),                              # darker grizzle
        ("#6b665f", allof(("nz", 0.3, 0.9), ("y", -0.1, 0.1)), 0.5),                           # saddle
        ("#978a76", ("noise", 7.0, 0.5, 0.7, (1, 1, 0.6), 11), 0.4),                           # warm brindle
        (pale, ("noise", 9.0, 0.52, 0.7, (1, 1, 0.4), 5), 0.4),
        (pale, allof(("fx_ell",) + tuple(zones["chest"]) + (0.6,), ("ny", 0.0, -0.6)), 0.7),   # chest
        (pale, zones["socks"], 0.6),                                                          # paws
        ("#d6d0c2", ("fx_ell", hp((0, -0.14, -0.035)), (0.08, 0.1, 0.055), 0.5), 0.8),         # beard, muzzle
        ("#cfc8b8", both(lambda s: ("sphere", hp((s * 0.033, -0.062, 0.05)), 0.022, 0.02)), 0.7),   # brows
        ("#4a4642", ("fx_ell", hp((0, -0.02, 0.07)), (0.05, 0.07, 0.03), 0.6), 0.45),           # dark crown
        ("#4a4846", ("fx_cell", 90, 0.2, 0.19, (1, 1, 0.16), 8, False), 0.45),                  # long dark strokes
        ("#e4dfd2", ("fx_cell", 90, 0.82, 0.83, (1, 1, 0.16), 8, False), 0.5),                 # long pale strokes
    ]
    em = K.mat("burr_eye", "#4a2e16", rough=0.08)
    eL = []
    er = 0.015
    eyes_c = []
    for s in (1, -1):
        e, c, n = eye(body, f"burr_eye{s}", hp((s * 0.045, -0.078, 0.016)), hd((-s, 0.75, -0.1)), er, em, sink=0.5)
        objs.append(e)
        eyes_c.append(c)
        eL += eye_layers(c, n, er, pupil="#0c0908", pupil_r=0.62, fwd=hd((0, -1, 0)))
        L += rim_layers(c, n, er, dark="#2e2926", sink=0.5, w=0.45)
    paint.recipe(em, eL, var=0.0, grain=0.0, strokes=0.0, ao=0.2, lift=0.0)
    fm = fur("burr_fur", "#99948a", L, real=True, scale=70, stretch=(1, 1, 0.2), seed=6, dab=0.22, strokes=0.45)
    body.data.materials.append(fm)

    nm = K.mat("burr_nose", "#1c1917", rough=0.3)
    paint.recipe(nm, [("#4a4541", ("nz", 0.5, 1.0), 0.5)], var=0.05, strokes=0.3)
    nose = K.sphere("burr_nose", 0.0145, loc=(0, -0.229, -0.026), scale=(1.15, 0.8, 0.85), material=nm, seg=12,
                    rings=8)
    nose.data.transform(Mh)
    objs.append(nose)

    # ears: small folded drop ears, the right one sits a little higher (he is not symmetrical)
    eo = fur("burr_ear", "#6d6862", [("#4a4642", ("noise", 12, 0.45, 0.6, (1, 1, 1), 2), 0.6)], real=True, scale=60,
             stretch=(1, 1, 0.3), seed=9)
    for s, ry, rz, ln in ((1, 132, -62, 0.1), (-1, 150, -55, 0.11)):
        M = Mh @ K.T((s * 0.055, 0.012, 0.04), (10, s * ry, s * rz))
        objs.append(ear(f"burr_ear{s}", ln, 0.04, eo, eo, M, cup0=1.5, cup1=0.5, thick=0.007, base=0.7, peak=0.35,
                        bend=0.12, point=1.2))

    # shaggy coat: locks of hair all over, long on the beard, brows, chest, elbows and tail
    def on_head(c):
        return (c - HPv).length < 0.2 and (Mi @ c).z > -0.1

    def eyes_clear(c, d):
        return min((c - e).length for e in eyes_c) > d

    fwd, upv = hd((0, -1, 0)), hd((0, 0, 1))
    beard_c = Vector(hp((0, -0.15, -0.06)))
    beard_n = zones.get("beard_n", 0.2)
    locks = [
        tufts("burr_coat", body, fm, rnd, zones.get("n_coat", 380), 0.06, 0.0105,
              where=lambda c, n: not on_head(c) and zones["coat"](c, n),
              flow=lambda c: (c.x * 0.5, 0.25, -1), lift=0.22, curl=0.25, jitter=0.3),
        tufts("burr_legs", body, fm, rnd, zones.get("n_legs", 80), zones.get("legs_len", 0.04), 0.008,
              where=lambda c, n: not on_head(c) and zones["legs"](c, n), flow=zones.get("legs_flow", (0, 0.3, -1)),
              lift=0.3, curl=0.2),
        tufts("burr_chest", body, fm, rnd, zones.get("n_chest", 50), 0.075, 0.011,
              where=lambda c, n: not on_head(c) and zones["chest_tufts"](c, n), flow=(0, -0.2, -1),
              lift=0.35, curl=0.3),
        tufts("burr_beard", body, fm, rnd, 40, 0.036, 0.009,
              where=lambda c, n: (c - beard_c).length < 0.085 and n.z < beard_n,
              flow=zones.get("beard_flow", lambda f: tuple(f * 0.3 + Vector((0, 0, -1))))(fwd),
              lift=0.15, curl=zones.get("beard_curl", 0.45), jitter=0.2),
    ]
    brow_l, brow_r = Vector(hp((0.033, -0.07, 0.05))), Vector(hp((-0.033, -0.07, 0.05)))
    locks.append(tufts("burr_brow", body, fm, rnd, 16, 0.03, 0.007,
                       where=lambda c, n: min((c - brow_l).length, (c - brow_r).length) < 0.022 and eyes_clear(c, 0.026),
                       flow=tuple(fwd * 0.3 + upv * 1.0), lift=0.3, curl=0.05))
    locks.append(tufts("burr_head", body, fm, rnd, 60, 0.04, 0.008,
                       where=lambda c, n: on_head(c) and (c - beard_c).length > 0.07 and n.dot(fwd) < 0.3
                       and eyes_clear(c, 0.04),
                       flow=tuple(-fwd * 0.8 + Vector((0, 0, -0.7))), lift=0.3, curl=0.25))
    locks.append(tufts("burr_tail", body, fm, rnd, zones.get("n_tail", 36), 0.042, 0.009,
                       where=zones["tail"], flow=zones["tail_flow"], lift=0.25, curl=0.4))
    # a lock may rest on the ground but never poke through it (that would also lift the whole model)
    floor = min(v.co.z for v in body.data.vertices) + zones.get("floor", 0.004)
    for t in locks:
        for v in t.data.vertices:
            if v.co.z < floor:
                v.co.z = floor
    return objs + locks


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
    # tail lying curled round to his left
    b.limb([(0.02, 0.37, 0.1), (0.12, 0.5, 0.045), (0.26, 0.54, 0.03), (0.37, 0.47, 0.028), (0.41, 0.4, 0.024)],
           [0.045, 0.034, 0.028, 0.022, 0.012], n=3)
    body = _burr_body_mesh(b)
    zones = dict(
        chest=((0, -0.2, 0.42), (0.1, 0.1, 0.2)),
        socks=("z", 0.13, 0.03),
        coat=lambda c, n: c.z > 0.1 and n.z > -0.6,
        legs=lambda c, n: 0.03 < c.z < 0.3 and c.y < -0.05,
        chest_tufts=lambda c, n: 0.3 < c.z < 0.7 and n.y < -0.5 and abs(c.x) < 0.1,
        tail=lambda c, n: c.z < 0.1 and c.y > 0.36 and n.z > -0.2 and c.x < 0.37,
        tail_flow=lambda c: (0.6, 0.3, -0.5),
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
    # tail hanging low between the hocks, a slight upward curve at the tip
    b.limb([(0, 0.37, 0.57 + z), (0, 0.45, 0.5 + z), (0.004, 0.5, 0.38 + z), (0.016, 0.5, 0.27 + z * 0.5),
            (0.045, 0.455, 0.2)], [0.038, 0.03, 0.024, 0.018, 0.011], n=3)
    return Mh


def build_burr_stand():
    rnd = random.Random(22)
    b = Blob("burr_body")
    Mh = burr_stand_body(b)
    body = _burr_body_mesh(b)
    zones = dict(
        chest=((0, -0.27, 0.5), (0.1, 0.1, 0.17)),
        socks=("z", 0.12, 0.03),
        coat=lambda c, n: c.z > 0.36 and n.z > -0.6,
        legs=lambda c, n: 0.07 < c.z < 0.4 and n.z < 0.5 and (c.z < 0.15 or n.dot(Vector((0, 1 if c.y < 0 else -0.3, 0))) > -0.2),
        legs_len=0.034,
        legs_flow=lambda c: (0, 0.5, -1) if c.y < 0 else (0, 0.6, -1),
        n_legs=170,
        chest_tufts=lambda c, n: 0.35 < c.z < 0.65 and c.y < -0.2 and n.y < -0.4 and abs(c.x) < 0.1,
        tail=lambda c, n: c.y > 0.4 and 0.18 < c.z < 0.6 and n.y > -0.5 and abs(c.x) < 0.07,
        tail_flow=lambda c: (0.1, 0.7, -0.6),
        n_tail=40,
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
    # tail laid round to his left on the ground
    b.limb([(0.0, 0.38, 0.2), (0.07, 0.48, 0.07), (0.19, 0.49, 0.034), (0.29, 0.42, 0.03), (0.33, 0.32, 0.026)],
           [0.042, 0.032, 0.026, 0.02, 0.011], n=3)
    body = _burr_body_mesh(b)
    zones = dict(
        chest=((0, -0.26, 0.2), (0.1, 0.1, 0.14)),
        socks=anyof(("fx_ell", (0.07, -0.47, 0.03), (0.045, 0.08, 0.05), 0.5),
                    ("fx_ell", (-0.072, -0.5, 0.03), (0.045, 0.08, 0.05), 0.5),
                    ("fx_ell", (0.165, 0.14, 0.03), (0.04, 0.08, 0.05), 0.5),
                    ("fx_ell", (-0.22, 0.17, 0.03), (0.04, 0.08, 0.05), 0.5)),
        coat=lambda c, n: c.z > 0.08 and n.z > -0.4,
        legs=lambda c, n: c.z < 0.12 and n.z > -0.3 and (c.y < -0.2 or abs(c.x) > 0.13),
        legs_flow=lambda c: (0.3 if c.x > 0 else -0.3, 0.5, -1),
        n_legs=90,
        n_coat=420,
        chest_tufts=lambda c, n: 0.06 < c.z < 0.3 and c.y < -0.24 and n.y < -0.4 and abs(c.x) < 0.1,
        n_chest=35,
        tail=lambda c, n: c.y > 0.36 and c.z < 0.16 and n.z > -0.2,
        tail_flow=lambda c: (0.6, 0.2, -0.5),
        beard_n=-0.2, beard_curl=0.1, beard_flow=lambda f: tuple(f * 0.9 + Vector((0, 0, -0.35))),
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
    "deer": dict(build=lambda: deer_body("plain"), group="animals", head=(0, -0.67, 0.3),
                 note="Fallow-type doe, plain warm brown, grazing with her head in the grass and the near "
                      "foreleg a step forward. ~0.9 m at the withers.",
                 cam=dict(view=(1.0, -1.0, 0.25))),
    "deer_tell": dict(build=lambda: deer_body("tell"), group="animals", head=(0, -0.67, 0.3),
                      note="Subtle: faint summer spots along the back in a perfect, mirrored lattice; a hairline "
                           "seam round the right gaskin; paint thinning on the point of the hock.", cam=dict(view=(1.0, -1.0, 0.25))),
    "deer_reveal": dict(build=lambda: deer_body("reveal"), group="animals", head=(0, -0.67, 0.3),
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
