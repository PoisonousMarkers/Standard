"""GANNET for the game: the three-engine bomber. Its rack turns in the bay, its flaps hang on slanted hinges: see `surfaces` and `fans` in the .json. See ready.py."""
import math

import bmesh
from mathutils import Matrix, Vector

import rk
rk.TURNING = True
import r_gannet as r  # noqa: E402
from gtools import MIRROR, X, Y, Z, also, axis, bar, drum, shed, slab  # noqa: E402

V, su, ch = Vector, r.su, r.ch
SIDES = ((1, "L"), (-1, "R"))
RACK = V((0, .10, .006))
JET = V((0, .86, .028))
EYE = V((0, -.800, -.112)) - Z * .016 + V((0, -.90, -.44)).normalized() * .050


def flank(part, joint, s, x0, x1, y0, y1, d0, d1):
    """Hit box along the span between two chord lines, from d0 to d1 above the middle of the wing."""
    a, b = [V((s * x, (y0(x) + y1(x)) / 2, r._lin(r.WING, x)[2])) for x in (x0, x1)]
    e = b - a
    n = e.cross(Y) * s
    n = n.normalized() * (1 if n.z > 0 else -1)
    deep = ((y1(x0) - y0(x0)) + (y1(x1) - y0(x1))) / 2
    return slab(part, joint, (a + b) / 2 + n * (d0 + d1) / 2, e, Y, (e.length, deep, d1 - d0))


JOINTS = [("root", None, (0, 0, 0)), ("body", "root", (0, 0, 0)), ("eye", "body", tuple(EYE)), ("lamp", "body", tuple(EYE)), ("rack", "body", tuple(RACK)), ("jet", "body", tuple(JET + Y * .24)), ("nozzle", "jet", tuple(JET + Y * .47)),
          ("smoke", "body", (0, .55, .17))]
MESHES = {"body": ("body_core", "body"), "engine": ("part_jet", "jet"), "rack": ("body_rack", "rack")}
GLOW, LAMP = {"engine": ("weak_jet", "jet")}, {"body": ("eye_lamp", "body")}
SHARE, AIM, surfaces, fans, wings = [], [], {}, {}, {}
HITS = [bar("body", "body", (0, -1.48, -.045), (0, -1.05, -.018), .16, .115), bar("body", "body", (0, -1.05, .005), (0, -.55, .010), .30, .20), bar("body", "body", (0, -.55, .012), (0, .92, .018), .37, .27),
        bar("body", "body", (0, -.36, .165), (0, .80, .165), .14, .05), drum("weak_jet", "jet", JET + Y * .23, JET + Y * .30, .162), drum("part_jet", "jet", JET, JET + Y * .23, .168), drum("part_jet", "jet", JET + Y * .30, JET + Y * .47, .145)]
SCARS = [("part_jet", "body", tuple(JET + Y * .070), (0, 1, 0), .135, .118, 141)]
for i in range(6):
    a = 2 * math.pi * i / 6 + math.pi / 6
    c = RACK + V((math.cos(a), 0, math.sin(a))) * .073
    JOINTS.append((f"bomb_{i + 1}", "rack", tuple(c)))
    MESHES[f"bomb_{i}"] = (f"part_bomb_{i + 1}", f"bomb_{i + 1}")
    GLOW[f"bomb_{i}"] = (f"glow_bomb_{i + 1}", f"bomb_{i + 1}")
    if i:
        SHARE.append(("bomb_0", f"bomb_{i}", Matrix.Translation(RACK) @ Matrix.Rotation(math.radians(-60 * i), 4, "Y") @ Matrix.Translation(-RACK)))
    HITS.append(drum(f"part_bomb_{i + 1}", f"bomb_{i + 1}", c - Y * .21, c + Y * .17, .031))
