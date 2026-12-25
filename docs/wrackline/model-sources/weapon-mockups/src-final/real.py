"""Realistic hard-surface kit: machined parts, booleans, layered PBR materials and an overcast tidal-flat stage.

Builds on kit.py's primitives (same signatures: box, beam, prism, rod, disc, lathe, torus, ball, loft, cable ...).
Differences: materials here are full procedural PBR (roughness, bump, wear, dust) rendered directly in Cycles, bevels are
small, and parts can be cut with booleans. Metres, Z up, models face Blender -Y, feet at z = 0.

    import real as R
    from real import *
    def fighter(): ...
"""
import math
import os
import random

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector

import kit
from kit import S, ball, cable, frame, lathe, loft, part, rod, torus  # noqa: F401

C, D = bpy.context, bpy.data
V = lambda *a: Vector(a)  # noqa: E731

# ------------------------------------------------------------------------------------------------ materials
# name: dict(col, rough, metal, wear 0..1 (edge chips), under (colour below the paint), dust 0..1, streak 0..1,
#            grain (bump noise size in m), bump (bump strength), coat, rv (roughness variation), emit)
LIB = {
    # metals
    "steel": dict(col="#8D8F90", rough=.34, metal=1, dust=.25, streak=.3, grain=.004, bump=.03, rv=.18),
    "gunmetal": dict(col="#2B2D2F", rough=.42, metal=.9, wear=.55, under="#8A8B8C", dust=.2, grain=.0015, bump=.03, rv=.14),
    "parkerized": dict(col="#343634", rough=.62, metal=.7, wear=.6, under="#85868A", dust=.25, grain=.0008, bump=.06, rv=.1),
    "alu": dict(col="#A9ACAE", rough=.38, metal=1, dust=.2, streak=.2, grain=.003, bump=.02, rv=.14),
    "anodized": dict(col="#1E2022", rough=.36, metal=.85, wear=.45, under="#B5B7B9", dust=.25, grain=.001, bump=.02, rv=.1),
    "castiron": dict(col="#3A3937", rough=.7, metal=.7, wear=.35, under="#77726B", dust=.45, streak=.5, grain=.006, bump=.35, rv=.2),
    "rust": dict(col="#5B3A28", rough=.9, metal=.15, dust=.3, streak=.5, grain=.008, bump=.4, rv=.1),
    "chrome": dict(col="#C9CBCC", rough=.08, metal=1, dust=.08, rv=.06),
    "brass": dict(col="#A98F5E", rough=.30, metal=1, dust=.2, grain=.002, bump=.03, rv=.15),
    "copper": dict(col="#86705A", rough=.4, metal=1, dust=.25, rv=.15),
    # soft and dark
    "rubber": dict(col="#141414", rough=.78, dust=.12, grain=.002, bump=.08, rv=.1),
    "cablejacket": dict(col="#101112", rough=.5, dust=.3, rv=.1),
    "polymer": dict(col="#1B1C1D", rough=.58, wear=.2, under="#3A3B3C", dust=.2, grain=.0007, bump=.12, rv=.08),
    "carbon": dict(col="#15171A", rough=.3, dust=.2, coat=.6, rv=.08),
    "glass": dict(col="#07090B", rough=.05, coat=1.0, dust=.06, rv=.03),
    "lensblue": dict(col="#0A1220", rough=.04, coat=1.0, film=420, rv=.0),
    "canvas": dict(col="#5A5444", rough=.95, dust=.4, grain=.0015, bump=.4, rv=.05),
    "mud": dict(col="#4B4236", rough=.85, grain=.01, bump=.5, rv=.25),
    # lamps: small, functional
    "led_amber": dict(col="#FF8A1A", emit=6), "led_red": dict(col="#FF2414", emit=6), "led_white": dict(col="#EAF2FF", emit=5),
    "led_green": dict(col="#46FF7A", emit=3),
}


def paint(name, col, under="#6F6A62", **kw):
    """Register a painted-metal material: paint(name, "#8A8468", wear=.6, rough=.6 ...). Returns the name."""
    LIB[name] = {**dict(col=col, rough=.6, metal=0, wear=.55, under=under, dust=.5, streak=.45, grain=.0025, bump=.05, rv=.14), **kw}
    return name


