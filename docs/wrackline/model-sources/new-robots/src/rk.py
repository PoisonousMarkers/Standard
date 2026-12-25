"""Robot kit, second generation: the style C kit plus posable parts, blurred rotors, a real tidal flat and better paint.

Metres, Z up, robots face -Y, their left is +X. Every part is one object with its origin at its pivot, parented as built,
so a pose is a rotation or a move of a few parts. Materials read the rest position, so dirt stays put when a part moves.
"""
import math
import os
import random

import bpy
import bmesh
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

import kit
import real as R
import style_c
from real import (LIB, beam, box, cable, cut, cylinder, disc, finish, grille, hose, lathe, loom, optic, paint, prism,  # noqa: F401
                  ring_of, rod, screw, torus, ball, frame, loft)
from style_c import hull, mirror, slab, bit, pod, bellows, screws, airless, drum_sensor, led  # noqa: F401

C, D, S = bpy.context, bpy.data, kit.S
V = lambda *a: Vector(a)  # noqa: E731
RAD, DEG = math.radians, math.degrees
X, Y, Z = V(1, 0, 0), V(0, 1, 0), V(0, 0, 1)

# Modifiers are applied through the scene's dependency graph, which gets slow with thousands of pieces. So pieces wait
# outside the scene and are linked only while they are being worked on, and again in assemble().
_kit_finish, _real_apply = kit._finish, R._apply


def _finish_unlinked(*a, **k):
    ob = _kit_finish(*a, **k)
    C.scene.collection.objects.unlink(ob)
    return ob


def _apply_linked(ob):
    col = C.scene.collection.objects
    here = ob.name in col
    if not here:
        col.link(ob)
    C.view_layer.update()
    _real_apply(ob)
    if not here:
        col.unlink(ob)
    return ob


kit._finish, R._apply = _finish_unlinked, _apply_linked

# ------------------------------------------------------------------------------------------------ paint
paint("shell", "#ABA99F", under="#4A4B4A", rough=.46, wear=.42, dust=.42, streak=.42, grain=.0012, bump=.025, rv=.12)
paint("shell2", "#9A9990", under="#3A3B3B", rough=.52, wear=.5, dust=.5, streak=.5, grain=.0012, bump=.03, rv=.14)
paint("slate", "#4B5256", under="#8C8E8E", rough=.48, wear=.5, dust=.42, streak=.4, grain=.0012, bump=.03, rv=.14)
paint("graphite", "#2C2E30", under="#5E6163", rough=.46, wear=.45, dust=.38, streak=.28, grain=.0011, bump=.04, rv=.12)
paint("tile", "#A09E94", under="#5B574F", rough=.62, wear=.8, dust=.5, streak=.40, grain=.004, bump=.07, rv=.16)
paint("mark", "#33373A", under="#A3A298", rough=.6, wear=.55, dust=.3, streak=.2)
paint("markpale", "#C9C7BC", under="#33373A", rough=.6, wear=.6, dust=.3, streak=.2)
LIB["carbon"] = dict(col="#141619", rough=.34, dust=.22, coat=.45, rv=.08, weave=1)
LIB["tread"] = dict(col="#191817", rough=.82, dust=.75, grain=.002, bump=.12, rv=.1)
LIB["heat"] = dict(col="#4A3E37", rough=.42, metal=1, dust=.25, streak=.3, grain=.002, bump=.03, rv=.2)
LIB["amber_cell"] = dict(col="#D9700E", emit=.55, glass=1)
LIB["amber_deep"] = dict(col="#8A3A06", emit=.25, glass=1)
LIB["red_cell"] = dict(col="#E0220F", emit=1.6, glass=1)
LIB["lamp"] = dict(col="#EAF2FF", emit=4)
LIB["lamp_red"] = dict(col="#FF1E0C", emit=4.2)
LIB["nose"] = dict(col="#7F7C71", rough=.5, wear=.3, under="#8A8B8C", dust=.4, streak=.1, grain=.0012, bump=.03, rv=.12)
STATE = dict(floating=False, scale=1.0)


