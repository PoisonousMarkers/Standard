"""Step 3: dense small parts (gun, fan, motor, spoke, skid, camera, lamp) and every light part. Saves lark_low.blend"""
import sys
sys.path[:0] = ["/root/work/lark"]
from parts import *
from gunfit import place_gun
bpy.ops.wm.open_mainfile(filepath="/root/work/lark/lark_fit.blend")
for o in list(D.objects):
    if o.name not in ("rotor", "stator", "guns", "skid"): D.objects.remove(o)
hexd = "#34373a"
AX = Matrix.Translation((DX, 0, 0))
# ================================================================= twin gun: one half, mirrored in the file
g = place_gun(D.objects["guns"])
paint(g, lambda c, n, p: (np.abs(c[:, 0]) < .058) & (p().max(1) > .42), hexd, .5)              # pale smears where the crossbar meets the pods
paint(g, lambda c, n, p: (np.abs(c[:, 0]) > .0612) & (np.abs(c[:, 0]) < .080) & (c[:, 1] < -.330) & (c[:, 1] > -.3735) & (p().max(1) < .55), "#C1BFAF", .4)
half = dup(g, "col_gun"); boo(half, box((0, -1, 0), (1, 1, 1), GRAPH()), "INTERSECT")
boo(half, cyl(.0098, (.09, -.60, .245), (.09, -.535, .245), DARK(), 48), "DIFFERENCE")
D.objects.remove(g)
def octo(y, w0, w1, h, k, zc=.245):
    """w0 inner side, w1 outer side, h half height, k chamfer"""
    return [(.09 + x, y, zc + z) for x, z in ((w1 - k, -h), (w1, -h + k), (w1, h - k), (w1 - k, h), (-w0 + k, h), (-w0, h - k), (-w0, -h + k), (-w0 + k, -h))]
P = [loft([octo(y, *a) for y, a in ((-.1705, (.0135, .0150, .0215, .0072)), (-.1900, (.0225, .0222, .0280, .0112)), (-.2060, (.0292, .0232, .0285, .0118)), (-.3400, (.0292, .0232, .0285, .0118)), (-.3620, (.0215, .0208, .0248, .0100)), (-.3775, (.0190, .0185, .0215, .0085)))], GRAPH(), "podlow")]
P[0].data.materials[0] = GRAPH()
P.append(loft([octo(y, *a) for y, a in ((-.372, (.0178, .0180, .0186, .0082)), (-.4425, (.0152, .0152, .0165, .0066)))], GRAPH(), "neck"))
r = [(0, 0), (.0132, 0)]
for k in range(5):
    c = .0165 + k * .0082 * 1.0
b0 = -.4400
prof = [(0, 0), (.0136, 0)]
for yc in (-.4480, -.4640, -.4800, -.4960):
    s = -(yc - b0)
    prof += [(.0132, s - .0042), (.0153, s), (.0132, s + .0042)] if yc != -.4480 else [(.0152, s), (.0132, s + .0042)]
E_ = -(-.5185 - b0); T_ = -(-.585 - b0)
prof += [(.0132, E_ - .001), (.0163, E_), (.0171, E_ + .003), (.0171, T_ - .0025), (.0158, T_), (.0098, T_), (.0098, T_ - .034), (0, T_ - .034)]
P.append(lathe(prof, (.09, b0, .245), (0, -1, 0), GRAPH(), 22, "barrel"))
bar = box((-.02, -.3645, .2362), (.0635, -.1905, .2562), GRAPH(), "bar", .0016)
tab = box((-.02, -.3930, .2387), (.0445, -.3620, .2559), GRAPH(), "tab", .0012)
P += [bar, tab]
for o in (bar, tab): boo(o, box((0, -1, 0), (1, 1, 1), GRAPH()), "INTERSECT")
# the dense gun is drawn new on Tripo's measurements: its holes had smeared and its rings were lumps
def cutx(o, y, z, w, h, depth, x=.1132, k=.0022, mat=None):
    c = bevel(box((x - depth, y - w / 2, z - h / 2), (x + .02, y + w / 2, z + h / 2), mat or DARK()), k, 4, 30); boo(o, c, "DIFFERENCE")
