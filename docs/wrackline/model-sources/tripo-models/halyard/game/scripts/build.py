"""Step 2: cuts the straightened gun into its pieces, adds what Tripo lumped together, light version, pictures, game file.
build.py [size] [out.glb]    Work space: 0.80 m gun, front -Y, Z up. x here is the gun's left when positive."""
import sys, os, math
sys.path[:0]=["/root/work/gk","/root/work/halyard"]
import bpy, bmesh, numpy as np
bpy.ops.wm.open_mainfile(filepath="/root/work/halyard/clean.blend")
import gk
from gk import *
SIZE = int(sys.argv[1]) if len(sys.argv) > 1 else 1024
OUT = sys.argv[2] if len(sys.argv) > 2 else "/root/work/glb/halyard_new.glb"
AOS = 64 if SIZE > 1024 else 24
BORE, AXIS = .062, .1389
F = flat_material
inner, dark, steel, gunm, graph, brass = F("inner","#17181A",.72), F("dark","#1C1D1F",.6), F("steel","#85888A",.34,1.0), F("gunmetal","#36393B",.40,.85), F("graphite","#2E3032",.52), F("brass","#A27C3C",.30,1.0)
anod, rubber, shell, shell2, green, glass = F("anodized","#202224",.38,.6), F("rubber","#1B1C1D",.78), F("shell","#B4B3AA",.52), F("shell2","#A9A89F",.56), F("lamp","#46FF9A",.35), F("glass","#0B0F14",.12)
skin, skin2 = shell, graph      # new faces that take Tripo's paint from beside them
FORE, MID = (np.load("/root/work/halyard/sides.npz")[k] for k in ("fore","mid")); FORE[2] = 0 if abs(FORE[2]) < .02 else FORE[2]

# ------------------------------------------------------------------------------------------------ tools
def tidy(n, angle=38):
    """gk.tidy, but it never opens a closed mesh: dissolving tiny edges is tried with smaller and smaller sizes."""
    bm = bm_of(n); stray = [e for e in bm.edges if not e.link_faces]        # single edges that belong to no face
    if stray: bmesh.ops.delete(bm, geom=stray, context="EDGES"); bm.to_mesh(n.data)
    bm.free(); base = stat(n)["open"]
    for dist in (2e-5, 8e-6, 2e-6, 0):
        bm = bm_of(n)
        if dist: bmesh.ops.dissolve_degenerate(bm, dist=dist, edges=bm.edges)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        if dist and sum(not e.is_manifold for e in bm.edges) > base: bm.free(); continue
        break
    for f in bm.faces: f.smooth = True
    thin = {f for f in bm.faces if 2 * f.calc_area() / max(e.calc_length() for e in f.edges) < 4e-5}      # slivers have no say in what is a hard edge
    for e in bm.edges: e.smooth = not (len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(angle)) or any(f in thin for f in e.link_faces)
    bm.to_mesh(n.data); bm.free(); return n
gk.tidy = tidy
def light(ob, tris, name, angle=38):
    """gk.low, tried with slightly different sizes until the result is closed."""
    for k in range(14):
        n = low(ob, int(tris * (1 - .012 * k)), name, angle)
        if stat(n)["open"] == 0: return n
        D.objects.remove(n)
    raise SystemExit("no closed light version of " + name)
def capsule(y0, z0, y1, z1, h, x0=-.1, x1=.1, mat=inner, n=7):
    a = math.atan2(z1 - z0, y1 - y0); r = h / 2; P = []
    for c, (y, z) in ((0, (y1, z1)), (math.pi, (y0, z0))):
        P += [(y + r * math.cos(a + c + t), z + r * math.sin(a + c + t)) for t in np.linspace(-math.pi/2, math.pi/2, n)]
    return prism(P, "x", x0, x1, mat)
