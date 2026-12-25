"""python retouch.py <in.glb> <colour.png> <orm.png> <out.glb>: puts the colour picture, with its lines darkened (ready.lines), into a finished file
and leaves everything else as it was."""
import io, json, struct, sys, types
import numpy as np
from PIL import Image
src = open(__file__.replace("retouch.py", "ready.py")).read()
ns = {"np": np}
exec("def lines" + src.split("\ndef lines", 1)[1].split("\ndef encoded", 1)[0], ns)
a, colour, orm, out = sys.argv[1:5]
b = open(a, "rb").read()
n = struct.unpack("<I", b[12:16])[0]
j, bin_ = json.loads(b[20:20 + n]), b[28 + n:]
res = ns["lines"]({"colour": np.array(Image.open(colour).convert("RGB")), "orm": np.array(Image.open(orm).convert("RGB"))})
f = io.BytesIO(); Image.fromarray(res["colour"]).save(f, "JPEG", quality=94, subsampling=0)
v = next(i for i in j["images"] if i.get("name", "").endswith("colour") or j["images"].index(i) == 0)["bufferView"]
new, views = bytearray(), j["bufferViews"]
for i, w in enumerate(views):
    d = f.getvalue() if i == v else bin_[w.get("byteOffset", 0):w.get("byteOffset", 0) + w["byteLength"]]
    new += b"\0" * (-len(new) % 4)
    w["byteOffset"], w["byteLength"] = len(new), len(d)
    new += d
new += b"\0" * (-len(new) % 4)
j["buffers"][0]["byteLength"] = len(new)
h = json.dumps(j, separators=(",", ":")).encode(); h += b" " * (-len(h) % 4)
open(out, "wb").write(struct.pack("<III", 0x46546C67, 2, 28 + len(h) + len(new)) + struct.pack("<II", len(h), 0x4E4F534A) + h + struct.pack("<II", len(new), 0x004E4942) + bytes(new))
