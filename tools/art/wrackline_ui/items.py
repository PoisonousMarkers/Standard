"""One picture for every item of games/wrackline/assets/data/items.json, as icon_<id>.png.

    python items.py --out ../../../games/wrackline/assets/ui/items [--only stim,pack] [--astra DIR]

--astra: the unpacked First-Set-v01 folder. Its ten pictures are copied as they are, and its gadgets and bandage are
rendered here. Without it those are left alone. The first three guns are the game's own models. Everything else is
built below, and is a stand-in until the real model exists.
"""
import argparse, math, pathlib, shutil, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from kit import *

ROOT = pathlib.Path(__file__).resolve().parents[3]
MODELS = ROOT / "games/wrackline/assets/models/stage-03"
ASTRA = None
ITEMS = {}
FLAT = dict(elevation=58, azimuth=24)                    # papers
SIDE = dict(elevation=14, azimuth=90, fill=0.94)         # long things with their front to -Y: seen from the right
GUN = dict(SIDE, roll=-33)

def item(name=None, **view):
    def wrap(f):
        ITEMS[name or f.__name__] = (f, view)
        return f
    return wrap

def slots(at, n, size, step, m=DARK, axis=0):
    """A row of dark intake slits, the mark of everything Morrow Tidal made."""
    for i in range(n):
        p = list(at); p[axis] += (i - (n - 1) / 2) * step
        box(size, p, m, bevel=0)

# --- Scrap and parts ---
@item()
def ceramic_plate():
    c = 0.05
    def shape(w, h): return [(-w + c, -h), (w - c, -h), (w, -h + c), (w, h - c), (w - c, h), (-w + c, h), (-w, h - c), (-w, -h + c)]
    slab(shape(.18, .145), .035, (0, 0, .0175), GRAPHITE)
    slab(shape(.17, .135), .045, (0, 0, .058), CERAMIC, bevel=.008)
    for x in (-.12, .12):
        for y in (-.09, .09): cyl(.017, .012, (x, y, .083), GRAPHITE); bolt((x, y, .091), .010)
    box((.012, .20, .006), (0, 0, .081), DARK, bevel=0)
    slab([(-.045, -.012), (.05, -.012), (.05, .012), (-.045, .012)], .004, (.075, -.02, .083), GREEN, bevel=0)

@item()
def wiring():
    for i, (m, r) in enumerate(((GREEN, .105), (CERAMIC, .092), (COPPER, .099), (GRAPHITE, .112), (SAGE, .086))):
        z = .018 + (i % 3) * .017
        pts = [(r * math.cos(a), r * .8 * math.sin(a), z + .008 * math.sin(3 * a + i)) for a in (2 * math.pi * k / 14 for k in range(13))]
        end = pts[-1]
        tube(pts + [(end[0] + .02, end[1] - .05 - .012 * i, z), (.12 + .012 * i, -.14 - .006 * i, z)], .0088, m)
        box((.022, .034, .02), (.123 + .012 * i, -.155 - .006 * i, z), CERAMIC if i % 2 else GRAPHITE, bevel=.002)
    for a in (100, 215):
        a = math.radians(a)
        box((.05, .018, .068), (.099 * math.cos(a), .079 * math.sin(a), .036), CLOTH, (0, 0, math.degrees(a)), .004)

@item()
def pump_valve():
    cyl(.058, .20, (0, 0, .085), CERAMIC, "x")
    for x in (-.105, .105):
        cyl(.078, .022, (x, 0, .085), GRAPHITE, "x", bevel=.004)
        bolts_round(.064, 8, x + math.copysign(.013, x), .007, "x", (0, 0, .085))
    cyl(.045, .006, (.1175, 0, .085), DARK, "x", bevel=0)
    cyl(.05, .05, (0, 0, .15), GRAPHITE)
    cyl(.016, .07, (0, 0, .20), STEEL)
    ring(.075, .057, .018, (0, 0, .232), GREEN, bevel=.005)
    for a in (0, 60, 120): box((.125, .012, .010), (0, 0, .232), GREEN, (0, 0, a), .003)
    cyl(.02, .024, (0, 0, .234), STEEL)
    slots((0, -.0575, .085), 3, (.012, .008, .04), .025)

@item()
def fan_motor():
    cyl(.052, .085, (0, 0, .045), GRAPHITE)
    cyl(.056, .02, (0, 0, .02), CERAMIC)
    for i in range(12):
        a = math.pi * i / 6
        box((.006, .010, .04), (.053 * math.cos(a), .053 * math.sin(a), .058), STEEL, (0, 0, math.degrees(a)), 0)
    cyl(.034, .035, (0, 0, .105), CERAMIC, r2=.022, bevel=.004)
    bolt((0, 0, .126), .012)
    for i in range(5):
        a = 2 * math.pi * i / 5 + .35
        o = slab([(-.018, .025), (.018, .025), (.034, .118), (.012, .130), (-.020, .118)], .007, (0, 0, .10), CERAMIC if i != 2 else GRAPHITE, bevel=.002)
        o.rotation_euler = (0, math.radians(20), a)
    tube([(.03, -.04, .01), (.05, -.08, .008), (.02, -.115, .008), (.05, -.14, .008)], .006, COPPER)

@item()
def pulse_emitter():
    cyl(.062, .035, (0, 0, .018), GRAPHITE, bevel=.006)
    for i in range(4):
        cyl(.052 - i * .003, .010, (0, 0, .045 + i * .020), CERAMIC)
        cyl(.040, .012, (0, 0, .055 + i * .020), COPPER)
    cyl(.050, .022, (0, 0, .130), GRAPHITE, r2=.040, bevel=.004)
    cyl(.031, .008, (0, 0, .144), GLASS)
    for a in (30, 150, 270):
        a = math.radians(a)
        box((.012, .018, .12), (.060 * math.cos(a), .060 * math.sin(a), .072), STEEL, (0, 0, math.degrees(a)), .002)

