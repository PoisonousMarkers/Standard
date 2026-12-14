"""RELIEF props. Blender coordinates: Z up, front +Y (= glTF -Z), metres.
Sizes and origins follow the contract in the handoff README (names are the
asset ids the game loads)."""
import math

from core import (array, box, cyl, displace_noise, lathe, mat, poly_tube, rng, set_pivot, solidify,
                  sphere, subsurf, tube, from_pydata, bevel)

ASSETS = {}


def asset(name, **opts):
    def deco(fn):
        ASSETS[name] = (fn, opts)
        return fn
    return deco


def ring(name, R, r, loc, m, rot=(0, 0, 0), seg=16, part="root"):
    pts = [(R * math.cos(2 * math.pi * i / seg), R * math.sin(2 * math.pi * i / seg), 0) for i in range(seg)]
    o = tube(name, pts, r, m, closed=True, part=part, res=2, bevel_res=1)
    o.location = loc
    o.rotation_euler = [math.radians(a) for a in rot]
    return o


# ------------------------------------------------------------------ lantern

@asset("lantern", atlas=512, view={})
def lantern():
    """Small brass hand lantern, ~0.22 m. Flame (drawn by the game) at z 0.075.
    Glass is a separate 'glass' node."""
    br = mat("brass", tarnish=0.7)
    gl = mat("glass", alpha=0.25)
    # fount (oil reservoir)
    lathe("fount", [(0, 0), (0.058, 0), (0.062, 0.006), (0.062, 0.026), (0.052, 0.034), (0.036, 0.038),
                    (0.034, 0.042), (0, 0.042)], mat=br, seg=20)
    ring("fount_bead", 0.061, 0.0025, (0, 0, 0.016), br, seg=20)
    # burner and wick winder
    cyl("burner", 0.016, 0.022, (0, 0, 0.052), mat=br, verts=14, bev=0.001)
    cyl("winder", 0.0025, 0.03, (0.015, 0, 0.05), (0, 90, 0), mat=br, verts=8, bev=0)
    cyl("winder_knob", 0.006, 0.004, (0.031, 0, 0.05), (0, 90, 0), mat=br, verts=12, bev=0.0008)
    # glass globe seat and top gallery
    ring("seat", 0.042, 0.003, (0, 0, 0.043), br, seg=20)
    lathe("cap", [(0.046, 0.152), (0.048, 0.156), (0.044, 0.162), (0.028, 0.178), (0.016, 0.184),
                  (0.016, 0.192), (0.0, 0.193)], mat=br, seg=20)
    ring("cap_ring", 0.045, 0.003, (0, 0, 0.152), br, seg=20)
    # four wire guards bowing out around the globe
    for i in range(4):
        a = math.radians(45 + 90 * i)
        pts = [(0.044 * math.cos(a) * s, 0.044 * math.sin(a) * s, z)
               for s, z in ((1.0, 0.04), (1.32, 0.075), (1.36, 0.10), (1.25, 0.13), (1.0, 0.155))]
        tube(f"guard{i}", pts, 0.0018, br, res=4, bevel_res=1)
    ring("guard_band", 0.0595, 0.0016, (0, 0, 0.10), br, seg=20)
    # bail handle and hanging ring
    pts = [(-0.047, 0, 0.158)] + [(0.047 * math.cos(t), 0, 0.158 + 0.07 * math.sin(t))
                                  for t in [math.pi * k / 8 for k in range(8, -1, -1)]][1:]
    tube("bail", pts, 0.0016, br, res=4, bevel_res=1)
    ring("hang", 0.009, 0.0022, (0, 0, 0.236), br, rot=(90, 0, 0), seg=12)
    # brass name tag on a tiny chain loop at the front
    box("tag", (0.028, 0.0018, 0.014), (0, 0.064, 0.020), mat=mat("brass", tarnish=0.3), bev=0.0006)
    ring("tag_loop", 0.003, 0.0008, (0, 0.063, 0.029), br, rot=(0, 90, 0), seg=8)
    # glass globe (separate node)
    lathe("globe", [(0.038, 0.044), (0.047, 0.06), (0.054, 0.09), (0.052, 0.12), (0.044, 0.145),
                    (0.041, 0.153)], mat=gl, seg=20, part="glass")


def j(a=0.8):
    """Hand-made wobble: a small random angle in degrees."""
    return rng().uniform(-a, a)


def board(name, size, loc, m, rot=(0, 0, 0), bev=0.004, part="root"):
    """A wooden member with a slight hand-made skew."""
    r = (rot[0] + j(0.5), rot[1] + j(0.5), rot[2] + j(0.5))
    return box(name, size, loc, r, mat=m, bev=bev, seg=2, part=part)


def turned(name, profile, loc, m, seg=12, part="root", rot=(0, 0, 0)):
    """Turned leg or spindle: profile [(r, z)] from z=0 upwards, open ends capped."""
    prof = [(0, profile[0][1])] + list(profile) + [(0, profile[-1][1])]
    return lathe(name, prof, loc=loc, rot=rot, mat=m, seg=seg, part=part)


# ------------------------------------------------------------------ oil can