def build_material(m, scale):
    """Layered paint: tone drift, chipped edges, rain streaks, dust and tide dirt, all fixed to the rest pose."""
    p = LIB[m.name]
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out, b = N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfPrincipled")
    L(b.outputs[0], out.inputs[0])
    base = (*kit.lin(p["col"]), 1)
    b.inputs["Base Color"].default_value = base

    def rng(v, a, z, c=0., d=1., smooth=True):
        n = N("ShaderNodeMapRange")
        n.interpolation_type = "SMOOTHSTEP" if smooth else "LINEAR"
        L(v, n.inputs[0])
        for i, q in enumerate((a, z, c, d)):
            n.inputs[i + 1].default_value = q
        return n.outputs[0]
    if p.get("emit"):
        b.inputs["Emission Color"].default_value = base
        b.inputs["Emission Strength"].default_value = p["emit"]
        if p.get("glass"):                      # lit from inside: bright where you look straight in, dark at the rim, clear coat
            b.inputs["Roughness"].default_value = .12
            b.inputs["Coat Weight"].default_value = 1
            lw = N("ShaderNodeLayerWeight")
            lw.inputs[0].default_value = .5
            L(rng(lw.outputs["Facing"], 0, .85, p["emit"] * 1.5, p["emit"] * .18, False), b.inputs["Emission Strength"])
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
    at = N("ShaderNodeAttribute")
    at.attribute_name = "rest"
    rest = at.outputs["Vector"]
    nrm = N("ShaderNodeTexCoord").outputs["Normal"]          # object space: follows the part
    sepn = N("ShaderNodeSeparateXYZ")
    L(nrm, sepn.inputs[0])

    def noise(size, detail=5, stretch=(1, 1, 1), rough=.6):
        mp = N("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = stretch
        L(rest, mp.inputs[0])
        n = N("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = 1 / size
        n.inputs["Detail"].default_value = detail
        n.inputs["Roughness"].default_value = rough
        L(mp.outputs[0], n.inputs[0])
        return n.outputs[0]
    s = scale
    big, mid = noise(.35 * s, 4), noise(.05 * s, 7)
    c = mix(rng(big, .3, .72), base, tuple(v * .84 for v in base[:3]) + (1,))
    c = mix(mth("MULTIPLY", rng(mid, .45, .75), .22), c, tuple(min(1, v * 1.2 + .01) for v in base[:3]) + (1,))
    rough = mth("ADD", p["rough"] - p.get("rv", 0) / 2, mth("MULTIPLY", mid, p.get("rv", 0)))
    metal = p.get("metal", 0)
    if p.get("wear"):
        bev, geo = N("ShaderNodeBevel"), N("ShaderNodeNewGeometry")
        bev.samples = 4
        bev.inputs[0].default_value = .005 * s
        d = N("ShaderNodeVectorMath")
        d.operation = "DOT_PRODUCT"
        L(bev.outputs[0], d.inputs[0])
        L(geo.outputs["Normal"], d.inputs[1])
        edge = rng(mth("SUBTRACT", 1, d.outputs["Value"]), .02, .14)
        chip = mth("MULTIPLY", edge, rng(noise(.03 * s, 8, rough=.7), .60 - .22 * p["wear"], .66 - .2 * p["wear"]))
        spots = mth("MULTIPLY", rng(noise(.045 * s, 10, rough=.75), .755 - .06 * p["wear"], .768 - .06 * p["wear"]), .9)
        scr = mth("MULTIPLY", rng(noise(.02 * s, 3, (1, .06, 1)), .75, .79), .3 * p["wear"])
        chip = mth("MAXIMUM", mth("MAXIMUM", chip, spots), scr)
        c = mix(chip, c, (*kit.lin(p.get("under", "#777777")), 1))
        rough = mix(chip, rough, .42, True)
        metal = mix(chip, float(metal), .55, True)
    if p.get("streak"):
        n = mth("MULTIPLY", rng(noise(.017 * s, 4, (1, 1, .10)), .56, .80), rng(noise(.16 * s, 4), .46, .66))
        side = mth("SUBTRACT", 1, mth("ABSOLUTE", sepn.outputs[2]))
        f = mth("MULTIPLY", mth("MULTIPLY", n, side), p["streak"] * .75)
        c = mix(f, c, (*kit.lin("#2A241D"), 1))
        rough = mix(f, rough, .75, True)
    if p.get("dust"):
        ao = N("ShaderNodeAmbientOcclusion")
        ao.samples = 3
        ao.only_local = True
        ao.inputs["Distance"].default_value = .045 * s
        cav = rng(mth("SUBTRACT", 1, ao.outputs["AO"]), .25, .8)
        up = mth("MULTIPLY", rng(sepn.outputs[2], .3, 1), rng(noise(.12 * s, 6), .38, .75))
        low = 0.0
        if not STATE["floating"]:
            pos = N("ShaderNodeSeparateXYZ")
            L(rest, pos.inputs[0])
            low = mth("MULTIPLY", rng(pos.outputs[2], .02 * s, .55 * s, 1, 0), rng(noise(.09 * s, 7), .3, .62))
        f = mth("MULTIPLY", mth("MAXIMUM", mth("MAXIMUM", mth("MULTIPLY", cav, .8), up), low), p["dust"])
        if not STATE["floating"]:               # thrown-up mud: dense at the feet, single flecks higher up, and a crust of salt where the last tide stood
            hgt = rng(pos.outputs[2], .10 * s, 1.35 * s, .60, .80)
            fleck = N("ShaderNodeMath")
            fleck.operation, fleck.use_clamp = "SUBTRACT", True
            L(noise(.020 * s, 6, rough=.62), fleck.inputs[0])
            L(hgt, fleck.inputs[1])
            f = mth("MAXIMUM", f, mth("MULTIPLY", rng(fleck.outputs[0], .0, .035), .85))
            jz = N("ShaderNodeMath")
            jz.operation = "MULTIPLY_ADD"
            L(noise(.10 * s, 5), jz.inputs[0])
            jz.inputs[1].default_value = .10 * s
            L(pos.outputs[2], jz.inputs[2])
            line = mth("MULTIPLY", rng(jz.outputs[0], .50 * s, .555 * s), rng(jz.outputs[0], .555 * s, .575 * s, 1, 0))
            c = mix(mth("MULTIPLY", line, .34), c, (*kit.lin("#C9C5B8"), 1))
        c = mix(f, c, (*kit.lin("#6A5F4F" if STATE["floating"] else "#5A4F40"), 1))
        rough = mix(f, rough, .92, True)
        metal = mix(f, metal if not isinstance(metal, (int, float)) else float(metal), 0.0, True)
    if p.get("weave"):                          # carbon twill, only visible close up
        w = N("ShaderNodeTexWave")
        w.wave_type, w.bands_direction = "BANDS", "DIAGONAL"
        w.inputs["Scale"].default_value = 90
        L(rest, w.inputs[0])
        c = mix(mth("MULTIPLY", w.outputs["Fac"], .35), c, tuple(v * 2.4 + .004 for v in base[:3]) + (1,))
    L(c, b.inputs["Base Color"])
    L(rough, b.inputs["Roughness"])
    if not isinstance(metal, (int, float)):
        L(metal, b.inputs["Metallic"])
    if p.get("coat"):
        b.inputs["Coat Weight"].default_value = p["coat"]
        b.inputs["Coat Roughness"].default_value = .08
    if p.get("film"):
        b.inputs["Thin Film Thickness"].default_value = p["film"]
        b.inputs["Thin Film IOR"].default_value = 1.7
    if p.get("bump"):
        bp = N("ShaderNodeBump")
        bp.inputs["Strength"].default_value = p["bump"]
        bp.inputs["Distance"].default_value = p.get("grain", .003) * .6
        L(noise(p.get("grain", .003), 3), bp.inputs["Height"])
        L(bp.outputs[0], b.inputs["Normal"])


# ------------------------------------------------------------------------------------------------ parts
def begin(floating=False, scale=1.0):
    R.begin()
    STATE.update(floating=floating, scale=scale)
    C.scene.unit_settings.system = "METRIC"


def part(name, pivot=(0, 0, 0), parent=None):
    old = S.parts.get(name)
    kit.part(name, pivot, parent)
    if old is not None and parent and not old["parent"] and not old["objs"]:    # "body" exists from the start, at the origin
        old["pivot"], old["parent"] = tuple(pivot), parent
    elif old is not None and any(pivot) and not old["objs"]:
        old["pivot"] = tuple(pivot)


PARTS = {}
PIV = {}


def assemble(prefix=""):
    """One object per part, origin at the pivot, parented. Returns {name: object}."""
    done = {}
    for name, p in S.parts.items():
        piv = Vector(p["pivot"])
        objs = p["objs"]
        for o in objs:
            C.scene.collection.objects.link(o)
        if objs:
            bm = bmesh.new()
            with C.temp_override(active_object=objs[0], selected_objects=objs, selected_editable_objects=objs):
                bpy.ops.object.join()
            bm.free()
            ob = objs[0]
            me = ob.data
            co = np.empty(len(me.vertices) * 3, np.float32)
            me.vertices.foreach_get("co", co)
            a = me.attributes.new("rest", "FLOAT_VECTOR", "POINT")
            a.data.foreach_set("vector", co)
            me.transform(Matrix.Translation(-piv))
        else:
            ob = D.objects.new(name, None)
            C.scene.collection.objects.link(ob)
        ob.name = prefix + name
        ob.rotation_mode = "XYZ"
        PIV[prefix + name] = piv
        done[name] = (ob, piv, p["parent"])
    out = {}
    for name, (ob, piv, par) in done.items():
        if par and par in done:
            ob.parent = done[par][0]
            ob.location = piv - done[par][1]
        else:
            ob.location = piv
        ob["rest"] = tuple(ob.location)
        out[name] = ob
    S.parts = {}
    for m in list(D.materials):
        if m.name in LIB and not m.get("built"):
            m.use_nodes = True
            build_material(m, STATE["scale"])
            m["built"] = 1
    PARTS.update({prefix + k: v for k, v in out.items()})
    return out


def pose(P, name, rot=(0, 0, 0), move=(0, 0, 0)):
    ob = P[name]
    ob.rotation_euler = [RAD(a) for a in rot]
    ob.location = Vector(ob["rest"]) + Vector(move)


def spin(P, name, axis, deg, phase=0.):
    """Rotor blur: the part turns `deg` degrees while the shutter is open."""
    ob = P[name]
    ob.rotation_mode = "AXIS_ANGLE"
    for f, k in ((0, -1), (2, 1)):
        ob.rotation_axis_angle = (RAD(phase + k * deg), *Vector(axis))
        ob.keyframe_insert("rotation_axis_angle", frame=f)
    try:
        curves = ob.animation_data.action.layers[0].strips[0].channelbags[0].fcurves
    except (AttributeError, IndexError):
        curves = ob.animation_data.action.fcurves
    for c in curves:
        for k in c.keyframe_points:
            k.interpolation = "LINEAR"
    sc = C.scene
    sc.render.use_motion_blur = True
    sc.render.motion_blur_shutter = 1.0
    sc.render.motion_blur_position = "CENTER"
    sc.frame_set(1)
    ob.cycles.use_motion_blur = True
    ob.cycles.motion_steps = 5


# ------------------------------------------------------------------------------------------------ damage
def tree(ob):
    return [ob] + [q for c in ob.children for q in tree(c)]


def gone(P, *names):
    for n in names:
        for o in tree(P[n]):
            o.hide_render = True


def lay(P, name, at, rot, ground=0., sink=.02):
    """A part that was shot off lies on the ground at `at` (x, y)."""
    ob = P[name]
    ob.parent = None
    ob.rotation_mode = "XYZ"
    ob.rotation_euler = [RAD(a) for a in rot]
    ob.location = (at[0], at[1], 0)
    C.view_layer.update()
    z = min((o.matrix_world @ v.co).z for o in tree(ob) if o.type == "MESH" and not o.hide_render for v in o.data.vertices)
    ob.location.z = ground - z - sink
    ob["laid"] = ground


def burn(P, names, at=None, r=.25):
    """Dead cells on the named parts; soot round `at` (a point in the rest pose), fading out over r."""
    for n in names:
        ob = P[n]
        if ob.type != "MESH":
            continue
        for sl in ob.material_slots:
            m = sl.material
            if m.name.startswith(("amber", "led", "red_cell", "lamp")):
                k = D.materials.get("dead_cell") or D.materials.new("dead_cell")
                k.use_nodes = True
                b = k.node_tree.nodes["Principled BSDF"]
                b.inputs["Base Color"].default_value = (.016, .012, .010, 1)
                b.inputs["Roughness"].default_value = .75
                sl.material = k
            elif at is not None:
                m = sl.material = m.copy()
                nt = m.node_tree
                N, L = nt.nodes, nt.links.new
                b = next(x for x in N if x.type == "BSDF_PRINCIPLED")
                a = N.new("ShaderNodeAttribute"); a.attribute_name = "rest"
                d = N.new("ShaderNodeVectorMath"); d.operation = "DISTANCE"; d.inputs[1].default_value = at
                L(a.outputs["Vector"], d.inputs[0])
                t = N.new("ShaderNodeTexNoise"); t.inputs["Scale"].default_value = 2.2 / r; t.inputs["Detail"].default_value = 6
                L(a.outputs["Vector"], t.inputs["Vector"])
                q = N.new("ShaderNodeMath"); q.operation = "MULTIPLY_ADD"; q.inputs[1].default_value = r * 1.3; q.inputs[2].default_value = -r * .65
                L(t.outputs[0], q.inputs[0])
                e = N.new("ShaderNodeMath"); e.operation = "ADD"
                L(d.outputs["Value"], e.inputs[0]); L(q.outputs[0], e.inputs[1])
                g = N.new("ShaderNodeMapRange"); g.interpolation_type = "SMOOTHSTEP"
                g.inputs[1].default_value, g.inputs[2].default_value, g.inputs[3].default_value, g.inputs[4].default_value = r * .15, r, .94, 0
                L(e.outputs[0], g.inputs[0])
                x = N.new("ShaderNodeMix"); x.data_type = "RGBA"
                L(g.outputs[0], x.inputs[0])
                i = b.inputs["Base Color"]
                if i.is_linked:
                    L(i.links[0].from_socket, x.inputs[6])
                else:
                    x.inputs[6].default_value = i.default_value
                x.inputs[7].default_value = (.010, .009, .008, 1)
                L(x.outputs[2], i)


def _planes(ob, pts):
    """Keeps the part of the mesh inside all half-spaces (point, normal pointing to what goes)."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for co, no in pts:
        geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
        bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-6, plane_co=co, plane_no=no, clear_outer=True)
    return bm


def _swap(ob, bms):
    me = ob.data
    acc = bmesh.new()
    acc.from_mesh(me)
    acc.clear()
    for b in bms:
        t = D.meshes.new("t")
        b.to_mesh(t)
        acc.from_mesh(t)
        D.meshes.remove(t)
        b.free()
    acc.to_mesh(me)
    acc.free()
    me.update()


def tear(P, name, at, d, seed=1, jag=.05, n=7):
    """Breaks a part off along a ragged surface: everything past point `at` (rest pose) in direction d is gone."""
    ob = P[name]
    r = random.Random(seed)
    piv = PIV[name]
    c, d = Vector(at) - piv, Vector(d).normalized()
    x = d.orthogonal().normalized()
    y = d.cross(x)
    out = []
    for i in range(n):                                  # one wedge of the cross-section after another, each broken at its own depth and slant
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        u0, u1 = x * math.cos(a0) + y * math.sin(a0), x * math.cos(a1) + y * math.sin(a1)
        slant = (d + x * r.uniform(-.7, .7) + y * r.uniform(-.7, .7)).normalized()
        out.append(_planes(ob, [(c, -d.cross(u0)), (c, d.cross(u1)), (c + d * r.uniform(-jag, jag), slant)]))
    _swap(ob, out)


def bite(P, name, at, axis, a0, a1, seed=1, jag=14):
    """Takes a ragged slice out of a ring or a rotor between two angles (degrees, counter-clockwise, less than 180 apart)."""
    ob = P[name]
    r = random.Random(seed)
    piv = PIV[name]
    c, ax = Vector(at) - piv, Vector(axis).normalized()
    ref = (X - ax * X.dot(ax)).normalized()
    y = ax.cross(ref)
    zs = [-9, -.035, .0, .030, 9]
    out = []
    for lo, hi in zip(zs, zs[1:]):                      # four layers, broken at different places
        layer = [(c + ax * lo, -ax), (c + ax * hi, ax)]
        b0, b1 = RAD(a0 + r.uniform(-jag, jag)), RAD(a1 + r.uniform(-jag, jag))
        u0, u1 = ref * math.cos(b0) + y * math.sin(b0), ref * math.cos(b1) + y * math.sin(b1)
        n0, n1 = ax.cross(u0), ax.cross(u1)             # both point the way angles grow
        out.append(_planes(ob, layer + [(c, n0)]))
        out.append(_planes(ob, layer + [(c, -n0), (c, -n1)]))
    _swap(ob, out)


def wires(P, name, at, d, n=6, L=.22, r=.005, seed=1, droop=.6):
    """Torn cables hanging out of a wound: `at` in the rest pose, d the way they stick out."""
    ob = P[name]
    rr = random.Random(seed)
    c, d = Vector(at) - PIV[name], Vector(d).normalized()
    C.view_layer.update()
    down = ob.matrix_world.to_3x3().inverted() @ V(0, 0, -1)
    x = d.orthogonal().normalized()
    y = d.cross(x)
    for i in range(n):
        cu = D.curves.new("wire", "CURVE")
        cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.resolution_u = "3D", r * rr.uniform(.6, 1.25), 3, 10
        sp = cu.splines.new("BEZIER")
        sp.bezier_points.add(2)
        o = (x * rr.uniform(-1, 1) + y * rr.uniform(-1, 1)) * r * 5
        ll = L * rr.uniform(.45, 1.2)
        side = (x * rr.uniform(-1, 1) + y * rr.uniform(-1, 1)) * .45
        pts = [c + o - d * .04, c + o + (d + side * .4).normalized() * ll * .45 + down * ll * .10, c + o + (d * .8 + side).normalized() * ll * .8 + down * ll * droop]
        for bp, q in zip(sp.bezier_points, pts):
            bp.co = q
            bp.handle_left_type = bp.handle_right_type = "AUTO"
        w = D.objects.new("wire", cu)
        cu.materials.append(D.materials.get("rubber") or D.materials.get("graphite"))
        w.parent = ob
        C.scene.collection.objects.link(w)
        tip = D.meshes.new("tip")                       # bare copper end
        bm = bmesh.new()
        e = (pts[2] - pts[1]).normalized()
        bmesh.ops.create_cone(bm, cap_ends=True, segments=8, radius1=r * .5, radius2=r * .35, depth=r * 5, matrix=Matrix.Translation(pts[2] + e * r * 2) @ e.to_track_quat("Z", "Y").to_matrix().to_4x4())
        bm.to_mesh(tip)
        bm.free()
        m = D.materials.get("steel") or D.materials.get("gunmetal") or D.materials.get("graphite")
        tip.materials.append(m)
        t = D.objects.new("tip", tip)
        t.parent = ob
        C.scene.collection.objects.link(t)


def bend(P, name, at, d, deg, axis, soft=.12):
    """Bends the part of a mesh past `at` along d by deg about axis, as if a blast had folded it."""
    ob = P[name]
    c, d, ax = Vector(at) - PIV[name], Vector(d).normalized(), Vector(axis).normalized()
    for v in ob.data.vertices:
        k = max(0., min(1., (v.co - c).dot(d) / soft))
        if k > 0:
            k = k * k * (3 - 2 * k)
            v.co = c + Matrix.Rotation(RAD(deg) * k, 3, ax) @ (v.co - c)


def scatter(at, n=14, spread=.6, size=(.015, .07), ground=0., seed=3, mats=("shell", "graphite", "slate")):
    """Broken bits of shell on the ground round `at`."""
    r = random.Random(seed)
    for i in range(n):
        bm = bmesh.new()
        s = r.uniform(*size) * (1 if r.random() < .5 else .5)
        k = r.randint(4, 6)
        ring = [(math.cos(2 * math.pi * j / k + r.uniform(-.3, .3)) * s * r.uniform(.5, 1.1), math.sin(2 * math.pi * j / k + r.uniform(-.3, .3)) * s * r.uniform(.4, .9)) for j in range(k)]
        t = max(.004, s * .16)
        a = [bm.verts.new((x, y, 0)) for x, y in ring]
        b = [bm.verts.new((x * .93, y * .93, t)) for x, y in ring]
        bm.faces.new(a[::-1])
        bm.faces.new(b)
        for j in range(k):
            bm.faces.new((a[j], a[(j + 1) % k], b[(j + 1) % k], b[j]))
        me = D.meshes.new("bit")
        bm.to_mesh(me)
        q = me.attributes.new("rest", "FLOAT_VECTOR", "POINT")
        q.data.foreach_set("vector", np.array([(v.co.x + i, v.co.y, v.co.z + 2) for v in me.vertices], np.float32).ravel())
        o = D.objects.new("bit", me)
        m = D.materials.get(mats[i % len(mats)])
        if m:
            me.materials.append(m)
        o.rotation_euler = (r.gauss(0, .35), r.gauss(0, .35), r.random() * 6.28)
        o.location = (at[0] + r.gauss(0, spread * .5), at[1] + r.gauss(0, spread * .5), ground + s * .12)
        C.scene.collection.objects.link(o)


def smoke(p, h=1.6, r0=.05, grow=.16, lean=(.45, .30), dens=16., seed=0.):
    """A thin plume from world point p, bending with the wind."""
    p = Vector(p)
    w = r0 + grow * h
    lx, ly = lean
    lo = p + V(min(0, lx * h) - w, min(0, ly * h) - w, -r0)
    hi = p + V(max(0, lx * h) + w, max(0, ly * h) + w, h)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.)
    me = D.meshes.new("smoke")
    bm.to_mesh(me)
    bm.free()
    ob = D.objects.new("smoke", me)
    ob.location, ob.scale = (lo + hi) / 2, hi - lo
    C.scene.collection.objects.link(ob)
    m = D.materials.new("smoke")
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes, nt.links.new
    N.clear()

    def mth(op, a, b=0., c=0.):
        q = N.new("ShaderNodeMath")
        q.operation = op
        for i, v in enumerate((a, b, c)):
            if isinstance(v, (int, float)):
                q.inputs[i].default_value = v
            else:
                L(v, q.inputs[i])
        return q.outputs[0]
    g = N.new("ShaderNodeNewGeometry")
    sx = N.new("ShaderNodeSeparateXYZ")
    L(g.outputs["Position"], sx.inputs[0])
    x, y, z = mth("SUBTRACT", sx.outputs[0], p.x), mth("SUBTRACT", sx.outputs[1], p.y), mth("DIVIDE", mth("SUBTRACT", sx.outputs[2], p.z), h)
    zc = mth("MAXIMUM", z, 0.)
    drift = mth("POWER", zc, 1.25)
    wob = mth("MULTIPLY", mth("SINE", mth("MULTIPLY_ADD", zc, 9., seed)), mth("MULTIPLY", zc, w * .25))
    dx = mth("SUBTRACT", mth("SUBTRACT", x, mth("MULTIPLY", drift, lx * h)), wob)
    dy = mth("SUBTRACT", y, mth("MULTIPLY", drift, ly * h))
    rad = mth("MULTIPLY_ADD", mth("POWER", zc, .8), w - r0, r0)
    dist = mth("DIVIDE", mth("SQRT", mth("ADD", mth("MULTIPLY", dx, dx), mth("MULTIPLY", dy, dy))), rad)
    n = N.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value = 1.1 / w, 5, .62
    n.inputs["Distortion"].default_value = .8
    n.noise_dimensions = "4D"
    n.inputs["W"].default_value = seed
    L(g.outputs["Position"], n.inputs["Vector"])
    e = mth("ADD", mth("SUBTRACT", mth("MULTIPLY_ADD", zc, -.35, .95), dist), mth("MULTIPLY", mth("SUBTRACT", n.outputs[0], .5), mth("MULTIPLY_ADD", zc, 3.4, .6)))
    e = mth("MULTIPLY", mth("MINIMUM", mth("MAXIMUM", e, 0.), 1.), mth("POWER", mth("MAXIMUM", mth("SUBTRACT", 1., zc), 0.), 1.2))
    v = N.new("ShaderNodeVolumePrincipled")
    v.inputs["Color"].default_value = (.16, .155, .15, 1)
    L(mth("MULTIPLY", mth("MULTIPLY", e, dens), mth("DIVIDE", r0 * 2, rad)), v.inputs["Density"])
    v.inputs["Anisotropy"].default_value = .3
    o = N.new("ShaderNodeOutputMaterial")
    L(v.outputs[0], o.inputs["Volume"])
    me.materials.append(m)
    C.scene.cycles.volume_step_rate = 2.
    C.scene.cycles.volume_max_steps = 128
    return ob


def reach(P, parts, pts, foot, body=Matrix.Identity(4), lift=0.):
    """Two-bone leg in its side plane. parts: (upper, lower, foot part); pts: hip, knee, hock, sole joint in the rest pose; foot: where the sole joint has to be."""
    p = [Vector(q) for q in pts]
    bi = body.to_3x3().inverted()
    want = bi @ Matrix.Rotation(lift, 3, "X")                                    # how the foot has to stand, seen from the body
    hk = body.inverted() @ Vector(foot) + want @ (p[2] - p[3])
    h, a, b = p[0], p[1] - p[0], p[2] - p[1]
    # the leg swings sideways at the hip, then bends in its own plane
    dx, down = hk.x - p[2].x, h.z - hk.z
    side = -math.atan2(dx, down)
    la, lb = math.hypot(a.y, a.z), math.hypot(b.y, b.z)
    dy, dz = hk.y - h.y, -math.hypot(down, dx)
    L = min(la + lb - .002, max(abs(la - lb) + .01, math.hypot(dy, dz)))
    base = math.atan2(dz, dy)
    ca = math.acos(max(-1, min(1, (la * la + L * L - lb * lb) / (2 * la * L))))
    sg = 1 if math.sin(math.atan2(a.z, a.y) - math.atan2(p[2].z - h.z, p[2].y - h.y)) > 0 else -1
    t1 = base + sg * ca
    knee = (h.y + la * math.cos(t1), h.z + la * math.sin(t1))
    t2 = math.atan2(h.z + L * math.sin(base) - knee[1], h.y + L * math.cos(base) - knee[0])
    r1, r2 = t1 - math.atan2(a.z, a.y), t2 - math.atan2(b.z, b.y)
    pose(P, parts[0], (DEG(r1), DEG(side), 0))
    pose(P, parts[1], (DEG(r2 - r1), 0, 0))
    e = ((Matrix.Rotation(side, 3, "Y") @ Matrix.Rotation(r2, 3, "X")).inverted() @ want).to_euler()
    pose(P, parts[2], tuple(DEG(q) for q in e))


def ease(a, b, t):
    """0 before a, 1 after b, smooth in between."""
    k = max(0., min(1., (t - a) / (b - a)))
    return k * k * (3 - 2 * k)


def spring(t, f=1.6, d=3.):
    """Step response with overshoot: 0 at t = 0, settles at 1."""
    return 0. if t <= 0 else 1 - math.exp(-d * t) * math.cos(2 * math.pi * f * t)


def toss(P, name, t, at, vel, turn, ground=0.):
    """A part knocked off at t = 0 in the pose it has then: flies, tumbles, lands flat enough and stays."""
    ob = P[name]
    if t < 0:
        return
    if "toss" not in ob:
        C.view_layer.update()
        m = ob.matrix_world.copy()
        ob.parent = None
        ob.matrix_world = m
        ob.rotation_mode = "QUATERNION"
        ob["toss"] = [*m.translation, *m.to_quaternion()]
        ob["low"] = max(v.co.length for v in ob.data.vertices)
    p0, q0 = Vector(ob["toss"][:3]), Quaternion(ob["toss"][3:])
    v = Vector(vel)
    z1 = ground + at[2]
    T = (v.z + math.sqrt(v.z ** 2 + 2 * 9.81 * max(.01, p0.z - z1))) / 9.81
    k = min(t, T)
    q1 = Euler([RAD(a) for a in turn]).to_quaternion()
    p = p0 + V(v.x * k, v.y * k, v.z * k - 4.905 * k * k)
    ob.rotation_quaternion = q0.slerp(q1, (k / T))
    if t > T:                                                                   # one short slide and a small bounce
        s = min(1., (t - T) / .28)
        p += V(v.x, v.y, 0) * .10 * (1 - (1 - s) ** 2)
        p.z += .05 * math.sin(math.pi * s) * (1 - s)
    ob.location = p


def settle(top):
    """Drops loose bits and shot-off parts on to the mud or the water once the ground exists. top(x, y): its height."""
    C.view_layer.update()
    for o in list(D.objects):
        if o.parent is None and o.type == "MESH" and (o.name.startswith("bit") or "laid" in o):
            if o.name.startswith("bit"):
                low = min((o.matrix_world @ v.co).z for v in o.data.vertices)
                o.location.z += top(o.location.x, o.location.y) - low - .002
            else:
                o.location.z += max(-.03, min(.03, top(o.location.x, o.location.y) - o["laid"]))


def world(P, name, off=(0, 0, 0)):
    """Where a point at `off` from the pivot of a posed part is now."""
    C.view_layer.update()
    return P[name].matrix_world @ Vector(off)


# ------------------------------------------------------------------------------------------------ shapes shared by the robots
def oct_ring(c, w, h, k, x=X, z=Z):
    """Chamfered rectangle round c: half width w along x, half height h along z, chamfer k."""
    c = Vector(c)
    k = min(k, w * .98, h * .98)
    return [c + x * a + z * b for a, b in ((w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k), (-w + k, -h))]


def outline(pts, y, sx=1., sz=1., z0=0.):
    """Mirrored (x, z) half outline placed at y and scaled about (0, z0)."""
    return [V(x * sx, y, z0 + (z - z0) * sz) for x, z in mirror(pts)]


def panel(pts, n, t, material="shell", bevel=.003, inset=.0, lift=0.):
    """Flat armour plate from a polygon, t thick along n, its edge drawn in by `inset` on the outside."""
    P = [Vector(p) for p in pts]
    n = Vector(n).normalized()
    c = sum(P, Vector()) / len(P)
    base = [p + n * lift for p in P]
    mid = [p + n * (lift + t * .55) for p in P]
    top = [p + (c - p).normalized() * inset + n * (lift + t) for p in P]
    return hull([base, mid, top] if inset else [base, top], material, bevel)


def groove(pts, n, t=.004, depth=.006, closed=True, material="shell"):
    """Cutters for a shallow engraved line through pts on a face with outward normal n: hatches, seams, ribs."""
    P, n = [Vector(p) for p in pts], Vector(n).normalized()
    out = []
    for a, b in zip(P, P[1:] + (P[:1] if closed else [])):
        if (b - a).length > 1e-5:
            d = (b - a).normalized() * t / 2
            out.append(kit.beam(a - d, b + d, (t, depth * 2), (t, depth * 2), material, up=n, bevel=0))
    return out


def hatch(c, n, up, w, h, ch=.2, t=.004, depth=.006, screws_=True, r=.0045, material="shell"):
    """Flush access hatch with cut corners. Returns the cutters; the screws are made at once."""
    c, n, up = Vector(c), Vector(n).normalized(), Vector(up)
    up = (up - n * up.dot(n)).normalized()
    x = up.cross(n)
    k = min(w, h) * ch
    P = [c + x * a + up * b for a, b in ((w / 2 - k, -h / 2), (w / 2, -h / 2 + k), (w / 2, h / 2 - k), (w / 2 - k, h / 2), (-w / 2 + k, h / 2), (-w / 2, h / 2 - k), (-w / 2, -h / 2 + k), (-w / 2 + k, -h / 2))]
    if screws_:
        e = max(r * 2.4, k * .9)
        screws([c + x * a * (w / 2 - e) + up * b * (h / 2 - e) - n * r * .5 for a in (-1, 1) for b in (-1, 1)], n, r)
    return groove(P, n, t, depth, True, material)


def pocks(c, n, w, h, k, seed, r=(.010, .024), material="tile"):
    """Bullet marks: shallow broken pits on an armour face."""
    rr = random.Random(seed)
    c, n = Vector(c), Vector(n).normalized()
    x = n.orthogonal().normalized() if abs(n.z) > .9 else Z.cross(n).normalized()
    y = n.cross(x)
    out = []
    for _ in range(k):
        q = c + x * rr.uniform(-.5, .5) * w + y * rr.uniform(-.5, .5) * h
        s = rr.uniform(*r)
        out.append(kit.ball(q + n * s * .55, s, material, scale=(rr.uniform(.8, 1.2), rr.uniform(.8, 1.2), 1), rot=(rr.uniform(0, 90), rr.uniform(0, 90), rr.uniform(0, 90)), seg=7))
    return out


def tick(c, n, up, w, h, material="mark", slant=0.):
    """Small painted mark, no letters: a bar of w x h, lying on a face."""
    c, n, up = Vector(c), Vector(n).normalized(), Vector(up)
    up = (up - n * up.dot(n)).normalized()
    x = up.cross(n)
    bm = bmesh.new()
    P = [c + x * (a * w / 2 + b * slant * h / 2) + up * b * h / 2 for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    f = [bm.verts.new(p + n * .0006) for p in P]
    g = [bm.verts.new(p - n * .002) for p in P]
    bm.faces.new(f)
    bm.faces.new(g[::-1])
    for i in range(4):
        bm.faces.new((f[i], g[i], g[(i + 1) % 4], f[(i + 1) % 4]))
    return kit._finish(bm, material)


def ticks(c, n, up, n_bars, w, h, gap, material="mark", slant=0., big=()):
    c, n, up = Vector(c), Vector(n).normalized(), Vector(up)
    x = (up - n * up.dot(n)).normalized().cross(n)
    for i in range(n_bars):
        tick(c + x * (i - (n_bars - 1) / 2) * (w + gap), n, up, w * (1.8 if i in big else 1), h, material, slant)


def blades(c, r, n=5, r0=.16, chord=.20, sweep=.35, pitch=.5, axis=Z, material="carbon", thick=.07, tip="shell2", cw=1, seg=16):
    """Scimitar rotor blades with a pale tip band. pitch in radians at the root."""
    c = Vector(c)
    m = frame(c, c + Vector(axis))
    for b in range(n):
        a0 = 2 * math.pi * b / n
        for lo, hi, mat_ in ((0., .94, material), (.94, 1., tip)):
            bm = bmesh.new()
            rings = []
            k = seg if hi < 1 else 3
            for i in range(k + 1):
                t = lo + (hi - lo) * i / k
                q = r * (r0 + (1 - r0) * t)
                ch = r * chord * (.72 + 1.1 * t - 1.35 * t ** 2.6)
                sw = -cw * sweep * (t ** 2.2 - .28 * t)
                tw = pitch * (1.15 - .78 * t)
                ring = []
                for j in range(12):
                    u = 2 * math.pi * j / 12
                    x = math.cos(u) * ch * .5
                    z = math.sin(u) * ch * thick * (1 + .5 * math.cos(u)) * (1.25 - .7 * t)
                    y = (x * math.cos(tw) - z * math.sin(tw)) * cw
                    h = x * math.sin(tw) + z * math.cos(tw)
                    a = a0 + sw + y / q
                    ring.append(bm.verts.new(m @ V(q * math.cos(a), q * math.sin(a), h)))
                rings.append(ring)
            for p, q in zip(rings, rings[1:]):
                for j in range(12):
                    bm.faces.new((p[j], p[(j + 1) % 12], q[(j + 1) % 12], q[j]))
            bm.faces.new(rings[0])
            bm.faces.new(rings[-1])
            kit._finish(bm, mat_, angle=50)


def arc_shell(c, axis, prof, a0, a1, material, seg=64, bevel=.004, core=None, inset=.006, gaps=(), gap=.005, ref=X, cuts=(), shape=None):
    """Closed (radius, height) profile swept from a0 to a1 degrees round an axis. gaps: angles of panel cuts."""
    c, ax = Vector(c), Vector(axis).normalized()
    u = (Vector(ref) - ax * Vector(ref).dot(ax)).normalized()
    v = ax.cross(u)

    def build(prof_, b0, b1, m):
        k = max(3, int(seg * abs(b1 - b0) / 360))
        rings = []
        for i in range(k + 1):
            a = RAD(b0 + (b1 - b0) * i / k)
            d = u * math.cos(a) + v * math.sin(a)
            pr = [shape(i / k, r, h) for r, h in prof_] if shape else prof_
            rings.append([c + d * r + ax * h for r, h in pr])
        bm = bmesh.new()
        vs = [[bm.verts.new(p) for p in q] for q in rings]
        n = len(prof_)
        bm.faces.new(vs[0])
        bm.faces.new(vs[-1])
        for p, q in zip(vs, vs[1:]):
            for j in range(n):
                bm.faces.new((p[j], p[(j + 1) % n], q[(j + 1) % n], q[j]))
        return kit._finish(bm, m)
    if core:
        cr, ch = sum(p[0] for p in prof) / len(prof), sum(p[1] for p in prof) / len(prof)
        inner = [(r + (cr - r) * min(.8, inset / max(1e-4, math.hypot(r - cr, h - ch))), h + (ch - h) * min(.8, inset / max(1e-4, math.hypot(r - cr, h - ch)))) for r, h in prof]
        k = DEG(inset / max(p[0] for p in prof)) * math.copysign(1, a1 - a0)
        build(inner, a0 + k, a1 - k, core)
    ob = build(prof, a0, a1, material)
    cs = list(cuts)
    rm = max(p[0] for p in prof)
    for g in gaps:
        a = RAD(g)
        d = u * math.cos(a) + v * math.sin(a)
        t = ax.cross(d)
        q = c + d * rm
        cs.append(kit.beam(q - t * gap / 2, q + t * gap / 2, (rm * 1.2, 4), (rm * 1.2, 4), material, up=ax, bevel=0))
    if cs:
        cut(ob, *cs, bevel=0)
    return finish(ob, bevel, 2, 28)


def full_ring(c, axis, prof, material, seg=96, angle=28):
    return lathe(list(prof) + [prof[0]], c, axis, material, seg=seg, angle=angle)


def motor(c, axis, r, h, fins=18, cell=True):
    """Outrunner in a finned can. The amber winding shows between the fins: that is the weak point."""
    c, a = Vector(c), Vector(axis).normalized()
    lathe([(0, -h * .5), (r * .55, -h * .5), (r * .80, -h * .42), (r * .86, -h * .30), (r * .86, h * .34), (r * .72, h * .46), (0, h * .46)], c, a,
          "amber_cell" if cell else "graphite", seg=48)
    m = frame(c, c + a)
    for i in range(fins):
        t = 2 * math.pi * i / fins
        d = (m.to_3x3() @ V(math.cos(t), math.sin(t), 0)).normalized()
        beam(c + d * r * .93 - a * h * .33, c + d * r * .93 + a * h * .36, (r * .055, r * .17), (r * .055, r * .17), "anodized", up=d, bevel=0)
    for z0, z1, rr in ((-.52, -.32, 1.), (.32, .50, 1.)):
        lathe([(0, z0 * h), (rr * r * .9, z0 * h), (rr * r, (z0 + .04) * h), (rr * r, (z1 - .04) * h), (rr * r * .9, z1 * h), (0, z1 * h)], c, a, "graphite", seg=56, angle=28)
    ring_of(screw, c - a * h * .52, -a, r * .7, 8, r=r * .06)


def barrel(p, d, L, r, bore=None, material="gunmetal", brake=True, shroud=None, seg=32):
    """Gun barrel from p along d with a hollow muzzle and an optional slotted shroud."""
    p, d = Vector(p), Vector(d).normalized()
    b = bore or r * .55
    lathe([(r * 1.15, 0), (r * 1.15, L * .10), (r, L * .13), (r * .92, L * .985), (r * .86, L), (b, L), (b * .96, L - r * 5), (0, L - r * 5)], p, d, material, seg=seg, angle=28)
    disc(p + d * (L - r * 4.6), d, b * .95, .001, "polymer", bevel=0)
    if brake:
        q = L * .86
        ob = R.lathe([(r * 1.25, 0), (r * 1.45, r * .4), (r * 1.45, L - q - r * .2), (r * 1.3, L - q + r * .2), (b * 1.15, L - q + r * .2), (b * 1.15, 0), (r * 1.25, 0)], p + d * q, d, "graphite", seg=seg, angle=28)
        up = d.orthogonal().normalized()
        sd = d.cross(up)
        slots = []
        for i in range(3):
            c = p + d * (q + (L - q) * (.28 + .22 * i))
            w = (L - q) * .10
            for k in (up, sd):
                slots.append(kit.beam(c - k * r * 2, c + k * r * 2, (w, r * 1.1), (w, r * 1.1), "graphite", up=k.cross(d), bevel=0))
        cut(ob, *slots, bevel=.0008)
    if shroud:
        a, z, rr = shroud
        ob = R.lathe([(rr * .9, 0), (rr, rr * .1), (rr, (z - a) * L - rr * .1), (rr * .9, (z - a) * L), (rr * .84, (z - a) * L), (rr * .84, 0), (rr * .9, 0)], p + d * a * L, d, "shell2", seg=40, angle=28)
        up = d.orthogonal().normalized()
        slots = []
        n = max(2, int((z - a) * L / (rr * 1.8)))
        for i in range(n):
            c = p + d * (a * L + (z - a) * L * (i + .5) / n)
            for k in range(3):
                u = Matrix.Rotation(k * math.pi / 3, 3, d) @ up
                slots.append(kit.beam(c - u * rr * 2, c + u * rr * 2, (rr * .95, rr * .34), (rr * .95, rr * .34), "shell2", up=u.cross(d), bevel=0))
        cut(ob, *slots, bevel=.001)


def eye(c, d, r, lamp="lamp_red", hood=.5):
    """Status lamp in a deep dark bezel."""
    c, d = Vector(c), Vector(d).normalized()
    lathe([(r * 1.1, -r), (r * 1.5, -r * .9), (r * 1.55, r * hood * .8), (r * 1.45, r * hood), (r * 1.15, r * hood), (r * 1.02, 0), (0, 0)], c, d, "graphite", seg=48, angle=28)
    disc(c + d * r * .05, d, r * .82, r * .06, lamp, seg=40, bevel=0)
    torus(c + d * r * .10, d, r * .90, r * .07, "alu", seg=48, rseg=8)


def louvres(c, n, up, w, h, k, depth=.03, blade="graphite", back="polymer", frame_="graphite", tilt=40, rim=.012):
    """Open louvre bay with a frame; back can be amber."""
    n, up = Vector(n).normalized(), Vector(up)
    up = (up - n * up.dot(n)).normalized()
    x, c = up.cross(n), Vector(c)
    beam(c - n * (depth + .004), c - n * depth, (w, h), (w, h), back, up=up, bevel=0)
    for s in (-1, 1):
        q = c + x * s * (w / 2 + rim / 2)
        beam(q - n * depth, q + n * .003, (rim, h + rim * 2), (rim, h + rim * 2), frame_, up=up, bevel=.0015)
        q = c + up * s * (h / 2 + rim / 2)
        beam(q - n * depth, q + n * .003, (w, rim), (w, rim), frame_, up=up, bevel=.0015)
    t = RAD(tilt)
    d = n * math.cos(t) - up * math.sin(t)
    for i in range(k):
        q = c + up * ((i + .5) / k - .5) * h - n * depth * .48
        ob = beam(q - d * depth * .5, q + d * depth * .42, (w, h / k * .16), (w, h / k * .16), blade, up=d.cross(x), bevel=0)
    return ob


def cell_bank(c, n, up, w, h, k, r=None, cage="graphite", depth=.05, bars=2):
    """Bare amber power core: glowing tubes in a dark cage. The robot's weak point."""
    n, up = Vector(n).normalized(), Vector(up).normalized()
    x, c = up.cross(n), Vector(c)
    r = r or w / k * .44
    beam(c - n * depth, c - n * (depth * .75), (w, h), (w, h), "amber_deep", up=up, bevel=0)
    for i in range(k):
        q = c + x * ((i + .5) / k - .5) * w - n * (depth * .40)
        rod(q - up * h * .49, q + up * h * .49, r, "amber_cell", seg=28)
    e = .013 + .02 * min(w, h)
    for s in (-1, 1):
        q = c + x * s * (w / 2 + e / 2)
        beam(q - n * depth * 1.2, q + n * .010, (e, h + e * 2), (e, h + e * 2), cage, up=up, bevel=.003)
        q = c + up * s * (h / 2 + e / 2)
        beam(q - n * depth * 1.2, q + n * .010, (w, e), (w, e), cage, up=up, bevel=.003)
        screws([c + x * s * (w / 2 + e / 2) + up * b * (h / 2 + e / 2) + n * .010 for b in (-1, 0, 1)], n, e * .26)
    for i in range(bars):
        q = c + up * ((i + 1) / (bars + 1) - .5) * h + n * .002
        beam(q - n * .008, q + n * .006, (w, e * .55), (w, e * .55), cage, up=up, bevel=.002)


def limb(a, b, secs, material="shell", up=Z, gaps=(), core="graphite", bevel=.005, gap=.004, inset=.007, cuts=(), off=(0, 0)):
    """pod() with free cuts and an offset. secs: (t, half width, half height, chamfer 0..1[, dx, dy])."""
    a, b = Vector(a), Vector(b)
    m = frame(a, b, up)
    L = (b - a).length
    rings = []
    for s in secs:
        t, w, h, c = s[:4]
        ox, oy = (s[4], s[5]) if len(s) > 4 else (0, 0)
        k = c * min(w, h)
        rings.append([m @ V(x + ox + off[0], y + oy + off[1], t * L) for x, y in ((w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k), (-w + k, -h))])
    d = (b - a).normalized() * gap / 2
    cs = list(cuts)
    for t in gaps:
        q = m @ V(0, 0, t * L)
        cs.append(kit.beam(q - d, q + d, (2, 2), (2, 2), material, up=up, bevel=0))
    return hull(rings, material, bevel, cs, core if (gaps or cuts) else None, inset)


def hub(c, axis, r, w, face="graphite", cap="alu", fins=5, body="graphite"):
    """Sealed joint motor, second generation: smooth can with a thin finned band and an inset cap."""
    c, a = Vector(c), Vector(axis).normalized()
    prof = [(r * .80, -w / 2), (r * .95, -w / 2), (r, -w / 2 + r * .05), (r, -w * .10)]
    z0, z1 = -w * .08, w * .20
    for i in range(fins):
        p = (z1 - z0) / fins
        z = z0 + i * p
        prof += [(r * .91, z), (r * .91, z + p * .45), (r * .985, z + p * .5), (r * .985, z + p * .95)]
    prof += [(r, w * .22), (r, w / 2 - r * .05), (r * .95, w / 2), (r * .80, w / 2)]
    lathe(prof, c, a, body, seg=72, angle=25)
    for s in (-1, 1):
        q = c + a * s * w / 2
        lathe([(r * .81, -.004), (r * .81, r * .02), (r * .78, r * .05), (r * .56, r * .05), (r * .54, -r * .03), (r * .34, -r * .03), (r * .32, r * .06), (r * .28, r * .08), (0, r * .08)], q, a * s, face, seg=64, angle=25)
        ring_of(screw, q + a * s * r * .05, a * s, r * .67, 8 if r < .08 else 12, r=r * .055)
        disc(q + a * s * r * .085, a * s, r * .21, r * .02, cap, seg=36, bevel=.001)


def aerial(p, h, lean=(0, 0), r=.003):
    p = Vector(p)
    t = p + V(lean[0], lean[1], h)
    lathe([(r * 4, 0), (r * 4, r * 6), (r * 2.8, r * 11), (r * 2, h * .22)], p, t - p, "polymer", seg=20)
    rod(p.lerp(t, .2), t, r, "polymer", r2=r * .55, seg=10)


# ------------------------------------------------------------------------------------------------ stage
FOG = (.415, .432, .437)


def _fbm(x, y, freq, octaves, seed, gain=.5):
    """Tileable-free value noise on numpy grids."""
    rs = np.random.RandomState(seed)
    out, amp = np.zeros_like(x), 1.
    for _ in range(octaves):
        t = rs.rand(257, 257).astype(np.float32)
        u, v = x * freq + rs.rand() * 90, y * freq + rs.rand() * 90
        i, j = np.floor(u).astype(int), np.floor(v).astype(int)
        fu, fv = u - i, v - j
        fu, fv = fu * fu * (3 - 2 * fu), fv * fv * (3 - 2 * fv)
        i, j = i % 256, j % 256
        out += amp * ((t[i, j] * (1 - fu) + t[i + 1, j] * fu) * (1 - fv) + (t[i, j + 1] * (1 - fu) + t[i + 1, j + 1] * fu) * fv - .5)
        amp *= gain
        freq *= 2.03
    return out


def _grid_mesh(name, x, y, z):
    n, m = x.shape
    co = np.stack([x, y, z], -1).reshape(-1, 3).astype(np.float32)
    i = np.arange((n - 1) * (m - 1)) + np.repeat(np.arange(n - 1), m - 1)
    quads = np.stack([i, i + m, i + m + 1, i + 1], -1).astype(np.int32)
    me = D.meshes.new(name)
    me.vertices.add(len(co))
    me.vertices.foreach_set("co", co.ravel())
    me.loops.add(quads.size)
    me.loops.foreach_set("vertex_index", quads.ravel())
    me.polygons.add(len(quads))
    me.polygons.foreach_set("loop_start", np.arange(0, quads.size, 4, dtype=np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(len(quads), bool))
    me.update()
    ob = D.objects.new(name, me)
    C.scene.collection.objects.link(ob)
    return ob


def _fogged(nt, shader, out, near, far, top=1.0):
    """Mixes a shader into the haze with the length of the camera ray."""
    N, L = nt.nodes.new, nt.links.new
    lp, mr, em, mx = N("ShaderNodeLightPath"), N("ShaderNodeMapRange"), N("ShaderNodeEmission"), N("ShaderNodeMixShader")
    mr.interpolation_type = "SMOOTHSTEP"
    L(lp.outputs["Ray Length"], mr.inputs[0])
    mr.inputs[1].default_value, mr.inputs[2].default_value, mr.inputs[4].default_value = near, far, top
    em.inputs[0].default_value = (*FOG, 1)
    L(mr.outputs[0], mx.inputs[0])
    L(shader, mx.inputs[1])
    L(em.outputs[0], mx.inputs[2])
    L(mx.outputs[0], out.inputs[0])


def stage(size, ground=0., contacts=(), furrows=(), seed=5, extent=None, sun=(-.74, -.26, -.47), sun_energy=5.9, wet=.30, puddle=1., far=True, dist=None):
    """Tidal flat at height `ground`. size: longest side of the robot in metres. contacts: (x, y, r) where something stands."""
    sc = C.scene
    kit._cycles(64)
    sc.cycles.use_denoising = True
    sc.cycles.denoising_input_passes = "RGB_ALBEDO_NORMAL"
    sc.cycles.max_bounces, sc.cycles.diffuse_bounces, sc.cycles.glossy_bounces = 6, 3, 4
    sc.cycles.use_adaptive_sampling, sc.cycles.adaptive_threshold = True, .02
    sc.cycles.sample_clamp_indirect = 4
    sc.render.use_persistent_data = True
    sc.view_settings.view_transform, sc.view_settings.look = "AgX", "AgX - Medium High Contrast"
    sc.view_settings.exposure = .12
    w = D.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    N, L = nt.nodes.new, nt.links.new
    bg = nt.nodes["Background"]
    sky = N("ShaderNodeTexSky")
    new = "MULTIPLE_SCATTERING" in sky.bl_rna.properties["sky_type"].enum_items.keys()
    sky.sky_type = "MULTIPLE_SCATTERING" if new else "NISHITA"
    sky.sun_disc = False
    sky.sun_elevation, sky.sun_rotation = RAD(16), RAD(150)
    sky.air_density = 1.2
    setattr(sky, "aerosol_density" if new else "dust_density", 3.0)
    tc, mp, cl, rp, mx = N("ShaderNodeTexCoord"), N("ShaderNodeMapping"), N("ShaderNodeTexNoise"), N("ShaderNodeValToRGB"), N("ShaderNodeMix")
    mp.inputs["Scale"].default_value = (1, 1, 3.4)
    cl.inputs["Scale"].default_value, cl.inputs["Detail"].default_value, cl.inputs["Distortion"].default_value = 2.1, 8, .3
    L(tc.outputs["Generated"], mp.inputs[0])
    L(mp.outputs[0], cl.inputs[0])
    L(cl.outputs[0], rp.inputs[0])
    rp.color_ramp.elements[0].position, rp.color_ramp.elements[1].position = .30, .62
    mx.data_type = "RGBA"
    L(rp.outputs[0], mx.inputs[0])
    hs, grey = N("ShaderNodeVectorMath"), N("ShaderNodeHueSaturation")
    hs.operation = "SCALE"
    hs.inputs["Scale"].default_value = .16
    grey.inputs["Saturation"].default_value = .45
    L(sky.outputs[0], grey.inputs["Color"])
    L(grey.outputs[0], hs.inputs[0])
    L(hs.outputs[0], mx.inputs[6])
    mx.inputs[7].default_value = (.95, .93, .90, 1)
    L(mx.outputs[2], bg.inputs[0])
    bg.inputs[1].default_value = .66
    # what the camera sees behind everything: haze at the horizon, soft cloud above
    sep, cm, mr, c2 = N("ShaderNodeSeparateXYZ"), N("ShaderNodeBackground"), N("ShaderNodeMapRange"), N("ShaderNodeMix")
    L(tc.outputs["Generated"], sep.inputs[0])
    L(sep.outputs[2], mr.inputs[0])
    mr.interpolation_type = "SMOOTHSTEP"
    mr.inputs[1].default_value, mr.inputs[2].default_value, mr.inputs[4].default_value = .02, .42, .55
    c2.data_type = "RGBA"
    c3 = N("ShaderNodeMix")
    c3.data_type = "RGBA"
    r2 = N("ShaderNodeMapRange")
    r2.interpolation_type = "SMOOTHSTEP"
    L(cl.outputs[0], r2.inputs[0])
    r2.inputs[1].default_value, r2.inputs[2].default_value = .36, .66
    L(r2.outputs[0], c3.inputs[0])
    c3.inputs[6].default_value, c3.inputs[7].default_value = (.265, .285, .300, 1), (.56, .575, .575, 1)
    L(mr.outputs[0], c2.inputs[0])
    c2.inputs[6].default_value = (*FOG, 1)
    L(c3.outputs[2], c2.inputs[7])
    L(c2.outputs[2], cm.inputs[0])
    lp, ms = N("ShaderNodeLightPath"), N("ShaderNodeMixShader")
    L(lp.outputs["Is Camera Ray"], ms.inputs[0])
    L(bg.outputs[0], ms.inputs[1])
    L(cm.outputs[0], ms.inputs[2])
    L(ms.outputs[0], nt.nodes["World Output"].inputs[0])
    for name, e, col, d, ang in (("sun", sun_energy, (1, .88, .72), sun, 1.2), ("fill", 1.35, (.86, .92, 1), (.55, .75, -.38), 40)) + ((("under", .55, (.72, .84, 1), (.35, .3, .85), 70),) if STATE["floating"] else ()):
        l = D.lights.new(name, "SUN")
        l.energy, l.color, l.angle = e, col, RAD(ang)
        o = D.objects.new(name, l)
        sc.collection.objects.link(o)
        o.rotation_euler = Vector(d).to_track_quat("-Z", "Y").to_euler()

    # ground: shallow bars and pools, wave ripples on the bars, everything flat again far away
    half = extent or max(3.2, size * 2.1)
    ni, no = 900, 210
    step = 2 * half / (ni - 1)
    q, lo_, hi_ = 430. / step, 1.0001, 1.2
    for _ in range(60):                               # growth that reaches the horizon in `no` steps
        mid = (lo_ + hi_) / 2
        lo_, hi_ = (mid, hi_) if (mid ** no - 1) / (mid - 1) < q else (lo_, mid)
    grow = step * np.cumsum(lo_ ** np.arange(1, no + 1))
    g = np.concatenate([-half - grow[::-1], np.linspace(-half, half, ni), half + grow]).astype(np.float32)
    n = len(g)
    x, y = np.meshgrid(g, g, indexing="ij")
    sp = np.gradient(g)
    sp = np.maximum(*np.meshgrid(sp, sp, indexing="ij"))
    fine = np.clip((.034 - sp) / .018, 0, 1)          # ripples only where the mesh can hold them
    k = max(1., size / 2.)
    h = .055 * _fbm(x, y, .55 / k, 3, seed) * 2 * k ** .5
    wob = _fbm(x, y, .9, 3, seed + 1) * 2.4
    ph = (x * .34 + y * .94) * 2 * math.pi / .105 + wob * 9
    amp = np.clip(_fbm(x, y, .5, 2, seed + 2) * 2.2 + .62, 0, 1) * fine
    mask = (abs(x) < half) & (abs(y) < half)
    level = float(np.quantile(h[mask], wet))
    dryness = np.clip((h - level - .006) / .030, 0, 1)   # water has washed the ripples flat along the edge of a pool
    dryness = dryness * dryness * (3 - 2 * dryness)
    h += .0062 * amp * dryness * (np.sin(ph) + .28 * np.sin(2 * ph + .8)) + .012 * _fbm(x, y, 7., 5, seed + 3) * fine
    h -= level                                        # water stands at 0 here
    lift = -.008                                      # water and mud close over the soles by a few millimetres
    for cx, cy, cr in contacts:                       # settled under a foot or a wheel, pushed up round it
        d = np.hypot(x - cx, y - cy)
        t = np.clip(1 - (d - cr) / (cr * 1.3 + .05), 0, 1)
        t = t * t * (3 - 2 * t)
        rim = np.exp(-((d - cr * (1.25 + .5 * wob / 2.4)) / (cr * .30 + .01)) ** 2) * np.clip(.5 + wob, 0, 1)
        h = h * (1 - t) + np.clip(h, -.010, .004) * t + .008 * rim * np.clip((h - .003) / .02, 0, 1)   # no island in a pool: it stands in the water
    for (ax, ay), (bx, by), fw, fd in furrows:        # ploughed track: a trench with a crumbling bank on both sides
        ex, ey = bx - ax, by - ay
        ln_ = math.hypot(ex, ey)
        tt = np.clip(((x - ax) * ex + (y - ay) * ey) / ln_ ** 2, 0, 1)
        d = np.hypot(x - ax - tt * ex, y - ay - tt * ey) + wob * fw * .12
        near = d < fw * 3
        saw = .5 + .5 * np.sin(tt * ln_ * 2 * math.pi / .16 + wob)
        cut_ = -fd * np.exp(-(d / (fw * .62)) ** 4) * (.88 + .12 * saw) + fd * .62 * np.clip(.75 + .22 * saw + .9 * wob, .15, 1.5) * np.exp(-((d - fw * 1.05) / (fw * .30)) ** 2)
        h = np.where(near, h + cut_, h)
    o = _grid_mesh("ground", x, y, h)
    o.location.z = ground - lift
    m = D.materials.new("mud")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out, b = N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfPrincipled")
    tc = N("ShaderNodeTexCoord")
    sp = N("ShaderNodeSeparateXYZ")
    L(tc.outputs["Object"], sp.inputs[0])

    def noise(s, detail, rough=.6, stretch=(1, 1, 1)):
        q, mpp = N("ShaderNodeTexNoise"), N("ShaderNodeMapping")
        mpp.inputs["Scale"].default_value = stretch
        L(tc.outputs["Object"], mpp.inputs[0])
        q.inputs["Scale"].default_value, q.inputs["Detail"].default_value, q.inputs["Roughness"].default_value = 1 / s, detail, rough
        L(mpp.outputs[0], q.inputs[0])
        return q.outputs[0]

    def rg(v, a, z, c=0., d=1.):
        q = N("ShaderNodeMapRange")
        q.interpolation_type = "SMOOTHSTEP"
        L(v, q.inputs[0])
        for i, t in enumerate((a, z, c, d)):
            q.inputs[i + 1].default_value = t
        return q.outputs[0]

    def mixc(fac, a, z):
        q = N("ShaderNodeMix")
        q.data_type = "RGBA"
        for s, v in zip((q.inputs[0], q.inputs[6], q.inputs[7]), (fac, a, z)):
            if isinstance(v, (int, float, tuple)):
                s.default_value = v
            else:
                L(v, s)
        return q.outputs[2]
    dry = mixc(rg(noise(.09, 9, .68), .32, .70), (*kit.lin("#4B4438"), 1), (*kit.lin("#766D5E"), 1))
    dry = mixc(rg(noise(1.7, 5), .35, .65, 0, .45), dry, (*kit.lin("#544B3D"), 1))
    dry = mixc(rg(noise(.012, 3, .7), .60, .74, 0, .5), dry, (*kit.lin("#8E8676"), 1))      # shell grit
    jig = N("ShaderNodeMath")
    jig.operation = "MULTIPLY_ADD"
    L(noise(.16, 6), jig.inputs[0])
    jig.inputs[1].default_value, jig.inputs[2].default_value = .020, -.010
    hh = N("ShaderNodeMath")
    L(sp.outputs[2], hh.inputs[0])
    L(jig.outputs[0], hh.inputs[1])
    damp = mixc(rg(hh.outputs[0], .012, .052), (*kit.lin("#3E372D"), 1), dry)       # broad dark margin that dries out uphill
    c_ = mixc(rg(hh.outputs[0], .000, .012), (*kit.lin("#322C24"), 1), damp)
    c_ = mixc(rg(sp.outputs[2], -.060, -.004), (*kit.lin("#171713"), 1), c_)          # under water: darker with depth
    L(c_, b.inputs["Base Color"])
    L(rg(hh.outputs[0], .002, .040, .56, .90), b.inputs["Roughness"])
    b.inputs["Specular IOR Level"].default_value = .16
    bp, bp2 = N("ShaderNodeBump"), N("ShaderNodeBump")
    bp.inputs["Strength"].default_value, bp.inputs["Distance"].default_value = .8, .006
    L(noise(.02, 8, .72), bp.inputs["Height"])
    lp_, wv, mw = N("ShaderNodeLightPath"), N("ShaderNodeTexWave"), N("ShaderNodeMapping")
    mw.inputs["Rotation"].default_value = (0, 0, RAD(-20))
    L(tc.outputs["Object"], mw.inputs[0])
    L(mw.outputs[0], wv.inputs[0])
    wv.bands_direction = "Y"
    wv.inputs["Scale"].default_value, wv.inputs["Distortion"].default_value, wv.inputs["Detail"].default_value, wv.inputs["Detail Scale"].default_value = 3., 9., 3., .35
    b0 = N("ShaderNodeBump")
    b0.inputs["Distance"].default_value = .010
    L(wv.outputs[0], b0.inputs["Height"])
    ln = N("ShaderNodeVectorMath")
    ln.operation = "LENGTH"
    L(tc.outputs["Object"], ln.inputs[0])
    L(rg(ln.outputs["Value"], half * .9, half * 1.6, 0, .8), b0.inputs["Strength"])
    L(b0.outputs[0], bp.inputs["Normal"])
    bp2.inputs["Strength"].default_value, bp2.inputs["Distance"].default_value = .55, .0016
    L(noise(.0035, 3, .7), bp2.inputs["Height"])
    L(bp.outputs[0], bp2.inputs["Normal"])
    L(bp2.outputs[0], b.inputs["Normal"])
    k = dist or size * 4.
    _fogged(nt, b.outputs[0], out, k * .7, k * 9.0)
    o.data.materials.append(m)
    # standing water: near flat, a breath of wind on it
    me = D.meshes.new("water")
    q = 430.
    me.from_pydata([(-q, -q, 0), (q, -q, 0), (q, q, 0), (-q, q, 0)], [], [(0, 1, 2, 3)])
    wo = D.objects.new("water", me)
    wo.location.z = ground - lift
    sc.collection.objects.link(wo)
    m = D.materials.new("water")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out, gl, tr, mxs, fr, bp = (N("ShaderNodeOutputMaterial"), N("ShaderNodeBsdfGlossy"), N("ShaderNodeBsdfTransparent"), N("ShaderNodeMixShader"),
                                N("ShaderNodeFresnel"), N("ShaderNodeBump"))
    fr.inputs[0].default_value = 1.34
    gl.inputs["Roughness"].default_value = .02
    tr.inputs[0].default_value = (.80, .77, .68, 1)
    tc, ns, mpw = N("ShaderNodeTexCoord"), N("ShaderNodeTexNoise"), N("ShaderNodeMapping")
    mpw.inputs["Scale"].default_value = (1, 2.6, 1)
    mpw.inputs["Rotation"].default_value = (0, 0, RAD(24))
    L(tc.outputs["Object"], mpw.inputs[0])
    L(mpw.outputs[0], ns.inputs[0])
    ns.inputs["Scale"].default_value, ns.inputs["Detail"].default_value = 11., 5
    bp.inputs["Strength"].default_value, bp.inputs["Distance"].default_value = .30, .005
    L(ns.outputs[0], bp.inputs["Height"])
    L(bp.outputs[0], gl.inputs["Normal"])
    L(bp.outputs[0], fr.inputs["Normal"])
    L(fr.outputs[0], mxs.inputs[0])
    L(tr.outputs[0], mxs.inputs[1])
    L(gl.outputs[0], mxs.inputs[2])
    _fogged(nt, mxs.outputs[0], out, k * .7, k * 9.0)
    me.materials.append(m)

    # pebbles, shell bits and wrack
    r = random.Random(seed)

    def ground_at(px, py):
        i, j = int(np.searchsorted(g, px)), int(np.searchsorted(g, py))
        return float(h[min(n - 1, max(0, i)), min(n - 1, max(0, j))])
    LIB["_stone"] = dict(col="#5F594F", rough=.82, dust=.35, grain=.01, bump=.3, rv=.2)
    LIB["_pale"] = dict(col="#B3AC9C", rough=.7, dust=.4, grain=.006, bump=.2, rv=.2)
    LIB["_wrack"] = dict(col="#17150C", rough=.48, rv=.2)
    keep = [(cx, cy, cr) for cx, cy, cr in contacts]
    for mname, count, lo_, hi_, sub in (("_stone", 420, .004, .030, 2), ("_pale", 260, .002, .007, 1)):
        bm = bmesh.new()
        for i in range(count):
            if i % 5 == 0:
                c0 = (r.uniform(-.9, .9) * half, r.uniform(-.9, .9) * half)
            px, py = c0[0] + r.gauss(0, .22 * half), c0[1] + r.gauss(0, .22 * half)
            if max(abs(px), abs(py)) > half * .95 or any(math.hypot(px - a, py - b_) < c_ * 1.15 for a, b_, c_ in keep):
                continue
            s_ = lo_ + (hi_ - lo_) * r.random() ** 4
            mt = Matrix.Translation((px, py, ground_at(px, py) + s_ * .12)) @ Euler((r.uniform(-.4, .4), r.uniform(-.4, .4), r.random() * 6)).to_matrix().to_4x4()
            geom = bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=s_, matrix=mt @ Matrix.Diagonal((1, r.uniform(.6, .95), r.uniform(.35, .65), 1)))
            for vv in geom["verts"]:
                vv.co += Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))) * s_ * .07
        me = D.meshes.new(mname)
        bm.to_mesh(me)
        for p in me.polygons:
            p.use_smooth = True
        a = me.attributes.new("rest", "FLOAT_VECTOR", "POINT")
        co = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("co", co)
        a.data.foreach_set("vector", co)
        so = D.objects.new(mname, me)
        so.location.z = ground - lift
        sc.collection.objects.link(so)
        sm = D.materials.new(mname)
        sm.use_nodes = True
        build_material(sm, 1.)
        me.materials.append(sm)
    bm = bmesh.new()                                  # bladder wrack: wet matted heaps, a few loose strands trailing downhill
    for _ in range(15):
        px, py = r.uniform(-.85, .85) * half, r.uniform(-.85, .85) * half
        if any(math.hypot(px - a, py - b_) < c_ * 2.6 for a, b_, c_ in keep):
            continue
        big, lie = r.uniform(.5, 1.25), r.random() * 6.28
        for _k in range(int(46 * big)):
            loose = _k % 9 == 0
            a, wd = lie + r.gauss(0, 1.1), r.uniform(.0022, .0058)
            rr = (.075 if not loose else .15) * big
            qx, qy, prev = px + r.gauss(0, rr) * 1.5 * math.cos(lie) - r.gauss(0, rr) * .6 * math.sin(lie), py + r.gauss(0, rr) * 1.5 * math.sin(lie) + r.gauss(0, rr) * .6 * math.cos(lie), None
            base = .016 * big * math.exp(-((qx - px) ** 2 + (qy - py) ** 2) / (.011 * big)) * r.random()
            for i in range(9 if not loose else 14):
                a += r.gauss(0, .30)
                qx, qy = qx + math.cos(a) * .016, qy + math.sin(a) * .016
                if max(abs(qx), abs(qy)) > half * .95:
                    break
                e = wd * (.35 + math.sin(math.pi * (i + 1) / 16)) * (1.5 if i % 4 == 2 else 1)
                z_ = max(.0, ground_at(qx, qy)) + .0025 + base + .0015 * math.sin(i * 1.7 + a)
                cur = [bm.verts.new((qx - math.sin(a) * e, qy + math.cos(a) * e, z_ - e * .5)), bm.verts.new((qx, qy, z_ + e * .5)), bm.verts.new((qx + math.sin(a) * e, qy - math.cos(a) * e, z_ - e * .5))]
                if prev:
                    bm.faces.new((prev[0], prev[1], cur[1], cur[0]))
                    bm.faces.new((prev[1], prev[2], cur[2], cur[1]))
                prev = cur
    me = D.meshes.new("wrack")
    bm.to_mesh(me)
    for p in me.polygons:
        p.use_smooth = True
    me.attributes.new("rest", "FLOAT_VECTOR", "POINT")
    so = D.objects.new("wrack", me)
    so.location.z = ground - lift
    sc.collection.objects.link(so)
    sm = D.materials.new("_wrack")
    sm.use_nodes = True
    build_material(sm, 1.)
    next(q for q in sm.node_tree.nodes if q.type == "BSDF_PRINCIPLED").inputs["Specular IOR Level"].default_value = .22
    me.materials.append(sm)
    if far:
        _horizon(ground, k, seed)
    return lambda px, py: ground - lift + max(0., ground_at(px, py))