@item()
def battery():
    box((.20, .11, .085), (0, 0, .05), GRAPHITE, bevel=.010)
    box((.206, .116, .026), (0, 0, .083), CERAMIC, bevel=.008)
    box((.05, .118, .064), (-.03, 0, .042), GREEN, bevel=.004)
    for x, m in ((.052, COPPER), (.082, STEEL)): cyl(.012, .02, (x, .02, .103), m)
    slots((.055, -.056, .042), 4, (.008, .006, .036), .016)
    tube([(-.075, 0, .092), (-.075, 0, .125), (-.005, 0, .125), (-.005, 0, .092)], .007, STEEL)

@item(**dict(elevation=24, azimuth=52))
def gun_barrels():
    for i in range(3):
        a = 2 * math.pi * i / 3 + math.pi / 2
        x, z = .036 * math.cos(a), .036 * math.sin(a)
        cyl(.020, .38, (x, 0, z), STEEL, "y")
        cyl(.024, .035, (x, -.180, z), GRAPHITE, "y")
        cyl(.012, .004, (x, -.199, z), DARK, "y", bevel=0)
    for y, m in ((-.115, GRAPHITE), (.02, CERAMIC), (.15, GRAPHITE)): cyl(.066, .030 if m == GRAPHITE else .10, (0, y, 0), m, "y", bevel=.005)
    for a in (20, 90, 160):
        a = math.radians(a)
        box((.008, .066, .012), (.066 * math.cos(a), .02, .066 * math.sin(a)), DARK, (0, 90 - math.degrees(a), 0), 0)
    cyl(.030, .05, (0, .195, 0), COPPER, "y")

@item()
def rocket_motor():
    cyl(.046, .012, (0, 0, .006), DARK, bevel=.002)
    cyl(.056, .062, (0, 0, .031), GRAPHITE, r2=.030, bevel=.003)
    cyl(.044, .115, (0, 0, .118), CERAMIC)
    cyl(.047, .018, (0, 0, .085), GREEN)
    cyl(.044, .022, (0, 0, .186), GRAPHITE, r2=.036)
    ring(.036, .022, .012, (0, 0, .200), COPPER)
    for i in range(4):
        o = slab([(.040, .070), (.040, .150), (.082, .100), (.082, .058)], .006, (0, 0, 0), CERAMIC, "xz", .0015)
        o.rotation_euler = (0, 0, math.pi / 4 + i * math.pi / 2)

@item()
def beam_emitter():
    box((.21, .20, .17), (0, .02, .095), CERAMIC, bevel=.014)
    for i in range(5): box((.23, .012, .13), (0, .075 - i * .024, .095), GRAPHITE, bevel=.002)
    cyl(.080, .05, (0, -.095, .095), GRAPHITE, "y", bevel=.006)
    cyl(.062, .02, (0, -.118, .095), STEEL, "y")
    cyl(.052, .012, (0, -.126, .095), GLASS, "y", bevel=.004)
    bolts_round(.071, 8, -.122, .006, "y", (0, 0, .095))
    for x in (-.06, .06): cyl(.014, .03, (x, .03, .19), COPPER)
    box((.13, .05, .008), (0, .03, .183), GREEN, bevel=.002)

@item()
def capacitor_bank():
    box((.22, .22, .04), (0, 0, .02), GRAPHITE, bevel=.008)
    for x in (-.052, .052):
        for y in (-.052, .052):
            cyl(.047, .22, (x, y, .15), CERAMIC if x * y > 0 else GREEN)
            cyl(.048, .018, (x, y, .085), GRAPHITE)
            cyl(.040, .010, (x, y, .264), STEEL)
            cyl(.010, .03, (x, y, .275), COPPER)
    for x in (-.052, .052): box((.020, .128, .008), (x, 0, .287), COPPER, bevel=.002)
    box((.128, .020, .008), (0, .052, .295), COPPER, bevel=.002)
    for x, y in ((-.104, -.104), (.104, -.104), (-.104, .104), (.104, .104)): box((.014, .014, .24), (x, y, .14), STEEL, bevel=.002)

@item()
def master_cell():
    cyl(.105, .045, (0, 0, .023), CERAMIC, sides=6, bevel=.010)
    cyl(.105, .045, (0, 0, .315), CERAMIC, sides=6, bevel=.010)
    cyl(.074, .24, (0, 0, .17), GLASS, bevel=0)
    cyl(.048, .235, (0, 0, .17), COPPER)
    for z in (.10, .17, .24): cyl(.080, .014, (0, 0, z), GRAPHITE, sides=6)
    for i in range(6):
        a = 2 * math.pi * i / 6
        box((.018, .018, .26), (.090 * math.cos(a), .090 * math.sin(a), .17), GRAPHITE, (0, 0, math.degrees(a)), .003)
    tube([(-.05, 0, .33), (-.05, 0, .385), (.05, 0, .385), (.05, 0, .33)], .010, STEEL)
    bolts_round(.082, 6, .340, .007, start=math.pi / 6)

# --- Goods and papers ---
@item()
def books():
    z = 0
    for i, (m, w, d, h, t) in enumerate(((GREEN, .20, .15, .036, 2), (CLOTH, .19, .145, .030, -4), (GRAPHITE, .195, .14, .040, 3), (COPPER, .175, .135, .026, -2), (SAGE, .17, .13, .030, 5))):
        box((w - .008, d - .008, h - .010), (.004, -.002, z + h / 2), PAPER, (0, 0, t), .001)
        for s in (-1, 1): box((w, d, .005), (0, 0, z + h / 2 + s * (h / 2 - .003)), m, (0, 0, t), .001)
        a = math.radians(t)
        box((.006, d, h), (-math.cos(a) * w / 2, -math.sin(a) * w / 2, z + h / 2), m, (0, 0, t), .002)
        z += h
    tube([(.0, -.080, -.001), (.0, -.081, z / 2), (.0, -.070, z + .003), (.0, .070, z + .003), (.0, .082, z / 2)], .0035, CERAMIC)
    tube([(-.105, 0, .0), (-.106, 0, z / 2), (-.088, 0, z + .004), (.088, 0, z + .004), (.103, 0, z / 2)], .0035, CERAMIC)
    for s in (-1, 1): tube([(0, 0, z + .006), (.022 * s, -.018, z + .018), (.040 * s, -.004, z + .008), (0, 0, z + .006)], .003, CERAMIC)

