"""ROOKERY for the game: the carrier, and six drones that leave it. See ready.py."""
import math

from mathutils import Matrix, Vector

V = Vector
RC, RR = 1.02, .285
N = "ABCDEF"
DECK = .116
ISLE = V((.115, .165, DECK))


def way(i):
    a = math.radians(-60 + 60 * i)
    return V((math.cos(a), math.sin(a), 0))


JOINTS = [("root", None, (0, 0, 0)), ("body", "root", (0, 0, 0)), ("sensor", "body", "sensor"), ("eye", "body", tuple(ISLE + V((0, -.09, .092)))), ("lamp", "body", tuple(ISLE + V((0, -.070, .092)))),
          ("core", "body", "weak_core"), ("smoke", "body", (0, 0, .13))]
MESHES = {"body": ("body_core", "body"), "sensor": ("part_sensor", "sensor"), "weak_core": ("body_cage", "core")}
GLOW, LAMP = {"weak_core": ("weak_core", "core")}, {"body": ("eye_lamp", "body")}
SHARE, SCARS = [], []
HITS = [("body", "body", "disc", (0, 0, -.01), (1.0, 1.0, .29)), ("body", "body", "box", tuple(ISLE + V((0, 0, .09))), (.15, .15, .19)), ("part_sensor", "sensor", "box", tuple(ISLE + V((0, .02, .31))), (.24, .07, .08)),
        ("weak_core", "core", "disc", (0, 0, -.26), (.68, .68, .22))]
for i, n in enumerate(N):
    u = way(i)
    # a drone's own joint turns with it: once thrown, its front is the way it was docked
    JOINTS += [("clamp_" + n, "body", tuple(u * .50)), ("drone_" + n, "body", tuple(u * RC)), ("fan_" + n, "drone_" + n, tuple(u * RC)), ("fuse_" + n, "drone_" + n, tuple(u * (RC + RR + .206)))]
    MESHES.update({"clamp_" + n: ("part_clamp_" + n, "clamp_" + n), "part_chick_" + n: ("part_drone_" + n, "drone_" + n), "rotor_" + n: ("part_fan_" + n, "fan_" + n)})
    GLOW["part_chick_" + n] = ("eye_seeker_" + n, "drone_" + n)
    HITS += [("part_drone_" + n, "drone_" + n, "disc", tuple(u * RC), (.80, .80, .15)), ("part_drone_" + n, "drone_" + n, "box", tuple(u * (RC + RR + .13)), (.15, .17, .12), [0, round(math.degrees(math.atan2(u.x, -u.y)) * -1, 1), 0])]
    if i:
        r = Matrix.Rotation(math.radians(60 * i), 4, "Z")
        flip = Matrix.Rotation(math.radians(-60), 4, "Z") @ Matrix.Diagonal((1, -1, 1, 1)) @ Matrix.Rotation(math.radians(60), 4, "Z")
        SHARE += [("clamp_A", "clamp_" + n, r), ("part_chick_A", "part_chick_" + n, r), ("rotor_A", "rotor_" + n, r @ flip if i % 2 else r)]
    SCARS.append(("part_clamp_" + n, "body", tuple(u * .476), tuple(u), .092, .042, 31 + i))
SCARS.append(("part_sensor", "body", tuple(ISLE + V((0, .02, .262))), (0, 0, 1), .018, .018, 41))
RED = {"eye_seeker_" + n for n in N}
LOW = dict(DEV=.0006)
DENSE = {"part_chick_A": 1.1, "weak_core": .8}
