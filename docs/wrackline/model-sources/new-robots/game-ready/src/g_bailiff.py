"""BAILIFF for the game: the dock-breaker on two legs. Either arm comes off above the elbow, with its weapon. See ready.py."""
import math

import bmesh
from mathutils import Matrix, Vector

import rk
rk.TURNING = True
import r_bailiff as r  # noqa: E402
from fit import around, broken, game, obox, turned  # noqa: E402

V = Vector
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))
SIDES = ((1, "L"), (-1, "R"))
SH = r.SH
GUN = V((-.93, .06, 1.96))                              # middle of the cannon
D, U = V((0, -1, -.16)).normalized(), V((0, -.16, 1)).normalized()      # way the pile runs, and up across it
PILE = V((.96, .10, 1.86))
# both arms part at the seam in the middle of the upper arm: (line the arm is built on, half its width and depth there)
ARM = {"L": (V((SH.x + .06, SH.y, SH.z - .10)), V((.95, .16, 1.98)), .090, .124), "R": (V((-SH.x - .06, SH.y, SH.z - .10)), V((-.93, .13, 2.03)), .082, .114)}
CUT = .55


def at(k, t):
    a, b = ARM[k][:2]
    return a.lerp(b, t)


def pile(f, z=0.):
    return PILE + D * f + U * z


JOINTS = [("root", None, (0, 0, 0)), ("body", "root", "pelvis"), ("torso", "body", "body"), ("head", "torso", "head"), ("eye", "head", (.036, -.476, 2.801)), ("lamp", "head", (.036, -.476, 2.801)),
          ("core", "torso", "weak_core"), ("smoke", "torso", (0, .47, 2.72))]
MESHES = {"pelvis": ("body_pelvis", "body"), "body": ("body_core", "torso"), "head": ("part_head", "head"), "weak_core": ("body_cage", "core"),
          "part_cannon": ("part_cannon", "cannon"), "recoil": ("part_cannon_barrel", "recoil"), "part_driver": ("part_driver", "driver"), "pile": ("part_pile", "pile")}
GLOW, LAMP = {"weak_core": ("weak_core", "core")}, {"head": ("eye_lamp", "head")}
SHARE, SCARS, AIM = [], [], []
HITS = [("body", "body", "box", (0, .03, 1.61), (.46, .62, .30)), ("body", "body", "disc", (0, .05, 1.79), (.47, .47, .08)),
        ("body", "torso", "disc", (0, .03, 2.0), (.62, .54, .24)), ("body", "torso", "box", (0, .045, 2.37), (.96, .66, .48)), ("body", "torso", "box", (0, -.36, 2.39), (.64, .20, .44)), ("body", "torso", "box", (0, -.56, 2.36), (.22, .40, .60)),
        ("body", "torso", "box", (0, .43, 2.41), (.58, .16, .54)), ("weak_core", "core", "box", (0, .555, 2.40), (.44, .09, .43), [-9.8, 0, 0])]