def sheet(m, edge, w=.145, h=.105):
    slab([(-w, -h), (w - .035, -h), (w, -h + .035), (w, h), (-w, h)], .006, (0, 0, 0), m, bevel=.001)
    box((.022, 2 * h + .008, .014), (-w + .006, 0, .002), edge, bevel=.003)
    for y in (-.06, .06): cyl(.005, .004, (-w + .006, y, .010), STEEL)

def ink(x, y, w, h, turn=0, m=CERAMIC): box((w, h, .002), (x, y, .0045), m, (0, 0, turn), 0)

@item(**FLAT)
def weapon_drawing():
    sheet(BLUEPRINT, GRAPHITE)
    # A rifle from the side, and its measure below.
    for x, y, w, h in ((-.005, .040, .19, .003), (.02, .018, .14, .003), (.088, .029, .003, .025), (-.099, .015, .003, .053), (-.075, -.010, .048, .003), (-.050, .004, .003, .028),
                       (.0, .049, .055, .003), (-.027, .045, .003, .010), (.027, .045, .003, .010), (.108, .031, .040, .003), (.005, -.008, .003, .052), (.035, -.008, .003, .052), (.020, -.034, .033, .003), (-.030, .003, .003, .030), (-.012, -.010, .003, .010)):
        ink(x, y, w, h)
    ink(0, -.062, .20, .002); ink(-.100, -.062, .002, .014); ink(.100, -.062, .002, .014)
    for i in range(3): ink(-.085 + i * .026, -.084, .018, .004)

@item(**FLAT)
def workshop_drawing():
    sheet(BLUEPRINT, GREEN)
    # A bench under a roof, from the front.
    ink(-.048, .058, .115, .003, 28); ink(.052, .058, .115, .003, -28)
    for x, y, w, h in ((-.095, .000, .003, .066), (.099, .000, .003, .066), (.002, -.034, .197, .003), (-.03, .004, .085, .004), (-.066, -.015, .003, .036), (.006, -.015, .003, .036), (.060, -.008, .046, .003), (.038, -.020, .003, .026), (.082, -.020, .003, .026)):
        ink(x, y, w, h)
    o = ring(.018, .015, .002, (.060, .020, .0045), CERAMIC, bevel=0)
    ink(.002, -.058, .197, .002)
    for i in range(3): ink(-.085 + i * .026, -.084, .018, .004)

@item(**FLAT)
def ledger_page():
    slab([(-.105, -.145), (.105, -.145), (.105, .11), (.07, .145), (-.105, .145)], .004, (0, 0, 0), PAPER, bevel=.0008)
    slab([(.07, .145), (.105, .11), (.072, .112)], .003, (0, 0, .004), CLOTH, bevel=0)
    ink(-.03, .118, .095, .011, m=GRAPHITE)
    for i in range(9):
        y = .085 - i * .025
        ink(-.042, y, .075 - (i * 7 % 4) * .010, .005, m=GRAPHITE); ink(.035, y, .026, .005, m=GRAPHITE); ink(.076, y, .020, .005, m=GREEN if i in (2, 5) else GRAPHITE)
        ink(0, y - .0125, .18, .0012, m=CLOTH)

# --- Guns. -Y is where they point ---
def model(name):
    # The game's models look to -Z, which Blender's importer turns to +Y.
    for o in load(MODELS / f"{name}.glb", drop=lambda n: n.startswith("Ico")):
        o.matrix_world = Matrix.Rotation(math.pi, 4, "Z") @ o.matrix_world
for _n in ("halyard", "scupper", "bodkin"): item(_n, **GUN, light=1.7)(lambda n=_n: model(n))  # their own paint is darker than the rest

def profile(points, w, m, bevel=.005, x=0): return slab(points, w, (x, 0, 0), m, "yz", bevel)
def grip(y, z, h=.11, m=GRAPHITE): profile([(y - .022, z), (y + .026, z), (y + .050, z - h), (y + .008, z - h)], .036, m)
def guard(y, z): tube([(0, y - .055, z), (0, y - .055, z - .034), (0, y - .005, z - .034), (0, y - .002, z)], .004, GRAPHITE)

@item(**GUN)
def sprat():
    profile([(-.16, .0), (.15, .0), (.15, .062), (.10, .078), (-.13, .078), (-.16, .055)], .052, CERAMIC, .008)
    profile([(-.165, .012), (.13, .012), (.13, .026), (-.165, .026)], .056, GRAPHITE, .002)
    cyl(.015, .09, (0, -.195, .045), GRAPHITE, "y"); cyl(.020, .035, (0, -.225, .045), STEEL, "y")
    grip(.06, .0); guard(.04, .0)
    profile([(-.075, .0), (-.030, .0), (-.022, -.150), (-.067, -.150)], .030, GREEN, .004)
    box((.036, .052, .014), (0, -.044, -.152), GRAPHITE, bevel=.003)
    tube([(0, .15, .055), (0, .235, .055), (0, .235, -.030)], .008, STEEL)
    box((.034, .016, .085), (0, .238, -.005), RUBBER)
    box((.022, .05, .024), (0, .02, .092), GRAPHITE); cyl(.010, .004, (0, -.007, .093), GLASS, "y", bevel=0)
    for i in range(4): box((.058, .010, .028), (0, -.115 + i * .022, .054), DARK, bevel=0)

