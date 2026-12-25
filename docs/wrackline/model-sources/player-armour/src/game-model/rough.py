"""First ugly skinned version out of the source figure's own pieces: python rough.py OUT.glb"""
import sys
sys.path.insert(0, "/tmp/a/src")
import bpy, bmesh, numpy as np, pickle
import rig, human, shape, kit
import designs as DS
from armour import LIB
bpy.ops.wm.open_mainfile(filepath="/tmp/a/tp/tpose.blend")
D = rig.D
h = human.load(**DS.BODY.get("regular2", {}))
class Z: bone = {}
shape.Shape(head=.91, legs=.963, thigh=1.065, shoulder=.002, arms=(1.165, 1.126)).apply(type("F", (), dict(h=h, bone={}))())
M = D["M"]
Rr, tt = np.stack([M[n][0] for n in h.order]), np.stack([M[n][1] for n in h.order])
V = np.einsum("vb,bij,vj->vi", h.W, Rr, h.v, optimize=True) + h.W @ tt        # skin as it stands in tpose.blend
BW = rig.body_weights(h)
faces = [list(f) for f in h.groups["body"]]
np.savez("/tmp/a/tp/body.npz", V=V, W=BW)
pickle.dump(faces, open("/tmp/a/tp/faces.pkl", "wb"))
RIG = {"shaft": "shin", "handplate": "hand", "uarm": "arm", "elbow": "elbow", "fore": "fore", "pad": "plate_shoulder", "hip": "plate_hip", "thigh": "thigh", "knee": "knee", "shin": "shin"}
GRP = dict(helmet="body_helmet", collar="body_torso", chest="body_torso", yoke="body_harness", carrier="body_harness", belt="body_harness", belly="body_torso", boot="body_boots", shaft="body_legs", hand="body_hands", handplate="body_hands", f="body_hands", uarm="body_arms", elbow="body_arms",
           fore="body_arms", pad="body_arms", hip="body_legs", thigh="body_legs", knee="body_legs", shin="body_legs", sarm="body_arms", sleg="body_legs", suit="body_legs", gloves="body_hands")
TRI = dict(helmet=6000, chest=7000, boot=2600, fore=1500, pad=2200, thigh=1500, shin=1800, knee=900, hip=900, suit=16000, gloves=7000, belt=4500, carrier=1600)
mats, pieces = {}, []
for name, obs in D["parts"].items():
    b, s = (name.split(".") + [""])[:2]
    k = b.rstrip("0123456789") if b[0] != "f" or b == "fore" else "f"
    for on in obs:
        o = bpy.data.objects[on]
        co = np.empty(len(o.data.vertices) * 3); o.data.vertices.foreach_get("co", co)
        mw = np.array(o.matrix_world); co = co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]
        n = o.copy(); n.data = o.data.copy(); bpy.context.scene.collection.objects.link(n); n.matrix_world.identity()
        n.data.vertices.foreach_set("co", co.ravel()); n.data.update()
        tris = sum(len(p.vertices) - 2 for p in n.data.polygons)
        share = tris / sum(sum(len(p.vertices) - 2 for p in bpy.data.objects[q].data.polygons) for q in obs)
        want = max(60, TRI.get(k, 400) * share)
        if tris > want:
            m = n.modifiers.new("d", "DECIMATE"); m.ratio = want / tris
        bpy.context.view_layer.objects.active = n
        for q in bpy.context.selected_objects: q.select_set(False)
        n.select_set(True)
        if n.modifiers: bpy.ops.object.modifier_apply(modifier="d")
        bm = bmesh.new(); bm.from_mesh(n.data)
        if k in ("suit", "gloves"): bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary])
        bmesh.ops.triangulate(bm, faces=bm.faces); bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        for f in bm.faces: f.smooth = True
        for e in bm.edges: e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > .6)
        bm.to_mesh(n.data); bm.free()
        P = np.empty(len(n.data.vertices) * 3); n.data.vertices.foreach_get("co", P); P = P.reshape(-1, 3)
        W = np.zeros((len(P), len(rig.ORDER)), np.float32)
        if k in ("suit", "gloves", "belly", "carrier", "sarm", "sleg"):
            W = rig.from_body(P, V, faces, BW)
        elif k == "boot":
            y = (P[:, 1] + rig.OY) / rig.R + .120
            t = np.clip(.5 - y / .02, 0, 1)
            W[:, rig.IX["toe_" + s]], W[:, rig.IX["foot_" + s]] = t, 1 - t
        else:
            j = {"helmet": "head", "collar": "chest", "chest": "chest", "yoke": "chest", "belt": "pelvis"}.get(k) or (RIG[k] + "_" + s if k in RIG else f"{rig.FN[int(b[1])]}{b[2]}_{s}")
            if k == "belt" and abs(P[:, 0].mean()) > .08 and P[:, 1].mean() < -.03: j = "pouch_L" if P[:, 0].mean() > 0 else "pouch_R"
            W[:, rig.IX[j]] = 1
        ji, jw = rig.four(W)
        W4 = np.zeros_like(W); np.put_along_axis(W4, ji, jw.astype(np.float32), 1)
        G = rig.stand(P, W4)
        n.data.vertices.foreach_set("co", G.ravel()); n.data.update()
        for mi, mt in enumerate(o.data.materials):
            pass
        mn = (o.data.materials[0].name if o.data.materials else "graphite").split(".")[0]
        q = LIB.get(mn, dict(col="#26292B"))
        if mn not in mats:
            c = [*map(float, kit.lin(q["col"])), 1]
            mats[mn] = dict(name=mn, pbrMetallicRoughness=dict(baseColorFactor=c, metallicFactor=0, roughnessFactor=q.get("rough", .7)))
            if "emit" in q: mats[mn]["emissiveFactor"] = c[:3]
        if k == "suit":                      # one cloth, three named pieces: the game hides some of them
            pass
        pieces.append((GRP[k], n, (ji, jw), mn))
rig.write(sys.argv[1], pieces, mats)