HEAT = worn("heat", "#5B4038", .46, .55, spread=.16, scale=60); GUN_ = worn("gunmetal", "#34373A", .40, .55, spread=.10, scale=40)
ROWS = ((-.1705, (.0135, .0150, .0215, .0072)), (-.1900, (.0225, .0222, .0280, .0112)), (-.2060, (.0292, .0232, .0285, .0118)), (-.3400, (.0292, .0232, .0285, .0118)), (-.3620, (.0215, .0208, .0248, .0100)), (-.3775, (.0190, .0185, .0215, .0085)))
pod = bevel(loft([octo(y, *q_) for y, q_ in ROWS], SHELL(), "pod"), .0016, 4, 12)
def split(o, y, w, d):
    c = box((.03, y - w / 2, .2), (.13, y + w / 2, .29), DARK()); boo(c, loft([octo(yy, .0292 - d, .0232 - d, .0285 - d, .0112) for yy in (y - .02, y + .02)], DARK()), "DIFFERENCE"); boo(o, c, "DIFFERENCE")
split(pod, -.2475, .0024, .0022)
for y in (-.3085, -.2880, -.2675): cutx(pod, y, .2350, .0128, .0092, .0042)
boo(pod, bevel(box((.0950, -.3130, .2712), (.0990, -.2620, .30), DARK()), .0014, 3, 30), "DIFFERENCE")
boo(pod, box((.0800, -.3130, .2722), (.0808, -.2100, .30), DARK()), "DIFFERENCE")
dn = [pod]
for y in (-.3085, -.2880, -.2675): dn.append(cyl(.0030, (.1085, y, .2350), (.1104, y, .2350), STEEL(), 24))
for y, z in ((-.3300, .2520), (-.2100, .2520), (-.2350, .2520), (-.2600, .2520)): dn.append(screw_obj((.1132, y, z), (1, 0, 0), .0026))
for y in (-.2300, -.3280): dn.append(screw_obj((.0900, y, .2735), (0, 0, 1), .0026)); dn.append(screw_obj((.0900, y, .2165), (0, 0, -1), .0026))
nk = bevel(loft([octo(y, *q_) for y, q_ in ((-.372, (.0178, .0180, .0186, .0082)), (-.4425, (.0152, .0152, .0165, .0066)))], GUN_, "neck"), .0010, 3, 12)
for sx in (1, -1):
    c_ = bevel(box((min(sx * .0157, sx * .05), -.4300, -.0062), (max(sx * .0157, sx * .05), -.3870, .0062), GUN_), .0014, 3, 30); c_.data.transform(Matrix.Translation((.09, 0, .245))); boo(nk, c_, "DIFFERENCE")
boo(nk, cyl(.0400, (.09, -.4385, .245), (.09, -.4370, .245), DARK(), 32), "DIFFERENCE") if 0 else None
dn.append(nk)
bp = [(0, 0), (.0136, 0), (.0136, .0050), (.0122, .0060)]
bp += [(.0122, .0630), (.0132, .0640), (.0132, E_ - .001), (.0163, E_), (.0171, E_ + .0012), (.0171, E_ + .0050), (.0165, E_ + .0056), (.0165, E_ + .0066), (.0171, E_ + .0072), (.0171, T_ - .0025), (.0165, T_ - .0008), (.0154, T_), (.0104, T_), (.0098, T_ - .0008), (.0098, T_ - .034), (0, T_ - .034)]
br = lathe(bp, (.09, b0, .245), (0, -1, 0), GUN_, 96, "barrel_d")
for j, y in enumerate((-.5420, -.5640)):
    for k in range(8):
        t = 2 * math.pi * (k + .5) / 8; d_ = Vector((math.cos(t), 0, math.sin(t))); p_ = Vector((.09, y, .245)); boo(br, cyl(.0028, p_ + d_ * .006, p_ + d_ * .03, DARK(), 20), "DIFFERENCE")
