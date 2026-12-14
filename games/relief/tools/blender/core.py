"""Core of the RELIEF art pipeline: geometry helpers, procedural PBR materials,
texture baking to one atlas per asset, and glTF export.

Runs inside Blender (``blender -b -P tools/relief_art/build.py -- ...``) or with
the ``bpy`` module from PyPI (``python tools/relief_art/build.py ...``).

Conventions (shared with the engine and the game code):
  * 1 unit = 1 metre, exported +Y up (Blender +Z up becomes glTF +Y up).
  * Origin at the floor contact point, centred on the footprint.
  * Front faces Blender +Y, which the exporter turns into glTF -Z (the
    engine's forward). +X is the model's right.
  * Every asset is one .glb with its textures embedded (JPEG).
"""
import math
import os
import random

import bmesh
import bpy
from mathutils import Matrix, Vector

# --------------------------------------------------------------------------
# Scene
# --------------------------------------------------------------------------


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.unit_settings.system = "METRIC"
    return scene


def collection(name):
    col = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(col)
    return col


_CURRENT = {"col": None, "rng": random.Random(1)}


def begin_asset(name, seed=1):
    _CURRENT["col"] = collection(name)
    _CURRENT["rng"] = random.Random(seed)
    return _CURRENT["col"]


def rng():
    return _CURRENT["rng"]


def _link(obj):
    col = _CURRENT["col"] or bpy.context.scene.collection
    col.objects.link(obj)
    return obj


# --------------------------------------------------------------------------
# Geometry helpers. Every helper returns a mesh object with modifiers left
# live; finish_asset() applies them.
# --------------------------------------------------------------------------


def _obj_from_bm(name, bm, mat=None):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    obj = _link(bpy.data.objects.new(name, me))
    if mat is not None:
        me.materials.append(mat)
    return obj


def _place(obj, loc=(0, 0, 0), rot=(0, 0, 0), part="root"):
    obj.location = loc
    obj.rotation_euler = [math.radians(a) for a in rot]
    obj["part"] = part
    return obj


def bevel(obj, width, segments=2, limit="ANGLE", angle=35):
    if width <= 0:
        return obj
    m = obj.modifiers.new("bevel", "BEVEL")
    m.width = width
    m.segments = segments
    m.limit_method = limit
    m.angle_limit = math.radians(angle)
    m.miter_outer = "MITER_ARC"
    m.harden_normals = False
    return obj


def subsurf(obj, levels=1):
    m = obj.modifiers.new("subsurf", "SUBSURF")
    m.levels = levels
    m.render_levels = levels
    return obj


def solidify(obj, thickness, offset=-1.0):
    m = obj.modifiers.new("solidify", "SOLIDIFY")
    m.thickness = thickness
    m.offset = offset
    return obj


def displace_noise(obj, strength=0.004, scale=0.15, seed=0):
    """Small organic irregularity so nothing looks CAD-perfect."""
    tex = bpy.data.textures.new(f"{obj.name}_disp", "CLOUDS")
    tex.noise_scale = scale
    tex.noise_depth = 2
    m = obj.modifiers.new("displace", "DISPLACE")
    m.texture = tex
    m.strength = strength
    m.mid_level = 0.5
    m.texture_coords = "GLOBAL"
    return obj


def box(name, size, loc=(0, 0, 0), rot=(0, 0, 0), mat=None, bev=0.004, seg=2, part="root", cuts=0):
    """Box of full size (x, y, z) centred at loc."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    if cuts:
        bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=cuts, use_grid_fill=True)
    obj = _obj_from_bm(name, bm, mat)
    bevel(obj, bev, seg)
    return _place(obj, loc, rot, part)


def cyl(name, r, depth, loc=(0, 0, 0), rot=(0, 0, 0), mat=None, verts=24, bev=0.003, r2=None, part="root"):
    """Cylinder (or cone when r2 is given) along local Z, centred at loc."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=verts,
                          radius1=r, radius2=r if r2 is None else r2, depth=depth)
    obj = _obj_from_bm(name, bm, mat)
    bevel(obj, bev, 2)
    return _place(obj, loc, rot, part)


