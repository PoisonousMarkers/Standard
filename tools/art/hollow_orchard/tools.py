"""Hand tools and small carried things. Front faces Blender -Y (glTF +Z).

Also holds the small construction helpers shared with props.py (oriented bars, swept tubes, extruded
outlines, wood / iron / stone materials with painted recipes)."""
import math
import random

import bmesh
from mathutils import Matrix, Vector, noise

import common as K
import paint
from common import P

# Every prop here is a real, hand-made thing, so its paint keeps loose, visible brush strokes (board 07).
# A builder calls brush(scale) first: scale is the dab frequency in 1/metres (small tools ~30, a house ~5).
BRUSH = {"scale": 9.0, "amt": 0.38, "dabs": 0.22}


def brush(scale, amt=0.38, dabs=0.22):
    BRUSH.update(scale=scale, amt=amt, dabs=dabs)


def recipe(m, layers=(), dabs=None, **kw):
    """paint.recipe plus hard-edged palette-knife dabs: flat little facets of warm light and cool shadow
    (voronoi cells, so every dab has a crisp edge) laid over whatever the layers painted."""
    ss = kw.setdefault("stroke_scale", BRUSH["scale"])
    kw.setdefault("strokes", BRUSH["amt"])
    d = BRUSH["dabs"] if dabs is None else dabs
    layers = list(layers)
    if d and not kw.get("even"):
        sd = sum(map(ord, m.name)) % 17
        layers += [
            ("#f6dfb4", ("hx_cell", ss * 2.6, 0.7, 0.71, (1, 0.8, 0.55), sd), d * 0.9),
            ("#3d3552", ("hx_cell", ss * 2.6, 0.26, 0.25, (1, 0.8, 0.55), sd), d),
            ("#fff0d0", ("hx_cell", ss * 4.4, 0.86, 0.87, (0.6, 1, 1), sd + 3), d * 0.8),
            ("#4a3a3a", ("hx_cell", ss * 4.4, 0.13, 0.12, (0.6, 1, 1), sd + 3), d * 0.8),
        ]
    return paint.recipe(m, layers, **kw)


# ----------------------------------------------------------------------------- extra paint masks (local)
def _patch_paint():
    """Adds a few mask kinds to the paint graph builder without touching paint.py:
        ("hx_edge", scale, width, stretch, seed)   1 along voronoi cell borders (mortar lines)
        ("hx_cell", scale, a, b, stretch, seed)    per-cell random value thresholded a..b (stone tints)
        ("hx_mnoise", scale, a, b, stretch, seed)  noise mirrored in x (exactly symmetric stains)
        ("hx_lat", s, width)                        diamond lattice lines (netting)"""
    if getattr(paint.G, "_hx", False):
        return
    orig = paint.G.mask

    def voro(self, feature, scale, stretch, seed):
        vo = self.n.new("ShaderNodeTexVoronoi")
        vo.feature = feature
        vo.inputs["Scale"].default_value = scale
        vo.inputs["Randomness"].default_value = 1.0
        self.l.new(self.scaled_coords(stretch, False, (seed * 3.17 + 0.013, seed * 1.3, seed * 7.1)),
                   vo.inputs["Vector"])
        return vo

    def mask(self, m):
        k = m[0]
        if k == "hx_edge":
            stretch = m[3] if len(m) > 3 else (1, 1, 1)
            seed = m[4] if len(m) > 4 else 0
            vo = voro(self, "DISTANCE_TO_EDGE", m[1], stretch, seed)
            return self.ramp(vo.outputs["Distance"], m[2], m[2] * 0.35)
        if k == "hx_cell":
            stretch = m[4] if len(m) > 4 else (1, 1, 1)
            seed = m[5] if len(m) > 5 else 0
            vo = voro(self, "F1", m[1], stretch, seed)
            sep = self.n.new("ShaderNodeSeparateColor")
            self.l.new(vo.outputs["Color"], sep.inputs[0])
            return self.ramp(sep.outputs[0], m[2], m[3])
        if k == "hx_mnoise":
            stretch = m[4] if len(m) > 4 else (1, 1, 1)
            seed = m[5] if len(m) > 5 else 0
            return self.ramp(self.noise(m[1], stretch, seed, mirror=True), m[2], m[3])
        if k == "hx_lat":
            s, w = m[1], m[2]
            Pp = self.pos.outputs
            a = self.math("ADD", Pp["X"], self.math("ADD", Pp["Z"], Pp["Y"]))
            b = self.math("SUBTRACT", Pp["X"], self.math("ADD", Pp["Z"], Pp["Y"]))
            outs = []
            for v in (a, b):
                f = self.math("FRACT", self.math("MULTIPLY", v, s))
                d = self.math("ABSOLUTE", self.math("SUBTRACT", f, 0.5))
                outs.append(self.ramp(d, w, w * 0.5))
            return self.math("MAXIMUM", outs[0], outs[1])
        return orig(self, m)

    paint.G.mask = mask
    paint.G._hx = True


_patch_paint()


# ----------------------------------------------------------------------------- colour / material helpers
def shade(hexc, f, warm=0.0):
    h = hexc.lstrip("#")
    rgb = [int(h[i:i + 2], 16) * f for i in (0, 2, 4)]
    rgb[0] *= 1 + warm
    rgb[2] *= 1 - warm
    return "#%02x%02x%02x" % tuple(max(0, min(255, int(c))) for c in rgb)


def _stretch(axis, k=0.1):
    return {"x": (k, 1, 1), "y": (1, k, 1), "z": (1, 1, k)}[axis]


def wood(name, hexc="#8f6b44", axis="z", n=3, s=30.0, grime=None, weather=0.0, seed=0, moss=0.0, wear=0.3,
         rough=0.85):
    """n tone variants of a painted wood, grain streaks along `axis`. s = streaks per metre across the grain.
    grime=(z0, z1): dirt fading out between z0 and z1. weather: silver-grey sun bleaching. moss: green on tops."""
    st = _stretch(axis, 0.07)
    s = s * 2.0
    out = []
    for i in range(n):
        f = 1.0 + (i - (n - 1) / 2) * 0.13
        m = K.mat(f"{name}_{axis}{i}", shade(hexc, f, warm=0.03 * (i % 2)), rough=rough)
        layers = [
            (shade(hexc, 0.55), ("noise", s, 0.5, 0.62, st, seed + i * 3), 0.75),
            (shade(hexc, 1.3), ("noise", s * 1.7, 0.54, 0.66, st, seed + i * 3 + 5), 0.5),
            (shade(hexc, 0.42), ("noise", s * 3.5, 0.6, 0.7, st, seed + i + 11), 0.55),
        ]
        if weather:
            layers.append(("#a39d90", ("mul", ("noise", s * 0.12, 0.4, 0.62, (1, 1, 1), seed + 9),
                                       ("noise", s * 0.8, 0.35, 0.6, st, seed + 13)), weather))
            layers.append(("#b9b3a4", ("mul", ("nz", 0.5, 1.0), ("noise", s * 0.6, 0.4, 0.6, st, 4)),
                           weather * 0.8))
        if wear:
            layers.append((shade(hexc, 1.45), ("nz", 0.7, 1.0), wear))
        if moss:
            layers.append(("#7d8a4e", ("mul", ("nz", 0.4, 0.95), ("noise", s * 0.3, 0.5, 0.6, (1, 1, 1), seed + 2)),
                           moss))
        if grime:
            layers.append(("#3f3427", ("mul", ("z", grime[1], grime[0]), ("noise", s * 0.5, 0.3, 0.6, (1, 1, 1), 1)),
                           0.65))
        # brush marks follow the grain: long flat dabs of lighter and darker paint
        ss = BRUSH["scale"] * 1.6
        dst = _stretch(axis, 0.2)
        d = BRUSH["dabs"]
        layers += [(shade(hexc, 1.42, 0.03), ("hx_cell", ss * 3.2, 0.7, 0.71, dst, seed + i), d * 1.3),
                   (shade(hexc, 0.56, -0.04), ("hx_cell", ss * 3.2, 0.3, 0.29, dst, seed + i), d * 1.4),
                   ("#f2dcb0", ("hx_cell", ss * 5.5, 0.88, 0.89, dst, seed + i + 4), d * 0.8)]
        recipe(m, layers, var=0.12, scale=s * 0.1, streak=st, grain=0.16, grain_scale=s * 2.2, dabs=0,
               stroke_scale=ss)
        out.append(m)
    return out


