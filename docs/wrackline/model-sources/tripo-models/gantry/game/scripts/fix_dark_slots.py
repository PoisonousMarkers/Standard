"""python3 fix_dark_slots.py: the black core behind the slots of the bridge arms caught paint from the plates in front of it; gives it one even black (sheet B). The old sheets stay as *_before.png"""
import sys,os,shutil; H=os.path.dirname(os.path.abspath(__file__))+"/"
import bpy,numpy as np
from PIL import Image
with bpy.data.libraries.load(H+"done_B.blend") as (a,b): b.objects=["lo_body"]
me=b.objects[0].data; uv=me.uv_layers[0].uv; pics={}
for k in("albedo","orm","normal"):
    f=H+f"gantry_B_{k}.png"; g=f.replace(".png","_before.png")
    if not os.path.exists(g): shutil.copy(f,g)
    pics[k]=np.array(Image.open(g).convert("RGB"))
N=pics["albedo"].shape[0]; M=np.zeros((N,N),bool); n=0
for p in me.polygons:
    if not me.materials[p.material_index].name.startswith("glass"): continue
    q=np.array([uv[i].vector[:] for i in p.loop_indices])*[N,-N]+[0,N]; a,b=np.clip(np.floor(q.min(0)).astype(int)-2,0,N),np.clip(np.ceil(q.max(0)).astype(int)+3,0,N)
    yy,xx=np.mgrid[a[1]:b[1],a[0]:b[0]]; P=np.stack([xx+.5,yy+.5],-1); d=lambda s,e:(e[0]-s[0])*(P[...,1]-s[1])-(e[1]-s[1])*(P[...,0]-s[0])
    e=[d(q[i],q[(i+1)%3])/(np.linalg.norm(q[(i+1)%3]-q[i])+1e-6) for i in range(3)]; M[a[1]:b[1],a[0]:b[0]]|=np.all([x>=-1.5 for x in e],0)|np.all([x<=1.5 for x in e],0); n+=1
dark=M&(pics["albedo"].max(2)<34); print("X faces",n,"texels",M.sum(),"already black",dark.sum())
for k,x in pics.items(): v=np.median(x[dark],0).astype(np.uint8); x[M]=v; print("X",k,v); Image.fromarray(x).save(H+f"gantry_B_{k}.png")
