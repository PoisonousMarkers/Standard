"""python reel.py <tag> <out dir>: hit flashes on the two clips where something is shot off, name bars, one mp4 per robot and the joined reel."""
import glob, math, os, random, subprocess, sys
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
tag, out = sys.argv[1], sys.argv[2]
only = sys.argv[3:]
F = "/usr/share/fonts/truetype/dejavu/DejaVuSans%s.ttf"
fb, fr = ImageFont.truetype(F % "-Bold", 22), ImageFont.truetype(F % "", 16)
R = [("skua", "1  Skua", "loses a motor, flies on with three"), ("gannet", "2  Gannet", "bombing run"), ("heron", "3  Heron", "leaves its perch"),
     ("rookery", "4  Rookery", "throws the drones that carry it"), ("lurcher", "5  Lurcher", "runs and aims"), ("urchin", "6  Urchin", "rolls in, opens"),
     ("mantlet", "7  Mantlet", "shield shot away plate by plate"), ("bailiff", "8  Bailiff", "walks, drives its pile"), ("conger", "9  Conger", "swims through mud (first map only)")]
# robot: (first broken frame, x, y in the picture, strength)
TAKE = {"heron": "v2"}
HITS = {"skua": [(32, 0, 0, 1.)], "mantlet": []}
HITS.update(eval(open(os.path.dirname(os.path.abspath(__file__)) + "/hits.txt").read()) if os.path.exists(os.path.dirname(os.path.abspath(__file__)) + "/hits.txt") else {})


def hit(im, a, x, y, k, seed):
    """a: frames since the hit. A short hard flash, sparks that fly and fall, and a puff of dust that thins out."""
    rnd = random.Random(seed)
    if a <= 16:
        puff = Image.new("L", im.size, 0)
        d = ImageDraw.Draw(puff)
        for _ in range(26):
            g, r = rnd.uniform(0, 6.28), rnd.random() ** .5
            q = (10 + 34 * (1 - math.exp(-a / 5))) * k * r
            s = (4 + 9 * (1 - math.exp(-a / 6))) * k * rnd.uniform(.6, 1.2)
            cx, cy = x + math.cos(g) * q, y + math.sin(g) * q * .8 - a * .9
            d.ellipse((cx - s, cy - s, cx + s, cy + s), fill=rnd.randint(90, 170))
        puff = puff.filter(ImageFilter.GaussianBlur(5)).point(lambda v: int(v * .75 * max(0, 1 - a / 17)))
        im = Image.composite(Image.new("RGB", im.size, (64, 60, 56)), im, puff)
    glow = Image.new("RGB", im.size)
    d = ImageDraw.Draw(glow)
    if a <= 2:
        s = (17, 11, 5)[a] * k
        d.ellipse((x - s, y - s, x + s, y + s), fill=((255, 236, 190), (255, 190, 110), (190, 90, 30))[a])
        for i in range(7):
            g, q = rnd.uniform(0, 6.28), s * rnd.uniform(1.4, 2.6)
            d.line((x, y, x + math.cos(g) * q, y + math.sin(g) * q), fill=(255, 210, 140), width=3)
        glow = ImageChops.add(glow.filter(ImageFilter.GaussianBlur(3)), glow.filter(ImageFilter.GaussianBlur(16)))
        d = ImageDraw.Draw(glow)
    if a <= 12:
        for i in range(22):
            g, v = rnd.uniform(0, 6.28), rnd.uniform(3, 11) * k
            life = rnd.uniform(5, 12)
            if a < life:
                p = [(x + math.cos(g) * v * t * .86 ** (t / 2), y + math.sin(g) * v * t * .86 ** (t / 2) + .22 * t * t) for t in (a, a + .8)]
                f = 1 - a / life
                d.line(p, fill=(int(255 * f ** .4), int(190 * f), int(90 * f * f)), width=1 if i % 3 else 2)
    return ImageChops.add(im, glow)


os.makedirs(out, exist_ok=True)
for r, name, what in R:
    src = f"/home/user/w/out/anim/{r}_{TAKE.get(r, tag)}"
    if (only and r not in only) or len(glob.glob(src + "/*.png")) < 72:
        continue
    spot = f"/tmp/spot/{r}"                       # stray bright specks that live for one frame
    os.makedirs(spot, exist_ok=True)
    raw = [Image.open(f).convert("RGB") for f in sorted(glob.glob(src + "/*.png"))]
    g = [np.asarray(i.convert("L")).astype(np.int16) for i in raw]
    n_ = 0
    for i, im in enumerate(raw):
        near = np.maximum(g[max(0, i - 1)] if i else g[1], g[min(len(g) - 1, i + 1)] if i < len(g) - 1 else g[-2])
        soft = im.filter(ImageFilter.MedianFilter(5))
        bad = (g[i] - near > 80) & (g[i] - np.asarray(soft.convert("L")).astype(np.int16) > 90)
        n_ += int(bad.sum())
        if bad.any():
            im = Image.composite(soft, im, Image.fromarray((bad * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(3)))
        im.save(f"{spot}/{i:04d}.png", compress_level=1)
    src = spot
    calm = f"/tmp/calm/{r}"                       # still ground shimmers a little from frame to frame: average it over time where nothing moves
    os.makedirs(calm, exist_ok=True)
    q = ":".join(f"{i}a=.05:{i}b=.12" for i in range(3))
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-framerate", "24", "-i", src + "/%04d.png", "-vf", f"format=gbrp,atadenoise={q}:s=11", calm + "/%04d.png"], check=True)
    fs = sorted(glob.glob(calm + "/*.png"))
    w, h = Image.open(fs[0]).size
    p = subprocess.Popen(["ffmpeg", "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{w}x{h}", "-r", "24", "-i", "-", "-c:v", "libx264", "-preset", "slow", "-crf", "15",
                          "-pix_fmt", "yuv420p", "-movflags", "+faststart", f"{out}/{r}.mp4"], stdin=subprocess.PIPE)
    for i, f in enumerate(fs):
        im = Image.open(f).convert("RGB")
        for j, (f0, x, y, k) in enumerate(HITS.get(r, [])):
            if x and i >= f0:
                im = hit(im, i - f0, x, y, k, j + 3)
        d = ImageDraw.Draw(im)
        d.text((20, h - 58), name, font=fb, fill="#f4f2ea", stroke_width=2, stroke_fill="#1b1f22")
        d.text((20, h - 30), what, font=fr, fill="#f4f2ea", stroke_width=2, stroke_fill="#1b1f22")
        p.stdin.write(im.tobytes())
        if os.environ.get("KEEP"):
            os.makedirs(f"/tmp/fx/{r}", exist_ok=True); im.save(f"/tmp/fx/{r}/{i:04d}.png")
    p.stdin.close(); p.wait()
    print(r, len(fs), n_)
if not only:
    open("/tmp/reel.txt", "w").write("".join(f"file '{out}/{r}.mp4'\n" for r, _, _ in R if os.path.exists(f"{out}/{r}.mp4")))
    subprocess.run(["ffmpeg", "-y", "-v", "error", "-f", "concat", "-safe", "0", "-i", "/tmp/reel.txt", "-c", "copy", "-movflags", "+faststart", f"{out}/new-robots-in-motion.mp4"], check=True)