def iron(name, hexc="#4b4f52", s=30.0, rust=0.5, rough=0.55, metal=0.55, seed=0, grime=None):
    m = K.mat(name, hexc, rough=rough, metal=metal)
    layers = [
        ("#8c5230", ("noise", s, 0.52, 0.68, (1, 1, 1), seed + 1), rust),
        ("#b0703f", ("noise", s * 2.5, 0.6, 0.7, (1, 1, 1), seed + 4), rust * 0.6),
        (shade(hexc, 0.55), ("noise", s * 4, 0.56, 0.7, (1, 1, 1), seed + 2), 0.5),
        (shade(hexc, 1.7), ("nz", 0.65, 1.0), 0.3),
    ]
    if grime:
        layers.append(("#3a2f25", ("z", grime[1], grime[0]), 0.6))
    recipe(m, layers, var=0.12, scale=s * 0.3, grain=0.1, grain_scale=s * 5, dabs=BRUSH["dabs"] * 0.5, strokes=BRUSH["amt"] * 0.6,
           stroke_scale=BRUSH["scale"] * 1.6)
    return m


def steel(name, hexc="#aab0b1", s=60.0, rust=0.25, seed=0, streak=(1, 1, 1)):
    m = K.mat(name, hexc, rough=0.38, metal=0.6)
    recipe(m, [
        ("#7a8286", ("noise", s, 0.48, 0.62, streak, seed + 1), 0.6),
        ("#dfe3e2", ("noise", s * 2, 0.56, 0.68, streak, seed + 3), 0.55),
        ("#8a5a3a", ("noise", s * 0.8, 0.62, 0.72, (1, 1, 1), seed + 6), rust),
        ("#4a4f52", ("noise", s * 5, 0.62, 0.72, (1, 1, 1), seed + 8), 0.35),
    ], var=0.1, scale=s * 0.3, streak=streak, grain=0.08, grain_scale=s * 5, dabs=BRUSH["dabs"] * 0.5, strokes=BRUSH["amt"] * 0.6,
        stroke_scale=BRUSH["scale"] * 1.6)
    return m


def brass(name="brass", s=60.0):
    m = K.mat(name, "#b98b3e", rough=0.4, metal=0.7)
    recipe(m, [("#7b5a26", ("noise", s, 0.5, 0.64, (1, 1, 1), 2), 0.6),
               ("#e3c47a", ("nz", 0.55, 1.0), 0.4),
               ("#6f7f5e", ("noise", s * 2, 0.64, 0.72, (1, 1, 1), 5), 0.4)],
           var=0.1, scale=s * 0.3, grain=0.08, grain_scale=s * 4)
    return m


def stone_mats(name, hexc="#9c968e", n=4, s=10.0, moss=0.5, lichen=0.4, grime=None, seed=0, mirror=False):
    """n tone variants of a painted grey field stone: mottling, cool and warm colour drifts, pale and
    yellow-green lichen blotches, moss on the top surfaces, damp at the base."""
    tints = [(1.0, 0.0), (0.84, -0.02), (1.13, 0.02), (0.93, 0.05), (1.05, -0.03), (0.78, 0.01)]
    nk = "hx_mnoise" if mirror else "noise"
    out = []
    for i in range(n):
        f, w = tints[i % len(tints)]
        c = shade(hexc, f, warm=w)
        m = K.mat(f"{name}{i}", c, rough=0.93)
        layers = [
            (shade(c, 0.7), (nk, s, 0.5, 0.64, (1, 1, 1), seed + i), 0.6),
            (shade(c, 1.24), (nk, s * 2.2, 0.55, 0.68, (1, 1, 2), seed + i + 3), 0.5),
            ("#6d6a7c", (nk, s * 0.45, 0.5, 0.66, (1, 1, 1), seed + i + 21), 0.3),
            ("#a39478", (nk, s * 0.4, 0.52, 0.68, (1, 1, 1), seed + i + 31), 0.3),
            ("#d2cfba", ("mul", (nk, s * 0.7, 0.57, 0.62, (1, 1, 1), seed + 7), (nk, s * 5, 0.38, 0.5, (1, 1, 1), 2)),
             lichen),
            ("#b9ad4c", ("mul", (nk, s * 0.6, 0.6, 0.65, (1, 1, 1), seed + 12), (nk, s * 6, 0.4, 0.5, (1, 1, 1), 4)),
             lichen * 0.9),
            (shade(c, 1.3), ("nz", 0.55, 1.0), 0.4),
        ]
        if moss:
            layers.append(("#75873a", ("mul", ("nz", 0.2, 0.8), (nk, s * 0.5, 0.42, 0.56, (1, 1, 1), seed + 5)),
                           moss))
            layers.append(("#a8a845", ("mul", ("nz", 0.45, 1.0), (nk, s * 1.5, 0.52, 0.64, (1, 1, 1), seed + 6)),
                           moss * 0.8))
        if grime:
            layers.append(("#45443a", ("mul", ("z", grime[1], grime[0]), (nk, s * 0.4, 0.25, 0.6, (1, 1, 1), 1)),
                           0.6))
        recipe(m, layers, var=0.13, scale=s * 0.5, grain=0.1, grain_scale=s * 8, ao=0.75)
        out.append(m)
    return out


def moss_mat(name="moss", s=14.0):
    """Cushion moss: yellow-green on top, deep green underneath, laid on in crisp dabs."""
    m = K.mat(name, "#93982f", rough=1.0)
    recipe(m, [("#5d7426", ("hx_cell", s * 2.2, 0.38, 0.37, (1, 1, 1), 2), 0.75),
               ("#c2b53a", ("hx_cell", s * 2.2, 0.66, 0.67, (1, 1, 1), 2), 0.75),
               ("#dccb52", ("mul", ("nz", 0.5, 1.0), ("hx_cell", s * 3.4, 0.6, 0.61, (1, 1, 1), 8)), 0.7),
               ("#47602a", ("nz", 0.3, -0.3), 0.75)],
           var=0.12, scale=s * 0.5, grain=0.1, grain_scale=s * 9, ao=0.7, lift=0.25, dabs=0.12)
    return m


# ----------------------------------------------------------------------------- geometry helpers
def _basis(d, up=(0, 0, 1)):
    z = Vector(d).normalized()
    x = Vector(up).cross(z)
    if x.length < 1e-4:
        x = Vector((1, 0, 0)).cross(z)
    if x.length < 1e-4:
        x = Vector((0, 1, 0)).cross(z)
    x.normalize()
    y = z.cross(x)
    return Matrix((x, y, z)).transposed().to_4x4()


def bar(name, p0, p1, w, h, material, bevel=0.0, up=(0, 0, 1), seg=1, taper=1.0):
    """Box beam from p0 to p1. h is its thickness toward `up`, w its width across. taper scales the p1 end."""
    p0, p1 = Vector(p0), Vector(p1)
    L = (p1 - p0).length
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Diagonal((w, h, L, 1.0)))
    if taper != 1.0:
        for v in bm.verts:
            if v.co.z > 0:
                v.co.x *= taper
                v.co.y *= taper
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, profile=0.5, affect="EDGES",
                        clamp_overlap=True)
    bm.transform(Matrix.Translation((p0 + p1) / 2) @ _basis(p1 - p0, up))
    ob = K.obj_from_bm(name, bm, material, smooth=bevel > 0)
    if bevel > 0:
        K.set_smooth(ob, True, 40)
    return ob


def rod(name, p0, p1, r, material, r2=None, seg=10, caps=True):
    p0, p1 = Vector(p0), Vector(p1)
    L = (p1 - p0).length
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=caps, segments=seg, radius1=r, radius2=r if r2 is None else r2, depth=L,
                          matrix=Matrix.Translation((p0 + p1) / 2) @ _basis(p1 - p0))
    ob = K.obj_from_bm(name, bm, material, True)
    K.set_smooth(ob, True, 50)
    return ob


def spline(pts, n=6, closed=False):
    """Catmull-Rom through pts (2D or 3D), n samples per span."""
    Q = [Vector(p) for p in pts]
    N = len(Q)
    out = []
    for i in range(N if closed else N - 1):
        p0 = Q[(i - 1) % N] if (closed or i > 0) else Q[0]
        p1, p2 = Q[i], Q[(i + 1) % N]
        p3 = Q[(i + 2) % N] if (closed or i + 2 < N) else Q[-1]
        for k in range(n):
            t = k / n
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t
                              + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3))
    if not closed:
        out.append(Q[-1])
    return out


