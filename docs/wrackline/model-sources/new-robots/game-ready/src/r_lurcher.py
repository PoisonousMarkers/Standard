"""LURCHER: armed running dog. Goes where wheels cannot, runs on three legs, crawls and shoots on two."""
import rk
from rk import *

SX = .185                                       # hips to each side
FRONT = [V(SX, -.36, .795), V(SX + .070, -.205, .490), V(SX + .070, -.430, .165), V(SX + .070, -.415, .035)]
REAR = [V(SX, .415, .815), V(SX + .072, .255, .535), V(SX + .072, .560, .330), V(SX + .072, .470, .035)]
WAIST = V(0, .155, .850)                        # the back bends here
TUR = V(0, -.125, .957)                         # centre of the turret ring in the deck
# trunk sections: y, then half width and height of belly edge, widest line, shoulder line, deck edge
CHEST = [(-.555, .035, .770, .070, .820, .068, .868, .045, .893), (-.470, .055, .684, .122, .800, .112, .895, .070, .935), (-.350, .060, .622, .150, .785, .140, .905, .098, .952),
         (-.200, .058, .624, .152, .790, .142, .908, .106, .957), (-.040, .052, .668, .138, .802, .130, .905, .104, .955), (.060, .045, .720, .112, .815, .106, .892, .082, .942)]
HIPS = [(.250, .042, .756, .098, .825, .094, .892, .066, .930), (.330, .050, .738, .128, .828, .116, .905, .078, .950), (.450, .052, .738, .140, .832, .126, .905, .084, .948), (.545, .052, .765, .122, .838, .112, .892, .082, .926)]


# ------------------------------------------------------------------------------------------------ rams that stay pinned in every pose
def lug(base, p, ax, w, r, material="graphite", t=None):
    """Clevis: two cheeks from `base` on the segment to the pin at p, w apart, with the pin through them."""
    base, p, ax = Vector(base), Vector(p), Vector(ax).normalized()
    t = t or r * .55
    d = (p - base).normalized()
    for o in (-1, 1):
        c = ax * o * (w + t) / 2
        beam(base + c, p + c, (t, r * 3.4), (t, r * 2.1), material, up=ax.cross(d), bevel=t * .15)
        disc(p + c, ax, r * 1.12, t + .003, material, seg=28, bevel=t * .15)      # a little proud of the cheek: two faces in one plane flicker in the game
    disc(p, ax, r * .50, w + t * 2.7, "steel", seg=20, bevel=r * .08)


def ram(rams, name, A, a, B, b, r, ax, lo=.85, hi=1.15, barrel_="graphite"):
    """Hydraulic ram in two parts: the barrel turns on pin a of part A, the rod on pin b of part B. lo, hi: shortest and longest pin distance over rest length."""
    a, b, ax = Vector(a), Vector(b), Vector(ax).normalized()
    L = (b - a).length
    d = (b - a) / L
    Lb = lo * L - r * 1.7                                                       # barrel, eye to gland
    Lr = min(hi * L - Lb + r * 1.6, lo * L - r * 1.3)
    if Lb + Lr < hi * L + r * .5:
        print("ram", name, "is too short for its stroke")
    u = ax.cross(d)
    part(name + "_a", a, A)
    disc(a, ax, r * 1.02, r * 1.30, "castiron", seg=28)
    rod(a + d * r * .7, a + d * (Lb - r * .3), r, barrel_, seg=32)
    for q, w in ((r * 1.5, r * .9), (Lb - r * .9, r * 1.3)):
        disc(a + d * q, d, r * 1.17, w, barrel_, seg=32)
    lathe([(r * .92, 0), (r * .92, r * .30), (r * .66, r * .45), (r * .52, r * .45)], a + d * (Lb - r * .3), d, "steel", seg=32)
    p0, p1 = a + d * r * 1.7, a + d * (Lb - r * 1.0)
    for q in (p0, p1):
        rod(q, q + u * r * 1.55, r * .32, "steel", seg=6)
    cable([p0 + u * r * 1.5, p0 + u * r * 1.75 + d * r * 1.2, p1 + u * r * 1.75 - d * r * 1.2, p1 + u * r * 1.5], r * .15, "steel", res=6)
    part(name + "_b", b, B)
    disc(b, ax, r * .98, r * 1.25, "castiron", seg=28)
    rod(b - d * r * .7, b - d * r * 1.9, r * .72, "castiron", seg=24)
    rod(b - d * r * 1.2, b - d * Lr, r * .56, "chrome", seg=28)
    rams.append((name, tuple(d), Lb, Lr, L))


def link(P, rams, check=None):
    """Aims both halves of every ram at each other. Call it at the end of every pose."""
    C.view_layer.update()
    for name, d, Lb, Lr, L in rams:
        a, b = P[name + "_a"], P[name + "_b"]
        w = b.matrix_world.translation - a.matrix_world.translation
        for o in (a, b):
            o.rotation_mode = "QUATERNION"
            o.rotation_quaternion = Vector(d).rotation_difference(o.parent.matrix_world.to_3x3().inverted() @ w)
        if check is not None:
            lo, hi = check.get(name, (9, 0))
            check[name] = (min(lo, w.length / L), max(hi, w.length / L))
    C.view_layer.update()


