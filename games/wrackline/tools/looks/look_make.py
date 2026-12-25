"""One piece of look_shapes.py as a game model: python look_make.py NAME OUT_DIR [SIZE]
Fine shapes -> light ones (decimated) -> UVs (xatlas) -> colour, roughness/metal, relief, shade and paint mask baked with Cycles
-> OUT_DIR/NAME.glb on the player's own skeleton, and OUT_DIR/NAME_mask.png (red: plates, green: cloth and straps, blue: marks)."""
import sys, io, json, math, os, struct, time
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.environ.get("WRACKLINE_FIGURE", "")]  # the approved player's drawing kit, see README.md
import bpy, bmesh, numpy as np, kit
import look_shapes as LS
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
from PIL import Image
from scipy.ndimage import distance_transform_edt
G = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/models/stage-03/")
NAME, OUT = sys.argv[1:3]
SIZE = int(sys.argv[3]) if len(sys.argv) > 3 else 1024
OVER = 2 * SIZE                                               # baked twice as fine, then halved
t0 = time.time()
say = lambda *a: print(f"[{time.time() - t0:4.0f}s]", *a, flush=True)
HELM = NAME.startswith("helmet")
CLASS = dict(shell=0, graphite=1, webbing=1, trim=1, suit=1, rubber=1, blue=2, led_blue=2)       # what each stuff is dyed with; the rest keeps its colour
CELL = 16 / SIZE


def get(d, k, w, t=np.float32):
    a = np.empty(len(d) * w, t)
    d.foreach_get(k, a)
    return a.reshape(-1, w) if w > 1 else a


def tris(me):
    return get(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3)


kit.reset()
F = LS.GameFig(G + "wracker.glb", G + "wracker.json")
JOINT = LS.ALL[NAME](F) or {"helmet": "head"}
matname = lambda o: o.data.materials[0].name.split(".")[0]
high = [(o, p) for p, v in kit.S.parts.items() for o in v["objs"]]
for o, _ in high:
    bpy.context.view_layer.update()
    if o.modifiers:
        dg = bpy.context.evaluated_depsgraph_get()
        o.data = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
        o.modifiers.clear()
    o.data.transform(o.matrix_world)
    o.matrix_world.identity()
say("fine", sum(len(o.data.polygons) for o, _ in high), "faces,", len(high), "objects")

# ------------------------------------------------------------------ light pieces
tot = {}
for o, p in high:
    bm = bmesh.new(); bm.from_mesh(o.data); a = sum(f.calc_area() for f in bm.faces); bm.free()
    o["area"] = a
    lo, hi = np.array(o.bound_box[0]), np.array(o.bound_box[6]); o["size"] = float(np.linalg.norm(hi - lo))
BUDGET = 8600 if HELM else 3600                               # a side, for limbs
def small(o):                                                  # only in the picture
    m, s = matname(o), o["size"]
    return m == "anodized" or m == "blue" or (m in ("trim", "visor", "graphite") and s < .034) or (m == "led_blue" and s < .009)
main = [(o, p) for o, p in high if not small(o)]
rest = [(o, p) for o, p in high if small(o)]
plates = [o for o, _ in main if o["size"] > .09]
area = sum(o["area"] ** .8 for o in plates)
low = []
C = bpy.context
def weld(me, d):
    bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=d); bmesh.ops.dissolve_degenerate(bm, dist=d / 2, edges=bm.edges); bmesh.ops.triangulate(bm, faces=bm.faces)
    n = len(bm.faces); bm.to_mesh(me); bm.free(); return n
for i, (o, p) in enumerate(main):
    m = matname(o)
    want = 80 if m == "led_blue" else int(BUDGET * o["area"] ** .8 / area) if o in plates else 260 if o["size"] > .05 else 150
    if HELM and m == "visor" and o in plates: want = 800
    if HELM and m == "trim" and o in plates: want = 1300
    q = bpy.data.objects.new("low", o.data.copy()); C.scene.collection.objects.link(q)
    for d in (2e-5, 1e-4, 2e-4, 4e-4):
        n = weld(q.data, d)
        if n > want:
            z = q.modifiers.new("d", "DECIMATE"); z.ratio = want / n; z.use_collapse_triangulate = True
            me = bpy.data.meshes.new_from_object(q.evaluated_get(C.evaluated_depsgraph_get())); q.modifiers.clear(); q.data = me
        if len(q.data.polygons) <= want * 1.3: break
    weld(q.data, 1e-6)
    V = get(q.data.vertices, "co", 3).astype(float); T = tris(q.data); V0 = V - V.mean(0)
    if np.einsum("ij,ij->i", V0[T[:, 0]], np.cross(V0[T[:, 1]], V0[T[:, 2]])).sum() < 0: q.data.flip_normals()
    bm = bmesh.new(); bm.from_mesh(q.data)
    for f in bm.faces: f.smooth = True
    for e in bm.edges: e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(48))
    bm.to_mesh(q.data); bm.free()
    q.data.materials.clear()
    low.append(dict(ob=q, high=[o], part=p, mat=m))
