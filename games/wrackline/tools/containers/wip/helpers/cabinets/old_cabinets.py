"""Things of folded sheet with a door: the crew's locker, the switch cabinet, the small box on a wall and the first aid cabinet."""
import marks
from box import *
from PIL import Image, ImageDraw, ImageFilter

LOCKER = paint("locker", "#363D42", rust=.66, wear=.70, dirt=.7, fade=.3, rough=.55, patches=.10)
LOCKER_IN = paint("locker_in", "#393F43", rust=.35, wear=.1, dirt=.75, fade=0, patches=.10)
CAB = paint("cab", "#5C5D58", rust=.42, wear=.6, dirt=.95, fade=.3, rough=.5)
CAB_IN = paint("cab_in", "#62625B", rust=.2, wear=-.25, dirt=.6, fade=0)
GEAR = paint("gear_plate", "#7E7D74", rust=.12, wear=.05, dirt=.55, fade=0)
PLINTH = paint("plinth", "#262827", rust=.7, wear=.8, dirt=.8)
WALL = paint("wall_paint", "#3E4840", rust=.6, wear=.75, dirt=.75, fade=.45, rough=.48, patches=.12)
WALL_IN = paint("wall_in", "#4B524B", patches=.2, rust=.35, wear=.1, dirt=.7, fade=0)
ENAMEL = paint("enamel", "#878069", rust=.5, wear=.62, dirt=.55, fade=.1, rough=.32, primer="#14110E", patches=.12)
ENAMEL_IN = paint("enamel_in", "#8A8574", rust=.25, wear=.1, dirt=.6, fade=0, rough=.35, primer="#14110E", patches=.15)
SIGN = paint("sign", "#7C7663", rust=.5, wear=.7, dirt=.6, fade=0)
INK = paint("sign_black", "#090909", rust=.45, wear=.9, dirt=.35, fade=0, rough=.85, primer="#6B6553")
BLACK = plastic("black_plastic", "#161717", rough=.5, under="#4A4A48")
PALE = plastic("pale_plastic", "#6E6C62", rough=.5, wear=.2)
DUCT = plastic("duct", "#4C4F4E", rough=.55, wear=.2)
LIB["card"] = dict(kind="soft", col="#4B4331", rough=.95, dirt=.6)
LIB["drawing"] = dict(kind="soft", col="#7D7762", rough=.95, dirt=.5)
LIB["gauze"] = dict(kind="soft", col="#8E8775", rough=.97, grain=.002, bump=.6, dirt=.4)
LIB["cloth"] = dict(kind="soft", col="#3C4144", rough=.97, grain=.0022, bump=.6, dirt=.5)
LIB["glassy"] = dict(kind="soft", col="#1C201F", rough=.16, dirt=.35)
LIB["bottle"] = dict(kind="soft", col="#3B1F0D", rough=.13, dirt=.3)
LIB["label"] = dict(kind="soft", col="#665C45", rough=.95, dirt=.7)
LIB["carton"] = dict(kind="soft", col="#827A66", rough=.95, dirt=.45)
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


def _bar(a, b, z, y, far, r, material, bend=.009):
    """A round bar from x = a to b, its ends bent back to the sheet at y."""
    turn = [(bend * (1 - math.sin(t)), bend * (1 - math.cos(t))) for t in (math.pi / 8 * i for i in range(5))]
    wire([(a, y, z), *((a + u, far - v, z) for v, u in turn), *((b - u, far - v, z) for v, u in turn[::-1]), (b, y, z)], r, material, res=1, seg=8)


def bow(pts, w, d, material, seg=10, power=3.0, level=False):
    """A flat handle through the points: w across, d thick. level: it may turn right back into the sheet, but not sideways."""
    ob = kit.loft([(p, *((d / 2 * f, w / 2 * f) if level else (w / 2 * f, d / 2 * f))) for p, f in pts], material, seg=seg, axis_up=(1, 0, 0) if level else (0, -1, 0), power=power)
    ob.data.set_sharp_from_angle(angle=math.radians(60))
    return ob


def lead(a, b, out, into, r, material, n=8, seg=5):
    """A wire in one smooth curve: it leaves `a` along `out` and comes to `b` along `into`. How long those are is how far it holds its way."""
    a, b, c, d = Vector(a), Vector(b), Vector(a) + Vector(out), Vector(b) - Vector(into)
    pts = [a * (1 - t) ** 3 + c * 3 * t * (1 - t) ** 2 + d * 3 * t * t * (1 - t) + b * t ** 3 for t in (i / n for i in range(n + 1))]
    ob = kit.loft([(p, r, r) for p in pts], material, seg=seg, axis_up=(.13, 1, .06))
    ob.data.set_sharp_from_angle(angle=math.pi)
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


def gouge(seed=1, lean=.12, long=.9):
    """A long scratch down to the steel, in two pictures: the rust that came out of it and ran, and what is still bright."""
    r = random.Random(seed)
    rust, bare = Image.new("L", (512, 512), 0), Image.new("L", (512, 512), 0)
    a, b = ImageDraw.Draw(rust), ImageDraw.Draw(bare)
    x, y, pts = 256 - 230 * long, 170 - 230 * long * lean, []
    while x < 256 + 230 * long:
        pts.append((x, y))
        x += 9
        y += 9 * lean + r.gauss(0, .9)
    for i, (p, q) in enumerate(zip(pts, pts[1:])):
        deep = math.sin(math.pi * i / len(pts)) ** .6
        if r.random() < .86:
            a.line([p, q], fill=int(210 * deep), width=r.choice((5, 8, 11)))
        if r.random() < .6:
            b.line([p, q], fill=int(245 * deep), width=3)
        if r.random() < .30 * deep:                                      # the water took some of it along
            L, f, w = 300 * r.random() ** 2 + 12, r.randrange(60, 170), r.choice((2, 3, 3, 5))
            for k in range(12):
                a.line([(p[0] + r.uniform(-1, 1), p[1] + L * k / 12), (p[0] + r.uniform(-1, 1), p[1] + L * (k + 1) / 12)], fill=int(f * (1 - k / 12)), width=w)
    return rust.filter(ImageFilter.GaussianBlur(1.6)), bare.filter(ImageFilter.GaussianBlur(.5))


