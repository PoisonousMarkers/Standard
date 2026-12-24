"""Stores box and cargo box: welded sheet steel, the small one with a lid and the big one with a door."""
import marks
from box import *
from PIL import Image, ImageDraw, ImageFilter

STORE = paint("stores_green", "#34372A", rust=.62, wear=.22, rough=.58, fade=.42, dirt=.42, patches=.05)
STORE_FIT = paint("stores_fit", "#2B2F24", rust=.80, wear=.30, rough=.5, fade=.3, dirt=.42, patches=.05)      # frame, latches, handles
STORE_IN = paint("stores_in", "#40443A", rust=.15, wear=.15, rough=.62, fade=.1, dirt=.5, patches=0)
SLAT = wood("slat", "#55442F", grey=.75, dirt=.7, wear=.6)
OXIDE = paint("oxide", "#3B2A20", rust=.60, wear=.20, rough=.66, fade=.42, dirt=.26, primer="#2A1B12", patches=.04)
OXIDE_FIT = paint("oxide_fit", "#34251D", rust=.75, wear=.28, rough=.6, fade=.32, dirt=.26, primer="#2A1B12", patches=.04)
OXIDE_IN = paint("oxide_in", "#372B23", rust=.12, wear=.1, rough=.72, fade=.05, dirt=.6, primer="#2A1B12", patches=0)
FLOOR = wood("box_floor", "#40352A", grey=.45, dirt=1.0, wear=.7)
PACK = wood("packing", "#5A4932", grey=.7, dirt=.7)
LIB["bar"] = dict(kind="bare", col="#565957", rough=.72, rust=.50, dirt=.6)       # dull zinc: the locking bar and its handle
LIB["worn"] = dict(kind="bare", col="#74766F", rough=.5, rust=.18, dirt=.45)       # iron that slides on iron
LIB["grip"] = dict(kind="soft", col="#121211", rough=.7, grain=.003, bump=.35, dirt=.12)
LIB["pocket"] = dict(kind="bare", col="#2E2927", rough=.8, rust=.75, dirt=.8)


# ------------------------------------------------------------------------------------------------ pressed sheet
def sheet(o, U, W, n, us, vs, f, material, back=None, t=.003, few=None, strips=None):
    """Sheet steel that stands f(u, v) out from the plane at o along n. back: the material of its other side, t behind, far
    enough for the dents. few: the lines of that side if it can do with less. strips: its own f without dents; then every
    fold is one long face, for bake.py looks for faces nobody sees and misses narrow ones deep in a box."""
    o, U, W, n = Vector(o), Vector(U), Vector(W), Vector(n)
    out = []
    for m, away, d, (across, lines), g in ((material, n, 0.0, (us, vs), f),) + (((back, -n, t, few or (us, vs), strips or f),) if back else ()):
        bm = bmesh.new()
        rows = [[bm.verts.new(o + U * u + W * v + n * (g(u, v) - d)) for u in across] for v in lines]
        if strips and away != n:
            for i in range(len(across) - 1):
                bm.faces.new([a[i] for a in rows] + [a[i + 1] for a in rows[::-1]])
        else:
            for a, b in zip(rows, rows[1:]):
                for i in range(len(across) - 1):
                    bm.faces.new((a[i], a[i + 1], b[i + 1], b[i]))
        ob = kit._finish(bm, m, angle=38)
        if sum((p.normal.dot(away) * p.area for p in ob.data.polygons)) < 0:
            ob.data.flip_normals()
        w = ob.modifiers.new("w", "WEIGHTED_NORMAL")                      # flats stay flat, only the bends are round
        w.keep_sharp = True
        R._apply(ob)
        out.append(ob)
    return out


def bar(profile, width, material, axis="x", at=0.0, bevel=.0015):
    """prism() with a plain chamfer, for the many small parts."""
    return finish(kit.prism(profile, width, material, axis=axis, at=at, bevel=0), bevel, seg=1)


def block(size, at, material, bevel=.0015):
    """box() with a plain chamfer, for what is small or hardly seen."""
    return finish(kit.box(size, at, material, bevel=0), bevel, seg=1)


def steps(lo, hi, marks_at, most):
    """Places for the lines of a sheet: those it must have, and more where two are further apart than `most`."""
    q = [lo]
    for v in sorted(marks_at):
        if q[-1] + .0025 < v < hi - .0025:                                # two lines closer than this would only spoil the shading
            q.append(v)
    q.append(hi)
    out = [lo]
    for a, b in zip(q, q[1:]):
        k = max(1, math.ceil((b - a) / most))
        out += [a + (b - a) * i / k for i in range(1, k + 1)]
    return out


def folds(lo, hi, count, depth, flat=.30, r=.0045):
    """Trapezoid corrugation: the lines it needs and how far out it is at u."""
    pitch = (hi - lo) / count
    knots = [(lo, 0.0)]
    a, s = pitch * flat, pitch * (1 - 2 * flat) / 2
    for i in range(count):
        q = lo + i * pitch
        knots += [(q + a / 2, 0.0), (q + a / 2 + s, 1.0), (q + a / 2 + s + a, 1.0), (q + a / 2 + s + a + s, 0.0)]
    knots.append((hi, 0.0))

    def raw(u, _=0):
        for (x0, y0), (x1, y1) in zip(knots, knots[1:]):
            if u <= x1:
                return (y0 + (y1 - y0) * (u - x0) / max(1e-9, x1 - x0)) * depth
        return 0.0
    return [x + d for x, _ in knots[1:-1] for d in (-r, r)], [x for x, _ in knots], raw


def bead(u, v, u0, u1, v0, r, high):
    """A pressed rib with round ends along u."""
    d = math.hypot(u - min(max(u, u0), u1), v - v0) / r
    return high * smooth(1.18 - d) if d < 1.18 else 0.0


BEAD = (-1.18, -.82, -.45, 0, .45, .82, 1.18)


def pan(W, D, r, top, foot, lines, f, material, inward=False):
    """A shallow pan upside down, all of one piece: its top stands f(u, v) out, its edge is round, its walls go down to foot."""
    a, b, bend = W / 2 - r, D / 2 - r, r * math.pi / 2
    more = [bend * k for k in (.25, .5, .75, 1)] + [bend + top - r - foot]
    us, vs = ([-c - k for k in more[::-1]] + steps(-c, c, q, .11) + [c + k for k in more] for c, q in ((a, lines[0]), (b, lines[1])))

    def at(u, v):
        x, y = min(max(u, -a), a), min(max(v, -b), b)
        p, q = abs(u - x), abs(v - y)
        far = max(p, q)
        if far == 0:
            return V(x, y, top + f(x, y))
        way = math.radians(45 * q / p if p >= q else 90 - 45 * p / q)
        out, down = (r * math.sin(far / r), r * (1 - math.cos(far / r))) if far < bend else (r, r + far - bend)
        return V(x + math.copysign(out * math.cos(way), u), y + math.copysign(out * math.sin(way), v), top - down)
    bm = bmesh.new()
    rows = [[bm.verts.new(at(u, v)) for u in us] for v in vs]
    for p, q in zip(rows, rows[1:]):
        for i in range(len(us) - 1):
            bm.faces.new((p[i], p[i + 1], q[i + 1], q[i]))
    ob = kit._finish(bm, material, angle=38)
    if (sum(p.normal.z * p.area for p in ob.data.polygons) < 0) != inward:
        ob.data.flip_normals()
    ob.modifiers.new("w", "WEIGHTED_NORMAL").keep_sharp = True
    return R._apply(ob)


