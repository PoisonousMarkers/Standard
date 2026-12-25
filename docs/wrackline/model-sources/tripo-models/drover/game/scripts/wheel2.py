"""The Drover's wheel after the reference: stepped lugs, thin spokes with two knees, a sunk flange with ten bolts and a cap.
build(True) gives the version that is baked, build(False) the light one; both come from the same numbers."""
import sys; sys.path[:0]=["/root/work/gk","/root/work/drover"]
import bpy
from parts import *
from gk import _new
from details import muddy
C=(.5998,-.67,.25); TAU=2*math.pi; N=38; LEAN=-3.4*math.pi/180
P=TAU/N
def at(h,r,a): return (C[0]+h,C[1]+r*math.cos(a),C[2]+r*math.sin(a))
def tyre(dense):
    bm=bmesh.new(); M=6 if dense else 1
    # one lug: a steep front, a top that falls back a little, a short floor.  (part of the pitch, 1 = top, 0 = floor)
    S=[(0.,0.),(.055,1.),(.70,.84),(.88,0.)] if dense else [(0.,0.),(.07,1.),(.745,.84)]
    def angles():
        out=[]
        for k in range(N):
            for i,(u,t) in enumerate(S):
                u2,t2=S[(i+1)%len(S)]; u2+=(i==len(S)-1)
                for m in range(M): f=m/M; out.append(((k+u+(u2-u)*f)*P,t+(t2-t)*f))
        return out
    A=angles()
    def ring(top,floor,shift):
        """top, floor: (h, r)"""
        return [bm.verts.new(at(floor[0]+(top[0]-floor[0])*t,floor[1]+(top[1]-floor[1])*t,a+shift)) for a,t in A]
    def even(h,r,n,s): return [bm.verts.new(at(h,r,(k+.5)*TAU/n+s)) for k in range(n)]
    def band(a,b,turn):
        n=len(a)
        for i in range(n):
            q=(a[i],a[(i+1)%n],b[(i+1)%n],b[i]); bm.faces.new(q if turn else q[::-1])
    def zip_(a,b,turn):
        """rings with different numbers of points"""
        an=lambda v:math.atan2(v.co.z-C[2],v.co.y-C[1])
        a=sorted(a,key=an); b=sorted(b,key=an); na,nb=len(a),len(b); i=j=0
        A_=lambda i:an(a[i%na])+TAU*(i//na); B_=lambda j:an(b[j%nb])+TAU*(j//nb)
        while i<na or j<nb:
            if j>=nb or (i<na and A_(i+1)<=B_(j+1)): q=(a[i%na],a[(i+1)%na],b[j%nb]); i+=1
            else: q=(a[i%na],b[(j+1)%nb],b[j%nb]); j+=1
            bm.faces.new(q if turn else q[::-1])
    mid=ring((0,.2500),(0,.2415),LEAN); inner={}
    n2=96 if dense else N
    for s in (1,-1):
        t=s<0
        sh=ring((s*.0575,.2478),(s*.0575,.2392),0); si=ring((s*.0672,.2385),(s*.0628,.2335),.0); lo_=ring((s*.0664,.2275),(s*.0640,.2275),.0) if dense else None
        band(mid,sh,t); band(sh,si,t); last=si
        if dense: band(si,lo_,t); last=lo_
        R=[(s*.0640,.2240),(s*.0645,.2150),(s*.0630,.2100),(s*.0600,.2085)] if dense else [(s*.0640,.2280),(s*.0640,.2090)]
        for i,(h,r) in enumerate(R):
            e=even(h,r,n2,0); zip_(last,e,t) if i==0 else band(last,e,t); last=e
        inner[s]=last
    a,b=inner[1],inner[-1]; band(a,b,False)
    if bm.calc_volume(signed=True)<0: bmesh.ops.reverse_faces(bm,faces=bm.faces)
    return _new("tyre",bm,muddy("tyre",.40))
# middle line of a spoke (radius, degrees) as Tripo had it from the reference, thickness in metres
SP=[(.1235,1.2,.0062),(.1385,4.3,.0040),(.1560,7.3,.0044),(.1800,5.8,.0040),(.1960,1.9,.0042),(.2105,0.,.0066)]
def spokes(dense):
    bm=bmesh.new(); st=SP if dense else [SP[0],SP[2],SP[3],SP[5]]
    for k in range(22):
        L=[]
        for r,d,w in st:
            a=math.radians(d)+k*TAU/22; u=w/2/r
            L.append([bm.verts.new(at(h,r,a+x)) for h,x in ((-.046,-u),(.046,-u),(.046,u),(-.046,u))])
        bm.faces.new(L[0]); bm.faces.new(L[-1][::-1])
        for a,b in zip(L,L[1:]):
            for i in range(4): bm.faces.new((a[i],b[i],b[(i+1)%4],a[(i+1)%4]))
    bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
    return _new("spokes",bm,muddy("spoke",.30))
OUT=[(0,.0752),(.0365,.0752),(.0400,.0728),(.0400,.0605),(.0955,.0605),(.0968,.0540),(.1010,.0540),(.1010,.0655),(.1035,.0682),(.1165,.0682),(.1200,.0650),(.1262,.0440)]
INN_=[(.1262,-.0440),(.1200,-.0600),(.1110,-.0595),(.1040,-.0485),(.1000,-.0485),(.0850,-.0672),(.0770,-.0740),(0,-.0745)]
def hub(dense):
    n=128 if dense else 24
    if dense:
        pr=[(0,.0748),(.0330,.0748),(.0345,.0752),(.0375,.0752),(.0392,.0745),(.0400,.0728),(.0400,.0620),(.0412,.0606),(.0490,.0606),(.0500,.0598),(.0520,.0598),(.0530,.0606),(.0948,.0606),(.0958,.0598),(.0964,.0545),(.0972,.0538),(.1006,.0538),(.1010,.0550),(.1010,.0660),(.1022,.0678),(.1040,.0682),(.1090,.0682),(.1096,.0675),(.1112,.0675),(.1118,.0682),(.1165,.0682),(.1185,.0674),(.1200,.0650),(.1235,.0530),(.1245,.0522),(.1255,.0500),(.1262,.0440),
            (.1262,-.0440),(.1216,-.0588),(.1195,-.0598),(.1118,-.0592),(.1100,-.0575),(.1050,-.0490),(.1025,-.0486),(.0860,-.0672),(.0780,-.0740),(0,-.0746)]
    else: pr=OUT+INN_
    g,f=muddy("graphite",.25),muddy("inner",.20)
    a=lathe(pr,C,(1,0,0),g,n,"hub")
    if dense:                                              # the sunk flange is darker
        a.data.materials.append(f)
        for p in a.data.polygons:
            c=p.center; r=math.hypot(c.y-C[1],c.z-C[2]); h=c.x-C[0]
            if .0402<r<.0966 and .0530<h<.0615: p.material_index=1
    B=[]
    for k in range(10):
        t=TAU*(k+.5)/10; p=Vector(at(.0600,.0700,t))
        if dense: B+=[cyl(.0088,p,p+Vector((.0022,0,0)),g,24),cyl(.0066,p,p+Vector((.0060,0,0)),muddy("steel",.12),6)]
    return [a]+B
def build(dense):
    a=[tyre(dense),spokes(dense)]
    if dense:
        for o,w in ((a[0],.0011),(a[1],.0006)):
            m=o.modifiers.new("b","BEVEL"); m.width=w; m.segments=2; m.limit_method="ANGLE"; m.angle_limit=math.radians(28); only(o); bpy.ops.object.modifier_apply(modifier="b")
    o=a+hub(dense)
    for q in o:
        b=bm_of(q); bmesh.ops.triangulate(b,faces=b.faces); b.to_mesh(q.data); b.free()
    return o
if __name__=="__main__":
    import shot; fresh()
    hi=build(True); lo=build(False); print("X light",sum(len(o.data.polygons) for o in lo),"dense",sum(len(o.data.polygons) for o in hi),[(o.name,stat(o)["open"]) for o in lo[:3]+hi[:3]])
    c=flat_material("cl","#8A8A88",.5)
    L=[]; shot.setup(14,.6,3.0,(-.5,.6,-.6))
    from light import shade
    for o in lo: shade(o,34)
    V=[((1.55,-1.35,.62),(.60,-.67,.25),75),((1.6,-.67,.25),(.60,-.67,.25),62)]
    for j,(S,O) in enumerate(((hi,lo),(lo,hi))):
        for o in S: o.hide_render=False
        for o in O: o.hide_render=True
        for i,(l,t,f) in enumerate(V): shot.shot(f"/tmp/w{j}{i}.jpg",l,t,f,(900,900)); L.append(f"/tmp/w{j}{i}.jpg")
    shot.sheet(L,"/home/user/v/wheel2.jpg",2)
