"""Rig and animate Burr.

    python rig_burr.py [--out DIR] [--check]

Imports OUT/models/burr_stand.glb (built and baked by build.py from fauna.build_burr_stand), builds an armature on
the standing pose, skins the mesh and authors the clips, then exports OUT/models/burr_rigged.glb (one mesh, one glTF
skin, max 4 influences per vertex, normalised). --check re-imports the GLB, verifies skin and clips and renders test
frames to OUT/previews/burr_rigged_*.png.

Skinning: bone-heat weights on the body (the one closed fur shell). Ears, eyes and nose copy the weights of the skin
nearest to them; locks of hair blend from the skin at their root to the skin under their tip, so the coat bends with
the body.

Clips (30 fps, in place: no root motion, the engine moves the dog):
    walk   1.0 s loop (frames 0-30, last = first)   lateral-sequence 4-beat walk, ground speed WALK_SPEED m/s
    trot   0.6 s loop (frames 0-18, last = first)   diagonal trot, ground speed TROT_SPEED m/s
    sit    1.0 s: stand -> sit (0.8 s), then held
    lie    1.5 s: stand -> sit -> lying down, head on the forepaws (1.3 s), then held
    idle   2.0 s loop: standing, breathing, slow tail and head
Legs are posed by a small planar IK (feet stay planted through stance) and written as plain FK keys.
"""
import math
import os
import sys

import bpy  # noqa: F401  (must load before bmesh)
import bmesh
from mathutils import Matrix, Quaternion, Vector, kdtree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as K  # noqa: E402

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
OUT = os.path.abspath(argv[argv.index("--out") + 1]) if "--out" in argv else \
    os.path.join(os.path.dirname(os.path.abspath(__file__)), "out_fauna")
SRC = os.path.join(OUT, "models", "burr_stand.glb")
DST = os.path.join(OUT, "models", "burr_rigged.glb")
FPS = 30
WALK_SPEED = 0.65
TROT_SPEED = 1.55
C = bpy.context
D = bpy.data

# ----------------------------------------------------------------------------- skeleton (on fauna.burr_stand_body)
# name, head, tail, parent, connected.  Burr faces -Y; his left is +X (suffix _L).
def _head_points():
    import fauna
    b = fauna.Blob("_tmp")
    Mh = fauna.burr_stand_body(b)
    b.bm.free()
    return Mh @ Vector((0, 0.035, -0.02)), Mh @ Vector((0, -0.2, -0.03))


def skeleton():
    atlas, snout = _head_points()
    B = [
        ("root", (0, 0, 0), (0, -0.12, 0), None, False),
        ("hips", (0, 0.33, 0.6), (0, 0.12, 0.63), "root", False),
        ("spine", (0, 0.12, 0.63), (0, -0.07, 0.64), "hips", True),
        ("chest", (0, -0.07, 0.64), (0, -0.19, 0.645), "spine", True),
        ("neck", (0, -0.19, 0.645), tuple(atlas), "chest", True),
        ("head", tuple(atlas), tuple(snout), "neck", True),
        ("tail_1", (0, 0.36, 0.62), (0, 0.45, 0.55), "hips", False),
        ("tail_2", (0, 0.45, 0.55), (0.004, 0.5, 0.43), "tail_1", True),
        ("tail_3", (0.004, 0.5, 0.43), (0.016, 0.5, 0.295), "tail_2", True),
        ("tail_4", (0.016, 0.5, 0.295), (0.045, 0.455, 0.2), "tail_3", True),
    ]
    for side, s, dyf, dyh in (("L", 1, 0.0, 0.0), ("R", -1, -0.025, 0.03)):
        B += [
            (f"shoulder_{side}", (s * 0.055, -0.115, 0.665), (s * 0.088, -0.215, 0.52), "chest", False),
            (f"upperarm_{side}", (s * 0.088, -0.215, 0.52), (s * 0.092, -0.14 + dyf, 0.35), f"shoulder_{side}", True),
            (f"forearm_{side}", (s * 0.092, -0.14 + dyf, 0.35), (s * 0.09, -0.15 + dyf, 0.11), f"upperarm_{side}", True),
            (f"frontpaw_{side}", (s * 0.09, -0.15 + dyf, 0.11), (s * 0.09, -0.232 + dyf, 0.022), f"forearm_{side}", True),
            (f"thigh_{side}", (s * 0.1, 0.27, 0.52), (s * 0.106, 0.18, 0.33), "hips", False),
            (f"shin_{side}", (s * 0.106, 0.18, 0.33), (s * 0.105, 0.37 + dyh, 0.14), f"thigh_{side}", True),
            (f"hock_{side}", (s * 0.105, 0.37 + dyh, 0.14), (s * 0.105, 0.352 + dyh, 0.042), f"shin_{side}", True),
            (f"hindpaw_{side}", (s * 0.105, 0.352 + dyh, 0.042), (s * 0.105, 0.29 + dyh, 0.022), f"hock_{side}", True),
        ]
    return B


