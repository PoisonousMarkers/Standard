"""HERON for the game: the perching sniper. Joints stand as in flight, wings spread and vanes flat; `folds` in the .json shuts them. See ready.py."""
import math

from mathutils import Matrix, Vector

import rk
rk.TURNING = True
import r_heron as r  # noqa: E402
from gtools import MIRROR, X, Z, axis, bar, drum, halves, slab  # noqa: E402

V, q, F, U, CD = Vector, r.q, r.F, r.U, r.CD
CUT = .355                                              # where the shin parts: the gap in its shell, a third of the way down
RZ, TIP = -.020, 1.46                                   # the rail over the body's axis, and its end
SIDES = ((1, "L"), (-1, "R"))
CAP = q(0, *r.CAP)
EYE = q(.036, .455, .202)
COILS = [.515 + i * .088 for i in range(9)]


def wide(f):
    return 1 - (f - .5) * .46


def leg(s):
    return [V((p.x * s, p.y, p.z)) for p in (r.HIP, r.KNEE, r.HOCK, r.FOOT)]


def coil(i):
    """Puts the first winding on the place of another: they only get thinner."""
    k = wide(COILS[i]) / wide(COILS[0])
    m = Matrix((X, F, U)).transposed().to_4x4()
    a, b = (Matrix.Translation(q(0, COILS[j], RZ)) for j in (0, i))
    return b @ m @ Matrix.Diagonal((k, 1, k, 1)) @ m.inverted() @ a.inverted()


JOINTS = [("root", None, (0, 0, 0)), ("body", "root", "body"), ("head", "body", "head"), ("eye", "head", tuple(EYE)), ("lamp", "head", tuple(EYE)), ("rail", "body", "rail"), ("muzzle", "rail", tuple(q(0, TIP, RZ))),
          ("core", "body", "weak_cap"), ("smoke", "body", tuple(q(0, -.30, .10)))]
MESHES = {"body": ("body_core", "body"), "head": ("part_head", "head"), "rail": ("part_rail", "rail"), "weak_cap": ("body_cage", "core")}
GLOW, LAMP = {"weak_cap": ("weak_core", "core")}, {"head": ("eye_lamp", "head")}
SHARE, SCARS, MULTI = [], [], {"part_vanes_L", "part_vanes_R"}
for i in range(9):
    MESHES[f"coil_{i}"] = (f"part_coil_{i + 1}", "rail")
    if i:
        SHARE.append(("coil_0", f"coil_{i}", coil(i)))
HITS = [slab("body", "body", q(0, .17, .0), X, F, (.27, .62, .25)), slab("body", "body", q(0, -.30, .02), X, F, (.18, .34, .16)), drum("weak_core", "core", CAP, CAP + CD * .29, .086),
        slab("body", "core", CAP + CD * .47, X, CD, (.27, .26, .02)), slab("part_head", "head", q(0, .325, .222), X, F, (.17, .27, .125)), slab("part_head", "head", q(0, .365, .216), X, F, (.27, .13, .055)),
        slab("part_rail", "rail", q(0, .78, RZ - .004), X, F, (.088, .62, .125)), slab("part_rail", "rail", q(0, 1.275, RZ), X, F, (.056, .37, .078))]
