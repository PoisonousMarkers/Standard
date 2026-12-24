"""Scupper stocks. Origin = the stock slot, .441 behind the gun's middle: the gun's rear face is at y -.179, the block a stock slides
on fills x +-.015, y -.182..-.132, z .026...074."""
from parts_kit import *  # noqa: F401,F403
from parts_kit import _slot
from guns_c import gap

FACE = -.1785                                       # front end of a stock, against the rear face of the gun
TENON = ((0, -.150, .050), (.0332, .060, .0512))    # room for the gun's block (centre, size), open to the front


# ------------------------------------------------------------------------------------------------ helpers
def coil(y0, y1, z, R, r, turns, m="steel", x=0.0, per=26, seg=10):
    """Compression spring along y with closed, flat-lying ends."""
    n = int(turns * per)
    L = abs(y0 - y1)
    sg = 1 if y1 > y0 else -1
    bm = bmesh.new()
    rings, pts = [], []
    for i in range(n + 1):
        t = i / n * turns                           # turns from the start; the first and last one lie flat
        a = t * TAU
        e = 2.1 * r
        free = (L - 2 * r - 2 * e) / (turns - 2)
        h = r + (t * e if t < 1 else e + (t - 1) * free if t < turns - 1 else e + (turns - 2) * free + (t - turns + 1) * e)
        pts.append(V(x + math.cos(a) * R, y0 + sg * h, z + math.sin(a) * R))
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, n)] - pts[max(i - 1, 0)]).normalized()
        u = (V(x, p.y, z) - p).normalized()
        w = d.cross(u).normalized()
        u = w.cross(d)
        rings.append([bm.verts.new(p + (u * math.cos(b) + w * math.sin(b)) * r) for b in (TAU * k / seg for k in range(seg))])
    for a, b in zip(rings, rings[1:]):
        for k in range(seg):
            bm.faces.new((a[k], a[(k + 1) % seg], b[(k + 1) % seg], b[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    return kit._finish(bm, m, angle=60)


def rrect(w, z0, z1, r, n=6):
    """Rounded rectangle seen from the back: (x, z) points."""
    out = []
    for cx, cz, a0 in ((w - r, z1 - r, 0), (-w + r, z1 - r, 90), (-w + r, z0 + r, 180), (w - r, z0 + r, 270)):
        out += [(cx + r * math.cos(math.radians(a0 + 90 * i / n)), cz + r * math.sin(math.radians(a0 + 90 * i / n))) for i in range(n + 1)]
    return out


def plate(levels, z0, z1, m, r=.012, cuts=(), bevel=.0010):
    """Upright slab with rounded corners through levels (y, half width, inset of top and bottom)."""
    ob = hull([[(x, y, z) for x, z in rrect(w, z0 + d, z1 - d, max(.002, r - d))] for y, w, d in levels], m, bevel=0)
    return cut(ob, *cuts, bevel=bevel) if cuts else finish(ob, bevel)


def tri(pts, r, w=.3, m="graphite", at=0.0):
    """Cutter through x with rounded corners of radius r: pts are (y, z)."""
    out, n = [], len(pts)
    for i in range(n):
        a, b, c = V(*pts[i - 1], 0), V(*pts[i], 0), V(*pts[(i + 1) % n], 0)
        u, v = (a - b).normalized(), (c - b).normalized()
        h = math.acos(max(-1, min(1, u.dot(v)))) / 2
        q = b + (u + v).normalized() * r / math.sin(h)
        p0, p1 = b + u * r / math.tan(h), b + v * r / math.tan(h)
        a0, a1 = math.atan2((p0 - q).y, (p0 - q).x), math.atan2((p1 - q).y, (p1 - q).x)
        d = (a1 - a0 + math.pi) % TAU - math.pi
        out += [(q.x + r * math.cos(a0 + d * k / 5), q.y + r * math.sin(a0 + d * k / 5)) for k in range(6)]
    return kit.prism(out, w, m, at=at, bevel=0)


def tenon(m):
    (c, s) = TENON
    return kit.box(s, c, m, bevel=0)


def mouthpiece(w, h, z=.0500):
    """The open front of a stock: a dark guide lines the hole for the gun's block, a frame with its screws and a rubber lip seal it, a locking pin crosses at the bottom."""
    hx, hz, d = .0154, .0244, .0544                     # half the clear hole, its depth
    for s in (-1, 1):
        box((.0012, d, hz * 2 + .0024), (s * (hx + .0006), FACE + d / 2 + .0010, z), "graphite", bevel=0)
        box((hx * 2 + .0024, d, .0012), (0, FACE + d / 2 + .0010, z + s * (hz + .0006)), "graphite", bevel=0)
        for q in (-1, 1):                               # rails the block slides on
            box((.0012, d - .004, .0030), (s * (hx - .0002), FACE + d / 2 + .003, z + q * .0140), "steel", bevel=0)
    f = kit.prism(rrect(w / 2, z - h / 2, z + h / 2, .0045), .0030, "graphite", axis="y", at=FACE + .0011, bevel=0)
    cut(f, kit.box((hx * 2, .05, hz * 2), (0, FACE, z), "graphite", bevel=0), bevel=.0006)
    rod((-.0170, FACE + .0480, z), (.0170, FACE + .0480, z), .0050, "steel", seg=28)


def backplate(tier, z=.0500):
    """For guns whose whole stock comes off: a plate bolted to the back of the receiver, a castle nut and the tube the stock is clamped on.
    The plate reaches 8 mm into the receiver, so it closes on every one of them, flat or bevelled."""
    m = {1: "bare", 2: "graphite", 3: "titan"}[tier]
    c = [capsule((s * .0135, FACE, z + q * .0215 - .0050), (s * .0135, FACE, z + q * .0215 + .0050), (0, 1, 0), .0070, .05, .05, m) for s in (-1, 1) for q in (-1, 1)] if tier == 3 else []
    plate([(FACE - .0080, .0215, 0), (FACE + .0070, .0215, 0), (FACE + .0085, .0200, .0015)], z - .0390, z + .0370, m, .0080, c, .0009)
    for s in (-1, 1):
        for q in (-.0325, .0305):
            screw((s * .0145, FACE + .0083, z + q), (0, 1, 0), .0038, "gunmetal")
    turned([(FACE - .0060, .0150), (FACE - .0130, .0150), (FACE - .0140, .0140)], "steel", z=z, bevel=.0005, bore=.0110, deep=.0040)      # pilot and studs that sit in the receiver
    for s in (-1, 1):
        for q in (-.0325, .0305):
            rod((s * .0145, FACE - .0060, z + q), (s * .0145, FACE - .0140, z + q), .0032, "steel", seg=16)
    turned([(FACE + .0060, .0205), (FACE + .0075, .0220), (FACE + .0150, .0220), (FACE + .0165, .0205)][::-1], "anodized", z=z, cuts=around(8, FACE + .0200, FACE + .0040, .0220, .0062, .0026, m="anodized", z=z), bevel=.0006)
    rod((0, FACE + .0050, z), (0, FACE + .0450, z), .0170, "gunmetal", seg=48)


# ------------------------------------------------------------------------------------------------ heavy
def hollow(ob, y0, y1, zc, h, d):
    """Bend the back of the pad inwards by d in the middle, more towards y1: a shoulder fits in it."""
    for v in ob.data.vertices:
        t = max(0, min(1, (v.co.y - y0) / (y1 - y0)))
        v.co.y -= d * t * max(0, 1 - ((v.co.z - zc) / h) ** 2)


def stock_heavy(tier, tube=False):
    """The gun's back end is a solid block; the wide pad behind it rides on a big spring, so that it gives when the gun kicks.
    tube: on its own back plate and tube, not on the Scupper's block."""
    f = FACE + .0220 if tube else FACE
    hw = METAL[tier]
    yb, yp = -.0880, -.0140                         # rear face of the block, front face of the pad plate
    back = .0192 if tier == 1 else .0312
    skin = "bare" if tier == 1 else "shell"
    # upper block round the gun's tenon, lower block behind the grip
    up = [(f, .0105), (f, .0985), (-.1500, .0940), (yb, .0900), (yb, .0105)] if not tube else [(f, .0105), (f, .0955), (yb, .0900), (yb, .0105)]
    lo = [(f, .0090), (f, -.0340), (-.1560 if not tube else f + .0090, -.0370), (-.1020, -.1040), (yb, -.1080), (yb, .0090)]
    side(skin, up, .0720, [] if tube else [tenon(skin)], ch=.010, deep=.012, bevel=.0030)
    lc = [tri([(-.1470, -.0080), (-.1000, -.0080), (-.1000, -.0850)], .006)] if tier == 3 else [
        kit.box((.0100, .0300, .0034), (q * .0310, -.1100, -.0180 - i * .0100), "graphite", bevel=0) for i in range(3) for q in (-1, 1)] if tier == 2 else []
    side("graphite" if tier < 3 else "titan", lo, .0600, lc, ch=.007, deep=.010, bevel=.0026)
    box((.0480, .0800 if not tube else .0600, .0100), (0, -.1330 if not tube else -.1230, .0098), "graphite", bevel=0)      # key between the two
    g = -.1590 if not tube else -.1455
    pins([(g, .0765), (g, .0285)] + ([(-.1100, .0750), (-.1100, .0285)] if tier == 1 else []), .0360, .0036)
    if tube:
        backplate(tier)
        turned([(f + .0040, .0250), (f - .0025, .0250), (f - .0040, .0235)], "graphite" if tier < 3 else "titan", z=.0500, bevel=.0008)      # clamp ring round the tube
    else:
        mouthpiece(.0500, .0650, .0510)
    pins([(-.1660 if not tube else f + .0100, -.0180)] + ([(-.1010, -.0920)] if tier < 3 else []), .0298, .0038)
    bars(tier, .0362, (-.1480 if not tube else -.1385) if tier > 1 else -.1345, .0520)
    # spring on its guide tube, between a notched ring that sets the tension and a cup on the pad plate
    z = .0500
    rod((0, yb + .004, z), (0, yp - .002, z), .0130, "steel", seg=40)
    turned([(yp + .002, .0290), (yp - .0050, .0290), (yp - .0065, .0275), (yp - .0065, 0)], hw, z=z, bevel=.0008)
    turned([(yb + .0100, 0), (yb + .0100, .0270), (yb + .0088, .0285), (yb + .0020, .0285), (yb + .0008, .0265), (yb - .004, .0265)], "steel" if tier == 3 else "gunmetal", z=z,
           cuts=around(12, yb + .0140, yb + .0050, .0285, .0050, .0028, m="gunmetal", z=z), bevel=.0006)
    coil(yb + .0100, yp - .0065, z, .0220, .0036, 5.4, "steel")
    # rods that keep the pad straight
    for zz in (-.0250, -.0800) if tier > 1 else (-.0500,):
        rod((0, yb - .01, zz), (0, yp + .002, zz), .0085, "steel", seg=36)
        turned([(yb + .0120, .0110), (yb + .0110, .0125), (yb - .004, .0125)], "gunmetal", z=zz, bevel=.0006)
        turned([(yp + .002, .0125), (yp - .0070, .0125), (yp - .0080, .0110)], "gunmetal", z=zz, bevel=.0006)
    # pad plate and ribbed rubber
    pc = []
    if tier == 3:
        for q in (-1, 1):
            pc += [capsule((q * .0355, 0, z0), (q * .0355, 0, z1), (0, 1, 0), .0190, .05, .05, hw) for z0, z1 in ((-.1020, -.0720), (-.0440, -.0140))]
    plate([(yp, .0510, .004), (yp + .0035, .0560, 0), (yp + .0110, .0560, 0), (yp + .0125, .0545, .0015)], -.128, .106, hw, .016, pc)
    if tier > 1:                                    # raised spine that ties the rods to the spring cup
        plate([(yp - .0035, .0165, .0025), (yp - .0015, .0185, 0), (yp + .002, .0185, 0)], -.1020, .0040, hw, .010)
    for q in (-1, 1):
        for zz in ((-.1140, .0920) if tier == 1 else (-.1160, -.0580, -.0005)):
            screw((q * (.0420 if tier < 3 or zz > -.01 or zz < -.1 else .0360), yp + .0002, zz), (0, -1, 0), .0036, "gunmetal")
    y0, nr = yp + .0120, 11
    gr = [kit.box((.2, .0110, .0060), (0, back, -.128 + .234 * (i + 1) / (nr + 1)), "rubber", bevel=0) for i in range(nr)]
    ob = plate([(y0, .0525, .003), (back - .010, .0525, .003), (back - .004, .0500, .0055), (back, .0440, .0115)], -.128, .106, "rubber", .016, gr, .0012)
    hollow(ob, y0 + .004, back, -.011, .117, .0045)
    if tier > 1:
        # side plates: fixed to the pad, they slide along the block on a shoulder bolt
        wing = [(-.1330, .0660), (-.1210, .0790), (yp + .001, .0930), (yp + .001, .0070), (-.1210, .0210), (-.1330, .0340)]
        for s in (-1, 1):
            cw = [_slot(-.1215, .0500, -.1070, .0500, .0092, w=.1, m="shell")]
            if tier == 2:
                cw.append(_slot(-.0750, .0500, -.0400, .0500, .0400, w=.1, m="shell"))
            else:
                cw += [tri([(-.0890, .0330), (-.0890, .0670), (-.0290, .0830)], .0035), tri([(-.0215, .0790), (-.0215, .0165), (-.0800, .0300)], .0035)]
            side("shell", wing, .0080, cw, ch=.0025, deep=.0025, bevel=.0010, at=s * .0430)
            disc((s * .0400, -.1215, .0500), (s, 0, 0), .0043, .0120, "steel", seg=28, bevel=0)
            disc((s * .0480, -.1215, .0500), (s, 0, 0), .0072, .0026, "gunmetal", seg=32, bevel=.0008)
            screw((s * .0490, -.1215, .0500), (s, 0, 0), .0036, "gunmetal")
            box((.0110, .0070, .0780), (s * .0500, yp - .0020, .0500), hw, bevel=.0012)
            for zz in (.0200, .0800):
                screw((s * .0505, yp - .0054, zz), (0, -1, 0), .0030, "gunmetal")


# ------------------------------------------------------------------------------------------------ folding
def bent(pts, r, rad, m, seg=16):
    """Round bar through pts with bends of radius rad."""
    P = [V(*p) for p in pts]
    path = [P[0]]
    for a, b, c in zip(P, P[1:], P[2:]):
        u, v = (a - b).normalized(), (c - b).normalized()
        h = u.angle(v) / 2
        q = b + (u + v).normalized() * rad / math.sin(h)
        e0, e1 = b + u * rad / math.tan(h) - q, b + v * rad / math.tan(h) - q
        w = e0.angle(e1)
        path += [q + (e0 * math.sin(w * (1 - k / 8)) + e1 * math.sin(w * k / 8)) / math.sin(w) for k in range(9)]
    path.append(P[-1])
    return kit.loft([(p, r, r) for p in path], m, seg=seg, axis_up=(1, 0, 0))


def turned_z(x, y, z0, z1, r, m, bevel=.0008):
    return finish(kit.rod((x, y, z0), (x, y, z1), r, m, seg=36), bevel)


def stock_folding(tier, tube=False):
    """Collar, side hinge, thin bars, open frame. 1: two bent wires. 2: white cheek piece over flat bars. 3: two titanium truss plates."""
    f = FACE + .0200 if tube else FACE
    hw = METAL[tier]
    skin = "bare" if tier == 1 else "shell"
    yc = -.1280                                     # rear face of the collar
    x, y = -.0200, -.1175                           # the hinge pin
    side(skin, [(f, .0160), (f, .0785), (yc - .004, .0785), (yc, .0745), (yc, .0200), (yc - .004, .0160)], .0500, [] if tube else [tenon(skin)], ch=.006, deep=.008, bevel=.0018)
    pins([(-.1650 if not tube else -.1510, .0640), (-.1420 if not tube else -.1360, .0640)], .0250, .0031)
    if tube:
        backplate(tier)
        turned([(f + .0040, .0236), (f - .0015, .0236), (f - .0030, .0222)], "graphite" if tier < 3 else "titan", z=.0500, bevel=.0008)
    else:
        mouthpiece(.0410, .0555, .0474 + .0010)      # cross bolts through the gun's block
    bars(tier, .0252, -.1470 if not tube else -.1355, .0350, size=(.0034, .0120))
    # hinge head of the arm: stands against the collar, cut out round the knuckles
    hd = kit.box((.0470, .0360, .0580), (0, -.1093, .0472), "graphite", bevel=0)
    cut(hd, kit.rod((x, y, 0), (x, y, .1), .0098, "graphite", seg=40), kit.box((.0200, .0200, .1), (x - .0100, y - .0060, .05), "graphite", bevel=0), bevel=.0014)
    for z0, z1, m in ((.0185, .0325, hw), (.0332, .0612, "graphite"), (.0619, .0759, hw)):
        turned_z(x, y, z0, z1, .0082, m)
        d = 1 if m == "graphite" else -1
        box((.0100, .0130, z1 - z0 - .001), (x + .0030, y + d * .0070, (z0 + z1) / 2), m, bevel=.0008)
    rod((x, y, .0150), (x, y, .0775), .0036, "steel", seg=24)
    turned_z(x, y, .0757, .0785, .0060, "steel", .0006)
    turned_z(x, y, .0150, .0187, .0050, "steel", .0006)
    # lock: a hook on the far side, its push button on the near side
    box((.0040, .0300, .0150), (.0246, -.1240, .0470), "steel", bevel=.0010)
    screw((.0264, -.1120, .0470), (1, 0, 0), .0030)
    disc((-.0240, -.1000, .0470), (1, 0, 0), .0078, .0024, "steel", seg=36, bevel=.0006)
    disc((-.0252, -.1000, .0470), (1, 0, 0), .0056, .0050, "polymer", seg=36, bevel=.0010)
    if tier == 1:
        for s in (-1, 1):
            bent([(s * .0150, -.0950, .0660), (s * .0190, .0050, .0700), (s * .0190, .0050, -.0880), (s * .0150, -.0950, .0290)], .0043, .013, "steel")
        for z0, z1 in ((.0420, .0790), (-.0970, -.0600)):
            plate([(-.0020, .0240, .002), (.0000, .0255, 0), (.0125, .0255, 0), (.0145, .0235, .002)], z0, z1, "rubber", .010,
                  [kit.box((.1, .0030, .0030), (0, .0145, z0 + (z1 - z0) * k / 4), "rubber", bevel=0) for k in (1, 2, 3)], .0008)
        rod((-.0190, .0050, -.0090), (.0190, .0050, -.0090), .0043, "steel", seg=20)
        rod((-.0180, -.0420, .0680), (.0180, -.0420, .0680), .0035, "steel", seg=20)
        return
    yf = -.0030
    if tier == 2:
        side("shell", [(-.0900, .0560), (-.0900, .0785), (yf - .0010, .0785), (yf - .0010, .0590), (-.0200, .0540)], .0440, ch=.0055, deep=.008, bevel=.0018)
        pins([(-.0790, .0675), (-.0170, .0675)], .0218, .0030)
        for s in (-1, 1):
            side(hw, [(-.0950, .0600), (-.0950, .0200), (-.0860, .0200), (-.0020, -.0900), (-.0020, -.0700), (-.0780, .0290), (-.0720, .0600)], .0070, ch=.0014, deep=.0016, bevel=.0008, at=s * .0165)
        rod((-.0170, -.0420, -.0300), (.0170, -.0420, -.0300), .0040, "steel", seg=24)
        pins([(-.0420, -.0300)], .0200, .0030)
    else:
        for s in (-1, 1):
            side(hw, [(-.0950, .0745), (-.0020, .0745), (-.0020, -.0920), (-.0140, -.0920), (-.0860, .0200), (-.0950, .0200)], .0060,
                 [tri([(-.0800, .0670), (-.0400, .0670), (-.0800, .0290)], .003), tri([(-.0340, .0620), (-.0720, .0200), (-.0340, -.0390)], .003),
                  tri([(-.0270, .0670), (-.0080, .0670), (-.0080, .0100), (-.0270, .0100)], .003), tri([(-.0270, .0030), (-.0080, .0030), (-.0080, -.0790), (-.0270, -.0500)], .003)],
                 ch=.0012, deep=.0014, bevel=.0008, at=s * .0165)
        for yy, zz in ((-.0310, .0065), (-.0310, -.0470)):
            rod((-.0150, yy, zz), (.0150, yy, zz), .0034, "steel", seg=24)
        pins([(-.0310, .0065)], .0192, .0024)
        side("shell", [(-.0860, .0690), (-.0860, .0760), (-.0830, .0790), (-.0080, .0790), (-.0050, .0760), (-.0050, .0690)], .0440,
             [capsule((-.0070, yy, .08), (.0070, yy, .08), (0, 0, 1), .0110, .05, .05, "shell") for yy in (-.0680, -.0455, -.0230)], ch=.004, deep=.006, bevel=.0012)
    # frame against the shoulder
    hole = [kit.prism(rrect(.0150, -.0850, .0670, .007), .1, hw, axis="y", at=0, bevel=0)]
    plate([(-.0030, .0235, .002), (-.0010, .0255, 0), (.0070, .0255, 0), (.0080, .0245, .001)], -.0970, .0790, hw, .012, hole)
    hole = [kit.prism(rrect(.0165, -.0835, .0655, .007), .1, "rubber", axis="y", at=0, bevel=0)]
    plate([(.0075, .0245, .001), (.0125, .0245, .001), (.0145, .0225, .003)], -.0970, .0790, "rubber", .012, hole)


PARTS = {f"scupper_stock_heavy_{t}": (lambda t=t: stock_heavy(t)) for t in (1, 2, 3)}
PARTS |= {f"scupper_stock_folding_{t}": (lambda t=t: stock_folding(t)) for t in (1, 2, 3)}
SLOT = {"stock": (0, .441, 0)}
GUN = "scupper"
