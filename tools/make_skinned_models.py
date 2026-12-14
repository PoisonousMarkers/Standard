#!/usr/bin/env python3
"""Generates the skinned, animated glTF models (standard library only):

  tests/data/arm.glb                 a two-segment arm for tests/test_skeletal.cpp
  sandbox/assets/models/figure.glb   a low-poly figure with idle / walk / wave clips

Run from anywhere: python3 tools/make_skinned_models.py
Stands in for a Blender export (File > Export > glTF 2.0 with skinning and animation).
"""
import json
import math
import os
import struct

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
FLOAT, U8, U16, U32 = 5126, 5121, 5123, 5125
ARRAY_BUFFER, ELEMENT_ARRAY_BUFFER = 34962, 34963


class Gltf:
    """A glTF document under construction, with one binary buffer."""

    def __init__(self):
        self.doc = {"asset": {"version": "2.0", "generator": "make_skinned_models.py"},
                    "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [], "materials": [],
                    "skins": [], "animations": [], "accessors": [], "bufferViews": [], "buffers": []}
        self.data = bytearray()

    def view(self, raw, target=None):
        while len(self.data) % 4:
            self.data.append(0)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": len(raw)}
        if target:
            view["target"] = target
        self.doc["bufferViews"].append(view)
        self.data += raw
        return len(self.doc["bufferViews"]) - 1

    def accessor(self, values, kind, comp=FLOAT, target=None, normalized=False, minmax=False):
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[kind]
        fmt = {FLOAT: "f", U8: "B", U16: "H", U32: "I"}[comp]
        flat = [c for v in values for c in (v if width > 1 else (v,))]
        acc = {"bufferView": self.view(struct.pack("<%d%s" % (len(flat), fmt), *flat), target),
               "componentType": comp, "count": len(values), "type": kind}
        if normalized:
            acc["normalized"] = True
        if minmax:
            rows = [v if width > 1 else (v,) for v in values]
            acc["min"] = [min(r[i] for r in rows) for i in range(width)]
            acc["max"] = [max(r[i] for r in rows) for i in range(width)]
        self.doc["accessors"].append(acc)
        return len(self.doc["accessors"]) - 1

    def node(self, **fields):
        self.doc["nodes"].append(fields)
        return len(self.doc["nodes"]) - 1

    def material(self, name, color, metallic=0.0, roughness=0.7, emissive=None):
        mat = {"name": name, "pbrMetallicRoughness": {"baseColorFactor": list(color) + [1.0],
                                                      "metallicFactor": metallic, "roughnessFactor": roughness}}
        if emissive:
            mat["emissiveFactor"] = list(emissive)
        self.doc["materials"].append(mat)
        return len(self.doc["materials"]) - 1

    def animation(self, name, channels):
        """channels: (node, path, times, values, interpolation)."""
        anim = {"name": name, "samplers": [], "channels": []}
        for node, path, times, values, interpolation in channels:
            kind = "VEC4" if path == "rotation" else "VEC3"
            anim["samplers"].append({"input": self.accessor(times, "SCALAR", minmax=True),
                                     "output": self.accessor(values, kind), "interpolation": interpolation})
            anim["channels"].append({"sampler": len(anim["samplers"]) - 1, "target": {"node": node, "path": path}})
        self.doc["animations"].append(anim)

    def write_glb(self, path):
        while len(self.data) % 4:
            self.data.append(0)
        self.doc["buffers"] = [{"byteLength": len(self.data)}]
        doc = {k: v for k, v in self.doc.items() if v != []}
        text = json.dumps(doc, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        total = 12 + 8 + len(text) + 8 + len(self.data)
        with open(path, "wb") as f:
            f.write(struct.pack("<III", 0x46546C67, 2, total))
            f.write(struct.pack("<II", len(text), 0x4E4F534A) + text)
            f.write(struct.pack("<II", len(self.data), 0x004E4942) + bytes(self.data))
        print("wrote %s (%d bytes)" % (os.path.relpath(path, ROOT), total))


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def normalize(v):
    length = math.sqrt(dot(v, v)) or 1.0
    return (v[0] / length, v[1] / length, v[2] / length)


def quat(axis, degrees):
    """glTF quaternion (x, y, z, w) for a rotation around a unit axis."""
    half = math.radians(degrees) / 2
    s = math.sin(half)
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(half))


