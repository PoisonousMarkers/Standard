"""Modular room kit for RELIEF. Blender coords (Z up, +Y = glTF -Z).

Grid rules (match design.md section 4):
  * Walls are 0.2 thick and 3.0 high; a wall piece is centred on its plane
    (Blender y = 0), spans x -w/2..w/2, z 0..h, finished on both faces.
  * Floors and ceilings are 2 x 2 tiles centred on the origin; the walking
    surface of a floor is at z 0, a ceiling's underside is at z 0.
  * Door openings are 1.2 x 2.2; the door_frame lines such an opening.
  * Every piece tiles with copies of itself: place them every 2.0 m.
"""
import math

from core import box, cyl, lathe, mat, rng, tube
from props import asset, board, j, turned

ASSETS = {}


def kit(name, **opts):
    def deco(fn):
        ASSETS[name] = (fn, opts)
        return fn
    return deco


def _plank_face(prefix, w, h, y, sign, m, board_w=0.19, gap=0.006, z0=0.0):
    """Vertical boards on one face of a wall. sign: +1 faces +Y."""
    n = max(1, round(w / board_w))
    bw = w / n
    for i in range(n):
        x = -w / 2 + bw * (i + 0.5)
        # boards vary a hair in thickness and lean so the face catches light
        t = 0.022 + rng().uniform(-0.003, 0.003)
        board(f"{prefix}{i}", (bw - gap, t, h), (x, y + sign * t / 2, z0 + h / 2), m, bev=0.003)


@kit("wall_plank", atlas=1024, view={"yaw": 25})
def wall_plank():
    """2 x 3 tongue-and-groove plank wall over a timber frame (both faces)."""
    w = mat("wood", kind="walnut", age=1.4)
    frame = mat("wood", kind="oak", age=1.0)
    box("core", (2.0, 0.15, 3.0), (0, 0, 1.5), mat=frame, bev=0.0)
    _plank_face("pf", 2.0, 2.86, 0.075, 1, w, z0=0.0)
    _plank_face("pb", 2.0, 2.86, -0.075, -1, w, z0=0.0)
    for s in (1, -1):
        board(f"skirt{s}", (2.0, 0.025, 0.16), (0, s * 0.11, 0.08), frame, bev=0.004)
        board(f"rail{s}", (2.0, 0.03, 0.07), (0, s * 0.11, 1.0), frame, bev=0.006)
        board(f"cornice{s}", (2.0, 0.04, 0.14), (0, s * 0.105, 2.93), frame, bev=0.008)


@kit("wall_plaster", atlas=1024, view={"yaw": 25})
def wall_plaster():
    """2 x 3 lime-plaster wall with a 1.1 m board wainscot (both faces)."""
    pl = mat("plaster", color=(0.58, 0.54, 0.46), damp=0.7)
    w = mat("wood", kind="walnut", age=1.3)
    o = box("plaster", (2.0, 0.17, 3.0), (0, 0, 1.5), mat=pl, bev=0.01, cuts=4)
    from core import displace_noise
    displace_noise(o, strength=0.006, scale=0.4)
    for s in (1, -1):
        _plank_face(f"wb{s}_", 2.0, 1.1, s * 0.085, s, w, board_w=0.12)
        board(f"cap{s}", (2.0, 0.035, 0.05), (0, s * 0.1, 1.11), w, bev=0.008)
        board(f"skirt{s}", (2.0, 0.03, 0.15), (0, s * 0.11, 0.075), w, bev=0.004)
        board(f"cornice{s}", (2.0, 0.03, 0.10), (0, s * 0.1, 2.95), w, bev=0.008)


@kit("wall_stone", atlas=1024, view={"yaw": 25})
def wall_stone():
    """2 x 2.2 rough rubble wall for the cellar (both faces)."""
    st = mat("stone", color=(0.16, 0.16, 0.16), wet=0.7)
    box("core", (2.0, 0.16, 2.2), (0, 0, 1.1), mat=st, bev=0.0)
    r = rng()
    for s in (1, -1):
        z = 0.0
        while z < 2.2 - 0.05:
            hgt = r.uniform(0.18, 0.30)
            hgt = min(hgt, 2.2 - z)
            x = -1.0
            while x < 1.0 - 0.02:
                wd = min(r.uniform(0.25, 0.5), 1.0 - x)
                d = r.uniform(0.04, 0.07)
                box(f"st{s}_{z:.2f}_{x:.2f}", (wd - 0.02, d, hgt - 0.02), (x + wd / 2, s * (0.08 + d / 2 - 0.01), z + hgt / 2),
                    (j(2), j(2), j(2)), mat=st, bev=0.018, seg=2)
                x += wd
            z += hgt


