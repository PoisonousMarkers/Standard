"""Loads the finished file again and checks it: python check.py file.glb"""
import sys, json, numpy as np
sys.path[:0] = ["/root/work/lark"]
from uvchk import meshes
j, M = meshes(sys.argv[1]); N = json.load(open("/mnt/project-files/art/wrackline/model-needs/lark.json")) if len(sys.argv) < 3 else json.load(open(sys.argv[2]))
nodes = j["nodes"]; par = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
def pos(i): return np.array(nodes[i].get("translation", (0, 0, 0)), float) + (pos(par[i]) if i in par else 0)
J = {nodes[i]["name"]: i for i in j["skins"][0]["joints"]}; order = [nodes[i]["name"] for i in j["skins"][0]["joints"]]
ok = True
for q in N["joints"]:
    i = J.get(q["name"]); p = nodes[par[i]]["name"] if i in par else None
    d = np.abs(pos(i) - q["at"]).max() * 1000
    if p != q["parent"] or d > .15: print("joint", q["name"], "parent", p, "moved", round(d, 2), "mm, now", pos(i).round(4))
print("joints", len(J), "missing", {q["name"] for q in N["joints"]} - set(J)); 
print("pieces missing", {q["name"] for q in N["meshes"]} - set(M), "extra", set(M) - {q["name"] for q in N["meshes"]})
tot = 0
for q in N["meshes"] + [dict(name="weak_camera_ring", follows=["camera"], box_min=[0]*3, box_max=[0]*3, triangles=0)]:
    m = M[q["name"]]; P = m["POSITION"].astype(float); F = m["F"]; tot += len(F)
    f = {order[k] for k in np.unique(m["JOINTS_0"][:, 0])}
    _, w = np.unique(np.round(P, 5), axis=0, return_inverse=True); w = w.ravel(); T = w[F]; T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]
    E = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); key = E[:, 0] * 10**7 + E[:, 1]; rev = E[:, 1] * 10**7 + E[:, 0]
    a, ca = np.unique(key, return_counts=True); b, cb = np.unique(rev, return_counts=True)
    closed = len(a) == len(b) and (a == b).all() and (ca == cb).all()
    a_, b_, c_ = (P[F[:, k]] for k in range(3)); n = np.cross(b_ - a_, c_ - a_); vol = (a_ * n).sum() / 6
    vn = m["NORMAL"][F].mean(1); agree = ((vn * n).sum(1) > 0).mean()
    # each loose part must be turned outward
    from scipy.sparse import coo_matrix; from scipy.sparse.csgraph import connected_components
    nn = w.max() + 1; k, lab = connected_components(coo_matrix((np.ones(len(E)), (E[:, 0], E[:, 1])), (nn, nn)), False); lv = np.zeros(k); np.add.at(lv, lab[w[F[:, 0]]], (a_ * n).sum(1) / 6)
    print(f"{q['name']:17} {len(F):5} tris  follows {f} {'OK' if f == set(q['follows']) else 'WRONG'}  closed {closed}  parts {k}  inside-out {(lv < -1e-12).sum()}  normals agree {agree:.3f}  nan {np.isnan(P).any()}  {m['mat']}  box {P.min(0).round(4).tolist()} {P.max(0).round(4).tolist()}  volume {vol*1e6:.0f} cm3")
print("triangles", tot, "images", [(i["name"], i["mimeType"]) for i in j["images"]], "materials", [m["name"] for m in j["materials"]])
for s in "LR":
    P = M["part_fan_" + s]["POSITION"].astype(float); F = M["part_fan_" + s]["F"]; c = pos(J["fan_" + s]); a_, b_, c_ = (P[F[:, k]] for k in range(3)); v = (a_ * np.cross(b_, c_)).sum(1) / 6; g = ((a_ + b_ + c_) / 4 * v[:, None]).sum(0) / v.sum()
    r = np.hypot(P[:, 0] - c[0], P[:, 2] - c[2]); D_ = M["body_duct_" + s]["POSITION"].astype(float); rd = np.hypot(D_[:, 0] - c[0], D_[:, 2] - c[2]); y0, y1 = P[r > .17][:, 1].min(), P[r > .17][:, 1].max()
    lf = M["body_duct_" + s]["F"]; print("fan", s, "centre of mass off the axis", (np.hypot(g[0] - c[0], g[2] - c[2]) * 1000).round(4), "mm; tip radius", r.max().round(5), "tips per blade", np.round(np.sort(r)[-20:], 5).min(), "; wall ring vertices r<.2:", rd[(rd < .2) & (rd > .18)].min().round(5), "tip heights", y0.round(4), y1.round(4))
