"""The west crossover, pulpits and hydraulic supply at Rolling Mill, in site-local metres.

All switches and their lit indicators are drawn by the game. Their base positions are the
centres of the floor lines just in front of the housings, looking towards -Z.
"""
import math

import numpy as np
from dress import look
from kit import PLAIN, unit

HIGH = 4.8
BOOTH = 3.5
PLAIN["mill_lacquer"] = dict(color=(.21, .31, .225), rough=.48)
# Keep the ledges over the service line wide enough for two-way travel.
WEST, EAST = -26, -19.6


def layout(s, ground):
    # Three entrances to the pulpit. The eastern one is a short return from the side yard.
    for x in (-8.9, 8.9):
        for a, b in ((-19.7, -18.55), (-15.55, -14.5)):
            s.box("mill_partition", "thin", x - .1, x + .1, a, b, BOOTH, 6.9)
        s.box("mill_partition", "thin", x - .1, x + .1, -18.55, -15.55, 6.2, 6.9)
    s.box("mill_partition", "thin", -8.8, -8.1, -14.7, -14.5, BOOTH, 6.9)
    s.box("mill_partition", "thin", -5.1, 8.8, -14.7, -14.5, BOOTH, 4.38)
    s.box("mill_partition", "thin", -8.1, 8.8, -14.7, -14.5, 6.2, 6.9)
    for x in (-5, -1.6, 1.8, 5.2, 8.7):
        s.at("mill_mullion", "thin", x, -14.6, .17, .27, 1.82, 4.38)
    s.box("mill_partition", "roof", -9.35, 9.35, -19.7, -14.18, 6.9, 7.24)
    s.at("mill_desk", "thin", 1.63, -15.18, 6.25, .96, 1.12, BOOTH)
    s.at("mill_recorder", "hull", 7.55, -19.06, 2.15, 1.16, 2.55, BOOTH)
    s.lamp(0, 6.76, -16.85, 4.6, 8)
    s.room("Mill control", -8.8, 8.8, -19.7, -14.7, BOOTH, 6.9)

    # The bridge clears the north freight entrance and the service aisle. Only the far
    # stairs have a solid underside. The shallow pitched link hangs over the patrol route.
    s.box("walkway", "walk", -9, -4.6, -14.5, -10.15, 3.26, BOOTH)
    s.box("walk_rail", "thin", -9, -4.6, -10.25, -10.15, BOOTH, BOOTH + 1)
    s.ramp("mill_link", EAST, -9, -14.5, -10.15, HIGH, BOOTH, "x", BOOTH - .22)
    s.box("walkway", "walk", WEST, EAST, -14.5, 16, HIGH - .25, HIGH)
    s.ramp("mill_stair", EAST, -9, 12, 16, HIGH, ground, "x")
    for z, a, b in ((-14.5, HIGH, BOOTH), (-10.15, HIGH, BOOTH), (12, HIGH, ground), (16, HIGH, ground)):
        for i in range(7):
            x0, x1 = EAST + (-9 - EAST)*i/7, EAST + (-9 - EAST)*(i+1)/7
            y = a + (b-a)*(i+.5)/7
            s.box("mill_guard", "thin", x0, x1, z-.055, z+.055, y-.19, y+.99, draw=False)
    for a, b in ((-14.5, -9), (-6, 16)):
        s.box("walk_rail", "thin", WEST, WEST + .1, a, b, HIGH, HIGH + 1)
    for a, b in ((-10.15, 4.5), (7.5, 12)):
        s.box("walk_rail", "thin", EAST - .1, EAST, a, b, HIGH, HIGH + 1)
    for z in (-14.45, 15.95):
        s.box("walk_rail", "thin", WEST, EAST, z - .05, z + .05, HIGH, HIGH + 1)
    for z in (-13.7, -3, 10.5):
        for x in (WEST + .4, EAST - .4):
            s.at("mill_column", "hull", x, z, .8, .85, HIGH - .25)
    # Stack the sheets along the west rail to leave the path to the return clear.
    s.turn("mill_stock", "hull", -24.62, 10, 6, 2.2, 1.25, 90, HIGH)

    s.at("mill_accumulator", "hull", -28.4, -10.6, 3.35, 3.35, 6.62, ground)
    s.at("mill_station", "hull", -24, -10.55, 2.6, 1.1, 2.56, ground, label="INTAKE")
    s.at("mill_station", "hull", -24, .45, 2.6, 1.1, 2.56, HIGH, label="RETURN")
    s.at("mill_station", "hull", -12, 3, 2.6, .6, 2.56, ground, label="PRESS")
    # The return pipe comes up through the grating at the end of the valve.
    s.at("mill_riser", "thin", -21.85, .45, .4, .4, 1.37, HIGH, draw=False)
    s.at("mill_feed", "thin", -22.2, .45, .99, .35, .35, HIGH + 1.04, draw=False)
    s.at("mill_riser", "thin", -20.6, -10.55, .4, .4, 2.67, 1.3, draw=False)
    s.at("mill_feed", "thin", -21.83, -10.55, 2.48, .35, .35, 1.1, draw=False)
    s.at("mill_feed", "thin", -26, -10.55, 1.55, .35, .35, 1.1, draw=False)
    s.shot("intake", (-21.3, 1.7, -6), (-25.1, 1.52, -10.45), 62)
    s.shot("return", (-22.3, 6.41, 4.35), (-24.02, 6.12, .75), 62)
    s.shot("press", (-14.22, 1.7, 6.8), (-12, 1.54, 2.74))
    s.shot("cabin", (-7.6, 5.17, -17.68), (2, 4.85, -15.6), 68)
    s.shot("crossing", (-16.8, 6.04, -12.45), (-22.35, 5.48, -.4), 70)


