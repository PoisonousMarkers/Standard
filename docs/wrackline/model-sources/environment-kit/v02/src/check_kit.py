"""Measure the exported files. Reads the GLBs and pictures themselves, not the build script.

  python check_kit.py OUT_DIR        (needs NumPy and Pillow). Exits 1 if anything fails.
"""
from pathlib import Path
import json, struct, sys
import numpy as np
from PIL import Image

OUT = Path(sys.argv[1])
MODELS, TEXTURES = OUT / "assets/models/env", OUT / "assets/textures/env"
SIZES = {"env_block_high_4": (4, 2.5, 0.8), "env_block_high_4b": (4, 2.5, 0.8)}   # x, y up, z
LEFT_END = set(SIZES)
failed = []
find = lambda f: TEXTURES / f if (TEXTURES / f).is_file() else OUT.parent / "assets/textures/env" / f   # unchanged pictures stay in version 1


def check(name, what, ok):
    if not ok:
        failed.append(f"{name}: {what}")


def read(path):
    data = path.read_bytes()
    magic, version, size, n = struct.unpack_from("<4sIII", data)
    assert magic == b"glTF" and version == 2 and size == len(data), path
    g, blob = json.loads(data[20:20 + n]), data[28 + n:]

    def array(i):
        a = g["accessors"][i]
        view = g["bufferViews"][a["bufferView"]]
        kind = {5126: "<f4", 5123: "<u2", 5125: "<u4"}[a["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3}[a["type"]]
        at = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(blob, kind, a["count"] * width, at).reshape(-1, width)
    return g, array


for name, size in SIZES.items():
    path = MODELS / f"{name}.glb"
    g, array = read(path)
    check(name, "has bones, clips or packed pictures", not g.get("skins") and not g.get("animations")
          and all("uri" in i and "bufferView" not in i for i in g["images"]))
    for image in g["images"]:
        check(name, f"link {image['uri']}", (path.parent / image["uri"]).resolve().is_file())
    corners, uv, boxes = [], [], 0
    for node in g["nodes"]:
        prims = g["meshes"][node["mesh"]]["primitives"]
        if node["name"] == name:
            check(name, "moved or scaled", not {"matrix", "translation", "rotation", "scale"} & set(node))
            for p in prims:
                index = array(p["indices"]).ravel()
                corners.append(array(p["attributes"]["POSITION"])[index].reshape(-1, 3, 3))
                uv.append(array(p["attributes"]["TEXCOORD_0"])[index].reshape(-1, 3, 2))
                normals = array(p["attributes"]["NORMAL"])[index].reshape(-1, 3, 3)
                t = corners[-1]
                out = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
                check(name, "flipped faces", (np.einsum("ij,ij->i", out, normals.mean(1)) > 0).all())
            materials = len(prims)
        else:
            boxes += 1
            check(name, f"box name {node['name']}", node["name"] == f"col_{name}_{boxes}")
            v = np.vstack([array(p["attributes"]["POSITION"]) for p in prims]) + node.get("translation", [0, 0, 0])
            low, high = v.min(0), v.max(0)
    t = np.vstack(corners)
    v = t.reshape(-1, 3)
    span = np.ptp(v, axis=0)
    area = np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1) / 2
    start = np.array([0 if name in LEFT_END else -size[0] / 2, 0, -size[2] / 2])
    check(name, f"size {span}", np.allclose(span, size, atol=1e-4))
    check(name, f"origin {v.min(0)}", np.allclose(v.min(0), start, atol=1e-4))
    check(name, "box differs from the model", boxes == 1 and np.allclose(low, v.min(0), atol=1e-4) and np.allclose(high, v.max(0), atol=1e-4))
    check(name, "triangle count", 500 <= len(t) <= 5000)
    check(name, "empty triangles", (area > 1e-10).all())
    # The top: every upward triangle at full height, and nothing above it.
    up = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])[:, 1] / 2
    top = up[(np.abs(t[:, :, 1] - size[1]) < 1e-4).all(1)].sum()
    whole = (size[0] - 0.024) * (size[2] - 0.024)
    check(name, f"level top {top:.3f} of {whole:.3f} m2", abs(top - whole) < 0.002)
    print(f"{name:17} {span[0]:.3f} x {span[2]:.3f} x {span[1]:.3f} m   {len(t):5} triangles   {materials} materials   "
          f"{boxes} box   level top {top:.2f} m2   {path.stat().st_size // 1024} KB")

print()
stats = {}
for name in ("flats_sand_ribbed", "flats_silt_smooth", "flats_silt_deep"):
    a = np.asarray(Image.open(find(f"{name}_albedo.png"))).astype(float)
    n = np.asarray(Image.open(find(f"{name}_normal.png"))).astype(float)
    check(name, f"format {a.shape} {n.shape}", a.shape == n.shape == (1024, 1024, 4))
    # Edges meet if the step across the seam is no bigger than the steps inside.
    for label, p in (("albedo", a), ("normal", n)):
        for axis in (0, 1):
            inside = np.abs(np.diff(p, axis=axis)).mean()
            seam = np.abs(np.take(p, 0, axis) - np.take(p, -1, axis)).mean()
            check(name, f"{label} seam {seam:.2f} against {inside:.2f}", seam < 1.35 * inside)
    d = n[..., :3] / 127.5 - 1
    check(name, "normals not unit length", abs(np.linalg.norm(d, axis=-1) - 1).max() < 0.02)
    # Green up: where the height rises toward the top of the picture, green must be under half.
    rise = np.roll(a[..., 3], 1, 0) - np.roll(a[..., 3], -1, 0)
    lean = np.corrcoef(rise.ravel(), d[..., 1].ravel())[0, 1]
    right = np.corrcoef((np.roll(a[..., 3], -1, 1) - np.roll(a[..., 3], 1, 1)).ravel(), d[..., 0].ravel())[0, 1]
    check(name, f"normal direction {lean:.2f} {right:.2f}", lean < -0.8 and right < -0.8)
    c = a[..., :3] / 255
    linear = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    mean = linear.mean((0, 1))
    stats[name] = float(mean @ [0.2126, 0.7152, 0.0722])
    srgb = np.where(mean <= 0.0031308, mean * 12.92, 1.055 * mean ** (1 / 2.4) - 0.055)
    # The engine's own wet formula at three strengths, on level ground.
    wet = [np.clip(mean * (1 - 0.55 * w), 0, 1) for w in (0.55, 0.8)]
    show = lambda m: "#" + "".join(f"{round(255 * (1.055 * x ** (1 / 2.4) - 0.055)):02X}" for x in m)
    print(f"{name:18} mean dry {show(mean)}   by the wet formula: 0.55 {show(wet[0])}, 0.8 {show(wet[1])}   "
          f"roughness {n[..., 3].min() / 255:.2f} to {n[..., 3].max() / 255:.2f}, mean {n[..., 3].mean() / 255:.2f}")
s, m, d = stats.values()
print(f"brightness steps: sand is {s / m:.2f} x smooth silt, smooth silt is {m / d:.2f} x deep silt")
check("grounds", "order", s > 1.3 * m > 1.3 * 1.4 * d)
print("\nFAILED\n" + "\n".join(failed) if failed else "\nAll checks passed.")
sys.exit(bool(failed))