def _build(m, scale):
    p = LIB[m.name]
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out, b = N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfPrincipled")
    L(b.outputs[0], out.inputs[0])
    base = (*kit.lin(p["col"]), 1)
    b.inputs["Base Color"].default_value = base
    if p.get("emit"):
        b.inputs["Emission Color"].default_value = base
        b.inputs["Emission Strength"].default_value = p["emit"]
        return
    b.inputs["Metallic"].default_value = p.get("metal", 0)

    def mth(op, a, c=None):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, True
        for i, v in enumerate((a, c)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]

    def mix(f, a, c, floats=False):
        n = N("ShaderNodeMix")
        n.data_type = "FLOAT" if floats else "RGBA"
        socks = (n.inputs[0], n.inputs[2], n.inputs[3]) if floats else (n.inputs[0], n.inputs[6], n.inputs[7])
        for s, v in zip(socks, (f, a, c)):
            if isinstance(v, (int, float, tuple)):
                s.default_value = v
            else:
                L(v, s)
        return n.outputs[0] if floats else n.outputs[2]

    def step(v, lo, hi):
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        L(v, n.inputs[0])
        n.inputs[1].default_value, n.inputs[2].default_value = lo, hi
        return n.outputs[0]
    tc = N("ShaderNodeTexCoord")

    def noise(size, detail=5, stretch=(1, 1, 1), rough=.6):
        """size: feature size in metres."""
        mp = N("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = stretch
        L(tc.outputs["Object"], mp.inputs[0])
        n = N("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = 1 / size
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        L(mp.outputs[0], n.inputs[0])
        return n.outputs[0]
    s = scale
    big, mid = noise(.35 * s, 4), noise(.05 * s, 7)
    c = mix(step(big, .3, .72), base, tuple(v * .80 for v in base[:3]) + (1,))
    c = mix(mth("MULTIPLY", step(mid, .45, .75), .25), c, tuple(min(1, v * 1.25 + .01) for v in base[:3]) + (1,))
    rough = mth("ADD", p["rough"] - p.get("rv", 0) / 2, mth("MULTIPLY", mid, p.get("rv", 0)))
    metal = p.get("metal", 0)
    geo = N("ShaderNodeNewGeometry")
    if p.get("wear"):
        bev = N("ShaderNodeBevel")
        bev.samples = 4
        bev.inputs[0].default_value = .0036 * s
        d = N("ShaderNodeVectorMath")
        d.operation = "DOT_PRODUCT"
        L(bev.outputs[0], d.inputs[0])
        L(geo.outputs["Normal"], d.inputs[1])
        edge = step(mth("SUBTRACT", 1, d.outputs["Value"]), .02, .14)
        chip = mth("MULTIPLY", edge, step(noise(.014 * s, 8, rough=.7), .66 - .22 * p["wear"], .72 - .2 * p["wear"]))
        spots = mth("MULTIPLY", step(noise(.045 * s, 10, rough=.75), .74 - .06 * p["wear"], .755 - .06 * p["wear"]), .9)
        scr = mth("MULTIPLY", step(noise(.02 * s, 3, (1, .06, 1)), .74, .78), .35 * p["wear"])
        chip = mth("MAXIMUM", mth("MAXIMUM", chip, spots), scr)
        c = mix(chip, c, (*kit.lin(p.get("under", "#777777")), 1))
        rough = mix(chip, rough, .42, True)
        metal = mix(chip, float(metal), .85, True)
    if p.get("streak"):
        n = mth("MULTIPLY", step(noise(.022 * s, 5, (1, 1, .16)), .5, .8), step(noise(.11 * s, 3), .55, .72))      # runs only here and there, otherwise it looks like wood
        sep = N("ShaderNodeSeparateXYZ")
        L(geo.outputs["Normal"], sep.inputs[0])
        side = mth("SUBTRACT", 1, mth("ABSOLUTE", sep.outputs[2]))
        f = mth("MULTIPLY", mth("MULTIPLY", n, side), p["streak"] * .8)
        c = mix(f, c, (*kit.lin("#2A231C"), 1))
        rough = mix(f, rough, .75, True)
    if p.get("dust"):
        sep = N("ShaderNodeSeparateXYZ")
        L(geo.outputs["Normal"], sep.inputs[0])
        ao = N("ShaderNodeAmbientOcclusion")
        ao.samples = 4
        ao.inputs["Distance"].default_value = .05 * s
        cav = step(mth("SUBTRACT", 1, ao.outputs["AO"]), .25, .8)
        up = mth("MULTIPLY", step(sep.outputs[2], .3, 1), step(noise(.12 * s, 6), .35, .7))
        pos = N("ShaderNodeSeparateXYZ")
        L(geo.outputs["Position"], pos.inputs[0])
        low = mth("MULTIPLY", mth("SUBTRACT", 1, step(pos.outputs[2], .02 * s, .55 * s)), step(noise(.09 * s, 7), .3, .62)) if m.get("low") else 0.0
        f = mth("MULTIPLY", mth("MAXIMUM", mth("MAXIMUM", mth("MULTIPLY", cav, .8), up), low), p["dust"])
        c = mix(f, c, (*kit.lin("#6E6250"), 1))
        rough = mix(f, rough, .92, True)
        metal = mix(f, metal if not isinstance(metal, (int, float)) else float(metal), 0.0, True)
    L(c, b.inputs["Base Color"])
    L(rough, b.inputs["Roughness"])
    if not isinstance(metal, (int, float)):
        L(metal, b.inputs["Metallic"])
    if p.get("coat"):
        b.inputs["Coat Weight"].default_value = p["coat"]
        b.inputs["Coat Roughness"].default_value = .06
    if p.get("film"):
        b.inputs["Thin Film Thickness"].default_value = p["film"]
        b.inputs["Thin Film IOR"].default_value = 1.7
    if p.get("bump"):
        bp = N("ShaderNodeBump")
        bp.inputs["Strength"].default_value = p["bump"]
        bp.inputs["Distance"].default_value = p.get("grain", .003) * .6
        L(noise(p.get("grain", .003), 3), bp.inputs["Height"])
        L(bp.outputs[0], b.inputs["Normal"])


# ------------------------------------------------------------------------------------------------ solids
def finish(ob, bevel=.003, seg=2, angle=32):
    """Bevel hard edges with clean shading. Call it last, after any cuts."""
    if bevel:
        m = ob.modifiers.new("b", "BEVEL")
        m.width, m.segments, m.limit_method, m.angle_limit = bevel, seg, "ANGLE", math.radians(angle)
        m.harden_normals = True
        m.use_clamp_overlap = True
        t = ob.modifiers.new("t", "TRIANGULATE")         # large concave faces came out with black slits otherwise
        t.min_vertices, t.ngon_method, t.keep_custom_normals = 5, "BEAUTY", True
    return _apply(ob)


def _apply(ob):
    dg = C.evaluated_depsgraph_get()
    dg.update()
    me = D.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    ob.modifiers.clear()
    old, ob.data = ob.data, me
    if old.users == 0:
        D.meshes.remove(old)
    return ob


def cut(ob, *cutters, bevel=.003, op="DIFFERENCE"):
    """Boolean cutters out of ob (cutters are consumed), then bevel. Make ob and the cutters with bevel=0."""
    col = D.collections.new("cut")
    for c in cutters:
        col.objects.link(c)
    m = ob.modifiers.new("c", "BOOLEAN")
    m.operation, m.solver, m.operand_type, m.collection = op, "EXACT", "COLLECTION", col
    _apply(ob)
    for c in cutters:
        for p in S.parts.values():
            if c in p["objs"]:
                p["objs"].remove(c)
        D.objects.remove(c)
    D.collections.remove(col)
    return finish(ob, bevel) if bevel else ob


def box(size, loc, material, rot=(0, 0, 0), bevel=.003):
    ob = kit.box(size, loc, material, rot=rot, bevel=0)
    return finish(ob, min(bevel, min(size) * .3)) if bevel else ob


def prism(profile, width, material, axis="x", at=0.0, bevel=.003, taper=1.0):
    """Extruded outline; axis x: (y, z) points, axis y: (x, z), axis z: (x, y)."""
    ob = kit.prism(profile, width, material, axis=axis, at=at, bevel=0, taper=taper)
    return finish(ob, bevel) if bevel else ob


def beam(p1, p2, s1, s2, material, up=(0, 0, 1), bevel=.003):
    ob = kit.beam(p1, p2, s1, s2, material, up=up, bevel=0)
    return finish(ob, bevel) if bevel else ob


def disc(loc, axis, r, w, material, seg=40, bevel=.002):
    a = Vector(axis).normalized() * w / 2
    ob = kit.rod(Vector(loc) - a, Vector(loc) + a, r, material, seg=seg, bevel=0)
    return finish(ob, min(bevel, w * .3, r * .3)) if bevel else ob


# ------------------------------------------------------------------------------------------------ machine parts
def screw(loc, normal, r=.006, material="gunmetal"):
    """Low socket-head screw with a real hex recess."""
    n = Vector(normal).normalized()
    m = frame(Vector(loc), Vector(loc) + n)
    bm, inner = bmesh.new(), bmesh.new()
    a = [k * math.pi / 12 for k in range(24)]
    hx = [.64 * r * math.cos(math.pi / 6) / math.cos((q % (math.pi / 3)) - math.pi / 6) for q in a]          # distance to a hexagon's side
    at = lambda b, rad, z: [b.verts.new(m @ V(q * math.cos(t), q * math.sin(t), z * r)) for q, t in zip(rad, a)]  # noqa: E731
    rings = [at(bm, [r] * 24, -.1), at(bm, [r] * 24, .62), at(bm, [r * .90] * 24, .75), at(bm, hx, .75)]
    sock = [at(inner, hx, .75), at(inner, hx, .40)]
    for b, rr in ((bm, rings), (inner, sock)):
        for p, q in zip(rr, rr[1:]):
            for k in range(24):
                f = b.faces.new((p[k], p[(k + 1) % 24], q[(k + 1) % 24], q[k]))
    inner.faces.new(sock[1])
    kit._finish(bm, material)
    kit._finish(inner, "polymer")


def hexbolt(loc, normal, r=.012, material="steel"):
    disc(Vector(loc) + Vector(normal).normalized() * r * .08, normal, r * 1.35, r * .16, material, seg=20, bevel=0)
    rod(Vector(loc) + Vector(normal).normalized() * r * .16, Vector(loc) + Vector(normal).normalized() * r * .85, r, material, seg=6)


def ring_of(fn, loc, axis, R, n, start=0.0, **kw):
    """Place fn(point, axis, ...) n times on a circle, e.g. ring_of(screw, c, axis, .05, 8, r=.004)."""
    m = frame(Vector(loc), Vector(loc) + Vector(axis))
    for i in range(n):
        a = start + 2 * math.pi * i / n
        fn(m @ V(R * math.cos(a), R * math.sin(a), 0), axis, **kw)


def actuator(loc, axis, r, w, body="anodized", face="alu", fins=True):
    """Geared joint motor: finned housing, bolted output flange, encoder cap."""
    c, a = Vector(loc), Vector(axis).normalized()
    prof = [(r * .86, -w / 2), (r * .92, -w / 2 + w * .04)]
    if fins:
        k = 7
        for i in range(k):
            z0 = -w * .40 + i * w * .50 / k
            prof += [(r, z0), (r, z0 + w * .25 / k), (r * .92, z0 + w * .27 / k), (r * .92, z0 + w * .48 / k)]
    prof += [(r, w * .14), (r, w * .40), (r * .95, w * .44), (r * .95, w / 2)]
    lathe(prof, c, a, body, seg=48, angle=28)
    disc(c + a * (w / 2 + r * .03), a, r * .80, r * .08, face, seg=48)
    ring_of(screw, c + a * (w / 2 + r * .07), a, r * .64, 10, r=r * .065)
    disc(c + a * (w / 2 + r * .08), a, r * .36, r * .06, body, seg=32)
    disc(c - a * (w / 2 + r * .03), a, r * .70, r * .10, body, seg=40)
    ring_of(screw, c - a * (w / 2 + r * .08), -a, r * .58, 6, r=r * .05)


def cylinder(p1, p2, r, split=.58, barrel="steel", rodmat="chrome"):
    """Hydraulic ram: barrel with end caps, gland, port fittings, chrome rod and clevis eyes."""
    a, b = Vector(p1), Vector(p2)
    d = (b - a).normalized()
    m = a.lerp(b, split)
    rod(a + d * r * 1.2, m, r, barrel, seg=32)
    for q, w in ((a + d * r * 1.5, r * .9), (m - d * r * .5, r * 1.1)):
        disc(q, d, r * 1.16, w, barrel, seg=32)
    lathe([(r * .9, 0), (r * .9, r * .4), (r * .62, r * .55)], m, d, "gunmetal", seg=32)
    rod(m, b - d * r, r * .5, rodmat, seg=28)
    side = d.cross(V(1, 0, 0) if abs(d.x) < .8 else V(0, 0, 1)).normalized()
    for q in (a, b):
        disc(q, side, r * .95, r * 1.1, "castiron", seg=28)
        disc(q, side, r * .45, r * 1.7, "steel", seg=20)
    up = d.cross(side)
    for q in (a + d * r * 1.7, m - d * r * .6):
        rod(q, q + up * r * 1.6, r * .28, "steel", seg=6)
    return a + d * r * 1.7 + up * r * 1.6, m - d * r * .6 + up * r * 1.6     # hose ports


def hose(pts, r=.009, material="cablejacket", crimp="steel"):
    """Hydraulic or power hose with crimped end fittings."""
    P = [Vector(p) for p in pts]
    cable(P, r, material, res=8)
    for a, b in ((P[0], P[1]), (P[-1], P[-2])):
        d = (b - a).normalized()
        rod(a - d * r * .5, a + d * r * 3.2, r * 1.32, crimp, seg=16)
        rod(a - d * r * 1.6, a + d * r * .2, r * 1.7, crimp, seg=6)


def loom(pts, n=5, r=.004, spread=.007, ties=True, seed=1):
    """Bundle of cables following one path, with tie wraps."""
    rng = random.Random(seed)
    P = [Vector(p) for p in pts]
    for k in range(n):
        o = V(rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)) * spread
        cable([p + o + V(rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)) * spread * .35 for p in P],
              r * rng.uniform(.75, 1.2), "cablejacket" if k % 4 else "rubber", res=8)
    if ties:
        for a, b in zip(P[:-1], P[1:]):
            q = a.lerp(b, .5)
            torus(q, b - a, spread * 1.25 + r, r * .35, "polymer", seg=16, rseg=5)


