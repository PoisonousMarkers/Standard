"""python player_sheet.py <picture dir> <out.jpg> : numbered sheet of the five player designs, front large, back, head and hand small."""
import sys

from PIL import Image, ImageDraw, ImageFont, ImageOps

D = [("regular", "Regular", "line infantry, even cover, Gaff carbine"), ("runner", "Runner", "light, mostly soft suit, Sprat"),
     ("breacher", "Breacher", "heavy and biggest, thick plates, Bollard"), ("rigger", "Rigger", "carrying frame with motors, Donkey"),
     ("longcoat", "Longcoat", "tall watcher in an armoured coat, Longshore")]
W, P, T = 800, 16, 92
FH, BW = W * 4 // 3, 440
BH = BW * 4 // 3
SW, SH = W - BW - P, (BH - P) // 2
im = Image.new("RGB", (5 * W + 6 * P, FH + BH + T + 4 * P), "#1d2022")
d = ImageDraw.Draw(im)
f = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
b, r = ImageFont.truetype(f % "-Bold", 40), ImageFont.truetype(f % "", 25)
for i, (n, name, what) in enumerate(D):
    x, y = P + i * (W + P), P

    def put(view, box):
        q = Image.open(f"{sys.argv[1]}/{n}_{view}.png").convert("RGB")
        im.paste(ImageOps.fit(q, box[2:], Image.LANCZOS), box[:2])
    put("front", (x, y, W, FH))
    d.text((x + 6, y + FH + 8), f"{i + 1}  {name}", font=b, fill="#eceae2")
    d.text((x + 6, y + FH + 56), what, font=r, fill="#a9adac")
    y2 = y + FH + T + P
    put("back", (x, y2, BW, BH))
    put("heads", (x + BW + P, y2, SW, SH))
    put("grip", (x + BW + P, y2 + SH + P, SW, BH - SH - P))
im.save(sys.argv[2], quality=93)
print(im.size)
