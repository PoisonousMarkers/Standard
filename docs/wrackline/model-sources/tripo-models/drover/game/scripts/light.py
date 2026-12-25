"""Light versions of the Drover's pieces: flat panels by collapsing edges, everything round drawn anew on Tripo's measures."""
from parts import *
from gk import _new
import json
import wheel2
def opened(o):
    bm=bm_of(o); n=sum(not e.is_manifold for e in bm.edges); bm.free(); return n
def shade(n, angle=30):
    bm=bm_of(n); bmesh.ops.triangulate(bm,faces=bm.faces); bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
    for f in bm.faces: f.smooth=True
    for e in bm.edges: e.smooth=not(len(e.link_faces)==2 and e.calc_face_angle(0)>math.radians(angle))
    bm.to_mesh(n.data); bm.free(); return n
def slim(ob, tris, name, angle=30, keep=None, flat=True):
    """Collapses edges. keep(co) -> 0..1: how much a point should be spared."""
    n=dup(ob,name)
    for a in list(n.data.color_attributes): n.data.color_attributes.remove(a)
    # own flat parts first: no points inside flat faces
    bm=bm_of(n); bmesh.ops.dissolve_limit(bm,angle_limit=math.radians(.4),verts=bm.verts,edges=bm.edges,delimit={"MATERIAL"}) if flat and len(bm.faces)<20000 else None
    bmesh.ops.triangulate(bm,faces=bm.faces); bm.to_mesh(n.data); bm.free()
    have=len(n.data.polygons)
    base=n.data.copy(); best=None
    for t in range(18):
        # a collapse can leave an edge with three faces: another count of triangles then does not
        n.data=base.copy()
        if have>tris:
            m=n.modifiers.new("d","DECIMATE"); m.ratio=(tris-13*t)/have; m.use_collapse_triangulate=True
            if keep:
                w=1-np.asarray(keep(coords(n)),float); g=n.vertex_groups.new(name="k")
                for i,v in enumerate(w): g.add([i],float(v),"REPLACE")
                m.vertex_group="k"; m.vertex_group_factor=1.0
            only(n); bpy.ops.object.modifier_apply(modifier="d"); n.vertex_groups.clear()
        for d in (2e-5,4e-6,0):
            q=n.data.copy(); bm=bm_of(n)
            if d: bmesh.ops.dissolve_degenerate(bm,dist=d,edges=bm.edges)
            bm.to_mesh(q); bm.free(); old=n.data; n.data=q; k=opened(n)
            if best is None or k<best[0]: best=(k,q.copy())
            n.data=old
            if not k: break
        if not best[0]: break
    n.data=best[1]
    if best[0] and flat:
        D.objects.remove(n); return slim(ob,tris,name,angle,keep,False)
    return shade(n,angle)
def add(ob, more, angle):
    nm=ob.name
    for m in more: shade(m,angle)
    join([ob]+more,nm); return ob
def torus(c, axis, R, r, seg, ring, mat):
    q=Vector(axis).to_track_quat("Z","Y").to_matrix(); bm=bmesh.new(); L=[]
    for i in range(seg):
        a=2*math.pi*i/seg; u=Vector((math.cos(a),math.sin(a),0)); L.append([bm.verts.new(Vector(c)+q@(u*(R+r*math.cos(b))+Vector((0,0,r*math.sin(b))))) for b in [2*math.pi*(k+.5)/ring for k in range(ring)]])
    for i in range(seg):
        for k in range(ring): bm.faces.new((L[i][k],L[(i+1)%seg][k],L[(i+1)%seg][(k+1)%ring],L[i][(k+1)%ring]))
    return _new("torus",bm,mat)
