"""CONGER for the game: the mud eel, a chain of five sections behind a head. Break an amber joint and all behind it comes off: see `splits` in the .json. See ready.py."""
import math

import bmesh
from mathutils import Matrix, Vector

import rk
rk.TURNING = True
import r_conger as r  # noqa: E402
from gtools import MIRROR, X, Y, Z, also, bar, drum, shed, slab  # noqa: E402

V, N, K, YJ, HJ, LEN, SR, GAP, Y0, H = Vector, r.N, r.K, r.YJ, r.HJ, r.LEN, r.SR, r.GAP, r.Y0, r.H
SIDES = ((1, "L"), (-1, "R"))
TURNS = (2.7, 2.6, 2.4, 2.2, 2.0)
EYE = V((0, Y0 - .580, H + .031))


def spine(i, q):
    """The middle of section i, q from 0 (its joint) to 1 (the next)."""
    return V((0, YJ[i - 1], HJ[i - 1])).lerp(V((0, YJ[i], HJ[i])), q)


def ends(i, s):
    """The two ends of a screw, and its radius."""
    x, z = s * .130 * (K[i - 1] + K[i]) / 2, SR[i - 1] + .008
    return V((x, YJ[i - 1] + GAP + .050, z)), V((x, YJ[i] - GAP - .050, z)), SR[i - 1]


def grown(at, to, f):
    """Moves what stands at one place to another and sizes it on the way."""
    return Matrix.Translation(to) @ Matrix.Diagonal((*f, 1)) @ Matrix.Translation(-V(at))


J = [V((0, YJ[i], HJ[i])) for i in range(N)]            # the amber joints
JOINTS = [("root", None, (0, 0, 0)), ("body", "root", "head"), ("head", "body", "head"), ("eye", "head", tuple(EYE)), ("lamp", "head", tuple(EYE)), ("muzzle_arc", "head", (0, Y0 - .605, H - .058)), ("smoke", "body", (0, Y0 - .1, H + .15))]
MESHES = {"body": ("", ""), "head": ("body_head", "head"), "tail": ("part_tail", "tail"), "prop": ("part_prop", "prop"), "fins": ("body_seg_3", "seg_3")}
GLOW, LAMP, RED = {"head": ("glow_arc", "head")}, {"head": ("eye_lamp", "head")}, {"glow_arc"}
SHARE, SCARS, splits = [], [], {}
HITS = [bar("body", "head", (0, Y0 - .06, H + .030), (0, Y0 - .35, H + .025), .37, .27), bar("body", "head", (0, Y0 - .35, H + .020), (0, Y0 - .61, H + .010), .26, .19)]
for s, k in SIDES:
    hj, el, tip = V((s * .118, Y0 - .43, H - .055)), V((s * .173, Y0 - .565, H - .059)), V((s * .040, Y0 - .80, H - .062))
    JOINTS += [("jaw_" + k, "head", "jaw_" + k), ("spark_" + k, "jaw_" + k, tuple(tip))]
    MESHES["jaw_" + k] = ("part_jaw_" + k, "jaw_" + k)
    HITS += [bar("part_jaw_" + k, "jaw_" + k, hj, el, .06, .06), bar("part_jaw_" + k, "jaw_" + k, el, tip, .045, .045)]
    SCARS.append(("part_jaw_" + k, "head", tuple(hj + V((s * .012, 0, 0))), (s, -.5, 0), .030, .034, 211 + s))
SHARE.append(("jaw_L", "jaw_R", MIRROR))
rows = []
for i in range(1, N + 1):
    S, up = f"seg_{i}", f"seg_{i - 1}" if i > 1 else "body"
    j, m = J[i - 1], (K[i - 1] + K[i]) / 2
    JOINTS += [(S, up, S), (f"torn_{i}", up, tuple(j - Y * .06))]
    MESHES.update({S: (f"body_seg_{i}", S), f"weak_joint_{i}": (f"part_joint_{i}", S)})
    GLOW[f"weak_joint_{i}"] = (f"weak_joint_{i}", S)
    a = 1 if i < 4 else 4                               # twelve bars round the first three, nine round the others
    if i != a:
        f = K[i - 1] / K[a - 1]
        SHARE.append((f"weak_joint_{a}", f"weak_joint_{i}", grown(J[a - 1], j, (f, 1, f))))
    HITS += [drum(f"weak_joint_{i}", S, j - Y * .046, j + Y * .046, .112 * K[i - 1]), bar("body", S, spine(i, 0) + V((0, GAP, .028)), spine(i, 1) + V((0, -GAP, .028)), .345 * m, .245 * m)]
    for s, k in SIDES:
        n = f"screw_{i}{k}"
        a, b, q = ends(i, s)
        JOINTS.append((n, S, n))
        MESHES[n] = ("part_" + n, n)
        src = {3: 2, 5: 4}.get(i, i)                    # nearly the same screw, only smaller
        if (src, s) != (i, 1):
            c, d, w = ends(src, 1)
            SHARE.append((f"screw_{src}L", n, (Matrix.Identity(4) if s > 0 else MIRROR) @ grown((c + d) / 2, (V((abs(a.x), a.y, a.z)) + V((abs(b.x), b.y, b.z))) / 2, (q / w, (b - a).length / (d - c).length, q / w))))
        HITS.append(drum("part_" + n, n, a, b, q * .96))
        SCARS.append(("part_" + n, S, tuple(a - Y * .012), (0, 1, 0), .034 * m, .034 * m, 220 + i * 2 + (s > 0)))
    back = J[i - 1] + Y * (GAP + .004)
    front = J[i - 1] - Y * ((GAP if i > 1 else .062) + .004)
    SCARS += [(f"weak_joint_{i}", up, tuple(front + V((0, 0, .022 * K[i - 1]))), (0, 1, 0), .098 * K[i - 1], .080 * K[i - 1], 240 + i), (f"weak_joint_{i}", S, tuple(back + V((0, 0, .022 * K[i - 1]))), (0, -1, 0), .098 * K[i - 1], .080 * K[i - 1], 250 + i)]
    rows.append((S, [f"body_seg_{i}", f"part_screw_{i}L", f"part_screw_{i}R"]))