@kit("floor_boards", atlas=1024, view={"yaw": 25, "pitch": 45})
def floor_boards():
    """2 x 2 floor, boards running along X, top at z 0, 0.06 deep."""
    w = mat("wood", kind="oak", age=1.6)
    iron = mat("iron", rust=0.6)
    n = 13
    bw = 2.0 / n
    r = rng()
    for i in range(n):
        y = -1.0 + bw * (i + 0.5)
        # some boards are two lengths butted together
        split = r.uniform(-0.6, 0.6) if r.random() < 0.5 else None
        segs = [(-1.0, 1.0)] if split is None else [(-1.0, split), (split, 1.0)]
        for k, (a, b) in enumerate(segs):
            t = 0.03 + r.uniform(-0.002, 0.002)
            board(f"b{i}_{k}", (b - a - 0.004, bw - 0.005, t), ((a + b) / 2, y, -t / 2 + r.uniform(-0.0015, 0.0015)),
                  w, bev=0.003)
            for e in (a + 0.04, b - 0.04):
                for dy in (-bw * 0.25, bw * 0.25):
                    cyl(f"n{i}{k}{e}{dy}", 0.004, 0.002, (e, y + dy, 0.0005), mat=iron, verts=6, bev=0)
    box("sub", (2.0, 2.0, 0.03), (0, 0, -0.045), mat=w, bev=0.0)


@kit("ceiling_boards", atlas=1024, view={"yaw": 25, "pitch": -40})
def ceiling_boards():
    """2 x 2 ceiling: boards along X with one joist along Y; underside z 0."""
    w = mat("wood", kind="walnut", age=1.8)
    n = 11
    bw = 2.0 / n
    for i in range(n):
        board(f"b{i}", (2.0, bw - 0.004, 0.025), (0, -1.0 + bw * (i + 0.5), 0.0125 + 0.12), w, bev=0.003)
    board("joist", (0.12, 2.0, 0.12), (0, 0, 0.06), w, bev=0.01)


@kit("beam", atlas=1024, view={"yaw": 30})
def beam():
    """Adzed oak beam 2.0 long (X), 0.2 wide, 0.25 deep, top at z 0."""
    w = mat("wood", kind="oak", age=1.5)
    from core import displace_noise
    o = box("beam", (2.0, 0.2, 0.25), (0, 0, -0.125), mat=w, bev=0.02, seg=3, cuts=6)
    displace_noise(o, strength=0.008, scale=0.08)
    for x in (-0.7, 0.4):
        cyl(f"peg{x}", 0.014, 0.21, (x, 0, -0.18), (90, 0, 0), mat=w, verts=8, bev=0.002)


@kit("post", atlas=1024, view={"yaw": 30})
def post():
    """Square oak post 0.2 x 0.2 x 3.0 with chamfered corners."""
    w = mat("wood", kind="oak", age=1.3)
    box("post", (0.2, 0.2, 3.0), (0, 0, 1.5), mat=w, bev=0.025, seg=1)


@kit("door_frame", atlas=1024, view={"yaw": 25})
def door_frame():
    """Lining and architraves for a 1.2 x 2.2 opening in a 0.2 wall. Origin at
    the floor in the centre of the opening."""
    w = mat("wood", kind="walnut", age=1.2)
    for x in (-0.62, 0.62):
        board(f"jamb{x}", (0.04, 0.22, 2.22), (x, 0, 1.11), w)
        for s in (1, -1):
            board(f"arch{x}{s}", (0.10, 0.025, 2.27), (x + (0.03 if x > 0 else -0.03), s * 0.12, 1.135), w, bev=0.006)
            board(f"plinth{x}{s}", (0.11, 0.035, 0.18), (x + (0.03 if x > 0 else -0.03), s * 0.12, 0.09), w)
    board("head", (1.28, 0.22, 0.04), (0, 0, 2.22), w)
    for s in (1, -1):
        board(f"arch_top{s}", (1.44, 0.025, 0.10), (0, s * 0.12, 2.27), w, bev=0.006)
        board(f"crown{s}", (1.5, 0.05, 0.04), (0, s * 0.125, 2.34), w, bev=0.01)
    board("sill", (1.24, 0.24, 0.025), (0, 0, 0.0125), mat("wood", kind="oak", age=2.0), bev=0.004)