X, Y, Z = (1, 0, 0), (0, 1, 0), (0, 0, 1)


class Geometry:
    """Flat-shaded triangles with skin weights."""

    def __init__(self):
        self.pos, self.nrm, self.joints, self.weights, self.idx = [], [], [], [], []

    def tri(self, points, outward, weight_fn):
        """One triangle, wound counter-clockwise as seen from the side `outward` points to."""
        a, b, c = points
        n = normalize(cross(sub(b, a), sub(c, a)))
        if dot(n, outward) < 0:
            b, c = c, b
            n = (-n[0], -n[1], -n[2])
        for p in (a, b, c):
            influences = (list(weight_fn(p[1])) + [(0, 0.0)] * 4)[:4]
            self.idx.append(len(self.pos))
            self.pos.append(p)
            self.nrm.append(n)
            self.joints.append(tuple(j for j, _ in influences))
            self.weights.append(tuple(w for _, w in influences))

    def prism(self, y0, y1, rx, rz, weight_fn, sides=4, rings=1, cx=0.0, cz=0.0):
        """An upright prism from y0 to y1 with an elliptical `sides`-gon cross-section,
        split into `rings` segments so it can bend. weight_fn(y) -> [(joint, weight), ...]."""
        y0, y1 = min(y0, y1), max(y0, y1)
        # A 4-gon is turned 45 degrees and grown so rx / rz are the half extents of a box.
        grow, turn = (math.sqrt(2.0), math.pi / 4) if sides == 4 else (1.0, 0.0)

        def ring(y):
            return [(cx + rx * grow * math.cos(turn + math.tau * k / sides), y,
                     cz + rz * grow * math.sin(turn + math.tau * k / sides)) for k in range(sides)]

        levels = [ring(y0 + (y1 - y0) * i / rings) for i in range(rings + 1)]
        for i in range(rings):
            lo, hi = levels[i], levels[i + 1]
            for k in range(sides):
                a, b, c, d = lo[k], lo[(k + 1) % sides], hi[(k + 1) % sides], hi[k]
                mid = ((a[0] + b[0]) / 2 - cx, 0.0, (a[2] + b[2]) / 2 - cz)
                self.tri((a, b, c), mid, weight_fn)
                self.tri((a, c, d), mid, weight_fn)
        for level, outward in ((levels[0], (0, -1, 0)), (levels[-1], (0, 1, 0))):
            center = (cx, level[0][1], cz)
            for k in range(sides):
                self.tri((center, level[k], level[(k + 1) % sides]), outward, weight_fn)

    def primitive(self, gltf, material, joint_type=U8, weight_type=FLOAT, weight_scale=1.0):
        if weight_type == FLOAT:
            weights = [tuple(w * weight_scale for w in ws) for ws in self.weights]
        else:  # normalised integers that add up to exactly the maximum
            top = 255 if weight_type == U8 else 65535
            weights = []
            for ws in self.weights:
                q = [int(round(w * top)) for w in ws]
                q[q.index(max(q))] += top - sum(q)
                weights.append(tuple(q))
        return {"attributes": {
                    "POSITION": gltf.accessor(self.pos, "VEC3", target=ARRAY_BUFFER, minmax=True),
                    "NORMAL": gltf.accessor(self.nrm, "VEC3", target=ARRAY_BUFFER),
                    "JOINTS_0": gltf.accessor(self.joints, "VEC4", joint_type, ARRAY_BUFFER),
                    "WEIGHTS_0": gltf.accessor(weights, "VEC4", weight_type, ARRAY_BUFFER,
                                               normalized=weight_type != FLOAT)},
                "indices": gltf.accessor(self.idx, "SCALAR", U16 if len(self.pos) < 65536 else U32,
                                         ELEMENT_ARRAY_BUFFER),
                "material": material}


def blend(y, y_from, y_to, joint_from, joint_to):
    """Weights that move from joint_from at y_from to joint_to at y_to."""
    t = min(max((y - y_from) / (y_to - y_from), 0.0), 1.0)
    t = round(t, 4)
    if t <= 0.0:
        return [(joint_from, 1.0)]
    if t >= 1.0:
        return [(joint_to, 1.0)]
    return [(joint_from, 1.0 - t), (joint_to, t)]