def rrect(y0, y1, z0, z1, r, n=3):
    P = []
    for cy, cz, a in ((y1-r, z1-r, 0), (y0+r, z1-r, 90), (y0+r, z0+r, 180), (y1-r, z0+r, 270)):
        P += [(cy + r * math.cos(math.radians(a + 90*k/n)), cz + r * math.sin(math.radians(a + 90*k/n))) for k in range(n+1)]
    return P
def bev(ob, w, seg, angle=30):
    m = ob.modifiers.new("b", "BEVEL"); m.width, m.segments, m.limit_method, m.angle_limit, m.use_clamp_overlap = w, seg, "ANGLE", math.radians(angle), True
    only(ob); bpy.ops.object.modifier_apply(modifier="b"); return ob
def cutall(o, tools):
    for i, t in enumerate(tools):
        boo(o, t, "DIFFERENCE")
        if len(o.data.polygons) < 100: raise SystemExit(f"cut {i} emptied {o.name}")
    return o

def inlay(o):
    """Two spots per side where Tripo's lumps could not be ironed without folds: taken out and closed with the gun's own cross-section."""
    P = coords(o); ray = bvh_of([o])[0]
    for s in (1, -1):
        X = lambda a, b: (min(s*a, s*b), max(s*a, s*b))
        boo(o, prism(rrect(.0215,.0505,.0590,.0790,.002), "x", *X(.0190,.05), skin), "DIFFERENCE"); boo(o, prism(rrect(.0213,.0507,.0588,.0792,.002), "x", *X(.0180,SIDE), skin), "UNION")
        ends = (-.0190, .0290); Z = [.0213,.0255,.0268,.0282,.0297,.0310,.0320,.0330,.0341,.0352,.0364,.0376,.0389,.0402,.0418,.0523]; X2 = []
        for ye, yo in zip(ends, (-.0022, .0022)):
            row = []
            for q in Z:
                h = ray.ray_cast(Vector((s*.2, ye + yo, q)), Vector((-s, 0, 0))); row.append(abs(h[0].x) if h[0] else SIDE)
            row[0] = row[1] = MID[0] + MID[1]*ye; row[-1] = row[-2] = SIDE; X2.append(row)
        boo(o, box((X(.0165,.05)[0], ends[0], .0215), (X(.0165,.05)[1], ends[1], .0521), graph), "DIFFERENCE")
        for lo_, hi_, mm in ((0, 6, skin2), (6, 15, skin)):       # graphite below the gap, shell above
            bm = bmesh.new(); rings = []
            for row, ye, e in zip(X2, ends, (-.0001, .0001)): rings.append([bm.verts.new((s*x, ye + e, z_)) for x, z_ in [(.0155, Z[lo_])] + list(zip(row, Z))[lo_:hi_+1] + [(.0155, Z[hi_])]])
            n_ = len(rings[0]); bm.faces.new(rings[0]); bm.faces.new(rings[1][::-1]); [bm.faces.new((rings[0][i], rings[1][i], rings[1][(i+1)%n_], rings[0][(i+1)%n_])) for i in range(n_)]
            bmesh.ops.triangulate(bm, faces=bm.faces); boo(o, gk._new("loft", bm, mm), "UNION")
        side = lambda y_: FORE[0] + FORE[1] * y_ + FORE[2] * .0230      # the vents of the fore end, closed before clean ones are cut
        for op in ("DIFFERENCE", "UNION"):
            g = 0 if op == "DIFFERENCE" else .0002; ya, yb, za, zb = -.2700 - g, -.1690 + g, .0168 - g, .0292 + g; o_ = .004 if op == "DIFFERENCE" else 0
            boo(o, prism([(s*.0075, ya), (s*(side(ya) + o_), ya), (s*(side(yb) + o_), yb), (s*.0075, yb)], "z", za, zb, skin2), op)
    return o
def seam(y, w, zlo, core, zhi=.14):
    """A clean groove round the shell: a slab without its core. core: right half of the outline that stays."""
    o = box((-.06, y - w/2, zlo), (.06, y + w/2, zhi), inner)
    return boo(o, prism(core + [(-a, b) for a, b in core[::-1]], "y", y - .01, y + .01, inner), "DIFFERENCE")