@item(**GUN)
def longshore():
    profile([(-.14, .0), (.17, .0), (.17, .060), (.12, .072), (-.10, .072), (-.14, .052)], .050, CERAMIC, .008)
    cyl(.014, .55, (0, -.40, .042), STEEL, "y"); cyl(.024, .20, (0, -.24, .042), GRAPHITE, "y"); box((.044, .075, .036), (0, -.690, .042), GRAPHITE)
    for y in (-.675, -.700): box((.048, .009, .018), (0, y, .042), DARK, bevel=0)
    for i in range(6): cyl(.027, .008, (0, -.17 - i * .026, .042), COPPER, "y", bevel=.001)
    profile([(.17, .058), (.44, .058), (.44, -.070), (.40, -.070), (.36, -.004), (.17, .004)], .040, CERAMIC, .008)
    box((.044, .024, .135), (0, .445, -.005), RUBBER)
    profile([(.24, .070), (.36, .070), (.36, .088), (.24, .088)], .034, GREEN)
    grip(.11, .0); guard(.09, .0)
    profile([(-.045, .0), (.03, .0), (.024, -.075), (-.050, -.075)], .034, GRAPHITE)
    cyl(.026, .22, (0, .02, .122), GRAPHITE, "y"); cyl(.036, .07, (0, -.115, .122), GRAPHITE, "y", bevel=.005); cyl(.030, .004, (0, -.151, .122), GLASS, "y", bevel=0); cyl(.031, .04, (0, .14, .122), CERAMIC, "y")
    for y in (-.03, .08): box((.022, .024, .05), (0, y, .092), STEEL)
    for s in (-1, 1): tube([(0, -.325, .022), (.045 * s, -.30, -.150)], .007, STEEL)

@item(**GUN)
def donkey():
    profile([(-.17, -.02), (.17, -.02), (.17, .075), (.12, .092), (-.15, .092), (-.17, .070)], .085, CERAMIC, .010)
    for i in range(3):
        a = 2 * math.pi * i / 3 + .5
        cyl(.013, .36, (.026 * math.cos(a), -.34, .040 + .026 * math.sin(a)), STEEL, "y")
    for y in (-.20, -.36, -.50): cyl(.048, .026, (0, y, .040), GRAPHITE, "y")
    cyl(.052, .11, (0, -.255, .040), GRAPHITE, "y")
    box((.12, .15, .15), (.0, -.02, -.105), GREEN, bevel=.010); box((.126, .156, .020), (0, -.02, -.035), GRAPHITE)
    for i in range(3): box((.124, .012, .070), (0, -.055 + i * .035, -.110), DARK, bevel=0)
    grip(.115, -.02, .12)
    tube([(0, -.10, .085), (0, -.10, .150), (0, .08, .150), (0, .08, .085)], .012, GRAPHITE)
    profile([(.17, .060), (.33, .060), (.33, -.080), (.29, -.080), (.25, .0), (.17, .0)], .044, GRAPHITE)
    box((.050, .022, .150), (0, .335, -.010), RUBBER)
    for s in (-1, 1): tube([(0, -.43, .015), (.06 * s, -.41, -.180)], .009, STEEL)

# Six guns of a line-up nobody has confirmed yet: plain shapes, stand-ins until each has a model.
@item(**GUN)
def gaff():  # one shot at a time: a long wooden stock and a bolt handle
    profile([(-.12, .0), (.14, .0), (.14, .056), (.10, .068), (-.12, .060)], .046, GRAPHITE, .006)
    cyl(.012, .40, (0, -.31, .040), STEEL, "y"); cyl(.017, .05, (0, -.50, .040), GRAPHITE, "y")
    profile([(-.36, .004), (-.12, -.004), (-.12, .034), (-.36, .034)], .046, CLOTH, .008)
    profile([(.14, .050), (.40, .034), (.40, -.080), (.36, -.080), (.20, -.012), (.14, .0)], .040, CLOTH, .008)
    box((.042, .020, .118), (0, .405, -.022), RUBBER); guard(.10, .0)
    tube([(.020, .06, .045), (.062, .07, .040), (.075, .075, .010)], .008, STEEL)
    profile([(-.06, .0), (.02, .0), (.02, -.050), (-.06, -.050)], .032, GREEN)
    box((.010, .014, .040), (0, -.47, .070), GRAPHITE)

@item(**GUN)
def fid():  # a heavy pistol: a thick barrel and a big grip
    profile([(-.10, .010), (.09, .010), (.09, .066), (-.10, .066)], .046, CERAMIC, .008)
    cyl(.021, .10, (0, -.145, .040), STEEL, "y"); cyl(.029, .03, (0, -.180, .040), GRAPHITE, "y")
    profile([(-.10, -.012), (.06, -.012), (.06, .012), (-.10, .012)], .040, GRAPHITE, .004)
    grip(.045, -.005, .135); guard(.02, -.010)
    box((.036, .058, .014), (0, .083, -.143), GREEN, bevel=.003)
    for i in range(4): box((.050, .006, .034), (0, .040 + i * .012, .044), DARK, bevel=0)
    box((.012, .016, .016), (0, -.085, .073), GRAPHITE)

@item(**GUN)
def windlass():  # a shotgun that goes on by itself: a drum under a short, fat barrel
    profile([(-.15, .0), (.16, .0), (.16, .066), (.12, .082), (-.12, .082), (-.15, .060)], .064, CERAMIC, .008)
    cyl(.026, .26, (0, -.27, .046), STEEL, "y"); cyl(.036, .06, (0, -.38, .046), GRAPHITE, "y")
    for i in range(4): cyl(.033, .010, (0, -.19 - i * .032, .046), GRAPHITE, "y", bevel=.001)
    cyl(.082, .062, (0, -.045, -.072), GREEN, "x"); cyl(.050, .070, (0, -.045, -.072), GRAPHITE, "x"); cyl(.014, .078, (0, -.045, -.072), COPPER, "x")
    grip(.10, .0); guard(.08, .0)
    profile([(.16, .056), (.36, .056), (.36, -.075), (.32, -.075), (.28, .0), (.16, .006)], .042, GRAPHITE, .008)
    box((.046, .022, .140), (0, .365, -.008), RUBBER)