@kit("door", atlas=1024, view={"yaw": 25})
def door():
    """Ledged and braced plank door 1.16 x 2.18 x 0.05. Origin on the hinge
    edge (x 0, floor, mid-thickness); the leaf extends to +x 1.16. Rotate
    about the vertical axis to open."""
    w = mat("wood", kind="oak", age=1.5)
    iron = mat("iron", rust=0.6)
    n = 7
    bw = 1.16 / n
    for i in range(n):
        board(f"p{i}", (bw - 0.004, 0.03, 2.18), (bw * (i + 0.5), 0.0, 1.10), w, bev=0.004)
    for z in (0.3, 1.1, 1.9):
        board(f"ledge{z}", (1.02, 0.025, 0.14), (0.58, -0.027, z), w, bev=0.006)
    for a, b in ((0.3, 1.1), (1.1, 1.9)):
        dz, dx = b - a, 0.86
        ang = math.degrees(math.atan2(dz, dx))
        board(f"brace{a}", (math.hypot(dz, dx) - 0.1, 0.022, 0.12), (0.58, -0.026, (a + b) / 2), w,
              rot=(0, -ang, 0), bev=0.005)
    for z in (0.3, 1.9):
        box(f"strap{z}", (0.7, 0.006, 0.045), (0.36, 0.018, z), mat=iron, bev=0.002)
        cyl(f"knuckle{z}", 0.018, 0.16, (0.0, 0.0, z), mat=iron, verts=10, bev=0.002)
        for k in range(4):
            cyl(f"stud{z}{k}", 0.007, 0.006, (0.1 + 0.18 * k, 0.022, z), (90, 0, 0), mat=iron, verts=6, bev=0.001)
    # thumb latch and ring handle on the far edge, both faces
    box("latch_plate", (0.05, 0.006, 0.16), (1.04, 0.018, 1.0), mat=iron, bev=0.002)
    tube("handle", [(1.04, 0.02, 1.06), (1.04, 0.06, 1.02), (1.04, 0.06, 0.96), (1.04, 0.02, 0.92)], 0.007, iron)
    box("bar", (0.2, 0.012, 0.025), (1.02, -0.045, 1.08), mat=iron, bev=0.002)


@kit("window", atlas=1024, view={"yaw": 20})
def window():
    """Fixed sash window 1.0 x 1.4 for a 0.2 wall, sill at z 0, salt-grimed
    panes (separate 'glass' node). Centred on the wall plane."""
    w = mat("wood", kind="grey", age=1.5)
    for x in (-0.5, 0.5):
        board(f"jamb{x}", (0.06, 0.2, 1.4), (x, 0, 0.7), w)
    for z in (0.0, 1.4):
        board(f"rail{z}", (1.06, 0.2, 0.06), (0, 0, z), w)
    board("sill_in", (1.2, 0.08, 0.04), (0, 0.12, -0.01), w, bev=0.008)
    board("sill_out", (1.2, 0.09, 0.04), (0, -0.12, -0.03), w, bev=0.008)
    for x in (-0.166, 0.166):
        board(f"mull{x}", (0.03, 0.05, 1.34), (x, 0, 0.7), w, bev=0.004)
    for z in (0.47, 0.93):
        board(f"bar{z}", (0.94, 0.05, 0.03), (0, 0, z), w, bev=0.004)
    box("pane", (0.94, 0.006, 1.34), (0, 0, 0.7), mat=mat("glass", tint=(0.55, 0.60, 0.62), alpha=0.35), bev=0,
        part="glass")


@kit("stair", atlas=1024, view={"yaw": 35})
def stair():
    """Straight timber stair, 1.0 wide, 8 risers of 0.2 (1.6 up) over 2.0
    run toward -Y. Origin at the bottom nosing line, floor level."""
    w = mat("wood", kind="oak", age=1.6)
    n, rise, run = 8, 0.2, 0.25
    for i in range(n):
        board(f"tread{i}", (0.96, run + 0.03, 0.04), (0, -run * i - run / 2 + 0.015, rise * (i + 1) - 0.02), w,
              bev=0.006)
        board(f"riser{i}", (0.96, 0.02, rise - 0.04), (0, -run * i + 0.0, rise * i + rise / 2 - 0.02), w, bev=0.003)
    ang = math.degrees(math.atan2(rise * n, run * n))
    L = math.hypot(rise * n, run * n) + 0.2
    for x in (-0.5, 0.5):
        board(f"string{x}", (0.05, L, 0.28), (x, -run * n / 2, rise * n / 2 - 0.05), w, rot=(-ang, 0, 0))


