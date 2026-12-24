"""Do the people of High Staithe hold up close by?  python folk_look.py [name ...]    (NumPy, SciPy, Pillow and a C compiler)

Plays every clip of assets/models/town/folk_*.glb and looks at it from eight sides, 800 pixels for a whole person. Counts,
for each of them, the views with a hole (the game does not draw the back of a surface, so one looks through it) of more
than 12 pixels, or with bare skin where there should be cloth, and names the worst. `--sheet file.png` also draws them
all from the front and the back, holes in pink.
"""
from pathlib import Path
import ctypes, io, json, struct, subprocess, sys, tempfile
import numpy as np
from PIL import Image
from scipy.ndimage import label
from scipy.spatial.transform import Rotation, Slerp

HERE = Path(__file__).resolve(); MODELS = HERE.parents[2] / "assets/models/town"
BARE = ("head", "neck", "chest", "arm", "fore", "hand")     # what skin may belong to
RASTER = """#include <math.h>
/* t: n triangles of 3 corners (x, y, nearness). Writes i + 1 for a front, -(i + 1) for a back. */
void raster(int n, const float* t, int W, int H, int* id, float* near, int cull) {
    for (int i = 0; i < n; i++) {
        const float *a = t + 9 * i, *b = a + 3, *c = a + 6;
        float A = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        int back = A > 0;
        if (fabsf(A) < 1e-9f || (back && cull)) continue;
        int x0 = fmaxf(0, floorf(fminf(a[0], fminf(b[0], c[0])))), x1 = fminf(W - 1, ceilf(fmaxf(a[0], fmaxf(b[0], c[0]))));
        int y0 = fmaxf(0, floorf(fminf(a[1], fminf(b[1], c[1])))), y1 = fminf(H - 1, ceilf(fmaxf(a[1], fmaxf(b[1], c[1]))));
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                float px = x + .5f, py = y + .5f;
                float u = ((px - a[0]) * (c[1] - a[1]) - (py - a[1]) * (c[0] - a[0])) / A, v = ((b[0] - a[0]) * (py - a[1]) - (b[1] - a[1]) * (px - a[0])) / A;
                float z = (1 - u - v) * a[2] + u * b[2] + v * c[2];
                if (u < 0 || v < 0 || u + v > 1 || z <= near[y * W + x]) continue;
                near[y * W + x] = z;
                id[y * W + x] = back ? -(i + 1) : i + 1;
            }
    }
}
"""


def compiled():
    d = Path(tempfile.mkdtemp()); (d / "raster.c").write_text(RASTER); subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-o", d / "raster.so", d / "raster.c", "-lm"], check=True)
    f = ctypes.CDLL(str(d / "raster.so")).raster; at = lambda t, n: np.ctypeslib.ndpointer(t, n, flags="C"); f.argtypes = [ctypes.c_int, at("f4", 2), ctypes.c_int, ctypes.c_int, at("i4", 2), at("f4", 2), ctypes.c_int]; f.restype = None; return f


