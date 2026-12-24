"""The look all containers share with the guns and robots: chamfered hulls, pale plates bolted over a dark frame, recessed pulls, slots, small signs.

Darker and dirtier than the robots, whose white is theirs alone.
"""
from PIL import Image, ImageDraw

from box import *

GRAPHITE = plastic("graphite", "#1B1D1E", rough=.58, wear=.45, dirt=.6, fade=.3)       # frames and tubs
FRAME = paint("frame", "#222527", rough=.5, wear=.55, rust=.25, dirt=.6, fade=.3, primer="#4B4D4C", patches=.1)   # the same in metal
LINER = plastic("liner", "#34383A", rough=.8, wear=.25, dirt=.5, fade=0)               # inside


def armour(name, col, **kw):
    """The paint of the outer plates: chips down to a grey metal, little rust."""
    return paint(name, col, **{**dict(rough=.5, wear=.6, rust=.22, dirt=.65, fade=.35, primer="#55585A", patches=.12), **kw})


TURN = {"-y": Matrix(), "+y": Matrix.Rotation(math.pi, 4, "Z"), "+x": Matrix.Rotation(math.pi / 2, 4, "Z"), "-x": Matrix.Rotation(-math.pi / 2, 4, "Z"),
        "+z": Matrix.Rotation(-math.pi / 2, 4, "X")}


def octagon(w, d, c):
    """Corners of a rectangle with its corners cut off by c."""
    w, d = w / 2, d / 2
    return [(w - c, -d), (w, -d + c), (w, d - c), (w - c, d), (-w + c, d), (-w, d - c), (-w, -d + c), (-w + c, -d)]


def hull(rings, material, at=(0, 0, 0), bevel=.004, seg=2, face="+z"):
    """A skin through rings of (width, depth, chamfer, height): up the outside, over the rim, down the inside. Closed at both ends.

    face "-y": lies on its back, so that width is x, depth is z and height comes towards the viewer: a door or a wall box.
    """
    bm = bmesh.new()
    loops = [[bm.verts.new((x, y, z)) for x, y in octagon(w, d, max(c, .0005))] for w, d, c, z in rings]
    bm.faces.new(loops[0][::-1])
    bm.faces.new(loops[-1])
    for a, b in zip(loops, loops[1:]):
        for i in range(8):
            j = (i + 1) % 8
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = kit._finish(bm, material)
    ob.data.transform(Matrix.Translation(at) @ (Matrix.Rotation(math.pi / 2, 4, "X") if face == "-y" else Matrix()))
    return finish(ob, bevel, seg=seg) if bevel else ob


def panel(outline, t, at, material, normal="-y", bevel=.004, holes=()):
    """A plate of any outline in its own (u, v), u to the right of whoever looks at it. holes: outlines cut through it."""
    ob = kit.prism(outline, t, material, axis="y", bevel=0)
    cuts = [kit.prism(h, t * 4, material, axis="y", bevel=0) for h in holes]
    if cuts:
        cut(ob, *cuts, bevel=0)
    ob.data.transform(Matrix.Translation(at) @ TURN[normal])
    return finish(ob, bevel, seg=2)


def outline(w, h, tl=.03, tr=.03, br=.03, bl=.03):
    """A plate with each corner cut as wanted. Unequal cuts give the family its lopsided plates."""
    w, h = w / 2, h / 2
    p = [(-w + bl, -h), (w - br, -h), (w, -h + br), (w, h - tr), (w - tr, h), (-w + tl, h), (-w, h - tl), (-w, -h + bl)]
    return [q for i, q in enumerate(p) if (Vector(q) - Vector(p[i - 1])).length > 1e-5]


def slot(u, v, w, h, lean=0.0):
    """The outline of a hole with cut corners; lean: how far its top is pushed to the right."""
    c = min(w, h) * .28
    return [(x + u + lean * (y / h), y + v) for x, y in outline(w, h, c, c, c, c)]


def bolts(places, at, normal="-y", r=.0065, material="zinc", stains=None):
    """Small countersunk bolts at (u, v) on a face."""
    m = Matrix.Translation(at) @ TURN[normal]
    n = TURN[normal].to_3x3() @ V(0, -1, 0)
    for u, v in places:
        p = m @ V(u, 0, v)
        disc(p + n * .0004, n, r * 1.5, .0016, "slot", seg=16, bevel=0)
        bolt(p + n * .0010, n, r, material, stains)


def pull(at, w=.15, h=.06, depth=.028, material=GRAPHITE, normal="-y", bar="steel"):
    """A recessed pull: a dark cup in a frame with a bar across that a hand goes behind. `at`: on the face, the middle of it."""
    m = Matrix.Translation(at) @ TURN[normal]
    ob = hull([(w + .022, h + .022, .018, -.002), (w + .022, h + .022, .018, .005), (w, h, .013, .005), (w * .94, h * .86, .010, .0015 - depth)], material, bevel=.0015, face="-y")
    bar_ = kit.box((w * .99, .010, .014), (0, -.001, h * .16), bar, bevel=.003)
    for o in (ob, bar_):
        o.data.transform(m)


def tie(at, normal="-y"):
    """An eye to lash things down with, on a small foot."""
    m = Matrix.Translation(at) @ TURN[normal]
    foot = kit.box((.045, .006, .028), (0, -.003, 0), "zinc", bevel=.002)
    foot.data.transform(m)
    torus(m @ V(0, -.012, -.006), TURN[normal].to_3x3() @ V(1, 0, 0), .012, .0035, "zinc", seg=18, rseg=8)


def _new(w, h): return (im := Image.new("L", (w, h), 0)), ImageDraw.Draw(im)


def chevrons(n=3, w=384, h=128):
    """This way: a row of slanted strokes."""
    im, d = _new(w, h)
    p = w / n
    for i in range(n):
        x = i * p + 6
        d.polygon([(x, 6), (x + p * .42, 6), (x + p * .80, h / 2), (x + p * .42, h - 6), (x, h - 6), (x + p * .38, h / 2)], fill=255)
    return im


def register(seed=1, w=512, h=160):
    """A maker's block: a square of dots, a frame and strokes. Nothing to read."""
    r = random.Random(seed)
    im, d = _new(w, h)
    k = (h - 16) // 9
    for i in range(9):
        for j in range(9):
            if r.random() < .5 or i in (0, 8) and j % 2 or j == 0:
                d.rectangle([8 + i * k, 8 + j * k, 8 + i * k + k - 2, 8 + j * k + k - 2], fill=255)
    x = 8 + 10 * k
    d.rectangle([x, 8, w - 10, 26], fill=255)
    for row in range(3):
        d.rectangle([x, 48 + row * 34, x + r.randint(120, w - x - 20), 60 + row * 34], fill=255)
    return im
