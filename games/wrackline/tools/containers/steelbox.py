"""Stores box and cargo box: a chest and a freight pod, dark frames with thick painted plates bolted on, one with a lid and one with a door."""
import marks
from box import *
from tech import *
from PIL import Image, ImageDraw, ImageFilter

OLIVE = armour("olive", "#292B23", rust=.12, wear=.48, dirt=.60, fade=.35, patches=.05)   # the chest's plates
OLIVE2 = armour("olive2", "#2E2F2B", rust=.12, wear=.48, dirt=.60, fade=.35, patches=.05) # one that has been replaced
KHAKI = "#66644F"                                                        # marks on the olive
BRICK = armour("brick", "#2E231D", rust=.12, dirt=.60, fade=.35, patches=.05)         # the freight pod's plates
PATCH = armour("brick_patch", "#2C2825", rust=.12, dirt=.60, fade=.35, patches=.05)   # those that have been replaced
INK = "#6A6354"                                                          # marks on the brown
LINING = plastic("lining", "#2C2D2B", rough=.8, wear=.25, dirt=.5, fade=0)            # inside: LINER without its blue
LIB["bar"] = dict(kind="bare", col="#5C5F5E", rough=.66, rust=.12, dirt=.6)       # dull zinc: locking bar, handle, latches
LIB["worn"] = dict(kind="bare", col="#74766F", rough=.5, rust=.18, dirt=.45)       # iron that slides on iron
LIB["latch"] = dict(kind="bare", col="#444746", rough=.62, rust=.12, dirt=.6)      # the levers of the chest
LIB["cast"] = dict(kind="bare", col="#3A3D3E", rough=.62, rust=.14, dirt=.6)       # hinges, guides, keepers
LIB["grip"] = dict(kind="soft", col="#121211", rough=.7, grain=.003, bump=.35, dirt=.12)
LIB["mat"] = dict(kind="soft", col="#1D1F20", rough=.85, grain=.003, bump=.4, dirt=.35)
LIB["webbing"] = dict(kind="soft", col="#3E4136", rough=.95, grain=.002, bump=.6, dirt=.5)
LIB["pocket"] = dict(kind="bare", col="#2A2928", rough=.8, rust=.35, dirt=.8)
SIDES = {**TURN, "-z": Matrix.Rotation(math.pi / 2, 4, "X")}


# ------------------------------------------------------------------------------------------------ plates and small parts
def on(at, normal, *obs):
    """Puts what was made lying on the plane y = 0, u to the right and v up, on a face."""
    m = Matrix.Translation(at) @ SIDES[normal]
    for o in obs:
        o.data.transform(m)
    return obs[0]


def slab(o, t, at, material, normal="-y", bevel=.0045, holes=()):
    """A thick plate of any outline with its back on `at`, chamfered all round. holes: outlines cut through it."""
    ob = kit.prism(o, t, material, axis="y", bevel=0)
    cuts = [kit.prism(q, t * 4, material, axis="y", bevel=0) for q in holes]
    if cuts:
        cut(ob, *cuts, bevel=0)
    ob.data.transform(Matrix.Translation((0, -t / 2, 0)))
    return finish(on(at, normal, ob), bevel, seg=1)


def stud(at, normal, r=.0085, material="zinc", stains="paint"):
    """A hexagon bolt on its washer with few triangles, for there are a hundred of them."""
    at, n = Vector(at), Vector(normal).normalized()
    drip(at, n, r * .7, stains)
    disc(at + n * .0008, n, r * 1.55, .0016, material, seg=10, bevel=0)
    kit.rod(at + n * .0016, at + n * r * .72, r, material, r2=r * .93, seg=6)


def studs(places, at, normal="-y", r=.0085, material="zinc", stains="paint"):
    m = Matrix.Translation(at) @ SIDES[normal]
    for u, v in places:
        stud(m @ V(u, 0, v), SIDES[normal].to_3x3() @ V(0, -1, 0), r, material, stains)


def step(u, v, w, h, out, at, material, normal="-y", c=.018, ramp=.011, bevel=.0025):
    """A raised field with slanting sides, as pressed or milled out of the plate below it."""
    return on(at, normal, hull([(w, h, c, -.002), (w, h, c, 0), (w - 2 * ramp, h - 2 * ramp, max(.002, c - ramp * .5), out)], material, at=(u, 0, v), bevel=bevel, seg=1, face="-y"))


def vent(u, v, w, h, n, at, normal="-y", lean=.022, frame_=None):
    """A dark frame let into a plate, with slanting slots in it."""
    pitch = (w - .036) / n
    ob = kit.prism(outline(w, h, .022, .008, .022, .008), .012, frame_ or FRAME, axis="y", bevel=0)
    cut(ob, *(kit.prism(slot((i - (n - 1) / 2) * pitch, 0, pitch * .46, h - .044, lean), .05, "slot", axis="y", bevel=0) for i in range(n)), bevel=0)
    finish(ob, .0016, seg=1)
    back = kit.box((w - .02, .002, h - .02), (0, .003, 0), "slot", bevel=0)
    for o in (ob, back):
        o.data.transform(Matrix.Translation((u, -.002, v)))
    on(at, normal, ob, back)
    studs([(u + s * (w / 2 - .010), v + q * (h / 2 - .011)) for s, q in ((1, 1), (-1, -1))], Vector(at) + SIDES[normal].to_3x3() @ V(0, -.008, 0), normal, r=.0042)


def bar(profile, width, material, axis="x", at=0.0, bevel=.0015):
    """prism() with a plain chamfer, for the many small parts."""
    return finish(kit.prism(profile, width, material, axis=axis, at=at, bevel=0), bevel, seg=1)


def block(size, at, material, bevel=.0015):
    """box() with a plain chamfer, for what is small or hardly seen."""
    return finish(kit.box(size, at, material, bevel=0), bevel, seg=1)


