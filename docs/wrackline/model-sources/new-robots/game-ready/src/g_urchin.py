"""URCHIN for the game: the rolling ball. It rests shut; `poses` and `opening` in the .json say how it opens. A blade breaks off a hand past its hinge. See ready.py."""
import math

import bpy
import numpy as np
from mathutils import Matrix, Vector

import r_urchin as r
from fit import around, broken, game, unbroken

V = Vector
Z = V((0, 0, 1))
C0, G = r.C0, r.C0 + V((0, 0, .222))
BREAK, JAG = 29, (0, 3.5, -4, 4.5, -2.5, 5, -4.5, 2, 0)     # how far up its curve a blade breaks (degrees from the hinge circle), and the ragged line


def about(deg):
    return Matrix.Translation(C0) @ Matrix.Rotation(math.radians(deg), 4, "Z") @ Matrix.Translation(-C0)


def pt(az, s, a, e, q=.475):
    """The point function of r_urchin.gore: a from the ground edge (-1) to the back edge (1), e along the curve in degrees, q from the middle."""
    c = math.radians(e)
    g = az + s * math.radians(r.TW) * (e / 90) ** 1.3 + s * math.radians(a * r.HALF)
    return C0 + V((math.cos(g) * math.cos(c), math.sin(g) * math.cos(c), s * math.sin(c))) * q


def way(az):
    return V((math.cos(az), math.sin(az), 0))


def swing(az, deg):
    """A turn about the level line across `az` (outwards at the top), as turns about the joint's own axes in the game."""
    a = game((-math.sin(az), math.cos(az), 0))
    y = round(math.degrees(math.atan2(-a.z, a.x)), 2)
    return [["y", y], ["x", deg], ["y", -y]]


JOINTS = [("root", None, (0, 0, 0)), ("body", "root", "core"), ("deck", "body", "deck"), ("core", "deck", "weak_core"), ("turret", "deck", "guns"), ("head", "turret", "cap"), ("eye", "head", tuple(G + V((0, -.186, .0785)))), ("lamp", "head", tuple(G + V((0, -.186, .0785)))),
          ("smoke", "deck", tuple(C0 + Z * .15))]
MESHES = {"core": ("body_core", "body"), "deck": ("body_deck", "deck"), "weak_core": ("body_cage", "core"), "guns": ("part_guns", "turret"), "cap": ("part_head", "head")}
GLOW, LAMP = {"weak_core": ("weak_core", "core")}, {"cap": ("eye_lamp", "head")}
SHARE, SCARS, AIM = [], [], []
HITS = [("body", "body", "disc", tuple(C0 - Z * .215), (.36, .36, .23)), ("body", "body", "disc", tuple(C0 - Z * .055), (.80, .80, .11)), ("body", "deck", "disc", tuple(C0 + Z * .022), (.86, .86, .085)),
        ("weak_core", "core", "disc", tuple(C0 + Z * .123), (.32, .32, .15)), ("part_guns", "turret", "disc", tuple(G - Z * .13), (.14, .14, .22)), ("part_guns", "turret", "disc", tuple(G + Z * .010), (.42, .42, .075)),
        ("part_head", "head", "disc", tuple(G + Z * .100), (.40, .41, .115))]
OPEN = {}
for i, a in enumerate(r.UP):
    j, n = f"blade_{i}", f"part_blade_{i}"
    JOINTS += [(j, "deck", n), (f"torn_{i}", j, tuple(pt(a, 1, 0, BREAK)))]
    MESHES.update({n: (f"body_blade_{i}", j), f"off_{i}": (n, j)})
    for h, on in (("a", "deck"), ("b", j)):
        JOINTS.append((f"ram_blade_{i}_{h}", on, f"ram_{i}_{h}"))
        MESHES[f"ram_{i}_{h}"] = (f"body_ram_blade_{i}_{h}", f"ram_blade_{i}_{h}")
        if i:
            SHARE.append((f"ram_0_{h}", f"ram_{i}_{h}", about(60 * i)))
    AIM.append([f"ram_blade_{i}_a", f"ram_blade_{i}_b"])
    if i > 2:                                           # opposite blades have the same hatches
        SHARE += [(f"part_blade_{i - 3}", n, about(180)), (f"off_{i - 3}", f"off_{i}", about(180))]
    d = (pt(a, 1, 0, BREAK + 4) - pt(a, 1, 0, BREAK - 4)).normalized()
    SCARS += [(n, j, tuple(pt(a, 1, b, BREAK - 1.5, .478)), tuple(d), .062, .030, 200 + 3 * i + k) for k, b in enumerate((-.58, .06, .68))]
    OPEN[j] = dict(turn=swing(a, r.OPEN[i]))