def _horizon(ground, k, seed):
    """Sea defences far out in the haze: a long wall with buttresses, a few lamp masts, a beacon frame."""
    r = random.Random(seed + 40)
    bm = bmesh.new()

    def blk(x, y, z, sx, sy, sz, rz=0.):
        bmesh.ops.create_cube(bm, size=1, matrix=Matrix.Translation((x, y, ground + z + sz / 2)) @ Matrix.Rotation(rz, 4, "Z") @ Matrix.Diagonal((sx, sy, sz, 1)))
    def bar(p, q, w):
        p, q = Vector(p), Vector(q)
        d = q - p
        bmesh.ops.create_cube(bm, size=1, matrix=Matrix.Translation((p + q) / 2 + Z * ground) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4() @ Matrix.Diagonal((w, w, d.length, 1)))
    # one unbroken sea wall all the way round, stepped and leaning here and there
    n = 92
    hh = 2.4
    for i in range(n):
        a = RAD(360 / n * i)
        dist = 96 + 7 * math.sin(3 * a + 1) + 4 * math.sin(7 * a)
        if r.random() < .22:
            hh = r.choice((2.2, 2.35, 2.45, 2.6))
        c = V(math.cos(a), math.sin(a), 0) * dist
        rz = a + math.pi / 2
        gap = r.random() < .16                              # breached: a heap of blocks instead of the wall
        if gap:
            for _q in range(5):
                blk(c.x + r.uniform(-3, 3), c.y + r.uniform(-3, 3), -.6, r.uniform(1, 3), r.uniform(1, 3), r.uniform(.6, 1.9), r.random() * 3)
            continue
        blk(c.x, c.y, -.4, 2 * math.pi * dist / n * 1.04, 2.2, hh, rz)
        blk(c.x, c.y, hh - .4, 2 * math.pi * dist / n * 1.04, 2.9, .28, rz)
        for _q in range(r.choice((0, 0, 1, 2))):
            blk(c.x + r.uniform(-3, 3) * math.sin(a), c.y - r.uniform(-3, 3) * math.cos(a), hh - .3, r.uniform(.3, 1.6), 1., r.uniform(.5, 1.6), rz)
        if i % 3 == 0:
            e = c * (1 - 1.5 / dist)
            blk(e.x, e.y, -.4, .8, 1.8, hh * .75, rz)
    # quay cranes and pylons standing behind it, two of them broken
    for ang, dist, kind in ((74, 118, 0), (97, 124, 1), (121, 112, 2), (52, 116, 1), (203, 116, 0), (232, 122, 1), (262, 114, 2), (292, 120, 0), (338, 118, 1), (16, 120, 2)):
        a = RAD(ang)
        c, t = V(math.cos(a), math.sin(a), 0) * dist, V(-math.sin(a), math.cos(a), 0)
        if kind == 0:                                       # portal crane
            for o in (-3.2, 3.2):
                bar(c + t * o * 1.25, c + t * o + Z * 13, .55)
                bar(c + t * o * 1.12 + Z * 6, c - t * o * .02 + Z * 13, .28)
            bar(c - t * 14 + Z * 13.2, c + t * 7.5 + Z * 13.2, .75)
            bar(c + Z * 13, c + Z * 18.5, .5)
            for o in (-13, 7):
                bar(c + Z * 18.3, c + t * o + Z * 13.4, .16)
            blk((c + t * 5).x, (c + t * 5).y, 13.4, 3.4, 2.4, 1.9, a + math.pi / 2)
        elif kind == 1:                                     # lattice mast
            for o in (-1, 1):
                bar(c + t * o * 1.9, c + t * o * .35 + Z * 15, .26)
                for z in range(0, 14, 2):
                    w0, w1 = 1.9 - 1.55 * z / 15, 1.9 - 1.55 * (z + 2) / 15
                    bar(c + t * o * w0 + Z * z, c - t * o * w1 + Z * (z + 2), .13)
            for z, w in ((11.5, 3.6), (14, 2.6)):
                bar(c - t * w + Z * z, c + t * w + Z * z, .20)
        else:                                               # snapped crane, boom down on the wall
            for o in (-2.4, 2.4):
                bar(c + t * o * 1.2, c + t * (o + .9) + Z * 10.5, .55)
            bar(c + t * 5.5 + Z * 11.8, c - t * 12.5 + Z * 3.0, .7)
            bar(c + t * .8 + Z * 10.5, c + t * 1.5 + Z * 14.5, .45)
    me = D.meshes.new("far")
    bm.to_mesh(me)
    ob = D.objects.new("far", me)
    C.scene.collection.objects.link(ob)
    m = D.materials.new("far")
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out, b = nt.nodes.new("ShaderNodeOutputMaterial"), nt.nodes.new("ShaderNodeBsdfDiffuse")
    b.inputs[0].default_value = (.10, .10, .098, 1)
    _fogged(nt, b.outputs[0], out, 1., 105., .80)
    # mist lies on the flat: the feet of everything out there are lost in it
    mx = out.inputs[0].links[0].from_node
    old = mx.inputs[0].links[0].from_socket
    g, sp, mr, mm = (nt.nodes.new(q) for q in ("ShaderNodeNewGeometry", "ShaderNodeSeparateXYZ", "ShaderNodeMapRange", "ShaderNodeMath"))
    nt.links.new(g.outputs["Position"], sp.inputs[0])
    nt.links.new(sp.outputs[2], mr.inputs[0])
    mr.interpolation_type = "SMOOTHSTEP"
    mr.inputs[1].default_value, mr.inputs[2].default_value, mr.inputs[3].default_value, mr.inputs[4].default_value = ground - .3, ground + 7., 0., 1.
    q1 = nt.nodes.new("ShaderNodeMath")
    q1.operation = "SUBTRACT"
    q1.inputs[0].default_value = 1.
    nt.links.new(old, q1.inputs[1])
    q2 = nt.nodes.new("ShaderNodeMath")
    q2.operation = "MULTIPLY"
    nt.links.new(q1.outputs[0], q2.inputs[0])
    nt.links.new(mr.outputs[0], q2.inputs[1])
    mm.operation = "SUBTRACT"
    mm.inputs[0].default_value = 1.
    nt.links.new(q2.outputs[0], mm.inputs[1])
    nt.links.new(mm.outputs[0], mx.inputs[0])
    me.materials.append(m)