def sphere(name, r, loc=(0, 0, 0), mat=None, seg=24, rings=16, scale=(1, 1, 1), part="root"):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=rings, radius=r)
    bmesh.ops.scale(bm, vec=Vector(scale), verts=bm.verts)
    obj = _obj_from_bm(name, bm, mat)
    return _place(obj, loc, (0, 0, 0), part)


def lathe(name, profile, loc=(0, 0, 0), rot=(0, 0, 0), mat=None, seg=32, part="root", close=True):
    """Surface of revolution around Z. profile: [(radius, z), ...] bottom to top.
    A radius of 0 at either end closes the shape on the axis."""
    bm = bmesh.new()
    verts = [bm.verts.new((r, 0, z)) for r, z in profile]
    for a, b in zip(verts, verts[1:]):
        bm.edges.new((a, b))
    bmesh.ops.spin(bm, geom=bm.verts[:] + bm.edges[:], cent=(0, 0, 0), axis=(0, 0, 1),
                   angle=math.radians(360), steps=seg, use_merge=True)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    obj = _obj_from_bm(name, bm, mat)
    return _place(obj, loc, rot, part)


def tube(name, points, radius, mat=None, res=6, bevel_res=3, closed=False, part="root", taper=None):
    """Round bar following a polyline/curve through points (world coords)."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = radius
    cu.bevel_resolution = bevel_res
    cu.use_fill_caps = True
    cu.resolution_u = res
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(points) - 1)
    for bp, p in zip(sp.bezier_points, points):
        bp.co = p
        bp.handle_left_type = bp.handle_right_type = "AUTO"
    sp.use_cyclic_u = closed
    if taper:
        for bp, t in zip(sp.bezier_points, taper):
            bp.radius = t
    obj = _link(bpy.data.objects.new(name, cu))
    if mat is not None:
        cu.materials.append(mat)
    obj["part"] = part
    return obj


def poly_tube(name, points, radius, mat=None, part="root"):
    """Like tube() but with sharp corners (vector handles): for straps and frames."""
    obj = tube(name, points, radius, mat, part=part)
    for bp in obj.data.splines[0].bezier_points:
        bp.handle_left_type = bp.handle_right_type = "VECTOR"
    return obj


def from_pydata(name, verts, faces, mat=None, loc=(0, 0, 0), rot=(0, 0, 0), part="root"):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    me.update()
    obj = _link(bpy.data.objects.new(name, me))
    if mat is not None:
        me.materials.append(mat)
    return _place(obj, loc, rot, part)


def array(obj, count, offset, relative=False):
    m = obj.modifiers.new("array", "ARRAY")
    m.count = count
    m.use_relative_offset = relative
    m.use_constant_offset = not relative
    if relative:
        m.relative_offset_displace = offset
    else:
        m.constant_offset_displace = offset
    return obj


def duplicate(obj, name=None, loc=None, rot=None):
    new = obj.copy()
    new.data = obj.data.copy()
    new.name = name or obj.name
    _link(new)
    if loc is not None:
        new.location = loc
    if rot is not None:
        new.rotation_euler = [math.radians(a) for a in rot]
    return new


def boolean(target, cutter, op="DIFFERENCE"):
    m = target.modifiers.new("bool", "BOOLEAN")
    m.object = cutter
    m.operation = op
    m.solver = "EXACT"
    cutter.hide_render = True
    cutter.hide_viewport = True
    cutter["cutter"] = True
    return target


# --------------------------------------------------------------------------
# Materials. Each recipe builds a node tree whose final values feed a
# Principled BSDF; the same values are baked into the asset atlas.
#
# Recipes read texture coordinates from the "gc" attribute, which
# stamp_grain() writes per piece before pieces are joined: piece-local
# coordinates with the longest axis along Z (so wood grain follows each
# board) plus a random offset (so no two boards look the same).
# --------------------------------------------------------------------------


class Nodes:
    def __init__(self, mat):
        mat.use_nodes = True
        self.mat = mat
        self.nt = mat.node_tree
        self.nt.nodes.clear()
        self._x = 0

    def new(self, kind, **inputs):
        n = self.nt.nodes.new(kind)
        n.location = (self._x, 0)
        self._x += 200
        for k, v in inputs.items():
            if k.startswith("_"):
                setattr(n, k[1:], v)
            elif isinstance(v, bpy.types.NodeSocket):
                self.link(v, self.inp(n, k))
            else:
                self.inp(n, k).default_value = v
        return n

    @staticmethod
    def _find(sockets, name):
        if isinstance(name, int):
            return sockets[name]
        for s in sockets:
            if (s.name == name or s.identifier == name) and s.enabled:
                return s
        raise KeyError(name)

    def inp(self, node, name):
        return self._find(node.inputs, name)

    @staticmethod
    def out(node, name=0):
        return Nodes._find(node.outputs, name)

    def link(self, a, b):
        if isinstance(a, bpy.types.Node):
            a = a.outputs[0]
        self.nt.links.new(a, b)

    # --- small building blocks returning sockets ---
    def coords(self, scale=1.0):
        a = self.new("ShaderNodeAttribute", _attribute_name="gc", _attribute_type="GEOMETRY")
        v = self.out(a, "Vector")
        if scale != 1.0:
            v = self.out(self.new("ShaderNodeVectorMath", _operation="SCALE", Vector=v, Scale=scale), "Vector")
        return v

    def noise(self, vec, scale, detail=4.0, rough=0.55, distortion=0.0, out="Fac", dims="3D", w=0.0):
        n = self.new("ShaderNodeTexNoise", _noise_dimensions=dims, Vector=vec, Scale=scale,
                     Detail=detail, Roughness=rough, Distortion=distortion)
        if dims == "4D":
            self.inp(n, "W").default_value = w
        return self.out(n, out)

    def voronoi(self, vec, scale, feature="F1", out="Distance", rand=1.0):
        n = self.new("ShaderNodeTexVoronoi", _feature=feature, Vector=vec, Scale=scale, Randomness=rand)
        return self.out(n, out)

    def wave(self, vec, scale, distortion, detail=3.0, kind="RINGS", direction="Z", profile="SIN"):
        n = self.new("ShaderNodeTexWave", _wave_type=kind, Vector=vec, Scale=scale, Distortion=distortion,
                     Detail=detail)
        if kind == "RINGS":
            n.rings_direction = direction
        else:
            n.bands_direction = direction
        n.wave_profile = profile
        return self.out(n, "Fac")

    def ramp(self, fac, stops, interp="LINEAR"):
        """stops: [(pos, (r,g,b) or value), ...]"""
        n = self.new("ShaderNodeValToRGB", Fac=fac)
        cr = n.color_ramp
        cr.interpolation = interp
        while len(cr.elements) > 1:
            cr.elements.remove(cr.elements[-1])
        for i, (pos, col) in enumerate(stops):
            if isinstance(col, (int, float)):
                col = (col, col, col)
            e = cr.elements[0] if i == 0 else cr.elements.new(pos)
            e.position = pos
            e.color = (*srgb(col), 1.0) if len(col) == 3 else col
        return self.out(n, "Color")

    def vramp(self, fac, stops):
        """Value ramp: stops [(pos, value)], linear values (no sRGB conversion)."""
        n = self.new("ShaderNodeValToRGB", Fac=fac)
        cr = n.color_ramp
        while len(cr.elements) > 1:
            cr.elements.remove(cr.elements[-1])
        for i, (pos, v) in enumerate(stops):
            e = cr.elements[0] if i == 0 else cr.elements.new(pos)
            e.position = pos
            e.color = (v, v, v, 1.0)
        return self.out(n, "Color")

    def mix(self, a, b, fac, blend="MIX"):
        n = self.new("ShaderNodeMix", _data_type="RGBA", _blend_type=blend)
        for name, v in (("Factor", fac), ("A", a), ("B", b)):
            s = self.inp(n, name)
            if isinstance(v, bpy.types.NodeSocket):
                self.link(v, s)
            elif isinstance(v, (tuple, list)):
                s.default_value = (*srgb(v), 1.0) if len(v) == 3 else v
            else:
                s.default_value = v if name == "Factor" else (v, v, v, 1.0)
        return self.out(n, "Result")

    def math(self, op, a, b=0.0, clamp=False):
        n = self.new("ShaderNodeMath", _operation=op, _use_clamp=clamp)
        for i, v in enumerate((a, b)):
            if isinstance(v, bpy.types.NodeSocket):
                self.link(v, n.inputs[i])
            else:
                n.inputs[i].default_value = v
        return n.outputs[0]

    def mapr(self, v, a, b, c, d, clamp=True):
        n = self.new("ShaderNodeMapRange", Value=v, **{"From Min": a, "From Max": b, "To Min": c, "To Max": d})
        n.clamp = clamp
        return self.out(n, "Result")

    def gray(self, color):
        return self.out(self.new("ShaderNodeRGBToBW", Color=color), "Val")

    # masks
    def edge_mask(self, radius=0.004, lo=0.02, hi=0.15):
        """1 on worn convex edges, 0 on flat faces (Cycles bevel trick)."""
        bev = self.new("ShaderNodeBevel", _samples=8, Radius=radius)
        geo = self.new("ShaderNodeNewGeometry")
        dot = self.new("ShaderNodeVectorMath", _operation="DOT_PRODUCT")
        self.link(self.out(bev, "Normal"), dot.inputs[0])
        self.link(self.out(geo, "Normal"), dot.inputs[1])
        d = self.math("SUBTRACT", 1.0, self.out(dot, "Value"))
        return self.mapr(d, lo, hi, 0.0, 1.0)

    def cavity(self, distance=0.03, lo=0.4, hi=1.0):
        """1 in crevices and corners (where dirt collects), 0 in the open."""
        ao = self.new("ShaderNodeAmbientOcclusion", _samples=12, Distance=distance)
        return self.mapr(self.out(ao, "AO"), hi, lo, 0.0, 1.0)

    def up_mask(self, lo=0.6, hi=0.95):
        """1 on upward-facing surfaces (dust)."""
        geo = self.new("ShaderNodeNewGeometry")
        sep = self.new("ShaderNodeSeparateXYZ", Vector=self.out(geo, "Normal"))
        return self.mapr(self.out(sep, "Z"), lo, hi, 0.0, 1.0)


def srgb(c):
    def f(x):
        return x / 12.92 if x <= 0.04045 else ((x + 0.055) / 1.055) ** 2.4
    return tuple(f(x) for x in c)


def hexc(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4))


# Material registry: name -> recipe(nodes) returning dict of sockets/values:
#   color, rough, metal, height (optional, float socket), height_scale,
#   emit (color tuple) + emit_strength, alpha, bake (False = keep live).
_RECIPES = {}
_CHANNELS = {}


def recipe(name):
    def deco(fn):
        _RECIPES[name] = fn
        return fn
    return deco


def mat(name, **params):
    """Get or build a material from a recipe. params are passed to the recipe
    and become part of the material's name, so variants are cached separately."""
    key = name + ("" if not params else "|" + ",".join(f"{k}={v}" for k, v in sorted(params.items())))
    if key in bpy.data.materials:
        return bpy.data.materials[key]
    m = bpy.data.materials.new(key)
    nb = Nodes(m)
    ch = _RECIPES[name](nb, **params)
    _finish_material(nb, ch)
    _CHANNELS[key] = ch
    return m