LEGS = {  # leg -> (ik upper, ik lower, [prescribed lower bones], knee bends backward?)
    "FL": ("upperarm_L", "forearm_L", ["frontpaw_L"]),
    "FR": ("upperarm_R", "forearm_R", ["frontpaw_R"]),
    "HL": ("thigh_L", "shin_L", ["hock_L", "hindpaw_L"]),
    "HR": ("thigh_R", "shin_R", ["hock_R", "hindpaw_R"]),
}
SIDE = {"FL": 1, "FR": -1, "HL": 1, "HR": -1}


def build_armature():
    ad = D.armatures.new("burr_rig")
    arm = K.link(D.objects.new("burr_rig", ad))
    C.view_layer.objects.active = arm
    for o in C.view_layer.objects:
        o.select_set(o == arm)
    bpy.ops.object.mode_set(mode="EDIT")
    for name, h, t, parent, conn in skeleton():
        eb = ad.edit_bones.new(name)
        eb.head, eb.tail = h, t
        eb.roll = 0.0
        if parent:
            eb.parent = ad.edit_bones[parent]
            eb.use_connect = conn
    bpy.ops.object.mode_set(mode="OBJECT")
    ad.bones["root"].use_deform = False
    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
    return arm


# ----------------------------------------------------------------------------- skinning
def islands(me):
    """Connected components of the mesh (by edges; vertices at the same place count as joined, because a lock of hair
    is split along its hard edges in the GLB). Returns a list of vertex-index lists, largest first."""
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    seen = [False] * len(bm.verts)
    out = []
    here = {}
    for v in bm.verts:
        here.setdefault(tuple(round(x, 6) for x in v.co), []).append(v)
    for v0 in bm.verts:
        if seen[v0.index]:
            continue
        stack, comp = [v0], []
        seen[v0.index] = True
        while stack:
            v = stack.pop()
            comp.append(v.index)
            for w in [e.other_vert(v) for e in v.link_edges] + here[tuple(round(x, 6) for x in v.co)]:
                if not seen[w.index]:
                    seen[w.index] = True
                    stack.append(w)
        out.append(comp)
    bm.free()
    out.sort(key=len, reverse=True)
    return out


def skin(ob, arm):
    me = ob.data
    isl = islands(me)
    body = set(isl[0])
    print(f"islands: {len(isl)}, body verts {len(body)} / {len(me.vertices)}")
    # body-only copy for bone heat
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v.index not in body], context="VERTS")
    bme = D.meshes.new("burr_heat")
    bm.to_mesh(bme)
    bm.free()
    hob = K.link(D.objects.new("burr_heat", bme))
    for o in C.view_layer.objects:
        o.select_set(o in (hob, arm))
    C.view_layer.objects.active = arm
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    names = [b.name for b in arm.data.bones if b.use_deform]
    gi = {g.index: g.name for g in hob.vertex_groups}
    hw = []
    unweighted = 0
    for v in bme.vertices:
        w = {gi[g.group]: g.weight for g in v.groups if g.weight > 1e-4}
        if not w:
            unweighted += 1
        hw.append(w)
    print(f"bone heat: {unweighted} unweighted body verts of {len(bme.vertices)}")
    # fallback for any vertex heat missed: nearest bone segment
    if unweighted:
        segs = [(b.name, b.head_local.copy(), b.tail_local.copy()) for b in arm.data.bones if b.use_deform]
        for i, v in enumerate(bme.vertices):
            if not hw[i]:
                best = min(segs, key=lambda s: _seg_dist(v.co, s[1], s[2]))
                hw[i] = {best[0]: 1.0}
    kd = kdtree.KDTree(len(bme.vertices))
    for i, v in enumerate(bme.vertices):
        kd.insert(v.co, i)
    kd.balance()
    # weights for the full mesh
    W = [None] * len(me.vertices)
    for i in body:
        _, j, _ = kd.find(me.vertices[i].co)
        W[i] = hw[j]
    fur = {i for i, m in enumerate(me.materials) if m and m.name.startswith("burr_fur")}
    hairy = [False] * len(me.vertices)
    for p in me.polygons:
        if p.material_index in fur:
            for i in p.vertices:
                hairy[i] = True

    def soft(co):
        """Weights averaged over the patch of skin round a point."""
        acc = {}
        near = kd.find_n(co, 28)
        for _, j, d in near:
            k = 1.0 / (0.02 + d)
            for n, x in hw[j].items():
                acc[n] = acc.get(n, 0.0) + x * k
        t = sum(acc.values())
        return {n: x / t for n, x in acc.items()}, near[0][2]
    for comp in isl[1:]:
        best = None
        for i in comp:
            co, j, d = kd.find(me.vertices[i].co)
            if best is None or d < best[1]:
                best = (j, d)
        if not hairy[comp[0]]:                      # ears, eyes, nose: rigid on the skin they sit on
            for i in comp:
                W[i] = hw[best[0]]
            continue
        # a lock is long: its root follows the skin it grows from, its tip half follows the skin it lies on, so the
        # coat bends with the body in the sit and the trot and no lock is levered off like a stick
        co0 = Vector(kd.find(min((me.vertices[i].co for i in comp), key=lambda c: kd.find(c)[2]))[0])
        root, _ = soft(co0)
        for i in comp:
            own, d = soft(me.vertices[i].co)
            k = 0.65 * max(0.0, min(1.0, (0.09 - d) / 0.05))
            W[i] = {n: root.get(n, 0.0) * (1 - k) + own.get(n, 0.0) * k for n in {*root, *own}}
    D.objects.remove(hob, do_unlink=True)
    D.meshes.remove(bme)
    # limit to 4 influences, drop slivers, normalise
    ob.vertex_groups.clear()
    groups = {n: ob.vertex_groups.new(name=n) for n in names}
    hist = [0] * 5
    for i, w in enumerate(W):
        top = sorted(w.items(), key=lambda kv: -kv[1])[:4]
        top = [(n, x) for n, x in top if x >= 0.02] or top[:1]
        s = sum(x for _, x in top)
        hist[len(top)] += 1
        for n, x in top:
            groups[n].add([i], x / s, "REPLACE")
    print("influences per vertex (0..4):", hist)
    ob.parent = arm
    md = ob.modifiers.new("arm", "ARMATURE")
    md.object = arm


