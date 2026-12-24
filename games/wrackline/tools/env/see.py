"""What preview.py and flats_preview.py draw alike: the containers, and the look straight down that containers_plan.py asks for.    (bpy)"""
import math
import bpy
from mathutils import Matrix
from containers_plan import COLOURS
from place import CONTAINERS, GAME


def linear(c): return tuple((lambda v: v / 12.92 if v <= .04045 else ((v + .055) / 1.055) ** 2.4)(int(c[i:i + 2], 16) / 255) for i in (1, 3, 5))


def containers(data, B, plain=False):
    """Every container of the file: its model if there is one, or (plain, or no model yet) a box in the colour of its kind."""
    sc = bpy.context.scene; ready = {}
    for l in data["loot"]:
        k = CONTAINERS.get(l["piece"])
        if k is None: continue
        (w, h, d), foot, turn = k["size"], k.get("mount", 0), Matrix.Rotation(math.radians(l["yaw"]), 4, "Z"); at = Matrix.Translation(B(l["at"])) @ turn
        f = GAME / f"assets/models/props/{l['piece']}.glb"
        if f.exists() and not plain:
            if l["piece"] not in ready:
                had = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=str(f)); new = [o for o in bpy.data.objects if o not in had]
                ready[l["piece"]] = [(o.data, o.matrix_world.copy()) for o in new if o.type == "MESH" and not o.name.startswith("col_")]
                for o in new: bpy.data.objects.remove(o)
            for m, own in ready[l["piece"]]: o = bpy.data.objects.new("container", m); o.matrix_world = at @ own; sc.collection.objects.link(o)
            continue
        if l["piece"] not in ready:
            m = bpy.data.materials.new(l["piece"]); m.use_nodes = True; m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*linear(COLOURS[l["piece"]]), 1); ready[l["piece"]] = m
        bpy.ops.mesh.primitive_cube_add(size=1); o = bpy.context.object; o.matrix_world = at @ Matrix.Translation((0, 0, foot + h / 2)) @ Matrix.Diagonal((w, d, h, 1)); o.data.materials.append(ready[l["piece"]])


def down(word, B):
    """plan:name:x,y,z:width[:cut] -> (name, camera): straight down on a square, without what is higher than y + cut, and lit from there."""
    _, name, at, width, *cut = word.split(":"); x, y, z = [float(v) for v in at.split(",")]; width = float(width); cut = float(cut[0]) if cut else 2.2; sc = bpy.context.scene
    cd = bpy.data.cameras.new("plan"); cam = bpy.data.objects.new("plan", cd); sc.collection.objects.link(cam); cam.location = B((x, y + 100, z)); cd.type = "ORTHO"; cd.ortho_scale = width; cd.clip_start = 100 - cut; cd.clip_end = 140
    for o in [o for o in sc.objects if o.type == "LIGHT" and o.name != "sun"]: bpy.data.objects.remove(o)      # quick: one lamp, no bounces
    sc.cycles.samples = 5; sc.cycles.max_bounces = 0
    d = bpy.data.lights.new("planlight", "AREA"); d.size = width * 1.4; d.energy = 9 * d.size ** 2; o = bpy.data.objects.new("planlight", d); o.location = B((x, y + cut - .02, z)); sc.collection.objects.link(o)
    return name, cam
