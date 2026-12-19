"""First-person gloved right hand (the mockup's olive work glove), one mesh per grip.

Axes in glTF terms: origin at the wrist, +Y up, fingers toward -Z (away from the eye), +X to the right.
(Blender: fingers along +Y, up +Z.) Real thing: loose, visible brush strokes.

The grip axis is where the tool's handle goes; both grips wrap a handle running along glTF +Y (up),
centred at GRIP (in glTF metres): put the tool so its handle's axis runs through GRIP along the
GRIP_AXIS direction.
"""
import math

from mathutils import Vector

import common as K
import paint

OLIVE = "#6f7040"


def glove_mats():
    cloth = K.mat("glove_cloth", OLIVE, rough=0.95, sheen=0.4)
    paint.recipe(cloth, [("#4d4e2c", ("noise", 18, 0.5, 0.62, (1, 1, 1), 2), 0.6),          # creases and grime
                         ("#8d8b58", ("mul", ("nz", 0.3, 0.9), ("noise", 10, 0.5, 0.6, (1, 1, 1), 5)), 0.6),
                         ("#3f3f24", ("noise", 40, 0.58, 0.64, (1, 0.25, 1), 7), 0.45),     # weave streaks
                         ("#a29a6a", ("noise", 25, 0.62, 0.68, (1, 1, 1), 9), 0.5)],        # worn pale scuffs
                 var=0.12, strokes=0.42, stroke_scale=60, grain=0.1, grain_scale=160, lift=0.22)
    cuff = K.mat("glove_cuff", "#55562f", rough=0.95, sheen=0.4)
    paint.recipe(cuff, [("#3b3c22", ("noise", 50, 0.5, 0.6, (1, 1, 0.08), 3), 0.7),          # ribbed knit
                        ("#76764a", ("nz", 0.4, 0.9), 0.4)],
                 var=0.1, strokes=0.4, stroke_scale=60, grain=0.12, grain_scale=200)
    patch = K.mat("glove_leather", "#8a6a45", rough=0.8)
    paint.recipe(patch, [("#5e452c", ("noise", 30, 0.5, 0.6), 0.6), ("#b08c60", ("nz", 0.4, 0.9), 0.5)],
                 var=0.12, strokes=0.42, stroke_scale=70)
    return cloth, cuff, patch


def _arc(center, r0, r1, a0, a1, z0, z1, n=6):
    pts = []
    for i in range(n + 1):
        t = i / n
        a = a0 + (a1 - a0) * t
        r = r0 + (r1 - r0) * t
        pts.append(Vector((center.x + r * math.cos(a), center.y + r * math.sin(a), z0 + (z1 - z0) * t)))
    return pts


S = 1.14          # whole-hand scale: a big gloved working hand