@item(**GUN)
def keelson():  # long rounds, one after another: a heavy receiver, a deep magazine, a slatted barrel
    profile([(-.18, -.006), (.18, -.006), (.18, .072), (.13, .088), (-.15, .088), (-.18, .066)], .060, CERAMIC, .008)
    profile([(-.40, .010), (-.18, .010), (-.18, .072), (-.40, .072)], .056, GRAPHITE, .008)
    for i in range(5): box((.060, .020, .018), (0, -.215 - i * .036, .046), DARK, bevel=0)
    cyl(.015, .22, (0, -.50, .044), STEEL, "y"); box((.042, .070, .042), (0, -.615, .044), GRAPHITE)
    profile([(-.07, -.004), (.02, -.004), (.008, -.150), (-.082, -.150)], .036, GREEN, .004)
    grip(.12, -.006, .12); guard(.10, -.006)
    profile([(.18, .064), (.42, .064), (.42, -.085), (.38, -.085), (.32, .0), (.18, .0)], .044, CERAMIC, .008)
    box((.048, .024, .155), (0, .428, -.010), RUBBER)
    cyl(.022, .12, (0, .0, .124), GRAPHITE, "y"); cyl(.023, .004, (0, -.061, .124), GLASS, "y", bevel=0); box((.022, .060, .034), (0, .0, .098), STEEL)

@item(**GUN)
def bollard():  # one very thick barrel
    profile([(-.13, -.010), (.15, -.010), (.15, .070), (.11, .086), (-.13, .086)], .076, GRAPHITE, .010)
    cyl(.040, .36, (0, -.30, .040), STEEL, "y"); cyl(.050, .05, (0, -.465, .040), CERAMIC, "y"); cyl(.030, .004, (0, -.491, .040), DARK, "y", bevel=0)
    profile([(-.36, -.024), (-.17, -.024), (-.17, .020), (-.36, .020)], .088, CLOTH, .010)
    profile([(-.09, -.008), (.02, -.008), (.02, -.085), (-.09, -.085)], .062, GREEN, .006)
    grip(.09, -.010, .12); guard(.07, -.010)
    profile([(.15, .058), (.38, .046), (.38, -.090), (.33, -.090), (.27, -.006), (.15, .0)], .050, CLOTH, .008)
    box((.054, .028, .145), (0, .390, -.022), RUBBER)

@item(**GUN)
def kedge():  # the quiet pistol: a long muffler
    profile([(-.09, .008), (.09, .008), (.09, .058), (-.09, .058)], .036, GRAPHITE, .006)
    cyl(.026, .22, (0, -.195, .036), CERAMIC, "y"); cyl(.027, .016, (0, -.275, .036), GREEN, "y"); cyl(.027, .016, (0, -.115, .036), GREEN, "y"); cyl(.010, .004, (0, -.306, .036), DARK, "y", bevel=0)
    profile([(-.09, -.010), (.05, -.010), (.05, .010), (-.09, .010)], .034, GRAPHITE, .004)
    grip(.045, -.004, .115); guard(.02, -.008)
    box((.032, .050, .012), (0, .080, -.122), GREEN, bevel=.003)
    for i in range(4): box((.040, .005, .030), (0, .040 + i * .012, .038), DARK, bevel=0)

@item(**GUN)
def line_gun():
    profile([(-.10, .0), (.13, .0), (.13, .060), (.09, .080), (-.10, .080)], .062, CERAMIC, .008)
    cyl(.024, .15, (0, -.165, .042), GRAPHITE, "y"); cyl(.009, .10, (0, -.28, .042), STEEL, "y")
    for i in range(4):
        a = math.pi / 4 + i * math.pi / 2
        c, s = math.cos(a), math.sin(a)
        tube([(0, -.345, .042), (.02 * c, -.340, .042 + .02 * s), (.052 * c, -.300, .042 + .052 * s), (.050 * c, -.272, .042 + .050 * s)], .0065, STEEL)
    cyl(.012, .03, (0, -.335, .042), COPPER, "y")
    cyl(.078, .012, (.032, -.02, -.055), GRAPHITE, "x"); cyl(.078, .012, (-.032, -.02, -.055), GRAPHITE, "x")
    coil(.052, .050, 6, .0055, (0, -.02, -.055), CLOTH, "x"); cyl(.050, .055, (0, -.02, -.055), CLOTH, "x"); cyl(.020, .085, (0, -.02, -.055), GREEN, "x")
    grip(.09, .0, .12)
    tube([(0, -.075, .078), (0, -.06, .125), (0, .07, .125), (0, .085, .078)], .009, GRAPHITE)
    box((.066, .055, .030), (0, .03, .045), GREEN)

# --- Rounds ---
def cartridge(x, y, r, h, case, tip, band=None, z=0):
    cyl(r, h * .66, (x, y, z + h * .33), case, bevel=r * .15); cyl(r * 1.10, h * .05, (x, y, z + h * .03), STEEL, bevel=r * .08)
    cyl(r * .80, h * .30, (x, y, z + h * .81), tip, r2=r * .22, bevel=r * .1)
    if band: cyl(r * 1.03, h * .07, (x, y, z + h * .58), band, bevel=0)
def tray(w, d, h, m=SAGE):
    box((w, d, .008), (0, 0, .004), m, bevel=.002)
    for s in (-1, 1): box((w, .008, h), (0, s * d / 2, h / 2), m, bevel=.002); box((.008, d, h), (s * w / 2, 0, h / 2), m, bevel=.002)

@item()
def halyard_round():
    tray(.118, .078, .040)
    for i in range(5):
        for j in range(3): cartridge(-.044 + i * .022, -.024 + j * .024, .0092, .098, STEEL, COPPER, GREEN)
@item()
def bodkin_round():
    tray(.110, .076, .024, GRAPHITE)
    for i in range(4):
        for j in range(3): cartridge(-.037 + i * .0246, -.024 + j * .024, .0106, .056, CERAMIC, COPPER)
@item()
def longshore_round():
    tray(.120, .056, .046, GRAPHITE)
    for i in range(3): cartridge(-.037 + i * .037, 0, .0150, .165, CERAMIC, COPPER, GREEN)
@item()
def scupper_round():
    for x, y in ((-.030, .012), (.030, .018), (.004, -.034)):
        cyl(.024, .070, (x, y, .052), GREEN); cyl(.0255, .024, (x, y, .012), STEEL); cyl(.020, .004, (x, y, .088), CERAMIC); box((.030, .003, .002), (x, y, .091), GREEN, bevel=0); box((.003, .030, .002), (x, y, .091), GREEN, bevel=0)
    cyl(.024, .070, (.075, -.062, .024), GREEN, turn=(90, 0, 52)); cyl(.0255, .024, (.045, -.0855, .024), STEEL, turn=(90, 0, 52))