@asset("oil_can", atlas=512, view={})
def oil_can():
    """Dented tin oil can, ~0.28 m with the spout pointing forward (+Y)."""
    tin = mat("pewter")
    iron = mat("iron", rust=0.7)
    body = lathe("body", [(0, 0), (0.073, 0), (0.078, 0.006), (0.078, 0.118), (0.074, 0.13), (0.05, 0.158),
                          (0.026, 0.168), (0.024, 0.176), (0, 0.176)], mat=tin, seg=20)
    displace_noise(body, strength=0.006, scale=0.05)
    sub = body.modifiers.new("sub", "SUBSURF")
    sub.levels = 1
    body.modifiers.move(1, 0)
    for z in (0.02, 0.11):
        ring(f"seam{z}", 0.079, 0.002, (0, 0, z), tin, seg=20)
    cyl("cap", 0.018, 0.018, (0, -0.03, 0.18), mat=iron, verts=12, bev=0.002)
    tube("spout", [(0, 0.03, 0.15), (0, 0.075, 0.19), (0, 0.12, 0.26), (0, 0.13, 0.275)], 0.008, tin,
         taper=(1.3, 1.0, 0.6, 0.5))
    pts = [(0, -0.073, 0.05), (0, -0.12, 0.09), (0, -0.115, 0.15), (0, -0.05, 0.16)]
    tube("handle", pts, 0.006, iron)


# ------------------------------------------------------------------ beds

@asset("bed", atlas=1024, view={"yaw": 35})
def bed():
    """Iron-strapped pine cot. 1.9 along X, 0.8 wide, slat deck top 0.40,
    headboard at +X to 0.82, footboard at -X to 0.52."""
    w = mat("wood", kind="walnut", age=1.2)
    iron = mat("iron", rust=0.6)
    L, W = 1.9, 0.8
    hx, hy = L / 2 - 0.035, W / 2 - 0.035
    for x, top in ((hx, 0.82), (-hx, 0.52)):
        for y in (-hy, hy):
            turned(f"post{x}{y}", [(0.03, 0), (0.032, 0.03), (0.028, 0.06), (0.03, top - 0.09), (0.036, top - 0.06),
                                   (0.036, top - 0.04), (0.022, top - 0.02), (0.012, top)], (x, y, 0), w, seg=10)
    for y in (-hy, hy):
        board(f"rail{y}", (L - 0.07, 0.035, 0.11), (0, y, 0.31), w)
    for x in (-hx, hx):
        board(f"end{x}", (0.035, W - 0.07, 0.11), (x, 0, 0.31), w)
    for i in range(7):
        board(f"slat{i}", (0.09, W - 0.08, 0.022), (-0.78 + i * 0.26, 0, 0.389), w, bev=0.003)
    board("head_top", (0.045, W - 0.03, 0.07), (hx, 0, 0.77), w)
    board("head_low", (0.035, W - 0.07, 0.05), (hx, 0, 0.42), w)
    for k, y in enumerate((-0.24, -0.08, 0.08, 0.24)):
        board(f"head_sp{k}", (0.022, 0.05, 0.30), (hx, y, 0.59), w, bev=0.003)
    board("foot_top", (0.045, W - 0.03, 0.06), (-hx, 0, 0.48), w)
    # iron corner brackets
    for x in (-hx + 0.05, hx - 0.05):
        for y in (-hy - 0.019, hy + 0.019):
            box(f"brk{x}{y}", (0.08, 0.004, 0.06), (x, y, 0.31), mat=iron, bev=0.001)
    # foot tag (the game shows names/blank here)
    box("foot_tag", (0.004, 0.10, 0.04), (-hx - 0.025, 0, 0.40), mat=mat("brass", tarnish=0.8), bev=0.001)


@asset("mattress", atlas=1024, view={"yaw": 35})
def mattress():
    """Straw-ticked mattress 1.85 (X) x 0.12 x 0.75, clean ticking (the game
    tints the dusty ones). Sags in the middle, plump buttoned top."""
    tick = mat("linen", color=(0.66, 0.62, 0.54), stain=0.8, stripes=True)
    o = box("mat", (1.85, 0.75, 0.12), (0, 0, 0.06), mat=tick, bev=0.0, cuts=0)
    o.modifiers.clear()
    import bmesh
    import bpy
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=6, use_grid_fill=True)
    r = rng()
    for v in bm.verts:
        x, y, z = v.co
        nx, ny = x / 0.925, y / 0.375
        if z > 0:
            v.co.z -= 0.018 * (1 - nx * nx) * (1 - ny * ny) - 0.0
            v.co.z += r.uniform(-0.003, 0.003)
        # rounded, slumped sides
        v.co.x *= 1 - 0.02 * abs(z / 0.06) ** 2
        v.co.y *= 1 - 0.035 * abs(z / 0.06) ** 2
    bm.to_mesh(me)
    bm.free()
    subsurf(o, 1)
    # tufts
    for i in range(5):
        for k in (-1, 1):
            sphere(f"tuft{i}{k}", 0.012, (-0.74 + i * 0.37, k * 0.17, 0.112), mat=tick, seg=8, rings=4,
                   scale=(1, 1, 0.4))


# ------------------------------------------------------------------ chairs