def rip(P, name, at, d, seed=1, jag=.03, n=18, curl=.012, deep=None):
    """Like tear(), with a finer ragged edge whose metal is peeled outwards. deep: {material: how much further that material sticks out of the wound}."""
    ob = P[name]
    r = random.Random(seed)
    c, d = Vector(at) - PIV[name], Vector(d).normalized()
    x = d.orthogonal().normalized()
    y = d.cross(x)
    deep = deep or {}
    names = [s.material.name.split(".")[0] for s in ob.material_slots]
    off = [deep.get(m, 0.) for m in names]
    hit = [r.uniform(-1, 1) * (1.4 if r.random() < .3 else .7) for _ in range(n)]
    petal = [r.uniform(-.25, 1.) for _ in range(n)]
    out = []
    full = n
    for o in sorted(set(off)):
        n = max(7, full // 3) if o else full                                    # solid cores break in bigger pieces than sheet metal
        for i in range(n):
            a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            u0, u1 = x * math.cos(a0) + y * math.sin(a0), x * math.cos(a1) + y * math.sin(a1)
            um = (u0 + u1).normalized()
            q = c + d * (o + jag * hit[i])
            sl = (d + (u1 - u0).normalized() * r.choice((-1, 1)) * r.uniform(.5, 1.7) + um * r.uniform(-.3, .3)).normalized()
            bm = bmesh.new()
            bm.from_mesh(ob.data)
            bmesh.ops.delete(bm, geom=[f for f in bm.faces if off[f.material_index] != o], context="FACES")
            for co, no in ((c, -d.cross(u0)), (c, d.cross(u1)), (q, sl)):
                bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=co, plane_no=no, clear_outer=True)
            w = curl * 2.2
            for k in (.25, .6, 1.):                                             # extra loops so that the lip can bend
                bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-6, plane_co=q - d * w * k, plane_no=sl)
            for v in bm.verts:
                k = 1 + (v.co - q).dot(sl) / max(1e-6, w)
                if k > 0:
                    h = (v.co - c) - d * (v.co - c).dot(d)
                    if h.length > 1e-4:
                        v.co += h.normalized() * curl * petal[i] * min(1., k) ** 2 * (1. if o == 0 else .3)
            out.append(bm)
    _swap(ob, out)


def _swap(ob, bms):
    me = ob.data
    acc = bmesh.new()
    acc.from_mesh(me)
    acc.clear()
    for b in bms:
        t = D.meshes.new("t")
        b.to_mesh(t)
        acc.from_mesh(t)
        D.meshes.remove(t)
        b.free()
    acc.to_mesh(me)
    acc.free()
    if "custom_normal" in me.attributes:                                        # stale after the cut, and torn metal has hard folds
        me.attributes.remove(me.attributes["custom_normal"])
    me.set_sharp_from_angle(angle=RAD(24))
    me.update()


def mound(at, r, h=.05, w=.05, a0=0, a1=360, seed=1, ground=0., scale=1.):
    """Wet mud squeezed up in a lumpy ridge round something that has sunk in: from angle a0 to a1 round `at`, radius r (number or (rx, ry, turn))."""
    rr = random.Random(seed)
    rx, ry, turn = r if isinstance(r, tuple) else (r, r, 0)
    n, k = 96, 13
    f = [(rr.uniform(0, 6.28), q, rr.uniform(.5, 1) / q ** .55) for q in (2, 3, 5, 8, 13, 21)]
    wav = lambda t, o: sum(c * math.sin(q * t + p + o) for p, q, c in f) / 2.2  # noqa: E731
    bm = bmesh.new()
    vs = []
    ct, st = math.cos(RAD(turn)), math.sin(RAD(turn))
    for i in range(n + 1):
        t = RAD(a0 + (a1 - a0) * i / n)
        end = min(1., min(i, n - i) / (n * .16)) if a1 - a0 < 359 else 1.
        hh = h * max(.15, .8 + .5 * wav(t, 0)) * end ** .7
        row = []
        for j in range(k + 1):
            u = 2 * j / k - 1
            e = 1 + (u * w * (1 + .35 * wav(t, 2)) + .25 * w * wav(t, 4)) / max(rx, ry)
            x, y = rx * e * math.cos(t), ry * e * math.sin(t)
            z = hh * max(0., 1 - u * u) ** .8 * (1 + .22 * math.sin(7 * t + 4 * u + seed) * math.sin(11 * t - 5 * u + 2 * seed)) - .010 * scale
            row.append(bm.verts.new((at[0] + x * ct - y * st, at[1] + x * st + y * ct, ground + z)))
        vs.append(row)
    for a, b in zip(vs, vs[1:]):
        for j in range(k):
            bm.faces.new((a[j], b[j], b[j + 1], a[j + 1])).smooth = True
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = D.meshes.new("mound")
    bm.to_mesh(me)
    bm.free()
    m = D.materials.get("wetmud")
    if not m:
        m = D.materials.new("wetmud")
        m.use_nodes = True
        N, L = m.node_tree.nodes, m.node_tree.links.new
        b = N["Principled BSDF"]
        q, c, g, z = N.new("ShaderNodeTexNoise"), N.new("ShaderNodeMix"), N.new("ShaderNodeNewGeometry"), N.new("ShaderNodeBump")
        q.inputs["Scale"].default_value, q.inputs["Detail"].default_value, q.inputs["Roughness"].default_value = 26 / scale, 9, .7
        L(g.outputs["Position"], q.inputs["Vector"])
        c.data_type = "RGBA"
        c.inputs[6].default_value, c.inputs[7].default_value = (*kit.lin("#2B261F"), 1), (*kit.lin("#4A4236"), 1)
        L(q.outputs[0], c.inputs[0])
        L(c.outputs[2], b.inputs["Base Color"])
        b.inputs["Roughness"].default_value = .55
        z.inputs["Strength"].default_value, z.inputs["Distance"].default_value = .8, .012 * scale
        L(q.outputs[0], z.inputs["Height"])
        L(z.outputs[0], b.inputs["Normal"])
    me.materials.append(m)
    o = D.objects.new("mound", me)
    C.scene.collection.objects.link(o)
    return o


def _mat(name):
    """Material by name, made on the spot when the robot itself does not use it."""
    m = D.materials.get(name)
    if not m:
        m = D.materials.new(name)
        m.use_nodes = True
        rk.build_material(m, 1.)
    return m