# ------------------------------------------------------------------------------------------------ camera
def bounds(objs):
    pts = []
    C.view_layer.update()
    for o in objs:
        if o.type != "MESH" or o.hide_render:
            continue
        co = np.empty(len(o.data.vertices) * 3, np.float32)
        o.data.vertices.foreach_get("co", co)
        m = np.array(o.matrix_world)
        pts.append(co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3])
    p = np.concatenate(pts)
    return p, Vector(p.min(0)), Vector(p.max(0))


def framing(p, view, size, lens=75, margin=1.12):
    """Where to aim and how far to stand so that all points p fill the picture. Returns (aim, distance, points in camera axes)."""
    d = Vector(view).normalized()
    q = d.to_track_quat("Z", "Y")
    w, h = size
    asp, k = (max(w, h) / w, max(w, h) / h), 18 / lens / margin
    cen = Vector((p.min(0) + p.max(0)) / 2)
    u = (p - np.array(cen)) @ np.array(q.to_matrix())
    for _ in range(6):
        ds = (np.maximum(abs(u[:, 0]) * asp[0], abs(u[:, 1]) * asp[1]) / k + u[:, 2]).max()
        a, b = u[:, 0] / (ds - u[:, 2]), u[:, 1] / (ds - u[:, 2])
        sx, sy = (a.max() + a.min()) / 2 * ds, (b.max() + b.min()) / 2 * ds
        u = u - np.array([sx, sy, 0])
        cen = cen + q @ V(sx, sy, 0)
    return cen, ds, u


