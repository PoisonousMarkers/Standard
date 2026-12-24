"""Twelve things that lie about, as the makers of the guns and robots would have made them: assets/models/props/item_<id>.glb.

  python tools/items/models.py OUT_FOLDER [id ...]     (a Python with bpy 5, numpy, scipy and Pillow; TH=2: two threads)

Same way of building as tools/containers: bevelled pieces in game axes (metres, +Y up, the front is -Z) with one baked
picture of 768 in colour, roughness and relief. The look is the Halyard's and the Bulwark's: flat white ceramic with cut
corners, graphite under it, thin black seams, small sunk screws, one engraved mark. Each thing fills the same box as the
model it replaced (SIZE), stands on y = 0 and is one node with its file's name. icons.py takes the pictures.

Colours: violet is for cores, amber for weak points, blue for the player and the ways out. What is lit here is pale green-white,
like the lamps on the guns.
"""
import math, os, sys
import bpy, bmesh
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage as nd

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '../containers'))
import paint as PT
import build as box_maker

FONT = os.path.join(HERE, '../../assets/fonts/Barlow-SemiBold.ttf')
# What a piece is made of: numbers of paint.py's table, with these colours.
DARK, STEEL, RUBBER, SHELL, COPPER, BLACK, GLASS, LIT, SAND, GRAPHITE = 0, 2, 3, 5, 6, 8, 9, 10, 11, 12
PAINT = {
    DARK: ('#24272a', '#54585a', .60, .15, .5, 'paint'), GRAPHITE: ('#363a3e', '#74787a', .50, .45, .6, 'steel'),
    STEEL: ('#8d9092', '#b4b6b5', .34, .9, .5, 'steel'), RUBBER: ('#1f2224', '#3a3e40', .80, 0, .3, 'rubber'),
    SHELL: ('#c9c7bb', '#a19e93', .46, 0, .42, 'paint'), COPPER: ('#9a5838', '#c98a62', .34, .85, .5, 'copper'),
    BLACK: ('#0e1012', '#24272a', .82, 0, .2, 'rubber'), GLASS: ('#0f1c20', '#0f1c20', .12, 0, 0, 'glass'),
    LIT: ('#a9efdc', '#a9efdc', .35, 0, 0, 'glass'), SAND: ('#a3937a', '#c2b59c', .72, 0, .35, 'paint'),
}
INK, PALE_INK, GLOW = '#15181a', '#c9c7bb', '#a9efdc'
# Width, height and depth of the first models. The town sets them out by these.
SIZE = {
    'bolts': (.24, .09, .19), 'wiring': (.24, .09, .19), 'copper_cable': (.30, .11, .24), 'pump_valve': (.23, .20, .23),
    'battery': (.18, .16, .18), 'gun_barrels': (.24, .22, .24), 'power_cell': (.19, .29, .19), 'books': (.20, .16, .15),
    'tools': (.28, .21, .20), 'tinned_food': (.17, .13, .13), 'weapon_drawing': (.29, .05, .21), 'workshop_drawing': (.29, .05, .21),
}
FRONT, SIDE, TOP = (0, 0, -1), (-1, 0, 0), (0, 1, 0)  # the three faces an icon shows


