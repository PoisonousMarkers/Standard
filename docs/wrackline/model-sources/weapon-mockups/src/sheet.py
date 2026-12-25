"""python sheet.py <render dir> <out.jpg> : numbered overview of all twelve guns."""
import sys
from PIL import Image, ImageDraw, ImageFont
REF = "/mnt/project-files/art/wrackline/styles/renders/"
G = [("bodkin", "Bodkin", "pistol", 1, .27), ("c_shotgun", "Scupper", "shotgun", 1, .94), ("gaff", "Gaff", "carbine", 1, .90),
     ("c_rifle", "Halyard", "assault rifle", 2, 1.08), ("sprat", "Sprat", "machine pistol", 2, .45), ("fid", "Fid", "heavy pistol", 2, .32),
     ("longshore", "Longshore", "long rifle", 3, 1.30), ("windlass", "Windlass", "automatic shotgun", 3, .95), ("donkey", "Donkey", "belt gun", 3, 1.20),
     ("keelson", "Keelson", "heavy rifle", 4, 1.15), ("bollard", "Bollard", "heavy shotgun", 4, 1.00), ("kedge", "Kedge", "quiet pistol", 4, .38)]
W, H, T, P = 700, 350, 58, 14
im = Image.new("RGB", (3 * W + 4 * P, 4 * (H + T) + 5 * P), "#1d2022")
d = ImageDraw.Draw(im)
f = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
b, r = ImageFont.truetype(f % "-Bold", 27), ImageFont.truetype(f % "", 21)
for i, (file, name, kind, tier, L) in enumerate(G):
    x, y = P + (i % 3) * (W + P), P + (i // 3) * (H + T + P)
    old = file.startswith("c_")
    im.paste(Image.open((REF if old else sys.argv[1] + "/") + file + ".png").convert("RGB").resize((W, H), Image.LANCZOS), (x, y))
    t = f"{i + 1}  {name}"
    d.text((x + 6, y + H + 12), t, font=b, fill="#eceae2")
    d.text((x + 22 + d.textlength(t, font=b), y + H + 17), f"{kind}, tier {tier}, {L:.2f} m" + (", you know this one" if old else ""), font=r, fill="#a9adac")
im.save(sys.argv[2], quality=92)