def _sock_or_value(nb, target, v):
    if isinstance(v, bpy.types.NodeSocket):
        nb.link(v, target)
    elif isinstance(v, (tuple, list)):
        target.default_value = (*srgb(v), 1.0) if len(v) == 3 else v
    else:
        target.default_value = v


def _finish_material(nb, ch):
    bsdf = nb.new("ShaderNodeBsdfPrincipled")
    bsdf.name = "BSDF"
    _sock_or_value(nb, nb.inp(bsdf, "Base Color"), ch.get("color", (0.5, 0.5, 0.5)))
    _sock_or_value(nb, nb.inp(bsdf, "Roughness"), ch.get("rough", 0.6))
    _sock_or_value(nb, nb.inp(bsdf, "Metallic"), ch.get("metal", 0.0))
    if "emit" in ch:
        _sock_or_value(nb, nb.inp(bsdf, "Emission Color"), ch["emit"])
        nb.inp(bsdf, "Emission Strength").default_value = ch.get("emit_strength", 1.0)
    if "alpha" in ch:
        nb.inp(bsdf, "Alpha").default_value = ch["alpha"]
        nb.mat.surface_render_method = "BLENDED"
    if "transmission" in ch:
        nb.inp(bsdf, "Transmission Weight").default_value = ch["transmission"]
    if ch.get("height") is not None:
        bump = nb.new("ShaderNodeBump", Strength=1.0, Distance=ch.get("height_scale", 0.002),
                      Height=ch["height"])
        bump.name = "BUMP"
        nb.link(nb.out(bump, "Normal"), nb.inp(bsdf, "Normal"))
    out = nb.new("ShaderNodeOutputMaterial")
    out.name = "OUT"
    nb.link(bsdf.outputs[0], nb.inp(out, "Surface"))
    nb.mat["bake"] = bool(ch.get("bake", True))


