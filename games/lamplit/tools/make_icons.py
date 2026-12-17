#!/usr/bin/env python3
"""LAMPLIT: draws the UI icons, the LAMPLIT wordmark and the panel frame procedurally
with Pillow (no image services), into assets/ui/.

    python3 games/lamplit/tools/make_icons.py [outdir] [--sheet sheet.png]

Every icon is a silhouette drawn as a mask at 4x size (holes are drawn with 0), filled
with a warm vertical gradient, given a soft glow, and downsampled to 128 x 128 RGBA on a
transparent background. The game shows them with ui.image{image = "ui/icon_<name>.png"}.
"""
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

S = 512          # drawing size
OUT = 128        # icon size
HERE = os.path.dirname(os.path.abspath(__file__))
FONT = os.path.join(HERE, "..", "assets", "fonts", "Inter-SemiBold.ttf")

AMBER = ((255, 228, 160), (242, 140, 40))
EMBER = ((255, 178, 112), (214, 60, 26))
DAWN = ((255, 214, 160), (232, 108, 130))
DIM = ((170, 178, 196), (110, 118, 138))


def P(x, y):
    return (x * S, y * S)


def poly(d, pts, fill=255):
    d.polygon([P(x, y) for x, y in pts], fill=fill)


def ellipse(d, cx, cy, rx, ry, fill=255):
    d.ellipse([P(cx - rx, cy - ry), P(cx + rx, cy + ry)], fill=fill)


def rect(d, x0, y0, x1, y1, fill=255, r=0.0):
    if r > 0:
        d.rounded_rectangle([P(x0, y0), P(x1, y1)], radius=r * S, fill=fill)
    else:
        d.rectangle([P(x0, y0), P(x1, y1)], fill=fill)


def line(d, pts, w, fill=255):
    d.line([P(x, y) for x, y in pts], fill=fill, width=int(w * S), joint="curve")
    for x, y in (pts[0], pts[-1]):
        ellipse(d, x, y, w / 2, w / 2, fill)


def flame(d, cx, by, h, w, fill=255, lean=0.0):
    """Teardrop flame standing on (cx, by), h tall, w wide."""
    pts = []
    for i in range(33):
        t = i / 32 * 2 * math.pi
        y = -math.cos(t)
        k = (1 + y) / 2  # 0 bottom .. 1 top
        x = math.sin(t) * w / 2 * (1 - k) ** 0.7 * (1 + 0.9 * k)
        yy = by - h * 0.32 * (1 + y) if y < 0 else by - h * 0.32 - (h * 0.68) * y
        pts.append((cx + x + lean * k * k, yy))
    poly(d, pts, fill)


def star_shape(d, cx, cy, r, inner=0.38, points=4, rot=-math.pi / 2, fill=255):
    pts = []
    for i in range(points * 2):
        a = rot + i * math.pi / points
        rr = r if i % 2 == 0 else r * inner
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    poly(d, pts, fill)


# --------------------------------------------------------------------------
# icon silhouettes
# --------------------------------------------------------------------------


def icon_match_pot(d):
    # pot
    poly(d, [(0.24, 0.6), (0.76, 0.6), (0.72, 0.84), (0.64, 0.9), (0.36, 0.9), (0.28, 0.84)])
    rect(d, 0.2, 0.54, 0.8, 0.62, r=0.02)
    rect(d, 0.24, 0.7, 0.76, 0.73, fill=0)
    # matches
    line(d, [(0.4, 0.55), (0.32, 0.3)], 0.045)
    ellipse(d, 0.315, 0.29, 0.04, 0.045)
    line(d, [(0.6, 0.55), (0.68, 0.32)], 0.045)
    ellipse(d, 0.685, 0.31, 0.04, 0.045)
    line(d, [(0.5, 0.55), (0.5, 0.34)], 0.05)
    flame(d, 0.5, 0.33, 0.27, 0.16)


def icon_candle_shelf(d):
    rect(d, 0.1, 0.72, 0.9, 0.79, r=0.015)
    poly(d, [(0.2, 0.79), (0.27, 0.79), (0.27, 0.9)])
    poly(d, [(0.73, 0.79), (0.8, 0.79), (0.73, 0.9)])
    for cx, top in ((0.27, 0.5), (0.5, 0.38), (0.73, 0.56)):
        rect(d, cx - 0.065, top, cx + 0.065, 0.72, r=0.015)
        flame(d, cx, top - 0.03, 0.17, 0.1)
    rect(d, 0.47, 0.46, 0.53, 0.62, fill=0, r=0.02)


