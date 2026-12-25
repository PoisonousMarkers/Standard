import bpy, sys, os, numpy as np, time
os.environ["STYLES_SRC"]="/root/work/src"; sys.path[:0]=["/root/work/hal","/root/work/src"]
from mathutils.bvhtree import BVHTree
import shape as H, real as R
H.make()
V=[];F=[]
for n,p in R.S.parts.items():
    for o in p["objs"]:
        m=o.matrix_world; b=len(V); V+= [m@v.co for v in o.data.vertices]; F+=[[b+i for i in f.vertices] for f in o.data.polygons]
draft=np.array(V); print("draft",draft.min(0),draft.max(0))
bvh=BVHTree.FromPolygons(V,F)
bpy.ops.import_scene.gltf(filepath="/root/work/glb/h2.glb")
o=[x for x in bpy.context.selected_objects if x.type=='MESH'][0]
co=np.empty(len(o.data.vertices)*3,np.float32); o.data.vertices.foreach_get("co",co); co=co.reshape(-1,3); M=np.array(o.matrix_world); co=co@M[:3,:3].T+M[:3,3]
print("tripo",co.min(0),co.max(0))
np.save("/root/work/hg/co.npy",co)
rng=np.random.default_rng(0); S=co[rng.choice(len(co),6000,False)]
best=None
for rot in range(4):
    a=rot*np.pi/2; r=np.array([[np.cos(a),-np.sin(a),0],[np.sin(a),np.cos(a),0],[0,0,1]]); q=S@r.T; full=co@r.T
    s=(draft.max(0)-draft.min(0))/(full.max(0)-full.min(0)); s[:]=s[1] if s[1]<1.2 and s[1]>.5 else 1; t=(draft.max(0)+draft.min(0))/2-s*(full.max(0)+full.min(0))/2
    for it in range(40):
        p=q*s+t; near=np.array([bvh.find_nearest(x)[0] for x in p]); d=np.linalg.norm(near-p,axis=1); k=d<np.quantile(d,.85)
        for i in range(3):
            A=np.stack([q[k,i],np.ones(k.sum())],1); s[i],t[i]=np.linalg.lstsq(A,near[k,i],rcond=None)[0]
    print(rot*90,"scale",s,"off",t,"median mm",np.median(d)*1000,"p90",np.quantile(d,.9)*1000,"p99",np.quantile(d,.99)*1000)
    if best is None or np.median(d)<best[0]: best=(np.median(d),r,s.copy(),t.copy())
np.savez("/root/work/hg/align.npz",r=best[1],s=best[2],t=best[3])
