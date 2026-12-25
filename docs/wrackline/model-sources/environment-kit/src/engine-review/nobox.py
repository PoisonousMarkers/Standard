"""Copies of the GLBs without their collision boxes, for looking at them in today's engine."""
import json, struct, sys
from pathlib import Path
src, dst = Path(sys.argv[1]), Path(sys.argv[2]); dst.mkdir(parents=True, exist_ok=True)
for f in src.glob("*.glb"):
    d = f.read_bytes(); n = struct.unpack_from("<I", d, 12)[0]; g = json.loads(d[20:20+n]); rest = d[20+n:]
    keep = [i for i, x in enumerate(g["nodes"]) if not x["name"].startswith("col_")]
    g["scenes"][0]["nodes"] = [keep.index(i) for i in g["scenes"][0]["nodes"] if i in keep]
    g["nodes"] = [g["nodes"][i] for i in keep]
    t = json.dumps(g).encode(); t += b" " * (-len(t) % 4)
    (dst / f.name).write_bytes(struct.pack("<4sIIII", b"glTF", 2, 20+len(t)+len(rest), len(t), 0x4E4F534A) + t + rest)