def optic(loc, direction, r, depth=None, material="anodized"):
    """Camera: knurled barrel, stepped black throat and coated glass. No glow, so it reads as a real lens."""
    d = Vector(direction).normalized()
    h = depth or r * 1.6
    lathe([(r * .92, -h), (r, -h * .9), (r, -h * .55), (r * .95, -h * .5), (r, -h * .45), (r, -r * .06), (r * .96, 0), (r * .86, 0), (r * .80, -r * .10),
           (r * .72, -r * .12), (r * .70, -r * .24), (0, -r * .24)], loc, d, material, seg=48, angle=25)
    lathe([(r * .69, -r * .22), (r * .55, -r * .10), (r * .30, -r * .03), (0, -r * .01)], loc, d, "lensblue", seg=40, angle=80)


def rail(p1, p2, normal, w=.021, material="anodized"):
    """Picatinny rail."""
    a, b, n = Vector(p1), Vector(p2), Vector(normal).normalized()
    L = (b - a).length
    beam(a + n * .002, b + n * .002, (w * .74, .004), (w * .74, .004), material, up=n, bevel=0)
    k = int(L / .010)
    for i in range(k):
        q = a.lerp(b, (i + .5) / k)
        d = (b - a).normalized() * .0026
        beam(q - d + n * .0063, q + d + n * .0063, (w, .0048), (w, .0048), material, up=n, bevel=.0007)


