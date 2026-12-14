"""Turntable-style still of the current asset: Cycles, warm key light, cold
rim, dark backdrop. For review only; the game lights models itself."""
import math
import os

import bpy
from mathutils import Vector


def _bounds(objs):
    lo = Vector((1e9, 1e9, 1e9))
    hi = -lo
    for o in objs:
        if o.type != "MESH":
            continue
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c)
            lo = Vector(map(min, lo, w))
            hi = Vector(map(max, hi, w))
    return lo, hi


def _light(name, kind, loc, energy, color, size=0.5):
    ld = bpy.data.lights.new(name, kind)
    ld.energy = energy
    ld.color = color
    if kind == "AREA":
        ld.size = size
    o = bpy.data.objects.new(name, ld)
    bpy.context.scene.collection.objects.link(o)
    o.location = loc
    d = -Vector(loc)
    o.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    return o


def render(objs, path, view=None, res=768, samples=48):
    view = view or {}
    scene = bpy.context.scene
    lo, hi = _bounds(objs)
    centre = (lo + hi) / 2
    size = max((hi - lo).length, 0.05)
    # floor
    bpy.ops.mesh.primitive_plane_add(size=size * 20, location=(centre.x, centre.y, lo.z))
    floor = bpy.context.active_object
    fm = bpy.data.materials.new("preview_floor")
    fm.use_nodes = True
    b = fm.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.02, 0.02, 0.022, 1)
    b.inputs["Roughness"].default_value = 0.8
    floor.data.materials.append(fm)
    # world
    world = bpy.data.worlds.new("preview")
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.012, 0.013, 0.016, 1)
    bg.inputs["Strength"].default_value = 1.0
    scene.world = world
    # camera: three-quarter front view (front is +Y)
    yaw = math.radians(view.get("yaw", 30))
    pitch = math.radians(view.get("pitch", 18))
    dist = size * view.get("dist", 1.6)
    cam_d = bpy.data.cameras.new("cam")
    cam_d.lens = 50
    cam = bpy.data.objects.new("cam", cam_d)
    scene.collection.objects.link(cam)
    off = Vector((math.sin(yaw) * math.cos(pitch), math.cos(yaw) * math.cos(pitch), math.sin(pitch))) * dist
    target = centre + Vector((0, 0, view.get("lift", 0.0) * size))
    cam.location = target + off
    cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    s = size
    _light("key", "AREA", centre + Vector((-0.8 * s, 1.0 * s, 1.1 * s)), 60 * s * s, (1.0, 0.78, 0.55), s * 0.6)
    _light("rim", "AREA", centre + Vector((1.0 * s, -1.0 * s, 0.8 * s)), 50 * s * s, (0.55, 0.65, 1.0), s * 0.5)
    _light("fill", "AREA", centre + Vector((1.2 * s, 1.2 * s, 0.2 * s)), 8 * s * s, (0.8, 0.85, 1.0), s)
    scene.render.resolution_x = res
    scene.render.resolution_y = res
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Medium High Contrast"
    scene.render.image_settings.file_format = "PNG"
    scene.render.filepath = path
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.render.render(write_still=True)