dn.append(br)
for yc in (-.4480, -.4640, -.4800, -.4960):
    h_ = -(yc - b0); dn.append(lathe([(.0115, h_ - .0044)] + [(.0124 + .0030 * math.cos(t), h_ + .0044 * math.sin(t)) for t in np.linspace(-1.35, 1.35, 13)] + [(.0115, h_ + .0044), (.0115, h_ - .0044)], (.09, b0, .245), (0, -1, 0), HEAT, 96, "ring"))
bd = box((-.02, -.3645, .2362), (.0635, -.1905, .2562), GRAPH(), "bar_d", .0016)
for y in (-.2475, -.3300): boo(bd, box((-.05, y - .0010, .2549), (.08, y + .0010, .27), DARK()), "DIFFERENCE"); boo(bd, box((-.05, y - .0010, .22), (.08, y + .0010, .2375), DARK()), "DIFFERENCE")
td = box((-.02, -.3930, .2386), (.0445, -.3640, .2560), GRAPH(), "tab_d", .0012)
for o in (bd, td): boo(o, box((0, -1, 0), (1, 1, 1), GRAPH()), "INTERSECT"); dn.append(o)
for y in (-.2200, -.2900): 
    for z_, n_ in ((.2562, 1), (.2362, -1)): dn.append(screw_obj((.0480, y, z_), (0, 0, n_), .0028))
D.objects.remove(half); half = join([weighted(o, 40) if o in (pod, nk) else o for o in dn], "col_gun")
def openx0(o):
    bm = bm_of(o)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(abs(v.co.x) < 1e-5 for v in f.verts)], context="FACES")
    bm.to_mesh(o.data); bm.free()
for o in P[:-2]: weighted(o, 40)
for o in (bar, tab): tidy(o, 30); openx0(o)
low_gun = join(P, "low_gun")

# ================================================================= fan: one blade, turned five times; a new spinner
rot = D.objects["rotor"]
c = coords(rot).astype(np.float64); c[:, 0] -= DX
r = np.hypot(c[:, 0], c[:, 1])
ang = np.arctan2(c[:, 1], c[:, 0])
# exact middle from the five tips
tips = []
for k in range(5):
    a0 = 1.1501 + 2 * np.pi * k / 5
    m = (np.abs((ang - a0 + np.pi) % (2 * np.pi) - np.pi) < .4) & (r > .172); tips.append(c[m, :2].mean(0))
A = np.array([[2 * t[0], 2 * t[1], 1] for t in tips]); s_ = np.linalg.lstsq(A, (np.array(tips) ** 2).sum(1), rcond=None)[0]
print("fan middle", s_[:2], "tip mean", np.round(tips, 4).tolist())
c[:, :2] -= s_[:2]; zm = (c[:, 2].max() + c[:, 2].min()) / 2
RT = .1860
best = None
for k in range(5):                                                                              # the blade with the cleanest outline: closest to the mean area
    a0 = 1.1501 + 2 * np.pi * k / 5
    ca, sa = np.cos(-a0), np.sin(-a0)
    q = np.c_[c[:, 0] * ca - c[:, 1] * sa, c[:, 0] * sa + c[:, 1] * ca, c[:, 2] - zm]
    m = (q[:, 0] > .05) & (np.abs(q[:, 1]) < .06)
    print("blade", k, "tip", q[m, 0].max().round(4), "z", q[m, 2].min().round(4), q[m, 2].max().round(4), "chord", np.ptp(q[m & (np.abs(q[:, 0] - .1) < .002), 1]).round(4))
    if best is None or q[m, 0].max() > best[0]: best = (q[m, 0].max(), k, q)