def scratched(material, at, normal, size, seed, lean=.12, long=.9):
    rust, bare = gouge(seed, lean, long)
    decal(material, rust, at, normal, (0, 0, 1), size, "#45210D", .1)
    decal(material, bare, at, normal, (0, 0, 1), size, "#66655F", .05)


def runs(seed=1, n=40, thick=1.0):
    """Rust that comes out from under an edge above and runs down in lines, close together in some places. thick: 1 for a picture half a metre wide."""
    r = random.Random(seed)
    im = Image.new("L", (512, 512), 0)
    d = ImageDraw.Draw(im)
    knots = [r.uniform(30, 482) for _ in range(5)]
    for _ in range(n):
        x, w = r.gauss(r.choice(knots), 26), max(2, round(thick * r.choice((2, 3, 4, 6, 10))))
        L, f, way = 480 * r.random() ** 1.9 + 14, r.randrange(110, 255), r.uniform(-.012, .012)
        for i in range(18):
            d.line([(x + way * L * i / 18, L * i / 18), (x + way * L * (i + 1) / 18, L * (i + 1) / 18)], fill=int(f * (1 - i / 18) ** 1.3), width=w)
    d.rectangle([0, 0, 512, 5 * thick], fill=150)
    return im.filter(ImageFilter.GaussianBlur(1.3))


def weep(at, normal, w, low=.004, high=.008, n=3):
    """Rust that comes out of a seam or a slot of width w at a few places, most of it at its ends."""
    r = S.rng
    way = V(0, 0, 1).cross(Vector(normal))
    for u in [-.47, .47] + [r.uniform(-.4, .4) for _ in range(n)]:
        drip(Vector(at) + way * u * w, normal, r.uniform(low, high), "paint")


def swept(seed=1):
    """What the end of a lever has scratched in the paint, round the top right of the picture: two faint lines with gaps."""
    r = random.Random(seed)
    im = Image.new("L", (512, 512), 0)
    d = ImageDraw.Draw(im)
    for q, a, end, f, w in ((452, 100, 158, 150, 3), (431, 118, 141, 95, 2)):
        while a < end:
            step = r.uniform(1.5, 7)
            d.arc([492 - q, 20 - q, 492 + q, 20 + q], a, a + step, fill=int(f * r.uniform(.45, 1)), width=w)
            a += step + r.choice((0, .8, 2.5, 6))
    return im.filter(ImageFilter.GaussianBlur(.9))


def glue(seed=1):
    """Where a notice was torn off: its glue has kept the dirt, and a rag of paper is still in one corner."""
    r = random.Random(seed)
    im = Image.new("L", (300, 400), 0)
    d = ImageDraw.Draw(im)
    d.rectangle([12, 12, 288, 388], fill=70)
    for _ in range(60):
        x, y, L = r.uniform(0, 300), r.uniform(0, 400), r.uniform(20, 120)
        d.line([(x, y), (x + L, y + r.uniform(-14, 14))], fill=r.choice((0, 0, 120, 160)), width=r.choice((3, 6, 10, 16)))
    frame = Image.new("L", im.size, 0)
    ImageDraw.Draw(frame).rectangle([12, 12, 288, 388], fill=255)
    im = Image.composite(im, Image.new("L", im.size, 0), frame)
    ImageDraw.Draw(im).rectangle([12, 12, 288, 388], outline=150, width=5)
    return im.filter(ImageFilter.GaussianBlur(1.5))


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
CUP = (.036, -.112, .098)                                               # half its width, its foot and its top, from the middle of the grip


RUN = "#54270E"                                                         # rust that water has taken along, on paint


def _latch(x, z, front, moves):
    """A cup let into the door and in it a cast pull that is lifted. Below, an ear of the pull lies beside an eye of the cup: what goes through both holds it down."""
    here = S.current
    half, lo, hi = CUP
    wrap((x - half, x + half, z + lo, z + hi), [(.0135, front + .0275, .010), (.0115, front + .0255, .012), (.0105, front + .0012, .012), (0, front + .0012, .014), (0, front - .0016, .014), (.0014, front - .0030, .0126),
                                               (.0085, front - .0030, .0115), (.0105, front - .0012, .0105), (.0130, front + .0235, .009), (.0155, front + .0255, .007)], "zinc", k=4)
    for s in (-1, 1):
        for q in (lo + .0065, hi - .0065):
            rivet((x + s * (half - .0065), front - .0030, z + q), (0, -1, 0), .0030)
    y, eye = front - .0185, z + lo + .020                                # the hole that the lock goes through
    _ring((x + .0040, y, eye), .0030)
    box((.0030, .0075, .016), (x + .0040, front - .0060, z + lo + .0085), "zinc", bevel=.0004)      # its foot on the rim
    part(moves)
    _ring((x - .0005, y, eye), .0044)
    bow([((x - .0005, y, eye + .008), .34), ((x - .0002, y - .001, eye + .017), .62), ((x, y - .0045, z - .062), 1.0), ((x, y - .0105, z - .036), 1.06), ((x, y - .0120, z), 1.06), ((x, y - .0105, z + .030), 1.06), ((x, y - .0065, z + .046), 1.03),
         ((x, y + .001, z + .0575), 1.0), ((x, y + .012, z + .0625), 1.0), ((x, front + .010, z + .0625), 1.0), ((x, front + .0245, z + .0610), 1.0)], .0215, .0105, "zinc", seg=12, power=3.2, level=True)
    box((.040, .0030, .086), (x, front + .0238, z + .022), "zinc", bevel=.0008)     # the slide that it sits on
    for q in (-.010, .040):
        rivet((x, front + .0223, z + q), (0, -1, 0), .0040, stains=None)
    part(here)
    return Vector((x, y, eye))