def grille(loc, w, h, n, normal=(0, -1, 0), up=(0, 0, 1), depth=.02, material="gunmetal", back="polymer"):
    """Recessed louvre panel."""
    nrm, u = Vector(normal).normalized(), Vector(up).normalized()
    x = u.cross(nrm).normalized()
    c = Vector(loc)
    m = Matrix((x, -nrm, u)).transposed().to_4x4()
    m.translation = c
    e = [math.degrees(t) for t in m.to_euler()]
    box((w, .002, h), c - nrm * depth, back, rot=e, bevel=0)
    for sx in (-1, 1):
        box((.008, depth, h + .016), c + x * sx * (w / 2 + .004) - nrm * depth / 2, material, rot=e, bevel=.001)
    for sz in (-1, 1):
        box((w + .016, depth, .008), c + u * sz * (h / 2 + .004) - nrm * depth / 2, material, rot=e, bevel=.001)
    for i in range(n):
        q = c + u * ((i + .5) / n - .5) * h - nrm * depth * .45
        r = (m.to_3x3() @ Euler((math.radians(-38), 0, 0)).to_matrix()).to_euler()
        box((w, depth * .9, .0022), q, material, rot=[math.degrees(t) for t in r], bevel=0)


def weld(pts, r=.004, material="steel"):
    """Bead of overlapping weld ripples along a polyline."""
    P = [Vector(p) for p in pts]
    bm = bmesh.new()
    for a, b in zip(P, P[1:]):
        L = (b - a).length
        k = max(2, int(L / (r * .9)))
        for i in range(k):
            m = frame(a.lerp(b, i / k), b + (b - a) * .01) @ Matrix.Diagonal((r, r, r * 1.1, 1))
            bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1, matrix=m)
    kit._finish(bm, material, angle=80)


