"""Sheet and pictures: python bakemake.py uv | bake SIZE ; reads low.blend, high.blend; saves lowuv.blend, /tmp/a/tp/{albedo,orm,normal}_SIZE.npy"""
import sys, pickle, time, math
sys.path.insert(0, "/tmp/a/src")
import bpy, bmesh, numpy as np
from mathutils import Vector, Matrix
from mathutils.bvhtree import BVHTree
t0 = time.time(); say = lambda *a: print(f"[{time.time() - t0:5.0f}s]", *a, flush=True)
CELL = 24 / 2048                             # small corner of the sheet that holds plain dark lining
def arr(d, k, w, t=np.float32):
    a = np.empty(len(d) * w, t); d.foreach_get(k, a); return a.reshape(-1, w) if w > 1 else a
def uv():
    import xatlas
    bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/low.blend"); L = pickle.load(open("/tmp/a/tp/low.pkl", "rb"))
    V, F, n, own = [], [], 0, []
    for k, v in L.items():
        me = bpy.data.objects[v["ob"]].data; c = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3)
        for m in ((1, -1) if v["mirror"] else (1,)): V.append(c * [m, 1, 1]); F.append((f if m > 0 else f[:, ::-1]) + n); n += len(c); own += [k] * len(f)
    V, F = np.concatenate(V), np.concatenate(F); bt = BVHTree.FromPolygons([Vector(p) for p in V], F.tolist())
    rng = np.random.default_rng(1); q = rng.normal(size=(400, 3)); q /= np.linalg.norm(q, axis=1, keepdims=True)
    at = xatlas.Atlas(); W = dict(helmet=1.45, gloves=1.25, handplate=1.2, chest=1.15, pad=1.1, belt=.95, boot=.9, suit=.80, carrier=.6, shaft=.8)
    cl = [(arr(bpy.data.objects[L[k]["ob"]].data.vertices, "co", 3), arr(bpy.data.objects[L[k]["ob"]].data.loops, "vertex_index", 1, np.int32).reshape(-1, 3)) for k in ("suit", "gloves")]; Vc = np.concatenate([cl[0][0], cl[1][0]]); Fc = np.concatenate([cl[0][1], cl[1][1] + len(cl[0][0])]); Vc = np.concatenate([Vc, Vc * [-1, 1, 1]]); Fc = np.concatenate([Fc, Fc + len(Vc) // 2])
    cloth = BVHTree.FromPolygons([Vector(p) for p in Vc], Fc.tolist())
    import os; hp = '/tmp/a/tp/hidden.pkl'; hidden = {}
    old = pickle.load(open(hp, 'rb')) if os.path.exists(hp) else {}; old = {k: h for k, h in old.items() if k in L and len(h) == len(bpy.data.objects[L[k]['ob']].data.polygons)}; print('kept', len(old), 'of', len(L))
    for k, v in L.items():
        o = bpy.data.objects[v["ob"]]; me = o.data; c = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3); b = v["part"].split(".")[0]
        fn = arr(me.polygons, "normal", 3); ce = arr(me.polygons, "center", 3); hid = np.zeros(len(f), bool)
        tri3 = c[f]; far = .07 if b != "suit" else .02; lim = .97 if b == "suit" else .7 if b == "carrier" else .9
        for i in range(0 if k in old else len(f)):          # lining: from its middle and near its corners, nearly every look is stopped close by, and not by a twin surface
            d = q[q @ fn[i] > .35][:16]; al = True
            if b not in ("suit", "gloves"):                 # the back of a plate: straight ahead is the cloth it sits on, or the head
                pts = (ce[i], *(tri3[i] * .75 + ce[i] * .25))
                if all(cloth.ray_cast(Vector(p0), Vector(fn[i]), .12 if b in ("fore", "shin", "pad", "hip") else .06)[0] is not None for p0 in pts) or b == "helmet" and all((np.array([0, -.03, 1.68]) - p0) @ fn[i] > .35 * np.linalg.norm(np.array([0, -.03, 1.68]) - p0) for p0 in pts): hid[i] = True; continue
            for p0 in (ce[i], *(tri3[i] * .75 + ce[i] * .25)):
                p = Vector(p0 + fn[i] * 2e-4); r = 0
                for x in d:
                    h_ = bt.ray_cast(p, Vector(x), far); r += h_[0] is not None and (b == "suit" or h_[3] * (x @ fn[i]) > .0025)
                if r / len(d) <= lim: al = False; break
            hid[i] = al
        if b in ("f12", "f13") or "led" in k or "lamp" in k: hid[:] = False
        # no lone specks: a face follows its neighbours
        bm = bmesh.new(); bm.from_mesh(me); bm.faces.ensure_lookup_table()
        for _ in range(2 if b in ("suit", "gloves", "helmet") else 5):
            z = np.array([np.mean([hid[g.index] for e in x.edges for g in e.link_faces if g is not x] or [hid[x.index]]) for x in bm.faces]); hid = np.where(z > .6, True, np.where(z < .4, False, hid))
        bm.free(); hidden[k] = hid
        if k in old: hidden[k] = hid = old[k]
        g = f[~hid]
        if len(g) == 0: g = f[:1]; hidden[k] = np.arange(len(f)) > 0
        no = arr(me.vertices, "normal", 3); s = W.get(b, 1.0); u, ix = np.unique(g, return_inverse=True); at.add_mesh(c[u] * s, ix.reshape(-1, 3).astype(np.uint32), no[u])
    pickle.dump(hidden, open('/tmp/a/tp/hidden.pkl', 'wb'))
    if sys.argv[1] == "lining": print({k: (int(h.sum()), len(h)) for k, h in hidden.items() if h.mean() > .5}); return
    say("faces with their own picture", sum((~h).sum() for h in hidden.values()), "of", sum(len(h) for h in hidden.values()))
    co, po = xatlas.ChartOptions(), xatlas.PackOptions(); co.max_cost, co.normal_seam_weight, co.max_iterations, co.normal_deviation_weight, co.straightness_weight = 9.0, .3, 3, 1.0, 3.0
    po.resolution, po.padding, po.bilinear, po.bruteForce, po.create_image = 2022, 5, True, False, False
    area = sum((W.get(v["part"].split(".")[0], 1.0) ** 2) * (arr(bpy.data.objects[v["ob"]].data.polygons, "area", 1)[~hidden[k]]).sum() for k, v in L.items())
    dens = 2048 * (.78 / area) ** .5
    while True:
        po.texels_per_unit = dens; at.generate(co, po)
        say('try', round(dens), at.atlas_count, at.width, at.height)
        if at.atlas_count == 1: break
        dens *= .97
    use = 0
    for i, (k, v) in enumerate(L.items()):
        me = bpy.data.objects[v["ob"]].data; _, idx, t = at[i]; t = t * [at.width / 2048, at.height / 2048]
        while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
        l = me.uv_layers.new(name="uv"); x = np.full((len(me.polygons), 3, 2), 1 - CELL / 2, np.float32); x[~hidden[k]] = t[idx]; l.uv.foreach_set("vector", x.ravel())
        e, g = x[:, 1] - x[:, 0], x[:, 2] - x[:, 0]; use += np.abs(e[:, 0] * g[:, 1] - e[:, 1] * g[:, 0]).sum() / 2
        a = me.attributes.get("hid") or me.attributes.new("hid", "BOOLEAN", "FACE"); a.data.foreach_set("value", hidden[k])
    say(f"sheet used {use:.0%}, {dens / 1000:.2f} pixels to the mm (times the weight), {at.chart_count} patches, {at.width}x{at.height}")
    bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/lowuv.blend")
def materials():
    import kit, armour, wearer, regular2
    from armour import LIB
    from wearer import _b, _mud
    LIB["visor"] = dict(col="#06080B", rough=.16, dust=.10, rv=.05)
    for m in list(bpy.data.materials):
        n = m.name.split(".")[0]
        if n in LIB:
            if m.name != n: LIB[m.name] = LIB[n]
            m["low"] = 1; m.use_nodes = True; _b(m, .40)
            if n in ("shell", "shell2", "tile", "darkshell", "trim", "graphite", "rubber", "webbing", "anodized"): _mud(m)
def bake(size):
    NRM = dict(np.load('/tmp/a/tp/norm.npz'))
    from scipy.ndimage import distance_transform_edt
    bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/high.blend"); HP = pickle.load(open("/tmp/a/tp/high_parts2.pkl", "rb")); L = pickle.load(open("/tmp/a/tp/low.pkl", "rb"))
    with bpy.data.libraries.load("/tmp/a/tp/lowuv.blend") as (src, dst): dst.objects = [v["ob"] for v in L.values()]
    lows = dict(zip(L, dst.objects)); sc = bpy.context.scene; materials(); say("materials")
    # every part gets a place of its own along x, so that nothing sees its neighbour
    parts = []; [parts.append(v["part"]) for v in L.values() if v["part"] not in parts]; off = {}
    for i, p in enumerate(parts): off[p] = (i + 1) * 2.0
    tgt = bpy.data.materials.new("target"); tgt.use_nodes = True; node = tgt.node_tree.nodes.new("ShaderNodeTexImage"); tgt.node_tree.nodes.active = node
    hi = set()
    for p in parts:
        for n in HP[p]:
            o = bpy.data.objects.get(n)
            if o is None: continue
            o.matrix_world = Matrix.Translation((off[p], 0, 0)) @ o.matrix_world; o.hide_render = False; hi.add(o)
    for o in bpy.data.objects:
        if o.type == "MESH" and o not in hi: o.hide_render = True
    # light objects, one a batch, with the shading they will have in the game (halves shaded as part of the whole)
    big = [["suit"], ["helmet"], ["chest"], ["carrier"], ["belt"], ["pad.L", "uarm.L"], ["fore.L", "elbow.L", "sarm0.L"], ["thigh.L", "hip.L", "sleg0.L"], ["shin.L", "knee.L"], ["boot.L", "shaft.L"]]
    big.append([p for p in parts if not any(p in q for q in big)]); batch = []
    for g in big:
        CO, FA, UV, NO, n = [], [], [], [], 0
        for k, v in L.items():
            if v["part"] not in g: continue
            o = lows[k]; me = o.data; c = arr(me.vertices, "co", 3); f = arr(me.loops, "vertex_index", 1, np.int32).reshape(-1, 3); no = arr(me.corner_normals, "vector", 3).copy()
            if k in NRM: no = NRM[k].astype(np.float32).copy()
            elif k in ("suit", "gloves"):
                vn = arr(me.vertices, "normal", 3).copy(); mid = np.abs(c[:, 0]) < 1e-6; vn[mid, 0] = 0; vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-9); no = vn[f.ravel()]
            h = arr(me.attributes["hid"].data, "value", 1, bool); u = arr(me.uv_layers[0].uv, "vector", 2).reshape(-1, 3, 2)
            CO.append(c + [off[v["part"]], 0, 0]); FA.append(f[~h] + n); UV.append(u[~h].reshape(-1, 2)); NO.append(no.reshape(-1, 3, 3)[~h].reshape(-1, 3)); n += len(c)
        me = bpy.data.meshes.new("low"); me.from_pydata(np.concatenate(CO).tolist(), [], np.concatenate(FA).tolist()); l = me.uv_layers.new(name="uv"); l.uv.foreach_set("vector", np.concatenate(UV).astype(np.float32).ravel())
        me.shade_smooth(); me.normals_split_custom_set(np.concatenate(NO).tolist()); me.materials.append(tgt); low = bpy.data.objects.new("low", me); sc.collection.objects.link(low); low.hide_render = True
        hs = [bpy.data.objects[n] for p in g for n in HP[p] if n in bpy.data.objects]        # one fine object a batch: the baker sends the scene again for each
        for o in bpy.data.objects: o.select_set(False)
        for o in hs:
            if o.data.users > 1: o.data = o.data.copy()
            hi.discard(o); o.select_set(True)
        bpy.context.view_layer.objects.active = hs[0]
        if len(hs) > 1: bpy.ops.object.join()
        hi.add(hs[0]); batch.append((low, hs[:1], g))
    sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.render.bake.margin = 0; sc.world = sc.world or bpy.data.worlds.new("w"); sc.world.light_settings.distance = .06; sc.render.use_persistent_data = False
    import json
    mats = {m for o in hi for m in o.data.materials if m}; em = {}
    for m in mats:
        nt = m.node_tree; out = next(x for x in nt.nodes if x.type == "OUTPUT_MATERIAL"); b = next(x for x in nt.nodes if x.type == "BSDF_PRINCIPLED"); e = nt.nodes.new("ShaderNodeEmission"); cc = nt.nodes.new("ShaderNodeCombineColor"); cc.inputs[0].default_value = 1
        for s, i in (("Roughness", 1), ("Metallic", 2)):
            if b.inputs[s].links: nt.links.new(b.inputs[s].links[0].from_socket, cc.inputs[i])
            else: cc.inputs[i].default_value = b.inputs[s].default_value
        em[m] = (nt, out, b, e, cc)
    def one(kind, what, n, res):
        im = bpy.data.images.new("b_" + (what or kind), res, res, alpha=True, float_buffer=True, is_data=True); im.generated_color = (0, 0, 0, 0); node.image = im
        for m, (nt, out, b, e, cc) in em.items():
            if kind == "EMIT":
                if what == "orm": nt.links.new(cc.outputs[0], e.inputs[0])
                elif b.inputs["Base Color"].links: nt.links.new(b.inputs["Base Color"].links[0].from_socket, e.inputs[0])
                else:
                    for q in list(e.inputs[0].links): nt.links.remove(q)
                    e.inputs[0].default_value = b.inputs["Base Color"].default_value
                nt.links.new(e.outputs[0], out.inputs[0])
            else: nt.links.new(b.outputs[0], out.inputs[0])
        sc.cycles.samples = n
        for low, hs, g in batch:
            t1 = time.time()
            for o in bpy.data.objects: o.hide_render = True; o.select_set(False)
            for o in hs: o.hide_render = False; o.select_set(True)
            low.hide_render = False; low.select_set(True); bpy.context.view_layer.objects.active = low
            bpy.ops.object.bake(type=kind, use_clear=False, use_selected_to_active=True, cage_extrusion=.0045, max_ray_distance=.022)
            print("  ", what or kind, g[0], round(time.time() - t1), "s", flush=True)
        a = np.empty(res * res * 4, np.float32); im.pixels.foreach_get(a); bpy.data.images.remove(im); a = a.reshape(res, res, 4)[::-1]; say("baked", what or kind, "covered", round(float((a[..., 3] > .5).mean()), 3)); return a
    if len(sys.argv) > 3 and sys.argv[3] == "relief":            # only the relief again, the rest stays
        S = dict(np.load(f"/tmp/a/tp/pics_{size}.npz")); nrm = one("NORMAL", None, 2 if size > 2048 else 6, size); hit = nrm[..., 3] > .5; j = distance_transform_edt(~hit, return_distances=False, return_indices=True); nrm = nrm[j[0], j[1], :3]
        s = int(CELL * size); nrm[-s:, -s:] = (.5, .5, 1); nrm[:s, -s:] = (.5, .5, 1); S["nrm"] = nrm.astype(np.float16); np.savez(f"/tmp/a/tp/pics_{size}.npz", **S); say("saved"); return
    col = one("EMIT", "col", 3 if size > 2048 else 8, size); hit = col[..., 3] > .5; orm = one("EMIT", "orm", 3 if size > 2048 else 8, size); nrm = one("NORMAL", None, 2 if size > 2048 else 6, size); q = 2 if size > 2048 else 1; ao = one("AO", None, 32, size // q); w = ao[..., 3] > .5; k = distance_transform_edt(~w, return_distances=False, return_indices=True); ao = ao[k[0], k[1]].repeat(q, 0).repeat(q, 1)
    j = distance_transform_edt(~hit, return_distances=False, return_indices=True); g = lambda a: a[j[0], j[1], :3].copy()
    col, orm, nrm = g(col), g(orm), g(nrm); orm[..., 0] = g(ao)[..., 0]
    s = int(CELL * size); col[-s:, -s:] = .022; orm[-s:, -s:] = (.6, .85, 0); nrm[-s:, -s:] = (.5, .5, 1)
    # v runs up in Blender, the last rows of the picture are v = 0: the lining cell sits at u = v = 1, the top right
    col[:s, -s:] = .022; orm[:s, -s:] = (.6, .85, 0); nrm[:s, -s:] = (.5, .5, 1)
    np.savez(f"/tmp/a/tp/pics_{size}.npz", col=col.astype(np.float16), orm=orm.astype(np.float16), nrm=nrm.astype(np.float16), hit=hit); say("saved")
if sys.argv[1] in ("uv", "lining"): uv()
else: bake(int(sys.argv[2]))