RED = {f"glow_bomb_{i + 1}" for i in range(6)}
for s, k in SIDES:
    W, O = "wing_" + k, "outer_" + k
    n = V((-s * .205, 0, .979)).normalized()
    c = V((s * r.FAN.x, r.FAN.y, r.FAN.z))
    JOINTS += [("door_" + k, "body", "door_" + k), (W, "body", W), ("fan_" + k, W, tuple(c)), ("motor_" + k, W, tuple(c - n * .08)), (O, W, O), ("torn_" + k, W, (s * .985, .2, .158)), ("store_" + k, O, "part_store_" + k)]
    MESHES.update({"door_" + k: ("part_door_" + k, "door_" + k), W: ("body_wing_" + k, W), "skin_" + k: ("body_skin_" + k, W), "belly_" + k: ("plate_wing_" + k, W), "fan_duct_" + k: ("body_duct_" + k, W), "motor_" + k: ("part_motor_" + k, "motor_" + k),
                   "back_" + k: ("plate_wing_" + k, W), "core_" + k: ("part_wing_" + k, O), "rotor_" + k: ("part_fan_" + k, "fan_" + k), O: ("part_wing_" + k, O), "part_store_" + k: ("part_store_" + k, "store_" + k)})
    GLOW["motor_" + k] = ("weak_motor_" + k, "motor_" + k)
    names = ["door_", "wing_", "skin_", "belly_", "back_", "core_", "fan_duct_", "motor_", "rotor_", "outer_", "part_store_"]
    names = [(m + "L", m + "R") for m in names]
    for m, home, x0, x1, hinge, jacks, piece in (("flap_", W, .317, .968, r.hin, (.352, .905), "body_"), ("ail_", O, 1.052, 1.362, r.hout, (1.085,), "part_")):
        A, B = [V((s * x, hinge(x) + .008, (su(s, x, hinge(x), 1).z + su(s, x, hinge(x), -1).z) / 2)) for x in (x0, x1)]
        JOINTS.append((m + k, home, m + k))
        MESHES[m + k] = (piece + m + k, m + k)
        surfaces[m + k] = dict(axis=axis((B - A) * s * -1), down=35 if m == "flap_" else 20, up=8 if m == "flap_" else 20)
        names.append((m + "L", m + "R"))
        for i in range(len(jacks)):
            a, b = f"jack_{m}{k}{i}", f"rod_{m}{k}{i}"
            JOINTS += [(a, home, a), (b, m + k, b)]
            MESHES.update({a: (piece + a, a), b: (piece + b, b)})
            AIM.append([a, b])
            names += [(f"{p}_{m}L{i}", f"{p}_{m}R{i}") for p in ("jack", "rod")]
    if s < 0:
        SHARE += [(*p, MIRROR) for p in names]
    fans["fan_" + k] = dict(axis=axis(n), turns=s)
    wings[k] = dict(pieces=["part_wing_" + k, "part_ail_" + k, f"part_jack_ail_{k}0", f"part_rod_ail_{k}0", "part_store_" + k], comes_loose_as="one")
    le, te = ch(0), ch(1)
    HITS += [slab("part_door_" + k, "door_" + k, (s * .062, .10, -.114), X, Y, (.115, .69, .022)), slab("body", W, (s * .186, -.20, -.055), X, Y, (.115, .88, .11)),
             drum("part_fan_" + k, "fan_" + k, c - n * .025, c + n * .045, r.RF), drum("weak_motor_" + k, "motor_" + k, c - n * .175, c - n * .02, .094), slab("part_store_" + k, "store_" + k, r.FAN * 0 + V((s * 1.175, .2, .02)), X, Y, (.08, .60, .08))]
    lane = lambda y: (lambda x: y)  # noqa: E731
    for x0, x1, y0, y1 in ((.16, .33, le, te), (.33, .62, le, lane(-.175)), (.62, .92, le, lane(-.165)), (.33, .92, lane(.425), te), (.92, 1.0, le, te)):
        t = r._lin(r.WING, (x0 + x1) / 2)[3]
        HITS += [flank("body", W, s, x0, x1, y0, y1, -.010, t * .5), flank("plate_wing_" + k, W, s, x0, x1, y0, y1, -t * .42, -.010)]
    for x0, x1 in ((1.0, 1.21), (1.21, 1.42), (1.42, 1.64), (1.64, 1.91)):
        t = r._lin(r.WING, (x0 + x1) / 2)[3]
        HITS.append(flank("part_wing_" + k, O, s, x0, x1, le, te, -t * .42, t * .5))
    SCARS += [("part_wing_" + k, W, (s * .992, .19, .158), (s, 0, 0), .33, .046, 151 + s), ("part_motor_" + k, W, tuple(c - n * .035), tuple(-n), .070, .070, 161 + s), ("part_store_" + k, O, tuple(su(s, 1.175, .22, -1, .050)), (0, 0, -1), .020, .100, 171 + s),
              ("plate_wing_" + k, W, tuple(su(s, .27, .02, -1, -.012)), (0, 0, -1), .055, .040, 181 + s), ("plate_wing_" + k, W, tuple(su(s, .935, .22, -1, -.012)), (0, 0, -1), .030, .060, 191 + s),
              ("part_door_" + k, "body", (s * .1285, .08, -.106), (s * -.2, 0, -1), .012, .110, 201 + s)]