# ------------------------------------------------------------------------------------------------ wear that has a cause
class Rust:
    """One side of a box, drawn flat and laid on as marks: where water stands or something has struck, the paint has let go
    along a crisp ragged edge, and what comes out has run down from there. at: the middle, u to the right and v up from it."""

    def __init__(s, at, normal, w, h, seed, px=1000, up=(0, 0, 1)):
        s.at, s.n, s.up, s.w, s.h, s.px = Vector(at), Vector(normal), up, w, h, px
        s.r = np.random.default_rng(seed)
        s.v, s.u = np.mgrid[h / 2:-h / 2:complex(0, int(h * px)), -w / 2:w / 2:complex(0, int(w * px))].astype(np.float32)
        s.cause = np.zeros_like(s.u)
        s.bare = np.zeros_like(s.u)
        s.big = s.noise(.16, 3)

    def noise(s, size, octaves=6, tall=1.0):
        """Cloudy noise, evenly spread over 0..1."""
        out, gain = np.zeros_like(s.u), 1.0
        for _ in range(octaves):
            grid = s.r.random((max(2, int(s.h / size / tall) + 2), max(2, int(s.w / size) + 2))).astype(np.float32)
            out += gain * np.asarray(Image.fromarray(grid).resize(out.shape[::-1], Image.BICUBIC))
            size, gain = size / 2, gain * .62
        lo, hi = np.percentile(out, (1, 99))
        return np.clip((out - lo) / (hi - lo), 0, 1)

    def _far(s, p, q):
        d = np.array(q, np.float32) - p
        k = np.clip(((s.u - p[0]) * d[0] + (s.v - p[1]) * d[1]) / max(1e-9, float(d @ d)), 0, 1)
        return np.hypot(s.u - p[0] - d[0] * k, s.v - p[1] - d[1] * k)

    def line(s, p, q, r, k=1.0, even=.35):
        """A seam, a weld or an edge where water stands, eaten up to r away. even: how little it changes along its length."""
        s.cause = np.maximum(s.cause, np.clip(1 - s._far(p, q) / r, 0, 1) * k * (even + (1.15 - even) * s.big))

    def spot(s, u, v, r, k=1.0):
        s.cause = np.maximum(s.cause, np.clip(1 - np.hypot(s.u - u, s.v - v) / r, 0, 1) * k)

    def scrape(s, p, q, wide=.004, rust=.6, lines=3):
        """Something hard has gone along here: a few bright lines, and rust where they went deepest."""
        p, q = np.array(p, np.float32), np.array(q, np.float32)
        side = np.array((-(q - p)[1], (q - p)[0])) / np.linalg.norm(q - p)
        for i in range(lines):
            a, b = s.r.uniform(0, .3), s.r.uniform(.6, 1)
            o = side * wide * s.r.uniform(-1.6, 1.6)
            far = s._far(p + (q - p) * a + o, p + (q - p) * b + o * s.r.uniform(.4, 1.6))
            s.bare = np.maximum(s.bare, np.clip(1.5 - far / (wide * s.r.uniform(.14, .30)), 0, 1) * s.r.uniform(.45, .9))
        s.line(tuple(p), tuple(q), wide * 3.2, rust, even=.0)

    def lay(s, materials, ran="#2C1A0F", fresh="#4E2A10", run=.16, stain=.55):
        """Ends in marks on the materials: rust and what has run from it, the lighter rust in it, scrapes."""
        ragged = s.noise(.030, 6)
        eaten = s.cause + .85 * (ragged - .5) * np.clip(s.cause * 4, 0, 1)
        crisp = lambda t: np.clip((eaten - t) / .025, 0, 1)  # noqa: E731
        core = crisp(.52)
        # Every column of the picture carries its own share of rust down, some far and most not.
        length = run * s.px * (.05 + 1.3 * s.noise(.012, 3, tall=400)[0] ** 3)
        strong = s.noise(.007, 3, tall=400)[0] ** 1.2
        wet, now = np.zeros_like(core), np.zeros(core.shape[1], np.float32)
        for i, row in enumerate(core):
            now = np.maximum(now * np.exp(-1 / np.maximum(length, 1)), row)
            wet[i] = now
        grey = lambda a: Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))  # noqa: E731
        soft = np.asarray(grey((eaten - .22) / .32).filter(ImageFilter.GaussianBlur(.004 * s.px)), np.float32) / 255
        wet = np.maximum(wet * strong, soft * .55) * stain
        light = core * np.clip((.75 * s.noise(.007, 5) + .25 * s.noise(.05, 3) - .34) / .24, 0, 1) * np.clip(1.3 - (eaten - .52) * 2.0, .35, 1) * .9
        scraped = s.bare * (1 - core) * np.clip((s.noise(.012, 5) - .22) / .3, 0, 1)
        # As few marks as will do, for each is worked out again for every point of the box.
        for picture, col in ((np.maximum(wet, crisp(.47)), ran), (light, fresh), (scraped, "#625F56")):
            if picture.max() > .1:
                decal(materials[0], grey(picture), s.at, s.n, s.up, (s.w, s.h), col, -.9)
                for m in materials[1:]:
                    DECALS.setdefault(m, []).append(DECALS[materials[0]][-1])


# ------------------------------------------------------------------------------------------------ marks
def spanner():
    """Tools and stores: a spanner lying across."""
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    d.polygon([(52, 114), (204, 118), (204, 138), (52, 142)], fill=255)
    d.ellipse([10, 92, 78, 164], fill=255)
    d.ellipse([184, 100, 240, 156], fill=255)
    d.polygon([(0, 104), (34, 112), (46, 120), (46, 136), (34, 144), (0, 152)], fill=0)
    d.regular_polygon((212, 128, 17), 6, fill=0)
    return im.rotate(38, resample=Image.BICUBIC)


def sling():
    """Lift here: a box on two chains and a hook."""
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    d.rectangle([34, 148, 222, 238], fill=255)
    d.line([(128, 78), (50, 148)], fill=255, width=13)
    d.line([(128, 78), (206, 148)], fill=255, width=13)
    d.arc([100, 28, 156, 84], 250, 90, fill=255, width=15)
    d.rectangle([121, 6, 135, 36], fill=255)
    return im


# ------------------------------------------------------------------------------------------------ stores box
COL = .36                                                                # the two dark columns the latches sit in run up the front and over the lid