# --------------------------------------------------------------------------
# Per-piece texture coordinates
# --------------------------------------------------------------------------


def stamp_grain(obj, axis=None, scale=1.0):
    """Write the 'gc' attribute: piece-local coords with the longest axis on Z
    and a random offset. Call after the piece's modifiers are applied."""
    me = obj.data
    dims = [max(v.co[i] for v in me.vertices) - min(v.co[i] for v in me.vertices) for i in range(3)] \
        if len(me.vertices) else [1, 1, 1]
    long_axis = axis if axis is not None else max(range(3), key=lambda i: dims[i])
    order = {0: (1, 2, 0), 1: (2, 0, 1), 2: (0, 1, 2)}[long_axis]
    r = rng()
    off = Vector((r.uniform(-50, 50), r.uniform(-50, 50), r.uniform(-50, 50)))
    attr = me.attributes.get("gc") or me.attributes.new("gc", "FLOAT_VECTOR", "POINT")
    vals = []
    for v in me.vertices:
        c = v.co
        vals.extend(((c[order[0]] * scale + off.x), (c[order[1]] * scale + off.y), (c[order[2]] * scale + off.z)))
    attr.data.foreach_set("vector", vals)


# --------------------------------------------------------------------------
# Finishing: apply modifiers, stamp coordinates, join by part
# --------------------------------------------------------------------------


