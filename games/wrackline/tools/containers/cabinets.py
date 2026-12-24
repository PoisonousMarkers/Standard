"""Things with a door that stand or hang at a wall: the crew's suit locker, the switch cabinet, the breaker box and the first aid station."""
import marks
from box import *
from tech import *
from PIL import ImageFilter

SUIT = armour("suit", "#343A3D", dirt=.75, fade=.25)
OTHER = armour("other_plate", "#45433C", rust=.4, dirt=.9, fade=.2)         # a plate that came from something else
BONE = armour("bone", "#646157", dirt=.95, fade=.1, rust=.3)
BONE_IN = paint("bone_in", "#66645A", rust=.1, wear=.15, dirt=.7, fade=0, primer="#3B3A36", patches=.1)
GREEN = armour("green", "#20332A", dirt=.6, fade=.2)
LIB["bottle"] = dict(kind="soft", col="#2A170B", rough=.13, dirt=.3)
LIB["label"] = dict(kind="soft", col="#665C45", rough=.95, dirt=.7)
LIB["gauze"] = dict(kind="soft", col="#8E8775", rough=.97, grain=.002, bump=.6, dirt=.4)
LIB["carton"] = dict(kind="soft", col="#6F6858", rough=.95, dirt=.55)
TEAL = armour("teal", "#343D3B", dirt=.75, fade=.25)
TEAL_IN = paint("teal_in", "#39403F", rust=.1, wear=.15, dirt=.65, fade=0, primer="#2A2C2C", patches=.1)
FIN = paint("fin", "#1E2021", rough=.6, wear=.15, rust=.15, dirt=.55, fade=.1, primer="#3A3C3C", patches=0)          # cooling fins
UNIT = plastic("unit", "#4E5150", rough=.55, wear=.2, dirt=.55)            # the housings of switchgear
CONCRETE = armour("concrete", "#484943", dirt=.9, fade=.25)
CAB_IN = paint("cab_in", "#4C4D49", rust=.1, wear=.1, dirt=.65, fade=0, primer="#333432", patches=.1)
GEAR = paint("gear_plate", "#66675F", rust=.12, wear=.05, dirt=.6, fade=0)
SIGN = paint("sign", "#5C5949", rust=.3, wear=.6, dirt=.7, fade=0, primer="#2A2B2A", patches=.15)
INK = paint("sign_black", "#090909", rust=.2, wear=.8, dirt=.35, fade=0, rough=.85, primer="#5B5747")
PALE = plastic("pale_plastic", "#5E5E57", rough=.5, wear=.2, dirt=.55)
DUCT = plastic("duct", "#3A3D3D", rough=.55, wear=.2)
LIB["drawing"] = dict(kind="soft", col="#6B6655", rough=.95, dirt=.5)
BLACK = plastic("black_plastic", "#161717", rough=.5, under="#4A4A48")
LIB["cloth"] = dict(kind="soft", col="#3C4144", rough=.97, grain=.0022, bump=.6, dirt=.5)
LIB["glassy"] = dict(kind="soft", col="#1C201F", rough=.16, dirt=.35)
LIB["mirror"] = dict(kind="soft", col="#565D5E", rough=.18, dirt=.7)        # blind with age
LIB["copper"] = dict(kind="bare", col="#553623", rough=.45, rust=0, dirt=.7)
for name, col in dict(w_black="#121212", w_grey="#5A5C5B", w_brown="#3A2418", w_blue="#2E3B46", w_earth="#4A5433").items():
    LIB[name] = dict(kind="soft", col=col, rough=.5, dirt=.35)
GRIME = "#14130F"
N = (0, -1, 0)
UP = (0, 0, 1)


# ------------------------------------------------------------------------------------------------ chamfered bodies
def cropped(rect, cuts=(0, 0, 0, 0), d=0.0):
    """Corners of (x0, x1, z0, z1), all of it moved in by d, with its corners cut: top left, top right, bottom right, bottom left."""
    x0, x1, z0, z1 = rect
    x0, x1, z0, z1 = x0 + d, x1 - d, z0 + d, z1 - d
    tl, tr, br, bl = (max(c - .586 * d, .0004) if c else 0 for c in cuts)
    p = [(x0 + bl, z0), (x1 - br, z0), (x1, z0 + br), (x1, z1 - tr), (x1 - tr, z1), (x0 + tl, z1), (x0, z1 - tl), (x0, z0 + bl)]
    return [q for i, q in enumerate(p) if (Vector(q) - Vector(p[i - 1])).length > 1e-6]


def skin(rings, material, bevel=.003, inner=None, turns=99, seg=2):
    """A closed skin through rings of as many points each. From ring `turns` on it is `inner`."""
    bm = bmesh.new()
    rows = [[bm.verts.new(p) for p in ring] for ring in rings]
    for k, (a, b) in enumerate(zip(rows, rows[1:])):
        for i in range(len(a)):
            j = (i + 1) % len(a)
            bm.faces.new((a[i], a[j], b[j], b[i])).material_index = int(k >= turns)
    bm.faces.new(rows[0])
    bm.faces.new(rows[-1]).material_index = int(len(rows) > turns)
    ob = kit._finish(bm, material, mats=[material, inner] if inner else None)
    return finish(ob, bevel, seg=seg) if bevel else ob


def tub(rect, cuts, loops, material, **kw):
    """A body that is open to the front: rings of (how far in, y) round a rectangle with cut corners."""
    return skin([[(x, y, z) for x, z in cropped(rect, cuts, d)] for d, y in loops], material, **kw)


def leaf(rect, cuts, front, depth, material=FRAME, inner=LINER, rim=.020, hollow=.011, holes=(), bevel=.0025):
    """The frame of a door: a thick sheet whose back is hollow behind a rim. holes: (x, z, w, h, how deep) from the front."""
    ob = tub(rect, cuts, [(0, front), (0, front + depth), (rim, front + depth), (rim + .006, front + depth - hollow)], material, bevel=0, inner=inner, turns=3)
    if holes:
        cut(ob, *[kit.box((w, deep * 2, h), (x, front, z), material, bevel=0) for x, z, w, h, deep in holes], bevel=0)
    return finish(ob, bevel, seg=2)


def mirrored(pts): return [(-u, v) for u, v in pts][::-1]


def moved(n, m):
    """Everything drawn on this part since it had n solids goes through m."""
    for o in S.parts[S.current]["objs"][n:]:
        o.data.transform(m)


def drawn(): return len(S.parts[S.current]["objs"])


def bashed(pts, t, at, material, dents, normal="-y", bevel=.004, fine=.04):
    """A plate that something ran into: dents (u, v, radius, depth)."""
    ob = kit.prism(pts, t, material, axis="y", bevel=0)
    grid(ob, fine)
    for u, v, r, depth in dents:
        dent(ob, (u, -t / 2, v), r, depth, (0, -1, 0))
    ob.data.transform(Matrix.Translation(at) @ TURN[normal])
    return finish(ob, bevel, seg=2)


def vents(u, v, n, w=.013, h=.066, lean=.020, step=.032):
    """The outlines of a group of slanted slots round (u, v)."""
    return [[(x + lean * (y / h), v + y) for x, y in ((q - w / 2, -h / 2), (q + w / 2, -h / 2), (q + w / 2, h / 2), (q - w / 2, h / 2))] for q in (u + (i - (n - 1) / 2) * step for i in range(n))]


def stud(at, normal, r=.0062, material="zinc", stains="paint"):
    """A hexagon bolt on a washer, with no more faces than it needs: there are many of them."""
    n = Vector(normal).normalized()
    drip(at, n, r * .7, stains)
    for q, a, b, seg, what in ((1.45, 0, .0012, 12, "slot"), (1.25, .0008, .0020, 12, material), (.98, .0018, .0018 + r * .62, 6, material)):
        ob = kit.lathe([(q * r, a), (q * r, b), (0, b)], Vector(at), n, what, seg=seg, angle=30)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if len(f.verts) == seg], context="FACES")      # its back
        bm.to_mesh(ob.data)
        bm.free()


def studs(places, at, normal="-y", r=.0062, material="zinc", stains="paint"):
    m = Matrix.Translation(at) @ TURN[normal]
    for i, (u, v) in enumerate(places):                                  # one in three has rusted
        stud(m @ V(u, 0, v), TURN[normal].to_3x3() @ V(0, -1, 0), r, material, stains if (i + len(DRIPS)) % 3 == 0 else None)


def cup(rings, material, at, bevel=.0018):
    """A recess in a front: hull() without its back, which would stand before the floor of the cup and hide it from the baker."""
    ob = hull(rings, material, at=at, bevel=bevel, face="-y")
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.y > .99 and abs(f.calc_center_median().y - at[1] + rings[0][3]) < 1e-4], context="FACES")
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def dark(size, at, normal="-y"):
    """What is seen through slots: nothing. size (w, h)."""
    ob = kit.box((size[0], .003, size[1]), (0, 0, 0), "slot", bevel=0)
    ob.data.transform(Matrix.Translation(at) @ TURN[normal])


def block_hinge(at, moves, side=1, w=.026, h=.030, material=FRAME, reach=.02):
    """A hinge of blocks round a pin at `at`: two of them on the body, the one between them on the door. side: 1 if the door lies to the right."""
    here = S.current
    x, y, z = at
    part("body")
    for s in (-1, 1):
        hull([(w * .62, w * .62, .003, 0), (w * .62, w * .62, .003, h)], material, at=(x, y, z + s * h * 1.02 - h / 2), bevel=.0015, seg=1)
        kit.box((w * .45, .040, h * .8), (x - side * w * .06, y + .020, z + s * h * 1.02), material, bevel=0)
        disc((x, y, z + s * h * 1.56), (0, 0, 1), w * .22, .004, "steel", seg=12, bevel=0)
    part(moves)
    hull([(w * .56, w * .62, .003, 0), (w * .56, w * .62, .003, h * .94)], material, at=(x, y, z - h * .47), bevel=.0015, seg=1)
    kit.box((reach, .007, h * .90), (x + side * (reach / 2 + .003), y + .004, z), material, bevel=0)
    part(here)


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


