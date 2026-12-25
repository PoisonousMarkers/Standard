"""Crisp parts in place of Tripo's melted ones. Each detail is a pair: dense for the pictures (dh_<piece>_n), light for the game (dl_<piece>_n, may be missing).
Also: ironing of grooves and spots, paint that follows the shape instead of Tripo's blurred picture."""
from parts import *
from gk import _new
from mats import own, weigh, WEIGHTS, G, shared, paint_nodes, close
import mats, json
V=Vector; NUM={}
def keepas(kind,piece,o):
    k=(kind,piece); NUM[k]=NUM.get(k,0)+1; o.name=f"{kind}_{piece}_{NUM[k]}"; o["piece_of"]=piece; o["kind"]=kind; return o
def put(piece,dense,light=None):
    if dense: keepas("dh",piece,join(dense,"x") if isinstance(dense,list) else dense)
    if light: keepas("dl",piece,join(light,"x") if isinstance(light,list) else light)
def muddy(name,mud):
    key=f"own_{name}_mud{mud}"
    if key in D.materials: return D.materials[key]
    m=D.materials.new(key); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear(); g=G(nt)
    o,b=g.N("ShaderNodeOutputMaterial"),g.N("ShaderNodeBsdfPrincipled"); g.L(b.outputs[0],o.inputs[0]); mats.SC=.9
    close(m,g,b,*paint_nodes(g,shared(g),name,0,mud)); bv=g.N("ShaderNodeBevel"); bv.samples=8; bv.inputs[0].default_value=.0016; g.L(bv.outputs[0],b.inputs["Normal"]); return m
# ------------------------------------------------------------------ paint and ironing
def layer(ob,n,a=None):
    d=ob.data.color_attributes[n].data
    if a is None: a=np.empty(len(ob.data.vertices)*4,np.float32); d.foreach_get("color",a); return a.reshape(-1,4)
    d.foreach_set("color",a.astype(np.float32).ravel())
def repaint(ob,k,what="shell",flat=False):
    """k: which points (bool or 0..1). Everything Tripo said there is forgotten."""
    mats.ensure(ob); k=np.asarray(k,np.float32); q=k>.5
    for n in ("w1","w2","w3"):
        a=layer(ob,n); a[q,:3]=0
        if what in WEIGHTS and WEIGHTS[what][0]==n: a[q,WEIGHTS[what][1]]=1
        layer(ob,n,a)
    a=layer(ob,"w4"); a[q,0]=float(what=="shell"); a[q,1]=float(what!="shell"); layer(ob,"w4",a)
    if flat: weigh(ob,"w5",0,k)
def normals(ob): n=np.empty(len(ob.data.vertices)*3,np.float32); ob.data.vertices.foreach_get("normal",n); return n.reshape(-1,3)
def setco(ob,c): ob.data.vertices.foreach_set("co",np.asarray(c,np.float32).ravel()); ob.data.update()
def iron_ring(ob,p,n,half,reach,where=None,bins=720,most=.007):
    """Fills a groove that runs round a limb: the outline just before and just behind it is carried across. p on the axis, n along it."""
    c=coords(ob).astype(np.float64); p,n=np.array(p,float),np.array(n,float); n/=np.linalg.norm(n); a=np.cross(n,[1,0,0]); a/=np.linalg.norm(a); b=np.cross(n,a)
    d=(c-p)@n; u,v=(c-p)@a,(c-p)@b; near=(np.abs(d)<half+.02)&(np.hypot(u,v)<reach)
    m=near&(np.abs(d)<half); cu,cv=(u[m].max()+u[m].min())/2,(v[m].max()+v[m].min())/2; u-=cu; v-=cv; r=np.hypot(u,v); t=np.arctan2(v,u)
    def table(lo,hi):
        k=near&(d>=lo)&(d<=hi); g=np.full(bins,np.nan); i=((t[k]+np.pi)/(2*np.pi)*bins).astype(int)%bins
        for j,x in zip(i,r[k]): g[j]=x if np.isnan(g[j]) else max(g[j],x)
        ok=~np.isnan(g); return np.interp(np.arange(bins),np.where(ok)[0],g[ok],period=bins)
    A,B=table(-half-.003,-half),table(half,half+.003); q=(t+np.pi)/(2*np.pi)*bins-.5; ix=np.arange(bins)
    ra,rb=np.interp(q,ix,A,period=bins),np.interp(q,ix,B,period=bins); w=np.clip((d+half)/(2*half),0,1); want=ra*(1-w)+rb*w
    k=near&(np.abs(d)<half)&(r>.55*want)&(np.abs(r-want)<most)
    if where is not None: k&=where(c)
    s=np.where(k,want/np.maximum(r,1e-9),1); u2,v2=u*s+cu,v*s+cv; c2=np.where(k[:,None],p+d[:,None]*n+u2[:,None]*a+v2[:,None]*b,c); setco(ob,c2); soft=np.clip((half+.002-np.abs(d))/.002,0,1)*near
    if where is not None: soft=soft*where(c)
    say("ironed groove",ob.name,int(k.sum()),"points, most",round(float(np.linalg.norm(c2-c,axis=1).max()*1000),1),"mm"); return soft
