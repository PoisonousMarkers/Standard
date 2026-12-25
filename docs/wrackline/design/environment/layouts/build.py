"""Grey layouts in Blender: GLB for Codex and the engine, and pictures. python build.py <site|flats> glb|shots [names]"""
import bpy, sys, math, os, json, numpy as np
from mathutils import Vector, Matrix
from layout import SITES
key, what, only = sys.argv[1], sys.argv[2], sys.argv[3:]
OUT = "out"; os.makedirs(OUT, exist_ok=True)
hexc = lambda h: tuple((int(h[i:i + 2], 16) / 255) ** 2.2 for i in (0, 2, 4)) + (1,)
COL = dict(ground="8a8074", concrete="b4b3ad", thin="dfe3e4", walk="8fa0aa", roof="a3a29c", hull="7f909c", loot="ffffff", small="33363a", ramp="a09686", robot="2c3136", person="2f7fe0", silt="857a6c")
MAT = {}
def mat(k):
    if k not in MAT:
        m = bpy.data.materials.new("grey_" + k); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = hexc(COL[k]); b.inputs["Roughness"].default_value = .85; MAT[k] = m
        if k in ("ground", "silt"):              # lines every 4 m on a site, every 50 m on the Flats
            t = m.node_tree; L = t.links.new; N = t.nodes.new; g = N("ShaderNodeNewGeometry"); sp = N("ShaderNodeSeparateXYZ"); L(g.outputs["Position"], sp.inputs[0]); step, w = (4, .012) if k == "ground" else (50, .012); outs = []
            for ax in "XY":
                a = N("ShaderNodeMath"); a.operation = "DIVIDE"; a.inputs[1].default_value = step; L(sp.outputs[ax], a.inputs[0]); f = N("ShaderNodeMath"); f.operation = "PINGPONG"; f.inputs[1].default_value = .5; L(a.outputs[0], f.inputs[0]); c = N("ShaderNodeMath"); c.operation = "LESS_THAN"; c.inputs[1].default_value = w; L(f.outputs[0], c.inputs[0]); outs.append(c)
            mx = N("ShaderNodeMath"); mx.operation = "MAXIMUM"; L(outs[0].outputs[0], mx.inputs[0]); L(outs[1].outputs[0], mx.inputs[1]); mi = N("ShaderNodeMix"); mi.data_type = "RGBA"; L(mx.outputs[0], mi.inputs["Factor"]); mi.inputs["A"].default_value = hexc(COL[k]); mi.inputs["B"].default_value = hexc("5f574d"); L(mi.outputs["Result"], b.inputs["Base Color"])
    return MAT[k]
B = lambda x, y, z: Vector((x, -z, y))                       # game axes to Blender axes
def mesh(name, vs, fs, k, smooth=False):
    me = bpy.data.meshes.new(name); me.from_pydata(vs, [], fs); me.materials.append(mat(k)); me.update()
    if smooth: me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o); return o
CUBE = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
def solid(q, n, off=(0, 0, 0), turn=0):
    (x0, y0, z0), (x1, y1, z1) = q["lo"], q["hi"]; cx, cz = (x0 + x1) / 2, (z0 + z1) / 2; name = f"{q['name']}_{n:03d}"
    if q.get("drum"):
        r, w = 1.2, .6; vs, fs = [], []; S = 28
        for rad, a, b in ((r, -w, -w + .16), (r, w - .16, w), (.85, -w + .16, w - .16)):
            o = len(vs)
            for t in (a, b):
                for i in range(S): c, s = rad * math.cos(i * math.tau / S), rad * math.sin(i * math.tau / S); vs.append(B(t, c, s) if q["drum"] == "x" else B(c, s, t))
            fs += [(o + i, o + (i + 1) % S, o + S + (i + 1) % S, o + S + i) for i in range(S)] + [tuple(o + i for i in range(S)), tuple(o + S + i for i in range(S))]
        ob = mesh(name, vs, fs, q["kind"]); ob.location = B(cx, r, cz)
    else:
        vs = []
        for x in (x0, x1):
            for y in (0, 1):
                for z in (z0, z1):
                    top = y1
                    if "ramp" in q: ax, a, b = q["ramp"]; top = (b if (x == x1 if ax == "x" else z == z1) else a)
                    vs.append(B(x - cx, (top if y else y0) - y0, z - cz))
        ob = mesh(name, vs, CUBE, q["kind"]); ob.location = B(cx, y0, cz)
    import bmesh
    bm = bmesh.new(); bm.from_mesh(ob.data); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(ob.data); bm.free()
    ob["kind"] = q["kind"]
    if any(off) or turn: ob.matrix_world = Matrix.Translation(B(*off)) @ Matrix.Rotation(-math.radians(turn), 4, "Z") @ Matrix.Translation(ob.location)
    return ob
