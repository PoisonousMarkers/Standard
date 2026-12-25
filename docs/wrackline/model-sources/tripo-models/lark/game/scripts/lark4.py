"""Step 4: one sheet, pictures, joints, game file.   python lark4.py SIZE OUT"""
import sys, inspect
sys.path[:0] = ["/root/work/lark"]
from parts import *
import gk
SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 1024
OUT = sys.argv[2] if len(sys.argv) > 2 else "/root/work/glb/lark_game.glb"
bpy.ops.wm.open_mainfile(filepath="/root/work/lark/lark_low.blend")
with D.libraries.load("/root/work/lark/lark_hi.blend") as (a, b):
    b.objects = [n for n in a.objects if n.startswith(("col_", "nrm_"))]
for o in b.objects: C.scene.collection.objects.link(o)
# ------------------------------------------------------------- Tripo's colours to the house colours
def gain(dst, src): return tuple(x / y for x, y in zip(lin(dst), lin(src)))
for m in D.materials:
    if not m.name.startswith("T_") or "col" not in m: continue
    nt = m.node_tree; N, L = nt.nodes.new, nt.links.new
    src = nt.nodes[m["col"]].outputs[2]
    bw = N("ShaderNodeRGBToBW"); L(src, bw.inputs[0])
    r = N("ShaderNodeMapRange"); r.inputs[1].default_value, r.inputs[2].default_value = .10, .30; L(bw.outputs[0], r.inputs[0])
    g = N("ShaderNodeMix"); g.data_type = "RGBA"; L(r.outputs[0], g.inputs[0])
    dark = "#424243" if "larkB" in m.name else "#3E3E3D"
    g.inputs[6].default_value, g.inputs[7].default_value = (*gain("#2E3032", dark), 1), (*gain("#B4B3AA", "#C1BFAF"), 1)
    x = N("ShaderNodeMix"); x.data_type, x.blend_type = "RGBA", "MULTIPLY"; x.inputs[0].default_value = 1
    L(src, x.inputs[6]); L(g.outputs[2], x.inputs[7]); m["col"] = x.name
    # Tripo's roughness is that of a lit photo (0.05 to 0.4, some black struts even metal): narrow it round the house values
    sp, cb, y = N("ShaderNodeSeparateColor"), N("ShaderNodeCombineColor"), N("ShaderNodeMix"); y.data_type = "RGBA"; y.inputs[0].default_value = 1
    L(nt.nodes[m["orm"]].outputs[2], sp.inputs[0])
    for i_, mul, add in ((1, .30, .36 if "larkB" in m.name else .40), (2, .20 if "larkB" in m.name else 0, 0)):
        q_ = N("ShaderNodeMath"); q_.operation = "MULTIPLY_ADD"; q_.inputs[1].default_value, q_.inputs[2].default_value = mul, add
        L(sp.outputs[i_], q_.inputs[0]); L(q_.outputs[0], cb.inputs[i_])
    cb.inputs[0].default_value = 1; L(cb.outputs[0], y.inputs[7]); m["orm"] = y.name
for n in D.materials:
    if n.name.startswith("flat_shellmed"): next(q for q in n.node_tree.nodes if q.type == "BSDF_PRINCIPLED").inputs["Base Color"].default_value = (*lin("#B4B3AA"), 1)
O = D.objects
from scipy.spatial import cKDTree
for o in O:                                   # soft borders round the painted places, and paint layers for all (a missing layer bakes black)
    if o.type == "MESH" and any(m and m.name.startswith("T_") for m in o.data.materials):
        n_ = len(o.data.vertices); L_ = {}
        for a_ in ("fix", "fix2"):
            z_ = np.zeros(n_ * 4, np.float32)
            if a_ in o.data.color_attributes:
                o.data.color_attributes[a_].data.foreach_get("color", z_); o.data.color_attributes.remove(o.data.color_attributes[a_])
            L_[a_] = z_.reshape(-1, 4)
        k_ = L_["fix"][:, 3] > .5
        if k_.any():
            c_ = coords(o); d_, i_ = cKDTree(c_[k_]).query(c_[~k_]); near_ = np.where(k_)[0][i_]
            for z_ in L_.values():
                z_[~k_, :3] = z_[near_, :3]
                z_[~k_, 3] = np.clip(1 - d_ / .005, 0, 1) ** 1.5
        for a_, z_ in L_.items():
            z_[0, 3] = max(z_[0, 3], 1e-5)
            o.data.color_attributes.new(a_, "FLOAT_COLOR", "POINT").data.foreach_set("color", z_.ravel())