def tread(loc, axis, r, w, lugs=22, material="rubber", hub="anodized"):
    """Off-road tyre on a bolted rim."""
    c, a = Vector(loc), Vector(axis).normalized()
    lathe([(r * .58, -w * .42), (r * .66, -w * .5), (r * .86, -w * .5), (r * .95, -w * .42), (r * .965, 0), (r * .95, w * .42), (r * .86, w * .5),
           (r * .66, w * .5), (r * .58, w * .42), (r * .58, -w * .42)], c, a, material, seg=56, angle=40)
    m = frame(c, c + a)
    for i in range(lugs):
        for s in (-1, 1):
            t = 2 * math.pi * (i + (.25 if s > 0 else -.25)) / lugs
            u, tan = V(math.cos(t), math.sin(t), 0), V(-math.sin(t), math.cos(t), 0)
            p0, p1 = m @ (u * r * .965 + V(0, 0, s * w * .04)), m @ (u * r * .93 + tan * r * .05 * s + V(0, 0, s * w * .50))
            beam(p0, p1, (r * .085, r * .075), (r * .11, r * .09), material, up=(m.to_3x3() @ u), bevel=r * .008)
    lathe([(r * .60, -w * .40), (r * .62, -w * .44), (r * .57, -w * .46), (r * .52, -w * .20), (r * .24, -w * .12), (r * .22, w * .12), (r * .52, w * .20),
           (r * .57, w * .46), (r * .62, w * .44), (r * .60, w * .40), (r * .60, -w * .40)], c, a, hub, seg=48, angle=30)
    for s in (-1, 1):
        disc(c + a * s * w * .16, a, r * .24, w * .16, hub)
        ring_of(hexbolt, c + a * s * w * .24, a * s, r * .165, 6, r=r * .03)