def _seg_dist(p, a, b):
    ab = b - a
    t = max(0.0, min(1.0, (p - a).dot(ab) / max(1e-9, ab.length_squared)))
    return (p - (a + ab * t)).length


# ----------------------------------------------------------------------------- pose solver
def ang2(v):
    """Direction angle (deg) of a vector in the y-z plane."""
    return math.degrees(math.atan2(v.z, v.y))


def wrap(a):
    return (a + 180.0) % 360.0 - 180.0


def RX(d):
    return Matrix.Rotation(math.radians(d), 3, "X")


class Rig:
    def __init__(self, arm):
        self.arm = arm
        self.order = []
        self.R = {}
        self.parent = {}

        def visit(b):
            self.order.append(b.name)
            for c in b.children:
                visit(c)
        for b in arm.data.bones:
            if b.parent is None:
                visit(b)
        for b in arm.data.bones:
            self.R[b.name] = b.matrix_local.copy()
            self.parent[b.name] = b.parent.name if b.parent else None
        self.vec = {b.name: (b.tail_local - b.head_local) for b in arm.data.bones}
        self.rest_head = {b.name: b.head_local.copy() for b in arm.data.bones}
        self.rest_tail = {b.name: b.tail_local.copy() for b in arm.data.bones}
        # knee side for each leg (sign of the 2-bone solution that reproduces the rest pose)
        self.bend = {}
        for leg, (u, l, low) in LEGS.items():
            J, E = self.rest_head[u], self.rest_head[low[0]]
            a, b = self._yz(self.vec[u]).length, self._yz(self.vec[l]).length
            knee = self.rest_head[l]
            best = min((1, -1), key=lambda s: (self._ik(J, E, a, b, s)[0] - self._yz(knee)).length)
            self.bend[leg] = best

    @staticmethod
    def _yz(v):
        return Vector((v.y, v.z))

    def _ik(self, J, E, a, b, sign):
        J2, E2 = self._yz(J), self._yz(E)
        d = E2 - J2
        dist = max(abs(a - b) + 1e-4, min(a + b - 1e-4, d.length))
        base = math.atan2(d.y, d.x)
        t = math.acos(max(-1.0, min(1.0, (a * a + dist * dist - b * b) / (2 * a * dist))))
        an = base + sign * t
        return J2 + Vector((math.cos(an), math.sin(an))) * a, d.length / (a + b)

    def solve(self, P):
        """P: pose dict. Returns armature-space matrices for every bone, plus leg reach ratios."""
        W = {}
        reach = {}
        dd = P.get("d", {})
        sway = P.get("sway", {})
        yaw = P.get("yaw", {})
        legs = P.get("legs", {})
        leg_of = {}
        for leg, (u, l, low) in LEGS.items():
            for n in [u, l] + low:
                leg_of[n] = leg
        done = set()
        for name in self.order:
            if name in done:
                continue
            p = self.parent[name]
            R = self.R[name]
            if p is None:
                W[name] = R.copy()
                continue
            head = Vector(P["hips_pos"]) if name == "hips" else (W[p] @ self.R[p].inverted() @ R).translation
            if name in leg_of and LEGS[leg_of[name]][0] == name:
                self._leg(leg_of[name], head, legs.get(leg_of[name], {}), W, reach)
                done.update([LEGS[leg_of[name]][0], LEGS[leg_of[name]][1]] + LEGS[leg_of[name]][2])
                continue
            if name in dd or name == "hips":
                rot = RX(dd.get(name, 0.0)) @ R.to_3x3()
            else:
                rot = (W[p] @ self.R[p].inverted() @ R).to_3x3()
            if name in sway:
                dvec = rot @ Vector((0, 1, 0))
                ax = Vector((1, 0, 0)).cross(dvec)
                if ax.length > 1e-6:
                    rot = Matrix.Rotation(math.radians(sway[name]), 3, ax.normalized()) @ rot
            if name in yaw:
                rot = Matrix.Rotation(math.radians(yaw[name]), 3, "Z") @ rot
            W[name] = Matrix.Translation(head) @ rot.to_4x4()
        return W, reach

    def _leg(self, leg, J, L, W, reach):
        u, l, low = LEGS[leg]
        chain = [u, l] + low
        mode = L.get("mode", "ik")
        if mode == "fk":
            deltas = list(L["d"])
        else:
            lowd = list(L.get("low", [0.0] * len(low)))
            toe = L.get("toe")
            if toe is None:
                toe = (self.rest_tail[low[-1]].y, self.rest_tail[low[-1]].z)
            abd = math.radians(L.get("abd", 0.0))
            if abd:   # the leg is swung out about the hip afterwards: aim lower so the paw still lands on the ground
                toe = (toe[0], J.z - (J.z - toe[1]) / math.cos(abd))
            e = Vector((0.0, toe[0], toe[1]))
            for n, d in reversed(list(zip(low, lowd))):
                v = RX(d) @ self.vec[n]
                e = e - Vector((0.0, v.y, v.z))
            a, b = self._yz(self.vec[u]).length, self._yz(self.vec[l]).length
            knee, r = self._ik(J, e, a, b, self.bend[leg])
            reach[leg] = r
            du = wrap(ang2(Vector((0, knee.x - J.y, knee.y - J.z))) - ang2(self.vec[u]))
            v_up = RX(du) @ self.vec[u]
            kpos = Vector((0, J.y + v_up.y, J.z + v_up.z))
            dl = wrap(ang2(Vector((0, e.y - kpos.y, e.z - kpos.z))) - ang2(self.vec[l]))
            deltas = [du, dl] + lowd
        head = J.copy()
        abd = L.get("abd", 0.0) * SIDE[leg]
        A = Matrix.Translation(J) @ Matrix.Rotation(math.radians(-abd), 4, "Y") @ Matrix.Translation(-J)
        for n, d in zip(chain, deltas):
            rot = RX(d) @ self.R[n].to_3x3()
            W[n] = A @ (Matrix.Translation(head) @ rot.to_4x4())
            head = head + RX(d) @ self.vec[n]

    def local(self, W):
        Lm = {}
        for name in self.order:
            p = self.parent[name]
            if p is None:
                Lm[name] = Matrix.Identity(4)
                continue
            base = W[p] @ self.R[p].inverted() @ self.R[name]
            Lm[name] = base.inverted() @ W[name]
        return Lm


