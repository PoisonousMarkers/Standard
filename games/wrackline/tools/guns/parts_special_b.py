"""Special parts, one for each gun: the Longshore's rail barrel, the Sprat's scatter barrel, the Kedge's far muffler."""
import parts_kit as P          # by this name, so that light.py can put its own screw, lathe, cut, capsule and disc in their place
from parts_bodkin import block, crown, hole, sides
from parts_bodkin import seat as seat12
from parts_kit import *  # noqa: F401,F403


def upright(s, pts):
    """Outline (y, z) for the rail above (s 1) or below (s -1) the bore."""
    return [(y, s * z) for y, z in pts]


def pill(x, y0, y1, w, d, m):
    """Slab with round ends across the gun, middle at x, from y0 to y1, w high and d thick. The light gun keeps all its corners."""
    h, n = w / 2, 10
    ends = [(y1 - h, -math.pi / 2), (y0 + h, math.pi / 2)] if y1 > y0 else [(y0 - h, -math.pi / 2), (y1 + h, math.pi / 2)]
    return kit.prism([(c + h * math.cos(t + math.pi * i / n), h * math.sin(t + math.pi * i / n)) for c, t in ends for i in range(n + 1)], d, m, at=x, bevel=0)


# ------------------------------------------------------------------------------------------------ Longshore
def longshore_rail():
    """Two unbroken rails above and below the bore, held apart by four coils in open boxes that get shorter and closer towards the muzzle; the last 9 cm stand open like a fork.
    The receiver's face is at y .022, z -.028 to .024; the folded legs lie at z -.045 and lower as far forward as y -.195."""
    tip, bore = -.5000, .0085
    seat21(.0100)
    turned([(.0215, .0262), (.0200, .0275), (.0130, .0275), (.0120, .0262)], "gunmetal", bevel=.0008)
    knurl(.0125, .0030, .0310, "titan", 22)
    # charge housing: the block the rails grow out of
    a, b = -.0020, -.1220
    block("graphite", [(.0040, .0270, .0290, -.0290, .0110, .0110), (-.0040, .0315, .0340, -.0340, .0110, .0110)], bevel=.0008)
    cs = [pill(s * .0355, a - .0100, b + .0100, .0270, .0200, "shell") for s in (-1, 1)]
    cs += [P.capsule((-.0085, a - .0340 - i * .0130, .0370), (.0085, a - .0340 - i * .0130, .0370), (0, 0, 1), .0050, .01, .0030, "shell") for i in range(5)]
    block("shell", [(a, .0320, .0350, -.0350, .0110, .0110), (a - .0020, .0340, .0370, -.0370, .0115, .0115), (b + .0020, .0340, .0370, -.0370, .0115, .0115), (b, .0320, .0350, -.0350, .0110, .0110)], cs, bevel=.0010)
    for s in (-1, 1):                                       # charge cells behind the window
        c = (a + b) / 2
        pill(s * .0258, c + .0503, c - .0503, .0274, .0012, "polymer")
        P.cut(pill(s * .0295, c + .0503, c - .0503, .0274, .0076, "graphite"), pill(s * .0300, c + .0462, c - .0462, .0192, .0200, "graphite"), bevel=.0005)
        for i in range(5):
            P.lathe([(.0078, .0002), (.0073, .0026), (.0060, .0041), (.0036, .0051), (0, .0055)], (s * .0256, c + (2 - i) * .0176, 0), (s, 0, 0), "titan", seg=20)
        led((s * .0340, b + .0070, .0180), (s, 0, 0), "led_green", .0014)
    sides(P.screw, [(a - .0070, .0190), (a - .0070, -.0190), (b + .0070, -.0190)], .0337, r=.0030)
    # what the rails stand in, and the stub of the barrel that feeds them
    block("graphite", [(b + .0010, .0300, .0350, -.0350, .0100, .0100), (b - .0080, .0300, .0350, -.0350, .0100, .0100), (b - .0120, .0260, .0310, -.0310, .0090, .0090)], bevel=.0008)
    turned([(b - .0100, .0125), (b - .0240, .0125), (b - .0250, .0115)], "steel", bore=bore, deep=.02, bevel=0)
    P.disc((0, b - .0080, 0), (0, 1, 0), bore + .0003, .001, "bore", bevel=0)
    y0, y1 = b - .0100, tip + .0360                          # covers
    at_ = [(-.1760, .0520, 6), (-.2600, .0440, 6), (-.3240, .0360, 5), (-.3730, .0300, 5)]      # middle, length and turns of each coil box
    ends = [(y + d / 2, y - d / 2) for y, d, _ in at_]
    for s in (-1, 1):
        side("titan", upright(s, [(y0, .0128), (y0, .0245), (tip + .0130, .0245), (tip, .0185), (tip, .0128)]), .0260, [P.capsule((0, tip + .0270, s * .0245), (0, tip + .0190, s * .0245), (0, 0, s), .0060, .01, .0018, "titan")], ch=.0014, deep=.0020, bevel=.0006)
        cs = [P.capsule((0, y + d / 2 - .0040, s * .0355), (0, y - d / 2 + .0040, s * .0355), (0, 0, s), .0085, .01, .0024, "shell") for y, d, _ in at_]
        side("shell", upright(s, [(y0, .0195), (y0, .0355), (y1 + .0260, .0355), (y1, .0265), (y1, .0195)]), .0400, cs, ch=.0030, deep=.0042, bevel=.0010)
        for y in [(p[1] + q[0]) / 2 for p, q in zip(ends, ends[1:])] + [y1 + .0330] if s > 0 else []:
            P.screw((0, y, s * .0346), (0, 0, s), .0032)
    for y, d, n in at_:                                     # a coil in its open box, which clamps both rails
        h, w = d / 2, d / 2 - .0060
        block("graphite", [(y + h, .0205, .0290, -.0290, .0060, .0060), (y + h - .0015, .0218, .0305, -.0305, .0065, .0065), (y - h + .0015, .0218, .0305, -.0305, .0065, .0065), (y - h, .0205, .0290, -.0290, .0060, .0060)],
              [kit.box((.06, w * 2, .0270), (0, y, 0), "graphite", bevel=0), hole(y + .04, y - .04, .0095, "graphite")], bevel=.0009)
        p = w * 2 / n                                       # one turn: a round wire, half sunk between its neighbours
        pts = [(.0104, 0)]
        for k in range(n):
            pts += [(.0119, p * (k + .20)), (.0126, p * (k + .5)), (.0119, p * (k + .80)), (.0104, p * (k + 1))]
        P.lathe(pts, (0, y + w, 0), (0, -1, 0), "titan", seg=24)
        sides(P.screw, [(y, .0218), (y, -.0218)], .0216, r=.0030)


