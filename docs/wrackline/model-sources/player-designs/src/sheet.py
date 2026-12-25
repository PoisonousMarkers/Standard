"""python sheet.py <folder> <view,view> <out.jpg> : quick contact sheet of all designs, one column each"""
import sys

from PIL import Image

names = ["bell", "runner", "knight", "hood", "deeprig", "courier"]
folder, views, out = sys.argv[1], sys.argv[2].split(","), sys.argv[3]
w, h = 560, 800
W = Image.new("RGB", (w * len(names), h * len(views)), "white")
for x, n in enumerate(names):
    for y, v in enumerate(views):
        im = Image.open(f"{folder}/{n}_{v}.png").convert("RGB").resize((w, h), Image.LANCZOS)
        W.paste(im, (x * w, y * h))
W.save(out, quality=88)