class Kit(box_maker.Kit):
    def __init__(self, name):
        super().__init__()
        self.node, self.marks = name, []

    def prism(self, outline, a, b, axis='y', cls=SHELL, bevel=.002, seg=1):
        """An outline pushed from a to b. Its two numbers are x,z for axis y, x,y for axis z, and z,y for axis x."""
        lift = {'y': lambda p, t: (p[0], t, p[1]), 'z': lambda p, t: (p[0], p[1], t), 'x': lambda p, t: (t, p[1], p[0])}[axis]
        bm = bmesh.new()
        lo, hi = ([bm.verts.new(lift(p, t)) for p in outline] for t in (a, b))
        bm.faces.new(lo), bm.faces.new(hi)
        for i in range(len(outline)):
            j = (i + 1) % len(outline)
            bm.faces.new((lo[i], lo[j], hi[j], hi[i]))
        if bevel:
            bmesh.ops.bevel(bm, geom=list(bm.edges), offset=bevel, segments=seg, profile=.5, affect='EDGES', clamp_overlap=True)
        return self.add(bm, cls)

    def ring(self, at, axis, r, inner, half, cls=GRAPHITE, n=24, c=.0015):
        """A ring of 2 * half thick around an axis through `at`."""
        bm = self.lathe([(inner, -half), (r - c, -half), (r, -half + c), (r, half - c), (r - c, half), (inner, half)], cls, n, smooth=40)
        bm.transform(Matrix.Translation(at) @ Vector(axis).to_track_quat('Y', 'Z').to_matrix().to_4x4())
        return bm

    def turned(self, since, matrix):
        for bm, *_ in self.pieces[since:]:
            bm.transform(matrix)

    # --- what is engraved or printed: pictures laid on a face, 4 dots a millimetre ---
    def mark(self, at, n, size, draw, colour=INK, up=None, cut=.5, reach=.004, classes=None):
        """draw(d, s): on an empty sheet of `size` metres, s dots a metre, first line at the top."""
        s = 4000
        im = Image.new('L', (max(int(size[0] * s), 2), max(int(size[1] * s), 2)), 0)
        draw(ImageDraw.Draw(im), s)
        up = up or ((0, 0, 1) if abs(n[1]) > .9 else (0, 1, 0))
        self.marks.append((np.asarray(im, np.float32) / 255, s, np.array(at, float), np.array(n, float), np.array(up, float), colour, cut, reach, classes))

    def text(self, words, at, n, height, colour=INK, **kw):
        font = ImageFont.truetype(FONT, 400)
        x0, y0, x1, y1 = font.getbbox(words)
        w = height * (x1 - x0) / (y1 - y0)

        def draw(d, s):
            f = ImageFont.truetype(FONT, int(400 * height * s / (y1 - y0)))
            b = f.getbbox(words)
            d.text((-b[0], -b[1]), words, 255, font=f)
        self.mark(at, n, (w + .001, height + .001), draw, colour, **kw)

    def lines(self, at, n, size, paths, wide=.0011, colour=INK, **kw):
        """Paths in metres from the middle of the sheet, x to the right and y up as you look at it."""
        def draw(d, s):
            for p in paths:
                q = [((x + size[0] / 2) * s, (size[1] / 2 - y) * s) for x, y in p]
                d.line(q, 255, max(int(wide * s), 1), joint='curve')
        self.mark(at, n, size, draw, colour, **kw)

    def spots(self, at, n, size, points, r=.0032, colour=INK, **kw):
        """Sunk screws."""
        def draw(d, s):
            for x, y in points:
                X, Y = (x + size[0] / 2) * s, (size[1] / 2 - y) * s
                d.ellipse((X - r * s, Y - r * s, X + r * s, Y + r * s), 255)
        self.mark(at, n, size, draw, colour, **kw)

    def bars(self, at, n, size, rects, colour=INK, **kw):
        """Filled boxes: x, y of the middle, width, height."""
        def draw(d, s):
            for x, y, w, h in rects:
                X, Y = (x + size[0] / 2) * s, (size[1] / 2 - y) * s
                d.rounded_rectangle((X - w * s / 2, Y - h * s / 2, X + w * s / 2, Y + h * s / 2), min(w, h) * s * .3, 255)
        self.mark(at, n, size, draw, colour, **kw)


def cut(w, h, c, x=0, y=0):
    """An upright rectangle with cut corners, about (x, y); w and h are half sizes."""
    return [(x - w + c, y - h), (x + w - c, y - h), (x + w, y - h + c), (x + w, y + h - c), (x + w - c, y + h), (x - w + c, y + h), (x - w, y + h - c), (x - w, y - h + c)]


# --- The twelve -------------------------------------------------------------------------------
def bolts(k):
    """Four big lock bolts in a cradle."""
    k.prism(cut(.1165, .095, .016), 0, .030, 'y', GRAPHITE, .004)
    for s in (-1, 1):                                                   # white rails along the sides
        k.prism([(s * .120, -.078), (s * .108, -.094), (s * .100, -.094), (s * .100, .094), (s * .108, .094), (s * .120, .078)], .010, .070, 'y', SHELL, .003)
        k.box(-.101, .101, .026, .057, s * .060 - .009, s * .060 + .009, SHELL, .003)
    for i, x in enumerate((-.074, -.0247, .0247, .074)):
        y = .066
        k.cyl((x, y, -.050), (x, y, .080), .0145, STEEL, 12)
        for z in np.arange(-.010, .080, .0125):                              # thread
            k.cyl((x, y, z), (x, y, z + .006), .0178, STEEL, 12, r2=.0145)
        k.cyl((x, y, -.056), (x, y, -.048), .0235, GRAPHITE, 14)         # collar
        k.cyl((x, y, -.095), (x, y, -.056), .0240, STEEL, 6, bev=.003)
        k.cyl((x, y, -.0956), (x, y, -.090), .0125, BLACK, 6)
    k.text('M24', (0, .015, -.095), FRONT, .012, PALE_INK, cut=.2)
    k.lines((-.120, .036, 0), SIDE, (.17, .04), [[(-.066, .006), (.066, .006)]])
    k.spots((-.120, .034, 0), SIDE, (.17, .05), [(-.058, -.010), (.058, -.010)])
    k.bars((-.120, .024, 0), SIDE, (.05, .02), [(-.012, 0, .004, .012), (0, 0, .004, .012), (.012, 0, .004, .012)])


