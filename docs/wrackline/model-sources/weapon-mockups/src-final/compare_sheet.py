"""python compare_sheet.py <game renders> <design renders> <out.jpg> : in the game now, beside the improved design."""
import sys
from PIL import Image, ImageDraw, ImageFont
G = ["bodkin", "scupper", "gaff", "sprat", "fid", "longshore", "windlass", "donkey", "keelson", "bollard", "kedge"]
W, H, T, P = 960, 480, 74, 20
TW = 4 * W + 3 * 6 + 46 + 2 * P                       # two pairs across
cur, new, out = sys.argv[1:4]
f = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
big, b, r = ImageFont.truetype(f % "-Bold", 60), ImageFont.truetype(f % "-Bold", 44), ImageFont.truetype(f % "", 32)
INK, DIM, TAG = "#eceae2", "#b3b7b5", (26, 28, 30)
hw = (TW - 2 * P - 12) // 3
hh = hw // 2
top = P + 84
rows = top + hh + T + P
im = Image.new("RGB", (TW, rows + 6 * (H + T + P)), "#1a1c1e")
d = ImageDraw.Draw(im)


def tile(path, x, y, w, h, word, name=""):
    im.paste(Image.open(path).convert("RGB").resize((w, h), Image.LANCZOS), (x, y))
    if name:
        d.text((x + 6, y + h + 10), name, font=b, fill=INK)
        x += d.textlength(name, font=b) + 24
    d.text((x + 6, y + h + 19), word, font=r, fill=DIM if word.startswith("in the") else INK)


d.text((P + 4, P), "Guns in the game now, beside the improved designs", font=big, fill=INK)
for i, (p, w) in enumerate(((f"{cur}/halyard.png", "in the game now"), (f"{cur}/halyard_new.png", "New game model, waiting for your OK"), (f"{new}/halyard.png", "Improved design"))):
    tile(p, P + i * (hw + 6), top, hw, hh, w, "" if i else "Halyard")
for i, g in enumerate(G):
    x, y = P + (i % 2) * (2 * W + 6 + 46), rows + (i // 2) * (H + T + P)
    tile(f"{cur}/{g}.png", x, y, W, H, "in the game now", g.capitalize())
    tile(f"{new}/{g}.png", x + W + 6, y, W, H, "Improved design")
x, y = P + 2 * W + 6 + 46, rows + 5 * (H + T + P)
for k, t in enumerate(("Same camera angle, light and ground for every picture.",
                       "Each gun fills its own picture, so sizes can't be compared between guns.",
                       "The improved designs are detailed 3D pictures, not game models yet.",
                       "They will lose some fine detail when they go into the game.",
                       "The new Halyard model was made from an earlier version of its design.")):
    d.text((x + 20, y + 100 + k * 54), t, font=r, fill=DIM)
im.save(out, quality=92)
print(im.size)