for i, a in enumerate(r.DOWN):
    j, n = f"leg_{i}", f"part_leg_{i}"
    b = a - math.radians(r.SKEW)
    JOINTS += [(j, "body", n), (f"claw_{i}", j, f"claw_{i}"), (f"foot_{i}", f"claw_{i}", tuple(C0 + way(b) * .0193 - Z * .4411))]
    MESHES.update({n: (n, j), f"claw_{i}": (f"part_claw_{i}", f"claw_{i}"), f"belly_{i}": (f"body_belly_{i}", "body")})
    for h, on in (("a", "body"), ("b", j)):
        JOINTS.append((f"ram_leg_{i}_{h}", on, f"ramleg_{i}_{h}"))
        MESHES[f"ramleg_{i}_{h}"] = (("body_" if h == "a" else "part_") + f"ram_leg_{i}_{h}", f"ram_leg_{i}_{h}")
    AIM.append([f"ram_leg_{i}_a", f"ram_leg_{i}_b"])
    if i != 1:
        SHARE += [(q + "1" + h, f"{q}{i}{h}", about(120 * (i - 1))) for q, h in (("part_leg_", ""), ("claw_", ""), ("belly_", ""), ("ramleg_", "_a"), ("ramleg_", "_b"))]
    SCARS.append((n, "body", tuple(r.polar(a, .425, -.030)), tuple(way(a) - Z * .3), .070, .026, 240 + i))
    OPEN[j], OPEN[f"claw_{i}"] = dict(turn=swing(a, -r.LEG)), dict(turn=swing(b, r.CLAW))
for i, a in enumerate(r.GUNS):
    u = way(a)
    JOINTS += [(f"barrel_{i}", "turret", f"muzzle_{i}"), (f"muzzle_{i}", f"barrel_{i}", tuple(G + u * .345))]
    MESHES[f"muzzle_{i}"] = (f"part_barrel_{i}", f"barrel_{i}")
    if i:
        SHARE.append(("muzzle_0", f"muzzle_{i}", about(60 * i)))
    OPEN[f"barrel_{i}"] = dict(move=[round(c, 4) for c in game(u * r.SLIDE)])
    SCARS.append((f"part_barrel_{i}", "turret", tuple(G + u * .312), tuple(u), .020, .020, 250 + i))
    HITS += [("part_barrel_" + str(i), f"barrel_{i}", "box", tuple(G + u * .295), (.052, .11, .052), [0, round(math.degrees(math.atan2(-u.x, u.y)), 1), 0]),
             ("part_guns", "turret", "box", tuple(G + u * .245), (.095, .14, .070), [0, round(math.degrees(math.atan2(-u.x, u.y)), 1), 0])]
