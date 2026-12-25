"""MANTLET for the game: the tracked assault shield. Its belts really run: see `tracks` in the .json. See ready.py."""
import math

from mathutils import Matrix, Vector

import rk
rk.TURNING = True
import r_mantlet as r  # noqa: E402

V = Vector
MIRROR = Matrix.Diagonal((-1, 1, 1, 1))
X, Y, Z = V((1, 0, 0)), V((0, 1, 0)), V((0, 0, 1))
GZ, TX, TW = r.GZ, r.TX, r.TW
SIDES = ((1, "L"), (-1, "R"))
gun = V((0, -.07, GZ))


def game(v):
    return V((-v[0], v[2], v[1]))


def plate(part, joint, at, ax, ay, az, size):
    """Hit box on any three axes (sideways, along, out), given in the kit's space."""
    x, y, z = game(ax).normalized(), game(az).normalized(), game(ay).normalized()      # the game's box is sized (x, up, along)
    if x.cross(y).dot(z) < 0:
        x = -x
    turn = [math.degrees(math.asin(max(-1, min(1, -z.y)))), math.degrees(math.atan2(z.x, z.z)), math.degrees(math.atan2(x.y, y.y))]
    return (part, joint, "box", tuple(at), size, [round(a, 1) for a in turn])


def on_row(part, row, s, x0, x1, z0, z1, h0, h1):
    """Hit box on an armour plane of the shield."""
    n = r.FN(row, s)
    a, b, c = r.F(row, s, x0, z0), r.F(row, s, x1, z0), r.F(row, s, x0, z1)
    ax = (b - a)
    ay = n.cross(ax).normalized()
    up = abs((c - a).dot(ay))
    m = (r.F(row, s, (x0 + x1) / 2, (z0 + z1) / 2, (h0 + h1) / 2))
    return plate(part, "shield", m, ax, ay, n, (ax.length, up, h1 - h0))


def frame(a, b, u):
    d = (b - a).normalized()
    return Matrix((X, d, u)).transposed().to_4x4() @ Matrix.Identity(4) if False else Matrix.Translation((a + b) / 2) @ Matrix((X, d, u)).transposed().to_4x4()


JOINTS = [("root", None, (0, 0, 0)), ("body", "root", "body"), ("turret", "body", "gun_yaw"), ("gun", "turret", "part_gun"), ("muzzle_L", "gun", (.042, -1.45, GZ)), ("muzzle_R", "gun", (-.042, -1.45, GZ)),
          ("shield", "body", "shield"), ("visor", "shield", "visor"), ("eye", "visor", (0, -.753, 1.592)), ("lamp", "visor", (0, -.753, 1.592)), ("core", "body", "weak_core"), ("smoke", "body", (0, .55, .65))]
MESHES = {"body": ("body_core", "body"), "gun_yaw": ("body_turret", "turret"), "part_gun": ("part_gun", "gun"), "shield": ("body_shield", "shield"), "visor": ("part_visor", "visor"), "weak_core": ("body_cage", "core")}
GLOW, LAMP = {"weak_core": ("weak_core", "core")}, {"visor": ("eye_lamp", "visor")}
SHARE, SCARS, MULTI = [], [], {"part_track_L", "part_track_R"}
HITS = [("body", "body", "box", (0, .06, .415), (.88, 1.36, .39)), ("body", "body", "box", (0, -.03, .70), (.36, .80, .19)), ("weak_core", "core", "box", (0, .365, .775), (.36, .25, .32)),
        ("part_gun", "gun", "box", (0, -.07, GZ), (.20, .57, .15)), ("part_gun", "gun", "box", (0, -.88, GZ), (.17, 1.06, .10)), ("part_visor", "visor", "box", (0, -.70, 1.590), (.39, .13, .10)),
        ("body", "turret", "box", (0, -.30, .91), (.24, .98, .16))]
links, pitch = r._links()
L0 = frame(*links[0][:3]).inverted()
wheels = [(y, z, q) for y, z, q in r.LOOP[:4]] + [(y, .144, .095) for y in (-.23, .03, .29)] + [(y, z, q) for y, z, q in r.LOOP[4:]]
where = {}                                              # wheel number of the build by its place in LOOP
for i in range(len(r.LOOP)):
    where[i] = i if i < 4 else i + 3
