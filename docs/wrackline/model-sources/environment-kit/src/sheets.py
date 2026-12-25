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


sheet(out / "01-renders.png", "Flats kit, set 1: models", "Blender renders of the exported files, dry. Each piece is framed on its own, so sizes don't compare.", [
    [("env_block_high_4.png", "Long high cover", "4 x 0.8 x 2.5 m"), ("env_block_low_4.png", "Long low cover", "4 x 0.6 x 1.2 m"), ("env_pad.png", "Pad", "4 x 4 x 1.0 m")],
    [("env_step_08.png", "Step, 0.8 m", "2 x 1.6 x 0.8 m"), ("env_step_12.png", "Step, 1.2 m", "2 x 1.6 x 1.2 m")],
    [("row_high.png", "Ten long high covers, every other one turned round", "The dark weed shape still comes back about every 4 m")],
    [("row_low.png", "Ten long low covers, every other one turned round", "")]], 1800)
sheet(out / "02-in-engine.png", "Flats kit, set 1: in the engine", "Separate local copy of the Style C branch, software Vulkan. Collision boxes taken out, except where it says so.", [
    [("eng0.png", "Dry, beside a Drover", "Same scale for all pieces, on smooth silt"), ("eng1.png", "Engine wetness 0.8 on the models", "The terrain has no wet setting, so the ground stays dry")],
    [("eng3.png", "Three grounds, robot 20 m away", "Ribbed sand, smooth silt, deep silt. All dry"), ("eng4.png", "Three grounds from 9 m up", "Repeats every 4 m, engine anti-tiling at its default")],
    [("eng5.png", "Ten long high covers in a row", "Every other one turned round"), ("eng7.png", "Low cover from about the player's camera", "2.6 m behind")],
    [("eng2.png", "The files as delivered", "Black boxes are the known collision fault"), ("eng6.png", "Ten long low covers in a row", "Every other one turned round")]], 2000)