# ----------------------------------------------------------------------------- poses and clips
def smooth(x):
    x = max(0.0, min(1.0, x))
    return x * x * (3 - 2 * x)


def lerp(a, b, t):
    return a + (b - a) * t


def blend(P0, P1, t, rig):
    """Blend two poses. Legs that are IK in both blend their targets; otherwise their solved angles blend."""
    out = {"hips_pos": tuple(lerp(Vector(P0["hips_pos"]), Vector(P1["hips_pos"]), t))}
    for key in ("d", "sway", "yaw"):
        ks = set(P0.get(key, {})) | set(P1.get(key, {}))
        out[key] = {k: lerp(P0.get(key, {}).get(k, 0.0), P1.get(key, {}).get(k, 0.0), t) for k in ks}
    out["legs"] = {}
    for leg in LEGS:
        a, b = P0["legs"].get(leg, {}), P1["legs"].get(leg, {})
        if a.get("mode", "ik") == "ik" and b.get("mode", "ik") == "ik":
            ta, tb = _toe(rig, leg, a), _toe(rig, leg, b)
            la = a.get("low", [0.0] * len(LEGS[leg][2]))
            lb = b.get("low", [0.0] * len(LEGS[leg][2]))
            toe = lerp(ta, tb, t)
            toe = (toe.x, toe.y + b.get("lift", 0.0) * math.sin(math.pi * t))
            out["legs"][leg] = dict(mode="ik", toe=toe, low=[lerp(x, y, t) for x, y in zip(la, lb)],
                                    abd=lerp(a.get("abd", 0.0), b.get("abd", 0.0), t))
        else:
            da, db = _leg_deltas(rig, P0, leg), _leg_deltas(rig, P1, leg)
            out["legs"][leg] = dict(mode="fk", d=[lerp(x, y, t) for x, y in zip(da, db)],
                                    abd=lerp(a.get("abd", 0.0), b.get("abd", 0.0), t))
    return out