def lead(a, b, out, into, r, material, n=8, seg=5):
    """A wire in one smooth curve: it leaves `a` along `out` and comes to `b` along `into`. How long those are is how far it holds its way."""
    a, b, c, d = Vector(a), Vector(b), Vector(a) + Vector(out), Vector(b) - Vector(into)
    pts = [a * (1 - t) ** 3 + c * 3 * t * (1 - t) ** 2 + d * 3 * t * t * (1 - t) + b * t ** 3 for t in (i / n for i in range(n + 1))]
    ob = kit.loft([(p, r, r) for p in pts], material, seg=seg, axis_up=(.13, 1, .06))
    ob.data.set_sharp_from_angle(angle=math.pi)
    return ob


def _ring(at, t, r=.0062, out=.0120, material="steel"):
    """An eye of flat steel, its hole along x."""
    lathe([(r, -t / 2), (out - .0006, -t / 2), (out, -t / 2 + .0006), (out, t / 2 - .0006), (out - .0006, t / 2), (r, t / 2), (r, -t / 2)], at, (1, 0, 0), material, seg=14, angle=40)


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


# ------------------------------------------------------------------------------------------------ the crew's suit locker
def helmet():
    """Whose locker this is: a helmet with its visor, seen from the front."""
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    d.polygon([(84, 22), (172, 22), (216, 62), (226, 140), (204, 190), (170, 232), (86, 232), (52, 190), (30, 140), (40, 62)], fill=255)
    d.polygon([(62, 94), (194, 94), (206, 116), (188, 156), (148, 164), (128, 152), (108, 164), (68, 156), (50, 116)], fill=0)
    d.rectangle([112, 186, 144, 212], fill=0)
    return im


def scratches(seed=1, n=16, lean=-.5):
    """Thin bright lines, most of them the same way."""
    r = random.Random(seed)
    im = Image.new("L", (512, 512), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, y, L, a = r.gauss(256, 90), r.gauss(256, 90), 200 * r.random() ** 2 + 20, r.gauss(lean, .22)
        k = 14
        q = [(x + math.cos(a) * L * i / k, y + math.sin(a) * L * i / k + 4 * math.sin(i * .2 + x)) for i in range(k + 1)]
        for i, (p, e) in enumerate(zip(q, q[1:])):
            d.line([p, e], fill=int(r.randrange(110, 255) * math.sin(math.pi * (i + .5) / k) ** .5), width=r.choice((1, 2, 2, 3)))
    return im


def _lift(x, z, back, moves):
    """A cup let into the door and in it an upright bar that is lifted. An ear at its foot lies beside an eye of the cup: what goes through both holds it down."""
    here = S.current
    cup([(.106, .222, .020, 0), (.106, .222, .020, .010), (.080, .196, .013, .012), (.072, .186, .011, -.0105)], GRAPHITE, at=(x, back, z))
    for s in (-1, 1):
        for q in (-.100, .100):
            stud((x + s * .036, back - .0115, z + q), N, .0038, stains=None)
    y, eye = back - .0215, z - .077
    _ring((x + .0040, y, eye), .0030)
    box((.0030, .012, .013), (x + .0040, back - .0160, z - .0935), "steel", bevel=.0006)
    part(moves)
    _ring((x - .0004, y, eye), .0042)
    box((.0042, .010, .013), (x - .0004, y - .002, eye + .0145), "steel", bevel=.0006)
    box((.044, .003, .146), (x, back + .0085, z), "zinc", bevel=.0008)       # the slide that it sits on
    for q in (-.050, .050):
        box((.017, .040, .017), (x, back - .0115, z + q), FRAME, bevel=.002)
    ob = kit.prism([(-.012, -.006), (-.007, -.010), (.007, -.010), (.012, -.006), (.012, .004), (.007, .008), (-.007, .008), (-.012, .004)], .122, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, back - .0280, z)))
    finish(ob, .0015)
    for q in (-.024, -.012, 0, .012, .024):                              # notches for wet gloves
        box((.0245, .002, .0032), (x, back - .0378, z + q), "slot", bevel=0)
    part(here)
    return Vector((x, y, eye))


def _block_lock(at):
    """A squat lock through the eyes at `at`."""
    x, y, z = at + V(.0017, 0, -.0028)
    wire([(x - .0135, y, z - .044), (x - .0135, y, z - .014), (x - .0105, y, z - .0045), (x, y, z), (x + .0105, y, z - .0045), (x + .0135, y, z - .014), (x + .0135, y, z - .044)], .0036, "steel", res=3, seg=8)
    c = V(x, y - .004, z - .052)
    hull([(.052, .050, .010, 0), (.056, .054, .011, .004), (.056, .054, .011, .016), (.044, .042, .008, .022)], GRAPHITE, at=c + V(0, .009, 0), bevel=.0015, face="-y")
    hull([(.030, .028, .006, 0), (.028, .026, .005, .003)], "steel", at=c + V(0, -.0125, 0), bevel=.0008, face="-y")
    box((.003, .001, .012), c + V(0, -.0160, 0), "slot", bevel=0)


