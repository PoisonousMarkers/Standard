"""Put the pictures on two labelled sheets.   python sheets.py SHOT_DIR OUT_DIR FONT_DIR"""
from pathlib import Path
import sys
from PIL import Image, ImageDraw, ImageFont
shots, out, fonts = map(Path, sys.argv[1:4])
bold = lambda s: ImageFont.truetype(str(fonts / "Inter-SemiBold.ttf"), s)
plain = lambda s: ImageFont.truetype(str(fonts / "Inter-Regular.ttf"), s)


def sheet(path, title, note, rows, width):
    pad, y = 40, 150
    placed = []
    for row in rows:
        w = (width - pad * (len(row) + 1)) // len(row)
        tall = 0
        for i, (file, label, caption) in enumerate(row):
            im = Image.open(shots / file).convert("RGB") if isinstance(file, str) else file
            im = im.resize((w, round(im.height * w / im.width)), Image.LANCZOS)
            placed.append((im, pad + i * (w + pad), y, label, caption))
            tall = max(tall, im.height)
        y += tall + 100
    page = Image.new("RGB", (width, y + 10), (36, 41, 43))
    d = ImageDraw.Draw(page)
    d.text((pad, 30), title, "#EEECE4", bold(44))
    d.text((pad, 90), note, "#BBC2C0", plain(24))
    for im, x, top, label, caption in placed:
        page.paste(im, (x, top))
        d.text((x, top + im.height + 12), label, "#EEECE4", bold(26))
        d.text((x, top + im.height + 47), caption, "#C3C7C4", plain(21))
    page.save(path)


sheet(out / "03-old-and-new.png", "Flats kit: first version and second version", "Same view and light in each pair. Dry. Engine pictures are from a separate local copy.", [
    [("row_high.png", "Long high cover, first version: ten in a row", "Blender render")],
    [("row_high_v2.png", "Long high cover, second version: ten in a row", "Blender render. Two files mixed, some turned round")],
    [("eng5.png", "First version, in the engine", "The weed shape repeats"), ("v2row.png", "Second version, in the engine", "")],
    [("v1sand.png", "First sand, in the engine", "Mean colour #A09480"), ("v2sand.png", "Darker sand, in the engine", "Mean colour #968B78")],
    [("eng3.png", "Three grounds with the first sand", "Robot 20 m away"), ("v2ground.png", "Three grounds with the darker sand", "Sand is still the lightest")]], 1800)
