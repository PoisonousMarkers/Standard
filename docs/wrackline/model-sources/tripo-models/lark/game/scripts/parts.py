"""Shared shapes of the Lark: everything in working metres (Z up, nose -Y, robot's left +X, game height 0 = Z 0.30)."""
import sys
sys.path[:0] = ["/root/work/gk"]
import bpy, bmesh, math, numpy as np
from mathutils import Matrix, Vector
from gk import *
from gk import _new
Z = .30
DX, RIN, RLIP = .292, .1915, .2165          # duct axis, wall, lip
SEAM, FACE_D, FACE_C, FRAME = .062, .0638, .0602, .0641     # seam in the reference, cut faces of duct and core, dark frame of the core
YT, YTC, YTT, ZT = .060, .0588, .0620, .3600   # seam core/tail
YH = .121                                    # the hatch's own seam
HALF = [(0, -.36), (.10, -.352), (.30, -.262), (.47, -.165), (.553, -.03), (.553, .075), (.46, .215), (.27, .262), (.12, .300), (0, .305)]
LV = [(Z - .056, .90, .84), (Z - .042, .97, .945), (Z - .010, 1, 1), (Z + .008, 1, 1), (Z + .044, .965, .94), (Z + .060, .90, .85)]
PLAN = HALF + [(-x, y) for x, y in reversed(HALF) if x > 1e-6]


