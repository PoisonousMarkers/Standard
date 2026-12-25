"""Small steelwork fixed to the faces of the castings. Local +Z is out of the wall."""
from kit import at_random


def face(m, axis, u, y, plane, side):
    if axis == "x": m.push(u, y, plane, 0 if side > 0 else 180)
    else: m.push(plane, y, u, side * 90)


def plate(m, x, y, w, h, back, front, mat="steel", cut=.045):
    a, b = w / 2, h / 2
    m.prism([(x - a, y - b + cut), (x - a + cut, y - b), (x + a - cut, y - b),
             (x + a, y - b + cut), (x + a, y + b - cut), (x + a - cut, y + b),
             (x - a + cut, y + b), (x - a, y + b - cut)], "z", back, front, mat, near=True)


def strip(m, x, y, w, h, back, front, mat="steel"):
    m.box((x - w / 2, y - h / 2, back), (x + w / 2, y + h / 2, front), 0, mat, skip="n", near=True)


def tie(m, x, y, z=0):
    """A cast-in ferrule with the form tie sheared off inside it."""
    ring = [(-.04, -.058), (.04, -.058), (.068, 0), (.04, .058), (-.04, .058), (-.068, 0)]
    for r, d, mat in ((1, .006, "steel"), (.68, .009, "seal")):
        m.face([(x + a*r, y + b*r, z + d) for a, b in ring], (0, 0, 1), mat, near=True)


def ties(m, length, h, depth):
    if length < .62 or h < .4: return
    for side in (-1, 1):
        m.push(0, 0, depth * side, 0 if side > 0 else 180)
        for x in (-.29 * length, .29 * length):
            tie(m, x, h * .54)
            if h > 1.6: tie(m, x, h * .79)
        if h > .75 and length > 1.1:
            # Recessed waist between the foot and cap, bridged by two lifting straps.
            for x in (-length/2 + .16, length/2 - .16):
                plate(m, x, (h + .06)/2, .14, h - .31, -.014, .045, cut=.032)
                for y in (.39, h - .31):
                    strip(m, x, y, .075, .075, .044, .066, "seal")
        m.pop()


def vent(m, x, y):
    """Louvres under a deep rain hood. A dark gasket shows around the bolted bezel."""
    plate(m, x, y, 1.18, .82, -.025, .035, "seal", .12)
    plate(m, x, y, 1.12, .76, .03, .078, cut=.1)
    strip(m, x, y, .91, .53, .07, .085, "seal")
    for j in range(5):
        h = y + (j - 2) * .10
        m.prism([(.08, h + .047), (.133, h - .017), (.133, h - .045), (.08, h + .018)],
                "x", x - .445, x + .445, "steel", near=True)
    strip(m, x, y + .32, 1.01, .036, .07, .148)
    for s in (-1, 1):
        for j in (-1, 1): strip(m, x + s*.50, y + j*.21, .046, .046, .073, .096, "seal")


def cable_drop(m, x, top):
    """Two risers come out of the casting and turn into a connection box."""
    plate(m, x, 1.47, .55, .77, -.03, .086, "seal", .09)
    plate(m, x, 1.47, .49, .70, .08, .124, cut=.065)
    for y in (1.28, 1.66): strip(m, x - .23, y, .058, .11, .06, .143)
    strip(m, x + .18, 1.47, .05, .17, .12, .145, "seal")
    for s in (-1, 1):
        u = x + s*.077
        m.tube([(u, .21, -.06), (u, .24, .05), (u, .31, .074), (u, top - .17, .074),
                (u, top - .09, .05), (u, top - .05, -.06)], .043 if s > 0 else .031, 6, "steel", True)
    for y in (.5, 1, 1.96, top - .31):
        strip(m, x, y, .31, .054, -.01, .129, "seal")


def shelter(m, lo, hi):
    axis = "x" if hi[0]-lo[0] >= hi[2]-lo[2] else "z"
    a = 0 if axis == "x" else 2
    h, l = hi[1]-lo[1], hi[a]-lo[a]
    if h < 2.65 or l < 3.5: return
    for side, p in ((1, hi), (-1, lo)):
        face(m, axis, (lo[a]+hi[a])/2, lo[1], p[2-a], side)
        cable_drop(m, -.28*l, h)
        vent(m, .23*l, h - .78)
        for x in (-l/2+.23, l/2-.23):
            plate(m, x, h/2, .23, h-.15, -.04, .067, cut=.075)
            for y in (.34, h-.34): tie(m, x, y, .067)
        m.pop()


def services(m, axis, at, t, a, b, y, top, holes):
    """Use whole runs of concrete only. Keep clear of jambs, even below high openings."""
    h = top - y
    if h < 2.9 or b - a < 4: return
    start = a
    for stop, end in sorted((q[0], q[1]) for q in holes) + [(b, b)]:
        length = stop - start
        if length >= 3.6:
            for side in (-1, 1):
                g = at_random(at, start, y, side)
                n = max(1, round(length / 12))
                for i in range(n):
                    u = start + length * (i + g.uniform(.3, .7)) / n
                    face(m, axis, u, y, at + side*t/2, side)
                    if g.random() < .48: vent(m, 0, min(h - .65, 2.76))
                    else: cable_drop(m, 0, min(h, 3.4))
                    m.pop()
        start = max(start, end)
