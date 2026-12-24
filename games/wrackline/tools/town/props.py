"""The loose things of High Staithe, in the look of the guns and robots.    python3 props.py [name...]

Each keeps the size, origin and height of the older one of its name. Metres. The two workbenches and the radio are used from +z,
as they stand in the workshops (turned by 180 there). What is solid is said in staithe.json, so there is no col_ mesh in them.
"""
import math, sys
import numpy as np
import parts
from parts import Shape, GAME, kit

MODELS = {}


def model(path):
    def note(f): MODELS[path.split("/")[-1]] = (path, f); return f
    return note


class Prop(Shape):
    """A Shape that is written in one piece for each material."""

    def write(s, path):
        whole = {}
        for (_, _, mat, near), (P, N, U, I) in s.parts.items():
            w = whole.setdefault((0, 0, mat, near), ([], [], [], [])); add = sum(len(p) for p in w[0]); w[0].extend(P); w[1].extend(N); w[2].extend(U); w[3].extend(i + add for i in I)
        s.parts = whole
        return super().write(path)

    def can(s, x, y, z, r, h, mat="shell", lid="graphite", sides=12):
        """A sealed tin: a body and a dark cap."""
        s.lathe((x, y, z), "y", [(0, 0), (0, r), (h * .8, r)], sides, mat); s.lathe((x, y, z), "y", [(h * .8, r * .93), (h - .006, r * .93), (h, r * .82), (h, 0)], sides, lid)

    def mug(s, x, y, z, mat="shell", turn=0.0, r=.036, h=.09):
        s.lathe((x, y, z), "y", [(0, 0), (0, r * .9), (.008, r), (h, r), (h, r * .86), (.025, r * .80), (.025, 0)], 14, mat); c, n = math.cos(turn), math.sin(turn)
        s.tube([(x + c * (r - .003 + d), y + v, z + n * (r - .003 + d)) for d, v in ((0, h * .80), (.026, h * .80), (.032, h * .68), (.032, h * .38), (.026, h * .26), (0, h * .26))], .0052, 6, "graphite")

    def octagon(s, x, z, r, y0, y1, mat, top=None):
        """An upright of eight flat sides; r: half its width, `top`: what that is at its upper end."""
        q = lambda k, y, w: (x + w / math.cos(math.pi / 8) * math.cos((k + .5) * math.pi / 4), y, z + w / math.cos(math.pi / 8) * math.sin((k + .5) * math.pi / 4)); top = r if top is None else top
        for k in range(8): s.face([q(k, y0, r), q(k + 1, y0, r), q(k + 1, y1, top), q(k, y1, top)], (math.cos((k + 1) * math.pi / 4), 0, math.sin((k + 1) * math.pi / 4)), mat)
        s.face([q(k, y1, top) for k in range(8)], (0, 1, 0), mat); s.face([q(k, y0, r) for k in range(8)], (0, -1, 0), mat)

    def drawers(s, x0, x1, ys, z, mats=("shell",)):
        """Fronts of drawers that look to +z, each with a dark grip."""
        for i, (a, b) in enumerate(zip(ys, ys[1:])):
            s.plate((x0, a + .006, z - .02), (x1, b - .006, z), "s", mats[i % len(mats)], .025, (0, 0, 1, 1) if i == len(ys) - 2 else (1, 1, 0, 0) if i == 0 else (0, 0, 0, 0))
            m = (x0 + x1) / 2; w = .26 * (x1 - x0); s.box((m - w, b - .045, z), (m + w, b - .022, z + .016), .005, "graphite", skip="")


