"""The Halyard, game version of style_c.rifle(): same shapes, materials and seams, in five pieces that take the 19 gun parts.

Everything is drawn in the reference's own space (metres, 0.80 m long, facing -Y, Z up), so the paint falls exactly as in the
picture. build.py scales it to 1.08 m. A place (X, Y, Z) in the game file is here at (-X / K, (Z - OY) / K, (Y - OZ) / K).
"""
import math
import os
import sys

sys.path.insert(0, os.environ.get("STYLES_SRC", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "styles", "src")))
import kit
import real as R
import style_c as C
from real import V, part, prism, box, beam, disc, rod, torus, lathe, finish, cut
from style_c import _slot, bit, slab

K, OY, OZ = 1.3518, .0565, -.0318
GRIP, MAG = .050, .040      # how far the grip and the magazine sit behind their places in the picture: the hands and 19 parts need them there
W = 1.15                    # a little wider than the picture's gun, so the widest magazine still goes into the well
HUMP = .1195                # top of the shell under the sight
AXIS = .1389                # middle of the sight, on the line the player aims along
BORE = .062


def side(material, pts, w, cuts=(), bevel=.003, taper=1.0, at=0.0, seg=2):
    ob = kit.prism(pts, w, material, at=at, bevel=0, taper=taper)
    if cuts:
        cut(ob, *cuts, bevel=0)
    return finish(ob, bevel, seg)


def screw(loc, normal, r=.0034, material="anodized"):
    """Socket head: a low cap with a real recess, cheap enough for a game."""
    lathe([(r, 0), (r, r * .8), (r * .85, r * .95), (r * .5, r * .95), (r * .46, r * .4), (0, r * .4)], loc, normal, material, seg=9, angle=30)


def shell():
    """Off-white upper: butt, hump and fore end in one outline, cut by two seams, the vents and the channel of the charging handle."""
    up = [(.330, .030), (.330, .074), (.300, .090), (.110, .098), (.070, HUMP), (-.110, HUMP), (-.150, .092), (-.300, .086), (-.312, .074), (-.312, .040), (-.120, .032), (.060, .032)]
    cuts = [slab("y", .185, .0022), slab("y", -.128, .0022), _slot(-.165, .064, -.285, .061, .0125, m="shell")]
    cuts += [bit((.010, .085, .012), (s * .026 * W, .060, .070)) for s in (-1, 1)]
    side("shell", up, .044 * W, cuts, bevel=.0045, taper=.80)
    prism([(.285, .042), (.285, .074), (.10, .088), (.06, .104), (-.10, .104), (-.145, .084), (-.278, .076), (-.278, .046)], .031 * W, "graphite", bevel=0)
    # the rail every sight stands on
    side("graphite", [(.078, .115), (.072, .1224), (-.084, .1224), (-.090, .115)], .0262, [bit((.05, .0022, .0030), (0, y, .1224)) for y in (-.078, .070)], bevel=.0008, seg=1)


def lower():
    """Graphite lower, one piece from hand guard to butt, with the well for the magazines."""
    g, m = GRIP, MAG
    lo = [(.330, .030), (.060, .031), (-.120, .031), (-.312, .038), (-.306, .018), (-.170, .008), (-.105 + g, .008), (-.092 + g, -.030), (-.022 + g, -.034), (-.012 + g, -.006),
          (.040 + g, -.003), (.062 + m, .000), (.070 + m, -.006), (.158 + m, -.008), (.166 + m, .001), (.226, -.004), (.300, -.040), (.330, -.044)]
    guard = kit.prism([(-.026 + g, .006), (-.088 + g, .008), (-.080 + g, -.022), (-.030 + g, -.025)], .2, "graphite", bevel=0)
    cl = [guard, slab("y", .188, .0022, m="graphite"), _slot(.2305, .0128, .2870, -.0052, .0198)] + [_slot(-.185 - k * .034, .022, -.200 - k * .034, .024, .007) for k in range(3)]
    well = bit((.0520, .0730, .040), (0, .1575, -.0058), "graphite")
    side("graphite", lo, .042 * W, cl + [well], bevel=.004, taper=.84)
    # the well: a flared mouth round the magazine, wide enough for the Heavy one
    mouth = kit.prism([(.1020, .0150), (.1110, .0205), (.2010, .0205), (.2090, .0140), (.2030, -.0170), (.1090, -.0140)], .0590, "graphite", bevel=0, taper=.84)
    cut(mouth, bit((.0520, .0730, .040), (0, .1575, -.0058), "graphite"), bevel=0)
    finish(mouth, .0022, 2)