exec(open("/root/work/halyard/solid.py").read()); SIDE = .0253
for o in list(D.objects):
    if o.type == "MESH": D.objects.remove(o)
def gap(s):
    """Shadow gap between shell and lower, all along the valley."""
    line = [(-.3300,.0378),(-.2750,.0364),(-.1550,.0331),(-.1200,.0320),(.3300,.0320)]; h = .0011
    return prism([(y, z - h) for y, z in line] + [(y, z + h) for y, z in line[::-1]], "x", .0148 if s > 0 else -.06, .06 if s > 0 else -.0148, inner)
VENTS = [(-.1858,.0223),(-.2208,.0225),(-.2541,.0228)]
def body_cuts():
    t = [gap(1), gap(-1), seam(-.1230, .0024, .0328, [(.0215,.0300),(.0215,.0885),(.0135,.1052)]), seam(.1889, .0024, .0328, [(.0215,.0300),(.0215,.0880),(.0172,.0915),(.0163,.0930),(.0163,.2)])]
    t += [seam(.1925, .0020, .0236, [(.0178,.01),(.0178,.2)], .0322), seam(.3299, .0013, -.06, [(.0118,-.0365),(.0118,.0712)])]
    t += [capsule(-.2822,.0601,-.1612,.0643,.0139, n=9)]
    t += [capsule(y-.0066, z+.0008, y+.0066, z-.0008, .0094, n=8) for y, z in VENTS]
    t += [box((-.0262,.1205,-.05),(.0262,.1945,.0142), inner)]
    for s in (1,-1):
        X = lambda a, b: (min(s*a, s*b), max(s*a, s*b))
        t += [prism(rrect(.1915,.2455,.0506,.0654,.0012), "x", *X(.0215,.04), dark), prism(rrect(.0256,.1085,.0644,.0756,.0012), "x", *X(.0236,.04), skin), capsule(.0310,.0700,.1040,.0700,.0030,*X(.0185,.04), inner, 4)]
    return t
def rail(q):
    r = prism([(-.0131,.1150),(.0131,.1150),(.0131,.1217),(.0124,.1224),(-.0124,.1224),(-.0131,.1217)], "y", -.090, .078, graph)
    for k in range(11): boo(r, box((-.05, -.0815 + k*.0148 - .0022, .1206), (.05, -.0815 + k*.0148 + .0022, .13), graph), "DIFFERENCE")
    return r
def body_adds(q):
    """Closed pieces that melt into the body: collar of the barrel seat, inner tube behind the slot and the vents, rail."""
    n = 32 if q else 64
    collar = lathe([(.0160,.0010),(.0160,-.0040),(.0184,-.0040),(.0190,-.0032),(.0190,.0090),(.0184,.0100),(.0184,.0112),(.0190,.0122),(.0190,.0178),(.0178,.0190),(.0168,.0190),(.0160,.0182),(.0160,.0010)], (0,-.3040,BORE), (0,-1,0), gunm, n)
    pan = []
    for s in (1, -1):                                    # grip panels: a rubber plate standing half a millimetre proud
        a, b = sorted((s*.0145, s*.0186)); g_ = F("grippad","#232526",.78); O_ = [(.0478,-.0040),(.0640,-.0890),(.1018,-.0890),(.0826,-.0040)]; p_ = bev(prism(O_, "x", a, b, g_), .0005 if q else .0007, 1 if q else 3, 50)
        if not q:                                        # fine diamond grooves, a plain rim stays
            c0 = np.array([.0750,-.0465]); I_ = [tuple(c0 + (np.array(v) - c0) * (.90, .955)) for v in O_]
            for d_ in ((.75,.661),(-.75,.661)):
                d_ = np.array(d_) / np.hypot(*d_); n_ = np.array([-d_[1], d_[0]]); L_ = []
                for k in range(-26, 27):
                    m_ = c0 + n_ * k * .0024; e = [m_ - d_*.08 - n_*.00055, m_ + d_*.08 - n_*.00055, m_ + d_*.08 + n_*.00055, m_ - d_*.08 + n_*.00055]
                    L_.append(prism([tuple(v) for v in e], "x", *sorted((s*.0181, s*.03)), g_))
                t_ = join(L_, "cuts"); boo(t_, prism(I_, "x", *sorted((s*.0170, s*.04)), g_), "INTERSECT"); boo(p_, t_, "DIFFERENCE")
        pan.append(p_)
    return [collar, rail(q)] + pan