def cables(P, name, at, d, L=.25, r=.008, n=7, seed=1, spread=2.2, floor=None, stiff=1.):
    """Severed harness: one or two fat hoses, some cables, some thin leads. Each leaves the wound along d and then hangs under its own weight:
    the thin ones drop at once, the fat ones hold their line longer. floor: height at which they lie down on the ground. at: rest pose, d: rest directions of the part."""
    ob = P[name]
    C.view_layer.update()
    rr = random.Random(seed)
    m, mi = ob.matrix_world.copy(), ob.matrix_world.inverted()
    p0, d0 = m @ (Vector(at) - PIV[name]), (m.to_3x3() @ Vector(d)).normalized()
    x = d0.orthogonal().normalized()
    y = d0.cross(x)

    def tube(pts, rad, material):
        cu = D.curves.new("wire", "CURVE")
        cu.dimensions, cu.bevel_depth, cu.bevel_resolution, cu.use_fill_caps = "3D", rad, 3, True
        sp = cu.splines.new("POLY")
        sp.points.add(len(pts) - 1)
        for a, b in zip(sp.points, pts):
            a.co = (*(mi @ b), 1)
        sp.use_smooth = True
        w = D.objects.new("wire", cu)
        cu.materials.append(_mat(material))
        w.parent = ob
        C.scene.collection.objects.link(w)
    for i in range(n):
        k = (1.7, 1.25, .8, .8, .5, .36, .36)[i % 7] * rr.uniform(.9, 1.1)      # thickness classes
        rad = r * k
        ll = L * rr.uniform(.55, 1.15) * (.72 if k > 1 else 1.)
        a = rr.uniform(0, 6.28)
        o = (x * math.cos(a) + y * math.sin(a)) * r * spread * rr.uniform(.3, 1.2)
        v = (d0 + (x * rr.gauss(0, 1) + y * rr.gauss(0, 1)) * .30).normalized()
        q = p0 + o - d0 * .04
        pts, ds = [q.copy()], ll / 26
        curl = V(rr.gauss(0, 1), rr.gauss(0, 1), rr.gauss(0, .4)) * (.9 if k < .7 else .5)
        for j in range(28):
            if j > 3:
                v = (v + V(0, 0, -1) * ds * 9.5 / (.55 + k) / stiff + curl * ds * math.sin(j * .33 + a)).normalized()
            q = q + v * ds
            if floor is not None and q.z < floor + rad * .8:
                q.z = floor + rad * .8
                v = (v + V(curl.x, curl.y, 0) * .15)
                v.z = max(0., v.z)
                v.normalize()
            pts.append(q.copy())
        tube(pts, rad, "rubber" if k > .7 or i % 2 else "cablejacket")
        e = (pts[-1] - pts[-3]).normalized()
        if k > .7:                                                              # screen braid and frayed strands
            tube([pts[-1] - e * rad, pts[-1] + e * rad * 1.1], rad * .62, "gunmetal")
        u = e.orthogonal().normalized()
        w = e.cross(u)
        for j in range(5 if k > .7 else 2):
            b = rr.uniform(0, 6.28)
            h = (u * math.cos(b) + w * math.sin(b)) * rad
            tube([pts[-1] + h * .3, pts[-1] + h * .5 + e * rad * 2, pts[-1] + h * rr.uniform(.8, 2.) + e * rad * rr.uniform(3, 4.5) - Z * rad * .8], rad * .13, "steel")


def optic(c, d, r, depth=None, material="anodized"):
    """Camera with plain black glass."""
    c, d = Vector(c), Vector(d).normalized()
    h = depth or r * 1.6
    lathe([(r * .92, -h), (r, -h * .9), (r, -h * .55), (r * .95, -h * .5), (r, -h * .45), (r, -r * .06), (r * .96, 0), (r * .86, 0), (r * .80, -r * .10),
           (r * .72, -r * .12), (r * .70, -r * .24), (0, -r * .24)], c, d, material, seg=48, angle=25)
    lathe([(r * .69, -r * .22), (r * .55, -r * .10), (r * .30, -r * .03), (0, -r * .01)], c, d, "glass", seg=40, angle=80)


def flat_bits(k=.22):
    """Chips lie flat on the mud instead of standing on a corner."""
    for o in D.objects:
        if o.name.startswith("bit") and o.parent is None:
            o.rotation_euler.x *= k
            o.rotation_euler.y *= k


RAMS = []


# ------------------------------------------------------------------------------------------------ plates that follow the trunk
def sec(tab, y):
    """Belly edge, widest line, shoulder line, deck edge at station y as (x, z)."""
    for a, b in zip(tab, tab[1:]):
        if y <= b[0]:
            break
    k = max(0., min(1., (y - a[0]) / (b[0] - a[0])))
    q = [p + (r - p) * k for p, r in zip(a[1:], b[1:])]
    return [(q[i], q[i + 1]) for i in range(0, 8, 2)]


def pt(tab, s, y, k):
    """Point on the trunk: k runs 0 belly edge, 1 widest line, 2 shoulder line, 3 deck edge."""
    q = sec(tab, y)
    i = min(2, int(k))
    (x0, z0), (x1, z1) = q[i], q[i + 1]
    return V(s * (x0 + (x1 - x0) * (k - i)), y, z0 + (z1 - z0) * (k - i))


def skin(G, out, t, material, bevel=.0025, cuts=(), lift=0.):
    """Folded armour plate over a grid of points G[row][column], t thick below the grid. out: roughly outwards. lift: number, or one per row."""
    n, m = len(G), len(G[0])
    N = [[V(0, 0, 0) for _ in range(m)] for _ in range(n)]
    for i in range(n - 1):
        for j in range(m - 1):
            q = (G[i + 1][j + 1] - G[i][j]).cross(G[i + 1][j] - G[i][j + 1]).normalized()
            q = q if q.dot(out((G[i][j] + G[i + 1][j + 1]) / 2) if callable(out) else out) > 0 else -q
            for a, b in ((0, 0), (0, 1), (1, 0), (1, 1)):
                N[i + a][j + b] += q
    bm = bmesh.new()
    L = lift if isinstance(lift, (list, tuple)) else [lift] * n
    top = [[bm.verts.new(G[i][j] + N[i][j].normalized() * L[i]) for j in range(m)] for i in range(n)]
    bot = [[bm.verts.new(G[i][j] + N[i][j].normalized() * (L[i] - t)) for j in range(m)] for i in range(n)]
    for i in range(n - 1):
        for j in range(m - 1):
            bm.faces.new((top[i][j], top[i + 1][j], top[i + 1][j + 1], top[i][j + 1]))
            bm.faces.new((bot[i][j], bot[i][j + 1], bot[i + 1][j + 1], bot[i + 1][j]))
    rim = [(i, 0) for i in range(n)] + [(n - 1, j) for j in range(1, m)] + [(i, m - 1) for i in range(n - 2, -1, -1)] + [(0, j) for j in range(m - 2, 0, -1)]
    for (a, b), (c, d) in zip(rim, rim[1:] + rim[:1]):
        bm.faces.new((top[a][b], top[c][d], bot[c][d], bot[a][b]))
    ob = kit._finish(bm, material)
    if cuts:
        cut(ob, *cuts, bevel=0)
    return finish(ob, bevel, 2, 20)