def rotor(loc, r, blades=2, pitch=.35, chord=.11, axis=(0, 0, 1), material="carbon", phase=.4, blur=False):
    """Twisted propeller."""
    c = Vector(loc)
    m = frame(c, c + Vector(axis))
    for b in range(blades):
        a = phase + 2 * math.pi * b / blades
        secs = []
        bm = bmesh.new()
        n = 12
        for i in range(n + 1):
            t = .08 + .92 * i / n
            ch = r * chord * (1.35 * math.sin(min(1, t * 1.6) * math.pi / 2) * (1 - .55 * t ** 3))
            tw = pitch * (1.25 - .85 * t)
            ring = []
            for k in range(8):
                q = 2 * math.pi * k / 8
                x, z = ch * .5 * math.cos(q), ch * .055 * math.sin(q) * (1.6 - t)
                y = x * math.cos(tw) - z * math.sin(tw)
                h = x * math.sin(tw) + z * math.cos(tw)
                ring.append(bm.verts.new(m @ V(math.cos(a) * r * t - math.sin(a) * y, math.sin(a) * r * t + math.cos(a) * y, h)))
            secs.append(ring)
        for p, q in zip(secs, secs[1:]):
            for k in range(8):
                j = (k + 1) % 8
                bm.faces.new((p[k], p[j], q[j], q[k]))
        bm.faces.new(secs[0])
        bm.faces.new(secs[-1])
        kit._finish(bm, material, angle=50)
    lathe([(r * .09, -.012), (r * .09, .010), (r * .05, .022), (0, .024)], c, axis, "anodized", seg=24)


def stencil(s, loc, size, material, normal=(0, -1, 0), up=(0, 0, 1)):
    """Small painted marking lying on a flat face with the given outward normal."""
    n, u = Vector(normal).normalized(), Vector(up).normalized()
    x = u.cross(n).normalized()
    m = Matrix((x, -n, n.cross(x))).transposed().to_4x4()
    kit.text(s, loc, size, material, rot=[math.degrees(t) for t in m.to_euler()], depth=.0004)


# ------------------------------------------------------------------------------------------------ stage and render
FOG = "#A9ADAC"


def begin():
    kit.reset()
    for k in list(kit.SPEC):
        pass
    C.scene.render.engine = "CYCLES"


