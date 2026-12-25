"""The Halyard's body, sight and magazine as clean solids. Every number is read off Tripo's straightened mesh (sections and side outline, /tmp/hs2.py and /tmp/sil.py);
Tripo's own surface was soft at the edges and carried torn paint. q: light version, else the dense one with rounded edges."""
LINE = [(-.3300,.0378),(-.2750,.0364),(-.1550,.0331),(-.1200,.0320),(.3300,.0320)]
def zl(y): return float(np.interp(y, *zip(*LINE)))
FX_SHELL = [(-.3090,.0156),(-.3006,.0168),(-.2432,.0254),(-.1450,.0254),(-.1200,.0253),(.2535,.0253),(.3299,.0165)]
FX_LOW = [(-.3090,.0152),(-.3000,.0158),(-.1500,.0247),(-.1200,.0250),(-.0400,.0207),(.2400,.0207),(.2800,.0194),(.3299,.0175)]
def fx(T_, y): return float(np.interp(y, *zip(*T_)))
def slab(P, F_, m):
    """The outline P (y, z) as a solid; half as thick as F_ says at that y."""
    o = prism(P, "x", -1, 1, m); bm = bm_of(o)
    for y, _ in F_ if isinstance(F_, list) else []: bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, y, 0), plane_no=(0, 1, 0))
    for v in bm.verts: v.co.x = math.copysign(fx(F_, v.co.y) if isinstance(F_, list) else F_, v.co.x)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(o.data); bm.free(); return o
def chamfer(o, w, pick, seg=1):
    """Bevels the edges for which pick(edge, the two normals, middle) is true."""
    bm = bm_of(o); bmesh.ops.dissolve_limit(bm, angle_limit=.002, verts=bm.verts, edges=bm.edges); bm.normal_update()
    E = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > .3 and pick(e, *[f.normal for f in e.link_faces], (e.verts[0].co + e.verts[1].co) / 2)]
    bmesh.ops.bevel(bm, geom=E, offset=w, offset_type="OFFSET", segments=seg, profile=.5, affect="EDGES", clamp_overlap=True, miter_outer="SHARP", material=-1)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(o.data); bm.free(); return o
side_top = lambda e, a, b, c: (abs(a.x) > .7) != (abs(b.x) > .7) and max(a.z, b.z) > .5
side_low = lambda e, a, b, c: (abs(a.x) > .7) != (abs(b.x) > .7) and min(a.z, b.z) < -.5
def soft(o, q, w=.0008, angle=25): return o if q else bev(o, w, 3, angle)
def shell_solid(q):
    P = [(y, zl(y) + .0009) for y in (-.3006,-.2750,-.1550,-.1200,.3299)] + [(.3299,.0737),(.2990,.0912),(.1150,.0990),(.0800,.1192),(-.1085,.1192),(-.1455,.0930),(-.2950,.0868),(-.3006,.0842)]
    o = slab(P, FX_SHELL, shell); chamfer(o, .0078, side_top); chamfer(o, .0068, side_low); return soft(o, q)
def lower_solid(q):
    P = [(-.3085,zl(-.3085) - .0009),(-.3018,.0165),(-.1230,.0061),(-.0525,.0063),(-.0378,-.0308),(.0362,-.0350),(.0430,-.0232),(.0430,-.0020),(.1060,-.0020),(.1120,-.0140),(.2050,-.0140),(.2095,-.0070),(.2592,-.0302),(.3299,-.0412),(.3350,-.0412)] + [(y, zl(y) - .0009) for y in (.3350,-.1200,-.1550,-.2750)]
    o = slab(P, FX_LOW, graph)
    chamfer(o, .0040, lambda e, a, b, c: side_top(e, a, b, c) and c.z > .025); chamfer(o, .0018, side_low)
    boo(o, prism([(-.0296,.0072),(-.0232,-.0206),(.0232,-.0228),(.0266,.0072)], "x", -.06, .06, graph), "DIFFERENCE")                # trigger guard
    boo(o, capsule(.2350,.0141,.2868,-.0035,.0182, -.06, .06, graph, 7 if q else 20), "DIFFERENCE")
    boo(o, box((-.06,.3299,-.06),(.06,.36,.06), graph), "DIFFERENCE")
    if not q: o = bev(o, .0009, 3, 25)
    n = 1 if q else 3; add = []
    s = slab([(-.2590,.0190),(-.2525,-.0030),(-.2470,-.0080),(-.2388,-.0083),(-.2345,-.0055),(-.2262,.0190)], .0142, graph)                # hand stop
    bm = bm_of(s)
    for v in bm.verts: v.co.x *= np.interp(v.co.z, (-.008,.012), (.84, 1))
    bm.to_mesh(s.data); bm.free(); add.append(bev(s, .0022, n, 20))
    g = slab([(.0400,.0060),(.0412,-.0160),(.0556,-.0975),(.0628,-.1072),(.1085,-.0990),(.1116,-.0905),(.0905,.0060)], .0177, graph)   # grip
    chamfer(g, .0052, lambda e, a, b, c: (abs(a.x) > .7) != (abs(b.x) > .7) and c.z < 0); add.append(soft(g, q, .0010))
    add.append(bev(slab([(.0640,-.1040),(.0676,-.1146),(.1076,-.1064),(.1092,-.0960)], .0163, rubber), .0012, n, 40))
    # housing of the magazine: a square block with a raised collar at its mouth and a sunk panel on each side
    def ring(z, x, y0, y1, c): return [(sx*(x - (c if k else 0)), (y1 if sy > 0 else y0) - sy*(0 if k else c), z) for sx, sy, ks in ((1,1,(1,0)),(1,-1,(0,1)),(-1,-1,(1,0)),(-1,1,(0,1))) for k in ks]
    def loft(R, m):
        bm = bmesh.new(); V = [[bm.verts.new(p) for p in r] for r in R]; bm.faces.new(V[0]); bm.faces.new(V[-1][::-1])
        for a, b in zip(V, V[1:]):
            for i in range(8): bm.faces.new((a[i], b[i], b[(i+1)%8], a[(i+1)%8]))
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces); return gk._new("loft", bm, m)
    h = loft([ring(-.0200,.0296,.1120,.2060,.0045), ring(.0122,.0296,.1128,.2052,.0045), ring(.0212,.0206,.1206,.1974,.0030)], graph); soft(h, q, .0010)
    for s_ in (1,-1):
        a, b = sorted((s_*.0288, s_*.05)); boo(h, bev(prism([(.1262,.0012),(.1918,.0012),(.1918,.0072),(.1880,.0104),(.1300,.0104),(.1262,.0072)], "x", a, b, graph), .0004, 1, 30), "DIFFERENCE")
    c = loft([ring(-.0200,.0308,.1108,.2072,.0050), ring(-.0036,.0308,.1108,.2072,.0050), ring(-.0024,.0296,.1120,.2060,.0045)], graph); soft(c, q, .0008); boo(h, c, "UNION"); add.append(h)
    add.append(bev(slab([(.0002,.0100),(-.0010,.0030),(-.0046,-.0115),(-.0034,-.0136),(-.0008,-.0134),(.0014,-.0112),(.0072,-.0008),(.0132,.0070),(.0132,.0100)], .0030, F("trigger","#6B6E70",.42,.7)), .0008, n, 20))
    for a in add: boo(o, a, "UNION")
    return o