def loose(q):
    """Closed pieces standing free inside the openings."""
    tube = lathe([(0,0),(.0148,0),(.0148,.164),(0,.164)], (0,-.128,BORE), (0,-1,0), F('tube','#45484B',.42,.8), 16 if q else 48)
    return [tube]
MOUTH = None

# ------------------------------------------------------------------------------------------------ the small parts, drawn once each
def mk(fn): return fn
def screw(q):
    n = 14 if q else 40
    p = [(0,-.0015),(.0041,-.0015),(.0041,.0017),(.0035,.0024)] + ([(0,.0024)] if q else [(.0024,.0024),(.0024,.0024)])
    o = lathe(p[:4] + [(0,.0024)], (0,0,0), (1,0,0), anod, n)
    if not q:
        h = lathe([(0,-.0001),(.00225,-.0001),(.00225,.01),(0,.01)], (0,0,0), (1,0,0), dark, 6); boo(o, h, "DIFFERENCE")
        boo(o, lathe([(.0028,.0020),(.0032,.0020),(.0032,.01),(.0028,.01),(.0028,.0020)], (0,0,0), (1,0,0), dark, 40), "DIFFERENCE")
    return o
def slingbolt(q):
    o = lathe([(0,-.002),(.0068,-.002),(.0068,.0012),(.0060,.0020)] + ([(0,.0020)] if q else [(.0040,.0020),(.0034,.0012),(0,.0012)]), (0,0,0), (1,0,0), steel, 14 if q else 64)
    if not q: boo(o, box((.0007,-.0029,-.0005),(.01,.0029,.0005), dark), "DIFFERENCE")
    return o
def pin(q): return lathe([(0,-.002),(.0030,-.002),(.0030,.0010),(.0024,.0016),(0,.0016)], (0,0,0), (1,0,0), steel, 10 if q else 48)
def selector(q):
    w = 1 if q else 4
    d = lathe([(0,-.004),(.0098,-.004),(.0098,.0036),(.0088,.0046)] + ([(0,.0046)] if q else [(.0052,.0046),(.0048,.0040),(0,.0040)]), (0,0,0), (1,0,0), anod, 26 if q else 72)
    a = [(.0040,-.0036),(.0040,.0040),(-.0120,.0058),(-.0225,.0066),(-.0236,.0054),(-.0236,.0024),(-.0225,.0010),(-.0100,-.0024)]
    l = bev(prism(a, "x", .0030, .0082, anod), .0009, w); 
    if not q: boo(l, box((.0076,-.0214,.0030),(.01,-.0140,.0043), F("white","#C9C8C0",.6)), "DIFFERENCE")
    return boo(d, l, "UNION")
def lip(q):
    return bev(prism(rrect(.1914,.2490,.0664,.0700,.0008,1), "x", .0225, .0281, graph), .0008, 1 if q else 4, 50)
def plate(q):
    o = bev(prism(rrect(.1940,.2262,.0532,.0628,.0008,1), "x", .0205, .0243, steel), .0005, 1 if q else 3, 50)
    if not q:
        for k in range(4): boo(o, box((.0238,.2130 + k*.0030,.0520),(.03,.2141 + k*.0030,.0640), dark), "DIFFERENCE")
        boo(o, cyl(.0011, (.0236,.1985,.0580), (.03,.1985,.0580), dark, 32), "DIFFERENCE")
    return o
