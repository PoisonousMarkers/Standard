"""First-person gloved right hand (the mockup's olive work glove), one mesh per grip.

Axes in glTF terms: origin at the wrist, +Y up, fingers toward -Z (away from the eye), +X to the right.
(Blender: fingers along +Y, up +Z.) Real thing: loose, visible brush strokes.

The grip axis is where the tool's handle goes; both grips wrap a handle running along glTF +Y (up),
centred at GRIP (in glTF metres). The thumb crosses in front of the handle, on the wrist side, and the
fingers come round from behind it, as in the Painted storybook mockup.

The glove is one distance field (tapered bones melted together, creases pressed in) turned into a mesh by
marching cubes, so the cloth runs in one piece from the fingers to the rolled hem.  Needs scikit-image.
"""
import math

import bmesh
import numpy as np
from mathutils import Vector

import common as K
import paint

GRIP = {"can": (-0.032, 0.0, -0.1), "shears": (-0.032, 0.0, -0.1)}
CELL = 0.0021


def glove_mats():
    cloth = K.mat("glove_cloth", "#605938", rough=0.95, sheen=0.4)
    paint.recipe(cloth, [("#474229", ("noise", 16, 0.48, 0.58, (1, 0.5, 1), 2), 0.65),         # broad shade strokes
                         ("#7d6f42", ("mul", ("nz", 0.0, 0.8), ("noise", 14, 0.46, 0.56, (1, 0.5, 1), 5)), 0.75),
                         ("#a08852", ("mul", ("nz", 0.4, 0.95), ("noise", 28, 0.56, 0.62, (1, 0.4, 1), 9)), 0.6),
                         ("#383423", ("noise", 40, 0.62, 0.68, (1, 0.3, 1), 7), 0.4)],
                 var=0.1, strokes=0.36, stroke_scale=45, grain=0.06, grain_scale=200, lift=0.2)
    skin = K.mat("forearm_skin", "#a8714e", rough=0.7)
    paint.recipe(skin, [("#8c543a", ("noise", 14, 0.5, 0.6, (1, 0.5, 1), 4), 0.5), ("#c28e66", ("nz", 0.2, 0.9), 0.5)],
                 var=0.08, strokes=0.3, stroke_scale=40)
    seam = K.mat("glove_seam", "#4a462a", rough=0.95)
    return cloth, skin, seam


# ----------------------------------------------------------------------------- distance fields
def bone(P, a, b, ra, rb):
    a, b = np.asarray(a, np.float32), np.asarray(b, np.float32)
    ab = b - a
    t = np.clip(((P - a) @ ab) / float(ab @ ab), 0, 1)
    return np.linalg.norm(P - a - t[..., None] * ab, axis=-1) - (ra + (rb - ra) * t)


def chain(P, pts, radii, k=0.003):
    d = None
    for i in range(len(pts) - 1):
        s = bone(P, pts[i], pts[i + 1], radii[i], radii[i + 1])
        d = s if d is None else smin(d, s, k)
    return d


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h - k * h * (1 - h)


def press(d, groove, k):
    """Press a groove (another field) softly into d."""
    return -smin(-d, groove, k)


# knuckle and the joints beyond it, index to little finger, for a fist round the handle
KNUCKLES = [(0.034, 0.112, 0.042), (0.038, 0.12, 0.015), (0.036, 0.114, -0.012), (0.03, 0.1, -0.036)]
FINGER_R = [0.0122, 0.0128, 0.0122, 0.0108]


def finger(grip, i):
    kx, ky, kz = KNUCKLES[i]
    r = FINGER_R[i]
    if grip == "shears":                              # round the pair of handles, tips showing past the left one
        drop = (0.0, -0.002, -0.004, -0.005)[i]
        reach = (0.0, 0.004, 0.002, -0.007)[i]
        pts = [(kx, ky, kz), (0.0, 0.134, kz + drop), (-0.046, 0.134, kz + drop * 2), (-0.074 - reach, 0.112, kz + drop * 3),
               (-0.074 - reach, 0.092, kz + drop * 3.4)]
    else:                                             # closed round one bar
        gx, gy = -0.032, 0.1
        R = 0.0145 + r
        c = lambda deg, q=R: (gx + q * math.cos(math.radians(deg)), gy + q * math.sin(math.radians(deg)))
        pts = [(kx, ky, kz), (*c(62, R + 0.006), kz), (*c(128), kz - 0.001), (*c(192), kz - 0.002), (*c(238), kz - 0.002)]
    return pts, [r * 1.08, r * 1.05, r, r * 0.95, r * 0.86]


THUMB = {
    "shears": ([(0.006, 0.014, 0.012), (0.006, 0.05, 0.03), (-0.028, 0.0715, 0.031), (-0.062, 0.0745, 0.02)],
               [0.024, 0.0185, 0.0155, 0.0135]),
    "can": ([(0.004, 0.014, 0.012), (-0.002, 0.052, 0.03), (-0.03, 0.0705, 0.026), (-0.057, 0.082, 0.014)],
            [0.024, 0.0185, 0.015, 0.0132]),
}


