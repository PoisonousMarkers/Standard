"""Reads a finished game file back and checks it against what the game needs: python check.py FILE.glb"""
import sys, json, struct, numpy as np
b = open(sys.argv[1], "rb").read(); n = struct.unpack("<I", b[12:16])[0]; js = json.loads(b[20:20 + n]); B = b[28 + n:]
def acc(i):
    a = js["accessors"][i]; v = js["bufferViews"][a["bufferView"]]; t = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}[a["componentType"]]; k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    return np.frombuffer(B, t, a["count"] * k, v["byteOffset"]).reshape(-1, k) if k > 1 else np.frombuffer(B, t, a["count"], v["byteOffset"])
need = json.load(open("/mnt/project-files/art/wrackline/model-needs/player.json"))["joints"]; need = [q["name"] if isinstance(q, dict) else q for q in (need if isinstance(need, list) else need.keys())]
names = [js["nodes"][i]["name"] for i in js["skins"][0]["joints"]]; print("joints", len(names), "missing", [q for q in need if q not in names], "extra", len(set(names) - set(need)))
print("rotated joints", sum("rotation" in q or "scale" in q for q in js["nodes"]), "clips", len(js.get("animations", [])), "extensions", js.get("extensionsUsed"))
tot = 0; lo, hi = np.full(3, 9.), np.full(3, -9.); used = set(); bad = 0
for m in js["meshes"]:
    for p in m["primitives"]:
        A = p["attributes"]; P, N, U, J, W = (acc(A[k]) for k in ("POSITION", "NORMAL", "TEXCOORD_0", "JOINTS_0", "WEIGHTS_0")); I = acc(p["indices"]).reshape(-1, 3).astype(int); tot += len(I); lo, hi = np.minimum(lo, P.min(0)), np.maximum(hi, P.max(0))
        bad += (~np.isfinite(P)).sum() + (~np.isfinite(N)).sum() + (abs(W.sum(1) - 1) > 1e-3).sum() + ((W > 0) & (W < .015)).sum() + (abs(np.linalg.norm(N, axis=1) - 1) > .02).sum() + ((U < -.001) | (U > 1.001)).sum(); used |= {names[i] for i in np.unique(J[W > 0])}
        _, ix = np.unique(np.round(P, 5), axis=0, return_inverse=True); T = ix.ravel()[I]; T = T[(T[:, 0] != T[:, 1]) & (T[:, 1] != T[:, 2]) & (T[:, 0] != T[:, 2])]; e = np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]); s, c = np.unique(np.sort(e, 1), axis=0, return_counts=True); g = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]]); fl = ((g * N[I].mean(1)).sum(1) < 0).mean()
        print(f"  {m['name']:14s} {len(I):6d} triangles, edges not shared by two: {(c != 2).sum():4d}, volume {np.einsum('ij,ij->i', P[I[:, 0]], np.cross(P[I[:, 1]], P[I[:, 2]])).sum() / 6 * 1000:7.2f} l, light against the face {fl:.2%}")
print("triangles", tot, "box", lo.round(3), hi.round(3), "bad numbers", bad, "| joints with nothing on them:", sorted(set(names) - used)); print("pictures", [i["name"] for i in js.get("images", [])], round(len(b) / 1e6, 1), "MB")
