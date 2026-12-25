"""Quick pictures of a built place without the game: python preview.py <site> [shot ...]    (needs the bpy module)
Uses the file's own `shots`, or x,y,z:x,y,z[:fov] for another view, or plan:name:x,y,z:width[:cut] to look straight down
with everything higher than y + cut (2.2 m) left out (see.py). PNGs go to build/env-preview. --size 800x450"""
import json, math, sys
from pathlib import Path
import bpy
from mathutils import Matrix, Vector
from see import containers, down

GAME = Path(__file__).resolve().parents[2]; OUT = GAME.parents[1] / "build/env-preview"; OUT.mkdir(parents=True, exist_ok=True)
size = sys.argv.pop(sys.argv.index("--size") + 1) if "--size" in sys.argv else "800x450"; key, *want = [v for v in sys.argv[1:] if v != "--size"]
data = json.loads((GAME / f"assets/sites/{key}.json").read_text())
B = lambda p: Vector((p[0], -p[2], p[1]))
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
for f in data["models"]: bpy.ops.import_scene.gltf(filepath=str(GAME / "assets" / f))
ready = {}                                                   # the ready-made pieces: read once, then copied; their `col_` boxes are not shown
for q in data.get("props", []):
    if q["model"] not in ready:
        had = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=str(GAME / "assets" / q["model"])); new = [o for o in bpy.data.objects if o not in had]; ready[q["model"]] = [(o.data, o.matrix_world.copy()) for o in new if o.type == "MESH" and not o.name.startswith("col_")]
        for o in new: bpy.data.objects.remove(o)
    place = Matrix.Translation(B(q["at"])) @ Matrix.Rotation(math.radians(q["yaw"]), 4, "Z")
    for d, own in ready[q["model"]]: o = bpy.data.objects.new("prop", d); o.matrix_world = place @ own; sc.collection.objects.link(o)
for l in data["lamps"]:
    d = bpy.data.lights.new("lamp", "SPOT" if l["down"] else "POINT"); d.energy = l["intensity"] * 14; d.color = l["color"]; d.shadow_soft_size = .3
    if l["down"]: d.spot_size = math.radians(140); d.spot_blend = .6
    o = bpy.data.objects.new("lamp", d); at = list(l["at"]); at[1] -= .1
    if not l["down"]: a = math.radians(l["yaw"]); at[0] -= .3 * math.sin(a); at[2] -= .3 * math.cos(a)
    o.location = B(at); sc.collection.objects.link(o)
containers(data, B)
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; b = w.node_tree.nodes["Background"]; b.inputs[0].default_value = (.55, .62, .68, 1); b.inputs[1].default_value = .8
s = bpy.data.lights.new("sun", "SUN"); s.energy = 2.2; s.angle = .05; o = bpy.data.objects.new("sun", s); o.rotation_euler = (math.radians(52), 0, math.radians(-40)); sc.collection.objects.link(o)
bpy.ops.mesh.primitive_plane_add(size=2000, location=(0, 0, -.03 if not data["own_ground"] else -6))
sc.render.engine = "CYCLES"; c = sc.cycles; c.samples = 16; sc.render.threads_mode = "FIXED"; sc.render.threads = 2; c.use_denoising = True; c.max_bounces = 4; sc.render.use_persistent_data = True; sc.view_settings.view_transform = "AgX"; sc.view_settings.exposure = .5; sc.render.resolution_x, sc.render.resolution_y = map(int, size.split("x"))
shots = [q for q in data["shots"] if not want or q["name"] in want]
for v in want:
    if ":" in v and not v.startswith("plan:"): e, t, *f = v.split(":"); shots.append(dict(name=f"view{len(shots)}", eye=[float(x) for x in e.split(",")], look=[float(x) for x in t.split(",")], fov=float(f[0]) if f else 60))
for q in shots:
    cd = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", cd); sc.collection.objects.link(co); e, t = B(q["eye"]), B(q["look"]); co.location = e; co.rotation_euler = (t - e).to_track_quat("-Z", "Y").to_euler(); cd.sensor_fit = "VERTICAL"; cd.angle = math.radians(q["fov"]); cd.clip_end = 3000
    sc.camera = co; sc.render.filepath = str(OUT / f"{key}_{q['name'].replace(' ', '-')}.png"); bpy.ops.render.render(write_still=True); print("shot", sc.render.filepath, flush=True)
for v in want:
    if v.startswith("plan:"): name, sc.camera = down(v, B); sc.render.filepath = str(OUT / f"{key}_{name}.png"); bpy.ops.render.render(write_still=True); print("shot", sc.render.filepath, flush=True)
