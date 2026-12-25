"""Hard-surface kit for the robot extraction shooter mockups: primitives, worn-paint materials, atlas bake,
GLB export and preview renders, all in bpy.

Conventions (same as the engine's other model kits): metres, Z up. Models are drawn facing Blender -Y and turned
half round when they are assembled, so the GLB is +Y up and faces -Z, the engine's forward. Origin at the feet.

Every primitive is created in world space and joins the current part. A part becomes one named node in the GLB with
its origin at its pivot, so limbs can be rotated and armour plates can be hidden when they are shot off.
"""
import math
import os

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
from mathutils import Euler, Matrix, Vector

C = bpy.context
D = bpy.data

# WRACKLINE palette (design document, art direction)
PALETTE = {
    "green": "#C5CCBD", "red": "#8A3B2A", "barnacle": "#D8D2C2", "weed": "#2E3A2C", "ochre": "#D19A24",
    "dark": "#23292B", "amber": "#FFAE3B", "steel": "#7B8080", "rubber": "#17191A", "black": "#1C1E1E",
    "brass": "#94723A", "soot": "#1E1B19", "teal": "#4E7377", "rope": "#A58F66", "canvas": "#6E6549",
    "oilskin": "#B98A22", "wader": "#39423A", "knit": "#5A5F63", "leather": "#4A3526", "skin": "#A87B5E",
    "glass": "#0D1316", "wood": "#6B4A30", "flag": "#C4452C",
}


def lin(h):
    h = h.lstrip("#")
    out = []
    for i in (0, 2, 4):
        c = int(h[i:i + 2], 16) / 255.0
        out.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return tuple(out)


# material name -> (palette colour, roughness, metallic, wear 0..1, dirt 0..1, emission strength)
SPEC = {
    # "hull" is the painted plate every machine wears: chalk green above its waterline, antifouling red below
    "hull": ("green", .62, 0, 1, .8, 0), "green": ("green", .6, 0, 1, .8, 0), "red": ("red", .66, 0, 1, .8, 0),
    "ochre": ("ochre", .58, 0, .9, .7, 0), "teal": ("teal", .65, 0, 1, 1, 0),
    "black": ("black", .6, 0, .6, .6, 0), "dark": ("dark", .5, .35, .7, .6, 0),
    "steel": ("steel", .38, .85, .3, .7, 0), "brass": ("brass", .4, .8, .3, .7, 0),
    "rubber": ("rubber", .85, 0, 0, .7, 0), "soot": ("soot", .9, .1, .5, .5, 0),
    "glass": ("glass", .12, 0, 0, .1, 0), "amber": ("amber", .4, 0, 0, 0, 1.5),
    "barnacle": ("barnacle", .9, 0, 0, .5, 0), "weed": ("weed", .5, 0, 0, .2, 0),
    "rope": ("rope", .95, 0, 0, .7, 0), "canvas": ("canvas", .95, 0, 0, .7, 0), "wood": ("wood", .7, 0, .2, .6, 0),
    "oilskin": ("oilskin", .42, 0, 0, .6, 0), "wader": ("wader", .5, 0, 0, .6, 0), "knit": ("knit", .95, 0, 0, .5, 0),
    "leather": ("leather", .7, 0, .25, .5, 0), "skin": ("skin", .6, 0, 0, .1, 0), "flag": ("flag", .9, 0, 0, .4, 0),
}


class State:
    parts = {}      # name -> dict(objs, pivot, parent)
    current = None
    empties = []    # (name, location, parent part)


S = State()


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    S.parts = {}
    S.current = None
    S.empties = []
    part("body")


def part(name, pivot=(0, 0, 0), parent=None):
    """Start (or go back to) a part. Everything made next belongs to it."""
    if name not in S.parts:
        S.parts[name] = dict(objs=[], pivot=Vector(pivot), parent=parent if name != "body" else None)
    S.current = name


