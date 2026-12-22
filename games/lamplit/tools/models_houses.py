"""LAMPLIT models: the four harbour houses.

What main.cpp relies on (see CONTRACT in make_models.py for the boxes):
  - parts "walls" and "roof" are tinted per instance (baked as neutral detail);
  - glow_0 is the ground-floor window the candle shelf hangs under (so it has no sill of its
    own: the shelf is its sill), the other glow_N are the remaining windows;
  - the front wall is at Blender y = d / 2, the door's centre x and its top (z = 1.72, house_d
    1.6) are where the oil lamp's bracket goes (0.12 above the door's top), so nothing else
    may sit in the 0.6 m above a door;
  - houses stand side by side 0.12 m apart: the bounding box's width is their spacing.
"""
import math

from mathutils import Matrix, Vector

import modelkit as K
from modelkit import axis_frame, frame

CANDLE = "#ffb050"


def std_mats(M, trim="#3d3530", door="#4a3528", shutter=None, stone="#7a746b", brick=("#9a5236", "#6e3526")):
    M.mat("plaster", K.plaster())                       # neutral: the game tints the walls
    M.mat("tiles", K.roof_tiles())                      # neutral: the game tints the roof
    M.mat("trim", K.painted_wood(trim, chips=0.3))
    M.mat("timber", K.wood("#4c3424", tone=0.25))
    M.mat("stone", K.stone(stone, damp=0.5))
    M.mat("door", K.painted_wood(door, chips=0.45, under="#5a4630"))
    M.mat("iron", K.iron(rust=0.5))
    M.mat("brass", K.brass())
    M.mat("brick", K.bricks(*brick, damp=0.0, soot=0.5))
    M.mat("pot", K.clay("#a8583a"))
    M.mat("lead", K.surface("#5c6066", color2="#3e4248", rough=0.55, metal=0.7, dirt=0.5, bump=0.15))
    if shutter:
        M.mat("shutter", K.painted_wood(shutter, chips=0.4))
    M.mat("soil", K.surface("#2a2019", rough=1.0, bump=0.8, bump_scale=120.0))
    M.mat("leaf", K.foliage("#33522f", "#4f7a3a"))
    M.mat("bloom", K.surface("#c8452e", color2="#e8a23a", mottle=0.9, mottle_scale=30.0, tone=0.3, hue=0.08,
                             rough=0.6, dirt=0.2, bump=0.1))


def pane_mat(M, ww, wh, curtains=True):
    key = f"pane_{ww:.2f}x{wh:.2f}{'' if curtains else 'n'}"
    if key not in M.mats:
        M.mat(key, K.window_mat(ww, wh, curtains=curtains), density=1.6)
    return key


def window(M, b, glass, x, z, ww, wh, wall_y, *, sill=True, lintel="timber", shutters=False, bars=(1, 1),
           planter=False, casing=0.065, depth=0.085, sill_mat="stone"):
    """A sash window on a wall facing Blender +Y at y = wall_y; (x, z) is the glass's bottom
    centre. The pane (glow part) stays at the wall plane; the casing stands `depth` proud.
    bars: glazing bars (vertical count, horizontal count)."""
    t = casing
    glass.box((ww, 0.04, wh), (x, wall_y - 0.01, z + wh / 2), mat=pane_mat(M, ww, wh), bevel=0, grain="x",
              exact=True)
    yc = wall_y + depth / 2
    for sx in (-1, 1):
        b.box((t, depth, wh + 2 * t), (x + sx * (ww / 2 + t / 2), yc, z + wh / 2), mat="trim")
    b.box((ww, depth, t), (x, yc, z + wh + t / 2), mat="trim")
    b.box((ww, depth, t), (x, yc, z - t / 2), mat="trim")
    # inner sash and glazing bars, set back from the casing's face
    ys = wall_y + 0.028
    s = 0.028
    for sx in (-1, 1):
        b.box((s, 0.03, wh), (x + sx * (ww / 2 - s / 2), ys, z + wh / 2), mat="trim", bevel=0.004)
    for zz in (z + s / 2, z + wh - s / 2):
        b.box((ww - 2 * s, 0.03, s), (x, ys, zz), mat="trim", bevel=0.004)
    nv, nh = bars
    for i in range(nv):
        bx = x - ww / 2 + ww * (i + 1) / (nv + 1)
        b.box((0.022, 0.026, wh - 2 * s), (bx, ys, z + wh / 2), mat="trim", bevel=0.003)
    for j in range(nh):
        bz = z + wh * (j + 1) / (nh + 1) + (wh * 0.05 if nh == 1 else 0.0)
        b.box((ww - 2 * s, 0.03, 0.03), (x, ys, bz), mat="trim", bevel=0.004)
    if sill:
        b.box((ww + 2 * t + 0.1, depth + 0.07, 0.05), (x, wall_y + (depth + 0.07) / 2, z - t - 0.025), mat=sill_mat,
              bevel=0.01)
    if lintel == "timber":
        b.box((ww + 2 * t + 0.16, 0.06, 0.11), (x, wall_y + 0.02, z + wh + t + 0.055), mat="timber", bevel=0.01)
    elif lintel == "arch":
        n = 7
        R = (ww / 2 + t) / math.sin(math.radians(32))
        cz = z + wh + t - R * math.cos(math.radians(32))
        for i in range(n):
            a = math.radians(-32 + 64 * (i + 0.5) / n)
            px, pz = x + (R + 0.07) * math.sin(a), cz + (R + 0.07) * math.cos(a)
            b.box((2 * (R + 0.07) * math.sin(math.radians(32)) / n - 0.006, 0.06, 0.14), (px, wall_y + 0.015, pz),
                  rot=(0, math.degrees(a), 0), mat="stone", bevel=0.008, grain="z")
    if shutters:
        pw = ww / 2 + t * 0.6
        for sx in (-1, 1):
            x_in = x + sx * (ww / 2 + t + 0.012)
            # planks run up; u points to screen-right (Blender -X) so the face looks out (+Y)
            ox = x_in if sx < 0 else x_in + pw
            b.planks((ox, wall_y + 0.012, z - t), (-1, 0, 0), (0, 0, 1), pw, wh + 2 * t, mat="shutter", plank=pw / 3,
                     thick=0.024, gap=0.005, vary=0.08, bevel=0.004)
            cx = x_in + sx * pw / 2
            for zz in (z + wh * 0.16, z + wh * 0.84):
                b.box((pw - 0.02, 0.018, 0.05), (cx, wall_y + 0.045, zz), mat="shutter", bevel=0.004)
                b.box((0.09, 0.012, 0.022), (x_in + sx * 0.03, wall_y + 0.06, zz), mat="iron", bevel=0.003)
    if planter:
        pz = z - t - 0.05
        pw = ww + 0.12
        py = wall_y + 0.11
        for sy, dd in ((-0.065, 0.016), (0.065, 0.016)):
            b.box((pw, dd, 0.13), (x, py + sy, pz - 0.065), mat="timber", bevel=0.004)
        for sx in (-1, 1):
            b.box((0.016, 0.13, 0.13), (x + sx * (pw / 2 - 0.008), py, pz - 0.065), mat="timber", bevel=0.004)
        b.box((pw - 0.02, 0.12, 0.02), (x, py, pz - 0.12), mat="timber", bevel=0)
        b.box((pw - 0.03, 0.115, 0.02), (x, py, pz - 0.02), mat="soil", bevel=0)
        rnd = M.rnd
        k = max(3, int(pw / 0.085))
        for i in range(k):
            px = x - pw / 2 + pw * (i + 0.5) / k + rnd.uniform(-0.015, 0.015)
            hgt = rnd.uniform(0.05, 0.11)
            b.blob(rnd.uniform(0.04, 0.06), loc=(px, py + rnd.uniform(-0.02, 0.03), pz + hgt * 0.5), mat="leaf",
                   subdiv=1, scale=(1.0, 0.9, 1.1), noise=0.3, noise_scale=2.0)
            if rnd.random() < 0.75:
                b.sphere(0.02, loc=(px + rnd.uniform(-0.02, 0.02), py + 0.045, pz + hgt + rnd.uniform(0.0, 0.03)),
                         mat="bloom", segs=6, rings=4)


def door(M, b, x, wall_y, w=0.72, h=1.42, z0=0.3, step_w=None, planks=5, knocker=True):
    """A plank door in a timber frame on a wall facing +Y, with a stone step. Its top is at
    z0 + h; the 0.6 m above it is left clear for the oil lamp's bracket."""
    fw, fd = 0.085, 0.09
    for sx in (-1, 1):
        b.box((fw, fd, h), (x + sx * (w / 2 + fw / 2), wall_y + fd / 2 - 0.01, z0 + h / 2), mat="timber", bevel=0.01)
    b.box((w + 2 * fw + 0.08, fd + 0.01, 0.1), (x, wall_y + fd / 2 - 0.005, z0 + h + 0.05), mat="timber", bevel=0.012)
    # the leaf: vertical planks, set back in the frame
    b.planks((x + w / 2, wall_y + 0.005, z0), (-1, 0, 0), (0, 0, 1), w, h, mat="door", plank=w / planks, thick=0.035,
             gap=0.006, vary=0.1, bevel=0.005)
    # strap hinges, studs, ring handle and escutcheon
    hx = x + w / 2
    for zz in (z0 + h * 0.18, z0 + h * 0.8):
        b.box((w * 0.62, 0.012, 0.045), (hx - w * 0.31 - 0.01, wall_y + 0.046, zz), mat="iron", bevel=0.004)
        b.cyl(0.016, 0.07, loc=(hx - 0.012, wall_y + 0.05, zz), mat="iron", segs=8, bevel=0.003)
        for k in range(3):
            b.sphere(0.009, loc=(hx - 0.07 - k * w * 0.2, wall_y + 0.054, zz), mat="iron", segs=6, rings=4)
    kx = x - w * 0.33
    b.box((0.05, 0.01, 0.13), (kx, wall_y + 0.045, z0 + h * 0.5), mat="iron", bevel=0.004)
    if knocker:
        b.torus(0.035, 0.007, loc=(kx, wall_y + 0.058, z0 + h * 0.5 - 0.01), rot=(80, 0, 0), mat="iron", segs=14,
                tube=6)
    # step: two worn stone slabs
    sw = step_w or (w + 0.34)
    b.box((sw, 0.38, z0 * 0.55), (x, wall_y + 0.19, z0 * 0.275), mat="stone", bevel=0.015, jitter=0.004)
    b.box((sw - 0.1, 0.22, z0 * 0.45), (x, wall_y + 0.11, z0 * 0.55 + z0 * 0.225), mat="stone", bevel=0.015,
          jitter=0.004)