def plank(size, at, material, along="x", turn=0.0, bevel=.0025):
    """A plank for places nobody looks at closely: board() without the bend in it, a tenth of its triangles."""
    r, i = S.rng, "xyz".index(along)
    thin = min(range(3), key=lambda k: size[k])
    rot = [0, 0, 0]
    rot[thin] = turn + r.uniform(-.25, .25)
    ob = kit.box(size, at, material, rot=rot, bevel=0)
    ob["grain"], ob["axis"] = [0, 0, 0], i
    ob["own"] = (len(S.parts[S.current]["objs"]) * .618 + S.seed * .37) % 1
    ob["shift"] = [r.uniform(0, 9) for _ in range(3)]
    return finish(ob, bevel, seg=1)


def weld(p, q, material, r=.004):
    """A run of weld: a rough bead from p to q."""
    p, q = Vector(p), Vector(q)
    k = max(2, int((q - p).length / .09))
    a = S.rng.uniform(0, 9)
    side = V(.31, .47, .83)
    kit.loft([(p.lerp(q, i / k) + side * r * .15 * math.sin(i * 2.1 + a), r * (1 + .22 * math.sin(i * 1.7 + a)), r * (1 + .22 * math.cos(i * 2.3 + a))) for i in range(k + 1)], material, seg=5)


# ------------------------------------------------------------------------------------------------ rust that has a cause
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
def stores_box():
    """1.30 x 0.66 x 0.74. A frame of angle iron with pressed sheets in it, a folded lid, two toggle latches, a slatted floor inside."""
    X, Y, low, rim = .612, .298, .088, .612
    hy, hz = .32, .62
    part("body")
    # Two folded skids for the fork, open at the front.
    for x in (-.40, .40):
        prism([(x - .085, low), (x - .085, low - .005), (x - .055, low - .005), (x - .048, 0), (x + .048, 0), (x + .055, low - .005), (x + .085, low - .005), (x + .085, low),
               (x + .051, low), (x + .044, .005), (x - .044, .005), (x - .051, low)], .60, STORE_FIT, axis="y", bevel=.0015)
    box((2 * X - .02, 2 * Y - .02, .004), (0, 0, low + .002), STORE_IN, bevel=0)
    # Sides: three pressed ribs along the front and the back, two at the ends with the handle between them.
    front = (.190, .300, .410)
    ends = (.180, .480)

    def wall(ribs, half, r, high, knocks, edge):
        def f(u, v):
            q = max(bead(u, v, -half, half, z, r, high) for z in ribs)
            for ku, kv, kr, kd in knocks:
                k = math.hypot(u - ku, v - kv) / kr
                q -= kd * (1 - k * k) ** 2 if k < 1 else 0
            return q + .0016 * mnoise.noise(V(u * 4, v * 4, half * 9 + S.seed)) * smooth((edge - abs(u)) / .06) + .0012 * smooth((abs(u) - edge + .03) / .02)
        return f, [s * (half + r * k) for s in (-1, 1) for k in (0, .4, .75, 1.0, 1.18)] + [s * (edge - k) for s in (-1, 1) for k in (.030, .010)], [z + r * k for z in ribs for k in BEAD]
    for s in (-1, 1):
        f, us, vs = wall(front, .49, .030, .014, [(.30, .33, .17, .012), (-.42, .20, .12, .008)] if s < 0 else [(-.2, .35, .2, .010)], X - .046)
        sheet((0, s * Y, 0), (-s, 0, 0), (0, 0, 1), (0, s, 0), steps(-X + .02, X - .02, us, .14), steps(low, rim - .004, vs, .09), f, STORE, STORE_IN, t=.012, few=(steps(-X + .02, X - .02, us, .3), steps(.325, rim - .004, vs, .3)))
        f, us, vs = wall(ends, .155, .030, .010, [(.12, .30, .13, .010)] if s > 0 else [(-.1, .24, .14, .008)], Y - .046)
        sheet((s * X, 0, 0), (0, s, 0), (0, 0, 1), (s, 0, 0), steps(-Y + .02, Y - .02, us, .14), steps(low, rim - .004, vs, .09), f, STORE, STORE_IN, t=.012, few=(steps(-Y + .02, Y - .02, us, .3), steps(.325, rim - .004, vs, .3)))
    # Angle iron: four corners, a rail round the foot, a folded rim round the mouth.
    t, w = .004, .046
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (X + .0018), sy * (Y + .0018)                    # hardly proud of the sheet: a step there is a black line in low sun
            pts = [(x - sx * .006, y), (x - sx * w, y), (x - sx * w, y - sy * t), (x - sx * t, y - sy * t), (x - sx * t, y - sy * w), (x, y - sy * w), (x, y - sy * .006), (x - sx * .0018, y - sy * .0018)]
            prism(pts, rim - low, STORE_FIT, axis="z", at=(rim + low) / 2, bevel=.0012)
            weld((x - sx * (w + .0005), y - sy * .0016, low + .04), (x - sx * (w + .0005), y - sy * .0016, rim - .01), STORE_FIT, .0034)
    for s in (-1, 1):
        box((2 * X + .008, t, .040), (0, s * (Y + t / 2 + .0008), low + .020), STORE_FIT, bevel=.0014)
        box((t, 2 * Y + .006, .040), (s * (X + t / 2 + .0008), 0, low + .020), STORE_FIT, bevel=.0014)
        box((2 * X + .004, .030, .004), (0, s * (Y - .013), rim - .001), STORE_FIT, bevel=.0012)
        box((.030, 2 * Y - .05, .004), (s * (X - .013), 0, rim - .001), STORE_FIT, bevel=.0012)
        block((2 * X - .05, .004, .022), (0, s * (Y - .026), rim - .012), STORE_IN, bevel=.0012)
        block((.004, 2 * Y - .06, .022), (s * (X - .026), 0, rim - .012), STORE_IN, bevel=.0012)
        block((2 * X - .03, .010, .007), (0, s * (Y - .012), rim + .004), "rubber", bevel=.002)
        block((.010, 2 * Y - .03, .007), (s * (X - .012), 0, rim + .004), "rubber", bevel=.002)
    _slats(X, Y, .36)
    for s in (-1, 1):
        _drop_handle(s, X + .001, .335)
    # Behind: the leaf of the long hinge, and the knuckles that are the body's.
    box((1.20, .004, .050), (0, Y + .0075, .585), STORE_FIT, bevel=.001)
    box((1.20, .034, .004), (0, Y + .013, .6085), STORE_FIT, bevel=.001)    # no light comes through below the knuckles
    k = 16
    for i in range(k):
        part("lid" if i % 2 else "body", (0, hy, hz))
        a = -.60 + 1.20 * i / k
        rod((a + .0012, hy - .001, hz), (a + 1.20 / k - .0012, hy - .001, hz), .0085, "iron", seg=10)
        if i % 2 == 0:
            box((1.20 / k - .003, .010, .012), (a + .60 / k, Y + .0145, hz - .006), "iron", bevel=0)
    part("body")
    for i in range(7):
        rivet((-.54 + i * .18, Y + .0095, .578), (0, 1, 0), .005, STORE_FIT)
    # The staples the latches pull on.
    for x in (-.36, .36):
        box((.056, .004, .075), (x, -Y - .007, .520), STORE_FIT, bevel=.0012)
        bar([(-Y - .008, .505), (-Y - .036, .513), (-Y - .036, .530), (-Y - .031, .530), (-Y - .031, .522), (-Y - .008, .522)], .030, "zinc", axis="x", at=x, bevel=.001)
        for dx in (-.020, .020):
            for z in (.492, .546):
                rivet((x + dx, -Y - .009, z), (0, -1, 0), .0045)
    decal(STORE, spanner(), (-.40, -Y - .01, .30), (0, -1, 0), (0, 0, 1), (.23, .23), "#7C7967", .6)
    decal(STORE, marks.band(), (.555, -Y, .30), (0, -1, 0), (0, 0, 1), (.026, .36), "#7C7967", .7)
    decal(STORE, marks.band(), (.512, -Y, .30), (0, -1, 0), (0, 0, 1), (.026, .36), "#7C7967", .7)

    _stores_lid(hy, hz)
    for q in (-1, 1):
        _stay(q, hy, hz)
    _stores_rust()