def piece(m, a, b, mat="steel", edge=.018, near=False):
    m.box(a, b, edge, mat, skip="", near=near)


# The mill's stamped capitals. Draw the strips as opaque faces, even on distant guide signs.
LETTERS = dict(A="c315e 68", C="2139de", E="20ce 67", I="02 1d ce", K="0c 26e", L="0ce",
               M="c072e", N="c0e2", O="139db51", P="c01576", R="c01576 7e",
               S="2137bcd", T="02 1d", U="09db2", Y="072 7d", W="0c7e2")


def sign(m, text, x, y, z, h, yaw=0, near=False):
    step, width = h / 4, (.95 * len(text) + .55) * h
    m.push(x, y, z, yaw)
    piece(m, (-width/2, -.8*h, -.08), (width/2, .8*h, 0), "mill_green")
    for index, letter in enumerate(text):
        for stroke in LETTERS.get(letter, "").split():
            points = []
            for node in stroke:
                row, col = divmod(int(node, 16), 3)
                points.append(np.array([(3.8 * (index - (len(text) - 1)/2) + col - 1)*step,
                                        (2 - row)*step, .006]))
            for a, b in zip(points, points[1:]):
                u = .28 * step * unit(b - a)
                v = np.array([-u[1], u[0], 0])
                m.face([a-u-v, a-u+v, b+u+v, b+u-v], (0, 0, 1), "mill_bone", near=near)
    for dx in (-width/2 + .15*h, width/2 - .15*h):
        m.lathe((dx, 0, 0), "z", [(0, .019), (.014, .019), (.014, .001)], 6, near=True)
    m.pop()


@look("mill_mullion", "mill_partition")
def cabin(m, lo, hi, q):
    piece(m, lo, hi, "steel", .034)
    if q["name"] == "mill_mullion":
        piece(m, lo - (.055, 0, 0), (hi[0] + .055, hi[1], lo[2] + .053), "mill_lacquer")
        return
    if hi[0] - lo[0] < 4 or q["kind"] == "roof":
        return
    n = math.ceil((hi[0] - lo[0]) / 1.45)
    edges = np.linspace(lo[0], hi[0], n+1)
    for a, b in zip(edges, edges[1:]):
        piece(m, (a + .04, lo[1] + .07, lo[2] - .024), (b - .04, hi[1] - .07, hi[2] + .024), "mill_lacquer")
    piece(m, (lo[0], hi[1] - .07, lo[2] - .09), (hi[0], hi[1], hi[2] + .09))