say("light", sum(len(l["ob"].data.polygons) for l in low))
for o, p in rest:                                              # decals and screws go into the picture of what they sit on
    c = np.array([v.co for v in o.data.vertices]).mean(0)
    best = min((l for l in low if l["part"] == p and l["mat"] != "led_blue"), key=lambda l: (lambda h: h[3] if h[0] else 9)(l.setdefault("bvh", BVHTree.FromPolygons([v.co for v in l["ob"].data.vertices], tris(l["ob"].data).tolist())).find_nearest(Vector(c))))
    best["high"].append(o)

# ------------------------------------------------------------------ faces nobody can see
j, b = LS.read_glb(G + "wracker.glb")
VV, FF, n = [], [], 0
for m in j["meshes"]:
    if m["name"] in ("body_suit",) + (() if HELM else ("body_hands",)):
        for pr in m["primitives"]:
            P = LS.acc(j, b, pr["attributes"]["POSITION"]).astype(float); VV.append(np.stack([-P[:, 0], P[:, 2], P[:, 1]], 1)); FF.append(LS.acc(j, b, pr["indices"]).reshape(-1, 3).astype(int) + n); n += len(P)
for l in low:
    VV.append(get(l["ob"].data.vertices, "co", 3).astype(float)); FF.append(tris(l["ob"].data) + n); n += len(VV[-1])
bt = BVHTree.FromPolygons(np.concatenate(VV).tolist(), np.concatenate(FF).tolist())
rng = np.random.default_rng(1); D = rng.normal(size=(500, 3)); D /= np.linalg.norm(D, axis=1, keepdims=True)
for l in low:
    me = l["ob"].data; c = get(me.vertices, "co", 3); f = tris(me); fn = get(me.polygons, "normal", 3); hid = np.zeros(len(f), bool); core = hid.copy()
    for i in range(len(f)):
        d = D[D @ fn[i] > .25][:28]; m = c[f[i]].mean(0); free = 0
        for p in (m, *(c[f[i]] * .8 + m * .2)):
            free = max(free, np.mean([bt.ray_cast(Vector(p + fn[i] * 2e-4), Vector(x), .09)[0] is None for x in d]))
        hid[i] = free < .16; core[i] = free == 0
    if l["mat"] == "led_blue": hid[:] = core[:] = False
    bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
    for _ in range(3):
        z = np.array([np.mean([hid[g.index] for e in x.edges for g in e.link_faces if g is not x] or [hid[x.index]]) for x in bm.faces]); hid = np.where(z > .6, True, np.where(z < .4, False, hid))
    if HELM:                                                   # one skull inside another: what is buried goes
        core &= hid
        bmesh.ops.delete(bm, geom=[bm.faces[i] for i in np.nonzero(core)[0]], context="FACES"); bm.to_mesh(me); hid = hid[~core]
    bm.free(); l["hid"] = hid
say("light, buried ones gone", sum(len(l["ob"].data.polygons) for l in low), "in the dark", sum(int(l["hid"].sum()) for l in low))

# ------------------------------------------------------------------ the sheet
import xatlas
paint = [l for l in low if l["mat"] != "led_blue" and not l["hid"].all()]
at = xatlas.Atlas(); used = 0
for l in paint:
    me = l["ob"].data; c = get(me.vertices, "co", 3); g = tris(me)[~l["hid"]]; no = get(me.vertices, "normal", 3)
    s = .75 if l["mat"] == "visor" else 1.0
    u, ix = np.unique(g, return_inverse=True); at.add_mesh(c[u] * s, ix.reshape(-1, 3).astype(np.uint32), no[u]); used += get(me.polygons, "area", 1)[~l["hid"]].sum() * s * s
co, po = xatlas.ChartOptions(), xatlas.PackOptions(); co.max_cost, co.normal_seam_weight, co.max_iterations, co.normal_deviation_weight, co.straightness_weight = 9.0, .3, 3, 1.0, 3.0
po.resolution, po.padding, po.bilinear, po.bruteForce, po.create_image = SIZE - 18, 4, True, False, False
dens = SIZE * (.80 / used) ** .5
while True:
    po.texels_per_unit = dens; at.generate(co, po)
    if at.atlas_count == 1: break
    dens *= .97
