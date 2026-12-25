"""python compare_sheet.py OLDDIR NEWDIR OUT.jpg : number 1 before and after, front large, back and head under it, then close-ups of the new one."""
import sys

from PIL import Image, ImageDraw, ImageFont, ImageOps

old, new, out = sys.argv[1:4]
W, P, T = 1100, 18, 104
FH = W * 4 // 3
BW = 500
BH = BW * 4 // 3
DH = 560
im = Image.new("RGB", (2 * W + 3 * P, FH + T + BH + DH + 5 * P), "#1d2022")
d = ImageDraw.Draw(im)
f = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
b, r = ImageFont.truetype(f % "-Bold", 44), ImageFont.truetype(f % "", 28)


def put(path, box):
    im.paste(ImageOps.fit(Image.open(path).convert("RGB"), box[2:], Image.LANCZOS), box[:2])


for k, (dr, n, name, what) in enumerate(((old, "regular", "1  Regular, current", "flat faces and cut corners"), (new, "regular2", "1  Regular, rounder", "curved plates, rounded outlines, firm moulded edges"))):
    x = P + k * (W + P)
    put(f"{dr}/{n}_front.png", (x, P, W, FH))
    d.text((x + 6, P + FH + 10), name, font=b, fill="#eceae2")
    d.text((x + 6, P + FH + 64), what, font=r, fill="#a9adac")
    y = P + FH + T + P
    put(f"{dr}/{n}_back.png", (x, y, BW, BH))
    put(f"{dr}/{n}_heads.png", (x + BW + P, y, W - BW - P, BH))
y += BH + P
w = (2 * W + P - 2 * P) // 3
for k, v in enumerate(("chest", "legs", "upback")):
    put(f"{new}/regular2_{v}.png", (P + k * (w + P), y, w, DH))
im.save(out, quality=93)
print(im.size)