def _stay(s, hy, hz):
    """A quadrant stay. The bent bar hangs on the lid and is a piece of a circle round the hinge, so it slides through its clamp
    on the box however far the lid is up; the pin at its end stops it, and the thumbscrew holds it. The lid leans forward
    even when it is open, so nothing behind it could keep it up."""
    R0, x, half = .250, s * .572, .0105
    at = lambda up, r=R0: (hy - r * math.cos(math.radians(up)), hz + r * math.sin(math.radians(up)))  # noqa: E731
    first, final = 21.5, -81.0
    ways = [first + (final - first) * i / 15 for i in range(16)]
    part("lid")
    prism([at(a, R0 + half) for a in ways] + [at(a, R0 - half) for a in ways[::-1]], .0050, "worn", axis="x", at=x, bevel=0)
    y, z = at(first - 1.5)
    bar([(y - .030, .7195), (y + .034, .7195), (y + .034, .7155), (y + .011, .7145), (y + .009, .698), (y - .009, .698), (y - .011, .7145), (y - .030, .7155)], .018, STORE_FIT, axis="x", at=x + s * .0112, bevel=.001)
    for q in (-.021, .025):
        rivet((x + s * .0112, y + q, .7155), (0, 0, -1), .0042, STORE_FIT, stains=None)
    y, z = at(-79.4)
    rod((x - s * .010, y, z), (x + s * .006, y, z), .0045, "worn", seg=10)
    part("body")
    y, z = at(2.0)
    # The clamp: a cheek on either side of the bar, riveted to the rim, and the thumbscrew that draws them together.
    for q, thick, low in ((s * .0098, .004, .574), (-s * .0053, .0035, z - .0105)):
        prism([(y - .021, low), (y + .021, low), (y + .021, z + .010), (y + .013, z + .018), (y - .013, z + .018), (y - .021, z + .010)], thick, STORE_FIT, axis="x", at=x + q, bevel=.0008)
    for q in (-1, 1):
        rod((x - s * .006, y + q * .0158, z), (x + s * .010, y + q * .0158, z), .0032, "iron", seg=8)
    for q in (-.009, .009):
        rivet((x + s * .0078, y + q, .588), (-s, 0, 0), .0042, STORE_FIT, stains=None)
    lathe([(.0085, 0), (.0085, .004), (.006, .006), (.006, .012), (0, .012)], (x - s * .0072, y, z), (-s, 0, 0), "worn", seg=14)
    for q in (-1, 1):
        finish(kit.box((.004, .013, .008), (x - s * .0165, y + q * .0105, z + q * .0045), "worn", rot=(24, 0, 0), bevel=0), .0015, seg=1)


def _stores_rust():
    """Where this box has suffered: the foot, the corners it is set down on, the lip that drips, round what is riveted on."""
    r = Rust((0, -.310, .36), (0, -1, 0), 1.32, .74, 11, px=1300)
    z = -.36
    r.line((-.61, z + .088), (.61, z + .088), .034, 1.1)
    r.line((-.61, z + .130), (.61, z + .130), .012, .95, even=.1)
    for s in (-1, 1):
        r.spot(s * .605, z + .10, .075, 1.05)
        r.line((s * .612, z + .10), (s * .612, z + .56), .014, .95, even=.1)
        r.line((s * .64, z + .575), (s * .64, z + .70), .020, .9, even=.2)
        r.spot(s * .36, z + .520, .046, .84)                              # the staples: iron on paint
        r.spot(s * .36, z + .628, .040, .72)
        r.spot(s * .085, z + .605, .034, .74)
    r.line((-.63, z + .572), (.63, z + .572), .013, 1.0, even=.0)
    r.line((-.08, z + .583), (.07, z + .580), .022, .8, even=.4)          # knuckles and gloves have rubbed the paint off under the handle
    r.scrape((-.18, z + .215), (.27, z + .262), .0035, .74)
    r.scrape((.06, z + .455), (.33, z + .432), .0025, .55, 2)
    r.scrape((-.60, z + .108), (-.25, z + .112), .004, .7)
    r.scrape((.15, z + .690), (.44, z + .682), .0025, .6, 2)
    r.lay((STORE, STORE_FIT))
    for s in (-1, 1):
        r = Rust((s * .628, 0, .36), (s, 0, 0), .70, .74, 14 + s, px=1300)
        r.line((-.31, z + .088), (.31, z + .088), .034, 1.1)
        r.line((-.33, z + .572), (.33, z + .572), .013, .95, even=.0)
        for q in (-1, 1):
            r.spot(q * .30, z + .10, .07, 1.0)
            r.line((q * .302, z + .10), (q * .302, z + .56), .013, .9, even=.1)
        r.line((-.10, z + .388), (.10, z + .388), .016, .8, even=.2)       # water stands on the upper edge of the plate
        r.line((-.10, z + .281), (.10, z + .281), .018, .95, even=.3)
        r.spot(0, z + .275, .045, .75)                                    # where the grip knocks
        r.scrape((-.24, z + .45), (.05, z + .47), .003, .6, 2)
        r.lay((STORE, STORE_FIT))
    r = Rust((0, 0, .724), (0, 0, 1), 1.30, .68, 19, px=1300, up=(0, 1, 0))
    for x in (-.1975, .1975):                                            # rain stands in the valleys
        r.line((x, -.13), (x, .23), .020, 1.0, even=.1)
    r.line((-.60, .272), (.60, .272), .018, .9, even=.0)
    r.line((-.63, -.318), (.63, -.318), .012, 1.0, even=.0)
    for s in (-1, 1):
        r.line((s * .637, -.31), (s * .637, .31), .012, 1.0, even=.0)
        r.spot(s * .632, -.312, .035, 1.0)
    r.spot(-.33, -.09, .045, .78)                                        # the floor of the deepest dent
    r.scrape((-.52, -.28), (-.36, .12), .004, .66)                       # what stood on it was dragged off
    r.scrape((-.47, -.29), (-.33, .05), .003, .5, 2)
    r.scrape((.28, -.27), (.47, -.02), .003, .62)
    r.lay((STORE, STORE_FIT), run=.012, stain=.5)


