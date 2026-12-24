"""Pictures of the Long Flats with their ground, before the game draws them: python flats_preview.py [shot | x,y,z:x,y,z[:fov] ...]
[--sites] [--samples 24] [--size 960x540]    (needs the bpy module). plan:name:x,y,z:width[:cut] looks straight down (see.py). A shot named +name takes the eye and look heights over the ground."""
import argparse, json, math, sys
from pathlib import Path
import bpy, numpy as np
from mathutils import Vector
from see import containers, down

GAME = Path(__file__).resolve().parents[2]; OUT = GAME.parents[1] / "build/env-preview"; OUT.mkdir(parents=True, exist_ok=True)
SITES = {"causeway": (450, 75), "marigold": (690, 215), "pumphouse": (215, 290), "ponds": (520, 385), "cable-halls": (280, 520), "keelyard": (660, 590), "outfall": (430, 775)}
a = argparse.ArgumentParser(); a.add_argument("want", nargs="*"); a.add_argument("--sites", action="store_true"); a.add_argument("--samples", type=int, default=20); a.add_argument("--size", default="960x540"); a = a.parse_args()
data = json.loads((GAME / "assets/sites/flats.json").read_text()); B = lambda p: Vector((p[0], -p[2], p[1])); N = 1025
def tide(t):
    e = lambda x: x * x * (3 - 2 * x); return 2 - 11 * e(t / 4) if t < 4 else -9 if t < 13 else -9 + 16 * e((t - 13) / 12)

bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
for f in data["models"]: bpy.ops.import_scene.gltf(filepath=str(GAME / "assets" / f))
h = np.fromfile(GAME / "assets/sites/flats.height", "<u2").reshape(N, N) / 65535 * 32 - 16; g = np.linspace(-450, 450, N); X, Z = np.meshgrid(g, g); drawn = h.copy()
if a.sites:
    for k, (x, z) in SITES.items():
        p = GAME / f"assets/sites/{k}.json"
        if not p.exists(): continue
        d = json.loads(p.read_text()); have = set(bpy.data.objects); b = d["bounds"]
        if d.get("own_ground"): drawn[(X > x - 450 + b[0] + 2) & (X < x - 450 + b[1] - 2) & (Z > z - 450 + b[2] + 2) & (Z < z - 450 + b[3] - 2)] -= 6
        for f in d["models"]: bpy.ops.import_scene.gltf(filepath=str(GAME / "assets" / f))
        for o in set(bpy.data.objects) - have:
            if o.parent is None: o.location += B((x - 450, d["ground"], z - 450))
me = bpy.data.meshes.new("land"); co = np.stack([X, -Z, drawn], -1).reshape(-1, 3).astype(np.float32); i = np.arange(N * N).reshape(N, N); q = np.stack([i[:-1, :-1], i[1:, :-1], i[1:, 1:], i[:-1, 1:]], -1).reshape(-1, 4)
me.vertices.add(len(co)); me.vertices.foreach_set("co", co.ravel()); me.loops.add(q.size); me.loops.foreach_set("vertex_index", q.ravel().astype(np.int32)); me.polygons.add(len(q)); me.polygons.foreach_set("loop_start", np.arange(0, q.size, 4, dtype=np.int32)); me.polygons.foreach_set("loop_total", np.full(len(q), 4, np.int32)); me.polygons.foreach_set("use_smooth", np.ones(len(q), bool))
for name, uv in (("tile", co[:, :2] / 8), ("map", np.stack([X.ravel() / 900 + .5, .5 - Z.ravel() / 900], -1))): l = me.uv_layers.new(name=name); l.data.foreach_set("uv", uv.astype(np.float32)[q.ravel()].ravel())
me.update(); o = bpy.data.objects.new("land", me); sc.collection.objects.link(o); mt = bpy.data.materials.new("land"); mt.use_nodes = True; T = mt.node_tree; L = T.links; bs = T.nodes["Principled BSDF"]
def img(path, uv, data_=False):
    n = T.nodes.new("ShaderNodeTexImage"); n.image = bpy.data.images.load(str(path)); n.image.colorspace_settings.name = "Non-Color" if data_ else "sRGB"; n.image.alpha_mode = "CHANNEL_PACKED"; u = T.nodes.new("ShaderNodeUVMap"); u.uv_map = uv; L.new(u.outputs[0], n.inputs[0]); return n
