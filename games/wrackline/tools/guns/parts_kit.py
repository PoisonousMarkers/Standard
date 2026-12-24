"""Shared pieces for the 45 gun attachments, style C. Own origin (0, 0, 0) = the slot on the gun, the bore of a barrel part runs
along y at z = 0, front is negative y. Metres, the game's own sizes."""
import math

import bmesh

import kit
import real as R
from real import *  # noqa: F401,F403
import style_c
from style_c import _slot, bit, hull, led, pod, screws, slab  # noqa: F401
from mathutils import Matrix, Vector

from guns_c import side, inset, pins, cassette, ring, V  # noqa: F401

# bare titanium, only on tier 3: lighter and warmer than the gun's own metal
R.LIB["titan"] = dict(col="#A79F92", rough=.34, metal=1, dust=.2, streak=.15, grain=.0016, bump=.03, rv=.16)
R.LIB["bore"] = dict(col="#0B0C0D", rough=.75, dust=.15, rv=.1)
TAU = 2 * math.pi
# plain machined steel, only on tier 1
R.LIB["bare"] = dict(col="#7D8082", rough=.42, metal=.95, wear=.35, under="#A5A7A8", dust=.12, streak=.12, grain=.0012, bump=.05, rv=.18)
METAL = {1: "bare", 2: "graphite", 3: "titan"}          # what the bare hardware of a tier is made of


def turned(pts, m, z=0.0, x=0.0, cuts=(), bevel=.0012, seg=64, bore=0, deep=.05, turn=0.0):
    """Turned piece along the bore: pts are (y, radius) from the back (y large) to the front. bore: radius of a hole drilled in from the front."""
    y0 = pts[0][0]
    d = kit.lathe([(r, y0 - y) for y, r in pts], (x, y0, z), (0, -1, 0), m, seg=seg)
    if turn:                                            # an eight-sided body needs its flats left, right, up and down
        d.data.transform(Matrix.Translation((x, 0, z)) @ Matrix.Rotation(turn, 4, "Y") @ Matrix.Translation((-x, 0, -z)))
    cs = list(cuts)
    if bore:
        y1 = min(y for y, _ in pts)
        cs.append(kit.rod((x, y1 + deep, z), (x, y1 - .02, z), bore, m, seg=36))
    return cut(d, *cs, bevel=bevel) if cs else finish(d, bevel)


def around(n, y0, y1, r, w, d, start=0.0, m="graphite", z=0.0, twist=0.0):
    """n cutters spread round the bore from y0 to y1, w wide, reaching d below radius r."""
    out = []
    for k in range(n):
        a = start + TAU * k / n
        u = V(math.cos(a), 0, math.sin(a))
        t = V(-math.sin(a), 0, math.cos(a)) * twist
        c = u * (r + .01) + V(0, 0, z)
        out.append(kit.beam(c + V(0, y0, 0) - t, c + V(0, y1, 0) + t, (w, .02 + 2 * d), (w, .02 + 2 * d), m, up=u, bevel=0))
    return out


def capsule(p, q, u, w, up, down, m="graphite"):
    """One clean cutter with round ends from p to q (centres of the ends), w wide, reaching `up` along u and `down` against it."""
    p, q, u = Vector(p), Vector(q), Vector(u).normalized()
    d = (q - p).normalized()
    t = d.cross(u)
    ring_ = [c + (d * math.cos(a) + t * math.sin(a)) * w / 2 for c, a0 in ((p, math.pi / 2), (q, -math.pi / 2)) for a in [a0 + math.pi * i / 10 for i in range(11)]]
    bm = bmesh.new()
    lo, hi = [bm.verts.new(v - u * down) for v in ring_], [bm.verts.new(v + u * up) for v in ring_]
    bm.faces.new(lo)
    bm.faces.new(hi)
    n = len(lo)
    for i in range(n):
        bm.faces.new((lo[i], lo[(i + 1) % n], hi[(i + 1) % n], hi[i]))
    return kit._finish(bm, m)


def slots(n, y0, y1, r, w, d, start=0.0, m="graphite"):
    """As around(), with round ends (a milled slot). y0, y1: outer ends of the slot."""
    out = []
    for k in range(n):
        a = start + TAU * k / n
        u = V(math.cos(a), 0, math.sin(a))
        out.append(capsule(V(0, y0 - w / 2, 0) + u * r, V(0, y1 + w / 2, 0) + u * r, u, w, .01, d, m))
    return out


def knurl(y0, y1, r, m="anodized", n=40, z=0.0):
    """Grip ring with straight knurling."""
    turned([(y0, r - .0015), (y0 - .0015, r), (y1 + .0015, r), (y1, r - .0015)], m, z=z, cuts=around(n, y0 + .01, y1 - .01, r, r * 2.4 / n, .0009, z=z, m=m), bevel=0)


def bands(tier, y, r, step=.0075, w=.0034, z=0.0):
    """Tier count as bright raised bands round a barrel part; the first is at y, the next ones further forward."""
    for k in range(tier):
        turned([(y - k * step + w / 2, r - .002), (y - k * step + w / 2, r + .0009), (y - k * step - w / 2, r + .0009), (y - k * step - w / 2, r - .002)], "steel", z=z, bevel=.0005)


def bars(tier, x, y, z, step=(0, -.0075), size=(.0034, .013)):
    """Tier count as raised bars on both flat sides, pale on the bare tier 1, black on the white shells (at +-x). The first at (y, z), next ones at step; size (along y, along z)."""
    for k in range(tier):
        for s in (-1, 1):
            box((.0026, size[0], size[1]), (s * x, y + step[0] * 0 + k * step[1], z + k * step[0]), "shell" if tier == 1 else "anodized", bevel=.0006)


def seat21(front=0.0, back=.050, m="gunmetal"):
    """Halyard barrel seat: 21 mm radius plug that goes into the gun, with a lead-in, three locking lugs behind and two sealing grooves."""
    turned([(back, .0185), (back - .003, .021), (.030, .021), (.030, .0195), (.026, .0195), (.026, .021), (.014, .021), (.014, .0195), (.010, .0195), (.010, .021), (front, .021)], m,
           cuts=[kit.rod((0, back + .01, 0), (0, back - .022, 0), .0088, m, seg=36), kit.rod((0, back + .001, 0), (0, back - .006, 0), .0088, m, r2=.0140 - .0052, seg=36)] + around(3, back + .01, .0315, .021, .0185, .0026, math.pi / 6, m=m))
    disc((0, back - .0215, 0), (0, 1, 0), .0090, .001, "bore", bevel=0)


def since(n, fn):
    """Moves what was drawn after the first n pieces: fn changes a point in place."""
    for o in kit.S.parts[kit.S.current]["objs"][n:]:
        for v in o.data.vertices:
            fn(v.co)
        o.data.update()


def drawn():
    return len(kit.S.parts[kit.S.current]["objs"])


def slimmer(n, k, y0, y1):
    """Makes what was drawn after the first n pieces thinner about the bore: from as thick as it was at y0 to k times that at y1 and ahead of it."""
    def thin(p):
        t = max(0.0, min(1.0, (y0 - p.y) / (y0 - y1)))
        f = 1 + (k - 1) * t
        p.x, p.z = p.x * f, p.z * f
    since(n, thin)