def inverse_bind(position):
    """Inverse of a pure translation, column-major."""
    return (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -position[0], -position[1], -position[2], 1)


# --- tests/data/arm.glb ------------------------------------------------------------------

def make_arm(path):
    """A square arm of two 1 m segments standing on (1, 0, 0): joints root -> elbow -> tip
    under an "Armature" node that is not a joint. Deliberately awkward in the ways a loader
    must cope with: the skin lists its joints child-first, weights are not normalised (they
    add up to 2), joints are bytes, and the mesh node has a transform that must be ignored."""
    g = Gltf()
    armature = g.node(name="Armature", translation=[1.0, 0.0, 0.0], children=[1])
    root = g.node(name="root", children=[2])
    elbow = g.node(name="elbow", translation=[0.0, 1.0, 0.0], children=[3])
    tip = g.node(name="tip", translation=[0.0, 1.0, 0.0])
    skin_joints = [tip, elbow, root]  # skin order: tip = 0, elbow = 1, root = 2
    TIP, ELBOW, ROOT_J = 0, 1, 2

    def weights(y):
        if y <= 1.5:
            return blend(y, 0.5, 1.5, ROOT_J, ELBOW)
        return blend(y, 1.5, 2.0, ELBOW, TIP)

    geo = Geometry()
    geo.prism(0.0, 2.0, 0.1, 0.1, weights, sides=4, rings=4, cx=1.0)
    material = g.material("arm", (0.8, 0.35, 0.2))
    g.doc["meshes"].append({"name": "arm", "primitives": [geo.primitive(g, material, U8, FLOAT, weight_scale=2.0)]})
    world = {tip: (1, 2, 0), elbow: (1, 1, 0), root: (1, 0, 0)}
    g.doc["skins"].append({"name": "arm", "joints": skin_joints, "skeleton": root,
                           "inverseBindMatrices": g.accessor([inverse_bind(world[n]) for n in skin_joints], "MAT4")})
    mesh_node = g.node(name="ArmMesh", mesh=0, skin=0, translation=[5.0, 5.0, 5.0])
    g.doc["scenes"][0]["nodes"] = [armature, mesh_node]

    g.animation("bend", [(elbow, "rotation", [0.0, 1.0], [quat(Z, 0), quat(Z, 90)], "LINEAR")])
    g.animation("wave", [
        (root, "rotation", [0.0, 0.5, 1.0, 1.5, 2.0], [quat(Z, a) for a in (0, 30, 0, -30, 0)], "LINEAR"),
        (elbow, "scale", [0.0, 1.0, 2.0], [(1, 1, 1), (1, 1.5, 1), (1, 1, 1)], "LINEAR")])
    g.animation("step", [(tip, "translation", [0.0, 0.5, 1.0], [(0, 1, 0), (0, 1.5, 0), (0, 2, 0)], "STEP")])
    # CUBICSPLINE: (in-tangent, value, out-tangent) per key; engines without splines use the values.
    zero = (0.0, 0.0, 0.0, 0.0)
    g.animation("spline", [(elbow, "rotation", [0.0, 1.0],
                            [zero, quat(Z, 0), zero, zero, quat(Z, 90), zero], "CUBICSPLINE")])
    g.write_glb(path)


# --- sandbox/assets/models/figure.glb ----------------------------------------------------