# how far the wrist bends down toward the elbow, degrees: the sleeve and the arm leave along
# (0, -sin, cos) in glTF axes, so held-up shears have an arm that runs to the bottom of the picture
WRIST_BEND = {"can": 0.0, "shears": 38.0}


def cuff_radius(y):
    """Radius of the sleeve along the arm: snug at the wrist, opening into the hem."""
    t = np.clip(-y / 0.085, 0, 1)
    return 0.0345 + 0.0035 * t + 0.013 * t ** 2.2


def field(P, grip):
    x, y, z = P[..., 0], P[..., 1], P[..., 2]
    wrist = [(0.002, 0.0, z0) for z0 in (0.014, 0.005, -0.005, -0.013)]
    hand = None
    for w, kn, r in zip(wrist, KNUCKLES, (0.0165, 0.0175, 0.017, 0.0155)):      # the back of the hand
        s = bone(P, w, (kn[0] - 0.003, kn[1] - 0.006, kn[2] * 0.95), 0.024, r)
        hand = s if hand is None else smin(hand, s, 0.016)
    hand = smin(hand, bone(P, (-0.002, 0.012, -0.014), (0.012, 0.066, -0.026), 0.024, 0.02), 0.014)   # heel of the palm
    for i in range(4):
        pts, rad = finger(grip, i)
        root = bone(P, pts[0], pts[1], rad[0], rad[1])
        tip = chain(P, pts[1:], rad[1:], 0.004)
        f = smin(root, tip, 0.005)
        hand = smin(hand, root, 0.011)
        hand = smin(hand, f, 0.0028)
    pts, rad = THUMB[grip]
    base = bone(P, pts[0], pts[1], rad[0], rad[1])
    hand = smin(hand, base, 0.02)
    hand = smin(hand, smin(base, chain(P, pts[1:], rad[1:], 0.006), 0.012), 0.004)
    # sleeve: one cloth with the hand, sagging into folds behind the wrist; along its own bent axis
    b = math.radians(WRIST_BEND[grip])
    y, z = y * math.cos(b) + z * math.sin(b), z * math.cos(b) - y * math.sin(b)
    q = np.sqrt((x / 0.86) ** 2 + z ** 2)
    slant = y + 0.32 * x - 0.22 * z + 0.004 * np.sin(z * 90 + 1.0)
    folds = sum(a * np.exp(-((slant - c) / w) ** 2) for c, w, a in
                ((0.004, 0.0055, 0.0026), (-0.013, 0.005, 0.0042), (-0.03, 0.006, 0.0036), (-0.047, 0.006, 0.0022)))
    around = 0.65 + 0.35 * np.sin(np.arctan2(z, x) * 2 + y * 60)
    r = cuff_radius(y) + folds * around
    sleeve = np.maximum((q - r) * 0.86, np.maximum(-0.08 - y, y - 0.012))
    d = smin(hand, sleeve, 0.014)
    # the rolled hem and the opening behind it
    rh = cuff_radius(np.float32(-0.08)) + 0.0015
    hem = np.sqrt((q - rh) ** 2 + ((y + 0.08) * 0.8) ** 2) * 0.9 - 0.0068
    d = np.minimum(d, hem)
    hollow = np.maximum((q - (cuff_radius(y) - 0.0055)) * 0.86, y + 0.045)
    d = np.maximum(d, -hollow)
    y, z = P[..., 1], P[..., 2]
    # creases: where the thumb folds into the palm, across the wrist and behind the knuckles
    a = Vector(pts[1])
    for p0, p1, w in (((a.x + 0.02, a.y + 0.012, 0.046), (a.x - 0.004, a.y - 0.028, 0.044), 0.0018),
                      ((a.x - 0.012, a.y - 0.004, 0.004), (a.x - 0.004, a.y - 0.04, -0.006), 0.0022),
                      ((a.x - 0.018, a.y + 0.004, 0.014), (a.x - 0.022, a.y - 0.022, 0.006), 0.0016),
                      ((0.03, 0.03, 0.03), (0.036, 0.008, -0.012), 0.0016),
                      ((0.012, 0.022, 0.042), (0.03, 0.01, 0.026), 0.0016)):
        g = bone(P, p0, p1, w, w * 0.4)
        near = np.abs(d) < 0.004
        d = np.where(near, press(d, np.maximum(g, np.abs(d) - 0.0022), 0.0026), d)
    # slack cloth: slow lumps, longer than they are wide
    lump = np.sin(x * 210 + 2 * np.sin(z * 120)) * np.sin(y * 110 + 1.4) * np.sin(z * 190 + 0.6 * np.sin(y * 160))
    return d + 0.0007 * lump