@model("env/town_stool")
def stool(m):
    m.plate((-.17, 0, -.17), (.17, .022, .17), "u", "graphite", .07); m.octagon(0, 0, .030, .02, .40, "gunmetal")
    m.octagon(0, 0, .046, .022, .05, "graphite", .034); m.octagon(0, 0, .044, .20, .36, "shell")
    for k in (-1, 1): m.box((k * .03, .16, -.014), (k * .135, .178, .014), .004, "graphite", skip="")                 # a rest for the feet, to both sides
    for k in (-1, 1): m.box((k * .125, .155, -.07), (k * .15, .183, .07), .006, "graphite", skip="")
    m.prism([(-.16, .398), (.16, .398), (.09, .355), (-.09, .355)], "x", -.10, .10, "graphite")
    m.plate((-.20, .395, -.20), (.20, .438, .20), "u", "shell", .07, back=True); m.plate((-.165, .43, -.165), (.165, .45, .165), "u", "rubber", .055)


@model("env/town_kettle")
def kettle(m):
    m.plate((-.20, 0, -.15), (.20, .016, .15), "u", "graphite", .04); m.plate((-.185, .012, -.135), (.185, .020, .135), "u", "rubber", .035)
    x = -.07
    m.lathe((x, .02, 0), "y", [(0, 0), (0, .078), (.018, .078)], 20, "graphite"); m.lathe((x, .02, 0), "y", [(.018, .084), (.030, .088), (.105, .078), (.150, .060)], 20, "shell")
    m.lathe((x, .02, 0), "y", [(.150, .057), (.163, .055), (.168, .046), (.168, 0)], 20, "graphite"); m.box((x - .014, .187, -.014), (x + .014, .203, .014), .004, "gunmetal")
    m.prism([(x - .068, .118), (x - .062, .148), (x - .118, .168), (x - .128, .160)], "z", -.013, .013, "shell")               # the spout
    m.tube([(x + .058, .176, 0), (x + .085, .205, 0), (x + .085, .24, 0), (x + .05, .242, 0), (x - .055, .242, 0), (x - .068, .225, 0), (x - .055, .18, 0)], .0085, 8, "graphite")
    m.box((x - .006, .040, .083), (x + .006, .070, .0905), .001, "light")
    m.mug(.115, .02, -.068, "shell", -.3, .036, .088); m.mug(.115, .02, .066, "shell_green", .4, .036, .088)


@model("env/town_barrel_table")
def standing_table(m):
    m.plate((-.40, .862, -.40), (.40, .90, .40), "u", "shell", .13, back=True); m.plate((-.33, .84, -.33), (.33, .864, .33), "d", "graphite", .11); m.plate((-.15, .895, -.15), (.15, .9025, .15), "u", "graphite", .05)
    m.plate((-.29, 0, -.29), (.29, .035, .29), "u", "graphite", .10); m.box((-.10, .03, -.10), (.10, .85, .10), .03, "graphite")
    for f, lo, hi in (("n", (-.115, .10, -.13), (.115, .70, -.098)), ("s", (-.115, .10, .098), (.115, .70, .13)), ("w", (-.13, .10, -.115), (-.098, .70, .115)), ("e", (.098, .10, -.115), (.13, .70, .115))):
        m.plate(lo, hi, f, "shell_green" if f == "e" else "shell", .045, slits=3 if f in "ns" else 0)
    for f, p in (("n", (0, -.104)), ("s", (0, .104)), ("w", (-.104, 0)), ("e", (.104, 0))): u = np.array([p[1] != 0, 0, p[0] != 0]) * .075; a = np.array([p[0], .765, p[1]]); m.strip(a - u, a + u, f, .02)


@model("env/town_boots")
def boots(m):
    m.plate((-.175, 0, -.175), (.175, .012, .175), "u", "rubber", .04)
    for k in (-1, 1):
        x = k * .078
        m.prism([(-.150, .012), (.120, .012), (.128, .022), (.128, .045), (-.165, .045), (-.168, .030)], "x", x - .052, x + .052, "rubber")
        m.box((x - .045, .043, -.150), (x + .045, .100, .115), .018, "graphite"); m.prism([(-.10, .095), (.05, .095), (.05, .150), (-.025, .150)], "x", x - .038, x + .038, "graphite")
        m.limb([(x, .085, .052, .041, .055), (x, .16, .054, .043, .055), (x, .24, .058, .047, .056), (x, .290, .058, .049, .057)], "graphite", 12); m.lathe((x, 0, .058), "y", [(.284, .056), (.300, .055), (.300, .040), (.24, .036), (.24, 0)], 12, "rubber")
        m.prism([(-.161, .046), (-.082, .046), (-.082, .106), (-.128, .102), (-.158, .076)], "x", x - .049, x + .049, "shell")      # over the toes
        m.plate((x - .034, .165, -.014), (x + .034, .275, .012), "n", "shell", .018, slits=0)                                         # before the shin
        m.box((x - .050, .118, -.045), (x + .050, .134, .115), .004, "gunmetal", skip=""); m.box((x - .049, .046, .075), (x + .049, .098, .124), .014, "shell")