def icon_oil_lamp(d):
    d.arc([P(0.36, 0.06), P(0.64, 0.3)], 180, 360, fill=255, width=int(0.04 * S))
    poly(d, [(0.34, 0.22), (0.66, 0.22), (0.6, 0.3), (0.4, 0.3)])
    ellipse(d, 0.5, 0.52, 0.2, 0.23)
    rect(d, 0.36, 0.68, 0.64, 0.76, r=0.02)
    poly(d, [(0.3, 0.76), (0.7, 0.76), (0.62, 0.9), (0.38, 0.9)])
    flame(d, 0.5, 0.64, 0.24, 0.13, fill=0)


def icon_street_lamp(d):
    rect(d, 0.465, 0.4, 0.535, 0.88)
    poly(d, [(0.36, 0.88), (0.64, 0.88), (0.6, 0.94), (0.4, 0.94)])
    rect(d, 0.43, 0.56, 0.57, 0.6)
    poly(d, [(0.37, 0.18), (0.63, 0.18), (0.58, 0.4), (0.42, 0.4)])
    poly(d, [(0.3, 0.18), (0.7, 0.18), (0.5, 0.06)])
    ellipse(d, 0.5, 0.05, 0.03, 0.03)
    poly(d, [(0.42, 0.22), (0.58, 0.22), (0.555, 0.36), (0.445, 0.36)], fill=0)
    flame(d, 0.5, 0.35, 0.12, 0.07)


def icon_lantern_row(d):
    pts = [(0.04 + 0.92 * t / 20, 0.16 + 0.16 * math.sin(math.pi * t / 20)) for t in range(21)]
    line(d, pts, 0.03)
    for t, big in ((0.2, 0.0), (0.5, 0.02), (0.8, 0.0)):
        x = 0.04 + 0.92 * t
        y = 0.16 + 0.16 * math.sin(math.pi * t)
        line(d, [(x, y), (x, y + 0.08)], 0.025)
        rect(d, x - 0.06, y + 0.07, x + 0.06, y + 0.1, r=0.01)
        ellipse(d, x, y + 0.23 + big, 0.12 + big, 0.14 + big)
        rect(d, x - 0.06, y + 0.35 + 2 * big, x + 0.06, y + 0.38 + 2 * big, r=0.01)
        rect(d, x - 0.11 - big, y + 0.225 + big, x + 0.11 + big, y + 0.24 + big, fill=0)


def icon_beacon(d):
    flame(d, 0.5, 0.48, 0.42, 0.34, lean=0.03)
    flame(d, 0.33, 0.48, 0.24, 0.14, lean=-0.03)
    flame(d, 0.67, 0.48, 0.26, 0.15, lean=0.04)
    poly(d, [(0.2, 0.46), (0.8, 0.46), (0.68, 0.62), (0.32, 0.62)])
    rect(d, 0.24, 0.52, 0.76, 0.55, fill=0)
    line(d, [(0.4, 0.6), (0.28, 0.92)], 0.05)
    line(d, [(0.6, 0.6), (0.72, 0.92)], 0.05)
    line(d, [(0.5, 0.6), (0.5, 0.9)], 0.05)
    line(d, [(0.33, 0.78), (0.67, 0.78)], 0.035)


def icon_lighthouse(d):
    poly(d, [(0.38, 0.38), (0.62, 0.38), (0.68, 0.9), (0.32, 0.9)])
    rect(d, 0.24, 0.88, 0.76, 0.95, r=0.015)
    for y in (0.5, 0.7):
        poly(d, [(0.3, y), (0.7, y), (0.7, y + 0.065), (0.3, y + 0.065)], fill=0)
    rect(d, 0.33, 0.33, 0.67, 0.38)
    rect(d, 0.4, 0.2, 0.6, 0.33)
    poly(d, [(0.36, 0.2), (0.64, 0.2), (0.5, 0.1)])
    rect(d, 0.445, 0.23, 0.555, 0.3, fill=0)
    # beams
    poly(d, [(0.62, 0.24), (0.98, 0.12), (0.98, 0.32), (0.62, 0.28)])
    poly(d, [(0.38, 0.24), (0.02, 0.12), (0.02, 0.32), (0.38, 0.28)])
    rect(d, 0.47, 0.8, 0.53, 0.9, fill=0)