ly = img(GAME / "assets/sites/flats.layers.png", "map", True); sp = T.nodes.new("ShaderNodeSeparateColor"); L.new(ly.outputs[0], sp.inputs[0]); w = [sp.outputs[0], sp.outputs[1], sp.outputs[2], ly.outputs[1]]
def blend(suffix, data_):
    tot = None
    for k, name in enumerate(("sand", "silt", "deep", "road")):
        t = img(GAME / f"assets/textures/env/{name}{suffix}.jpg", "tile", data_); m = T.nodes.new("ShaderNodeVectorMath"); m.operation = "SCALE"; L.new(t.outputs[0], m.inputs[0]); L.new(w[k], m.inputs["Scale"])
        if tot is None: tot = m.outputs[0]
        else: s = T.nodes.new("ShaderNodeVectorMath"); L.new(tot, s.inputs[0]); L.new(m.outputs[0], s.inputs[1]); tot = s.outputs[0]
    return tot
L.new(blend("", False), bs.inputs["Base Color"]); nm = T.nodes.new("ShaderNodeNormalMap"); nm.uv_map = "tile"; L.new(blend("_n", True), nm.inputs["Color"]); L.new(nm.outputs[0], bs.inputs["Normal"])
r = T.nodes.new("ShaderNodeSeparateColor"); L.new(blend("_mr", True), r.inputs[0]); k = T.nodes.new("ShaderNodeMath"); k.operation = "MULTIPLY"; k.inputs[1].default_value = .62; L.new(r.outputs[1], k.inputs[0]); L.new(k.outputs[0], bs.inputs["Roughness"]); me.materials.append(mt)
stock = {}
for q in data["props"]:                                              # each file once, then copies of its meshes
    if q["model"] not in stock:
        have = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=str(GAME / "assets" / q["model"])); new = set(bpy.data.objects) - have
        stock[q["model"]] = [(x.data, x.matrix_world.copy()) for x in new if x.type == "MESH" and not x.name.startswith("col_")]
        for x in new: bpy.data.objects.remove(x)
    from mathutils import Matrix
    for d, w in stock[q["model"]]: x = bpy.data.objects.new("prop", d); sc.collection.objects.link(x); x.matrix_world = Matrix.Translation(B(q["at"])) @ Matrix.Rotation(math.radians(q["yaw"]), 4, "Z") @ w
