"""Painted textures: every material carries a small layer recipe (masks in object space) that is built
as a Cycles node graph, baked with ambient occlusion into one base-colour atlas per model, and wired back
as an image texture so the glTF exporter embeds it.

A recipe is a list of (hex colour, mask, opacity) layers painted over the material's base colour.
Masks are tuples:
    ("z", a, b)            smoothstep of object z from a (0) to b (1); a > b inverts
    ("y", a, b) ("x", a, b) ("ax", a, b)   same for y, x, |x|
    ("nz", a, b) ("ny", a, b) ("nx", a, b) ("nax", a, b)   object-space normal components
    ("sphere", (x, y, z), r, soft)   1 inside a sphere, fading over `soft`
    ("noise", scale, a, b, (sx, sy, sz), seed)   noise thresholded a..b; coords stretched by (sx, sy, sz)
    ("spots", scale, size, mirror)   voronoi dots; mirror=True uses |x| so both flanks match exactly
    ("mul", m1, m2) ("max", m1, m2) ("inv", m)
"""
import os

import bpy

import common as K

D = bpy.data
C = bpy.context

RECIPES = {}   # material name -> dict(layers=[...], var=0.08, scale=6, ao=0.5, streak=(1,1,1))


STYLE = {"strokes": 1.0}   # global brush-stroke strength multiplier; "made" things pass even=True


def recipe(m, layers=(), var=0.1, scale=6.0, ao=0.55, streak=(1, 1, 1), grain=0.06, grain_scale=40.0,
           lift=0.18, strokes=0.3, stroke_scale=None, even=False):
    """strokes: strength of loose painted dabs (real things). even=True paints a little too evenly (made
    things): strokes are faint and the same dab pattern repeats exactly."""
    RECIPES[m.name] = dict(layers=list(layers), var=var, scale=scale, ao=ao, streak=streak, grain=grain,
                           grain_scale=grain_scale, lift=lift, strokes=strokes * (0.35 if even else 1.0),
                           stroke_scale=stroke_scale, even=even)
    return m


