"""Light versions, one sheet, pictures, game file.   python3 s2.py SIZE"""
import sys; sys.path[:0]=["/root/work/gk","/root/work/drover"]
import bpy, numpy as np, math, os
SIZE=int(sys.argv[1]) if len(sys.argv)>1 else 1024
bpy.ops.wm.open_mainfile(filepath="/root/work/drover/cut.blend")
import gk
# the radiator is one piece with two materials: pieces of the same name in a row become one mesh
src=open(gk.__file__).read()
a='''        js["meshes"].append(dict(name=pname, primitives=[dict(attributes=dict('''
assert a in src
src=src.replace(a,'''        prim=(dict(attributes=dict(''').replace('''34963), material=mats[key])]))
        js["nodes"].append(dict(name=pname, mesh=len(js["meshes"]) - 1, skin=0))
        roots.append(len(js["nodes"]) - 1)''','''34963), material=mats[key]))
        if js["meshes"] and js["meshes"][-1]["name"] == pname:
            js["meshes"][-1]["primitives"].append(prim)
        else:
            js["meshes"].append(dict(name=pname, primitives=[prim]))
            js["nodes"].append(dict(name=pname, mesh=len(js["meshes"]) - 1, skin=0))
            roots.append(len(js["nodes"]) - 1)''')
exec(compile(src,"gk_two_materials","exec"),gk.__dict__)
from gk import *
import light
from asm import MX,MY,LEGS
hi={o.name:o for o in D.objects if o.get("piece")}
lo=light.make(hi)
DH={k:[o for o in D.objects if o.get("kind")=="dh" and o.get("piece_of")==k] for k in hi}
MIRROR=("plate_hull_L","plate_turret_L"); LEG4=("body_arm","body_shin","body_steer","part_wheel"); tot=sum(len(o.data.polygons)*(2 if k in MIRROR else 4 if k in LEG4 else 1) for k,o in lo.items()); say("triangles in the file",tot)
bk=[k for k in lo if k not in ("weak_vent_glow","eye_lamp")]
# ------------------------------------------------------------------ sheet: more picture where the player looks, little for insides
CL={}
PIECE=dict(hull_nose=.62,hull_flank=.62,turret_flank=.68,body_frame=1.25,weak_vent_dark=.45,part_wheel=.88,body_steer=.6,part_gun=1.05,part_mast=1.0,plate_turret_L=1.1,body_arm=1.05,body_shin=1.05,plate_hull_F=1.05,plate_hull_L=1.05)
def classes(k,o):
    if k in CL: return CL[k]
    me=o.data; n=len(me.polygons); mi=np.empty(n,np.int32); me.polygons.foreach_get("material_index",mi); names=[m.name if m else "" for m in me.materials]
    c=np.empty(n*3); me.polygons.foreach_get("center",c); c=c.reshape(-1,3); no=np.empty(n*3); me.polygons.foreach_get("normal",no); no=no.reshape(-1,3)
    w=np.full(n,float(PIECE.get(k,1.)))
    inner=np.array([names[i].startswith("own_inner") for i in mi])
    if k in("body_hull","body_turret"): w[inner]=.33
    if k.startswith("plate"): w[inner]=.45
    if k=="body_turret": w[(c[:,2]<1.0350)|((np.abs(c[:,2]-1.069)<.0005)&(no[:,2]>.9))|((c[:,2]<1.0668)&(no[:,2]<-.9)&(c[:,2]>1.06))]=.12
    if k=="hull_nose": w[no[:,1]>.95]=np.where(c[no[:,1]>.95][:,1]>-.41,.08,.62)
    if k=="hull_flank": w[(no[:,0]<-.95)&(c[:,0]<.125)]=.06; w[(np.abs(no[:,1])>.95)&(np.abs(c[:,1])>.398)]=.1
    if k=="turret_flank": w[(no[:,0]<-.95)&(c[:,0]<.055)]=.06
    if k=="weak_vent_dark": w[c[:,1]<.600]=.1
    if k in("body_arm","body_shin"): w[(no[:,0]<-.95)&(c[:,0]<(.226 if k=="body_arm" else .378))]=.1
    # buried in another shell of the same piece: every way out is blocked
    t=bvh_of([o])[0]; rng=np.random.default_rng(1); dirs=rng.normal(size=(26,3)); dirs/=np.linalg.norm(dirs,axis=1,keepdims=True); V=np.array([v.co for v in me.vertices]); F=np.array([p.vertices[:] for p in me.polygons]); hid=0
    for i in range(n):
        pts=[V[F[i]].mean(0)]+[V[F[i]].mean(0)*.25+V[q]*.75 for q in F[i]]
        if all(t.ray_cast(Vector(p+no[i]*4e-4),Vector(d if d@no[i]>0 else -d))[0] is not None for p in pts for d in dirs): w[i]=.06; hid+=1
    if hid: say("  buried",k,hid,"faces",round(sum(me.polygons[i].area for i in range(n) if w[i]==.06),3),"m2")
    CL[k]=w; return w