def sweep(name, pts, r, material, sides=6, caps=True, squash=1.0):
    """Tube along a polyline (parallel-transport frames). r: radius or per-point list."""
    pts = [Vector(p) for p in pts]
    n = len(pts)
    radii = list(r) if isinstance(r, (list, tuple)) else [r] * n
    bm = bmesh.new()
    tans = []
    for i in range(n):
        a = pts[max(i - 1, 0)]
        b = pts[min(i + 1, n - 1)]
        t = b - a
        tans.append(t.normalized() if t.length > 1e-9 else Vector((0, 0, 1)))
    nrm = tans[0].orthogonal().normalized()
    rings = []
    for i in range(n):
        t = tans[i]
        nrm = nrm - t * nrm.dot(t)
        if nrm.length < 1e-6:
            nrm = t.orthogonal()
        nrm.normalize()
        bn = t.cross(nrm)
        rings.append([bm.verts.new(pts[i] + (nrm * math.cos(2 * math.pi * j / sides)
                                             + bn * math.sin(2 * math.pi * j / sides) * squash) * radii[i])
                      for j in range(sides)])
    for i in range(n - 1):
        for j in range(sides):
            bm.faces.new((rings[i][j], rings[i][(j + 1) % sides], rings[i + 1][(j + 1) % sides], rings[i + 1][j]))
    if caps:
        bm.faces.new(list(reversed(rings[0])))
        bm.faces.new(rings[-1])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = K.obj_from_bm(name, bm, material, True)
    K.set_smooth(ob, True, 60)
    return ob


def helix(p0, p1, R, turns, per=8):
    p0, p1 = Vector(p0), Vector(p1)
    M = _basis(p1 - p0)
    L = (p1 - p0).length
    n = int(turns * per)
    return [p0 + (M @ Vector((R * math.cos(2 * math.pi * i / per), R * math.sin(2 * math.pi * i / per),
                              L * i / n))) for i in range(n + 1)]


def extrude_poly(name, pts, z0, z1, material, bevel=0.0, M=None, seg=1, smooth_angle=40):
    """Flat outline in XY (list of (x, y)) extruded from z0 to z1, optionally bevelled, then transformed by M."""
    bm = bmesh.new()
    vs = [bm.verts.new((p[0], p[1], z0)) for p in pts]
    f = bm.faces.new(vs)
    r = bmesh.ops.extrude_face_region(bm, geom=[f])
    bmesh.ops.translate(bm, verts=[g for g in r["geom"] if isinstance(g, bmesh.types.BMVert)],
                        vec=(0, 0, z1 - z0))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bevel > 0:
        horiz = [e for e in bm.edges if abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-9]
        bmesh.ops.bevel(bm, geom=horiz, offset=bevel, segments=seg, profile=0.5, affect="EDGES",
                        clamp_overlap=True)
    if M is not None:
        bm.transform(M)
    ob = K.obj_from_bm(name, bm, material, True)
    K.set_smooth(ob, True, smooth_angle)
    return ob


def xform(objs, M):
    for o in objs:
        o.matrix_world = M @ o.matrix_world
    return objs


def mirror_x(objs, suffix="_m"):
    """Exact mirrored copies (x -> -x) of mesh objects."""
    out = []
    for o in objs:
        bm = bmesh.new()
        bm.from_mesh(o.data)
        bm.transform(Matrix.Diagonal((-1, 1, 1, 1)) @ o.matrix_world)
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
        me = K.D.meshes.new(o.name + suffix)
        bm.to_mesh(me)
        bm.free()
        for s in o.material_slots:
            me.materials.append(s.material)
        out.append(K.link(K.D.objects.new(o.name + suffix, me)))
    return out


def stone(name, size, loc, material, rnd, rot=(0, 0, 0), jit=0.1, bevel=0.22, seg=1):
    """A chunky hand-laid stone: bevelled block with jittered corners."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Diagonal((*size, 1.0)))
    mn = min(size)
    bmesh.ops.bevel(bm, geom=list(bm.edges), offset=mn * bevel, segments=seg, profile=0.5, affect="EDGES",
                    clamp_overlap=True)
    for v in bm.verts:
        v.co += Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1))) * mn * jit
    bm.transform(K.T(loc, rot))
    ob = K.obj_from_bm(name, bm, material, True)
    K.set_smooth(ob, True, 38)
    return ob


def fieldstone(name, size, loc, material, rnd, rot=(0, 0, 0), cuts=2, rnd_k=0.6, lump=0.14, skew=0.14, chops=3):
    """A chunky, rounded, irregular field stone: a subdivided block pulled toward an ellipsoid, then made
    lumpy and lopsided. rnd_k: 0 = block, 1 = ball. cuts=2 gives 108 triangles, cuts=1 gives 48."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=2.0)
    if cuts:
        bmesh.ops.subdivide_edges(bm, edges=list(bm.edges), cuts=cuts, use_grid_fill=True)
    off = Vector((rnd.uniform(0, 60), rnd.uniform(0, 60), rnd.uniform(0, 60)))
    k1, k2, k3 = (rnd.uniform(-skew, skew) for _ in range(3))
    rk = rnd_k * rnd.uniform(0.85, 1.12)
    planes = []
    for _ in range(chops):      # split faces: flat facets where the stone broke
        d = Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-1, 1)))
        if d.length > 0.2:
            planes.append((d.normalized(), rnd.uniform(0.84, 1.0)))
    for v in bm.verts:
        p = v.co.copy()
        q = p.lerp(p.normalized() * 1.12, rk)
        q *= 1.0 + lump * noise.noise(q * 0.9 + off)
        for d, t in planes:
            e = q.dot(d) - t
            if e > 0:
                q -= d * e
        q.z *= 1.0 + k1 * q.x + k3 * q.y
        q.x *= 1.0 + k2 * q.z
        q.y *= 1.0 - k3 * q.x
        v.co = Vector((q.x * size[0] / 2, q.y * size[1] / 2, q.z * size[2] / 2))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.transform(K.T(loc, rot))
    ob = K.obj_from_bm(name, bm, material, True)
    K.set_smooth(ob, True, 32)
    return ob


def moss_clump(name, loc, r, material, rnd, scale=(1.0, 1.0, 0.45), rot_z=0.0):
    """A cushion of moss sitting on (and sunk a little into) whatever is under it."""
    ob = K.ico(name, r, loc=loc, scale=scale, rot=(rnd.uniform(-10, 10), rnd.uniform(-10, 10), rot_z),
               material=material, sub=2)
    K.displace_noise(ob, r * 0.3, 2.6 / r, seed=rnd.randrange(50), octaves=2)
    return ob


def moss_patch(name, loc, r, material, rnd, n=3, along=(1, 0, 0), scale=(1.0, 1.0, 0.45)):
    """A ragged mass of moss: a few overlapping cushions of different sizes strung along `along`."""
    objs = []
    a = Vector(along).normalized()
    p = Vector(loc) - a * r * 0.6 * (n - 1) / 2
    for i in range(n):
        rr = r * rnd.uniform(0.6, 1.1)
        q = p + Vector((rnd.uniform(-1, 1), rnd.uniform(-1, 1), rnd.uniform(-0.3, 0.3))) * r * 0.35
        objs.append(moss_clump(f"{name}_{i}", q, rr, material, rnd, scale=scale, rot_z=rnd.uniform(0, 180)))
        p += a * r * rnd.uniform(0.55, 0.95)
    return objs


def spoked_wheel(name, r, width, rim_mat, tyre_mat, spoke_mats, hub_mat, spokes=8, hub_r=0.045, hub_w=0.11,
                 rim_t=0.045, tyre_t=0.007, spoke_w=0.03, seg=28, round_spokes=False):
    """Wheel in the YZ plane, axle along X, centred on the origin."""
    w2 = width / 2
    objs = [
        K.lathe(name + "_rim", [(r - rim_t, -w2), (r - tyre_t, -w2), (r - tyre_t, w2), (r - rim_t, w2),
                                (r - rim_t, -w2)], seg=seg, material=rim_mat, close=False, rot=(0, 90, 0)),
        K.lathe(name + "_tyre", [(r - tyre_t, -w2 - 0.003), (r, -w2 - 0.003), (r, w2 + 0.003),
                                 (r - tyre_t, w2 + 0.003), (r - tyre_t, -w2 - 0.003)], seg=seg, material=tyre_mat,
                close=False, rot=(0, 90, 0)),
        K.lathe(name + "_hub", [(0.0, -hub_w / 2), (hub_r * 0.62, -hub_w / 2), (hub_r * 0.7, -hub_w * 0.3),
                                (hub_r, -hub_w * 0.22), (hub_r, hub_w * 0.22), (hub_r * 0.7, hub_w * 0.3),
                                (hub_r * 0.62, hub_w / 2), (0.0, hub_w / 2)], seg=14, material=hub_mat,
                rot=(0, 90, 0)),
    ]
    for i in range(spokes):
        a = 2 * math.pi * (i + 0.5) / spokes
        d = Vector((0, math.cos(a), math.sin(a)))
        m = spoke_mats[i % len(spoke_mats)]
        if round_spokes:
            objs.append(rod(f"{name}_sp{i}", d * hub_r * 0.8, d * (r - rim_t * 0.6), spoke_w / 2, m, seg=6))
        else:
            objs.append(bar(f"{name}_sp{i}", d * hub_r * 0.8, d * (r - rim_t * 0.6), spoke_w, spoke_w * 0.75, m,
                            up=(1, 0, 0), taper=0.8))
    return objs