def centre(ob, path, step=.024, reach=.022):
    """Middle line and radius of Tripo's cable along a rough path, from the points painted as cable."""
    me=ob.data; a=np.empty(len(me.vertices)*4,np.float32); me.color_attributes["w2"].data.foreach_get("color",a); c=coords(ob)[a.reshape(-1,4)[:,1]>.5]
    P=np.array([list(p) for p in smooth(path,8)]); s=np.r_[0,np.cumsum(np.linalg.norm(np.diff(P,axis=0),axis=1))]
    Q=np.array([[np.interp(t,s,P[:,i]) for i in range(3)] for t in np.arange(0,s[-1],.002)]); d=np.linalg.norm(c[:,None]-Q[None],axis=2); j=d.argmin(1); ok=d.min(1)<reach; t=j*.002
    out=[]; R=[]; n=max(3,round(s[-1]/step))
    for k in range(n):
        q=c[ok&(t>=k*s[-1]/n-.003)&(t<(k+1)*s[-1]/n+.003)]
        if len(q)<20: continue
        m=(q.max(0)+q.min(0))/2; m=q.mean(0); out.append(m)
    out=np.array(out); fine=np.array([list(p) for p in smooth(out.tolist(),4)])
    D_=np.linalg.norm(c[:,None]-fine[None],axis=2); jj=D_.argmin(1); dd=D_.min(1); r=float(np.median(dd[dd<reach*.7]))
    rr=[]
    for k in range(len(out)):
        q=dd[(abs(jj-k*4)<=1)&(dd<reach*.7)]; rr.append(max(r,min(float(np.quantile(q,.80)) if len(q) else r,r*1.5)))
    say("cable",ob.name,"radius",round(r*1000,1),"mm, bumps",[round(x*1000,1) for x in rr]); return [Vector(p) for p in out],r,rr
def leg(ob, name, tris, axis, drum, path, eye=None, angle=27, full=False):
    """Arm or shin: the drum turned on a lathe, the cable drawn as a tube, the rest collapsed."""
    y,z=axis; P,r=json.loads(ob["cable"]); P=[Vector(p) for p in P]; b=dup(ob,name+"_b")
    x1,rd=drum[-1][1],drum[-1][2]; rm=max(q[0] for q in drum)+.0014
    boo(b,box((.0,y-rm,z-rm),(x1,y+rm,z+rm),INN),"DIFFERENCE")
    # the half of the disc that looks away from the arm
    m=coords(b).mean(0); u=Vector((0,m[1]-y,m[2]-z)).normalized(); h=box((.0,-.2,-.2),(drum[-1][3]+.004,.2,.0),INN)
    h.data.transform(Matrix.Translation((0,y,z))@Matrix(((1,0,0),(0,-u.z,u.y),(0,u.y,u.z))).to_4x4()); q=cyl(rd+(.0012 if full else .0035),(0,y,z),(.6,y,z),INN,40)
    if full: h=box((0,-1,0),(xe_:=drum[-1][3]+.004,1,2),INN)
    boo(h,q,"INTERSECT"); boo(b,h,"DIFFERENCE")
    I=islands(b,150); 
    for o in I[1:]: D.objects.remove(o)
    b=I[0]; b.name=name+"_b"
    lo=slim(b,tris,name,angle); D.objects.remove(b)
    xe=drum[-1][3]; pr=[(q[0],q[1]) for q in drum]; pr=[(0,pr[0][1])]+pr+[(rd,x1+.0005),(rd,xe-.003),(rd-.003,xe),(0,xe)]
    more=[lathe(pr,(0,y,z),(1,0,0),GRA,26),tube(P,r*1.06,GRA,6)]
    return add(lo,more,angle)