# ------------------------------------------------------------------------------------------------ Sprat
def sprat_scatter():
    """A short block that parts into three stubby barrels, one above two, each leaning a little outwards.
    The receiver's face is at y .002, half width .031, z -.036 to .032."""
    R_, lean, tip = .0165, math.radians(5), -.1060
    dirs = [V(math.cos(t), 0, math.sin(t)) for t in (math.pi / 2, math.pi * 7 / 6, math.pi * 11 / 6)]
    seat12(.001)
    turned([(.0040, .0215), (.0010, .0215)], "gunmetal", bevel=.0005)
    turned([(.0008, .0268), (-.0004, .0280), (-.0056, .0280), (-.0066, .0268)], "titan", cuts=around(28, .01, -.02, .0280, .0028, .0009, m="titan"), bevel=0)
    block("graphite", [(-.0060, .0250, .0265, -.0220, .0100, .0080), (-.0110, .0290, .0310, -.0255, .0110, .0090)], bevel=.0006)
    # the block
    a, b = -.0095, -.0570
    cs = [P.capsule((s * .0310, a - .0130 - i * .0110, -.0120), (s * .0310, a - .0165 - i * .0110, .0170), (s, 0, 0), .0058, .01, .0070, "shell") for i in range(3) for s in (-1, 1)]
    box((.0500, .0400, .0440), (0, (a + b) / 2, .0030), "graphite", bevel=0)
    cs += [P.capsule((-.0065, a - .0125 - i * .0095, .0330), (.0065, a - .0125 - i * .0095, .0330), (0, 0, 1), .0042, .01, .0030, "shell") for i in range(3)]
    block("shell", [(a, .0295, .0315, -.0260, .0125, .0095), (a - .0016, .0310, .0330, -.0275, .0130, .0100), (b + .0016, .0310, .0330, -.0275, .0130, .0100), (b, .0295, .0315, -.0260, .0125, .0095)], cs, bevel=.0009)
    sides(P.screw, [(a - .0060, .0160), (b + .0060, -.0130)], .0308, r=.0019)
    block("graphite", [(b + .001, .0285, .0305, -.0250, .0120, .0090), (b - .0035, .0285, .0305, -.0250, .0120, .0090)], bevel=.0006)
    # three barrels
    for u in dirs:
        d = V(0, -math.cos(lean), 0) + u * math.sin(lean)
        o = u * R_ + V(0, b, 0)
        L = b - tip
        P.lathe([(.0118, 0), (.0118, .0110), (.0106, .0118), (.0106, .0140), (.0118, .0148), (.0118, .0178), (.0106, .0186), (.0106, .0208), (.0118, .0216), (.0118, L - .0100), (0, L - .0100)], o, d, "gunmetal", seg=40)
        c = kit.lathe([(0, L - .0260), (.0100, L - .0260), (.0100, L - .0140), (.0125, L - .0138), (.0145, L - .0118), (.0145, L - .0012), (.0134, L), (0, L)], o, d, "titan", seg=48)
        q = lambda t: o + d * t  # noqa: E731
        P.cut(c, kit.rod(q(L - .0220), q(L + .01), .0070, "titan", seg=32), kit.rod(q(L + .0004), q(L - .0030), .0122, "titan", r2=.0080, seg=36), bevel=.0006)
        P.disc(q(L - .0215), d, .0072, .001, "bore", bevel=0)