tipr, k, q = best
f = RT / tipr
BZ = .3360
q = np.c_[q[:, 0] * f, q[:, 1] * f, q[:, 2] * 1.35]
rot.data.vertices.foreach_set("co", q.astype(np.float32).ravel()); rot.data.update()
boo(rot, box((.0180, -.045, -.05), (.30, .045, .05), GRAPH()), "INTERSECT")
isl = islands(rot, 100); rot = isl[0]
for o in isl[1:]: D.objects.remove(o)
rot.name = "col_blade"
c = coords(rot)
rings = []
for x in (.0195, .034, .050, .068, .088, .108, .128, .148, .167, .1785, RT - .0004):
    m = np.abs(c[:, 0] - x) < (.0012 if x < .18 else .0016)
    t, z = c[m, 1], c[m, 2]
    lo, hi = t.min(), t.max()
    row = []
    def zz(u, up):
        w = np.abs(t - (lo + (hi - lo) * u)) < max(.0012, (hi - lo) * .05)
        return np.median(z[w][z[w] >= np.median(z[w])]) if up else np.median(z[w][z[w] <= np.median(z[w])])
    ze, zl = z[t < lo + .0012].mean(), z[t > hi - .0012].mean()
    row = [(x, lo, ze), (x, lo + (hi - lo) * .28, zz(.28, False)), (x, lo + (hi - lo) * .72, zz(.72, False)), (x, hi, zl), (x, lo + (hi - lo) * .72, zz(.72, True)), (x, lo + (hi - lo) * .28, zz(.28, True))]
    # Tripo's blade is 9 mm thick, a carbon blade is not: 5 mm at the root, 2.4 at the tip
    want = np.interp(x, [.02, .06, .17, .186], [.0070, .0050, .0026, .0018])
    for a_, b_ in ((1, 5), (2, 4)):
        mid = (row[a_][2] + row[b_][2]) / 2
        row[a_], row[b_] = (*row[a_][:2], mid - want / 2), (*row[b_][:2], mid + want / 2)
    rings.append(row)
    print("blade", x, "chord", round((hi - lo) * 1000, 1), "pitch deg", round(math.degrees(math.atan2(zl - ze, hi - lo)), 1), "thick", round((row[5][2] - row[1][2]) * 1000, 1), round((row[4][2] - row[2][2]) * 1000, 1))
# the dense blade gets the same thin section, so the pictures fit; pale tips draw the disc when it turns
X_ = np.array([r[0][0] for r in rings]); R_ = np.array(rings)                       # station, point, xyz
c = coords(rot).astype(np.float64)
at_ = lambda j, i: np.interp(c[:, 0], X_, R_[:, j, i])
t0, t1 = at_(0, 1), at_(3, 1); u = np.clip((c[:, 1] - t0) / (t1 - t0), 0, 1)
M_ = np.stack([at_(0, 2), (at_(1, 2) + at_(5, 2)) / 2, (at_(2, 2) + at_(4, 2)) / 2, at_(3, 2)])
u_ = np.array([0, .28, .72, 1]); i_ = np.clip(np.searchsorted(u_, u, "right") - 1, 0, 2); f_ = (u - u_[i_]) / (u_[i_ + 1] - u_[i_])
mid = M_[i_, np.arange(len(u))] * (1 - f_) + M_[i_ + 1, np.arange(len(u))] * f_
c[:, 2] = mid + (c[:, 2] - mid) * np.interp(c[:, 0], [.02, .06, .17, .186], [.55, .42, .30, .30])
rot.data.vertices.foreach_set("co", c.astype(np.float32).ravel()); rot.data.update()
# plain carbon with one crisp pale band at the tip, which draws the disc when it turns
bm = bm_of(rot)
for x_ in (RT - .0125, RT - .0045): bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(x_, 0, 0), plane_no=(1, 0, 0))
bm.to_mesh(rot.data); bm.free(); rot.data.materials.clear(); rot.data.materials.append(worn("blade", "#2A2C2E", .42, spread=.10, scale=40)); rot.data.materials.append(worn("bladetip", "#A9A79E", .55, spread=.06, scale=50))
for p_ in rot.data.polygons: p_.material_index = 1 if RT - .0125 < p_.center.x < RT - .0045 else 0
low_blade = weighted(loft(rings, GRAPH(), "low_blade"), 60)
HUB = [(0, .3182), (.0250, .3182), (.0262, .3200), (.0262, .3420), (.0238, .3490), (.0165, .3545), (.0070, .3565), (0, .3568)]
low_hub = weighted(lathe(HUB, (0, 0, 0), (0, 0, 1), GRAPH(), 24, "low_hub"), 45)
hub = [lathe(HUB, (0, 0, 0), (0, 0, 1), GRAPH(), 96, "col_hub")]
for i in range(3):
    a = 2 * math.pi * i / 3
    hub.append(screw_obj((.0118 * math.cos(a), .0118 * math.sin(a), .3553), (.0118 * math.cos(a) * .2 / .0118, .0118 * math.sin(a) * .2 / .0118, 1), .0030))