def pad_solids(q):
    n = 1 if q else 4
    c = slab([(.1538,.0900),(.1552,.1024),(.1586,.1045),(.2223,.1047),(.2872,.0989),(.2908,.0970),(.2925,.0850)], .0168, rubber); chamfer(c, .0042, side_top); soft(c, q, .0012, 15)
    b = slab([(.3306,-.0418),(.3306,.0760),(.3375,.0760),(.3400,.0730),(.3400,-.0390),(.3375,-.0418)], [(.3306,.0208),(.3345,.0205),(.3400,.0180)], rubber); chamfer(b, .0040, lambda e, a, b_, m: (abs(a.x) > .7) != (abs(b_.x) > .7) and m.y > .3390 or abs(e.verts[0].co.x - e.verts[1].co.x) < 1e-4 and abs(e.verts[0].co.z - e.verts[1].co.z) < 1e-4 and abs(m.x) > .01 ); soft(b, q, .0010, 15)
    return [c, b]
def sling(q):
    bm = bmesh.new(); N_, M_ = (18, 6) if q else (72, 20); L = []
    for i in range(N_):
        a = 2*math.pi*i/N_; L.append([bm.verts.new((.0030*math.sin(b), .3178 + (.0097 + .0030*math.cos(b))*math.cos(a), -.0492 + (.0097 + .0030*math.cos(b))*math.sin(a))) for b in [2*math.pi*k/M_ for k in range(M_)]])
    for i in range(N_):
        for k in range(M_): bm.faces.new((L[i][k], L[(i+1)%N_][k], L[(i+1)%N_][(k+1)%M_], L[i][(k+1)%M_]))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces); return gk._new("ring", bm, steel)
def body_solid(q):
    o = shell_solid(q)
    cores = [box((-.0120,-.3000,.0230),(.0120,.3270,.0600), inner), box((-.0120,.3200,-.0360),(.0120,.3350,.0700), inner)]
    for a in [lower_solid(q)] + cores + pad_solids(q) + [sling(q)]: boo(o, a, "UNION")
    o.name = "body"; return o
def magazine_solid(q):
    o = slab([(.1243,-.0140),(.1280,-.0940),(.1310,-.1035),(.1935,-.1090),(.1962,-.1010),(.1950,-.0140)], .0159, shell); chamfer(o, .0036, lambda e, a, b, c: (abs(a.x) > .7) != (abs(b.x) > .7) and max(abs(a.y), abs(b.y)) > .5); soft(o, q, .0009)
    b = slab([(.1296,-.1000),(.1314,-.1104),(.1345,-.1126),(.1895,-.1176),(.1930,-.1160),(.1945,-.1055)], .0166, rubber); boo(o, bev(b, .0014, 1 if q else 3, 40), "UNION"); o.name = "magazine"; return o
def sight_solid(q):
    H_ = [(.0000,.1234),(.0108,.1234),(.0172,.1300),(.0172,.1478),(.0088,.1566)]; H_ = H_ + [(-x, z) for x, z in H_[:0:-1]]
    o = prism(H_, "y", -.1236, .0862, graph); soft(o, q, .0011, 20)
    for y0, y1 in ((-.0860,-.0660),(.0440,.0640)):           # two clamps that hold it on the rail
        P = [(-.0158,.1172),(.0158,.1172),(.0166,.1184),(.0166,.1236),(.0140,.1290),(-.0140,.1290),(-.0166,.1236),(-.0166,.1184)]
        boo(o, bev(prism(P, "y", y0, y1, gunm), .0007, 1 if q else 3, 30), "UNION")
    o.name = "sight"; return o