def build_site(s, off=(0, 0, 0), skip=()):
    count = {}; obs = []
    for q in s.all():
        if q["kind"] in skip: continue
        count[q["name"]] = count.get(q["name"], 0) + 1; obs.append(solid(q, count[q["name"]], off))
    return obs
LIB = {}
def model(name, x, y, z, face=0):
    if name not in LIB:
        before = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f"/tmp/w/robots/{name}.glb"); new = [o for o in bpy.data.objects if o not in before]; dg = bpy.context.evaluated_depsgraph_get(); parts = []
        for o in new:
            if o.type == "MESH" and not o.name.startswith("Icosphere"):
                e = o.evaluated_get(dg); me = bpy.data.meshes.new_from_object(e); me.transform(o.matrix_world); me.materials.clear(); me.materials.append(mat("person" if name == "Wracker" else "robot")); parts.append(me)
        for o in new: bpy.data.objects.remove(o)
        LIB[name] = parts
    for me in LIB[name]:
        o = bpy.data.objects.new(name, me); bpy.context.collection.objects.link(o); o.matrix_world = Matrix.Translation(B(x, y, z)) @ Matrix.Rotation(-math.radians(face), 4, "Z")
def water(y, x0, x1, z0, z1):
    m = bpy.data.materials.new("water"); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = hexc("35586b"); b.inputs["Roughness"].default_value = .12; b.inputs["Alpha"].default_value = .8
    me = bpy.data.meshes.new("water"); me.from_pydata([B(x0, y, z0), B(x1, y, z0), B(x1, y, z1), B(x0, y, z1)], [], [(3, 2, 1, 0)]); me.materials.append(m); o = bpy.data.objects.new("water", me); bpy.context.collection.objects.link(o); return o
def scene():
    sc = bpy.context.scene; sc.render.engine = "CYCLES"; c = sc.cycles; c.samples = 32; c.use_denoising = True; c.max_bounces = 5; c.use_adaptive_sampling = True; c.adaptive_threshold = .04; sc.render.use_persistent_data = True
    sc.view_settings.view_transform = "Standard"; sc.view_settings.exposure = -.15
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = hexc("bcc6cc"); w.node_tree.nodes["Background"].inputs[1].default_value = .5
    l = bpy.data.lights.new("sun", "SUN"); l.energy = 2.7; l.angle = .06; o = bpy.data.objects.new("sun", l); o.rotation_euler = (math.radians(50), 0, math.radians(-62)); sc.collection.objects.link(o)