# ---------------------------------------------------------------- materials
def worn(name, colour, rough=.5, metal=0.0, spread=.12, scale=14, rspread=.10, dust=None, dustamt=0.0):
    """Paint with soft clouds in colour and roughness, so that new parts do not look flat beside Tripo's."""
    name = "worn_" + name
    if name in D.materials:
        return D.materials[name]
    m = D.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    N, L = nt.nodes.new, nt.links.new
    b = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    g = N("ShaderNodeNewGeometry")

    def noise(s, d=4):
        n = N("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value = s, d, .6
        L(g.outputs["Position"], n.inputs["Vector"])
        r = N("ShaderNodeMapRange")
        r.inputs[1].default_value, r.inputs[2].default_value = .32, .68
        L(n.outputs[0], r.inputs[0])
        return r.outputs[0]

    def mix(f, a, c):
        x = N("ShaderNodeMix")
        x.data_type = "RGBA"
        if hasattr(f, "links"):
            L(f, x.inputs[0])
        else:
            x.inputs[0].default_value = f
        for i, v in ((6, a), (7, c)):
            if hasattr(v, "links"):
                L(v, x.inputs[i])
            else:
                x.inputs[i].default_value = (*v, 1)
        return x
    c = np.array(lin(colour))
    n1 = noise(scale)
    col = mix(n1, tuple(c * (1 - spread)), tuple(np.minimum(c * (1 + spread), 1)))
    orm = mix(noise(scale * 2.3), (1, max(0, rough - rspread), metal), (1, min(1, rough + rspread), metal))
    L(col.outputs[2], b.inputs["Base Color"])
    s = N("ShaderNodeSeparateColor")
    L(orm.outputs[2], s.inputs[0])
    L(s.outputs[1], b.inputs["Roughness"])
    L(s.outputs[2], b.inputs["Metallic"])
    m["col"], m["orm"] = col.name, orm.name
    return m


GRAPH = lambda: worn("graphite", "#2E3032", .50, rspread=.05)
DARK = lambda: worn("inner", "#1C1E20", .68, spread=.16)
RIB = lambda: worn("rib", "#3A3C3D", .55, .1, spread=.12)
GLASS = lambda: worn("glass", "#0B0D10", .10, spread=.05, rspread=.03)
SHELL = lambda: worn("shell", "#B9B7AD", .50, spread=.035, scale=30, rspread=.06)
EDGE = lambda: worn("edge", "#8C8A82", .75, spread=.10, scale=60)
STEEL = lambda: worn("steel", "#77797A", .36, .9, spread=.10)
SCREW = lambda: worn("screw", "#3B3D3F", .38, .75, spread=.08)
RUBBER = lambda: worn("rubber", "#1A1B1C", .82, spread=.10)
COPPER = lambda: worn("copper", "#8E5A38", .38, .95, spread=.12)


# ---------------------------------------------------------------- solids
def loft(rings, mat=None, name="loft"):
    bm = bmesh.new()
    R = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(R[0])
    for a, b in zip(R, R[1:]):
        for k in range(n):
            j = (k + 1) % n
            bm.faces.new((a[k], a[j], b[j], b[k]))
    bm.faces.new(R[0][::-1])
    bm.faces.new(R[-1])
    return _new(name, bm, mat)


def cage(grow=0.0, inset=0.0, mat=None):
    rings = []
    for z, sx, sy in LV:
        d = grow - inset
        zz = z + (d if z > Z + .02 else -d if z < Z - .02 else 0)
        P = [Vector((x * sx, y * sy)) for x, y in PLAN]
        if d:
            Q = []
            for i, p in enumerate(P):
                a, b = (p - P[i - 1]).normalized(), (P[(i + 1) % len(P)] - p).normalized()
                n1, n2 = Vector((a.y, -a.x)), Vector((b.y, -b.x))
                m = (n1 + n2).normalized()
                Q.append(p + m * d / max(.3, m.dot(n1)))
            P = Q
        rings.append([(p.x, p.y, zz) for p in P])
    return loft(rings, mat or SHELL(), "cage")


def hatch(mat=None):
    rows = [(-.255, .030, .006), (-.17, .052, .034), (.15, .052, .040), (.245, .036, .012)]
    return loft([[(x * w, y, Z + .046 + (h + .006) * q) for x, q in ((1, 0), (1, .12), (.72, 1), (-.72, 1), (-1, .12), (-1, 0))] for y, w, h in rows], mat or SHELL(), "hatch")


def pod_(rows, axis_z, mat=None, name="pod", x0=0.0):
    """rows (y, half width, half height, chamfer)"""
    R = []
    for y, w, h, c in rows:
        k = c * min(w, h)
        R.append([(x0 + x, y, axis_z + z) for x, z in ((w - k, -h), (w, -h + k), (w, h - k), (w - k, h), (-w + k, h), (-w, h - k), (-w, -h + k), (-w + k, -h))])
    return loft(R, mat or GRAPH(), name)


def belly(mat=None):
    """The pod under the belly. Its nose ends inside the camera's housing."""
    L = .39
    return pod_([(-.155, .049, .0245, .6), (-.140, .052, .026, .6), (-.20 + .85 * L, .052, .026, .6), (.19, .036, .012, .6)], Z - .062, mat, "belly")


def belly_fine():
    """Dense pod: soft edges, intake with six slats, two small optics."""
    o = bevel(belly(), .0022, 4, 20)
    boo(o, box((-.0312, .0240, .20), (.0312, .0960, .2205), DARK()), "DIFFERENCE")
    out = [o]
    f = box((-.0345, .0207, .2105), (.0345, .0993, .2145), GRAPH(), "frame", .0008)
    boo(f, box((-.0305, .0247, .20), (.0305, .0953, .23), DARK()), "DIFFERENCE")
    out.append(f)
    for k in range(7):
        b = box((-.0312, -.0052, -.0008), (.0312, .0052, .0008), RIB(), "slat")
        b.data.transform(Matrix.Translation((0, .0300 + k * .0100, .2152)) @ Matrix.Rotation(math.radians(38), 4, "X"))
        out.append(b)
    for s in (1, -1):
        c = (s * .024, .1240, .2120)
        out.append(lathe([(0, -.002), (.0095, -.002), (.0095, .0008), (.0088, .0014), (.0070, .0014), (.0066, -.0004), (0, -.0004)], c, (0, 0, -1), STEEL(), 48, "optic"))
        out.append(lathe([(0, -.0030), (.0067, -.0030), (.0067, .0002), (.0040, .0010), (0, .0012)], c, (0, 0, -1), GLASS(), 48, "optic"))
    return out


def slot(mat=None):
    """The sensor strip along the leading edge: 18 mm high, 9 mm deep, black glass on its floor."""
    s = box((-1, -.6, Z - .0092), (1, -.18, Z + .0092), mat or GLASS(), "slot")
    return boo(s, cage(inset=.009, mat=mat or GLASS()), "DIFFERENCE")


def plan_y(x, sx, sy, front):
    P = HALF[:5] if front else HALF[5:][::-1]
    return float(np.interp(x / sx, [p[0] for p in P], [p[1] for p in P])) * sy


def section(x, inset=0.0, yclip=(-1, 1)):
    """Outline (y, z) of the shell cut at x, moved inward."""
    P = [Vector((plan_y(x, sx, sy, True), z)) for z, sx, sy in LV] + [Vector((plan_y(x, sx, sy, False), z)) for z, sx, sy in reversed(LV)]
    out = []
    for i, p in enumerate(P):
        a, b = (p - P[i - 1]).normalized(), (P[(i + 1) % len(P)] - p).normalized()
        n1, n2 = Vector((a.y, -a.x)), Vector((b.y, -b.x))
        m = (n1 + n2).normalized()
        out.append(p + m * inset / max(.3, m.dot(n1)))
    s = sum((P[i - 1].x * P[i].y - P[i].x * P[i - 1].y) for i in range(len(P)))
    if s < 0 and False:
        out = out[::-1]
    return [(min(max(p.x, yclip[0]), yclip[1]), p.y) for p in out]


def rect(y0, y1, z0, z1, c=.007):
    return [(y0 + c, z0), (y1 - c, z0), (y1, z0 + c), (y1, z1 - c), (y1 - c, z1), (y0 + c, z1), (y0, z1 - c), (y0, z0 + c)]


# ---------------------------------------------------------------- the insides, the same for the light and the dense version
BAY = dict(A=(-.322, -.166, .2865, .3345), B=(-.150, .044, .2575, .3345), C=(.079, .272, .2575, .3345))
BAYC = dict(A=(-.318, -.166, .2840, .3345), B=(-.150, .034, .2690, .3345), C=(.088, .262, .2760, .3345))


def tube(x0, x1, y, z, r, mat, seg=12, bore=0, inner=None):
    """Closed pipe stub along x. bore: radius of the open end at x1."""
    s = 1 if x1 > x0 else -1
    L = abs(x1 - x0)
    pr = [(0, 0), (r, 0), (r, L), (bore, L), (bore, L - .008), (0, L - .008)] if bore else [(0, 0), (r, 0), (r, L), (0, L)]
    return ends(lathe(pr, (x0, y, z), (s, 0, 0), mat, seg, "tube"), mat, (s, 0, 0))


def ends(o, mat, d):
    """Cut cables show their copper."""
    if mat.name == "worn_rubber":
        o.data.materials.append(COPPER())
        c = max(Vector(v.co).dot(d) for v in o.data.vertices)
        for p in o.data.polygons:
            if all(abs(Vector(o.data.vertices[i].co).dot(d) - c) < 1e-6 for i in p.vertices):
                p.material_index = 1
    return o


def gun_trough(mat=None):
    return prism([(.050, .20), (.1200, .20), (.1200, .262), (.1100, .2790), (.050, .2790)], "y", -.42, -.160, mat or DARK())


def cut_duct_face(o):
    """Cut side of the +X duct piece: light composite lip, dark frame 1.5 mm deep, three bays."""
    boo(o, prism(section(FACE_D, .0040), "x", FACE_D - .05, FACE_D + .0015, DARK()), "DIFFERENCE")
    for k, d in (("A", .034), ("B", .013), ("C", .020)):
        boo(o, prism(rect(*BAY[k]), "x", FACE_D - .05, FACE_D + d, DARK()), "DIFFERENCE")
    return o


def duct_inner_parts():
    """Loose closed bits in the duct's bays."""
    x = FACE_D
    P = [tube(x + .030, x - .009, -.196, .3110, .0125, RIB(), 14, .0095), tube(x + .018, x - .009, .118, .3000, .0125, RIB(), 14, .0095)]
    P += [tube(x + .030, x - .002, -.300, .322, .0052, RUBBER(), 8), tube(x + .030, x + .001, -.283, .300, .0052, RUBBER(), 8)]
    P += [tube(x + .018, x + .001, .235, .280, .0048, RUBBER(), 8), tube(x + .018, x - .003, .250, .296, .0048, RUBBER(), 8)]
    P += [box((x + .002, -.262, .294), (x + .036, -.222, .326), RIB(), "conn", .003), box((x + .004, -.022, .274), (x + .015, .026, .318), RIB(), "conn", .003)]
    P += [box((x + .001, -.115, .268), (x + .014, -.100, .324), RIB(), "rib"), box((x + .001, -.060, .268), (x + .014, -.045, .324), RIB(), "rib")]
    P += [box((x + .003, .165, .262), (x + .022, .180, .330), RIB(), "rib")]
    return P


def core_side(o, s, bays, clip, y_clip_frame):
    """Dark frame that stands 4 mm proud of the cut on side s, with bays."""
    f = prism(section(FACE_C, .0045, y_clip_frame), "x", *sorted((s * (FACE_C - .020), s * FRAME)), DARK(), "frame")
    if clip:
        f = clip(f)
    boo(o, f, "UNION")
    for k in bays:
        boo(o, prism(rect(*BAYC[k]), "x", *sorted((s * (FRAME - .022), s * (FRAME + .05))), DARK()), "DIFFERENCE")
    return o


def core_inner_parts(s):
    a, b = FRAME - .023, FRAME - .012
    P = [tube(s * a, s * b, -.196, .3110, .0160, STEEL(), 12, .0130)]
    P += [tube(s * a, s * (FRAME - .002), -.300, .322, .0052, RUBBER(), 8), tube(s * a, s * (FRAME - .005), -.283, .300, .0052, RUBBER(), 8)]
    P += [box(tuple(np.minimum((s * a, -.262, .280), (s * (b + .004), -.222, .326))), tuple(np.maximum((s * a, -.262, .280), (s * (b + .004), -.222, .326))), RIB(), "conn", .003)]
    P += [box((min(s * a, s * (b + .006)), y, .270), (max(s * a, s * (b + .006)), y + .014, .3335), RIB(), "rib") for y in (-.100, -.040)]
    return P


def tail_inner_parts(s):
    a, b = FRAME - .023, FRAME - .012
    return [tube(s * a, s * b, .118, .3000, .0160, STEEL(), 12, .0130), tube(s * a, s * (FRAME - .002), .250, .296, .0048, RUBBER(), 8),
            box((min(s * a, s * (b + .006)), .165, .2765), (max(s * a, s * (b + .006)), .179, .3340), RIB(), "rib")]


def cross_parts(side):
    """Between core and tail. side +1: on the tail's front face (looks to -Y), -1: on the core's rear face."""
    y = YTT if side > 0 else YTC
    d = side
    def t(x, z, r, a, b, m, seg=10, bore=0):
        pr = [(0, 0), (r, 0), (r, abs(b - a)), (bore, abs(b - a)), (bore, abs(b - a) - .008), (0, abs(b - a) - .008)] if bore else [(0, 0), (r, 0), (r, abs(b - a)), (0, abs(b - a))]
        return ends(lathe(pr, (x, a, z), (0, 1 if b > a else -1, 0), m, seg, "tube"), m, (0, 1 if b > a else -1, 0))
    if side > 0:
        P = [t(0, .318, .0125, y + .016, y - .009, RIB(), 14, .0095), t(-.030, .305, .0052, y + .016, y - .003, RUBBER(), 8), t(-.030, .322, .0052, y + .016, y + .002, RUBBER(), 8)]
        P += [box((.020, y + .003, .292), (.042, y + .017, .330), RIB(), "conn", .003)]
    else:
        P = [t(0, .318, .0160, y - .018, y - .010, STEEL(), 12, .0130), t(-.030, .305, .0052, y - .018, y - .003, RUBBER(), 8), t(-.030, .322, .0052, y - .018, y - .006, RUBBER(), 8)]
        P += [box((.020, y - .018, .292), (.042, y - .006, .330), RIB(), "conn", .003)]
    return P


# ---------------------------------------------------------------- round parts
LIP = [(.2165, .0540), (.2165, .0615), (.2130, .0655), (.2040, .0655), (.1960, .0585), (.1918, .0430), (.1915, -.0120), (.1848, -.0140), (.1848, -.0470),
       (.1925, -.0510), (.1985, -.0610), (.2085, -.0635), (.2135, -.0605), (.2135, -.0500), (.2165, .0540)]
MOTOR = [(0, .2255), (.0150, .2265), (.0285, .2325), (.0345, .2440), (.0402, .2560), (.0428, .2660), (.0428, .3040), (.0395, .3115), (.0335, .3160), (0, .3160)]


def ring_lathe(seg, mat=None):
    return lathe(LIP, (DX, 0, Z), (0, 0, 1), mat or GRAPH(), seg, "ring")


def screw_obj(p, n, r=.0036, mat=None, h=.0012):
    n = Vector(n).normalized()
    s = lathe([(0, -.002), (r, -.002), (r, h * .6), (r * .82, h), (0, h)], p, n, mat or SCREW(), 20, "screw")
    q = n.to_track_quat("Z", "Y").to_matrix().to_4x4()
    bm = bmesh.new()
    a = [bm.verts.new((r * .46 * math.cos(k * math.pi / 3), r * .46 * math.sin(k * math.pi / 3), h * -.6)) for k in range(6)]
    b = [bm.verts.new((v.co.x, v.co.y, h * 3)) for v in a]
    bm.faces.new(a[::-1]); bm.faces.new(b)
    for k in range(6):
        bm.faces.new((a[k], a[(k + 1) % 6], b[(k + 1) % 6], b[k]))
    bm.transform(Matrix.Translation(p) @ q)
    return boo(s, _new("hex", bm, DARK()), "DIFFERENCE")


# ---------------------------------------------------------------- normals, bevels, cuts common to colour, shape and light version
def bevel(o, width, seg, angle=9):
    m = o.modifiers.new("b", "BEVEL")
    m.width, m.segments, m.limit_method, m.angle_limit, m.use_clamp_overlap = width, seg, "ANGLE", math.radians(angle), True
    m.miter_outer = "MITER_ARC" if seg > 1 else "MITER_SHARP"
    only(o)
    bpy.ops.object.modifier_apply(modifier="b")
    return o


def weighted(o, sharp=32):
    """Flat panels stay flat, the narrow bevels take the bend."""
    bm = bm_of(o)
    bmesh.ops.dissolve_degenerate(bm, dist=2e-5, edges=bm.edges)
    bmesh.ops.triangulate(bm, faces=bm.faces, ngon_method="BEAUTY")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(sharp))
    bm.to_mesh(o.data)
    bm.free()
    m = o.modifiers.new("w", "WEIGHTED_NORMAL")
    m.keep_sharp, m.weight, m.mode = True, 50, "FACE_AREA_WITH_ANGLE"
    only(o)
    bpy.ops.object.modifier_apply(modifier="w")
    return o