def rows(tab, y0, y1):
    """Stations from y0 to y1 with every kink of the table between them."""
    return [y0] + [q[0] for q in tab if y0 + .012 < q[0] < y1 - .012] + [y1]


def _frame(tab, inset, cuts=()):
    rings = []
    for i, q in enumerate(tab):
        half = [(0, q[2] + inset * .8), (q[1] * .9, q[2] + inset * .8)] + [(q[k] - inset, q[k + 1] - (.6 * inset if k > 5 else 0)) for k in (3, 5, 7)] + [(0, q[8] - inset)]
        rings.append([V(x, q[0], z) for x, z in mirror(half)])
    hull(rings, "graphite", .003, cuts)


def bolt(tab, s, y, k, lift=.0, r=.0048):
    e = .004
    p = pt(tab, s, y, k)
    n = (pt(tab, s, y + e, k) - pt(tab, s, y - e, k)).cross(pt(tab, s, y, min(3, k + .02)) - pt(tab, s, y, max(0, k - .02))).normalized()
    n = n if n.x * s > 0 else -n
    screw(p + n * lift, n, r)


# ------------------------------------------------------------------------------------------------ the dog
def _chest():
    part("body", (0, 0, .82))
    well = kit.rod(TUR - Z * .034, TUR + Z * .1, .0975, "shell", seg=64)
    _frame(CHEST, .011, [well, bit((.3, .012, .5), (0, -.548, .85))])
    # deck: cream nose piece, slate ring plate with the turret let into it
    up = lambda q: Z  # noqa: E731
    skin([[pt(CHEST, 1, y, 3), pt(CHEST, -1, y, 3)] for y in rows(CHEST, -.545, -.268)], Z, .010, "shell", .0022, [bit((.004, .20, .2), (0, -.40, .95))], lift=.002)

    def rim(s, y, e=0.):                                                        # ring plate: as wide as the deck, then drawn in behind the ring
        p = pt(CHEST, s, y, 3)
        return V(s * (min(abs(p.x), .100 - max(0., y + .062) * .33) - e), y, p.z)
    ys = [-.260, -.200, -.120, -.062, -.036, .038]
    skin([[rim(1, y), rim(-1, y)] for y in ys], Z, .007, "slate", .0022, [kit.rod(TUR - Z * .1, TUR + Z * .1, .0955, "shell", seg=64)], lift=.002)
    for s in (-1, 1):                                                           # coaming welded to the hull under its edge, so that it sits in the deck and not on it
        for y0, y1 in zip(ys, ys[1:]):
            beam(rim(s, y0, .0045) - Z * .012, rim(s, y1, .0045) - Z * .012, (.005, .016), (.005, .016), "graphite", up=Z, bevel=0)
        for y in (-.246, .028):
            screw(rim(s, y, .012) + Z * .0025, Z, .0046)
    beam(rim(1, .036, .003) - Z * .012, rim(-1, .036, .003) - Z * .012, (.005, .016), (.005, .016), "graphite", up=Z, bevel=0)
    # breastplate and keel: slate, wrapped round under the chest
    def low(p):
        return V(p.x * 3, 0, -.4)
    skin([[pt(CHEST, 1, y, .50), pt(CHEST, 1, y, 0), pt(CHEST, -1, y, 0), pt(CHEST, -1, y, .50)] for y in rows(CHEST, -.535, -.225)], low, .010, "slate", .0025, [slab("y", -.405, .004)])
    louvres((0, -.10, .6535), V(0, .275, -1), Y, .060, .14, 6, depth=.012)
    for s in (-1, 1):
        bolt(CHEST, s, -.245, .40)
        bolt(CHEST, s, -.515, .30, 0, .004)
        # ribs: four overlapping gills, open to the front: running drives the cooling air in
        for i in range(4):
            y0 = -.196 + .063 * i
            rake = lambda k: -.055 * (k - 1.) if k > 1 else -.030 * (k - 1.)  # noqa: E731
            ks = (2.94, 2.0, 1.0, .42 + .05 * i)
            G = [[pt(CHEST, s, min(.075, max(-.222, y0 + w + rake(k))), k) for k in ks] for w in (.0, .053)]
            skin(G, V(s, 0, .1), .0055, "shell", .0016, lift=[.0150, .0010])
            bolt(CHEST, s, y0 + .020 + rake(2.8), 2.72, .004, .0036)
            for z in (.30, .55, .80):                                          # cooler fins inside the gap
                q = pt(CHEST, s, min(.055, max(-.196, y0 - .004 + rake(1 + z))), 1 + z)
                beam(q - Y * .012 - X * s * .006, q + Y * .010 - X * s * .006, (.003, .012), (.003, .012), "alu", up=X, bevel=0)
        # socket the leg sits in
        c = V(s * .120, FRONT[0].y, FRONT[0].z)
        full_ring(c, X * s, [(.080, -.02), (.0935, -.02), (.0935, .032), (.0895, .037), (.080, .037)], "graphite", seg=64)
    for s, k in ((1, "L"), (-1, "R")):
        part("plate_shoulder_" + k, V(s * .13, -.36, .88), "body")
        c = V(0, FRONT[0].y, FRONT[0].z)
        G = [[pt(CHEST, s, y, k_) for k_ in (2.97, 2., 1., .56)] for y in rows(CHEST, -.538, -.206)]
        skin(G, V(s, 0, .1), .010, "shell", .003, [kit.rod(c, c + X * s * .4, .099, "shell", seg=64), bit((.3, .0035, .3), (s * .1, -.466, .945), rot=(18, 0, 0))])
        for y, k_ in ((-.222, 2.72), (-.222, 1.55), (-.222, .70), (-.522, 2.6), (-.522, 1.2)):
            bolt(CHEST, s, y, k_)
    n = V(1, 0, .09).normalized()
    ticks(pt(CHEST, 1, -.250, 1.97) + V(.001, .0, -.030), n, Z, 2, .007, .030, .008, slant=-.4)
    ticks(pt(CHEST, -1, -.250, 1.97) + V(-.001, .0, -.030), V(-1, 0, .09), Z, 2, .007, .030, .008, slant=.4)
    # waist: ribbed boot over the spine, collar and lugs on the chest side
    part("body")
    lathe([(.060, 0), (.092, 0), (.092, .006), (.080, .014), (.060, .014)], V(0, .058, WAIST.z - .010), Y, "graphite", seg=56)
    bellows(V(0, .066, WAIST.z - .010), V(0, .246, WAIST.z), .070, 7)
    for s in (-1, 1):
        lug(V(s * .086, .050, .792), V(s * .086, .078, .792), Z, .014, .0105)
        ram(RAMS, "ram_waist_" + ("L" if s > 0 else "R"), "body", V(s * .086, .078, .792), "hips", V(s * .086, .234, .800), .0100, Z, .88, 1.12)
        part("body")
    loom([V(.036, .050, .925), V(.044, .10, .934), V(.040, .165, .938), V(.044, .22, .930), V(.036, .262, .918)], n=4, r=.0048, spread=.006, seed=5)
    loom([V(-.036, .050, .925), V(-.044, .10, .934), V(-.040, .165, .938), V(-.044, .22, .930), V(-.036, .262, .918)], n=3, r=.0048, spread=.006, seed=8)
    # back plates riding on the spine, each turns a share of the bend
    for i, y in enumerate((.098, .155, .212)):
        part(f"scute_{i}", WAIST, "body")
        G = [[V(x * k, y + dy, z + h) for x, h in ((-.052, -.024), (-.026, 0), (.026, 0), (.052, -.024))] for dy, z, k in ((-.034, .944, .92), (.030, .955, 1.))]
        skin(G, Z, .006, "slate", .0016)
        beam(V(0, y, .905), V(0, y, .945), (.030, .024), (.024, .020), "graphite", up=Y, bevel=.002)