class Model:
    def __init__(s, path):
        b = path.read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = s.j = json.loads(b[20:20 + n]); data = b[28 + n:]
        def read(i):
            a = j["accessors"][i]; t = {5126: "<f4", 5123: "<u2", 5121: "u1"}[a["componentType"]]; k = dict(SCALAR=1, VEC2=2, VEC3=3, VEC4=4, MAT4=16)[a["type"]]
            return np.frombuffer(data, t, k * a["count"], j["bufferViews"][a["bufferView"]]["byteOffset"]).reshape(-1, k)
        V, T, J, W, m, colour, base, U, N, s.paint = [], [], [], [], [], [], 0, [], [], []
        for p in j["meshes"][0]["primitives"]:
            a = p["attributes"]; V.append(read(a["POSITION"])); T.append(read(p["indices"]).reshape(-1, 3).astype(int) + base); base += len(V[-1]); J.append(read(a["JOINTS_0"])); W.append(read(a["WEIGHTS_0"])); mat = j["materials"][p["material"]]; U.append(read(a["TEXCOORD_0"])); N.append(read(a["NORMAL"])); k = mat["pbrMetallicRoughness"].get("baseColorTexture"); im = j["images"][j["textures"][k["index"]]["source"]] if k else {}
            if "bufferView" in im: q = j["bufferViews"][im["bufferView"]]; im = np.asarray(Image.open(io.BytesIO(data[q["byteOffset"]:q["byteOffset"] + q["byteLength"]])).convert("RGB"))
            s.paint.append((sum(map(len, T[:-1])), im if isinstance(im, np.ndarray) else None))
            m += [mat["name"]] * len(T[-1]); colour.append(np.tile(np.array(mat["pbrMetallicRoughness"].get("baseColorFactor", [.6, .35, .25])[:3]) ** (1 / 2.2) * 255, (len(T[-1]), 1)))
        s.V, s.T, s.J, s.W, s.colour, s.U, s.N = map(np.concatenate, (V, T, J, W, colour, U, N)); s.material = np.array(m); s.joints = [n["name"] for n in j["nodes"]]
        s.bind = read(j["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1); s.up = {c: i for i, n in enumerate(j["nodes"]) for c in n.get("children", [])}
        s.clips = {a["name"]: {(c["target"]["node"], c["target"]["path"]): (read(a["samplers"][c["sampler"]]["input"])[:, 0], read(a["samplers"][c["sampler"]]["output"])) for c in a["channels"]} for a in j["animations"]}
        s.owner = s.J[np.arange(len(s.V)), s.W.argmax(1)]; covered = np.array([not n.startswith(BARE) for n in s.joints]); s.wrong = np.flatnonzero((s.material == "skin") & covered[s.owner[s.T[:, 0]]])

    def pose(s, clip, share):
        at = []
        for i in range(len(s.bind)):
            n, k = s.j["nodes"][i], s.clips[clip]; L = np.eye(4); L[:3, 3] = n["translation"]
            if (i, "translation") in k: t, v = k[i, "translation"]; L[:3, 3] = [np.interp(share * t[-1], t, v[:, q]) for q in range(3)]
            if (i, "rotation") in k: t, v = k[i, "rotation"]; L[:3, :3] = Slerp(t, Rotation.from_quat(v))(share * t[-1]).as_matrix()
            at.append(at[s.up[i]] @ L if i in s.up else L)
        P = np.einsum("vk,vkab,vb->va", s.W, np.array([a @ b for a, b in zip(at, s.bind)])[s.J], np.c_[s.V, np.ones(len(s.V))])[:, :3]; mid = (P.min(0) + P.max(0)) / 2; return P - mid

    def view(s, raster, P, turn, high=800, above=8):
        """The triangle in front at each pixel; negative where that is the back of one."""
        a, e = np.radians([turn, above]); f = np.array([np.sin(a) * np.cos(e), np.sin(e), np.cos(a) * np.cos(e)]); r = np.array([np.cos(a), 0, -np.sin(a)]); up = np.cross(f, r); wide = int(high * .62); k = high / (np.ptp(P[:, 1]) * 1.08)
        t = np.stack([P @ r * k + wide / 2, high / 2 - P @ up * k, P @ f], 1)[s.T].reshape(-1, 9).astype("f4"); ids, near = np.zeros((high, wide), "i4"), np.full((high, wide), -99, "f4")
        raster(len(t), t, wide, high, ids, near, 1); near += .0012; raster(len(t), t, wide, high, ids, near, 0); s.flat = t; return ids, f * .7 + up * .5 - r * .5     # cloth with an inside of its own is no hole

    def picture(s, raster, P, turn, high=760):
        ids, light = s.view(raster, P, turn, high * 2); c = P[s.T]; n = np.cross(c[:, 1] - c[:, 0], c[:, 2] - c[:, 0]); n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12; img = np.full((*ids.shape, 3), 60, float); y, x = np.nonzero(ids > 0); i = ids[y, x] - 1
        A, B, C = (s.flat[i][:, k:k + 2] for k in (0, 3, 6)); p = np.c_[x + .5, y + .5]; cr = lambda a, b: a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]; area = cr(B - A, C - A); u, v = cr(p - A, C - A) / area, cr(B - A, p - A) / area; w = np.c_[1 - u - v, u, v]
        uv = np.einsum("nk,nkc->nc", w, s.U[s.T[i]]); soft = np.zeros_like(s.V); np.add.at(soft, s.T.reshape(-1), np.repeat(n, 3, 0)); _, same = np.unique(np.round(np.c_[s.V, s.N * 2], 3), axis=0, return_inverse=True); same = same.reshape(-1); total = np.zeros((same.max() + 1, 3)); np.add.at(total, same, soft); soft = total[same]; m = np.einsum("nk,nkc->nc", w, soft[s.T[i]]); m /= np.linalg.norm(m, axis=1, keepdims=True) + 1e-12; col = s.colour[i].astype(float)
        for (a, im), b in zip(s.paint, [q[0] for q in s.paint[1:]] + [len(s.T)]):
            k = (i >= a) & (i < b)
            if im is not None: h, q = im.shape[:2]; col[k] = im[(uv[k, 1] % 1 * h).astype(int) % h, (uv[k, 0] % 1 * q).astype(int) % q]
        img[y, x] = np.clip(col * (.40 + .75 * np.clip(m @ light, 0, 1))[:, None], 0, 255); img[ids < 0] = (255, 0, 255); return img.reshape(high, 2, -1, 2, 3).mean((1, 3)).astype("u1")


def main():
    args = sys.argv[1:]; sheet = args.pop(args.index("--sheet") + 1) if "--sheet" in args else None; names = [a for a in args if a != "--sheet"] or sorted(p.stem[5:] for p in MODELS.glob("folk_*.glb")); raster = compiled(); drawn = []; bad = 0
    for name in names:
        m = Model(MODELS / f"folk_{name}.glb"); found = []
        for clip in m.clips:
            for share in np.linspace(0, 1, 10, endpoint=False):
                P = m.pose(clip, share)
                for turn in range(0, 360, 45):
                    ids, _ = m.view(raster, P, turn); holes, n = label(ids < 0); size = np.bincount(holes.ravel())[1:]; skin = int(np.isin(ids - 1, m.wrong).sum()); where = f"{clip} at {share:.1f} from {turn}"
                    if n and size.max() > 12: t = -ids[holes == size.argmax() + 1][0] - 1; found.append((int(size.max()), f"hole in {m.material[t]} at {m.joints[m.owner[m.T[t, 0]]]}, {where}"))
                    if skin > 3: found.append((skin, f"bare skin, {where}"))
        found.sort(reverse=True); bad += len(found); print(f"{name:10s} {len(found):3d} of {len(m.clips) * 80}", *(f"\n    {n} pixels: {w}" for n, w in found[:3]))
        if sheet: P = m.pose(next(iter(m.clips)), .35); drawn.append(np.hstack([m.picture(raster, P, t) for t in (20, 200)]))
    if sheet: drawn += [np.zeros_like(drawn[0])] * (-len(drawn) % 3); Image.fromarray(np.vstack([np.hstack(drawn[i:i + 3]) for i in range(0, len(drawn), 3)])).save(sheet)
    return bad


if __name__ == "__main__": main()