def _select_only(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]


def apply_all(col, smooth_angle=40):
    objs = [o for o in col.objects if not o.get("cutter")]
    # curves to meshes first
    for o in list(objs):
        if o.type == "CURVE":
            _select_only([o])
            bpy.ops.object.convert(target="MESH")
    objs = [o for o in col.objects if not o.get("cutter")]
    for o in objs:
        _select_only([o])
        for m in list(o.modifiers):
            try:
                bpy.ops.object.modifier_apply(modifier=m.name)
            except RuntimeError:
                o.modifiers.remove(m)
        if "gc_axis" in o:
            stamp_grain(o, axis=o["gc_axis"])
        else:
            stamp_grain(o)
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(o.get("smooth", smooth_angle)))
    for o in [o for o in col.objects if o.get("cutter")]:
        bpy.data.objects.remove(o)


def join_parts(col, asset_name):
    """Join pieces sharing a 'part' tag. The 'root' part becomes the asset
    node; other parts become children (moving pieces: hands, lids, flames)."""
    parts = {}
    for o in list(col.objects):
        parts.setdefault(o.get("part", "root"), []).append(o)
    result = {}
    for part, objs in parts.items():
        _select_only(objs)
        if len(objs) > 1:
            bpy.ops.object.join()
        o = bpy.context.view_layer.objects.active
        o.name = asset_name if part == "root" else part
        o.data.name = o.name
        result[part] = o
    root = result.get("root")
    if root is None:
        root = result[next(iter(result))]
    # apply transforms of root so its origin is the world origin; children
    # keep their own pivot (set with pivot tag) for animation.
    for part, o in result.items():
        _select_only([o])
        if part == "root":
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        else:
            piv = o.get("pivot")
            bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
            if piv is not None:
                bpy.context.scene.cursor.location = piv
                bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
                bpy.context.scene.cursor.location = (0, 0, 0)
    for part, o in result.items():
        if o is not root:
            o.parent = root
            o.matrix_parent_inverse = root.matrix_world.inverted()
    return root, result


