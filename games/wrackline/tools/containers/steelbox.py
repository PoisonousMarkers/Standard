"""Stores box and cargo box: welded sheet steel, the small one with a lid and the big one with a door."""
import marks
from box import *
from PIL import Image, ImageDraw

STORE = paint("stores_green", "#34372A", rust=.55, wear=.7, rough=.58, fade=.45, dirt=.7)
STORE_FIT = paint("stores_fit", "#2B2F24", rust=.7, wear=.95, rough=.5, fade=.3, dirt=.6)      # frame, latches, handles
STORE_IN = paint("stores_in", "#40443A", rust=.35, wear=.35, rough=.62, fade=.15, dirt=.55)
SLAT = wood("slat", "#55442F", grey=.75, dirt=.7, wear=.6)
OXIDE = paint("oxide", "#3B2A20", rust=.86, wear=.6, rough=.66, fade=.65, dirt=.7, primer="#2A1B12")
OXIDE_FIT = paint("oxide_fit", "#34251D", rust=.85, wear=.9, rough=.6, fade=.45, dirt=.65, primer="#2A1B12")
OXIDE_IN = paint("oxide_in", "#372B23", rust=.6, wear=.3, rough=.72, fade=.1, dirt=.75, primer="#2A1B12")
FLOOR = wood("box_floor", "#40352A", grey=.45, dirt=1.0, wear=.7)
PACK = wood("packing", "#5A4932", grey=.7, dirt=.7)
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


def folds(lo, hi, count, depth, flat=.33, r=.0045):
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


def link(at, along, up, L=.026, W=.019, r=.0030, material="zinc"):
    """One link of a chain."""
    a, b = Vector(along).normalized(), Vector(up).normalized()
    n = a.cross(b)
    bm = bmesh.new()
    path, s = [], (L - W) / 2
    for i in range(8):
        q = 2 * math.pi * (i + .5) / 8
        c = V(math.cos(q), math.sin(q), 0) * (W / 2 - r)
        path.append((at + a * (c.x + math.copysign(s, c.x)) + b * c.y, (a * c.x + b * c.y).normalized()))
    rows = [[bm.verts.new(p + (o * math.cos(k * math.tau / 4) + n * math.sin(k * math.tau / 4)) * r) for k in range(4)] for p, o in path]
    for p, q in zip(rows, rows[1:] + rows[:1]):
        for k in range(4):
            m = (k + 1) % 4
            bm.faces.new((p[k], q[k], q[m], p[m]))
    kit._finish(bm, material, angle=70)


