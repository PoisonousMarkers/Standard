"""Builds the light version of a mockup by running its own script again with cheaper primitives.
Screws, grooves and small louvres are left out (the pictures carry them), round parts get only the sides they need, small bevels go."""
import sys, math
sys.dont_write_bytecode=True
sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__)),"/root/w/k"]
import bpy, bmesh, numpy as np
from mathutils import Vector, Matrix
import kit, real as R, style_c as SC, style_c_locker as K
V=lambda *a: Vector(a[0]) if len(a)==1 else Vector(a)
def R_ok(q): return q>.03*O.k
class O: k=1; hubbolts=False; fins=1; axle={}; mat={}; coil=6;  tol=.0007; ptol=.0015; tiny=.0145; hub=18; tyre=36; bevel_from=.0045; vent_from=.007; pocket_from=.005; minseg=5; maxseg=44; skip=(); seg=None; finsof=None; cut_from={}; bolt=None; profile=None
MODS=[]
def patch(orig, new):
    n=0
    for m in MODS:
        for k,v in list(vars(m).items()):
            if v is orig: setattr(m,k,new); n+=1
    return n
def segs(r,seg,mat=None):
    """Sides for a radius. O.seg(n, r, material, part) may ask for more or fewer."""
    n=math.pi/math.acos(max(-1,1-min(O.tol/max(r,1e-5),1.9))) if r>O.tol else O.minseg
    n=max(O.minseg,min(seg,O.maxseg,math.ceil(n))); return O.seg(n,r,mat,kit.S.current) if O.seg else n
def thin(P,tol):
    """Douglas-Peucker on a profile"""
    P=[tuple(p) for p in P]
    if len(P)<3: return P
    if P[0]==P[-1]:
        k=max(range(len(P)),key=lambda i:math.dist(P[i],P[0])); a=thin(P[:k+1],tol); b=thin(P[k:],tol); return a[:-1]+b
    a,b=np.array(P[0]),np.array(P[-1]); d=b-a; L=np.linalg.norm(d); q=np.array(P)-a
    e=np.abs(q[:,0]*d[1]-q[:,1]*d[0])/L if L>1e-9 else np.linalg.norm(q,axis=1); k=int(e.argmax())
    return [P[0],P[-1]] if e[k]<=tol else thin(P[:k+1],tol)[:-1]+thin(P[k:],tol)
def square_to(D):
    """A direction that no stretch of a hose runs along: the cross-sections then never twist."""
    D=[d.normalized() for d in D if d.length>1e-7]; best=None
    for i in range(60):
        z=1-2*(i+.5)/60; t=i*2.399963; q=math.sqrt(1-z*z); u=Vector((q*math.cos(t),q*math.sin(t),z)); w=max(abs(u.dot(d)) for d in D)
        if best is None or w<best[0]: best=(w,u)
    return tuple(best[1])
