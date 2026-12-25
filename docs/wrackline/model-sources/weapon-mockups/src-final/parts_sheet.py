"""python parts_sheet.py out.jpg [folder with <part>.png]: numbered overview, one row per kind of part"""
import glob, os, sys
from PIL import Image, ImageDraw, ImageFont
KINDS = [("HALYARD", [("barrel_long", "Long barrel"), ("barrel_muffled", "Muffled barrel"), ("barrel_brake", "Brake"), ("magazine_long", "Long magazine"), ("sight_magnified", "Magnified sight"), ("sight_open", "Open sight")], ("magazine_heavy", "Heavy rounds")),
         ("SCUPPER", [("barrel_choke", "Choke barrel"), ("barrel_short", "Short barrel"), ("magazine_large", "Large magazine"), ("stock_heavy", "Heavy stock"), ("stock_folding", "Folding stock")], ("magazine_slug", "Slugs")),
         ("BODKIN", [("barrel_long", "Long barrel"), ("barrel_muffled", "Muffled barrel"), ("magazine_long", "Long magazine")], ("magazine_breaker", "Breaker rounds"))]
W, H, L = 720, 360, 250
f = lambda n, b=False: ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf" % ("-Bold" if b else ""), n)
src = sys.argv[2:] or ["out", "out/hb", "out/hs", "out/sa", "out/bo"]
def find(n):
    p = [os.path.join(s, n + ".png") for s in src if os.path.exists(os.path.join(s, n + ".png"))]
    if not p: print("missing", n)
    return max(p, key=os.path.getmtime) if p else None
rows = sum(len(k) for _, k, _ in KINDS) + 1
im = Image.new("RGB", (L + 3 * (W + 8), 90 + 3 * 46 + rows * (H + 8) + 34), (24, 26, 27))
d = ImageDraw.Draw(im)
d.text((20, 32), "ATTACHMENTS", (235, 233, 225), f(24, True))
for i, t in enumerate(("Tier 1, plain", "Tier 2, standard", "Tier 3, light")): d.text((L + i * (W + 8) + 10, 34), t, (190, 190, 184), f(20))
y, k, sp = 90, 0, []
def put(n, x, y, num):
    p = find(n)
    if p: im.paste(Image.open(p).convert("RGB").resize((W, H), Image.LANCZOS), (x, y))
    d.rectangle((x, y, x + 44, y + 30), fill=(24, 26, 27)); d.text((x + 8, y + 4), str(num), (235, 233, 225), f(18, True))
for gun, kinds, special in KINDS:
    d.text((20, y + 8), gun, (235, 233, 225), f(22, True)); y += 46
    for key, label in kinds:
        d.text((20, y + H // 2 - 12), label, (215, 213, 206), f(20))
        for t in (1, 2, 3):
            k += 1; put(f"{gun.lower()}_{key}_{t}", L + (t - 1) * (W + 8), y, k)
        y += H + 8
    sp.append((gun, special))
for i, (gun, (key, label)) in enumerate(sp):
    k += 1; x = L + i * (W + 8); put(f"{gun.lower()}_{key}", x, y, k)
    d.text((x + 6, y + H + 6), f"{gun.title()}: {label}", (215, 213, 206), f(18))
d.text((20, y + H // 2 - 12), "Specials", (215, 213, 206), f(20))
im.save(sys.argv[1], quality=88); print(im.size)