def shot(name, eye, look, size=(1600, 900), fov=55, ortho=None):
    sc = bpy.context.scene; cd = bpy.data.cameras.new(name); co = bpy.data.objects.new(name, cd); sc.collection.objects.link(co); e, t = B(*eye), B(*look)
    co.location = e; co.rotation_euler = (t - e).to_track_quat("-Z", "Y").to_euler(); cd.clip_end = 4000; cd.sensor_fit = "VERTICAL"; cd.angle = math.radians(fov)
    if ortho: cd.type = "ORTHO"; cd.ortho_scale = ortho; cd.sensor_fit = "HORIZONTAL"
    sc.camera = co; sc.render.resolution_x, sc.render.resolution_y = size; sc.render.filepath = os.path.abspath(f"{OUT}/{key}_{name}.png"); bpy.ops.render.render(write_still=True); print("shot", name, flush=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
def export(path): bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_yup=True, export_apply=True, export_extras=True); print(path, os.path.getsize(path) // 1024, "KB", len(bpy.data.objects), "objects", flush=True)
if key != "flats":
    s = SITES[key](); obs = build_site(s)
    if what == "glb": export(f"{OUT}/layout_{key}.glb"); sys.exit()
    scene()
    for m in s.marks:
        if m["what"] in ("Picker", "Drover", "Lark", "Locker", "Bulwark", "Gantry"): model(m["what"], m["x"], m["y"], m["z"], m["face"])
    from shots import SHOTS
    roofs = [o for o in obs if o.get("kind") == "roof"]; wat = None
    for n, d in SHOTS[key].items():
        if only and n not in only: continue
        for o in roofs: o.hide_render = d.get("cut", False)
        for l in [o for o in bpy.data.objects if o.name.startswith("lamp")]: bpy.data.objects.remove(l)
        for p in d.get("lamps", []):
            l = bpy.data.lights.new("lamp", "POINT"); l.energy = 900; l.shadow_soft_size = .5; o = bpy.data.objects.new("lamp", l); o.location = B(*p); bpy.context.scene.collection.objects.link(o)
        if wat: wat.hide_render = True
        if "water" in d: wat = water(d["water"] - s.datum, s.x0 - 200 * d.get("wide", 0), s.x1 + 200 * d.get("wide", 0), s.z0 - 200 * d.get("wide", 0), s.z1 + 200 * d.get("wide", 0))
        for p in d.get("people", []): model("Wracker", p[0], p[1], p[2], p[3] + 180)
        shot(n, d["eye"], d["look"], d.get("size", (1600, 900)), d.get("fov", 55), d.get("ortho"))
else:
    import flats as F
    h = F.ground(); n = F.N; st = 1; vs = [B(F.X[i, j], h[i, j], F.Z[i, j]) for i in range(n) for j in range(n)]; fs = [(i * n + j, i * n + j + 1, (i + 1) * n + j + 1, (i + 1) * n + j) for i in range(n - 1) for j in range(n - 1)]
    mesh("terrain", vs, fs, "silt", True)
    q = lambda name, kind, w, hh, d: dict(name=name, kind=kind, lo=(-w / 2, 0, -d / 2), hi=(w / 2, hh, d / 2))
    for i, (x, z, y, hi, a) in enumerate(F.cover(h)): solid(q("env_block_high" if hi else "env_block_low", "concrete", 4, 2.5 if hi else 1.2, .8 if hi else .6), i, (x, y - .1, z), a)
    for i, (x, z, a, L, bm) in enumerate(F.SHIPS):      # grounded ships
        y = float(h[round(x / F.STEP), round(z / F.STEP)]); H = bm * .62; prof = [(-.5, .62), (-.3, .95), (0, 1), (.3, .9), (.44, .5), (.5, .03)]; v = []; f = []
        for t, w in prof:
            for sx, yy in ((-.5 * w, H), (-.36 * w, 0), (.36 * w, 0), (.5 * w, H)): v.append(B(sx * bm, yy - .6, t * L))
        for r in range(len(prof) - 1):
            for k in range(3): f.append((r * 4 + k, r * 4 + k + 1, r * 4 + k + 5, r * 4 + k + 4))
            f.append((r * 4 + 3, r * 4, r * 4 + 4, r * 4 + 7))
        f += [(0, 1, 2, 3), tuple(len(v) - k for k in (1, 2, 3, 4))]; o = mesh(f"ship_{i + 1}", v, f, "hull"); o.matrix_world = Matrix.Translation(B(x, y, z)) @ Matrix.Rotation(-math.radians(a), 4, "Z") @ Matrix.Rotation(math.radians(7), 4, "Y")
        solid(q("ship_house", "hull", bm * .6, 7, L * .16), i, (x - math.sin(math.radians(-a)) * -L * .3 * -1, y + H - .8, z - math.cos(math.radians(a)) * L * .3), a)
    solid(dict(name="barrage", kind="concrete", lo=(-20, -9, 884), hi=(920, 15, 900)), 1)
    for i, x in enumerate(range(10, 900, 40)): solid(dict(name="barrage_pier", kind="concrete", lo=(x, -9, 874), hi=(x + 9, 18, 886)), i)
    for i, x in enumerate(range(365, 500, 26)): solid(dict(name="turbine_mouth", kind="small", lo=(x, -8.4, 870), hi=(x + 17, 1, 885)), i)
    for i, (x, z) in enumerate(F.SKIPS): solid(q("env_pylon", "person", 2.4, 18, 2.4), i, (x, float(h[round(x / F.STEP), round(z / F.STEP)]), z))
    for i, (x, z) in enumerate(F.BELLS): solid(q("bell_buoy", "person", 2, 5, 2), i, (x, float(h[round(x / F.STEP), round(z / F.STEP)]), z))
    for k, (x, z) in dict([("cable-halls", F.SITES["CableHalls"][:2]), ("keelyard", F.SITES["Keelyard"][:2])]).items():
        s = SITES[k](); s.cuts = []; s.floor = -.3; build_site(s, (x, s.datum + .02, z))
    g = lambda nm, dx, dz, w, hh, d, y=0, kind="concrete": solid(q(nm, kind, w, hh, d), abs(hash((nm, dx, dz))) % 999, (cx + dx, cy + y, cz + dz))
    cx, cz, cy = F.SITES["Causeway"]; g("checkpoint", -18, 0, 10, 4, 8); [g("tide_gate", a, 12, 3, 7, 3) for a in (-9, 9)]; g("tide_gate_beam", 0, 12, 21, 1.5, 3, 7); g("road", 0, 0, 12, .3, 60)
    cx, cz, cy = F.SITES["Pumphouse"]; g("pumphouse", 0, 0, 34, 9, 26); g("pump_tower", 12, 4, 8, 14, 8); g("outlet", -22, 6, 10, 3, 4); g("outlet", -22, -4, 10, 3, 4)
    cx, cz, cy = F.SITES["Ponds"]
    for a in range(4):
        for b in range(3):
            for sg in (-1, 1): g("pond_wall", a * 30 - 45 + sg * 13, b * 28 - 28, .8, 2.2, 25); g("pond_wall", a * 30 - 45, b * 28 - 28 + sg * 12, 26, 2.2, .8)
    cx, cz, cy = F.SITES["Marigold"]; g("lightship_house", 0, 6, 7, 5, 14, 5, "hull"); g("lightship_mast", 0, -4, 1.6, 22, 1.6, 5, "hull")
    L, bm = 42, 9; v = []; f = []; prof = [(-.5, .7), (0, 1), (.35, .8), (.5, .03)]
    for t, w in prof:
        for sx, yy in ((-.5 * w, 5.5), (-.36 * w, 0), (.36 * w, 0), (.5 * w, 5.5)): v.append(B(sx * bm, yy - .4, t * L))
    for r in range(3):
        for k in range(3): f.append((r * 4 + k, r * 4 + k + 1, r * 4 + k + 5, r * 4 + k + 4))
        f.append((r * 4 + 3, r * 4, r * 4 + 4, r * 4 + 7))
    f += [(0, 1, 2, 3), (15, 14, 13, 12)]; mesh("lightship", v, f, "hull").matrix_world = Matrix.Translation(B(cx, cy, cz))
    cx, cz, cy = F.SITES["Outfall"]
    for a in (-52, -18, 18, 52): g("outfall_wall", a, 45, 3, 7, 70)
    for a in (-35, 0, 35): g("outfall_roof", a, 62, 34, 1, 34, 7, "roof")
    if what == "glb": export(f"{OUT}/layout_the-flats.glb"); sys.exit()
    scene(); from shots import SHOTS
    wat = None
    for nm, d in SHOTS[key].items():
        if only and nm not in only: continue
        if wat: wat.hide_render = True
        if "water" in d: wat = water(d["water"], 0, 900, 0, 884)
        shot(nm, d["eye"], d["look"], d.get("size", (1600, 900)), d.get("fov", 40), d.get("ortho"))