@model("env/town_oil_lamp")
def lantern(m):
    m.octagon(0, 0, .088, 0, .030, "graphite"); m.octagon(0, 0, .084, .030, .062, "shell", .070); m.octagon(0, 0, .046, .062, .188, "light")
    for a in range(4): t = (a + .5) * math.pi / 2 + math.pi / 8; c, s = .064 * math.cos(t), .064 * math.sin(t); m.box((c - .006, .055, s - .006), (c + .006, .20, s + .006), .002, "graphite", skip="")
    m.octagon(0, 0, .070, .188, .200, "graphite"); m.octagon(0, 0, .078, .200, .232, "shell", .052)
    m.tube([(-.072, .205, 0), (-.080, .235, 0), (-.080, .285, 0), (-.055, .312, 0), (.055, .312, 0), (.080, .285, 0), (.080, .235, 0), (.072, .205, 0)], .0075, 6, "graphite")
    m.box((-.012, .036, .070), (.012, .046, .082), .002, "mark")


@model("env/town_radio")
def radio(m):
    m.box((-.235, .012, -.135), (.235, .238, .120), .022, "graphite"); [m.box((k * .17 - .03, 0, -.11), (k * .17 + .03, .014, .10), .003, "rubber", skip="") for k in (-1, 1)]
    for a, b, k in ((-.25, -.105, (1, 0, 0, 1)), (-.095, .25, (0, 1, 1, 0))): m.plate((a, .004, .105), (b, .25, .135), "s", "shell", .035, k); m.plate((a, .238, -.14), (b, .25, .13), "u", "shell", .03, (0, 0, k[3], k[2]))
    for k, f in ((-1, "w"), (1, "e")): m.plate((k * .235, .02, -.125), (k * .25, .235, .10), f, "shell_green" if k > 0 else "shell", .03)
    m.box((-.07, .118, .13), (.225, .222, .142), .006, "graphite", skip=""); m.face([(-.062, .125, .1425), (.217, .125, .1425), (.217, .215, .1425), (-.062, .215, .1425)], (0, 0, 1), "glass")
    w = [(-.055 + .265 * i / 24, .170 + .026 * math.sin(i * .9) * math.sin(math.pi * i / 24)) for i in range(25)]
    for (x0, y0), (x1, y1) in zip(w, w[1:]): m.face([(x0, y0 - .0018, .1432), (x1, y1 - .0018, .1432), (x1, y1 + .0018, .1432), (x0, y0 + .0018, .1432)], (0, 0, 1), "light")
    for x, r in ((-.035, .024), (.045, .017), (.105, .017)): m.lathe((x, .066, .133), "z", [(0, r + .004), (.004, r + .004), (.004, r), (.017, r * .92), (.017, 0)], 16, "graphite")
    m.box((.150, .055, .134), (.215, .078, .140), .003, "gunmetal", skip=""); m.box((.158, .090, .134), (.166, .098, .139), .001, "mark_light", skip="")
    for i in range(6): m.box((-.225, .060 + i * .027, .134), (-.130, .070 + i * .027, .137), .001, "rubber", skip="")      # the speaker
    m.tube([(-.16, .245, -.01), (-.16, .285, -.01), (-.14, .298, -.01), (.09, .298, -.01), (.11, .285, -.01), (.11, .245, -.01)], .010, 8, "graphite")
    m.octagon(.20, -.08, .014, .245, .275, "graphite"); m.tube([(.20, .27, -.08), (.20, .35, -.08)], .005, 6, "gunmetal")