def gauge(m, x, y, z, r, angle):
    m.lathe((x, y, z), "z", [(-.1, r), (.045, r), (.062, .9*r), (.062, .81*r), (.03, .81*r)], 16)
    m.lathe((x, y, z), "z", [(.04, .85*r), (.04, .001)], 16, "mill_bone")
    for i in range(9):
        a = (i-4)*.49
        m.tube([(x + math.sin(a)*r*k, y + math.cos(a)*r*k, z + .045) for k in (.61, .78)],
               .006, mat="seal", near=True)
    m.tube([(x, y, z + .05), (x + math.sin(angle)*.69*r, y + math.cos(angle)*.69*r, z + .05)],
           .011, mat="seal", near=True)


@look("mill_desk")
def desk(m, lo, hi, q):
    # Console faces away from the player looking out the window.
    m.push((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2, 180)
    piece(m, (-3, 0, -.41), (3, 1.02, .32), edge=.05)
    piece(m, (-3.12, .72, -.45), (3.12, .84, .48), "mill_lacquer")
    for i in range(-3, 4):
        x = i * .86
        piece(m, (x - .41, .85, -.41), (x + .41, 1.24, .165), "mill_green")
        piece(m, (x - .41, .17, .31), (x + .41, .67, .35), "mill_green", near=True)
        for k in (-.23, 0, .23):
            gauge(m, x + k, 1.065, .172, .107, math.sin(x + 6*k))
            m.lathe((x + k, .84, .32), "y", [(0, .044), (.051, .044), (.051, .001)], 8,
                    "mill_bone" if k else "seal", near=True)
    m.pop()


@look("mill_recorder")
def recorder(m, lo, hi, q):
    piece(m, lo, hi, edge=.05)
    for i in range(2):
        x, z = lo[0] + .54 + i * 1.07, hi[2]
        piece(m, (x - .49, 3.66, z), (x + .49, 5.94, z + .03), "mill_green")
        for y in (4.86, 5.54):
            m.lathe((x, y, z), "z", [(.03, .252), (.11, .252), (.11, .284), (.14, .284),
                                      (.14, .086), (.18, .086), (.18, .001)], 16)
            for k in range(3):
                a = k * math.tau / 3
                m.lathe((x + .17*math.cos(a), y + .17*math.sin(a), z), "z",
                        [(.14, .059), (.145, .059), (.145, .001)], 8, "seal", True)
        for k in range(10):
            y = 3.83 + k * .051
            piece(m, (x - .35, y, z + .03), (x + .35, y + .021, z + .049), "seal", 0, True)


@look("mill_link", "mill_stair")
def crossing(m, lo, hi, q):
    _, a, b = q["ramp"]
    x0, _, z0 = lo
    x1, _, z1 = hi
    stairs = q["name"] == "mill_stair"
    bottom = lo[1] if stairs else a - .24
    m.prism([(x0, bottom), (x1, lo[1]), (x1, b), (x0, a)], "z", z0, z1, "cast" if stairs else "steel")
    # The collision is a slope so the camera does not climb in jerks.
    n = 29 if stairs else 12
    for j in range(n):
        x = x0 + (x1 - x0) * j/n
        dx = (x1 - x0)/n
        y = a + (b - a) * j/n
        if stairs:
            piece(m, (x, y - .18, z0 + .08), (x + dx, y + .008, z1 - .08), edge=.016)
        else:
            piece(m, (x - .025, y - .022, z0), (x + .025, y + .012, z1), near=True)
    for z in (z0 + .08, z1 - .08):
        for j in range(7):
            x, y = x0 + (x1 - x0)*j/6, a + (b-a)*j/6
            m.tube([(x, y, z), (x, y + .98, z)], .043, mat="steel")
        for h in (.54, .98):
            m.tube([(x0, a + h, z), (x1, b + h, z)], .05, mat="mill_lacquer")


@look("mill_accumulator")
def accumulator(m, lo, hi, q):
    x, _, z = (lo + hi)/2
    m.push(x, lo[1], z)
    piece(m, (-1.68, 0, -1.68), (1.68, .58, 1.68), "cast", .09)
    m.lathe((0, 0, 0), "y", [(.58, 1.5), (.78, 1.5), (.78, 1.43), (5.62, 1.43),
                              (6, 1.31), (6.35, .97), (6.5, .5), (6.5, .001)], 24)
    for y in (1, 2.45, 4.1, 5.5):
        m.lathe((0, y, 0), "y", [(0, 1.43), (0, 1.5), (.14, 1.5), (.14, 1.43)], 24, "mill_lacquer")
        for i in range(16):
            c, d = math.cos(math.tau*i/16), math.sin(math.tau*i/16)
            m.tube([(1.5*c, .07, 1.5*d), (1.55*c, .07, 1.55*d)], .043, mat="steel", near=True)
    sign(m, "SUPPLY", 0, 3.3, 1.49, .32)
    gauge(m, 0, 1.8, 1.47, .38, .64)
    for side in (-1, 1):
        x = side * .59
        m.tube([(x, 1.3, 1.25), (x, 1.3, 1.46), (x, 2.24, 1.46), (x, 2.24, 1.25)], .046, mat="steel")
    m.pop()


@look("mill_station")
def station(m, lo, hi, q):
    # The lamp centre is at (0,1.85,0). Leave the controls bare for the moving assemblies.
    m.push((lo[0] + hi[0]) / 2, lo[1], hi[2])
    depth = hi[2] - lo[2]
    piece(m, (-1.3, 0, -depth), (1.3, 2.56, -.16), edge=.06)
    piece(m, (-1.21, .14, -.165), (1.21, 2.47, -.12), "mill_green")
    piece(m, (-.58, .68, -.13), (.58, 1.74, -.07), "seal")
    m.lathe((0, 1.22, -.07), "z", [(0, .48), (.01, .48), (.01, .001)], 24, "mill_lacquer")
    m.lathe((0, 1.85, -.12), "z", [(0, .144), (.06, .144), (.06, .001)], 16)
    sign(m, q["label"], 0, 2.217, -.06, .28)
    for side in (-1, 1):
        x = side * .9
        gauge(m, x, 1.57, -.122, .235, side * 1.38)
        for i in range(8):
            y = .8 + .056*i
            piece(m, (x - .2, y, -.124), (x + .2, y + .02, -.101), "seal", 0, True)
        for y in (.23, 1.96, 2.38):
            m.lathe((side * 1.12, y, -.12), "z", [(0, .04), (.02, .04), (.02, .001)], 6, near=True)
    if q["label"] == "PRESS":
        # Hollow catch tray beneath the lever.
        piece(m, (-.59, .24, -.13), (.59, .62, -.105), "seal")
        piece(m, (-.66, .17, -.13), (.66, .245, .08))
        for side in (-1, 1):
            x = side * .62
            piece(m, (x - .04, .24, -.13), (x + .04, .37, .08))
        piece(m, (-.65, .24, .035), (.65, .32, .08), "mill_lacquer")
    else:
        m.tube([(-1.3, .4, -.26), (1.3, .4, -.26)], .19, mat="steel")
        for x in (-.69, .54):
            m.lathe((x, .4, -.26), "x", [(0, .19), (0, .25), (.15, .25), (.15, .19)], 12)
    m.pop()


def arrows(m, p, direction, normal, size=.17, mat="mill_bone"):
    u = unit(direction) * size
    v = unit(np.cross(normal, u)) * size
    for i in (-.65, .65):
        c = np.asarray(p) + i*u
        for side in (-1, 1):
            m.face([c - .76*u + side*v, c + .07*u, c + .73*u, c - .1*u + side*v], normal, mat)


def line(m, points):
    """The white marks wrap the pipe, so flow reads from either side of the gallery."""
    m.tube(points, .17, 12, "mill_lacquer")
    for start, end in zip(points, points[1:]):
        a, b = np.asarray(start), np.asarray(end)
        axis = unit(b-a)
        if np.linalg.norm(b-a) < 1.3:
            continue
        for t in (.12, .88):
            c = a + t*(b-a)
            m.tube([c - .079*axis, c + .079*axis], .22, mat="steel")
            m.tube([c - .018*axis, c + .018*axis], .229, mat="seal", near=True)
        runs = math.ceil(np.linalg.norm(b-a)/3.5)
        for i in range(runs):
            c = a + (b-a)*(.5+i)/runs
            # Four sides of a square collar carry the same direction.
            piece(m, c - .225, c + .225, "mill_green", .03)
            for normal in np.eye(3):
                if abs(normal @ axis) > .01:
                    continue
                for facing in (normal, -normal):
                    arrows(m, c + facing*.228, axis, facing, .126)


def finish(m):
    line(m, [(-27.1, 1.28, -10.55), (-25.25, 1.28, -10.55)])
    line(m, [(-22.75, 1.28, -10.55), (-21, 1.28, -10.55), (-20.6, 1.68, -10.55),
             (-20.6, 3.61, -10.55), (-20.6, 4, -10.16), (-20.6, 4, .05), (-21, 4, .45),
             (-21.5, 4, .45), (-21.85, 4.35, .45), (-21.85, 5.64, .45), (-22.23, 6.02, .45),
             (-22.75, 6.02, .45)])
    line(m, [(-25.25, 6.02, .45), (-25.85, 6.02, .45), (-26.32, 5.55, .45), (-26.32, 3.61, .45),
             (-26.32, 3.25, .81), (-26.32, 3.25, 2.6), (-25.95, 3.25, 2.97),
             (-12.4, 3.25, 2.97), (-12, 2.85, 2.97), (-12, 2.54, 2.97)])
    for x in (-24, -20.5, -16):
        y = HIGH - .25 if x < EAST else 9.57
        m.tube([(x, y, 2.7), (x, 3.04, 2.7), (x, 3.04, 3.24), (x, y, 3.24)], .03, mat="steel")
    # The controls are found by following the supply markings. The main relay is signed separately.
    for x in (-24.7, -23.3):
        m.tube([(x, 4.76, -8.98), (x, 4.34, -8.98)], .025, mat="steel")
    sign(m, "INTAKE", -24, 4.43, -8.91, .32)
    piece(m, (-20.29, 4.21, -3.56), (-20.19, 4.6, -2.59), "mill_green")
    sign(m, "RETURN", -20.18, 4.43, -4.5, .32, 90)
    arrows(m, (-20.17, 4.43, -2.98), (0, 0, 1), (1, 0, 0))
    for x in (-17.6, -16.6):
        m.tube([(x, 3.25, 2.97), (x, 3.25, 3.3)], .045, mat="steel")
    piece(m, (-16.52, 3.05, 3.22), (-15.55, 3.53, 3.3), "mill_green")
    sign(m, "PRESS", -17.15, 3.29, 3.31, .27)
    arrows(m, (-16, 3.29, 3.32), (1, 0, 0), (0, 0, 1))
    sign(m, "CONTROL", 2, 6.58, -14.38, .365)
    piece(m, (-1.22, 3.55, -14.51), (2.1, 4.28, -14.32), "steel")
    sign(m, "RELAY", 0, 3.91, -14.28, .43)
    arrows(m, (1.59, 3.91, -14.3), (0, -1, 0), (0, 0, 1), .22)
    # Give the stairs an identity visible from the line under the crossing.
    sign(m, "CONTROL", -15.0, 1.54, 16.09, .36)
    for x, yaw in ((-29, -90), (29, 90)):
        m.push(x, 0, 7, yaw)
        piece(m, (-2.65, 4.53, -.18), (2.65, 5.84, 0), edge=.05)
        sign(m, "RELAY", 0, 5.2, .055, .59)
        arrows(m, (2.06 if x > 0 else -2.06, 5.2, .015), (1 if x > 0 else -1, 0, 0),
               (0, 0, 1), .27)
        for f in (-2.1, 2.1):
            m.tube([(f, 5.84, -.09), (f, 9.99, -.09)], .051, mat="steel")
        m.pop()