# --- Aid, gadgets, key ---
@item()
def stim():
    kw = dict(turn=(90, 0, 60))
    k = math.radians(60)
    def at(d, z=.030): return (d * math.sin(k), -d * math.cos(k), z)
    cyl(.026, .13, at(0), CERAMIC, **kw); cyl(.0275, .045, at(.012), GREEN, **kw); cyl(.022, .040, at(.082), GRAPHITE, **kw); cyl(.012, .022, at(.110), STEEL, **kw)
    cyl(.028, .018, at(-.070), GRAPHITE, **kw); cyl(.017, .026, at(-.088), COPPER, **kw)
    for d in (-.028, -.040, -.052): cyl(.0268, .005, at(d), DARK, bevel=0, **kw)
def astra(file, keep=None):
    def make():
        for o in load(ASTRA / "models" / file, keep): o.matrix_world = Matrix.Rotation(math.pi, 4, "Z") @ o.matrix_world
    make.astra = True
    return make
item("decoy_bell")(astra("gadget_decoy_bell.glb"))
item("fog_pot")(astra("gadget_fog_pot.glb"))
item("limpet_charge", elevation=48)(astra("gadget_limpet_charge.glb"))
item("bandage")(astra("bandage_roll.glb", lambda n: n.startswith("roll")))

@item(**dict(elevation=42, azimuth=20))
def hatch_key():
    cyl(.011, .20, (.01, 0, .016), STEEL, "x")
    box((.034, .13, .026), (-.095, 0, .016), GREEN, bevel=.010); ring(.022, .012, .012, (-.126, 0, .016), GRAPHITE)
    cyl(.017, .030, (-.062, 0, .016), GRAPHITE, "x")
    for x, h in ((.070, .044), (.088, .030), (.104, .044)): box((.012, h, .012), (x, -h / 2, .016), STEEL, bevel=.002)
    box((.05, .034, .003), (-.125, -.075, .003), CERAMIC, (0, 0, 24), .002); tube([(-.126, -.018, .016), (-.130, -.045, .012), (-.118, -.062, .006)], .002, CLOTH)

# --- Packs and what you wear ---
def strap(x, z0, z1, y, m=CLOTH, w=.03): box((w, .014, z1 - z0), (x, y, (z0 + z1) / 2), m, bevel=.004)
@item()
def small_pack():
    box((.25, .11, .19), (0, 0, .10), GREEN, bevel=.022); box((.258, .124, .075), (0, -.003, .165), CERAMIC, bevel=.018)
    for x in (-.065, .065): strap(x, .06, .165, -.062); box((.036, .016, .022), (x, -.066, .105), GRAPHITE)
    tube([(-.125, .0, .16), (-.115, .02, .27), (0, .03, .315), (.115, .02, .27), (.125, .0, .16)], .010, CLOTH)
    slots((0, -.066, .166), 3, (.010, .006, .034), .018)
@item()
def pack():
    box((.27, .15, .36), (0, 0, .20), GREEN, bevel=.030); box((.285, .168, .10), (0, -.002, .355), CERAMIC, bevel=.026)
    box((.20, .06, .15), (0, -.085, .125), GRAPHITE, bevel=.016); box((.205, .066, .034), (0, -.086, .195), CERAMIC, bevel=.008)
    for x in (-.085, .085): strap(x, .20, .36, -.082); box((.040, .018, .024), (x, -.087, .262), GRAPHITE)
    tube([(-.05, .02, .40), (-.04, .02, .44), (.04, .02, .44), (.05, .02, .40)], .009, CLOTH)
    slots((0, -.117, .115), 4, (.012, .006, .060), .024)
    for s in (-1, 1): box((.05, .10, .13), (.155 * s, .0, .12), GREEN, bevel=.014)
@item()
def big_pack():
    pack()
    cyl(.052, .33, (0, -.01, .465), SAGE, "x")
    for x in (-.095, .095): ring(.055, .050, .020, (x, -.01, .465), CLOTH, "x"); 
    for s in (-1, 1):
        box((.075, .13, .27), (.178 * s, 0, .165), CERAMIC, bevel=.016); box((.080, .134, .030), (.178 * s, 0, .215), GRAPHITE, bevel=.006)
        tube([(.115 * s, .06, .02), (.115 * s, .085, .25), (.105 * s, .06, .50)], .010, STEEL)

def vest(plates):
    body = [(-.15, .0), (.15, .0), (.165, .10), (.150, .235), (.115, .285), (.105, .37), (.060, .37), (.045, .305), (-.045, .305), (-.060, .37), (-.105, .37), (-.115, .285), (-.150, .235), (-.165, .10)]
    slab(body, .060, (0, 0, 0), GREEN, "xz", .016); slab([(x * .97, z) for x, z in body], .03, (0, .11, 0), GRAPHITE, "xz", .010)
    for s in (-1, 1): box((.044, .15, .016), (.082 * s, .055, .372), CLOTH, bevel=.004); box((.012, .12, .07), (.160 * s, .055, .085), CLOTH, bevel=.003)
    slab([(-.095, .125), (.095, .125), (.112, .165), (.095, .270), (-.095, .270), (-.112, .165)], .028, (0, -.040, 0), CERAMIC, "xz", .008)
    slots((0, -.0555, .200), 4, (.012, .006, .062), .026)
    for x in (-.082, .082): bolt((x, -.056, .148), .007, "y"); bolt((x, -.056, .250), .007, "y")
    if plates:
        for x in (-.074, 0, .074): box((.066, .030, .090), (x, -.040, .064), CERAMIC, bevel=.008)
        for s in (-1, 1): box((.070, .13, .030), (.120 * s, .01, .345), CERAMIC, (0, 28 * s, 0), .010)
    else:
        for x in (-.074, 0, .074): box((.062, .030, .070), (x, -.038, .060), GRAPHITE, bevel=.008)