def wiring(k):
    """A made-up loom: many wires between two plugs."""
    def plug(x, z0, z1):
        k.prism(cut(.043, .024, .008, x, .030), z0, z1, 'z', SHELL, .003)
        k.prism(cut(.035, .017, .005, x, .030), z0 + .002, z0 - .014, 'z', GRAPHITE, .002)
        k.prism(cut(.029, .0115, .003, x, .030), z0 - .0135, z0 - .0146, 'z', BLACK, 0)
        for i in range(4):
            for j in (-1, 1):
                k.cyl((x - .0195 + i * .013, .030 + j * .0052, z0 - .012), (x - .0195 + i * .013, .030 + j * .0052, z0 - .0205), .0033, COPPER, 6)
        k.prism(cut(.037, .019, .006, x, .030), z1 - .002, z1 + .012, 'z', RUBBER, .003)
    plug(-.075, -.074, -.028), plug(.075, -.074, -.028)
    kinds = (GRAPHITE, SHELL, RUBBER, SHELL, GRAPHITE, SAND)
    for i in range(6):
        r = .102 - i * .0105                                             # nested bows from plug to plug
        x0 = -.075 - .0265 + i * .0105
        y = .030 + (.007 if i % 2 else -.007)
        pts = [(x0, y, -.020), (x0, y + .002, .000)]
        for a in np.linspace(math.pi, 0, 15):
            pts.append((r * math.cos(a), y + .036 * math.sin(a) ** 2, .004 + r * .82 * math.sin(a)))
        pts += [(-x0, y + .002, .000), (-x0, y, -.020)]
        k.pipe(pts, .0068, kinds[i], 7)
    k.box(-.018, .018, .042, .090, .030, .097, SHELL, .005)              # the clamp in the middle of the bow, on its foot
    k.box(-.0205, .0205, .052, .078, .040, .047, GRAPHITE, .002), k.box(-.0205, .0205, .052, .078, .080, .087, GRAPHITE, .002)
    k.box(-.014, .014, .000, .046, .036, .091, GRAPHITE, .003)
    for x, t in ((-.075, 'A'), (.075, 'B')):
        k.text(t, (x + .020, .054, -.052), TOP, .020)
        k.bars((x - .012, .054, -.052), TOP, (.05, .04), [(0, .009, .030, .0035), (0, 0, .030, .0035), (0, -.009, .030, .0035)])
    k.spots((0, .090, .0635), TOP, (.05, .06), [(0, 0)], .0045)


def copper_cable(k):
    """Bright copper in white clamps, one end in a sleeve."""
    n, turns, R, w = 26, 4, .098, .0105
    for t in range(turns):
        y = .016 + t * .0205
        r = R
        bm = k.lathe([(r + w * math.cos(a), y + w * math.sin(a)) for a in np.linspace(0, math.tau, 8, endpoint=False)], COPPER if t else RUBBER, 30, smooth=70)
    for a in (150, 270, 30):                                             # clamps; none hides the front of the coil
        a = math.radians(a)
        since = len(k.pieces)
        k.prism([(.078, .002), (.116, .002), (.121, .010), (.121, .080), (.112, .092), (.084, .092), (.076, .082), (.076, .010)], -.016, .016, 'z', SHELL, .003)
        k.box(.070, .124, .038, .050, -.0185, .0185, GRAPHITE, .002)
        k.turned(since, Matrix.Rotation(a, 4, 'Y'))
    k.pipe([(-.020, .036, .095), (.030, .036, .101), (.080, .036, .106)], .0125, RUBBER, 9)       # the other end, capped
    k.cyl((.078, .036, .106), (.140, .036, .106), .0165, SHELL, 12, bev=.002), k.cyl((.139, .036, .106), (.150, .036, .106), .0125, GRAPHITE, 12, bev=.002)
    # the end that leaves the coil at the front: black sleeve, white collar, bare strands
    k.pipe([(.030, .078, -.093), (-.010, .079, -.099), (-.055, .084, -.103), (-.088, .090, -.104)], .0125, RUBBER, 9)
    k.cyl((-.086, .090, -.104), (-.112, .0935, -.104), .0165, SHELL, 12, bev=.002)
    k.cyl((-.112, .0935, -.104), (-.116, .094, -.104), .0135, GRAPHITE, 12)
    for i in range(6):
        c, s = .0062 * math.cos(i * math.tau / 6), .0062 * math.sin(i * math.tau / 6)
        k.cyl((-.114, .094 + c, -.104 + s), (-.150, .097 + c, -.104 + s), .0034, COPPER, 6)
    k.cyl((-.114, .094, -.104), (-.150, .097, -.104), .0034, COPPER, 6)