def _slats(X, Y, z):
    """A false floor of slats on two ledges, so that what is in the box needn't be fished from the bottom."""
    for s in (-1, 1):
        block((2 * X - .03, .030, .004), (0, s * (Y - .018), z - .040), STORE_IN, bevel=.001)
        block((2 * X - .03, .004, .030), (0, s * (Y - .006), z - .054), STORE_IN, bevel=.001)
    for x in (-.40, 0, .40):
        plank((.050, 2 * Y - .03, .018), (x, 0, z - .029), SLAT, along="y")
    n = 6
    w = (2 * Y - .03) / n
    for i in range(n):
        y = -Y + .015 + w * (i + .5)
        plank((2 * X - .035, w - .014, .020), (S.rng.uniform(-.003, .003), y, z - .010), SLAT)
        for x in (-.40, 0, .40):
            nail((x + S.rng.uniform(-.016, .016), y + S.rng.uniform(-.02, .02), z - .0005), (0, 0, 1), .0045)
    for x in (-.53, .53):                                                # loops of cord to lift it by
        cable([(x, -.055, z - .01), (x + .004, -.050, z + .010), (x + .010, -.02, z + .016), (x + .010, .02, z + .015), (x + .003, .050, z + .010), (x, .055, z - .01)], .005, "cord", res=4)


def _drop_handle(s, x, z):
    """A bail that hangs in its plate, on the end at s."""
    plate(.215, .110, .004, (s * (x + .004), 0, z), STORE_FIT, normal="+x" if s > 0 else "-x", bevel=.0012, corner=.014)
    for y in (-.092, .092):
        for zz in (z - .040, z + .040):
            rivet((s * (x + .006), y, zz), (s, 0, 0), .0055)
    for y in (-.068, .068):
        bar([(s * (x + .004), z + .010), (s * (x + .020), z + .014), (s * (x + .024), z + .024), (s * (x + .020), z + .034), (s * (x + .004), z + .038)], .022, STORE_FIT, axis="y", at=y, bevel=.0015)
    q, top = s * (x + .015), z + .024
    cable([(q, -.086, top), (q, -.052, top), (q, -.050, top - .004), (q + s * .004, -.050, top - .045), (q + s * .006, -.040, top - .058), (q + s * .006, 0, top - .060),
           (q + s * .006, .040, top - .058), (q + s * .004, .050, top - .045), (q, .050, top - .004), (q, .052, top), (q, .086, top)], .0062, "steel", res=2)
    rod((q + s * .006, -.036, top - .060), (q + s * .006, .036, top - .060), .0105, "grip", seg=12)


def _stores_lid(hy, hz):
    part("lid", (0, hy, hz))
    W, D, top, t = 1.276, .636, .722, .003
    # Three fields pressed up out of the top, with valleys between them where the rain stands.
    fields = [(-.395, .180), (0, .180), (.395, .180)]
    deep, hold = .240, .020

    def f(u, v):
        q = 0.0
        for c, h in fields:
            dx, dy = abs(u - c) - h + .03, abs(v) - deep + .03
            d = math.hypot(max(dx, 0), max(dy, 0)) + min(max(dx, dy), 0) - .03
            q = max(q, .0105 * smooth(-d / hold))
        for ku, kv, kr, kd in ((-.30, -.10, .19, .010), (.42, .09, .17, .009), (.10, .14, .14, .004)):
            k = math.hypot(u - ku, v - kv) / kr
            q -= kd * (1 - k * k) ** 2 if k < 1 else 0
        edge = min(1, (W / 2 - .014 - abs(u)) / .04, (D / 2 - .014 - abs(v)) / .04)
        return q + .0022 * max(0, edge) * mnoise.noise(V(u * 5, v * 5, 4))
    lines, plain = (([c + s * (h - hold * k) for c, h in fields for s in (-1, 1) for k in away], [s * (deep - hold * k) for s in (-1, 1) for k in away]) for away in ((0, .35, .65, 1.0, 1.5), (0, .5, 1.0)))
    cy = -.001
    pan(W, D, .012, top, .626, lines, f, STORE).data.transform(Matrix.Translation((0, cy, 0)))
    pan(W - 2 * t, D - 2 * t, .009, top - t, .626, plain, f, STORE_IN, inward=True).data.transform(Matrix.Translation((0, cy, 0)))
    for s in (-1, 1):
        box((W - .02, .0036, .004), (0, cy + s * (D / 2 - t / 2), .626), STORE_FIT, bevel=0)
        box((.0036, D - .02, .004), (s * (W / 2 - t / 2), cy, .626), STORE_FIT, bevel=0)
    # The folded lip goes down over the body in front and at the ends, its edge rolled.
    lo, hi, q = .572, .664, .0045
    x, y = W / 2, -D / 2 + cy
    for s in (-1, 1):
        box((q, .312 - (y + .014), hi - lo), (s * (x + q / 2), (.312 + y + .014) / 2 - .006, (lo + hi) / 2), STORE_FIT, bevel=.0012)
    prism([(-x, y + .014), (-x - q, y + .014), (-x - q, y + .012), (-x - q + .005, y + .005 - q), (-x + .012, y - q), (x - .012, y - q), (x + q - .005, y + .005 - q), (x + q, y + .012), (x + q, y + .014),
           (x, y + .014), (x - .004, y + .004), (x - .014, y), (-x + .014, y), (-x + .004, y + .004)], hi - lo, STORE_FIT, axis="z", at=(lo + hi) / 2, bevel=.0012)
    kit.loft([(V(px, py, lo), .0062, .0062) for px, py in [(x + .001, .299), (x + .001, .02), (x + .001, y + .014), (x - .003, y + .003), (x - .014, y - .001), (0, y - .001), (-x + .014, y - .001), (-x + .003, y + .003), (-x - .001, y + .014), (-x - .001, .02), (-x - .001, .299)]],
             STORE_FIT, seg=8, axis_up=(0, 0, 1))
    for s in (-1, 1):                                                    # stiffeners under the top
        prism([(s * .198 - .030, top - .001), (s * .198 - .018, top - .020), (s * .198 + .018, top - .020), (s * .198 + .030, top - .001)], D - .05, STORE_IN, axis="y", at=cy, bevel=.0015)
    box((1.20, .004, .040), (0, D / 2 + cy + .001, .648), STORE_FIT, bevel=.001)
    for i in range(8):
        a0 = -.60 + 1.20 * (2 * i + 1) / 16
        box((1.20 / 16 - .003, .008, .012), (a0 + .60 / 16, .3165, .628), "iron", bevel=0)
    for i in range(7):
        rivet((-.54 + i * .18, D / 2 + cy + .003, .654), (0, 1, 0), .005, STORE_FIT)
    face = y - q
    for lx in (-.36, .36):
        _toggle(lx, face)
    # The handle to lift it by, worn by hands.
    for hx in (-.085, .085):
        plate(.036, .056, .004, (hx, face - .002, .622), STORE_FIT, bevel=.001, corner=.007)
        for z in (.606, .638):
            rivet((hx, face - .004, z), (0, -1, 0), .0048)
    cable([(-.085, face - .002, .622), (-.084, face - .022, .620), (-.074, face - .042, .612), (-.055, face - .048, .608), (0, face - .049, .607), (.055, face - .048, .608), (.074, face - .042, .612), (.084, face - .022, .620), (.085, face - .002, .622)],
          .0072, "worn", res=4)
    seal((.36, face - .047, .500), "lid", turn=7)