def _chair(kind, age):
    w = mat("wood", kind=kind, age=age)
    s = 0.45 / 2 - 0.028
    # seat: three boards
    for i, x in enumerate((-0.15, 0.0, 0.15)):
        board(f"seat{i}", (0.148, 0.45, 0.032), (x, 0, 0.434), w, bev=0.004)
    for x in (-s, s):
        turned(f"fleg{x}", [(0.018, 0), (0.02, 0.02), (0.016, 0.15), (0.021, 0.26), (0.02, 0.418)],
               (x, s, 0), w, seg=10)
        board(f"post{x}", (0.04, 0.04, 1.03), (x, -s - 0.01, 0.515), w, rot=(-4, 0, 0))
        turned(f"finial{x}", [(0.02, 0), (0.024, 0.015), (0.012, 0.035), (0.0, 0.04)], (x, -s - 0.045, 1.03), w,
               seg=10)
    board("top_rail", (0.40, 0.032, 0.10), (0, -s - 0.04, 0.96), w, rot=(-4, 0, 0))
    board("mid_rail", (0.40, 0.025, 0.045), (0, -s - 0.025, 0.66), w, rot=(-4, 0, 0))
    for x in (-0.09, 0.0, 0.09):
        board(f"spindle{x}", (0.028, 0.018, 0.27), (x, -s - 0.032, 0.80), w, rot=(-4, 0, 0), bev=0.003)
    for y in (-s, s):
        board(f"str_x{y}", (0.36, 0.022, 0.03), (0, y, 0.15), w, bev=0.003)
    for x in (-s, s):
        board(f"str_y{x}", (0.022, 0.36, 0.03), (x, 0, 0.21), w, bev=0.003)


@asset("chair", atlas=1024, view={"yaw": 35})
def chair():
    """Seat top 0.45, 0.45 x 0.45; back toward Blender -Y (glTF +Z)."""
    _chair("walnut", 1.3)


@asset("chair_clean", atlas=1024, view={"yaw": 35})
def chair_clean():
    """Chair 7: same chair, new pale wood, never sat in."""
    _chair("pale", 0.15)


# ------------------------------------------------------------------ desk, lectern, table

@asset("desk", atlas=1024, view={"yaw": 30})
def desk():
    w = mat("wood", kind="oak", age=1.0)
    br = mat("brass", tarnish=0.8)
    # top: four boards with a moulded edge
    for i in range(4):
        board(f"top{i}", (1.6, 0.175, 0.035), (0, -0.2625 + i * 0.175, 0.7825), w, bev=0.003)
    board("apron_f", (1.5, 0.02, 0.10), (0, 0.31, 0.71), w)
    board("apron_b", (1.5, 0.02, 0.10), (0, -0.31, 0.71), w)
    # pedestal (right, +X) with three drawers
    board("ped_l", (0.02, 0.62, 0.70), (0.33, 0, 0.35), w)
    board("ped_r", (0.02, 0.62, 0.70), (0.77, 0, 0.35), w)
    board("ped_back", (0.44, 0.02, 0.70), (0.55, -0.30, 0.35), w)
    board("ped_base", (0.48, 0.64, 0.06), (0.55, 0, 0.03), w)
    for k, z in enumerate((0.16, 0.37, 0.57)):
        board(f"drawer{k}", (0.415, 0.022, 0.18), (0.55, 0.305, z), w, bev=0.005)
        box(f"pull{k}", (0.07, 0.012, 0.012), (0.55, 0.322, z + 0.02), mat=br, bev=0.003)
        box(f"plate{k}", (0.09, 0.003, 0.03), (0.55, 0.317, z + 0.02), mat=br, bev=0.001)
    # left legs, slightly tapered
    for y in (-0.29, 0.29):
        turned(f"leg{y}", [(0.026, 0), (0.024, 0.02), (0.022, 0.5), (0.028, 0.66), (0.028, 0.765)],
               (-0.74, y, 0), w, seg=8)
    board("centre_drawer", (0.55, 0.02, 0.08), (-0.25, 0.322, 0.70), w)
    box("cpull", (0.06, 0.012, 0.012), (-0.25, 0.336, 0.70), mat=br, bev=0.003)
    board("stretcher", (0.025, 0.56, 0.04), (-0.74, 0, 0.12), w)


@asset("lectern", atlas=1024, view={"yaw": 30})
def lectern():
    """0.5 x 1.1 x 0.4; reading slope faces +Y (glTF -Z): low edge 0.93 at +Y,
    high edge 1.10 at -Y, 20 degrees."""
    w = mat("wood", kind="red", age=1.0)
    board("foot", (0.44, 0.36, 0.05), (0, 0, 0.025), w, bev=0.008)
    board("foot2", (0.34, 0.28, 0.03), (0, 0, 0.065), w, bev=0.006)
    turned("column", [(0.07, 0.08), (0.075, 0.1), (0.05, 0.14), (0.042, 0.3), (0.048, 0.55), (0.042, 0.78),
                      (0.06, 0.82), (0.055, 0.86)], (0, 0, 0), w, seg=12)
    board("head", (0.40, 0.30, 0.06), (0, 0, 0.89), w, bev=0.006)
    ang = 20
    h = math.tan(math.radians(ang)) * 0.37
    board("slope", (0.5, 0.40, 0.03), (0, 0, 0.94 + h / 2), w, rot=(-ang, 0, 0), bev=0.005)
    board("ledge", (0.48, 0.025, 0.035), (0, 0.19, 0.955), w, bev=0.004)
    for x in (-0.2, 0.2):
        board(f"cheek{x}", (0.02, 0.36, 0.09), (x, 0, 0.92 + h / 2 - 0.02), w, rot=(-ang, 0, 0))