def pump_valve(k):
    """A pipe joint with its own motor on top."""
    y = .070
    k.cyl((-.080, y, 0), (.080, y, 0), .050, SHELL, 20)
    for s in (-1, 1):
        k.ring((s * .101, y, 0), (1, 0, 0), .070, .040, .013, GRAPHITE, 24, .003)
        k.ring((s * .112, y, 0), (1, 0, 0), .050, .038, .0045, STEEL, 24)
        k.cyl((s * .070, y, 0), (s * .092, y, 0), .0385, BLACK, 20)
        k.cyl((s * .080, y, 0), (s * .088, y, 0), .058, DARK, 20)
        for i in range(6):
            a = i * math.tau / 6 + .52
            k.cyl((s * .112, y + .060 * math.sin(a), .060 * math.cos(a)), (s * .1165, y + .060 * math.sin(a), .060 * math.cos(a)), .0062, STEEL, 6)
    k.prism(cut(.056, .058, .018), .010, .118, 'y', SHELL, .004)        # the body round the seat
    k.box(-.050, .050, 0, .014, -.115, .115, GRAPHITE, .004)              # its foot
    for x in (-.034, .034):
        k.cyl((x, .012, -.100), (x, .019, -.100), .0075, STEEL, 6)
    k.prism(cut(.050, .052, .016), .116, .128, 'y', BLACK, .001)
    k.prism(cut(.060, .072, .020), .127, .180, 'y', SHELL, .005)        # the motor
    k.prism(cut(.046, .056, .014), .179, .190, 'y', GRAPHITE, .003)
    for i in range(5):
        k.box(-.036, .036, .186, .200, -.040 + i * .0185, -.034 + i * .0185 + .003, GRAPHITE, .0015)
    k.box(-.030, .030, .138, .170, -.0755, -.066, GRAPHITE, .003)         # how far it is open
    k.box(-.023, .023, .147, .161, -.0772, -.070, GLASS, .001)
    k.bars((0, .154, -.0772), FRONT, (.05, .02), [(-.0145 + i * .0098, 0, .0066, .0085) for i in range(3)], GLOW, cut=0)
    k.lines((0, .063, -.058), FRONT, (.12, .11), [[(-.038, .024), (.038, .024)]])
    k.text('SLUICE 40', (0, .052, -.058), FRONT, .0092)
    k.spots((0, .063, -.058), FRONT, (.12, .12), [(-.030, .036), (.030, .036), (-.030, -.034), (.030, -.034)])
    k.lines((-.060, .154, 0), SIDE, (.12, .06), [[(-.052, 0), (.052, 0)]])
    k.spots((-.060, .154, 0), SIDE, (.12, .06), [(-.040, .012), (.040, .012), (-.040, -.013), (.040, -.013)])


def battery(k):
    """A low block with two sunk contacts and its charge on the front."""
    k.prism(cut(.090, .090, .020), 0, .018, 'y', GRAPHITE, .004)
    k.prism(cut(.080, .080, .016), .016, .130, 'y', DARK, .002)
    for i in range(5):                                                    # cooling ribs, seen between the shells
        k.prism(cut(.0845, .0845, .017), .026 + i * .020, .034 + i * .020, 'y', GRAPHITE, .001)
    for s in (-1, 1):                                                     # two white shells, open in the middle of the sides
        k.prism([(s * .090, -.070), (s * .070, -.090), (s * .022, -.090), (s * .022, .090), (s * .070, .090), (s * .090, .070)], .016, .136, 'y', SHELL, .004)
        k.box(s * .058, s * .028, .134, .1455, -.056, .056, GRAPHITE, .003)
        k.box(s * .052, s * .034, .144, .1475, -.048, .010, COPPER, .001)
    k.box(-.0205, .0205, .020, .1315, -.0865, .0865, GRAPHITE, .003)
    k.box(-.014, .014, .034, .118, -.0905, -.084, GLASS, .002)
    k.bars((0, .076, -.0905), FRONT, (.03, .09), [(0, -.030 + i * .020, .018, .012) for i in range(3)], GLOW, cut=0)
    k.bars((0, .076, -.0905), FRONT, (.03, .09), [(0, .030, .018, .012)], '#31504c', cut=0)
    k.pipe([(0, .126, -.050), (0, .150, -.044), (0, .154, -.034), (0, .154, .034), (0, .150, .044), (0, .126, .050)], .006, RUBBER, 8)
    k.text('24 V', (.047, .110, -.090), FRONT, .012)
    k.spots((0, .076, -.090), FRONT, (.18, .12), [(-.060, .046), (-.034, -.046), (.034, -.046)], .0034)
    k.lines((-.090, .076, 0), SIDE, (.18, .12), [[(-.066, .030), (.066, .030)]])
    k.bars((-.090, .060, 0), SIDE, (.14, .08), [(-.030 + i * .012, 0, .0045, .040) for i in range(6)])
    k.spots((-.090, .076, 0), SIDE, (.18, .12), [(-.056, .046), (.056, .046)], .0034)


def gun_barrels(k):
    """The turning bundle out of a Drover's gun."""
    k.ring((0, .010, 0), (0, 1, 0), .120, .050, .010, GRAPHITE, 30, .004)
    k.cyl((0, .002, 0), (0, .150, 0), .034, DARK, 14)
    k.cyl((0, .018, 0), (0, .050, 0), .104, SHELL, 12, r2=.096, bev=.003)
    for i in range(6):
        a = i * math.tau / 6 + .26
        x, z = .064 * math.sin(a), .064 * math.cos(a)
        k.cyl((x, .048, z), (x, .185, z), .0225, GRAPHITE, 14)
        k.ring((x, .200, z), (0, 1, 0), .0262, .0150, .020, GRAPHITE, 14, .003)
        k.cyl((x, .184, z), (x, .204, z), .0155, BLACK, 12)
        k.ring((x, .1815, z), (0, 1, 0), .0275, .020, .0025, STEEL, 14, .001)
        b = a + math.pi / 6                                              # lugs of the ring
        k.cyl((.108 * math.sin(b), .018, .108 * math.cos(b)), (.108 * math.sin(b), .0245, .108 * math.cos(b)), .0065, STEEL, 6)
    pts = []                                                              # the clamp: a white collar that follows the barrels
    for i in range(6):
        a = i * math.tau / 6 + .26
        for d, r in ((-.27, .098), (.27, .098)):
            pts.append((r * math.sin(a + d), r * math.cos(a + d)))
    k.prism(pts, .092, .138, 'y', SHELL, .003)
    k.prism([(x * 1.012, z * 1.012) for x, z in pts], .112, .118, 'y', BLACK, 0)
    for i in range(6):
        a = i * math.tau / 6 + .26
        n = (math.sin(a), 0, math.cos(a))
        at = (n[0] * .0945, .103, n[2] * .0945)
        k.spots(at, n, (.05, .04), [(-.017, 0), (.017, 0)], .0030, reach=.003)
    a = 3 * math.tau / 6 + .26
    n = (math.sin(a), 0, math.cos(a))
    k.text('ROTOR 6', (n[0] * .0945, .128, n[2] * .0945), n, .010, reach=.003)