def crew_locker():
    """0.80 x 1.80 x 0.50. A graphite tub under a slanted brow, two tall doors in plates; the left one opens, the right one is barred."""
    S.seed += 7                                                          # with its own number a broad pale smear lies across the left door
    k = KINDS["crew_locker"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    face, t, back, frame = -.250, .016, .247, -.204                      # front of the plates, their thickness, the wall, the tub's rim
    fr = face + t                                                        # front of the doors' frames
    z0, z1, grip = .118, 1.632, 1.052

    part("body")
    tub((-.385, .385, .055, 1.655), (0, 0, .025, .025), [(.006, back), (0, back - .006), (0, frame + .010), (.006, frame), (.0125, frame), (.0130, back - .012)], GRAPHITE, inner=LINER, turns=4, bevel=.002)
    for s in (-1, 1):                                                    # runners, and the sill between them
        hull([(.190, .420, .022, 0), (.205, .440, .024, .014), (.205, .440, .024, .058)], "rubber", at=(s * .262, .012, 0), bevel=.003)
    hull([(.760, .052, .018, 0), (.770, .056, .018, .006), (.770, .056, .018, .030)], FRAME, at=(0, frame - .016, .084), bevel=.002, face="-y")
    # The brow: it slants back to the roof.
    ring = lambda w, y, c, z: [(-w, back, z), (w, back, z), (w, y + c, z), (w - c, y, z), (-w + c, y, z), (-w, y + c, z)]  # noqa: E731
    skin([ring(.392, -.238, .020, 1.642), ring(.399, -.245, .022, 1.650), ring(.399, -.245, .022, 1.668), ring(.345, -.128, .050, 1.785), ring(.335, -.118, .046, 1.788)], GRAPHITE, bevel=.004)
    n = drawn()
    panel(outline(.300, .118, .030, .014, .050, .014), .012, (-.172, -.006, 0), SUIT, bevel=.0035)
    panel(outline(.228, .118, .014, .060, .014, .014), .012, (.208, -.006, 0), SUIT, bevel=.0035, holes=vents(-.01, 0, 5, .012, .052, .016, .028))
    dark((.165, .064), (.198, -.0008, 0))
    hull([(.062, .100, .012, 0), (.056, .094, .010, .008)], FRAME, at=(.035, 0, 0), bevel=.0015, face="-y")
    for q in (-.022, .022):                                              # two lamps, long dead
        hull([(.030, .020, .005, 0), (.026, .016, .004, .004)], "glassy", at=(.035, -.0075, q), bevel=.001, face="-y")
    for u, v in ((-.295, .036), (-.295, -.040), (-.050, .036), (.110, .042), (.300, -.042)):
        stud((u, -.012, v), N, .0060, stains=None)
    moved(n, Matrix.Translation((0, -.1865, 1.7265)) @ Matrix.Rotation(math.radians(-45), 4, "X"))
    panel(outline(.62, .270, .03, .05, .02, .02), .008, (0, .092, 1.792), SUIT, "+z", bevel=.003)
    # The sides: two thick plates each, one with slots.
    for s, nn in ((1, "+x"), (-1, "-x")):
        x = s * .385
        big = outline(.405, .800, .030, .075, .020, .020) if s > 0 else outline(.405, .800, .075, .030, .020, .020)
        panel(big, .013, (x + s * .0065, .022, 1.205), SUIT, nn, bevel=.0035, holes=vents(s * .02, .285, 6, step=.036))
        dark((.225, .080), (x + s * .0008, .022 + .02, 1.490), nn)
        small = outline(.405, .620, .020, .020, .060, .020) if s > 0 else outline(.405, .620, .020, .020, .020, .060)
        bashed(small, .013, (x + s * .0065, .022, .478), SUIT, ((-s * .10, .03, .16, .007), (s * .12, -.16, .10, .005)), nn, fine=.12)
        studs([(-.180, .36), (.180, .36 - .05 * (s > 0)), (-.180, -.375), (.180, -.375)], (x + s * .013, .022, 1.205), nn)
        studs([(-.180, .285), (.180, .285), (-.180 * s, -.285), (.140 * s, -.285)], (x + s * .013, .022, .478), nn)
    # Post and wall between the halves, rubber on the rim.
    box((.034, .012, z1 - z0 - .004), (.002, frame - .002, (z0 + z1) / 2), FRAME, bevel=.002)
    box((.014, back - frame - .018, 1.56), (.004, .022, .866), LINER, bevel=0)
    for x in (-.3775, .3775):
        kit.box((.009, .006, z1 - z0 - .02), (x, frame - .003, (z0 + z1) / 2), "rubber", bevel=0)
    # Inside the left half: a floor and shelf of ribbed plate, a top shelf, hooks for the armour.
    c, w = -.1885, .366
    for z, y0 in ((.110, frame + .004), (.750, frame + .016), (1.500, frame + .045)):
        box((w, back - .013 - y0, .012), (c, (back - .013 + y0) / 2, z - .006), LINER, bevel=.0015)
        hull([(w, .030, .005, 0), (w, .026, .005, .007)], FRAME, at=(c, y0, z - .014), bevel=.0015, face="-y")
        if z < 1.4:
            for i in range(7):
                kit.box((w - .06, .010, .0008), (c, y0 + .055 + i * .055, z + .0002), "rubber", bevel=0)
    y = back - .012
    for q, h in ((1.13, .66), (.42, .54)):                               # the back wall: a raised field with two grooves
        panel(outline(.30, h, .03, .03, .03, .03), .006, (c, y - .003, q), LINER, bevel=.002)
        for u in (-.09, .09):
            kit.box((.010, .0012, h - .10), (c + u, y - .0062, q), "slot", bevel=0)
    hull([(.110, .080, .014, 0), (.104, .074, .012, .022), (.080, .050, .009, .026)], GRAPHITE, at=(c, y - .005, 1.392), bevel=.002, face="-y")      # where a suit was plugged in
    for u in (-.022, .022):
        lathe([(.013, 0), (.013, .006), (.009, .006), (.008, -.004), (0, -.004)], (c + u, y - .031, 1.392), N, "steel", seg=16, angle=40)
    for s in (-1, 1):                                                    # hooks under the top shelf
        x = c + s * .095
        box((.022, .10, .006), (x, .02, 1.485), FRAME, bevel=.001)
        beam((x, -.02, 1.484), (x, -.02, 1.462), (.012, .006), (.012, .006), "steel", up=(0, 1, 0), bevel=.001)
        beam((x, -.018, 1.463), (x, -.055, 1.463), (.012, .006), (.012, .006), "steel", bevel=.001)
        beam((x, -.054, 1.461), (x, -.054, 1.478), (.012, .006), (.012, .006), "steel", up=(0, 1, 0), bevel=.001)
    _rag((-.255, -.030, 1.5005), .085, .10, .045, 3)

    # The plates of a door, in (u, v) round their middle: seen from the front the left door's; the right one's are the mirror of them.
    w, m0, m1, t0, t1, k0, k1 = .175, .338, 1.330, 1.338, 1.624, .126, .330
    mid, hh = (m0 + m1) / 2, (m1 - m0) / 2
    a, b = grip - .140 - mid, grip + .140 - mid
    main = [(-w + .02, -hh), (w - .05, -hh), (w, -hh + .05), (w, a - .050), (w - .050, a), (.068, a), (.050, a + .018), (.050, b - .018), (.068, b), (w - .050, b), (w, b + .050), (w, hh - .02), (w - .02, hh), (-w + .02, hh), (-w, hh - .02), (-w, -hh + .02)]
    main = [q for i, q in enumerate(main) if (Vector(q) - Vector(main[i - 1])).length > 1e-4]
    high = outline(2 * w, t1 - t0, .055, .020, .020, .020)
    kick = outline(2 * w, k1 - k0, .020, .050, .020, .020)

    def door(s, lever):
        """s: -1 the left one, 1 the right one."""
        x, turn = s * .1865, (lambda p: p) if s < 0 else mirrored
        rect = (-.3705, -.0050, z0, z1) if s < 0 else (.0050, .3705, z0, z1)
        cup = s * .072
        leaf(rect, (.012, .012, .012, .012), fr, .0235, holes=[(cup, grip, .080, .196, .0118)])
        panel(turn(high), t, (x, face + t / 2, (t0 + t1) / 2), SUIT, holes=vents(s * .02, .045, 6, step=.034, lean=.020))
        dark((.215, .080), (x + s * .02, fr - .0008, (t0 + t1) / 2 + .045))
        panel(turn(main), t, (x, face + t / 2, mid), SUIT, holes=[slot(s * .065, -hh + .055, .012, .034, .010), slot(s * .091, -hh + .055, .012, .034, .010)])
        dark((.05, .045), (x + s * .078, fr - .0008, m0 + .055))
        bashed(turn(kick), t, (x, face + t / 2, (k0 + k1) / 2), SUIT if s < 0 else OTHER, ((.05 * s, -.02, .13, .008), (-.10, .03, .08, .005)), fine=.05)
        flip = lambda *p: [(-s * u, v) for u, v in p]  # noqa: E731
        studs(flip((-.150, .070), (.150, .118), (-.150, -.118), (.150, -.118)), (x, face, (t0 + t1) / 2))
        studs(flip((-.150, .470), (.150, .470), (-.150, 0), (-.150, -.470), (.150, -.36)), (x, face, mid))
        studs(flip((-.150, .075), (.120, .075), (-.150, -.075), (.150, -.075)), (x, face, (k0 + k1) / 2))
        return _lift(cup, grip, fr, lever)

    eye = door(1, "body")
    _block_lock(eye)
    x = .072                                                             # a bar over the pull, bolted on both sides of it
    panel(outline(.142, .036, .010, .010, .010, .010), .007, (x, fr - .0445, grip + .012), "zinc", bevel=.0015)
    for u in (-.060, .060):
        box((.018, .042, .030), (x + u, fr - .020, grip + .012), FRAME, bevel=.002)
        stud((x + u, fr - .048, grip + .012), N, .0080, "steel")
    for z in (.300, .900, 1.500):
        block_hinge((-hx, hy, z), "body", side=-1)

    part("door", g(*k["hinge"]))
    eye = door(-1, "lever")
    for z in (.300, .900, 1.500):
        block_hinge((hx, hy, z), "door")
    # Its inside: the bar that the pull lifts with three catches, a blind mirror, stiffeners.
    y = fr + .0125
    part("lever")
    box((.014, .005, 1.24), (-.036, y + .0095, .900), "zinc", bevel=.0008)
    box((.050, .004, .030), (-.056, y + .0090, grip + .030), "zinc", bevel=.0008)
    for z in (.40, .90, 1.40):
        box((.016, .006, .034), (-.028, y + .0098, z), "steel", bevel=.001)
    part("door")
    for z in (.33, .72, 1.24, 1.49):
        box((.030, .015, .016), (-.036, y + .0068, z), GRAPHITE, bevel=.0015)
    for z in (.225, .640, 1.150):
        hull([(.240, .040, .010, 0), (.226, .026, .007, .008)], LINER, at=(-.205, y, z), bevel=.0015, face="-y")
        moved(drawn() - 1, Matrix.Translation((0, 2 * y, 0)) @ Matrix.Scale(-1, 4, (0, 1, 0)))
        S.parts["door"]["objs"][-1].data.flip_normals()
    panel(outline(.170, .230, .030, .012, .030, .012), .005, (-.205, y + .0025, 1.335), FRAME, "+y", bevel=.0012)
    panel(outline(.154, .214, .026, .010, .026, .010), .0015, (-.205, y + .0056, 1.335), "mirror", "+y", bevel=0)

    # What the years and the port have done to it.
    c = .1865
    decal(SUIT, helmet(), (-.285, face, 1.235), N, UP, (.080, .080), "#6A6D69", .35)
    decal(SUIT, register(11), (-.262, face, .468), N, UP, (.150, .047), "#6A6D69", .55)
    decal(SUIT, chevrons(3), (-.168, face, 1.052), N, (-1, 0, 0), (.110, .034), "#6A6D69", .45)       # up with it
    decal(SUIT, marks.ring(), (.166, face, 1.052), N, UP, (.045, .045), "#6A6D69", .5)
    for x, seed in ((-c, 2), (c, 7)):
        decal(SUIT, streaks(seed, 30), (x + math.copysign(.02, x), face, 1.390), N, UP, (.21, .16), GRIME, .1)
        decal(SUIT, streaks(seed + 9, 40), (x, face, 1.06), N, UP, (.34, .54), GRIME, .1)
    decal(SUIT, smudge(3), (-.165, face, 1.00), N, UP, (.20, .34), GRIME, .3)
    decal(SUIT, scratches(5), (-.170, face, .760), N, UP, (.30, .30), "#77797A", .1)
    decal(SUIT, scratches(8, 12, .7), (.215, face, .930), N, UP, (.26, .30), "#77797A", .1)
    decal(SUIT, scratches(12, 9, -.1), (.215, face, .480), N, UP, (.28, .20), "#77797A", .15)
    decal(SUIT, scuffs(5), (-c, face, .225), N, UP, (.34, .20), GRIME, .2)
    decal(OTHER, scuffs(6), (c, face, .225), N, UP, (.34, .20), GRIME, .2)
    for s in (-1, 1):
        decal(SUIT, streaks(20 + s, 44), (s * .398, .022, 1.26), (s, 0, 0), UP, (.38, .40), GRIME, .1)
        decal(SUIT, scratches(30 + s, 14, .2), (s * .398, .02, .74 if s > 0 else 1.0), (s, 0, 0), UP, (.34, .34), "#77797A", .1)
        decal(SUIT, scuffs(40 + s), (s * .398, .02, .23), (s, 0, 0), UP, (.40, .18), GRIME, .2)
    decal(SUIT, chevrons(3), (.398, .150, .900), (1, 0, 0), UP, (.120, .040), "#6A6D69", .6)
    seal(eye + V(-.002, -.002, .001), "lever", turn=7)


# ------------------------------------------------------------------------------------------------ first aid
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


def _pull_bar(x, z, back, h=.150, w=.052, deep=.0105):
    """A cup let into a door with an upright bar that stands out of it. Returns the eye below the bar."""
    cup([(w + .028, h + .028, .018, 0), (w + .028, h + .028, .018, .008), (w + .004, h + .004, .011, .010), (w - .004, h - .006, .009, -deep)], GRAPHITE, at=(x, back, z))
    for q in (-1, 1):
        box((.016, .034, .015), (x, back - .012, z + q * (h / 2 - .030)), FRAME, bevel=.002)
    ob = kit.prism([(-.011, -.006), (-.006, -.010), (.006, -.010), (.011, -.006), (.011, .004), (.006, .008), (-.006, .008), (-.011, .004)], h - .036, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, back - .0280, z)))
    finish(ob, .0015)
    eye = V(x, back - .0265, z - h / 2 + .0095)
    _ring(eye, .0040, r=.0045, out=.0090)
    return eye