@model("env/town_crate_goods")
def tote(m):
    m.box((-.335, 0, -.235), (.335, .050, .235), .010, "graphite", skip="")
    for k in (-1, 1): m.box((k * .335, .04, -.235), (k * .315, .340, .235), .004, "graphite", skip=""); m.box((-.335, .04, k * .235), (.335, .340, k * .215), .004, "graphite", skip="")
    for i, (a, b) in enumerate(((-.35, -.005), (.005, .35))):
        for k, f in ((-1, "n"), (1, "s")): m.plate((a, .02, k * .233), (b, .335, k * .25), f, "shell_green" if (i == 0) == (k < 0) else "shell", .05, (1, 0, 0, 1) if i == 0 else (0, 1, 1, 0), 3 if i else 0)
    for k, f in ((-1, "w"), (1, "e")): m.plate((k * .333, .02, -.228), (k * .35, .335, .228), f, "shell", .05); m.box((k * .348, .245, -.075), (k * .355, .280, .075), .003, "rubber", skip="")
    for lo, hi in (((-.35, .335, -.25), (.35, .356, -.215)), ((-.35, .335, .215), (.35, .356, .25)), ((-.35, .335, -.215), (-.315, .356, .215)), ((.315, .335, -.215), (.35, .356, .215))): m.box(lo, hi, .006, "graphite", skip="")
    m.box((-.31, .05, -.21), (.31, .20, .21), .01, "rubber")
    for i, (x, z, h, k) in enumerate(((-.235, -.12, .19, "shell"), (-.245, .02, .17, "shell_green"), (-.225, .145, .20, "shell"), (-.10, -.13, .17, "shell_green"), (-.095, .125, .19, "shell"))): m.can(x, .20, z, .058, h, k)
    for i in range(4): m.ring((.13, .225 + i * .040, 0), .125 - .004 * (i % 2), .021, "y", "rubber", 20, 8)
    m.box((.06, .36, -.02), (.095, .385, .02), .003, "gunmetal", skip=""); m.box((-.12, .20, -.045), (-.03, .345, .045), .012, "graphite"); m.box((-.105, .335, -.03), (-.045, .349, .03), .002, "mark")


@model("env/town_net_rack")
def cloth_rack(m):
    for k in (-1, 1):
        x = k * 1.14; m.box((x - .05, 0, -.30), (x + .05, .045, .30), .015, "graphite"); m.box((x - .030, .04, -.030), (x + .030, 1.87, .030), .010, "graphite")
        for q, f in ((-1, "n"), (1, "s")): m.plate((x - .042, .20, q * .028), (x + .042, 1.15, q * .044), f, "shell", .03)
        for q in (-1, 1): m.beam((x, .04, q * .22), (x, .30, 0), .032, "graphite")
    m.box((-1.20, 1.84, -.035), (1.20, 1.90, .035), .012, "shell"); m.box((-1.10, 1.815, -.012), (1.10, 1.842, .012), .003, "gunmetal", skip="")
    # Three lengths of cloth on clips, each with a bar in its hem; the last has plates sewn on, as in the arms of the suit
    for i, (x0, x1, y, mat, wave) in enumerate(((-1.03, -.38, .62, "cloth_green", .030), (-.33, .34, .50, "cloth_blue", .022), (.40, 1.03, .66, "graphite", .0))):
        w = x1 - x0; m.box((x0 - .01, 1.735, -.014), (x1 + .01, 1.765, .014), .004, "graphite", skip=""); m.box((x0 - .008, y - .012, -.012), (x1 + .008, y + .012, .012), .004, "gunmetal", skip="")
        for u in (.12, .5, .88): m.box((x0 + u * w - .010, 1.755, -.008), (x0 + u * w + .010, 1.83, .008), .002, "gunmetal", skip="")
        m.sheet(lambda a, b, x0=x0, w=w, y=y, k=wave: (x0 + a * w, 1.74 + (y - 1.74) * b, k * math.sin(a * 19 + i) * math.sin(math.pi * min(1, b * 1.0))), 18 if wave else 1, 8 if wave else 1, mat, w, 1.74 - y)
        if wave: continue
        for r in range(9):
            for c in range(5):
                a = x0 + .02 + c * (w - .04) / 5; b = 1.70 - (r + 1) * .112
                for q, f in ((-1, "n"), (1, "s")): m.plate((a + .006, b + .006, q * .002), (a + (w - .04) / 5 - .006, b + .106, q * .016), f, "shell_green" if (r * 3 + c * 2) % 13 == 5 else "shell", .028, (1, 1, 0, 0))


