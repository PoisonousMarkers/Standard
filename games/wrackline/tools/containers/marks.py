"""Pictures for painted marks. No words and no numbers: only the signs everybody knows from crates and cases."""
import math

from PIL import Image, ImageDraw


def _new(w, h): return (im := Image.new("L", (w, h), 0)), ImageDraw.Draw(im)


def arrows():
    """This side up."""
    im, d = _new(256, 256)
    for x in (70, 186):
        d.polygon([(x - 44, 104), (x, 26), (x + 44, 104)], fill=255)
        d.rectangle([x - 15, 104, x + 15, 196], fill=255)
    d.rectangle([20, 214, 236, 234], fill=255)
    return im


def glass():
    """Fragile."""
    im, d = _new(256, 256)
    d.polygon([(74, 22), (182, 22), (174, 96), (150, 128), (106, 128), (82, 96)], fill=255)
    d.rectangle([120, 126, 136, 208], fill=255)
    d.rectangle([84, 208, 172, 230], fill=255)
    d.line([(128, 22), (114, 58), (138, 78), (124, 112)], fill=0, width=9)
    return im


def umbrella():
    """Keep dry."""
    im, d = _new(256, 256)
    d.pieslice([34, 40, 222, 228], 180, 360, fill=255)
    for x in (66, 128, 190):
        d.ellipse([x - 32, 118, x + 32, 150], fill=0)
    d.rectangle([122, 100, 134, 208], fill=255)
    d.arc([96, 186, 134, 226], 0, 180, fill=255, width=12)
    for x in (60, 100, 156, 196):
        d.line([(x, 12), (x - 8, 34)], fill=255, width=8)
    return im


def bars(seed=3, w=512, h=128):
    """A row of stripes like those a reader takes."""
    import random
    r = random.Random(seed)
    im, d = _new(w, h)
    x = 6
    while x < w - 12:
        k = r.choice((3, 3, 6, 9, 14))
        d.rectangle([x, 4, x + k, h - 5], fill=255)
        x += k + r.choice((4, 6, 10))
    return im


def band(w=64, h=64): return Image.new("L", (w, h), 255)


def hazard(w=512, h=96, pitch=64):
    im, d = _new(w, h)
    for x in range(-h, w + h, pitch * 2):
        d.polygon([(x, h), (x + pitch, h), (x + pitch + h, 0), (x + h, 0)], fill=255)
    return im


def cross():
    im, d = _new(256, 256)
    d.rectangle([96, 24, 160, 232], fill=255)
    d.rectangle([24, 96, 232, 160], fill=255)
    return im


def bolt():
    """Mind the voltage: a triangle and a flash."""
    im, d = _new(256, 256)
    d.polygon([(128, 14), (246, 224), (10, 224)], fill=255)
    d.polygon([(128, 52), (212, 204), (44, 204)], fill=0)
    d.polygon([(136, 82), (102, 146), (126, 146), (116, 194), (156, 128), (130, 128), (146, 82)], fill=255)
    return im


def ring():
    im, d = _new(256, 256)
    d.ellipse([18, 18, 238, 238], outline=255, width=22)
    a = math.radians(40)
    d.line([(128 - 100 * math.cos(a), 128 - 100 * math.sin(a)), (128 + 100 * math.cos(a), 128 + 100 * math.sin(a))], fill=255, width=20)
    return im
