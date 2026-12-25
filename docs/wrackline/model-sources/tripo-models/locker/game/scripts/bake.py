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
    shade(o,36); G.setdefault(o["part"]+("_"+o["rep"] if o.get("rep") else "")+("_glow" if o.data.materials[0].name.split(".")[0] in design.GL else ""),[]).append(o)
LO={k:join(q,"lo_"+k) for k,q in G.items()}
def dense(k):
    for r in ("_lug","_spoke","_bolt"): k=k.replace(r,"")
    return HI[k]
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=Matrix.Identity(4)
def ghost(o,m): o=dup(o,"ghost"); o.data.transform(m); return o
gh=[ghost(LO["fold"],m) for m in(MX,MY,MX@MY)]+[ghost(LO["pod_L"],MX)]+[ghost(LO["pod_L_tube"],m) for i,m in enumerate(design.TUBES) if i!=4]+[turned(LO["wheel_"+r],NC[r],AX,"ghost") for r in("lug","spoke","bolt")]
gh+=[ghost(LO["wheel"],m) for m in(MX,MY,MX@MY)]
ex=exposure(list(LO.values()),list(LO.values())+gh)
for o in gh: D.objects.remove(o)
wt=dict(case=.95,fold=.95,wheel=.95,wheel_lug=.85,wheel_bolt=1.0,wheel_spoke=.6,turret=1.05,turret_glow=2.4,core=1.15,core_glow=1.2,pod_L=1.0,pod_L_tube=1.0); W_={}
for k,o in LO.items():
    e=flat_max(o,ex[o.name]); z=np.array([p.normal.z for p in o.data.polygons])
    w=np.select([e<.02,e<.05,e<.12],[.2,.35,.6],1.); w=np.where((z<-.8)&(w>.6)&(k in("case","pod_L")),.6,w)
    ar=np.array([p.area for p in o.data.polygons]); say("  ",k,len(ar),"m2",round(ar.sum(),2),"weighted",round((ar*(w*wt[k])**2).sum(),2))
    W_[o.name]=w*wt[k] if not k.endswith("glow") else np.full(len(e),wt[k])
unwrap2(list(LO.values()),SIZE,3 if SIZE>1500 else 2,W_,CH)
if "uv" in sys.argv: sys.exit()
PAIRS=[]; used=set()
for k,o in LO.items():
    h=dense(k)
    if h.name in used: h=dup(h,"hi2_"+k)
    used.add(h.name); PAIRS.append((o,[h]))
reach={None:.0065,"lo_core_glow":.003,"lo_turret_glow":.004}
q=(2,12,2) if SIZE<2048 else (3,32,3)
pics=halve(bake(PAIRS,SIZE*2 if "fast" not in sys.argv else SIZE,reach=reach,ao=.07,samples=q)) if "fast" not in sys.argv else bake(PAIRS,SIZE,reach=reach,ao=.07,samples=(1,4,1))
for k,a in pics.items(): Image.fromarray(a).save(H+f"locker_{k}.png")
keep=list(LO.values())
for o in list(D.objects):
    if o not in keep: D.objects.remove(o)
C.scene["axle"]=str(AX); C.scene["ncopy"]=str(NC); bpy.ops.wm.save_as_mainfile(filepath=H+"done.blend")