@model("town/meal")
def meal(m):
    """Somebody's meal on a tray. Its foot is at -.14: it stands where env/trace_meal did."""
    m.push(0, -.14, 0); m.plate((-.27, 0, -.18), (.27, .014, .18), "u", "graphite", .05); m.plate((-.25, .010, -.16), (.25, .018, .16), "u", "shell", .045)
    m.lathe((-.11, .018, .02), "y", [(0, 0), (0, .05), (.012, .058), (.045, .085), (.052, .085), (.052, .079), (.022, .050), (.022, 0)], 20, "shell_green"); m.lathe((-.11, .018, .02), "y", [(.036, .070), (.038, 0)], 16, "cloth_straw")
    m.tube([(-.085, .058, .03), (-.02, .080, .07), (.03, .082, .10)], .004, 6, "gunmetal")
    m.can(.185, .018, -.085, .036, .19, "shell"); m.mug(.075, .018, -.09, "shell", 2.6); m.mug(.17, .018, .075, "shell_green", .5)
    m.box((.02, .018, .02), (.10, .040, .09), .008, "cloth_straw"); m.box((.03, .036, .03), (.095, .054, .082), .008, "cloth_straw"); m.pop()


def clamp(m, x, y, z, w=.16):
    """A small machine vice: two jaws on a foot, a bar to wind it."""
    m.box((x - w / 2, y, z - .07), (x + w / 2, y + .028, z + .07), .008, "graphite")
    for k in (-1, 1): m.box((x + k * w * .20, y + .026, z - .055), (x + k * w * .44, y + .105, z + .055), .012, "gunmetal"); m.box((x + k * w * .15, y + .05, z - .05), (x + k * w * .21, y + .10, z + .05), .002, "rubber", skip="")
    m.lathe((x + w / 2, y + .055, z), "x", [(-.02, .010), (.045, .010), (.045, .020), (.060, .020), (.060, 0)], 10, "gunmetal")