def latch(q): return bev(prism(rrect(.2292,.2432,.0532,.0628,.0008,1), "x", .0205, .0231, gunm), .0005, 1 if q else 3, 50)
def handle(q):
    """Charging handle: a ribbed block on a stem that rides in the slot. Slides back .0377."""
    w = 1 if q else 4
    P = [(-.0092,.0242),(-.0092,.0322),(-.0080,.0342)]
    for k in range(4): y = -.0052 + k*.0036; P += [(y-.0011,.0342),(y-.0005,.0330),(y+.0009,.0330),(y+.0014,.0342)]
    P += [(.0078,.0342),(.0092,.0326),(.0092,.0242)]
    b = prism([(x, y) for y, x in P], "z", -.0049, .0049, anod); bev(b, .0007, w, 60) if not q else None
    return boo(b, box((.0205,-.0085,-.0011),(.0300,.0085,.0011), steel), "UNION")
def knob(q):
    o = lathe([(0,-.003),(.0102,-.003),(.0102,.0024),(.0094,.0032)] + ([(0,.0032)] if q else [(.0074,.0032),(.0070,.0026),(0,.0026)]), (0,0,0), (1,0,0), anod, 30 if q else 96)
    if not q:
        for k in range(24):
            a = 2*math.pi*k/24; boo(o, cyl(.00062, (.0002,.0104*math.cos(a),.0104*math.sin(a)), (.01,.0104*math.cos(a),.0104*math.sin(a)), dark, 10), "DIFFERENCE")
        boo(o, box((.0021,-.0056,-.0007),(.01,.0056,.0007), dark), "DIFFERENCE")
    return o
def lamp(q):
    o = lathe([(0,-.0015),(.0030,-.0015),(.0030,.0006),(.0025,.0011)] + ([(0,.0013)] if q else [(.0017,.0011),(.0017,.0007),(0,.0007)]), (0,0,0), (1,0,0), dark, 9 if q else 48)
    if not q: boo(o, lathe([(0,.0004),(.0016,.0004),(.0016,.0008),(.0009,.00135),(0,.0015)], (0,0,0), (1,0,0), green, 48), "UNION")
    return o
def round_(q):
    """Back of a cartridge."""
    o = lathe([(0,-.006),(.0037,-.006),(.0037,.0008),(.0031,.0014),(0,.0014)], (0,0,0), (1,0,0), brass, 11 if q else 64)
    if not q: boo(o, lathe([(.0015,.0009),(.0019,.0009),(.0019,.01),(.0015,.01),(.0015,.0009)], (0,0,0), (1,0,0), dark, 48), "DIFFERENCE")
    return o
SIDE = .02528; bs = (.0560,-.1176,-.0112); bl = (.0294,-.0358,-.0012); sg = (.0134,-.0012,.0297)
def on(y, z, plates): c, a, b = min(plates, key=lambda p: p[0] + p[1]*y + p[2]*z); return (c + a*y + b*z, y, z, a, b)
U, L, FR = [(SIDE,0,0), bs], [bl], [(-.0265,-.152,0)]
SCREWS = [on(y, z, U) for y, z in ((.1744,.0782),(.0562,.0472),(-.1098,.0466),(-.1343,.0699),(.2005,.0781),(.3115,.0653))] + [on(-.2963,.0477,[(-.0262,-.150,0)])] + \
         [on(-.1441,.0205,[(.0351,.069,0)]), on(.3123,-.0176,L), on(.2219,.0191,L)]
WIN = [(.1634 + .0028*k/4, -.0287 - .0083*k) for k in range(5)]
# name: (builder, piece it belongs to, places (x, y, z, dx/dy, dx/dz) on the left side, picture density)
PARTS = {
 "screw": (screw, "body", SCREWS, 2.0), "slingbolt": (slingbolt, "body", [on(.3015,.0057,L)], 1.6), "pin": (pin, "body", [on(.2520,.0580,U)], 1.6), "selector": (selector, "body", [(.0212,.0125,.0362,0,0)], 1.5),
 "lip": (lip, "body", [(0,0,0,0,0)], 1.4), "plate": (plate, "body", [(0,0,0,0,0)], 1.7), "latch": (latch, "body", [(0,0,0,0,0)], 1.4),
 "handle": (handle, "bolt", [(0,.0364,.0700,0,0)], 1.6),
 "knob": (knob, "sight", [on(-.0254,.1385,[sg])], 1.5), "sscrew": (screw, "sight", [on(.0585,.1375,[sg]), on(-.0935,.1390,[sg])], 1.8), "lamp": (lamp, "sight", [on(.028,.142,[sg])], 2.2),
 "round": (round_, "magazine", [(.0118,y,z,0,0) for y, z in WIN], 2.2),
}