def icon_star_kiln(d):
    d.pieslice([P(0.14, 0.42), P(0.86, 1.12)], 180, 360, fill=255)
    rect(d, 0.1, 0.76, 0.9, 0.84, r=0.015)
    d.pieslice([P(0.38, 0.6), P(0.62, 0.84)], 180, 360, fill=0)
    rect(d, 0.38, 0.72, 0.62, 0.76, fill=0)
    line(d, [(0.52, 0.5), (0.7, 0.24)], 0.09)
    poly(d, [(0.64, 0.22), (0.78, 0.3), (0.84, 0.18), (0.72, 0.12)])
    star_shape(d, 0.86, 0.09, 0.09)
    star_shape(d, 0.6, 0.08, 0.05)
    star_shape(d, 0.93, 0.32, 0.045)
    d.arc([P(0.06, 0.5), P(0.94, 0.68)], 200, 340, fill=255, width=int(0.03 * S))


def icon_glow(d):
    ellipse(d, 0.5, 0.5, 0.2, 0.2)
    for i in range(8):
        a = i * math.pi / 4
        r0, r1 = 0.27, 0.42 if i % 2 == 0 else 0.36
        line(d, [(0.5 + r0 * math.cos(a), 0.5 + r0 * math.sin(a)), (0.5 + r1 * math.cos(a), 0.5 + r1 * math.sin(a))],
             0.05)
    flame(d, 0.5, 0.62, 0.22, 0.13, fill=0)


def icon_ember(d):
    poly(d, [(0.22, 0.62), (0.36, 0.42), (0.58, 0.36), (0.78, 0.48), (0.8, 0.68), (0.62, 0.82), (0.34, 0.8)])
    poly(d, [(0.36, 0.42), (0.5, 0.58), (0.58, 0.36)], fill=0)
    poly(d, [(0.5, 0.58), (0.8, 0.68), (0.62, 0.82)], fill=0)
    poly(d, [(0.4, 0.52), (0.48, 0.6), (0.34, 0.74)], fill=0)
    for x, y, r in ((0.3, 0.26, 0.035), (0.55, 0.16, 0.03), (0.74, 0.28, 0.04), (0.44, 0.08, 0.022)):
        star_shape(d, x, y, r * 1.6, inner=0.4)


def icon_dawn(d):
    d.pieslice([P(0.22, 0.34), P(0.78, 0.9)], 180, 360, fill=255)
    for i in range(7):
        a = math.pi + (i + 0.5) * math.pi / 7
        line(d, [(0.5 + 0.34 * math.cos(a), 0.62 + 0.34 * math.sin(a)),
                 (0.5 + 0.46 * math.cos(a), 0.62 + 0.46 * math.sin(a))], 0.045)
    rect(d, 0.06, 0.66, 0.94, 0.71, r=0.02)
    rect(d, 0.2, 0.77, 0.8, 0.81, r=0.02)
    rect(d, 0.34, 0.87, 0.66, 0.91, r=0.02)


def icon_upgrades(d):
    for y in (0.14, 0.42):
        poly(d, [(0.5, y), (0.86, y + 0.3), (0.72, y + 0.3), (0.5, y + 0.12), (0.28, y + 0.3), (0.14, y + 0.3)])
    rect(d, 0.42, 0.72, 0.58, 0.9, r=0.02)


def icon_stats(d):
    rect(d, 0.1, 0.84, 0.9, 0.9, r=0.02)
    for x, top in ((0.2, 0.56), (0.42, 0.36), (0.64, 0.46)):
        rect(d, x, top, x + 0.16, 0.8, r=0.02)
    line(d, [(0.18, 0.4), (0.42, 0.22), (0.6, 0.3), (0.86, 0.1)], 0.04)
    poly(d, [(0.9, 0.06), (0.92, 0.2), (0.78, 0.12)])


def icon_settings(d):
    n = 8
    pts = []
    for i in range(n * 4):
        a = i * 2 * math.pi / (n * 4)
        r = 0.4 if (i % 4) in (1, 2) else 0.31
        pts.append((0.5 + r * math.cos(a + 0.2), 0.5 + r * math.sin(a + 0.2)))
    poly(d, pts)
    ellipse(d, 0.5, 0.5, 0.13, 0.13, fill=0)