def stores_box():
    """1.30 x 0.66 x 0.74. An army's equipment chest: a dark tub, olive plates on it, two toggle latches, a lid held up by two bars."""
    hy, hz = .32, .62
    part("body")
    hull([(1.17, .53, .050, .052), (1.21, .57, .055, .088), (1.21, .57, .055, .572), (1.245, .605, .060, .586), (1.245, .605, .060, .612),
          (1.155, .535, .045, .612), (1.145, .526, .040, .590), (1.140, .525, .040, .346), (1.140, .525, .040, .340)], GRAPHITE, seg=1)
    for s in (-1, 1):                                                    # the seal on the rim
        block((1.10, .010, .008), (0, s * .280, .6145), "rubber", bevel=.002)
        block((.010, .47, .008), (s * .593, 0, .6145), "rubber", bevel=.002)
    for s in (-1, 1):                                                    # two runners across, room for a fork or a hand between them
        hull([(.125, .54, .016, 0), (.145, .57, .020, .014), (.145, .57, .020, .060)], "rubber", at=(s * COL, 0, 0), bevel=.003, seg=1)
    _bed()
    y = -.285
    face = (0, y - .018, .325)
    # In front: one long plate between the latches and a short one at each side.
    slab([(u, v) for u, v in ((-.290, -.215), (.200, -.215), (.250, -.165), (.290, -.165), (.290, .170), (.235, .225), (-.262, .225), (-.290, .197))], .018, (0, y, .325), OLIVE,
         holes=[slot(.075 + i * .032, -.150, .012, .062, .018) for i in range(4)])
    box((.17, .003, .09), (.123, y - .001, .175), "slot", bevel=0)
    for v in (-.030, .100):
        step(.0 if v > 0 else -.020, v, .470 if v > 0 else .430, .090, .009, face, OLIVE, c=.024, ramp=.010)
    studs([(-.265, .150), (.262, .140), (-.265, -.190), (.180, -.192), (.264, -.140)], face, r=.0075)
    for s in (-1, 1):
        o = [(-.062, -.225), (.030, -.225), (.062, -.193), (.062, .170), (.007, .225), (-.062, .225)]
        slab(o if s > 0 else [(-u, v) for u, v in o][::-1], .018, (s * .487, y, .325), OLIVE)
        studs([(s * .040, .150), (-s * .040, .200), (-s * .040, -.200), (s * .040, -.150)], (s * .487, y - .018, .325), r=.0075)
        slab(outline(.104, .330, .020, .020, .020, .020), .008, (s * COL, y, .275), FRAME, bevel=.0025)      # the column below the latch, ribbed
        for i in range(5):
            step(0, -.085 + i * .044, .070, .020, .007, (s * COL, y - .008, .250), FRAME, c=.005, ramp=.004, bevel=0)
        _keep(s * COL, y)
    # The back is plain: it stands against walls.
    slab(outline(1.08, .43, .05, .05, .03, .03), .016, (0, .285, .325), OLIVE, "+y")
    for s, n in ((1, "+x"), (-1, "-x")):                                 # the ends: a plate with a recessed pull in it
        at = (s * .605, 0, .325)
        slab(outline(.430, .450, *((.085, .030, .030, .055) if s > 0 else (.030, .085, .055, .030))), .018, at, OLIVE if s > 0 else OLIVE2, n, holes=[slot(0, .085, .182, .090)])
        pull((s * .625, 0, .410), .158, .066, .032, normal=n)
        out = (s * .623, 0, .325)
        step(0, -.095, .300, .110, .009, out, OLIVE if s > 0 else OLIVE2, n, c=.024, ramp=.010)
        studs([(s * .185, .100), (-s * .185, .170), (s * .185, -.170), (-s * .185, -.190)], out, n, r=.0075)
    # Shoes of cast metal on the four lower corners, and the pillars above them.
    for sx in (-1, 1):
        for sy in (-1, 1):
            turn = Matrix.Rotation(math.radians({(1, -1): 45, (1, 1): 135, (-1, 1): 225, (-1, -1): 315}[sx, sy]), 4, "Z")
            shoe = kit.prism([(-.062, .030), (-.062, .012), (-.040, -.010), (.040, -.010), (.062, .012), (.062, .030)], .110, FRAME, axis="z", bevel=0)
            post = kit.prism([(-.036, .010), (-.036, -.004), (-.028, -.010), (.028, -.010), (.036, -.004), (.036, .010)], .395, FRAME, axis="z", at=.055 + .200, bevel=0)
            for ob in (shoe, post):
                ob.data.transform(Matrix.Translation((sx * .5775, sy * .2575, .118)) @ turn)
                finish(ob, .0030, seg=1)
            n = V(sx, sy, 0).normalized()
            for z in (.118, .540):
                stud(V(sx * .5775, sy * .2575, z) + n * .0100, n, .0075)
    # Three short hinges behind, their pin where the game turns the lid.
    for x in (-.42, 0, .42):
        for i in range(5):
            part("lid" if i % 2 else "body", (0, hy, hz))
            a = x - .080 + i * .032
            rod((a + .0008, hy, hz), (a + .0312, hy, hz), .0095, "cast", seg=10)
            if i % 2:
                block((.030, .012, .034), (a + .016, hy - .004, hz + .018), "cast", bevel=0)
            else:
                block((.030, .014, .040), (a + .016, hy - .010, hz - .022), "cast", bevel=0)
    part("body")
    decal(OLIVE, spanner(), (-.205, y - .018, .180), (0, -1, 0), (0, 0, 1), (.085, .085), KHAKI, .35)
    decal(OLIVE, marks.arrows(), (.493, y - .018, .180), (0, -1, 0), (0, 0, 1), (.062, .062), KHAKI, .55)
    decal(OLIVE, marks.band(), (-.487, y - .018, .390), (0, -1, 0), (0, 0, 1), (.13, .022), KHAKI, .6)
    decal(OLIVE, marks.band(), (-.487, y - .018, .350), (0, -1, 0), (0, 0, 1), (.13, .022), KHAKI, .6)
    _stores_lid(hy, hz)
    for s in (-1, 1):
        _stay(s, hy, hz)
    _stores_wear()


def _bed():
    """The floor found things lie on: three ribbed mats in the tub, and stiffening fields in its walls."""
    for x in (-.372, 0, .372):
        slab(outline(.360, .500, .03, .03, .03, .03), .016, (x, 0, .3405), "mat", "+z", bevel=.004)
        for i in range(8):
            block((.310, .022, .0035), (x, -.205 + i * .0586, .3575), "mat", bevel=.0012)
    for x in (-.372, 0, .372):
        for n, s in (("+y", -1), ("-y", 1)):
            step(0, 0, .300, .150, .008, (x, s * .2625, .475), GRAPHITE, n, c=.024, ramp=.008)
    for n, s in (("+x", -1), ("-x", 1)):
        step(-.02 * s, 0, .260, .150, .008, (s * .570, -.04, .455), GRAPHITE, n, c=.024, ramp=.008)


def _keep(x, y):
    """What a latch holds on to: a block with an undercut, on the body."""
    bar([(y + .002, .478), (y - .014, .478), (y - .020, .486), (y - .020, .497), (y - .034, .502), (y - .034, .520), (y - .026, .528), (y + .002, .528)], .064, "cast", axis="x", at=x, bevel=.0018)
    for s in (-1, 1):
        stud((x + s * .043, y - .0002, .503), (0, -1, 0), .0058)


def _stay(s, hy, hz):
    """A quadrant stay at each end. The flat bar is a piece of a circle round the hinge and hangs on the lid, so it slides through its
    clamp on the rim however far the lid is up; the pin at its end stops it and the thumbscrew holds it."""
    R0, x, half = .250, s * .549, .0110
    at = lambda up, r=R0: (hy - r * math.cos(math.radians(up)), hz + r * math.sin(math.radians(up)))  # noqa: E731
    first, final = 17.0, -76.6
    ways = [first + (final - first) * i / 14 for i in range(15)]
    part("lid")
    prism([at(a, R0 + half) for a in ways] + [at(a, R0 - half) for a in ways[::-1]], .0070, "cast", axis="x", at=x, bevel=0)
    y, z = at(first)
    bar([(y - .034, .707), (y + .036, .707), (y + .036, .700), (y + .016, .698), (y + .013, z - .016), (y - .010, z - .016), (y - .016, .698), (y - .034, .700)], .012, "cast", axis="x", at=x - s * .0085, bevel=.0012)
    y, z = at(-75.4)
    rod((x - s * .0115, y, z), (x + s * .0045, y, z), .0048, "worn", seg=10)
    part("body")
    y, z = at(6.0)
    # The clamp: a cheek on either side of the bar on a foot from the rim, and the thumbscrew that draws them together.
    for q, thick, low in ((s * .0072, .004, .575), (-s * .0060, .004, z - .0115)):
        prism([(y - .024, low), (y + .024, low), (y + .024, z + .010), (y + .015, z + .019), (y - .015, z + .019), (y - .024, z + .010)], thick, "cast", axis="x", at=x + q, bevel=.0010)
    block((.016, .048, .030), (x + s * .0165, y, .595), "cast", bevel=.002)
    for q in (-1, 1):
        rod((x - s * .007, y + q * .0170, z), (x + s * .008, y + q * .0170, z), .0032, "worn", seg=8)
    lathe([(.0085, 0), (.0085, .004), (.006, .006), (.006, .013), (0, .013)], (x - s * .0080, y, z), (-s, 0, 0), "worn", seg=10)
    finish(kit.box((.006, .034, .012), (x - s * .0220, y, z), "worn", rot=(24, 0, 0), bevel=0), .003, seg=1)