def unwrap2(size,gap):
    import xatlas
    at=xatlas.Atlas(); idx=[]; A=0
    for k in bk:
        o=lo[k]; me=o.data; vi=np.empty(len(me.loops),np.int32); me.loops.foreach_get("vertex_index",vi); vi=vi.reshape(-1,3)
        no=np.empty(len(me.vertices)*3,np.float32); me.vertices.foreach_get("normal",no); no=no.reshape(-1,3); co=coords(o); w=classes(k,o); ar=np.array([p.area for p in me.polygons])
        for v in np.unique(w):
            f=np.where(w==v)[0]; u,ix=np.unique(vi[f],return_inverse=True); at.add_mesh(co[u]*v,ix.reshape(-1,3).astype(np.uint32),no[u]); idx.append((o,f)); A+=ar[f].sum()*v*v
        while me.uv_layers: me.uv_layers.remove(me.uv_layers[0])
        me.uv_layers.new(name="uv")
    ch,po=xatlas.ChartOptions(),xatlas.PackOptions(); ch.max_cost,ch.normal_seam_weight,ch.normal_deviation_weight,ch.max_iterations=[float(x) for x in os.environ.get("CH","3,1,1.5").split(",")]+[2]
    po.resolution,po.padding,po.bilinear,po.bruteForce,po.create_image=size,gap,True,True,False
    dens=size*(.60/A)**.5; ok=lambda: at.atlas_count==1 and max(at.width,at.height)<=size
    def go(d,brute): po.texels_per_unit=d; po.bruteForce=brute; at.generate(ch,po); say("  sheet",round(d/1000,3),brute,at.width,at.height,at.atlas_count,at.chart_count); return ok()
    while not go(dens,False): dens*=.965
    for k in (1.045,1.02):
        if go(dens*k,True): dens*=k; break
    else: go(dens,False)
    used=0
    for i,(o,f) in enumerate(idx):
        vm,ix,uv=at[i]; uv=uv*[at.width/size,at.height/size]; l=o.data.uv_layers[0].uv; a=np.empty(len(o.data.loops)*2,np.float32); l.foreach_get("vector",a); a=a.reshape(-1,3,2); a[f]=uv[ix]; l.foreach_set("vector",a.ravel())
        e=uv[ix]; p,q_=e[:,1]-e[:,0],e[:,2]-e[:,0]; used+=np.abs(p[:,0]*q_[:,1]-p[:,1]*q_[:,0]).sum()/2
    say(f"sheet used {used:.0%}, {dens/1000:.2f} pixels to the millimetre on shells, {at.chart_count} patches, weighted area {A:.2f} m2")
for k in bk:
    w=classes(k,lo[k]); ar=np.array([p.area for p in lo[k].data.polygons]); print("   area",k,len(w),"real",round(ar.sum(),3),"weighted",round((ar*w*w).sum(),3))
unwrap2(SIZE,3 if SIZE>1500 else 2)
if "uv" in sys.argv: bpy.ops.wm.save_as_mainfile(filepath="/root/work/drover/uv.blend"); sys.exit()
q=(4,24,6) if SIZE<2048 else (6,64,10)
REACH={lo[k].name:v for k,v in dict(body_turret=.0044,body_arm=.0040,body_shin=.0040,part_wheel=.0060,plate_hull_B=.0045).items()}; REACH[None]=.0030
pics=bake([(lo[k],[hi[k]]+DH[k]) for k in bk],SIZE,reach=REACH,ao=.05,samples=q)
for k,a in pics.items(): Image.fromarray(a).save(f"/root/work/drover/drover_{k}.png")
bpy.ops.wm.save_as_mainfile(filepath="/root/work/drover/done.blend")
exec(open("/root/work/drover/out.py").read())