def _toe(rig, leg, L):
    toe = L.get("toe")
    if toe is None:
        n = LEGS[leg][2][-1]
        return Vector((rig.rest_tail[n].y, rig.rest_tail[n].z))
    return Vector(toe)


def _leg_deltas(rig, P, leg):
    L = P["legs"].get(leg, {})
    if L.get("mode") == "fk":
        return list(L["d"])
    W, _ = rig.solve(P)
    u, l, low = LEGS[leg]
    out = []
    for n in [u, l] + low:
        # undo abduction, then the world delta about X
        abd = L.get("abd", 0.0) * SIDE[leg]
        rot = Matrix.Rotation(math.radians(abd), 3, "Y") @ W[n].to_3x3()
        dvec = rot @ Vector((0, 1, 0))
        out.append(wrap(ang2(dvec) - ang2(rig.vec[n])))
    return out


def rest_pose(rig):
    return {"hips_pos": tuple(rig.rest_head["hips"]), "d": {}, "legs": {}}


def abs_d(rig, name, deg):
    """Absolute direction (deg in the y-z plane: 180 = forward, 90 = up) -> world delta for that bone."""
    return wrap(deg - ang2(rig.vec[name]))


def place_hips(rig, P, bone, want):
    """Shift hips_pos so that the head of `bone` lands on `want` (y, z)."""
    W, _ = rig.solve(P)
    h = W[bone].translation
    hp = Vector(P["hips_pos"])
    P["hips_pos"] = (hp.x, hp.y + want[0] - h.y, hp.z + want[1] - h.z)
    return P


def sit_pose(rig):
    P = rest_pose(rig)
    P["d"] = {"hips": abs_d(rig, "hips", 118), "spine": abs_d(rig, "spine", 128), "chest": abs_d(rig, "chest", 140),
              "neck": abs_d(rig, "neck", 112), "head": abs_d(rig, "head", -172),
              "shoulder_L": abs_d(rig, "shoulder_L", -100), "shoulder_R": abs_d(rig, "shoulder_R", -100),
              "tail_1": abs_d(rig, "tail_1", -80), "tail_2": abs_d(rig, "tail_2", -40),
              "tail_3": abs_d(rig, "tail_3", -8), "tail_4": abs_d(rig, "tail_4", 8)}
    P["sway"] = {"tail_2": 30, "tail_3": 55, "tail_4": 70}
    # front paws stay planted; the shoulder joint sits just short of a straight leg, a little behind the wrist
    fl = rig.rest_tail["frontpaw_L"]
    wrist = rig.rest_head["frontpaw_L"]
    a = rig._yz(rig.vec["upperarm_L"]).length + rig._yz(rig.vec["forearm_L"]).length
    ang = math.radians(84)
    want = (wrist.y + math.cos(ang) * a * 0.97, wrist.z + math.sin(ang) * a * 0.97)
    place_hips(rig, P, "upperarm_L", want)
    for leg in ("HL", "HR"):
        hk = LEGS[leg][2][0]
        P["legs"][leg] = dict(mode="ik", toe=(rig.rest_tail[LEGS[leg][2][-1]].y - 0.13, 0.022),
                              low=[abs_d(rig, hk, -176), 0.0], abd=9.0, lift=0.03)
    return P


def lie_pose(rig):
    P = rest_pose(rig)
    P["d"] = {"hips": abs_d(rig, "hips", 147), "spine": abs_d(rig, "spine", 169), "chest": abs_d(rig, "chest", 181),
              "neck": abs_d(rig, "neck", 121), "head": abs_d(rig, "head", -165),
              "shoulder_L": abs_d(rig, "shoulder_L", -112), "shoulder_R": abs_d(rig, "shoulder_R", -112),
              "tail_1": abs_d(rig, "tail_1", -70), "tail_2": abs_d(rig, "tail_2", -30),
              "tail_3": abs_d(rig, "tail_3", -5), "tail_4": abs_d(rig, "tail_4", 10)}
    P["sway"] = {"tail_2": 35, "tail_3": 60, "tail_4": 75}
    P["yaw"] = {"head": 10.0}
    for leg, side in (("FL", "L"), ("FR", "R")):
        P["legs"][leg] = dict(mode="fk", d=[abs_d(rig, f"upperarm_{side}", -76), abs_d(rig, f"forearm_{side}", 180),
                                            abs_d(rig, f"frontpaw_{side}", -176)], abd=0.0)
    # chest on the ground: put the elbows (forearm heads) at their radius above it
    W, _ = rig.solve(P)
    el = W["forearm_L"].translation
    place_hips(rig, P, "forearm_L", (el.y, 0.05))
    for leg in ("HL", "HR"):
        hk = LEGS[leg][2][0]
        P["legs"][leg] = dict(mode="ik", toe=(rig.rest_tail[LEGS[leg][2][-1]].y - 0.14, 0.022),
                              low=[abs_d(rig, hk, -178), 0.0], abd=30.0)
    return P


