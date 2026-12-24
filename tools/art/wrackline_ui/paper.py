"""What lies on the paper of the Ledger page. The paper's colour, its lines and its words are drawn by the game (Sheet.cpp).

    python3 paper.py --out ../../../games/wrackline/assets/ui/paper

grain.png    512 px, repeats: fibres and handling, dark and light, to lie over any colour
crease.png   1024 x 32: a fold across the sheet, stretched to its width
ring.png     256 px: a mug stood here
damp.png     512 px: a tide line in one corner
torn.png     1024 x 48, repeats sideways: white where the paper still is, clear below
"""
import argparse
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

R = np.random.default_rng(41206)


def noise(n, *octaves):
    """Smooth noise that repeats, 0 in the middle, about 1 strong. octaves: (cells, share)."""
    out = np.zeros((n, n), np.float32)
    f = np.hypot(*np.meshgrid(np.fft.fftfreq(n) * n, np.fft.fftfreq(n) * n))
    for cells, share in octaves:
        spectrum = np.fft.fft2(R.standard_normal((n, n))) * np.exp(-((f - cells) / (cells * .35)) ** 2)
        x = np.real(np.fft.ifft2(spectrum))
        out += share * (x / x.std()).astype(np.float32)
    return out


def ink(signed, dark=(52, 40, 24), light=(255, 252, 240)):
    """Dark where it is above nothing, light where it is below, as strong as it says (0 to 255)."""
    rgb = np.where(signed[..., None] > 0, np.array(dark), np.array(light))
    return Image.fromarray(np.dstack([rgb, np.clip(np.abs(signed), 0, 255)]).astype(np.uint8), "RGBA")


def grain():
    n = 512
    a = noise(n, (4, .7), (70, .5), (170, 1.7))
    fibres = Image.new("L", (n * 2, n * 2), 0)
    d = ImageDraw.Draw(fibres)
    for _ in range(420):
        x, y, t, long = R.uniform(0, 2 * n), R.uniform(0, 2 * n), R.uniform(0, 6.28), R.uniform(8, 36)
        bend = R.uniform(-.05, .05)
        pts = []
        for k in range(8):
            pts.append((x, y))
            t += bend
            x, y = x + np.cos(t) * long / 8, y + np.sin(t) * long / 8
        for ox in (0, -2 * n, 2 * n):
            for oy in (0, -2 * n, 2 * n):
                d.line([(px + ox, py + oy) for px, py in pts], fill=int(R.uniform(40, 120)), width=2)
    fibre = np.asarray(fibres.resize((n, n), Image.LANCZOS), np.float32) / 255
    return ink(a * 3.0 + fibre * 30 * np.sign(noise(n, (6, 1))))


def crease():
    w, h = 1024, 32
    x = np.linspace(0, 1, w)
    path = 16 + np.cumsum(R.standard_normal(w)) * .05
    y = np.arange(h)[:, None] - path[None]
    worn = (.65 + .35 * np.sin(x * 23) * np.sin(x * 61 + 1)).astype(np.float32)
    light, dark = np.exp(-(y + 1.4) ** 2 / 2.2) * 120, np.exp(-(y - .9) ** 2 / 3.5) * 74 + np.exp(-np.clip(y, 0, None) / 6) * (y > 0) * 22
    return ink((dark - light) * worn)


def ring():
    n = 256
    y, x = np.mgrid[:n, :n] - n / 2 + .5
    r, t = np.hypot(x, y), np.arctan2(y, x)
    wide = 104 + 1.2 * np.sin(3 * t + 1)
    line = np.exp(-((r - wide) / 1.7) ** 2) * 100 + np.exp(-((r - wide + 5) / 4) ** 2) * 34
    gone = np.clip(.55 + .6 * np.sin(t * 1 + 2) + .25 * np.sin(t * 5), 0, 1)
    inside = (r < wide) * 7
    drop = np.exp(-(((np.hypot(x - 66, y - 98)) - 8) / 1.6) ** 2) * 70
    return ink(line * gone + inside * gone + drop, dark=(96, 66, 36))


def damp():
    n = 512
    y, x = np.mgrid[:n, :n] / n
    edge = np.hypot(x * .9, (1 - y) * 1.15) + noise(n, (3, .034), (7, .007))
    a = np.exp(-np.clip(.62 - edge, 0, None) / .012) * (edge < .62) * 60 + (edge < .62) * 11
    a += np.exp(-np.clip(.43 - edge, 0, None) / .010) * (edge < .43) * 34 + (edge < .43) * 7
    return ink(a, dark=(104, 82, 50))


def torn():
    w, h = 1024, 48
    k = np.fft.fftfreq(w) * w
    path = np.real(np.fft.ifft(np.fft.fft(R.standard_normal(w)) * (np.abs(k) < 160) / (np.abs(k) + 3) ** 1.5))
    path = 22 + path / path.std() * 6.5
    y = np.arange(h)[:, None]
    fine = R.standard_normal((h, w)) * .5
    return Image.fromarray(np.dstack([np.full((h, w, 3), 255), np.clip((path[None] - y + fine) * 160 + 128, 0, 255)]).astype(np.uint8), "RGBA")


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("--out", required=True)
    out = Path(a.parse_args().out)
    out.mkdir(parents=True, exist_ok=True)
    for f in (grain, crease, ring, damp, torn): f().save(out / f"{f.__name__}.png")
    # The other half: the edge of the piece that came off, so the two fit together.
    off = np.array(Image.open(out / "torn.png")); off[..., 3] = 255 - off[..., 3]
    Image.fromarray(off, "RGBA").save(out / "torn_off.png")