def _toggle(x, face):
    """An over-centre latch: a plate on the lip, a wire bail, and the lever that pulls the bail down over the staple."""
    plate(.058, .054, .004, (x, face - .002, .628), STORE_FIT, bevel=.001, corner=.006)
    for dx in (-.019, .019):
        rivet((x + dx, face - .004, .644), (0, -1, 0), .0045)
    rod((x - .025, face - .009, .616), (x + .025, face - .009, .616), .0075, STORE_FIT, seg=12)
    cable([(x - .021, face - .009, .616), (x - .021, face - .015, .590), (x - .021, face - .018, .556), (x - .018, face - .018, .549), (x + .018, face - .018, .549), (x + .021, face - .018, .556), (x + .021, face - .015, .590), (x + .021, face - .009, .616)],
          .0030, "zinc", res=2)
    y = face - .021
    prism([(y - .000, .574), (y - .006, .574), (y - .0085, .540), (y - .008, .505), (y - .012, .490), (y - .020, .480), (y - .0225, .482), (y - .016, .494), (y - .0125, .506), (y - .013, .541), (y - .010, .580), (y - .001, .581)],
          .034, STORE_FIT, axis="x", at=x, bevel=.001)
    rod((x - .021, y - .003, .553), (x + .021, y - .003, .553), .0052, STORE_FIT, seg=10)
    torus((x, face - .036, .503), (1, 0, 0), .0115, .0024, "zinc", seg=14, rseg=6)


# ------------------------------------------------------------------------------------------------ cargo box
def cargo_box():
    """2.00 x 1.20 x 1.20. A small offshore container: corner castings, corrugated walls, one door with a bar and a lever."""
    X, Y = 1.0, .60
    part("body")
    _frame(X, Y)
    _walls(X, Y)
    _roof()
    _hold()
    _door()
    _cargo_rust()


def _casting(x, y, z, sx, sy, up):
    """A corner casting: a block with an oval hole in each face that looks out."""
    w, d, h = .105, .095, .090
    ob = box((w, d, h), (x - sx * w / 2, y - sy * d / 2, z), OXIDE_FIT, bevel=0)
    c = V(x - sx * w / 2, y - sy * d / 2, z)

    def oval(axis, at, a, b, deep):
        pts = [(a * math.copysign(abs(math.cos(q)) ** .6, math.cos(q)), b * math.copysign(abs(math.sin(q)) ** .6, math.sin(q))) for q in (math.tau * i / 14 for i in range(12))]
        o = kit.prism(pts, deep, "slot", axis=axis, at=0, bevel=0)
        o.data.transform(Matrix.Translation(at))
        return o
    cut(ob, box((w - .030, d - .030, h - .030), c, "slot", bevel=0), oval("y", V(c.x, y, z), .030, .022, .05), oval("x", V(x, c.y, z), .026, .022, .05), oval("z", V(c.x, c.y, z + up * h / 2), .032, .022, .05), bevel=0)
    if up > 0:
        finish(ob, .003, seg=1)


def _frame(X, Y):
    lo, hi = .045, 1.100
    for sx in (-1, 1):
        for sy in (-1, 1):
            _casting(sx * X, sy * Y, lo, sx, sy, -1)
            _casting(sx * X, sy * Y, hi, sx, sy, 1)
            box((.070, .062, hi - lo - .08), (sx * (X - .042), sy * (Y - .037), (hi + lo) / 2), OXIDE_FIT, bevel=.005)
            for z in (lo + .047, hi - .047):
                weld((sx * (X - .078), sy * (Y - .005), z), (sx * (X - .008), sy * (Y - .005), z), OXIDE_FIT, .0045)
    long = 2 * X - .20
    for s in (-1, 1):
        # The rail at the foot has the two pockets for the fork in it, from front to back.
        rail = box((long, .060, .118), (0, s * (Y - .036), .077), OXIDE_FIT, bevel=0)
        cut(rail, *(box((.215, .2, .066), (px, s * (Y - .036), .072), "pocket", bevel=0) for px in (-.50, .50)), bevel=.0035)
        for px in (-.50, .50) if s < 0 else ():
            for q, size in ((V(0, 0, .038), (.243, .007, .010)), (V(0, 0, -.038), (.243, .007, .010)), (V(.1165, 0, 0), (.010, .007, .086)), (V(-.1165, 0, 0), (.010, .007, .086))):
                block(size, V(px, s * (Y - .003), .072) + q, OXIDE_FIT, bevel=.002)
        box((long, .060, .070), (0, s * (Y - .036), hi + .006), OXIDE_FIT, bevel=.005)
        block((.058, 2 * Y - .18, .080), (s * (X - .036), 0, .058), OXIDE_FIT, bevel=.005)
        block((.058, 2 * Y - .18, .070), (s * (X - .036), 0, hi + .006), OXIDE_FIT, bevel=.005)
    for px in (-.50, .50):                                               # the tunnels between them
        ob = box((.223, 2 * Y - .10, .074), (px, 0, .072), "pocket", bevel=0)
        cut(ob, box((.215, 2 * Y, .066), (px, 0, .072), "pocket", bevel=0), bevel=0)
    # Lifting eyes on the end rails, each with a foot on both sides.
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y, z = sx * (X - .036), sy * (Y - .165), 1.139
            pts = [(y - .046, z), (y - .040, z + .018)] + [(y - .031 * math.cos(q), z + .030 + .031 * math.sin(q)) for q in (math.pi * i / 7 for i in range(8))] + [(y + .040, z + .018), (y + .046, z)]
            eye = prism(pts, .016, "iron", axis="x", at=x, bevel=0)
            cut(eye, kit.rod((x - .05, y, z + .031), (x + .05, y, z + .031), .0150, "steel", seg=12), bevel=0)
            finish(eye, .002, seg=1)
            weld((x + .010, y - .045, z + .002), (x + .010, y + .045, z + .002), OXIDE_FIT, .004)
            weld((x - .010, y - .045, z + .002), (x - .010, y + .045, z + .002), OXIDE_FIT, .004)
    for x in (-.70, .70):
        decal(OXIDE_FIT, marks.hazard(512, 96, 64), (x, -Y + .006, hi + .006), (0, -1, 0), (0, 0, 1), (.36, .068), "#8A8674", .45)


def _dents(places):
    def f(u, v):
        q = 0.0
        for a, b, r, d in places:
            k = math.hypot(u - a, v - b) / r
            q -= d * (1 - k * k) ** 2 if k < 1 else 0
        return q
    return f