def gait_pose(rig, t, cfg):
    P = rest_pose(rig)
    hp = Vector(P["hips_pos"])
    bob = -cfg["bob"] * math.cos(4 * math.pi * (t - cfg["bob_phase"]))
    P["hips_pos"] = (hp.x, hp.y, hp.z + bob + cfg.get("drop", 0.0))
    pitch = cfg["pitch"] * math.sin(2 * math.pi * t)
    P["d"] = {"hips": pitch, "spine": pitch * 0.6, "chest": pitch * 0.3,
              "neck": -pitch * 0.5 + cfg.get("neck", 0.0), "head": cfg["nod"] * math.cos(4 * math.pi * (t - cfg["bob_phase"]))
              + cfg.get("head", 0.0),
              "tail_1": cfg.get("tail_lift", 0.0), "tail_2": cfg.get("tail_lift", 0.0) * 0.8,
              "tail_3": cfg.get("tail_lift", 0.0) * 0.6, "tail_4": cfg.get("tail_lift", 0.0) * 0.5}
    P["sway"] = {f"tail_{i}": cfg["tail"] * (0.4 + 0.3 * i) * math.sin(2 * math.pi * (t - 0.08 * i)) for i in range(1, 5)}
    P["yaw"] = {"head": cfg.get("head_yaw", 0.0) * math.sin(2 * math.pi * t)}
    S, duty, h = cfg["stride"], cfg["duty"], cfg["lift"]
    for leg, off in cfg["offsets"].items():
        p = (t - off) % 1.0
        n = LEGS[leg][2][-1]
        front = leg[0] == "F"
        y0, z0 = rig.rest_tail[n].y, rig.rest_tail[n].z
        if front:   # centre the fore stride under the shoulder: the forelegs are near straight at rest
            y0 = rig.rest_head[LEGS[leg][0]].y + cfg["fore_c"]
            if leg == "FR":   # his right fore stands a little ahead on a slightly shorter-looking leg: centre it back
                y0 += 0.6 * (rig.rest_tail["frontpaw_L"].y - rig.rest_tail["frontpaw_R"].y)
        heel = cfg["heel"]
        if p < duty:
            u = p / duty
            y = y0 - S / 2 + S * u
            z = z0
            hl = heel * smooth((u - 0.6) / 0.4)
            low = [hl] if front else [lerp(-14, 16, u), hl]
        else:
            u = (p - duty) / (1 - duty)
            y = y0 + S / 2 - S * (u - math.sin(2 * math.pi * u) / (2 * math.pi))
            z = z0 + h * math.sin(math.pi * u) ** 0.9
            fl = heel * (1 - smooth(u * 1.4)) + cfg["flex"] * math.sin(math.pi * min(1.0, u * 1.15))
            low = [fl] if front else [lerp(16, -14, u) + cfg["hflex"] * math.sin(math.pi * u),
                                      heel * (1 - smooth(u * 1.4)) + cfg["flex"] * 0.6 * math.sin(math.pi * u)]
        P["legs"][leg] = dict(mode="ik", toe=(y, z), low=low)
        if front:
            sd = "L" if leg == "FL" else "R"
            P["d"][f"shoulder_{sd}"] = P["d"]["chest"] + (y - y0) * cfg["scap"]
    return P


WALK = dict(stride=WALK_SPEED * 1.0 * 0.62, duty=0.62, lift=0.055, bob=0.006, bob_phase=0.1, pitch=1.2, nod=1.5,
            tail=9.0, heel=22.0, flex=62.0, hflex=28.0, scap=80.0, head_yaw=2.5, drop=-0.015, fore_c=0.045,
            offsets={"HL": 0.0, "FL": 0.25, "HR": 0.5, "FR": 0.75})
TROT = dict(stride=TROT_SPEED * 0.6 * 0.45, duty=0.45, lift=0.085, bob=0.012, bob_phase=0.225, pitch=1.6, nod=2.5,
            tail=6.0, heel=28.0, flex=85.0, hflex=38.0, scap=90.0, drop=-0.025, fore_c=0.05, neck=6.0, head=-4.0,
            tail_lift=-6.0, offsets={"FL": 0.0, "HR": 0.0, "FR": 0.5, "HL": 0.5})