for i, t, w in ((2, "A", 1.06), (4, "B", .86)):
    n, m = f"part_gun_{i}", (K[i - 1] + K[i]) / 2
    c = V((0, YJ[i - 1] + GAP + (LEN[i - 1] - 2 * GAP) * .51, (HJ[i - 1] + HJ[i]) / 2 + .150 * m))
    g = c + Z * .062 * w
    end = -.360 if i == 2 else -.340
    JOINTS += [("turret_" + t, f"seg_{i}", "mount_" + n), ("gun_" + t, "turret_" + t, n)] + ([(f"muzzle_{t}{k}", "gun_" + t, tuple(g + V((s * .022, end, -.004)))) for s, k in SIDES] if i == 2 else [("muzzle_" + t, "gun_" + t, tuple(g + V((0, end, 0))))])
    MESHES.update({"mount_" + n: ("body_turret_" + t, "turret_" + t), n: ("part_gun_" + t, "gun_" + t)})
    HITS += [slab("part_gun_" + t, "gun_" + t, g + Y * .005, X, Y, (.165, .245, .085)) if i == 2 else slab("part_gun_" + t, "gun_" + t, g + V((.010, .0, 0)), X, Y, (.115, .175, .072)), bar("part_gun_" + t, "gun_" + t, g - Y * .10, g + Y * end, .080 if i == 2 else .045, .038)]
    SCARS.append(("part_gun_" + t, "turret_" + t, tuple(c + Z * .028), (0, -.15, 1), .036 * w, .036 * w, 260 + i))
    rows[i - 1][1].extend(["body_turret_" + t, "part_gun_" + t])
y, h = YJ[N], HJ[N]
JOINTS += [("tail", f"seg_{N}", "tail"), ("prop", "tail", "prop")]
HITS += [bar("part_tail", "tail", (0, y - .06, h - .005), (0, y + .18, h - .020), .11, .10), drum("part_tail", "tail", (0, y + .18, h - .022), (0, y + .25, h - .022), .080), slab("part_tail", "tail", (0, y + .115, h + .125), X, Y + Z * .55, (.03, .20, .24))]
SCARS.append(("part_tail", f"seg_{N}", (0, y - GAP + .002, h + .01), (0, 1, 0), .075, .062, 271))
rows[-1][1].extend(["part_tail", "part_prop"])
for i in range(1, N + 1):
    splits[f"weak_joint_{i}"] = dict(joint=f"seg_{i}", also_gone=f"part_joint_{i}", comes_off=[p for j, (_, q) in enumerate(rows[i - 1:]) for p in ([f"part_joint_{i + j}", f"weak_joint_{i + j}"] if j else []) + q])
LOW = dict(DEV=.0009)
DENSE = {"fins": .25, "head": 1.25, "jaw_L": 1.1, "part_gun_2": 1.2, "part_gun_4": 1.2, "screw_1L": .75, "screw_2L": .85, "screw_4L": .85}
NOTES = dict(splits=splits, splits_how="the first section in the list and all joints below it become a body of their own, limp; what is in front of it goes on. The torn mounts on those joints go with it; only the one on torn_N stays",
             screws=dict(axis=[0, 0, 1], turns=dict(L=1, R=-1), lead=[round((LEN[i] - 2 * GAP - .1) * .92 / TURNS[i], 3) for i in range(N)], how="metres that each pair would bore forwards in one turn, sections 1 to 5"),
             jaws=dict(axis=[0, 1, 0], open=dict(L=12, R=-12), shut=dict(L=-8, R=8)),
             sink=dict(depth=r.SINK, neck=r.LIFT, how="metres that the whole stands in the mud; the head is carried `neck` higher"))


def _flight(ob, i):
    """The thread of a screw in twenty steps a turn, square at its edge."""
    a, b, q = ends(i, 1)
    a, b, r0, L, turns = a - ob.location, b - ob.location, q * .50, (b - a).length, TURNS[i - 1]
    steel = [m.name.split(".")[0] for m in ob.data.materials].index("steel")
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.material_index == steel], context="FACES")
    m = rk.frame(a, b)
    k = int(turns * 20)
    rings = []
    for j in range(k + 1):
        t = j / k
        w = 2 * math.pi * turns * t
        e = min(1, min(t, 1 - t) / .10)
        ro = r0 * .7 + (q - r0 * .7) * (e * (2 - e))
        rings.append([bm.verts.new(m @ V((math.cos(w) * p, math.sin(w) * p, L * (.04 + .92 * t) + o))) for p, o in ((r0 * .55, -.011), (ro, -.0035), (ro, .0035), (r0 * .55, .011))])
    new = [bm.faces.new(rings[0]), bm.faces.new(rings[-1])] + [bm.faces.new((c[j], c[j + 1], d[j + 1], d[j])) for c, d in zip(rings, rings[1:]) for j in range(3)]
    for f in new:
        f.material_index, f.smooth = steel, True
    bmesh.ops.recalc_face_normals(bm, faces=new)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.set_sharp_from_angle(angle=math.radians(40))


def prepare(high, lo, piv):
    for i in range(1, N + 1):
        _flight(lo[f"screw_{i}L"], i)
    lo["fins"] = shed(lo["seg_3"], lo["seg_3"], .02, True, lambda p, m: abs(p.normal.y) > .9, .5)      # only their rims show
    also(high, "fins", "seg_3", piv)