@asset("table", atlas=1024, view={"yaw": 30})
def table():
    """Scrubbed kitchen table 1.8 x 0.75 x 0.9, knife-scarred top."""
    top = mat("wood", kind="pine", age=1.4)
    w = mat("wood", kind="walnut", age=1.0)
    for i in range(4):
        board(f"top{i}", (1.8, 0.222, 0.05), (0, -0.3375 + 0.225 * i, 0.725), top, bev=0.006)
    for x in (-0.8, 0.8):
        for y in (-0.37, 0.37):
            turned(f"leg{x}{y}", [(0.034, 0), (0.03, 0.03), (0.028, 0.35), (0.034, 0.5), (0.036, 0.7)], (x, y, 0),
                   w, seg=8)
    for y in (-0.37, 0.37):
        board(f"apron{y}", (1.54, 0.025, 0.11), (0, y, 0.645), w)
    for x in (-0.8, 0.8):
        board(f"aprx{x}", (0.025, 0.66, 0.11), (x, 0, 0.645), w)
    board("stretch", (1.56, 0.04, 0.04), (0, 0, 0.12), w)
    for x in (-0.8, 0.8):
        board(f"sx{x}", (0.04, 0.70, 0.04), (x, 0, 0.12), w)


# ------------------------------------------------------------------ clock

@asset("clock", atlas=1024, view={"yaw": 25, "lift": 0.05})
def clock():
    """Longcase clock 0.5 x 1.8 x 0.25, face toward +Y. Separate emissive
    node 'face' (0.36 square) centred at Blender (0, 0.115, 1.45); its
    surface is at y 0.125. Hands are drawn by the game."""
    w = mat("wood", kind="walnut", age=1.1)
    br = mat("brass", tarnish=0.8)
    dark = mat("iron", rust=0.2)
    board("plinth", (0.50, 0.25, 0.16), (0, 0, 0.08), w, bev=0.008)
    board("plinth_cap", (0.47, 0.235, 0.04), (0, 0, 0.18), w, bev=0.01)
    board("trunk", (0.38, 0.20, 0.96), (0, -0.01, 0.70), w)
    board("door", (0.24, 0.02, 0.66), (0, 0.095, 0.71), w, bev=0.006)
    box("window", (0.12, 0.004, 0.20), (0, 0.106, 0.86), mat=mat("glass", alpha=0.35), bev=0, part="pane")
    box("pendulum_back", (0.10, 0.004, 0.18), (0, 0.090, 0.86), mat=dark, bev=0.001)
    cyl("bob", 0.04, 0.008, (0, 0.096, 0.83), (90, 0, 0), mat=br, verts=20, bev=0.002)
    box("key_plate", (0.02, 0.004, 0.03), (0.09, 0.106, 0.70), mat=br, bev=0.001)
    board("waist_cap", (0.44, 0.22, 0.04), (0, 0, 1.20), w, bev=0.01)
    board("hood", (0.48, 0.23, 0.46), (0, -0.005, 1.45), w)
    # bezel frame around the dial
    for name, size, loc in (("bz_t", (0.42, 0.02, 0.03), (0, 0.118, 1.645)),
                            ("bz_b", (0.42, 0.02, 0.03), (0, 0.118, 1.255)),
                            ("bz_l", (0.03, 0.02, 0.42), (-0.195, 0.118, 1.45)),
                            ("bz_r", (0.03, 0.02, 0.42), (0.195, 0.118, 1.45))):
        board(name, size, loc, w, bev=0.005)
    for x in (-0.215, 0.215):
        turned(f"col{x}", [(0.016, 0), (0.014, 0.03), (0.012, 0.40), (0.016, 0.44)], (x, 0.105, 1.23), w, seg=8)
    board("cornice", (0.52, 0.26, 0.04), (0, 0, 1.70), w, bev=0.012)
    board("pediment", (0.42, 0.20, 0.07), (0, 0, 1.75), w, bev=0.02)
    turned("finial", [(0.025, 0), (0.03, 0.02), (0.012, 0.045), (0.018, 0.06), (0, 0.08)], (0, 0, 1.785), br,
           seg=10)
    # hour marks on the dial (sit just proud of the face)
    for i in range(12):
        a = 2 * math.pi * i / 12
        big = i % 3 == 0
        r = 0.135
        box(f"mark{i}", (0.008 if big else 0.004, 0.003, 0.034 if big else 0.02),
            (r * math.sin(a), 0.127, 1.45 + r * math.cos(a)), (0, -math.degrees(a), 0), mat=dark, bev=0)
    ring("chapter", 0.155, 0.0015, (0, 0.127, 1.45), dark, rot=(90, 0, 0), seg=32)
    cyl("arbor", 0.006, 0.01, (0, 0.13, 1.45), (90, 0, 0), mat=br, verts=8, bev=0)
    # the dial itself: separate emissive node (aged enamel)
    box("dial", (0.36, 0.02, 0.36), (0, 0.115, 1.45), mat=mat("emissive", color="#C8C0A0", strength=0.6),
        bev=0.002, part="face")
    set_pivot([], None)


# ------------------------------------------------------------------ stove and pot