def _stage(size, lo, floating):
    sc = C.scene
    kit._cycles(64)
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces, sc.cycles.diffuse_bounces, sc.cycles.glossy_bounces = 5, 3, 3
    sc.view_settings.view_transform, sc.view_settings.look = "AgX", "AgX - Medium High Contrast"
    sc.view_settings.exposure = .1
    w = D.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    N, L = nt.nodes.new, nt.links.new
    bg = nt.nodes["Background"]
    sky = N("ShaderNodeTexSky")
    new = "MULTIPLE_SCATTERING" in sky.bl_rna.properties["sky_type"].enum_items.keys()
    sky.sky_type = "MULTIPLE_SCATTERING" if new else "NISHITA"          # 5.x and 4.x have different names for it
    sky.sun_disc = False
    sky.sun_elevation, sky.sun_rotation = math.radians(16), math.radians(150)
    sky.air_density = 1.2
    setattr(sky, "aerosol_density" if new else "dust_density", 3.0)
    # broken cloud over the sky gives metal something to reflect
    tc, mp, cl, rp, mx = N("ShaderNodeTexCoord"), N("ShaderNodeMapping"), N("ShaderNodeTexNoise"), N("ShaderNodeValToRGB"), N("ShaderNodeMix")
    mp.inputs["Scale"].default_value = (1, 1, 3.2)
    cl.inputs["Scale"].default_value, cl.inputs["Detail"].default_value = 2.1, 7
    L(tc.outputs["Generated"], mp.inputs[0])
    L(mp.outputs[0], cl.inputs[0])
    L(cl.outputs[0], rp.inputs[0])
    rp.color_ramp.elements[0].position, rp.color_ramp.elements[1].position = .30, .62
    mx.data_type = "RGBA"
    L(rp.outputs[0], mx.inputs[0])
    hs = N("ShaderNodeVectorMath")
    hs.operation = "SCALE"
    hs.inputs["Scale"].default_value = .16
    grey = N("ShaderNodeHueSaturation")
    grey.inputs["Saturation"].default_value = .45
    L(sky.outputs[0], grey.inputs["Color"])
    L(grey.outputs[0], hs.inputs[0])
    L(hs.outputs[0], mx.inputs[6])
    mx.inputs[7].default_value = (.95, .93, .90, 1)
    L(mx.outputs[2], bg.inputs[0])
    bg.inputs[1].default_value = .85
    cam = N("ShaderNodeBackground")
    cam.inputs[0].default_value = (*kit.lin(FOG), 1)
    lp, ms = N("ShaderNodeLightPath"), N("ShaderNodeMixShader")
    L(lp.outputs["Is Camera Ray"], ms.inputs[0])
    L(bg.outputs[0], ms.inputs[1])
    L(cam.outputs[0], ms.inputs[2])
    L(ms.outputs[0], nt.nodes["World Output"].inputs[0])
    for name, e, col, d, ang in (("sun", 3.6, (1, .88, .72), (.80, .42, -.62), 1.2), ("fill", .7, (.75, .85, 1), (-.7, .5, -.3), 25)):
        l = D.lights.new(name, "SUN")
        l.energy, l.color, l.angle = e, col, math.radians(ang)
        o = D.objects.new(name, l)
        sc.collection.objects.link(o)
        o.rotation_euler = Vector(d).to_track_quat("-Z", "Y").to_euler()
    # wet gravel and silt, flat in the distance, with real relief near the model
    z = lo.z - .10 * size if floating else 0
    s = size
    me = D.meshes.new("ground")
    me.from_pydata([(-s * 60, -s * 60, 0), (s * 60, -s * 60, 0), (s * 60, s * 60, 0), (-s * 60, s * 60, 0)], [], [(0, 1, 2, 3)])
    g = D.objects.new("ground", me)
    g.location.z = z
    sc.collection.objects.link(g)
    m = D.materials.new("ground")
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = nt.nodes["Principled BSDF"]
    tc = N("ShaderNodeTexCoord")

    def noise(size_, detail, rough=.6):
        n = N("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value = 1 / size_, detail, rough
        L(tc.outputs["Object"], n.inputs[0])
        return n.outputs[0]

    def rng(v, a, b_, c=0.0, d=1.0):
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        L(v, n.inputs[0])
        for i, q in enumerate((a, b_, c, d)):
            n.inputs[i + 1].default_value = q
        return n.outputs[0]
    k = max(s, .6)
    wet = rng(noise(k * .55, 6), .50, .60)
    cr = N("ShaderNodeValToRGB")
    L(noise(k * .06, 12, .7), cr.inputs[0])
    cr.color_ramp.elements[0].position, cr.color_ramp.elements[1].position = .30, .72
    cr.color_ramp.elements[0].color, cr.color_ramp.elements[1].color = (*kit.lin("#4A443A"), 1), (*kit.lin("#857B69"), 1)
    mxx = N("ShaderNodeMix")
    mxx.data_type = "RGBA"
    L(wet, mxx.inputs[0])
    L(cr.outputs[0], mxx.inputs[6])
    mxx.inputs[7].default_value = (*kit.lin("#2F2B25"), 1)
    L(mxx.outputs[2], b.inputs["Base Color"])
    L(rng(noise(k * .55, 6), .50, .62, .88, .10), b.inputs["Roughness"])
    bp = N("ShaderNodeBump")
    bp.inputs["Distance"].default_value = k * .02
    inv = N("ShaderNodeMath")
    inv.operation = "SUBTRACT"
    inv.inputs[0].default_value = 1
    L(wet, inv.inputs[1])
    L(inv.outputs[0], bp.inputs["Strength"])
    L(noise(k * .035, 10, .72), bp.inputs["Height"])
    L(bp.outputs[0], b.inputs["Normal"])
    geo, ln = N("ShaderNodeNewGeometry"), N("ShaderNodeVectorMath")
    ln.operation = "LENGTH"
    L(geo.outputs["Position"], ln.inputs[0])
    fog, mix = N("ShaderNodeEmission"), N("ShaderNodeMixShader")
    fog.inputs[0].default_value = (*kit.lin(FOG), 1)
    L(rng(ln.outputs["Value"], s * .9, s * 5), mix.inputs[0])
    L(b.outputs[0], mix.inputs[1])
    L(fog.outputs[0], mix.inputs[2])
    L(mix.outputs[0], nt.nodes["Material Output"].inputs[0])
    me.materials.append(m)
    # loose stones
    r = random.Random(4)
    bm = bmesh.new()
    for _ in range(260):
        a, d = r.random() * 6.28, s * (.15 + 1.3 * r.random() ** .7)
        q = s * .004 * (1 + 3.5 * r.random() ** 4)
        mt = Matrix.Translation((d * math.cos(a), d * math.sin(a), q * .1)) @ Euler((r.random() * 6, r.random() * 6, r.random() * 6)).to_matrix().to_4x4()
        bmesh.ops.create_icosphere(bm, subdivisions=2, radius=q, matrix=mt @ Matrix.Diagonal((1, r.uniform(.6, .95), r.uniform(.4, .7), 1)))
    me = D.meshes.new("stones")
    bm.to_mesh(me)
    for p in me.polygons:
        p.use_smooth = True
    LIB["_stone"] = dict(col="#6B655A", rough=.85, dust=.5, grain=.01 * k, bump=.4, rv=.2)
    sm = D.materials.new("_stone")
    sm.use_nodes = True
    _build(sm, k)
    me.materials.append(sm)
    so = D.objects.new("stones", me)
    so.location.z = z
    sc.collection.objects.link(so)


def render(path, view=(-.62, -1, .26), size=(1200, 900), samples=64, scale=1.0, floating=False, lens=75, margin=1.08, dof=True, keep=None, setup=False):
    """Render whatever has been built since begin(). view points from the model toward the camera (front is -Y).
    scale sizes the paint wear (1.0 for a 2 m robot, about .25 for a weapon). keep=[part names] renders only those."""
    sc = C.scene
    objs = [o for n, p in S.parts.items() for o in p["objs"] if keep is None or n in keep]
    lo = Vector([min((o.matrix_world @ v.co)[i] for o in objs for v in o.data.vertices) for i in range(3)])
    hi = Vector([max((o.matrix_world @ v.co)[i] for o in objs for v in o.data.vertices) for i in range(3)])
    if "sun" not in D.objects:
        for m in list(D.materials):
            if m.name in LIB:
                m["low"] = 0 if floating else 1
                m.use_nodes = True
                _build(m, scale)
        _stage((hi - lo).length, lo, floating)
    if setup:                                   # materials and stage only, match.py renders afterwards
        return tuple(round(v, 4) for v in lo), tuple(round(v, 4) for v in hi)
    d = Vector(view).normalized()
    q = d.to_track_quat("Z", "Y")
    cam = D.cameras.new("cam")
    cam.lens = lens
    co = D.objects.new("cam", cam)
    sc.collection.objects.link(co)
    co.rotation_euler = q.to_euler()
    w, h = size
    asp = max(w, h) / w, max(w, h) / h
    cen, inv, k = (lo + hi) / 2, q.to_matrix().transposed(), 18 / lens / margin
    pts = [inv @ (o.matrix_world @ v.co - cen) for o in objs for v in o.data.vertices]
    for _ in range(4):
        dist = max(max(abs(p.x) * asp[0], abs(p.y) * asp[1]) / k + p.z for p in pts)
        f = [(p.x / (dist - p.z), p.y / (dist - p.z)) for p in pts]
        sx = (max(a for a, _ in f) + min(a for a, _ in f)) / 2 * dist
        sy = (max(b for _, b in f) + min(b for _, b in f)) / 2 * dist
        pts = [V(p.x - sx, p.y - sy, p.z) for p in pts]
        cen = cen + q @ V(sx, sy, 0)
    co.location = cen + d * dist
    cam.clip_start, cam.clip_end = dist * .01, dist * 200
    if dof:
        cam.dof.use_dof = True
        cam.dof.focus_distance = dist - max(p.z for p in pts) * .45
        cam.dof.aperture_fstop = max(2.0, 30 * (hi - lo).length / dist * .28 / max((hi - lo).length, .2))
    sc.camera = co
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.cycles.samples = samples
    sc.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    D.objects.remove(co)
    return tuple(round(v, 2) for v in hi - lo)
