"""Things with a door that stand or hang at a wall: the crew's suit locker, the switch cabinet, the breaker box and the first aid station."""
import marks
from box import *
from tech import *
from PIL import ImageFilter

SUIT = armour("suit", "#343A3D", dirt=.75, fade=.25)
OTHER = armour("other_plate", "#45433C", rust=.4, dirt=.9, fade=.2)         # a plate that came from something else
#MATS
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