def weld(p, q, material, r=.004):
    """A run of weld: a rough bead from p to q."""
    p, q = Vector(p), Vector(q)
    k = max(3, int((q - p).length / .06))
    a = S.rng.uniform(0, 9)
    side = V(.31, .47, .83)
    kit.loft([(p.lerp(q, i / k) + side * r * .15 * math.sin(i * 2.1 + a), r * (1 + .22 * math.sin(i * 1.7 + a)), r * (1 + .22 * math.cos(i * 2.3 + a))) for i in range(k + 1)], material, seg=6)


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

    def wall(ribs, half, r, high, knocks):
        def f(u, v):
            q = max(bead(u, v, -half, half, z, r, high) for z in ribs)
            for ku, kv, kr, kd in knocks:
                k = math.hypot(u - ku, v - kv) / kr
                q -= kd * (1 - k * k) ** 2 if k < 1 else 0
            return q + .0016 * mnoise.noise(V(u * 4, v * 4, half * 9 + S.seed))
        return f, [s * (half + r * k) for s in (-1, 1) for k in (0, .4, .75, 1.0, 1.18)], [z + r * k for z in ribs for k in BEAD]
    for s in (-1, 1):
        f, us, vs = wall(front, .49, .030, .014, [(.30, .33, .17, .012), (-.42, .20, .12, .008)] if s < 0 else [(-.2, .35, .2, .010)])
        sheet((0, s * Y, 0), (-s, 0, 0), (0, 0, 1), (0, s, 0), steps(-X + .02, X - .02, us, .14), steps(low, rim - .004, vs, .09), f, STORE, STORE_IN, t=.012, few=(steps(-X + .02, X - .02, us, .3), steps(.325, rim - .004, vs, .3)))
        f, us, vs = wall(ends, .155, .030, .010, [(.12, .30, .13, .010)] if s > 0 else [(-.1, .24, .14, .008)])
        sheet((s * X, 0, 0), (0, s, 0), (0, 0, 1), (s, 0, 0), steps(-Y + .02, Y - .02, us, .14), steps(low, rim - .004, vs, .09), f, STORE, STORE_IN, t=.012, few=(steps(-Y + .02, Y - .02, us, .3), steps(.325, rim - .004, vs, .3)))
    # Angle iron: four corners, a rail round the foot, a folded rim round the mouth.
    t, w = .004, .046
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (X + t), sy * (Y + t)
            pts = [(x - sx * .006, y), (x - sx * w, y), (x - sx * w, y - sy * t), (x - sx * t, y - sy * t), (x - sx * t, y - sy * w), (x, y - sy * w), (x, y - sy * .006), (x - sx * .0018, y - sy * .0018)]
            prism(pts, rim - low, STORE_FIT, axis="z", at=(rim + low) / 2, bevel=.0012)
            weld((x - sx * (w + .0005), y - sy * (t - .0005), low + .04), (x - sx * (w + .0005), y - sy * (t - .0005), rim - .01), STORE_FIT, .0034)
    for s in (-1, 1):
        box((2 * X + .008, t, .040), (0, s * (Y + t / 2 + .0008), low + .020), STORE_FIT, bevel=.0014)
        box((t, 2 * Y + .006, .040), (s * (X + t / 2 + .0008), 0, low + .020), STORE_FIT, bevel=.0014)
        box((2 * X + .004, .030, .004), (0, s * (Y - .013), rim - .001), STORE_FIT, bevel=.0012)
        box((.030, 2 * Y - .05, .004), (s * (X - .013), 0, rim - .001), STORE_FIT, bevel=.0012)
        box((2 * X - .05, .004, .022), (0, s * (Y - .026), rim - .012), STORE_IN, bevel=.0012)
        box((.004, 2 * Y - .06, .022), (s * (X - .026), 0, rim - .012), STORE_IN, bevel=.0012)
        box((2 * X - .03, .010, .007), (0, s * (Y - .012), rim + .004), "rubber", bevel=.002)
        box((.010, 2 * Y - .03, .007), (s * (X - .012), 0, rim + .004), "rubber", bevel=.002)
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
    # Stay chain. It hangs on the lid and is drawn as it is when the lid is up: shut, it is inside where nobody sees it.
    a = math.radians(KINDS["stores_box"]["opening"]["parts"][0]["degrees"])
    turn = Matrix.Translation((0, hy, hz)) @ Matrix.Rotation(a, 4, V(1, 0, 0)) @ Matrix.Translation((0, -hy, -hz))
    x = -X + .034
    foot, top = V(x, .045, rim - .014), turn.inverted() @ V(x, .040, .690)
    n = 14
    for i in range(n):
        q0, q1 = ((lambda q: foot.lerp(top, q) + V(0, .5, -.8) * .085 * q * (1 - q))((i + j) / n) for j in (0, 1))
        d = (q1 - q0).normalized()
        side = V(1, 0, 0) if i % 2 else V(1, 0, 0).cross(d)
        m = turn.to_3x3()
        link(turn @ ((q0 + q1) / 2), m @ d, m @ side, L=(q1 - q0).length + .0085)
    torus((x, .040, .690), (0, 1, 0), .010, .003, "zinc", seg=14, rseg=6)
    part("body")
    torus((x - .002, .045, rim - .016), (0, 1, 0), .010, .003, "zinc", seg=14, rseg=6)