def groove(ob,p,n,wide,deep,mat):
    """A clean cut round a limb: slab without the drawn-in limb."""
    p,n=V(p),V(n).normalized(); R=n.to_track_quat("Z","Y").to_matrix().to_4x4(); M=Matrix.Translation(p)@R
    s=box((-.2,-.2,-wide/2),(.2,.2,wide/2),mat); s.data.transform(M); big=box((-.2,-.2,-wide),(.2,.2,wide),mat); big.data.transform(M)
    core=boo(dup(ob,"core"),big,"INTERSECT"); I=islands(core,20); core=I[0]
    for o in I[1:]: D.objects.remove(o)
    c=(np.c_[coords(core),np.ones(len(core.data.vertices))]@np.array(M.inverted()).T)[:,:3]; m=(c.max(0)+c.min(0))/2; h=(c.max(0)-c.min(0))/2
    c[:,:2]=m[:2]+(c[:,:2]-m[:2])*(1-deep/h[:2]); setco(core,(np.c_[c,np.ones(len(c))]@np.array(M).T)[:,:3]); core.data.materials.clear(); core.data.materials.append(mat)
    for q in core.data.polygons: q.material_index=0
    boo(s,core,"DIFFERENCE"); return boo(ob,s,"DIFFERENCE")
def flatten(ob,p,r):
    """A lump or hole ironed onto the plane of its surroundings, shell paint on it."""
    c=coords(ob).astype(float); no=normals(ob); d=np.linalg.norm(c-np.array(p),axis=1); near=(d>r)&(d<1.7*r); m_=no[near].mean(0) if near.any() else no[d.argmin()]; m_=m_/np.linalg.norm(m_); ring=near&((no@m_)>.6)
    if ring.sum()<6: return say("no surface at",p,int(near.sum()))
    q=c[ring]; m=q.mean(0); n=np.linalg.svd(q-m,full_matrices=False)[2][2]; k=d<r; h=(c-m)@n; c[k]-=h[k,None]*n; setco(ob,c); repaint(ob,k,"shell",True)
def hit(ob,o,d):
    h=bvh_of([ob])[0].ray_cast(V(o),V(d).normalized()); return h[0],h[1]
# ------------------------------------------------------------------ parts
def frame_of(c,y,up,n):
    y,up,n=V(y),V(up),V(n); return Matrix((( y.x,up.x,n.x,c[0]),(y.y,up.y,n.y,c[1]),(y.z,up.z,n.z,c[2]),(0,0,0,1)))
mats.LIB["glass"]={**mats.LIB["glass"],"wear":0}
mats.LIB.setdefault("slat",{**mats.LIB["gunmetal"],"wear":.10,"dust":.35,"rough":.5})     # thin slats are all edge: far less bare metal
def grille(M,W,H,slats,h=.010,rim=.009,down=.012,floor=-.004,mat="slat",lean=34,bolts=True):
    """Frame with real slats. Local: x along the slats, y across, z out."""
    m=own(mat); INN=own("inner"); w,hh=W/2,H/2; dense=[]
    f=box((-w,-hh,-down),(w,hh,h),m,"f",.0022); boo(f,box((-w+rim,-hh+rim,floor),(w-rim,hh-rim,.1),INN),"DIFFERENCE")
    rec=box((-w+rim-.0025,-hh+rim-.0025,h-.0018),(w-rim+.0025,hh-rim+.0025,.1),m); boo(f,rec,"DIFFERENCE"); dense.append(f)
    span=H-2*rim; pt=span/slats
    for k in range(slats):
        b=box((-w+rim-.001,-pt*.60,-.0011),(w-rim+.001,pt*.60,.0011),m,"s",.0006); b.data.transform(Matrix.Translation((0,-hh+rim+pt*(k+.5),(h+floor)/2-.0004))@Matrix.Rotation(math.radians(lean),4,"X")); dense.append(b)
    if bolts:
        for sx in(1,-1):
            for sy in(1,-1): dense.append(cyl(.0024,(sx*(w-rim/2),sy*(hh-rim/2),h-.002),(sx*(w-rim/2),sy*(hh-rim/2),h+.0010),own("steel"),6))
    l=box((-w,-hh,-down),(w,hh,h),m); boo(l,box((-w+rim-.001,-hh+rim-.001,(h+floor)/2+.0008),(w-rim+.001,hh-rim+.001,.1),INN),"DIFFERENCE")
    out=join(dense,"grille")
    for o in (out,l):
        o.data.transform(M)
        if M.determinant()<0: o.data.flip_normals()          # a mirrored frame turns the faces inside out
    return out,l
def screw(p,n,r=.0062,h=.0032,washer=.0118,wm="graphite",sm="steel"):
    """Washer let into the plate, hexagon socket screw on it."""
    p,n=V(p),V(n).normalized(); W=cyl(washer,p-n*.012,p+n*.0006,own(wm),40); S=lathe([(0,0),(r,0),(r,h*.7),(r*.82,h),(0,h)],p,n,own(sm),32); boo(S,cyl(r*.50,p+n*h*.35,p+n*.02,own("inner"),6),"DIFFERENCE"); return W,S
def collar(p,d,r,w=.0085,h=.0022):
    p,d=V(p),V(d).normalized(); return lathe([(r*.8,-w/2),(r+h*.5,-w/2),(r+h,-w/2+.0012),(r+h,w/2-.0012),(r+h*.5,w/2),(r*.8,w/2),(r*.8,-w/2)],p,d,own("graphite"),28)
def hose(P,r,at,mat,seg=22):
    """Cable with clamps. at: 0..1 places of the clamps."""
    f=smooth(P,7); o=[tube(f,r,mat,seg)]; n=len(f)-1
    for t in at: i=min(max(int(t*n),1),n-1); o.append(collar(f[i],f[i+1]-f[i-1],r))
    return o