def slope(M, b, roof, e0, e1, v, length, kind="flat", tile=(0.24, 0.34), exposure=0.2, deck=0.05, thick=0.022):
    """One roof slope: a timber deck (body) under overlapping tiles (roof part). e0 -> e1 is
    the eave, `v` the unit vector up the slope; the outside is (e1 - e0) x v."""
    e0, e1, v = Vector(e0), Vector(e1), Vector(v).normalized()
    u = (e1 - e0).normalized()
    n = u.cross(v).normalized()
    wd = (e1 - e0).length
    c = e0 + u * wd / 2 + v * length / 2 - n * (deck / 2)
    b.box((wd, length, deck), mat="timber", matrix=frame(c, u, v, n), bevel=0.006, grain="x")
    roof.shingles(e0 - v * 0.035, u, v, wd, length + 0.035, mat="tiles", tile=tile, exposure=exposure, kind=kind,
                  thick=thick, lift=0.004)
    return n


def ridge(M, roof, p0, p1, r=0.085, piece=0.3):
    """A row of half-round ridge tiles from p0 to p1 (the other half is inside the roof)."""
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    k = max(1, int(round(d.length / piece)))
    for i in range(k):
        a = p0 + d * (i / k)
        c = p0 + d * ((i + 1) / k) + d.normalized() * 0.02
        roof.limb(a, c, r * (1.0 + 0.06 * (i % 2)), r * 0.94, mat="tiles", segs=10, caps=True)


def chimney(M, b, x, y, z0, z1, size=0.36, pots=2, stack=None, stack_mat="brick"):
    """A brick stack from z0 (inside the roof) to z1, stone cap, clay pots, lead flashing.
    `stack`: the part the brickwork goes into (default `b`; the walls part with a neutral
    brick material when the stack is tinted with the walls)."""
    st = stack or b
    st.box((size, size, z1 - z0), (x, y, (z0 + z1) / 2), mat=stack_mat, bevel=0.006)
    st.box((size + 0.05, size + 0.05, 0.05), (x, y, z1 - 0.16), mat=stack_mat, bevel=0.008)
    b.box((size + 0.11, size + 0.11, 0.07), (x, y, z1 + 0.035), mat="stone", bevel=0.015)
    k = pots
    for i in range(k):
        px = x + (i - (k - 1) / 2) * (size * 0.52)
        b.lathe([(0.062, 0.0), (0.07, 0.02), (0.058, 0.05), (0.05, 0.14), (0.062, 0.165), (0.066, 0.18),
                 (0.05, 0.18), (0.046, 0.06)], loc=(px, y, z1 + 0.07), mat="pot", segs=12, cap_bottom=False,
                cap_top=False)
    return z1 + 0.25


def flashing(M, b, x, y, z, size=0.36, pitch=45.0, axis="x"):
    """A lead apron where a chimney meets the tiles."""
    b.box((size + 0.1, size + 0.1, 0.03), (x, y, z), rot=((0, pitch, 0) if axis == "x" else (pitch, 0, 0)), mat="lead",
          bevel=0.004)


def plinth(M, b, w, d, h=0.3, proud=0.04):
    """Stone footing: coursed blocks on the front and the sides, a plain slab behind."""
    hw, hd = w / 2 + proud, d / 2 + proud
    b.masonry((hw, hd, 0.0), (-1, 0, 0), (0, 0, 1), 2 * hw, h, mat="stone", course=(h, h), length=(0.35, 0.6),
              depth=0.12, proud=0.012, bevel=0.012)
    b.masonry((hw, -hd, 0.0), (0, 1, 0), (0, 0, 1), 2 * hd, h, mat="stone", course=(h, h), length=(0.4, 0.7),
              depth=0.12, proud=0.01, bevel=0.012)
    b.masonry((-hw, hd, 0.0), (0, -1, 0), (0, 0, 1), 2 * hd, h, mat="stone", course=(h, h), length=(0.4, 0.7),
              depth=0.12, proud=0.01, bevel=0.012)
    b.box((2 * hw - 0.1, 0.1, h), (0, -hd + 0.05, h / 2), mat="stone", bevel=0)


def quoins(M, b, w, wall_y, z0, z1, side_depth=0.3, mat="stone", ln=(0.3, 0.19), hgt=0.24):
    """Alternating corner stones up the two front corners."""
    k = int((z1 - z0) / hgt)
    hgt = (z1 - z0) / k
    for sx in (-1, 1):
        for i in range(k):
            l = ln[0] if i % 2 == 0 else ln[1]
            b.box((l, 0.05, hgt - 0.012), (sx * (w / 2 - l / 2 + 0.02), wall_y + 0.012, z0 + hgt * (i + 0.5)),
                  mat=mat, bevel=0.012, jitter=0.003, grain="x")
            sd = side_depth if i % 2 else side_depth * 0.62
            b.box((0.05, sd, hgt - 0.012), (sx * (w / 2 + 0.012), wall_y - sd / 2 + 0.02, z0 + hgt * (i + 0.5)),
                  mat=mat, bevel=0.012, jitter=0.003, grain="y")


def wall_tie(M, b, x, z, wall_y):
    """An iron anchor plate (the end of a floor beam's tie rod)."""
    b.box((0.03, 0.014, 0.3), (x, wall_y + 0.008, z), mat="iron", bevel=0.004)
    for dz in (-0.12, 0.12):
        b.box((0.09, 0.014, 0.03), (x, wall_y + 0.008, z + dz), mat="iron", bevel=0.004)


def hoist(M, b, x, z, wall_y, reach=0.36):
    """A warehouse hoist beam over the attic window, with a pulley block and a hook."""
    b.box((0.09, reach + 0.1, 0.11), (x, wall_y + reach / 2 - 0.05, z), mat="timber", bevel=0.012)
    b.limb((x, wall_y + 0.02, z - 0.3), (x, wall_y + reach * 0.8, z - 0.05), 0.022, mat="timber", segs=6)
    hy = wall_y + reach - 0.06
    b.box((0.03, 0.05, 0.03), (x, hy, z - 0.07), mat="iron", bevel=0.004)
    b.cyl(0.04, 0.026, loc=(x, hy, z - 0.13), rot=(0, 90, 0), mat="iron", segs=12, bevel=0.004)
    b.rope([(x, hy + 0.035, z - 0.13), (x, hy + 0.037, z - 0.3), (x, hy + 0.035, z - 0.42)], r=0.008, mat="rope")
    pts = [(x, hy + 0.035 + 0.03 * math.sin(a), z - 0.46 - 0.03 * (1 - math.cos(a))) for a in
           [math.pi * i / 6 for i in range(8)]]
    b.tube([(x, hy + 0.035, z - 0.42)] + pts, 0.007, mat="iron", segs=6)


def step(M, b, x, wall_y, sw, z0=0.3, mat="stone"):
    """Two worn stone slabs in front of a door (as door() makes them)."""
    b.box((sw, 0.38, z0 * 0.55), (x, wall_y + 0.19, z0 * 0.275), mat=mat, bevel=0.015, jitter=0.004)
    b.box((sw - 0.1, 0.22, z0 * 0.45), (x, wall_y + 0.11, z0 * 0.55 + z0 * 0.225), mat=mat, bevel=0.015,
          jitter=0.004)


def barge(M, b, eave, v, n, L, mat="trim", drop=0.13, thick=0.026, back=0.075):
    """A barge board under a gable verge. `eave`: its lower end on the roof plane, `v`: the unit
    vector up the slope, `n`: the roof's outward normal."""
    eave, v, n = Vector(eave), Vector(v).normalized(), Vector(n).normalized()
    mid = eave + v * (L / 2) - n * back
    b.box((thick, L + 0.02, drop), mat=mat, matrix=frame(mid, v.cross(n), v, n), bevel=0.006, grain="y")


def side_gable_roof(M, b, roof, w, h, ridge_z, y_front, y_back, oh=0.2, oh_x=0.14, barge_mat="trim", **tiles):
    """A roof with its ridge along X at y = 0 and eaves to the front and the back: the walls
    are at y_front (> 0) and y_back (< 0), `h` high. Returns {+1: front, -1: back} with each
    slope's eave point (at x = 0), up vector, normal, length and pitch in degrees."""
    top = Vector((0.0, 0.0, ridge_z))
    x0, x1 = -w / 2 - oh_x, w / 2 + oh_x
    out = {}
    for sy, yw in ((1, y_front), (-1, y_back)):
        run, rise = abs(yw), ridge_z - h
        ln = math.hypot(run, rise)
        c, s = run / ln, rise / ln
        L = ln + oh
        v = Vector((0.0, -sy * c, s))
        ev = top - v * L
        if sy > 0:
            e0, e1 = (x1, ev.y, ev.z), (x0, ev.y, ev.z)
        else:
            e0, e1 = (x0, ev.y, ev.z), (x1, ev.y, ev.z)
        n = slope(M, b, roof, e0, e1, v, L, **tiles)
        for xx in (x0 + 0.013, x1 - 0.013):
            barge(M, b, (xx, ev.y, ev.z), v, n, L, mat=barge_mat)
        out[sy] = {"eave": ev, "v": v, "n": n, "L": L, "pitch": math.degrees(math.atan2(rise, run))}
    ridge(M, roof, (x0 + 0.005, 0, ridge_z + 0.035), (x1 - 0.03, 0, ridge_z + 0.035))
    return out