@asset("stove", atlas=1024, view={"yaw": 30})
def stove():
    """Cast-iron range 1.2 x 0.9 x 0.7. Separate emissive node 'firebox'
    (0.5 x 0.3) at Blender (0, 0.335, 0.42). Top at 0.9."""
    iron = mat("iron", rust=0.45)
    rim = mat("iron", rust=0.25, paint=(0.09, 0.085, 0.08))
    br = mat("brass", tarnish=0.9)
    for x in (-0.53, 0.53):
        for y in (-0.28, 0.28):
            turned(f"foot{x}{y}", [(0.045, 0), (0.035, 0.03), (0.03, 0.07), (0.04, 0.10)], (x, y, 0), iron, seg=10)
    box("body", (1.16, 0.64, 0.74), (0, 0, 0.47), mat=iron, bev=0.012)
    box("top", (1.22, 0.70, 0.035), (0, 0, 0.8825), mat=rim, bev=0.008)
    box("base_rim", (1.20, 0.68, 0.04), (0, 0, 0.12), mat=rim, bev=0.008)
    for x in (-0.3, 0.3):
        for k, r in enumerate((0.15, 0.10, 0.05)):
            ring(f"lid{x}{k}", r, 0.004, (x, 0, 0.902), iron, seg=24)
        cyl(f"lid{x}", 0.155, 0.01, (x, 0, 0.903), mat=iron, verts=24, bev=0.002)
    # firebox frame and grate
    board("fb_t", (0.64, 0.03, 0.06), (0, 0.33, 0.60), rim)
    board("fb_b", (0.64, 0.03, 0.06), (0, 0.33, 0.24), rim)
    for x in (-0.29, 0.29):
        board(f"fb_s{x}", (0.06, 0.03, 0.42), (x, 0.33, 0.42), rim)
    for k in range(7):
        cyl(f"bar{k}", 0.008, 0.30, (-0.21 + k * 0.07, 0.345, 0.42), mat=iron, verts=8, bev=0)
    # oven door on the right with brass latch, ash door below
    box("oven_door", (0.34, 0.02, 0.36), (0.0, 0.33, 0.42), mat=rim, bev=0.004)
    # (oven door sits behind the firebox frame so it reads as the firebox door frame plate)
    box("ash_door", (0.40, 0.02, 0.09), (0, 0.33, 0.165), mat=rim, bev=0.004)
    cyl("latch", 0.012, 0.05, (0.36, 0.35, 0.42), (90, 0, 0), mat=br, verts=10, bev=0.002)
    # towel rail
    tube("rail", [(-0.52, 0.35, 0.78), (-0.5, 0.39, 0.78), (0.5, 0.39, 0.78), (0.52, 0.35, 0.78)], 0.009, br)
    # flue pipe going up out of frame of the asset (0.6 tall)
    cyl("flue", 0.07, 0.6, (0.42, -0.2, 1.2), mat=iron, verts=16, bev=0)
    ring("flue_band", 0.072, 0.004, (0.42, -0.2, 1.05), iron, seg=16)
    box("glow", (0.5, 0.01, 0.3), (0, 0.335, 0.42), mat=mat("emissive", color="#FF5A10", strength=4.0), bev=0,
        part="firebox")


@asset("pot", atlas=512, view={})
def pot():
    """Cast-iron cauldron 0.5 across, 0.4 high, origin at its base."""
    iron = mat("iron", rust=0.55)
    o = lathe("pot", [(0.0, 0.0), (0.12, 0.0), (0.20, 0.04), (0.245, 0.13), (0.25, 0.22), (0.23, 0.32),
                      (0.215, 0.37), (0.235, 0.385), (0.235, 0.40), (0.205, 0.40), (0.195, 0.37),
                      (0.21, 0.32), (0.225, 0.22), (0.22, 0.14), (0.18, 0.06), (0.10, 0.025), (0.0, 0.025)],
              mat=iron, seg=28)
    subsurf(o, 1)
    lathe("soup", [(0, 0.30), (0.212, 0.30), (0.214, 0.305), (0, 0.305)], mat=mat("tar"), seg=28)
    for x in (-0.25, 0.25):
        ring(f"lug{x}", 0.03, 0.008, (x, 0, 0.35), iron, rot=(90, 0, 0), seg=12)
    for a in (0, 120, 240):
        r = math.radians(a)
        cyl(f"foot{a}", 0.02, 0.04, (0.12 * math.cos(r), 0.12 * math.sin(r), 0.0), mat=iron, verts=8, r2=0.025,
            bev=0.002)


# ------------------------------------------------------------------ barrels