def medicine_box():
    """0.55 x 0.65 x 0.22 at 1.10. A graphite shell on the wall, a thick door in worn bone plates with a green cross; below the shelf a low room that others have emptied."""
    S.seed += 3
    k = KINDS["medicine_box"]["opening"]["parts"][0]
    hx, hy, _ = g(*k["hinge"])
    face, t, back, frame = -.110, .014, .1085, -.0765
    fr = face + t
    z0, z1, shelf = 1.112, 1.738, 1.240
    part("body")
    tub((-.264, .264, 1.104, 1.746), (.050, .090, .050, .050), [(.030, back), (0, back - .030), (0, frame + .008), (.006, frame), (.0125, frame), (.0130, back - .014)], GRAPHITE, inner=BONE_IN, turns=4, bevel=.0025)
    for s, nn in ((1, "+x"), (-1, "-x")):                                # the sides: a plate each, with slots low down
        o = outline(.118, .420, .020, .012, .030, .012) if s > 0 else outline(.118, .420, .012, .020, .012, .030)
        panel(o, .008, (s * .268, .004, 1.420), BONE, nn, bevel=.0025, holes=vents(0, -.135, 3, .010, .048, .012, .026))
        dark((.080, .056), (s * .2648, .004, 1.285), nn)
        studs([(-.042, .185), (.042, .185), (-.042, -.185), (.042, -.185)], (s * .272, .004, 1.420), nn, r=.0050)
    for x in (-.150, .150):                                              # rails above that it hangs by
        hull([(.070, .034, .008, 0), (.064, .028, .007, .006)], FRAME, at=(x, .050, 1.7445), bevel=.0015)
    for x in (-.2565, .2565):
        kit.box((.007, .005, .47), (x, frame - .0015, 1.400), "rubber", bevel=0)
    # Inside: the shelf, a narrow one above, a back with grooves.
    y = back - .014
    for z, y0, h in ((shelf, frame + .014, .009), (1.674, frame + .030, .007)):
        w = .500 if z < 1.5 else .420
        box((w, y - y0, h), (0, (y + y0) / 2, z - h / 2), BONE_IN, bevel=.0012)
        box((w, .006, h + .010), (0, y0, z - h / 2 + .002), GRAPHITE, bevel=.0015)
    for i in range(5):
        kit.box((.44, .008, .0008), (0, -.040 + i * .027, shelf + .0002), "rubber", bevel=0)
    panel(outline(.42, .38, .04, .06, .03, .03), .004, (0, y - .002, 1.452), BONE_IN, bevel=.0015)
    for x in (-.150, 0, .150):
        kit.box((.009, .001, .30), (x, y - .0043, 1.452), "slot", bevel=0)
    f = 1.1172                                                           # below the shelf: what nobody wanted
    _bottle(-.178, -.012, f, .0260, .090, turn=20)
    _bottle(-.112, .020, f, .0215, .074, cap=False, turn=-30)
    _bandage(-.018, -.010, f, .0290, .052)
    _carton((.146, .012, f), .118, .074, .066, -11)
    for z in (1.215, 1.625):
        block_hinge((hx, hy, z), "door", w=.022, h=.026, reach=.014)

    part("door", g(*k["hinge"]))
    x0, x1, px, pz = -.2535, .2585, .200, 1.400
    leaf((x0, x1, z0, z1), (.046, .086, .046, .046), fr, .0170, inner=BONE_IN, hollow=.0055, holes=[(px, pz, .056, .152, .0110)])
    # The big plate with its notch for the pull, and a low one with slots under it.
    a, b, c, d = x0 + .006, x1 - .006, 1.208, z1 - .006
    n0, n1, m = pz - .102, pz + .102, .146
    big = [(a + .012, c), (b - .012, c), (b, c + .012), (b, n0 - .042), (b - .042, n0), (m + .016, n0), (m, n0 + .016), (m, n1 - .016), (m + .016, n1), (b - .042, n1), (b, n1 + .042), (b, d - .078), (b - .078, d), (a + .040, d), (a, d - .040), (a, c + .012)]
    mx, mz = (a + b) / 2, (c + d) / 2
    panel([(u - mx, v - mz) for u, v in big], t, (mx, face + t / 2, mz), BONE, bevel=.004)
    low = outline(b - a, .084, .012, .012, .040, .040)
    lz = z0 + .006 + .042
    panel(low, t, (mx, face + t / 2, lz), BONE, bevel=.0035, holes=vents(.115, .002, 5, .012, .046, .014, .030))
    dark((.170, .056), (mx + .115, fr - .0008, lz + .002))
    studs([(a + .022, 1.232), (b - .022, 1.232), (a + .024, 1.500), (a + .042, d - .024), (b - .078, d - .024)], (0, face, 0), r=.0058)
    studs([(-.200, .014), (.226, .014)], (mx, face, lz), r=.0052)
    # The cross stands on a dark ground let into the plate.
    cx, cz, q, e = -.060, 1.482, .100, .036
    cross = [(e, -q), (e, -e), (q, -e), (q, e), (e, e), (e, q), (-e, q), (-e, e), (-q, e), (-q, -e), (-e, -e), (-e, -q)]
    panel(cross, .006, (cx, face - .002, cz), GREEN, bevel=.0018)
    hull([(.050, .022, .006, 0), (.044, .016, .005, .006)], FRAME, at=(.196, face, 1.650), bevel=.0012, face="-y")      # a lamp, long dead
    kit.box((.030, .002, .007), (.196, face - .0062, 1.650), "glassy", bevel=0)
    eye = _pull_bar(px, pz, fr)
    # Its inside: what to do, in pictures, and a pocket with a booklet.
    y = fr + .0115
    c_, up = V(-.010, y, 1.555), V(.012, 0, 1)
    decal(BONE_IN, marks.band(), c_, (0, 1, 0), up, (.210, .272), "#4C493F", .1)
    decal(BONE_IN, first_help(), c_, (0, 1, 0), up, (.192, .250), "#A09A86", .25)
    box((.110, .008, .125), (-.045, y + .0085, 1.330), "label", rot=(2, -4, 0), bevel=.001)
    panel(outline(.250, .110, .030, .030, .012, .012), .004, (-.010, y + .0165, 1.285), GRAPHITE, "+y", bevel=.0015, holes=[slot(0, .004, .13, .022)])
    for u, w, z, h in ((-.133, .006, 1.285, .100), (.113, .006, 1.285, .100), (-.010, .240, 1.232, .006)):
        box((w, .018, h), (u, y + .008, z), GRAPHITE, bevel=.001)
    # The years.
    decal(BONE, smudge(5), (.150, face, 1.34), N, UP, (.20, .30), GRIME, .35)
    decal(BONE, streaks(9, 40), (-.03, face, 1.60), N, UP, (.42, .26), GRIME, .1)
    decal(BONE, streaks(4, 26), (cx, face, 1.330), N, UP, (.21, .19), GRIME, .1)
    decal(BONE, scratches(6, 14, -.6), (.020, face, 1.330), N, UP, (.30, .24), "#4A4B49", .1)
    decal(BONE, scuffs(9, 16), (0, face, 1.245), N, UP, (.44, .12), GRIME, .3)
    decal(BONE, register(23), (-.165, face, 1.262), N, UP, (.105, .033), "#1C1D1C", .5)
    decal(BONE, chevrons(3), (.105, face, 1.400), N, UP, (.060, .022), "#1F3A2C", .45)
    for s in (-1, 1):
        decal(BONE, streaks(30 + s, 30), (s * .272, .004, 1.52), (s, 0, 0), UP, (.11, .22), GRIME, .1)
    seal(eye + V(0, -.002, .001), "door", turn=5)


# ------------------------------------------------------------------------------------------------ the breaker box on the wall
def _module(x, y, z, w, h, d, on=None, material=UNIT):
    """One unit on a rail: a body with a stepped front, and a rocker if `on` says how it stands."""
    kit.prism([(y, z - h / 2), (y - d * .72, z - h / 2), (y - d * .72, z - h * .27), (y - d, z - h * .22), (y - d, z + h * .22), (y - d * .72, z + h * .27), (y - d * .72, z + h / 2), (y, z + h / 2)], w - .0012, material, axis="x", at=x, bevel=0)
    if on is not None:
        kit.box((w * .42, .007, .013), (x, y - d - .001, z + (.004 if on else -.004)), BLACK, rot=(-24 if on else 24, 0, 0), bevel=0)
    for s in (-1, 1):
        _screw(x, y - d * .72 - .0004, z + s * h * .38, min(.0042, w * .22))