# ----------------------------------------------------------------------------- keying
def key_clip(arm, rig, name, frames, pose_at, cyclic=False):
    act = D.actions.new(name)
    arm.animation_data_create()
    arm.animation_data.action = act
    prevq = {}
    worst = {}
    for f in range(frames + 1):
        t = f / frames
        P = pose_at(t if not cyclic else (t % 1.0))
        W, reach = rig.solve(P)
        for k, r in reach.items():
            worst[k] = max(worst.get(k, 0.0), r)
        Lm = rig.local(W)
        for pb in arm.pose.bones:
            Lb = Lm[pb.name]
            q = Lb.to_quaternion()
            if pb.name in prevq and prevq[pb.name].dot(q) < 0:
                q.negate()
            prevq[pb.name] = q
            pb.rotation_quaternion = q
            pb.keyframe_insert("rotation_quaternion", frame=f, group=pb.name)
            if pb.name == "hips":
                pb.location = Lb.translation
                pb.keyframe_insert("location", frame=f, group=pb.name)
    act.use_frame_range = True
    act.frame_start, act.frame_end = 0, frames
    act.use_cyclic = cyclic
    act.use_fake_user = True
    tr = arm.animation_data.nla_tracks.new()
    tr.name = name
    st = tr.strips.new(name, 0, act)
    st.mute = False
    tr.mute = True
    arm.animation_data.action = None
    print(f"clip {name}: {frames} frames ({frames / FPS:.2f} s), max leg reach "
          + ", ".join(f"{k} {v:.2f}" for k, v in sorted(worst.items())))
    return act


def author(arm):
    rig = Rig(arm)
    rest = rest_pose(rig)
    sit = sit_pose(rig)
    lie = lie_pose(rig)
    key_clip(arm, rig, "walk", 30, lambda t: gait_pose(rig, t, WALK), cyclic=True)
    key_clip(arm, rig, "trot", 18, lambda t: gait_pose(rig, t, TROT), cyclic=True)
    key_clip(arm, rig, "sit", 30, lambda t: blend(rest, sit, smooth(t / 0.8), rig))

    def lie_at(t):
        if t < 0.4:
            return blend(rest, sit, smooth(t / 0.4), rig)
        return blend(sit, lie, smooth((t - 0.4) / 0.47), rig)
    key_clip(arm, rig, "lie", 45, lie_at)

    def idle_at(t):
        P = rest_pose(rig)
        br = math.sin(2 * math.pi * t)
        P["d"] = {"chest": 0.6 * br, "neck": -0.6 * br + 1.5 * math.sin(2 * math.pi * t + 1.0),
                  "head": 2.0 * math.sin(2 * math.pi * t + 0.5)}
        hp = Vector(P["hips_pos"])
        P["hips_pos"] = (hp.x, hp.y, hp.z + 0.002 * br)
        P["sway"] = {f"tail_{i}": 5.0 * (0.4 + 0.3 * i) * math.sin(2 * math.pi * (t - 0.1 * i)) for i in range(1, 5)}
        P["yaw"] = {"head": 4.0 * math.sin(2 * math.pi * t)}
        return P
    key_clip(arm, rig, "idle", 60, idle_at, cyclic=True)
    return rig