def rot2(p, deg, c=(0.0, 0.0)):
    a = math.radians(deg)
    x, y = p[0] - c[0], p[1] - c[1]
    return (c[0] + x * math.cos(a) - y * math.sin(a), c[1] + x * math.sin(a) + y * math.cos(a))


# ----------------------------------------------------------------------------- watering can
def build_watering_can():
    brush(22, 0.4, 0.2)
    zinc = K.mat("zinc", "#9aa7ad", rough=0.45, metal=0.55)
    recipe(zinc, [
        ("#c3cdd0", ("spots", 55, 0.3, False), 0.35),                                 # galvanising spangle
        ("#7c898f", ("noise", 16, 0.48, 0.6, (1, 1, 0.25), 2), 0.6),                 # drip streaks
        ("#d7dedf", ("noise", 40, 0.58, 0.7, (1, 1, 1), 5), 0.4),
        ("#8a5a38", ("mul", ("z", 0.07, 0.0), ("noise", 30, 0.42, 0.6, (1, 1, 1), 3)), 0.8),   # rust at the foot
        ("#59635f", ("z", 0.03, 0.0), 0.5),
        ("#b9c4c9", ("nz", 0.5, 1.0), 0.35),
    ], var=0.12, scale=8, streak=(1, 1, 0.3), grain=0.1, grain_scale=160)
    zinc_dark = K.mat("zinc_dark", "#6f7b80", rough=0.5, metal=0.55)
    recipe(zinc_dark, [("#8a5a38", ("noise", 45, 0.55, 0.68, (1, 1, 1), 3), 0.5),
                       ("#aab5b8", ("nz", 0.5, 1.0), 0.45)], var=0.12, scale=20, grain=0.1, grain_scale=200)
    br = brass("brass", s=120)
    dark = K.mat("can_inside", "#23282b", rough=0.9)
    recipe(dark, [], var=0.05, lift=0.0)
    R, H = 0.13, 0.27
    body = K.lathe("can_body", [(0, 0), (R * 0.97, 0), (R, 0.012), (R, H - 0.03), (R * 0.97, H - 0.01),
                                (R * 0.55, H + 0.03), (R * 0.42, H + 0.035), (R * 0.42, H + 0.045),
                                (R * 0.36, H + 0.045), (R * 0.36, H + 0.03), (0.0, H + 0.03)],
                   seg=32, material=zinc, scale=(0.82, 1.0, 1.0))
    K.displace_noise(body, 0.0025, 14, seed=4)
    objs = [body]
    objs.append(K.cyl("can_hole", R * 0.36, R * 0.36, 0.002, loc=(0, 0, H + 0.0305), material=dark, seg=24))
    for z in (0.012, 0.13, H - 0.03):
        objs.append(K.torus(f"can_band{z}", R + 0.002, 0.004, loc=(0, 0, z), scale=(0.82, 1, 1), material=zinc_dark,
                            seg=40, rseg=6))
    objs.append(K.torus("can_lip", R * 0.42, 0.006, loc=(0, 0, H + 0.045), material=zinc_dark, seg=32, rseg=6))
    # spout: from low front, sweeping up and forward to a brass rose
    sp = spline([Vector((0, -R * 0.7, 0.045)), Vector((0, -R * 1.5, 0.12)), Vector((0, -R * 2.5, 0.27)),
                 Vector((0, -R * 3.1, 0.36))], 4)
    rr = [0.026 - 0.014 * i / (len(sp) - 1) for i in range(len(sp))]
    objs.append(sweep("can_spout", sp, rr, zinc, sides=12))
    tip = sp[-1]
    d = (sp[-1] - sp[-2]).normalized()
    objs.append(rod("can_rose_neck", tip - d * 0.005, tip + d * 0.04, 0.013, br, r2=0.036, seg=18))
    objs.append(rod("can_rose", tip + d * 0.04, tip + d * 0.05, 0.036, br, r2=0.03, seg=18))
    rose = K.mat("can_rose_face", "#a57c36", rough=0.5, metal=0.5)
    recipe(rose, [("#1e1b16", ("spots", 190, 0.36, False), 1.0)], var=0.05, grain=0.0, lift=0.0)
    objs.append(rod("can_rose_face", tip + d * 0.05, tip + d * 0.053, 0.03, rose, r2=0.022, seg=14))
    # stay between spout and body
    objs.append(bar("can_stay", (0, -R * 0.95, H - 0.05), sp[9] + Vector((0, 0.008, 0)), 0.014, 0.006, zinc_dark,
                    up=(0, 0, 1)))
    # handles: top arch and rear upright (flat strap section)
    top = spline([Vector((0, -R * 0.55, H + 0.015)), Vector((0, -R * 0.25, H + 0.12)),
                  Vector((0, R * 0.45, H + 0.13)), Vector((0, R * 0.93, H - 0.02))], 5)
    objs.append(sweep("can_handle_top", top, 0.011, zinc_dark, sides=8, squash=1.0))
    back = spline([Vector((0, R * 0.9, 0.07)), Vector((0, R * 1.35, 0.11)), Vector((0, R * 1.4, H - 0.06)),
                   Vector((0, R * 0.93, H - 0.025))], 5)
    objs.append(sweep("can_handle_back", back, 0.011, zinc_dark, sides=8))
    return objs


# ----------------------------------------------------------------------------- shears
def build_shears():
    brush(55, 0.4, 0.14)
    st = steel("shear_steel", s=160, rust=0.2)
    ir = iron("shear_iron", "#565a5c", s=140, rust=0.35)
    grip = K.mat("shear_grip", "#d2401f", rough=0.6)
    recipe(grip, [("#7d2a1c", ("noise", 70, 0.5, 0.62, (1, 0.2, 1), 2), 0.6),
                  ("#5d6062", ("noise", 50, 0.6, 0.66, (1, 1, 1), 5), 0.9),          # chipped paint
                  ("#e8866a", ("nz", 0.6, 1.0), 0.4)], var=0.1, scale=30, grain=0.08, grain_scale=400)
    TH = 9.0
    objs = []
    blade = [(-0.012, 0.012), (-0.0135, -0.01), (-0.0115, -0.035), (-0.006, -0.058), (0.003, -0.076),
             (0.0065, -0.07), (0.011, -0.05), (0.014, -0.028), (0.0145, 0.0), (0.011, 0.016), (0.004, 0.03),
             (-0.005, 0.03)]
    hook = [(0.011, 0.012), (0.004, 0.0), (-0.003, -0.012), (-0.005, -0.03), (-0.002, -0.046), (0.005, -0.057),
            (0.004, -0.066), (-0.007, -0.061), (-0.015, -0.045), (-0.018, -0.025), (-0.017, -0.005),
            (-0.012, 0.014), (-0.004, 0.03), (0.005, 0.03)]
    zc = 0.0105
    for nm, outline, sgn, z0, z1, m in (("blade", blade, 1, zc, zc + 0.0028, st), ("hook", hook, -1, zc - 0.0045,
                                                                                    zc, ir)):
        pts = [rot2(p, sgn * TH) for p in spline(outline, 4, closed=True)]
        objs.append(extrude_poly("shear_" + nm, pts, z0, z1, m, bevel=0.0008))
        # handle: crosses to the other side behind the pivot
        hp = [(-sgn * 0.001, 0.024), (-sgn * 0.016, 0.05), (-sgn * 0.027, 0.09), (-sgn * 0.028, 0.13),
              (-sgn * 0.02, 0.168)]
        hp3 = [Vector((*rot2(p, sgn * TH), zc)) for p in spline(hp, 5)]
        n = len(hp3)
        objs.append(sweep(f"shear_arm_{nm}", hp3, [0.0062 + 0.001 * math.sin(math.pi * i / (n - 1))
                                                   for i in range(n)], ir, sides=8))
        g = hp3[4:]
        objs.append(sweep(f"shear_grip_{nm}", g, [0.0086 + 0.0028 * math.sin(math.pi * (i / (len(g) - 1)) ** 0.8)
                                                  for i in range(len(g))], grip, sides=10, squash=1.0))
    # pivot bolt and nut
    objs.append(K.cyl("shear_bolt", 0.0062, 0.0062, 0.0135, loc=(0, 0.004, zc - 0.0065), material=ir, seg=12))
    objs.append(K.cyl("shear_nut", 0.0085, 0.0085, 0.003, loc=(0, 0.004, zc + 0.0028), material=st, seg=6))
    # spring between the arms
    a = Vector((*rot2((-0.0145, 0.048), TH), zc))
    b = Vector((*rot2((0.0145, 0.048), -TH), zc))
    objs.append(sweep("shear_spring", helix(a, b, 0.0046, 9, per=8), 0.001, st, sides=5))
    edge = [rot2(p, TH) for p in spline(blade[:5], 4)]
    objs.append(sweep("shear_edge", [Vector((p[0] + 0.0012, p[1], zc + 0.0029)) for p in edge[2:-1]], 0.0011, K.mat("shear_edge", "#e4e8e8", rough=0.3, metal=0.6), sides=4))
    # catch loop at the end of one arm
    e = Vector((*rot2((0.02, 0.168), -TH), zc))
    objs.append(K.torus("shear_catch", 0.011, 0.0014, loc=e + Vector((-0.008, 0.006, 0)), rot=(0, 0, 0), material=st,
                        seg=16, rseg=5))
    return objs