def _tee(x, z, front):
    """A short T on an eight-sided hub. An ear at its foot lies beside an eye of the door, and the seal goes through both."""
    part("door")
    hull([(.112, .176, .026, 0), (.112, .176, .026, .009), (.090, .154, .020, .0105), (.084, .148, .018, .003)], GRAPHITE, at=(x, front, z), bevel=.0018, face="-y")
    turn8 = lambda prof, m, seg=8, angle=30: lathe(prof, (x, front, z), N, m, seg=seg, angle=angle)  # noqa: E731
    turn8([(.036, .002), (.036, .013), (.031, .018), (0, .018)], FRAME)
    for a in (0, 90):                                                    # where it stands shut and where open
        q = V(math.sin(math.radians(-a)), 0, math.cos(math.radians(a)))
        kit.box((.004, .001, .009), V(x, front - .0185, z) + q * .026, "steel", rot=(0, -a, 0), bevel=0)
    y, eye = front - .0390, z - .0800
    _ring((x + .0036, y, eye), .0028, r=.0045, out=.0090)
    beam((x + .0036, front - .002, eye), (x + .0036, y + .0070, eye), (.008, .010), (.004, .008), FRAME, bevel=.001)
    part("lever")
    turn8([(.021, .0185), (.021, .026), (.015, .032), (.013, .044), (0, .044)], FRAME)
    ob = kit.prism([(-.0125, -.0070), (-.0070, -.0125), (.0070, -.0125), (.0125, -.0070), (.0125, .0040), (.0070, .0095), (-.0070, .0095), (-.0125, .0040)], .132, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, front - .0480, z)))
    finish(ob, .0018)
    for s in (-1, 1):                                                    # rubber where the fingers go
        ob = kit.prism([(-.0138, -.0076), (-.0076, -.0138), (.0076, -.0138), (.0138, -.0076), (.0138, .0046), (.0076, .0108), (-.0076, .0108), (-.0138, .0046)], .040, GRAPHITE, axis="z", bevel=0)
        ob.data.transform(Matrix.Translation((x, front - .0480, z + s * .040)))
        finish(ob, .0012)
    _ring((x - .0004, y, eye), .0040, r=.0045, out=.0090)
    box((.0042, .010, .011), (x - .0004, y - .003, z - .0690), "steel", bevel=.0006)
    return Vector((x, y, eye))


def _conduit(x, q, foot, y=-.030, ribs=True):
    """A ribbed hose: out of a gland in the floor of the box, round, and into the wall."""
    lathe([(q * 1.55, 0), (q * 1.55, .010), (q * 1.30, .012), (q * 1.30, .022), (q * 1.05, .026), (q * .9, .026)], (x, y, foot + .001), (0, 0, -1), FRAME, seg=8, angle=30)
    a, b, c, d = V(x, y, foot - .020), V(x, y, foot - .072), V(x, y + .045, foot - .066), V(x, .1285, foot - .054)
    way = lambda t: a * (1 - t) ** 3 + b * 3 * t * (1 - t) ** 2 + c * 3 * t * t * (1 - t) + d * t ** 3  # noqa: E731
    n = 26 if ribs else 12
    ob = kit.loft([(way(i / n), *(2 * (q * (1 if not ribs or i % 2 else .86),))) for i in range(n + 1)], "rubber" if ribs else "zinc", seg=10, axis_up=(1, 0, 0))
    ob.data.set_sharp_from_angle(angle=math.radians(80))
    hull([(q * 3.6, q * 3.0, .008, 0), (q * 3.4, q * 2.8, .007, .006)], FRAME, at=(x, .1285, foot - .056), bevel=.001, face="-y")