SCARS = [("part_rail", "body", tuple(q(0, .505, RZ)), tuple(F), .050, .056, 111), ("part_head", "body", tuple(q(0, .335, .128)), tuple(U), .040, .040, 113)]
folds, pieces = {}, {}
for s, k in SIDES:
    P, W = r.PIV[k], "wing_" + k
    ax, an = r._fold(s)
    ax = Vector(ax)
    out = ax * (1 if ax.x * s > 0 else -1)              # the hinge, away from the body
    w = lambda a, b, u=0.: P + X * s * a + F * b + U * u  # noqa: E731, B023
    JOINTS.append((W, "body", W))
    MESHES[W] = ("part_wing_" + k, W)
    folds[W] = dict(axis=axis(ax), degrees=round(math.degrees(an), 2))
    for i in range(len(r.VANES)):
        n = f"vane_{k}{i}"
        JOINTS.append((f"vane_{k}_{i + 1}", W, n))
        MESHES[n] = ("part_vanes_" + k, f"vane_{k}_{i + 1}")
    for n, _, _, _ in r.FANS:
        JOINTS.append((f"fan_{k}{n}", W, f"rotor_{k}{n}"))
        MESHES[f"rotor_{k}{n}"] = (f"part_fan_{k}{n}", f"fan_{k}{n}")
    a, b, c, d = leg(s)
    at = b.lerp(c, CUT)
    JOINTS += [("torn_wing_" + k, "body", tuple(P - out * .03)), ("thigh_" + k, "body", "thigh_" + k), ("shin_" + k, "thigh_" + k, "shin_" + k), ("torn_leg_" + k, "shin_" + k, tuple(at)), ("shank_" + k, "shin_" + k, "foot_" + k),
               ("toes_" + k, "shank_" + k, "toes_" + k), ("foot_" + k, "toes_" + k, (d.x, d.y, 0))]
    MESHES.update({"thigh_" + k: ("body_thigh_" + k, "thigh_" + k), "shin_" + k: ("body_shin_" + k, "shin_" + k), "stump_" + k: ("part_leg_" + k, "shin_" + k), "foot_" + k: ("part_shank_" + k, "shank_" + k), "toes_" + k: ("part_toes_" + k, "toes_" + k)})
    if s < 0:
        SHARE += [(n + "L", n + "R", MIRROR) for n in ("wing_", "thigh_", "shin_", "stump_", "foot_", "toes_")] + [(f"vane_L{i}", f"vane_R{i}", MIRROR) for i in range(len(r.VANES))] + [("rotor_L" + n, "rotor_R" + n, MIRROR) for n in "FB"]
    pw, pl = "part_wing_" + k, "part_leg_" + k
    HITS += [drum("body", "body", P - out * .080, P - out * .025, .066), drum(pw, W, P - out * .025, P + out * .070, .060), slab(pw, W, w(.325, -.19, .015), X, F, (.51, .50, .095)), slab(pw, W, w(.755, -.18, .015), X, F, (.35, .40, .095)),
             slab(pw, W, w(1.09, -.33, .0), X * s * .37 + F * .93, X * s * .93 - F * .37, (.32, .46, .03)),
             bar("body", "thigh_" + k, a + X * s * .030, b + X * s * .004, .085, .135), bar("body", "shin_" + k, b, at, .095, .115), bar(pl, "shin_" + k, at, c, .070, .110), bar(pl, "shank_" + k, c, c.lerp(d, .66), .075, .085), bar(pl, "shank_" + k, c.lerp(d, .66), d, .055, .055),
             slab(pl, "toes_" + k, V((d.x, d.y - .045, .035)), X, -V((0, 1, 0)), (.30, .50, .07))]
    e = (c - b).normalized()
    SCARS += [(pw, "body", tuple(P - out * .030), tuple(out), .056, .056, 121 + s), (pl, "shin_" + k, tuple(at + e * .001), tuple(e), .039, .058, 131 + s)]
    pieces[k] = (dict(pieces=[pw, "part_vanes_" + k, f"part_fan_{k}F", f"part_fan_{k}B"], comes_loose_as="one"), dict(pieces=[pl, "part_shank_" + k, "part_toes_" + k], comes_loose_as="one", stays="body_shin_" + k))
LOW = dict(DEV=.0008, THIN=.0125)
CHARGE = {f"part_coil_{i + 1}" for i in range(9)}
SCALE = {"coil_0": 1.014}                                 # clear of the rail it sits on, whose faces lie in the same planes
DENSE = {"coil_0": 1.2, "head": 1.4, "rail": 1.15, "stump_L": .9, "vane_L6": .9}
NOTES = dict(wings={k: v[0] for k, v in pieces.items()}, legs={k: v[1] for k, v in pieces.items()}, folds=folds, folds_how="turn a wing joint by `degrees` about `axis` (its own, as at rest) and it lies shut along the back; 0 is spread",
             vanes=dict(axis=[1, 0, 0], shut=r.VSHUT, open=r.VOPEN, how="degrees about x: shut while folded, open in flight, never 0 for long"), fan_axis=axis(U),
             charge=dict(pieces=[f"part_coil_{i + 1}" for i in range(9)], how="make them glow one after another from 1 (at the body) to 9 (at the muzzle); they belong to part_rail"))


def prepare(high, lo, piv):
    for P in (high, lo):
        for s, k in SIDES:
            _, b, c, _ = leg(s)
            P["stump_" + k] = halves(P["shin_" + k], b.lerp(c, CUT), c - b)
            piv["stump_" + k] = piv["shin_" + k]