def _stores_lid(hy, hz):
    part("lid", (0, hy, hz))
    hull([(1.115, .495, .038, .707), (1.150, .528, .044, .628), (1.160, .536, .046, .6200), (1.262, .622, .064, .6200), (1.276, .636, .068, .631), (1.276, .636, .068, .664),
          (1.200, .560, .055, .714), (1.190, .550, .054, .714)], GRAPHITE, seg=1)
    for x, w, cuts in ((-.487, .124, (.045, .016, .016, .045)), (0, .580, (.020, .055, .020, .055)), (.487, .124, (.016, .045, .045, .016))):
        slab(outline(w, .500, *cuts), .015, (x, 0, .7135), OLIVE2 if x < 0 else OLIVE, "+z")
        q = w / 2 - .024
        studs([(-q if x >= 0 else q, .225 if x else -.205), (q if x >= 0 else -q, -.225 if x else .205), (0 if x else -q, -.226 if x else .226), (0 if x else q, .226 if x else -.226)], (x, 0, .7285), "+z", r=.0070)
    for v in (-.095, .095):
        step(0, v, .470, .120, .0085, (0, 0, .7285), OLIVE, "+z", c=.028, ramp=.010)
    for s in (-1, 1):                                                    # the columns go on over the lid as ribbed treads
        for i in range(7):
            block((.076, .034, .010), (s * COL, -.216 + i * .072, .717), GRAPHITE, bevel=.003)
    # Inside: soft fields that press on what is in the box.
    for x in (-.340, .0, .340):
        step(x, 0, .300, .400, .007, (0, 0, .707), "foam", "-z", c=.035, ramp=.006)
    for s in (-1, 1):
        _toggle(s * COL, -.318)
    # The grip the lid is lifted by: two chamfered arms and a flat bar with a sleeve.
    f = -.318
    for s in (-1, 1):
        slab(outline(.044, .032, .007, .007, .007, .007), .005, (s * .104, f, .6475), FRAME, bevel=.0015)
        bar([(f, .660), (f - .010, .660), (f - .050, .622), (f - .050, .596), (f - .036, .596), (f - .036, .616), (f - .004, .640), (f, .640)], .020, FRAME, axis="x", at=s * .104, bevel=.0025)
    ob = kit.box((.196, .018, .030), (0, f - .043, .609), "grip", bevel=0)
    finish(finish(ob, .0055, seg=1), .0012, seg=1)
    for i in range(7):
        block((.010, .0205, .020), (-.069 + i * .023, f - .043, .609), "grip", bevel=.0012)
    seal((COL, f - .034, .488), "lid", turn=7)


def _toggle(x, f):
    """A compact over-centre latch: its foot on the lid, a flat lever with a lip for the fingers, side arms that go to the keeper."""
    slab(outline(.084, .040, .008, .008, .008, .008), .006, (x, f, .6475), FRAME, bevel=.0015)
    rod((x - .038, f - .012, .652), (x + .038, f - .012, .652), .0075, "cast", seg=10)
    for s in (-1, 1):
        bar([(f - .004, .660), (f - .018, .660), (f - .020, .640), (f - .016, .545), (f - .008, .545), (f - .010, .632), (f - .004, .640)], .006, "cast", axis="x", at=x + s * .0385, bevel=.001)
    y = f - .012
    bar([(y, .640), (y - .010, .640), (y - .013, .630), (y - .013, .532), (y - .026, .512), (y - .024, .506), (y - .014, .506), (y - .003, .526), (y, .532)], .060, "latch", axis="x", at=x, bevel=.0020)
    slab(outline(.034, .060, .007, .007, .007, .007), .003, (x, y - .0125, .588), "grip", bevel=.0010)
    eye = kit.prism([(x - .012, .512), (x - .012, .496), (x - .006, .488), (x + .006, .488), (x + .012, .496), (x + .012, .512)], .005, "latch", axis="y", at=y - .019, bevel=0)
    cut(eye, kit.rod((x, y - .05, .4975), (x, y + .02, .4975), .0045, "steel", seg=10), bevel=0)


def _stores_wear():
    """Set down hard, dragged and stood on: scraped feet and corners, dirty runs below bolts, slots and the lip."""
    z = -.36
    r = Rust((0, -.300, .36), (0, -1, 0), 1.32, .74, 11, px=1300)
    r.line((-.55, z + .108), (.55, z + .108), .016, 1.0, even=.0)
    r.line((-.60, z + .070), (.60, z + .070), .020, .9, even=.1)
    for s in (-1, 1):
        r.spot(s * .585, z + .09, .060, 1.0)
        r.line((s * .425, z + .545), (s * .55, z + .545), .012, .9, even=.0)
        r.spot(s * COL, z + .455, .030, .8)
    r.line((.055, z + .142), (.190, z + .142), .012, .9, even=.3)
    r.line((-.28, z + .547), (.22, z + .547), .010, .85, even=.0)
    r.scrape((-.26, z + .345), (.06, z + .385), .0035, .70)
    r.scrape((.03, z + .485), (.26, z + .455), .0025, .55, 2)
    r.scrape((.44, z + .235), (.54, z + .265), .0035, .75)
    r.lay((OLIVE, FRAME), ran="#14130F", fresh="#4A4C4B", run=.16, stain=.60)
    r = Rust((.620, 0, .36), (1, 0, 0), .70, .74, 15, px=1300)
    r.line((-.18, z + .108), (.18, z + .108), .016, 1.0, even=.0)
    r.line((-.08, z + .366), (.08, z + .366), .012, .9, even=.4)         # below the pull
    r.scrape((-.17, z + .470), (.06, z + .500), .003, .6, 2)
    r.scrape((-.02, z + .215), (.19, z + .250), .0035, .7)
    r.lay((OLIVE, FRAME), ran="#14130F", fresh="#4A4C4B", run=.16, stain=.60)
    r = Rust((0, 0, .732), (0, 0, 1), 1.30, .68, 19, px=1300, up=(0, 1, 0))
    r.line((-.26, -.246), (.24, -.246), .012, 1.0, even=.0)
    r.line((-.55, -.244), (-.43, -.244), .012, .9, even=.0)
    r.line((.55, -.20), (.55, .20), .010, .9, even=.0)
    r.scrape((-.22, -.16), (-.02, .16), .004, .7)
    r.scrape((.05, -.19), (.23, -.05), .003, .62)
    r.lay((OLIVE, OLIVE2), ran="#14130F", fresh="#4A4C4B", run=.012, stain=.5)


