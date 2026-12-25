"""python3 s2.py A|B SIZE [uv]"""
import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__)),__import__("os").path.dirname(__import__("os").path.abspath(__file__))]; sys.dont_write_bytecode=True
import bpy, numpy as np
SH,SIZE=sys.argv[1],int(sys.argv[2]); W=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/"; CH=(2.,1.,2.)
bpy.ops.wm.open_mainfile(filepath=W+"hi.blend")
from gk2 import *
from glow import GL
A_=("strut1","leg1","leg-1","foot1","wheel1"); B_=("strut-1","body","turret","eye","core","head"); USE=A_ if SH=="A" else B_
HI={o.name[3:]:o for o in D.objects if o.name.startswith("hi_")}
with D.libraries.load(W+"lo.blend") as (a,b): b.objects=a.objects; b.scenes=a.scenes
AX=eval(b.scenes[0]["axle"]); NC=eval(b.scenes[0]["ncopy"]); G_={}
for o in b.objects:
    C.scene.collection.objects.link(o)
    if not len(o.data.polygons): D.objects.remove(o); continue
    shade(o); k=o["part"]+("_"+o["rep"] if o.get("rep") else "")+("_glow" if o.data.materials[0].name.split(".")[0] in GL else ""); G_.setdefault(k,[]).append(o)
LO={k:join(q,"lo_"+k) for k,q in G_.items()}
def dense(k):
    p,g=k.split("_")[0],k.endswith("_glow"); return HI[p+"_glow" if g else p]
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=Matrix.Identity(4)
def ghost(o,m): o=dup(o,"ghost"); o.data.transform(m); return o
gh=[ghost(LO["body"],MX)]+[ghost(LO[k],m) for k in("strut1","leg1") for m in(MY,MX@MY)]+[ghost(LO["foot1"],m) for m in(MX,MY,MX@MY)]
wh=join([dup(LO["wheel1"],"ghost")]+[turned(LO["wheel1_"+r],NC[r],AX["wheel1"],"ghost") for r in("lug","spoke")],"ghost")
T2=Matrix.Translation((0,1.89,0)); gh+=[ghost(wh,m@t) for m in(I,MX,MY,MX@MY) for t in(I,T2)]+[turned(LO["head_pod"],8,AX["head"],"ghost")]; D.objects.remove(wh)
MY_={k:o for k,o in LO.items() if k.split("_")[0] in USE}
ex=exposure(list(MY_.values()),list(LO.values())+gh,above=.3)
for o in gh: D.objects.remove(o)
# what a player on the ground sees closest gets most: feet and shins, less the higher it is
wt=dict(foot1=1.25,wheel1=1.1,leg1=1.0,strut1=.82,body=.8,turret=.85,eye=1.3,eye_glow=1.6,core=1.1,core_glow=.8,head=1.0); wt["leg-1"]=1.0; wt["strut-1"]=.82; W_={}
for k,o in MY_.items():
    e=flat_max(o,ex[o.name]); z=np.array([p.normal.z for p in o.data.polygons]); v=wt.get(k,wt[k.split("_")[0]])
    w=np.select([e<.02,e<.05,e<.10,e<.18],[.15,.3,.5,.75],1.)
    ar=np.array([p.area for p in o.data.polygons]); say("  ",k,"m2",round(ar.sum(),1),"weighted",round((ar*w*w*v*v).sum(),1),[round(ar[w==q].sum(),1) for q in(.15,.3,.5,.75,1.)])
    W_[o.name]=np.full(len(e),float(v)) if k.endswith("glow") else w*v
unwrap2(list(MY_.values()),SIZE,2,W_,CH)
if "uv" in sys.argv: sys.exit()
PAIRS=[]; used=set()
for k,o in MY_.items():
    h=dense(k)
    if h.name in used: h=dup(h,"hi2_"+k)
    used.add(h.name); PAIRS.append((o,[h]))
reach={None:.055,"lo_wheel1":.035,"lo_wheel1_lug":.02}
pics=halve(bake(PAIRS,SIZE*2,reach=reach,ao=.6,samples=(2,12,2) if SIZE<2048 else (3,32,3),apart=30.))
for k,a in pics.items(): Image.fromarray(a).save(W+f"gantry_{SH}_{k}.png")
for o in list(D.objects):
    if o not in list(MY_.values()): D.objects.remove(o)
C.scene["axle"]=str(AX); C.scene["ncopy"]=str(NC); bpy.ops.wm.save_as_mainfile(filepath=W+f"done_{SH}.blend")