def power_cell(k):
    """A tall cell: white caps and corner shells round a lit column."""
    k.prism(cut(.095, .095, .026), 0, .052, 'y', SHELL, .005)
    k.prism(cut(.095, .095, .026), .206, .252, 'y', SHELL, .005)
    k.prism(cut(.080, .080, .022), .050, .208, 'y', BLACK, 0)
    k.cyl((0, .050, 0), (0, .208, 0), .072, GLASS, 20)
    for sx in (-1, 1):
        for sz in (-1, 1):                                                # the four corner posts
            k.prism([(sx * .092, sz * .046), (sx * .092, sz * .070), (sx * .070, sz * .092), (sx * .046, sz * .092), (sx * .046, sz * .080), (sx * .080, sz * .046)], .046, .212, 'y', GRAPHITE, .003)
    for y in (.076, .108, .140, .172):                                    # lit plates in the column
        k.prism(cut(.0825, .0825, .024), y, y + .013, 'y', LIT, .001)
    k.prism(cut(.074, .074, .018), .250, .261, 'y', GRAPHITE, .003)
    k.pipe([(-.052, .256, 0), (-.050, .276, 0), (-.040, .2835, 0), (.040, .2835, 0), (.050, .276, 0), (.052, .256, 0)], .0065, RUBBER, 8)
    for z in (-.046, .046):
        k.cyl((0, .259, z), (0, .268, z), .014, COPPER, 14, bev=.002)
        k.ring((0, .262, z), (0, 1, 0), .019, .014, .003, STEEL, 14, .001)
    k.text('CELL 3', (.0, .230, -.095), FRONT, .016)
    k.bars((0, .024, -.095), FRONT, (.14, .04), [(-.024 + i * .012, 0, .005, .018) for i in range(5)])
    k.spots((0, .230, -.095), FRONT, (.18, .04), [(-.056, 0), (.056, 0)]), k.spots((0, .026, -.095), FRONT, (.18, .04), [(-.056, 0), (.056, 0)])
    k.spots((-.095, .230, 0), SIDE, (.18, .04), [(-.056, 0), (.056, 0)]), k.spots((-.095, .026, 0), SIDE, (.18, .04), [(-.056, 0), (.056, 0)])
    k.lines((-.095, .230, 0), SIDE, (.18, .04), [[(-.040, 0), (.040, 0)]])


def slate(k, w, d, y, h, screen, lip=.012):
    """A flat reader: a graphite tub, a white rim and dark glass. The hand holds it at the left."""
    k.prism(cut(w, d, .012), y, y + h * .55, 'y', GRAPHITE, .002)
    k.prism(cut(w * .985, d * .98, .012), y + h * .5, y + h, 'y', SHELL, .002)
    x0, x1, z0, z1 = screen
    k.box(x0, x1, y + h * .6, y + h + .0008, z0, z1, GLASS, .0008)


def books(k):
    """Five slates in a stand."""
    h, step = .021, .0285
    for i in range(5):
        since = len(k.pieces)
        y = .010 + i * step
        slate(k, .088, .068, 0, h, (-.070, .046, -.054, .054))
        shift = (.004, -.003, .002, -.004, 0)[i]
        k.turned(since, Matrix.Translation((shift, y, -shift * .8)))
        k.bars((shift, y + h * .75, -.068 - shift * .8), FRONT, (.14, .02), [(-.045, 0, .030, .0045)], reach=.005)
        k.bars((shift, y + h * .75, -.068 - shift * .8), FRONT, (.14, .02), [(.056, 0, .006, .006)], GLOW, cut=0, reach=.005)
    k.prism(cut(.100, .075, .014), 0, .012, 'y', GRAPHITE, .003)
    for x, z in ((.0, .071), (.094, 0), (-.094, .030)):                   # what holds the stack
        a, b = ((.030, .0045) if z > .05 else (.0055, .018))
        k.box(x - a, x + a, 0, .156, z - b, z + b, SHELL, .002)
    y = .010 + 4 * step + h + .0008
    k.lines((.0, y, 0), TOP, (.15, .12), [[(-.034, .040 - i * .0135), ((.010, .032, .020, .034, -.004)[i], .040 - i * .0135)] for i in range(5)], .0034, GLOW, cut=0, classes=(GLASS,))
    k.lines((.0, y, 0), TOP, (.15, .12), [[(-.034, -.034), (-.014, -.020), (.004, -.036), (.022, -.026), (.056, -.040)]], .003, GLOW, cut=0, classes=(GLASS,))
    k.bars((0, y, 0), TOP, (.15, .12), [(.056, .030, .018, .022)], GLOW, cut=0, classes=(GLASS,))
    k.spots((.067, y, 0), TOP, (.03, .12), [(0, 0)], .0065, classes=(SHELL,)), k.bars((.067, y, 0), TOP, (.03, .12), [(0, .036, .004, .020)], classes=(SHELL,))


