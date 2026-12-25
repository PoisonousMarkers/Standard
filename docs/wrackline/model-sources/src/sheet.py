"""Compose each model's renders into one 1920 x 1200 model sheet: python sheet.py OUT_DIR [name ...]"""
import os
import sys

from PIL import Image

import build_index

out = sys.argv[1]
for n in sys.argv[2:] or list(build_index.REG):
    spec = build_index.REG[n]
    layout = spec.get("layout", "tall")
    if layout == "inset":
        continue
    im = Image.new("RGB", (1920, 1200), (35, 41, 43))

    def put(model, view, x, y, w, h):
        a = Image.open(os.path.join(out, "previews", f"{model}_{view}.png")).convert("RGB")
        im.paste(a if a.size == (w, h) else a.resize((w, h)), (x, y))
    ins = spec.get("insets", [(n, "front"), (n, "side"), (n, "back")])
    if layout == "tall":
        put(n, "hero", 0, 0, 1200, 1200)
        for i, (m, v) in enumerate(ins):
            put(m, v, 1208, i * 403, 712, 394)
    else:
        put(n, "hero", 0, 0, 1920, 760)
        for i, (m, v) in enumerate(ins):
            put(m, v, i * 643, 768, 634, 432)
    os.makedirs(os.path.join(out, "sheets"), exist_ok=True)
    im.save(os.path.join(out, "sheets", n + ".png"))