def clean_shell(seg, width=.0030):
    a, h = bevel(cage(), width, seg), bevel(hatch(), width * .8, seg)
    return boo(a, h, "UNION")


def grooves(o, deep=.0026, w=.0036):
    """The seams of the reference that do not come apart."""
    def g(b, ins=deep):
        boo(b, cage(inset=ins, mat=DARK()), "DIFFERENCE")
        boo(o, b, "DIFFERENCE")
    for s in (1, -1):
        for t in (1, -1):
            g(box((s * DX - w / 2, *sorted((t * .15, t * .5))[:1], .2), (s * DX + w / 2, sorted((t * .15, t * .5))[1], .4), DARK()))
        g(box((min(s * .50, s * .62), .0200 - w / 2, .2), (max(s * .50, s * .62), .0200 + w / 2, .4), DARK()))
    g(box((-FACE_C - .003, -.17 - w / 2, .31), (FACE_C + .003, -.17 + w / 2, .4), DARK()))
    for y in (-.09,):
        b = box((-.06, y - w / 2, .3602), (.06, y + w / 2, .45), DARK())
        c = hatch(DARK())
        c.data.transform(Matrix.Translation((0, 0, -deep)) @ Matrix.Diagonal((.95, 1.0, 1.0, 1)))
        boo(b, c, "DIFFERENCE")
        boo(o, b, "DIFFERENCE")
    return o


