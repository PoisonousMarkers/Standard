"""python gun_sheet.py <render dir> <out.jpg> : numbered overview of all twelve guns."""
import sys
from PIL import Image, ImageDraw, ImageFont
G = [("bodkin", "Bodkin", "pistol", 1, .27), ("scupper", "Scupper", "shotgun", 1, .94), ("gaff", "Gaff", "carbine", 1, .90),
     ("halyard", "Halyard", "assault rifle", 2, 1.08), ("sprat", "Sprat", "machine pistol", 2, .47), ("fid", "Fid", "heavy pistol", 2, .33),
     ("longshore", "Longshore", "long rifle", 3, 1.30), ("windlass", "Windlass", "automatic shotgun", 3, .95), ("donkey", "Donkey", "belt gun", 3, 1.20),
     ("keelson", "Keelson", "heavy rifle", 4, 1.15), ("bollard", "Bollard", "heavy shotgun", 4, 1.00), ("kedge", "Kedge", "quiet pistol", 4, .38)]
W, H, T, P = 1000, 500, 76, 18
im = Image.new("RGB", (3 * W + 4 * P, 4 * (H + T) + 5 * P), "#1a1c1e")
d = ImageDraw.Draw(im)
f = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
b, r = ImageFont.truetype(f % "-Bold", 36), ImageFont.truetype(f % "", 27)
for i, (file, name, kind, tier, L) in enumerate(G):
    x, y = P + (i % 3) * (W + P), P + (i // 3) * (H + T + P)
    im.paste(Image.open(f"{sys.argv[1]}/{file}.png").convert("RGB").resize((W, H), Image.LANCZOS), (x, y))
    t = f"{i + 1}  {name}"
    d.text((x + 8, y + H + 14), t, font=b, fill="#eceae2")
    d.text((x + 28 + d.textlength(t, font=b), y + H + 21), f"{kind}, tier {tier}, {L:.2f} m", font=r, fill="#a9adac")
im.save(sys.argv[2], quality=92)