def tools(k):
    """A carrying case, with what you reach for first docked in the front."""
    k.prism(cut(.132, .080, .014, 0, .080), -.082, .0965, 'z', DARK, .003)
    k.prism(cut(.137, .088, .014, 0, .004), .000, .036, 'y', GRAPHITE, .005)
    for s in (-1, 1):                                                     # white ends
        k.prism([(-.094, .020), (-.094, .128), (-.074, .150), (.080, .150), (.100, .128), (.100, .020), (.086, .008), (-.080, .008)], s * .140, s * .104, 'x', SHELL, .005)
    k.prism([(-.090, .124), (-.066, .152), (.074, .152), (.098, .124)], -.1045, .1045, 'x', SHELL, .004)   # the lid
    k.box(-.1045, .1045, .117, .1245, -.0905, .096, BLACK, .001)
    k.pipe([(-.066, .148, .004), (-.064, .186, .004), (-.050, .2015, .004), (.050, .2015, .004), (.064, .186, .004), (.066, .148, .004)], .0085, RUBBER, 9)
    for s in (-1, 1):
        k.box(s * .066 - .012, s * .066 + .012, .148, .162, -.012, .020, GRAPHITE, .003)
    z, since = -.092, len(k.pieces)
    # a spanner
    k.prism([(.062, .034), (.078, .034), (.078, .082), (.088, .092), (.088, .114), (.080, .114), (.080, .100), (.060, .100), (.060, .114), (.052, .114), (.052, .092), (.062, .082)], z - .006, z + .010, 'z', STEEL, .002)
    # a powered driver: white grip, steel bit
    k.cyl((.012, .030, z), (.012, .078, z), .0165, SHELL, 12, bev=.003)
    k.cyl((.012, .076, z), (.012, .086, z), .0130, GRAPHITE, 12)
    k.cyl((.012, .086, z), (.012, .113, z), .0060, STEEL, 6)
    k.cyl((.012, .044, z), (.012, .052, z), .0172, COPPER, 12)
    # cutters: two dark grips, one jaw
    for s in (-1, 1):
        k.pipe([(-.052 + s * .0125, .028, z), (-.052 + s * .0145, .050, z), (-.052 + s * .005, .078, z)], .0072, RUBBER, 7)
        k.prism([(-.052 + s * .001, .076), (-.052 + s * .014, .080), (-.052 + s * .013, .096), (-.052 + s * .001, .114)], z - .006, z + .006, 'z', STEEL, .002)
    k.turned(since, Matrix.Translation((0, .028, 0)) @ Matrix.Diagonal((1.12, 1.12, 1, 1)) @ Matrix.Translation((0, -.028, 0)))
    k.box(-.092, .092, .053, .064, z - .0015, z + .012, GRAPHITE, .002)
    k.box(-.104, .104, .010, .036, -.100, -.080, GRAPHITE, .004)          # the ledge they stand in
    k.lines((-.140, .080, 0), SIDE, (.20, .14), [[(-.094, .036), (.094, .036)]])
    k.text('KIT 7', (-.140, .074, 0), SIDE, .020)
    k.spots((-.140, .080, 0), SIDE, (.20, .15), [(-.066, .050), (.060, .050), (-.066, -.050), (.070, -.050)], .0036)
    k.lines((0, .152, .003), TOP, (.21, .16), [[(-.100, -.040), (.100, -.040)]])


def meal(d, s):
    """Knife, bowl and fork: food, whatever your language."""
    w, h = .046 * s, .037 * s
    X = lambda v: v * s
    d.pieslice((w * .24, h * -.02, w * .76, h * .98), 0, 180, 255)
    d.rectangle((w * .20, h * .40, w * .80, h * .50), 255)
    for x in (.36, .50, .64):                                             # steam
        d.line([(w * x, h * .30), (w * (x + .03), h * .20), (w * (x - .02), h * .11), (w * (x + .02), h * .02)], 255, int(X(.0024)), joint='curve')
    d.rounded_rectangle((w * .91, h * .02, w * .99, h * .98), X(.002), 255)
    for x in (.0, .055, .11):
        d.rectangle((w * x, h * .02, w * (x + .03), h * .32), 255)
    d.rectangle((0, h * .30, w * .14, h * .40), 255), d.rounded_rectangle((w * .035, h * .36, w * .105, h * .98), X(.002), 255)


