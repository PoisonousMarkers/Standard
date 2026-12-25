"""python check.py <robot>...: reads the finished files back and holds them against the game's model rules."""
import json
import re
import struct
import sys

import numpy as np

OUT = "/home/user/w/out/ready/"


def load(path):
    b = open(path, "rb").read()
    n = struct.unpack("<I", b[12:16])[0]
    return json.loads(b[20:20 + n]), b[28 + n:]


def array(j, blob, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    t = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[a["componentType"]]
    k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    return np.frombuffer(blob, t, a["count"] * k, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, k)


def words(x):
    """Every string inside a value of the .json."""
    if isinstance(x, str):
        yield x
    elif isinstance(x, dict):
        for k, v in x.items():
            yield from words(v)
    elif isinstance(x, list):
        for v in x:
            yield from words(v)


for r in sys.argv[1:] if __name__ == "__main__" else ():
    bad = []
    j, blob = load(OUT + r + ".glb")
    d, dblob = load(OUT + r + "_damage.glb")
    info = json.load(open(OUT + r + ".json"))
    joints = [j["nodes"][i]["name"] for i in j["skins"][0]["joints"]]
    names = [n["name"] for n in j["nodes"] if "mesh" in n]
    if joints[0] != "root" or len(set(joints)) < len(joints): bad.append("joints")
    if joints != [d["nodes"][i]["name"] for i in d["skins"][0]["joints"]]: bad.append("damage file has other joints")
    if any("rotation" in n or "scale" in n for n in j["nodes"]): bad.append("a turned joint")
    if len(names) != len(set(names)) and len({(n, m) for n, m in ((x["name"], j["meshes"][x["mesh"]]["primitives"][0]["material"]) for x in j["nodes"] if "mesh" in x)}) < len(names): bad.append("a name twice")
    for n in names:
        if not re.match(r"(body|plate|part|weak|glow|eye)_", n): bad.append("name " + n)
    tris, flat, lo, hi = 0, 0, np.full(3, 9e9), np.full(3, -9e9)
    for m in j["meshes"]:
        for p in m["primitives"]:
            a = p["attributes"]
            co, no, uv, jo, we, ix = (array(j, blob, x) for x in (a["POSITION"], a["NORMAL"], a["TEXCOORD_0"], a["JOINTS_0"], a["WEIGHTS_0"], p["indices"]))
            tris += len(ix) // 3
            t = co[ix.reshape(-1, 3)]
            flat += int((np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) < 1e-10).sum())
            if not (np.isfinite(co).all() and np.isfinite(uv).all() and abs(np.linalg.norm(no, axis=1) - 1).max() < 1e-3): bad.append("numbers in " + m["name"])
            if jo.max() >= len(joints) or abs(we.sum(1) - 1).max() > 1e-4: bad.append("weights in " + m["name"])
            lo, hi = np.minimum(lo, co.min(0)), np.maximum(hi, co.max(0))
    base = set(names)
    for h in info["hits"]:
        if h["joint"] not in joints: bad.append("hit joint " + h["joint"])
        if h["part"] not in base | {"body"}: bad.append("hit part " + h["part"])
    for s in info.get("damage", {}).get("meshes", []):
        if s[5:] not in base: bad.append("no piece for " + s)
    known = base | set(joints)
    for k, v in info.items():
        if k not in ("joints", "meshes", "hits", "damage", "space"):
            for w in words(v):
                if re.fullmatch(r"(body|plate|part|weak|eye|seg|fan|leg|wing|arm|ram)_\w+", w) and w not in known: bad.append(f"{k}: there is no {w}")
    weak = [n for n in base if n.startswith("weak_")]
    missing = [n for n in base if n.startswith(("part_", "plate_", "weak_")) and not any(h["part"] == n for h in info["hits"])]
    import io
    from PIL import Image
    size = [Image.open(io.BytesIO(blob[j["bufferViews"][i["bufferView"]]["byteOffset"]:][:j["bufferViews"][i["bufferView"]]["byteLength"]])).size[0] for i in j["images"]]
    print(f"{r:8s} {tris:6d} triangles, {len(base)} pieces, {len(joints)} joints, pictures {size}, {len(info['hits'])} hit shapes, weak {len(weak)}, {(hi - lo).round(2).tolist()} m, lowest {lo[1]:.3f}, empty triangles {flat}", "| FAULTS: " + "; ".join(sorted(set(bad))) if bad else "| ok")
    if missing: print("         no hit shape of their own:", ", ".join(sorted(missing)))