for l in low:
    me = l["ob"].data
    while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
    uv = me.uv_layers.new(name="uv"); x = np.full((len(me.polygons), 3, 2), 1 - CELL / 2, np.float32)
    k = next((i for i, q in enumerate(paint) if q is l), None)
    if k is not None: _, idx, t = at[k]; x[~l["hid"]] = (t * [at.width / SIZE, at.height / SIZE])[idx]
    uv.uv.foreach_set("vector", x.ravel())
say(f"sheet: {dens / 1000:.2f} pixels to the mm, {at.chart_count} patches")

# ------------------------------------------------------------------ baking: every piece stands alone, so that none sees its neighbour
import armour, wearer
from armour import LIB
LIB["visor"] = dict(col="#06080B", rough=.16, dust=.10, rv=.05)
for m in list(bpy.data.materials):
    n = m.name.split(".")[0]
    if n in LIB:
        LIB[m.name] = LIB[n]; m["low"] = 1; m.use_nodes = True; wearer._b(m, .40)
        if n in ("shell", "darkshell", "trim", "graphite", "webbing", "anodized"): wearer._mud(m)
sc = C.scene
for o in bpy.data.objects: o.select_set(False)
tgt = bpy.data.materials.new("target"); tgt.use_nodes = True; node = tgt.node_tree.nodes.new("ShaderNodeTexImage"); tgt.node_tree.nodes.active = node
CO, FA, UV, NO, PLAIN, n = [], [], [], [], [], 0
fine = []
for i, l in enumerate(paint):
    me = l["ob"].data; off = np.array([(i + 1) * 1.5, 0, 0]); c = get(me.vertices, "co", 3); f = tris(me); h = l["hid"]; no = get(me.corner_normals, "vector", 3).reshape(-1, 3, 3)
    u = get(me.uv_layers[0].uv, "vector", 2).reshape(-1, 3, 2)
    CO.append(c + off); PLAIN.append(c); FA.append(f[~h] + n); UV.append(u[~h].reshape(-1, 2)); NO.append(no[~h].reshape(-1, 3)); n += len(c)
    for o in l["high"]:
        o.matrix_world = Matrix.Translation(off); fine.append(o)
def lowmesh(at_):
    me = bpy.data.meshes.new("lowb"); me.from_pydata(np.concatenate(at_).tolist(), [], np.concatenate(FA).tolist()); q = me.uv_layers.new(name="uv"); q.uv.foreach_set("vector", np.concatenate(UV).astype(np.float32).ravel())
    me.shade_smooth(); me.normals_split_custom_set(np.concatenate(NO).tolist()); me.materials.append(tgt); o = bpy.data.objects.new("lowb", me); sc.collection.objects.link(o); return o
lowb, plain = lowmesh(CO), lowmesh(PLAIN)
lamps = [l["ob"] for l in low if l["mat"] == "led_blue"]
for o in bpy.data.objects: o.hide_render = True
for o in fine:
    if o.data.users > 1: o.data = o.data.copy()
    o.select_set(True)
C.view_layer.objects.active = fine[0]
bpy.ops.object.join(); H = fine[0]
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.render.bake.margin = 0; sc.world = sc.world or bpy.data.worlds.new("w"); sc.world.light_settings.distance = .06
em = {}
for m in {m for m in H.data.materials if m}:
    nt = m.node_tree; out = next(x for x in nt.nodes if x.type == "OUTPUT_MATERIAL"); bs = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED"); e = nt.nodes.new("ShaderNodeEmission"); cc = nt.nodes.new("ShaderNodeCombineColor"); cc.inputs[0].default_value = 1
    for s, i in (("Roughness", 1), ("Metallic", 2)):
        if bs.inputs[s].links: nt.links.new(bs.inputs[s].links[0].from_socket, cc.inputs[i])
        else: cc.inputs[i].default_value = bs.inputs[s].default_value
    em[m] = (nt, out, bs, e, cc)
