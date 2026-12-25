"""Solids of the reference hull and turret, drawn in by a distance: they give plates their thickness and the frame its shape."""
import sys; sys.path[:0]=["/root/work/gk","/root/work/drover"]
from gk import *
from gk import _new
import mats

def offset(P, d):
    """Convex outline, counter-clockwise, moved inwards by d."""
    n=len(P); L=[]
    for i in range(n):
        a,b=np.array(P[i]),np.array(P[(i+1)%n]); t=(b-a)/np.linalg.norm(b-a); nrm=np.array([-t[1],t[0]]); L.append((a+nrm*d,t))
    out=[]
    for i in range(n):
        (p,t),(q,u)=L[i-1],L[i]; A=np.array([t,-u]).T
        s=np.linalg.solve(A,q-p)[0]; out.append(p+t*s)
    return out
def rings_solid(rings, d, name, mat, dy=None):
    """rings: [(y, outline in x,z counter-clockwise seen from -Y)]"""
    dy=d if dy is None else dy
    bm=bmesh.new(); V=[]
    for k,(y,P) in enumerate(rings):
        y+= dy if k==0 else -dy if k==len(rings)-1 else 0
        V.append([bm.verts.new((q[0],y,q[1])) for q in offset(P,d)])
    n=len(V[0]); bm.faces.new(V[0]); bm.faces.new(V[-1][::-1])
    for a,b in zip(V,V[1:]):
        for i in range(n):
            j=(i+1)%n; bm.faces.new((a[i],b[i],b[j],a[j]))
    return _new(name,bm,mat)
def mir(h):  # x>0 half from bottom to top -> closed counter-clockwise
    return h+[(-x,z) for x,z in reversed(h) if x>1e-6]
HALF=[(.15,.725),(.245,.80),(.265,.87),(.255,.925),(.175,1.02),(0,1.03)]
def hring(y,sw,zs,zo=0): return (y,[(x*sw,.87+(z-.87)*zs+zo) for x,z in mir(HALF)])
HR=[hring(-.66,.62,.42,-.01),hring(-.60,.82,.70),hring(-.36,1,1),hring(.36,1,1),hring(.56,.93,.90),hring(.62,.84,.76)]
TH=[(.105,1.066),(.150,1.125),(.150,1.180),(.095,1.270),(0,1.275)]
def tring(y,sw,z0,z1): return (y,[(x*sw,z0+(z-1.066)/.209*(z1-z0)) for x,z in mir(TH)])
TR=[tring(-.40,.66,1.105,1.225),tring(-.34,.82,1.085,1.245),tring(-.10,1,1.066,1.275),tring(.26,1,1.066,1.275),tring(.38,.80,1.080,1.235),tring(.43,.58,1.10,1.205)]
def hull_in(d, band, mat, name="h"):
    """Hull drawn in by d, in the dark band by `band` more."""
    a=rings_solid(HR,d,name,mat)
    if band:
        b=box((-.4,-.8,.845),(.4,.8,.899),mat); boo(b,rings_solid(HR,d+band,"x",mat),"DIFFERENCE"); boo(a,b,"DIFFERENCE")
    return a
def turret_in(d, mat, name="t"): return rings_solid(TR,d,name,mat)
def union(obs,name):
    a=obs[0]
    for o in obs[1:]: boo(a,o,"UNION")
    a.name=name; return a
def tube(pts, r, mat, seg=10, name="tube"):
    """Round tube through points, closed ends."""
    P=[Vector(p) for p in pts]; bm=bmesh.new(); R=[]; up=None
    for i,p in enumerate(P):
        t=((P[i+1]-p).normalized() if i<len(P)-1 else Vector()) + ((p-P[i-1]).normalized() if i else Vector()); t.normalize()
        if up is None: up=t.orthogonal().normalized()
        up=(up-t*up.dot(t)).normalized(); w=t.cross(up)
        rr=r[i] if isinstance(r,(list,tuple)) else r
        R.append([bm.verts.new(p+(up*math.cos(a)+w*math.sin(a))*rr) for a in [2*math.pi*k/seg for k in range(seg)]])
    bm.faces.new(R[0][::-1]); bm.faces.new(R[-1])
    for a,b in zip(R,R[1:]):
        for k in range(seg): bm.faces.new((a[k],a[(k+1)%seg],b[(k+1)%seg],b[k]))
    return _new(name,bm,mat)
def smooth(pts, n=4):
    """Catmull-Rom through points."""
    P=[Vector(p) for p in pts]; P=[2*P[0]-P[1]]+P+[2*P[-1]-P[-2]]; out=[]
    for i in range(1,len(P)-2):
        a,b,c,d=P[i-1:i+3]
        for k in range(n):
            t=k/n; out.append(.5*((2*b)+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
    return out+[P[-2]]
def tbox(lo,hi,mat,rot=None,at=None):
    o=box(lo,hi,mat)
    if rot is not None: o.data.transform(Matrix.Translation(at)@rot@Matrix.Translation(-Vector(at)))
    return o