# ----------------------------------------------------------------------------- pruning saw
def build_pruning_saw():
    brush(30, 0.4, 0.2)
    st = steel("saw_steel", s=120, rust=0.3, streak=(1, 0.2, 1))
    wd = wood("saw_wood", "#8a5a34", axis="y", n=1, s=110, wear=0.45)[0]
    br = brass("saw_brass", s=200)
    L = 0.36
    back, teeth = [], []
    N = 30
    for i in range(N + 1):
        t = i / N
        c = Vector((0.07 * t * t, -L * t))
        tan = Vector((0.14 * t, -L)).normalized()
        nrm = Vector((-tan.y, tan.x))          # points to -x (the back of the blade)
        w = 0.027 - 0.021 * t
        back.append(c + nrm * w)
        teeth.append(c - nrm * w)
        if i < N:
            t2 = (i + 0.3) / N
            c2 = Vector((0.07 * t2 * t2, -L * t2))
            teeth.append(c2 - nrm * (w + 0.0065))
    back = [Vector((back[0].x, 0.05))] + back
    teeth = [Vector((teeth[0].x, 0.05))] + teeth
    outline = back + [Vector((0.07 + 0.002, -L - 0.004))] + list(reversed(teeth))
    objs = [extrude_poly("saw_blade", outline, 0.0125, 0.0145, st, smooth_angle=20)]
    hp = [(-0.027, -0.04), (-0.031, 0.0), (-0.031, 0.05), (-0.024, 0.1), (-0.004, 0.135), (0.026, 0.152),
          (0.052, 0.148), (0.06, 0.128), (0.047, 0.112), (0.029, 0.113), (0.015, 0.096), (0.012, 0.06),
          (0.021, 0.03), (0.029, 0.0), (0.026, -0.04), (0.0, -0.047)]
    objs.append(extrude_poly("saw_handle", spline(hp, 4, closed=True), 0.0, 0.027, wd, bevel=0.007, seg=2))
    objs.append(K.torus("saw_ring", 0.011, 0.0018, loc=(0.058, 0.16, 0.0135), material=br, seg=14, rseg=5))
    objs.append(K.cyl("saw_ringpin", 0.003, 0.003, 0.028, loc=(0.05, 0.14, -0.0005), material=br, seg=8))
    for i, (x, y) in enumerate(((-0.003, -0.012), (-0.006, 0.045))):
        objs.append(K.cyl(f"saw_rivet{i}", 0.0055, 0.0055, 0.0285, loc=(x, y, -0.0007), material=br, seg=10))
    return objs


# ----------------------------------------------------------------------------- spade
def build_spade():
    brush(18, 0.4, 0.2)
    st = steel("spade_steel", "#8f979a", s=50, rust=0.45, streak=(1, 1, 0.3))
    recipe_extra = paint.RECIPES[st.name]["layers"]
    recipe_extra.append(("#5a4632", ("mul", ("z", 0.16, 0.0), ("noise", 25, 0.35, 0.6, (1, 1, 1), 4)), 0.85))  # soil
    recipe_extra.append(("#d5dadb", ("z", 0.035, 0.0), 0.5))                                                  # worn edge
    wd = wood("spade_wood", "#b08a58", axis="z", n=1, s=110, wear=0.2)[0]
    paint.RECIPES[wd.name]["layers"].append(("#6e5335", ("mul", ("z", 0.6, 0.45), ("noise", 20, 0.3, 0.6)), 0.5))
    paint.RECIPES[wd.name]["layers"].append(("#7a5a3a", ("z", 0.9, 1.04), 0.35))     # hand-darkened grip
    ir = iron("spade_iron", s=80, rust=0.4)
    W, H, yb = 0.2, 0.3, 0.02
    bm = bmesh.new()
    nx, nz = 10, 8
    grid = []
    for j in range(nz + 1):
        v = j / nz
        row = []
        for i in range(nx + 1):
            u = (i / nx) * 2 - 1
            x = u * W / 2 * (0.84 + 0.16 * v)
            zb = 0.045 * u * u
            z = zb + v * (H - zb)
            y = yb * (1 - u * u) * (0.35 + 0.65 * v)
            row.append(bm.verts.new((x, y, z)))
        grid.append(row)
    for j in range(nz):
        for i in range(nx):
            bm.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
    blade = K.obj_from_bm("spade_blade", bm, st, True)
    md = blade.modifiers.new("s", "SOLIDIFY")
    md.thickness = 0.005
    md.offset = 0.0
    blade = K.apply_mods(blade)
    K.set_smooth(blade, True, 50)
    objs = [blade]
    for sx in (1, -1):   # turned treads
        objs.append(K.box(f"spade_tread{sx}", (0.072, 0.016, 0.006), loc=(sx * 0.062, 0.011, H + 0.001),
                          rot=(0, 0, -sx * 12), material=st, bevel=0.002))
    objs.append(K.lathe("spade_socket", [(0.004, 0.12), (0.016, 0.2), (0.0225, 0.3), (0.0225, 0.44),
                                         (0.019, 0.44)], seg=14, material=st, loc=(0, yb, 0), scale=(1, 0.9, 1)))
    objs.append(bar("spade_rib", (0, yb + 0.004, 0.06), (0, yb + 0.004, 0.2), 0.016, 0.008, st, bevel=0.003, up=(0, 1, 0)))
    for i, z in enumerate((0.36, 0.41)):
        objs.append(K.cyl(f"spade_rivet{i}", 0.005, 0.005, 0.05, loc=(0, yb + 0.025, z), rot=(90, 0, 0),
                          material=ir, seg=8))
    objs.append(rod("spade_shaft", (0, yb, 0.4), (0, yb, 0.9), 0.0195, wd, r2=0.0185, seg=12))
    # split wooden D grip
    for sx in (1, -1):
        pts = spline([Vector((0, yb, 0.86)), Vector((sx * 0.022, yb, 0.92)), Vector((sx * 0.052, yb, 0.975)),
                      Vector((sx * 0.056, yb, 1.03))], 4)
        objs.append(sweep(f"spade_fork{sx}", pts, [0.016, 0.0145, 0.013, 0.013] * 3 + [0.013], wd, sides=8))
    objs.append(rod("spade_grip", (-0.072, yb, 1.03), (0.072, yb, 1.03), 0.0165, wd, seg=12))
    objs.append(K.cyl("spade_band", 0.0215, 0.0215, 0.025, loc=(0, yb, 0.86), material=ir, seg=14))
    for sx in (1, -1):
        objs.append(K.cyl(f"spade_pin{sx}", 0.0185, 0.0185, 0.006, loc=(sx * 0.056, yb, 1.03), rot=(0, sx * 90, 0),
                          material=ir, seg=10))
    return objs