def tinned_food(k):
    """Two sealed ration tubs, a tall one and a low one, with pull lids."""
    for x, z, w, d, h in ((.0415, .006, .0435, .058, .130), (-.043, -.012, .042, .053, .098)):
        k.prism(cut(w - .003, d - .003, .013, x, z), 0, .012, 'y', GRAPHITE, .003)
        k.prism(cut(w - .001, d - .001, .014, x, z), .010, h - .017, 'y', SHELL, .003)
        k.prism(cut(w, d, .0145, x, z), .024, h - .036, 'y', SAND, .001)
        k.prism(cut(w - .005, d - .005, .012, x, z), h - .018, h - .013, 'y', BLACK, 0)
        k.prism(cut(w, d, .0145, x, z), h - .014, h - .004, 'y', GRAPHITE, .0025)
        k.prism(cut(w - .010, d - .010, .009, x, z), h - .005, h - .0022, 'y', STEEL, .001)
        k.pipe([(x - .013, h - .003, z - d * .10), (x - .013, h - .0015, z - d * .55), (x - .008, h - .0015, z - d * .66), (x + .008, h - .0015, z - d * .66), (x + .013, h - .0015, z - d * .55), (x + .013, h - .003, z - d * .10)], .0026, GRAPHITE, 6)
    k.mark((-.043, .043, -.065), FRONT, (.046, .037), meal, INK, cut=.2)
    k.text('24 H', (.044, .076, -.052), FRONT, .015)
    k.bars((.044, .052, -.052), FRONT, (.07, .03), [(0, .008, .046, .0035), (0, 0, .046, .0035), (-.008, -.008, .030, .0035)])
    k.mark((-.085, .043, -.012), SIDE, (.046, .037), meal, INK, cut=.2)


def plan(k, name, glow, drawing):
    """One broad slate that stands on its back foot, its drawing lit."""
    since = len(k.pieces)
    slate(k, .145, .104, 0, .017, (-.112, .131, -.088, .088))
    for z in (-.075, .075):                                               # rubber corners
        k.box(.1465, .1330, -.0006, .0180, z - .030, z + .030, RUBBER, .003)
    k.box(-.1460, -.120, -.0006, .0185, -.052, .052, GRAPHITE, .003)      # where a hand holds it
    tilt = Matrix.Translation((0, .0012, -.104)) @ Matrix.Rotation(math.radians(-8.6), 4, 'X') @ Matrix.Translation((0, 0, .104))
    k.turned(since, tilt)
    n, up = tilt.to_3x3() @ Vector((0, 1, 0)), tilt.to_3x3() @ Vector((0, 0, 1))
    at = lambda x, z, y=.0178: tuple(tilt @ Vector((x, y, z)))
    k.box(-.100, .100, 0, .026, .070, .098, GRAPHITE, .004)
    kw = dict(up=tuple(up), cut=0, reach=.003, classes=(GLASS,))
    drawing(lambda paths, wide=.0026: k.lines(at(.0095, 0), tuple(n), (.24, .175), paths, wide, glow, **kw),
            lambda rects: k.bars(at(.0095, 0), tuple(n), (.24, .175), rects, glow, **kw))
    k.bars(at(-.133, 0, .0185), tuple(n), (.03, .11), [(0, -.024 + i * .012, .014, .0045) for i in range(5)], '#090b0c', up=tuple(up), reach=.003)


def weapon_drawing(k):
    def gun(lines, bars):
        body = [(-.098, .010), (-.098, .030), (-.060, .044), (.020, .044), (.062, .030), (.062, .012), (.030, .006), (-.028, .006), (-.060, .002), (-.080, -.006), (-.098, -.010), (-.098, .010)]
        lines([body, [(.062, .026), (.100, .026)], [(.062, .017), (.100, .017)], [(.100, .012), (.100, .031), (.112, .031), (.112, .012), (.100, .012)]], .0030)
        lines([[(-.042, .046), (-.042, .058), (.006, .058), (.006, .046)], [(-.030, .006), (-.040, -.028), (-.024, -.028), (-.012, .006)], [(.000, .006), (.008, -.034), (.030, -.028), (.024, .006)]], .0030)
        lines([[(-.052, .034), (.040, .034)], [(-.020, .044), (-.020, .008)]], .0017)
        lines([[(-.098, -.046), (.112, -.046)], [(-.098, -.038), (-.098, -.054)], [(.112, -.038), (.112, -.054)], [(-.020, -.041), (-.020, -.051)]], .0018)
        bars([(-.082 + i * .024, -.069, .017, .0045) for i in range(3)] + [(.088, -.068, .040, .012)])
    plan(k, 'weapon', '#a9efdc', gun)


def workshop_drawing(k):
    def rooms(lines, bars):
        lines([[(-.100, -.052), (-.100, .066), (.050, .066), (.050, -.052), (.012, -.052)], [(-.014, -.052), (-.100, -.052)]], .0042)
        lines([[(-.030, .066), (-.030, .030)], [(-.030, .008), (-.030, -.006), (-.100, -.006)], [(.050, .012), (.016, .012)]], .0030)
        lines([[(-.014, -.052), (-.014, -.028), (-.004, -.030), (.006, -.038), (.012, -.052)]], .0015)
        bars([(-.074, .052, .036, .014), (-.088, .018, .010, .030), (.032, .040, .022, .036), (-.070, -.038, .044, .012)])
        lines([[(.070, .066), (.108, .066)], [(.070, .052), (.100, .052)], [(.070, .038), (.108, .038)], [(.070, .024), (.092, .024)]], .0032)
        lines([[(-.100, -.070), (.050, -.070)], [(-.100, -.064), (-.100, -.076)], [(.050, -.064), (.050, -.076)]], .0018)
        lines([[(.089 + .017 * math.cos(a), -.036 + .017 * math.sin(a)) for a in np.linspace(0, math.tau, 25)], [(.089, -.036), (.089, -.010)]], .0024)
    plan(k, 'workshop', '#ddd6bf', rooms)