for s, k in SIDES:
    o = "driver" if s > 0 else "cannon"                 # what this arm carries
    JOINTS += [("shoulder_" + k, "torso", "shoulder_" + k), ("arm_" + k, "shoulder_" + k, "part_arm_" + k), ("torn_" + k, "arm_" + k, tuple(at(k, CUT))), (o, "arm_" + k, "part_" + o),
               (f"ram_elbow_{k}_a", "arm_" + k, f"ram_elbow_{k}_a"), (f"ram_elbow_{k}_b", o, f"ram_elbow_{k}_b")]
    MESHES.update({"shoulder_" + k: ("body_shoulder_" + k, "shoulder_" + k), "plate_pauldron_" + k: ("plate_pauldron_" + k, "shoulder_" + k), "part_arm_" + k: ("body_arm_" + k, "arm_" + k), "fore_" + k: ("part_arm_" + k, "arm_" + k),
                   f"ram_elbow_{k}_a": (f"body_ram_elbow_{k}_a", f"ram_elbow_{k}_a"), f"ram_elbow_{k}_b": (f"part_ram_elbow_{k}_b", f"ram_elbow_{k}_b")})
    AIM.append([f"ram_elbow_{k}_a", f"ram_elbow_{k}_b"])
    d = (ARM[k][1] - ARM[k][0]).normalized()
    SCARS += [("part_arm_" + k, "arm_" + k, tuple(at(k, CUT) - d * .006), tuple(d), ARM[k][2], ARM[k][3], 121 + s),
              ("plate_pauldron_" + k, "shoulder_" + k, (s * SH.x, -.10, 2.738), (0, -.2, 1), .052, .020, 131 + s), ("plate_pauldron_" + k, "shoulder_" + k, (s * SH.x, .16, 2.738), (0, .2, 1), .052, .020, 135 + s),
              ("plate_deck_" + k, "torso", (s * .27, -.13, 2.668), (s * .2, 0, 1), .060, .046, 141 + s), ("plate_deck_" + k, "torso", (s * .27, .20, 2.700), (0, .2, 1), .045, .034, 145 + s)]
    MESHES["plate_deck_" + k] = ("plate_deck_" + k, "torso")
    for i, z in ((1, 2.52), (2, 2.28)):
        MESHES[f"plate_chest_{k}_{i}"] = (f"plate_chest_{k}_{i}", "torso")
        SCARS.append((f"plate_chest_{k}_{i}", "torso", (s * .235, -.408 if i == 1 else -.443, z), (0, -1, .45 if i == 1 else -.3), .060, .040, 151 + 2 * i + s))
    # legs
    P = [V((p.x * s, p.y, p.z)) for p in (r.HIP, r.KNEE, r.HOCK, r.FOOT)]
    for n, on, part in (("thigh_", "body", "thigh_"), ("shin_", "thigh_", "shin_"), ("hock_", "shin_", "foot_"), ("toes_", "hock_", "toes_")):
        JOINTS.append((n + k, on + k if on != "body" else on, part + k))
        MESHES[part + k] = ("body_" + n + k, n + k)
    JOINTS.append(("foot_" + k, "toes_" + k, (P[3].x, -.05, 0)))
    MESHES.update({"hip_" + k: ("body_pelvis", "body"), "plate_thigh_" + k: ("plate_thigh_" + k, "thigh_" + k), "plate_knee_" + k: ("plate_knee_" + k, "shin_" + k)})
    for n, a, b in (("knee", "thigh_", "shin_"), ("hock", "shin_", "hock_"), ("toes", "hock_", "toes_")):
        for h, on in (("a", a), ("b", b)):
            q = f"ram_{n}_{k}_{h}"
            JOINTS.append((q, on + k, q))
            MESHES[q] = ("body_" + q, q)
            if s < 0:
                SHARE.append((f"ram_{n}_L_{h}", q, MIRROR))
        AIM.append([f"ram_{n}_{k}_a", f"ram_{n}_{k}_b"])
    if s < 0:
        SHARE += [(n + "L", n + "R", MIRROR) for n in ("hip_", "thigh_", "shin_", "foot_", "toes_", "plate_knee_", "shoulder_", "plate_pauldron_", "plate_deck_")]
    a, b = P[0] + X * s * .085, P[1] + X * s * .02
    SCARS += [("plate_thigh_" + k, "thigh_" + k, tuple(a.lerp(b, .27) + X * s * .100), (s, 0, 0), .070, .052, 161 + s), ("plate_knee_" + k, "shin_" + k, tuple(P[1] - Y * .118), (0, -1, 0), .080, .058, 171 + s)]
JOINTS += [("recoil", "cannon", "recoil"), ("muzzle", "recoil", tuple(GUN + V((0, -1.98, .012)))), ("pile", "driver", "pile"), ("pile_tip", "pile", tuple(pile(1.59)))]
SCARS.append(("part_head", "torso", (0, -.18, 2.752), (0, 0, 1), .105, .100, 181))

LOW = dict(DEV=.0011)
DENSE = {"body": .9, "head": 1.3, "part_cannon": 1.1, "recoil": 1.1, "plate_knee_L": 1.1, "plate_thigh_L": 1.2, "plate_thigh_R": 1.2, "pelvis": .85, "hip_L": .5, "shoulder_L": .8, "weak_core": .7}
NOTES = dict(aim=AIM,
             arms={w: dict(pieces=[f"part_arm_{k}", *ps, f"part_ram_elbow_{k}_b"], comes_loose_as="one", stays=[f"body_arm_{k}", f"body_ram_elbow_{k}_a"], then_hangs=f"ram_elbow_{k}_a")
                   for w, k, ps in (("cannon", "R", ["part_cannon", "part_cannon_barrel"]), ("driver", "L", ["part_driver", "part_pile"]))},
             slides=[dict(joint="recoil", along=[0, 0, 1], shortest=0, longest=.16, what="the barrel after a shot"), dict(joint="pile", along=[round(c, 4) for c in game(D)], shortest=0, longest=.26, what="the blow of the pile driver")],
             poses=dict(
                 stand={j: dict(turn=turned(t)) for j, t in dict(torso=(4, 0, -9), arm_R=(4, 24, -34), cannon=(-12, -20, 0), arm_L=(20, -8, 4), driver=(-24, 0, 0), head=(0, 0, -8)).items()},
                 kneels_on_R=dict(body=dict(move=[0, -.835, .10]), **{j: dict(turn=turned(t)) for j, t in dict(torso=(10, -8, -10), head=(4, 0, -10), thigh_R=(26, 0, 0), shin_R=(10, 0, -5), hock_R=(92, 0, 0), toes_R=(24, 0, 0),
                                                                                                    thigh_L=(-89, 0, 0), shin_L=(53.3, 0, 0), hock_L=(1.8, 0, 0), toes_L=(34, 0, 0), arm_L=(20, -8, 4), driver=(-24, 0, 0)).items()})),
             poses_how="degrees about the joint's own axes, one after the other; for the left knee swap L and R and turn y and z the other way")