join(hub, "col_hub")

# ================================================================= stator: motor and one arm, turned five times
st = D.objects["stator"]
c = coords(st).astype(np.float64); c[:, 0] -= DX + .00024
st.data.vertices.foreach_set("co", c.astype(np.float32).ravel()); st.data.update()
sp = dup(st, "col_spoke")
sp.data.transform(Matrix.Rotation(-.2, 4, "Z"))
boo(sp, box((.030, -.020, .2), (.1905, .020, .4), GRAPH()), "INTERSECT")
c = coords(sp)
for x in (.05, .07, .10, .13, .16, .178):
    m = np.abs(c[:, 0] - x) < .001; print("arm", x, c[m].min(0)[1:].round(4), c[m].max(0)[1:].round(4))
boo(st, cyl(.0445, (0, 0, .2), (0, 0, .4), GRAPH(), 64), "INTERSECT"); st.name = "col_motor"
def arm(x, y0, y1, z0, z1, k=.0014): return [(x, y0 + k, z0), (x, y1 - k, z0), (x, y1, z0 + k), (x, y1, z1 - k), (x, y1 - k, z1), (x, y0 + k, z1), (x, y0, z1 - k), (x, y0, z0 + k)]
m1, m2 = (np.abs(c[:, 0] - .06) < .001), (np.abs(c[:, 0] - .17) < .001)
R1, R2 = (np.r_[c[m].min(0)[1], c[m].max(0)[1], c[m].min(0)[2], c[m].max(0)[2]] for m in (m1, m2))
ex_ = lambda x: R1 + (R2 - R1) * (x - .06) / .11
low_spoke = weighted(loft([arm(.034, *ex_(.034)), arm(.1895, *ex_(.1895))], GRAPH(), "low_spoke"), 60)
low_motor = weighted(lathe(MOTOR, (0, 0, 0), (0, 0, 1), GRAPH(), 24, "low_motor"), 45)

# ================================================================= skid, +X side, mounts new
sk = D.objects["skid"]
c = coords(sk).astype(np.float64)
c[:, 1] = np.interp(c[:, 1], [-.30, -.16, -.115, .135, .182, .30], [-.341, -.201, -.156, .1555, .2025, .3205])
sk.data.vertices.foreach_set("co", c.astype(np.float32).ravel()); sk.data.update(); sk.name = "col_skid"
c = coords(sk)
def feet(seg):
    out = []
    for y in (-.1725, .1735):
        out.append(box((.1265, y - .0165, .2350), (.1515, y + .0165, .2475), GRAPH(), "foot", .0022))
        if seg > 1:
            for dy in (-.0115, .0115): out.append(screw_obj((.139, y + dy, .2350), (0, 0, -1), .0028))
    return out
X0, Z0 = .16875, .0511
ends_ = c[(c[:, 2] < .066)]
y0, y1 = float(ends_[:, 1].min()), float(ends_[:, 1].max()); print("runner", y0, y1)
sl0, sl1 = [], []
for y in np.arange(y0, y1, .002):
    m = np.abs(ends_[:, 1] - y) < .001
    if m.any() and np.ptp(ends_[m, 0]) > .021: sl0.append(y)