def _staved(name, radius, height, wood, hoop, staves=16, bulge=0.06, hoops=(0.1, 0.3, 0.7, 0.9),
            lid=True, wood_lid=None):
    rr = radius * (1 - bulge)
    prof = [(rr * (1 - 0.0) + (radius - rr) * math.sin(math.pi * t), height * t) for t in
            [k / 8 for k in range(9)]]
    for i in range(staves):
        a0 = 2 * math.pi * i / staves
        a1 = 2 * math.pi * (i + 1) / staves - 0.012
        verts, faces = [], []
        for r, z in prof:
            for a in (a0, a1):
                for rad in (r, r - 0.018):
                    verts.append((rad * math.cos(a), rad * math.sin(a), z))
        n = len(prof)
        for k in range(n - 1):
            b0, b1 = 4 * k, 4 * (k + 1)
            faces += [(b0 + 0, b0 + 2, b1 + 2, b1 + 0), (b0 + 1, b1 + 1, b1 + 3, b0 + 3),
                      (b0 + 0, b1 + 0, b1 + 1, b0 + 1), (b0 + 2, b0 + 3, b1 + 3, b1 + 2)]
        faces += [(0, 1, 3, 2), (4 * (n - 1) + 0, 4 * (n - 1) + 2, 4 * (n - 1) + 3, 4 * (n - 1) + 1)]
        o = from_pydata(f"{name}_stave{i}", verts, faces, mat=wood)
        o["gc_axis"] = 2
        bevel(o, 0.003, 1)
    for t in hoops:
        r = rr + (radius - rr) * math.sin(math.pi * t) + 0.003
        lathe(f"{name}_hoop{t}", [(r, height * t - 0.022), (r + 0.004, height * t - 0.02), (r + 0.004, height * t + 0.02),
                                  (r, height * t + 0.022)], mat=hoop, seg=staves * 2)
    if lid:
        cyl(f"{name}_head", rr - 0.012, 0.02, (0, 0, height - 0.03), mat=wood_lid or wood, verts=staves * 2,
            bev=0.002)
        cyl(f"{name}_bottom", rr - 0.012, 0.02, (0, 0, 0.03), mat=wood_lid or wood, verts=staves, bev=0)


@asset("drum_pale", atlas=1024, view={"yaw": 30})
def drum_pale():
    """0.7 x 1.0 x 0.7 pale oil drum (limewashed oak), bung on top, brass tap
    at the front."""
    lime = mat("wood", kind="pale", age=0.8)
    pale = mat("plaster", color=(0.74, 0.72, 0.62), damp=0.3)
    iron = mat("iron", rust=0.6)
    _staved("drum", 0.345, 0.985, pale, iron, staves=18, bulge=0.05, hoops=(0.08, 0.3, 0.7, 0.92),
            wood_lid=lime)
    cyl("bung", 0.04, 0.03, (0.16, 0.05, 0.965), mat=mat("wood", kind="walnut"), verts=12, bev=0.004)
    br = mat("brass", tarnish=0.9)
    cyl("tap_body", 0.018, 0.08, (0, 0.36, 0.22), (90, 0, 0), mat=br, verts=12, bev=0.002)
    cyl("tap_spout", 0.01, 0.05, (0, 0.395, 0.195), mat=br, verts=10, bev=0.001)
    box("tap_key", (0.05, 0.01, 0.012), (0, 0.39, 0.245), mat=br, bev=0.003)


@asset("cask_black", atlas=1024, view={"yaw": 30})
def cask_black():
    """0.45 x 0.57 x 0.45 tarred cask; lid (cask_lid) sits on top at 0.57."""
    tarw = mat("wood", kind="black", age=0.6)
    iron = mat("iron", rust=0.8)
    _staved("cask", 0.222, 0.57, tarw, iron, staves=14, bulge=0.08, hoops=(0.1, 0.32, 0.68, 0.9), lid=False)
    cyl("bottom", 0.19, 0.02, (0, 0, 0.03), mat=tarw, verts=14, bev=0)
    # dark oil inside, nearly to the brim
    cyl("oil", 0.195, 0.01, (0, 0, 0.53), mat=mat("tar"), verts=20, bev=0)
    # drip runs down one side
    for k in range(3):
        a = math.radians(70 + k * 9)
        r = 0.205
        tube(f"drip{k}", [(r * math.cos(a), r * math.sin(a), 0.57), (r * 1.06 * math.cos(a), r * 1.06 * math.sin(a), 0.5 - k * 0.04)],
             0.004, mat("tar"), taper=(1.0, 0.4))


@asset("cask_lid", atlas=512, view={"pitch": 40})
def cask_lid():
    """Lid 0.42 across, 0.03 thick, origin at its underside centre; six brass
    tally marks on top, the sixth slashed across."""
    tarw = mat("wood", kind="black", age=0.6)
    for i in range(4):
        board(f"lid{i}", (0.105, 0.42, 0.025), (-0.1575 + i * 0.105, 0, 0.0125), tarw, bev=0.003)
    o = cyl("trim", 0.21, 0.03, (0, 0, 0.015), mat=tarw, verts=28, bev=0)
    o["cutter"] = True
    for i, ob in enumerate([b for b in o.users_collection[0].objects if b.name.startswith("lid")]):
        mod = ob.modifiers.new("trim", "BOOLEAN")
        mod.object = o
        mod.operation = "INTERSECT"
        mod.solver = "EXACT"
    o.hide_render = True
    cyl("knob", 0.03, 0.03, (0, 0.10, 0.04), mat=mat("wood", kind="walnut"), verts=12, bev=0.008)
    br = mat("brass", tarnish=0.5)
    for i in range(5):
        box(f"tally{i}", (0.01, 0.11, 0.004), (-0.1 + i * 0.04, -0.04, 0.027), (0, 0, j(4)), mat=br, bev=0.001)
    box("tally5", (0.01, 0.22, 0.004), (-0.02, -0.04, 0.03), (0, 0, 62), mat=br, bev=0.001)


# ------------------------------------------------------------------ the Lamp room