def prepare(high, lo, piv):
    for P in (high, lo):
        for k in "LR":
            P["fore_" + k] = broken(P["part_arm_" + k], at(k, CUT), ARM[k][1] - ARM[k][0])
            piv["fore_" + k] = piv["part_arm_" + k]
    for P in (high, lo):                                # the back of the knee plate is folded across its middle; left to itself, each version would fold it another way
        bm = bmesh.new()
        bm.from_mesh(P["plate_knee_L"].data)
        f = max((f for f in bm.faces if f.normal.y > .9), key=lambda f: f.calc_area())
        bmesh.utils.face_split(f, *(max(f.verts, key=lambda v: v.co.x * o - abs(v.co.z) * 3) for o in (1, -1)))
        bm.to_mesh(P["plate_knee_L"].data)
        bm.free()
    # the shoulder plate is dark inside, where the frame of its panel gaps comes through the shell in ragged patches
    me = high["plate_pauldron_L"].data
    dark = next(i for i, m in enumerate(me.materials) if m.name.startswith("graphite"))
    c = V((0, .03, 2.42)) - high["plate_pauldron_L"].location
    for f in me.polygons:
        if f.normal.y * (f.center.y - c.y) + f.normal.z * (f.center.z - c.z) < 0:
            f.material_index = dark
    ends = {n: [V((p.x, p.y, p.z)) for p in q] for n, q in dict(thigh=(r.HIP, r.KNEE), shin=(r.KNEE, r.HOCK), foot=(r.HOCK, r.FOOT)).items()}
    for s, k in SIDES:
        m = lambda v: V((v[0] * s, v[1], v[2]))  # noqa: E731
        for i in (1, 2):
            n = f"plate_chest_{k}_{i}"
            HITS.append(around(n, "torso", lo[n], V((s * .36, .22, 0)), V((0, .13, .225 if i == 1 else -.225)), trim=.5))
        HITS.append(around("plate_deck_" + k, "torso", lo["plate_deck_" + k], X, Y, trim=.5))
        HITS.append(around("plate_pauldron_" + k, "shoulder_" + k, lo["plate_pauldron_" + k], X, Y, trim=.5))
        HITS.append(("body", "shoulder_" + k, "wheel", m(SH), (.27, .39, .39)))
        HITS.append(around("body", "arm_" + k, lo["part_arm_" + k], X, ARM[k][1] - ARM[k][0], lambda p: p[:, 1] < .24, 1))
        HITS.append(around("part_arm_" + k, "arm_" + k, lo["fore_" + k], X, ARM[k][1] - ARM[k][0]))
        for n, j in (("thigh", "thigh_"), ("shin", "shin_"), ("foot", "hock_")):
            a, b = (m(v) for v in ends[n])
            d = (b - a).normalized()
            w = d.cross(X)
            # without the lugs that carry the rams
            HITS.append(around("body", j + k, lo[f"{n}_{k}"], X, d, lambda p: abs((p - a) @ w) < (.20 if n == "thigh" else .14 if n == "shin" else .105), 1))
        HITS.append(around("body", "toes_" + k, lo["toes_" + k], X, Y, lambda p: p[:, 2] < .13, 1))
        HITS.append(around("plate_thigh_" + k, "thigh_" + k, lo["plate_thigh_" + k], X, m(r.KNEE) - m(r.HIP), trim=0))
        HITS.append(around("plate_knee_" + k, "shin_" + k, lo["plate_knee_" + k], X, Z, trim=.5))
    HITS.append(around("part_head", "head", lo["head"], X, Y, trim=.5))
    c = lo["part_cannon"]
    HITS.append(around("part_cannon", "cannon", c, X, Y, lambda p: (p[:, 2] > 1.80) & (p[:, 2] < 2.13)))
    HITS.append(("part_cannon", "cannon", "wheel", tuple(GUN + V((0, .10, -.215))), (.24, .33, .33)))
    HITS.append(around("part_cannon", "recoil", lo["recoil"], X, Y, lambda p: p[:, 1] > -1.0))
    HITS.append(around("part_cannon", "recoil", lo["recoil"], X, Y, lambda p: p[:, 1] < -1.0, .5))
    HITS.append(obox("part_driver", "driver", pile(-.10), X, D, (.40, .98, .40)))
    HITS.append(obox("part_driver", "driver", pile(.72, .222), X, D, (.10, .60, .076)))
    HITS.append(obox("part_driver", "driver", pile(.72, -.222), X, D, (.10, .60, .076)))
    HITS.append(obox("part_driver", "driver", pile(1.04), X, D, (.364, .13, .52)))
    HITS.append(obox("part_pile", "pile", pile(.78), X, D, (.16, .50, .16)))
    HITS.append(obox("part_pile", "pile", pile(1.28), X, D, (.24, .24, .23)))
    HITS.append(obox("part_pile", "pile", pile(1.50), X, D, (.13, .20, .12)))
