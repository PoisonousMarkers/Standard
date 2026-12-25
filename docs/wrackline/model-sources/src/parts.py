"""Write parts.json from the exported GLBs: python parts.py OUT_DIR

The engine's glTF loader drops parent links and empty nodes, so games read them from here instead.
For every model: "parts" maps a node to its parent and its pivot, "markers" maps eye / muzzle / grip_left to a position.
All positions are model space, glTF axes (+Y up, facing -Z), metres. Nodes carry no rotation or scale.
"""
import glob
import json
import os
import struct
import sys

out = sys.argv[1]
table = {}
for path in sorted(glob.glob(os.path.join(out, "models", "*.glb"))):
    with open(path, "rb") as f:
        size = struct.unpack("<I", f.read(20)[12:16])[0]
        nodes = json.loads(f.read(size))["nodes"]
    parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
    assert not any(k in n for n in nodes for k in ("rotation", "scale", "matrix")), path

    def position(i):
        p = nodes[i].get("translation", [0, 0, 0])
        q = position(parent[i]) if i in parent else [0, 0, 0]
        return [round(a + b, 4) for a, b in zip(p, q)]
    name = os.path.splitext(os.path.basename(path))[0]
    m = table[name] = {"parts": {}, "markers": {}}
    for i, n in enumerate(nodes):
        if i not in parent:
            continue
        up = nodes[parent[i]]["name"]
        entry = {"parent": None if up == name else up, "position": position(i)}
        m["parts" if "mesh" in n else "markers"][n["name"]] = entry
with open(os.path.join(out, "parts.json"), "w") as f:
    json.dump(table, f, indent=1)
print({k: (len(v["parts"]), sorted(v["markers"])) for k, v in table.items()})