def _slats(X, Y, z):
    """A false floor of slats on two ledges, so that what is in the box needn't be fished from the bottom."""
    for s in (-1, 1):
        box((2 * X - .03, .030, .004), (0, s * (Y - .018), z - .040), STORE_IN, bevel=.001)
        box((2 * X - .03, .004, .030), (0, s * (Y - .006), z - .054), STORE_IN, bevel=.001)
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
    # The handle to lift it by, worn bright.
    for hx in (-.085, .085):
        plate(.036, .056, .004, (hx, face - .002, .622), STORE_FIT, bevel=.001, corner=.007)
        for z in (.606, .638):
            rivet((hx, face - .004, z), (0, -1, 0), .0048)
    cable([(-.085, face - .002, .622), (-.084, face - .022, .620), (-.074, face - .042, .612), (-.055, face - .048, .608), (0, face - .049, .607), (.055, face - .048, .608), (.074, face - .042, .612), (.084, face - .022, .620), (.085, face - .002, .622)],
          .0072, "steel", res=4)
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
                finish(kit.box(size, V(px, s * (Y - .003), .072) + q, OXIDE_FIT, bevel=0), .002, seg=1)
        box((long, .060, .070), (0, s * (Y - .036), hi + .006), OXIDE_FIT, bevel=.005)
        box((.058, 2 * Y - .18, .080), (s * (X - .036), 0, .058), OXIDE_FIT, bevel=.005)
        box((.058, 2 * Y - .18, .070), (s * (X - .036), 0, hi + .006), OXIDE_FIT, bevel=.005)
    for px in (-.50, .50):                                               # the tunnels between them
        ob = box((.223, 2 * Y - .10, .074), (px, 0, .072), "pocket", bevel=0)
        cut(ob, box((.215, 2 * Y, .066), (px, 0, .072), "pocket", bevel=0), bevel=0)
    # Lifting eyes on the end rails, each with a foot on both sides.
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y, z = sx * (X - .036), sy * (Y - .165), 1.139
            pts = [(y - .046, z), (y - .040, z + .018)] + [(y - .031 * math.cos(q), z + .030 + .031 * math.sin(q)) for q in (math.pi * i / 10 for i in range(11))] + [(y + .040, z + .018), (y + .046, z)]
            eye = prism(pts, .016, "iron", axis="x", at=x, bevel=0)
            cut(eye, kit.rod((x - .05, y, z + .031), (x + .05, y, z + .031), .0150, "steel", seg=16), bevel=0)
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
        plate(.150, .105, .010, (s * (X - .013), -.300 * s, .955), "zinc", normal="+x" if s > 0 else "-x", bevel=.003, corner=.010)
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
        box((.018, .012, .90), (s * .449, -Y + .083, .600), OXIDE_FIT, bevel=.002)                     # what its rubber shuts against
    box((.90, .012, .018), (0, -Y + .083, 1.050), OXIDE_FIT, bevel=.002)
    for z, up in ((.128, 1), (1.080, -1)):                               # keepers for the cams of the bar
        for x in (.268, .332):
            bar([(-Y + .008, z - .026), (-Y - .022, z - .020), (-Y - .030, z - .008), (-Y - .030, z + .008), (-Y - .022, z + .020), (-Y + .008, z + .026)], .011, "iron", axis="x", at=x, bevel=.002)
        box((.075, .030, .008), (.300, -Y - .009, z - up * .029), "iron", bevel=.002)
    for x, z, q in ((-.90, 1.066, .011), (.905, 1.066, .012), (.30, 1.068, .010), (-.05, 1.070, .008), (.52, 1.070, .009)):    # rust that has run down the rail in front
        drip((x, -Y + .006, z + .02), (0, -1, 0), q, "paint")
    for x, z, q in ((-.97, .98, .010), (.955, .97, .012), (.945, .60, .009), (-.95, .45, .010)):                              # and down the posts
        drip((x, -Y + .006, z), (0, -1, 0), q, "paint")
    decal(OXIDE, sling(), (.715, -Y + .025, .66), (0, -1, 0), (0, 0, 1), (.25, .25), "#8A8674", .55)
    decal(OXIDE, marks.arrows(), (-.715, -Y + .025, .66), (0, -1, 0), (0, 0, 1), (.20, .20), "#8A8674", .7)
    decal(OXIDE, marks.band(), (X - .03, .16, .60), (1, 0, 0), (0, 0, 1), (.46, .10), "#8A8674", .75)


