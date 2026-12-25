"""Step 1: lay Tripo's two models over the assembled reference; one object per part. Saves lark_fit.blend"""
import sys, os
sys.path[:0]=["/root/work/gk","/root/work/rob","/root/work/src"]
import bpy, numpy as np
import sets, real as R
import gk
from gk import *
R.begin(); sets.lark(); C.view_layer.update()
P={k:[o for o in p["objs"]] for k,p in R.S.parts.items()}
for k,v in P.items():
    c=np.concatenate([[(o.matrix_world@q.co)[:] for q in o.data.vertices] for o in v]); print(k,len(v),sum(len(o.data.polygons) for o in v),c.min(0).round(4),c.max(0).round(4))
keep={}
for k in ("body","belly","rotor","stator","guns","camera","skid"):
    os_=[]
    for o in P[k]:
        n=o.copy(); n.data=o.evaluated_get(C.evaluated_depsgraph_get()).to_mesh().copy() if False else o.data.copy(); n.modifiers.clear(); C.scene.collection.objects.link(n); os_.append(n)
    keep[k]=os_
A=load("/root/work/glb/larkA.glb","larkA"); B=load("/root/work/glb/larkB.glb","larkB")
isl=islands(A,2000); 
for o in isl: print("A",stat(o))
A=isl[0]
fit(A,P["body"]+P["belly"],points=4000)
bi=islands(B,2000)
for o in bi: print("B",o.name,stat(o))
bi.sort(key=lambda o:-(coords(o)[:,2].max()+coords(o)[:,2].min()))
names=["rotor","stator","guns","camera","skid"]
assert len(bi)==5,len(bi)
A.name=A.data.name="shell"; T=dict(shell=A)
for n,o in zip(names,bi):
    o.name=o.data.name=n; T[n]=o; fit(o,P[n],trim=.95)
    print(n,stat(o))
for k,v in keep.items():
    j=join(v,"ref_"+k)
for o in list(D.objects):
    if o not in T.values() and not o.name.startswith("ref_"): D.objects.remove(o)
bpy.ops.wm.save_as_mainfile(filepath="/root/work/lark/lark_fit.blend")
say("saved")