class G:
    def __init__(self, nt):
        self.nt = nt
        self.n = nt.nodes
        self.l = nt.links
        tc = self.n.new("ShaderNodeTexCoord")
        self.tc = tc
        sep = self.n.new("ShaderNodeSeparateXYZ")
        self.l.new(tc.outputs["Object"], sep.inputs[0])
        self.pos = sep
        geo = self.n.new("ShaderNodeNewGeometry")
        # object-space normal
        vt = self.n.new("ShaderNodeVectorTransform")
        vt.vector_type = "NORMAL"
        vt.convert_from = "WORLD"
        vt.convert_to = "OBJECT"
        self.l.new(geo.outputs["Normal"], vt.inputs[0])
        nsep = self.n.new("ShaderNodeSeparateXYZ")
        self.l.new(vt.outputs[0], nsep.inputs[0])
        self.nrm = nsep

    def math(self, op, a, b=None, clamp=False):
        m = self.n.new("ShaderNodeMath")
        m.operation = op
        m.use_clamp = clamp
        self._in(m.inputs[0], a)
        if b is not None:
            self._in(m.inputs[1], b)
        return m.outputs[0]

    def _in(self, sock, v):
        if isinstance(v, (int, float)):
            sock.default_value = v
        else:
            self.l.new(v, sock)

    def ramp(self, v, a, b):
        mr = self.n.new("ShaderNodeMapRange")
        mr.interpolation_type = "SMOOTHSTEP"
        mr.clamp = True
        self._in(mr.inputs["Value"], v)
        if a > b:
            mr.inputs["From Min"].default_value = b
            mr.inputs["From Max"].default_value = a
            mr.inputs["To Min"].default_value = 1
            mr.inputs["To Max"].default_value = 0
        else:
            mr.inputs["From Min"].default_value = a
            mr.inputs["From Max"].default_value = b
        return mr.outputs["Result"]

    def scaled_coords(self, s, mirror=False, offset=(0, 0, 0)):
        vec = self.tc.outputs["Object"]
        if mirror:
            va = self.n.new("ShaderNodeVectorMath")
            va.operation = "ABSOLUTE"
            self.l.new(vec, va.inputs[0])
            vec = va.outputs[0]
        vm = self.n.new("ShaderNodeVectorMath")
        vm.operation = "MULTIPLY"
        self.l.new(vec, vm.inputs[0])
        vm.inputs[1].default_value = s
        out = vm.outputs[0]
        if any(offset):
            va = self.n.new("ShaderNodeVectorMath")
            va.operation = "ADD"
            self.l.new(out, va.inputs[0])
            va.inputs[1].default_value = offset
            out = va.outputs[0]
        return out

    def noise(self, scale, stretch=(1, 1, 1), seed=0, detail=4.0, mirror=False, distortion=0.0):
        nz = self.n.new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = scale
        nz.inputs["Detail"].default_value = detail
        nz.inputs["Distortion"].default_value = distortion
        nz.inputs["Roughness"].default_value = 0.55
        self.l.new(self.scaled_coords(stretch, mirror, (seed * 3.17, seed * 1.3, seed * 7.1)), nz.inputs["Vector"])
        return nz.outputs["Fac"]

    def mask(self, m):
        k = m[0]
        P, N = self.pos.outputs, self.nrm.outputs
        if k in ("x", "y", "z"):
            return self.ramp(P["XYZ".index(k.upper())], m[1], m[2])
        if k == "ax":
            return self.ramp(self.math("ABSOLUTE", P["X"]), m[1], m[2])
        if k in ("nx", "ny", "nz"):
            return self.ramp(N["XYZ".index(k[1].upper())], m[1], m[2])
        if k == "nax":
            return self.ramp(self.math("ABSOLUTE", N["X"]), m[1], m[2])
        if k == "sphere":
            c, r, soft = m[1], m[2], m[3]
            vm = self.n.new("ShaderNodeVectorMath")
            vm.operation = "DISTANCE"
            self.l.new(self.tc.outputs["Object"], vm.inputs[0])
            vm.inputs[1].default_value = c
            return self.ramp(vm.outputs["Value"], r + soft, r)
        if k == "noise":
            scale, a, b = m[1], m[2], m[3]
            stretch = m[4] if len(m) > 4 else (1, 1, 1)
            seed = m[5] if len(m) > 5 else 0
            return self.ramp(self.noise(scale, stretch, seed), a, b)
        if k == "spots":
            scale, size, mirror = m[1], m[2], m[3]
            vo = self.n.new("ShaderNodeTexVoronoi")
            vo.feature = "DISTANCE_TO_EDGE" if False else "F1"
            vo.inputs["Scale"].default_value = scale
            vo.inputs["Randomness"].default_value = 0.9
            self.l.new(self.scaled_coords((1, 1, 1), mirror), vo.inputs["Vector"])
            return self.ramp(vo.outputs["Distance"], size, size * 0.6)
        if k == "mul":
            return self.math("MULTIPLY", self.mask(m[1]), self.mask(m[2]), clamp=True)
        if k == "max":
            return self.math("MAXIMUM", self.mask(m[1]), self.mask(m[2]))
        if k == "inv":
            return self.math("SUBTRACT", 1.0, self.mask(m[1]), clamp=True)
        raise ValueError(k)

    def mix(self, a, b, fac):
        mx = self.n.new("ShaderNodeMix")
        mx.data_type = "RGBA"
        mx.blend_type = "MIX"
        self._in(mx.inputs["Factor"], fac)
        if isinstance(a, tuple):
            mx.inputs[6].default_value = a
        else:
            self.l.new(a, mx.inputs[6])
        if isinstance(b, tuple):
            mx.inputs[7].default_value = b
        else:
            self.l.new(b, mx.inputs[7])
        return mx.outputs[2]

    def mult_color(self, col, fac):
        mx = self.n.new("ShaderNodeMix")
        mx.data_type = "RGBA"
        mx.blend_type = "MULTIPLY"
        mx.inputs["Factor"].default_value = 1.0
        self.l.new(col, mx.inputs[6])
        cmb = self.n.new("ShaderNodeCombineXYZ")
        for i in range(3):
            self._in(cmb.inputs[i], fac)
        self.l.new(cmb.outputs[0], mx.inputs[7])
        return mx.outputs[2]


