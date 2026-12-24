"""Things of folded sheet with a door: the crew's locker, the switch cabinet, the small box on a wall and the first aid cabinet."""
import marks
from box import *
from PIL import Image, ImageDraw, ImageFilter

LOCKER = paint("locker", "#4E554D", rust=.62, wear=.72, dirt=.7, fade=.3, rough=.52)
LOCKER_IN = paint("locker_in", "#484F46", rust=.35, wear=.1, dirt=.75, fade=0)
CAB = paint("cab", "#5C5D58", rust=.42, wear=.6, dirt=.95, fade=.3, rough=.5)
CAB_IN = paint("cab_in", "#62625B", rust=.2, wear=-.25, dirt=.6, fade=0)
GEAR = paint("gear_plate", "#7E7D74", rust=.12, wear=.05, dirt=.55, fade=0)
PLINTH = paint("plinth", "#262827", rust=.7, wear=.8, dirt=.8)
WALL = paint("wall_paint", "#394644", rust=.6, wear=.75, dirt=.7, fade=.45, rough=.48)
WALL_IN = paint("wall_in", "#4B5250", rust=.35, wear=.1, dirt=.7, fade=0)
ENAMEL = paint("enamel", "#878069", rust=.55, wear=.68, dirt=.5, fade=.1, rough=.32, primer="#14110E")
ENAMEL_IN = paint("enamel_in", "#8A8574", rust=.2, wear=.05, dirt=.45, fade=0, rough=.35, primer="#14110E")
SIGN = paint("sign", "#7C7663", rust=.5, wear=.7, dirt=.6, fade=0)
INK = paint("sign_black", "#090909", rust=.45, wear=.9, dirt=.35, fade=0, rough=.85, primer="#6B6553")
BLACK = plastic("black_plastic", "#161717", rough=.5, under="#4A4A48")
PALE = plastic("pale_plastic", "#6E6C62", rough=.5, wear=.2)
DUCT = plastic("duct", "#4C4F4E", rough=.55, wear=.2)
LIB["card"] = dict(kind="soft", col="#6F6750", rough=.95, dirt=.6)
LIB["drawing"] = dict(kind="soft", col="#7D7762", rough=.95, dirt=.5)
LIB["gauze"] = dict(kind="soft", col="#8E8775", rough=.97, grain=.002, bump=.6, dirt=.4)
LIB["cloth"] = dict(kind="soft", col="#3C4144", rough=.97, grain=.0022, bump=.6, dirt=.5)
LIB["glassy"] = dict(kind="soft", col="#1C201F", rough=.16, dirt=.35)
LIB["bottle"] = dict(kind="soft", col="#24170E", rough=.15, dirt=.35)
LIB["mirror"] = dict(kind="soft", col="#565D5E", rough=.18, dirt=.7)   # blind with age
LIB["copper"] = dict(kind="bare", col="#7A4B2E", rough=.4, rust=0, dirt=.4)
for name, col in dict(w_black="#121212", w_grey="#5A5C5B", w_brown="#3A2418", w_blue="#2E3B46", w_earth="#4A5433").items():
    LIB[name] = dict(kind="soft", col=col, rough=.5, dirt=.35)


# ------------------------------------------------------------------------------------------------ folded sheet
def wrap(rect, loops, material, k=0, to=None, inner=None, turns=99):
    """Sheet folded round a rectangle (x0, x1, z0, z1): one loop after the other as (how far in, y, corner radius). From loop `turns` on it is `inner`."""
    x0, x1, z0, z1 = rect
    bm = bmesh.new()
    rows = []
    for d, y, r in loops:
        r, row = max(r, .0003) if k else 0, []
        for cx, cz, sx, sz, a0 in ((x1, z1, 1, 1, 0), (x0, z1, -1, 1, 90), (x0, z0, -1, -1, 180), (x1, z0, 1, -1, 270)):
            for i in range(k + 1):
                a = math.radians(a0 + (90 * i / k if k else 45))
                row.append(bm.verts.new((cx - sx * (d + r) + (r * math.cos(a) if k else 0), y, cz - sz * (d + r) + (r * math.sin(a) if k else 0))))
        rows.append(row)
    for n, (p, q) in enumerate(zip(rows, rows[1:])):
        for i in range(len(p)):
            j = (i + 1) % len(p)
            bm.faces.new((p[i], p[j], q[j], q[i])).material_index = int(n >= turns)
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1]).material_index = int(len(rows) > turns)
    if to is not None:
        bm.transform(to)
    return kit._finish(bm, material, mats=[material, inner] if inner else None)


def settle(ob, angle=50):
    """Flat sheet is shaded flat and its folds round. Call it last."""
    ob.data.set_sharp_from_angle(angle=math.radians(angle))
    m = ob.modifiers.new("n", "WEIGHTED_NORMAL")
    m.keep_sharp, m.weight = True, 50
    return R._apply(ob)