ITEMS = {f.__name__: f for f in (bolts, wiring, copper_cable, pump_valve, battery, gun_barrels, power_cell, books, tools, tinned_food, weapon_drawing, workshop_drawing)}


def printed(marks, scale, px, P, N, K):
    """How much of each mark lies on every point, already as soft as the sheet can show."""
    for a, s, at, n, up, colour, cut_, reach, classes in marks:
        n, up = n / np.linalg.norm(n), up / np.linalg.norm(up)
        right = np.cross(up, n)
        R = P / scale - at
        d = R @ n
        u, v = R @ right * s + a.shape[1] / 2, a.shape[0] / 2 - R @ up * s
        ok = (np.abs(d) < reach) & (N @ n > .80) & (u > 1) & (v > 1) & (u < a.shape[1] - 2) & (v < a.shape[0] - 2)
        if classes:
            ok &= np.isin(K, classes)
        m = np.zeros(len(P), np.float32)
        if ok.any():
            soft = nd.gaussian_filter(np.pad(a, 1), px * s * .33)[1:-1, 1:-1]
            m[ok] = nd.map_coordinates(soft, [v[ok], u[ok]], order=1)
        elif os.environ.get('CHECK'):
            print('  a mark that lies on nothing at', at)
        yield m, PT.lin(colour), cut_


def drop_hidden(k):
    """Takes away what nobody can see from outside, or it would use up half of the picture."""
    verts, faces = [], []
    for bm, *_ in k.pieces:
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        bm.verts.index_update()
        faces += [[v.index + len(verts) for v in f.verts] for f in bm.faces]
        verts += [v.co.copy() for v in bm.verts]
    tree = BVHTree.FromPolygons(verts, faces)
    i = np.arange(48) + .5                                               # directions all round
    ph, th = np.arccos(1 - 2 * i / 48), math.pi * (1 + 5 ** .5) * i
    ways = [Vector(w) for w in np.stack([np.cos(th) * np.sin(ph), np.sin(th) * np.sin(ph), np.cos(ph)], 1)]
    for bm, *_ in k.pieces:
        gone = []
        for f in bm.faces:
            mid = f.calc_center_median()
            spots = [mid] + [mid.lerp(v.co, t) for v in f.verts for t in (.5, .93)]
            if not any(w.dot(f.normal) > .08 and tree.ray_cast(p + f.normal * 2e-4, w)[0] is None for p in spots for w in ways):
                gone.append(f)
        bmesh.ops.delete(bm, geom=gone, context='FACES')
    k.pieces = [p for p in k.pieces if len(p[0].faces)]


def make(item, folder):
    size, name = 768, 'item_' + item
    k = Kit(name)
    ITEMS[item](k)
    drop_hidden(k)
    names, V, N, U, F, cls, node = box_maker.together(k, size)
    # into the very box of the model before it, if it is nearly there already
    lo, hi, want = V.min(0), V.max(0), np.array(SIZE[item])
    scale = want / (hi - lo)
    assert (np.abs(scale - 1) < .08).all(), f'{item} is {hi - lo}, not {want}'
    move = np.array([-(lo[0] + hi[0]) / 2, -lo[1], -(lo[2] + hi[2]) / 2])
    for m in k.marks:
        m[2][:] += move
    V = ((V + move) * scale).astype(np.float32)
    N = N / scale
    N = (N / np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-9)).astype(np.float32)
    S = float(np.linalg.norm(want))
    d = box_maker.bake(V, N, U, F, cls, node, size, S)

    def extra(d, cov, P, N, K, C, col, rgh, met, H, m):
        for a, c, deep in printed(k.marks, scale, m['px'], P, N, K):
            a = np.clip(a * 1.15, 0, 1) * (.90 + .10 * m['fine'])
            col = col * (1 - a[:, None]) + c * a[:, None]
            rgh, met, H = rgh * (1 - a) + .60 * a, met * (1 - a), H - a * deep * m['px']
        return col, rgh, met, H
    base, orm, normal = PT.paint(d, dict(outdoor=0., wear=.55, chip=.35, dust=.05, tone=.10, relief=1., M=PAINT, extra=extra))
    box_maker.write(os.path.join(folder, name + '.glb'), names, V, N, U, F, node, [base, orm, normal], 84)
    print(f"[{item}] {len(F)} triangles, {round(d['ppm'])} dots a metre, {os.path.getsize(os.path.join(folder, name + '.glb')) // 1000} kB, scaled by {scale.round(3)}", flush=True)


if __name__ == '__main__':
    os.makedirs(sys.argv[1], exist_ok=True)
    for item in sys.argv[2:] or ITEMS:
        make(item, sys.argv[1])