# ----------------------------------------------------------------------------- grafting knife
def build_grafting_knife():
    brush(45, 0.4, 0.2)
    st = steel("knife_steel", s=220, rust=0.15, streak=(1, 0.25, 1))
    wd = wood("knife_wood", "#6a4226", axis="y", n=1, s=260, wear=0.5)[0]
    br = brass("knife_brass", s=300)
    hp = [(-0.0095, 0.0), (-0.0115, 0.03), (-0.0125, 0.07), (-0.0145, 0.1), (-0.009, 0.115), (0.004, 0.115),
          (0.0105, 0.102), (0.0095, 0.07), (0.0085, 0.03), (0.0085, 0.0), (0.0, -0.007)]
    hs = spline(hp, 4, closed=True)
    cen = Vector((-0.001, 0.055))
    objs = []
    # two wooden scales with brass liners and a dark blade slot between
    for nm, z0, z1 in (("a", 0.0, 0.0055), ("b", 0.0095, 0.015)):
        objs.append(extrude_poly("knife_scale" + nm, hs, z0, z1, wd, bevel=0.0022, seg=2))
    liner = [cen + (p - cen) * 1.03 for p in hs]
    objs.append(extrude_poly("knife_liner", liner, 0.0048, 0.0102, br))
    # brass bolsters at the pivot and a butt cap
    bol = [p for p in spline(hp, 6, closed=True)]
    front = [cen + (p - cen) * 1.05 for p in bol if p.y < 0.02]
    front.sort(key=lambda p: math.atan2(p.y - 0.008, p.x))
    objs.append(extrude_poly("knife_bolster", front, -0.0006, 0.0156, br, bevel=0.0018))
    butt = [cen + (p - cen) * 1.05 for p in bol if p.y > 0.098]
    butt.sort(key=lambda p: math.atan2(p.y - 0.106, p.x))
    objs.append(extrude_poly("knife_butt", butt, -0.0006, 0.0156, br, bevel=0.0018))
    for i, y in enumerate((0.036, 0.062, 0.088)):
        objs.append(K.cyl(f"knife_pin{i}", 0.0022, 0.0022, 0.0158, loc=(-0.0015, y, -0.0004), material=br, seg=8))
    objs.append(K.cyl("knife_pivot", 0.0035, 0.0035, 0.0166, loc=(-0.0005, 0.005, -0.0008), material=st, seg=10))
    # hooked (hawkbill) blade, open
    bp = [(-0.0085, 0.008), (-0.0098, -0.02), (-0.0095, -0.045), (-0.005, -0.066), (0.006, -0.082),
          (0.02, -0.087), (0.031, -0.079), (0.02, -0.074), (0.011, -0.064), (0.0055, -0.048), (0.004, -0.028),
          (0.0055, -0.012), (0.0065, 0.008)]
    bs = spline(bp[:7], 4) + spline(bp[7:], 4)
    blade = extrude_poly("knife_blade", bs, 0.0062, 0.0088, st, bevel=0.0006)
    objs.append(blade)
    dk = K.mat("knife_nick", "#3a3f42", rough=0.6, metal=0.4)
    objs.append(bar("knife_nick", (-0.0062, -0.02, 0.0088), (-0.0058, -0.044, 0.0088), 0.0016, 0.0006, dk))
    eg = K.mat("knife_edge", "#e6eaea", rough=0.3, metal=0.6)
    objs.append(sweep("knife_edge", [Vector((q[0] - 0.0009, q[1], 0.0075)) for q in spline(bp[7:12], 4)], 0.0015, eg, sides=4))
    return objs


# ----------------------------------------------------------------------------- wheelbarrow
def build_wheelbarrow():
    brush(10, 0.4, 0.22)
    wz = wood("barrow_wood", "#8d6a45", axis="y", n=3, s=34, weather=0.35, wear=0.35)
    wv = wood("barrow_wood", "#84633f", axis="z", n=2, s=34, weather=0.3)
    wx = wood("barrow_wood", "#8d6a45", axis="x", n=2, s=34, weather=0.35)
    for m in wz + wv + wx:
        paint.RECIPES[m.name]["layers"].append(("#4a3a2a", ("mul", ("z", 0.2, 0.0), ("noise", 14, 0.35, 0.6)), 0.6))
        paint.RECIPES[m.name]["layers"].append(("#4b3a28", ("mul", ("mul", ("nz", 0.3, 0.9), ("ax", 0.3, 0.2)),
                                                           ("mul", ("z", 0.36, 0.42), ("noise", 9, 0.4, 0.58))), 0.8))
    ir = iron("barrow_iron", s=40, rust=0.55)
    rnd = random.Random(3)
    objs = []
    A = lambda sx: Vector((sx * 0.105, -0.76, 0.215))
    B = lambda sx: Vector((sx * 0.3, 0.84, 0.6))
    for sx in (1, -1):
        d = (B(sx) - A(sx)).normalized()
        objs.append(bar(f"barrow_shaft{sx}", A(sx) - d * 0.07, B(sx), 0.045, 0.058, wz[0 if sx > 0 else 2],
                        bevel=0.006))
        g = spline([B(sx) - d * 0.01, B(sx) + d * 0.07, B(sx) + d * 0.16 + Vector((0, 0, -0.012))], 4)
        objs.append(sweep(f"barrow_grip{sx}", g, [0.021, 0.02, 0.019, 0.02, 0.021, 0.022, 0.022, 0.021, 0.017], wz[1],
                          sides=10))
    slope = math.degrees(math.atan2(0.385, 1.6))
    # tray, built flat then tilted onto the shafts
    tray = []
    for i, x in enumerate((-0.203, -0.068, 0.068, 0.203)):
        tray.append(K.box(f"barrow_floor{i}", (0.132, 0.72 + rnd.uniform(-0.01, 0.01), 0.022), loc=(x, 0, 0.011),
                          material=wz[i % 3], bevel=0.004))
    fl = math.radians(15)
    for sx in (1, -1):
        for k, zc in enumerate((0.066, 0.2)):
            tray.append(K.box(f"barrow_side{sx}{k}", (0.022, 0.75 - k * 0.0, 0.128),
                              loc=(sx * (0.272 + zc * math.sin(fl)), 0.0, 0.022 + zc * math.cos(fl)),
                              rot=(0, sx * 15, 0), material=wz[(k + (sx > 0)) % 3], bevel=0.004))
        for y in (-0.22, 0.22):     # outside cleats holding the side boards
            zc = 0.12
            tray.append(K.box(f"barrow_cleat{sx}{y}", (0.026, 0.045, 0.29),
                              loc=(sx * (0.297 + zc * math.sin(fl)), y, 0.0 + zc * math.cos(fl)),
                              rot=(0, sx * 15, 0), material=wv[0], bevel=0.004))
    head = [(-0.3, 0.0), (0.3, 0.0), (0.385, 0.36), (0.2, 0.385), (-0.2, 0.385), (-0.385, 0.36)]
    tray.append(extrude_poly("barrow_head", head, 0.0, 0.024, wx[0], bevel=0.004, M=K.T((0, -0.352, 0.0), (115, 0, 0))))
    tray.append(extrude_poly("barrow_headbat", [(-0.33, 0.24), (0.33, 0.24), (0.345, 0.3), (-0.345, 0.3)], -0.02,
                             0.0, wx[1], bevel=0.003, M=K.T((0, -0.352, 0.0), (115, 0, 0))))
    tray.append(K.box("barrow_tail", (0.585, 0.022, 0.09), loc=(0, 0.365, 0.066), material=wx[1], bevel=0.004))
    for y in (-0.25, 0.25):
        tray.append(K.box(f"barrow_bearer{y}", (0.6, 0.05, 0.03), loc=(0, y, -0.016), material=wx[1], bevel=0.004))
    xform(tray, K.T((0, -0.03, 0.455), (slope, 0, 0)))
    objs += tray
    # legs with braces and a stretcher
    for sx in (1, -1):
        top = Vector((sx * 0.245, 0.33, 0.5))
        foot = Vector((sx * 0.27, 0.4, 0.0))
        objs.append(bar(f"barrow_leg{sx}", top, foot, 0.045, 0.05, wv[1 if sx > 0 else 0], bevel=0.005, up=(0, 1, 0)))
        objs.append(bar(f"barrow_brace{sx}", foot.lerp(top, 0.3), Vector((sx * 0.2, 0.02, 0.4)), 0.03, 0.035, wz[1],
                        bevel=0.004))
        objs.append(K.box(f"barrow_shoe{sx}", (0.055, 0.07, 0.012), loc=foot + Vector((0, 0, 0.006)), material=ir,
                          bevel=0.003))
    objs.append(bar("barrow_stretch", (-0.262, 0.385, 0.12), (0.262, 0.385, 0.12), 0.035, 0.035, wx[0], bevel=0.004))
    # wheel
    wc = Vector((0, -0.76, 0.215))
    wheel = spoked_wheel("barrow_wheel", 0.215, 0.05, wv[0], ir, wz[:2], wv[1], spokes=6, hub_r=0.05, hub_w=0.12)
    for sx in (1, -1):
        wheel.append(K.torus(f"barrow_hubband{sx}", 0.036, 0.006, loc=(sx * 0.05, 0, 0), rot=(0, 90, 0), material=ir,
                             seg=12, rseg=5))
    xform(wheel, Matrix.Translation(wc))
    objs += wheel
    objs.append(rod("barrow_axle", wc + Vector((-0.145, 0, 0)), wc + Vector((0.145, 0, 0)), 0.012, ir, seg=8))
    for sx in (1, -1):
        objs.append(K.box(f"barrow_axplate{sx}", (0.008, 0.11, 0.07), loc=wc + Vector((sx * 0.132, 0.01, 0.004)),
                          rot=(slope, 0, 0), material=ir, bevel=0.002))
    return objs


# ----------------------------------------------------------------------------- bird net
def _path_at(path, s):
    acc = 0.0
    for a, b in zip(path, path[1:]):
        L = (Vector(b) - Vector(a)).length
        if s <= acc + L:
            t = (s - acc) / L
            return Vector(a).lerp(Vector(b), t), (Vector(b) - Vector(a)).normalized()
        acc += L
    return Vector(path[-1]), (Vector(path[-1]) - Vector(path[-2])).normalized()