@kit("row_shelf", atlas=1024, view={"yaw": 30})
def row_shelf():
    """The Row: 4.6 m shelf on iron brackets, top at z 0 (game places it at
    y 1.3), front edge toward +Y. Seven name-plates under the positions."""
    w = mat("wood", kind="walnut", age=1.5)
    iron = mat("iron", rust=0.5)
    br = mat("brass", tarnish=0.8)
    board("shelf", (4.6, 0.25, 0.045), (0, 0, -0.0225), w, bev=0.008)
    board("lip", (4.6, 0.02, 0.03), (0, 0.115, 0.012), w, bev=0.004)
    for x in (-2.0, -0.7, 0.7, 2.0):
        tube(f"bracket{x}", [(x, -0.12, -0.25), (x, -0.12, -0.05), (x, 0.08, -0.05)], 0.012, iron, res=2)
        tube(f"brace{x}", [(x, -0.12, -0.2), (x, -0.02, -0.12), (x, 0.06, -0.06)], 0.008, iron)
    for k in range(7):
        x = -2.1 + 0.7 * k
        box(f"plate{k}", (0.12, 0.004, 0.035), (x, 0.128, -0.022), mat=br, bev=0.001)


@kit("peg_rail", atlas=512, view={"yaw": 25})
def peg_rail():
    """Coat-peg rail 2.4 long with seven turned pegs (0.36 apart, the first
    at x -1.08), back on the wall plane y 0, peg tips toward +Y."""
    w = mat("wood", kind="walnut", age=1.3)
    board("rail", (2.4, 0.025, 0.11), (0, 0.0125, 0), w, bev=0.006)
    for k in range(7):
        turned(f"peg{k}", [(0.016, 0), (0.013, 0.05), (0.015, 0.09), (0.02, 0.10), (0.0, 0.105)],
               (-1.08 + 0.36 * k, 0.025, 0.0), w, seg=10, rot=(-80, 0, 0))


@kit("causeway", atlas=1024, view={"yaw": 30, "pitch": 35})
def causeway():
    """Boardwalk segment 2 wide x 2 long (Y), deck top at z 0, on two
    tarred piles per side reaching 1.2 down into the mud."""
    w = mat("wood", kind="grey", age=2.0)
    tarw = mat("wood", kind="black", age=1.0)
    n = 9
    bw = 2.0 / n
    for i in range(n):
        board(f"deck{i}", (2.0 + rng().uniform(-0.04, 0.04), bw - 0.02, 0.05), (rng().uniform(-0.02, 0.02),
              -1.0 + bw * (i + 0.5), -0.025), w, bev=0.006)
    for x in (-0.85, 0.85):
        board(f"stringer{x}", (0.12, 2.0, 0.16), (x, 0, -0.13), w, bev=0.01)
        cyl(f"pile{x}", 0.09, 1.4, (x, -0.7, -0.7), mat=tarw, verts=10, bev=0.01)
        board(f"cap{x}", (0.2, 0.2, 0.06), (x, -0.7, -0.24), tarw, bev=0.01)


@kit("post_lamp", atlas=1024, view={"yaw": 25})
def post_lamp():
    """Porch lamp post 0.15 square x 2.4 with an iron lamp head; the game
    draws the glow at z 2.55 (design: emissive sphere r 0.15 on top)."""
    w = mat("wood", kind="grey", age=2.0)
    iron = mat("iron", rust=0.8)
    box("post", (0.15, 0.15, 2.4), (0, 0, 1.2), mat=w, bev=0.015, seg=1)
    box("cap", (0.2, 0.2, 0.04), (0, 0, 2.42), mat=iron, bev=0.006)
    for i in range(4):
        a = math.pi / 2 * i + math.pi / 4
        tube(f"cage{i}", [(0.08 * math.cos(a), 0.08 * math.sin(a), 2.44), (0.13 * math.cos(a), 0.13 * math.sin(a), 2.55),
                          (0.06 * math.cos(a), 0.06 * math.sin(a), 2.70)], 0.007, iron)
    lathe("hood", [(0.16, 2.70), (0.15, 2.72), (0.06, 2.78), (0.02, 2.8), (0.0, 2.81)], mat=iron, seg=20)
    box("glass", (0.17, 0.17, 0.22), (0, 0, 2.56), mat=mat("glass", tint=(0.7, 0.68, 0.6), alpha=0.3), bev=0.0,
        part="glass")