def _ring(at, t, r=.0062, out=.0120, material="zinc"):
    """An eye of flat steel, its hole along x."""
    lathe([(r, -t / 2), (out - .0006, -t / 2), (out, -t / 2 + .0006), (out, t / 2 - .0006), (out - .0006, t / 2), (r, t / 2), (r, -t / 2)], at, (1, 0, 0), material, seg=22, angle=40)


def crew_locker():
    """0.80 x 1.80 x 0.50. Two tall doors, a sloping top so that nothing is left on it, a stand of angle iron."""
    S.seed += 31                                                         # with its own number a broad pale smear lies across the left door
    k = KINDS["crew_locker"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    front, back, W, foot, low, slope = -.231, .247, .397, .105, 1.662, .285
    door = -.2500
    z0, z1 = .122, 1.642
    grip = 1.050
    window = (.070, grip + (CUP[1] + CUP[2]) / 2, 2 * CUP[0] - .0200, CUP[2] - CUP[1] - .0200)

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
    for v in ob.data.vertices:                                           # a wall is behind it
        v.co.y = min(v.co.y, .2495)
    settle(ob)
    tilt = Matrix.Translation((0, front, low)) @ Matrix.Rotation(math.atan(slope), 4, "X")     # the roof: a lid of sheet over it
    L = (back - front - .004) / math.cos(math.atan(slope))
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
    _rag((-.235, -.075, 1.5005), .11, .10, .042, 3)                       # on the hat shelf, where nobody looks
    box((W - .030, back - front - .022, .003), (-W / 2 + .002, (front + back) / 2 + .009, .1085), LOCKER_IN, bevel=0)     # its floor

    for i in range(5):                                                   # the right half is never seen but through the bent corner
        for j in range(6 if i < 4 else 5):
            box((.0705, .001, .24), (.0485 + .0705 * i, front + .017, foot + .125 + .24 * j), "slot", bevel=0)

    # The right door does not open: it is locked, and somebody has tried its corner.
    vent = [1.440 + .029 * i for i in range(5)] + [.215 + .029 * i for i in range(5)]
    mid, w = .187, .185
    ob = pan((.004, -hx - .007, z0, z1), door, .0185, LOCKER, r=.003, k=2, slots=[window], inner=LOCKER_IN)
    split(ob, [z + s * .0098 for z in vent for s in (-1, 1)], (.0475, .0925))
    fine(ob, .053)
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
    _padlock(_latch(.070, grip, door, "body"))
    for z in (.30, .95, 1.52):
        hinge((-hx, hy, z), "body", side=-1, h=.07, leaf=.013, y_body=front - .0012)

    part("door", g(*k["hinge"]))
    ob = pan((hx + .007, -.004, z0, z1), door, .0185, LOCKER, r=.003, k=2, slots=[slot_of(-mid, z, w) for z in vent] + [(-window[0], *window[1:])], inner=LOCKER_IN)
    split(ob, (), (-.0925, -.0475))
    fine(ob, .053)
    knocks = (((-.265, door, .52), (.10, .18), .020, -14), ((-.13, door, .84), (.11, .07), .010, 20), ((-.075, door, .33), (.09, .07), .010, 0), ((-.30, door, .97), (.07, .10), .006, 0))
    for q in knocks:
        knock(ob, *q)
    warp(ob, .0010, .28)
    settle(ob)
    for z in vent:
        hood((-mid, door, z), w, LOCKER)
    _card(-mid, 1.365, door)
    eye = _latch(-.070, grip, door, "lever")
    for z in (.30, .95, 1.52):
        hinge((hx, hy, z), "door", h=.07, leaf=.013, y_body=front - .0012)
    # Its inside: the bar of the latch, a mirror, a rail for a towel, and the place where a picture was stuck for years.
    part("lever")                                                        # behind the door: the bar that the pull lifts, and its three catches
    x, y = -.034, door + .0245
    box((.013, .0040, 1.22), (x, y, .92), "zinc", bevel=.0006)
    box((.050, .0030, .030), (-.052, door + .0290, grip + .030), "zinc", bevel=.0006)
    for z in (.42, .92, 1.42):
        box((.012, .0040, .030), (x + .010, y, z), "zinc", bevel=.0006)
        rivet((x, y + .002, z - .030), (0, 1, 0), .0035, stains=None)
    part("door")
    for z in (.36, .74, 1.24, 1.50):                                     # what guides the bar
        box((.024, .0100, .012), (x, door + .0195, z), "zinc", bevel=.0008)
    y = door + .0015
    wrap((-.262, -.112, 1.205, 1.395), [(.006, y + .013, .002), (.004, y + .015, .003), (0, y + .015, .006), (0, y + .010, .006)], "zinc", k=2)
    box((.137, .001, .177), (-mid, y + .0136, 1.300), "mirror", bevel=0)
    _bar(-.290, -.084, 1.157, y, y + .017, .0025, "zinc", bend=.007)
    decal(LOCKER_IN, marks.band(), (-.205, door, .640), (0, 1, 0), (.03, 0, 1), (.21, .29), "#555B5D", .12)
    for u, v, a in ((-.098, .138, .7), (.098, .140, -.7), (-.100, -.139, -.6)):
        decal(LOCKER_IN, marks.band(), (-.205 - u, door, .640 + v), (0, 1, 0), (a, 0, 1), (.014, .040), "#4A4030", .1)
    # What years have done to it. All rust has a cause: a seam, a slot, a hinge, a scratch, wet feet, and it runs down from there.
    n = (0, -1, 0)
    for x, seed in ((-.080, 3), (.075, 8)):
        decal(LOCKER, smudge(seed), (x, door, grip - .02), n, (0, 0, 1), (.22, .34), "#17150F", .4)
    for x, seed in ((-mid, 2), (mid, 7)):
        decal(LOCKER, tide(seed), (x, door, z0 + .105), n, (0, 0, 1), (.372, .21), "#3A1D0C", .5)
        decal(LOCKER, runs(seed + 20, 26, 2.6), (x, door, 1.440 - .008 - .15), n, (0, 0, 1), (w * 1.02, .30), RUN, .15)
        decal(LOCKER, runs(seed + 40, 14, 2.6), (x, door, .215 - .008 - .045), n, (0, 0, 1), (w * 1.02, .09), RUN, .15)
        for z in vent:
            weep((x, door, z - .010), n, w, n=1 if z > 1 else 2)
    for sx in (-1, 1):                                                   # out of the seam where the hinges are
        for z in (.30, .95, 1.52):
            drip((sx * .366, door, z - .030), n, .0085, "paint")
            drip((sx * .371, door, z + .025), n, .0050, "paint")
        for z in (.965, 1.130):
            drip((sx * .070 + .030, door, z - .025), n, .0050, "paint")
        weep((sx * mid, door, z1 - .004), n, .34, .003, .008, n=4)
    scratched(LOCKER, (-.215, door, .800), n, (.30, .30), 5, .16)
    scratched(LOCKER, (.225, door, .905), n, (.26, .30), 12, -.34, .8)
    scratched(LOCKER, (.130, door, .520), n, (.20, .24), 14, .05, .7)
    for x in (-W, W):
        decal(LOCKER, tide(9 + int(x > 0)), (x, .008, foot + .13), (x, 0, 0), (0, 0, 1), (.48, .26), "#3A1D0C", .5)
        decal(LOCKER, runs(30 + int(x > 0), 36, 1.2), (x, .008, low - .13), (x, 0, 0), (0, 0, 1), (.47, .38), RUN, .3)
        scratched(LOCKER, (x, .02, .78 if x > 0 else 1.10), (x, 0, 0), (.36, .36), 17 + int(x > 0), .22 if x > 0 else -.1)
    slant = (0, -slope, 1)                                               # the roof: water lay in its dent and stood along its edges
    decal(LOCKER, smudge(23), (.18, -.06, low + .05), slant, (0, 1, slope), (.40, .34), RUN, .45)
    decal(LOCKER, smudge(27), (-.24, .13, low + .10), slant, (0, 1, slope), (.34, .24), RUN, .5)
    decal(LOCKER, runs(35, 44, .8), (0, .0, low + .068), slant, (0, 1, slope), (.78, .46), "#41230F", .25)
    decal(LOCKER, scuffs(5), (.02, door, .22), n, (0, 0, 1), (.62, .24), "#12110F", .25)
    decal(LOCKER, streaks(8, 50), (0, door, 1.40), n, (0, 0, 1), (.74, .48), "#1B1A16", .1)
    seal(eye + V(-.002, -.002, .001), "lever", turn=7)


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


def _padlock(at):
    """Hangs through the eyes at `at`, rusted shut."""
    x, y, z = at + V(.0017, 0, -.0028)
    wire([(x - .0125, y, z - .044), (x - .0125, y, z - .014), (x - .0100, y, z - .0045), (x, y, z), (x + .0100, y, z - .0045), (x + .0125, y, z - .014), (x + .0125, y, z - .044)], .0031, "steel", res=3, seg=8)
    z -= .0520
    prism([(x - .021, z - .019), (x - .017, z - .023), (x + .017, z - .023), (x + .021, z - .019), (x + .021, z + .014), (x + .015, z + .019), (x - .015, z + .019), (x - .021, z + .014)], .0170, "iron", axis="y", at=y, bevel=.0022)
    for q in (-.0135, .0095):
        box((.0428, .0178, .0014), (x, y, z + q), "iron", bevel=0)
    disc((x, y - .0088, z - .002), (0, -1, 0), .0072, .0020, "brass", seg=16, bevel=.0004)
    box((.0018, .0010, .0070), (x, y - .0101, z - .002), "slot", bevel=0)


def _rag(at, rx, ry, h, seed):
    """Cloth dropped in a heap."""
    bm = bmesh.new()
    n, m = 9, 22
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
    S.seed += 2                                                          # another number, for the reason given at the locker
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
    decal(CAB, swept(2), (lx - .062, door, lz - .088), (0, -1, 0), (0, 0, 1), (.21, .21), "#85857F", .12)
    decal(CAB, smudge(4), (lx - .01, door, lz - .08), (0, -1, 0), (0, 0, 1), (.26, .40), "#1B1813", .35)
    decal(CAB, streaks(3), (0, door, z1 - .36), (0, -1, 0), (0, 0, 1), (.70, .72), "#211E17", .05)
    decal(CAB, streaks(6, 26), (0, door, .215), (0, -1, 0), (0, 0, 1), (.36, .17), "#2A1A0E", .15)
    decal(CAB, tide(4), (0, door, z0 + .075), (0, -1, 0), (0, 0, 1), (.71, .15), "#3A1F0F", .6)
    for x in (-W, W):
        decal(CAB, streaks(12 + int(x > 0), 44), (x, .01, 1.41), (x, 0, 0), (0, 0, 1), (.46, .70), "#211E17", .05)
        decal(CAB, tide(14 + int(x > 0)), (x, .01, foot + .09), (x, 0, 0), (0, 0, 1), (.46, .18), "#3A1F0F", .6)
    n = (0, -1, 0)                                                       # it has been out here a long time
    decal(CAB, runs(61, 26, 1.0), (0, door, z1 - .11), n, (0, 0, 1), (.70, .22), RUN, .32)               # out of the seam under the roof
    decal(CAB, runs(64, 18, 1.6), (0, door, vent[-1] - .010 - .045), n, (0, 0, 1), (.345, .09), RUN, .25)
    decal(CAB, glue(3), (.115, door, 1.055), n, (.02, 0, 1), (.150, .200), "#3B3529", .12)
    scratched(CAB, (.060, door, .885), n, (.34, .34), 71, -.12, .9)
    scratched(CAB, (-.215, door, .640), n, (.20, .22), 74, .4, .8)
    for z in vent[::2]:
        weep((0, door, z - .011), n, .34, n=1)
    for z in (.32, .95, 1.56):
        drip((hx + .014, door, z - .034), n, .0085, "paint")
        drip((hx + .011, door, z + .030), n, .0050, "paint")
    for x in (-.155, .105, .175):                                        # from under what is screwed into its face
        drip((x + .02, door, 1.585 - (.050 if x < 0 else .020)), n, .0050, "paint")
    drip((lx, door, lz - .165 - .046), n, .0070, "paint")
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
    box((.66, .385, .003), (0, -.004, floor + .006), "zinc", bevel=.0008)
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
    S.seed += 2                                                          # another number, for the reason given at the locker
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
    n = (0, -1, 0)
    decal(WALL, streaks(5, 40), (0, door, 1.52), n, (0, 0, 1), (.52, .34), "#1D1B16", .1)
    decal(WALL, tide(6), (0, door, z0 + .050), n, (0, 0, 1), (.54, .11), "#3A1D0C", .5)
    decal(WALL, marks.band(), (0, door + .002, z0 + .003), (0, -.65, -.76), (0, -.76, .65), (.52, .03), "#2E180C", .75)      # and round its lower edge
    decal(WALL, runs(3, 30, 1.0), (0, door, z1 - .085), n, (0, 0, 1), (.52, .17), RUN, .25)             # out of the seam under the roof
    for z, seed in ((1.19, 21), (1.555, 25)):                                                            # and from under the straps
        decal(WALL, runs(seed, 16, 2.6), (hx + .070, door, z - .017 - .055), n, (0, 0, 1), (.125, .11), RUN, .15)
    decal(WALL, runs(28, 9, 5), (lx, door, lz - .030 - .06), n, (0, 0, 1), (.055, .12), RUN, .15)
    scratched(WALL, (.060, door, 1.245), n, (.22, .24), 41, .22, .85)
    scratched(WALL, (-.150, door, 1.340), n, (.13, .20), 44, -.5, .8)
    for sx in (-1, 1):
        decal(WALL, runs(50 + sx, 30, 1.6), (sx * W, .006, top - .11), (sx, 0, 0), (0, 0, 1), (.21, .20), RUN, .3)
        decal(WALL, tide(52 + sx), (sx * W, .006, foot + .055), (sx, 0, 0), (0, 0, 1), (.21, .11), "#3A1D0C", .5)
    decal(WALL, smudge(6), (lx - .01, door, lz), n, (0, 0, 1), (.21, .24), "#1B1813", .3)
    y = door + .0022
    for x in (x0 + .012, x1 - .012):
        kit.box((.009, .0052, z1 - z0 - .050), (x, door + .0250, (z0 + z1) / 2), "rubber", bevel=0)
    for z in (z0 + .012, z1 - .012):
        kit.box((x1 - x0 - .050, .0052, .009), ((x0 + x1) / 2, door + .0250, z), "rubber", bevel=0)
    up = (.026, 0, 1)                                                    # a plan glued to its inside
    decal(WALL_IN, marks.band(), (-.02, y, 1.42), (0, 1, 0), up, (.21, .29), "#7D7762", .12)
    decal(WALL_IN, lines(), (-.02, y, 1.42), (0, 1, 0), up, (.19, .26), "#2A2824", .3)
    seal(_tee(lx, lz, door) + V(-.002, -.001, .001), "lever", turn=6)


def _tee(x, z, front):
    """A cast T on a round rose. It is upright when shut; an ear at its foot lies beside an eye of the door, and the seal goes through both."""
    part("door")
    lathe([(.0310, -.001), (.0310, .0030), (.0290, .0050), (.0200, .0060), (.0185, .0120), (.0165, .0135), (0, .0135)], (x, front, z), (0, -1, 0), "cast", seg=28, angle=40)
    for a in (45, 135, 225, 315):
        q = V(.0245 * math.cos(math.radians(a)), 0, .0245 * math.sin(math.radians(a)))
        disc(V(x, front - .0058, z) + q, (0, -1, 0), .0031, .0016, "steel", seg=10, bevel=0)
        box((.0045, .0008, .0009), V(x, front - .0068, z) + q, "slot", rot=(0, a * 1.7, 0), bevel=0)
    y, eye = front - .0350, z - .0745
    _ring((x + .0036, y, eye), .0028, r=.0045, out=.0090, material="iron")
    rod((x + .0036, front + .001, eye), (x + .0036, y + .0075, eye), .0036, "iron", seg=8)
    lathe([(.0085, 0), (.0085, .0016), (.0045, .0030)], (x + .0036, front, eye), (0, -1, 0), "iron", seg=14, angle=40)
    part("lever")
    lathe([(.0125, .0130), (.0125, .0170), (.0098, .0200), (.0098, .0300), (.0112, .0370)], (x, front, z), (0, -1, 0), "cast", seg=18, angle=50)
    rows = [(-.0625, .0045), (-.0615, .0078), (-.0580, .0098), (-.0500, .0102), (-.0380, .0092), (-.0220, .0090), (-.0100, .0112), (0, .0125), (.0100, .0112), (.0220, .0090), (.0380, .0092), (.0500, .0102), (.0580, .0098), (.0615, .0078), (.0625, .0045)]
    ob = kit.loft([((x, y, z + u), q, q * .86) for u, q in rows], "cast", seg=16, axis_up=(0, -1, 0), power=2.3)
    ob.data.set_sharp_from_angle(angle=math.radians(70))
    _ring((x - .0004, y, eye), .0040, r=.0045, out=.0090, material="cast")
    box((.0040, .0075, .0090), (x - .0004, y, z - .0640), "cast", bevel=.0006)
    return Vector((x, y, eye))


def _wall_inside(foot, back):
    """What it was for. All of it stays behind y = .080: what is found lies in front of that."""
    y = back - .008
    W = .290
    box((2 * W - .02, back + .070, .012), (0, .018, 1.044), WALL_IN, bevel=.001)       # its floor, level with what lies in it
    box((.500, .0025, .600), (0, y + .001, 1.375), "zinc", bevel=0)
    for x in (-.235, .235):
        for z in (1.095, 1.655):
            _nut((x, y, z), .006)
    box((.330, .018, .008), (0, y - .010, 1.0535), "rubber", bevel=.002)               # where the wires go down
    _rail(-.22, .22, y, 1.235)
    r = random.Random(8)
    cols = ("w_black", "w_black", "w_grey", "w_brown", "w_blue")
    for i in range(22):
        x = -.190 + i * .0165
        box((.0140, .0160, .050), (x, y - .0195, 1.235), "bakelite" if i % 11 < 8 else PALE, bevel=0)
        for s in (-1, 1):
            _screw(x, y - .0280, 1.235 + s * .013, .0044, "brass")
        if i % 4 != 3:                                                   # up into the loom, all bending the same way
            far = -.045 - .0008 * i + r.uniform(-.004, .004)
            lead((x, y - .021, 1.258), (x + far, y - .012, 1.398), (0, -.004, .075), (-.050, 0, .030), .0020, r.choice(cols), n=8)
        if i % 3 != 1:                                                   # down and out through the floor
            to = -.120 + .080 * (i // 6) + (i % 6) * .0062
            lead((x, y - .021, 1.212), (to, y - .013, 1.054), (0, -.003, -.070), (0, 0, -.070), .0021, r.choice(cols), n=8)
    for x in (-.130, -.030, .070):                                       # porcelain fuses
        box((.056, .010, .120), (x, y - .005, 1.505), "gauze", bevel=.002)
        rod((x, y - .010, 1.505), (x, y - .0235, 1.505), .021, "gauze", seg=20)
        rod((x, y - .0235, 1.505), (x, y - .0290, 1.505), .015, "gauze", seg=20, bevel=.0018)
        for s in (-1, 1):
            _nut((x, y - .010, 1.505 + s * .045), .006, "brass")
            lead((x, y - .013, 1.505 + s * .050), (x + s * .030, y - .012, 1.505 + s * .106), (0, -.004, s * .034), (s * .026, .002, s * .010), .0028, "w_black", n=7, seg=6)
    for q in ([(-.236, .092, 1.056), (-.238, y - .011, 1.12), (-.239, y - .011, 1.22), (-.239, y - .011, 1.40), (-.239, y - .011, 1.555), (-.2365, y - .011, 1.585), (-.226, y - .011, 1.606), (-.206, y - .011, 1.613), (-.10, y - .011, 1.614), (.105, y - .011, 1.614)],
              [(-.239, y - .011, 1.310), (-.236, y - .011, 1.352), (-.226, y - .011, 1.383), (-.204, y - .011, 1.397), (-.10, y - .011, 1.400), (.135, y - .011, 1.400), (.158, y - .011, 1.405), (.171, y - .011, 1.420), (.175, y - .011, 1.465)]):    # the looms they all run into
        wire(q, .0085, "w_black", res=3, seg=8)
    for x, z in ((-.17, 1.400), (-.05, 1.400), (.08, 1.400), (-.14, 1.614), (.02, 1.614)):              # what ties them
        box((.0050, .0190, .0190), (x, y - .0110, z), "w_grey", bevel=.0020)
    for z in (1.17, 1.28, 1.48):
        box((.0190, .0190, .0050), (-.239, y - .0110, z), "w_grey", bevel=.0020)
    box((.075, .020, .100), (.175, y - .010, 1.510), "bakelite", bevel=.003)
    box((.012, .010, .030), (.175, y - .0225, 1.520), BLACK, rot=(16, 0, 0), bevel=.002)
    wire([(.200, y - .012, 1.400), (.222, y - .014, 1.398), (.240, y - .020, 1.380), (.250, y - .032, 1.340), (.253, .064, 1.285), (.249, .056, 1.235), (.240, .058, 1.200)], .0026, "w_grey", res=4, seg=6)
    rod((.240, .058, 1.200), (.2365, .0592, 1.189), .0012, "copper", seg=5)      # its bare end


LIB["cast"] = dict(kind="bare", col="#4C4E4E", rough=.45, rust=.34, dirt=.5)
LIB["bakelite"] = dict(kind="plastic", col="#2A1B13", rough=.4, wear=.2, dirt=.5, fade=0)


# ------------------------------------------------------------------------------------------------ first aid
def chips(seed=1, n=7, spread=60):
    """Where enamel was struck it jumps off in shells: black flakes with a few small ones round them."""
    r = random.Random(seed)
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    for i in range(n):
        x, y, q = r.gauss(128, spread), r.gauss(128, spread), r.uniform(4, 9) if i else 24
        d.polygon([(x + q * r.uniform(.6, 1.25) * math.cos(a), y + q * r.uniform(.6, 1.25) * math.sin(a)) for a in (2 * math.pi * k / 11 for k in range(11))], fill=255)
    return im.filter(ImageFilter.GaussianBlur(1))


def first_help():
    """A card with six small pictures that show what to do. No words on it."""
    im = Image.new("L", (400, 520), 0)
    d = ImageDraw.Draw(im)

    def person(x, y, arm=0, lying=False):
        at = (lambda u, v: (x + v, y - u + 40)) if lying else (lambda u, v: (x + u, y + v))
        a = at(0, -46)
        d.ellipse([a[0] - 13, a[1] - 13, a[0] + 13, a[1] + 13], fill=255)
        for p, q, w in (((0, -30), (0, 14), 22), ((-5, 12), (-9, 54), 10), ((5, 12), (9, 54), 10), ((-10, -26), (-24, 8), 8), ((10, -26), (26, 8 - arm), 8)):
            d.line([at(*p), at(*q)], fill=255, width=w)
    d.rectangle([8, 8, 391, 511], outline=255, width=5)
    for y in (92, 230, 370):
        d.line([(8, y), (391, y)], fill=255, width=4)
    d.line([(200, 92), (200, 511)], fill=255, width=4)
    d.rectangle([188, 22, 212, 78], fill=255)
    d.rectangle([172, 38, 228, 62], fill=255)
    person(100, 160)                                                     # one that sits it out, one with the arm up
    person(300, 160, 74)
    person(96, 300, lying=True)                                          # laid down, the legs raised
    d.polygon([(130, 354), (178, 354), (178, 326)], fill=255)
    d.line([(236, 318), (366, 286)], fill=255, width=34)                 # an arm with a bandage round it
    for k in range(5):
        d.line([(280 + k * 10, 288 - k * 2), (286 + k * 10, 326 - k * 2)], fill=0, width=3)
    d.ellipse([60, 400, 140, 480], outline=255, width=9)                 # a clock
    d.line([(100, 440), (100, 412)], fill=255, width=7)
    d.line([(100, 440), (120, 450)], fill=255, width=7)
    d.polygon([(300, 392), (326, 440), (322, 466), (300, 480), (278, 466), (274, 440)], fill=255)      # water
    return im


def _bottle(x, y, foot, r, h, cap=True, turn=0.0):
    """Brown glass with what is left of its label."""
    here = V(x, y, foot)
    lathe([(r * .86, 0), (r, .0025), (r, h * .66), (r * .93, h * .72), (r * .55, h * .80), (r * .42, h * .83), (r * .42, h * .90), (r * .50, h * .905), (r * .50, h * .93), (r * .42, h * .935), (r * .42, h), (r * .30, h), (r * .30, h * .92), (0, h * .92)],
          here, (0, 0, 1), "bottle", seg=22, angle=45)
    if cap:
        lathe([(r * .56, h * .915), (r * .58, h * .92), (r * .58, h * 1.04), (r * .52, h * 1.06), (0, h * 1.06)], here, (0, 0, 1), BLACK, seg=18, angle=40)
    bm = bmesh.new()                                                     # the label goes two thirds of the way round and is torn below
    n = 16
    rows = []
    for v in (0, 1):
        row = []
        for i in range(n + 1):
            a = math.radians(turn - 90 + 250 * (i / n - .5))
            low = .20 + .07 * mnoise.noise(V(i * .55, r * 90, 3)) + (.16 if i > n - 4 else 0)
            row.append(bm.verts.new(here + V((r + .0004) * math.cos(a), (r + .0004) * math.sin(a), h * (.60 if v else low))))
        rows.append(row)
    for i in range(n):
        f = bm.faces.new((rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]))
        f.smooth = True
    _loose_face(bm, "label")


def _bandage(x, y, foot, r, w):
    """A roll that lies on its side, its loose end on the floor."""
    p = [(r * .16, -w * .40), (r * .16, w / 2 - .003)]
    for i in range(6):                                                   # its layers
        q = r * (.22 + .13 * i)
        p += [(q, w / 2 - (.0004 if i % 2 else .0022)), (q + r * .10, w / 2 - (.0002 if i % 2 else .0020))]
    p += [(r, w / 2 - .0015), (r, -w / 2 + .001), (r * .16, -w / 2 + .001), (r * .16, -w * .40)]
    lathe(p, (x, y, foot + r), (.18, -1, 0), "gauze", seg=26, angle=50)
    top = [(x - r * .2, foot + .0030), (x + r * .9, foot + .0016), (x + r * 1.7, foot + .0014), (x + r * 2.3, foot + .0040), (x + r * 2.75, foot + .0024)]
    prism([(u, v - .0012) for u, v in top] + top[::-1], w * .94, "gauze", axis="y", at=y, bevel=0)


def _carton(at, w, d, h, turn):
    """A small box of card, open, wet once, one corner torn down."""
    n = len(S.parts[S.current]["objs"])
    shell((-w / 2, -d / 2, 0), (w / 2, d / 2, h), .0014, "carton", bevel=0)
    ob = last()
    grid(ob, .011)
    for v in ob.data.vertices:
        c, up = v.co, v.co.z / h
        k = max(0, 1 - math.hypot(c.x - w / 2, c.y + d / 2) / (w * .55))
        if up > .3:
            c.z -= h * (.62 * k ** .7 + .05 * mnoise.noise(V(c.x * 160, c.y * 160, 5))) * (up - .3) / .7
        c.x += .0045 * up * math.sin(c.y * 45 + 1)
        c.y += (.004 * math.sin(c.x * 50) - .003) * up * (1 if c.y < 0 else .6)
    box((w * .96, d * .55, .0011), (0, d / 2 + d * .20, h + .008), "carton", rot=(34, 0, 0), bevel=0)      # two flaps
    box((w * .42, d * .96, .0011), (-w / 2 - w * .15, 0, h - .008), "carton", rot=(0, -48, 0), bevel=0)
    m = Matrix.Translation(at) @ Matrix.Rotation(math.radians(turn), 4, "Z")
    for o in S.parts[S.current]["objs"][n:]:
        o.data.transform(m)
    decal("carton", marks.cross(), m @ V(-w * .20, -d / 2, h * .48), m.to_3x3() @ V(0, -1, 0), (0, 0, 1), (h * .52, h * .52), "#26382E", .35)


def medicine_box():
    """0.55 x 0.65 x 0.22 at 1.10. Enamelled sheet with round corners, a green cross, a knob."""
    k = KINDS["medicine_box"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    front, back, W, foot, top, door = -.0905, .1085, .273, 1.102, 1.748, -.110
    shelf = 1.225
    part("body")
    ob = carcass((-W, W, foot, top), front, back, ENAMEL, flange=.018, edge=.006, r=.034, k=6, t=.0016, inner=ENAMEL_IN)
    settle(ob, 60)
    for z, y0 in ((shelf, front + .020), (1.672, front + .030)):
        tray((-W + .003, W - .003), y0, back - .002, z, ENAMEL_IN, lip=.012)
    for x in (-.17, .17):                                                # screwed to the wall through its back
        bolt((x, back - .0016, 1.640), (0, -1, 0), .007, "zinc")
    f = foot + .0018                                                     # below the shelf: what nobody wanted
    _bottle(-.196, -.022, f, .0240, .082, turn=20)
    _bottle(-.136, .012, f, .0205, .070, cap=False, turn=-30)
    _bandage(-.040, -.016, f, .0270, .050)
    _carton((.146, .016, f), .112, .070, .060, -11)
    for z in (1.235, 1.610):
        hinge((hx, hy, z), "door", h=.056, r=.0050, leaf=.010, y_body=front - .001, material="zinc")

    part("door", g(*k["hinge"]))
    x0, x1, z0, z1 = hx + .006, .266, foot + .008, top - .008
    ob = pan((x0, x1, z0, z1), door, .0185, ENAMEL, r=.028, k=6, edge=.007, lip=.014, t=.0016, inner=ENAMEL_IN, bead=[(.0770, 0, .012), (.0735, -.0014, .015), (.0690, -.0022, .019), (.0645, -.0014, .023), (.0610, 0, .026)])
    fine(ob, .06)
    dent(ob, (.13, door, 1.22), .08, .004, (0, -1, 0))
    dent(ob, (-.16, door, 1.62), .07, .003, (0, -1, 0))
    settle(ob, 60)
    x, z, n = .222, 1.400, (0, -1, 0)                                    # the knob on its rose
    lathe([(.021, 0), (.021, .002), (.017, .004), (.009, .0045), (.0075, .012), (.010, .017), (.0165, .021), (.0185, .026), (.0165, .031), (.010, .0335), (0, .034)], (x, door, z), n, "steel", seg=24, angle=45)
    box((.0026, .0022, .020), (x, door - .0338, z), "slot", bevel=0)
    decal(ENAMEL, marks.cross(), (-.003, door, 1.47), n, (0, 0, 1), (.27, .27), "#1F3529", .38)
    decal(ENAMEL, smudge(5), (.215, door, 1.38), n, (0, 0, 1), (.16, .26), "#2A2115", .5)
    for u, v, size, seed in ((.206, 1.352, .075, 3), (.238, 1.150, .070, 9), (.13, 1.212, .055, 4), (-.235, 1.135, .055, 6), (.246, 1.470, .040, 8), (-.150, 1.625, .045, 12)):
        decal(ENAMEL, chips(seed), (u, door, v), n, (0, 0, 1), (size * 1.35, size * 1.35), RUN, .35)       # rust round the flake, then the flake
        decal(ENAMEL, chips(seed), (u, door, v), n, (0, 0, 1), (size, size), "#15110E", .1)
        drip((u, door, v), n, size * .055, "paint")
    drip((x, door, z - .018), n, .0070, "paint")
    for q in (1.235, 1.610):
        drip((hx + .012, door, q - .022), n, .0060, "paint")
    decal(ENAMEL, streaks(9, 34), (0, door, 1.60), n, (0, 0, 1), (.50, .27), "#4A3D28", .2)
    decal(ENAMEL, runs(12, 16, 1.6), (0, door, z0 + .030), n, (0, 0, -1), (.46, .055), RUN, .3)
    y = door + .0016
    box((.045, .004, .014), (.246, door + .021, z), "steel", bevel=.001)
    # Inside the door: a card that shows what to do, faded, and below it a rack of thick wire with a booklet in it.
    # The card is only painted on: a sheet so close behind the enamel would show through it as a worn edge, see Nodes.edge().
    c, up = V(-.004, y, 1.530), V(.023, 0, 1)
    decal(ENAMEL_IN, marks.band(), c, (0, 1, 0), up, (.200, .260), "#6B6148", .06)
    decal(ENAMEL_IN, first_help(), c, (0, 1, 0), up, (.184, .242), "#243129", .30)
    for u, v, turn in ((-.097, .126, .8), (.097, .127, -.8), (-.098, -.127, -.7)):
        decal(ENAMEL_IN, marks.band(), c + V(-u, 0, v), (0, 1, 0), (turn, 0, 1), (.016, .044), "#3F3727", .1)
    a, b, far = -.180, .160, y + .0300
    for q in (1.215, 1.262, 1.310):
        _bar(a, b, q, y + .004, far, .0034, "iron")
    for i in range(6):
        u = a + .030 + i * (b - a - .060) / 5
        wire([(u, y + .006, 1.2135), (u, far - .009, 1.2115), (u, far - .0035, 1.2140), (u, far - .0035, 1.224), (u, far - .0035, 1.311)], .0025, "iron", res=2, seg=6)
    box((.125, .008, .165), (-.055, y + .0145, 1.301), "label", rot=(3, -4, 0), bevel=.0012)
    box((.122, .0070, .162), (-.0545, y + .0147, 1.3035), "gauze", rot=(3, -4, 0), bevel=0)
    seal((x, door - .012, z - .006), "door", turn=5)


SHOTS = {}