def install(*mods):
    MODS[:]=[kit,R,SC,K,*mods]
    lathe0,rod0,torus0,loft0,finish0,cable0,box0=kit.lathe,kit.rod,kit.torus,kit.loft,R.finish,kit.cable,kit.box
    def lathe(profile,loc,axis,material,seg=32,bevel=0.0,angle=35):
        if material in O.skip: return None
        if O.profile: profile=O.profile(list(profile),kit.S.current)
        p=thin(profile,O.ptol*O.mat.get(material,1)*((O.finsof(kit.S.current) if O.finsof else O.fins) if len(profile)>=36 else 1)); return lathe0(p,loc,axis,material,segs(max(a for a,_ in p),seg,material),0,angle)
    def rod(p1,p2,r,material,r2=None,seg=20,bevel=0.0):
        if (V(p2)-V(p1)).length<O.tiny*.36 and r<O.tiny*.75: return None
        return rod0(p1,p2,r,material,r2,segs(max(r,r2 or 0),seg,material),0)
    box1=R.box
    def rbox(size,loc,material,rot=(0,0,0),bevel=.003): return None if max(size)<O.tiny else box1(size,loc,material,rot=rot,bevel=bevel)
    def disc(loc,axis,r,w,material,seg=40,bevel=.002): a=V(axis).normalized()*w/2; return rod(V(loc)-a,V(loc)+a,r,material,seg=seg)
    def actuator(loc,axis,r,w,body="anodized",face="alu",fins=True):
        c,a=V(loc),V(axis).normalized(); lathe0([(0,-w/2-r*.08),(r*.7,-w/2-r*.08),(r*.9,-w/2),(r,-w*.36),(r,w*.42),(r*.95,w/2),(r*.8,w/2+r*.07),(0,w/2+r*.07)],c,a,body,segs(r,48,body),0,28)
    def hose(pts,r=.009,material="cablejacket",crimp="steel"):
        P=[V(p) for p in pts]; cable(P,r,material)
        for a,b in ((P[0],P[1]),(P[-1],P[-2])): d=(b-a).normalized(); rod0(a-d*r*1.2,a+d*r*3.0,r*1.45,crimp,None,6,0)
    def torus(loc,axis,Q,r,material,seg=40,rseg=10,squash=1.0): return None if material in O.skip and R_ok(Q) else torus0(loc,axis,Q,r,material,max(10,segs(Q,seg,material)),5 if r<.006*O.k else 6,squash)
    def cable(pts,r,material="rubber",res=6):
        P=[Vector(p) for p in pts]; P=[P[0]*2-P[1]]+P+[P[-1]*2-P[-2]]; out=[]
        for i in range(1,len(P)-2):
            a,b,c,d=P[i-1:i+3]
            for k in range(2): t=k/2; out.append(.5*((2*b)+(c-a)*t+(2*a-5*b+4*c-d)*t*t+(3*b-a-3*c+d)*t**3))
        out.append(P[-2]); return loft0([(p,r,r) for p in out],material,seg=5 if r<.007*O.k else 6,axis_up=square_to([b-a for a,b in zip(out,out[1:])]))
    def finish(ob,bevel=.003,seg=2,angle=32):
        ok=bevel>=O.bevel_from and ob.data.materials[0].name.startswith(("shell","tile"))
        return finish0(ob,bevel,1,angle) if ok else ob
    def drop(*cut):
        for c in cut:
            for p in kit.S.parts.values():
                if c in p["objs"]: p["objs"].remove(c)
            bpy.data.objects.remove(c)
    def nothing(*a,**k): return None
    def real_bolt(loc,normal,r=.006,material="gunmetal"):
        """Six-sided head without a bottom, only where O.bolt(part, place, normal, r) says so."""
        if not(O.bolt and O.bolt(kit.S.current,V(loc),V(normal).normalized(),r)): return None
        n=V(normal).normalized(); return rod0(V(loc)-n*r*.1,V(loc)+n*r*.92,r*1.02,material,None,6,0)
    def bolts(pts,normal,r=.006,*a,**k):
        for p in pts: real_bolt(p,normal,r)
    cut0=R.cut
    def cut(ob,*cutters,bevel=.003,op="DIFFERENCE"):
        big=[]
        for c in cutters:
            d=sorted((np.ptp([v.co[i] for v in c.data.vertices]) for i in range(3)))
            m=O.cut_from.get(kit.S.current)
            (drop(c) if (d[0]<m if m else d[0]<.006*O.k or d[1]<.014*O.k) else big.append(c))
        return cut0(ob,*big,bevel=0,op=op) if big else ob
    def _carve(ob,*cutters): K.WAIT.pop(ob.name,None); return cut(ob,*cutters)
    def sunk(*a,**k): return None
    def pocket(obs,at,w,h,depth,normal,up):
        if w*h<O.pocket_from or depth<.007: return
        for i,ob in enumerate(obs): g=.003*(i>0); cut0(ob,plate0(at,w+g,h+g,depth+g+.02,normal,up,"graphite",lift=.02,bevel=0),bevel=0)
    plate0=K.plate
    def plate(at,w,h,t,normal,up,m,lift=0.0,bevel=.003):
        if lift<=.002 and (m!="soot_floor" or w*h<O.pocket_from): return None
        return plate0(at,w,h,t,normal,up,m,lift,0)
    def vent(obs,at,w,h,n,normal,up,depth=.016,lip=.003,rim=.009):
        nn,u,x,_=K._turn(normal,up); at=V(at)
        if w*h<O.vent_from: return
        pocket(obs,at,w+rim*1.2,h+rim*1.2,depth,normal,up)
        plate0(at-nn*(depth-.003),w+rim,h+rim,.002,normal,up,"soot_floor",bevel=0)
        for q in (-1,1):
            plate0(at+x*q*(w+rim)/2,rim,h+rim*2,depth+lip,normal,up,"graphite",lift=lip,bevel=0); plate0(at+u*q*(h+rim)/2,w+.002,rim,depth+lip,normal,up,"graphite",lift=lip,bevel=0)
        k,a=h/n,math.radians(35); ch=min(k*.60/math.sin(a),depth*.86/math.cos(a)); d=nn*math.cos(a)-u*math.sin(a)
        for i in range(n):
            q=at+u*((i+.5)*k-h/2)-nn*(depth*.44); kit.beam(q-x*(w/2+.001),q+x*(w/2+.001),(ch,max(.0028,k*.2)),(ch,max(.0028,k*.2)),"graphite",up=d.cross(x),bevel=0)
    def optic(loc,direction,r,depth=None,material="anodized"):
        d=V(direction).normalized(); h=depth or r*1.6; return lathe0([(r,-h),(r,0),(r*.72,-r*.1),(0,-r*.1)],loc,d,material,seg=10)
    def spring(a,b,R_,r,turns,m="steel"):
        fr,L_=kit.frame(a,b),(V(b)-V(a)).length; n=O.coil; k=int(turns*n)
        loft0([(fr@Vector((R_*math.cos(i*math.tau/n),R_*math.sin(i*math.tau/n),L_*i/k)),r*1.12,r*1.12) for i in range(k+1)],m,seg=4,axis_up=tuple(V(b)-V(a)))
    def airless(loc,side,r,w,spokes=22):
        c,a=V(loc),Vector((side,0,0)); m=kit.frame(c,c+a); m3=m.to_3x3(); T=2*math.pi
        lathe0([(r*.83,-w/2),(r*.970,-w/2),(r*.988,0),(r*.970,w/2),(r*.83,w/2),(r*.83,-w/2)],c,a,"rubber",seg=O.tyre,angle=30)
        n=40
        for i in range(8):                       # 8 of the 40 lugs, copied five times round after the pictures are made
            for s in (-1,1):
                t=T*(i+(.0 if s>0 else .5))/n; u,tan=Vector((math.cos(t),math.sin(t),0)),Vector((-math.sin(t),math.cos(t),0))
                kit.beam(m@(u*r*.987+Vector((0,0,s*w*.03))),m@(u*r*.965+tan*r*.055+Vector((0,0,s*w*.49))),(r*.075,r*.045),(r*.085,r*.05),"rubber",up=m3@u,bevel=0)["rep"]="lug"
        O.ncopy=dict(lug=5,spoke=next(q for q in (4,3,2) if spokes%q==0)); O.axle[kit.S.current]=(tuple(c),tuple(a)); bm=bmesh.new()
        for i in range(spokes//O.ncopy["spoke"]):
            t=T*i/spokes; L=[]; pol=((r*.50,0),(r*.62,.13),(r*.73,.13),(r*.835,0)); hw=w*.4; ht=r*.008
            P=[Vector((q*math.cos(t+e),q*math.sin(t+e),0)) for q,e in pol]
            for j,p in enumerate(P):
                d=(P[min(j+1,3)]-P[max(j-1,0)]).normalized(); nn=Vector((-d.y,d.x,0))
                L.append([bm.verts.new(m@(p+nn*b*ht+Vector((0,0,z*hw)))) for z,b in ((-1,-1),(1,-1),(1,1),(-1,1))])
            bm.faces.new(L[0]); bm.faces.new(L[-1])
            for x,y in zip(L,L[1:]):
                for q in range(4): bm.faces.new((x[q],x[(q+1)%4],y[(q+1)%4],y[q]))
        kit._finish(bm,"polymer")["rep"]="spoke"
        q,h=r*.47,w*.96                          # hub and its ring are one body, so no two walls lie on each other
        lathe0([(0,-h/2-q*.08),(q*.7,-h/2-q*.08),(q*.7,-h/2),(q*.92,-h/2),(q,-w*.44),(r*.52,-w*.44),(r*.52,w*.44),(q,w*.44),(q*.99,w*.385),(q*.95,h/2),(q*.8,h/2),(q*.8,h/2+q*.07),(0,h/2+q*.07)],c,a,"graphite",seg=O.hub)
        if O.hubbolts:                           # one of the ten heads on the hub, turned round afterwards
            b=c+a*(h/2+q*.068)+m3@Vector((q*.64,0,0)); rod0(b,b+a*q*.062,q*.066,"anodized",None,6,0)["rep"]="bolt"; O.ncopy["bolt"]=10
    for o,n in ((kit.lathe,lathe),(kit.rod,rod),(kit.torus,torus),(kit.cable,cable),(R.box,rbox),(R.disc,disc),(R.actuator,actuator),(R.hose,hose),(R.finish,finish),(R.cut,cut),(K._carve,_carve),(K.sunk,sunk),(K.pocket,pocket),(K.plate,plate),(K.vent,vent),(R.optic,optic),(K.spring,spring),(SC.airless,airless),(R.screw,real_bolt),(SC.screws,bolts),(R.hexbolt,real_bolt),(SC.led,nothing)): patch(o,n)

def cull(objs, eps=.00015):
    """Removes faces that lie completely inside another closed shell of the same piece: nobody can ever see them."""
    from mathutils.bvhtree import BVHTree
    T=[]
    for o in objs:
        v=[x.co.copy() for x in o.data.vertices]; T.append((o,BVHTree.FromPolygons(v,[p.vertices[:] for p in o.data.polygons]),np.min(v,axis=0),np.max(v,axis=0)))
    dirs=[Vector((.577,.211,.789)).normalized(),Vector((-.37,.83,-.42)).normalized(),Vector((.13,-.91,.39)).normalized()]
    def inside(t,p):
        k=0
        for d in dirs:
            q=p.copy(); n=0
            while n<60:
                h=t.ray_cast(q,d)
                if h[0] is None: break
                n+=1; q=h[0]+d*2e-6
            k+=n&1
        return k==3 and t.find_nearest(p)[3]>eps
    gone=0; before=0
    for o,_,lo,hi in T:
        bm=bmesh.new(); bm.from_mesh(o.data); bmesh.ops.triangulate(bm,faces=bm.faces); before+=len(bm.faces); near=[(t,a,b) for q,t,a,b in T if q is not o and (a<hi).all() and (b>lo).all()]; kill=[]
        for f in bm.faces:
            c=[v.co for v in f.verts]; S=[c[0]*(i/6)+c[1]*(j/6)+c[2]*((6-i-j)/6) for i in range(7) for j in range(7-i)]
            # every sample has to be inside one and the same shell, or a gap between two could show
            if any(all((np.array(p)>a).all() and (np.array(p)<b).all() for p in S) and all(inside(t,p) for p in S) for t,a,b in near): kill.append(f)
        bmesh.ops.delete(bm,geom=kill,context="FACES"); gone+=len(kill); bm.to_mesh(o.data); bm.free()
    return before,gone
def cull2(objs, n=700, m=14, again=6000):
    """Removes faces that cannot be seen from outside the piece, whatever the direction: rays from several points of each face never get out."""
    from mathutils.bvhtree import BVHTree
    VV,FF,own=[],[],[]
    for o in objs:
        b=len(VV); VV+=[v.co.copy() for v in o.data.vertices]; FF+=[[b+i for i in p.vertices] for p in o.data.polygons]
    T=BVHTree.FromPolygons(VV,FF); rng=np.random.default_rng(3); d=rng.normal(size=(n,3)); d/=np.linalg.norm(d,axis=1,keepdims=True); gone=0
    for o in objs:
        bm=bmesh.new(); bm.from_mesh(o.data); kill=[]
        for f in bm.faces:
            no=np.array(f.normal); v=[np.array(x.co) for x in f.verts]; w=rng.dirichlet([1.]*len(v),m+int(f.calc_area()/2e-4)); S=(w@np.array(v))*.96+np.mean(v,axis=0)*.04
            free=False
            for i in range(max(n,3*len(S))):
                x=d[i%n]; x=x if x@no>0 else -x
                if T.ray_cast(Vector(S[i%len(S)]+no*2e-4),Vector(x),4.0)[0] is None: free=True; break
            if not free: kill.append((f,no,v))
        # a second, much closer look at the ones about to go: a sliver behind a gap would show as a black nick
        d2=rng.normal(size=(again,3)); d2/=np.linalg.norm(d2,axis=1,keepdims=True); sure=[]
        for f,no,v in kill:
            S=(rng.dirichlet([.6]*len(v),97)@np.array(v))*.985+np.mean(v,axis=0)*.015+no*1e-4; X=np.where((d2@no)[:,None]>0,d2,-d2)
            if all(T.ray_cast(Vector(S[i%97]),Vector(X[i]),4.0*max(1,O.k))[0] is not None for i in range(again)): sure.append(f)
        kill=sure; bmesh.ops.delete(bm,geom=kill,context="FACES"); gone+=len(kill); bm.to_mesh(o.data); bm.free()
    return gone