item("vest_50", elevation=20, azimuth=26)(lambda: vest(False))
item("vest_75", elevation=20, azimuth=26)(lambda: vest(True))

@item(**dict(elevation=28, azimuth=58))
def quiet_boots():
    for x, dy in ((-.075, .055), (.075, -.02)):
        def part(points, w, m, b): return slab([(y + dy, z) for y, z in points], w, (x, 0, 0), m, "yz", b)
        part([(-.150, .030), (.110, .030), (.112, .270), (.0, .270), (-.012, .160), (-.070, .118), (-.140, .100), (-.158, .070)], .100, GREEN, .020)
        part([(-.165, .0), (.120, .0), (.120, .040), (-.165, .040)], .112, CLOTH, .012)       # felt under the sole
        part([(-.162, .034), (-.075, .034), (-.080, .088), (-.140, .092), (-.162, .070)], .110, CERAMIC, .010)
        part([(-.004, .235), (.118, .235), (.118, .285), (-.004, .285)], .108, GRAPHITE, .010)
        for z, y in ((.150, -.008), (.200, .0)): box((.106, .022, .016), (x, y + dy, z), CLOTH, bevel=.003)
        part([(.085, .06), (.118, .06), (.118, .16), (.085, .16)], .080, CERAMIC, .008)

# --- Gun parts ---
LONG = dict(elevation=24, azimuth=58, fill=0.90)
def thread(y, r): cyl(r, .022, (0, y, 0), COPPER, "y", bevel=.001)
@item(**LONG)
def halyard_barrel_long():
    cyl(.017, .50, (0, -.03, 0), STEEL, "y"); cyl(.030, .17, (0, .14, 0), CERAMIC, "y"); thread(.238, .022); cyl(.026, .065, (0, -.285, 0), GRAPHITE, "y")
    for y in (-.27, -.295): box((.056, .010, .020), (0, y, 0), DARK, bevel=0)
    for i in range(4): cyl(.0325, .010, (0, .085 + i * .034, 0), GRAPHITE, "y", bevel=.001)
@item(**LONG)
def halyard_barrel_muffled():
    cyl(.018, .12, (0, .17, 0), STEEL, "y"); thread(.238, .022); cyl(.042, .30, (0, -.03, 0), GRAPHITE, "y", bevel=.008); cyl(.0435, .10, (0, .02, 0), CERAMIC, "y"); cyl(.014, .004, (0, -.181, 0), DARK, "y", bevel=0)
    for y in (-.06, -.10, -.14): cyl(.043, .006, (0, y, 0), DARK, "y", bevel=0)
def magazine(w, d, h, lean=.020, m=GRAPHITE, foot=GREEN, windows=3, tip=COPPER):
    slab([(-d / 2, h), (d / 2, h), (d / 2 + lean, 0), (-d / 2 + lean, 0)], w, (0, 0, 0), m, "yz", .005)
    box((w + .008, d + .010, .018), (0, lean, .002), foot, bevel=.004)
    for i in range(windows):
        z = h * (.24 + .56 * i / max(windows - 1, 1))
        box((w + .002, d * .42, h * .075), (0, lean * (1 - z / h), z), tip, bevel=0)
    for x in (-.25, .25): cyl(w * .20, d * .72, (x * w, -.002, h + w * .12), COPPER, "y", bevel=.001)
MAG = dict(elevation=24, azimuth=52)
item("halyard_magazine_long", **MAG)(lambda: magazine(.036, .070, .235, .034, CERAMIC, GRAPHITE, 5))
item("halyard_magazine_heavy", **MAG)(lambda: magazine(.050, .084, .150, .016, GRAPHITE, GREEN, 3))
item("bodkin_magazine_long", **MAG)(lambda: magazine(.026, .040, .165, .022, CERAMIC, GRAPHITE, 5))
@item(**MAG)
def bodkin_magazine_breaker():
    magazine(.030, .046, .110, .014, GRAPHITE, GREEN, 2, STEEL)
    cartridge(-.055, -.030, .012, .060, STEEL, DARK, GREEN); cartridge(-.060, .010, .012, .060, STEEL, DARK, GREEN)
def cassette(depth, count, tip):
    box((.080, depth, .090), (0, 0, .050), CERAMIC, bevel=.010); box((.086, depth * .30, .096), (0, depth * .1, .050), GRAPHITE, bevel=.004)
    n = count // 2
    for i in range(n):
        for s in (-1, 1): cyl(.0165, .020, (.019 * s, (i - (n - 1) / 2) * depth / (n + .2), .102), tip, bevel=.002)
    slots((.0405, -depth * .28, .05), 2, (.004, .010, .050), .020, axis=1)
item("scupper_magazine_slug", azimuth=50)(lambda: (cassette(.120, 4, STEEL), cyl(.019, .055, (.085, -.03, .034), GREEN), cyl(.0205, .016, (.085, -.03, .008), STEEL), cyl(.016, .026, (.085, -.03, .074), STEEL, r2=.007)))
item("scupper_magazine_large", azimuth=50)(lambda: cassette(.225, 10, GREEN))
@item(**dict(elevation=26, azimuth=42))
def halyard_sight_magnified():
    cyl(.022, .13, (0, 0, .055), GRAPHITE, "y"); cyl(.031, .050, (0, -.075, .055), CERAMIC, "y", bevel=.004); cyl(.026, .004, (0, -.101, .055), GLASS, "y", bevel=0); cyl(.027, .036, (0, .072, .055), GRAPHITE, "y")
    cyl(.013, .022, (0, .0, .084), GREEN); cyl(.013, .020, (.028, 0, .055), GREEN, "x"); box((.032, .11, .014), (0, 0, .010), STEEL, bevel=.003)
    for y in (-.035, .035): box((.030, .020, .040), (0, y, .030), STEEL, bevel=.003)