def _hips():
    part("hips", WAIST, "body")
    _frame(HIPS, .011)
    lathe([(.056, 0), (.088, 0), (.088, -.006), (.078, -.014), (.056, -.014)], V(0, .254, WAIST.z - .004), Y, "graphite", seg=56)
    skin([[pt(HIPS, 1, y, 3), pt(HIPS, -1, y, 3)] for y in rows(HIPS, .262, .492)], Z, .010, "shell", .0022, [slab("y", .388, .0035)], lift=.002)

    def low(p):
        return V(p.x * 3, 0, -.4)
    skin([[pt(HIPS, 1, y, .52), pt(HIPS, 1, y, 0), pt(HIPS, -1, y, 0), pt(HIPS, -1, y, .52)] for y in rows(HIPS, .262, .535)], low, .010, "slate", .0025)
    for s in (-1, 1):
        lug(V(s * .086, .262, .800), V(s * .086, .234, .800), Z, .014, .0105)
        c = V(s * .118, REAR[0].y, REAR[0].z)
        full_ring(c, X * s, [(.088, -.02), (.1015, -.02), (.1015, .030), (.0975, .035), (.088, .035)], "graphite", seg=64)
        for y in (.278, .478):
            bolt(HIPS, s, y, 2.86, .003, .0044)
    for s, k in ((1, "L"), (-1, "R")):
        part("plate_haunch_" + k, V(s * .12, .40, .90), "hips")
        c = V(0, REAR[0].y, REAR[0].z)
        G = [[pt(HIPS, s, y, k_) for k_ in (2.97, 2., 1., .58)] for y in rows(HIPS, .262, .538)]
        skin(G, V(s, 0, .1), .010, "shell", .003, [kit.rod(c, c + X * s * .4, .107, "shell", seg=64)])
        for y, k_ in ((.277, 2.55), (.277, 1.5), (.524, 2.55), (.524, 1.4)):
            bolt(HIPS, s, y, k_)
    # power pack: the whole rump is a lantern, open to the rear, with two cream guards either side of it
    part("weak_pack", (0, .560, .860), "hips")
    n = V(0, .88, .475).normalized()
    c = V(0, .612, .866)
    v = n.cross(X)
    v = v if v.z > 0 else -v
    hull([[V(s * a, y, z) for s, a, y, z in ((1, .078, .505, .946), (-1, .078, .505, .946), (-1, .078, .530, .770), (1, .078, .530, .770))],
          [c - n * .028 + X * s * .098 + v * h for s, h in ((1, .094), (-1, .094), (-1, -.094), (1, -.094))]], "graphite", .004)
    cell_bank(c + n * .018, n, v, .166, .152, 5, depth=.034, bars=2)
    for s in (-1, 1):
        a = [c + X * s * .106 + n * e + v * h for e, h in ((-.075, .080), (.034, .078), (.052, .040), (.040, -.060), (-.030, -.094), (-.085, -.040))]
        hull([[p + X * s * o for p in a] for o in (0, .010)], "shell", .0025)
        for e, h in ((-.045, .060), (-.045, -.060)):
            screw(c + X * s * .116 + n * e + v * h, X * s, .0046)
        led(c + X * s * .1165 + n * .018 + v * .030, X * s, "led_red", .0032)
    aerial(V(.055, .455, .945), .30, (.02, .14), r=.0026)