def _walls(X, Y):
    z0, z1 = .095, 1.075
    deep = .027
    for s in (-1, 1):                                                    # the ends
        us, plain, f = folds(-.530, .530, 7, deep)
        d = _dents([(.20, .45, .26, .022), (-.28, .78, .2, .014)] if s > 0 else [(-.12, .40, .28, .020), (.33, .25, .16, .012)])
        sheet((s * (X - .042), 0, 0), (0, s, 0), (0, 0, 1), (s, 0, 0), steps(-.530, .530, us, .2), steps(z0, z1, [], .25), lambda u, v: f(u, v) + d(u, v), OXIDE, OXIDE_IN, t=.026, few=(plain, steps(z0, z1, [], .2)), strips=f)
        plate(.150, .105, .010, (s * (X - .013), -.300 * s, .955), "zinc", normal="+x" if s > 0 else "-x", bevel=.002, corner=0)
        for i in range(4):
            louvre((s * (X - .008), -.300 * s, .922 + i * .022), .120, "zinc", normal="+x" if s > 0 else "-x", h=.020, out=.008)
        for y in (-.066, .066):
            for z in (.912, .998):
                rivet((s * (X - .008), -.300 * s + y, z), (s, 0, 0), .004)
    us, plain, f = folds(-.930, .930, 13, deep)                                 # the back
    d = _dents([(.3, .5, .3, .022)])
    sheet((0, Y - .042, 0), (-1, 0, 0), (0, 0, 1), (0, 1, 0), steps(-.930, .930, us, .2), steps(z0, z1, [], .5), lambda u, v: f(u, v) + d(u, v), OXIDE, OXIDE_IN, t=.026, few=(plain, steps(z0, z1, [], .2)), strips=f)
    for s in (-1, 1):                                                    # left and right of the door
        us, plain, f = folds(.500, .930, 3, deep)
        d = _dents([(.70, .36, .20, .018)] if s > 0 else [(.78, .62, .22, .014)])
        sheet((0, -Y + .042, 0), (s, 0, 0), (0, 0, 1), (0, -1, 0), steps(.500, .930, us, .2), steps(z0, z1, [], .25), lambda u, v: f(u, v) + d(u, v), OXIDE, OXIDE_IN, t=.026, few=(plain, steps(z0, z1, [], .2)), strips=f)
        box((.054, .070, z1 - .10), (s * .4825 - (.002 if s < 0 else 0), -Y + .042, (z1 + .13) / 2 - .015), OXIDE_FIT, bevel=.004)       # posts of the door
        block((.052, .012, 1.071 - .136), (s * .440, -Y + .082, (1.071 + .136) / 2), OXIDE_FIT, bevel=.002)       # what its rubber shuts against
    block((.827, .012, .042), (0, -Y + .082, 1.052), OXIDE_FIT, bevel=.002)
    block((.827, .012, .036), (0, -Y + .082, .152), OXIDE_FIT, bevel=.002)
    for z, up in ((.112, -1), (1.095, 1)):
        _keeper(z, up)
    decal(OXIDE, sling(), (.715, -Y + .025, .66), (0, -1, 0), (0, 0, 1), (.25, .25), "#8A8674", .55)
    decal(OXIDE, marks.arrows(), (-.715, -Y + .025, .66), (0, -1, 0), (0, 0, 1), (.20, .20), "#8A8674", .7)
    decal(OXIDE, marks.band(), (X - .03, .16, .60), (1, 0, 0), (0, 0, 1), (.46, .10), "#8A8674", .75)


def _keeper(z, up):
    """Holds a cam of the bar. The hook on the right stands before the cam's lobe when it is shut; turned, the cam has left it
    and comes out between the two horns."""
    x, y = .300, -.594
    bar([(x + .0265, y), (x + .0265, y - .0265), (x + .0145, y - .0265), (x + .0145, y - .045), (x + .021, y - .054), (x + .040, y - .054), (x + .046, y - .046), (x + .046, y)], .036, "iron", axis="z", at=z, bevel=.002)
    bar([(x - .046, y), (x - .046, y - .040), (x - .041, y - .050), (x - .035, y - .050), (x - .030, y - .042), (x - .030, y)], .036, "iron", axis="z", at=z, bevel=.002)
    box((.104, .007, .014), (x, y - .0035, z + up * .029), "iron", bevel=.0015)
    for s in (-1, 1):
        weld((x + s * .049, y - .001, z - .016), (x + s * .049, y - .001, z + .016), OXIDE_FIT, .0035)
        drip((x + s * .038, y, z - .022), (0, -1, 0), .012, "paint")


def _cargo_rust():
    """Water stands on the rails and in the seams, forks and other boxes strike the foot and the corners. The sheets are whole."""
    z = -.60
    r = Rust((0, -.576, .60), (0, -1, 0), 2.0, 1.20, 31)
    for s in (-1, 1):
        r.line((s * .50, z + .137), (s * .93, z + .137), .085, 1.1)       # the sheet's foot stands on the rail
        r.line((s * .50, z + 1.070), (s * .93, z + 1.070), .016, .9, even=.0)
        r.line((s * .925, z + .10), (s * .925, z + 1.06), .012, .9, even=.0)
        r.line((s * .512, z + .15), (s * .512, z + 1.06), .012, .9, even=.0)
        r.line((s * .99, z + .10), (s * .99, z + 1.05), .012, 1.0, even=.0)
        r.line((s * .925, z + .095), (s * .995, z + .095), .030, 1.0)
        r.line((s * .925, z + 1.053), (s * .995, z + 1.053), .018, .9)
        r.spot(s * .985, z + .02, .075, 1.05)
        r.spot(s * .985, z + 1.13, .042, .9)
        for q, w in ((-1, .105), (1, .105)):                             # the pockets: iron forks go in and out here
            r.line((s * .50 + q * .1165, z + .03), (s * .50 + q * .1165, z + .11), .026, 1.0)
        r.line((s * .50 - .11, z + .110), (s * .50 + .11, z + .110), .022, 1.0)
        r.scrape((s * .50 - .17, z + .122), (s * .50 + .16, z + .124), .0040, .8)
    r.line((-.90, z + .016), (.90, z + .016), .034, 1.05)
    r.line((-.90, z + 1.139), (.90, z + 1.139), .020, .95, even=.0)
    r.line((-.90, z + 1.072), (.90, z + 1.072), .012, .85, even=.0)
    # The door: the foot of its frame, the seam under the sheet, the hinges.
    r.line((-.445, z + .146), (.445, z + .146), .050, 1.1)
    r.line((-.39, z + .206), (.39, z + .206), .036, 1.0, even=.2)
    r.line((-.39, z + 1.004), (.39, z + 1.004), .010, .8, even=.0)
    for zz in (.26, .60, .94):
        r.line((-.43, z + zz - .036), (-.30, z + zz - .018), .030, .95, even=.7)
    for zz in (.235, .44, .80, .975):
        r.spot(.300, z + zz - .026, .056, .95)
    r.spot(.03, z + .562, .044, .95)
    # What has struck it.
    r.scrape((.955, z + .47), (.975, z + .70), .0045, .9)
    r.scrape((-.93, z + .285), (-.62, z + .335), .0035, .85)
    r.scrape((.62, z + .44), (.88, z + .405), .0035, .80, 2)
    r.scrape((-.26, z + .315), (.10, z + .345), .0035, .80, 2)
    r.scrape((-.35, z + 1.112), (.22, z + 1.106), .0030, .7)
    r.lay((OXIDE, OXIDE_FIT), ran="#1C100A", fresh="#532D11", run=.24, stain=.8)
    for s in (-1, 1):
        r = Rust((s * .980, 0, .60), (s, 0, 0), 1.20, 1.20, 40 + s)
        r.line((-.52, z + .100), (.52, z + .100), .090, 1.1)
        r.line((-.52, z + 1.070), (.52, z + 1.070), .016, .9, even=.0)
        r.line((-.52, z + .020), (.52, z + .020), .030, 1.0)
        for q in (-1, 1):
            r.line((q * .535, z + .10), (q * .535, z + 1.06), .012, .9, even=.0)
            r.line((q * .592, z + .10), (q * .592, z + 1.05), .012, 1.0, even=.0)
            r.line((q * .53, z + .095), (q * .595, z + .095), .028, 1.0)
            r.spot(q * .585, z + .02, .07, 1.05)
        r.line((-.37, z + .905), (-.23, z + .905), .020, .95, even=.6)     # below the vent, galvanised iron on paint
        r.scrape((-.10, z + .38), (.36, z + .33), .0040, .72)
        r.scrape((.05, z + .69), (.30, z + .72), .0030, .6, 2)
        r.lay((OXIDE, OXIDE_FIT), ran="#1C100A", fresh="#532D11", run=.24, stain=.8)
    r = Rust((0, 0, 1.128), (0, 0, 1), 2.0, 1.20, 47, px=800, up=(0, 1, 0))
    for s in (-1, 1):                                                    # the roof holds water along its rails
        r.line((-.94, s * .535), (.94, s * .535), .045, 1.0, even=.1)
        r.line((s * .945, -.53), (s * .945, .53), .030, .95, even=.1)
        r.line((-.93, s * .594), (.93, s * .594), .010, 1.0, even=.0)
    r.spot(-.35, -.15, .085, .74)
    r.spot(.52, .10, .060, .72)
    r.scrape((-.62, -.40), (-.20, .22), .004, .62)
    r.scrape((.10, -.35), (.40, -.02), .004, .62)
    r.lay((OXIDE, OXIDE_FIT), run=.01, stain=.5)