def cut_duct(S, name, seg):
    o = dup(S, name)
    boo(o, box((FACE_D, -1, .15), (1, 1, .6), EDGE()), "INTERSECT")
    boo(o, cyl(.2100, (DX, 0, 0), (DX, 0, 1), GRAPH(), seg), "DIFFERENCE")
    boo(o, gun_trough(), "DIFFERENCE")
    return cut_duct_face(o)


def cut_middle(S, core, tail, pod_ob=None):
    """The strip between the ducts, cut along the seams at y = .06 (shell) and .12 (hatch)."""
    c = dup(S, core)
    boo(c, box((-FACE_C, -1, .15), (FACE_C, 1, .6), EDGE()), "INTERSECT")
    t = dup(c, tail)
    boo(t, box((-1, -1, .1), (1, YTT, 1), EDGE()), "DIFFERENCE")
    boo(t, box((-.0488, -1, ZT - .0015), (.0488, YH + .0014, 1), DARK()), "DIFFERENCE")
    boo(t, box((-.056, 0, .1), (.056, .197, .2675), DARK()), "DIFFERENCE")
    boo(c, box((-1, YTC, .1), (1, 1, ZT + .0006), DARK()), "DIFFERENCE")
    boo(c, box((-1, YH - .0014, .35), (1, 1, 1), EDGE()), "DIFFERENCE")

    def clip_c(f):
        return boo(boo(f, box((-1, -1, .1), (1, -.158, .2775), DARK()), "DIFFERENCE"), slot(), "DIFFERENCE")

    def clip_t(f):
        return boo(f, box((-1, -1, .1), (1, .197, .2725), DARK()), "DIFFERENCE")
    for s in (1, -1):
        core_side(c, s, "AB", clip_c, (-1, YTC - .0045))
        core_side(t, s, "C", clip_t, (YTT + .0045, 1))
    pk = [(-.046, .2745), (.046, .2745), (.050, .2785), (.050, .3300), (.046, .334), (-.046, .334), (-.050, .3300), (-.050, .2785)]
    boo(c, prism(pk, "y", YTC - .018, 1.0, DARK()), "DIFFERENCE")
    boo(t, prism(pk, "y", -1.0, YTT + .016, DARK()), "DIFFERENCE")
    if pod_ob:
        boo(c, pod_ob, "UNION")
    return c, t