def one(kind, what, samples, res):
    im = bpy.data.images.new(what, res, res, alpha=True, float_buffer=True, is_data=True); im.generated_color = (0, 0, 0, 0); node.image = im
    for m, (nt, out, bs, e, cc) in em.items():
        if kind != "EMIT": nt.links.new(bs.outputs[0], out.inputs[0]); continue
        for q in list(e.inputs[0].links): nt.links.remove(q)
        if what == "orm": nt.links.new(cc.outputs[0], e.inputs[0])
        elif what == "mask": k = CLASS.get(m.name.split(".")[0]); e.inputs[0].default_value = [float(k == i) for i in range(3)] + [1]
        elif bs.inputs["Base Color"].links: nt.links.new(bs.inputs["Base Color"].links[0].from_socket, e.inputs[0])
        else: e.inputs[0].default_value = bs.inputs["Base Color"].default_value
        nt.links.new(e.outputs[0], out.inputs[0])
    sc.cycles.samples = samples
    for o in bpy.data.objects: o.hide_render = True; o.select_set(False)
    if kind == "AO":                                           # the shade is that of the pieces together
        for o in [l["ob"] for l in low]: o.hide_render = False
        plain.hide_render = False; plain.select_set(True); C.view_layer.objects.active = plain
        bpy.ops.object.bake(type="AO", use_clear=False, use_selected_to_active=False)
    else:
        H.hide_render = False; H.select_set(True); lowb.hide_render = False; lowb.select_set(True); C.view_layer.objects.active = lowb
        bpy.ops.object.bake(type=kind, use_clear=False, use_selected_to_active=True, cage_extrusion=.0045, max_ray_distance=.022)
    a = np.empty(res * res * 4, np.float32); im.pixels.foreach_get(a); bpy.data.images.remove(im); say("baked", what); return a.reshape(res, res, 4)[::-1]
P = {k: one(*v) for k, v in dict(col=("EMIT", "col", 4, OVER), orm=("EMIT", "orm", 4, OVER), mask=("EMIT", "mask", 4, OVER), nrm=("NORMAL", "nrm", 4, OVER), ao=("AO", "ao", 48, SIZE)).items()}
hit = P["col"][..., 3] > .5; w = P["ao"][..., 3] > .5
def halve(a): M = hit.astype(np.float32)[..., None]; r = lambda q: q.reshape(SIZE, 2, SIZE, 2, -1).sum((1, 3)); n_ = r(M); return r(a[..., :3] * M) / np.maximum(n_, 1), n_[..., 0] > 0
S = {k: halve(P[k]) for k in ("col", "orm", "mask", "nrm")}; ok = S["col"][1]; ix = distance_transform_edt(~ok, return_distances=False, return_indices=True); S = {k: v[0][ix[0], ix[1]] for k, v in S.items()}
ix = distance_transform_edt(~w, return_distances=False, return_indices=True); S["orm"][..., 0] = np.clip(P["ao"][ix[0], ix[1], 0], 0, 1)
s = int(CELL * SIZE); S["col"][:s, -s:] = .022; S["orm"][:s, -s:] = (.6, .85, 0); S["nrm"][:s, -s:] = (.5, .5, 1); S["mask"][:s, -s:] = 0
v = S["nrm"] * 2 - 1; S["nrm"] = v / np.maximum(np.linalg.norm(v, axis=2, keepdims=True), 1e-6) * .5 + .5
srgb = lambda x: np.where(x <= .0031308, x * 12.92, 1.055 * np.maximum(x, 1e-9) ** (1 / 2.4) - .055)
b8 = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
def jpg(a, q): f = io.BytesIO(); b8(a).save(f, "JPEG", quality=q, subsampling=0); return f.getvalue()
b8(S["mask"]).save(f"{OUT}/{NAME}_mask.png")
pics = dict(colour=jpg(srgb(S["col"]), 93), orm=jpg(S["orm"], 90), normal=jpg(S["nrm"], 93))

# ------------------------------------------------------------------ the file: the player's own joints, the right side mirrored on the same sheet
names = [j["nodes"][i]["name"] for i in j["skins"][0]["joints"]]; IX = {n: i for i, n in enumerate(names)}
nodes = [dict(q) for i, q in enumerate(j["nodes"]) if "mesh" not in q]
assert [q["name"] for q in nodes] == names
blob = bytearray(); js = dict(asset=dict(version="2.0", generator="wrackline look_make"), scene=0, nodes=nodes, meshes=[], accessors=[], bufferViews=[], samplers=[dict(magFilter=9729, minFilter=9987)], images=[], textures=[])
def view(d, **k):
    while len(blob) % 4: blob.append(0)
    js["bufferViews"].append(dict(buffer=0, byteOffset=len(blob), byteLength=len(d), **k)); blob.extend(d); return len(js["bufferViews"]) - 1
