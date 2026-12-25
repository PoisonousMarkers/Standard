"""python3 light.py [fast]: the light version, split by joint, saved as lo.blend"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[H]; sys.dont_write_bytecode=True
import lowkit, kit, real as R, style_c_locker as K, bpy, collections, math, numpy as np
from lowkit import O
O.tol=.0011; O.ptol=.0016; O.tyre=40; O.hub=24; O.minseg=5; O.vent_from=.0025; O.pocket_from=.004
O.mat=dict(yoke=1.5,rubber=1.4,polymer=1.5)
O.hubbolts=True
lowkit.install()
# flush lids are only paint here: no hole for them, and their louvres go into the wall itself
LIDS=((.206,.156),(.250,.150),(.200,.230),(.188,.094)); LAST=[]; pocket0,vent0=K.pocket,K.vent
def pocket(obs,at,w,h,depth,normal,up):
    obs=[o for o in obs if o]
    if obs: LAST[:]=obs
    if obs and (w,h) not in LIDS: pocket0(obs,at,w,h,depth,normal,up)
def vent(obs,at,w,h,n,normal,up,**k):
    obs=[o for o in obs if o] or list(LAST); vent0(obs,at,w,h,n,normal,up,**k)
lowkit.patch(pocket0,pocket); lowkit.patch(vent0,vent)
torus0,disc0=kit.torus,R.disc
def torus(loc,axis,Q,r,material,**k): return None if r<.0036 else torus0(loc,axis,Q,r,material,**k)      # cable ties and thin beads: paint
def disc(loc,axis,r,w,material,**k):
    """Bright rings at the ends of the amber cells: paint on a dark socket that is as much longer."""
    if kit.S.current=="core" and w==.003: return None
    if kit.S.current=="core" and w==.013:
        z=loc[2]-(K.CORE_Z-K.LIFT); q=1 if (z/K.ROW)%1<.5 else -1; loc=(loc[0],loc[1],loc[2]-q*.0015); w=.016
    return disc0(loc,axis,r,w,material,**k)
lowkit.patch(torus0,torus); lowkit.patch(disc0,disc)
def seg(n,r,m,part):
    if part=="pod_L" and m in("graphite","polymer") and r>.05: return 24
    if part=="pod_L" and m=="yoke" and r>.03: return 14
    if part=="pod_L" and m=="nose": return 14
    if part=="pod_L" and m=="yoke": return 5
    if part=="turret" and m in("lamp","alu") and r<.06: return 28 if m=="lamp" else 24
    return n
O.seg=seg
import design; lowkit.MODS.append(design)
R.begin(); design.build(); bpy.context.view_layer.update()
COPIES=dict(fold=4,wheel=4,pod_L=2); O.ncopy["tube"]=9; T=0
for n in design.NEED:
    p=kit.S.parts[n]["objs"]
    for o in p: o["part"]=n
    b,g=lowkit.cull(p); g2=lowkit.cull2(p) if "fast" not in sys.argv else 0
    m=collections.Counter()
    for o in p: m[o.data.materials[0].name+("/"+o["rep"] if o.get("rep") else "")]+=len(o.data.polygons)
    t=COPIES.get(n,1)*sum(len(o.data.polygons)*(O.ncopy[o["rep"]] if o.get("rep") else 1) for o in p); T+=t
    print("X",n,len(p),b,"buried",g,"unseen",g2,"in file",t,"m2",round(sum(f.area for o in p for f in o.data.polygons),3),dict(m.most_common(9)))
keep={o.name for o in bpy.data.objects if o.get("part")}
for o in list(bpy.data.objects):
    if o.name not in keep: bpy.data.objects.remove(o)
print("X total",T,O.axle); bpy.context.scene["axle"]=str(O.axle); bpy.context.scene["ncopy"]=str(O.ncopy); bpy.ops.wm.save_as_mainfile(filepath=H+"/lo.blend")