PARTS = ["duct", "core", "tail", "gun", "blade", "hub", "motor", "spoke", "skid", "camera", "wing"]
lo = {p: O["low_" + p] for p in PARTS}
import uw
fin = SIZE >= 2000
uw.FINAL = fin
uw.unwrap2(list(lo.values()), SIZE, 3 if not fin else 5, uw.W, dict(max_cost=16, normal_seam_weight=.5, normal_deviation_weight=1.0, max_iterations=1))
# ------------------------------------------------------------- colour from the repaired Tripo mesh, shape and shadow from the clean one
s = inspect.getsource(gk.bake)
for a, b in (("enumerate(pairs)", "enumerate([(l, list(dict.fromkeys(c + n))) for l, c, n in pairs])"), ("for lo, _ in pairs:", "for lo, _, _ in pairs:"), ("for _, his in pairs", "for his in [c + n for _, c, n in pairs]"),
             ("        for lo, his in pairs:\n            bpy", "        for lo, hc, hn in pairs:\n            his = hc if what in ('col', 'orm') else hn\n            for z in hc + hn: z.hide_render = z not in his\n            bpy")):
    assert s.count(a) == 1, a
    s = s.replace(a, b)
assert s.count('cage_extrusion=rc(lo), max_ray_distance=rc(lo) * 4') == 1
s = s.replace('cage_extrusion=rc(lo), max_ray_distance=rc(lo) * 4', 'cage_extrusion=lo.get("reach", reach), max_ray_distance=lo.get("reach", reach) * 5')
# three more pictures: the clean shape's own colour and roughness, and where it is shell
s = s.replace('    def source(m, what):\n        nt, out, b, e = back[m]\n', '''    def source(m, what):
        nt, out, b, e = back[m]
        if what == "pos":
            q = nt.nodes.new("ShaderNodeNewGeometry"); a_ = nt.nodes.new("ShaderNodeVectorMath"); a_.inputs[1].default_value = (2, 2, 2); nt.links.new(q.outputs["Position"], a_.inputs[0]); return a_.outputs[0]
        if what == "mask":
            q = nt.nodes.new("ShaderNodeRGB"); q.outputs[0].default_value = (1, 1, 1, 1) if m.name.startswith("worn_shell") else (0, 0, 0, 1)
            return q.outputs[0]
        what = what[:3]
''')
s = s.replace('    nrm = one("NORMAL"', '    global MORE\n    MORE = {k: one("EMIT", k, samples[0], size) for k in ("colN", "ormN", "mask", "pos")}\n    nrm = one("NORMAL"')
assert "MORE" in s and '"mask"' in s
ns = dict(gk.__dict__); exec(s, ns)
two = {"duct", "core", "tail"}
fin = SIZE >= 2000
pics = ns["bake"]([(lo[p], [O["col_" + p]], [O[("nrm_" if p in two else "col_") + p]]) for p in PARTS], SIZE * 2, reach=.0032, ao=.045, samples=(1, 48, 1) if fin else (1, 16, 1))
# Tripo's paint on the shell, everything else from the clean parts, so seams, screws and frames have straight edges
M_ = ns["MORE"]; dec = lambda a: a.astype(np.float32) / 255
cn = M_["colN"]; cn = np.where(cn <= .0031308, cn * 12.92, 1.055 * np.maximum(cn, 1e-9) ** (1 / 2.4) - .055)
mk = np.clip(M_["mask"][:, :, :1], 0, 1); A_ = dec(pics["albedo"]); OA = dec(pics["orm"])
np.savez("/root/work/lark/bk.npz", mk=mk, cn=cn, ormN=M_["ormN"], pos=M_["pos"] - 2, **pics)
exec(open("/root/work/lark/paint4.py").read())
# where a ray found nothing (legs inside the runner, slats deeper than the reach) the nearest good pixel goes in
from scipy.ndimage import distance_transform_edt
bad = pics["normal"][:, :, 2] < 100
ij = distance_transform_edt(bad, return_distances=False, return_indices=True)
for k in pics: pics[k] = pics[k][ij[0], ij[1]]
say("empty pixels filled", int(bad.sum()))
# taken at double size: one ray for each pixel leaves steps on slanted seams, the mean of four does not
def half(a, normal=False):
    a = a.astype(np.float32); h = (a[::2, ::2] + a[1::2, ::2] + a[::2, 1::2] + a[1::2, 1::2]) / 4
    if normal:
        v = h / 127.5 - 1; v /= np.maximum(np.linalg.norm(v, axis=2, keepdims=True), 1e-6); h = (v + 1) * 127.5
    return (h + .5).astype(np.uint8)
pics = {k: half(a, k == "normal") for k, a in pics.items()}
for k, a in pics.items(): Image.fromarray(a).save(f"/root/work/lark/lark_{k}.png")
exec(open("/root/work/lark/finish.py").read())
