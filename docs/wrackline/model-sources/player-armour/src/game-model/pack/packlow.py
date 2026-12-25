"""Light pieces and fine pieces of the small back pack: writes low.blend, low.pkl, high.blend, high_parts2.pkl, hidden.pkl in /tmp/a/tpk"""
import bpy, bmesh, pickle, numpy as np, sys
D = pickle.load(open("/tmp/a/tp/packfine.pkl", "rb"))["parts"]; Q = pickle.load(open("/tmp/a/tp/packplain.pkl", "rb"))["parts"]
def keep(path, names):
    bpy.ops.wm.open_mainfile(filepath=path)
    for o in list(bpy.data.objects):
        if o.name not in names: bpy.data.objects.remove(o)
        else: o.data.transform(o.matrix_world); o.matrix_world.identity(); o.hide_render = False
    return [bpy.data.objects[n] for n in names if n in bpy.data.objects]
O = keep("/tmp/a/tp/packfine.blend", D["pack"]); print([(o.name, o.data.materials[0].name, len(o.data.vertices), [round(v, 3) for v in (*o.bound_box[0], *o.bound_box[6])]) for o in O])
pickle.dump({"pack": [o.name for o in O]}, open("/tmp/a/tpk/high_parts2.pkl", "wb")); bpy.data.orphans_purge(do_recursive=True); bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tpk/high.blend")
O = keep("/tmp/a/tp/packplain.blend", Q["pack"]); L, hid = {}, {}
for i, o in enumerate(O):
    m = o.data.materials[0].name.split(".")[0]; n = len(o.data.vertices)
    if m == "anodized" or m == "polymer" and n < 100: continue
    want = 900 if m == "shell" else 44 if m == "led_blue" else 60 if n < 3000 and m == "graphite" else 220
    bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5); bmesh.ops.triangulate(bm, faces=bm.faces); t = len(bm.faces)
    if bm.calc_volume(signed=True) < 0: bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bm.to_mesh(o.data); bm.free()
    if t > want:
        d = o.modifiers.new("d", "DECIMATE"); d.ratio = want / t; d.use_collapse_triangulate = True; o.data = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())); o.modifiers.clear()
    bm = bmesh.new(); bm.from_mesh(o.data)
    for f in bm.faces: f.smooth = True
    for e in bm.edges: e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > .7)
    op = sum(1 for e in bm.edges if len(e.link_faces) != 2); bm.to_mesh(o.data); bm.free()
    k = f"pack_{'led' if m == 'led_blue' else m}{i}"; o.name = "L_" + k; L[k] = dict(ob=o.name, part="pack", mirror=False); y0 = min(v.co.y for v in o.data.vertices); hid[k] = np.array([p.normal.y < -.5 and p.center.y < y0 + .006 or m == 'graphite' and want == 220 and not (abs(p.center.x) < .05 and 1.25 < p.center.z < 1.37 and p.normal.y > .3) for p in o.data.polygons]); print(k, len(o.data.polygons), "open", op, "lining", hid[k].sum())
for o in list(bpy.data.objects):
    if o.name not in {v["ob"] for v in L.values()}: bpy.data.objects.remove(o)
pickle.dump(L, open("/tmp/a/tpk/low.pkl", "wb")); pickle.dump(hid, open("/tmp/a/tpk/hidden.pkl", "wb")); bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tpk/low.blend")