def shoot(path, objs, view=(-.62, -1, .26), size=(1400, 1050), samples=48, lens=75, margin=1.12, fstop=None, shift=(0, 0), aim=None, dist=None, quality=None, focus=.45):
    """Frames objs from direction `view` (from the model to the camera) and renders."""
    sc = C.scene
    p, lo, hi = bounds(objs)
    d = Vector(view).normalized()
    q = d.to_track_quat("Z", "Y")
    cam = D.cameras.new("cam")
    cam.lens = lens
    co = D.objects.new("cam", cam)
    sc.collection.objects.link(co)
    w, h = size
    cen, ds, u = framing(p, view, size, lens, margin)
    if aim is not None:
        cen, ds = Vector(aim), dist
    co.location = cen + d * ds
    co.rotation_euler = q.to_euler()
    cam.shift_x, cam.shift_y = shift
    cam.clip_start, cam.clip_end = ds * .01, 900
    cam.dof.use_dof = True
    front = float(np.quantile(u[:, 2], .98))
    cam.dof.focus_distance = ds - front * focus * 2 * .5 if aim is None else ds
    # keep the whole robot sharp: blur disc at its far end stays near a pixel and a half
    span = float(u[:, 2].max() - u[:, 2].min()) if aim is None else .3 * ds
    cam.dof.aperture_fstop = fstop or max(4., (lens / 1000) ** 2 * span * .55 / (ds * ds) / (1.6 * .036 / max(w, h)))
    sc.camera = co
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.cycles.samples = samples
    sc.render.image_settings.file_format = "PNG"
    sc.render.image_settings.color_mode = "RGB"
    sc.render.filepath = os.path.abspath(path)
    bpy.ops.render.render(write_still=True)
    D.objects.remove(co)
    return tuple(round(v, 2) for v in hi - lo)