tracks = {}
for s, k in SIDES:
    runs = []
    for i, (y, z, q) in enumerate(r.LOOP):
        y1, z1, q1 = r.LOOP[(i + 1) % len(r.LOOP)]
        mine = [l for l in links if l[3] == ("line", i)]
        d = (mine[0][1] - mine[0][0]).normalized()
        JOINTS.append((f"run_{k}_{i}", "body", (s * TX, (y + y1) / 2, (z + z1) / 2)))
        g = game(d)
        runs.append(dict(joint=f"run_{k}_{i}", slides=[round(c, 4) for c in g]))
        if any(l[3] == ("arc", i) for l in links):
            JOINTS.append((f"bend_{k}_{i}", "body", (s * TX, y, z)))
            runs.append(dict(joint=f"bend_{k}_{i}", turns_about="x", radius=round(q + r.BELT, 4)))
    for i, (a, b, u, on, _) in enumerate(links):
        n = "belt_L" if (s, i) == (1, 0) else f"link_{k}_{i}"
        MESHES[n] = ("part_track_" + k, ("run_" if on[0] == "line" else "bend_") + f"{k}_{on[1]}")
        if n != "belt_L":
            m = frame(a, b, u) @ L0
            m = Matrix.Translation((TX, 0, 0)) @ m @ Matrix.Translation((-TX, 0, 0))
            SHARE.append(("belt_L", n, m if s > 0 else MIRROR @ m))
    for j, (y, z, q) in enumerate(wheels):
        JOINTS.append((f"wheel_{k}_{j}", "body", (s * TX, y, z)))
        MESHES[f"wheel_{j}_{k}"] = (f"body_wheel_{k}_{j}", f"wheel_{k}_{j}")
        src = {2: 1, 5: 4, 6: 4}.get(j, j)
        if (s, src) != (1, j):
            y0, z0, _ = wheels[src]
            m = Matrix.Translation((0, y - y0, z - z0))
            SHARE.append((f"wheel_{src}_L", f"wheel_{j}_{k}", m if s > 0 else MIRROR @ m))
    tracks[k] = dict(piece="part_track_" + k, pitch=round(pitch, 4), runs=runs, wheels=[dict(joint=f"wheel_{k}_{j}", radius=round(w[2] + (r.BELT if j < 4 or j > 6 else .02), 4)) for j, w in enumerate(wheels)])
    MESHES["part_track_" + k] = ("body_guard_" + k, "body")
    MESHES["skirt_" + k] = ("plate_skirt_" + k, "body")
    if s < 0:
        MESHES["belt_R"] = ("", "")
        SHARE += [(n + "L" + t, n + "R" + t, MIRROR) for n, t in (("part_track_", ""), ("skirt_", ""), ("ram_", "_a"), ("ram_", "_b"), ("wing_", ""), ("plate_wing_", "_1"))]
    JOINTS += [(f"ram_{k}_a", "body", f"ram_{k}_a"), (f"ram_{k}_b", "shield", f"ram_{k}_b"), ("wing_" + k, "shield", "wing_" + k)]
    MESHES.update({f"ram_{k}_a": (f"body_ram_{k}_a", f"ram_{k}_a"), f"ram_{k}_b": (f"body_ram_{k}_b", f"ram_{k}_b"), "wing_" + k: ("body_wing_" + k, "wing_" + k)})
    for i in (1, 2, 3):
        MESHES[f"plate_{k}_{i}"] = (f"plate_{k}_{i}", "shield")
    for i in (1, 2):
        MESHES[f"plate_wing_{k}_{i}"] = (f"plate_wing_{k}_{i}", "wing_" + k)
    HITS += [("part_track_" + k, "body", "box", (s * TX, .01, .275), (TW, 1.66, .53)), ("plate_skirt_" + k, "body", "box", (s * (TX + TW * .5 + .016), -.02, .385), (.040, 1.28, .24)),
             ("body", "turret", "box", (s * .31, -.08, .85), (.21, .30, .25)),
             on_row(f"plate_{k}_1", 0, s, .014, .42, .145, .64, .0, .085), on_row(f"plate_{k}_2", 1, s, .014, .64, .672, 1.03, .0, .125), on_row(f"plate_{k}_2", 1, s, .20, .64, 1.03, 1.20, .0, .10),
             on_row(f"plate_{k}_3", 2, s, .014, .58, 1.235, 1.45, .0, .075), on_row(f"plate_{k}_3", 2, s, .014, .44, 1.45, 1.73, .0, .065),
             on_row("body", 0, s, .03, .40, .16, .64, -.09, .0), on_row("body", 1, s, .03, .63, .69, 1.03, -.10, .0), on_row("body", 2, s, .03, .56, 1.27, 1.70, -.08, .0)]
    wx, wn = r.wing_axes(s)
    for i, (d0, d1, z0, z1, h) in {1: (.045, .42, .72, 1.03, .062), 2: (.045, .50, 1.05, 1.50, .055)}.items():
        ay = wn.cross(wx).normalized()
        a, b = r.W(s, d0, z0), r.W(s, d0, z1)
        HITS.append(plate(f"plate_wing_{k}_{i}", "wing_" + k, r.W(s, (d0 + d1) / 2, (z0 + z1) / 2, h / 2 + .008), wx, ay, wn, (d1 - d0, abs((b - a).dot(ay)), h)))
        HITS.append(plate("body", "wing_" + k, r.W(s, (d0 + d1) / 2, (z0 + z1) / 2, -.026), wx, ay, wn, (d1 - d0, abs((b - a).dot(ay)), .06)))
SCARS = [("part_gun", "turret", (0, -.07, GZ - .062), (0, 0, 1), .070, .060, 101), ("part_visor", "shield", (0, -.672, 1.500), (0, -.2, 1), .080, .026, 103)]
LOW = dict(DEV=.0012, THIN=.0125)
DENSE = {"belt_L": 1.2, "wheel_1_L": .6, "wheel_4_L": .5, "wheel_0_L": .7, "wheel_3_L": .7, "wheel_7_L": .4, "wheel_8_L": .4, "body": .8, "part_track_L": .8, "visor": 1.2, "shield": .85, "plate_L_2": 1.15, "plate_R_2": 1.15, "plate_L_3": 1.1, "plate_R_3": 1.1, "part_gun": 1.1}
NOTES = dict(aim=[[f"ram_{k}_a", f"ram_{k}_b"] for _, k in SIDES], tracks=tracks,
             tracks_how="for a belt that has moved d metres: every run slides by m along its direction, every bend turns by m / radius, with m = d modulo pitch; all plates are alike, so the jump back is not seen. Wheels turn by d / radius.",
             wing_axis=[round(c, 4) for c in game(r.HA)])