# ------------------------------------------------------------------------------------------------ cargo box
def cargo_box():
    """2.00 x 1.20 x 1.20. A freight pod: a dark space frame with corner castings, stepped plates bolted into it, one door with a locking bar."""
    part("body")
    _frame()
    _walls()
    _roof()
    _hold()
    _door()
    _cargo_wear()


FX, FY = .985, .585                                                     # the frame's faces; the castings stand 15 mm further out
SX, SY = .945, .545                                                     # the dark skin the plates are bolted on


def _casting(sx, sy, up):
    """A corner casting: a chamfered block with a slot in each face that looks out."""
    w, d, h = .150, .140, .140
    c = V(sx * (1 - w / 2), sy * (.60 - d / 2), 1.170 - h / 2 if up else h / 2)
    ob = finish(kit.box((w, d, h), c, FRAME, bevel=0), .026, seg=1)
    hole = lambda a, b: slot(0, 0, a, b)  # noqa: E731
    cuts = [kit.prism(hole(.070, .036), .06, "slot", axis="y", bevel=0), kit.prism(hole(.062, .036), .06, "slot", axis="x", bevel=0)]
    cuts[0].data.transform(Matrix.Translation((c.x, sy * .60, c.z)))
    cuts[1].data.transform(Matrix.Translation((sx * 1.0, c.y, c.z)))
    if up:
        cuts.append(kit.prism(hole(.070, .040), .06, "slot", axis="z", bevel=0))
        cuts[2].data.transform(Matrix.Translation((c.x, c.y, 1.170)))
    finish(cut(ob, *cuts, bevel=0), .0030, seg=1)


def _frame():
    for sx in (-1, 1):
        for sy in (-1, 1):
            _casting(sx, sy, 0)
            _casting(sx, sy, 1)
            o = [(.044, 0), (.112, 0), (.112, .055), (.055, .112), (0, .112), (0, .044)]
            prism([(sx * (FX - a), sy * (FY - b)) for a, b in o], .91, FRAME, axis="z", at=.585, bevel=.0035)
            m = Matrix.Rotation(math.radians({(1, -1): 45, (1, 1): 135, (-1, 1): 225, (-1, -1): 315}[sx, sy]), 4, "Z")
            for z, h in ((.275, .15), (.895, .15)):                       # a splice plate on the slanted face, bolted
                p = kit.prism(outline(.046, h, .010, .010, .010, .010), .007, FRAME, axis="y", bevel=0)
                p.data.transform(Matrix.Translation((sx * (FX - .022), sy * (FY - .022), z)) @ m @ Matrix.Translation((0, -.0035, 0)))
                finish(p, .0015, seg=1)
                nx = V(sx, sy, 0).normalized()
                for q in (-.050, .050):
                    stud(V(sx * (FX - .022), sy * (FY - .022), z + q) + nx * .0072, nx, .0075)
    long = 2 * FX - .24
    for s in (-1, 1):
        y = lambda a: s * (FY - a)  # noqa: E731
        # The foot rail with two pockets for a fork, running through from front to back.
        rail = kit.prism([(y(.012), .024), (y(0), .036), (y(0), .124), (y(.012), .136), (y(.075), .136), (y(.075), .024)], long, FRAME, axis="x", bevel=0)
        cut(rail, *(kit.prism([(px + a, b) for a, b in slot(0, .078, .230, .066)], .4, "pocket", axis="y", at=s * FY, bevel=0) for px in (-.52, .52)), bevel=0)
        finish(rail, .0035, seg=1)
        if s < 0:
            for px in (-.52, .52):                                       # a thick lip round each
                on((px, s * FY, .078), "-y", finish(cut(kit.prism(outline(.268, .100, .026, .026, .026, .026), .010, FRAME, axis="y", bevel=0), kit.prism(slot(0, 0, .230, .066), .05, FRAME, axis="y", bevel=0), bevel=0), .003, seg=1))
        prism([(y(0), 1.071), (y(0), 1.114), (y(.042), 1.156), (y(.095), 1.156), (y(.095), 1.071)], long, FRAME, axis="x", bevel=.0035)
        x = lambda a: s * (FX - a)  # noqa: E731
        prism([(x(.012), .024), (x(0), .036), (x(0), .124), (x(.012), .136), (x(.075), .136), (x(.075), .024)], 2 * FY - .22, FRAME, axis="y", bevel=.0035)
        prism([(x(0), 1.071), (x(0), 1.114), (x(.042), 1.156), (x(.095), 1.156), (x(.095), 1.071)], 2 * FY - .22, FRAME, axis="y", bevel=.0035)
        tie((s * FX, -.34, .082), "+x" if s > 0 else "-x")
        tie((s * FX, .34, .082), "+x" if s > 0 else "-x")
    for px in (-.52, .52):
        ob = box((.238, 2 * FY - .10, .074), (px, 0, .078), "pocket", bevel=0)
        cut(ob, box((.230, 2, .066), (px, 0, .078), "pocket", bevel=0), bevel=0)