# ------------------------------------------------------------------------------------------------ pieces: the same cuts on the dense and on the light mesh
def finish(name, o, q):
    n = 24 if q else 64
    if name == "body":
        cutall(o, body_cuts())
        for a in body_adds(q): boo(o, a, "UNION")
    if name == "sight":
        n = 22 if q else 72
        e = lathe([(0,0),(.0140,0),(.0146,.0010),(.0146,.0022),(.0156,.0032),(.0156,.0088),(.0146,.0100),(0,.0100)], (0,.0845,AXIS), (0,1,0), rubber, 26 if q else 72); boo(o, e, "UNION")
        c = .0042; X_, Z_ = .0139, .0128; f = prism([(X_-c,Z_),(X_-c*.3,Z_-c*.3),(X_,Z_-c),(X_,-Z_+c),(X_-c*.3,-Z_+c*.3),(X_-c,-Z_),(-X_+c,-Z_),(-X_+c*.3,-Z_+c*.3),(-X_,-Z_+c),(-X_,Z_-c),(-X_+c*.3,Z_-c*.3),(-X_+c,Z_)], "y", -.1292, -.1216, F("bezel","#26292B",.40,.6))
        f.data.transform(Matrix.Translation((0,0,AXIS))); bev(f, .0007, 1 if q else 3, 50); boo(o, f, "UNION")
        boo(o, lathe([(0,0),(.0118,0),(.0108,.0050),(.0098,.0050),(.0098,.2170),(.0112,.2170),(.0112,.2215),(.0128,.2255),(0,.2255)], (0,-.1300,AXIS), (0,1,0), dark, n), "DIFFERENCE")
        s = box((-.06,.0196,.10),(.06,.0216,.2), inner); boo(s, lathe([(0,0),(.0150,0),(.0150,.04),(0,.04)], (0,0,AXIS), (0,1,0), inner, 8 if q else n), "DIFFERENCE"); boo(o, s, "DIFFERENCE")
        if not q: boo(o, lathe([(.0099,0),(.0112,0),(.0112,.0012),(.0099,.0012),(.0099,0)], (0,-.1262,AXIS), (0,1,0), F("lensring","#1B2C44",.18,.4), n), "UNION")
    if name == "magazine":
        for s in (1,-1):
            a, b = (.0085,.04) if s > 0 else (-.04,-.0085)
            boo(o, capsule(.1634,-.0282,.1662,-.0624,.0112,a,b,dark, 7 if q else 12), "DIFFERENCE")
            if True:
                for z in (-.0731,-.0816,-.0898): boo(o, prism(rrect(.1395,.1778,z-.0013,z+.0013,.0012, 2 if q else 5), "x", *((.0146,.04) if s > 0 else (-.04,-.0146)), F("groove","#3A3B3A",.7)), "DIFFERENCE")
        w = 1 if q else 3
        lipm = bev(prism([(.1215,-.0104),(.1960,-.0122),(.1960,-.0206),(.1215,-.0194)], "x", -.0240, .0240, graph), .0010, w, 50)
        neck = bev(box((-.0245,.1225,-.0195),(.0245,.1925,.0128), graph), .0016, w)
        boo(neck, box((-.0165,.130,.0030),(.0165,.186,.03), inner), "DIFFERENCE"); boo(neck, cyl(.0052,(-.0170,.150,.0056),(.0170,.150,.0056),brass,14 if q else 48), "UNION")
        boo(o, lipm, "UNION"); boo(o, neck, "UNION")
    return o
