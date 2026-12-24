p='/home/user/standard/games/wrackline/tools/containers/steelbox.py'
s=open(p).read()
i=s.index("# ------------------------------------------------------------------------------------------------ plates that stand"); 
h,c=s[:i],s[i:]
def r(a,b,n=1):
    global c
    assert c.count(a)>=1,a
    c=c.replace(a,b) if n==0 else c.replace(a,b,n)
r('''    """panel() with its back on `at` instead of its middle."""
    return panel(o, t, Vector(at) + TURN[normal].to_3x3() @ V(0, -t / 2, 0), material, normal, bevel, holes)
''','''    """A thick plate of any outline with its back on `at`, chamfered all round. holes: outlines cut through it."""
    ob = kit.prism(o, t, material, axis="y", bevel=0)
    cuts = [kit.prism(q, t * 4, material, axis="y", bevel=0) for q in holes]
    if cuts:
        cut(ob, *cuts, bevel=0)
    ob.data.transform(Matrix.Translation((0, -t / 2, 0)))
    return finish(on(at, normal, ob), bevel, seg=1)


def stud(at, normal, r=.0085, material="zinc", stains="paint"):
    """A hexagon bolt on its washer with few triangles, for there are a hundred of them."""
    at, n = Vector(at), Vector(normal).normalized()
    drip(at, n, r * .7, stains)
    disc(at + n * .0008, n, r * 1.55, .0016, material, seg=10, bevel=0)
    kit.rod(at + n * .0016, at + n * r * .72, r, material, r2=r * .93, seg=6)


def studs(places, at, normal="-y", r=.0085, material="zinc", stains="paint"):
    m = Matrix.Translation(at) @ TURN[normal]
    for u, v in places:
        stud(m @ V(u, 0, v), TURN[normal].to_3x3() @ V(0, -1, 0), r, material, stains)
''')
r('material, at=(u, 0, v), bevel=bevel, face="-y"))','material, at=(u, 0, v), bevel=bevel, seg=1, face="-y"))')
c=c.replace(' bolts(',' studs(').replace(' bolt(',' stud(')
r('''    cut(ob, *(kit.prism(slot((i - (n - 1) / 2) * pitch, 0, pitch * .46, h - .044, lean), .05, "slot", axis="y", bevel=0) for i in range(n)), bevel=.0015)''','''    cut(ob, *(kit.prism(slot((i - (n - 1) / 2) * pitch, 0, pitch * .46, h - .044, lean), .05, "slot", axis="y", bevel=0) for i in range(n)), bevel=0)
    finish(ob, .0016, seg=1)''')
r('    cut(ob, *cuts, bevel=.0030)','    finish(cut(ob, *cuts, bevel=0), .0030, seg=1)')
r('''axis="y", at=s * FY, bevel=0) for px in (-.52, .52)), bevel=.0035)''','''axis="y", at=s * FY, bevel=0) for px in (-.52, .52)), bevel=0)
        finish(rail, .0035, seg=1)''')
r('for i in range(11)), bevel=.0020)','for i in range(11)), bevel=0)')
r('LINER, "-x" if s > 0 else "+x", ramp=.016)','LINER, "-x" if s > 0 else "+x", ramp=.016, bevel=0)')
r('(0, SY - .030, 0), LINER, "-y", ramp=.016)','(0, SY - .030, 0), LINER, "-y", ramp=.016, bevel=0)')
r('at=(x, cy, 0), bevel=.003)','at=(x, cy, 0), bevel=0)')
r('seg=22, rseg=6)','seg=18, rseg=5)')
open(p,'w').write(h+c)