def _walls():
    lo, hi = .130, 1.075
    mid, tall = (lo + hi) / 2, hi - lo
    for s in (-1, 1):                                                    # the skin, and the lining behind it
        box((.022, 2 * SY, tall), (s * (SX - .011), 0, mid), GRAPHITE, bevel=0)
        box((.008, 2 * SY - .04, tall), (s * (SX - .026), 0, mid), LINING, bevel=0)
        for y in (-.30, 0, .30):
            step(y, mid, .09, tall - .10, .022, (s * (SX - .030), 0, 0), LINING, "-x" if s > 0 else "+x", ramp=.016, bevel=0)
        w = SX - .500
        box((w, .022, tall), (s * (.500 + w / 2), -SY + .011, mid), GRAPHITE, bevel=0)
        box((w, .008, tall), (s * (.500 + w / 2), -SY + .026, mid), LINING, bevel=0)
    box((2 * SX, .022, tall), (0, SY - .011, mid), GRAPHITE, bevel=0)
    box((2 * SX - .04, .008, tall), (0, SY - .026, mid), LINING, bevel=0)
    for x in (-.75, -.25, .25, .75):
        step(x, mid, .12, tall - .10, .022, (0, SY - .030, 0), LINING, "-y", ramp=.016, bevel=0)
    # The ends: one large plate with upright steps in it, as a freight box has, and a vent let into its corner.
    for s, n in ((1, "+x"), (-1, "-x")):
        at = (s * SX, 0, .605)
        slab(outline(.900, .890, *((.050, .170, .050, .110) if s > 0 else (.170, .050, .110, .050))), .018, at, BRICK, n)
        out = (s * (SX + .018), 0, .605)
        for i in range(6):
            u = (-.340 + i * .136)
            top = .355 if (i < 4 if s > 0 else i > 1) else .155            # they stop short below the vent
            step(u, (top - .235) / 2, .096, top + .235, .012, out, BRICK, n, c=.016, ramp=.012)
        vent(s * .255, .285, .250, .120, 7, out, n)
        studs([(-s * .425, .350), (-s * .425, -.350), (s * .425, .22), (s * .33, -.415), (0, -.415), (-s * .20, .418)], out, n, r=.0085)
    # Left and right of the door: a tall stepped plate and a smaller one below it, along a slanting gap.
    for s in (-1, 1):
        at = (s * .6975, -SY, .605)
        o = lambda p: [(u * s, v) for u, v in p] if s > 0 else [(u * s, v) for u, v in p][::-1]  # noqa: E731
        slab(o([(-.1675, -.130), (-.075, -.130), (.045, -.215), (.1675, -.215), (.1675, .375), (.095, .445), (-.130, .445), (-.1675, .408)]), .018, at, BRICK)
        slab(o([(-.1675, -.445), (.110, -.445), (.1675, -.388), (.1675, -.230), (.040, -.230), (-.080, -.145), (-.1675, -.145)]), .018, at, PATCH if s > 0 else BRICK)
        out = (s * .6975, -SY - .018, .605)
        for i in range(2):
            step(s * (-.090 + i * .118), .215, .088, .330, .012, out, BRICK, c=.016, ramp=.012)
        studs([(-s * .148, .425), (s * .148, .355), (s * .148, -.190), (-s * .148, -.110), (-s * .148, -.165), (s * .148, -.255), (s * .100, -.425), (-s * .148, -.425)], out, r=.0085)
        # The posts of the door and what its rubber shuts against.
        x = s * .4885 - (.001 if s < 0 else 0)
        box((.066, .068, .951), (x, -FY + .034, .6035), FRAME, bevel=.0035)
        block((.052, .012, 1.071 - .136), (s * .440, -.518, (1.071 + .136) / 2), FRAME, bevel=.002)
    block((.827, .012, .042), (0, -.518, 1.052), FRAME, bevel=.002)
    block((.827, .012, .036), (0, -.518, .152), FRAME, bevel=.002)
    for z, up in ((.112, -1), (1.095, 1)):
        _keeper(z, up)
    for x in (-.62, 0, .62):                                             # the back
        slab(outline(.590, .890, .05, .14, .05, .05), .018, (x, SY, .605), BRICK, "+y")
        for u in (-.16, 0, .16):
            step(u, .02, .10, .62, .012, (x, SY + .018, .605), BRICK, "+y", c=.016, ramp=.012)
    decal(BRICK, sling(), (.755, -SY - .018, .475), (0, -1, 0), (0, 0, 1), (.105, .105), INK, .55)
    decal(BRICK, register(8), (-.700, -SY - .018, .285), (0, -1, 0), (0, 0, 1), (.21, .066), INK, .6)
    for s in (-1, 1):
        decal(BRICK, chevrons(3), (s * (SX + .018), s * -.27, .272), (s, 0, 0), (0, 0, 1), (.21, .062), INK, .65)
    decal(FRAME, marks.hazard(512, 96, 64), (0, -FY, 1.092), (0, -1, 0), (0, 0, 1), (.40, .038), "#4E4A3E", .6)


def _keeper(z, up):
    """Holds a cam of the bar. The hook on the right stands before the cam's lobe when it is shut; turned, the cam has left it
    and comes out between the two horns."""
    x, y = .300, -.594
    finish(kit.box((.128, .028, .060), (x, y + .014, z + up * .008), FRAME, bevel=0), .006, seg=1)
    bar([(x + .0265, y), (x + .0265, y - .0265), (x + .0145, y - .0265), (x + .0145, y - .045), (x + .021, y - .054), (x + .040, y - .054), (x + .046, y - .046), (x + .046, y)], .036, "cast", axis="z", at=z, bevel=.002)
    bar([(x - .046, y), (x - .046, y - .040), (x - .041, y - .050), (x - .035, y - .050), (x - .030, y - .042), (x - .030, y)], .036, "cast", axis="z", at=z, bevel=.002)
    for s in (-1, 1):
        stud((x + s * .0555, y - .0002, z + up * .008), (0, -1, 0), .0052)


def _roof():
    """Three stepped plates let in between the rails."""
    box((2 * SX, 2 * SY, .020), (0, 0, 1.108), GRAPHITE, bevel=0)
    box((2 * SX - .05, 2 * SY - .05, .006), (0, 0, 1.095), LINING, bevel=0)
    for i, x in enumerate((-.588, 0, .588)):
        cuts = ((.12, .03, .03, .03), (.03, .03, .03, .03), (.03, .12, .03, .03))[i]
        slab(outline(.570, .960, *cuts), .016, (x, 0, 1.118), PATCH if i == 0 else BRICK, "+z")
        for u in (-.165, 0, .165):
            step(u, -.02 if i != 1 else 0, .115, .74, .010, (x, 0, 1.134), PATCH if i == 0 else BRICK, "+z", c=.020, ramp=.012)
        studs([(-.255, -.445), (.255, -.445), (-.255, .34), (.255, .34), (0, -.448), (0, .448)], (x, 0, 1.134), "+z", r=.0085)


def _hold():
    """What is seen past the open door: a ribbed floor, a freight cradle with a mat to lay things on, lashing rails."""
    box((2 * SX - .03, 2 * SY - .03, .012), (0, 0, .138), LINING, bevel=0)
    for i in range(9):
        y = -.44 + i * .11
        block((1.80, .034, .005), (0, y, .1465), LINING, bevel=.002)
    top, cy = .42, -.075
    # The cradle: two runners, a dark tub, a rim round the mat. The mat is where found things lie.
    for x in (-.30, .30):
        hull([(.16, .70, .012, .144), (.18, .72, .014, .156), (.18, .72, .014, .215)], "rubber", at=(x, cy, 0), bevel=0)
    hull([(.800, .700, .050, .205), (.850, .750, .060, .240), (.850, .750, .060, .385), (.870, .770, .064, .400), (.870, .770, .064, .432), (.840, .740, .056, .432), (.832, .732, .055, .412), (.60, .50, .05, .412)], GRAPHITE, at=(0, cy, 0), seg=1)
    hull([(.822, .722, .052, .409), (.822, .722, .052, .4165), (.814, .714, .050, .4185)], "mat", at=(0, cy, 0), bevel=0)
    for i in range(11):                                                  # its ribs
        block((.68, .020, .0030), (0, cy - .30 + i * .06, .4187), "mat", bevel=.0012)
    for s in (-1, 1):
        slab(outline(.300, .120, *((.03, .012, .012, .012) if s < 0 else (.012, .03, .012, .012))), .012, (s * .225, cy - .375, .315), PATCH, bevel=.003)
        studs([(-s * .125, .035), (s * .125, -.035)], (s * .225, cy - .387, .315), r=.0065)
    pull((0, cy - .377, .320), .105, .060, .024)
    # Lashing rails: along the back wall and the ends, with slots for the hooks.
    for z in (.62, .92):
        rail = kit.prism(outline(1.74, .070, .012, .012, .012, .012), .014, "cast", axis="y", bevel=0)
        cut(rail, *(kit.prism(slot(-.80 + i * .16, 0, .060, .024), .05, "slot", axis="y", bevel=0) for i in range(11)), bevel=0)
        on((0, SY - .057, z), "-y", rail)
    for i, x in enumerate((-.16, .32)):                                  # a strap left hanging from the upper one
        if i:
            continue
        box((.036, .005, .30), (x, SY - .071, .770), "webbing", bevel=.0015)
        finish(kit.box((.056, .022, .070), (x, SY - .078, .700), "cast", bevel=0), .005, seg=1)
    # Left by the last who loaded it: a coil of black cable in the left corner, two spare plates against the back wall on the right.
    for k in range(6):
        torus((-.68 + .007 * math.sin(k * 2.2), .20 + .007 * math.cos(k * 1.7), .162 + k * .021), (.03 * math.sin(k), .03 * math.cos(k), 1), .150 - .008 * (k % 2), .0125, "rubber", seg=18, rseg=5)
    for i, (x, h, turn) in enumerate(((.62, .62, 3), (.70, .50, -4))):
        ob = panel(outline(.26, h, .05, .02, .02, .02), .018, (0, 0, 0), (BRICK, PATCH)[i], bevel=.003, holes=[slot(0, h / 2 - .09, .09, .030)])
        ob.data.transform(Matrix.Translation((x, .455 - i * .035, .152 + h / 2)) @ Matrix.Rotation(math.radians(-5), 4, "X") @ Matrix.Rotation(math.radians(turn * .4), 4, "Y"))