INN=GRA=None
def make(hi):
    global INN,GRA
    INN,GRA=D.materials["own_inner_1.0"],D.materials["own_graphite_1.0"]; SHE=D.materials["own_shell_1.0"]
    lo={}
    LEG=-.025
    lo["body_arm"]=leg(hi["body_arm"],"body_arm_low",575,(-.419,.8692),[(.080,.2235),(.0918,.2340),(.0935,.2880),(.0962,.2900),(.0962,.3410),(.0880,.3485,.0858,.4138)],
                       [(.33+LEG,-.50,.955),(.37+LEG,-.62,.93),(.39+LEG,-.74,.83),(.43+LEG,-.87,.74)],full=True)
    g=Vector((0,-.655,.755)).normalized(); add(lo["body_arm"],[lathe([(0,.088),(.0165,.088),(.0165,.1012),(.0122,.1020),(.0122,.1088),(0,.1095)],(.305,-.419,.8692),g,GRA,10)],27)
    lo["body_shin"]=leg(hi["body_shin"],"body_shin_low",522,(-.7985,.7222),[(.0660,.3755),(.0805,.3885),(.0808,.4425),(.0835,.4442),(.0835,.4700),(.0725,.4790),(.0725,.5055,.0700,.5350)],
                       [(.43+LEG,-.87,.74),(.50+LEG,-.86,.60),(.475,-.80,.47),(.44,-.77,.40),(.465,-.70,.28)],eye=(-.67,.25,.056))
    n_=box((.4500,.055,-.036),(.5000,.118,.036),GRA); u_=Vector((0,.1285,-.4722)).normalized(); n_.data.transform(Matrix.Translation((0,-.7985,.7222))@Matrix(((1,0,0),(0,u_.y,-u_.z),(0,u_.z,u_.y))).to_4x4()); add(lo["body_shin"],[n_],27)
    # axle
    H=(.600,-.67,.25)
    lo["body_steer"]=shade(lathe([(0,-.1035),(.026,-.1002),(.0496,-.0908),(.0520,-.0720),(.0300,-.0705),(.0300,-.0560),(.0720,-.0560),(.0720,-.0500),(.0270,-.0500),(.0270,-.0100),(.0225,-.0070),(.0225,.0260),(.0165,.0280),(.0165,.0440),(0,.0465)],H,(1,0,0),GRA,16,"body_steer_low"),34)
    # mast: base, column, drum, cap; lamp seat; cable; antennas
    m=lathe([(0,1.2690),(.0745,1.2690),(.0758,1.2730),(.0758,1.2955),(.0735,1.3010),(.0354,1.3020),(.0352,1.3780),(.0690,1.3790),(.0718,1.3865),(.0700,1.3975),(.0650,1.4050),(.0651,1.4530),(.0705,1.4580),(.0714,1.4680),(.0697,1.4765),(.0640,1.4850),(.0420,1.4915),(0,1.4930)],(0,.13,0),(0,0,1),GRA,30,"part_mast_low")
    shade(m,40); more=[]
    bez=[]
    for sg in range(0,1): pass
    import types
    K=hi["part_mast"]
    LZ=1.4270
    def arc(r0,r1,z0,z1,a,n):
        bm=bmesh.new(); L=[]
        for i in range(n+1):
            t=-math.pi/2-a+2*a*i/n; L.append([bm.verts.new((r*math.cos(t),.13+r*math.sin(t),z)) for r,z in ((r0,z0),(r1,z0),(r1,z1),(r0,z1))])
        bm.faces.new(L[0]); bm.faces.new(L[-1][::-1])
        for a_,b_ in zip(L,L[1:]):
            for k in range(4): bm.faces.new((a_[k],b_[k],b_[(k+1)%4],a_[(k+1)%4]))
        return _new("arc",bm,GRA)
    bz=arc(.060,.0712,LZ-.0125,LZ+.0125,.70,8); boo(bz,arc(.0665,.08,LZ-.0080,LZ+.0080,.625,8),"DIFFERENCE"); more.append(bz)
    more.append(tube(smooth([(.030,.186,1.287),(.0425,.190,1.312),(.0435,.187,1.336),(.037,.174,1.363),(.0325,.160,1.386)],2)[::2],.0076,GRA,6))
    for s,h in ((-1,.40),(1,.34)):
        x=s*.075
        more.append(lathe([(0,-.012),(.0165,-.012),(.0165,.004),(.0132,.0068),(.0130,.022),(.0095,.036),(.0062,.090),(.0032,.100),(.0015,.057+h),(0,.057+h)],(x,.345,1.243),(0,.012,1),GRA,8))
        c=smooth([(s*.030,.180,1.2800),(s*.045,.215,1.2785),(s*.066,.262,1.2765),(s*.075,.305,1.2635),(s*.075,.345,1.2500)],3)
        more.append(tube(c[::2],.0055,GRA,6))
    lo["part_mast"]=add(m,more,40)
    # turret: shell without its two rings, ring and neck turned
    A=dup(hi["body_turret"],"tb"); E=[(s*.07,-.05,1.283) for s in (1,-1)]
    for c in E: boo(A,box((c[0]-.021,c[1]-.0075,1.2760),(c[0]+.021,c[1]+.0075,1.31),SHE),"DIFFERENCE")
    a=islands(A,60); say("turret parts",[len(o.data.polygons) for o in a]); 
    for o in a[1:]: D.objects.remove(o)
    A=a[0]; t=slim(A,1650,"body_turret_low",30); D.objects.remove(A)
    ST=D.materials["own_steel_1.0"]
    more=[torus(c,(0,1,0),.0143,.0044,12,5,ST) for c in E]
    more.append(lathe([(0,1.0345),(.2045,1.0345),(.2062,1.0362),(.2062,1.0475),(.2040,1.0505),(.1785,1.0508),(.1742,1.0560),(.1738,1.0690),(.1700,1.0725),(0,1.0725)],(0,.02,0),(0,0,1),GRA,48))
    lo["body_turret"]=add(t,more,34)
    # hull shell
    B=dup(hi["body_hull"],"hb"); boo(B,box((-.009,.684,.69),(.009,.8,.76),ST),"DIFFERENCE")
    b=islands(B,60); say("hull parts",[(len(o.data.polygons)) for o in b])
    for o in b[1:]: D.objects.remove(o)
    B=b[0]; h=slim(B,2150,"body_hull_low",30); D.objects.remove(B)
    lo["body_hull"]=add(h,[torus((0,.6895,.7305),(1,0,0),.0200,.0060,14,5,ST)],30)
    N=dup(hi["hull_nose"],"nb"); boo(N,box((-.009,-.80,.74),(.009,-.684,.82),ST),"DIFFERENCE")
    n=islands(N,60)
    for o in n[1:]: D.objects.remove(o)
    n=n[0]; q=slim(n,1000,"hull_nose_low",30); D.objects.remove(n)
    lo["hull_nose"]=add(q,[torus((0,-.6895,.7850),(1,0,0),.0200,.0060,14,5,ST)],30)
    lo["hull_flank"]=slim(hi["hull_flank"],890,"hull_flank_low",30); lo["turret_flank"]=slim(hi["turret_flank"],505,"turret_flank_low",30)
    # plates; the camera on the side of the turret is round
    lo["plate_hull_F"]=slim(hi["plate_hull_F"],1316,"plate_hull_F_low",30); lo["plate_hull_L"]=slim(hi["plate_hull_L"],1160,"plate_hull_L_low",30)
    lo["plate_hull_B"]=slim(hi["plate_hull_B"],900,"plate_hull_B_low",30); lo["body_frame"]=slim(hi["body_frame"],420,"body_frame_low",30)
    k=lambda c: np.exp(-((np.hypot(c[:,0]-.128,c[:,2]-1.158)-.0215)/.004)**2)*(c[:,1]<-.31)*.5
    lo["plate_turret_L"]=slim(hi["plate_turret_L"],560,"plate_turret_L_low",30)
    lo["weak_vent_dark"]=shade(dup(hi["weak_vent_dark"],"weak_vent_dark_low"),34)
    gb=dup(hi["part_gun"],"gb"); boo(gb,box((-.05,-.1565,1.168-.0338),(.05,.02,1.3),GRA),"DIFFERENCE")
    for s in (1,-1):                                       # Tripo's melted coils: the clean ones are drawn below
        for x0,ya,yb in ((.0290,-.602,-.430),(.0245,-.885,-.600)): boo(gb,box((min(s*x0,s*.06),ya,1.1405),(max(s*x0,s*.06),yb,1.2085),GRA),"DIFFERENCE")
    g_=islands(gb,60); say("gun parts",[len(o.data.polygons) for o in g_])
    for o in g_[1:]: D.objects.remove(o)
    gb=g_[0]; boo(gb,cyl(.0160,(0,-1.0597,1.168),(0,-.92,1.168),GRA,24),"UNION")            # Tripo's ragged bore closed, a round one cut below
    gl=slim(gb,1800,"part_gun_low",30); D.objects.remove(gb); boo(gl,cyl(.0124,(0,-1.10,1.168),(0,-1.015,1.168),INN,14),"DIFFERENCE"); shade(gl,30)
    # the round cover at the trunnion
    a0,a1=math.asin(.034/.0985),math.pi/2+math.acos((.034)/.0985)
    pf=[(-.100+.0985*math.cos(t),1.168+.0985*math.sin(t)) for t in np.linspace(-a0,math.radians(141),22)]+[(-.176,1.168-.0338)]
    dr=prism(pf,"x",-.0366,.0366,SHE); lo["part_gun"]=add(gl,[dr],30)
    lo["part_wheel"]=shade(join(wheel2.build(False),"part_wheel_low"),34)
    for k in ("weak_vent_glow","eye_lamp"): lo[k]=shade(dup(hi[k],k+"_low"),30)
    for k in lo:
        d=[o for o in D.objects if o.get("kind")=="dl" and o.get("piece_of")==k]
        if d: lo[k]=add(lo[k],d,30)
    for k,o in lo.items(): s=stat(o); say(k,s["tris"],"open",s["open"],s["lo"],s["hi"])
    return lo