def fine(ob, size):
    """Points for the dents. Both skins of the sheet are cut the same way, or one would come through the other."""
    grid(ob, size)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for f in [f for f in bm.faces if len(f.verts) == 4]:
        by = sorted(f.verts, key=lambda v: v.co.x + 1.13 * v.co.y + 1.31 * v.co.z)
        a, b = by[0], by[-1]
        if not any(e.other_vert(a) is b for e in a.link_edges):
            bmesh.utils.face_split(f, a, b)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def split(ob, across=(), up=(), planes=()):
    """Cuts a front at these heights and these x: a face that is nearly all behind a louvre or a plate would be taken for one that nobody sees."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for at, no in [((0, 0, z), (0, 0, 1)) for z in across] + [((x, 0, 0), (1, 0, 0)) for x in up] + list(planes):
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=at, plane_no=no)
    bm.to_mesh(ob.data)
    bm.free()


def knock(ob, at, size, depth, turn=0.0):
    """A dent in a front with a point to it, as a boot or the corner of a trolley makes: size (along, across), turn: degrees."""
    at, c, s = Vector(at), math.cos(math.radians(turn)), math.sin(math.radians(turn))
    for v in ob.data.vertices:
        x, z = v.co.x - at.x, v.co.z - at.z
        d = math.hypot((x * c + z * s) / size[0], (z * c - x * s) / size[1])
        if d < 1:
            v.co.y += depth * (1 - d) ** 1.6
        elif d < 1.5:                                                    # the sheet round it comes forward a little
            v.co.y -= depth * .10 * math.sin((d - 1) * 2 * math.pi) ** 2
    ob.data.update()


def warp(ob, amount=.001, size=.28):
    """Sheet that is no longer quite flat."""
    for v in ob.data.vertices:
        v.co.y += mnoise.noise(v.co * V(1, 0, 1) / size + V(S.seed * 3.3, 0, 0)) * amount * 2
    ob.data.update()


def pan(rect, front, depth, material, r=0.0, k=0, edge=.004, lip=.016, t=.0015, slots=(), inner=None, bead=()):
    """A door or lid: a sheet with its edges folded back and in again. slots: (x, z, w, h) cut through it."""
    c = lambda d: max(r - d, 0)  # noqa: E731
    loops = [(edge, front, c(edge)), (edge * .3, front + edge * .3, c(edge * .3)), (0, front + edge, r), (0, front + depth - .0015, r), (.0015, front + depth, c(.0015)), (lip, front + depth, c(lip)),
             (lip, front + depth - t, c(lip)), (t, front + depth - t, c(t)), (t, front + edge, c(t)), (edge, front + t, c(edge))]
    loops = [(d, front + y, q) for d, y, q in bead] + loops                  # what is pressed into its face, from the middle out
    ob = wrap(rect, loops, material, k, inner=inner, turns=5 + len(bead))
    if slots:
        cut(ob, *[kit.box((w, .02, h), (x, front, z), material, bevel=0) for x, z, w, h in slots], bevel=0)
    return ob


def carcass(rect, front, back, material, flange=.03, r=0.0, k=0, edge=.004, t=.0015, into=.014, slots=(), inner=None):
    """The box behind the door: open at the front, where its sheet turns in as a frame."""
    c = lambda d: max(r - d, 0)  # noqa: E731
    loops = [(0, back, r), (0, front + edge, r), (edge * .3, front + edge * .3, c(edge * .3)), (edge, front, c(edge)), (flange, front, c(flange)), (flange, front + into, c(flange)), (t, front + into, c(t)), (t, back - t, c(t))]
    ob = wrap(rect, loops, material, k, inner=inner, turns=5)
    if slots:
        cut(ob, *[kit.box((.02, w, h), (x, y, z), material, bevel=0) for x, y, z, w, h in slots], bevel=0)
    return ob


def hood(at, w, material, normal="-y", h=.020, out=.0085):
    """One louvre pressed out of the sheet: closed at its ends, open below. The slot behind it is cut by pan()."""
    t = .0011
    us = [(-1, 0), (-.955, .62), (-.90, .93), (-.82, 1), (.82, 1), (.90, .93), (.955, .62), (1, 0)]
    vs = [(0, .5), (.55, .28), (.95, -.12), (1, -.5)]
    bm = bmesh.new()
    a = [[bm.verts.new((u * w / 2, -out * e * o - .0002, z * h)) for o, z in vs] for u, e in us]
    b = [[bm.verts.new((u * (w / 2 - t), min(t, -out * e * o + t), z * h - (t if i == 0 else 0))) for i, (o, z) in enumerate(vs)] for u, e in us]
    for rows in (a, b):
        for p, q in zip(rows, rows[1:]):
            for i in range(len(vs) - 1):
                bm.faces.new((p[i], p[i + 1], q[i + 1], q[i]))
    for i in range(len(us) - 1):
        for j in (0, len(vs) - 1):
            bm.faces.new((a[i][j], a[i + 1][j], b[i + 1][j], b[i][j]))
    for i in (0, len(us) - 1):
        for j in range(len(vs) - 1):
            bm.faces.new((a[i][j], a[i][j + 1], b[i][j + 1], b[i][j]))
    ob = kit._finish(bm, material, angle=70)
    turn = {"-y": 0, "+x": math.pi / 2, "-x": -math.pi / 2}[normal]
    ob.data.transform(Matrix.Translation(at) @ Matrix.Rotation(turn, 4, "Z"))


def slot_of(x, z, w, h=.020): return x, z - h * .28, w * .9, h * .40


def hinge(at, moves, leaf=.024, h=.075, r=.0055, side=1, material="iron", y_body=0.0):
    """A knuckle hinge round the axis at `at`: the middle knuckle and one leaf go with the door. side: 1 if the door lies to the right of it."""
    here = S.current
    x, y, z = at
    part("body")
    for s in (-1, 1):
        rod((x, y, z + s * h * .18), (x, y, z + s * h * .5), r, material, seg=10)
    kit.box((leaf, .002, h), (x - side * (leaf / 2 + r * .3), y_body, z), material, bevel=0)
    kit.box((.002, abs(y_body - y), h * .30), (x - side * r * .4, (y_body + y) / 2, z + h * .34), material, bevel=0)
    for s in (-1, 1):
        rivet((x - side * leaf * .68, y_body - .001, z + s * h * .27), (0, -1, 0), .0034, material)
    part(moves)
    rod((x, y, z - h * .165), (x, y, z + h * .165), r, material, seg=10)
    kit.box((r * 2, .002, h * .30), (x + side * r, y + .001, z), material, bevel=0)
    part(here)


def wire(pts, r, material, res=3, seg=4):
    """A thin cable through the points."""
    P = [Vector(p) for p in pts]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]):
        out += [.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for t in (k / res for k in range(res))]
    out.append(P[-2])
    runs = [(b - a).normalized() for a, b in zip(out, out[1:])]
    up = min((V(1, .13, .21), V(.13, 1, .21), V(.13, .21, 1)), key=lambda u: max(abs(u.normalized().dot(d)) for d in runs))   # or it would twist
    ob = kit.loft([(p, r, r) for p in out], material, seg=seg, axis_up=up)
    ob.data.set_sharp_from_angle(angle=math.pi)
    return ob


def bow(pts, w, d, material, seg=10, power=3.0):
    """A flat handle through the points: w across, d thick."""
    ob = kit.loft([(p, w / 2 * f, d / 2 * f) for p, f in pts], material, seg=seg, axis_up=(0, -1, 0), power=power)
    ob.data.set_sharp_from_angle(angle=math.radians(60))
    return ob


def tray(rect, front, back, top, material, t=.002, lip=.022):
    """A shelf with its front edge folded down."""
    x0, x1 = rect
    box((x1 - x0, back - front, t), ((x0 + x1) / 2, (front + back) / 2, top - t / 2), material, bevel=.0006)
    box((x1 - x0, t, lip), ((x0 + x1) / 2, front + t / 2, top - lip / 2), material, bevel=.0006)
    box((x1 - x0, .012, t), ((x0 + x1) / 2, front + .006, top - lip + t / 2), material, bevel=0)


# ------------------------------------------------------------------------------------------------ what hands and boots have left
def smudge(seed=1):
    """Where hands have been for years."""
    r = random.Random(seed)
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    for _ in range(26):
        x, y, q = r.gauss(128, 30), r.gauss(128, 38), r.uniform(10, 34)
        d.ellipse([x - q, y - q * 1.3, x + q, y + q * 1.3], fill=r.randrange(60, 170))
    return im.filter(ImageFilter.GaussianBlur(16))


def scuffs(seed=1, n=26, lean=0.0):
    """Scrapes of boots and trolleys."""
    r = random.Random(seed)
    im = Image.new("L", (512, 256), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, y, L, a = r.gauss(256, 110), r.gauss(140, 45), r.uniform(20, 130), r.gauss(lean, .28)
        q = [(x + math.cos(a) * L * t, y + math.sin(a) * L * t + 7 * math.sin(t * 2.4 + x)) for t in (0, .25, .5, .75, 1)]
        d.line(q, fill=r.randrange(90, 230), width=r.choice((1, 1, 2, 2, 3, 6)))
    return im.filter(ImageFilter.GaussianBlur(.8))


def tide(seed=1):
    """Rust that climbs from the foot of a sheet, higher here and lower there."""
    r = random.Random(seed)
    top = [0] * 512
    for size, high in ((90, 70), (34, 45), (11, 30)):
        k = [r.random() for _ in range(512 // size + 3)]
        for x in range(512):
            i, f = divmod(x / size, 1)
            top[x] += high * (k[int(i)] * (1 - f) + k[int(i) + 1] * f)
    y = np.arange(256)[:, None]
    a = np.clip((y - 256 + np.array(top) * 1.5) / 60, 0, 1) ** .8 * 235
    return Image.fromarray(a.astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.5))


def streaks(seed=1, n=60):
    """What years of rain have washed down from an edge above."""
    r = random.Random(seed)
    im = Image.new("L", (512, 512), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, w = r.triangular(0, 512), r.choice((2, 3, 5, 9, 16))
        L, f = 512 * r.random() ** 2.2, r.randrange(50, 190)
        for i in range(16):
            d.line([(x + r.uniform(-1, 1), L * i / 16), (x + r.uniform(-1, 1), L * (i + 1) / 16)], fill=int(f * (1 - i / 16)), width=w)
    return im.filter(ImageFilter.GaussianBlur(2))


def swept(seed=1):
    """Arcs that a lever has scratched in the paint, round the top right of the picture."""
    r = random.Random(seed)
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    for _ in range(16):
        q, a = r.uniform(170, 236), r.uniform(92, 160)
        d.arc([246 - q, 10 - q, 246 + q, 10 + q], a, a + r.uniform(8, 50), fill=r.randrange(100, 240), width=r.choice((1, 1, 2, 3)))
    return im.filter(ImageFilter.GaussianBlur(.6))


def dial():
    """The face of a meter: a scale without figures."""
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    d.arc([28, 44, 228, 244], 215, 325, fill=255, width=4)
    for i in range(11):
        a = math.radians(215 + 11 * i)
        q = 78 if i % 5 == 0 else 88
        d.line([(128 + 100 * math.cos(a), 144 + 100 * math.sin(a)), (128 + q * math.cos(a), 144 + q * math.sin(a))], fill=255, width=6 if i % 5 == 0 else 3)
    d.ellipse([112, 174, 144, 206], fill=255)
    return im


def lines():
    """A circuit diagram, much folded."""
    r = random.Random(4)
    im = Image.new("L", (256, 360), 0)
    d = ImageDraw.Draw(im)
    for x in range(30, 240, 26):
        d.line([(x, 24), (x, 330)], fill=200, width=2)
        for _ in range(4):
            y = r.randrange(40, 300)
            d.rectangle([x - 7, y, x + 7, y + 18], fill=0, outline=230, width=2)
    for y in (24, 120, 330):
        d.line([(20, y), (240, y)], fill=200, width=3)
    d.line([(0, 180), (256, 180)], fill=120, width=2)
    return im


# ------------------------------------------------------------------------------------------------ the crew's locker
def _lock_handle(x, z, front):
    """A cast pull on a plate, with an eye for a padlock below it."""
    wrap((x - .023, x + .023, z - .105, z + .085), [(.0015, front - .0035, .010), (0, front - .002, .0115), (0, front + .001, .0115)], "zinc", k=4)
    y = front - .0035
    bow([((x, y + .002, z + .066), 1.15), ((x, y - .014, z + .060), 1.1), ((x, y - .027, z + .040), 1), ((x, y - .031, z), 1), ((x, y - .027, z - .040), 1), ((x, y - .014, z - .060), 1.1), ((x, y + .002, z - .066), 1.15)], .019, .010, "zinc")
    for s in (-1, 1):
        rivet((x, y, z + s * .076), (0, -1, 0), .004)
    torus((x, y - .008, z - .092), (1, 0, 0), .010, .0025, "zinc", seg=18, rseg=7)


def crew_locker():
    """0.80 x 1.80 x 0.50. Two tall doors, a sloping top so that nothing is left on it, a stand of angle iron."""
    k = KINDS["crew_locker"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    front, back, W, foot, low, slope = -.231, .247, .397, .105, 1.662, .285
    door = -.2500
    z0, z1 = .122, 1.642

    part("body")
    ob = carcass((-W, W, foot, low), front, back, LOCKER, flange=.031, edge=.003, inner=LOCKER_IN)
    fine(ob, .085)
    for v in ob.data.vertices:                                           # the top climbs to the back
        if v.co.z > low - .04:
            v.co.z += (v.co.y - front) * slope
    dent(ob, (W, -.06, .52), .19, .018, (1, 0, 0))
    dent(ob, (W, .10, 1.25), .14, .009, (1, 0, 0))
    dent(ob, (-W, -.05, .95), .20, .010, (-1, 0, 0))
    dent(ob, (.18, -.06, low + .05), .20, .015, (0, 0, 1))               # under the dent in the roof
    warp(ob, .0010, .30)
    settle(ob)
    tilt = Matrix.Translation((0, front, low)) @ Matrix.Rotation(math.atan(slope), 4, "X")     # the roof: a lid of sheet over it
    L = (back - front) / math.cos(math.atan(slope))
    ob = wrap((-W - .003, W + .003, -.006, L), [(.004, .0035, 0), (.001, .0025, 0), (0, 0, 0), (0, -.020, 0), (.0012, -.020, 0), (.0012, .0015, 0)], LOCKER, to=tilt @ Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
    fine(ob, .085)
    dent(ob, (.18, -.06, low + .05), .16, .010, (0, 0, 1))
    settle(ob)
    # The stand: four legs of angle iron and rails between them.
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * (W - .004), sy * .236 + .004
            prism([(x, y), (x - sx * .034, y), (x - sx * .034, y - sy * .004), (x - sx * .004, y - sy * .004), (x - sx * .004, y - sy * .034), (x, y - sy * .034)], foot, LOCKER, axis="z", at=foot / 2, bevel=.0008)
            box((.040, .040, .004), (x - sx * .019, y - sy * .019, .002), "iron", bevel=.0008)
        box((.004, .42, .026), (sx * (W - .006), .004, foot - .014), LOCKER, bevel=.0008)
    for sy in (-1, 1):
        box((.74, .004, .026), (0, sy * .234 + .004, foot - .014), LOCKER, bevel=.0008)
    box((.030, .015, z1 - z0), (0, front + .0075, (z0 + z1) / 2), LOCKER, bevel=.0012)          # the post between the doors
    a, b = front + .012, back - .001
    prism([(a, foot + .001), (b, foot + .001), (b, low + (b - front) * slope - .001), (a, low + (a - front) * slope - .001)], .0022, LOCKER_IN, axis="x", bevel=0)
    # Inside the left half: shelf, hat shelf, rail.
    tray((-W + .002, -.002), front + .022, back - .002, .750, LOCKER_IN)
    tray((-W + .002, -.002), front + .040, back - .002, 1.500, LOCKER_IN)
    rod((-W, .0, 1.468), (0, .0, 1.468), .008, "zinc", seg=12)
    for x in (-W + .002, -.004):
        rod((x, 0, 1.468), (x + .003, 0, 1.468), .017, "zinc", seg=14)
    for y in (-.13, .13):                                                # what the shelf rests on
        box((.012, .05, .016), (-.0085, y, .739), LOCKER_IN, bevel=.001)
    # A wire hanger somebody left, against the side.
    x = -.379
    wire([(x, -.006, 1.470), (x, -.001, 1.4785), (x, .007, 1.476), (x, .010, 1.466), (x, .004, 1.455), (x, .002, 1.445), (x, .001, 1.432), (x + .001, -.05, 1.412), (x + .003, -.165, 1.366), (x + .003, -.178, 1.352),
          (x + .003, -.160, 1.345), (x + .002, 0, 1.343), (x + .003, .165, 1.349), (x + .003, .180, 1.357), (x + .002, .165, 1.370), (x + .001, .05, 1.414), (x, .004, 1.434)], .0016, "zinc", res=2)
    # Below, a rag on the floor.
    _rag((-.215, .03, foot + .004), .15, .12, .030, 3)

    for i in range(5):                                                   # the right half is never seen but through the bent corner
        for j in range(6 if i < 4 else 5):
            box((.0705, .001, .24), (.0485 + .0705 * i, front + .017, foot + .125 + .24 * j), "slot", bevel=0)

    # The right door does not open: it is locked, and somebody has tried its corner.
    vent = [1.440 + .029 * i for i in range(5)] + [.215 + .029 * i for i in range(5)]
    mid, w = .187, .185
    ob = pan((.004, -hx - .007, z0, z1), door, .0185, LOCKER, r=.003, k=2, inner=LOCKER_IN)
    split(ob, [z + s * .0098 for z in vent for s in (-1, 1)], (.0475, .0925))
    fine(ob, .041)
    knock(ob, (.215, door, .62), (.21, .13), .030, 24)
    knock(ob, (.10, door, .43), (.12, .08), .014, -30)
    knock(ob, (.27, door, 1.20), (.10, .13), .009, 10)
    warp(ob, .0012, .28)
    for v in ob.data.vertices:
        q = math.hypot(v.co.x - .004, (v.co.z - z0) * .75) / .27
        if q < 1:
            v.co.y -= .026 * (1 - q) ** 2
    settle(ob)
    for z in vent:
        hood((mid, door - (.0 if z > 1 else .0015), z), w, LOCKER)
        kit.box((w * .9, .001, .008), (mid, door - .0012 - (.0 if z > 1 else .0015), z - .0056), "slot", bevel=0)
    _card(mid + .004, 1.365, door)
    _lock_handle(.070, 1.05, door)
    _padlock(.070, door - .0115, .958)
    for z in (.30, .95, 1.52):
        hinge((-hx, hy, z), "body", side=-1, h=.07, leaf=.013, y_body=front - .0012)

    part("door", g(*k["hinge"]))
    ob = pan((hx + .007, -.004, z0, z1), door, .0185, LOCKER, r=.003, k=2, slots=[slot_of(-mid, z, w) for z in vent], inner=LOCKER_IN)
    split(ob, (), (-.0925, -.0475))
    fine(ob, .041)
    knocks = (((-.265, door, .52), (.10, .18), .020, -14), ((-.13, door, .84), (.11, .07), .010, 20), ((-.075, door, .33), (.09, .07), .010, 0), ((-.30, door, .97), (.07, .10), .006, 0))
    for q in knocks:
        knock(ob, *q)
    warp(ob, .0010, .28)
    settle(ob)
    for z in vent:
        hood((-mid, door, z), w, LOCKER)
    _card(-mid, 1.365, door)
    _lock_handle(-.070, 1.05, door)
    for z in (.30, .95, 1.52):
        hinge((hx, hy, z), "door", h=.07, leaf=.013, y_body=front - .0012)
    # Its inside: a stiffener, the nuts of the handle, a mirror and a rail for a towel.
    # What lies closer than 1 cm behind the front would show there as a rusty edge: see Nodes.edge().
    y = door + .0115
    prism([(-.028, y), (-.022, y + .006), (.022, y + .006), (.028, y)], .72, LOCKER_IN, axis="z", at=.76, bevel=.0012)
    last().data.transform(Matrix.Translation((-mid, 0, 0)))
    fine(last(), .05)
    for q in knocks:                                                     # what bent the door bent it too
        knock(last(), *q)
    settle(last())
    y = door + .0015
    for z in (.965, 1.127):
        bolt((-.070, y, z), (0, 1, 0), .005)
    wrap((-.262, -.112, 1.205, 1.395), [(.006, y + .013, .002), (.004, y + .015, .003), (0, y + .015, .006), (0, y + .010, .006)], "zinc", k=2)
    box((.137, .001, .177), (-mid, y + .0136, 1.300), "mirror", bevel=0)
    wire([(-.290, y, 1.16), (-.290, y + .014, 1.158), (-.280, y + .017, 1.157), (-mid, y + .017, 1.156), (-.094, y + .017, 1.157), (-.084, y + .014, 1.158), (-.084, y, 1.16)], .0025, "zinc", res=2, seg=6)
    decal(LOCKER, smudge(3), (-.080, door, 1.03), (0, -1, 0), (0, 0, 1), (.24, .34), "#1D1A14", .35)
    decal(LOCKER, smudge(8), (.075, door, 1.06), (0, -1, 0), (0, 0, 1), (.20, .30), "#1D1A14", .45)
    for x, seed in ((-mid, 2), (mid, 7)):
        decal(LOCKER, tide(seed), (x, door, z0 + .13), (0, -1, 0), (0, 0, 1), (.372, .26), "#3A1D0C", .55)
    for x in (-W, W):
        decal(LOCKER, tide(9 + int(x > 0)), (x, .008, foot + .16), (x, 0, 0), (0, 0, 1), (.48, .32), "#3A1D0C", .55)
    decal(LOCKER, scuffs(5), (.02, door, .24), (0, -1, 0), (0, 0, 1), (.62, .28), "#12110F", .25)
    decal(LOCKER, streaks(8, 50), (0, door, 1.40), (0, -1, 0), (0, 0, 1), (.74, .48), "#22201A", .1)
    decal(LOCKER, scuffs(11, 16, .1), (-.20, door, .74), (0, -1, 0), (0, 0, 1), (.34, .30), "#7C7F78", .3)
    seal((-.070, door - .0115 - .010, .958), "door", turn=7)


def _card(x, z, front):
    """A frame for a name, the card in it faded blank."""
    y = front
    for sx in (-1, 1):
        box((.006, .003, .046), (x + sx * .038, y - .0015, z), "zinc", bevel=.0006)
    box((.082, .003, .006), (x, y - .0015, z - .021), "zinc", bevel=.0006)
    box((.082, .003, .004), (x, y - .0015, z + .021), "zinc", bevel=.0006)
    box((.071, .0008, .037), (x + .001, y - .0012, z - .001), "card", rot=(0, 1.2, 0), bevel=0)
    for sx in (-1, 1):
        rivet((x + sx * .046, y, z), (0, -1, 0), .0028)
        box((.012, .0012, .010), (x + sx * .045, y - .0004, z), "zinc", bevel=0)


def _padlock(x, y, z):
    """Hangs in an eye, rusted shut."""
    wire([(x - .012, y - .012, z - .036), (x - .012, y - .012, z - .018), (x - .009, y - .012, z - .009), (x, y - .012, z - .0065), (x + .009, y - .012, z - .009), (x + .012, y - .012, z - .018), (x + .012, y - .012, z - .036)], .0032, "steel", res=2, seg=7)
    box((.040, .017, .036), (x, y - .012, z - .054), "iron", bevel=.0035)
    for q in (-.012, 0, .012):
        box((.041, .0176, .0016), (x, y - .012, z - .054 + q), "iron", bevel=0)
    disc((x, y - .0205, z - .060), (0, -1, 0), .006, .002, "brass", seg=14, bevel=.0004)


def _rag(at, rx, ry, h, seed):
    """Cloth dropped in a heap."""
    bm = bmesh.new()
    n, m = 12, 26
    rows = [[bm.verts.new((at[0], at[1], at[2] + h))]]
    for i in range(1, n + 1):
        q, row = i / n, []
        for j in range(m):
            a = 2 * math.pi * j / m
            f = 1 + .22 * math.sin(3 * a + seed) + .14 * mnoise.noise(V(math.cos(a) * 2, math.sin(a) * 2, seed))
            fold = abs(mnoise.noise(V(q * 1.7 * math.cos(a), q * 1.7 * math.sin(a), seed * 2.1)))
            row.append(bm.verts.new((at[0] + rx * q * f * math.cos(a), at[1] + ry * q * f * math.sin(a), at[2] + h * (1 - q ** 2.6) * (.35 + 2.4 * fold) + (.004 if i < n else 0))))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for j in range(m):
            q = (j + 1) % m
            bm.faces.new([a[0], b[j], b[q]] if len(a) == 1 else [a[j], b[j], b[q], a[q]])
    kit._finish(bm, "cloth", angle=70)


# ------------------------------------------------------------------------------------------------ the switch cabinet
def _gland(at, axis, r, cable_to=None, material="w_black"):
    """A nut that holds a cable where it goes through the sheet."""
    a, at = Vector(axis).normalized(), Vector(at)
    rod(at, at + a * r * .55, r * 1.25, "zinc", seg=6)
    lathe([(r * 1.02, r * .5), (r * 1.02, r * 1.3), (r * .85, r * 1.75), (r * .62, r * 1.85), (0, r * 1.85)], at, a, BLACK, seg=12)
    if cable_to:
        wire([at + a * r * 1.4, *cable_to], r * .58, material, res=2, seg=8)


def _breaker(x, y, z, on=True):
    """One pole, on its rail."""
    prism([(y, z - .040), (y - .030, z - .040), (y - .030, z - .024), (y - .043, z - .022), (y - .043, z + .022), (y - .030, z + .024), (y - .030, z + .040), (y, z + .040)], .0168, PALE, axis="x", at=x, bevel=0)
    box((.0085, .010, .012), (x, y - .046, z + (.004 if on else -.006)), BLACK, rot=(-22 if on else 22, 0, 0), bevel=0)
    for s in (-1, 1):
        _screw(x, y - .0306, z + s * .032, .0040)


def _contactor(x, y, z):
    box((.046, .034, .078), (x, y - .017, z), BLACK, bevel=0)
    box((.044, .012, .044), (x, y - .040, z), DUCT, bevel=0)
    box((.016, .004, .012), (x, y - .047, z + .004), BLACK, bevel=0)
    for q in (-.015, 0, .015):
        for s in (-1, 1):
            _screw(x + q, y - .0347, z + s * .031, .0046)


def _leaf(at, size, normal, material):
    """One face: a slit, or a mark on something small."""
    n = Vector(normal)
    a, b = (V(0, 0, 1) if abs(n.x) > .5 else V(1, 0, 0)) * size[0] / 2, V(0, 1, 0) * size[1] / 2
    bm = bmesh.new()
    f = bm.faces.new([bm.verts.new(Vector(at) + q) for q in (-a - b, a - b, a + b, b - a)])
    f.normal_update()
    if f.normal.dot(n) < 0:
        f.normal_flip()
    _loose_face(bm, material)


def _loose_face(bm, material):
    """kit._finish would turn a single face as it likes."""
    me = D.meshes.new("m")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(kit.mat(material))
    ob = D.objects.new("o", me)
    C.scene.collection.objects.link(ob)
    S.parts[S.current]["objs"].append(ob)


def _screw(x, y, z, r, material="steel"):
    """The head of a small screw that looks at the viewer."""
    bm = bmesh.new()
    ring = [bm.verts.new((x + r * math.cos(a), y, z + r * math.sin(a))) for a in (math.pi * k / 4 for k in range(8))]
    f = bm.faces.new(ring)
    f.normal_update()
    if f.normal.y > 0:
        f.normal_flip()
    _loose_face(bm, material)


def _nut(at, r, material="zinc"):
    rod(at, Vector(at) + V(0, -r * .8, 0), r, material, seg=6)


def _duct(p, q, y, w=.034, d=.045, pitch=.0165):
    """A channel for wires with slits in its sides, from p to q (x, z)."""
    (x0, z0), (x1, z1) = p, q
    level = abs(x1 - x0) > abs(z1 - z0)
    c = ((x0 + x1) / 2, y - d / 2, (z0 + z1) / 2)
    L = abs(x1 - x0) if level else abs(z1 - z0)
    box((L, d - .004, w) if level else (w, d - .004, L), (c[0], c[1] + .002, c[2]), DUCT, bevel=0)
    box((L, .005, w + .003) if level else (w + .003, .005, L), (c[0], y - d + .0025, c[2]), DUCT, bevel=.0012)
    n = int(L / pitch)
    for i in range(n):
        t = (i + .5) / n - .5
        for s in (-1, 1):
            if level:
                _leaf((c[0] + t * L, y - d * .46, c[2] + s * (w / 2 + .0004)), (.0045, d * .66), (0, 0, s), "slot")
            else:
                _leaf((c[0] + s * (w / 2 + .0004), y - d * .46, c[2] + t * L), (.0045, d * .66), (s, 0, 0), "slot")


def _rail(x0, x1, y, z):
    """A hat rail with its holes."""
    box((x1 - x0, .0012, .027), ((x0 + x1) / 2, y - .006, z), "zinc", bevel=0)
    for s in (-1, 1):
        box((x1 - x0, .0055, .0012), ((x0 + x1) / 2, y - .0088, z + s * .0135), "zinc", bevel=0)
        box((x1 - x0, .0012, .005), ((x0 + x1) / 2, y - .0112, z + s * .0155), "zinc", bevel=0)


def _swing_lever(x, z, front, reach, handle, plate, material="zinc"):
    """The long plate on the door and the lever that turns over it. z: the pivot; reach: how far down the lever goes."""
    part("door")
    wrap((x - plate / 2, x + plate / 2, z - reach - .045, z + .048), [(.003, front - .010, plate / 2 - .004), (0, front - .007, plate / 2 - .001), (0, front + .001, plate / 2 - .001)], BLACK, k=6)
    for q in (z + .034, z - reach - .034):
        rivet((x, front - .010, q), (0, -1, 0), .0042)
    b = z - reach - .010                                                 # the staple the lever is sealed to
    wire([(x - .009, front - .004, b), (x - .009, front - .030, b), (x - .006, front - .035, b), (x + .006, front - .035, b), (x + .009, front - .030, b), (x + .009, front - .004, b)], .0024, "steel", res=2, seg=7)
    part("lever")
    y = front - .0105
    lathe([(.0235, 0), (.0235, .012), (.021, .017), (.012, .0195), (0, .0195)], (x, y, z), (0, -1, 0), material, seg=26, angle=40)
    bow([((x, y - .008, z + .010), .95), ((x, y - .011, z - .015), 1), ((x, y - .017, z - .040), .92), ((x, y - .024, z - .065), .90), ((x, y - .026, z - reach * .62), .95), ((x, y - .024, z - reach * .85), 1.0), ((x, y - .021, z - reach + .003), .85), ((x, y - .020, z - reach), .55)],
        handle, .013, material, seg=12, power=2.8)
    disc((x, y - .0195, z), (0, -1, 0), .0085, .003, "steel", seg=18, bevel=.0008)
    box((.0014, .0014, .012), (x, y - .0211, z), "slot", bevel=0)
    return Vector((x, front - .035, b))


def switch_cabinet():
    """0.80 x 1.80 x 0.50. One wide door with a lever, a plinth, a roof that sheds the rain; behind it plates full of switchgear."""
    k = KINDS["switch_cabinet"]["opening"]["parts"]
    hx, hy, _ = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    front, back, W, foot, top, door = -.2265, .247, .388, .10, 1.768, -.250
    z0, z1 = .128, 1.742
    r = S.rng

    part("body")
    side = [(W, .02, 1.50 + .032 * i, .20, .009) for i in range(5)]
    ob = carcass((-W, W, foot, top), front, back, CAB, flange=.036, edge=.005, r=.004, k=2, slots=side, inner=CAB_IN)
    fine(ob, .16)
    dent(ob, (W, .05, 1.02), .22, .008, (1, 0, 0))
    settle(ob)
    for _, y, z, _, _ in side:
        hood((W, y, z + .0065), .215, CAB, normal="+x", h=.023, out=.010)
    # The roof: a shallow tray upside down with its front drawn out over the door.
    lay = Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1)))
    ob = wrap((-.400, .400, -.272, .248), [(.030, 1.800, 0), (.006, 1.7955, 0), (.0015, 1.794, 0), (0, 1.790, 0), (0, 1.758, 0), (.0015, 1.758, 0), (.0015, 1.785, 0)], CAB, to=lay)
    fine(ob, .10)
    dent(ob, (-.15, -.05, 1.80), .20, .006, (0, 0, 1))
    settle(ob)
    for x in (-.36, .36):                                                # where the lifting eyes were: two plugs
        bolt((x, .20, 1.7965), (0, 0, 1), .011)
    # The plinth, set back, with holes for the fork of a truck.
    ob = box((.756, .44, foot + .0008), (0, .018, foot / 2 + .0004), PLINTH, bevel=0)
    cut(ob, *[kit.box((.15, .60, .046), (x, 0, .050), PLINTH, bevel=0) for x in (-.19, .19)], bevel=.002)
    for x in (-.33, 0, .33):
        bolt((x, -.202, .055), (0, -1, 0), .008)
    for y in (-.15, .19):
        bolt((.378, y, .055), (1, 0, 0), .008)
    # Cables leave at the side: three glands, one of them blind, one with a cable that was cut.
    _gland((W, .03, .205), (1, 0, 0), .013)
    _gland((W, .09, .205), (1, 0, 0), .016, [(W + .040, .092, .196), (W + .036, .096, .165), (W + .030, .10, .128)])
    _gland((W, .155, .205), (1, 0, 0), .016)
    _cabinet_inside(W, back, r)
    for z in (.32, .95, 1.56):
        hinge((hx, hy, z), "door", h=.085, r=.0068, leaf=.022, y_body=front - .0012)

    part("door", g(*k[0]["hinge"]))
    vent = [.235 + .030 * i for i in range(7)]
    ob = pan((hx + .009, .364, z0, z1), door, .021, CAB, r=.005, k=2, edge=.005, lip=.024, t=.002, slots=[slot_of(0, z, .34, .022) for z in vent], inner=CAB_IN)
    c, h, lean = V(-.020, door - .0012, 1.315), .215, Matrix.Rotation(math.radians(1.6), 4, "Y")      # where the warning goes
    pts = [c + lean @ V(x, 0, z) for x, z in _triangle(h, .026, .0004)]
    split(ob, planes=[(a, (b - a).cross(V(0, 1, 0))) for a, b in zip(pts[2::3], pts[3::3] + pts[:1])])      # its sides and its corners
    fine(ob, .068)
    knock(ob, (-.10, door, .72), (.21, .11), .013, -18)
    knock(ob, (.24, door, .60), (.08, .12), .009, 25)
    knock(ob, (-.27, door, 1.10), (.07, .10), .006, 0)
    warp(ob, .0006, .35)
    settle(ob)
    for z in vent:
        hood((0, door, z), .34, CAB, h=.022, out=.010)
    x0, x1 = hx + .009, .364                                             # the rubber that the frame bites into
    for x in (x0 + .013, x1 - .013):
        kit.box((.010, .0058, z1 - z0 - .016), (x, door + .0235, (z0 + z1) / 2), "rubber", bevel=0)
    for z in (z0 + .013, z1 - .013):
        kit.box((x1 - x0 - .036, .0058, .010), ((x0 + x1) / 2, door + .0235, z), "rubber", bevel=0)
    # In its face: a meter, two dead lamps, a button and a switch.
    x, z, y = -.155, 1.585, door
    box((.096, .012, .096), (x, y - .006, z), BLACK, bevel=.003)
    box((.085, .002, .085), (x, y - .0125, z), "drawing", bevel=0)
    decal("drawing", dial(), (x, y - .0135, z + .002), (0, -1, 0), (0, 0, 1), (.074, .074), "#0E0E0D", .1)
    _flat([(-.0008, -.006), (.0008, -.006), (.0005, .036), (-.0005, .036)], Matrix.Translation((x, y - .0137, z - .016)) @ Matrix.Rotation(math.radians(-40), 4, "Y"), "slot")
    for q in (-1, 1):
        box((.006, .004, .096), (x + q * .045, y - .0135, z), BLACK, bevel=.0008)
        box((.086, .004, .006), (x, y - .0135, z + q * .045), BLACK, bevel=.0008)
    for i, x in enumerate((-.035, .035, .105, .175)):
        lathe([(.0185, 0), (.0185, .004), (.0165, .007), (.0125, .0075)] + ([(.0125, .011), (.010, .015), (0, .0165)] if i < 2 else [(.0125, .0045), (0, .0045)] if i == 2 else [(.0125, .012), (0, .012)]), (x, y, z), (0, -1, 0), "zinc" if i != 1 else BLACK, seg=22, angle=40)
        if i < 2:
            lathe([(.0122, .0076), (.0122, .0125), (.0095, .0162), (0, .0178)], (x, y, z), (0, -1, 0), "glassy", seg=18, angle=60)
        elif i == 2:
            lathe([(.0115, .004), (.0115, .0090), (.010, .0100), (0, .0100)], (x, y, z), (0, -1, 0), BLACK, seg=18, angle=40)
        else:
            box((.0065, .014, .034), (x, y - .017, z), BLACK, rot=(0, 38, 0), bevel=.0015)
        box((.034, .0012, .012), (x, y - .0004, z - .034), "slot", bevel=0)
    # The warning: an enamel plate, pale with a black flash.
    pts = _triangle(h, .026)
    ob = kit.prism(pts, .0018, SIGN, axis="y", bevel=.0004)
    ob.data.transform(Matrix.Translation(c) @ lean)
    m = Matrix.Translation(c + V(0, -.0011, 0)) @ lean
    _flat(_triangle(h, .026, .009), m, INK, hole=_triangle(h, .026, .0245))      # raised a hair, as enamel is, so that its edges stay sharp
    _flat([(x * .00072, z * .00072 - .021) for x, z in ((9, 62), (-31, -10), (-5, -10), (-17, -66), (31, 13), (4, 13), (24, 62))], m, INK)
    for x, z in ((0, .0620), (-.0790, -.0810), (.0790, -.0810)):
        rivet(c + V(x + z * .028, -.0010, z - x * .028), (0, -1, 0), .0032)
    decal(CAB, swept(2), (lx - .062, door, lz - .088), (0, -1, 0), (0, 0, 1), (.21, .21), "#85857F", .05)
    decal(CAB, smudge(4), (lx - .01, door, lz - .08), (0, -1, 0), (0, 0, 1), (.26, .40), "#1B1813", .35)
    decal(CAB, streaks(3), (0, door, z1 - .36), (0, -1, 0), (0, 0, 1), (.70, .72), "#211E17", .05)
    decal(CAB, streaks(6, 26), (0, door, .215), (0, -1, 0), (0, 0, 1), (.36, .17), "#2A1A0E", .15)
    decal(CAB, tide(4), (0, door, z0 + .075), (0, -1, 0), (0, 0, 1), (.71, .15), "#3A1F0F", .6)
    for x in (-W, W):
        decal(CAB, streaks(12 + int(x > 0), 44), (x, .01, 1.41), (x, 0, 0), (0, 0, 1), (.46, .70), "#211E17", .05)
        decal(CAB, tide(14 + int(x > 0)), (x, .01, foot + .09), (x, 0, 0), (0, 0, 1), (.46, .18), "#3A1F0F", .6)
    decal(CAB, scuffs(9, 22), (.05, door, .175), (0, -1, 0), (0, 0, 1), (.60, .22), "#141311", .3)
    # Its inside: bars that lock above and below, stiffeners, a pocket with the plans.
    y = door + .002
    for z in (.47, 1.44):
        _hat(z, y)
    x = .322
    for a, b in ((lz + .035, 1.722), (.150, lz - .035)):
        box((.016, .005, b - a), (x, door + .030, (a + b) / 2), "zinc", bevel=.0008)
    box((.052, .020, .096), (x - .014, door + .020, lz), "zinc", bevel=.002)
    for z in (.42, .78, 1.38, 1.66):
        box((.030, .019, .018), (x, door + .0215, z), BLACK, bevel=0)
    wrap((-.215, .165, .640, .900), [(.002, y + .040, .004), (0, y + .038, .005), (0, y + .014, .005)], CAB_IN, k=2)
    box((.374, .0006, .036), (-.025, y + .0405, .882), "slot", bevel=0)
    box((.21, .004, .30), (-.045, y + .022, .840), "drawing", rot=(0, 2.5, 0), bevel=0)
    decal("drawing", lines(), (-.045, y + .024, .850), (0, 1, 0), (0, 0, 1), (.18, .25), "#2A2824", .1)
    at = _swing_lever(lx, lz, door, .165, .034, .056)
    seal(at + V(0, .001, .001), "lever", turn=5)


def _flat(pts, m, material, hole=None):
    """An outline laid on something, with a hole of as many corners or none."""
    bm = bmesh.new()
    a = [bm.verts.new(m @ V(x, 0, z)) for x, z in pts]
    if hole:
        b = [bm.verts.new(m @ V(x, 0, z)) for x, z in hole]
        fs = [bm.faces.new((a[i], a[(i + 1) % len(a)], b[(i + 1) % len(a)], b[i])) for i in range(len(a))]
    else:
        fs = [bm.faces.new(a)]
    for f in fs:
        f.normal_update()
        if f.normal.y > 0:
            f.normal_flip()
    _loose_face(bm, material)


def _hat(z, y):
    """A stiffener across the inside of the door."""
    y += .0100
    pts = [(y, z - .026), (y + .008, z - .020), (y + .008, z + .020), (y, z + .026)]
    prism(pts, .632, CAB_IN, axis="x", at=.004, bevel=.001)


def _triangle(h, r, d=0.0):
    """An upright triangle with round corners, its middle at half its height. d: how far in from its edge."""
    w = h * 1.12
    pts = []
    for (cx, cz), a0 in (((0, h / 2 - r * 1.95), 30), ((-w / 2 + r * 1.65, -h / 2 + r), 150), ((w / 2 - r * 1.65, -h / 2 + r), 270)):
        for i in range(6):
            a = math.radians(a0 + 120 * i / 5)
            pts.append((cx + (r - d) * math.cos(a), cz + (r - d) * math.sin(a)))
    return pts


def _cabinet_inside(W, back, r):
    """A plate full of switchgear behind a shelf. Nothing between the shelf and 0.80 m above it comes further out than y = .16."""
    y = .222
    box((.768, .003, 1.655), (0, y + .0015, .934), GEAR, bevel=0)
    for x in (-.335, .335):
        for z in (.19, .95, 1.70):
            _nut((x, y, z), .006)
            rod((x, y + .003, z), (x, back, z), .006, "zinc", seg=6)
    tray((-.350, .350), -.182, .150, .650, "zinc", lip=.026)
    for s in (-1, 1):
        box((.036, .40, .003), (s * .366, .0, .6455), "zinc", bevel=.0006)
        box((.003, .40, .030), (s * .3835, .0, .632), "zinc", bevel=.0006)
        for q in (-.13, .10):
            bolt((s * .345, q, .650), (0, 0, 1), .005)
    for x in (-.305, .305):
        _duct((x, .70), (x, 1.70), y, w=.036)
    for z in (1.485, 1.225, .965, .720):
        _duct((-.285, z), (.285, z), y)
    # Three rows of gear between the ducts.
    _rail(-.285, .285, y, 1.355)
    for i in range(20):
        if i not in (5, 12, 13):
            _breaker(-.215 + i * .0176 + (.03 if i > 5 else 0) + (.02 if i > 12 else 0), y - .012, 1.355, on=i not in (2, 9, 16))
    _rail(-.285, .285, y, 1.095)
    for i, x in enumerate((-.235, -.180, -.125, -.040, .015)):
        _contactor(x, y - .012, 1.095)
    box((.120, .040, .090), (.150, y - .032, 1.095), PALE, bevel=.002)       # a relay with a grey window
    box((.070, .002, .030), (.150, y - .053, 1.110), "glassy", bevel=0)
    for q in (-.040, -.020, 0, .020, .040):
        for s in (-1, 1):
            _screw(.150 + q, y - .0527, 1.095 + s * .037, .0044)
    _rail(-.285, .285, y, .842)
    for i in range(36):
        x = -.262 + i * .0148
        if i in (11, 24):
            continue
        box((.0125, .036, .052), (x, y - .030, .842), PALE if i % 12 < 9 else DUCT, bevel=0)
        _screw(x, y - .0486, .852, .0042)
    # Above: the main switch, fuses, and a transformer below on the floor.
    box((.125, .075, .130), (-.205, y - .040, 1.600), BLACK, bevel=.003)
    box((.090, .010, .060), (-.205, y - .082, 1.600), DUCT, bevel=.002)
    box((.020, .040, .055), (-.205, y - .105, 1.608), BLACK, rot=(14, 0, 0), bevel=.004)
    for x in (-.075, .000, .075):
        box((.058, .034, .130), (x, y - .017, 1.600), PALE, bevel=.002)
        rod((x, y - .052, 1.572), (x, y - .052, 1.628), .019, "gauze", seg=14, bevel=.002)
        for s in (-1, 1):
            box((.030, .034, .012), (x, y - .046, 1.600 + s * .036), "copper", bevel=.001)
            _nut((x, y - .034, 1.600 + s * .054), .006)
    box((.115, .055, .115), (.205, y - .028, 1.600), CAB_IN, bevel=.002)
    for i in range(6):
        box((.095, .001, .005), (.205, y - .0560, 1.565 + i * .014), "slot", bevel=0)
    floor = .1015
    box((.62, .30, .003), (0, .04, floor + .006), "zinc", bevel=.0008)
    for x in (-.24, -.16, -.08):
        _gland((x, .13, floor + .007), (0, 0, 1), .021, [(x, .13, .24), (x - .004, .155, .40), (x - .020, .190, .55), (x - .03, .196, .66), (x - .03, .196, .70)], "w_black" if x != -.16 else "w_grey")
    for i in range(9):                                                   # the core of the transformer, then its coils
        box((.150, .0085, .150), (.17, .055 + i * .0105, floor + .083), "iron", bevel=0)
    for x in (.120, .220):
        rod((x, .098, floor + .030), (x, .098, floor + .136), .042, "copper", seg=20, bevel=.004)
    for sx in (-1, 1):
        box((.020, .16, .004), (.17 + sx * .060, .098, floor + .010), "zinc", bevel=.0008)
    # Wires: short ones from each terminal into its duct, and a few that hang loose.
    cols = ("w_black", "w_grey", "w_black", "w_brown", "w_blue")
    for i in range(20):
        if i in (5, 12, 13):
            continue
        x = -.215 + i * .0176 + (.03 if i > 5 else 0) + (.02 if i > 12 else 0)
        for s, d in ((-1, 1.244), (1, 1.466)):
            if s < 0 or i % 2:
                wire([(x, y - .040, 1.355 + s * .034), (x + r.uniform(-.003, .003), y - .047, 1.355 + s * .046), (x + r.uniform(-.004, .004), y - .038, (1.355 + s * .046 + d) / 2), (x + r.uniform(-.006, .006), y - .024, d)], .0019, r.choice(cols), res=2)
    for x in (-.235, -.180, -.125, -.040, .015):
        for q in (-.015, 0, .015):
            for s, d in ((-1, .984), (1, 1.206)) if q else ((1, 1.206),):
                wire([(x + q, y - .046, 1.095 + s * .032), (x + q, y - .053, 1.095 + s * .046), (x + q + r.uniform(-.004, .004), y - .034, (1.095 + s * .05 + d) / 2), (x + q, y - .024, d)], .0021, r.choice(cols), res=1)
    for i in range(36):
        if i % 5 in (0, 1, 3) and i not in (11, 24):
            x = -.262 + i * .0148
            wire([(x, y - .046, .866), (x + r.uniform(-.003, .003), y - .046, .885), (x + r.uniform(-.006, .006), y - .036, .915), (x, y - .022, .948)], .0018, r.choice(cols), res=1)
    for pts, q, m in (([(.245, y - .030, 1.225), (.268, .176, 1.215), (.282, .168, 1.13), (.290, .166, 1.02), (.300, .150, .93), (.316, .120, .88)], .0024, "w_grey"),
                      ([(.252, y - .030, 1.225), (.290, .172, 1.235), (.318, .150, 1.17), (.326, .130, 1.06), (.322, .118, .985)], .0024, "w_brown"),
                      ([(-.250, y - .030, 1.485), (-.290, .165, 1.50), (-.330, .120, 1.40), (-.338, .090, 1.20), (-.334, .075, 1.03), (-.326, .060, .92)], .0032, "w_black"),
                      ([(-.262, y - .030, 1.485), (-.300, .160, 1.47), (-.322, .140, 1.36), (-.318, .125, 1.25)], .0022, "w_blue"),
                      ([(.10, .10, 1.752), (.08, .09, 1.66), (.12, .06, 1.58), (.17, .05, 1.565), (.21, .07, 1.60), (.24, .09, 1.70)], .0036, "w_black"),
                      ([(.120, .098, floor + .135), (.118, .11, .32), (.16, .15, .45), (.22, .185, .58), (.25, .195, .70)], .0032, "w_brown"),
                      ([(.220, .098, floor + .135), (.225, .11, .33), (.24, .15, .46), (.27, .185, .58), (.29, .195, .70)], .0032, "w_earth")):
        wire(pts, q, m, res=3, seg=5)
        a, b = Vector(pts[-1]), Vector(pts[-2])
        if a.y < .13:                                                    # a bare end
            rod(a, a + (a - b).normalized() * .012, q * .45, "copper", seg=5)


# ------------------------------------------------------------------------------------------------ the small box on the wall
def wall_box():
    """0.60 x 0.80 x 0.26 at 0.95. Thick old paint, two heavy hinges outside, pipes that turn into the wall below."""
    k = KINDS["wall_box"]["opening"]["parts"]
    hx, hy, _ = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    front, back, W, foot, top, door = -.104, .118, .292, 1.034, 1.714, -.130
    part("body")
    ob = carcass((-W, W, foot, top), front, back, WALL, flange=.030, edge=.007, r=.012, k=3, t=.002, inner=WALL_IN)
    fine(ob, .09)
    dent(ob, (W, 0, 1.25), .13, .008, (1, 0, 0))
    settle(ob)
    ob = wrap((-.300, .300, -.142, .126), [(.020, top + .012, .012), (.004, top + .008, .012), (0, top + .003, .012), (0, top - .014, .012), (.002, top - .014, .012), (.002, top + .003, .012)], WALL, k=3, to=Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, 1, 0, 0), (0, 0, 0, 1))))
    settle(ob)
    for x in (-.20, .20):                                                # lugs above and below
        for z, s in ((top + .012, 1), (foot, -1)):
            wrap((x - .024, x + .024, min(z, z + s * .044) - .02, max(z, z + s * .044)) if s > 0 else (x - .024, x + .024, z - .044, z + .02), [(.001, .1195, .016), (0, .1205, .017), (0, .1295, .017)], "iron", k=4)
            bolt((x, .1195, z + s * .022), (0, -1, 0), .009, "iron")
    # Pipes: down out of the floor of the box, round and back into the wall.
    for i, (x, q) in enumerate(((-.115, .0165), (-.035, .0165), (.045, .0125), (.112, .0125))):
        rod((x, -.068, foot + .001), (x, -.068, foot - .010), q * 1.55, "zinc", seg=6)
        lathe([(q * 1.3, 0), (q * 1.3, .016), (q * 1.1, .020)], (x, -.068, foot - .009), (0, 0, -1), "zinc", seg=16, angle=40)
        if i == 2:
            continue
        ob = wire([(x, -.068, foot - .012), (x, -.067, foot - .030), (x, -.052, foot - .051), (x, -.022, foot - .0605), (x, .050, foot - .060), (x, .1295, foot - .060)], q, "zinc" if q > .015 else "w_black", res=2, seg=12)
        lathe([(q * 1.9, 0), (q * 1.9, .002), (q * 1.1, .004)], (x, .1295, foot - .060), (0, -1, 0), "zinc", seg=16, angle=40)
    _wall_inside(foot, back)
    for z in (1.19, 1.555):                                              # strap hinges with a thick pin
        hinge((hx, hy, z), "door", h=.080, r=.0085, leaf=.020, y_body=front - .001, material="iron")
        part("door")
        box((.115, .004, .034), (hx + .069, door - .002, z), "iron", bevel=.0012)
        box((.014, .006, .022), (hx + .009, door + .003, z), "iron", bevel=.001)
        for q in (.040, .075, .108):
            bolt((hx + q, door - .004, z), (0, -1, 0), .0058, "iron")

    part("door", g(*k[0]["hinge"]))
    x0, x1, z0, z1 = hx + .012, .272, 1.054, 1.694
    ob = pan((x0, x1, z0, z1), door + .005, .0175, WALL, r=.020, k=4, edge=.008, lip=.020, t=.0022, inner=WALL_IN)
    fine(ob, .055)
    for v in ob.data.vertices:                                           # its middle is pressed out a little, for stiffness
        d = min(v.co.x - x0, x1 - v.co.x, v.co.z - z0, z1 - v.co.z)
        if v.co.y < door + .0095 and d > .02:
            v.co.y -= .005 * smooth((d - .022) / .03)
    dent(ob, (-.07, door, 1.165), .10, .008, (0, -1, 0))
    dent(ob, (.14, door, 1.12), .08, .005, (0, -1, 0))
    settle(ob, 60)
    decal(WALL, marks.bolt(), (-.005, door, 1.455), (0, -1, 0), (0, 0, 1), (.15, .15), "#0F0F0E", .42)
    decal(WALL, streaks(5, 40), (0, door, 1.52), (0, -1, 0), (0, 0, 1), (.52, .34), "#1D1B16", .1)
    decal(WALL, tide(6), (0, door, z0 + .06), (0, -1, 0), (0, 0, 1), (.54, .13), "#3A1D0C", .6)
    decal(WALL, smudge(6), (lx - .02, door, lz - .05), (0, -1, 0), (0, 0, 1), (.20, .30), "#1B1813", .35)
    decal(WALL, swept(5), (lx - .052, door, lz - .068), (0, -1, 0), (0, 0, 1), (.165, .165), "#7D817F", .05)
    y = door + .0022
    for x in (x0 + .012, x1 - .012):
        kit.box((.009, .0052, z1 - z0 - .050), (x, door + .0250, (z0 + z1) / 2), "rubber", bevel=0)
    for z in (z0 + .012, z1 - .012):
        kit.box((x1 - x0 - .050, .0052, .009), ((x0 + x1) / 2, door + .0250, z), "rubber", bevel=0)
    up = (.026, 0, 1)                                                    # a plan glued to its inside
    decal(WALL_IN, marks.band(), (-.02, y, 1.42), (0, 1, 0), up, (.21, .29), "#7D7762", .12)
    decal(WALL_IN, lines(), (-.02, y, 1.42), (0, 1, 0), up, (.19, .26), "#2A2824", .3)
    at = _swing_lever(lx, lz, door, .125, .030, .048, "zinc")
    seal(at + V(0, .001, .001), "lever", turn=6)


def _wall_inside(foot, back):
    y = back - .008
    W = .290
    box((2 * W - .02, back + .070, .012), (0, .018, 1.044), WALL_IN, bevel=.001)       # its floor, level with what lies in it
    box((.500, .0025, .600), (0, y + .001, 1.375), "zinc", bevel=0)
    for x in (-.235, .235):
        for z in (1.095, 1.655):
            _nut((x, y, z), .006)
    _rail(-.22, .22, y, 1.235)
    r = random.Random(8)
    for i in range(22):
        x = -.190 + i * .0165
        box((.0140, .020, .050), (x, y - .021, 1.235), "bakelite" if i % 11 < 8 else PALE, bevel=0)
        for s in (-1, 1):
            _screw(x, y - .0316, 1.235 + s * .013, .0044, "brass")
        if i % 4 != 3:
            wire([(x, y - .030, 1.263), (x + .001, y - .031, 1.29), (x + r.uniform(-.01, .01), y - .014, 1.33), (-.16 + i * .013, y - .010, 1.40)], .0019, r.choice(("w_black", "w_grey", "w_brown", "w_blue")), res=2)
        if i % 3 != 1:
            wire([(x, y - .030, 1.207), (x, y - .031, 1.185), (x * .8, y - .018, 1.14), (-.115 + .08 * (i // 5) + r.uniform(-.008, .008), y - .014, 1.052)], .0021, r.choice(("w_black", "w_black", "w_grey", "w_brown")), res=2)
    for x in (-.130, -.030, .070):                                       # porcelain fuses
        box((.056, .012, .120), (x, y - .006, 1.505), "gauze", bevel=.002)
        rod((x, y - .012, 1.505), (x, y - .030, 1.505), .021, "gauze", seg=18)
        rod((x, y - .030, 1.505), (x, y - .038, 1.505), .015, "gauze", seg=18, bevel=.002)
        for s in (-1, 1):
            _nut((x, y - .012, 1.505 + s * .045), .006, "brass")
            wire([(x, y - .016, 1.505 + s * .050), (x + .004, y - .018, 1.505 + s * .075), (x + .012, y - .010, 1.505 + s * .105)], .0028, "w_black", res=2)
    for q in ([(-.215, .060, 1.052), (-.232, y - .012, 1.10), (-.238, y - .011, 1.20), (-.238, y - .011, 1.50), (-.228, y - .011, 1.595), (-.200, y - .011, 1.612), (.085, y - .011, 1.614)],
              [(-.236, y - .011, 1.30), (-.228, y - .011, 1.375), (-.200, y - .011, 1.399), (.150, y - .011, 1.401), (.172, y - .011, 1.415), (.176, y - .011, 1.47)]):    # the looms they all run into
        wire(q, .0085, "w_black", res=3, seg=8)
    box((.075, .030, .100), (.175, y - .015, 1.510), "bakelite", bevel=.003)
    box((.012, .018, .034), (.175, y - .036, 1.522), BLACK, rot=(18, 0, 0), bevel=.002)
    wire([(.20, y - .010, 1.40), (.235, y - .020, 1.38), (.252, y - .040, 1.30), (.250, .040, 1.22), (.240, .020, 1.16)], .0026, "w_grey", res=4, seg=6)


LIB["bakelite"] = dict(kind="plastic", col="#2A1B13", rough=.4, wear=.2, dirt=.5, fade=0)


# ------------------------------------------------------------------------------------------------ first aid
def medicine_box():
    """0.55 x 0.65 x 0.22 at 1.10. Enamelled sheet with round corners, a green cross, a knob."""
    k = KINDS["medicine_box"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    front, back, W, foot, top, door = -.0905, .1085, .273, 1.102, 1.748, -.110
    part("body")
    ob = carcass((-W, W, foot, top), front, back, ENAMEL, flange=.018, edge=.006, r=.034, k=6, t=.0016, inner=ENAMEL_IN)
    settle(ob, 60)
    for z, y0 in ((1.180, front + .020), (1.672, front + .030)):
        tray((-W + .003, W - .003), y0, back - .002, z, ENAMEL_IN, lip=.014)
    for x in (-.17, .17):                                                # screwed to the wall through its back
        bolt((x, back - .0016, 1.640), (0, -1, 0), .007, "zinc")
    for x, y, q in ((-.20, .01, .024), (-.145, .02, .022), (-.172, -.035, .020)):   # what nobody wanted: old bandages, an empty bottle on its side
        lathe([(q, 0), (q + .001, .004), (q + .001, .036), (q, .040), (q * .4, .040), (q * .36, .036), (0, .036)], (x, y, foot + .0018), (0, 0, 1), "gauze", seg=20, angle=50)
    lathe([(.018, 0), (.020, .003), (.020, .060), (.014, .070), (.009, .074), (.009, .083), (.011, .084), (.011, .096), (0, .097)], (.06, .010, foot + .022), (1, .28, 0), "bottle", seg=18, angle=40)
    for z in (1.235, 1.610):
        hinge((hx, hy, z), "door", h=.056, r=.0050, leaf=.010, y_body=front - .001, material="zinc")

    part("door", g(*k["hinge"]))
    x0, x1, z0, z1 = hx + .006, .266, foot + .008, top - .008
    ob = pan((x0, x1, z0, z1), door, .0185, ENAMEL, r=.028, k=6, edge=.007, lip=.014, t=.0016, inner=ENAMEL_IN, bead=[(.0770, 0, .012), (.0735, -.0014, .015), (.0690, -.0022, .019), (.0645, -.0014, .023), (.0610, 0, .026)])
    fine(ob, .06)
    dent(ob, (.13, door, 1.22), .08, .004, (0, -1, 0))
    dent(ob, (-.16, door, 1.62), .07, .003, (0, -1, 0))
    settle(ob, 60)
    decal(ENAMEL, marks.cross(), (-.003, door, 1.47), (0, -1, 0), (0, 0, 1), (.27, .27), "#1C3A2B", .30)
    decal(ENAMEL, smudge(5), (.215, door, 1.38), (0, -1, 0), (0, 0, 1), (.16, .26), "#2A2115", .4)
    x, z = .222, 1.400                                                   # the knob on its rose
    lathe([(.021, 0), (.021, .002), (.017, .004), (.009, .0045), (.0075, .012), (.010, .017), (.0165, .021), (.0185, .026), (.0165, .031), (.010, .0335), (0, .034)], (x, door, z), (0, -1, 0), "steel", seg=24, angle=45)
    box((.0026, .0022, .020), (x, door - .0338, z), "slot", bevel=0)
    y = door + .0016
    box((.045, .004, .014), (.246, door + .021, z), "steel", bevel=.001)
    # Inside the door, a rack of wire with a folded paper behind it.
    for q in (1.265, 1.325):
        wire([(-.20, y, q), (-.20, y + .024, q), (-.19, y + .028, q), (.13, y + .028, q), (.14, y + .024, q), (.14, y, q)], .0019, "zinc", res=2, seg=6)
    for x in (-.14, -.03, .08):
        rod((x, y + .028, 1.262), (x, y + .028, 1.328), .0015, "zinc", seg=6)
    box((.13, .005, .17), (-.06, y + .0125, 1.345), "drawing", rot=(0, -2, 0), bevel=.001)
    seal((.222, door - .012, 1.394), "door", turn=5)


SHOTS = {}