def grip():
    g = GRIP
    side("graphite", [(y + g, z) for y, z in [(.030, .012), (-.022, .012), (-.012, -.020), (.002, -.105), (.012, -.112), (.052, -.104), (.056, -.094), (.040, -.030)]], .034 * 1.06, bevel=.007, taper=.86)
    for s in (-1, 1):
        prism([(.026 + g, -.006), (-.008 + g, -.006), (.006 + g, -.092), (.046 + g, -.086)], .003, "grip", at=s * .0165 * 1.06, bevel=.001)
    prism([(.012 + g, -.111), (.052 + g, -.103), (.052 + g, -.109), (.012 + g, -.117)], .031, "rubber", bevel=.002)
    zt = .008
    t = kit.prism([(y + g, z) for y, z in [(-.040, zt + .012), (-.052, zt + .012), (-.053, zt - .002), (-.060, zt - .020), (-.056, zt - .021), (-.047, zt - .006), (-.040, zt + .002)]], .007, "alu", bevel=0)
    finish(t, .001, 1)
    x = .021 * W
    for s in (-1, 1):       # selector, across the line between the two shells
        disc((s * (x + .0005), .008, .036), (s, 0, 0), .0085, .005, "anodized", seg=24)
        beam((s * (x + .0035), .008, .036), (s * (x + .0035), -.016, .039), (.004, .008), (.003, .005), "anodized", bevel=.001)


def fittings():
    """Butt pad, cheek riser, side windows, screws, sling loop and hand stop."""
    prism([(.330, -.046), (.330, .076), (.343, .072), (.346, .010), (.341, -.044)], .038 * W, "rubber", bevel=.004)
    for z in (-.028, -.008, .012, .032, .052):
        box((.036 * W, .002, .003), (0, .3432, z), "rubber", bevel=0)
    C.pod((0, .290, .092), (0, .150, .098), [(0, .015 * W, .006, .6), (.5, .017 * W, .008, .6), (1, .014 * W, .005, .6)], "rubber", bevel=.002)
    x = .022 * W
    for s in (-1, 1):
        box((.003, .058, .015), (s * (x - .0012), .215, .058), "polymer", bevel=.001)
        box((.003, .036, .009), (s * (x - .0005), .208, .058), "steel", bevel=.001)
        box((.004, .064, .003), (s * (x - .0005), .215, .0675), "graphite", bevel=.0008)
        disc((s * (x - .001), .250, .058), (1, 0, 0), .003, .006, "steel", seg=12, bevel=0)
        for y, z in ((.312, .064), (.312, -.020), (.200, .078), (.172, .078), (-.140, .070), (-.300, .048), (-.115, .045), (.050, .046), (.218, .017), (-.150, .020)):
            low = z < .03
            screw((s * ((.021 if low else .022) * W - .0009), y, z), (s, 0, 0))
        disc((s * (.021 * W), .300, .004), (s, 0, 0), .0065, .004, "steel", seg=20)
    prism([(-.235, .016), (-.262, .020), (-.254, -.006), (-.243, -.008)], .022 * W, "graphite", bevel=.003)
    torus((0, .318, -.052), (1, 0, 0), .010, .0024, "steel", seg=20, rseg=8)
    # barrel seat: the black ring in front of the shell, bored for the tube of any barrel
    lathe([(.0160, -.004), (.0185, -.004), (.0190, .004), (.0190, .0115), (.0180, .0130), (.0160, .0130), (.0160, -.004)], (0, -.310, BORE), (0, -1, 0), "gunmetal", seg=36)
    # what shows through the vents
    rod((0, -.12, BORE), (0, -.300, BORE), .0105, "gunmetal", seg=20)


def bolt():
    """Charging handle on both sides. It rides back in its channel."""
    for s in (-1, 1):
        x = s * .0235 * W
        box((.0125, .017, .008), (x, .030, .070), "anodized", bevel=.0015)
        for k in range(3):
            box((.0135, .0014, .0085), (x + s * .0004, .025 + k * .005, .070), "polymer", bevel=0)