def icon_strike(d):
    line(d, [(0.2, 0.86), (0.62, 0.38)], 0.07)
    ellipse(d, 0.66, 0.34, 0.08, 0.09)
    flame(d, 0.68, 0.3, 0.3, 0.2, lean=0.05)
    for x, y, r in ((0.84, 0.5, 0.04), (0.88, 0.32, 0.03), (0.42, 0.22, 0.035)):
        star_shape(d, x, y, r * 1.6, inner=0.35)


def icon_lock(d):
    d.arc([P(0.3, 0.14), P(0.7, 0.6)], 180, 360, fill=255, width=int(0.08 * S))
    rect(d, 0.3, 0.36, 0.38, 0.48)
    rect(d, 0.62, 0.36, 0.7, 0.48)
    rect(d, 0.22, 0.44, 0.78, 0.88, r=0.05)
    ellipse(d, 0.5, 0.6, 0.06, 0.06, fill=0)
    rect(d, 0.48, 0.6, 0.52, 0.75, fill=0)


def icon_moon(d):
    ellipse(d, 0.48, 0.52, 0.34, 0.34)
    ellipse(d, 0.64, 0.42, 0.3, 0.3, fill=0)
    star_shape(d, 0.78, 0.2, 0.07)
    star_shape(d, 0.86, 0.6, 0.045)


ICONS = {
    "match_pot": (icon_match_pot, AMBER),
    "candle_shelf": (icon_candle_shelf, AMBER),
    "oil_lamp": (icon_oil_lamp, AMBER),
    "street_lamp": (icon_street_lamp, AMBER),
    "lantern_row": (icon_lantern_row, AMBER),
    "beacon": (icon_beacon, AMBER),
    "lighthouse": (icon_lighthouse, AMBER),
    "star_kiln": (icon_star_kiln, AMBER),
    "glow": (icon_glow, AMBER),
    "ember": (icon_ember, EMBER),
    "dawn": (icon_dawn, DAWN),
    "upgrades": (icon_upgrades, AMBER),
    "stats": (icon_stats, AMBER),
    "settings": (icon_settings, AMBER),
    "strike": (icon_strike, AMBER),
    "lock": (icon_lock, DIM),
    "moon": (icon_moon, AMBER),
}

# --------------------------------------------------------------------------
# compositing
# --------------------------------------------------------------------------


def gradient(size, top, bottom):
    w, h = size
    g = Image.new("RGB", (1, h))
    for y in range(h):
        t = y / max(1, h - 1)
        g.putpixel((0, y), tuple(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3)))
    return g.resize((w, h))


def render(draw_fn, colors, glow=True):
    pad = int(S * 0.08)
    mask = Image.new("L", (S, S), 0)
    draw_fn(ImageDraw.Draw(mask))
    # leave a margin for the glow: shrink the drawing into the middle of the canvas
    big = Image.new("L", (S + 2 * pad, S + 2 * pad), 0)
    big.paste(mask, (pad, pad))
    mask = big.resize((S, S), Image.LANCZOS)
    fill = gradient((S, S), *colors)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    if glow:
        halo = mask.filter(ImageFilter.GaussianBlur(S * 0.03))
        halo = halo.point(lambda v: int(v * 0.55))
        out = Image.composite(Image.new("RGBA", (S, S), colors[1] + (255,)), out, halo)
        out.putalpha(halo)
    # a thin dark edge keeps the shape readable on light backgrounds
    edge = mask.filter(ImageFilter.MaxFilter(9))
    dark = Image.new("RGBA", (S, S), (40, 20, 8, 150))
    out = Image.alpha_composite(out, Image.composite(dark, Image.new("RGBA", (S, S), (0, 0, 0, 0)), edge))
    body = fill.convert("RGBA")
    body.putalpha(mask)
    out = Image.alpha_composite(out, body)
    return out.resize((OUT, OUT), Image.LANCZOS)