def _head():
    """Hatchet head: a glass wedge under a hard brow, cheeks set so the slits run down to the nose."""
    part("neck", (0, -.52, .845), "body")
    bellows((0, -.545, .845), (0, -.625, .868), .058, 4)
    part("head", (0, -.625, .868), "neck")
    c = V(0, -.62, .868)
    # glass core comes to an upright edge
    hull([[c + V(x, y, z) for x, z in ((0, -h0), (w, -h0 * .6), (w, h1), (0, h1 + .004), (-w, h1), (-w, -h0 * .6))] for y, w, h0, h1 in ((-.02, .060, .040, .040), (-.150, .056, .042, .030), (-.250, .010, .036, -.006))], "glass", .002)
    for s in (-1, 1):
        # brow: overhanging, pitched down to the front
        i0, i1, i2 = c + V(0, .010, .070), c + V(0, -.150, .062), c + V(0, -.300, .006)
        o0, o1 = c + V(s * .066, .010, .046), c + V(s * .078, -.140, .026)
        P = [i0, i1, i2, o1, o0]
        n = (o0 - i0).cross(i1 - i0).normalized()
        n = n if n.z > 0 else -n
        q = sum(P, Vector()) / 5
        hull([[p - Z * .012 for p in P], [p + n * .006 for p in P], [p.lerp(q, .10) + n * .012 for p in P]], "shell", .0025, [slab("y", -.690, .0035)], core="graphite", inset=.004)
        screws([c + V(s * .046, -.012, .066)], n, .0042)
        # cheek: slate wedge under the slit
        ck = [c + V(s * .064, .000, .018), c + V(s * .071, -.130, -.004), c + V(s * .020, -.262, -.026), c + V(s * .018, -.232, -.058), c + V(s * .052, -.110, -.062), c + V(s * .056, .000, -.050)]
        hull([ck, [p + X * s * .012 + V(0, -.004, 0) for p in ck], [p.lerp(sum(ck, Vector()) / 6, .12) + X * s * .017 for p in ck]], "slate", .0025)
        screws([c + V(s * .079, -.022, -.016), c + V(s * .078, -.105, -.034)], X * s, .0042)
        # eyes in the slits: lamp on its left, lens on its right
        e, d = c + V(s * .0395, -.186, .001), V(s * .62, -1, .02)
        if s < 0:
            eye(e, d, .0115)
        else:
            optic(e, d, .0100, depth=.02)
        optic(c + V(s * .0580, -.140, .006), V(s * 1.2, -1, .02), .0070, depth=.015)
        # swept blade aerials
        a = c + V(s * .064, .000, .052)
        hull([[a + V(0, -.040, 0), a + V(s * .005, 0, 0), a + V(0, .030, 0), a + V(-s * .005, 0, 0)], [a + V(s * .022, .105, .070), a + V(s * .0245, .112, .070), a + V(s * .022, .130, .068), a + V(s * .0195, .112, .070)]], "slate", .0010)
    # chin: aiming light and jaw actuator
    beam(c + V(0, -.02, -.054), c + V(0, -.200, -.058), (.062, .030), (.030, .022), "graphite", bevel=.003)
    optic(c + V(0, -.206, -.058), -Y, .0085, depth=.02)


def _gun():
    """Twin gun on a ring that is let into the deck: the yoke stands in the well, not on the back."""
    x, y, z = TUR
    part("body")
    full_ring(TUR - Z * .032, Z, [(.070, 0), (.0965, 0), (.0965, .0345), (.0905, .0375), (.0895, .024), (.070, .024)], "gunmetal", seg=96)
    ring_of(screw, TUR + Z * .0045, Z, .0932, 16, r=.0028)
    part("gun_yaw", (0, y, z), "body")
    lathe([(0, -.012), (.0870, -.012), (.0870, -.002), (.080, .006), (.040, .006), (0, .006)], TUR, Z, "graphite", seg=72, angle=28)
    for i in range(44):                                                         # toothed race, seen in the gap
        a = 2 * math.pi * i / 44
        d = V(math.cos(a), math.sin(a), 0)
        beam(TUR + d * .0855 - Z * .010, TUR + d * .0885 - Z * .010, (.0055, .010), (.0040, .010), "steel", bevel=0)
    g = GUN
    for s in (-1, 1):
        prism([(y - .066, z), (y + .058, z), (y + .044, g.z + .018), (y + .022, g.z + .034), (y - .012, g.z + .034), (y - .036, g.z + .014)], .014, "shell2", at=s * .0695, bevel=.003)
        disc((s * .079, g.y, g.z), X, .022, .010, "graphite")
        screws([V(s * .0765, y + e, z + .014) for e in (-.048, .042)], X * s, .0042)
    beam(V(0, y - .062, z + .010), V(0, y + .052, z + .010), (.126, .012), (.126, .012), "graphite", bevel=.003)
    part("part_gun", g, "gun_yaw")
    limb(g + Y * .118, g - Y * .200, [(0, .050, .036, .5), (.2, .054, .041, .45), (.8, .054, .043, .45), (1, .042, .036, .5)], "shell", gaps=(.74,), bevel=.0035)
    limb(g - Y * .195, g - Y * .32, [(0, .036, .032, .45), (1, .030, .026, .45)], "graphite", bevel=.003)
    for s in (-1, 1):
        barrel(g + V(s * .0175, -.31, 0), -Y, .40, .0125, bore=.0080, brake=True, shroud=(.06, .60, .0165))
        led(g + V(s * .0545, -.105, .0), X * s, "led_red", .003)
    beam(g - Y * .56, g - Y * .578, (.066, .034), (.066, .034), "graphite", bevel=.003)
    beam(g + V(0, .075, .042), g + V(0, -.050, .044), (.060, .008), (.060, .008), "graphite", bevel=.002)
    optic(g + V(0, -.200, .052), -Y, .013, depth=.05)
    beam(g + V(0, -.16, .030), g + V(0, -.06, .030), (.028, .036), (.028, .030), "graphite", bevel=.003)
    # drum magazine behind the breech
    disc(g + V(0, .160, .004), X, .043, .124, "slate", seg=48, bevel=.004)
    for s in (-1, 1):
        ring_of(screw, g + V(s * .062, .160, .004), X * s, .031, 5, r=.0036)


GUN = V(0, -.115, 1.018)


def heel(P, rear):
    """Pins of the ankle ram: on the shank below the knee, and on the heel lever of the paw."""
    d = (P[2] - P[1]).normalized()
    f = X.cross(d)
    f = f if (f.z > 0) == rear else -f                                          # behind the shank in both cases
    a = P[1].lerp(P[2], .24) + f * .064
    b = P[2] + (V(0, .018, .054) if rear else V(0, .050, .018))
    return a, b, f


