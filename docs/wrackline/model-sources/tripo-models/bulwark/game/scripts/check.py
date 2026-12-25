import sys; sys.argv=["x",sys.argv[1],"bulwark"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
def n(a,b): return len(a.overlap(b))
T=lambda *k:tree([x for x in have if x.startswith(k)])[0]
base=["body_hull","body_frame","plate_side","plate_front","plate_louvre","body_arm","body_shin","part_wheel"]; low=T(*base); top=["body_turret","body_launcher","plate_turret","part_mast","part_sight","eye_lamp"]
rot=[x for x in have if x.startswith(tuple(top))]; 
for x in rot:
    b=[a for a in range(0,360,10) if n(low,tree([x],turn("turret",a,"Y"))[0])]
    if b: print("X turning turret:",x,"cuts chassis at",len(b),"of 36 angles",b[:6])
def gun(g,rec): return turn("gun",g,"X")@Matrix.Translation((0,0,rec))
up=T(*[t for t in top]); pl=T("plate_turret"); bt=T("body_turret")
print("X gun: + is up? muzzle height at +10:",round((turn("gun",10,"X")@Vector(sk["world"]["muzzle"][:3,3].tolist())).y,2))
for g in(-8,0,10,25):
    for r in(0,.14,.28): print("X gun",g,"recoil",r,"cuts tiles",n(pl,tree(["part_gun"],gun(g,0))[0]) if r==0 else "","body",n(bt,tree(["part_gun"],gun(g,0))[0]) if r==0 else "","sight",n(T("part_sight"),tree(["part_gun"],gun(g,0))[0]) if r==0 else "")
g0=[a for a in range(0,360,10) if n(low,tree(["part_gun"],turn("turret",a,"Y")@turn("gun",-8,"X"))[0])]; g1=[a for a in range(0,360,10) if n(low,tree(["part_gun"],turn("turret",a,"Y"))[0])]; print("X gun down 8 cuts chassis at turret angles",g0,"level",g1)
for x in have:
    if x.startswith("plate_"):
        V=have[x][0]; b=T("body_turret") if "turret" in x else T("body_hull"); fr=T("body_frame"); print("X",x,"air to body mm",round(1000*gap(b,V[::max(1,len(V)//400)]),1),"cuts",n(b,tree([x])[0]),"cuts frame",n(fr,tree([x])[0]))
for l,a in(("rear",-105),("roof",-80)):
    P="plate_louvre_"+l; rd="weak_radiator_"+l
    for q in(0,.25,.5,.75,1): t,V=tree([P],turn("louvre_"+l,a*q,"X")); print("X louvre",l,round(a*q),"cuts hull",n(T("body_hull","body_frame"),t),"radiator",n(T(rd),t),"turret",n(T(*top),t),"plate box",V.min(0).round(2).tolist(),V.max(0).round(2).tolist())
    # what share of the radiator is seen straight on and from 30 degrees to the side
    V,F=have[rd]; c=V[F].mean(1); nrm=np.cross(V[F[:,1]]-V[F[:,0]],V[F[:,2]]-V[F[:,0]]); ar=np.linalg.norm(nrm,axis=1); nrm/=ar[:,None]+1e-12
    for a2 in(0,a):
        t=tree([P],turn("louvre_"+l,a2,"X"))[0]; oth=T("body_hull","body_frame","body_turret","body_launcher"); out=[]
        for d in(((0,0,1),(.5,0,.87),(0,.35,.94),(0,-.25,.97)) if l=="rear" else ((0,1,0),(.5,.87,0),(0,.6,.8))):
            d=Vector(d).normalized(); k=nrm@np.array(d)>.3; s=[(t.ray_cast(Vector(p)+d*.002,d)[0] is None and oth.ray_cast(Vector(p)+d*.002,d)[0] is None) for p in c[k]]; out.append(round(float((np.array(s)*ar[k]).sum()/ar[k].sum()),2))
        print("X radiator",l,"louvre at",a2,"share seen from",out)
# legs: the ram's points (tied to hull and shin) are taken out of the shin and tested by themselves
RAM={}
for c in[a+b for a in("F","M","R") for b in "LR"]:
    k="body_shin_"+c; V,F=have[k]; w=np.concatenate(TIE[k]); m=(w[F]>0).any(1); have[k]=(V,F[~m]); RAM[c]=(V,F[m],w); print("X ram",c,"triangles",int(m.sum()),"share tied to hull",w.min().round(2),w.max().round(2),"faces mixed with shin",int(((w[F]>0).any(1)&(np.abs(V[F]-V[F].mean(1,keepdims=True)).max((1,2))>.25)).sum()))
hull=T("body_hull","plate_side","plate_front")
for c in("FL","ML","RL"):
    s=T("body_shin_"+c,"body_steer_"+c,"body_arm_"+c); print("X wheel",c,"spin cuts leg",[n(s,tree(["part_wheel_"+c],turn("wheel_"+c,q,"X"))[0]) for q in(0,3,6,9,12)],"shin+arm only",n(T("body_shin_"+c,"body_arm_"+c),T("part_wheel_"+c)),"wheel-hull",n(hull,T("part_wheel_"+c)),"arm-hull at rest",n(hull,T("body_arm_"+c)),"shin-arm",n(T("body_arm_"+c),T("body_shin_"+c)))
    sg=1 if c!="RL" else -1
    for a,b2 in((0,0),(-11,14),(16,-21),(20,-26),(-20,26)) if c!="ML" else ((0,0),(5,-5),(-5,5),(30,-36),(-30,36),(53,-65),(-53,65)):
        A=turn("arm_"+c,a,"X"); S=A@turn("shin_"+c,b2,"X"); h=S@Vector(sk["world"]["wheel_"+c][:3,3].tolist()); w=tree(["part_wheel_"+c],S)[0]
        others=[o for o in("FL","ML","RL") if o!=c]
        V_,F_,w_=RAM[c]; P1=(np.c_[V_,np.ones(len(V_))]@np.array(S).T)[:,:3]; P2=V_*w_[:,None]+P1*(1-w_[:,None]); rt=BVHTree.FromPolygons(P2.tolist(),F_.tolist()); U=np.unique(F_); L=np.linalg.norm(P2[U[w_[U].argmax()]]-P2[U[w_[U].argmin()]])
        print("X leg",c,a,b2,"ram cuts wheel",n(rt,w),"arm",n(rt,tree(["body_arm_"+c],A)[0]),"shin",n(rt,tree(["body_shin_"+c],S)[0]),"length",round(float(L),3),"hub up cm",round(100*(h.y-.44),1),"back cm",round(100*(h.z-sk["world"]["wheel_"+c][2,3]),1),"wheel cuts hull",n(hull,w),"arm",n(tree(["body_arm_"+c],A)[0],w),"shin",n(tree(["body_shin_"+c],S)[0],w),"arm cuts hull",n(hull,tree(["body_arm_"+c],A)[0]),"other wheels",[n(T("part_wheel_"+o),w) for o in others])