def _roof():
    """Pressed across, the ribs running out before the rails."""
    us, plain, f = folds(-.925, .925, 9, .016, flat=.32)
    dents = _dents([(-.35, -.15, .30, .016), (.50, .1, .25, .012)])

    def g2(u, v):
        return f(u, v) * smooth((.505 - abs(v)) / .055) + dents(u, v) + .003 * mnoise.noise(V(u * 3, v * 3, 2))
    vs = [s * q for s in (-1, 1) for q in (.505, .480, .450)]
    sheet((0, 0, 1.112), (1, 0, 0), (0, 1, 0), (0, 0, 1), steps(-.950, .950, us, .2), steps(-.545, .545, vs, .24), g2, OXIDE, OXIDE_IN, t=.022, few=(plain, [-.545, .545]))


def _hold():
    """What is seen past the open door: planks, lashing rings, packing to lay things on, dunnage."""
    n, w = 8, 1.044 / 8
    for i in range(n):
        plank((1.90, w - .003, .024), (0, -.509 + w * (i + .5), .133), FLOOR)
    r = S.rng
    top = .42
    # A low stillage. Its top is where found things lie.
    for x in (-.36, 0, .36):
        plank((.075, .74, .070), (x, -.075, .180), PACK, along="y")
    for y in (-.435, .285):
        for k in range(2):
            plank((.82, .018, .088), (0, y, .262 + k * .093), PACK)
        for x in (-.37, .37):
            plank((.060, .016, .19), (x, y + math.copysign(.017, y), .307), PACK, along="z")
            for z in (.262, .355):
                nail((x + r.uniform(-.014, .014), y + math.copysign(.0255, y), z), (0, math.copysign(1, y), 0), .0045)
    for x in (-.401, .401):
        for k in range(2):
            plank((.018, .70, .088), (x, -.075, .262 + k * .093), PACK, along="y")
    for i in range(6):
        y = -.440 + .1235 * (i + .5)
        plank((.84, .118, .018), (r.uniform(-.004, .004), y, top - .009), PACK)
        for x in (-.38, .38):
            for d in (-.028, .028) if abs(y) < .3 else (.0,):
                nail((x + r.uniform(-.005, .005), y + d, top + .0005), (0, 0, 1), .0045)
    # Lashing rings on the back wall and dunnage left leaning there.
    for x in (-.55, 0, .55):
        for z in (.90,):
            block((.070, .006, .070), (x, .528, z), "iron", bevel=.0015)
            torus((x, .513, z - .030), (.15, 1, .25), .030, .0055, "iron", seg=12, rseg=4)
            rod((x - .018, .520, z), (x + .018, .520, z), .009, "iron", seg=10)
    for i, (x, lean) in enumerate(((.60, 4), (.70, -3), (.80, 6))):
        ob = plank((.085, .024, .80 - i * .07), (x, .48 - i * .026, .55 - i * .03), PACK, along="z", turn=lean)
    for k in range(5):                                                   # a coil of rope in the left corner
        torus((-.68 + .006 * math.sin(k * 2.2), .20 + .006 * math.cos(k * 1.7), .160 + k * .021), (.03 * math.sin(k), .03 * math.cos(k), 1), .150 - .006 * (k % 2), .0125, "cord", seg=14, rseg=4)


