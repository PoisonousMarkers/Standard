"""python3 bake.py SIZE [uv]   (after dense.py and light.py)"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__))+"/"; sys.path[:0]=[H]; sys.dont_write_bytecode=True
import bpy, numpy as np
SIZE=int(sys.argv[1]); CH=(2.,1.,2.)
bpy.ops.wm.open_mainfile(filepath=H+"hi.blend")
from gk2 import *
import design
HI={o.name[3:]:o for o in D.objects if o.name.startswith("hi_")}
with D.libraries.load(H+"lo.blend") as (a,b): b.objects=a.objects; b.scenes=a.scenes
AX=eval(b.scenes[0]["axle"])["wheel"]; NC=eval(b.scenes[0]["ncopy"]); G={}
for o in b.objects:
    C.scene.collection.objects.link(o)
    if not len(o.data.polygons): D.objects.remove(o); continue
    shade(o,33); G.setdefault(o["part"]+("_"+o["rep"] if o.get("rep") else "")+("_glow" if o.data.materials[0].name.split(".")[0] in design.GL else ""),[]).append(o)
LO={k:join(q,"lo_"+k) for k,q in G.items()}
def dense(k):
    for r in ("_lug","_spoke","_bolt"): k=k.replace(r,"")
    return HI[k]
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=Matrix.Identity(4)
def ghost(o,m): o=dup(o,"ghost"); o.data.transform(m); return o
T4=Matrix.Translation((0,.04,0)); gh=[]
for k,o in list(LO.items()):
    b=k.split("_")[0]
    if b in("armF","shinF","steerF","ramF","bellows"): gh+=[ghost(o,m) for m in(MX,T4@MY,T4@MY@MX)]
    elif b[:-1] in("arm","shin","steer","ram","harm","hshin"): gh+=[ghost(o,MX)]
for r in("lug","spoke","bolt"): gh.append(turned(LO["wheel_"+r],NC[r],AX,"ghost"))
W0=[LO["wheel"]]+gh[-3:]
for m in(MX,Matrix.Translation((0,1.475,0)),Matrix.Translation((0,2.68,0)),MX@Matrix.Translation((0,1.475,0)),MX@Matrix.Translation((0,2.68,0))): gh+=[ghost(o,m) for o in W0]
ex=exposure(list(LO.values()),list(LO.values())+gh)
for o in gh: D.objects.remove(o)
big=dict(hull=.52,frame=.7,louvre_rear=.62,louvre_roof=.55,rad=.7,rad_glow=.5,bellows=.7,turret=.62,launcher=.8,gun=1.2,barrel=.85,sight=1.35,mast=.85,mast_glow=1.0,wheel=1.0,wheel_lug=.95,wheel_spoke=.5,wheel_bolt=1.0)      # pale plates with their dirt get most, plain dark parts least
WT=lambda k: big.get(k) or (1.35 if k.startswith(("side","front","turret_")) else .65 if k.startswith(("harm","hshin","ram")) else 1.25 if k.startswith("shin") else .9); W_={}; wt={k:WT(k) for k in LO}
for k,o in LO.items():
    e=flat_max(o,ex[o.name]); z=np.array([p.normal.z for p in o.data.polygons])
    w=np.select([e<.02,e<.05,e<.12],[.15,.3,.55],1.); w=np.where((z<-.8)&(w>.5)&(k in("hull","turret","gun")),.5,w)
    if k=="rad": w=np.where(z<.9,1.,1.); w=np.array([1. if p.normal.y>-.5 else .3 for p in o.data.polygons])
    ar=np.array([p.area for p in o.data.polygons]); say("  ",k,len(ar),"m2",round(ar.sum(),2),"weighted",round((ar*(w*wt[k])**2).sum(),2))
    W_[o.name]=w*wt[k] if not k.endswith("glow") else np.full(len(e),wt[k])
unwrap2(list(LO.values()),SIZE,2,W_,CH)
if "uv" in sys.argv: sys.exit()
PAIRS=[]; used=set()
for k,o in LO.items():
    h=dense(k)
    if h.name in used: h=dup(h,"hi2_"+k)
    used.add(h.name); PAIRS.append((o,[h]))
reach={None:.011,"lo_wheel":.014,"lo_rad_glow":.006,"lo_mast_glow":.0012,"lo_mast":.007}
q=(2,12,2) if SIZE<2048 else (3,32,3)
pics=halve(bake(PAIRS,SIZE*2 if "fast" not in sys.argv else SIZE,reach=reach,ao=.15,samples=q)) if "fast" not in sys.argv else bake(PAIRS,SIZE,reach=reach,ao=.15,samples=(1,4,1))
for k,a in pics.items(): Image.fromarray(a).save(H+f"bulwark_{k}.png")
keep=list(LO.values())
for o in list(D.objects):
    if o not in keep: D.objects.remove(o)
C.scene["axle"]=str(AX); C.scene["ncopy"]=str(NC); bpy.ops.wm.save_as_mainfile(filepath=H+"done.blend")