@model("props/home_gun_bench")
def gun_bench(m):
    """2.26 x .76, its top at 1.00, tools on a board behind it up to 2.18. He works at it from +z, hands over the middle of its front edge."""
    # Two cases for legs, a floor between them, the top
    for k in (-1, 1):
        x0, x1 = sorted((k * 1.08, k * .66)); m.box((x0, .05, -.33), (x1, .945, .315), .012, "graphite"); m.box((x0 + .03, 0, -.30), (x1 - .03, .055, .27), .004, "rubber", skip="")
        m.drawers(x0 + .008, x1 - .008, (.075, .37, .60, .77, .925), .335, ("shell", "shell", "shell_green" if k > 0 else "shell", "shell"))
        f, a, b = ("w", -1.10, -1.075) if k < 0 else ("e", 1.075, 1.10); m.plate((a, .07, -.325), (b, .93, .31), f, "shell", .08, slits=3)
        f, a, b = ("e", -.665, -.648) if k < 0 else ("w", .648, .665); m.plate((a, .07, -.32), (b, .93, .305), f, "shell_old", .05)
    m.box((-.66, .16, -.30), (.66, .20, .22), .008, "graphite", skip=""); m.box((-.66, .60, -.33), (.66, .945, -.30), .004, "graphite", skip="")
    m.box((-1.10, .940, -.36), (1.10, .975, .36), .008, "graphite", skip=""); m.plate((-1.13, .968, -.38), (1.13, 1.0, .38), "u", "shell", .09, back=True)
    m.strip((-.60, .936, .30), (.60, .936, .30), "d", .022)                                                                   # light on the floor and on what lies there
    for x, w, h, mat in ((-.40, .40, .24, "shell_green"), (.08, .46, .20, "shell")): parts.crate(m, x, .20, -.04, w, h, .34, 0, mat)
    m.box((.42, .20, -.20), (.60, .52, .10), .02, "graphite"); m.plate((.43, .22, .095), (.59, .50, .112), "s", "shell", .03)
    # The board
    for k in (-1, 1): m.box((k * .92 - .035, .99, -.355), (k * .92 + .035, 1.30, -.315), .008, "graphite")
    m.box((-1.10, 1.25, -.365), (1.10, 2.13, -.325), .012, "graphite")
    for x0, x1, c in ((-1.085, -.525, (1, 0, 0, 1)), (-.51, .51, (0, 0, 0, 0)), (.525, 1.085, (0, 1, 1, 0))): m.plate((x0, 1.265, -.33), (x1, 2.105, -.312), "s", "shell_old" if x0 == -.51 else "shell", .08, c)
    m.box((-1.13, 2.10, -.38), (1.13, 2.18, -.13), .025, "shell"); m.box((-1.08, 2.085, -.34), (1.08, 2.105, -.15), .004, "graphite", skip=""); m.strip((-.98, 2.088, -.20), (.98, 2.088, -.20), "d", .035)
    z = -.312
    for y, x0, x1 in ((1.92, -.50, .50), (1.52, -.50, .50), (1.86, -1.03, -.58)): m.box((x0, y - .014, z), (x1, y + .014, z + .012), .003, "graphite", skip="")
    for i, (x, l, r) in enumerate(((-.42, .20, .008), (-.35, .23, .008), (-.28, .18, .010), (-.21, .21, .006), (-.14, .17, .006))):   # drivers
        m.lathe((x, 1.945, z + .030), "y", [(0, 0), (0, .016), (-.10, .018), (-.11, .010)], 8, "shell_green" if i == 2 else "graphite"); m.lathe((x, 1.84, z + .030), "y", [(0, r), (-l + .06, r), (-l + .06, 0)], 8, "gunmetal")
    for x, l in ((.02, .26), (.10, .30), (.18, .22)): m.box((x - .013, 1.96 - l, z + .012), (x + .013, 1.96, z + .024), .004, "gunmetal"); [m.lathe((x, y, z + .012), "z", [(0, .024), (.014, .024), (.014, .011), (.004, .011)], 6, "gunmetal") for y in (1.955, 1.965 - l)]
    m.box((.28, 1.76, z + .012), (.46, 1.95, z + .055), .014, "graphite"); m.box((.33, 1.64, z + .015), (.375, 1.78, z + .05), .010, "graphite"); m.box((.255, 1.86, z + .02), (.285, 1.90, z + .045), .004, "gunmetal", skip=""); m.box((.40, 1.80, z + .054), (.44, 1.82, z + .058), .001, "mark", skip="")
    for i, (l, r) in enumerate(((.50, .013), (.62, .011), (.40, .017), (.56, .010))): m.tube([(-.46 + i * .03, 1.50 - i * .055, z + .028), (-.46 + i * .03 + l, 1.50 - i * .055, z + .028)], r, 10, "gunmetal"); m.lathe((-.46 + i * .03 + l, 1.50 - i * .055, z + .028), "x", [(-.05, r), (-.05, r + .006), (0, r + .006), (0, 0)], 10, "graphite")
    for i in range(4): m.box((.24 + i * .068, 1.31, z + .006), (.24 + i * .068 + .050, 1.50, z + .045), .008, ("graphite", "graphite", "shell_green", "graphite")[i]); m.box((.25 + i * .068, 1.488, z + .012), (.28 + i * .068, 1.512, z + .038), .003, "gunmetal", skip="")
    for i in range(3): m.octagon(-.97 + i * .165, z + .055, .050, 1.60, 1.80, ("shell", "graphite", "shell")[i]); m.octagon(-.97 + i * .165, z + .055, .042, 1.80, 1.825, "graphite")
    m.box((-1.03, 1.575, z), (-.58, 1.60, z + .115), .005, "graphite", skip=""); m.box((-1.02, 1.31, z), (-.59, 1.50, z + .10), .012, "graphite"); [m.plate((-1.01 + i * .14, 1.325, z + .098), (-.877 + i * .14, 1.485, z + .108), "s", "shell", .02) for i in range(3)]
    m.sign("map", (.805, 1.80, z + .012), .46, "s", .03); m.box((.60, 1.32, z), (1.01, 1.57, z + .03), .010, "graphite"); m.sign("dial", (.70, 1.445, z + .0255), .16, "s", .012)
    for i in range(4): m.box((.81 + i * .045, 1.38, z + .029), (.835 + i * .045, 1.51, z + .032), .001, "light" if i == 1 else "gunmetal", skip="")
    # On the top, away from his hands
    clamp(m, -.90, 1.0, .20, .19)
    m.box((.72, 1.0, -.22), (1.04, 1.035, .06), .008, "graphite"); [m.box((.74 + i * .098, 1.030, -.20), (.825 + i * .098, 1.042, .04), .003, ("rubber", "gunmetal", "rubber")[i], skip="") for i in range(3)]; [m.lathe((.785, 1.042, -.17 + i * .045), "y", [(0, .011), (.018, .011), (.018, 0)], 6, "gunmetal") for i in range(5)]
    m.box((-1.03, 1.0, -.27), (-.66, 1.12, -.10), .020, "shell"); m.box((-1.0, 1.02, -.101), (-.69, 1.10, -.094), .003, "graphite", skip=""); m.box((-.97, 1.045, -.095), (-.80, 1.075, -.090), .001, "mark", skip="")
    m.mug(.93, 1.0, .20, "shell_green", .6)