def set_pivot(objs, point):
    for o in objs:
        o["pivot"] = point


# --------------------------------------------------------------------------
# Baking to an atlas
# --------------------------------------------------------------------------


def _bake_slots(objs):
    return [m for o in objs for m in o.data.materials if m is not None and m.get("bake", True)]


def uv_unwrap(objs, margin=0.006):
    _select_only(objs)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(55), island_margin=margin, area_weight=0.0,
                             scale_to_bounds=False)
    bpy.ops.uv.pack_islands(rotate=True, margin=margin)
    bpy.ops.object.mode_set(mode="OBJECT")


def _image(name, size, non_color, alpha=False):
    img = bpy.data.images.get(name)
    if img:
        bpy.data.images.remove(img)
    img = bpy.data.images.new(name, size, size, alpha=alpha, float_buffer=False)
    img.colorspace_settings.name = "Non-Color" if non_color else "sRGB"
    return img


def _emit_rewire(m, value_socket_getter):
    """Route a channel into an Emission shader for an EMIT bake. Returns undo fn."""
    nt = m.node_tree
    out = nt.nodes["OUT"]
    old = [l for l in nt.links if l.to_node == out]
    old_from = old[0].from_socket if old else None
    em = nt.nodes.new("ShaderNodeEmission")
    nb_link = nt.links.new
    src = value_socket_getter(m, nt)
    if isinstance(src, bpy.types.NodeSocket):
        nb_link(src, em.inputs["Color"])
    else:
        v = src
        em.inputs["Color"].default_value = (v, v, v, 1.0) if isinstance(v, float) else v
    nb_link(em.outputs[0], out.inputs["Surface"])

    def undo():
        nt.nodes.remove(em)
        if old_from is not None:
            nt.links.new(old_from, out.inputs["Surface"])
    return undo


def _channel(sock_name):
    def get(m, nt):
        bsdf = nt.nodes["BSDF"]
        s = bsdf.inputs[sock_name]
        if s.is_linked:
            return s.links[0].from_socket
        dv = s.default_value
        if sock_name == "Base Color":
            return tuple(dv)
        return float(dv)
    return get


def bake_asset(objs, size=1024, samples=16, name="asset", ao=True):
    """Bake all bake-able materials on objs into one texture set and replace
    them with a single PBR material. Non-bake materials (glass, flames) stay."""
    scene = bpy.context.scene
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False
    scene.render.bake.margin = 6
    scene.render.bake.use_clear = True
    slots = list({m.name: m for m in _bake_slots(objs)}.values())
    if not slots:
        return None
    bake_objs = [o for o in objs if any(m in slots for m in o.data.materials)]
    uv_unwrap(bake_objs)

    imgs = {
        "color": _image(f"{name}_basecolor", size, False),
        "rough": _image(f"{name}_roughness", size, True),
        "metal": _image(f"{name}_metallic", size, True),
        "normal": _image(f"{name}_normal", size, True),
    }
    if ao:
        imgs["ao"] = _image(f"{name}_ao", size, True)

    tex_nodes = {}
    for m in slots:
        t = m.node_tree.nodes.new("ShaderNodeTexImage")
        tex_nodes[m.name] = t

    def bake(img, kind, getter=None, pass_filter=None):
        for m in slots:
            t = tex_nodes[m.name]
            t.image = img
            m.node_tree.nodes.active = t
        undos = []
        if getter:
            undos = [_emit_rewire(m, getter) for m in slots]
        _select_only(bake_objs)
        kw = {}
        if pass_filter:
            kw["pass_filter"] = pass_filter
        bpy.ops.object.bake(type=kind, **kw)
        for u in undos:
            u()

    bake(imgs["color"], "EMIT", _channel("Base Color"))
    bake(imgs["rough"], "EMIT", _channel("Roughness"))
    bake(imgs["metal"], "EMIT", _channel("Metallic"))
    scene.render.bake.normal_space = "TANGENT"
    bake(imgs["normal"], "NORMAL")
    if ao:
        scene.cycles.samples = max(samples, 16)
        bake(imgs["ao"], "AO")
        scene.cycles.samples = samples

    baked = _baked_material(name, imgs)
    for o in bake_objs:
        for i, m in enumerate(o.data.materials):
            if m is not None and m.name in tex_nodes:
                o.data.materials[i] = baked
    # merge duplicate slots (several recipes now point at the same baked material)
    for o in bake_objs:
        _merge_slots(o)
    return baked


