"""python sheet.py <tag> <out dir>: the numbered roster sheet and the take-down sheet, in the look of the weapon sheet."""
import os, sys
from PIL import Image, ImageDraw, ImageFont
tag, out = sys.argv[1], sys.argv[2]
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
fb, fr = ImageFont.truetype(F % "-Bold", 34), ImageFont.truetype(F % "", 25)
R = [("skua", "Skua", "flying gunship, 3.1 m", "Twin cannon and eight small missiles.", "Four amber motors. Three left: it leans, sinks and spins. Two left: it falls."),
     ("gannet", "Gannet", "flying bomber, 3.7 m wide", "Dives in and drops a line of six bombs.", "Three amber engines. One fan out: it only turns one way. Jet out: last glide."),
     ("heron", "Heron", "perching sniper, 1.75 m tall", "Lands on high ground and fires a rail shot.", "One leg gone: its shots wobble. A wing gone: it can't take off. Amber cell by the tail."),
     ("rookery", "Rookery", "flying carrier, 3 m", "Throws the six drones that hold it up.", "Every drone it throws or loses costs it lift. Amber ring under its belly."),
     ("lurcher", "Lurcher", "running gun dog, 1.6 m", "Chases you up steps where wheels can't go.", "Runs on three legs, crawls on two. Amber pack on its rump."),
     ("urchin", "Urchin", "rolling gun ball, 1 m", "Rolls in shut, opens, fires six guns all round.", "Shut, it can't be hurt. Open, the amber core is bare. Broken blades stay off."),
     ("mantlet", "Mantlet", "tracked shield, 2.2 m wide", "Walks its fire towards you from behind a wall of plates.", "Ten plates break off one by one. Amber cells at the back. The wreck is cover."),
     ("bailiff", "Bailiff", "two-legged heavy, 3 m", "Cannon on one arm, pile driver on the other.", "Shoot off either arm. A broken knee makes it kneel. Amber cells on its back."),
     ("conger", "Conger", "mud eel, 4.3 m, FIRST MAP ONLY", "Swims through mud and bites with an arc. Needs mud, sand or snow.", "Break an amber joint and it splits. The half with the head keeps coming.")]
SW, INS = 300, dict(bailiff=(1, 0), lurcher=(0, 0), urchin=(1, 1))     # width of the small view, and its corner
W, H, G, CAP, C = 1040, 780, 20, 100, 3


def sheet(kind, name):
    im = Image.new("RGB", (G + C * (W + G), G + 3 * (H + CAP)), "#1b1f22")
    d = ImageDraw.Draw(im)
    for i, (k, n, what, does, brk) in enumerate(R):
        x, y = G + i % C * (W + G), G + i // C * (H + CAP)
        p = Image.open(f"/home/user/w/out/{k}_{tag}_{kind}_0.png").convert("RGB")
        s = max(W / p.width, H / p.height)
        p = p.resize((round(p.width * s), round(p.height * s)), Image.LANCZOS)
        a, b = (p.width - W) // 2, (p.height - H) // 2
        im.paste(p.crop((a, b, a + W, b + H)), (x, y))
        small = f"/home/user/w/out/{k}_{tag}_{'rear' if kind == 'hurt' else 'shut'}_0.png"
        if os.path.exists(small):                               # amber at the back, or the shut ball: a small second view
            SW = 260 if k == "lurcher" else 300
            q = Image.open(small).convert("RGB")
            q = q.resize((SW, round(SW * q.height / q.width)), Image.LANCZOS)
            u, v = INS.get(k, (0, 0))
            u, v = x + 13 + u * (W - SW - 26), y + 13 + v * (H - q.height - 26)
            im.paste("#eceae2", (u - 3, v - 3, u + SW + 3, v + q.height + 3))
            im.paste(q, (u, v))
        t = f"{i + 1}  {n}"
        d.text((x + 6, y + H + 10), t, font=fb, fill="#eceae2")
        d.text((x + 24 + d.textlength(t, font=fb), y + H + 18), what, font=fr, fill="#c9cbc8")
        s2 = does if kind == "hero" else brk
        f = fr
        z = 25
        while d.textlength(s2, font=f) > W - 12:
            z -= 1
            f = ImageFont.truetype(F % "", z)
        d.text((x + 6, y + H + 54), s2, font=f, fill="#a9adac")
    im.save(f"{out}/{name}.jpg", quality=92, subsampling=0)
    print(name, im.size)


if __name__ == "__main__":
    sheet("hero", "new-robots-roster")
    sheet("hurt", "new-robots-take-down")