def acc(a, kind, comp, target=None, box=False):
    d = dict(bufferView=view(a.tobytes(), **({"target": target} if target else {})), componentType=comp, count=len(a), type=kind)
    if box: d.update(min=a.min(0).tolist(), max=a.max(0).tolist())
    js["accessors"].append(d); return len(js["accessors"]) - 1
ibm = LS.acc(j, b, j["skins"][0]["inverseBindMatrices"]).astype(np.float32)
js["skins"] = [dict(name="wracker_rig", joints=list(range(len(names))), inverseBindMatrices=acc(ibm, "MAT4", 5126))]
for i, (k, d) in enumerate(pics.items()): js["images"].append(dict(name=f"{NAME}_{k}", mimeType="image/jpeg", bufferView=view(d))); js["textures"].append(dict(sampler=0, source=i))
blue = [*map(float, kit.lin("#4FB4FF")), 1]
js["materials"] = [dict(name=NAME, pbrMetallicRoughness=dict(baseColorTexture=dict(index=0), metallicRoughnessTexture=dict(index=1), metallicFactor=1, roughnessFactor=1), normalTexture=dict(index=2), occlusionTexture=dict(index=1)),
                   dict(name="light", pbrMetallicRoughness=dict(baseColorFactor=blue, metallicFactor=0, roughnessFactor=.4), emissiveFactor=blue[:3])]
b2g = lambda p: np.stack([-p[:, 0], p[:, 2], p[:, 1]], 1)
prims, total = [], 0
for mi in (0, 1):
    R, T, n = [], [], 0
    for l in low:
        if (l["mat"] == "led_blue") != (mi == 1): continue
        me = l["ob"].data; c = get(me.vertices, "co", 3); f = tris(me); no = get(me.corner_normals, "vector", 3); u = get(me.uv_layers[0].uv, "vector", 2).copy(); u[:, 1] = 1 - u[:, 1]; jn = JOINT[l["part"]]
        for side in ("", "R") if HELM else ("L", "R"):
            if HELM and side: continue
            k = np.array([-1.0 if side == "R" else 1.0, 1, 1]); ff = f.ravel(); q = np.zeros((len(ff), 1)) + IX[jn if HELM else f"{jn}_{side}"]
            rows = np.hstack([b2g(c[ff] * k), b2g(no * k), u, q]).astype(np.float32)
            _, first, ix = np.unique(np.round(rows, 5), axis=0, return_index=True, return_inverse=True); t = ix.ravel().reshape(-1, 3); rows = rows[first]
            if side == "R": t = t[:, ::-1]
            a, bb, cc_ = (rows[t[:, i], :3] for i in range(3)); t = t[np.linalg.norm(np.cross(bb - a, cc_ - a), axis=1) > 1e-12]
            R.append(rows); T.append(t + n); n += len(rows)
    if not R: continue
    rows, t = np.concatenate(R), np.concatenate(T).astype(np.uint16 if n < 65536 else np.uint32); total += len(t)
    ji = np.zeros((n, 4), np.uint8); ji[:, 0] = rows[:, 8]; jw = np.zeros((n, 4), np.float32); jw[:, 0] = 1
    prims.append(dict(attributes=dict(POSITION=acc(rows[:, :3].copy(), "VEC3", 5126, 34962, True), NORMAL=acc(rows[:, 3:6].copy(), "VEC3", 5126, 34962), TEXCOORD_0=acc(rows[:, 6:8].copy(), "VEC2", 5126, 34962), JOINTS_0=acc(ji, "VEC4", 5121, 34962), WEIGHTS_0=acc(jw, "VEC4", 5126, 34962)),
                      indices=acc(t.ravel(), "SCALAR", 5123 if t.dtype == np.uint16 else 5125, 34963), material=mi))
if len(prims) < 2: js["materials"] = js["materials"][:1]
js["meshes"] = [dict(name=NAME, primitives=prims)]; nodes.append(dict(name=NAME, mesh=0, skin=0)); js["scenes"] = [dict(nodes=[0, len(nodes) - 1])]
while len(blob) % 4: blob.append(0)
js["buffers"] = [dict(byteLength=len(blob))]; h = json.dumps(js, separators=(",", ":")).encode(); h += b" " * (-len(h) % 4)
open(f"{OUT}/{NAME}.glb", "wb").write(struct.pack("<III", 0x46546C67, 2, 28 + len(h) + len(blob)) + struct.pack("<II", len(h), 0x4E4F534A) + h + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
say("written", total, "triangles", len(blob) // 1024, "KB")