def wordmark(path):
    """LAMPLIT in Inter SemiBold, letter-spaced, amber gradient with a glow; the I carries
    a little flame."""
    text = "LAMPLIT"
    size = 220
    font = ImageFont.truetype(FONT, size)
    spacing = 34
    widths = [font.getbbox(c)[2] - font.getbbox(c)[0] for c in text]
    W = sum(widths) + spacing * (len(text) - 1) + 160
    H = 360
    mask = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(mask)
    x = 80
    base = 300
    flame_x = None
    for c, w in zip(text, widths):
        bb = font.getbbox(c)
        d.text((x - bb[0], base), c, font=font, fill=255, anchor="ls")
        if c == "I":
            flame_x = x + w / 2
        x += w + spacing
    # flame above the I
    top = base + font.getbbox("I", anchor="ls")[1]
    fd = ImageDraw.Draw(mask)
    fh, fw = 95, 52
    pts = []
    for i in range(41):
        t = i / 40 * 2 * math.pi
        y = -math.cos(t)
        k = (1 + y) / 2
        xx = math.sin(t) * fw / 2 * (1 - k) ** 0.7 * (1 + 0.9 * k)
        yy = (top - 14) - fh * 0.32 * (1 + y) if y < 0 else (top - 14) - fh * 0.32 - fh * 0.68 * y
        pts.append((flame_x + xx + 8 * k * k, yy))
    fd.polygon(pts, fill=255)
    fill = gradient((W, H), (255, 232, 170), (236, 128, 36))
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    halo = mask.filter(ImageFilter.GaussianBlur(18)).point(lambda v: int(v * 0.6))
    glowc = Image.new("RGBA", (W, H), (255, 150, 50, 255))
    glowc.putalpha(halo)
    out = Image.alpha_composite(out, glowc)
    body = fill.convert("RGBA")
    body.putalpha(mask)
    out = Image.alpha_composite(out, body)
    bbox = out.getbbox()
    out = out.crop((max(0, bbox[0] - 8), max(0, bbox[1] - 8), min(W, bbox[2] + 8), min(H, bbox[3] + 8)))
    out = out.resize((out.width // 2, out.height // 2), Image.LANCZOS)
    out.save(path, optimize=True)
    return out


def panel_frame(path):
    """9-slice panel frame, 96 x 96 drawn at 4x, slice 32 px: a deep navy fill with a soft
    top light, a double amber border and small diamond studs in the corners. Use it white-
    tinted (the image carries its own colours)."""
    k = 4
    N = 96 * k
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    r = 22 * k
    # fill: navy, a little lighter at the top
    fillmask = Image.new("L", (N, N), 0)
    ImageDraw.Draw(fillmask).rounded_rectangle([2 * k, 2 * k, N - 2 * k, N - 2 * k], radius=r, fill=255)
    grad = gradient((N, N), (16, 24, 44), (8, 12, 24)).convert("RGBA")
    grad.putalpha(fillmask.point(lambda v: int(v * 0.93)))
    img = Image.alpha_composite(img, grad)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([2 * k, 2 * k, N - 2 * k, N - 2 * k], radius=r, outline=(255, 190, 110, 120), width=int(1.5 * k))
    d.rounded_rectangle([7 * k, 7 * k, N - 7 * k, N - 7 * k], radius=r - 5 * k, outline=(255, 190, 110, 38),
                        width=k)
    # corner studs
    for cx, cy in ((10, 10), (86, 10), (10, 86), (86, 86)):
        cx, cy = cx * k, cy * k
        s = 4 * k
        d.polygon([(cx, cy - s), (cx + s, cy), (cx, cy + s), (cx - s, cy)], fill=(255, 196, 110, 200))
    img = img.resize((96, 96), Image.LANCZOS)
    img.save(path, optimize=True)


def row_frame(path):
    """9-slice for list rows: 48 x 48, slice 16, translucent navy with a faint warm top edge."""
    k = 4
    N = 48 * k
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    mask = Image.new("L", (N, N), 0)
    ImageDraw.Draw(mask).rounded_rectangle([k, k, N - k, N - k], radius=12 * k, fill=255)
    grad = gradient((N, N), (26, 38, 64), (14, 22, 40)).convert("RGBA")
    grad.putalpha(mask.point(lambda v: int(v * 0.88)))
    img = Image.alpha_composite(img, grad)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([k, k, N - k, N - k], radius=12 * k, outline=(255, 200, 130, 34), width=k)
    d.arc([k, k, 24 * k, 24 * k], 180, 270, fill=(255, 210, 150, 70), width=k)
    d.arc([N - 24 * k, k, N - k, 24 * k], 270, 360, fill=(255, 210, 150, 70), width=k)
    d.line([12 * k, k + k // 2, N - 12 * k, k + k // 2], fill=(255, 210, 150, 70), width=k)
    img = img.resize((48, 48), Image.LANCZOS)
    img.save(path, optimize=True)


def panel_glass(path):
    """9-slice for the side panel over the harbour: like panel_frame (96 x 96, slice 32) but
    thinner, so the lit harbour shows through its edge: smoky navy at 78 %, one amber line
    and the corner studs. White-tinted like panel_frame."""
    k = 4
    N = 96 * k
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    r = 22 * k
    fillmask = Image.new("L", (N, N), 0)
    ImageDraw.Draw(fillmask).rounded_rectangle([2 * k, 2 * k, N - 2 * k, N - 2 * k], radius=r, fill=255)
    grad = gradient((N, N), (14, 20, 38), (6, 9, 20)).convert("RGBA")
    grad.putalpha(fillmask.point(lambda v: int(v * 0.78)))
    img = Image.alpha_composite(img, grad)
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([2 * k, 2 * k, N - 2 * k, N - 2 * k], radius=r, outline=(255, 190, 110, 105), width=int(1.5 * k))
    for cx, cy in ((10, 10), (86, 10), (10, 86), (86, 86)):
        cx, cy = cx * k, cy * k
        s = 4 * k
        d.polygon([(cx, cy - s), (cx + s, cy), (cx, cy + s), (cx - s, cy)], fill=(255, 196, 110, 180))
    img = img.resize((96, 96), Image.LANCZOS)
    img.save(path, optimize=True)


def shade(path, direction):
    """A smooth night-blue fade for legibility at the edges of the harbour: 'top' is dark at
    the top and clear at the bottom, 'bottom' the other way round. 8 x 256, stretched by the UI."""
    w, h = 8, 256
    img = Image.new("RGBA", (w, h))
    px = img.load()
    for y in range(h):
        t = y / (h - 1)
        if direction == "bottom":
            t = 1.0 - t
        a = (1.0 - t) ** 2.2 * 0.82  # eased, so the fade has no visible edge
        for x in range(w):
            px[x, y] = (3, 6, 14, int(round(a * 255)))
    img.save(path, optimize=True)


def contact_sheet(outdir, names, path):
    cell = 150
    cols = 6
    rows = (len(names) + cols - 1) // cols + 2
    sheet = Image.new("RGBA", (cols * cell, rows * cell), (12, 18, 32, 255))
    d = ImageDraw.Draw(sheet)
    font = ImageFont.truetype(FONT, 14)
    for i, n in enumerate(names):
        im = Image.open(os.path.join(outdir, f"icon_{n}.png"))
        x, y = (i % cols) * cell, (i // cols) * cell
        sheet.alpha_composite(im, (x + (cell - OUT) // 2, y + 4))
        d.text((x + cell / 2, y + cell - 12), n, font=font, fill=(200, 200, 210), anchor="ms")
    y = ((len(names) + cols - 1) // cols) * cell + 10
    wm = Image.open(os.path.join(outdir, "logo.png"))
    sheet.alpha_composite(wm, (10, y))
    fr2 = Image.open(os.path.join(outdir, "row_frame.png"))
    sheet.alpha_composite(Image.open(os.path.join(outdir, "panel_frame.png")), (cols * cell - 220, y + 20))
    sheet.alpha_composite(fr2, (cols * cell - 100, y + 40))
    sheet.save(path)


def main(argv):
    outdir = argv[0] if argv and not argv[0].startswith("--") else os.path.join(HERE, "..", "assets", "ui")
    os.makedirs(outdir, exist_ok=True)
    for name, (fn, colors) in ICONS.items():
        render(fn, colors).save(os.path.join(outdir, f"icon_{name}.png"), optimize=True)
    wordmark(os.path.join(outdir, "logo.png"))
    panel_frame(os.path.join(outdir, "panel_frame.png"))
    row_frame(os.path.join(outdir, "row_frame.png"))
    panel_glass(os.path.join(outdir, "panel_glass.png"))
    shade(os.path.join(outdir, "shade_top.png"), "top")
    shade(os.path.join(outdir, "shade_bottom.png"), "bottom")
    total = sum(os.path.getsize(os.path.join(outdir, f)) for f in os.listdir(outdir))
    print(f"wrote {len(ICONS)} icons, logo, frames to {outdir} ({total / 1024:.0f} KB)")
    if "--sheet" in argv:
        contact_sheet(outdir, list(ICONS), argv[argv.index("--sheet") + 1])


if __name__ == "__main__":
    main(sys.argv[1:])