def _leg(s, pts, name, rear):
    P = [V(p.x * s, p.y, p.z) for p in pts]
    ax = X * s
    r0 = .088 if rear else .080
    home = "hips" if rear else "body"
    part("leg_" + name, P[0], home)
    hub(P[0] + ax * -.012, ax, r0, .110)
    a, b = P[0] + ax * .066, P[1] + ax * -.004
    k = 1.12 if rear else 1.
    d = (b - a).normalized()
    f = d.cross(ax)
    # upper leg: cream shell that ends in a slate cuff over the knee
    limb(a - d * .03, b, [(0, .024, .062 * k, .5), (.22, .034, .084 * k, .5), (.60, .032, .068 * k, .5), (.735, .029, .057, .5)], "shell", up=f, bevel=.0045)
    rod(a.lerp(b, .55), b, .024, "graphite", seg=28)
    limb(a - d * .03, b, [(.752, .030, .056, .5), (.80, .032, .056, .5), (1, .026, .042, .5)], "slate", up=f, bevel=.0035)
    screws([a.lerp(b, .665) + ax * .0315 + f * o for o in (-.034, .034)], ax, .0048)
    screws([a.lerp(b, .03) + ax * .0290 + f * o for o in (-.038, .038)], ax, .0048)
    if name in ("FR", "RL"):
        tick(a.lerp(b, .34) + ax * .0338, ax, d, .012, .060, "mark")
    part("shank_" + name, P[1], "leg_" + name)
    hub(P[1], ax, .054, .086, fins=4)
    d = (P[2] - P[1]).normalized()
    f = d.cross(ax)
    rod(P[1], P[2], .0165, "carbon", seg=28)
    limb(P[1].lerp(P[2], .13), P[1].lerp(P[2], .70), [(0, .021, .036, .5), (.2, .026, .046, .5), (.8, .021, .030, .5), (1, .017, .022, .5)], "shell", up=f, bevel=.0035)
    ha, hb, hf = heel(P, rear)
    lug(ha - hf * .034, ha, ax, .0145, .0105)
    part("paw_" + name, P[2], "shank_" + name)
    hub(P[2], ax, .036, .066, fins=3)
    lug(P[2] + (hb - P[2]) * .30, hb, ax, .0145, .0100)
    rod(P[2], P[3] + Z * .012, .0135, "carbon", seg=24)
    limb(P[2].lerp(P[3], .14 if rear else .28), P[2].lerp(P[3], .80), [(0, .016, .026, .5), (.3, .019, .030, .5), (1, .014, .018, .5)], "slate", up=(P[3] - P[2]).cross(ax), bevel=.003)
    # split foot: two sprung toes and a heel, rubber soles
    q = P[3]
    disc(q + Z * .014, ax, .021, .054, "graphite", seg=32)
    for o in (-1, 1):
        e = V(q.x + o * .024, q.y - .070, .014)
        beam(q + X * o * .014 + Z * .012, e, (.024, .026), (.020, .016), "graphite", bevel=.003)
        beam(e + V(0, .030, -.010), e + V(0, -.014, -.009), (.024, .010), (.020, .008), "rubber", bevel=.002)
        rod(e + V(0, -.006, .002), e + V(0, -.030, -.008), .0055, "steel", r2=.002, seg=12)
    beam(q + Z * .012, q + V(0, .046, -.016), (.028, .022), (.024, .014), "graphite", bevel=.003)
    beam(q + V(0, .022, -.022), q + V(0, .056, -.022), (.026, .010), (.022, .010), "rubber", bevel=.002)
    ram(RAMS, "ram_" + name, "shank_" + name, ha, "paw_" + name, hb, .0100, ax, *((.84, 1.16) if rear else (.84, 1.16)))
    # cable down the inside
    part("leg_" + name)
    loom([P[0] - ax * .03 + V(0, .05, .06), P[0] + ax * .045 + V(0, .10 if rear else .095, .02), P[0].lerp(P[1], .55) + V(-s * -.02, .085 if rear else .075, 0), P[1] + V(0, .050 if not rear else -.045, .02) - ax * .02], n=2, r=.0045, spread=.004, seed=3)


def build():
    RAMS.clear()
    _chest()
    _hips()
    _head()
    _gun()
    for s, k in ((1, "L"), (-1, "R")):
        _leg(s, FRONT, "F" + k, False)
        _leg(s, REAR, "R" + k, True)


def solve(P, name, foot, rear, body=Matrix.Identity(4), lift=0.):
    s = 1 if name[-1] == "L" else -1
    reach(P, ("leg_" + name, "shank_" + name, "paw_" + name), [V(q.x * s, q.y, q.z) for q in (REAR if rear else FRONT)], foot, body, lift)


def about(c, rot):
    return Matrix.Translation(c) @ Euler([RAD(a) for a in rot]).to_matrix().to_4x4() @ Matrix.Translation(-c)


def trunk(P, rot, move, bend_):
    """Sets chest and hips. Returns the matrices the front and the rear legs hang from."""
    pose(P, "body", rot, move)
    pose(P, "hips", bend_)
    for i in range(3):
        pose(P, f"scute_{i}", [a * (i + .8) / 3.6 for a in bend_])
    body = Matrix.Translation(move) @ about(V(0, 0, .82), rot)
    return body, body @ about(WAIST, bend_)


XF, XR = FRONT[3].x, REAR[3].x


def stalk(P):
    """Mid stride, head low, gun up."""
    body, hips = trunk(P, (4, 0, -2), V(0, 0, -.03), (-4, 0, 5))
    solve(P, "FL", (XF, -.560, .035), False, body)
    solve(P, "FR", (-XF, -.250, .035), False, body)
    solve(P, "RL", (XR, .330, .035), True, hips)
    solve(P, "RR", (-XR, .640, .055), True, hips, lift=RAD(22))
    pose(P, "neck", (4, 0, -6))
    pose(P, "head", (3, 0, -12))
    pose(P, "gun_yaw", (0, 0, -10))
    pose(P, "part_gun", (-3, 0, 0))
    link(P, RAMS)