def _door():
    k = KINDS["cargo_box"]["opening"]["parts"]
    hx, hy, hz = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    part("door", (hx, hy, hz))
    # A dark leaf 8 mm from its frame all round, the brown plates on it, a strip left free for the bar.
    x0, x1, z0, z1 = -.4495, .4475, .144, 1.063
    face, back = -.5655, -.534
    cx, cz, w, h = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
    ob = kit.box((w, back - face, h), (cx, (face + back) / 2, cz), FRAME, bevel=0)
    cup = (.092, lz, .236, .150)                                          # a hollow behind the handle, so that a glove finds room
    cut(ob, kit.prism([(x + cup[0], z + cup[1]) for x, z in slot(0, 0, cup[2] - .012, cup[3] - .012)], .036, "slot", axis="y", at=face, bevel=0), bevel=.0035)
    a0, a1, b0, b1 = -.402, .240, .172, 1.036
    u0, v0 = (a0 + a1) / 2, (b0 + b1) / 2
    W, H = a1 - a0, b1 - b0
    split = .385                                                         # the seam between the lower and the large upper plate
    up = [(a0, split + .008), (.02, split + .008), (.075, split + .063), (a1, split + .063), (a1, b1 - .030), (a1 - .030, b1), (a0 + .105, b1), (a0, b1 - .105)]
    dn = [(a0, b0 + .025), (a0 + .025, b0), (a1 - .075, b0), (a1, b0 + .075), (a1, split + .048), (.081, split + .048), (.026, split - .007), (a0, split - .007)]
    flat = lambda p: [(x - u0, z - v0) for x, z in p]  # noqa: E731
    slab(flat(up), .018, (u0, face, v0), BRICK, holes=[[(x + cup[0] - u0, z + cup[1] - v0) for x, z in slot(0, 0, cup[2], cup[3])]])
    slab(flat(dn), .018, (u0, face, v0), BRICK, holes=[slot(-.225 + i * .036 - u0, .268 - v0, .014, .075, .024) for i in range(6)])
    box((.24, .003, .10), (-.135, face - .001, .268), "slot", bevel=0)
    out = (0, face - .018, 0)
    step(-.080, .905, .500, .170, .012, out, BRICK, c=.030, ramp=.012)
    step(-.235, .590, .190, .330, .012, out, BRICK, c=.030, ramp=.012)
    studs([(a0 + .030, .450), (a0 + .030, .885), (a1 - .030, b1 - .055), (-.265, b1 - .020), (a1 - .028, .490), (a0 + .030, .350), (a0 + .055, b0 + .024), (a1 - .085, b0 + .024), (a1 - .028, .405)], out, r=.0085)
    decal(BRICK, register(5), (.085, face - .018, .235), (0, -1, 0), (0, 0, 1), (.155, .048), INK, .55)
    for z in (.20, .53, .70, .90, 1.02):                                   # the free strip right of the bar
        stud((.412, face - .0002, z), (0, -1, 0), .0060)
    # The inside of the leaf: a lining with one raised field.
    slab(outline(.780, .800, .03, .03, .03, .03), .010, (cx, back, cz), LINING, "+y", bevel=.002)
    for q in (-.255, 0, .255):
        step(0, q, .70, .200, .012, (cx, back + .010, cz), LINING, "+y", c=.030, ramp=.014)
    # The rubber: flat on the leaf's back, with a lip that comes round its edge into the gap.
    rim, lip, seam = .0045, -.557, -.5258
    for s, x in ((-1, x0), (1, x1)):
        prism([(x - s * .030, back), (x - s * .026, seam), (x + s * (rim - .001), seam), (x + s * rim, seam - .002), (x + s * rim, lip + .003), (x + s * .002, lip), (x, lip), (x, back)], h + 2 * rim, "rubber", axis="z", at=cz, bevel=0)
    for s, z in ((-1, z0), (1, z1)):
        prism([(back, z - s * .030), (seam, z - s * .026), (seam, z + s * (rim - .001)), (seam - .002, z + s * rim), (lip + .003, z + s * rim), (lip, z + s * .002), (lip, z), (back, z)], w - .056, "rubber", axis="x", at=cx, bevel=0)
    # Three hinges: chamfered blocks on the leaf and on the post, the pin where the game turns the door.
    for z in (.26, .605, .95):
        bar([(hx + .006, face), (hx + .034, face), (hx + .034, face - .012), (hx + .018, face - .030), (hx - .008, face - .030), (hx - .0135, face - .022), (hx - .0135, face - .010), (hx - .004, face - .001)], .052, "cast", axis="z", at=z, bevel=.002)
        part("body")
        for s in (-1, 1):
            bar([(-.520, -FY + .002), (-.520, -FY - .008), (-.510, -FY - .014), (hx + .006, -FY - .0135), (hx + .0135, -FY - .006), (hx + .0135, hy + .008), (hx - .0175, hy + .008), (hx - .0175, -FY + .002)], .034, "cast", axis="z", at=z + s * .0445, bevel=.002)
            stud((-.496, -FY - .0140, z + s * .0445), (0, -1, 0), .0070)
        rod((hx, hy, z - .066), (hx, hy, z + .066), .0060, "worn", seg=10)
        part("door")
    # The guides of the bar: a foot bolted to the leaf and a cap that goes round.
    for z in (.235, .44, .80, .975):
        finish(kit.box((.108, .014, .052), (lx, face - .007, z), "cast", bevel=0), .004, seg=1)
        a, b = .0275, .0125
        bar([(lx - .034, face - .010), (lx - .034, ly + .004), (lx - .034 + .016, ly - a), (lx + .034 - .016, ly - a), (lx + .034, ly + .004), (lx + .034, face - .010), (lx + .0200, face - .010), (lx + .0200, ly + .002), (lx + b, ly - .0190), (lx - b, ly - .0190), (lx - .0200, ly + .002), (lx - .0200, face - .010)], .030, "cast", axis="z", at=z, bevel=.002)
        for x in (-.044, .044):
            stud((lx + x, face - .014, z), (0, -1, 0), .0058)
    # The catch: a spring clip on a stem. The handle is pressed in between its jaws and pulled out of them.
    kx, ky = -.046, -.640
    f2 = face - .018
    finish(kit.box((.052, .010, .100), (kx, f2 - .003, lz), "cast", bevel=0), .004, seg=1)
    for z in (-.040, .040):
        stud((kx, f2 - .008, lz + z), (0, -1, 0), .0058)
    bar([(f2, lz - .022), (f2 - .012, lz - .013), (ky + .019, lz - .013), (ky + .019, lz + .013), (f2 - .012, lz + .013), (f2, lz + .022)], .024, "cast", axis="x", at=kx, bevel=.0015)
    q = [(ky + .020, 0), (ky + .020, .0275), (ky - .004, .0275), (ky - .0095, .0240), (ky - .0150, .0300), (ky - .0185, .0285), (ky - .0105, .0193), (ky - .0015, .0232), (ky + .0140, .0232), (ky + .0140, 0)]
    for s in (-1, 1):
        bar([(y, lz + s * v) for y, v in q], .034, "cast", axis="x", at=kx, bevel=.0008)

    # All of this turns with the bar: the bar, a cam at each end, what runs in the guides, the clamp and the handle.
    part("lever", (lx, ly, lz))
    r = .0125
    rod((lx, ly, .088), (lx, ly, 1.119), r, "bar", seg=20)
    turn = lambda a, q: (lx + q * math.cos(math.radians(a)), ly + q * math.sin(math.radians(a)))  # noqa: E731
    for z in (.112, 1.095):
        bar([turn(3 + 107 * i / 8, .0243) for i in range(9)] + [turn(110 + 253 * i / 12, .0138) for i in range(13)], .030, "worn", axis="z", at=z, bevel=.0012)
        s = 1 if z < .5 else -1
        rod((lx, ly, z + s * .022), (lx, ly, z + s * .031), .0185, "bar", seg=16)
    for z in (.235, .44, .80, .975):
        rod((lx, ly, z - .0205), (lx, ly, z + .0205), .0165, "worn", seg=18)
    # The clamp: an eight-sided block round the bar, drawn together by two bolts, its arm goes into the flat handle.
    o = [(lx - x, ly + y) for x, y in octagon(.050, .046, .013)]
    prism(o, .070, "bar", axis="z", at=lz, bevel=.002)
    for z in (-.021, .021):
        stud((lx, ly - .0232, lz + z), (0, -1, 0), .0062, stains=None)
    y1, t = ky, .0055
    way = [(lx - .020, ly - .004), (lx - .055, ly - .004), (lx - .085, y1), (lx - .345, y1), (lx - .358, y1 + .010)]
    prism([(x, y - t) for x, y in way] + [(x + (0 if i else 0), y + t) for i, (x, y) in reversed(list(enumerate(way)))], .036, "bar", axis="z", at=lz, bevel=.0025)
    box((.030, .013, .050), (lx - .037, ly - .004, lz), "bar", bevel=.0025)
    grip = [(lx - .105, -.0185, .0085), (lx - .265, -.0185, .0085)]
    ob = kit.box((grip[0][0] - grip[1][0], .022, .046), ((grip[0][0] + grip[1][0]) / 2, y1, lz), "grip", bevel=0)
    finish(finish(ob, .006, seg=1), .0012, seg=1)
    for i in range(6):                                                   # what the glove holds on to
        block((.010, .0245, .036), (grip[1][0] + .030 + i * .020, y1, lz), "grip", bevel=.0015)
    ex = lx - .314
    eye = kit.prism([(ex - .011, lz - .014), (ex - .011, lz - .026), (ex - .006, lz - .032), (ex + .006, lz - .032), (ex + .011, lz - .026), (ex + .011, lz - .014)], .005, "bar", axis="y", at=y1, bevel=0)
    cut(eye, kit.rod((ex, y1 - .02, lz - .0245), (ex, y1 + .02, lz - .0245), .0042, "steel", seg=12), bevel=.0006)
    seal((ex, y1 - .0045, lz - .028), "lever", turn=-6)