def build_paint(m, ao_dist):
    """Build the recipe graph in material m. Returns the colour output socket."""
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    base = tuple(b.inputs["Base Color"].default_value)
    r = RECIPES.get(m.name, dict(layers=[], var=0.08, scale=6.0, ao=0.5, streak=(1, 1, 1), grain=0.05,
                                 grain_scale=40.0, lift=0.15, strokes=0.26))
    g = G(nt)
    col = g.mix(base, base, 0.0)
    # painted volume: warm light on top-facing surfaces, cool shade underneath
    lift = r.get("lift", 0.18)
    if lift:
        top = g.mult_color(col, 1.0 + lift * 1.6)
        col = g.mix(col, top, g.math("MULTIPLY", g.mask(("nz", 0.1, 0.95)), 0.8))
        shade = g.mix(col, (*K.hex_rgb("#3d4a6a"), 1.0), 0.35)
        col = g.mix(col, shade, g.math("MULTIPLY", g.mask(("nz", -0.1, -0.9)), lift * 2))
    late = []
    for layer in r["layers"]:
        hexc, msk = layer[0], layer[1]
        op = layer[2] if len(layer) > 2 else 1.0
        if hexc == "FLAKE":
            late.append((msk, op))
            continue
        fac = g.mask(msk)
        if op != 1.0:
            fac = g.math("MULTIPLY", fac, op)
        col = g.mix(col, (*K.hex_rgb(hexc), 1.0), fac)
    # broad value variation
    if r["var"]:
        nz = g.noise(r["scale"], r["streak"], seed=7)
        f = g.math("ADD", g.math("MULTIPLY", g.math("SUBTRACT", nz, 0.5), 2 * r["var"] * 1.6), 1.0)
        col = g.mult_color(col, f)
    if r["grain"]:
        nz = g.noise(r["grain_scale"], r["streak"], seed=3, detail=2.0)
        f = g.math("ADD", g.math("MULTIPLY", g.math("SUBTRACT", nz, 0.5), 2 * r["grain"] * 1.6), 1.0)
        col = g.mult_color(col, f)
    # brush strokes: stepped, distorted noise gives flat dabs of value and a warm/cool hue wobble
    st = r.get("strokes", 0.16) * STYLE["strokes"]
    if st:
        ss = r.get("stroke_scale") or STYLE.get("stroke_scale", 9.0)
        for k, (sc_mul, stretch) in enumerate(((1.0, (1, 1, 1.8)), (1.9, (1.8, 1, 1)))):
            nz = g.noise(ss * sc_mul, stretch, seed=11 + k * 5, detail=2.0, distortion=1.2,
                         mirror=r.get("even", False))
            q = g.math("DIVIDE", g.math("FLOOR", g.math("MULTIPLY", nz, 5.0)), 5.0)
            f = g.math("ADD", g.math("MULTIPLY", g.math("SUBTRACT", q, 0.5), 2 * st * (1.0 if k == 0 else 0.6)), 1.0)
            col = g.mult_color(col, f)
        hz = g.noise(ss * 0.6, (1, 1, 1), seed=23, detail=1.0, distortion=1.5, mirror=r.get("even", False))
        hq = g.math("DIVIDE", g.math("FLOOR", g.math("MULTIPLY", hz, 4.0)), 4.0)
        warm = g.mult_color(col, 1.0)
        mxw = g.n.new("ShaderNodeMix")
        mxw.data_type = "RGBA"
        mxw.blend_type = "OVERLAY"
        g._in(mxw.inputs["Factor"], g.math("MULTIPLY", g.math("ABSOLUTE", g.math("SUBTRACT", hq, 0.5)), st * 2.4))
        g.l.new(col, mxw.inputs[6])
        cr = g.n.new("ShaderNodeValToRGB")
        cr.color_ramp.elements[0].color = (*K.hex_rgb("#5a6fa0"), 1)
        cr.color_ramp.elements[1].color = (*K.hex_rgb("#ffc98a"), 1)
        g.l.new(hq, cr.inputs[0])
        g.l.new(cr.outputs[0], mxw.inputs[7])
        col = mxw.outputs[2]
    # paint flaking off to clean, gridded geometry (applied after texture so it reads as unpainted)
    for msk, op in late:
        fac = g.mask(msk)
        edge = g.math("SUBTRACT", g.mask(("grow",) + (msk,)), fac, clamp=True) if False else None
        br = nt.nodes.new("ShaderNodeTexBrick")
        br.offset = 0.0
        br.squash = 1.0
        br.inputs["Color1"].default_value = (*K.hex_rgb("#ECE8DE"), 1)
        br.inputs["Color2"].default_value = (*K.hex_rgb("#E3DFD4"), 1)
        br.inputs["Mortar"].default_value = (*K.hex_rgb("#9FB9B6"), 1)
        br.inputs["Scale"].default_value = op if op > 1 else 40.0
        br.inputs["Mortar Size"].default_value = 0.025
        br.inputs["Brick Width"].default_value = 0.5
        br.inputs["Row Height"].default_value = 0.5
        g.l.new(g.tc.outputs["Object"], br.inputs["Vector"])
        col = g.mix(col, br.outputs["Color"], fac)
    if r["ao"]:
        ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
        ao.samples = 16
        ao.inputs["Distance"].default_value = ao_dist
        f = g.math("ADD", g.math("MULTIPLY", ao.outputs["AO"], r["ao"]), 1 - r["ao"])
        col = g.mult_color(col, f)
    return col


