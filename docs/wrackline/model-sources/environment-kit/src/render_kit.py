"""Pictures of the exported GLBs (dry), one view each and a row of ten. Same stand as the pilot sheet.

  python render_kit.py OUT_DIR SHOT_DIR [view ...]      (needs bpy)
"""
from pathlib import Path
import math, sys
import bpy
from mathutils import Matrix, Vector as V

OUT, SHOTS = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
VIEWS = {  # name: (pieces as (file, x, y, turned), direction to the camera, picture size)
    "env_block_high_4": ([("env_block_high_4", 0, 0, 0)], (0.78, 1.64, 0.69), (840, 600)),
    "env_block_low_4": ([("env_block_low_4", 0, 0, 0)], (0.78, 1.64, 0.69), (840, 600)),
    "env_pad": ([("env_pad", 0, 0, 0)], (0.78, 1.64, 0.95), (840, 600)),
    "env_step_08": ([("env_step_08", 0, 0, 0)], (0.78, 1.64, 0.80), (840, 600)),
    "env_step_12": ([("env_step_12", 0, 0, 0)], (0.78, 1.64, 0.80), (840, 600)),
    # Every other block is turned half round. A turned piece starts from its right end.
    "row_high": ([("env_block_high_4", 4 * i + (4 if i % 2 else 0), 0, i % 2) for i in range(10)], (0.25, 1.64, 0.22), (1728, 260)),
    "row_low": ([("env_block_low_4", 4 * i + (4 if i % 2 else 0), 0, i % 2) for i in range(10)], (0.25, 1.64, 0.22), (1728, 220)),
}
SHOTS.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.samples = 10
scene.cycles.use_denoising = True
scene.cycles.max_bounces = 4
scene.view_settings.view_transform = "AgX"
scene.world = bpy.data.worlds.new("Overcast")
scene.world.color = (0.34, 0.39, 0.43)
meshes = {}
for name in {p[0] for v in VIEWS.values() for p in v[0]}:
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(OUT / "assets/models/env" / f"{name}.glb"))
    for ob in set(bpy.data.objects) - before:
        if ob.name == name:
            meshes[name] = ob.data
            ob.data.use_fake_user = True
        bpy.data.objects.remove(ob)
bpy.ops.mesh.primitive_plane_add(size=500, location=(0, 0, -0.005))
ground = bpy.data.materials.new("Stand")
ground.use_nodes = True
ground.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.105, 0.115, 0.113, 1)
bpy.context.object.data.materials.append(ground)
bpy.ops.object.camera_add()
cam = scene.camera = bpy.context.object
cam.data.type = "ORTHO"
lights = []
for power, tint, delta in ((34, (1, 0.927, 0.831), (1.1, 0.66, 1.6)), (27, (0.82, 0.92, 1), (-0.45, -1.29, 1.15)), (9, (0.92, 0.95, 1), (-0.89, 0.83, 0.55))):
    bpy.ops.object.light_add(type="AREA")
    bpy.context.object.data.color = tint
    lights.append((bpy.context.object, power, V(delta)))

for view in sys.argv[3:] or VIEWS:
    pieces, direction, (px, py) = VIEWS[view]
    placed, points = [], []
    for name, x, y, turned in pieces:
        ob = bpy.data.objects.new(name, meshes[name])
        ob.matrix_world = Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.pi * turned, 4, "Z")
        scene.collection.objects.link(ob)
        placed.append(ob)
        points += [ob.matrix_world @ V(c) for c in ob.bound_box]
    direction = V(direction)
    turn = direction.to_track_quat("Z", "Y")
    local = [turn.inverted() @ p for p in points]
    wide, tall = (max(a) - min(a) for a in list(zip(*local))[:2])
    width = max(wide, tall * px / py) * 1.11
    centre = turn @ V([(max(a) + min(a)) / 2 for a in zip(*local)])
    cam.location, cam.rotation_euler = centre + direction * width * 2, turn.to_euler()
    cam.data.ortho_scale = width
    for light, power, d in lights:
        light.location = centre + d * width
        light.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
        light.data.energy, light.data.size = power * width ** 2, width * 0.93
    scene.render.resolution_x, scene.render.resolution_y = px, py
    scene.render.filepath = str(SHOTS / f"{view}.png")
    bpy.ops.render.render(write_still=True)
    for ob in placed:
        bpy.data.objects.remove(ob)