def empty(name, loc, parent=None):
    """Marker node, e.g. "eye" where the machine sees from and "muzzle" where shots leave."""
    S.empties.append((name, Vector(loc), parent or S.current))


def mat(name):
    if name in D.materials:
        return D.materials[name]
    m = D.materials.new(name)
    m.use_nodes = True
    return m


# ------------------------------------------------------------------------------------------------ mesh helpers
def _finish(bm, material, bevel=0.0, seg=2, angle=35, mats=None):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bevel > 0:
        edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(25)]
        bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=seg, profile=0.6, affect="EDGES", clamp_overlap=True)
    me = D.meshes.new("m")
    bm.to_mesh(me)
    bm.free()
    for m in (mats or [material]):
        me.materials.append(mat(m))
    for p in me.polygons:
        p.use_smooth = True
    me.set_sharp_from_angle(angle=math.radians(angle))
    ob = D.objects.new("o", me)
    C.scene.collection.objects.link(ob)
    S.parts[S.current]["objs"].append(ob)
    return ob


def _rot(rot):
    return Euler([math.radians(a) for a in rot], "XYZ").to_matrix().to_4x4()


def frame(p1, p2, up=(0, 0, 1)):
    """Matrix whose local Z runs from p1 to p2 and whose local Y is as close to `up` as possible."""
    p1, p2 = Vector(p1), Vector(p2)
    z = (p2 - p1).normalized()
    u = Vector(up)
    if abs(z.dot(u)) > 0.98:
        u = Vector((0, -1, 0)) if abs(z.y) < 0.98 else Vector((1, 0, 0))
    x = u.cross(z).normalized()
    y = z.cross(x)
    m = Matrix((x, y, z)).transposed().to_4x4()
    m.translation = p1
    return m


def box(size, loc, material, rot=(0, 0, 0), bevel=0.012, seg=2):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation(loc) @ _rot(rot) @ Matrix.Diagonal((*size, 1)))
    return _finish(bm, material, bevel, seg)