def smart_uv(ob):
    C.view_layer.objects.active = ob
    for o in C.view_layer.objects:
        o.select_set(o == ob)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.003, area_weight=0.0, scale_to_bounds=False)
    try:
        bpy.ops.uv.pack_islands(rotate=True, margin=0.003, shape_method="CONCAVE")
    except Exception:
        bpy.ops.uv.pack_islands(rotate=True, margin=0.003)
    bpy.ops.object.mode_set(mode="OBJECT")


def bake_atlas(ob, name, tex_dir, res=1024, samples=24):
    """Bake every material's painted colour into one atlas and rewire the materials to it."""
    sc = C.scene
    smart_uv(ob)
    img = D.images.new(name + "_basecolor", res, res, alpha=False)
    mn, mx = K.bounds([ob])
    ao_dist = max(0.02, (mx - mn).length * 0.08)
    saved = {}
    for slot in ob.material_slots:
        m = slot.material
        if m is None or m.name in saved:
            continue
        nt = m.node_tree
        out = nt.nodes["Material Output"]
        bsdf = nt.nodes["Principled BSDF"]
        col = build_paint(m, ao_dist)
        em = nt.nodes.new("ShaderNodeEmission")
        nt.links.new(col, em.inputs["Color"])
        nt.links.new(em.outputs[0], out.inputs["Surface"])
        it = nt.nodes.new("ShaderNodeTexImage")
        it.image = img
        nt.nodes.active = it
        saved[m.name] = (m, it, bsdf, out, em)
    prev_samples = sc.cycles.samples
    sc.cycles.samples = samples
    sc.render.bake.margin = 6
    sc.render.bake.use_clear = True
    for o in C.view_layer.objects:
        o.select_set(o == ob)
    C.view_layer.objects.active = ob
    bpy.ops.object.bake(type="EMIT")
    sc.cycles.samples = prev_samples
    os.makedirs(tex_dir, exist_ok=True)
    path = os.path.join(tex_dir, name + "_basecolor.png")
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    for (m, it, bsdf, out, em) in saved.values():
        nt = m.node_tree
        nt.nodes.remove(em)
        nt.links.new(bsdf.outputs[0], out.inputs["Surface"])
        nt.links.new(it.outputs["Color"], bsdf.inputs["Base Color"])
        uv = nt.nodes.new("ShaderNodeUVMap")
        uv.uv_map = ob.data.uv_layers.active.name
        nt.links.new(uv.outputs[0], it.inputs["Vector"])
        # drop the paint graph so the exporter sees a clean texture -> base colour hookup
        keep = {it, bsdf, out, uv}
        for n in list(nt.nodes):
            if n not in keep:
                nt.nodes.remove(n)
        bsdf.inputs["Base Color"].default_value = (1, 1, 1, 1)
    return path