def barrel(q):
    """Tripo's barrel turned round and laid on the bore, with open ports."""
    n = 26 if q else 96
    o = lathe([(0,0),(.0150,0),(.0157,.0007),(.0157,.0142),(.0150,.0150),(.0132,.0188),(.0119,.0240),(.0114,.0300),(.0114,.0440),(.0152,.0440),(.0163,.0451),(.0163,.1383),(.0152,.1394),(.0094,.1394),(.0083,.1378),(.0083,.0560),(0,.0560)], (0,-.3109,BORE), (0,-1,0), graph, n)
    for k in range(3):
        y = -.3835 - k*.0166
        boo(o, prism([(z, x) for x, z in []] or rrect(y-.0036, y+.0036, BORE-.0056, BORE+.0056, .0009, 1 if q else 4), "x", -.05, .05, dark), "DIFFERENCE")
        P = [(x, yy) for yy, x in rrect(y-.0036, y+.0036, -.0050, .0050, .0009, 1 if q else 4)]
        boo(o, prism(P, "z", BORE, .12, dark), "DIFFERENCE")
    inn = lathe([(0,.050),(.0062,.050),(.0062,.100),(.0052,.1012)] + ([(0,.1012)] if q else [(.0034,.1012),(.0034,.080),(0,.080)]), (0,-.3109,BORE), (0,-1,0), steel, 8 if q else 64)
    boo(o, inn, "UNION")
    return o
BUD = dict(body=4400, sight=620, magazine=400)
hi, lo = {}, {}
for k in ("body","sight","magazine"):
    mk_ = dict(body=body_solid, sight=sight_solid, magazine=magazine_solid)[k]; hi[k] = mk_(False); say(k, stat(hi[k])); l = mk_(True); l.name = k + "_low"; say(k, stat(l)); lo[k] = finish(k, l, True); finish(k, hi[k], False); say(k, "low", stat(lo[k]), "dense", stat(hi[k])["tris"], stat(hi[k])["open"])
lo["barrel"], hi["barrel"] = barrel(True), barrel(False); lo["barrel"].name = "barrel_low"
lo["inside"] = join(loose(True), "inside_low"); hi["inside"] = join(loose(False), "inside")
for k, (fn, owner, at, dens) in PARTS.items():
    lo["p_"+k], hi["p_"+k] = fn(True), fn(False); lo["p_"+k].name = "p_"+k+"_low"; hi["p_"+k].name = "p_"+k
def flat_again(o):
    """Flat areas are closed into one face and cut into good triangles again: no needles left by the cuts."""
    if stat(o)["open"]: return o
    for ang in (.35, .15, .05):
        bm = bm_of(o); bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(ang), use_dissolve_boundaries=False, verts=bm.verts, edges=bm.edges, delimit={"MATERIAL"}); bmesh.ops.triangulate(bm, faces=bm.faces, quad_method="BEAUTY", ngon_method="BEAUTY")
        ok = all(e.is_manifold for e in bm.edges)
        if ok: bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(o.data)
        bm.free()
        if ok: break
    return o
def shade(o, angle=32):
    flat_again(o)
    tidy(o, angle); m = o.modifiers.new("w", "WEIGHTED_NORMAL"); m.keep_sharp, m.weight, m.mode = True, 50, "FACE_AREA_WITH_ANGLE"; only(o); bpy.ops.object.modifier_apply(modifier="w"); return o
for k in lo: shade(lo[k])
for k in hi:
    tidy(hi[k], 40); m = hi[k].modifiers.new('w', 'WEIGHTED_NORMAL'); m.keep_sharp, m.weight, m.mode = True, 50, 'FACE_AREA_WITH_ANGLE'; only(hi[k]); bpy.ops.object.modifier_apply(modifier='w')
for k in lo: print("  ", k, stat(lo[k]), stat(hi[k])["open"])
import pickle
exec(open("/root/work/halyard/pictures.py").read())