def _merge_slots(o):
    me = o.data
    first = {}
    remap = []
    for i, m in enumerate(me.materials):
        key = m.name if m else None
        first.setdefault(key, i)
        remap.append(first[key])
    idx = [0] * len(me.polygons)
    me.polygons.foreach_get("material_index", idx)
    me.polygons.foreach_set("material_index", [remap[i] for i in idx])
    me.update()
    _select_only([o])
    bpy.ops.object.material_slot_remove_unused()


def _gltf_settings_group():
    g = bpy.data.node_groups.get("glTF Material Output")
    if g:
        return g
    g = bpy.data.node_groups.new("glTF Material Output", "ShaderNodeTree")
    g.interface.new_socket("Occlusion", in_out="INPUT", socket_type="NodeSocketFloat")
    return g


def _baked_material(name, imgs):
    m = bpy.data.materials.new(f"{name}_pbr")
    nb = Nodes(m)
    uv = nb.new("ShaderNodeUVMap")
    tex = {}
    for k, img in imgs.items():
        t = nb.new("ShaderNodeTexImage", _image=img)
        nb.link(nb.out(uv, "UV"), t.inputs["Vector"])
        tex[k] = t
    bsdf = nb.new("ShaderNodeBsdfPrincipled")
    nb.link(tex["color"].outputs["Color"], nb.inp(bsdf, "Base Color"))
    nb.link(tex["rough"].outputs["Color"], nb.inp(bsdf, "Roughness"))
    nb.link(tex["metal"].outputs["Color"], nb.inp(bsdf, "Metallic"))
    nm = nb.new("ShaderNodeNormalMap", Color=tex["normal"].outputs["Color"])
    nb.link(nb.out(nm, "Normal"), nb.inp(bsdf, "Normal"))
    if "ao" in tex:
        grp = nb.new("ShaderNodeGroup", _node_tree=_gltf_settings_group())
        nb.link(tex["ao"].outputs["Color"], grp.inputs["Occlusion"])
    out = nb.new("ShaderNodeOutputMaterial")
    nb.link(bsdf.outputs[0], nb.inp(out, "Surface"))
    m["bake"] = False
    m.use_backface_culling = True  # exported as doubleSided: false
    return m


# --------------------------------------------------------------------------
# Export
# --------------------------------------------------------------------------


def export_glb(objs, path, jpeg_quality=88):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    _select_only(objs)
    bpy.ops.export_scene.gltf(
        filepath=path,
        export_format="GLB",
        use_selection=True,
        export_yup=True,
        export_apply=True,
        export_image_format="JPEG",
        export_jpeg_quality=jpeg_quality,
        export_texcoords=True,
        export_normals=True,
        export_tangents=False,
        export_materials="EXPORT",
        export_cameras=False,
        export_lights=False,
        export_extras=True,
    )


def tri_count(objs):
    n = 0
    for o in objs:
        if o.type == "MESH":
            for p in o.data.polygons:
                n += len(p.vertices) - 2
    return n


def decimate_to(objs, max_tris):
    """Collapse-decimate meshes evenly until the asset is under max_tris."""
    total = tri_count(objs)
    if total <= max_tris:
        return
    ratio = max_tris / total * 0.98
    for o in objs:
        if o.type != "MESH" or len(o.data.polygons) < 64:
            continue
        _select_only([o])
        m = o.modifiers.new("decimate", "DECIMATE")
        m.ratio = ratio
        m.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=m.name)