def net_mesh(name, path, width, cell, material, thick=0.005, fold=0.06, waves=5.5, top_s=0.0, seed=0,
             gather=0.0):
    """Diamond-mesh netting draped along a (y, z) path: a real lattice of cords (wireframe of diamonds)."""
    rnd = random.Random(seed)
    total = sum((Vector(b) - Vector(a)).length for a, b in zip(path, path[1:]))
    J = int(total / (cell / 2))
    I = int(width / (cell / 2))
    bm = bmesh.new()
    V = {}
    ph = rnd.uniform(0, 6)
    for j in range(J + 1):
        s = total * j / J
        p, tan = _path_at(path, s)
        nrm = Vector((-tan.y, tan.x))
        dist = abs(s - top_s)
        amp = fold * min(1.0, dist / 0.7)
        for i in range(I + 1):
            if (i + j) % 2:
                continue
            u = i / I - 0.5
            x = u * width * (1.0 - gather * min(1.0, dist / 0.9))
            off = amp * math.sin(u * waves * 2 * math.pi + ph + 0.8 * math.sin(s * 3))
            off += amp * 0.35 * math.sin(u * waves * 4.7 * math.pi + s * 5)
            q = p + nrm * off
            V[(i, j)] = bm.verts.new((x + rnd.uniform(-1, 1) * cell * 0.06, q.x, max(q.y, thick * 0.6)))
    for (i, j) in list(V):
        ks = [(i, j), (i + 1, j + 1), (i, j + 2), (i - 1, j + 1)]
        if all(k in V for k in ks):
            bm.faces.new([V[k] for k in ks])
    ob = K.obj_from_bm(name, bm, material, True)
    md = ob.modifiers.new("w", "WIREFRAME")
    md.thickness = thick
    md.use_replace = True
    md.use_boundary = True
    md.use_even_offset = False
    ob = K.apply_mods(ob)
    K.set_smooth(ob, True, 60)
    return ob


def build_bird_net():
    brush(10, 0.4, 0.2)
    wv = wood("net_wood", "#94744d", axis="z", n=2, s=40, weather=0.4, grime=(0.0, 0.25))
    wx = wood("net_wood", "#9a7a52", axis="x", n=1, s=40, weather=0.4)
    wy = wood("net_wood", "#8c6c46", axis="y", n=1, s=40, weather=0.4, grime=(0.0, 0.1))
    cord = K.mat("net_cord", "#4d5a3e", rough=0.95)
    recipe(cord, [("#2f3a2a", ("noise", 9, 0.45, 0.6, (1, 1, 1), 2), 0.7),
                  ("#8a8a5c", ("noise", 30, 0.55, 0.68, (1, 1, 1), 4), 0.55),
                  ("#6b5a3a", ("z", 0.12, 0.0), 0.5)], var=0.15, scale=6, grain=0.12, grain_scale=120, ao=0.3)
    twine = K.mat("net_twine", "#cdb27c", rough=0.95)
    recipe(twine, [("#9a7f4e", ("noise", 60, 0.5, 0.6), 0.6)], var=0.1)
    st = stone_mats("net_stone", "#9b9484", n=2, s=14, moss=0.4)
    rnd = random.Random(5)
    objs = []
    Hb = 1.42
    for sx in (1, -1):
        x = sx * 0.86
        objs.append(bar(f"net_post{sx}", (x, 0, 0.0), (x, 0, Hb + 0.07), 0.06, 0.06, wv[0 if sx > 0 else 1],
                        bevel=0.006, up=(0, 1, 0)))
        objs.append(bar(f"net_foot{sx}", (x, -0.4, 0.03), (x, 0.4, 0.03), 0.07, 0.06, wy[0], bevel=0.006))
        for sy in (1, -1):
            objs.append(bar(f"net_brace{sx}{sy}", (x + sx * 0.0, sy * 0.33, 0.06), (x, sy * 0.03, 0.55), 0.03, 0.045,
                            wv[1 if sx > 0 else 0], bevel=0.004, up=(0, sy, 0)))
        # forked top holding the bar
        for sy in (1, -1):
            objs.append(K.box(f"net_cheek{sx}{sy}", (0.062, 0.018, 0.11), loc=(x, sy * 0.039, Hb + 0.03),
                              material=wv[1], bevel=0.003))
    objs.append(rod("net_bar", (-0.98, 0, Hb), (0.98, 0, Hb), 0.027, wx[0], r2=0.024, seg=10))
    path = [(0.3, 0.42), (0.2, 0.75), (0.05, Hb - 0.02), (0.02, Hb + 0.03), (-0.02, Hb + 0.03), (-0.055, Hb - 0.02),
            (-0.2, 0.55), (-0.3, 0.12), (-0.4, 0.02), (-0.72, 0.012)]
    top_s = sum((Vector(b) - Vector(a)).length for a, b in zip(path[:4], path[1:4]))
    objs.append(net_mesh("net_net", path, 1.5, 0.105, cord, thick=0.0075, fold=0.06, top_s=top_s, seed=2,
                         gather=0.06))
    # twine lashings on the bar and stones weighing the hem
    for i, x in enumerate((-0.7, -0.35, 0.0, 0.35, 0.7)):
        objs.append(K.torus(f"net_tie{i}", 0.03, 0.005, loc=(x, 0, Hb), rot=(0, 90, 0), material=twine, seg=12,
                            rseg=5))
    for i, (x, y, s) in enumerate(((-0.5, -0.66, 0.11), (0.1, -0.7, 0.14), (0.58, -0.63, 0.1))):
        objs.append(stone(f"net_stone{i}", (s * 1.4, s, s * 0.7), (x, y, s * 0.36), st[i % 2], rnd,
                          rot=(rnd.uniform(-8, 8), 0, rnd.uniform(0, 90)), jit=0.14, seg=2))
    return objs


# ----------------------------------------------------------------------------- tripod ladder
def build_ladder():
    brush(9, 0.4, 0.22)
    wv = wood("ladder_wood", "#a88a5e", axis="z", n=3, s=40, weather=0.45, grime=(0.0, 0.3))
    wx = wood("ladder_wood", "#b0915f", axis="x", n=3, s=40, weather=0.35, wear=0.5)
    ir = iron("ladder_iron", s=50, rust=0.5)
    rope = K.mat("ladder_rope", "#c9ad76", rough=0.95)
    recipe(rope, [("#8f7748", ("noise", 80, 0.5, 0.6, (1, 1, 1), 1), 0.6)], var=0.1)
    rnd = random.Random(8)
    objs = []
    Hh = 2.4
    base = lambda sx: Vector((sx * 0.56, -0.5, 0.0))
    top = lambda sx: Vector((sx * 0.115, 0.1, Hh))
    for sx in (1, -1):
        objs.append(bar(f"ladder_rail{sx}", base(sx), top(sx), 0.046, 0.088, wv[0 if sx > 0 else 1], bevel=0.006,
                        up=(0, 1, 0)))
    n = 8
    for i in range(n):
        t = 0.105 + 0.8 * i / (n - 1)
        a = base(-1).lerp(top(-1), t)
        b = base(1).lerp(top(1), t)
        ex = Vector((0.035, 0, 0))
        objs.append(bar(f"ladder_rung{i}", a - ex, b + ex, 0.09, 0.032, wx[i % 3], bevel=0.005,
                        up=(0, 0.25, 1)))
    # head block, hinge and the single back leg
    hb = (top(1) + top(-1)) / 2
    objs.append(K.box("ladder_head", (0.31, 0.11, 0.05), loc=hb + Vector((0, 0.0, 0.0)), rot=(-14, 0, 0),
                      material=wx[1], bevel=0.008))
    piv = hb + Vector((0, 0.075, -0.07))
    foot = Vector((0, 1.22, 0.0))
    d = (foot - piv).normalized()
    objs.append(rod("ladder_pole", piv - d * 0.05, foot, 0.031, wv[2], r2=0.036, seg=10))
    objs.append(rod("ladder_pin", piv + Vector((-0.16, 0, 0)), piv + Vector((0.16, 0, 0)), 0.009, ir, seg=8))
    for sx in (1, -1):
        objs.append(K.box(f"ladder_strap{sx}", (0.008, 0.13, 0.05), loc=piv + Vector((sx * 0.1, -0.035, 0.03)),
                          rot=(-25, 0, 0), material=ir, bevel=0.002))
    objs.append(K.torus("ladder_ferrule", 0.034, 0.006, loc=foot.lerp(piv, 0.02), rot=(-math.degrees(math.atan2(
        d.y, -d.z)), 0, 0), material=ir, seg=12, rseg=5))
    # rope that limits the spread
    a = base(-1).lerp(top(-1), 0.105 + 0.8 * 3 / 7) * 0.5 + base(1).lerp(top(1), 0.105 + 0.8 * 3 / 7) * 0.5
    b = piv.lerp(foot, 0.5)
    mid = (a + b) / 2 + Vector((0, 0, -0.16))
    objs.append(sweep("ladder_rope", spline([a + Vector((0, 0, -0.02)), mid, b], 6), 0.009, rope, sides=6))
    objs.append(K.torus("ladder_knot", 0.036, 0.009, loc=b, rot=(-math.degrees(math.atan2(d.y, -d.z)), 0, 0),
                        material=rope, seg=10, rseg=5))
    return objs


