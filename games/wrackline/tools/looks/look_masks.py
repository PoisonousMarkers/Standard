"""What is plate, cloth and mark on the sheets the game already has: python look_masks.py OUT_DIR
Red: plates, green: cloth, straps and soles, blue: marks and painted stripes. Half the size of the sheet. Black glass is left out."""
import io, json, os, struct, sys
import numpy as np
from PIL import Image, ImageFilter
G = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/models/stage-03/")
OUT = sys.argv[1]
step = lambda a, lo, hi: (lambda t: t * t * (3 - 2 * t))(np.clip((a - lo) / (hi - lo), 0, 1))
for name, lo, hi in (("wracker", 92, 128), ("small_pack", 92, 128), ("pack", 92, 128), ("big_pack", 92, 128), ("vest_50", 92, 128), ("vest_75", 92, 128), ("quiet_boots", 300, 301)):
    d = open(G + name + ".glb", "rb").read(); n = struct.unpack("<I", d[12:16])[0]; j = json.loads(d[20:20 + n]); b = d[28 + n:]
    def pic(t):
        v = j["bufferViews"][j["images"][j["textures"][t]["source"]]["bufferView"]]; o = v.get("byteOffset", 0); return Image.open(io.BytesIO(b[o:o + v["byteLength"]])).convert("RGB")
    p = j["materials"][0]["pbrMetallicRoughness"]; col = pic(p["baseColorTexture"]["index"]); size = tuple(s // 2 for s in col.size)
    rough = np.asarray(pic(p["metallicRoughnessTexture"]["index"]).resize(size, Image.BOX)).astype(np.float32)[..., 1] / 255
    a = np.asarray(col.resize(size, Image.BOX)).astype(np.float32); med = np.asarray(col.resize(size, Image.BOX).filter(ImageFilter.MedianFilter(5))).astype(np.float32)
    lum = lambda x: x @ np.array([.299, .587, .114], np.float32)
    mark = step(a[..., 2] - a[..., 0], 28, 60) * (name != "quiet_boots")
    # a plate has bright places all around, also where it is dirty
    big = np.asarray(Image.fromarray(lum(med).astype(np.uint8)).filter(ImageFilter.MaxFilter(5))).astype(np.float32)
    plate = np.maximum(step(lum(med), lo, hi), step(big, 150, 185) * step(lum(a), 60, 95)) * (1 - mark)
    glass = (1 - step(rough, .22, .34)) * (lum(med) < 60)
    cloth = (1 - plate) * (1 - mark) * (1 - glass)
    m = np.stack([plate, cloth, mark], 2); Image.fromarray((m * 255 + .5).astype(np.uint8)).save(f"{OUT}/{name}_mask.png")
    lin = (lambda x: np.where(x <= .04045, x / 12.92, ((x + .055) / 1.055) ** 2.4))(a / 255); w = lambda c: ((lin * c[..., None]).sum((0, 1)) / c.sum()).round(3) if c.sum() > 9 else None
    print(name, size, "plates", w((plate > .9) * 1.), "cloth", w((cloth > .9) * 1.), "marks", w((mark > .9) * 1.), [round(float(c.mean()), 2) for c in (plate, cloth, mark, glass)])