LOW = dict(DEV=.0008)
DENSE = {"body": .95, "wing_L": .32, "back_L": .25, "core_L": .32, "rack": .6, "bomb_0": 1.1, "engine": .9}
NOTES = dict(aim=AIM, wings=wings, surfaces=surfaces, surfaces_how="turn a flap or aileron by degrees about `axis`: above 0 the trailing edge goes down. The jacks follow by `aim`", fans=fans, doors=dict(axis=[0, 0, 1], open=dict(door_L=-100, door_R=100)),
             rack=dict(axis=[0, 0, 1], step=60, bombs=[f"part_bomb_{i + 1}" for i in range(6)], how="a bomb falls when it hangs lowest; then the rack turns by one step. glow_bomb_N is the red ring of part_bomb_N"))


def prepare(high, lo, piv):
    """Inner sides that lie on something: gone where they never show, with little picture where they do once a piece is off or through a gap."""
    level = lambda p, m: abs(p.normal.z) > .6  # noqa: E731
    for _, k in SIDES:
        shed(lo["skin_" + k], lo["wing_" + k], .022)
        shed(lo["outer_" + k], lo["outer_" + k], .022, False, lambda p, m: level(p, m) and m != "graphite")
        lo["back_" + k] = shed(lo["belly_" + k], lo["wing_" + k], .022, True)
        lo["core_" + k] = shed(lo["outer_" + k], lo["outer_" + k], .022, True, lambda p, m: level(p, m) and m == "graphite", .75)
        also(high, "back_" + k, "belly_" + k, piv)
        also(high, "core_" + k, "outer_" + k, piv)
    # the two halves of the hull lie 4 mm apart: here they touch, and the picture shows the seam
    ob = lo["body"]
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    names = [m.name.split(".")[0] for m in ob.data.materials]
    tops = [f for f in bm.faces if f.normal.z > .98 and names[f.material_index] == "belly" and abs(f.calc_center_median().x) < .12 and abs(f.calc_center_median().z) < .05]
    ends = [f for f in bm.faces if f.normal.z < -.98 and names[f.material_index] == "shell" and abs(f.calc_center_median().z) < .05]
    for v in {v for f in tops for v in f.verts}:
        v.co.z += .004 * r._lin(r.FST, v.co.y)[1]
    bmesh.ops.delete(bm, geom=tops + ends, context="FACES")
    bm.to_mesh(ob.data)
    bm.free()
    shed(lo["body"], lo["body"], .024, False, lambda p, m: m == "glass", .9)