def _door():
    k = KINDS["cargo_box"]["opening"]["parts"]
    hx, hy, hz = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    part("door", (hx, hy, hz))
    # A frame of square tube, 8 mm from the posts all round, and in it a sheet whose ribs run out before they reach it.
    x0, x1, z0, z1 = -.4495, .4475, .144, 1.063
    face, back, tube = -.5655, -.534, .058
    cx, cz, w, h = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
    for x in (x0 + tube / 2, x1 - tube / 2):
        box((tube, back - face, h), (x, (face + back) / 2, cz), OXIDE_FIT, bevel=.0035)
    for z in (z0 + tube / 2, z1 - tube / 2):
        box((w - 2 * tube + .004, back - face - .0004, tube), (cx, (face + back) / 2, z), OXIDE_FIT, bevel=.0035)
    a0, a1, b0, b1, flat = x0 + tube, x1 - tube, z0 + tube, z1 - tube, -.547
    us, _, f = folds(b0 + .030, b1 - .030, 5, .0150, flat=.34)              # pressed across, unlike the walls
    lo, hi, run = a0 + .018, .232, .050                                         # the ribs end before the bar: its guides sit on flat steel
    d = _dents([(-.14, .37, .15, .008)])
    ends = [q for u, s in ((lo, 1), (hi, -1)) for q in (u, u + s * run * .33, u + s * run * .67, u + s * run)]

    def g2(u, v):
        return f(v) * smooth((u - lo) / run) * smooth((hi - u) / run) + d(u, v)
    sheet((0, flat, 0), (1, 0, 0), (0, 0, 1), (0, -1, 0), steps(a0 - .002, a1 + .002, ends, .11), steps(b0 - .002, b1 + .002, us, .2), g2, OXIDE)
    sheet((0, back - .004, 0), (-1, 0, 0), (0, 0, 1), (0, 1, 0), steps(-a1, -a0, [], .14), steps(b0, b1, [], .14), lambda u, v: .003 * mnoise.noise(V(u * 5, v * 5, 7)), OXIDE_IN)       # its lining is plain
    for p, q in (((a0, b0), (a1, b0)), ((a0, b1), (a1, b1)), ((a0, b0), (a0, b1)), ((a1, b0), (a1, b1))):
        weld((p[0], flat - .001, p[1]), (q[0], flat - .001, q[1]), OXIDE_FIT, .0032)
    # The rubber: flat on the frame's back, with a lip that comes round its edge into the gap.
    out, lip, seam = .0045, -.557, -.5258
    for s, x in ((-1, x0), (1, x1)):
        prism([(x - s * .030, back), (x - s * .026, seam), (x + s * (out - .001), seam), (x + s * out, seam - .002), (x + s * out, lip + .003), (x + s * .002, lip), (x, lip), (x, back)], h + 2 * out, "rubber", axis="z", at=cz, bevel=0)
    for s, z in ((-1, z0), (1, z1)):
        prism([(back, z - s * .030), (seam, z - s * .026), (seam, z + s * (out - .001)), (seam - .002, z + s * out), (lip + .003, z + s * out), (lip, z + s * .002), (lip, z), (back, z)], w - .056, "rubber", axis="x", at=cx, bevel=0)
    # Three hinges, pins where the game turns the door.
    for z in (.26, .60, .94):
        bar([(hx + .004, z - .0235), (hx + .0155, z - .0235), (hx + .022, z - .037), (hx + .085, z - .032), (hx + .150, z - .016), (hx + .156, z), (hx + .150, z + .016), (hx + .085, z + .032), (hx + .022, z + .037), (hx + .0155, z + .0235), (hx + .004, z + .0235)], .010, "iron", axis="y", at=face - .005, bevel=.002)
        rod((hx, hy, z - .024), (hx, hy, z + .024), .0128, "iron", seg=12)
        for x in (hx + .025, hx + .047):
            bolt((x, face - .010, z), (0, -1, 0), .0070, "iron")
        rivet((hx + .125, face - .010, z), (0, -1, 0), .0070, "iron")
        box((.046, .021, .026), (hx + .121, face + .0105, z), OXIDE_FIT, bevel=.002)       # packing: the sheet lies deeper than the frame
        part("body")
        for s in (-1, 1):
            rod((hx, hy, z + s * .026), (hx, hy, z + s * .052), .0128, "iron", seg=12)
            block((.034, .012, .024), (hx - .020, -.5965, z + s * .039), "iron", bevel=.002)
            drip((hx - .024, -.593, z + s * .039 - .014), (0, -1, 0), .008, "paint")
        lathe([(.0095, 0), (.0095, .004), (.006, .007), (0, .0075)], (hx, hy, z + .052), (0, 0, 1), "iron", seg=12)
        part("door")
    # The guides of the bar: a foot bolted to the flat of the sheet, and a collar that goes round.
    ring = [(lx + .0215 * math.cos(q), ly + .0215 * math.sin(q)) for q in (math.pi + math.pi * i / 8 for i in range(9))]
    for z in (.235, .44, .80, .975):
        box((.104, .006, .050), (lx, flat - .003, z), "iron", bevel=.0015)
        bar([(lx - .034, flat - .005), (lx - .0215, flat - .016), *ring, (lx + .0215, flat - .016), (lx + .034, flat - .005)], .030, "iron", axis="z", at=z, bevel=.002)
        for x in (-.042, .042):
            bolt((lx + x, flat - .006, z), (0, -1, 0), .0062, "iron")
        drip((lx, flat, z - .026), (0, -1, 0), .012, "paint")
    # The catch: a spring clip on a stem. The handle is pressed in between its jaws and pulled out of them.
    kx, ky = .030, -.640
    plate(.064, .096, .010, (kx, -.566, lz - .008), "iron", bevel=.0015, corner=.008)
    for z in (-.044, .030):
        bolt((kx, -.571, lz - .008 + z + .007), (0, -1, 0), .0062, "iron")
    bar([(-.570, lz - .024), (-.590, lz - .013), (ky + .019, lz - .013), (ky + .019, lz + .013), (-.590, lz + .013), (-.570, lz + .024)], .022, "iron", axis="x", at=kx, bevel=.0015)
    q = [(ky + .020, 0), (ky + .020, .0275), (ky - .004, .0275), (ky - .0095, .0240), (ky - .0150, .0300), (ky - .0185, .0285), (ky - .0105, .0193), (ky - .0015, .0232), (ky + .0140, .0232), (ky + .0140, 0)]
    for s in (-1, 1):
        bar([(y, lz + s * v) for y, v in q], .032, "iron", axis="x", at=kx, bevel=.0008)

    # All of this turns with the bar: the bar, a cam at each end, what runs in the guides, the clamp and the handle.
    part("lever", (lx, ly, lz))
    r = .0125
    rod((lx, ly, .088), (lx, ly, 1.119), r, "bar", seg=16)
    turn = lambda a, q: (lx + q * math.cos(math.radians(a)), ly + q * math.sin(math.radians(a)))  # noqa: E731
    for z in (.112, 1.095):
        bar([turn(3 + 107 * i / 8, .0243) for i in range(9)] + [turn(110 + 253 * i / 12, .0138) for i in range(13)], .030, "iron", axis="z", at=z, bevel=.0012)
        s = 1 if z < .5 else -1
        rod((lx, ly, z + s * .022), (lx, ly, z + s * .031), .0185, "iron", seg=16)
        drip((lx, ly - r, z - .018), (0, -1, 0), .009, "paint")
    for z in (.235, .44, .80, .975):
        rod((lx, ly, z - .0195), (lx, ly, z + .0195), .0168, "worn", seg=16)
        for q in (-.006, .006):
            drip((lx + q, ly - r, z - .022), (0, -1, 0), .012, "paint")
        drip((lx, ly - r, z + .026), (0, -1, 0), .011, "paint")
    # The clamp round the bar with the fork the handle is hinged in.
    lathe([(.0205, -.029), (.0215, -.027), (.0215, .027), (.0205, .029)], (lx, ly, lz), (0, 0, 1), "iron", seg=18)
    for y in (-.0100, .0100):
        pts = [(lx - .010, lz - .024), (lx - .010, lz + .024)] + [(lx - .055 - .021 * math.sin(q), lz + .021 * math.cos(q)) for q in (math.pi * i / 8 for i in range(9))]
        prism(pts, .0055, "iron", axis="y", at=ly + y, bevel=.0012)
    px = lx - .055
    bolt((px, ly - .0128, lz), (0, -1, 0), .0078, "iron", stains=None)
    rod((px, ly + .012, lz), (px, ly + .019, lz), .0085, "iron", seg=6)
    # The handle: flat bar, bent out a little so that a glove goes behind it.
    y1 = ky
    way = [(lx - .036, ly, .0055, .0120), (lx - .040, ly, .0055, .0145), (lx - .095, ly, .0055, .0145), (lx - .108, ly - .002, .0055, .0145), (lx - .138, y1 + .002, .0055, .0155), (lx - .152, y1, .0055, .0165),
           (lx - .175, y1, .0060, .0180), (lx - .310, y1, .0060, .0180), (lx - .328, y1, .0060, .0168), (lx - .336, y1, .0056, .0140), (lx - .340, y1, .0045, .0095)]
    kit.loft([((x, y, lz), a, b) for x, y, a, b in way], "bar", seg=20, axis_up=(0, 0, 1), power=7)
    for x, z in ((lx - .082, lz + .010), (lx - .080, lz - .008), (kx - .018, lz + .016), (kx + .018, lz + .016), (lx - .330, lz)):
        drip((x, (ly if x > .2 else y1) - .006, z), (0, -1, 0), .0065, "paint")       # at the hinge, where the clip holds it, at its end
    ex = lx - .318
    eye = kit.prism([(ex - .010, lz - .012), (ex - .010, lz - .024), (ex - .006, lz - .030), (ex + .006, lz - .030), (ex + .010, lz - .024), (ex + .010, lz - .012)], .004, "bar", axis="y", at=y1, bevel=0)
    cut(eye, kit.rod((ex, y1 - .02, lz - .0225), (ex, y1 + .02, lz - .0225), .0042, "steel", seg=12), bevel=.0006)
    seal((ex, y1 - .0045, lz - .026), "lever", turn=-6)


SHOTS = {}