def beam(p1, p2, s1, s2, material, up=(0, 0, 1), bevel=0.012):
    """Tapered bar from p1 (cross-section s1 = (width, height)) to p2 (s2); height follows `up`."""
    m = frame(p1, p2, up)
    L = (Vector(p2) - Vector(p1)).length
    bm = bmesh.new()
    rings = []
    for (w, h), z in ((s1, 0), (s2, L)):
        rings.append([bm.verts.new(m @ Vector((x * w / 2, y * h / 2, z)))
                      for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
    bm.faces.new(rings[0])
    bm.faces.new(rings[1])
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new((rings[0][i], rings[0][j], rings[1][j], rings[1][i]))
    return _finish(bm, material, bevel)


def prism(profile, width, material, axis="x", at=0.0, bevel=0.015, taper=1.0):
    """Extrude a 2D outline. axis x: points are (y, z); axis y: (x, z); axis z: (x, y). Centred on `at`.
    taper scales the outline about its centre at both ends to round a slab off."""
    n = len(profile)
    cx = sum(p[0] for p in profile) / n
    cy = sum(p[1] for p in profile) / n

    def pt(a, b, w):
        return {"x": (w, a, b), "y": (a, w, b), "z": (a, b, w)}[axis]
    bm = bmesh.new()
    if taper == 1.0:
        layers = [(-.5, 1), (.5, 1)]
    else:
        layers = [(-.5, taper), (-.32, 1), (.32, 1), (.5, taper)]
    rings = [[bm.verts.new(pt(cx + (a - cx) * k, cy + (b - cy) * k, at + w * width)) for a, b in profile]
             for w, k in layers]
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    for r0, r1 in zip(rings, rings[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
    return _finish(bm, material, bevel)


def rod(p1, p2, r, material, r2=None, seg=20, bevel=0.0):
    r2 = r if r2 is None else r2
    m = frame(p1, p2)
    L = (Vector(p2) - Vector(p1)).length
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r2, depth=L,
                          matrix=m @ Matrix.Translation((0, 0, L / 2)))
    return _finish(bm, material, bevel, angle=40)


def disc(loc, axis, r, w, material, seg=24, bevel=0.008):
    a = Vector(axis).normalized() * w / 2
    return rod(Vector(loc) - a, Vector(loc) + a, r, material, seg=seg, bevel=bevel)


def lathe(profile, loc, axis, material, seg=32, bevel=0.0, angle=35):
    """profile: (radius, height along axis) from start to end; open ends are capped."""
    m = frame(loc, Vector(loc) + Vector(axis))
    bm = bmesh.new()
    rings = []
    for r, z in profile:
        if r < 1e-5:
            rings.append([bm.verts.new(m @ Vector((0, 0, z)))])
        else:
            rings.append([bm.verts.new(m @ Vector((r * math.cos(2 * math.pi * i / seg),
                                                   r * math.sin(2 * math.pi * i / seg), z))) for i in range(seg)])
    for a, b in zip(rings, rings[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            vs = [a[i % len(a)], a[j % len(a)], b[j % len(b)], b[i % len(b)]]
            vs = list(dict.fromkeys(vs))
            if len(vs) > 2:
                bm.faces.new(vs)
    if tuple(profile[0]) == tuple(profile[-1]):          # closed outline: a ring with a hole through it
        bmesh.ops.remove_doubles(bm, verts=rings[0] + rings[-1], dist=1e-6)
    else:
        for r in (rings[0], rings[-1]):
            if len(r) > 1:
                bm.faces.new(r)
    return _finish(bm, material, bevel, angle=angle)


def torus(loc, axis, R, r, material, seg=40, rseg=10, squash=1.0):
    m = frame(loc, Vector(loc) + Vector(axis))
    bm = bmesh.new()
    rings = []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        rings.append([bm.verts.new(m @ Vector(((R + r * math.cos(b)) * math.cos(a), (R + r * math.cos(b)) * math.sin(a),
                                               r * squash * math.sin(b))))
                      for b in (2 * math.pi * k / rseg for k in range(rseg))])
    for i in range(seg):
        a, b = rings[i], rings[(i + 1) % seg]
        for k in range(rseg):
            n = (k + 1) % rseg
            bm.faces.new((a[k], b[k], b[n], a[n]))
    return _finish(bm, material, angle=60)


def ball(loc, r, material, scale=(1, 1, 1), rot=(0, 0, 0), seg=20):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=seg, v_segments=max(8, seg // 2), radius=r,
                              matrix=Matrix.Translation(loc) @ _rot(rot) @ Matrix.Diagonal((*scale, 1)))
    return _finish(bm, material, angle=80)


def loft(sections, material, seg=20, axis_up=(0, 1, 0), power=2.0):
    """Soft tube through sections (centre, rx, ry): cloth, limbs, straps. power > 2 squares the cross-section."""
    pts = [Vector(s[0]) for s in sections]
    bm = bmesh.new()
    rings = []
    for i, (c, rx, ry) in enumerate(sections):
        d = pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]
        m = frame(pts[i], pts[i] + d, axis_up)
        ring = []
        for k in range(seg):
            a = 2 * math.pi * k / seg
            ca, sa = math.cos(a), math.sin(a)
            x = math.copysign(abs(ca) ** (2 / power), ca) * rx
            y = math.copysign(abs(sa) ** (2 / power), sa) * ry
            ring.append(bm.verts.new(m @ Vector((x, y, 0))))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for k in range(seg):
            n = (k + 1) % seg
            bm.faces.new((a[k], a[n], b[n], b[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    return _finish(bm, material, angle=55)


def cable(pts, r, material="rubber", res=6):
    """Catmull-Rom hose through the points."""
    P = [Vector(p) for p in pts]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for i in range(1, len(P) - 2):
        a, b, c, d = P[i - 1:i + 3]
        for k in range(res):
            t = k / res
            out.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                              + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(P[-2])
    return loft([(p, r, r) for p in out], material, seg=8, axis_up=(.13, .21, 1))


# ------------------------------------------------------------------------------------------------ assemblies
def piston(p1, p2, r, split=0.55, sleeve="dark"):
    a, b = Vector(p1), Vector(p2)
    mid = a.lerp(b, split)
    rod(a, mid, r, sleeve, bevel=r * .2)
    rod(a.lerp(b, split - .04), a.lerp(b, split + .03), r * 1.18, "steel")
    rod(mid, b, r * .55, "steel")
    for p in (a, b):
        ball(p, r * 1.15, "dark", seg=12)


def joint(loc, axis, r, w, material="dark", cap="ochre"):
    disc(loc, axis, r, w, material)
    disc(loc, axis, r * .62, w * 1.12, cap)
    disc(loc, axis, r * .28, w * 1.2, "dark", seg=6, bevel=0)


def bolts(loc, axis, R, n, r=0.012, material="steel", start=0.0):
    m = frame(loc, Vector(loc) + Vector(axis))
    for i in range(n):
        a = 2 * math.pi * i / n + start
        p = m @ Vector((R * math.cos(a), R * math.sin(a), 0))
        disc(p, axis, r, r * 1.2, material, seg=6, bevel=0)


def lens(loc, direction, r, hood=0.6, name="eye_lamp"):
    """Eye in a dark hooded housing. The lamp is its own part so the game can turn it from amber to cold white."""
    d = Vector(direction).normalized()
    L = Vector(loc)
    lathe([(r * 1.3, -r * .9), (r * 1.35, 0), (r * 1.35, r * hood), (r * 1.12, r * hood), (r * 1.05, r * .1), (0, r * .1)],
          L, d, "dark")
    host = S.current
    part(name, L, host)
    lathe([(r * .98, r * .1), (r * .92, r * .28), (r * .6, r * .45), (0, r * .52)], L, d, "amber")
    S.current = host


def vent(loc, w, h, n, rot=(0, 0, 0), depth=0.04, material="dark"):
    """Louvres on a face whose outward normal is local -Y."""
    m = Matrix.Translation(loc) @ _rot(rot)
    for i in range(n):
        z = (i + .5) / n * h - h / 2
        p = m @ Vector((0, 0, z))
        e = (m.to_3x3() @ Euler((math.radians(35), 0, 0)).to_matrix()).to_euler()
        box((w, depth, h / n * .45), p, material, rot=[math.degrees(a) for a in e], bevel=0.003, seg=1)


def _clip(poly, w, h):
    for ax, lim, sgn in ((0, w / 2, 1), (0, -w / 2, -1), (1, h / 2, 1), (1, -h / 2, -1)):
        out = []
        for i, p in enumerate(poly):
            q = poly[(i + 1) % len(poly)]
            ip, iq = p[ax] * sgn <= lim * sgn + 1e-9, q[ax] * sgn <= lim * sgn + 1e-9
            if ip:
                out.append(p)
            if ip != iq:
                t = (lim - p[ax]) / (q[ax] - p[ax])
                out.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
        poly = out
        if not poly:
            break
    return poly


def hazard(loc, w, h, rot=(0, 0, 0), pitch=0.16, a="black", b="ochre", thick=0.004):
    """Diagonal stripe panel, outward normal local -Y."""
    m = Matrix.Translation(loc) @ _rot(rot)
    bm = bmesh.new()
    n = int((w + h) / pitch) + 3
    for i in range(-n, n):
        x = i * pitch
        poly = _clip([(x, -h / 2), (x + pitch, -h / 2), (x + pitch + h, h / 2), (x + h, h / 2)], w, h)
        if len(poly) < 3:
            continue
        f = [bm.verts.new(m @ Vector((p[0], -thick, p[1]))) for p in poly]
        g = [bm.verts.new(m @ Vector((p[0], 0, p[1]))) for p in poly]
        faces = [bm.faces.new(f), bm.faces.new(g[::-1])]
        for k in range(len(f)):
            j = (k + 1) % len(f)
            faces.append(bm.faces.new((f[k], f[j], g[j], g[k])))
        for q in faces:
            q.material_index = i % 2
    return _finish(bm, a, mats=[a, b])


def text(s, loc, size, material="ochre", rot=(0, 0, 0), depth=.0015):
    """Stencil text on a face whose outward normal is local -Y."""
    cu = D.curves.new("t", "FONT")
    cu.body = s
    cu.size = size
    cu.align_x = "CENTER"
    cu.align_y = "CENTER"
    cu.extrude = depth
    cu.resolution_u = 5
    tmp = D.objects.new("t", cu)
    C.scene.collection.objects.link(tmp)
    me = D.meshes.new_from_object(tmp.evaluated_get(C.evaluated_depsgraph_get()))
    D.objects.remove(tmp)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(Matrix.Translation(loc) @ _rot(rot) @ _rot((90, 0, 0)))
    for f in bm.faces:
        f.material_index = 0
    return _finish(bm, material)


# ------------------------------------------------------------------------------------------------ worn paint + bake
def _worn_graph(m, scale, line):
    """Emission graph = painted base colour with edge chips, dust on top faces, grime streaks and baked occlusion."""
    colour, rough, metal, wear, dirt, emit = SPEC[m.name]
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out = N("ShaderNodeOutputMaterial")
    em = N("ShaderNodeEmission")
    L(em.outputs[0], out.inputs[0])
    base = (*lin(PALETTE[colour]), 1)
    if emit:
        em.inputs[0].default_value = base
        return

    def math_(op, a, b=None, clamp=True):
        n = N("ShaderNodeMath")
        n.operation = op
        n.use_clamp = clamp
        for i, v in enumerate((a, b)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                L(v, n.inputs[i])
        return n.outputs[0]

    def mix(fac, a, b, mode="MIX"):
        n = N("ShaderNodeMix")
        n.data_type = "RGBA"
        n.blend_type = mode
        fi, ai, bi = n.inputs[0], n.inputs[6], n.inputs[7]
        for sock, v in ((fi, fac), (ai, a), (bi, b)):
            if isinstance(v, (int, float)):
                sock.default_value = v
            elif isinstance(v, tuple):
                sock.default_value = v
            else:
                L(v, sock)
        return n.outputs[2]

    def ramp(v, lo, hi):
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP"
        L(v, n.inputs[0])
        n.inputs[1].default_value, n.inputs[2].default_value = lo, hi
        return n.outputs[0]

    tc = N("ShaderNodeTexCoord")

    def noise(freq, detail=4, stretch=(1, 1, 1)):
        mp = N("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = stretch
        L(tc.outputs["Object"], mp.inputs[0])
        n = N("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = freq / scale
        n.inputs["Detail"].default_value = detail
        L(mp.outputs[0], n.inputs[0])
        return n.outputs[0]

    def paint(b):
        p = mix(ramp(noise(2.2), .35, .7), b, tuple(v * .74 for v in b[:3]) + (1,))
        return mix(math_("MULTIPLY", ramp(noise(14), .5, .75), .2), p, tuple(min(1, v * 1.3 + .02) for v in b[:3]) + (1,))

    c = paint(base)
    if m.name == "hull" and line is not None:
        xyz = N("ShaderNodeSeparateXYZ")
        L(tc.outputs["Object"], xyz.inputs[0])
        wob = math_("MULTIPLY", math_("SUBTRACT", noise(5, 6), .5, clamp=False), .16 * scale, clamp=False)
        h = math_("SUBTRACT", math_("ADD", xyz.outputs[2], wob, clamp=False), line, clamp=False)
        c = mix(ramp(h, -.004 * scale, .004 * scale), paint((*lin(PALETTE["red"]), 1)), c)
        # tide stain just above the line, weed and barnacle crust hugging it from below
        above = math_("MULTIPLY", math_("SUBTRACT", 1, ramp(h, 0, .16 * scale)), ramp(h, 0, .01 * scale))
        c = mix(math_("MULTIPLY", above, math_("ADD", .15, ramp(noise(10), .4, .7))), c, (*lin("#6F7358"), 1))
        near = math_("MULTIPLY", ramp(h, -.22 * scale, -.03 * scale), math_("SUBTRACT", 1, ramp(h, .0, .03 * scale)))
        c = mix(math_("MULTIPLY", near, ramp(noise(11, 6), .46, .58)), c, (*lin(PALETTE["weed"]), 1))
        vor = N("ShaderNodeTexVoronoi")
        vor.inputs["Scale"].default_value = 42 / scale
        L(tc.outputs["Object"], vor.inputs["Vector"])
        spots = math_("SUBTRACT", 1, ramp(vor.outputs["Distance"], .22, .34))
        low = math_("SUBTRACT", 1, ramp(h, -.05 * scale, .01 * scale))
        c = mix(math_("MULTIPLY", math_("MULTIPLY", spots, low), ramp(noise(6), .52, .62)), c, (*lin(PALETTE["barnacle"]), 1))
    geo = N("ShaderNodeNewGeometry")
    if wear:
        bev = N("ShaderNodeBevel")
        bev.samples = 6
        bev.inputs[0].default_value = .022 * scale
        dot = N("ShaderNodeVectorMath")
        dot.operation = "DOT_PRODUCT"
        L(bev.outputs[0], dot.inputs[0])
        L(geo.outputs["Normal"], dot.inputs[1])
        edge = math_("SUBTRACT", 1, dot.outputs["Value"])
        chip = math_("MULTIPLY", ramp(edge, .015, .12), ramp(noise(26, 6), .42, .56))
        scr = math_("MULTIPLY", ramp(noise(9, 8), .665, .69), .8)
        chip = math_("MULTIPLY", math_("MAXIMUM", chip, scr), wear)
        rust = (*lin("#5A3524"), 1)
        bare = (*lin("#77736C"), 1)
        c = mix(chip, c, mix(ramp(noise(18), .4, .6), rust, bare))
    if dirt:
        sep = N("ShaderNodeSeparateXYZ")
        L(geo.outputs["Normal"], sep.inputs[0])
        streak = math_("MULTIPLY", ramp(noise(9, 4, (1, 1, .12)), .5, .72), .55 * dirt)
        c = mix(streak, c, (*lin("#2E2620"), 1))
        dust = math_("MULTIPLY", ramp(sep.outputs[2], .35, 1), math_("MULTIPLY", ramp(noise(5), .3, .65), .5 * dirt))
        c = mix(dust, c, (*lin("#8F7F63"), 1))
    ao = N("ShaderNodeAmbientOcclusion")
    ao.samples = 8
    ao.inputs["Distance"].default_value = .22 * scale
    occ = math_("ADD", math_("MULTIPLY", ao.outputs["AO"], .62), .38)
    comb = N("ShaderNodeCombineColor")
    for i in range(3):
        L(occ, comb.inputs[i])
    c = mix(1.0, c, comb.outputs[0], "MULTIPLY")
    L(c, em.inputs[0])


def _cycles(samples):
    sc = C.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = False


def fouling(line, scale, count=420, seed=3, weed=26):
    """Grow real barnacles and hanging weed on the plates at and below the waterline."""
    import random
    rng = random.Random(seed)
    faces = []
    for pn, p in S.parts.items():
        for o in p["objs"]:
            if o.data.materials[0].name not in ("hull", "dark"):
                continue
            k = 1.0 if o.data.materials[0].name == "hull" else .35
            for f in o.data.polygons:
                if f.center.z < line + .05 * scale and f.normal.z < .8 and f.area > 1e-5:
                    near = math.exp(-abs(f.center.z - line) / (.35 * scale))
                    faces.append((f.area * k * (.25 + near), pn, o, f.index))
    if not faces:
        return
    weights = [f[0] for f in faces]

    def spot():
        _, pn, o, i = rng.choices(faces, weights)[0]
        f = o.data.polygons[i]
        vs = [o.data.vertices[v].co for v in f.vertices]
        k = rng.randrange(1, len(vs) - 1)
        a, b = sorted((rng.random(), rng.random()))
        return pn, o, vs[0] * a + vs[k] * (b - a) + vs[k + 1] * (1 - b), f.normal.copy()

    grown = {}
    made = 0
    while made < count:
        pn, src, c, n = spot()
        u = n.orthogonal().normalized()
        w = n.cross(u)
        for _ in range(rng.randint(3, 14)):       # barnacles grow in clumps
            a, d = rng.random() * 6.28, abs(rng.gauss(0, .03)) * scale
            p = c + u * math.cos(a) * d + w * math.sin(a) * d
            if p.z > line + .01 * scale or p.z < .01:
                continue
            ok, p, n2, _ = src.ray_cast(p + n * .02 * scale, -n, distance=.04 * scale)
            if not ok:                            # past the edge of the plate
                continue
            grown.setdefault(pn, []).append((p, n2, rng.uniform(.005, .013) * scale))
            made += 1
        made += 1
    for pn, items in grown.items():
        S.current = pn
        bm = bmesh.new()
        for p, n, r in items:
            m = frame(p - n * r * .3, p + n)
            bmesh.ops.create_cone(bm, cap_ends=True, segments=6, radius1=r, radius2=r * .45, depth=r * 1.3,
                                  matrix=m @ Matrix.Translation((0, 0, r * .65)))
        _finish(bm, "barnacle", angle=50)
    for _ in range(weed):
        for _try in range(40):
            pn, _, p, n = spot()
            if abs(n.z) < .7 and line - .2 * scale < p.z < line + .02 * scale:
                break
        else:
            break
        S.current = pn
        for _k in range(rng.randint(2, 4)):
            q = p + n.cross(Vector((0, 0, 1))) * rng.uniform(-.03, .03) * scale
            L = min(rng.uniform(.06, .20) * scale, q.z * .8)
            r = rng.uniform(.005, .010) * scale
            sway = rng.uniform(-.02, .02) * scale
            pts = [q, q + n * .012 * scale - Vector((0, 0, L * .3)),
                   q + n * .010 * scale + Vector((sway, 0, -L * .7)), q + n * .006 * scale + Vector((sway * 1.6, 0, -L))]
            loft([(pts[0], r * .6, r * .3), (pts[1], r * 1.3, r * .3), (pts[2], r, r * .25), (pts[3], r * .2, r * .2)],
                 "weed", seg=5, axis_up=tuple(n))


def assemble(name, out, tex=2048, scale=1.0, line=None, seed=3, ground=True):
    """Join everything, unwrap, bake the worn paint into one atlas, then split back into named, parented parts."""
    if line:
        fouling(line, scale, seed=seed)
    order = [n for n, p in S.parts.items() if p["objs"]]
    bm = bmesh.new()
    lay = bm.faces.layers.int.new("part")
    mats = []
    for idx, pn in enumerate(order):
        for o in S.parts[pn]["objs"]:
            tmp = bmesh.new()
            tmp.from_mesh(o.data)
            tl = tmp.faces.layers.int.new("part")
            slots = [s.name for s in o.data.materials]
            for f in tmp.faces:
                mn = slots[min(f.material_index, len(slots) - 1)]
                if mn not in mats:
                    mats.append(mn)
                f.material_index = mats.index(mn)
                f[tl] = idx
            me = D.meshes.new("t")
            tmp.to_mesh(me)
            tmp.free()
            bm.from_mesh(me)
            D.meshes.remove(me)
            D.objects.remove(o)
    lay = bm.faces.layers.int["part"]
    zmin = min(v.co.z for v in bm.verts)
    me = D.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for mn in mats:
        me.materials.append(mat(mn))
    ob = D.objects.new(name, me)
    C.scene.collection.objects.link(ob)
    C.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=.0008, scale_to_bounds=False)
    bpy.ops.object.mode_set(mode="OBJECT")

    img = D.images.new(name + "_basecolor", tex, tex)
    img.generated_color = (.2, .2, .2, 1)
    for mn in mats:
        m = mat(mn)
        _worn_graph(m, scale, line)
        n = m.node_tree.nodes.new("ShaderNodeTexImage")
        n.image = img
        m.node_tree.nodes.active = n
    _cycles(8)
    C.scene.render.bake.margin = 6
    bpy.ops.object.bake(type="EMIT")
    os.makedirs(os.path.join(out, "textures"), exist_ok=True)
    path = os.path.join(out, "textures", name + "_basecolor.png")
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()

    for mn in mats:
        m = mat(mn)
        nt = m.node_tree
        nt.nodes.clear()
        o = nt.nodes.new("ShaderNodeOutputMaterial")
        b = nt.nodes.new("ShaderNodeBsdfPrincipled")
        nt.links.new(b.outputs[0], o.inputs[0])
        colour, rough, metal, _, _, emit = SPEC[mn]
        b.inputs["Roughness"].default_value = rough
        b.inputs["Metallic"].default_value = metal
        if emit:
            b.inputs["Base Color"].default_value = (*lin(PALETTE[colour]), 1)
            b.inputs["Emission Color"].default_value = (*lin("#FF8E1C"), 1)
            b.inputs["Emission Strength"].default_value = emit
        else:
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = img
            nt.links.new(t.outputs[0], b.inputs["Base Color"])

    turn = Matrix.Rotation(math.pi, 4, "Z")
    pivots = {pn: turn @ S.parts[pn]["pivot"] for pn in order}
    made = {}
    for idx, pn in enumerate(order):
        bm = bmesh.new()
        bm.from_mesh(me)
        l2 = bm.faces.layers.int["part"]
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if f[l2] != idx], context="FACES")
        piv = pivots[pn]
        bm.transform(Matrix.Translation(-piv) @ turn)
        pm = D.meshes.new(pn)
        bm.to_mesh(pm)
        bm.free()
        for mn in mats:
            pm.materials.append(mat(mn))
        po = D.objects.new(pn, pm)
        C.scene.collection.objects.link(po)
        C.view_layer.objects.active = po
        bpy.ops.object.select_all(action="DESELECT")
        po.select_set(True)
        bpy.ops.object.material_slot_remove_unused()
        made[pn] = po
    D.objects.remove(ob)
    root = D.objects.new(name, None)
    C.scene.collection.objects.link(root)
    for pn, po in made.items():
        par = S.parts[pn]["parent"] or ("body" if pn != "body" and "body" in made else None)
        piv = pivots[pn]
        if par in made:
            po.parent = made[par]
            po.location = piv - pivots[par]
        else:
            po.parent = root
            po.location = piv
    marks = []
    for en, loc, par in S.empties:
        e = D.objects.new(en, None)
        C.scene.collection.objects.link(e)
        e.parent = made[par]
        e.location = turn @ loc - pivots[par]
        marks.append(e)
    if ground:                                    # feet at the origin
        for po in made.values():
            if po.parent == root:
                po.location.z -= zmin
    C.view_layer.update()
    return [root] + marks, list(made.values())


def export(extra, objs, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    for o in extra + objs:
        o.select_set(True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_yup=True,
                              export_image_format="JPEG", export_image_quality=88)


def bounds(objs):
    pts = [o.matrix_world @ Vector(c) for o in objs for c in o.bound_box]
    return (Vector([min(p[i] for p in pts) for i in range(3)]), Vector([max(p[i] for p in pts) for i in range(3)]))


def tris(objs):
    return sum(len(p.vertices) - 2 for o in objs for p in o.data.polygons)