SCARS += [("part_guns", "deck", tuple(C0 + Z * .206), (0, 0, 1), .072, .072, 261), ("part_head", "turret", tuple(G + Z * .042), (0, 0, 1), .105, .095, 263)]
OPEN.update(deck=dict(move=[0, r.DECK, 0]), turret=dict(move=[0, r.LIFT, 0]))
LOW = dict(DEV=.0009, EPS=.0035, THIN=.011)
DENSE = {"deck": .8, "core": .65, "guns": 1.1, "cap": 1.25, "muzzle_0": 1.1, "belly_1": .85, **{f"{q}_{i}": 1.2 for q in ("part_blade", "off") for i in range(3)}, "part_leg_1": 1.15}
NOTES = dict(aim=AIM, blades=[dict(piece=f"part_blade_{i}", stays=[f"body_blade_{i}", f"body_ram_blade_{i}_a", f"body_ram_blade_{i}_b"]) for i in range(6)],
             guns=dict(pieces=["part_guns", "part_head", "eye_lamp"] + [f"part_barrel_{i}" for i in range(6)], comes_loose_as="one"),
             roll=dict(joint="body", height=.512, what="shut it rolls about its middle, which then stands this high instead of at rest height; metres rolled / height = radians"),
             poses=dict(shut=dict(body=dict(move=[0, round(.512 - r.CZ, 3), 0])), open=OPEN),
             poses_how="degrees about the joint's own axes, one after the other; moves in metres. The file rests with everything shut and the middle at the height it has when it stands.",
             opening=[dict(joints="leg_*, and body up to its rest height", start=.02, end=.55), dict(joints="claw_*", start=.10, end=.50), dict(joints="deck", start=.10, end=.40), dict(joints="blade_N", start=.16, end=.60, later_by=.035),
                      dict(joints="turret", start=.45, end=.85), dict(joints="barrel_*", start=.72, end=.98)])


def prepare(high, lo, piv):
    whole = {i: lo[f"part_blade_{i}"].copy() for i in range(6)}
    for i in whole:
        whole[i].data = lo[f"part_blade_{i}"].data.copy()
    for i in range(3):
        a = r.UP[i]
        c, d = pt(a, 1, 0, BREAK), (pt(a, 1, 0, BREAK + 2) - pt(a, 1, 0, BREAK - 2)).normalized()
        x = pt(a, 1, .2, BREAK) - pt(a, 1, -.2, BREAK)
        x = (x - d * x.dot(d)).normalized()
        line = [pt(a, 1, -1.08 + 2.16 * k / (len(JAG) - 1), BREAK + h) - c for k, h in enumerate(JAG)]
        skin = high[f"part_blade_{i}"].copy()
        skin.data = skin.data.copy()
        for P in (high, lo):
            P[f"off_{i}"] = broken(P[f"part_blade_{i}"], c, d, x, [(q.dot(x), q.dot(d)) for q in line])
            piv[f"off_{i}"] = piv[f"part_blade_{i}"]
        for n in (f"part_blade_{i}", f"off_{i}"):
            unbroken(high[n], skin, C0)
        bpy.data.objects.remove(skin)

    def along(piece, joint, ob, az, s, e0, e1):
        m = (e0 + min(e1, 80)) / 2
        up = lambda p: np.degrees(np.arcsin(np.clip(s * (p[:, 2] - C0.z) / np.linalg.norm(p - np.array(C0), axis=1), -1, 1)))  # noqa: E731
        HITS.append(around(piece, joint, ob, pt(az, s, .5, m) - pt(az, s, -.5, m), pt(az, s, 0, m + 4) - pt(az, s, 0, m - 4), lambda p: (up(p) >= e0) & (up(p) < e1), 1))
    for i, a in enumerate(r.UP):
        for piece, e0, e1 in (("body", 6, BREAK), (f"part_blade_{i}", BREAK, 50), (f"part_blade_{i}", 50, 90)):
            along(piece, f"blade_{i}", whole[i], a, 1, e0, e1)
    for i, a in enumerate(r.DOWN):
        for e0, e1 in ((6, 30), (30, 52), (52, 90)):
            along(f"part_leg_{i}", f"leg_{i}", lo[f"part_leg_{i}"], a, -1, e0, e1)
        b = a - math.radians(r.SKEW)
        HITS.append(around(f"part_leg_{i}", f"claw_{i}", lo[f"claw_{i}"], way(b + math.pi / 2), way(b) * -.85 - Z * .53))
    for i, a in enumerate(r.BELLY):
        for e0, e1 in ((4, 40), (40, 90)):
            along("body", "body", lo[f"belly_{i}"], a, -1, e0, e1)
