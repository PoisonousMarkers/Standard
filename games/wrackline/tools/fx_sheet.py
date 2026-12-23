#!/usr/bin/env python3
"""Puts the pictures of wrackline --fx side by side, a row for each effect: fx_sheet.py <folder> <sheet.jpg> [width of one]"""
import collections
import pathlib
import sys

from PIL import Image, ImageDraw

rows = collections.defaultdict(list)
for f in sorted(pathlib.Path(sys.argv[1]).glob("*_*.png")):
    rows[f.stem.rsplit("_", 1)[0]].append(f)
wide = int(sys.argv[3]) if len(sys.argv) > 3 else 320
first = Image.open(next(iter(rows.values()))[0])
high = wide * first.height // first.width
sheet = Image.new("RGB", (wide * max(map(len, rows.values())), high * len(rows)))
draw = ImageDraw.Draw(sheet)
for y, (name, files) in enumerate(rows.items()):
    for x, f in enumerate(files):
        sheet.paste(Image.open(f).convert("RGB").resize((wide, high), Image.LANCZOS), (x * wide, y * high))
        draw.text((x * wide + 5, y * high + 4), f"{name}  {int(f.stem.rsplit('_', 1)[1]) / 1000:.2f} s", fill="white", stroke_width=1, stroke_fill="black")
sheet.save(sys.argv[2], quality=92)