# ------------------------------------------------------------------------------------------------ Kedge
def kedge_far():
    """A long sealed muffler: one unbroken smooth can on a dark neck, in a square root that carries the slide's lines on and a brace that carries the frame's.
    The bore lies 1.5 mm above the slot. From the bore: slide z -.030 to .0265, half width .027; the frame's top -.0325 as far forward as y -.060."""
    from parts_more_b import drawn, since
    n, tip, r = drawn(), -.3500, .0256
    seat12(.0040, .0260)
    turned([(.0050, .0190), (.0040, .0205), (-.0030, .0205), (-.0040, .0190)], "gunmetal", bevel=.0004)
    knurl(-.0005, -.0072, .0255, "titan", 36)
    a, b = -.0095, -.1200
    block("graphite", [(-.0065, .0230, .0230, -.0250, .0080, .0080), (a - .001, .0245, .0245, -.0265, .0080, .0080)], bevel=.0006)
    cs = [P.capsule((s * .0265, a - .0140, .0010), (s * .0265, b + .0180, .0010), (s, 0, 0), .0080, .01, .0040, "shell") for s in (-1, 1)]
    block("shell", [(a, .0250, .0250, -.0285, .0085, .0085), (a - .0016, .0265, .0265, -.0300, .0090, .0090), (b + .0090, .0265, .0265, -.0300, .0090, .0090), (b, .0225, .0225, -.0260, .0085, .0085)], cs, bevel=.0009)
    sides(P.screw, [(a - .0070, .0010), (b + .0125, .0010)], .0263, r=.0021)
    # brace under it
    side("graphite", [(-.0618, -.0280), (-.0618, -.0430), (-.0640, -.0452), (-.1180, -.0452), (-.1420, -.0225), (-.1420, -.0180), (-.1100, -.0200)], .0300, [bit((.05, .0045, .0050), (0, -.0745 - i * .0110, -.0452), "graphite") for i in range(4)] + [P.capsule((-.02, -.0790, -.0355), (-.02, -.1060, -.0355), (1, 0, 0), .0062, .05, .05)], ch=.0024, deep=.0030, bevel=.0009)
    # dark neck
    turned([(b - .0005, .0225), (b - .0020, .0238), (b - .0060, .0238), (b - .0075, .0225)], "titan", bevel=.0006)
    m = -.1600
    turned([(b + .002, .0214), (m - .004, .0214)], "graphite", cuts=slots(12, b - .0110, m + .0030, .0214, .0050, .0012, math.pi / 12), bevel=0, seg=80)
    # the can: closed all round, with long shallow flutes
    q = tip + .0110
    around_ = [V(math.cos(k * TAU / 8 + TAU / 16), 0, math.sin(k * TAU / 8 + TAU / 16)) for k in range(8)]
    flutes = [P.capsule(u * r + V(0, m - .0230, 0), u * r + V(0, q + .0170, 0), u, .0060, .0008, .0012, "shell") for u in around_]      # so low that the light gun leaves them to the picture, which keeps the can round
    turned([(m, .0218), (m - .0012, .0234), (m - .0040, .0249), (m - .0085, r), (q + .0012, r), (q, r - .0012)], "shell", cuts=flutes, bevel=0, seg=96)
    turned([(q + .0010, r - .0020), (q - .0010, r - .0020)], "graphite", bevel=0, seg=80)
    # a plain rounded cap, with nothing in it but the bore
    turned([(q - .0008, r - .0010), (q - .0016, r - .0002), (tip + .0050, r - .0004), (tip + .0020, r - .0022), (tip + .0004, r - .0056), (tip, r - .0090)], "gunmetal", bore=.0058, deep=.03, bevel=0, seg=80)
    turned([(tip + .0010, .0104), (tip, .0100), (tip, .0066)], "titan", bore=.0058, deep=.03, bevel=0, seg=48)
    P.disc((0, tip + .0290, 0), (0, 1, 0), .0062, .001, "bore", bevel=0)
    since(n, lambda p: setattr(p, "z", p.z + .0015))


PARTS = {"longshore_barrel_rail": longshore_rail, "sprat_barrel_scatter": sprat_scatter, "kedge_barrel_far": kedge_far}
OF = {"longshore_barrel_rail": "longshore", "sprat_barrel_scatter": "sprat", "kedge_barrel_far": "kedge"}
GUN = "longshore"