sl0 = np.array(sl0); a, b = sl0[sl0 < 0], sl0[sl0 > 0]; print("sleeves", a.min(), a.max(), b.min(), b.max())
pr = [(0, y0), (.0082, y0), (.0082, a.min()), (.0128, a.min() + .0005), (.0128, a.max()), (.0079, a.max() + .001), (.0079, b.min() - .001), (.0128, b.min()), (.0128, b.max() - .0005), (.0082, b.max()), (.0082, y1), (0, y1)]
L_ = [lathe([(r, h - y0) for r, h in pr], (X0, y0, Z0), (0, 1, 0), GRAPH(), 12, "runner")]
for lo, hi in ((-1, 0), (0, 1)):
    R = []
    for z in (.052, .2445):
        zq = min(max(z, .076), .240)
        def at(zz): 
            m = (np.abs(c[:, 2] - zz) < .0012) & (c[:, 1] > lo) & (c[:, 1] < hi); return np.r_[c[m].min(0)[:2], c[m].max(0)[:2]]
        q0, q1 = at(.080), at(.236); q = q0 + (q1 - q0) * (z - .080) / .156
        k = .0022
        R.append([(q[0] + k, q[1], z), (q[2] - k, q[1], z), (q[2], q[1] + k, z), (q[2], q[3] - k, z), (q[2] - k, q[3], z), (q[0] + k, q[3], z), (q[0], q[3] - k, z), (q[0], q[1] + k, z)])
    L_.append(loft(R, GRAPH(), "leg"))
L_ += feet(1)
for o in L_: weighted(o, 45)
low_skid = join(L_, "low_skid")
join([sk] + feet(2), "col_skid")

# ================================================================= camera: clean turned parts
CX = Matrix.Translation((0, -.110, 0))
DOME = [(.0540, .1712)] + [(.0540 * math.cos(t), .1425 - .0540 * math.sin(t)) for t in np.linspace(0, math.pi / 2, 8)[:-1]] + [(0, .0885)]
HOUSE = [(0, .2520), (.0690, .2520), (.0795, .2410), (.0818, .2330), (.0818, .2075), (.0785, .2008), (.0600, .1990), (.0600, .1755), (.0582, .1722), (.0540, .1712)]
CAM = HOUSE + DOME[1:]
low_cam = weighted(lathe(CAM, (0, -.110, 0), (0, 0, 1), GRAPH(), 40, "low_camera"), 50)
RING = [(.0605, .2015), (.0782, .2015), (.0790, .1970), (.0735, .1862), (.0632, .1768), (.0592, .1768), (.0605, .2015)]
ring = weighted(lathe(RING, (0, -.110, 0), (0, 0, 1), GRAPH(), 40, "weak_camera_ring"), 55)
hc = [lathe(HOUSE + [(.050, .1712), (.050, .22), (0, .22)], (0, -.110, 0), (0, 0, 1), GRAPH(), 160, "col_camera")]
hc[0].data.materials.append(STEEL()); hc[0].data.materials.append(RUBBER())
for p_ in hc[0].data.polygons:
    z = p_.center.z; rr = math.hypot(p_.center.x, p_.center.y + .11)
    if z < .1760 and rr > .0535: p_.material_index = 1
for i in range(12):
    a = 2 * math.pi * (i + .5) / 12
    hc.append(screw_obj((.0818 * math.cos(a), -.11 + .0818 * math.sin(a), .2200), (math.cos(a), math.sin(a), 0), .0030))