def _roof():
    """Pressed across, the ribs running out before the rails."""
    us, plain, f = folds(-.925, .925, 9, .016, flat=.32)
    dents = _dents([(-.35, -.15, .30, .016), (.50, .1, .25, .012)])

    def g2(u, v):
        return f(u, v) * smooth((.505 - abs(v)) / .055) + dents(u, v) + .003 * mnoise.noise(V(u * 3, v * 3, 2))
    vs = [s * q for s in (-1, 1) for q in (.505, .487, .468, .450)]
    sheet((0, 0, 1.112), (1, 0, 0), (0, 1, 0), (0, 0, 1), steps(-.950, .950, us, .2), steps(-.545, .545, vs, .17), g2, OXIDE, OXIDE_IN, t=.022, few=(plain, [-.545, .545]))


def _hold():
    """What is seen past the open door: planks, lashing rings, packing to lay things on, dunnage."""
    n, w = 8, 1.07 / 8
    for i in range(n):
        plank((1.90, w - .003, .024), (0, -.535 + w * (i + .5), .133), FLOOR)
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
            box((.070, .006, .070), (x, .528, z), "iron", bevel=.0015)
            torus((x, .513, z - .030), (.15, 1, .25), .030, .0055, "iron", seg=16, rseg=5)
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
    x0, x1, z0, z1 = -.424, .432, .150, 1.052
    face, back = -.572, -.534
    cx, cz, w, h = (x0 + x1) / 2, (z0 + z1) / 2, x1 - x0, z1 - z0
    for x in (x0 + .027, x1 - .027):
        box((.054, back - face, h), (x, (face + back) / 2, cz), OXIDE_FIT, bevel=.004)
    for z in (z0 + .027, z1 - .027):
        box((w - .106, back - face, .054), (cx, (face + back) / 2, z), OXIDE_FIT, bevel=.004)
    us, plain, f = folds(z0 + .050, z1 - .050, 5, .016, flat=.34)               # pressed across, unlike the walls
    d = _dents([(-.16, .36, .17, .009)])
    sheet((0, face + .024, 0), (1, 0, 0), (0, 0, 1), (0, -1, 0), steps(x0 + .05, x1 - .05, [], .11), steps(z0 + .05, z1 - .05, us, .2), lambda u, v: f(v) + d(u, v), OXIDE, OXIDE_IN, t=.011, few=([x0 + .05, x1 - .05], plain))
    for z in (.60, .94):                                                 # rust below the hinges
        for x in (hx + .035, hx + .150):
            drip((x, face, z - .030), (0, -1, 0), .009, "paint")
    # The rubber round its edge.
    seam = back + .003
    for x in (x0 + .012, x1 - .012):
        box((.022, .014, h - .004), (x, seam, cz), "rubber", bevel=.004)
    for z in (z0 + .012, z1 - .012):
        box((w - .044, .014, .022), (cx, seam, z), "rubber", bevel=.004)
    # Three hinges, pins where the game turns the door.
    for z in (.26, .60, .94):
        bar([(hx + .004, z - .038), (hx + .085, z - .032), (hx + .150, z - .016), (hx + .156, z), (hx + .150, z + .016), (hx + .085, z + .032), (hx + .004, z + .038)], .010, "iron", axis="y", at=face - .005, bevel=.002)
        rod((hx, hy, z - .024), (hx, hy, z + .024), .0135, "iron", seg=12)
        for x in (hx + .060, hx + .105, hx + .138):
            bolt((x, face - .010, z), (0, -1, 0), .0075, "iron")
        part("body")
        for s in (-1, 1):
            rod((hx, hy, z + s * .026), (hx, hy, z + s * .052), .0135, "iron", seg=12)
            finish(kit.box((.034, .014, .024), (hx - .020, -.592, z + s * .039), "iron", bevel=0), .002, seg=1)
        lathe([(.0095, 0), (.0095, .004), (.006, .007), (0, .0075)], (hx, hy, z + .052), (0, 0, 1), "iron", seg=12)
        part("door")
    # The bar, its guides and cams.
    by = ly + .006
    rod((lx, by, .105), (lx, by, 1.103), .0135, "zinc", seg=16)
    for z in (.128, 1.080):
        bar([(lx - .016, by - .012), (lx + .016, by - .012), (lx + .020, by + .004), (lx + .010, by + .013), (lx - .010, by + .013), (lx - .020, by + .004)], .030, "iron", axis="z", at=z, bevel=.002)
    for z in (.215, .42, .80, .985):
        box((.090, .006, .044), (lx, face - .003, z), "iron", bevel=.0015)
        bar([(lx - .024, face - .003), (lx - .024, by - .012), (lx - .016, by - .020), (lx + .016, by - .020), (lx + .024, by - .012), (lx + .024, face - .003)], .030, "iron", axis="z", at=z, bevel=.002)
        for x in (-.035, .035):
            bolt((lx + x, face - .006, z), (0, -1, 0), .0065, "iron")
    # The box the spindle comes out of, and the shelf the lever rests on.
    plate(.120, .150, .008, (lx, face - .004, lz), OXIDE_FIT, bevel=.002, corner=.012)
    for x in (-.046, .046):
        for z in (-.060, .060):
            bolt((lx + x, face - .008, lz + z), (0, -1, 0), .0070, "zinc")
    box((.066, .034, .072), (lx, face - .025, lz), OXIDE_FIT, bevel=.005)
    plate(.070, .095, .006, (.010, face - .003, lz - .012), OXIDE_FIT, bevel=.0015, corner=.008)
    prism([(face, lz - .030), (-.668, lz - .030), (-.674, lz - .024), (-.674, lz - .006), (-.668, lz - .006), (-.667, lz - .022), (face, lz - .022)], .036, "iron", axis="x", at=.012, bevel=.0015)
    for z in (-.048, .026):
        bolt((.010, face - .006, lz + z), (0, -1, 0), .0065, "zinc")

    part("lever", (lx, ly, lz))
    lathe([(0, .0), (.034, .0), (.034, .012), (.029, .017), (.015, .018), (.015, .026), (.011, .029), (0, .029)], (lx, ly - .008, lz), (0, -1, 0), "zinc", seg=28, angle=40)
    y = ly - .016
    arm = [(lx + .012, y), (lx - .055, y), (lx - .105, y - .020), (.005 - .03, y - .020), (.005 - .036, y - .0245), (.005 - .03, y - .030), (lx - .108, y - .030), (lx - .060, y - .010), (lx + .012, y - .010)]
    prism(arm, .034, "zinc", axis="z", at=lz, bevel=.0025)
    kit.loft([((q, y - .025, lz), a, b) for q, a, b in ((.180, .010, .019), (.174, .0125, .021), (.120, .0135, .022), (.066, .0125, .021), (.060, .010, .019))], "grip", seg=16, axis_up=(0, 0, 1), power=2.6)
    torus((-.016, y - .036, lz - .004), (1, 0, 0), .010, .0026, "zinc", seg=16, rseg=6)
    seal((-.016, y - .046, lz - .010), "lever", turn=-6)


SHOTS = {}