@item(**dict(elevation=20, azimuth=28))
def halyard_sight_open():
    # A post between two ears in front, a notch behind.
    box((.050, .150, .014), (0, 0, .007), GRAPHITE, bevel=.003); box((.034, .110, .012), (0, 0, .019), CERAMIC, bevel=.003)
    for s in (-1, 1): slab([(-.012, 0), (.012, 0), (.016, .050), (.002, .056)], .006, (.021 * s, -.055, .018), CERAMIC, "yz", .002); box((.013, .016, .036), (.014 * s, .055, .034), GRAPHITE, bevel=.002)
    cyl(.0032, .042, (0, -.055, .040), COPPER); box((.044, .016, .016), (0, .055, .022), GRAPHITE, bevel=.002); cyl(.010, .012, (.030, .055, .024), GREEN, "x")

@item(**LONG)
def scupper_barrel_choke():
    cyl(.028, .24, (0, .05, 0), STEEL, "y"); thread(.178, .024); cyl(.036, .11, (0, -.115, 0), CERAMIC, "y", r2=.030, bevel=.005); cyl(.019, .004, (0, -.171, 0), DARK, "y", bevel=0)
    for i in range(8):
        a = 2 * math.pi * i / 8
        box((.008, .060, .008), (.034 * math.cos(a), -.112, .034 * math.sin(a)), DARK, (0, -math.degrees(a), 0), 0)
    cyl(.033, .05, (0, .11, 0), GRAPHITE, "y")
@item(**LONG)
def scupper_barrel_short():
    cyl(.030, .13, (0, .0, 0), STEEL, "y"); thread(.075, .025); cyl(.035, .05, (0, .035, 0), GRAPHITE, "y"); cyl(.036, .035, (0, -.062, 0), CERAMIC, "y"); cyl(.022, .004, (0, -.080, 0), DARK, "y", bevel=0)
@item(**LONG)
def halyard_barrel_brake():
    thread(.075, .015); cyl(.021, .05, (0, .045, 0), CERAMIC, "y"); box((.062, .115, .056), (0, -.035, 0), GRAPHITE, bevel=.007)
    for y in (-.004, -.036, -.068): box((.064, .016, .028), (0, y, 0), DARK, bevel=0)
STOCK = dict(elevation=16, azimuth=74, fill=0.88)
@item(**STOCK)
def scupper_stock_heavy():
    profile([(-.13, .055), (.12, .060), (.12, -.085), (.075, -.085), (.02, -.020), (-.13, -.005)], .054, CERAMIC, .010); box((.060, .034, .160), (0, .135, -.012), RUBBER, bevel=.008)
    profile([(-.02, .062), (.09, .062), (.09, .084), (-.02, .084)], .044, GREEN); box((.060, .06, .040), (0, .075, .010), GRAPHITE, bevel=.004); cyl(.022, .035, (0, -.145, .026), STEEL, "y")
@item(**STOCK)
def scupper_stock_folding():
    for z in (.045, -.015): tube([(0, -.12, .030 if z > 0 else .010), (0, -.05, z), (0, .12, z + (0 if z > 0 else -.045))], .010, STEEL)
    box((.044, .026, .140), (0, .128, -.010), RUBBER, bevel=.008); box((.048, .050, .062), (0, -.125, .020), GRAPHITE, bevel=.006); cyl(.014, .060, (0, -.125, .020), COPPER, "x"); box((.032, .040, .060), (0, .02, .012), GREEN, bevel=.005)
@item(**LONG)
def bodkin_barrel_long():
    cyl(.012, .23, (0, 0, 0), STEEL, "y"); cyl(.019, .060, (0, .055, 0), CERAMIC, "y"); thread(.112, .013); cyl(.017, .030, (0, -.105, 0), GRAPHITE, "y")
    box((.006, .012, .014), (0, -.105, .020), GREEN, bevel=.001)
@item(**LONG)
def bodkin_barrel_muffled():
    thread(.090, .012); cyl(.012, .03, (0, .070, 0), STEEL, "y"); box((.044, .125, .046), (0, -.008, 0), GRAPHITE, bevel=.009); box((.047, .036, .049), (0, .020, 0), CERAMIC, bevel=.006); cyl(.009, .004, (0, -.071, 0), DARK, "y", bevel=0)
    for y in (-.022, -.038, -.054): box((.046, .005, .030), (0, y, 0), DARK, bevel=0)

# Parts that were never drawn here: only from their models (--parts).
def from_model(): raise SystemExit("this part has no drawing here: give --parts a folder with its model")
from_model.astra = False
for name, view in {"donkey_magazine_large": MAG, "windlass_magazine_large": MAG, "sprat_magazine_long": MAG, "kedge_barrel_short": LONG,
                   "gaff_magazine_light": MAG, "fid_magazine_ram": MAG, "bollard_magazine_crowd": MAG, "windlass_magazine_dart": MAG, "longshore_barrel_rail": LONG,
                   "sprat_barrel_scatter": LONG, "kedge_barrel_far": LONG, "donkey_stock_brace": STOCK, "keelson_sight_deep": LONG}.items():
    ITEMS[name] = (from_model, view)

def main():
    global ASTRA
    p = argparse.ArgumentParser()
    p.add_argument("--out", type=pathlib.Path, required=True)
    p.add_argument("--only", default="")
    p.add_argument("--astra", type=pathlib.Path)
    p.add_argument("--parts", type=pathlib.Path, help="folder with a model per gun part, <id>.glb: used instead of those below")
    p.add_argument("--size", type=int, default=256)
    a = p.parse_args()
    ASTRA = a.astra
    only = set(filter(None, a.only.split(",")))
    a.out.mkdir(parents=True, exist_ok=True)
    if ASTRA and not only:
        for f in sorted((ASTRA / "icons").glob("icon_*.png")): shutil.copy(f, a.out / f.name)
    for name, (make, view) in ITEMS.items():
        if (only and name not in only) or (getattr(make, "astra", False) and not ASTRA): continue
        # A gun part comes in tiers, each with a model: the others are pictured like the one named here.
        for tier in ("", "_1", "_3"):
            model = a.parts / f"{name}{tier}.glb" if a.parts else None
            if tier and not (model and model.exists()): continue
            reset()
            if model and model.exists(): load(model)
            else: make()
            picture((a.out / f"icon_{name}{tier}.png").resolve(), a.size, **{"azimuth": 30, **view})

if __name__ == "__main__":
    main()