def barrel():
    """Thin tube into a slim ported sleeve, bored at the front."""
    lathe([(0, 0), (.0157, 0), (.0157, .0135), (.0125, .0190), (.0115, .0270), (.0115, .0520), (0, .0520)], (0, -.310, BORE), (0, -1, 0), "gunmetal", seg=32)
    d = kit.rod((0, -.355, BORE), (0, -.452, BORE), .0165, "graphite", seg=40)
    ports = [bit((.060, .0065, .011), (0, -.385 - k * .017, BORE), "graphite") for k in range(3)] + [bit((.0065, .0065, .030), (0, -.385 - k * .017, BORE + .014), "graphite") for k in range(3)]
    cut(d, kit.rod((0, -.372, BORE), (0, -.50, BORE), .0092, "graphite", seg=24), *ports, bevel=0)
    finish(d, .0012, 1)
    lathe([(.0052, .076), (.0082, .076), (.0082, .0), (0, .0), (0, .010), (.0052, .010), (.0052, .076)][:0] or [(0, 0), (.0080, 0), (.0080, .0700), (.0072, .0715), (.0050, .0715), (.0050, .040), (0, .040)],
          (0, -.366, BORE), (0, -1, 0), "steel", seg=20)


def sight():
    """The picture's long dark housing, lifted onto the rail and bored through, so the player looks along the middle of it."""
    z = AXIS
    a, b = V(0, .085, z), V(0, -.128, z)
    rings = []
    for t, w, h, c in [(0, .0155, .0135, .5), (.08, .0185, .0165, .5), (.92, .0195, .0180, .5), (1, .0185, .0165, .5)]:
        k, y = c * min(w, h), a.lerp(b, t).y
        rings.append([V(x, y, z + q) for x, q in ((w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k), (-w + k, -h))])
    hole = kit.rod((0, .2, z), (0, -.2, z), .0098, "polymer", seg=28)
    y = a.lerp(b, .32).y
    gap = [bit((.1, .0018, .1), (0, y, z), "graphite")]
    ob = C.hull(rings, "graphite", 0, [hole])
    cut(ob, *gap, bevel=0)
    finish(ob, .003, 2)
    lathe([(.0096, -.020), (.0140, -.020), (.0140, .020), (.0096, .020), (.0096, -.020)], (0, y, z), (0, 1, 0), "polymer", seg=28)        # behind the seam
    f = kit.box((.027, .0045, .024), (0, -.1288, z), "lensblue", bevel=0)       # front window, a glass frame round the open middle
    cut(f, kit.rod((0, .2, z), (0, -.2, z), .0095, "lensblue", seg=28), bevel=0)
    finish(f, .0008, 1)
    torus((0, .0870, z), (0, 1, 0), .0122, .0026, "rubber", seg=28, rseg=8)
    for s in (-1, 1):
        for q in (.055, -.095):
            screw((s * .0186, q, z), (s, 0, 0), .0032)
        disc((s * .0195, -.030, z), (s, 0, 0), .009, .006, "anodized", seg=24)
        disc((s * .0188, .025, z + .003), (s, 0, 0), .0020, .002, "polymer", seg=10, bevel=0)
        disc((s * .0192, .025, z + .003), (s, 0, 0), .0012, .002, "led_green", seg=8, bevel=0)


def magazine():
    """Cassette behind the grip, with a window of round heads. Its neck fills the well."""
    d = MAG
    p = [(.079, .021), (.150, .021), (.150, -.105), (.143, -.116), (.090, -.110), (.084, -.100)]
    m = kit.prism([(y + d, z) for y, z in p], .036, "shell2", bevel=0)
    cut(m, *[bit((.004, .040, .003), (s * .018, .114 + d, z), "shell2") for s in (-1, 1) for z in (-.092, -.084, -.076)], _slot(.118 + d, -.030, .121 + d, -.064, .011, m="shell2"), bevel=0)
    finish(m, .0025, 2)
    box((.025, .024, .052), (0, .119 + d, -.047), "glass", bevel=0)
    for k in range(5):
        rod((-.0150, .119 + d, -.030 - k * .0085), (.0150, .119 + d, -.030 - k * .0085), .0034, "brass", seg=12)
    side("graphite", [(.0826 + d, .0135), (.1530 + d, .0135), (.1530 + d, -.0195), (.0826 + d, -.0165)], .0500, bevel=.0015, seg=1)      # collar that fills the well's mouth
    prism([(.086 + d, -.106), (.146 + d, -.112), (.147 + d, -.120), (.087 + d, -.114)], .040, "rubber", bevel=.002)


PIECES = {"body": (shell, lower, grip, fittings), "bolt": (bolt,), "barrel": (barrel,), "sight": (sight,), "magazine": (magazine,)}


def make():
    R.begin()
    for name, fns in PIECES.items():
        part(name)
        for f in fns:
            f()
    R.S.parts = {k: v for k, v in R.S.parts.items() if v["objs"]}


def tris(name):
    return sum(len(f.vertices) - 2 for o in R.S.parts[name]["objs"] for f in o.data.polygons)
