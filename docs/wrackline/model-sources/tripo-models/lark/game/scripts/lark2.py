"""Step 2: repairs Tripo's dense shell, cuts it, adds the insides. Saves lark_hi.blend (dense pieces, names hi_*)."""
import sys
sys.path[:0] = ["/root/work/lark"]
from parts import *
bpy.ops.wm.open_mainfile(filepath="/root/work/lark/lark_fit.blend")
for o in list(D.objects):
    if o.name.startswith("ref_"): D.objects.remove(o)
S = D.objects["shell"]
# the rough fit leaves Tripo's shell 7 % too thin: its flat top and bottom go onto those of the reference
c0 = coords(S).astype(np.float64); c0[:, 2] = .244 + (c0[:, 2] - .2493) * (.360 - .244) / (.3578 - .2493)
S.data.vertices.foreach_set("co", c0.astype(np.float32).ravel()); S.data.update()
# --------------------------------------------------------- 1 flat panels flat, bumps and stray paint off
ideal = [cage(), hatch(), belly()]
bvh, _ = bvh_of(ideal)
edges = []
for o in ideal:
    bm = bm_of(o)
    for e in bm.edges:
        if e.calc_face_angle(0) > math.radians(9): edges.append((o.matrix_world @ e.verts[0].co, o.matrix_world @ e.verts[1].co))
    bm.free()
EA = np.array([a[:] for a, b in edges]); EB = np.array([b[:] for a, b in edges])
co = coords(S).astype(np.float64)
raw = picked(S); lum = raw.max(1)
x, y, z = co.T; ax = np.abs(x)
rd = np.hypot(ax - DX, y)
out = rd > .2055
q = np.zeros_like(co); d = np.zeros(len(co))
for i in np.where(out)[0]:
    l, n, f, dist = bvh.find_nearest(co[i]); q[i] = l; d[i] = (Vector(co[i]) - l).dot(n)
say("nearest done")
ed = np.full(len(co), 9.0)
for a, b in zip(EA, EB):
    ab = b - a; t = np.clip(((co - a) @ ab) / (ab @ ab), 0, 1); ed = np.minimum(ed, np.linalg.norm(co - a - t[:, None] * ab, axis=1))
grille = (ax < .034) & (y < -.183) & (y > -.232) & (z > .353)
aerial_ = (ax < .012) & (y > .145) & (z > .36) & (d > .0035)
podz = (ax < .0535) & (y > -.21) & (y < .2) & (z < .2445)
tip = (ax > .512) & (y > -.045) & (y < .150)
slotin = (d < -.0030) & (np.abs(z - Z) < .0135) & (y < -.14)
w = (out & ~aerial_ & ~podz & ~slotin & ((d > -.0045) | tip | grille) & (np.abs(d) < .03)) * 1.0
co2 = co * (1 - w[:, None]) + q * w[:, None]
AE = None
good = out & (lum > .55) & (ed > .006)
med = np.median(raw[good], 0); say("Tripo shell colour", med.round(3), "dark", np.median(raw[(rd < .2155) & (z > .33) & (lum < .4)], 0).round(3), "pod", np.median(raw[(z < .22) & (ax < .04)], 0).round(3))
hexs = "#" + "".join(f"{int(v * 255 + .5):02x}" for v in med)
POD = dup(S, "tripo_pod"); boo(POD, box((-.0535, -.21, .1), (.0535, .2, .2446), GRAPH()), "INTERSECT")
S.data.vertices.foreach_set("co", co2.astype(np.float32).ravel()); S.data.update()
from scipy.spatial import cKDTree
def grown(k, r):
    t = cKDTree(co[k]); return np.isfinite(t.query(co, distance_upper_bound=r)[0])