# dome: fine sphere, the lens behind the glass painted by angle from its axis
fine = [(.0540, .1716)] + [(.0540, z) for z in np.linspace(.1700, .1430, 14)] + [(.0540 * math.cos(t), .1425 - .0540 * math.sin(t)) for t in np.linspace(0, math.pi / 2, 90)[:-1]] + [(0, .0885)]
dm = lathe([(0, .1716)] + fine, (0, -.110, 0), (0, 0, 1), None, 256, "dome")
def vmat():
    m = D.materials.new("lens"); m.use_nodes = True; nt = m.node_tree; N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    out = []
    for layer in ("vc", "vo"):
        v = N("ShaderNodeVertexColor"); v.layer_name = layer
        x = N("ShaderNodeMix"); x.data_type = "RGBA"; x.inputs[0].default_value = 1; L(v.outputs[0], x.inputs[7]); out.append(x)
    L(out[0].outputs[2], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = .07
    m["col"], m["orm"] = out[0].name, out[1].name
    return m
dm.data.materials.clear(); dm.data.materials.append(vmat())
c = coords(dm); v = c - np.array([0, -.110, .1425]); v[:, 2] = np.minimum(v[:, 2], 0); v /= np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)
def lens(ax_, R, col, orm):
    ax_ = np.array(ax_, float); ax_ /= np.linalg.norm(ax_)
    th = np.degrees(np.arccos(np.clip(v @ ax_, -1, 1))) / R
    e2 = np.cross(ax_, [1, 0, 0]); e2 /= np.linalg.norm(e2); e1 = np.cross(e2, ax_)
    u, w_ = v @ e1, v @ e2
    def put(k, colour): col[k] = lin(colour)
    put(th < 1.00, "#15171A"); put(th < .97, "#4A4E52"); put(th < .90, "#0C0E10"); put(th < .74, "#23262A"); put(th < .69, "#07080A")
    k = th < .52
    t = (th[k] / .52)[:, None]
    col[k] = np.array(lin("#0E1A2C")) * (1 - t) + np.array(lin("#24183A")) * t                      # coating: blue to violet
    put(th < .20, "#030406")
    g = np.hypot(u / np.sin(np.radians(R)) + .24, w_ / np.sin(np.radians(R)) - .24)
    put(g < .075, "#5F7F96")
col = np.tile(np.array(lin("#0A0C0F")), (len(c), 1)); orm = np.tile([1, .07, 0], (len(c), 1)).astype(float)
lens((0, -.70, -.72), 34, col, orm); lens((.60, -.12, -.79), 13, col, orm)
for n_, a in (("vc", col), ("vo", orm)):
    dm.data.color_attributes.new(n_, "FLOAT_COLOR", "POINT").data.foreach_set("color", np.c_[a, np.ones(len(a))].astype(np.float32).ravel())
join(hc + [dm], "col_camera")

# ================================================================= status lamp in the sensor strip
n = 8; h, w = .0060, .0230
pts = [(w - h + h * math.sin(t), Z + h * math.cos(t)) for t in np.linspace(0, math.pi, n)] + [(-w + h - h * math.sin(t), Z - h * math.cos(t)) for t in np.linspace(0, math.pi, n)]
lamp = weighted(bevel(prism(pts, "y", -.3572, -.3490, GRAPH(), "eye_lamp"), .0012, 1, 50), 60)

# ================================================================= the light shell
N = clean_shell(1); boo(N, slot(), "DIFFERENCE")
d = weighted(boo(cut_duct(N, "low_duct", 64), ring_lathe(64), "UNION"), 50)
join([d] + [weighted(o, 40) for o in duct_inner_parts()], "low_duct")
c_, t_ = cut_middle(N, "low_core", "low_tail"); weighted(c_, 50); weighted(t_, 50)
join([c_] + [weighted(o, 40) for o in [bevel(belly(), .0020, 1, 20)] + intake(False) + [latch()] + core_inner_parts(1) + core_inner_parts(-1) + cross_parts(-1)], "low_core")
join([t_] + [weighted(o, 40) for o in [aerial(1)] + tail_inner_parts(1) + tail_inner_parts(-1) + cross_parts(1)], "low_tail")
D.objects.remove(N)
for n_, r_ in (("gun", .0065), ("skid", .0060), ("spoke", .0045), ("motor", .0045), ("blade", .0030), ("duct", .0018), ("core", .0018), ("tail", .0018)): D.objects["low_" + n_]["reach"] = r_
w_ = weighted(winglet(1), 50); w_.name = w_.data.name = 'low_wing'
w_ = winglet(4); w_.name = 'col_wing'
tot = 0
mult = dict(low_wing=2, low_blade=10, low_hub=2, low_spoke=10, low_motor=2, low_skid=2, low_duct=2, low_gun=2)
for o in sorted(D.objects, key=lambda o: o.name):
    if o.type == "MESH":
        s = stat(o); k = mult.get(o.name, 1)
        if not o.name.startswith("col_"): tot += s["tris"] * k
        print(o.name, "x", k, s)
say("triangles in all", tot)
bpy.ops.wm.save_as_mainfile(filepath="/root/work/lark/lark_low.blend")