def glove_body(grip, material):
    from skimage.measure import marching_cubes
    lo, hi = np.array((-0.105, -0.106, -0.07 - 0.0011 * WRIST_BEND[grip]), np.float32), np.array((0.072, 0.162, 0.076), np.float32)
    ax = [np.arange(lo[i], hi[i], CELL, dtype=np.float32) for i in range(3)]
    P = np.stack(np.meshgrid(*ax, indexing="ij"), axis=-1)
    v, f, _, _ = marching_cubes(field(P, grip), 0.0, spacing=(CELL,) * 3)
    bm = bmesh.new()
    vs = [bm.verts.new(Vector(c) + Vector(lo.tolist())) for c in v.tolist()]
    for t in f.tolist():
        if len(set(t)) == 3:
            bm.faces.new([vs[i] for i in t])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    ob = K.obj_from_bm(f"glove_{grip}", bm, material, smooth=True)
    return K.set_smooth(K.decimate(ob, 9000), True)


def glove(grip="can"):
    return [glove_body(grip, glove_mats()[0])]


def build_arm():
    """Bare forearm in a rolled shirt sleeve, for both gloves: wrist joint at the origin, elbow toward -Y (glTF +Z)."""
    skin = glove_mats()[1]
    linen = K.mat("sleeve_linen", "#a3957a", rough=0.95, sheen=0.3)
    paint.recipe(linen, [("#8f8168", ("noise", 13, 0.48, 0.57, (1, 0.35, 1), 3), 0.7), ("#bdae8c", ("noise", 16, 0.54, 0.6, (1, 0.35, 1), 6), 0.7),
                         ("#75685a", ("noise", 26, 0.62, 0.67, (1, 0.3, 1), 9), 0.45)],
                 var=0.08, strokes=0.36, stroke_scale=36, grain=0.05, grain_scale=160)

    def along(ob):
        ob.matrix_world = K.T((0.0, 0.0, 0.0), (90, 0, 0)) @ K.T(scale=(0.88, 1.0, 1.0))
        me = ob.data
        me.transform(ob.matrix_world)
        ob.matrix_world = K.T()
        return ob

    arm = [(0.0, -0.021), (0.018, -0.018), (0.0285, -0.006), (0.032, 0.012), (0.0325, 0.04), (0.0345, 0.08), (0.0385, 0.13),
           (0.0425, 0.18), (0.0445, 0.23), (0.0, 0.231)]
    arm = along(K.lathe("forearm", arm, seg=20, material=skin))
    # the sleeve is rolled twice: two fat turns, then slack cloth in folds up to the elbow
    roll = [(0.044, 0.2), (0.0475, 0.19), (0.0525, 0.1895), (0.0555, 0.196), (0.056, 0.212), (0.054, 0.2235), (0.0525, 0.2255),
            (0.0565, 0.228), (0.0585, 0.238), (0.058, 0.254), (0.055, 0.2625), (0.0525, 0.265)]
    cloth = [(0.0525 + 0.012 * t + 0.0032 * math.sin(t * 23) * (1 - 0.5 * t), 0.265 + 0.385 * t) for t in [i / 22 for i in range(1, 23)]]
    sleeve = along(K.lathe("sleeve", [*roll, *cloth, (0.0, 0.65)], seg=26, material=linen))
    for v in sleeve.data.vertices:                    # folds spiral round the arm instead of ringing it
        c = v.co
        if c.y < -0.262:
            a = math.atan2(c.z, c.x)
            k = 0.0032 * math.sin(a * 2 - c.y * 62) + 0.0018 * math.sin(a * 3 + c.y * 95 + 1)
        else:
            k = 0.0011 * math.sin(math.atan2(c.z, c.x) * 3 + c.y * 40)
        r = max(1e-4, math.hypot(c.x, c.z))
        c.x, c.z = c.x * (1 + k / r), c.z * (1 + k / r)
    sleeve.data.update()
    return [arm, sleeve]


def build_can():
    return glove("can")


def build_shears():
    return glove("shears")


CAM = dict(view=(0.35, -1.0, 0.62))
MODELS = {
    "glove_can": dict(build=build_can, group="hands", ground=False, stage=dict(floor_z=-0.09), cam=CAM,
                      note="First-person right glove closed round a handle (watering can). Wrist at origin, "
                           "fingers toward -Z; handle axis runs up (+Y) through (-0.032, 0, -0.100)."),
    "arm_sleeve": dict(build=build_arm, group="hands", ground=False, stage=dict(floor_z=-0.1), cam=dict(view=(0.8, -0.8, 0.6)),
                       note="Bare forearm in a rolled shirt sleeve, for both gloves. Wrist at origin, elbow toward +Z, "
                            "0.65 m; starts inside the glove's cuff."),
    "glove_shears": dict(build=build_shears, group="hands", ground=False, stage=dict(floor_z=-0.09), cam=CAM,
                         note="First-person right glove for the shears: thumb across the front of the handles, fingers "
                              "round behind them. Wrist at origin, fingers toward -Z."),
}
