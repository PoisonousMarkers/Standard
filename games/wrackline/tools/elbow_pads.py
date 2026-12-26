"""Fits the sleeves to the upper arm shells and bends the elbow pads with the sleeves.

    python tools/elbow_pads.py assets/models/stage-03/wracker.glb

As exported each pad hangs on the elbow's joint alone: a stiff disk, whose edges stand off a bent arm like the end of
an empty sleeve. This gives its points the weights the sleeve has at the same place along the arm. Run it again on a new
export; a second time it changes nothing.
"""
import json, struct, sys
import numpy as np

TYPES = {5121: np.uint8, 5123: np.uint16, 5126: np.float32}
WIDE = {"VEC3": 3, "VEC4": 4, "MAT4": 16}
REACH = 0.067  # m along the arm, to either side, over which the sleeve goes from the elbow to the bone


def fit_sleeve(P, J, W, joint, at, side, one):
    """Keep the outer sleeve with its rigid plate when the rifle folds the elbow."""
    arm = joint["arm_" + side]
    elbow = at("elbow_" + side)
    up = at("arm_" + side) - elbow
    up /= np.linalg.norm(up)
    out = np.cross(up, [0, 0, 1 if side == "R" else -1])
    h = (P - elbow) @ up
    x = (P - elbow) @ out
    # The small shell runs from 62 to 149 mm above the elbow. Ease back into
    # the existing folds below it and on the uncovered inside of the arm.
    t = np.clip(np.minimum.reduce([(h - .012) / .040, (.176 - h) / .035, (x + .040) / .040]), 0, 1)
    minimum = t * t * (3 - 2 * t)
    if W.dtype != np.float32:
        minimum = np.rint(minimum * one) / one
    weights = W.astype(float) / one
    changed = 0
    for i in np.where((t > 0) & (np.abs(P[:, 2] - elbow[2]) < .090) & (J == arm).any(axis=1))[0]:
        k = np.argmax(J[i] == arm)
        if weights[i, k] + 1e-6 >= minimum[i]:
            continue
        w = weights[i] * ((1.0 - minimum[i]) / (1.0 - weights[i, k]))
        w[k] = minimum[i]
        if W.dtype != np.float32:
            w = np.floor(w * one)
            w[k] += one - w.sum()
        W[i] = w
        changed += 1
    return changed


def main(path):
    data = bytearray(open(path, "rb").read())
    n = struct.unpack("<I", data[12:16])[0]
    j = json.loads(data[20:20 + n]); body = memoryview(data)[28 + n:]
    def read(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; w = WIDE[a["type"]]
        assert "byteStride" not in v
        return np.frombuffer(body, TYPES[a["componentType"]], a["count"] * w, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, w)
    skin = j["skins"][0]; joint = {j["nodes"][k]["name"]: i for i, k in enumerate(skin["joints"])}
    at = lambda name: np.linalg.inv(read(skin["inverseBindMatrices"])[joint[name]].reshape(4, 4).T)[:3, 3]
    changed = 0
    for mesh in j["meshes"]:
        if mesh["name"] not in ("body_arms", "body_suit"): continue
        for p in mesh["primitives"]:
            P, J, W = (read(p["attributes"][k]) for k in ("POSITION", "JOINTS_0", "WEIGHTS_0"))
            one = 1.0 if W.dtype == np.float32 else np.iinfo(W.dtype).max
            for side in "LR":
                if mesh["name"] == "body_suit":
                    changed += fit_sleeve(P, J, W, joint, at, side, one)
                    continue
                elbow = at("elbow_" + side); way = at("hand_" + side) - elbow; way /= np.linalg.norm(way)
                t = (P - elbow) @ way
                stiff = (W.max(1) >= 0.999 * one) & (J[np.arange(len(P)), W.argmax(1)] == joint["elbow_" + side]) & (P[:, 2] > elbow[2] + 0.0449) & (np.abs(t) < 0.08)
                for i in np.where(stiff & (np.abs(t) > 0.004))[0]:
                    share = round(min(abs(float(t[i])) / REACH, 1.0) * one) / one
                    J[i] = [joint["elbow_" + side], joint["fore_" + side if t[i] > 0 else "arm_" + side], 0, 0]
                    W[i] = [one - share * one, share * one, 0, 0]
                    changed += 1
    open(path, "wb").write(data)
    print(f"{changed} points")


if __name__ == "__main__":
    main(sys.argv[1])
