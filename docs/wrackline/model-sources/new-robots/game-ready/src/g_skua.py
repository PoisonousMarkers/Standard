"""SKUA for the game: joints, pieces, shared pictures and hit shapes. See ready.py."""
import math

from mathutils import Matrix, Vector

V = Vector
M = {"FL": V((.98, -.80, .02)), "FR": V((-.98, -.80, .02)), "RL": V((.98, .84, .22)), "RR": V((-.98, .84, .22))}
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))
G = V((0, -.16, -.235))
MS = 1.42                                               # the missile boxes are this much larger than drawn

JOINTS = [("root", None, (0, 0, 0)), ("body", "root", (0, 0, 0)), ("turret", "body", "gun_yaw"), ("gun", "turret", "gun"), ("barrel", "gun", (0, -.70, G.z + .004)),
          ("muzzle_L", "barrel", (.026, -1.24, G.z + .004)), ("muzzle_R", "barrel", (-.026, -1.24, G.z + .004)), ("eye", "gun", (.126, G.y - .246, G.z - .034)),
          ("lamp", "gun", (.126, G.y - .244, G.z + .010)), ("smoke", "body", (0, .30, .16))]
MESHES = {"body": ("body_core", "body"), "gun_yaw": ("body_turret", "turret"), "gun": ("part_gun", "gun")}
GLOW, LAMP, SHARE, HITS = {}, {"gun": ("eye_lamp", "gun")}, [], []
for s, x in (("L", 1), ("R", -1)):
    JOINTS += [("missiles_" + s, "body", (x * .405, 0, -.05))]
    JOINTS += [(f"muzzle_{s}_{i + 1}", "missiles_" + s, (x * .40 + (x * .005 + a * .0365) * MS, -.254 * MS, -.05 + (-.005 + b * .0365) * MS)) for i, (a, b) in enumerate(((-1, 1), (1, 1), (-1, -1), (1, -1)))]
    MESHES["part_missiles_" + s] = ("part_missiles_" + s, "missiles_" + s)
    HITS.append(("part_missiles_" + s, "missiles_" + s, "box", (x * .407, 0, -.057), (.23, .72, .23)))
for k, c in M.items():
    JOINTS += [("arm_" + k, "body", "arm_" + k), ("duct_" + k, "arm_" + k, tuple(c)), ("fan_" + k, "duct_" + k, tuple(c)), ("torn_" + k, "arm_" + k, tuple(c - V((c.x - (.235 if c.x > 0 else -.235), c.y + (.27 if c.y < 0 else -.28), 0)).normalized() * .56))]
    MESHES.update({"arm_" + k: ("body_arm_" + k, "arm_" + k), "ring_" + k: ("part_duct_" + k, "duct_" + k), "motor_" + k: ("part_motor_" + k, "duct_" + k), "rotor_" + k: ("part_fan_" + k, "fan_" + k)})
    GLOW["motor_" + k] = ("weak_motor_" + k, "duct_" + k)
    HITS += [("part_duct_" + k, "duct_" + k, "disc", tuple(c + V((0, 0, .005))), (1.16, 1.16, .16)), ("weak_motor_" + k, "duct_" + k, "disc", tuple(c - V((0, 0, .195))), (.25, .25, .20))]
    r = V((.235 if c.x > 0 else -.235, -.27 if c.y < 0 else .28, .01))
    f = V((c.x - r.x, c.y - r.y, 0)).normalized()
    t = c - f * .54
    d = t - r
    HITS.append(("body", "arm_" + k, "box", tuple((r + t) / 2), (.14, d.length, .13), [round(math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))) * (-1 if c.y < 0 else 1), 1), round(math.degrees(math.atan2(d.x, d.y if c.y > 0 else -d.y)) * (-1 if c.y > 0 else 1), 1), 0]))
HITS += [("body", "body", "box", (0, -.05, .0), (.46, 1.55, .26)), ("body", "body", "box", (0, .50, .10), (.52, .55, .20)), ("part_gun", "gun", "box", (0, G.y - .15, G.z), (.18, .90, .17))]


def move(a, b, turn=0., mirror=False):
    """The matrix that puts what stands at pod a on to pod b."""
    m = Matrix.Translation(M[b]) @ Matrix.Rotation(turn, 4, "Z")
    if mirror:
        m = m @ MIRROR
    return m @ Matrix.Translation(-M[a])


def _way(k):
    c = M[k]
    return math.atan2(c.y - (-.27 if c.y < 0 else .28), c.x - (.235 if c.x > 0 else -.235))


SHARE += [("arm_FL", "arm_FR", MIRROR), ("arm_RL", "arm_RR", MIRROR), ("ring_FL", "ring_FR", MIRROR), ("motor_FL", "motor_FR", MIRROR), ("rotor_FL", "rotor_FR", MIRROR),
          ("ring_FL", "ring_RL", move("FL", "RL", _way("RL") - _way("FL"))), ("motor_FL", "motor_RL", move("FL", "RL")), ("rotor_FL", "rotor_RL", move("FL", "RL", 0, True)),
          ("part_missiles_L", "part_missiles_R", MIRROR)]
SHARE += [("ring_FL", "ring_RR", MIRROR @ SHARE[5][2]), ("motor_FL", "motor_RR", MIRROR @ SHARE[6][2]), ("rotor_FL", "rotor_RR", MIRROR @ SHARE[7][2])]
SCALE = {"part_missiles_L": MS, "part_missiles_R": MS}
DENSE = {"part_missiles_L": .8, "gun": 1.15, "gun_yaw": .8}
LOW = dict(DEV=.00055)

SCARS = [("part_gun", "turret", (0, -.12, -.20), (0, -.35, -1), .085, .075, 5)]
for k, c in M.items():
    r = V((.235 if c.x > 0 else -.235, -.27 if c.y < 0 else .28, .01))
    f = V((c.x - r.x, c.y - r.y, 0)).normalized()
    SCARS.append(("part_duct_" + k, "arm_" + k, tuple(c - f * .545), tuple(f), .050, .038, 11 + len(SCARS)))
for s, x in (("L", 1), ("R", -1)):
    SCARS.append(("part_missiles_" + s, "body", (x * .245, 0, -.03), (x, 0, -.1), .085, .024, 21 + x))
