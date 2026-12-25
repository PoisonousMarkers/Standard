"""Preview lighting and cameras: a hazy, low-sun tidal flat on a plain backdrop."""
import math
import os

import bpy
from mathutils import Vector

import kit

VIEWS = {"hero": (.62, 1, .30), "front": (0, 1, .04), "side": (1, 0, .04), "back": (-.55, -1, .38)}
FOG = "#B7B9B2"


def _setup(size):
    sc = bpy.context.scene
    if "sun" in bpy.data.objects:
        return
    kit._cycles(64)
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 5
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    bg = nt.nodes["Background"]
    # softly graded sky so metal has something to reflect; the camera sees flat fog
    tc, sep, ramp = (nt.nodes.new(k) for k in ("ShaderNodeTexCoord", "ShaderNodeSeparateXYZ", "ShaderNodeValToRGB"))
    nt.links.new(tc.outputs["Generated"], sep.inputs[0])
    nt.links.new(sep.outputs[2], ramp.inputs[0])
    ramp.color_ramp.elements[0].color = (.16, .145, .12, 1)
    ramp.color_ramp.elements[1].color = (.55, .68, .80, 1)
    e = ramp.color_ramp.elements.new(.08)
    e.color = (.95, .86, .70, 1)
    nt.links.new(ramp.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = .75
    cam_bg = nt.nodes.new("ShaderNodeBackground")
    cam_bg.inputs[0].default_value = (*kit.lin(FOG), 1)
    cam_bg.inputs[1].default_value = 1.0
    lp, mx = nt.nodes.new("ShaderNodeLightPath"), nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(lp.outputs["Is Camera Ray"], mx.inputs[0])
    nt.links.new(bg.outputs[0], mx.inputs[1])
    nt.links.new(cam_bg.outputs[0], mx.inputs[2])
    nt.links.new(mx.outputs[0], nt.nodes["World Output"].inputs[0])

    def light(name, energy, col, direction, angle):
        l = bpy.data.lights.new(name, "SUN")
        l.energy, l.color, l.angle = energy, col, math.radians(angle)
        o = bpy.data.objects.new(name, l)
        sc.collection.objects.link(o)
        o.rotation_euler = Vector(direction).to_track_quat("-Z", "Y").to_euler()
    light("sun", 4.2, (1, .86, .66), (-.75, -.62, -.72), 3)
    light("rim", 2.0, (.62, .78, 1), (.5, .9, -.35), 12)
    bpy.data.objects["rim"].visible_glossy = False      # or it burns white patches into the puddles
    me = bpy.data.meshes.new("ground")
    s = size * 60
    me.from_pydata([(-s, -s, 0), (s, -s, 0), (s, s, 0), (-s, s, 0)], [], [(0, 1, 2, 3)])
    g = bpy.data.objects.new("ground", me)
    sc.collection.objects.link(g)
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    n = nt.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = 3 / size
    n.inputs["Detail"].default_value = 8
    r = nt.nodes.new("ShaderNodeValToRGB")
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .3, .75
    r.color_ramp.elements[0].color = (*kit.lin("#6E6A5F"), 1)
    r.color_ramp.elements[1].color = (*kit.lin("#98917F"), 1)
    tc = nt.nodes.new("ShaderNodeTexCoord")
    nt.links.new(tc.outputs["Object"], n.inputs[0])
    nt.links.new(n.outputs[0], r.inputs[0])
    pn = nt.nodes.new("ShaderNodeTexNoise")
    pn.inputs["Scale"].default_value = 1.6 / size
    pn.inputs["Detail"].default_value = 3
    nt.links.new(tc.outputs["Object"], pn.inputs[0])
    pr = nt.nodes.new("ShaderNodeMapRange")
    pr.interpolation_type = "SMOOTHSTEP"
    pr.inputs[1].default_value, pr.inputs[2].default_value = .53, .60
    pr.inputs[3].default_value, pr.inputs[4].default_value = .9, .06
    nt.links.new(pn.outputs[0], pr.inputs[0])
    nt.links.new(pr.outputs[0], b.inputs["Roughness"])
    wet = nt.nodes.new("ShaderNodeMix")
    wet.data_type = "RGBA"
    nt.links.new(pr.outputs[0], wet.inputs[0])
    nt.links.new(r.outputs[0], wet.inputs[7])
    wet.inputs[6].default_value = (*kit.lin("#4A4840"), 1)
    nt.links.new(wet.outputs[2], b.inputs["Base Color"])
    # fade the floor into the fog with distance so there is no horizon line
    cd = nt.nodes.new("ShaderNodeNewGeometry")
    ln = nt.nodes.new("ShaderNodeVectorMath")
    ln.operation = "LENGTH"
    nt.links.new(cd.outputs["Position"], ln.inputs[0])
    mr = nt.nodes.new("ShaderNodeMapRange")
    mr.interpolation_type = "SMOOTHSTEP"
    mr.inputs[1].default_value, mr.inputs[2].default_value = size * .75, size * 3.2
    nt.links.new(ln.outputs["Value"], mr.inputs[0])
    fog, ms = nt.nodes.new("ShaderNodeEmission"), nt.nodes.new("ShaderNodeMixShader")
    fog.inputs[0].default_value = (*kit.lin(FOG), 1)
    nt.links.new(mr.outputs[0], ms.inputs[0])
    nt.links.new(b.outputs[0], ms.inputs[1])
    nt.links.new(fog.outputs[0], ms.inputs[2])
    nt.links.new(ms.outputs[0], nt.nodes["Material Output"].inputs[0])
    me.materials.append(m)


def shot(objs, path, view, res, samples, spec):
    lo, hi = kit.bounds(objs)
    size = max((hi - lo).length, .3)
    _setup(size)
    bpy.data.objects["ground"].location.z = 0 if spec.get("ground", True) else min(0, lo.z - .12 * size)
    d = Vector(spec.get("view", VIEWS[view]) if view == "hero" else VIEWS[view]).normalized()
    cam = bpy.data.cameras.new("cam")
    cam.lens = 65
    co = bpy.data.objects.new("cam", cam)
    bpy.context.scene.collection.objects.link(co)
    cen = (lo + hi) / 2
    q = d.to_track_quat("Z", "Y")
    co.rotation_euler = q.to_euler()
    # fit the real vertices into the frame
    inv = q.to_matrix().transposed()
    pts = [inv @ (o.matrix_world @ v.co - cen) for o in objs for v in o.data.vertices]
    w, h = (res, res) if isinstance(res, int) else res
    k = 18 / 65 / 1.10
    asp = max(w, h) / w, max(w, h) / h
    for _ in range(3):
        dist = max(max(abs(p.x) * asp[0], abs(p.y) * asp[1]) / k + p.z for p in pts)
        f = [(p.x / (dist - p.z), p.y / (dist - p.z)) for p in pts]
        sx = (max(a for a, _ in f) + min(a for a, _ in f)) / 2 * dist
        sy = (max(b for _, b in f) + min(b for _, b in f)) / 2 * dist
        pts = [Vector((p.x - sx, p.y - sy, p.z)) for p in pts]
        cen = cen + q @ Vector((sx, sy, 0))
    co.location = cen + d * dist
    cam.clip_start, cam.clip_end = dist * .01, dist * 100
    sc = bpy.context.scene
    sc.camera = co
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.cycles.samples = samples
    sc.render.filepath = path
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(co)
