"""python label.py <out.jpg>: joins the two true-scale strips and writes the names and sizes under the robots."""
import json, sys
from PIL import Image, ImageDraw, ImageFont
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
fb, fr, ft = ImageFont.truetype(F % "-Bold", 27), ImageFont.truetype(F % "", 21), ImageFont.truetype(F % "-Bold", 32)
O = "/home/user/w/out/"
SIZE = dict(player="1.8 m tall", skua="3.1 m across", gannet="3.7 m across", heron="1.75 m tall", rookery="3 m across", lurcher="1.6 m long",
            urchin="1 m ball, 2 m open", mantlet="2.2 m wide", bailiff="3 m tall", conger="4.3 m long",
            picker="today", drover="today", lark="today", locker="today", bulwark="today")
NO = {n: i + 1 for i, n in enumerate("skua gannet heron rookery lurcher urchin mantlet bailiff conger".split())}
tiles = []
for f, title in (("lu_new", "The nine new robots, true scale"), ("lu_old", "Today's robots at the same scale (the 14 m Gantry is left out)")):
    im = Image.open(O + f + ".png").convert("RGB")
    j = json.load(open(O + f + ".png.json"))
    s = im.width / (j["x1"] - j["x0"])
    out = Image.new("RGB", (im.width, im.height + 62), "#1b1f22")
    d = ImageDraw.Draw(out)
    d.text((24, 14), title, font=ft, fill="#eceae2")
    out.paste(im, (0, 62))
    d = ImageDraw.Draw(out)
    base = 62 + im.height - 78
    for m in j["marks"]:
        x = (m["x"] - j["x0"]) * s
        y = base if not m.get("z") else 62 + (j["z1"] - m["z"]) * s + 26
        n = (f"{NO[m['name']]}  " if m["name"] in NO else "") + m["name"].capitalize()
        d.text((x, y), n, font=fb, fill="#f4f2ea", anchor="ma")
        d.text((x, y + 33), SIZE[m["name"]], font=fr, fill="#dfe1de", anchor="ma")
    tiles.append(out)
W = tiles[0].width
sheet = Image.new("RGB", (W, sum(t.height for t in tiles) + 16), "#1b1f22")
y = 0
for t in tiles:
    sheet.paste(t, (0, y)); y += t.height + 16
sheet.save(sys.argv[1], quality=93, subsampling=0)
print(sheet.size)