@asset("lamp_cage", atlas=1024, view={"yaw": 25})
def lamp_cage():
    """Wrought-iron cage for the great Lamp: 1.7 across, 2.0 high, origin at
    its base (stands on the plinth top). Lamp centre is 1.2 above the origin."""
    iron = mat("iron", rust=0.5)
    br = mat("brass", tarnish=0.9)
    R, n = 0.83, 8
    for i in range(n):
        a = 2 * math.pi * (i + 0.5) / n
        c, s = math.cos(a), math.sin(a)
        pts = [(R * c, R * s, 0.06), (R * c, R * s, 0.95), (R * c, R * s, 1.80), (0.8 * c, 0.8 * s, 1.92),
               (0.64 * c, 0.64 * s, 1.98), (0.5 * c, 0.5 * s, 1.93), (0.52 * c, 0.52 * s, 1.86)]
        poly = tube(f"bar{i}", pts, 0.02, iron, res=4, bevel_res=1)
        # twisted section in the middle of each bar (square-section feel)
        cyl(f"collar{i}a", 0.03, 0.04, (R * c, R * s, 0.5), mat=iron, verts=8, bev=0.004)
        cyl(f"collar{i}b", 0.03, 0.04, (R * c, R * s, 1.4), mat=iron, verts=8, bev=0.004)
        turned(f"foot{i}", [(0.045, 0), (0.05, 0.02), (0.03, 0.05), (0.025, 0.08)], (R * c, R * s, 0), iron, seg=8)
        # scroll between bars
        a2 = 2 * math.pi * (i + 1) / n
        mid = ((R - 0.01) * math.cos(a2), (R - 0.01) * math.sin(a2))
        tube(f"scroll{i}", [(R * c, R * s, 0.95), (mid[0], mid[1], 1.05), (R * math.cos(a + 2 * math.pi / n),
                                                                        R * math.sin(a + 2 * math.pi / n), 0.95)],
             0.009, iron, res=6, bevel_res=1)
    for z in (0.07, 0.95, 1.80):
        ring(f"band{z}", R, 0.022, (0, 0, z), iron, seg=32)
    ring("crown", 0.5, 0.02, (0, 0, 1.93), iron, seg=24)
    sphere("crown_knob", 0.05, (0, 0, 2.02), mat=br, seg=12, rings=8)
    for i in range(4):
        a = math.pi / 2 * i
        tube(f"crown_arm{i}", [(0.5 * math.cos(a), 0.5 * math.sin(a), 1.93), (0.2 * math.cos(a), 0.2 * math.sin(a), 2.0),
                               (0, 0, 2.0)], 0.014, iron, res=4, bevel_res=1)


@asset("plinth", atlas=1024, view={"yaw": 30})
def plinth():
    """Dressed stone plinth 1.2 x 1.0 x 1.2, top at 1.0."""
    st = mat("stone", color=(0.30, 0.29, 0.27), wet=0.15)
    stone_box = lambda name, size, z, b=0.01: box(name, size, (0, 0, z), (0, 0, j(0.4)), mat=st, bev=b)
    stone_box("base", (1.2, 1.2, 0.14), 0.07, 0.015)
    stone_box("base2", (1.08, 1.08, 0.08), 0.18)
    o = box("die", (0.92, 0.92, 0.64), (0, 0, 0.54), mat=st, bev=0.01, cuts=3)
    m = o.modifiers.new("taper", "SIMPLE_DEFORM")
    m.deform_method = "TAPER"
    m.factor = -0.08
    m.deform_axis = "Z"
    o.modifiers.move(1, 0)
    stone_box("cap1", (1.04, 1.04, 0.06), 0.89)
    stone_box("cap2", (1.16, 1.16, 0.08), 0.96, 0.015)
    # oil stains running down from the top
    for k in range(3):
        a = rng().uniform(-0.4, 0.4)
        box(f"stain{k}", (0.06, 0.004, 0.3), (a, 0.465 + 0.0, 0.70), mat=mat("tar"), bev=0)


# ------------------------------------------------------------------ hall

@asset("coat", atlas=1024, view={"yaw": 20, "lift": -0.1})
def coat():
    """Heavy keeper's oilskin coat on a wall peg. Origin = peg at the wall
    plane (y 0); the coat stands out toward +Y and hangs z 0.05..-0.88."""
    cloth = mat("wool", color=(0.11, 0.12, 0.14), age=1.0)
    peg = mat("wood", kind="walnut")
    turned("peg", [(0.016, 0), (0.012, 0.06), (0.014, 0.10), (0.018, 0.11), (0, 0.115)], (0, 0, 0.02), peg, seg=10,
           rot=(-80, 0, 0))
    import bmesh
    # coat body: a cylinder-ish sleeve of cloth, flattened against the wall
    prof = [(0.05, 0.04), (0.08, 0.0), (0.15, -0.06), (0.16, -0.25), (0.15, -0.5), (0.16, -0.7), (0.175, -0.88)]
    o = lathe("body", prof, mat=cloth, seg=16)
    o.scale = (1.0, 0.32, 1.0)
    o.location = (0, 0.06, 0)
    displace_noise(o, strength=0.02, scale=0.12)
    subsurf(o, 1)
    solidify(o, 0.008)
    # collar bunched over the peg
    c = lathe("collar", [(0.03, 0.06), (0.07, 0.04), (0.09, -0.01), (0.08, -0.06)], mat=cloth, seg=12)
    c.scale = (1.0, 0.6, 1.0)
    c.location = (0, 0.07, 0)
    displace_noise(c, strength=0.01, scale=0.05)
    for sx in (-1, 1):
        s = tube(f"sleeve{sx}", [(0.14 * sx, 0.06, -0.08), (0.155 * sx, 0.07, -0.35), (0.15 * sx, 0.075, -0.62)],
                 0.035, cloth, res=4, bevel_res=2, taper=(1.0, 0.95, 0.85))
    for k in range(4):
        cyl(f"button{k}", 0.009, 0.005, (0.035, 0.118, -0.2 - 0.14 * k), (90, 0, 0), mat=mat("iron", rust=0.3),
            verts=10, bev=0.001)
    box("placket", (0.012, 0.006, 0.66), (0.012, 0.116, -0.5), mat=cloth, bev=0.002)