def make_figure(path):
    """A 1.8 m low-poly figure facing +Z (glTF front), arms hanging down in the rest pose.
    Three materials (three skinned parts sharing one skeleton), u16 joints, u8 weights."""
    g = Gltf()
    # name, parent, model-space position in the rest pose
    layout = [
        ("hips", None, (0.0, 0.95, 0.0)),
        ("spine", "hips", (0.0, 1.15, 0.0)),
        ("head", "spine", (0.0, 1.50, 0.0)),
        ("upperArm.L", "spine", (0.29, 1.42, 0.0)),
        ("lowerArm.L", "upperArm.L", (0.29, 1.12, 0.0)),
        ("hand.L", "lowerArm.L", (0.29, 0.84, 0.0)),
        ("upperArm.R", "spine", (-0.29, 1.42, 0.0)),
        ("lowerArm.R", "upperArm.R", (-0.29, 1.12, 0.0)),
        ("hand.R", "lowerArm.R", (-0.29, 0.84, 0.0)),
        ("upperLeg.L", "hips", (0.11, 0.92, 0.0)),
        ("lowerLeg.L", "upperLeg.L", (0.11, 0.50, 0.0)),
        ("foot.L", "lowerLeg.L", (0.11, 0.08, 0.0)),
        ("upperLeg.R", "hips", (-0.11, 0.92, 0.0)),
        ("lowerLeg.R", "upperLeg.R", (-0.11, 0.50, 0.0)),
        ("foot.R", "lowerLeg.R", (-0.11, 0.08, 0.0)),
    ]
    armature = g.node(name="Armature", children=[])
    index = {name: i for i, (name, _, _) in enumerate(layout)}  # joint index in the skin
    position = {name: p for name, _, p in layout}
    node = {}
    for name, parent, p in layout:
        origin = position[parent] if parent else (0.0, 0.0, 0.0)
        node[name] = g.node(name=name, translation=list(sub(p, origin)))
    for name, parent, _ in layout:
        owner = g.doc["nodes"][node[parent]] if parent else g.doc["nodes"][armature]
        owner.setdefault("children", []).append(node[name])
    J = index

    def rigid(joint):
        return lambda y: [(J[joint], 1.0)]

    def limb(upper, lower, end, bend_y, end_y, soft=0.07):
        """Weights down a limb: `upper`, blending to `lower` around bend_y, then to `end`."""
        def fn(y):
            if y >= bend_y - soft:
                return blend(y, bend_y + soft, bend_y - soft, J[upper], J[lower])
            return blend(y, end_y + soft, end_y, J[lower], J[end])
        return fn

    body, skin, dark, glow = Geometry(), Geometry(), Geometry(), Geometry()
    # Torso: hips below, spine above, blended over the waist.
    body.prism(0.88, 1.46, 0.19, 0.11, lambda y: blend(y, 1.0, 1.2, J["hips"], J["spine"]), sides=4, rings=6)
    # Shoulders.
    for side in ("L", "R"):
        x = position["upperArm." + side][0]
        body.prism(1.36, 1.47, 0.075, 0.075, rigid("upperArm." + side), sides=6, cx=x)
    # Neck and head.
    skin.prism(1.46, 1.52, 0.05, 0.05, rigid("spine"), sides=6)
    skin.prism(1.52, 1.80, 0.12, 0.125, rigid("head"), sides=4)
    glow.prism(1.66, 1.71, 0.085, 0.012, rigid("head"), sides=4, cz=0.13)  # visor: shows the front
    for side in ("L", "R"):
        arm_x = position["upperArm." + side][0]
        leg_x = position["upperLeg." + side][0]
        dark.prism(0.86, 1.38, 0.05, 0.05,
                   limb("upperArm." + side, "lowerArm." + side, "hand." + side, 1.12, 0.84), sides=8, rings=8, cx=arm_x)
        skin.prism(0.72, 0.86, 0.045, 0.06, rigid("hand." + side), sides=4, cx=arm_x)
        dark.prism(0.10, 0.92, 0.075, 0.075,
                   limb("upperLeg." + side, "lowerLeg." + side, "foot." + side, 0.50, 0.08), sides=8, rings=12, cx=leg_x)
        dark.prism(0.0, 0.10, 0.08, 0.14, rigid("foot." + side), sides=4, cx=leg_x, cz=0.05)

    parts = [(body, g.material("suit", (0.10, 0.32, 0.62), roughness=0.55)),
             (skin, g.material("skin", (0.85, 0.60, 0.42), roughness=0.8)),
             (dark, g.material("limbs", (0.05, 0.06, 0.09), roughness=0.6)),
             (glow, g.material("visor", (0.02, 0.02, 0.02), emissive=(0.3, 1.0, 0.9)))]
    g.doc["meshes"].append({"name": "figure",
                            "primitives": [geo.primitive(g, mat, U16, U8) for geo, mat in parts]})
    g.doc["skins"].append({"name": "figure", "joints": [node[name] for name, _, _ in layout], "skeleton": node["hips"],
                           "inverseBindMatrices": g.accessor([inverse_bind(p) for _, _, p in layout], "MAT4")})
    mesh_node = g.node(name="Figure", mesh=0, skin=0)
    g.doc["scenes"][0]["nodes"] = [armature, mesh_node]

    def keys(duration, count, fn):
        """(times, values) of fn(phase) sampled at count + 1 keys; phase runs 0..1."""
        times = [duration * i / count for i in range(count + 1)]
        return times, [fn(i / count) for i in range(count + 1)]

    def rot(joint, duration, count, fn):
        times, values = keys(duration, count, fn)
        return (node[joint], "rotation", times, values, "LINEAR")

    def mul(a, b):
        """Quaternion product a * b (x, y, z, w): b applies first."""
        ax, ay, az, aw = a
        bx, by, bz, bw = b
        return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
                aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)

    wave = lambda p: math.sin(math.tau * p)
    hips = position["hips"]

    # idle: breathing and a slow look around, 4 s loop. Arms rest slightly away from the body.
    g.animation("idle", [
        rot("spine", 4.0, 8, lambda p: quat(X, 1.5 * wave(p))),
        rot("head", 4.0, 8, lambda p: mul(quat(Y, 14 * wave(p)), quat(X, -2 * wave(2 * p)))),
        rot("upperArm.L", 4.0, 8, lambda p: quat(Z, 7 + 1.5 * wave(p))),
        rot("upperArm.R", 4.0, 8, lambda p: quat(Z, -7 - 1.5 * wave(p))),
        rot("lowerArm.L", 4.0, 8, lambda p: quat(X, -8 - 2 * wave(p))),
        rot("lowerArm.R", 4.0, 8, lambda p: quat(X, -8 - 2 * wave(p))),
        (node["hips"], "translation", *keys(4.0, 8, lambda p: (hips[0], hips[1] - 0.006 + 0.006 * wave(2 * p), hips[2])),
         "LINEAR"),
    ])

    # walk: a 1 s stride in place. Legs swing around X (the figure faces +Z: a positive
    # angle moves a hanging limb backwards), knees only ever bend backwards, arms counter-swing.
    def knee(p):
        return quat(X, 8 + 46 * max(0.0, math.sin(math.tau * p + 0.9)))

    g.animation("walk", [
        rot("upperLeg.L", 1.0, 16, lambda p: quat(X, -30 * wave(p))),
        rot("upperLeg.R", 1.0, 16, lambda p: quat(X, 30 * wave(p))),
        rot("lowerLeg.L", 1.0, 16, lambda p: knee(p + 0.5)),
        rot("lowerLeg.R", 1.0, 16, knee),
        rot("upperArm.L", 1.0, 16, lambda p: mul(quat(Z, 5), quat(X, 28 * wave(p)))),
        rot("upperArm.R", 1.0, 16, lambda p: mul(quat(Z, -5), quat(X, -28 * wave(p)))),
        rot("lowerArm.L", 1.0, 16, lambda p: quat(X, -22 - 12 * wave(p))),
        rot("lowerArm.R", 1.0, 16, lambda p: quat(X, -22 + 12 * wave(p))),
        rot("spine", 1.0, 16, lambda p: mul(quat(X, 4), quat(Y, -6 * wave(p)))),
        rot("head", 1.0, 16, lambda p: quat(Y, 4 * wave(p))),
        (node["hips"], "translation", *keys(1.0, 16, lambda p: (hips[0], hips[1] - 0.02 + 0.015 * math.cos(2 * math.tau * p),
                                                                 hips[2])), "LINEAR"),
    ])

    # wave: the right arm (on -X) goes up and the forearm waves, 1.6 s loop.
    g.animation("wave", [
        rot("upperArm.R", 1.6, 8, lambda p: quat(Z, -148 + 6 * wave(2 * p))),
        rot("lowerArm.R", 1.6, 8, lambda p: quat(Z, -22 + 30 * wave(2 * p))),
        rot("hand.R", 1.6, 8, lambda p: quat(Z, 12 * wave(2 * p))),
        rot("upperArm.L", 1.6, 8, lambda p: quat(Z, 8)),
        rot("spine", 1.6, 8, lambda p: quat(Z, 3 + 1.5 * wave(2 * p))),
        rot("head", 1.6, 8, lambda p: mul(quat(Z, -6), quat(Y, -10))),
    ])
    g.write_glb(path)


if __name__ == "__main__":
    make_arm(os.path.join(ROOT, "tests", "data", "arm.glb"))
    make_figure(os.path.join(ROOT, "sandbox", "assets", "models", "figure.glb"))