# ----------------------------------------------------------------------------- main
def main():
    K.reset()
    C.scene.render.fps = FPS
    bpy.ops.import_scene.gltf(filepath=SRC, merge_vertices=True)
    ob = [o for o in C.scene.objects if o.type == "MESH"][0]
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    C.view_layer.objects.active = ob
    ob.parent = None
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for o in list(C.scene.objects):
        if o is not ob:
            D.objects.remove(o, do_unlink=True)
    ob.name = "burr"
    arm = build_armature()
    skin(ob, arm)
    author(arm)
    C.scene.frame_set(0)
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    arm.select_set(True)
    C.view_layer.objects.active = arm
    os.makedirs(os.path.dirname(DST), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=DST, export_format="GLB", use_selection=True, export_yup=True,
                              export_apply=False, export_materials="EXPORT", export_cameras=False,
                              export_lights=False, export_extras=False, export_skins=True, export_animations=True,
                              export_animation_mode="ACTIONS", export_influence_nb=4, export_all_influences=False,
                              export_def_bones=False, export_force_sampling=True, export_frame_step=1,
                              export_anim_slide_to_zero=True, export_optimize_animation_size=False)
    print("wrote", DST, os.path.getsize(DST) // 1024, "KB", "tris", K.tri_count(ob))
    import json
    man_path = os.path.join(OUT, "manifest.json")
    man = json.load(open(man_path)) if os.path.exists(man_path) else {}
    mn, mx = K.bounds([ob])
    man["burr_rigged"] = {
        "size_m": [round(mx.x - mn.x, 3), round(mx.z - mn.z, 3), round(mx.y - mn.y, 3)],
        "triangles": K.tri_count(ob),
        "materials": sorted({s.material.name for s in ob.material_slots if s.material}),
        "group": "animals",
        "note": f"Burr standing, skinned to a 26-joint armature (rig_burr.py). Clips at {FPS} fps, in place: "
                f"walk 1.0 s loop ({WALK_SPEED} m/s), trot 0.6 s loop ({TROT_SPEED} m/s), sit 1.0 s and lie 1.5 s "
                "(transitions ending in a held pose), idle 2.0 s loop.",
        "clips": {"walk": [1.0, True, WALK_SPEED], "trot": [0.6, True, TROT_SPEED], "sit": [1.0, False, 0],
                  "lie": [1.5, False, 0], "idle": [2.0, True, 0]},
    }
    json.dump(man, open(man_path, "w"), indent=1)


def check():
    """Re-import the GLB, report skin and clips, render test frames."""
    import json
    import struct
    with open(DST, "rb") as f:
        f.read(12)
        n = struct.unpack("<I", f.read(4))[0]
        f.read(4)
        g = json.loads(f.read(n))
    print("glTF skins:", len(g.get("skins", [])), "joints:", len(g["skins"][0]["joints"]))
    print("joint names:", [g["nodes"][j]["name"] for j in g["skins"][0]["joints"]])
    prim = g["meshes"][0]["primitives"]
    print("primitives:", len(prim), "attributes:", sorted(prim[0]["attributes"]))
    for a in g.get("animations", []):
        times = [g["accessors"][s["input"]]["max"][0] for s in a["samplers"]]
        print(f"animation {a['name']}: {len(a['channels'])} channels, length {max(times):.3f} s")
    K.reset()
    C.scene.render.fps = FPS
    K.setup_stage()
    bpy.ops.import_scene.gltf(filepath=DST)
    arm = [o for o in C.scene.objects if o.type == "ARMATURE"][0]
    mesh = [o for o in C.scene.objects if o.type == "MESH" and not o.get("_stage")][0]
    # weights sanity: every vertex 1..4 influences summing to 1
    bad = 0
    for v in mesh.data.vertices:
        s = sum(gr.weight for gr in v.groups)
        if not (1 <= len(v.groups) <= 4) or abs(s - 1) > 0.01:
            bad += 1
    print("vertices with bad weights:", bad, "of", len(mesh.data.vertices))
    acts = {a.name: a for a in D.actions}
    print("actions after import:", sorted(acts))
    ad = arm.animation_data or arm.animation_data_create()
    for tr in list(ad.nla_tracks):
        ad.nla_tracks.remove(tr)
    shots = [("walk", f) for f in (0, 8, 15, 23)] + [("trot", f) for f in (0, 5, 9, 14)] + \
            [("sit", 12), ("sit", 30), ("lie", 14), ("lie", 28), ("lie", 45), ("idle", 0)]
    want = argv[argv.index("--shots") + 1].split(",") if "--shots" in argv else None
    for clip, f in shots:
        if want and clip not in want:
            continue
        act = next((a for n, a in acts.items() if n.startswith(clip)), None)
        ad.action = act
        try:
            if ad.action_slot is None and act.slots:
                ad.action_slot = act.slots[0]
        except AttributeError:
            pass
        C.scene.frame_set(f)
        for view, vn in (((1, 0, 0.08), "side"), ((1.0, -1.1, 0.3), "q34")):
            if vn == "q34" and ((clip in ("walk", "trot") and f not in (0, 9)) or (clip in ("sit", "lie") and f < 30)):
                continue
            K.render([mesh], os.path.join(OUT, "previews", f"burr_rigged_{clip}{f:02d}_{vn}.png"), view=view,
                     res=(520, 520), samples=16, target=(0, 0.0, 0.42), dist_scale=1.0)
    if want:
        return
    # contact sheet: walk and trot side views, then sit / lie / idle
    from PIL import Image
    rows = [["walk00_side", "walk08_side", "walk15_side", "walk23_side"],
            ["trot00_side", "trot05_side", "trot09_side", "trot14_side"],
            ["sit30_side", "sit30_q34", "lie45_side", "lie45_q34"]]
    sheet = Image.new("RGB", (4 * 440, 3 * 400))
    for r, row in enumerate(rows):
        for c, nm in enumerate(row):
            im = Image.open(os.path.join(OUT, "previews", f"burr_rigged_{nm}.png")).crop((40, 80, 480, 480))
            sheet.paste(im, (c * 440, r * 400))
    sheet.save(os.path.join(OUT, "previews", "burr_rigged.png"))


if __name__ == "__main__":
    if "--check" in argv:
        check()
    else:
        main()