rim = out & (rd < .2235)
latch_ = (ax < .026) & (y > .083) & (y < .107) & (z > .37)
sl = (np.abs(z - Z) < .0095) & (y < -.15)
k = out & ~podz & ~aerial_ & ~slotin & ((np.abs(z - Z) > .0095) | (y > -.15) | (d > -.003)) & (grown(out & ~podz & (lum < .50), .0022) | (d > .0025) | tip | grille | latch_ | ((ax < .016) & (y > .140) & (y < .262) & (z > .355)) | ((z < .29) & (ax > .150) & (ax < .250) & (y > -.292) & (y < -.232)))
paint(S, lambda *_: k, hexs, .52)
paint(POD, lambda c, n, p: p().max(1) > .36, "#3a3c3e", .5)
fl = box((-1, -.6, Z - .0115), (1, -.17, Z + .0115), GLASS()); boo(fl, cage(inset=.009, mat=GLASS()), "INTERSECT")
# --------------------------------------------------------- 2 fins off, sensor strip
for s in (1, -1):
    c = box(tuple(sorted((s * .50, s * .64)))[:1] + (-.06, .15), tuple(sorted((s * .50, s * .64)))[1:] + (.18, .47), flat_material("shellmed", hexs, .52))
    boo(c, cage(grow=.0002, mat=flat_material("shellmed", hexs, .52)), "DIFFERENCE"); boo(S, c, "DIFFERENCE")
c = box((-.014, .140, .345), (.014, .262, .47), flat_material("shellmed", hexs, .52)); h_ = hatch(flat_material("shellmed", hexs, .52)); h_.data.transform(Matrix.Translation((0, 0, .0003)))
boo(c, h_, "DIFFERENCE"); boo(c, cage(grow=.0002, mat=flat_material("shellmed", hexs, .52)), "DIFFERENCE"); boo(S, c, "DIFFERENCE")
boo(S, fl, "UNION")
boo(S, box((-.0545, -.215, .1), (.0545, .205, .2438), GRAPH()), "DIFFERENCE")
N = clean_shell(4)
C.view_layer.update()
def screws_duct():
    e = []
    for i in range(24):
        a = 2 * math.pi * (i + .5) / 24
        e.append(screw_obj((DX + .2083 * math.cos(a), .2083 * math.sin(a), Z + .0655), (0, 0, 1), .0030))
        if i % 2 == 0: e.append(screw_obj((DX + .2030 * math.cos(a), .2030 * math.sin(a), Z - .0622), (0, 0, -1), .0028))
    for p in ((.080, -.225), (.080, .215), (.150, -.215), (.150, .210)): e.append(screw_obj((*p, .360), (0, 0, 1), .0040))
    for p in ((.080, .215), (.150, .210), (.142, -.226)): e.append(screw_obj((*p, .244), (0, 0, -1), .0040))
    return e
for pre, src in (("col", S), ("nrm", N)):
    boo(src, slot(), "DIFFERENCE"); grooves(src)
    say(pre, "shell", stat(src))
    dk = cut_duct(src, pre + "_duct", 192)
    if pre == "nrm": weighted(dk)
    join([dk, ring_lathe(256)] + duct_inner_parts() + screws_duct(), pre + "_duct")
    c, t = cut_middle(src, pre + "_core", pre + "_tail")
    if pre == "nrm": weighted(c); weighted(t)
    boo(c, intake_well(), "DIFFERENCE")
    if pre == "nrm": weighted(c)
    sc = []
    for s in (1, -1):
        for p in ((s * .031, -.148, .3868), (s * .031, .030, .3895)): sc.append(screw_obj(p, (0, 0, 1), .0032))
    join([c] + belly_fine() + intake() + [latch()] + core_inner_parts(1) + core_inner_parts(-1) + cross_parts(-1) + sc, pre + "_core")
    join([t, aerial(3)] + tail_inner_parts(1) + tail_inner_parts(-1) + cross_parts(1), pre + "_tail")
for p in ("col", "nrm"):
    for n in ("_duct", "_core", "_tail"): say(p + n, stat(D.objects[p + n]))
for o in [S, N, POD] + ideal: D.objects.remove(o)
bpy.ops.wm.save_as_mainfile(filepath="/root/work/lark/lark_hi.blend")