def flat_arch(M, b, x, z, width, wall_y, hgt=0.14, mat="stone", n=5, splay=0.16, key=0.035):
    """A flat stone arch (splayed voussoirs, a taller keystone standing proud) over an opening
    `width` wide whose head is at z."""
    for i in range(n):
        x0 = -width / 2 + width * i / n
        x1 = x0 + width / n
        mid = (i == n // 2)
        zt = z + hgt + (key if mid else 0.0)
        zb = z - (0.012 if mid else 0.0)
        g = 0.004
        pts = [(x + x0 + g, zb), (x + x1 - g, zb), (x + x1 * (1 + splay) - g, zt), (x + x0 * (1 + splay) + g, zt)]
        b.extrude(pts, wall_y - 0.01, wall_y + (0.062 if mid else 0.042), mat=mat, plane="xz", bevel=0.008)


def round_window(M, b, glass, x, z, r, wall_y, mat="stone"):
    """A round window: a 16-sided pane (glow part) in a ring of eight stone voussoirs, the four
    on the axes larger; a round sash with a cross of glazing bars."""
    n = 16
    pts = [(x + r * math.cos(2 * math.pi * (i + 0.5) / n), z + r * math.sin(2 * math.pi * (i + 0.5) / n))
           for i in range(n)]
    faces = glass.extrude(pts, wall_y - 0.03, wall_y + 0.01, mat=pane_mat(M, 2 * r, 2 * r, curtains=False),
                          plane="xz", bevel=0)
    glass.relocal(faces, Matrix.Translation((x, wall_y - 0.01, z)))
    ri = r - 0.015
    for j in range(8):
        am = math.radians(90 + 45 * j)
        da = math.radians(22.5 - 0.5)
        big = (j % 2 == 0)
        ro = r + (0.16 if big else 0.12)
        ang = (am - da, am, am + da)
        ring = [(x + ri * math.cos(a), z + ri * math.sin(a)) for a in ang] + \
               [(x + ro * math.cos(a), z + ro * math.sin(a)) for a in reversed(ang)]
        b.extrude(ring, wall_y - 0.01, wall_y + (0.07 if big else 0.048), mat=mat, plane="xz", bevel=0.008)
    b.torus(r - 0.028, 0.017, loc=(x, wall_y + 0.022, z), rot=(90, 0, 0), mat="trim", segs=20, tube=6)
    b.box((0.022, 0.024, 2 * r - 0.05), (x, wall_y + 0.022, z), mat="trim", bevel=0.003)
    b.box((2 * r - 0.05, 0.026, 0.022), (x, wall_y + 0.022, z), mat="trim", bevel=0.003)


def town_door(M, b, x, wall_y, w=0.72, top=1.72, z0=0.3, mat="stone", leaf_h=1.12):
    """A panelled door in a stone surround (pilasters, a flat cornice no higher than a timber
    lintel: the oil lamp hangs above it) with a sunburst fanlight under the cornice."""
    pw, pd = 0.09, 0.1
    for sx in (-1, 1):
        px = x + sx * (w / 2 + pw / 2)
        b.box((pw, pd, top - z0), (px, wall_y + pd / 2 - 0.01, (z0 + top) / 2), mat=mat, bevel=0.01, grain="z")
        b.box((pw + 0.035, pd + 0.025, 0.13), (px, wall_y + pd / 2, z0 + 0.065), mat=mat, bevel=0.012)
        b.box((pw + 0.035, pd + 0.025, 0.055), (px, wall_y + pd / 2, top - 0.03), mat=mat, bevel=0.012)
    b.box((w + 2 * pw + 0.13, pd + 0.045, 0.1), (x, wall_y + pd / 2 + 0.008, top + 0.05), mat=mat, bevel=0.016)
    b.box((w + 2 * pw + 0.05, pd + 0.015, 0.03), (x, wall_y + pd / 2, top - 0.0), mat=mat, bevel=0.008)
    # the leaf: stiles and rails round six raised panels
    b.box((w, 0.035, leaf_h), (x, wall_y + 0.002, z0 + leaf_h / 2), mat="door", bevel=0.004, grain="z")
    for sx in (-1, 1):
        b.box((0.075, 0.02, leaf_h), (x + sx * (w / 2 - 0.0375), wall_y + 0.028, z0 + leaf_h / 2), mat="door",
              bevel=0.004)
    b.box((0.07, 0.02, leaf_h), (x, wall_y + 0.028, z0 + leaf_h / 2), mat="door", bevel=0.004)
    rows = ((0.0875, 0.4675), (0.5275, 0.7825), (0.8425, leaf_h - 0.07))
    for zr in (0.05, 0.4975, 0.8125, leaf_h - 0.04):
        b.box((w - 0.15, 0.02, 0.075 if zr < 0.1 else 0.06), (x, wall_y + 0.028, z0 + zr), mat="door", bevel=0.004,
              grain="x")
    for sx in (-1, 1):
        for za, zb in rows:
            b.box((0.226, 0.016, zb - za - 0.024), (x + sx * 0.16, wall_y + 0.024, z0 + (za + zb) / 2), mat="door",
                  bevel=0.01, grain="z")
    b.sphere(0.024, loc=(x - w / 2 + 0.04, wall_y + 0.062, z0 + 0.52), mat="brass", segs=10, rings=6)
    b.cyl(0.03, 0.012, loc=(x - w / 2 + 0.04, wall_y + 0.042, z0 + 0.52), rot=(90, 0, 0), mat="brass", segs=10,
          bevel=0.003)
    b.box((0.05, 0.012, 0.06), (x, wall_y + 0.042, z0 + 0.8), mat="iron", bevel=0.004)
    b.torus(0.03, 0.007, loc=(x, wall_y + 0.054, z0 + 0.775), rot=(80, 0, 0), mat="iron", segs=12, tube=6)
    # transom bar and fanlight
    zf = z0 + leaf_h + 0.045
    fh = top - zf
    b.box((w, 0.075, 0.045), (x, wall_y + 0.022, z0 + leaf_h + 0.0225), mat="trim", bevel=0.008)
    b.box((w, 0.02, fh), (x, wall_y - 0.002, zf + fh / 2), mat="dglass", bevel=0)
    yb = wall_y + 0.02
    for sx in (-1, 1):
        b.box((0.03, 0.03, fh), (x + sx * (w / 2 - 0.015), yb, zf + fh / 2), mat="trim", bevel=0.004)
    b.box((w, 0.03, 0.028), (x, yb, top - 0.014), mat="trim", bevel=0.004)
    b.cyl(0.055, 0.03, loc=(x, yb, zf), rot=(90, 0, 0), mat="trim", segs=14, bevel=0.004)
    for deg in (22, 45, 68, 90, 112, 135, 158):
        a = math.radians(deg)
        ln = min((w / 2 - 0.02) / max(abs(math.cos(a)), 1e-6), (fh - 0.02) / math.sin(a))
        b.limb((x, yb, zf), (x + ln * math.cos(a), yb, zf + ln * math.sin(a)), 0.0085, mat="trim", segs=6,
               caps=False)
    arc = [(x + 0.2 * math.cos(math.radians(a)), yb, zf + 0.135 * math.sin(math.radians(a)))
           for a in range(4, 180, 13)]
    b.tube(arc, 0.008, mat="trim", segs=6)
    step(M, b, x, wall_y, w + 0.34, z0)


def gutter(M, b, x0, x1, y, z, r=0.045, mat="lead", brackets=6, fascia_y=None):
    """A half-round gutter along X: its rim at height z, its centre line at y; iron brackets
    back to the fascia at fascia_y."""
    k = 8
    ri = r - 0.009
    outer = [(y + r * math.cos(math.pi + math.pi * i / k), z + r * math.sin(math.pi + math.pi * i / k))
             for i in range(k + 1)]
    inner = [(y + ri * math.cos(-math.pi * i / k), z + ri * math.sin(-math.pi * i / k)) for i in range(k + 1)]
    b.extrude(outer + inner, x0, x1, mat=mat, plane="yz", bevel=0, smooth=True)
    for xe in (x0 + 0.004, x1 - 0.004):
        cap = [(y + ri * math.cos(math.pi + math.pi * i / k), z + ri * math.sin(math.pi + math.pi * i / k))
               for i in range(k + 1)]
        b.extrude(cap, xe - 0.004, xe + 0.004, mat=mat, plane="yz", bevel=0)
    fy = fascia_y if fascia_y is not None else y - r - 0.02
    for i in range(brackets):
        bx = x0 + (x1 - x0) * (i + 0.5) / brackets
        b.box((0.024, r * 2 + 0.012, 0.01), (bx, y, z - r - 0.005), mat="iron", bevel=0.003)
        b.box((0.024, 0.01, r + 0.02), (bx, y - r - 0.005, z - r / 2 + 0.005), mat="iron", bevel=0.003)
        b.box((0.024, max(0.012, y - r - fy), 0.01), (bx, (y - r + fy) / 2, z + 0.008), mat="iron", bevel=0.003)


def downpipe(M, b, x, y_gutter, z_gutter, wall_y, z_shoe=0.34, r=0.03, mat="lead"):
    """A rainwater pipe from a gutter outlet back to the wall, down it and out through a shoe."""
    yw = wall_y + 0.095
    b.cyl(r + 0.012, 0.05, loc=(x, y_gutter, z_gutter - 0.065), mat=mat, segs=10, r2=r + 0.022, bevel=0.003)
    pts = [(x, y_gutter, z_gutter - 0.08), (x, y_gutter, z_gutter - 0.13), (x, y_gutter - 0.02, z_gutter - 0.18),
           (x, yw + 0.02, z_gutter - 0.3), (x, yw, z_gutter - 0.36), (x, yw, z_gutter - 0.5), (x, yw, z_shoe + 0.14),
           (x, yw + 0.012, z_shoe + 0.07), (x, yw + 0.05, z_shoe + 0.02), (x, yw + 0.1, z_shoe)]
    b.tube(pts, r, mat=mat, segs=10)
    zs = [z_gutter - 0.5, (z_gutter + z_shoe) / 2 - 0.1, z_shoe + 0.2]
    for zz in zs:
        b.cyl(r + 0.009, 0.04, loc=(x, yw, zz), mat=mat, segs=10, bevel=0.004)
        b.box((0.12, 0.012, 0.03), (x, yw - r + 0.004, zz - 0.045), mat="iron", bevel=0.003)
        b.box((0.02, yw - r - wall_y + 0.01, 0.02), (x, (yw - r + wall_y) / 2, zz - 0.045), mat="iron", bevel=0.003)


def ivy(M, b, path, normal, spread=0.15, stepl=0.13, size=(0.055, 0.09), stem=0.014, thin=0.6):
    """Ivy climbing a wall along a polyline that lies on it (`normal`: the wall's outward
    normal): a woody stem and clumps of leaves that thin out toward the tip."""
    rnd = M.rnd
    nrm = Vector(normal).normalized()
    pts = [Vector(p) for p in path]
    k = len(pts)
    b.tube([p + nrm * 0.012 for p in pts], [stem * (1.0 - 0.7 * i / (k - 1)) for i in range(k)], mat="vine", segs=5)
    seg = [(pts[i + 1] - pts[i]).length for i in range(k - 1)]
    total = sum(seg)
    flat = Vector((1, 1, 1)) - Vector([abs(c) for c in nrm]) * 0.55
    dd = stepl * 0.5
    while dd < total:
        acc, i = dd, 0
        while i < k - 2 and acc > seg[i]:
            acc -= seg[i]
            i += 1
        t = (pts[i + 1] - pts[i]).normalized()
        p = pts[i] + t * acc
        side = t.cross(nrm).normalized()
        f = 1.0 - thin * dd / total
        for j in range(2):
            off = side * rnd.uniform(-spread, spread) * f + t * rnd.uniform(-0.04, 0.04)
            rr = rnd.uniform(*size) * (0.75 + 0.25 * f) * (1.0 if j == 0 else 0.75)
            b.blob(rr, loc=p + off + nrm * (0.02 + rr * 0.3), mat="leaf", subdiv=2 if j == 0 else 1,
                   scale=tuple(flat), noise=0.38, noise_scale=1.8, flatten_below=0.004)
        dd += stepl


def bench(M, b, x, y, length=0.62, depth=0.26, hgt=0.4):
    """A plank bench standing along the wall (its length along X)."""
    b.planks((x - length / 2, y + depth / 2, hgt - 0.034), (0, -1, 0), (1, 0, 0), depth, length, mat="timber",
             plank=depth / 2, thick=0.034, gap=0.008, vary=0.1)
    for sx in (-1, 1):
        lx = x + sx * (length / 2 - 0.085)
        b.box((0.034, depth - 0.05, hgt - 0.034), (lx, y, (hgt - 0.034) / 2), mat="timber", grain="z")
        b.box((0.02, 0.035, 0.035), (lx + sx * 0.027, y, hgt * 0.42), mat="timber", bevel=0.004)   # tusk tenon
    b.box((length - 0.1, 0.028, 0.07), (x, y, hgt * 0.42), mat="timber", grain="x")


def boot_scraper(M, b, x, y):
    """An iron boot scraper set in a stone block."""
    b.box((0.26, 0.13, 0.06), (x, y, 0.03), mat="stone", bevel=0.012, jitter=0.003)
    for sx in (-1, 1):
        b.limb((x + sx * 0.095, y, 0.05), (x + sx * 0.095, y, 0.21), 0.009, 0.008, mat="iron", segs=6)
        b.sphere(0.014, loc=(x + sx * 0.095, y, 0.222), mat="iron", segs=8, rings=5)
        pts = [(x + sx * (0.095 + 0.03 * (1 - math.cos(a))), y, 0.13 - 0.03 * math.sin(a)) for a in
               [math.pi * i / 5 for i in range(6)]]
        b.tube(pts, 0.006, mat="iron", segs=5)
    b.box((0.19, 0.008, 0.04), (x, y, 0.145), mat="iron", bevel=0.002)


def tub(M, b, x, y, r=0.15, hgt=0.3):
    """A coopered tub of rainwater."""
    b.lathe([(r * 0.87, 0.0), (r * 0.9, 0.012), (r, hgt - 0.01), (r, hgt), (r - 0.016, hgt), (r - 0.026, 0.05)],
            loc=(x, y, 0.0), mat="timber", segs=18)
    for zz, k in ((hgt * 0.22, 0.93), (hgt * 0.8, 0.985)):
        b.torus(r * k + 0.003, 0.007, loc=(x, y, zz), mat="iron", segs=18, tube=5)
    b.cyl(r - 0.018, 0.01, loc=(x, y, hgt * 0.78), mat="water", segs=18, bevel=0)


def lobster_pot(M, b, x, y, length=0.42, r=0.15):
    """A lath lobster pot lying along the wall: slatted base, bent hoops, laths over them, a
    rope becket and a cork float beside it."""
    z0 = 0.012
    b.planks((x - length / 2, y + r, z0), (0, -1, 0), (1, 0, 0), 2 * r, length, mat="timber", plank=0.062,
             thick=0.014, gap=0.014, vary=0.1, bevel=0.003)
    hoops = 4
    for i in range(hoops):
        hx = x - length / 2 + 0.02 + (length - 0.04) * i / (hoops - 1)
        b.torus(r - 0.012, 0.009, matrix=frame((hx, y, z0 + 0.014), (0, 1, 0), (0, 0, 1), (1, 0, 0)), mat="withy",
                segs=10, tube=5, arc=180.0)
    for kk in range(7):
        a = math.radians(12 + 156 * kk / 6)
        rad = Vector((0, math.cos(a), math.sin(a)))
        tan = Vector((0, -math.sin(a), math.cos(a)))
        c = Vector((x, y, z0 + 0.014)) + rad * (r + 0.001)
        b.box((length, 0.03, 0.008), mat="timber", matrix=frame(c, (1, 0, 0), -tan, rad), bevel=0.003, grain="x")
    # netted ends: a rope ring (the eye) held by spokes
    for sx in (-1, 1):
        ex = x + sx * (length / 2 - 0.02)
        cz = z0 + 0.014 + r * 0.42
        b.torus(0.045, 0.006, matrix=frame((ex, y, cz), (0, 1, 0), (0, 0, 1), (1, 0, 0)), mat="rope", segs=10,
                tube=4)
        for deg in (15, 52, 90, 128, 165):
            a = math.radians(deg)
            b.limb((ex, y + 0.045 * math.cos(a), cz + 0.045 * math.sin(a)),
                   (ex, y + (r - 0.02) * math.cos(a), z0 + 0.014 + (r - 0.02) * math.sin(a)), 0.004, mat="rope",
                   segs=4, caps=False)
        for sy in (-1, 1):
            b.limb((ex, y + sy * 0.035, cz - 0.03), (ex, y + sy * (r - 0.04), z0 + 0.016), 0.004, mat="rope", segs=4,
                   caps=False)
    b.rope([(x + length / 2 - 0.05, y + 0.02, z0 + r + 0.02), (x + length / 2 + 0.02, y + 0.05, z0 + r * 0.8),
            (x + length / 2 + 0.035, y + 0.07, 0.07), (x + length / 2 + 0.03, y + 0.11, 0.012),
            (x + length / 2 - 0.03, y + 0.17, 0.012)], r=0.008, mat="rope", segs=6)


def boots(M, b, x, y):
    """A pair of sea boots left by the door."""
    for dx, lean, yaw in ((-0.055, 0.0, -8.0), (0.06, 0.035, 14.0)):
        bx = x + dx
        b.lathe([(0.04, 0.0), (0.045, 0.03), (0.04, 0.09), (0.046, 0.27), (0.052, 0.3), (0.044, 0.3), (0.038, 0.2)],
                loc=(bx, y - 0.02, 0.0), rot=(0, lean * 100, 0), mat="leather", segs=10, cap_top=False)
        b.sphere(0.05, loc=(bx + math.sin(math.radians(yaw)) * 0.05, y + 0.045, 0.036), scale=(0.88, 1.75, 0.72),
                 rot=(0, 0, -yaw), mat="leather", segs=10, rings=6)
        b.box((0.085, 0.2, 0.012), (bx + math.sin(math.radians(yaw)) * 0.04, y + 0.03, 0.006), rot=(0, 0, -yaw),
              mat="leather", bevel=0.004)


def louvre(M, b, wall_x, sx, y, z, wd=0.26, hg=0.34):
    """A louvred attic vent in a gable wall facing sx * X."""
    xc = wall_x + sx * 0.02
    b.box((0.02, wd, hg), (wall_x + sx * 0.004, y, z), mat="shadow", bevel=0)
    for sy in (-1, 1):
        b.box((0.05, 0.04, hg + 0.08), (xc, y + sy * (wd / 2 + 0.02), z), mat="trim", bevel=0.006)
    for sz in (-1, 1):
        b.box((0.055, wd + 0.1, 0.04), (xc, y, z + sz * (hg / 2 + 0.02)), mat="trim", bevel=0.006)
    k = 5
    for i in range(k):
        b.box((0.012, wd, 0.06), (xc + sx * 0.004, y, z - hg / 2 + hg * (i + 0.5) / k), rot=(0, -sx * 38, 0),
              mat="trim", bevel=0.003, grain="y")


class WallFrame:
    """Timber framing on one wall: beams between points given as (s, z), s along the wall."""

    def __init__(self, M, b, origin, s_axis, normal, mat="oak", depth=0.1):
        self.M, self.b, self.mat, self.depth = M, b, mat, depth
        self.o, self.s, self.n = Vector(origin), Vector(s_axis).normalized(), Vector(normal).normalized()

    def p(self, s, z):
        return self.o + self.s * s + Vector((0, 0, z))

    def beam(self, a, c, wd=0.1, proud=0.05, depth=None, bevel=0.009):
        p0, p1 = self.p(*a), self.p(*c)
        d = p1 - p0
        along = d.normalized()
        dp = depth or self.depth
        mid = (p0 + p1) / 2 + self.n * (proud - dp / 2)
        self.b.box((d.length, wd, dp), mat=self.mat, matrix=frame(mid, along, self.n.cross(along), self.n),
                   bevel=bevel, grain="x")

    def peg(self, s, z, proud=0.05, r=0.012):
        c = self.p(s, z) + self.n * (proud + 0.002)
        self.b.cyl(r, 0.022, matrix=axis_frame(c, c + self.n), mat="peg", segs=6, bevel=0.003)


def jetty_bracket(M, b, x, y0, y1, z_top, drop=0.46, wd=0.09, mat="oak"):
    """A curved knee under a jetty: from the post's face (y0) out to y1, its top at z_top."""
    zb = z_top - drop
    a_r, b_r = (y1 - y0) - 0.065, drop - 0.07
    pts = [(y0 - 0.01, z_top), (y0 - 0.01, zb), (y0 + 0.065, zb)]
    k = 7
    for i in range(1, k + 1):
        t = math.radians(90.0 * i / k)
        pts.append((y1 - a_r * math.cos(t), zb + b_r * math.sin(t)))
    pts.append((y1, z_top))
    b.extrude(pts, x - wd / 2, x + wd / 2, mat=mat, plane="yz", bevel=0.008, grain="z")


def hanging_sign(M, b, x, wall_y, z_arm, reach=0.31, board=(0.22, 0.3)):
    """A painted board hung square to the wall from a scrolled iron bracket, a fish cut from
    sheet brass nailed to each face."""
    y0, y1 = wall_y, wall_y + reach
    b.box((0.05, 0.012, 0.42), (x, y0 + 0.006, z_arm - 0.13), mat="iron", bevel=0.004)
    b.limb((x, y0, z_arm), (x, y1, z_arm), 0.013, 0.011, mat="iron", segs=8)
    b.sphere(0.016, loc=(x, y1 + 0.008, z_arm), mat="iron", segs=8, rings=5)
    q = reach / 0.31
    # the scroll: a stay that sweeps up from the plate and curls back under the arm
    pts = [(x, y0 + 0.012 + 0.2 * q * (i / 7) ** 1.4, z_arm - 0.3 + 0.262 * (i / 7) ** 0.65) for i in range(8)]
    cy, cz = y0 + 0.012 + 0.2 * q, z_arm - 0.078
    for i in range(1, 9):
        a = math.radians(90 - 300 * i / 8)
        rr = 0.04 * (1 - 0.55 * i / 8)
        pts.append((x, cy + rr * math.cos(a), cz + rr * math.sin(a)))
    b.tube(pts, 0.008, mat="iron", segs=6)
    bw, bh = board
    yc = y1 - 0.02 - bw / 2
    zt = z_arm - 0.075
    for sy in (-1, 1):
        yy = yc + sy * (bw / 2 - 0.035)
        b.torus(0.014, 0.004, loc=(x, yy, z_arm - 0.022), rot=(0, 90, 0), mat="iron", segs=8, tube=4)
        b.torus(0.014, 0.004, loc=(x, yy, z_arm - 0.046), rot=(90, 0, 0), mat="iron", segs=8, tube=4)
        b.box((0.008, 0.016, 0.03), (x, yy, zt + 0.004), mat="iron", bevel=0.002)
    b.box((0.026, bw, bh), (x, yc, zt - bh / 2), mat="sign", bevel=0.005, grain="z")
    for sy in (-1, 1):
        b.box((0.036, 0.02, bh + 0.02), (x, yc + sy * (bw / 2), zt - bh / 2), mat="timber", bevel=0.004)
    for zz in (zt + 0.002, zt - bh - 0.002):
        b.box((0.036, bw + 0.04, 0.02), (x, yc, zz), mat="timber", bevel=0.004)
    # the fish, on both faces (head toward the street)
    zc = zt - bh / 2
    for sx in (-1, 1):
        fx = x + sx * 0.0135
        b.sphere(0.5, loc=(fx, yc + 0.018, zc), scale=(0.014, 0.13, 0.07), mat="brass", segs=12, rings=8)
        tail = [(yc - 0.035, zc), (yc - 0.092, zc + 0.045), (yc - 0.078, zc), (yc - 0.092, zc - 0.045)]
        b.extrude(tail, fx - 0.003, fx + 0.003, mat="brass", plane="yz", bevel=0)
        fin = [(yc + 0.0, zc + 0.03), (yc + 0.035, zc + 0.03), (yc - 0.01, zc + 0.06)]
        b.extrude(fin, fx - 0.003, fx + 0.003, mat="brass", plane="yz", bevel=0)
        b.sphere(0.006, loc=(fx + sx * 0.006, yc + 0.055, zc + 0.008), mat="iron", segs=6, rings=4)


def fish_crate(M, b, x, y, wd=0.46, dp=0.3, hg=0.17):
    """A shallow fish box on the quay, the morning's catch in it."""
    t = 0.016
    b.planks((x - wd / 2, y + dp / 2, 0.012), (0, -1, 0), (1, 0, 0), dp, wd, mat="timber", plank=dp / 3, thick=t,
             gap=0.006, vary=0.1, bevel=0.003)
    for sy in (-1, 1):
        for zz in (0.012 + hg * 0.27, 0.012 + hg * 0.76):
            b.box((wd, t, hg * 0.42), (x, y + sy * (dp / 2 - t / 2), zz), mat="timber", bevel=0.004)
    for sx in (-1, 1):
        for zz in (0.012 + hg * 0.27, 0.012 + hg * 0.76):
            b.box((t, dp - 2 * t, hg * 0.42), (x + sx * (wd / 2 - t / 2), y, zz), mat="timber", bevel=0.004, grain="y")
        b.box((0.03, 0.03, hg + 0.012), (x + sx * (wd / 2 - t - 0.015), y + dp / 2 - t - 0.015, 0.012 + hg / 2),
              mat="timber", bevel=0.004)
        b.box((0.03, 0.03, hg + 0.012), (x + sx * (wd / 2 - t - 0.015), y - dp / 2 + t + 0.015, 0.012 + hg / 2),
              mat="timber", bevel=0.004)
    rnd = M.rnd
    k = 6
    for i in range(k):
        fx = x - wd / 2 + 0.06 + (wd - 0.12) * i / (k - 1)
        fy_ = y + rnd.uniform(-0.02, 0.02)
        yaw = 90 + rnd.uniform(-14, 14)
        zz = 0.012 + hg * 0.72 + rnd.uniform(0, 0.02)
        b.sphere(0.5, loc=(fx, fy_, zz), scale=(0.21, 0.058, 0.034), rot=(rnd.uniform(-8, 8), 0, yaw), mat="fish",
                 segs=10, rings=6)
        m = K.T((fx, fy_, zz), (0, 0, yaw))
        tl = [m @ Vector(p) for p in ((-0.1, 0, 0.0), (-0.145, 0.03, 0.004), (-0.135, 0, 0.004), (-0.145, -0.03, 0.004))]
        b.poly(tl + [p + Vector((0, 0, 0.008)) for p in tl],
               [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], mat="fish")


def cat(M, b, x, y, z, yaw=0.0):
    """A cat sitting on a ledge, looking out over the harbour (toward +Y at yaw 0)."""
    m = K.T((x, y, z), (0, 0, yaw))

    def at(p):
        return tuple(m @ Vector(p))

    b.lathe([(0.0, 0.0), (0.06, 0.005), (0.075, 0.04), (0.066, 0.1), (0.045, 0.16), (0.03, 0.19), (0.0, 0.2)],
            matrix=m @ Matrix.Translation((0, -0.01, 0)) @ Matrix.Diagonal((0.85, 1.15, 1.0, 1.0)), mat="fur", segs=12)
    b.sphere(0.046, loc=at((0, 0.03, 0.215)), scale=(1.0, 0.95, 0.9), rot=(0, 0, yaw), mat="fur", segs=12, rings=8)
    for sx in (-1, 1):
        b.cyl(0.02, 0.045, loc=at((sx * 0.026, 0.025, 0.262)), mat="fur", segs=4, r2=0.001, bevel=0, rot=(0, 0, yaw))
        b.limb(at((sx * 0.028, 0.045, 0.1)), at((sx * 0.03, 0.07, 0.0)), 0.019, 0.017, mat="fur", segs=6)
    tail = [at((0.02, -0.08, 0.02)), at((0.07, -0.07, 0.016)), at((0.095, -0.02, 0.016)), at((0.09, 0.04, 0.016)),
            at((0.06, 0.085, 0.018))]
    b.tube(tail, [0.016, 0.015, 0.014, 0.013, 0.009], mat="fur", segs=6)


def stoop_post(M, b, x, y, hgt=0.52, mat="stone"):
    """A stone post beside the door steps (they carry the handrails)."""
    b.box((0.15, 0.15, 0.07), (x, y, 0.035), mat=mat, bevel=0.012)
    b.lathe([(0.055, 0.0), (0.06, 0.02), (0.048, 0.05), (0.045, hgt - 0.13), (0.058, hgt - 0.11), (0.058, hgt - 0.09),
             (0.035, hgt - 0.075), (0.052, hgt - 0.04), (0.04, hgt - 0.008), (0.0, hgt)], loc=(x, y, 0.07), mat=mat,
            segs=12)


# --------------------------------------------------------------------------


def build_house_a():
    """Tall narrow gable-front merchant's house: lime plaster, clay pantiles, green shutters,
    a hoist beam in the gable. glow_0 ground window, glow_1 / glow_2 upper windows,
    glow_3 attic."""
    M = K.Model("house_a", tex=1024, bevel=0.008, ao_dist=0.5)
    w, d, h = 2.4, 2.8, 3.5
    pitch = 52.0
    std_mats(M, trim="#e6dcc6", door="#3f6a63", shutter="#3f6a63")
    M.mat("rope", K.rope_mat())
    b = M.body
    walls = M.part("walls", tint="#d6c6a8")
    roof = M.part("roof", tint="#8e4434")
    glass = [M.part(f"glow_{i}", glow=CANDLE, glow_strength=0.0, base="#3a4152") for i in range(4)]
    fy = d / 2
    rh = (w / 2) * math.tan(math.radians(pitch))
    walls.extrude([(-w / 2, 0.28), (w / 2, 0.28), (w / 2, h), (0, h + rh), (-w / 2, h)], -fy, fy, mat="plaster",
                  bevel=0.0)
    plinth(M, b, w, d)
    quoins(M, b, w, fy, 0.3, 1.86)
    # string course between the floors, and tie plates
    b.box((w + 0.07, 0.07, 0.09), (0, fy + 0.02, 1.93), mat="stone", bevel=0.014)
    b.box((w + 0.04, 0.05, 0.035), (0, fy + 0.012, 1.875), mat="stone", bevel=0.008)
    for x in (-1.0, 0.0, 1.0):
        wall_tie(M, b, x, 3.25, fy)
    door(M, b, -0.55, fy)
    window(M, b, glass[0], 0.5, 0.75, 0.6, 0.78, fy, sill=False, bars=(1, 2))
    window(M, b, glass[1], -0.55, 2.2, 0.5, 0.78, fy, shutters=True, planter=True, bars=(1, 2))
    window(M, b, glass[2], 0.55, 2.2, 0.5, 0.78, fy, shutters=True, bars=(1, 2))
    window(M, b, glass[3], 0.0, h + 0.25, 0.4, 0.55, fy, bars=(1, 1), lintel="arch")
    hoist(M, b, 0.0, h + 1.12, fy)
    # roof: two slopes of pantiles, ridge, barge boards on both gables
    oh = 0.17
    c, s = math.cos(math.radians(pitch)), math.sin(math.radians(pitch))
    L = (w / 2) / c + oh
    y0, y1 = -fy - oh, fy + oh
    top = Vector((0, 0, h + rh))
    eave_l = top + Vector((-c, 0, -s)) * L
    eave_r = top + Vector((c, 0, -s)) * L
    slope(M, b, roof, (eave_l.x, y1, eave_l.z), (eave_l.x, y0, eave_l.z), (c, 0, s), L, kind="pan")
    slope(M, b, roof, (eave_r.x, y0, eave_r.z), (eave_r.x, y1, eave_r.z), (-c, 0, s), L, kind="pan")
    ridge(M, roof, (0, y0 - 0.01, h + rh + 0.035), (0, y1 + 0.01, h + rh + 0.035))
    for yy in (y1 - 0.012, y0 + 0.012):
        for sx, ev in ((-1, eave_l), (1, eave_r)):
            v = Vector((-sx * c, 0, s))
            n = Vector((sx * s, 0, c))
            mid = Vector((ev.x, yy, ev.z)) + v * (L / 2) - n * 0.075
            b.box((0.026, L + 0.02, 0.13), mat="trim", matrix=frame(mid, (0, 1, 0), v, n) if sx > 0 else
                  frame(mid, (0, -1, 0), v, n), bevel=0.006, grain="y")
    zc = h + rh + 0.4
    chimney(M, b, 0.55, -0.6, h + 0.2, zc)
    flashing(M, b, 0.55, -0.6, h + rh - 0.55 * math.tan(math.radians(pitch)) + 0.06, pitch=pitch)
    M.glow_preview = {"*": CANDLE}
    return M


def slate_mat():
    """Neutral slates: no hue drift and a little glossier than clay tiles."""
    return K.surface("#ffffff", color2=K.scale_col("#ffffff", 0.72), mottle=0.5, mottle_scale=6.0, tone=0.36, hue=0.0,
                     moss=0.18, dirt=0.7, dirt_dist=0.05, rough=0.58, rough_var=0.16, bump=0.3, bump_scale=50.0)


def prop_mats(M):
    """Materials of the things left standing about the houses."""
    M.mat("rope", K.rope_mat())
    M.mat("vine", K.wood("#3b2f22", tone=0.2, grain=0.4))
    M.mat("water", K.surface("#0e161b", rough=0.06, dirt=0.0, bump=0.04))
    M.mat("leather", K.surface("#2b241e", color2="#1b1714", mottle=0.6, rough=0.5, wear=0.3, dirt=0.5, bump=0.25))
    M.mat("withy", K.wood("#7b6242", tone=0.2))
    M.mat("shadow", K.surface("#0c0b0a", rough=0.95, dirt=0.0, bump=0.05))
    M.mat("fish", K.surface("#9aa6ab", color2="#56636b", mottle=0.8, mottle_scale=14.0, rough=0.3, metal=0.35,
                            dirt=0.4, bump=0.1))
    M.mat("fur", K.surface("#17140f", color2="#2a2219", mottle=0.7, mottle_scale=8.0, rough=0.9, dirt=0.3, bump=0.5,
                           bump_scale=140.0))


def build_house_b():
    """Wide, low side-gable fisherman's cottage: lime-washed walls, a slate roof with a gabled
    dormer, a gutter and downpipe into a tub, ivy up one corner, a bench and a lobster pot.
    glow_0 / glow_1 ground windows, glow_2 the dormer."""
    M = K.Model("house_b", tex=1024, bevel=0.008, ao_dist=0.5)
    w, d, h = 3.1, 2.6, 2.5
    pitch = 40.0
    std_mats(M, trim="#ece6d8", door="#7d2e28")
    M.mat("tiles", slate_mat())
    prop_mats(M)
    b = M.body
    walls = M.part("walls", tint="#9fb4bd")
    roof = M.part("roof", tint="#4a5568")
    glass = [M.part(f"glow_{i}", glow=CANDLE, glow_strength=0.0, base="#3a4152") for i in range(3)]
    fy = d / 2
    t = math.tan(math.radians(pitch))
    rh = fy * t
    walls.extrude([(-fy, 0.28), (fy, 0.28), (fy, h), (0, h + rh), (-fy, h)], -w / 2, w / 2, mat="plaster", plane="yz",
                  bevel=0.0)
    plinth(M, b, w, d)
    door(M, b, 0.0, fy)
    window(M, b, glass[0], -0.95, 0.9, 0.62, 0.8, fy, sill=False, bars=(1, 2))
    window(M, b, glass[1], 0.95, 0.9, 0.62, 0.8, fy, bars=(1, 2), planter=True)
    slates = dict(kind="flat", tile=(0.25, 0.38), exposure=0.19, thick=0.011)
    R = side_gable_roof(M, b, roof, w, h, h + rh, fy, -fy, oh=0.2, oh_x=0.14, **slates)

    # the dormer: a plastered gable on the front slope, its own little slate roof dying into the main one
    dy, hw, zb, zt, zp = 1.12, 0.42, 2.6, 3.37, 3.57
    walls.extrude([(-hw, zb), (hw, zb), (hw, zt), (0, zp), (-hw, zt)], 0.03, dy, mat="plaster", bevel=0.0)
    pd = math.atan2(zp - zt, hw)
    cd, sd = math.cos(pd), math.sin(pd)
    Ld = hw / cd + 0.085
    yb, yf = 0.04, dy + 0.1
    for sx in (-1, 1):
        v = Vector((-sx * cd, 0, sd))
        ev = Vector((0, 0, zp)) - v * Ld
        if sx > 0:
            e0, e1 = (ev.x, yb, ev.z), (ev.x, yf, ev.z)
        else:
            e0, e1 = (ev.x, yf, ev.z), (ev.x, yb, ev.z)
        n = slope(M, b, roof, e0, e1, v, Ld, deck=0.04, **slates)
        barge(M, b, (ev.x, yf - 0.013, ev.z), v, n, Ld, drop=0.1, back=0.06)
        ym = fy - (ev.z - h) / t          # where the dormer's eave runs into the main slope
        b.limb((ev.x, ym + 0.03, ev.z + 0.05), (0, 0.07, zp + 0.045), 0.02, mat="lead", segs=6)
    ridge(M, roof, (0, 0.05, zp + 0.03), (0, yf - 0.02, zp + 0.03), r=0.06, piece=0.28)
    window(M, b, glass[2], 0.0, 2.8, 0.44, 0.5, dy, bars=(1, 1), lintel=None)
    b.box((2 * hw + 0.16, 0.22, 0.014), (0, dy + 0.09, h + (fy - dy - 0.09) * t + 0.05), rot=(-pitch, 0, 0),
          mat="lead", bevel=0.004)

    zc = h + rh + 0.4
    chimney(M, b, -1.1, -0.3, h + 0.45, zc, size=0.4)
    flashing(M, b, -1.1, -0.3, h + rh - 0.3 * t + 0.06, size=0.4, pitch=pitch, axis="y")
    chimney(M, b, 1.15, 0.2, h + 0.5, zc - 0.15, size=0.32, pots=1)
    flashing(M, b, 1.15, 0.2, h + rh - 0.2 * t + 0.06, size=0.32, pitch=-pitch, axis="y")

    # fascia boards, the front gutter and its downpipe into a rainwater tub
    ev = R[1]["eave"]
    for sy in (-1, 1):
        b.box((w + 0.22, 0.024, 0.09), (0, sy * (ev.y - 0.018), ev.z - 0.042), mat="trim", bevel=0.005)
    gy, gz = ev.y + 0.04, ev.z - 0.035
    gutter(M, b, -w / 2 - 0.125, w / 2 + 0.125, gy, gz, fascia_y=ev.y - 0.006)
    downpipe(M, b, -1.43, gy, gz, fy)
    tub(M, b, -1.385, fy + 0.225, r=0.145)

    lobster_pot(M, b, -1.0, fy + 0.22)
    boot_scraper(M, b, -0.66, fy + 0.2)
    boots(M, b, 0.645, fy + 0.13)
    bench(M, b, 1.06, fy + 0.2)
    bz = 0.4
    b.lathe([(0.03, 0.0), (0.034, 0.008), (0.036, 0.075), (0.039, 0.085), (0.031, 0.085), (0.029, 0.012)],
            loc=(0.9, fy + 0.17, bz), mat="pot", segs=12)
    b.torus(0.022, 0.006, loc=(0.94, fy + 0.17, bz + 0.045), rot=(90, 0, 0), mat="pot", segs=10, tube=5)
    for rr, zz in ((0.085, 0.014), (0.08, 0.04), (0.068, 0.064)):
        b.torus(rr, 0.014, loc=(1.2, fy + 0.2, bz + zz), mat="rope", segs=16, tube=6)

    # ivy up the corner by the bench, spreading over the gable wall
    X = w / 2
    ivy(M, b, [(X + 0.055, 1.2, 0.0), (X + 0.055, 1.19, 0.3), (X, 1.15, 0.37), (X, 1.02, 0.85), (X, 1.1, 1.35),
               (X, 0.92, 1.85), (X, 0.72, 2.3), (X, 0.42, 2.7)], (1, 0, 0))
    ivy(M, b, [(X, 1.02, 0.85), (X, 0.7, 1.15), (X, 0.38, 1.55), (X, 0.1, 2.05), (X, -0.1, 2.45)], (1, 0, 0),
        stem=0.01)
    ivy(M, b, [(X, 1.1, 1.35), (X, 1.2, 1.8), (X, 1.16, 2.25)], (1, 0, 0), stem=0.008, spread=0.1)
    ivy(M, b, [(X - 0.06, fy + 0.058, 0.0), (X - 0.06, fy + 0.058, 0.3), (X - 0.08, fy, 0.37), (X - 0.11, fy, 0.9),
               (X - 0.06, fy, 1.5), (X - 0.12, fy, 2.0), (X - 0.08, fy, 2.3)], (0, 1, 0), spread=0.085, stem=0.011)
    for sx in (-1, 1):
        louvre(M, b, sx * w / 2, sx, 0.0, 3.0)
    M.glow_preview = {"*": CANDLE}
    return M


def build_house_c():
    """Brick town house with a stepped (Dutch) gable to the front: pale stone dressings, flat
    arches with keystones, a stone door surround with a fanlight, beaver-tail tiles. glow_0
    ground window, glow_1 / glow_2 first floor, glow_3 the round attic window."""
    M = K.Model("house_c", tex=1024, bevel=0.008, ao_dist=0.5)
    w, d, h = 2.6, 2.8, 3.3
    pitch = 55.0
    std_mats(M, trim="#e0d6c2", door="#34506b")
    prop_mats(M)
    M.mat("brickw", K.bricks(white=True, damp=0.35))                    # neutral: the game tints the walls
    M.mat("brickw_soot", K.bricks(white=True, damp=0.0, soot=0.45))
    M.mat("dress", K.stone("#d6ccb6", color2="#b3a78f", tone=0.1, speckle=0.2, damp=0.3))
    M.mat("dglass", K.surface("#141a22", color2="#2a3440", mottle=0.6, rough=0.1, dirt=0.5, bump=0.04))
    b = M.body
    walls = M.part("walls", tint="#b06a4e")
    roof = M.part("roof", tint="#5a3a32")
    glass = [M.part(f"glow_{i}", glow=CANDLE, glow_strength=0.0, base="#3a4152") for i in range(4)]
    fy = d / 2
    c, s, t = math.cos(math.radians(pitch)), math.sin(math.radians(pitch)), math.tan(math.radians(pitch))
    rh = (w / 2) * t
    ys = fy - 0.3                           # the back of the gable wall
    walls.extrude([(-w / 2, 0.28), (w / 2, 0.28), (w / 2, h), (0, h + rh), (-w / 2, h)], -fy, ys + 0.02, mat="brickw",
                  bevel=0.0)
    # the gable wall: four steps a side, standing proud of the roof
    steps = 4
    sw_, sh_ = (w / 2) / (steps + 0.5), (rh + 0.3) / steps
    right, treads = [(w / 2, h)], []
    for k in range(steps):
        xo, z = w / 2 - k * sw_, h + (k + 1) * sh_
        right += [(xo, z), (xo - sw_, z)]
        treads.append((xo - sw_, xo, z))
    right = right[:-1]
    top = right[-1][1]
    walls.extrude([(-w / 2, 0.28), (w / 2, 0.28)] + right + [(-x, z) for x, z in reversed(right)], ys, fy,
                  mat="brickw", bevel=0.0)
    yc = fy - 0.15
    for xi, xo, z in treads[:-1]:
        for sx in (-1, 1):
            cx = sx * ((xi + xo) / 2 + 0.005)
            b.box((xo - xi + 0.05, 0.35, 0.035), (cx, yc, z - 0.012), mat="dress", bevel=0.008)
            b.box((xo - xi + 0.11, 0.4, 0.06), (cx, yc, z + 0.03), mat="dress", bevel=0.014)
    xt = treads[-1][1]
    b.box((2 * xt + 0.06, 0.35, 0.035), (0, yc, top - 0.012), mat="dress", bevel=0.008)
    b.box((2 * xt + 0.13, 0.4, 0.08), (0, yc, top + 0.04), mat="dress", bevel=0.016)
    b.lathe([(0.075, 0.0), (0.08, 0.012), (0.05, 0.024), (0.06, 0.048), (0.048, 0.07), (0.02, 0.084), (0.0, 0.087)],
            loc=(0, yc, top + 0.08), mat="dress", segs=12)
    # kneelers at the foot of the gable and a band across it at the eaves
    for sx in (-1, 1):
        b.box((0.22, 0.38, 0.2), (sx * (w / 2 + 0.07), yc, h - 0.02), mat="dress", bevel=0.016)
        b.box((0.25, 0.4, 0.05), (sx * (w / 2 + 0.065), yc, h + 0.1), mat="dress", bevel=0.012)
    b.box((w + 0.02, 0.055, 0.08), (0, fy + 0.02, h), mat="dress", bevel=0.012)
    b.box((w + 0.06, 0.075, 0.07), (0, fy + 0.02, 1.9), mat="dress", bevel=0.012)

    # the roof behind the gable: beaver-tail tiles
    oh = 0.18
    L = (w / 2) / c + oh
    y0, y1 = -fy - 0.1, ys
    apex = Vector((0, 0, h + rh))
    tiles = dict(kind="scale", tile=(0.26, 0.36), exposure=0.21)
    for sx in (-1, 1):
        v = Vector((-sx * c, 0, s))
        ev = apex - v * L
        if sx > 0:
            e0, e1 = (ev.x, y0, ev.z), (ev.x, y1, ev.z)
        else:
            e0, e1 = (ev.x, y1, ev.z), (ev.x, y0, ev.z)
        n = slope(M, b, roof, e0, e1, v, L, **tiles)
        barge(M, b, (ev.x, y0 + 0.013, ev.z), v, n, L)
        mid = Vector((ev.x, y1 - 0.04, ev.z)) + v * (L / 2 + 0.1) + n * 0.055      # lead soaker against the gable
        b.box((0.09, L - 0.3, 0.012), mat="lead", matrix=frame(mid, v.cross(n), v, n), bevel=0.004, grain="y")
    ridge(M, roof, (0, y0 + 0.005, h + rh + 0.035), (0, y1 - 0.03, h + rh + 0.035))
    chimney(M, b, -0.5, -0.9, h + 0.55, h + rh + 0.15, stack=walls, stack_mat="brickw_soot")
    flashing(M, b, -0.5, -0.9, h + rh - 0.5 * t + 0.07, pitch=-pitch)

    plinth(M, b, w, d)
    quoins(M, b, w, fy, 0.3, h - 0.06, mat="dress", ln=(0.27, 0.17), hgt=0.27)
    town_door(M, b, 0.6, fy, mat="dress")
    window(M, b, glass[0], -0.5, 0.8, 0.62, 0.85, fy, sill=False, lintel=None, bars=(1, 2))
    flat_arch(M, b, -0.5, 0.8 + 0.85 + 0.065, 0.62 + 0.23, fy, mat="dress")
    for i, x in ((1, -0.55), (2, 0.55)):
        window(M, b, glass[i], x, 2.05, 0.5, 0.8, fy, lintel=None, bars=(1, 2), planter=(i == 1), sill_mat="dress")
        flat_arch(M, b, x, 2.05 + 0.8 + 0.065, 0.5 + 0.23, fy, mat="dress")
    round_window(M, b, glass[3], 0.0, h + 0.55, 0.22, fy, mat="dress")
    wall_tie(M, b, 0.0, 2.45, fy)
    for sx in (-1, 1):
        wall_tie(M, b, sx * 0.68, h + 0.55, fy)

    # an iron hoist hook in the gable
    hz = 4.66
    b.box((0.06, 0.012, 0.34), (0, fy + 0.006, hz - 0.09), mat="iron", bevel=0.004)
    b.limb((0, fy, hz), (0, fy + 0.27, hz + 0.015), 0.017, 0.013, mat="iron", segs=8)
    b.limb((0, fy + 0.008, hz - 0.22), (0, fy + 0.2, hz - 0.005), 0.011, mat="iron", segs=6)
    b.torus(0.028, 0.007, loc=(0, fy + 0.25, hz - 0.03), rot=(0, 90, 0), mat="iron", segs=12, tube=5)
    hk = [(0, fy + 0.25, hz - 0.06), (0, fy + 0.25, hz - 0.1)]
    hk += [(0, fy + 0.25 + 0.03 * math.sin(a), hz - 0.1 - 0.03 * (1 - math.cos(a))) for a in
           [math.pi * i / 6 for i in range(1, 8)]]
    b.tube(hk, 0.007, mat="iron", segs=6)

    # a stone tablet under the top step with a wrought-iron anchor
    tz = top - 0.29
    b.box((0.44, 0.045, 0.34), (0, fy + 0.012, tz), mat="dress", bevel=0.012)
    for sz in (-1, 1):
        b.box((0.5, 0.06, 0.035), (0, fy + 0.018, tz + sz * 0.185), mat="dress", bevel=0.01)
    ay = fy + 0.042
    b.box((0.022, 0.014, 0.2), (0, ay, tz + 0.005), mat="iron", bevel=0.004)
    b.box((0.12, 0.014, 0.02), (0, ay, tz + 0.072), mat="iron", bevel=0.004)
    b.torus(0.02, 0.006, loc=(0, ay, tz + 0.125), rot=(90, 0, 0), mat="iron", segs=10, tube=5)
    arms = [(0.088 * math.cos(math.radians(a)), ay, tz - 0.007 + 0.088 * math.sin(math.radians(a)))
            for a in range(198, 343, 12)]
    b.tube(arms, 0.009, mat="iron", segs=6)
    for sx in (-1, 1):
        fl = [(sx * 0.066, tz - 0.05), (sx * 0.105, tz - 0.04), (sx * 0.088, tz + 0.0)]
        b.extrude(fl, ay - 0.007, ay + 0.007, mat="iron", plane="xz", bevel=0)

    # stone posts and iron handrails beside the steps
    for sx in (-1, 1):
        px = 0.6 + sx * 0.6
        stoop_post(M, b, px, fy + 0.3, mat="dress")
        b.tube([(px, fy + 0.3, 0.585), (px, fy + 0.27, 0.66), (px, fy + 0.2, 0.7), (px, fy + 0.03, 0.72)], 0.011,
               mat="iron", segs=8)
        b.cyl(0.03, 0.014, loc=(px, fy + 0.03, 0.72), rot=(90, 0, 0), mat="iron", segs=10, bevel=0.004)
    cat(M, b, 1.165, fy - 0.1, treads[0][2] + 0.06, yaw=-12.0)
    M.glow_preview = {"*": CANDLE}
    return M


def build_house_d():
    """Timber-framed house with a jettied upper floor: oak posts, rails and braces round
    plaster panels, curved jetty brackets, plain tiles, a fishmonger's hanging sign. glow_0 /
    glow_1 ground floor, glow_2 / glow_3 the jettied floor."""
    M = K.Model("house_d", tex=1024, bevel=0.008, ao_dist=0.5)
    w, d, h1, h = 2.9, 2.5, 1.75, 3.2
    jet, rz = 0.25, 4.3
    std_mats(M, trim="#7a3328", door="#a8863a")
    prop_mats(M)
    M.mat("oak", K.wood("#3a2a20", dark="#231812", tone=0.3, grain=0.7, wear=0.2, wear_color="#6b5a48"))
    M.mat("peg", K.wood("#7a6244", tone=0.2))
    M.mat("sign", K.painted_wood("#27485a", chips=0.3))
    b = M.body
    walls = M.part("walls", tint="#e2d4b4")
    roof = M.part("roof", tint="#6e4a3a")
    glass = [M.part(f"glow_{i}", glow=CANDLE, glow_strength=0.0, base="#3a4152") for i in range(4)]
    fy, uy, hw = d / 2, d / 2 + jet, w / 2
    walls.box((w, d, h1 - 0.28), (0, 0, (0.28 + h1) / 2), mat="plaster", bevel=0, open_faces="+z")
    walls.extrude([(-fy, h1), (uy, h1), (uy, h), (0, rz), (-fy, h)], -hw, hw, mat="plaster", plane="yz", bevel=0.0)
    plinth(M, b, w, d)
    R = side_gable_roof(M, b, roof, w, h, rz, uy, -fy, oh=0.2, oh_x=0.15, barge_mat="oak", kind="flat",
                        tile=(0.17, 0.28), exposure=0.13, thick=0.02)
    chimney(M, b, 0.9, -0.4, h + 0.4, rz + 0.1, size=0.38)
    flashing(M, b, 0.9, -0.4, rz - 0.4 * (rz - h) / fy + 0.06, size=0.38, pitch=R[-1]["pitch"], axis="y")

    # how far each kind of timber stands out of the plaster (so crossing members never share a face)
    P, RL, ST, BR = 0.055, 0.047, 0.04, 0.033
    cp = hw - 0.055
    F0 = WallFrame(M, b, (0, fy, 0), (1, 0, 0), (0, 1, 0))
    F1 = WallFrame(M, b, (0, uy, 0), (1, 0, 0), (0, 1, 0))
    posts0 = (-cp, -0.28, 0.41, cp)
    # ground storey, front
    F0.beam((-hw, 0.35), (0.52, 0.35), wd=0.1, proud=RL)
    F0.beam((-hw, 1.68), (hw, 1.68), wd=0.14, proud=RL)
    for x in (-cp, cp):
        F0.beam((x, 0.3), (x, h1), wd=0.11, proud=P)
    for x in (-0.28, 0.41):
        F0.beam((x, 0.4), (x, 1.61), wd=0.1, proud=P)
    F0.beam((-cp + 0.05, 0.66), (0.36, 0.66), wd=0.08, proud=ST)
    F0.beam((-cp + 0.05, 1.555), (0.36, 1.555), wd=0.11, proud=ST)
    for x in (-1.0, -0.52, 0.05):
        F0.beam((x, 0.4), (x, 0.62), wd=0.075, proud=BR)
    for x in posts0[:3]:
        F0.peg(x, 0.66, P)
        F0.peg(x, 0.35, P)
    for x in posts0:
        F0.peg(x, 1.555, P)
    # the jetty: joist ends on the plate, curved brackets under the ones over the posts
    joists = [-cp, -1.116, -0.838, -0.559, -0.28, -0.05, 0.18, 0.41, 0.656, 0.9025, 1.149, cp]
    for x in joists:
        b.box((0.1, jet + 0.03, 0.11), (x, fy + (jet + 0.03) / 2 - 0.005, h1 - 0.055), mat="oak", bevel=0.01,
              grain="y")
    for x in posts0:
        jetty_bracket(M, b, x, fy + P, uy - 0.01, h1 - 0.105, drop=0.42)
    # upper storey, front
    F1.beam((-hw, 1.82), (hw, 1.82), wd=0.14, proud=0.065, depth=0.14, bevel=0.014)
    F1.beam((-hw, 3.14), (hw, 3.14), wd=0.12, proud=RL)
    for x in (-cp, cp):
        F1.beam((x, 1.89), (x, 3.08), wd=0.11, proud=P)
    for x in (-0.3, 0.3):
        F1.beam((x, 1.89), (x, 3.08), wd=0.1, proud=P)
    for sx in (-1, 1):
        F1.beam((sx * 0.35, 2.005), (sx * (cp - 0.05), 2.005), wd=0.09, proud=ST)
        F1.beam((sx * 0.35, 2.915), (sx * (cp - 0.05), 2.915), wd=0.09, proud=ST)
        for x in (0.62, 0.9, 1.18):
            F1.beam((sx * x, 2.96), (sx * x, 3.08), wd=0.07, proud=BR)
        F1.beam((sx * 0.35, 2.46), (sx * 0.56, 2.46), wd=0.07, proud=BR)
        for x in (0.3, cp):
            for z in (2.005, 2.915):
                F1.peg(sx * x, z, P)
            F1.peg(sx * x, 1.82, 0.065)
            F1.peg(sx * x, 3.14, P)
    F1.beam((-0.25, 1.89), (0.25, 3.08), wd=0.085, proud=ST)
    F1.beam((0.25, 1.89), (-0.25, 3.08), wd=0.085, proud=BR)
    F1.peg(0.0, 2.485, ST)
    # both gable walls
    cy, ucy = fy - 0.055, uy - 0.055
    for sx in (-1, 1):
        G = WallFrame(M, b, (sx * hw, 0, 0), (0, 1, 0), (sx, 0, 0))
        G.beam((-fy, 0.35), (fy, 0.35), wd=0.1, proud=RL)
        G.beam((-fy, 1.68), (fy, 1.68), wd=0.14, proud=RL)
        for y in (-cy, cy):
            G.beam((y, 0.3), (y, h1), wd=0.11, proud=P)
        G.beam((0, 0.4), (0, 1.61), wd=0.1, proud=P)
        G.beam((-cy + 0.05, 1.0), (cy - 0.05, 1.0), wd=0.085, proud=ST)
        for sy in (-1, 1):
            G.beam((sy * (cy - 0.07), 0.43), (sy * 0.48, 0.96), wd=0.08, proud=BR)
            G.peg(sy * cy, 1.0, P)
        G.peg(0.0, 1.0, P)
        G.beam((-fy, 1.82), (uy, 1.82), wd=0.14, proud=0.058)
        G.beam((-fy, 3.14), (uy, 3.14), wd=0.12, proud=0.058)
        for y in (-cy, ucy):
            G.beam((y, 1.89), (y, 3.08), wd=0.11, proud=P)
        G.beam((0.125, 1.89), (0.125, 3.08), wd=0.1, proud=P)
        G.beam((-cy + 0.05, 2.5), (ucy - 0.05, 2.5), wd=0.085, proud=ST)
        G.beam((-cy + 0.07, 3.05), (-0.5, 2.55), wd=0.08, proud=BR)
        G.beam((ucy - 0.07, 3.05), (0.75, 2.55), wd=0.08, proud=BR)
        for y in (-cy, 0.125, ucy):
            G.peg(y, 2.5, P)
            G.peg(y, 1.82, 0.058)
            G.peg(y, 3.14, 0.058)
        G.beam((0, 3.2), (0, rz - 0.14), wd=0.1, proud=P)
        G.beam((-0.55, 3.72), (0.68, 3.72), wd=0.085, proud=ST)
        G.beam((-fy + 0.06, h + 0.0), (-0.04, rz - 0.1), wd=0.1, proud=RL)
        G.beam((uy - 0.06, h + 0.0), (0.04, rz - 0.1), wd=0.1, proud=RL)
        G.peg(0.0, 3.72, P)

    door(M, b, 0.95, fy, h=1.3)
    lat = dict(sill=False, lintel=None, casing=0.045, depth=0.07)
    window(M, b, glass[0], -0.75, 0.75, 0.7, 0.7, fy, bars=(2, 2), **lat)
    window(M, b, glass[1], 0.05, 0.75, 0.42, 0.7, fy, bars=(1, 2), **lat)
    window(M, b, glass[2], -0.9, h1 + 0.35, 0.6, 0.72, uy, bars=(2, 2), **lat)
    window(M, b, glass[3], 0.9, h1 + 0.35, 0.6, 0.72, uy, bars=(2, 2), **lat)
    hanging_sign(M, b, -cp, uy + P, 2.98, reach=0.235, board=(0.19, 0.28))
    fish_crate(M, b, 0.03, fy + 0.25)
    M.glow_preview = {"*": CANDLE}
    return M


BUILDERS = {
    "house_a": build_house_a,
    "house_b": build_house_b,
    "house_c": build_house_c,
    "house_d": build_house_d,
}