def _sever(P):
    """Left front leg blown off through the upper leg: a ragged stump on the dog, the rest of the leg for the mud."""
    leg = P["leg_FL"]
    a, b = FRONT[0] + X * .066, FRONT[1]
    d = (b - a).normalized()
    at = a.lerp(b, .60)
    stub = leg.copy()                                                           # the lower end stays with the knee
    stub.data = leg.data.copy()
    stub.parent = P["shank_FL"]
    stub.rotation_euler = (0, 0, 0)
    stub.location = FRONT[0] - FRONT[1]
    C.scene.collection.objects.link(stub)
    P["stub_FL"], PIV["stub_FL"] = stub, PIV["leg_FL"]
    rip(P, "leg_FL", at, d, seed=4, jag=.036, n=19, curl=.010, deep=dict(graphite=.045, cablejacket=.05, rubber=.05))
    rip(P, "stub_FL", at + d * .012, -d, seed=9, jag=.026, n=16, curl=.012, deep=dict(graphite=.03))
    return at, d


def hurt(P):
    """Left front leg shot off above the knee: the chest hangs over the gap, it runs on three."""
    at, d = _sever(P)
    body, hips = trunk(P, (11, 13, 3), V(-.045, 0, -.135), (-9, -9, 2))
    for n, foot, rear, m in (("FR", (-XF + .10, -.47, .032), False, body), ("RL", (XR + .03, .36, .030), True, hips), ("RR", (-XR, .60, .032), True, hips)):
        k, q = 1 if n[1] == "L" else -1, REAR if rear else FRONT
        want = aim_ = Vector(foot)
        for _ in range(6):                                                      # the trunk rolls, so the leg is walked on to its mark
            solve(P, n, aim_, rear, m)
            C.view_layer.update()
            d_ = q[3] - q[2]
            aim_ = aim_ + want - P["paw_" + n].matrix_world @ V(d_.x * k, d_.y, d_.z)
    pose(P, "leg_FL", (-34, -6, 0))
    pose(P, "shank_FL", (0, 0, 0))
    pose(P, "paw_FL", (28, 0, 0))
    pose(P, "neck", (-6, -4, 14))
    pose(P, "head", (-8, -6, 14))
    pose(P, "gun_yaw", (0, 0, 16))
    pose(P, "part_gun", (-13, 0, 0))
    lay(P, "shank_FL", (.70, -.60), (20, 88, 24), sink=.046)
    # the blast also took the back half of the shoulder plate
    rip(P, "plate_shoulder_L", V(.15, -.330, .84), V(.05, .9, .10), seed=5, jag=.045, n=22, curl=.020)
    burn(P, ["leg_FL", "stub_FL", "shank_FL"], at, .40)
    burn(P, ["body", "plate_shoulder_L"], V(.15, -.25, .78), .36)
    cables(P, "leg_FL", at - d * .03, d, .19, .0052, 9, 3, 2.6)
    cables(P, "stub_FL", at + d * .03, -d, .15, .0052, 6, 7, 2.2, floor=.010)
    cables(P, "body", V(.150, -.255, .84), V(.9, .5, .2), .10, .0040, 5, 11, 2.)
    scatter((.52, -.52), 18, .55, (.012, .050), seed=6)
    flat_bits()
    link(P, RAMS)
    smoke(world(P, "leg_FL", at - FRONT[0]), .95, .045, .15, (.30, .60), 60.)


def move(P, t, v=2.3, T=.46):
    """Trot: two and two diagonally, half the time on the ground."""
    y = -v * t
    ph = t / T
    bob = .018 * math.sin(4 * math.pi * ph + .6)
    pit = 2.0 * math.sin(4 * math.pi * ph + 1.6) + 2
    rol = 1.6 * math.sin(2 * math.pi * ph)
    d = V(0, y, bob - .035)
    sw = math.sin(2 * math.pi * ph + .5)                                        # the back works with the stride
    body, hips = trunk(P, (pit, rol, 1.5 * sw), d, (-1.5 * pit, -.6 * rol, -5 * sw))
    for n, o in (("FL", 0.), ("RR", .02), ("FR", .5), ("RL", .52)):
        rear = n[0] == "R"
        s = 1 if n[1] == "L" else -1
        q = (REAR if rear else FRONT)[3]
        k = ph - o
        i, f = math.floor(k), k - math.floor(k)
        duty = .5
        hs = v * T * duty / 2                       # half the ground covered in one stance
        y0 = q.y - v * T * (i + o + duty / 2)       # where this foot stands during stance i
        if f < duty:
            fy, fz, lift = y0, 0., 22 * max(0., (f / duty - .72) / .28)
        else:
            g = (f - duty) / (1 - duty)
            e = g - math.sin(2 * math.pi * g) / (2 * math.pi)
            fy, fz = y0 - v * T * e, .13 * math.sin(math.pi * g) ** 1.2
            lift = (22 + 30 * math.sin(math.pi * min(1, g * 1.3))) * (1 - g) ** .7 - 8 * g * (1 - g)
        solve(P, n, (q.x * s, fy, .035 + fz), rear, hips if rear else body, RAD(lift))
    pose(P, "neck", (4 - pit * .7, 0, -8 * math.sin(t * 1.6)))
    pose(P, "head", (3, 0, -14 * math.sin(t * 1.6)))
    pose(P, "gun_yaw", (0, 0, -8 - 22 * math.sin(t * 1.3)))
    pose(P, "part_gun", (-3 - pit * .8, 0, 0))
    link(P, RAMS)


SPEC = dict(floating=False, scale=.6, view=(-.80, -1, .16), view_hurt=(.86, -1, .20), size=1.6, pose=stalk, hurt=hurt, move=move, anim=dict(go=lambda t: V(0, -2.3 * t, 0), extent=11),
            contacts=[(XF, -.58, .07), (-XF, -.27, .07), (XR, .32, .07), (-XR, .62, .07)],
            contacts_hurt=[(-XF + .10, -.50, .07), (XR + .03, .32, .07), (-XR, .58, .07), (.72, -.62, .10), (.80, -.85, .08)])