def _cargo_wear():
    """Years on quays: the foot and the corners are knocked down to grey metal, dirty water has run from slots, seams and bolts."""
    z = -.60
    r = Rust((0, -.577, .60), (0, -1, 0), 2.0, 1.20, 31)
    r.line((-.86, z + .130), (.86, z + .130), .020, .9, even=.0)
    r.line((-.86, z + .030), (.86, z + .030), .030, 1.0, even=.1)
    for s in (-1, 1):
        r.spot(s * .955, z + .030, .080, 1.0)
        r.spot(s * .975, z + 1.13, .050, .85)
        for q in (-1, 1):                                                # forks go in and out here
            r.line((s * .52 + q * .128, z + .045), (s * .52 + q * .128, z + .115), .020, .95)
        r.line((s * .52 - .11, z + .122), (s * .52 + .11, z + .122), .018, 1.0)
        r.line((s * .54, z + .165), (s * .86, z + .165), .016, .85, even=.0)
    r.line((-.235, z + .230), (-.035, z + .230), .014, .85, even=.3)      # below the slots
    r.line((-.38, z + .176), (.16, z + .176), .012, .9, even=.0)
    r.scrape((-.38, z + .505), (-.17, z + .560), .0040, .75)
    r.scrape((.56, z + .345), (.84, z + .300), .0045, .85)
    r.scrape((-.85, z + .52), (-.66, z + .47), .0040, .7, 2)
    r.scrape((-.30, z + .860), (.12, z + .905), .0030, .55, 2)
    r.scrape((.62, z + .74), (.80, z + .80), .0030, .55, 2)
    r.lay((BRICK, FRAME), ran="#16130F", fresh="#4A4C4B", run=.20, stain=.62)
    for s in (-1, 1):
        r = Rust((s * .968, 0, .60), (s, 0, 0), 1.20, 1.20, 40 + s)
        r.line((-.44, z + .165), (.44, z + .165), .018, .95, even=.0)
        r.line((-.45, z + .030), (.45, z + .030), .028, 1.0, even=.1)
        for q in (-1, 1):
            r.spot(q * .55, z + .03, .075, 1.0)
        r.line((s * .255 - .11, z + .838), (s * .255 + .11, z + .838), .016, .95, even=.5)     # what drips from the vent
        r.scrape((-.38, z + .42), (.20, z + .36), .0045, .75)
        r.scrape((.05, z + .69), (.34, z + .73), .0030, .55, 2)
        r.lay((BRICK, FRAME), ran="#16130F", fresh="#4A4C4B", run=.22, stain=.62)


SHOTS = {}