@asset("bell", atlas=512, view={"yaw": 40})
def bell():
    """Wall bracket and bronze bell. Origin = rope attachment point under the
    bell. Wall plate at Blender y -0.40 (glTF z +0.4). Top 0.42 above origin."""
    bronze = mat("brass", tarnish=1.0)
    iron = mat("iron", rust=0.6)
    lathe("bell", [(0.0, 0.05), (0.112, 0.05), (0.115, 0.056), (0.105, 0.066), (0.085, 0.09), (0.072, 0.14),
                   (0.068, 0.20), (0.05, 0.235), (0.0, 0.245)], mat=bronze, seg=28)
    lathe("bell_in", [(0.0, 0.225), (0.045, 0.22), (0.062, 0.19), (0.065, 0.14), (0.078, 0.09), (0.1, 0.06),
                      (0.107, 0.052)], mat=bronze, seg=28)
    cyl("clapper", 0.005, 0.08, (0, 0, 0.12), mat=iron, verts=6, bev=0)
    sphere("clapper_ball", 0.018, (0, 0, 0.075), mat=iron, seg=10, rings=6)
    ring("rope_eye", 0.012, 0.003, (0, 0, 0.01), iron, rot=(90, 0, 0), seg=10)
    cyl("crown", 0.02, 0.05, (0, 0, 0.27), mat=iron, verts=10, bev=0.003)
    tube("yoke", [(0, 0.0, 0.29), (0, -0.05, 0.33), (0, -0.2, 0.33), (0, -0.40, 0.33)], 0.014, iron, res=4)
    tube("scroll", [(0, -0.39, 0.16), (0, -0.30, 0.20), (0, -0.2, 0.30), (0, -0.15, 0.33)], 0.009, iron, res=6)
    box("plate", (0.14, 0.02, 0.30), (0, -0.40, 0.27), mat=iron, bev=0.004)
    for z in (0.16, 0.38):
        cyl(f"bolt{z}", 0.012, 0.012, (0, -0.388, z), (90, 0, 0), mat=iron, verts=6, bev=0.002)


@asset("hatch", atlas=1024, view={"yaw": 25, "pitch": 35})
def hatch():
    """Cellar hatch 1.2 x 0.06 x 1.2. Origin on the hinge line (north edge,
    Blender y 0, bottom face, x centre); the panel extends to y -1.2."""
    w = mat("wood", kind="oak", age=1.5)
    iron = mat("iron", rust=0.8)
    n = 6
    wd = 1.2 / n
    for i in range(n):
        board(f"plank{i}", (wd - 0.006, 1.2, 0.042), (-0.6 + wd * (i + 0.5), -0.6, 0.021), w, bev=0.004)
    for y in (-0.15, -1.05):
        board(f"batten{y}", (1.1, 0.10, 0.012), (0, y, 0.048), w, bev=0.003)
    for x in (-0.35, 0.35):
        box(f"strap{x}", (0.06, 0.32, 0.005), (x, -0.16, 0.0565), mat=iron, bev=0.0015)
        for k in range(3):
            cyl(f"nail{x}{k}", 0.006, 0.004, (x, -0.06 - 0.1 * k, 0.06), mat=iron, verts=6, bev=0.001)
        cyl(f"knuckle{x}", 0.015, 0.10, (x, 0.0, 0.03), (0, 90, 0), mat=iron, verts=10, bev=0.002)
    box("ringplate", (0.12, 0.12, 0.004), (0, -1.0, 0.0555), mat=iron, bev=0.0015)
    r = ring("ring", 0.05, 0.007, (0, -1.0, 0.058), iron, seg=16)
    r.scale = (1, 1, 0.4)


@asset("ladder", atlas=512, view={"yaw": 30})
def ladder():
    """0.5 wide x 2.2 high x 0.08 deep, in the XZ plane (glTF XY)."""
    w = mat("wood", kind="grey", age=1.5)
    for x in (-0.22, 0.22):
        board(f"rail{x}", (0.06, 0.08, 2.2), (x, 0, 1.1), w, bev=0.006)
    for i in range(7):
        z = 0.25 + i * 0.3
        turned(f"rung{i}", [(0.018, 0), (0.021, 0.03), (0.022, 0.2), (0.021, 0.37), (0.018, 0.40)], (-0.2, 0, z),
               w, seg=8, rot=(0, 90, 0))
