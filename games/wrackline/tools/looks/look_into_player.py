"""The regular helmet in the player's own model: python look_into_player.py helmet_regular.glb
Puts the baked helmet in place of body_helmet in stage-03/wracker.glb, with its own sheets; everything else stays as it is, byte for byte."""
import json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
BODY = os.path.join(HERE, "../../assets/models/stage-03/wracker.glb")
PART = "body_helmet"


def read(path):
    d = open(path, "rb").read()
    n = struct.unpack("<I", d[12:16])[0]
    return json.loads(d[20:20 + n]), d[28 + n:]


def view(j, b, i):
    v = j["bufferViews"][i]
    o = v.get("byteOffset", 0)
    return b[o:o + v["byteLength"]]


body, data = read(BODY)
new, more = read(sys.argv[1])
bones = lambda j: [j["nodes"][n]["name"] for n in j["skins"][0]["joints"]]
assert bones(body) == bones(new), "the helmet was made on another skeleton"

# The helmet's pieces with every number moved on to where they will lie in the player's file.
base = {k: len(body[k]) for k in ("bufferViews", "accessors", "images", "samplers", "textures", "materials")}
bins = [view(body, data, i) for i in range(base["bufferViews"])] + [view(new, more, i) for i in range(len(new["bufferViews"]))]
body["bufferViews"] += new["bufferViews"]
for a in new["accessors"]:
    body["accessors"].append({**a, "bufferView": a["bufferView"] + base["bufferViews"]})
for q in new["images"]:
    body["images"].append({**q, "bufferView": q["bufferView"] + base["bufferViews"]})
body["samplers"] += new["samplers"]
for t in new["textures"]:
    body["textures"].append({"sampler": t["sampler"] + base["samplers"], "source": t["source"] + base["images"]})
for m in new["materials"]:
    m = json.loads(json.dumps(m))
    for t in [m["pbrMetallicRoughness"].get(k) for k in ("baseColorTexture", "metallicRoughnessTexture")] + [m.get(k) for k in ("normalTexture", "occlusionTexture")]:
        if t:
            t["index"] += base["textures"]
    body["materials"].append(m)
mesh = next(m for m in body["meshes"] if m["name"] == PART)
mesh["primitives"] = [{**p, "attributes": {k: v + base["accessors"] for k, v in p["attributes"].items()}, "indices": p["indices"] + base["accessors"], "material": p["material"] + base["materials"]} for m in new["meshes"] for p in m["primitives"]]


# What nobody uses any more goes: the old helmet, a helmet put in earlier with its sheets, and the new one's own copy of the skeleton.
def keep(name, used, users):
    used = sorted(set(used))
    to = {old: k for k, old in enumerate(used)}
    body[name] = [body[name][i] for i in used]
    for holder, key in users:
        holder[key] = to[holder[key]]


prims = [p for m in body["meshes"] for p in m["primitives"]]
keep("materials", [p["material"] for p in prims], [(p, "material") for p in prims])
slots = [t for m in body["materials"] for t in (m["pbrMetallicRoughness"].get("baseColorTexture"), m["pbrMetallicRoughness"].get("metallicRoughnessTexture"), m.get("normalTexture"), m.get("occlusionTexture")) if t]
keep("textures", [t["index"] for t in slots], [(t, "index") for t in slots])
keep("samplers", [t["sampler"] for t in body["textures"]], [(t, "sampler") for t in body["textures"]])
keep("images", [t["source"] for t in body["textures"]], [(t, "source") for t in body["textures"]])
spots = [(p["attributes"], k) for p in prims for k in p["attributes"]] + [(p, "indices") for p in prims] + [(s, "inverseBindMatrices") for s in body["skins"]]
spots += [(s, k) for a in body.get("animations", []) for s in a["samplers"] for k in ("input", "output")]
keep("accessors", [h[k] for h, k in spots], spots)
holders = [(a, "bufferView") for a in body["accessors"]] + [(q, "bufferView") for q in body["images"]]
used = sorted({h[k] for h, k in holders})
keep("bufferViews", used, holders)
out = b""
for v, i in zip(body["bufferViews"], used):
    out += b"\0" * (-len(out) % 4)
    v["byteOffset"], v["buffer"] = len(out), 0
    out += bins[i]
out += b"\0" * (-len(out) % 4)
body["buffers"] = [{"byteLength": len(out)}]
text = json.dumps(body, separators=(",", ":")).encode()
text += b" " * (-len(text) % 4)
with open(BODY, "wb") as f:
    f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(out)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(out), b"BIN\0") + out)
print("wracker.glb", 28 + len(text) + len(out), "bytes,", len(body["images"]), "sheets,", {m["name"]: sum(body["accessors"][p["indices"]]["count"] // 3 for p in m["primitives"]) for m in body["meshes"]})
