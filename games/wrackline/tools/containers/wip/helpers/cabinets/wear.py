# ------------------------------------------------------------------------------------------------ what hands and boots have left
def smudge(seed=1):
    """Where hands have been for years."""
    r = random.Random(seed)
    im = Image.new("L", (256, 256), 0)
    d = ImageDraw.Draw(im)
    for _ in range(26):
        x, y, q = r.gauss(128, 30), r.gauss(128, 38), r.uniform(10, 34)
        d.ellipse([x - q, y - q * 1.3, x + q, y + q * 1.3], fill=r.randrange(60, 170))
    return im.filter(ImageFilter.GaussianBlur(16))


def scuffs(seed=1, n=26, lean=0.0):
    """Scrapes of boots and trolleys."""
    r = random.Random(seed)
    im = Image.new("L", (512, 256), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, y, L, a = r.gauss(256, 110), r.gauss(140, 45), r.uniform(20, 130), r.gauss(lean, .28)
        q = [(x + math.cos(a) * L * t, y + math.sin(a) * L * t + 7 * math.sin(t * 2.4 + x)) for t in (0, .25, .5, .75, 1)]
        d.line(q, fill=r.randrange(90, 230), width=r.choice((1, 1, 2, 2, 3, 6)))
    return im.filter(ImageFilter.GaussianBlur(.8))


def streaks(seed=1, n=60):
    """What years of rain have washed down from an edge above."""
    r = random.Random(seed)
    im = Image.new("L", (512, 512), 0)
    d = ImageDraw.Draw(im)
    for _ in range(n):
        x, w = r.triangular(0, 512), r.choice((2, 3, 5, 9, 16))
        L, f = 512 * r.random() ** 2.2, r.randrange(50, 190)
        for i in range(16):
            d.line([(x + r.uniform(-1, 1), L * i / 16), (x + r.uniform(-1, 1), L * (i + 1) / 16)], fill=int(f * (1 - i / 16)), width=w)
    return im.filter(ImageFilter.GaussianBlur(2))


def wire(pts, r, material, res=3, seg=4):
    """A thin cable through the points."""
    P = [Vector(p) for p in pts]
    P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]):
        out += [.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for t in (k / res for k in range(res))]
    out.append(P[-2])
    runs = [(b - a).normalized() for a, b in zip(out, out[1:])]
    up = min((V(1, .13, .21), V(.13, 1, .21), V(.13, .21, 1)), key=lambda u: max(abs(u.normalized().dot(d)) for d in runs))   # or it would twist
    ob = kit.loft([(p, r, r) for p in out], material, seg=seg, axis_up=up)
    ob.data.set_sharp_from_angle(angle=math.pi)
    return ob


def lead(a, b, out, into, r, material, n=8, seg=5):
    """A wire in one smooth curve: it leaves `a` along `out` and comes to `b` along `into`. How long those are is how far it holds its way."""
    a, b, c, d = Vector(a), Vector(b), Vector(a) + Vector(out), Vector(b) - Vector(into)
    pts = [a * (1 - t) ** 3 + c * 3 * t * (1 - t) ** 2 + d * 3 * t * t * (1 - t) + b * t ** 3 for t in (i / n for i in range(n + 1))]
    ob = kit.loft([(p, r, r) for p in pts], material, seg=seg, axis_up=(.13, 1, .06))
    ob.data.set_sharp_from_angle(angle=math.pi)
    return ob


def _ring(at, t, r=.0062, out=.0120, material="steel"):
    """An eye of flat steel, its hole along x."""
    lathe([(r, -t / 2), (out - .0006, -t / 2), (out, -t / 2 + .0006), (out, t / 2 - .0006), (out - .0006, t / 2), (r, t / 2), (r, -t / 2)], at, (1, 0, 0), material, seg=14, angle=40)


def _rag(at, rx, ry, h, seed):
    """Cloth dropped in a heap."""
    bm = bmesh.new()
    n, m = 9, 22
    rows = [[bm.verts.new((at[0], at[1], at[2] + h))]]
    for i in range(1, n + 1):
        q, row = i / n, []
        for j in range(m):
            a = 2 * math.pi * j / m
            f = 1 + .22 * math.sin(3 * a + seed) + .14 * mnoise.noise(V(math.cos(a) * 2, math.sin(a) * 2, seed))
            fold = abs(mnoise.noise(V(q * 1.7 * math.cos(a), q * 1.7 * math.sin(a), seed * 2.1)))
            row.append(bm.verts.new((at[0] + rx * q * f * math.cos(a), at[1] + ry * q * f * math.sin(a), at[2] + h * (1 - q ** 2.6) * (.35 + 2.4 * fold) + (.004 if i < n else 0))))
        rows.append(row)
    for a, b in zip(rows, rows[1:]):
        for j in range(m):
            q = (j + 1) % m
            bm.faces.new([a[0], b[j], b[q]] if len(a) == 1 else [a[j], b[j], b[q], a[q]])
    kit._finish(bm, "cloth", angle=70)


def _loose_face(bm, material):
    """kit._finish would turn a single face as it likes."""
    me = D.meshes.new("m")
    bm.to_mesh(me)
    bm.free()
    me.materials.append(kit.mat(material))
    ob = D.objects.new("o", me)
    C.scene.collection.objects.link(ob)
    S.parts[S.current]["objs"].append(ob)


def _screw(x, y, z, r, material="steel"):
    """The head of a small screw that looks at the viewer."""
    bm = bmesh.new()
    ring = [bm.verts.new((x + r * math.cos(a), y, z + r * math.sin(a))) for a in (math.pi * k / 4 for k in range(8))]
    f = bm.faces.new(ring)
    f.normal_update()
    if f.normal.y > 0:
        f.normal_flip()
    _loose_face(bm, material)


def _nut(at, r, material="zinc"):
    rod(at, Vector(at) + V(0, -r * .8, 0), r, material, seg=6)


def _leaf(at, size, normal, material):
    """One face: a slit, or a mark on something small."""
    n = Vector(normal)
    a, b = (V(0, 0, 1) if abs(n.x) > .5 else V(1, 0, 0)) * size[0] / 2, V(0, 1, 0) * size[1] / 2
    bm = bmesh.new()
    f = bm.faces.new([bm.verts.new(Vector(at) + q) for q in (-a - b, a - b, a + b, b - a)])
    f.normal_update()
    if f.normal.dot(n) < 0:
        f.normal_flip()
    _loose_face(bm, material)