containers(data, B)
# stand-ins of the ways out, and a figure of 1.8 m in every shot is not drawn: sizes are read from the blocks
for e in data["exits"]:
    if e["kind"] == "Skip": bpy.ops.mesh.primitive_cube_add(size=1, location=B((e["board"][0], e["board"][1] + 1.23, e["board"][2]))); bpy.context.object.scale = (2.2, 2.2, 2.46)
    if e["kind"] == "Boat":
        bpy.ops.mesh.primitive_cylinder_add(radius=.6, depth=2.75, location=B((e["at"][0], e["at"][1] + 1.2, e["at"][2]))); bpy.ops.mesh.primitive_cube_add(size=1, location=B((e["board"][0], e["board"][1] + .3, e["board"][2]))); bpy.context.object.scale = (2.32, 5.12, .6)
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; T2 = w.node_tree; b = T2.nodes["Background"]; b.inputs[1].default_value = .75
# a grey sky, brighter low down behind the Barrage, so that wet ground has something to mirror
tc = T2.nodes.new("ShaderNodeTexCoord"); nz = T2.nodes.new("ShaderNodeTexNoise"); nz.inputs["Scale"].default_value = 3; nz.inputs["Detail"].default_value = 6; mp = T2.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (1, 1, 4); T2.links.new(tc.outputs["Generated"], mp.inputs[0]); T2.links.new(mp.outputs[0], nz.inputs["Vector"]); rp = T2.nodes.new("ShaderNodeValToRGB"); rp.color_ramp.elements[0].position = .35; rp.color_ramp.elements[0].color = (.20, .22, .25, 1); rp.color_ramp.elements[1].position = .68; rp.color_ramp.elements[1].color = (.85, .86, .86, 1); T2.links.new(nz.outputs[0], rp.inputs[0]); T2.links.new(rp.outputs[0], b.inputs[0])
s = bpy.data.lights.new("sun", "SUN"); s.energy = 1.5; s.angle = .12; o = bpy.data.objects.new("sun", s); o.rotation_euler = (math.radians(58), 0, math.radians(25)); sc.collection.objects.link(o)
bpy.ops.mesh.primitive_plane_add(size=6000); sea = bpy.context.object; mt = bpy.data.materials.new("sea"); mt.use_nodes = True; bs = mt.node_tree.nodes["Principled BSDF"]; bs.inputs["Base Color"].default_value = (.03, .04, .045, 1); bs.inputs["Roughness"].default_value = .12; sea.data.materials.append(mt)
bpy.ops.mesh.primitive_plane_add(size=6000, location=(0, 0, -16))
# haze: the far things fade into the sky, as they will in the game
sc.view_layers[0].use_pass_mist = True; w.mist_settings.start = 60; w.mist_settings.depth = 1500; w.mist_settings.falloff = "LINEAR"
sc.render.engine = "CYCLES"; c = sc.cycles; c.samples = a.samples; sc.render.threads_mode = "FIXED"; sc.render.threads = 2; c.use_denoising = True; c.max_bounces = 3; sc.render.use_persistent_data = True; sc.view_settings.view_transform = "AgX"; sc.view_settings.exposure = .55; sc.render.resolution_x, sc.render.resolution_y = map(int, a.size.split("x"))
def G(x, z): return float(h[int(np.clip(round((z + 450) / 900 * 1024), 0, 1024)), int(np.clip(round((x + 450) / 900 * 1024), 0, 1024))])
shots = [q for q in data["shots"] if q["name"] in a.want] if a.want else data["shots"]
for v in a.want:
    if ":" in v and not v.startswith("plan:"):                                                     # plan x, height over the ground, plan z
        e, t, *f = v.split(":"); e, t = [[float(x) for x in p.split(",")] for p in (e, t)]; f = [float(x) for x in f]
        for p in (e, t): p[0] -= 450; p[2] -= 450; p[1] += G(p[0], p[2])
        shots.append(dict(name=f"view{len(shots)}", eye=e, look=t, fov=f[0] if f else 60, minute=f[1] if len(f) > 1 else 9))
for q in shots:
    sea.location.z = tide(q["minute"]); cd = bpy.data.cameras.new("c"); co = bpy.data.objects.new("c", cd); sc.collection.objects.link(co); e, t = B(q["eye"]), B(q["look"]); co.location = e; co.rotation_euler = (t - e).to_track_quat("-Z", "Y").to_euler(); cd.sensor_fit = "VERTICAL"; cd.angle = math.radians(q["fov"]); cd.clip_end = 4000
    sc.camera = co; sc.render.filepath = str(OUT / f"flats_{q['name'].replace(' ', '-')}.png"); bpy.ops.render.render(write_still=True); print("shot", sc.render.filepath, flush=True)
for v in a.want:
    if v.startswith("plan:"): sea.location.z = -20; name, sc.camera = down(v, B); sc.render.filepath = str(OUT / f"flats_{name}.png"); bpy.ops.render.render(write_still=True); print("shot", sc.render.filepath, flush=True)