@model("props/home_upgrade_table")
def upgrade_table(m):
    """1.80 x .80, its top at .95: a bench that measures a gun and sets it. Used from +z."""
    for k in (-1, 1):
        x0, x1 = sorted((k * .86, k * .40)); m.box((x0, .05, -.36), (x1, .895, .335), .012, "graphite"); m.box((x0 + .03, 0, -.33), (x1 - .03, .055, .29), .004, "rubber", skip="")
        m.drawers(x0 + .008, x1 - .008, (.075, .33, .56, .73, .875) if k < 0 else (.075, .48, .875), .355, ("shell", "shell_green", "shell", "shell") if k < 0 else ("shell", "shell"))
        f, a, b = ("w", -.878, -.855) if k < 0 else ("e", .855, .878); m.plate((a, .07, -.355), (b, .88, .33), f, "shell", .08, slits=3)
        f, a, b = ("e", -.405, -.388) if k < 0 else ("w", .388, .405); m.plate((a, .07, -.35), (b, .88, .32), f, "shell_old", .05)
    m.plate((-.40, .10, -.33), (.40, .86, -.30), "s", "shell_old", .06); m.box((-.40, .06, -.32), (.40, .10, .20), .006, "graphite", skip="")
    m.box((-.87, .892, -.38), (.87, .925, .38), .008, "graphite", skip=""); m.plate((-.90, .918, -.40), (.90, .95, .40), "u", "shell", .09, back=True); m.strip((-.36, .888, .30), (.36, .888, .30), "d", .022)
    # The bed: two rails, cradles on them, a gantry that looks along the gun
    m.plate((-.50, .945, -.20), (.44, .957, .22), "u", "rubber", .04)
    for z in (-.10, .10): m.box((-.47, .955, z - .014), (.41, .985, z + .014), .003, "gunmetal", skip="")
    for x in (-.30, .22): m.box((x - .035, .983, -.13), (x + .035, 1.02, .13), .008, "graphite"); [m.prism([(q * .012, 1.02), (q * .055, 1.02), (q * .055, 1.095), (q * .040, 1.095)], "x", x - .022, x + .022, "shell") for q in (-1, 1)]
    # what lies in the cradles: a gun's body without its stock, waiting for its next part
    m.box((-.36, 1.045, -.026), (.10, 1.125, .026), .010, "graphite"); m.tube([(.08, 1.092, 0), (.40, 1.092, 0)], .013, 12, "gunmetal"); m.lathe((.40, 1.092, 0), "x", [(-.06, .013), (-.06, .021), (0, .021), (0, .010), (-.02, .010), (-.02, 0)], 12, "graphite")
    m.plate((-.33, 1.055, .022), (-.12, 1.118, .032), "s", "shell", .018, slits=0); m.plate((-.105, 1.062, .022), (.09, 1.118, .032), "s", "shell", .018); m.box((-.30, 1.122, -.012), (.06, 1.136, .012), .002, "gunmetal", skip="")
    for z in (-.215, .245): m.box((-.03, .95, z - .022), (.05, 1.40, z + .022), .008, "graphite")
    m.box((-.05, 1.385, -.25), (.07, 1.455, .28), .022, "shell"); m.box((-.03, 1.30, -.05), (.05, 1.39, .05), .012, "graphite"); m.strip((.01, 1.386, .09), (.01, 1.386, .22), "d", .03); m.strip((.01, 1.386, -.19), (.01, 1.386, -.08), "d", .03); m.lathe((.01, 1.30, 0), "y", [(0, .022), (-.05, .012), (-.05, 0)], 12, "gunmetal")
    # An arm with a light at its end, over the left side
    m.octagon(-.72, -.24, .075, .95, .985, "graphite"); m.octagon(-.72, -.24, .050, .985, 1.05, "shell"); a, b, c = np.array([-.72, 1.07, -.24]), np.array([-.76, 1.46, -.26]), np.array([-.52, 1.665, -.02])
    for p, q in ((a, b), (b, c)): m.beam(p, q, .036, "shell", .006)
    for p in (a, b, c): m.lathe(p - (0, 0, .032), "z", [(0, 0), (0, .034), (.064, .034), (.064, 0)], 14, "graphite")
    m.box((-.62, 1.585, -.09), (-.40, 1.625, .05), .012, "shell"); m.face([(-.60, 1.584, -.075), (-.42, 1.584, -.075), (-.42, 1.584, .035), (-.60, 1.584, .035)], (0, -1, 0), "light"); m.box((-.54, 1.62, -.045), (-.50, 1.665, .005), .004, "graphite", skip="")
    # The display that shows how the gun shoots
    m.box((.60, .95, -.26), (.76, .972, -.08), .006, "graphite"); m.box((.655, .965, -.20), (.705, 1.16, -.165), .006, "gunmetal", skip=""); m.box((.45, 1.12, -.175), (.885, 1.455, -.145), .014, "shell"); m.box((.462, 1.132, -.150), (.873, 1.443, -.140), .006, "graphite", skip=""); m.sign("chart", (.6675, 1.2875, -.1435), .39, "s", .012)
    for i in range(3): m.box((.50 + i * .115, .95, .10), (.595 + i * .115, .975, .30), .006, ("graphite", "shell_green", "graphite")[i]); m.octagon(.547 + i * .115, .20, .028, .975, (1.02, 1.05, 1.0)[i], ("gunmetal", "shell", "gunmetal")[i])
    clamp(m, -.72, .95, .15, .17)


if __name__ == "__main__":
    kit.TEXTURES = "../../textures/town/"
    for name in sys.argv[1:] or MODELS:
        path, f = MODELS[name]; m = Prop(3); f(m); m.write(GAME / f"assets/models/{path}.glb"); P = np.vstack([np.vstack(v[0]) for v in m.parts.values()])
        print(f"{path:28s} {m.triangles():6d} triangles, {len(m.parts)} materials, {P.min(0).round(3).tolist()} to {P.max(0).round(3).tolist()}")
