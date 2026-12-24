def facet(pts, t, at, material, normal="-y", ch=.005, holes=(), bevel=.0012):
    """A plate of any outline, its edge planed off to a flat chamfer. `at`: where its back lies; u to the right of whoever looks at it."""
    n = len(pts)
    P = [Vector(p) for p in pts]
    if sum(a.x * b.y - b.x * a.y for a, b in zip(P, P[1:] + P[:1])) < 0:
        P.reverse()
    small = []
    for i, p in enumerate(P):
        d1, d2 = (p - P[i - 1]).normalized(), (P[(i + 1) % n] - p).normalized()
        n1, n2 = Vector((-d1.y, d1.x)), Vector((-d2.y, d2.x))
        m = (n1 + n2).normalized()
        small.append(p + m * ch / m.dot(n1))
    bm = bmesh.new()
    loops = [[bm.verts.new((p.x, y, p.y)) for p in ring] for ring, y in ((P, 0), (P, ch - t), (small, -t))]
    bm.faces.new(loops[0])
    bm.faces.new(loops[-1])
    for a, b in zip(loops, loops[1:]):
        for i in range(n):
            bm.faces.new((a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]))
    ob = kit._finish(bm, material)
    if holes:
        cut(ob, *[kit.prism(h, t * 4, material, axis="y", bevel=0) for h in holes], bevel=0)
    ob.data.transform(Matrix.Translation(at) @ TURN[normal])
    return finish(ob, bevel, seg=1) if bevel else ob