WING = [(-.026, .300), (.070, .300), (.128, .390), (.072, .390)]


def winglet(seg, mat=None):
    o = prism(WING, "x", .5435, .5515, mat or GRAPH(), "wing")
    # thinner towards the tip, leaning out a little
    bm = bm_of(o)
    for v in bm.verts:
        k = (v.co.z - .300) / .09
        v.co.x = .5475 + (v.co.x - .5475) * (1 - .45 * k) + .006 * k
    bm.to_mesh(o.data); bm.free()
    return bevel(o, .0022, seg, 30)


AERIAL = [(.158, .384), (.216, .366), (.2345, .444), (.231, .450), (.2075, .450), (.203, .4465)]


def aerial(seg, mat=None):
    return bevel(prism(AERIAL, "x", -.0026, .0026, mat or GRAPH(), "aerial"), .0010, seg, 40)


def intake(slats=True):
    m = Matrix.Translation((0, -.2115, .3712)) @ Matrix.Rotation(math.atan2(.028, .085), 4, "X")
    f = box((-.029, -.0175, -.006), (.029, .0175, .0030), GRAPH() if slats else None, "frame", .0010)
    out = [f]
    if slats:
        boo(f, box((-.0245, -.0130, -.0038), (.0245, .0130, .01), DARK()), "DIFFERENCE")
        for k in range(4):
            b = box((-.0246, -.0033, -.0007), (.0246, .0033, .0007), RIB(), "slat")
            b.data.transform(Matrix.Translation((0, -.0098 + k * .0066, -.0010)) @ Matrix.Rotation(math.radians(35), 4, "X"))
            out.append(b)
    for b in out:
        b.data.transform(m)
    return out


def intake_well():
    b = box((-.0245, -.0130, -.0040), (.0245, .0130, .02), DARK())
    b.data.transform(Matrix.Translation((0, -.2115, .3712)) @ Matrix.Rotation(math.atan2(.028, .085), 4, "X"))
    return b


def latch(mat=None):
    return box((-.020, .089, .385), (.020, .103, .3957), mat or GRAPH(), "latch", .0010)