def glove(grip="can"):
    cloth, cuff, patch = glove_mats()
    # handle axis: vertical (Blender Z) through G; for the shears it leans forward
    rod_r = 0.013 if grip == "can" else 0.016
    G = Vector((-0.028, 0.088, 0.0))
    lean = 0.0 if grip == "can" else 0.32           # shears handle leans forward along the fingers
    E = []
    # palm and back of hand: a thick padded mitt
    E.append(dict(co=(0.006, 0.05, 0.0), r=0.066, s=(0.78, 0.85, 1.0)))
    E.append(dict(co=(0.012, 0.078, 0.004), r=0.056, s=(0.72, 0.7, 1.0)))
    # heel of the palm and the wrist, filling out into the cuff
    E.append(dict(co=(0.004, 0.016, 0.0), r=0.056, s=(0.78, 0.7, 0.9)))
    E.append(dict(co=(0.0, -0.012, 0.0), r=0.054, s=(0.72, 0.6, 0.9)))
    # fingers: index (top) to little finger (bottom), each a capsule chain curling round the handle
    open_ = 0.0 if grip == "can" else 0.25
    fingers = [(0.03, 0.078, 0.0112), (0.01, 0.084, 0.0118), (-0.01, 0.078, 0.0112), (-0.029, 0.064, 0.0098)]
    finger_paths = []
    for fz, L, fr in fingers:
        zc = fz + (G.y - 0.088) * 0 + lean * (0.0)
        R0 = 0.036
        R1 = rod_r + fr * 0.95
        a0 = math.atan2(0.106 - G.y, 0.012 - G.x)
        span = L / ((R0 + R1) / 2) * (1 - open_)
        # lean: fingers lower down sit further forward when the handle leans
        cen = G + Vector((0, lean * -fz, 0))
        pts = _arc(cen, R0, R1, a0, a0 + span, fz, fz - 0.004, n=6)
        finger_paths.append((pts, fr))
        for k in range(len(pts) - 1):
            a, b = pts[k], pts[k + 1]
            mid = (a + b) / 2
            d = (b - a)
            E.append(dict(t="CAPSULE", co=tuple(mid), r=fr * 1.25, s=(d.length / 2, 1, 1),
                          rot=tuple(math.degrees(x) for x in d.to_track_quat("X", "Z").to_euler())))
    # thumb: from the base of the palm over the top of the handle onto the index finger
    if grip == "can":
        th = [Vector((0.022, 0.03, 0.03)), Vector((0.012, 0.062, 0.05)), Vector((-0.012, 0.09, 0.045)),
              Vector((-0.036, 0.097, 0.032)), Vector((-0.048, 0.088, 0.024))]
    else:   # shears: thumb lies along the upper handle, nearly straight
        th = [Vector((0.022, 0.03, 0.03)), Vector((0.014, 0.062, 0.048)), Vector((-0.002, 0.092, 0.05)),
              Vector((-0.016, 0.112, 0.043)), Vector((-0.026, 0.122, 0.034))]
    for k in range(len(th) - 1):
        a, b = th[k], th[k + 1]
        d = b - a
        E.append(dict(t="CAPSULE", co=tuple((a + b) / 2), r=0.016 if k < 2 else 0.0135, s=(d.length / 2, 1, 1),
                      rot=tuple(math.degrees(x) for x in d.to_track_quat("X", "Z").to_euler())))
    body = K.metaballs(f"glove_{grip}", E, res=0.0028, thresh=0.6, material=cloth)
    K.displace_noise(body, 0.0012, 160, seed=3)          # soft fabric wrinkles
    body = K.decimate(body, 9000)
    # leather palm patch and finger-tip pads: faces on the inner (handle-facing) side
    pi = K.mat_index(body, patch)
    for p in body.data.polygons:
        c = p.center
        inner = (Vector((c.x, c.y, 0)) - Vector((G.x, G.y, 0))).length < rod_r + 0.013 and c.y > 0.06
        palm = c.x < -0.012 and 0.025 < c.y < 0.07 and abs(c.z) < 0.03
        if inner or palm:
            p.material_index = pi
    # knit cuff: a short gauntlet fitted to the wrist, flaring a little as it runs back (-Y)
    cf = K.lathe("glove_cuff", [(0.0, 0.0), (0.04, 0.0), (0.041, 0.02), (0.044, 0.045), (0.047, 0.066),
                                (0.044, 0.07), (0.0, 0.07)], seg=28, material=cuff)
    # lathe runs along +Z; turn it so it runs back along -Y from just behind the heel of the hand
    cf.matrix_world = K.T((0.0, 0.004, 0.0), (90, 0, 0)) @ K.T(scale=(0.74, 1.0, 1.0))
    seam = K.mat("glove_seam", "#3c3c22", rough=0.9)
    stitch = K.torus("glove_hem", 0.0405, 0.0035, loc=(0.0, 0.0, 0.0), rot=(90, 0, 0), scale=(0.74, 1.0, 1.0),
                     material=seam, seg=32, rseg=6)
    for o in (body, cf, stitch):
        o.matrix_world = K.T(scale=(S, S, S)) @ o.matrix_world
    return [body, cf, stitch]


def build_can():
    return glove("can")


def build_shears():
    return glove("shears")


# grip points in glTF axes (x, y=up, z=-blender_y): handle axis vertical through GRIP
GRIP = {"can": (-0.028 * S, 0.0, -0.088 * S), "shears": (-0.028 * S, 0.0, -0.088 * S)}

MODELS = {
    "glove_can": dict(build=build_can, group="hands", ground=False, stage=dict(floor_z=-0.07), cam=dict(view=(1.0, -0.6, 0.7)),
                      note="First-person right glove closed round a handle (watering can). Wrist at origin, "
                           "fingers toward -Z; handle axis runs up (+Y) through (-0.032, 0, -0.100)."),
    "glove_shears": dict(build=build_shears, group="hands", ground=False, stage=dict(floor_z=-0.07), cam=dict(view=(1.0, -0.6, 0.7)),
                         note="First-person right glove for the shears: fingers round the lower handle, thumb "
                              "along the upper. Wrist at origin, fingers toward -Z."),
}
