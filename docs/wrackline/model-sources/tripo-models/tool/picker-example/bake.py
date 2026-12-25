"""python3 bake.py SIZE [uv]   (after dense.py: the full mockup, and light.py: the light version)"""
import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__))]; sys.dont_write_bytecode=True
import bpy, numpy as np
CH=(2.,1.,2.); SIZE=int(sys.argv[1]); W=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/"
bpy.ops.wm.open_mainfile(filepath=W+"hi.blend")
from gk2 import *
need=("body","arm_FL","wheel_FL","weak_battery","head","lamp","emitter_L"); GL=("cell_glass","slot_red","head_lamp")
def split(obs): return [o for o in obs if o.data.materials[0].name.split(".")[0] not in GL],[o for o in obs if o.data.materials[0].name.split(".")[0] in GL]
HI={o.name[3:]:o for o in D.objects if o.name.startswith("hi_")}; LO={}
def take(dst,part,obs,pre):
    a,g=split(obs)
    for k,q in ((part,a),(part+"_glow",g)):
        if q: dst[k]=join(q,pre+k)
with D.libraries.load(W+"lo.blend") as (a,b): b.objects=a.objects; b.scenes=a.scenes
AX=eval(b.scenes[0]["axle"])["wheel_FL"]; NC=eval(b.scenes[0]["ncopy"]); g={n:[] for n in need}; reps={}
for o in b.objects: C.scene.collection.objects.link(o); shade(o); (reps.setdefault(o["part"]+"_"+o["rep"],[]) if o.get("rep") else g[o["part"]]).append(o)
for n in need: take(LO,n,g[n],"lo_")
for k,q in reps.items(): LO[k]=join(q,"lo_"+k); HI[k]=HI[k.rsplit("_",1)[0]]
for k in LO: say(k,len(LO[k].data.polygons),len(HI[k].data.polygons))
wt=dict(body=.95,arm_FL=.85,wheel_FL=.85,wheel_FL_lug=.8,wheel_FL_spoke=.6,weak_battery=1.15,weak_battery_glow=.7,emitter_L_glow=.7,lamp=1.1,lamp_glow=2.2,head=1.0,emitter_L=1.1)
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); EV=[LO[k] for k in LO]
def ghost(k,m): o=dup(LO[k],"ghost"); o.data.transform(m); return o
gh=[ghost(k,m) for k,ms in dict(arm_FL=(MX,MY,MX@MY),emitter_L=(MX,)).items() for m in ms]+[turned(LO["wheel_FL_"+r],NC[r],AX,"ghost") for r in NC]
ex=exposure(EV,EV+gh); W_={}
for o in gh: D.objects.remove(o)
for k,o in LO.items():
    e=flat_max(o,ex[o.name]); z=np.array([p.normal.z for p in o.data.polygons]); w=np.where(e<.03,.25,np.where(e<.14,.55,1.)); w=np.where((z<-.8)&(w>.6),.6,w) if k in("body","head","emitter_L") else w
    W_[o.name]=w*wt[k] if not k.endswith("glow") else np.full(len(e),wt[k])
unwrap2([LO[k] for k in LO],SIZE,3 if SIZE>1500 else 2,W_,CH)
if "uv" in sys.argv: bpy.ops.wm.save_as_mainfile(filepath=W+"uv.blend"); sys.exit()
q=(2,12,2) if SIZE<2048 else (3,32,3)
reach={None:.0048}; reach["lo_weak_battery_glow"]=.003
# a dense mesh may stand in one pair only: copies for the lugs and spokes
PAIRS=[]; used=set()
for k in LO:
    h=HI[k]
    if h.name in used: h=dup(h,"hi2_"+k)
    used.add(h.name); PAIRS.append((LO[k],[h]))
# the dark clamps round the red tubes go on the tube's own part of the sheet
cl=dup(HI["emitter_L"],"clamps"); bm=bm_of(cl); names=[m.name for m in cl.data.materials]
bmesh.ops.delete(bm,geom=[f for f in bm.faces if not names[f.material_index].startswith("polymer")],context="FACES"); bm.to_mesh(cl.data); bm.free()
dk=flat_material("dark0","#050505",.6); cl.data.materials.clear(); cl.data.materials.append(dk)
PAIRS=[(l,h+[cl]) if l.name=="lo_emitter_L_glow" else (l,h) for l,h in PAIRS]
pics=halve(bake(PAIRS,SIZE*2,reach=reach,ao=.05,samples=q))
for k,a in pics.items(): Image.fromarray(a).save(W+f"picker_{k}.png")
bpy.ops.wm.save_as_mainfile(filepath=W+"done.blend")
exec(open(W+"write_out.py").read())