def wall_box():
    """0.60 x 0.80 x 0.26 at 0.95. A graphite shell under a brow, teal plates, fins at one side, a T handle; hoses go from its floor into the wall."""
    k = KINDS["wall_box"]["opening"]["parts"]
    hx, hy, _ = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    face, t, back, frame = -.126, .014, .1285, -.086
    fr = face + t
    foot, top, z0, z1 = 1.036, 1.712, 1.050, 1.700
    part("body")
    tub((-.283, .283, foot, top), (0, 0, .045, .045), [(.012, back), (0, back - .012), (0, frame + .008), (.006, frame), (.0125, frame), (.0130, back - .014)], GRAPHITE, inner=TEAL_IN, turns=4, bevel=.0025)
    ring = lambda w, y, c, z: [(-w, back, z), (w, back, z), (w, y + c, z), (w - c, y, z), (-w + c, y, z), (-w, y + c, z)]  # noqa: E731
    skin([ring(.292, -.124, .016, 1.703), ring(.297, -.129, .018, 1.708), ring(.297, -.129, .018, 1.722), ring(.268, -.092, .030, 1.747), ring(.260, -.084, .028, 1.749)], GRAPHITE, bevel=.003)
    for x in (-.17, .02):
        hull([(.120, .020, .006, 0), (.112, .014, .005, .004)], FRAME, at=(x, -.1115, 1.7352), bevel=.001)
        moved(drawn() - 1, Matrix.Translation((x, -.1115, 1.7352)) @ Matrix.Rotation(math.radians(33), 4, "X") @ Matrix.Translation((-x, .1115, -1.7352)))
    # One side has a plate, the other fins for the heat.
    panel(outline(.160, .560, .012, .040, .012, .030), .010, (-.288, .022, 1.395), TEAL, "-x", bevel=.003, holes=vents(0, -.200, 4, .010, .050, .012, .026))
    dark((.110, .056), (-.2836, .022, 1.195), "-x")
    studs([(-.062, .245), (.045, .258), (-.062, -.262), (.062, -.250)], (-.293, .022, 1.395), "-x", r=.0052)
    for i in range(7):
        hull([(.560, .0075, .003, 0), (.530, .0045, .0015, .0130)], FIN, bevel=0)
        moved(drawn() - 1, Matrix.Translation((.2830, -.052 + i * .0235, 1.395)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
    # Floor: a block with the hoses.
    hull([(.340, .120, .016, 0), (.360, .140, .020, .010), (.360, .140, .020, .024)], FRAME, at=(-.030, -.010, foot - .020), bevel=.002)
    _conduit(-.140, .0190, foot - .020)
    _conduit(-.062, .0190, foot - .020)
    _conduit(.018, .0125, foot - .020, ribs=False)
    lathe([(.022, 0), (.022, .010), (.015, .012), (.015, .018), (0, .018)], (.092, -.030, foot - .019), (0, 0, -1), FRAME, seg=8, angle=30)      # a blind one
    for x in (-.2755, .2755):
        kit.box((.008, .006, .560), (x, frame - .002, 1.390), "rubber", bevel=0)
    _wall_inside(back - .014)
    for z in (1.190, 1.560):
        block_hinge((hx, hy, z), "door", w=.028, h=.034, reach=.018)

    part("door", g(*k[0]["hinge"]))
    x0, x1 = -.2705, .2730
    leaf((x0, x1, z0, z1), (.012, .012, .046, .046), fr, .0215, inner=TEAL_IN, hollow=.009)
    a, b, c, d, m = x0 + .006, x1 - .006, z0 + .006, z1 - .006, .150
    # The big plate stands back for the handle; two small ones above and below that.
    big = [(a + .040, c), (.098, c), (.120, c + .022), (.120, 1.216), (m - .008, 1.244), (m - .008, 1.456), (.092, 1.506), (.092, d - .012), (.080, d), (a + .012, d), (a, d - .012), (a, c + .040)]
    mx, mz = (a + .142) / 2, (c + d) / 2
    panel([(u - mx, v - mz) for u, v in big], t, (mx, face + t / 2, mz), TEAL, bevel=.004, holes=[[(p - mx, q - mz) for p, q in vents(-.150 + i * .032, 1.122, 1, .013, .060, .018)[0]] for i in range(5)])
    dark((.18, .072), (-.085, fr - .0008, 1.122))
    u0, u1, v0 = .100, b, 1.512
    panel(outline(u1 - u0, d - v0, .012, .040, .012, .030), t, ((u0 + u1) / 2, face + t / 2, (v0 + d) / 2), TEAL, bevel=.0035)
    u0, v1 = .128, 1.196
    bashed(outline(u1 - u0, v1 - c, .026, .012, .040, .012), t, ((u0 + u1) / 2, face + t / 2, (c + v1) / 2), OTHER, ((.02, .03, .07, .005),), bevel=.0035)
    studs([(a + .024, d - .026), (.070, d - .026), (a + .024, 1.375), (.098, 1.090), (a + .030, 1.106), (.120, d - .060), (b - .018, 1.540), (b - .018, 1.170), (.150, 1.082)], (0, face, 0), r=.0058)
    hull([(.100, .050, .010, 0), (.092, .042, .008, .006), (.080, .030, .006, .0045)], FRAME, at=(.186, face, 1.612), bevel=.0012, face="-y")       # three lamps, long dead
    for u in (-.024, 0, .024):
        kit.box((.016, .003, .018), (.186 + u, face - .0050, 1.612), "glassy", bevel=0)
    eye = _tee(lx, lz, fr)
    part("door")
    y = fr + .0125
    for z in (1.18, 1.54):
        hull([(.420, .036, .010, 0), (.408, .024, .007, .007)], TEAL_IN, bevel=.0012, face="-y")
        moved(drawn() - 1, Matrix.Translation((0, y, z)) @ Matrix.Rotation(math.pi, 4, "Z"))
    box((.040, .009, .050), (lx, y + .0060, lz), FRAME, bevel=.0015)      # the bolt that the handle turns
    box((.030, .005, .020), (lx + .022, y + .0090, lz), "steel", bevel=.001)
    up = (.020, 0, 1)
    decal(TEAL_IN, marks.band(), (-.03, fr + .0125, 1.36), (0, 1, 0), up, (.23, .24), "#625D4C", .15)
    decal(TEAL_IN, circuit(), (-.03, fr + .0125, 1.36), (0, 1, 0), up, (.205, .215), "#201F1B", .3)
    # The years.
    decal(TEAL, marks.bolt(), (-.085, face, 1.455), N, UP, (.150, .150), "#686A62", .42)
    decal(OTHER, marks.hazard(256, 128, 40), (.198, face, 1.072), N, UP, (.150, .026), "#161616", .5)
    decal(TEAL, register(31), (-.172, face, 1.628), N, UP, (.105, .033), "#5C5F59", .5)
    decal(TEAL, streaks(5, 46), (-.09, face, 1.57), N, UP, (.36, .26), GRIME, .1)
    decal(TEAL, streaks(11, 26), (-.085, face, 1.074), N, UP, (.18, .05), GRIME, .1)
    decal(TEAL, smudge(6), (.120, face, 1.33), N, UP, (.16, .30), GRIME, .3)
    decal(TEAL, scratches(9, 16, -.8), (-.02, face, 1.290), N, UP, (.26, .26), "#6E7070", .1)
    decal(TEAL, streaks(14, 34), (-.293, .022, 1.56), (-1, 0, 0), UP, (.16, .24), GRIME, .1)
    seal(eye + V(-.002, -.001, .001), "lever", turn=6)


def circuit():
    """A circuit diagram, faded."""
    r = random.Random(4)
    im = Image.new("L", (320, 336), 0)
    d = ImageDraw.Draw(im)
    for x in range(30, 306, 26):
        d.line([(x, 24), (x, 310)], fill=200, width=2)
        for _ in range(3):
            y = r.randrange(40, 280)
            d.rectangle([x - 7, y, x + 7, y + 18], fill=0, outline=230, width=2)
    for y in (24, 120, 310):
        d.line([(20, y), (300, y)], fill=200, width=3)
    return im


def _wall_inside(y):
    """Breakers on two rails, contactors, terminals and the looms between them. All of it stays behind y = .080: what is found lies in front of that."""
    r = random.Random(8)
    cols = ("w_black", "w_black", "w_grey", "w_brown", "w_blue")
    box((.474, y + .084, .010), (0, (y - .084) / 2, 1.0450), TEAL_IN, bevel=.001)    # its floor, level with what lies in it
    for i in range(6):
        kit.box((.44, .009, .0008), (0, -.055 + i * .026, 1.0502), "rubber", bevel=0)
    panel(outline(.500, .600, .03, .03, .03, .03), .003, (0, y - .0015, 1.372), "zinc", bevel=.001)
    y -= .003
    for z in (1.560, 1.370, 1.170):
        box((.440, .0040, .024), (-.006, y - .002, z), "steel", bevel=0)
    for i in range(13):                                                  # a row of breakers
        if i != 9:
            _module(-.174 + i * .0275, y - .003, 1.560, .0265, .082, .0255, on=i not in (3, 8))
    for i, w in ((0, .060), (1, .060), (2, .060)):                       # contactors, a relay with a dead window
        x = -.160 + i * .068
        _module(x, y - .003, 1.370, w, .080, .0255, material=BLACK)
        kit.box((w * .5, .002, .016), (x, y - .0290, 1.370), UNIT, bevel=0)
    _module(.090, y - .003, 1.370, .092, .080, .0255)
    kit.box((.060, .002, .022), (.090, y - .0290, 1.372), "glassy", bevel=0)
    for i in range(22):                                                  # terminals
        x = -.186 + i * .0170
        kit.box((.0156, .0170, .046), (x, y - .0125, 1.170), UNIT if i % 7 else BLACK, bevel=0)
        for s in (-1, 1):
            _screw(x, y - .0214, 1.170 + s * .013, .0044)
    # Every wire leaves its screw straight and bends the same way into the loom beside it.
    deep = y - .010
    for i in range(13):
        if i == 9:
            continue
        x = -.174 + i * .0275
        lead((x, y - .020, 1.522), (x - .052, deep + .001, 1.459 + r.uniform(-.003, .003)), (0, -.002, -.040), (-.040, 0, -.002), .0023, r.choice(cols), n=7, seg=5)
        if i % 3 != 1:
            lead((x, y - .020, 1.598), (x + .048, deep + .002, 1.650 + r.uniform(-.002, .002)), (0, -.002, .034), (.034, 0, .002), .0023, r.choice(cols), n=7, seg=5)
    for x in (-.178, -.160, -.142, -.110, -.092, -.074, -.042, -.024, -.006, .062, .090, .118):
        lead((x, y - .020, 1.408), (x - .046, deep + .001, 1.450), (0, -.002, .030), (-.034, 0, .003), .0023, r.choice(cols), n=7, seg=5)
        if x < .1:
            lead((x, y - .020, 1.332), (x - .050, deep + .002, 1.270), (0, -.002, -.040), (-.038, 0, -.003), .0021, r.choice(cols), n=7, seg=5)
    for i in range(22):
        x = -.186 + i * .0170
        if i % 5 != 3:
            lead((x, y - .018, 1.191), (x - .046, deep + .002, 1.262), (0, -.002, .040), (-.038, 0, .004), .0020, r.choice(cols), n=7, seg=5)
        if i % 4 != 2:                                                   # down and out through the floor
            to = -.140 + .078 * (i // 8) + (i % 8) * .0050
            lead((x, y - .018, 1.149), (to, deep + .002, 1.054), (0, -.002, -.045), (0, 0, -.050), .0021, r.choice(cols), n=7, seg=5)
    q, p = .0085, deep + .002                                            # the looms they all run into
    for path in ([(-.233, p, 1.054), (-.233, p, 1.60), (-.229, p, 1.632), (-.214, p, 1.647), (-.190, p, 1.651), (.190, p, 1.651)],
                 [(-.233, p, 1.395), (-.230, p, 1.428), (-.217, p, 1.446), (-.190, p, 1.453), (.150, p, 1.453)],
                 [(-.233, p, 1.215), (-.230, p, 1.244), (-.217, p, 1.260), (-.190, p, 1.266), (.140, p, 1.266)]):
        wire(path, q, "w_black", res=3, seg=8)
    for x, z in ((-.16, 1.453), (-.05, 1.453), (.07, 1.453), (-.13, 1.651), (.05, 1.651), (-.10, 1.266), (.06, 1.266)):       # what ties them
        kit.box((.0050, .0186, .0186), (x, p, z), "w_grey", bevel=0)
    for z in (1.11, 1.33, 1.52):
        kit.box((.0186, .0186, .0050), (-.233, p, z), "w_grey", bevel=0)
    for i, x in enumerate((.212, .226, .240)):                           # bars of copper up the other side
        kit.box((.0095, .004, .460), (x, y - .012 - i * .0035, 1.400), "copper", bevel=0)
    for z in (1.19, 1.40, 1.61):
        box((.052, .018, .018), (.226, y - .009, z), BLACK, bevel=.0015)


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


def _duct(p, q, y, w=.034, d=.045, pitch=.036):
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
                _leaf((c[0] + t * L, y - d * .46, c[2] + s * (w / 2 + .0004)), (.0090, d * .60), (0, 0, s), "slot")
            else:
                _leaf((c[0] + s * (w / 2 + .0004), y - d * .46, c[2] + t * L), (.0090, d * .60), (s, 0, 0), "slot")


def _rail(x0, x1, y, z):
    """A hat rail with its holes."""
    box((x1 - x0, .0012, .027), ((x0 + x1) / 2, y - .006, z), "zinc", bevel=0)
    for s in (-1, 1):
        box((x1 - x0, .0055, .0012), ((x0 + x1) / 2, y - .0088, z + s * .0135), "zinc", bevel=0)
        box((x1 - x0, .0012, .005), ((x0 + x1) / 2, y - .0112, z + s * .0155), "zinc", bevel=0)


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


def _corners(h, c, d=0.0):
    """An upright triangle with its corners cut off by c, its middle at half its height. d: how far in from its edge."""
    w = h * 1.13
    p = [V(0, h / 2, 0), V(-w / 2, -h / 2, 0), V(w / 2, -h / 2, 0)]
    m = V(0, -h / 6, 0)
    p = [m + (q - m) * (1 - d / (h / 3)) for q in p]
    out = []
    for i, q in enumerate(p):
        for e in (p[i - 1], p[(i + 1) % 3]):
            v = q + (e - q).normalized() * c
            out.append((v.x, v.y))
    return out


def _throw(x, z, front, reach):
    """A deep tray in the door and over it a long lever on an eight-sided hub; it lies on a staple that the seal goes through. z: the pivot."""
    part("door")
    mid = z - .048
    cup([(.104, .264, .024, 0), (.104, .264, .024, .013), (.082, .242, .018, .015), (.074, .230, .016, -.010)], GRAPHITE, at=(x, front, mid))
    for s in (-1, 1):
        for q in (-.121, .121):
            stud((x + s * .037, front - .0146, mid + q), N, .0040, stains=None)
    lathe([(.034, -.009), (.034, .022), (.029, .027), (0, .027)], (x, front, z), N, FRAME, seg=8, angle=30)
    y, eye = front - .0400, z - reach - .0115
    _ring((x + .0040, y, eye), .0030)
    beam((x + .0040, front - .008, eye - .004), (x + .0040, y + .0085, eye - .002), (.008, .014), (.004, .012), FRAME, bevel=.001)
    part("lever")
    lathe([(.026, .0275), (.026, .042), (.021, .047), (0, .047)], (x, front, z), N, FRAME, seg=8, angle=30)
    lathe([(.010, .047), (.010, .0495), (0, .0495)], (x, front, z), N, "steel", seg=6, angle=30)
    beam((x, front - .035, z - .012), (x, front - .044, z - .046), (.034, .013), (.027, .015), "steel", up=N, bevel=.0025)
    ob = kit.prism([(-.0135, -.0060), (-.0085, -.0110), (.0085, -.0110), (.0135, -.0060), (.0135, .0050), (.0085, .0100), (-.0085, .0100), (-.0135, .0050)], reach - .040, "steel", axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, front - .0450, z - .040 - (reach - .040) / 2)))
    finish(ob, .0018)
    ob = kit.prism([(-.0150, -.0068), (-.0092, -.0124), (.0092, -.0124), (.0150, -.0068), (.0150, .0058), (.0092, .0114), (-.0092, .0114), (-.0150, .0058)], .078, GRAPHITE, axis="z", bevel=0)
    ob.data.transform(Matrix.Translation((x, front - .0450, z - reach + .055)))
    finish(ob, .0012)
    for q in range(4):
        kit.box((.0186, .0012, .0035), (x, front - .0578, z - reach + .034 + q * .014), "slot", bevel=0)
    _ring((x - .0002, y, eye), .0042)
    box((.0044, .012, .012), (x - .0002, y - .003, z - reach + .0015), "steel", bevel=.0006)
    return Vector((x, y, eye))


def switch_cabinet():
    """0.80 x 1.80 x 0.50. A heavy power cabinet: a plinth, one broad door in concrete grey plates, a bank of cooling fins at its side, a cooler on its roof."""
    S.seed += 2                                                          # with its own number a broad pale smear lies across the door
    k = KINDS["switch_cabinet"]["opening"]["parts"]
    hx, hy, _ = g(*k[0]["hinge"])
    lx, ly, lz = g(*k[1]["hinge"])
    face, t, back, frame = -.248, .018, .247, -.202
    fr = face + t
    foot, top, z0, z1 = .100, 1.708, .122, 1.690

    part("body")
    tub((-.362, .362, foot, top), (.030, .110, 0, 0), [(.006, back), (0, back - .006), (0, frame + .010), (.007, frame), (.0125, frame), (.0130, back - .012)], GRAPHITE, inner=CAB_IN, turns=4, bevel=.0025)
    ob = hull([(.760, .440, .040, 0), (.784, .464, .044, .016), (.784, .464, .044, .082), (.752, .432, .038, foot + .001)], FRAME, at=(0, .012, 0), bevel=0)
    cut(ob, *[kit.box((.150, .60, .050), (x, 0, .046), FRAME, bevel=0) for x in (-.19, .19)], bevel=.003)      # for the fork of a truck
    for x in (-.330, 0, .330):
        stud((x, -.220, .050), N, .0085)
    # On the roof a cooler, not in the middle.
    ring = lambda x0, x1, y, c, z: [(x0, .236, z), (x1, .236, z), (x1, y + c, z), (x1 - c, y, z), (x0 + c, y, z), (x0, y + c, z)]  # noqa: E731
    skin([ring(-.330, .215, -.168, .030, 1.704), ring(-.330, .215, -.168, .030, 1.742), ring(-.300, .185, -.116, .026, 1.792), ring(-.292, .177, -.106, .024, 1.796)], FRAME, bevel=.004)
    n = drawn()
    panel(outline(.440, .056, .010, .018, .010, .010), .008, (0, -.004, 0), CONCRETE, bevel=.0025, holes=vents(.075, 0, 8, .013, .034, .010, .028))
    dark((.240, .040), (.078, -.0008, 0))
    studs([(-.200, 0), (.205, -.012)], (0, -.008, 0), r=.0050, stains=None)
    moved(n, Matrix.Translation((-.0575, -.1420, 1.7670)) @ Matrix.Rotation(math.radians(-46), 4, "X"))
    # The right side: a bank of fins between two plates. The left side: plates.
    for i in range(12):
        hull([(.880, .0095, .004, 0), (.835, .0060, .002, .0300)], FIN, bevel=0)
        moved(drawn() - 1, Matrix.Translation((.3625, -.158 + i * .0320, .960)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
    dark((.375, .860), (.3622, .018, .960), "+x")
    for q, h, o in ((1.500, .170, (.012, .012, .012, .040)), (.315, .370, (.040, .012, .012, .012))):
        panel(outline(.400, h, *o), .014, (.369, .020, q), CONCRETE, "+x", bevel=.0035)
        studs([(-.176, h / 2 - .028), (.176, h / 2 - .028), (-.140, -h / 2 + .028), (.176, -h / 2 + .028)], (.376, .020, q), "+x")
    for q, h, o in ((1.260, .740, (.080, .012, .012, .012)), (.505, .740, (.012, .012, .060, .012))):
        ob = panel(outline(.400, h, *o), .014, (-.369, .020, q), CONCRETE, "-x", bevel=.0035, holes=vents(0, .24 if q > 1 else -.22, 7, .014, .080, .022, .038))
        dark((.300, .092), (-.3628, .020, q + (.24 if q > 1 else -.22)), "-x")
        studs([(-.176, h / 2 - .100), (.176, h / 2 - .030), (-.176, -h / 2 + .030), (.130, -h / 2 + .030)], (-.376, .020, q), "-x")
    # Cables leave low at the side: three glands, one blind, one with a cable that was cut.
    for y_, q, way in ((-.080, .015, None), (.000, .021, [(.4000, .000, .272), (.4000, .001, .235), (.3950, .004, .200)]), (.085, .021, None)):
        hull([(q * 3.2, q * 3.2, q * .8, 0), (q * 3.0, q * 3.0, q * .7, .005)], FRAME, bevel=.001)
        moved(drawn() - 1, Matrix.Translation((.3755, y_, .285)) @ Matrix.Rotation(math.pi / 2, 4, "Y"))
        lathe([(q * 1.1, 0), (q * 1.1, .008), (q * .85, .012), (q * .85, .016), (0, .016)], (.3800, y_, .285), (1, 0, 0), BLACK, seg=8, angle=30)
        if way:
            wire([(.3900, y_, .285), (.3975, y_, .283), *way], .0095, "w_black", res=2, seg=8)
    for x in (-.3545, .3545):
        kit.box((.009, .006, 1.420), (x, frame - .003, .850), "rubber", bevel=0)
    _cabinet_inside(back, S.rng)
    for z in (.300, .900, 1.500):
        block_hinge((hx, hy, z), "door", w=.032, h=.042, reach=.018)

    part("door", g(*k[0]["hinge"]))
    x0, x1 = -.3490, .3520
    a, b, mx = x0 + .006, x1 - .006, (x0 + x1) / 2
    leaf((x0, x1, z0, z1), (.022, .102, .022, .022), fr, .0245, inner=CAB_IN, rim=.024, hollow=.011, holes=[(lx, lz - .048, .080, .238, .0125)])
    P = lambda pts, cz, m=CONCRETE, **kw: panel([(u - mx, v - cz) for u, v in pts], t, (mx, face + t / 2, cz), m, **{**dict(bevel=.005), **kw})  # noqa: E731
    # Low: a heavy plate with two groups of slots. Above it the big one with a bay for the lever. On top a plate and a dark field for the dials.
    c0, c1, m0, m1, h0, h1 = z0 + .006, .420, .430, 1.292, 1.302, z1 - .006
    P([(a + .018, c0), (b - .018, c0), (b, c0 + .018), (b, c1 - .070), (b - .070, c1), (a + .018, c1), (a, c1 - .018), (a, c0 + .018)], (c0 + c1) / 2,
      holes=[[(u, v) for u, v in q] for w in (-.150, .130) for q in vents(w, -.010, 6, .017, .130, .036, .038)])
    for w in (-.150, .130):
        dark((.250, .142), (mx + w, fr - .0008, (c0 + c1) / 2 - .010))
    q0, q1, m = lz - .048 - .150, lz - .048 + .150, .218
    P([(a + .018, m0), (b - .082, m0), (b, m0 + .082), (b, q0 - .060), (b - .060, q0), (m + .022, q0), (m, q0 + .022), (m, q1 - .022), (m + .022, q1), (b - .060, q1), (b, q1 + .060), (b, m1 - .018), (b - .018, m1), (a + .018, m1), (a, m1 - .018), (a, m0 + .018)], (m0 + m1) / 2)
    e = -.020
    P([(a + .018, h0), (e - .018, h0), (e, h0 + .018), (e, h1 - .070), (e - .070, h1), (a + .018, h1), (a, h1 - .018), (a, h0 + .018)], (h0 + h1) / 2, OTHER)
    r0 = e + .012
    P([(r0 + .018, h0), (b - .018, h0), (b, h0 + .018), (b, 1.400), (b - .040, 1.440), (r0 + .018, 1.440), (r0, 1.422), (r0, h0 + .018)], (h0 + 1.440) / 2)
    y = face
    studs([(a + .028, c0 + .030), (b - .028, c0 + .034), (a + .028, c1 - .030), (b - .100, c1 - .026), (a + .028, m0 + .032), (a + .028, m1 - .032), (b - .028, m1 - .032), (.180, m0 + .032), (a + .028, .860), (b - .030, .760),
           (a + .028, h1 - .030), (a + .028, h0 + .030), (e - .028, h0 + .030), (r0 + .028, h0 + .030), (b - .028, h0 + .030)], (0, face, 0), r=.0070)
    # The dials: a meter gone blind, three dead lamps, a selector.
    hull([(.310, .170, .020, 0), (.310, .170, .020, .009), (.296, .156, .016, .011), (.290, .150, .015, .006)], GRAPHITE, at=(.152, fr, 1.538), bevel=.0018, face="-y")
    hull([(.116, .086, .010, 0), (.110, .080, .008, .010), (.098, .068, .006, .010), (.096, .066, .006, .007)], BLACK, at=(.076, fr - .005, 1.556), bevel=.0012, face="-y")
    kit.box((.094, .002, .064), (.076, fr - .0125, 1.556), "glassy", bevel=0)
    for i in range(3):
        hull([(.030, .030, .008, 0), (.026, .026, .007, .006)], FRAME, at=(.170 + i * .040, fr - .005, 1.580), bevel=.001, face="-y")
        hull([(.019, .019, .005, 0), (.015, .015, .004, .004)], "glassy", at=(.170 + i * .040, fr - .0108, 1.580), bevel=.0008, face="-y")
    lathe([(.022, 0), (.022, .008), (.018, .012), (0, .012)], (.215, fr - .005, 1.512), N, FRAME, seg=8, angle=30)
    box((.010, .016, .036), (.215, fr - .024, 1.512), "steel", rot=(0, 40, 0), bevel=.002)
    for i in range(3):
        kit.box((.082 - .022 * i, .0012, .005), (.066 - .011 * i, fr - .0065, 1.500 - i * .011), "slot", bevel=0)
    # The warning: a plate of its own, dull, with a black flash.
    s, h = V(-.110, face - .0010, 1.105), .205
    ob = kit.prism(_corners(h, .020), .0030, SIGN, axis="y", bevel=0)
    ob.data.transform(Matrix.Translation(s))
    finish(ob, .0008, seg=1)
    m4 = Matrix.Translation(s + V(0, -.0019, 0))
    _flat(_corners(h, .018, .0060), m4, INK, hole=_corners(h, .013, .0200))
    _flat([(x * .00068, z * .00068 - .022) for x, z in ((9, 62), (-31, -10), (-5, -10), (-17, -66), (31, 13), (4, 13), (24, 62))], m4, INK)
    eye = _throw(lx, lz, fr, .150)
    part("door")
    # Its inside: two bars that lock above and below, stiffeners, a pocket with the plans.
    y = fr + .0135
    for z, w in ((.350, .60), (1.000, .52), (1.420, .60)):
        hull([(w, .050, .013, 0), (w - .018, .032, .009, .010)], CAB_IN, bevel=.0015, face="-y")
        moved(drawn() - 1, Matrix.Translation((-.030, y, z)) @ Matrix.Rotation(math.pi, 4, "Z"))
    for p, q in ((lz + .045, 1.655), (.160, lz - .045)):
        box((.018, .006, q - p), (.300, y + .0140, (p + q) / 2), "zinc", bevel=.0008)
    hull([(.060, .120, .012, 0), (.052, .112, .010, .020)], FRAME, bevel=.0015, face="-y")
    moved(drawn() - 1, Matrix.Translation((.292, y, lz)) @ Matrix.Rotation(math.pi, 4, "Z"))
    for z in (.300, .700, 1.320, 1.600):
        box((.034, .018, .020), (.300, y + .0085, z), BLACK, bevel=0)
    box((.210, .004, .270), (-.080, y + .0100, .690), "drawing", rot=(0, 2.5, 0), bevel=0)
    decal("drawing", circuit(), (-.080, y + .0120, .700), (0, 1, 0), UP, (.18, .22), "#24221C", .1)
    panel(outline(.340, .200, .060, .020, .020, .020), .005, (-.060, y + .0265, .620), CAB_IN, "+y", bevel=.0015)
    for u in (-.225, .105):
        box((.008, .026, .180), (u, y + .0125, .610), CAB_IN, bevel=0)
    box((.330, .026, .008), (-.060, y + .0125, .524), CAB_IN, bevel=0)
    # The years.
    decal(CONCRETE, register(17), (-.245, face, .480), N, UP, (.150, .047), "#1D1E1C", .5)
    decal(CONCRETE, chevrons(3), (.060, face, .478), N, UP, (.150, .044), "#1D1E1C", .6)
    decal(OTHER, marks.hazard(512, 64, 40), (-.182, face, 1.336), N, UP, (.240, .030), "#141413", .5)
    decal(CONCRETE, streaks(3, 60), (-.060, face, 1.120), N, UP, (.54, .34), GRIME, .1)
    decal(CONCRETE, streaks(13, 36), (-.110, face, .905), N, UP, (.24, .22), GRIME, .1)
    decal(CONCRETE, streaks(15, 50), (0, face, .300), N, UP, (.64, .23), GRIME, .15)
    decal(OTHER, streaks(6, 30), (-.182, face, 1.590), N, UP, (.30, .18), GRIME, .1)
    decal(CONCRETE, smudge(4), (.200, face, .980), N, UP, (.16, .40), GRIME, .3)
    decal(CONCRETE, scratches(21, 16, -.4), (.020, face, .800), N, UP, (.40, .34), "#33342F", .1)
    decal(CONCRETE, scuffs(9, 22), (0, face, .175), N, UP, (.62, .11), GRIME, .2)
    for sx in (-1, 1):
        decal(CONCRETE, streaks(24 + sx, 50), (sx * .376, .020, 1.42), (sx, 0, 0), UP, (.38, .34), GRIME, .1)
        decal(CONCRETE, streaks(34 + sx, 50), (sx * .376, .020, .400), (sx, 0, 0), UP, (.38, .20), GRIME, .1)
    seal(eye + V(-.001, -.001, .001), "lever", turn=5)


def _cabinet_inside(back, r):
    """A plate full of switchgear behind a shelf. Nothing between the shelf and 0.80 m above it comes further out than y = .16."""
    y = .222
    panel(outline(.690, 1.565, .020, .100, .010, .010), .003, (0, y + .0015, .9035), GEAR, bevel=0)
    for x in (-.335, .335):
        for z in (.19, .95, 1.560):
            _nut((x, y, z), .006)
            rod((x, y + .003, z), (x, back, z), .006, "zinc", seg=6)
    box((.686, .332, .012), (0, -.016, .644), "zinc", bevel=.0015)        # the shelf: ribbed plate on two rails
    hull([(.686, .034, .006, 0), (.680, .028, .005, .008)], FRAME, at=(0, -.182, .636), bevel=.0015, face="-y")
    for i in range(6):
        kit.box((.60, .011, .0008), (0, -.140 + i * .052, .6502), "rubber", bevel=0)
    for s in (-1, 1):
        box((.012, .34, .034), (s * .342, -.010, .622), FRAME, bevel=.001)
    for x in (-.305, .305):
        _duct((x, .70), (x, 1.660 if x < 0 else 1.590), y, w=.036)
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
        rod((x, y - .052, 1.572), (x, y - .052, 1.628), .019, DUCT, seg=14, bevel=.002)
        for s in (-1, 1):
            box((.030, .034, .012), (x, y - .046, 1.600 + s * .036), "copper", bevel=.001)
            _nut((x, y - .034, 1.600 + s * .054), .006)
    box((.115, .055, .115), (.205, y - .028, 1.600), DUCT, bevel=.002)
    for i in range(6):
        box((.095, .001, .005), (.205, y - .0560, 1.565 + i * .014), "slot", bevel=0)
    floor = .1015
    box((.66, .385, .003), (0, -.004, floor + .009), "zinc", bevel=.0008)
    for x in (-.24, -.16, -.08):
        _gland((x, .165, floor + .010), (0, 0, 1), .021, [(x, .165, .24), (x, .168, .40), (x - .010, .185, .55), (x - .02, .196, .66), (x - .02, .196, .70)], "w_black" if x != -.16 else "w_grey")
    for i in range(9):                                                   # the core of the transformer, then its coils
        box((.150, .0085, .150), (.250, .055 + i * .0105, floor + .087), "iron", bevel=0)
    for x in (.200, .300):
        rod((x, .098, floor + .034), (x, .098, floor + .140), .042, "copper", seg=20, bevel=.004)
    for sx in (-1, 1):
        box((.020, .16, .004), (.250 + sx * .060, .098, floor + .013), "zinc", bevel=.0008)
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
        if i % 5 in (0, 3) and i not in (11, 24):
            x = -.262 + i * .0148
            wire([(x, y - .046, .866), (x + r.uniform(-.003, .003), y - .046, .885), (x + r.uniform(-.006, .006), y - .036, .915), (x, y - .022, .948)], .0018, r.choice(cols), res=1)
    for pts, q, m in (([(.245, y - .030, 1.225), (.268, .176, 1.215), (.282, .168, 1.13), (.290, .166, 1.02), (.300, .150, .93), (.316, .120, .88)], .0024, "w_grey"),
                      ([(.252, y - .030, 1.225), (.290, .172, 1.235), (.318, .150, 1.17), (.326, .130, 1.06), (.322, .118, .985)], .0024, "w_brown"),
                      ([(-.250, y - .030, 1.485), (-.290, .165, 1.50), (-.330, .120, 1.40), (-.338, .090, 1.20), (-.334, .075, 1.03), (-.326, .060, .92)], .0032, "w_black"),
                      ([(-.262, y - .030, 1.485), (-.300, .160, 1.47), (-.322, .140, 1.36), (-.318, .125, 1.25)], .0022, "w_blue"),
                      ([(.090, .10, 1.692), (.085, .09, 1.64), (.12, .07, 1.575), (.17, .07, 1.560), (.205, .08, 1.60), (.215, .09, 1.692)], .0036, "w_black"),
                      ([(.200, .098, floor + .135), (.200, .11, .32), (.215, .15, .45), (.24, .185, .58), (.25, .195, .70)], .0032, "w_brown"),
                      ([(.300, .098, floor + .135), (.300, .11, .33), (.296, .15, .46), (.293, .185, .58), (.29, .195, .70)], .0032, "w_earth")):
        wire(pts, q, m, res=3, seg=5)
        a, b = Vector(pts[-1]), Vector(pts[-2])
        if a.y < .13:                                                    # a bare end
            rod(a, a + (a - b).normalized() * .012, q * .45, "copper", seg=5)


SHOTS = {}
