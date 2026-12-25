"""The game file in the place and light of the approved pictures: python gamelook.py FILE OUTPREFIX "name:pose:vx,vy,vz:cx,cy,cz:span:W:H;..." SAMPLES [PACK.glb]"""
import sys; sys.path.insert(0, "/tmp/a/src")
import bpy, numpy as np, rig, glbpose as G, real as R, wearer, kit
from glbpose import both, arm, fingers, head, leg, spine, clav
G.P["stand"] = lambda: {**spine(2, -4), **both(lambda s: arm(s, ((.20 if s == "L" else -.17), (.03 if s == "L" else -.06), -1), 22 if s == "L" else 30)), **both(lambda s: fingers(s, 32)), **leg("L", 4, 5, 1.5, ankle=1), **leg("R", -3, 3, 2, ankle=6), **head(14, 2)}
js, pcs, im = G.read(sys.argv[1]); pk = G.read(sys.argv[5]) if len(sys.argv) > 5 else None; last = None
for q in sys.argv[3].split(";"):
    nm, po_, v, c, sp, w, h = q.split(":")
    if po_ != last:
        for o in list(bpy.data.objects): bpy.data.objects.remove(o)
        T = G.P[po_](); 
        if pk: m2 = G.scene(pk[0], pk[2]); [setattr(m, "name", "k_" + m.name) for m in m2]; keep = [(i.copy()) for i in bpy.data.images]
        ms = G.scene(js, im) if not pk else None
        if pk:                                    # both sets of pictures at once
            for i, d in enumerate(im):
                pass
            import shutil
            tx = []
            for i, d in enumerate(pk[2]): fn = f"/tmp/a/tp/_pk{i}.jpg"; open(fn, "wb").write(d)
            for m in m2:
                if m.use_nodes:
                    for n in m.node_tree.nodes:
                        if n.type == "TEX_IMAGE": i = int(n.image.filepath[-5]); t = bpy.data.images.load(f"/tmp/a/tp/_pk{i}.jpg"); t.colorspace_settings.name = "sRGB" if i == 0 else "Non-Color"; n.image = t
            ms = G.scene(js, im)
        po = G.mesh(pcs, ms, T)
        if pk: G.mesh(pk[1], m2, T)
        z = min(x.co.z for o in bpy.data.objects if o.type == "MESH" for x in o.data.vertices)
        for o in bpy.data.objects: o.location.z -= z
        wearer.stage(2.3, .40); last = po_
    wearer.shot(f"{sys.argv[2]}_{nm}.png", tuple(map(float, v.split(","))), (int(w), int(h)), int(sys.argv[4]), tuple(map(float, c.split(","))), float(sp))