# ----------------------------------------------------------------------------- lantern
def build_lantern():
    brush(26, 0.4, 0.2)
    tin = iron("lantern_tin", "#3f4344", s=90, rust=0.4, rough=0.6, metal=0.4)
    br = brass("lantern_brass", s=110)
    glass = K.mat("lantern_glass", "#cfe0d8", rough=0.12)
    recipe(glass, [("#f7dfa0", ("sphere", (0, 0, 0.115), 0.035, 0.075), 0.9),
                   ("#fff3cf", ("sphere", (0, 0, 0.12), 0.012, 0.04), 0.8),
                   ("#9fb5b0", ("noise", 30, 0.55, 0.7, (1, 1, 0.3), 2), 0.35),
                   ("#6d7a74", ("z", 0.07, 0.04), 0.4)], var=0.05, grain=0.03, ao=0.25, lift=0.05)
    wax = K.mat("lantern_wax", P["cream"], rough=0.6)
    recipe(wax, [("#e0c48e", ("z", 0.05, 0.11), 0.3)], var=0.05)
    flame = K.mat("lantern_flame", "#ffd27a", rough=0.5, emit="#ffb347", emit_strength=6.0)
    recipe(flame, [("#fff6d8", ("z", 0.135, 0.115), 0.9)], var=0.0, grain=0.0, ao=0.0, lift=0.0)
    objs = []
    S = 0.062   # half size at the posts
    objs.append(K.box("lantern_base", (0.156, 0.156, 0.016), loc=(0, 0, 0.008), material=tin, bevel=0.004))
    objs.append(K.box("lantern_plinth", (0.138, 0.138, 0.022), loc=(0, 0, 0.027), material=tin, bevel=0.003))
    Z0, Z1 = 0.036, 0.2
    for sx in (1, -1):
        for sy in (1, -1):
            objs.append(K.sphere(f"lantern_foot{sx}{sy}", 0.012, loc=(sx * 0.062, sy * 0.062, -0.004), scale=(1, 1, 0.8),
                                 material=br, seg=8, rings=5))
    paint.RECIPES[tin.name]["layers"].append(("#141414", ("z", 0.262, 0.29), 0.8))      # soot round the vent
    paint.RECIPES[br.name]["layers"].append(("#2a2018", ("mul", ("z", 0.24, 0.27), ("noise", 60, 0.4, 0.6)), 0.7))
    for sx in (1, -1):
        for sy in (1, -1):
            objs.append(K.box(f"lantern_post{sx}{sy}", (0.011, 0.011, Z1 - Z0), loc=(sx * S, sy * S, (Z0 + Z1) / 2),
                              material=tin, bevel=0.0015))
    objs.append(K.box("lantern_head", (0.142, 0.142, 0.014), loc=(0, 0, Z1 + 0.005), material=tin, bevel=0.003))
    roof = K.cyl("lantern_roof", 0.112, 0.036, 0.05, loc=(0, 0, Z1 + 0.012), rot=(0, 0, 45), material=br, seg=4,
                 smooth=False)
    objs.append(roof)
    objs.append(K.cyl("lantern_vent", 0.03, 0.03, 0.024, loc=(0, 0, Z1 + 0.06), material=tin, seg=14))
    objs.append(K.cyl("lantern_cap", 0.042, 0.012, 0.02, loc=(0, 0, Z1 + 0.082), material=br, seg=14))
    objs.append(K.torus("lantern_eye", 0.01, 0.003, loc=(0, 0, Z1 + 0.108), rot=(90, 0, 0), material=tin, seg=12,
                        rseg=5))
    objs.append(K.torus("lantern_ring", 0.03, 0.003, loc=(0, 0.004, Z1 + 0.142), rot=(90, 0, 12), material=tin,
                        seg=22, rseg=6))
    # glass: back and sides fixed, with a tin glazing bar across each
    pw, phh = 2 * S - 0.009, Z1 - Z0
    for nm, loc, rz in (("b", (0, S, 0), 0), ("l", (-S, 0, 0), 90), ("r", (S, 0, 0), 90)):
        objs.append(K.box("lantern_pane" + nm, (pw, 0.003, phh), loc=(loc[0], loc[1], (Z0 + Z1) / 2), rot=(0, 0, rz),
                          material=glass))
        objs.append(K.box("lantern_bar" + nm, (pw, 0.006, 0.006), loc=(loc[0], loc[1], (Z0 + Z1) / 2 + 0.02),
                          rot=(0, 0, rz), material=tin))
    # front door, swung open on the left post
    door = [K.box("lantern_door_glass", (pw - 0.012, 0.003, phh - 0.014), loc=(pw / 2, 0, 0), material=glass)]
    for nm, size, loc in (("t", (pw, 0.007, 0.008), (pw / 2, 0, phh / 2 - 0.004)),
                          ("bt", (pw, 0.007, 0.008), (pw / 2, 0, -phh / 2 + 0.004)),
                          ("h", (0.008, 0.007, phh), (0.004, 0, 0)), ("o", (0.008, 0.007, phh), (pw - 0.004, 0, 0))):
        door.append(K.box("lantern_door_" + nm, size, loc=loc, material=tin, bevel=0.001))
    door.append(K.sphere("lantern_knob", 0.006, loc=(pw - 0.006, -0.008, 0.0), material=br, seg=8, rings=6))
    xform(door, K.T((-S + 0.004, -S - 0.004, (Z0 + Z1) / 2), (0, 0, -118)))
    objs += door
    # candle in a brass cup, flame
    objs.append(K.lathe("lantern_cup", [(0.0, 0.0), (0.03, 0.0), (0.032, 0.006), (0.02, 0.01), (0.019, 0.022),
                                        (0.0, 0.022)], seg=14, loc=(0, 0, Z0 + 0.002), material=br))
    objs.append(K.lathe("lantern_candle", [(0.0, 0.0), (0.014, 0.0), (0.014, 0.05), (0.0155, 0.056), (0.012, 0.06),
                                           (0.004, 0.058), (0.0, 0.058)], seg=12, loc=(0, 0, Z0 + 0.012),
                        material=wax))
    objs.append(K.cyl("lantern_wick", 0.0012, 0.001, 0.01, loc=(0, 0, Z0 + 0.068), material=tin, seg=5))
    objs.append(K.lathe("lantern_flame", [(0.0, 0.0), (0.0055, 0.004), (0.0075, 0.011), (0.0055, 0.021),
                                          (0.002, 0.031), (0.0, 0.037)], seg=10, loc=(0, 0, Z0 + 0.074),
                        material=flame))
    return objs


MODELS = {
    "watering_can": dict(build=build_watering_can, group="tools", note="Galvanised can with a brass rose.",
                         cam=dict(view=(1.4, -1.0, 0.55))),
    "shears": dict(build=build_shears, group="tools", note="Hand pruning shears, forged, red painted grips.",
                   cam=dict(view=(0.55, -0.75, 1.25))),
    "pruning_saw": dict(build=build_pruning_saw, group="tools", note="Curved pruning saw, wooden pistol handle.",
                        cam=dict(view=(0.7, -0.5, 1.3))),
    "spade": dict(build=build_spade, group="tools", note="Spade with a split wooden D grip.",
                  cam=dict(view=(0.9, -1.4, 0.45))),
    "grafting_knife": dict(build=build_grafting_knife, group="tools",
                           note="Folding grafting knife, hooked blade, brass bolsters.",
                           cam=dict(view=(0.6, -0.6, 1.3))),
    "wheelbarrow": dict(build=build_wheelbarrow, group="tools", note="Wooden barrow with an iron-tyred wheel.",
                        cam=dict(view=(1.3, -1.1, 0.6))),
    "bird_net": dict(build=build_bird_net, group="tools", note="Tarred bird netting hung on a pole rack.",
                     cam=dict(view=(0.9, -1.4, 0.5))),
    "ladder": dict(build=build_ladder, group="tools", note="Three-legged orchard tripod ladder.",
                   cam=dict(view=(1.3, -1.0, 0.45))),
    "lantern": dict(build=build_lantern, group="tools", note="Hand lantern, door open on the candle.",
                    cam=dict(view=(0.75, -1.4, 0.5))),
}
