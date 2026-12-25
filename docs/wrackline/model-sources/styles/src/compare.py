"""Side-by-side sheet of the three styles from the finished renders: python compare.py OUT.jpg"""
import sys

from PIL import Image, ImageDraw, ImageFont

COLS = [("a", "A  Modern military"), ("b", "B  Converted industrial"), ("c", "C  Sealed near-future")]
W, G, TOP = 1000, 12, 84
rows = [("fighter", 750), ("scout", 750), ("heavy", 750), ("rifle", 500), ("shotgun", 500)]
sheet = Image.new("RGB", (3 * W + 4 * G, TOP + sum(h + G for _, h in rows)), (28, 31, 32))
draw = ImageDraw.Draw(sheet)
font = ImageFont.load_default(size=44)
for i, (k, title) in enumerate(COLS):
    x, y = G + i * (W + G), TOP
    draw.text((x + 8, 16), title, font=font, fill=(235, 235, 230))
    for item, h in rows:
        sheet.paste(Image.open(f"out/{k}_{item}.png").convert("RGB").resize((W, h), Image.LANCZOS), (x, y))
        y += h + G
sheet.save(sys.argv[1], quality=92)
