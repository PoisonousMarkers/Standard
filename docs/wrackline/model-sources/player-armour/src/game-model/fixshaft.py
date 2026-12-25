"""The ribbed gaiter over the boot from the clean source (the fitted surface flattened its ribs): python fixshaft.py"""
import bpy, pickle, numpy as np
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/high.blend"); H = pickle.load(open("/tmp/a/tp/high_parts2.pkl", "rb")); T = pickle.load(open("/tmp/a/tp/tpose.pkl", "rb"))["parts"]
want = [n for p in ("shaft.L",) for n in T[p]]; print(want)
for p in ("shaft.L",):
    for n in [q for q in H.get(p, []) if q in bpy.data.objects]: bpy.data.objects.remove(bpy.data.objects[n])
with bpy.data.libraries.load("/tmp/a/tp/tpose.blend") as (s, d): d.objects = list(want)
new = dict(zip(want, d.objects))
for p in ("shaft.L",):
    if p not in H: continue
    for n in T[p]:
        o = new[n]; bpy.context.scene.collection.objects.link(o); o.hide_render = False; print(n, len(o.data.vertices), [m.type for m in o.modifiers], [m.name for m in o.data.materials])
        m = o.modifiers.new("s", "SUBSURF"); m.levels = m.render_levels = 2; dg = bpy.context.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(o.evaluated_get(dg)); o.modifiers.clear(); o.data = me; me.shade_smooth()
    H[p] = [new[n].name for n in T[p]]
pickle.dump(H, open("/tmp/a/tp/high_parts2.pkl", "wb")); bpy.ops.wm.save_as_mainfile(filepath="/tmp/a/tp/high.blend")
