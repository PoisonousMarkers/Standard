"""python3 fixslots.py: takes light and dark specks off the slot floors (the paint ray caught the tube's collar), writes picker.glb again"""
import sys,os; H=os.path.dirname(os.path.abspath(__file__))+"/"; sys.path[:0]=[H,"/mnt/project-files/art/wrackline/reference-match"]; sys.dont_write_bytecode=True
import bpy, numpy as np
from PIL import Image
bpy.ops.wm.open_mainfile(filepath=H+"done.blend")
from gk2 import *
W=H; LO={o.name[3:]:o for o in D.objects if o.name.startswith("lo_")}; 
with D.libraries.load(H+"lo.blend") as (a,b): b.scenes=a.scenes
AX=eval(b.scenes[0]["axle"]); NC=eval(b.scenes[0]["ncopy"])
if isinstance(AX,dict): AX=AX.get("wheel_FL",AX)
pics={k:np.array(Image.open(H+f"picker_{k}.png")) for k in("albedo","orm","normal")}; N=pics["albedo"].shape[0]
o=LO["emitter_L"]; me=o.data; uv=me.uv_layers[0].uv; ROWS=__import__("style_c_picker").ROWS; tot=0
for r in ROWS:
    for sg in(-1,1):
        m=np.zeros((N,N),bool); k=0
        for p in me.polygons:
            c=np.mean([me.vertices[i].co[:] for i in p.vertices],axis=0)
            if p.normal.z*-sg>.9 and abs(c[2]-(r+sg*.013))<.003 and abs(c[0]-.202)<.069 and -.566<c[1]<-.52:
                q=np.array([uv[i].vector[:] for i in p.loop_indices])*[N,-N]+[0,N]; a,b=np.floor(q.min(0)).astype(int),np.ceil(q.max(0)).astype(int)+1; k+=1
                yy,xx=np.mgrid[a[1]:b[1],a[0]:b[0]]; P=np.stack([xx+.5,yy+.5],-1); d=lambda s,e: (e[0]-s[0])*(P[...,1]-s[1])-(e[1]-s[1])*(P[...,0]-s[0])
                e=[d(q[i],q[(i+1)%3]) for i in range(3)]; I_=np.all([x>=-1.5 for x in e],0)|np.all([x<=1.5 for x in e],0); m[a[1]:b[1],a[0]:b[0]]|=I_
        if not k: continue
        A=pics["albedo"][m].astype(float); O=pics["orm"][m].astype(float); L=A.max(1); md=np.median(A,0); mo=np.median(O,0)
        bad=(np.abs(A-md).max(1)>14)|(L<md.max()*.8)|(np.abs(O[:,2]-mo[2])>40)|(O[:,0]<mo[0]*.72); B=np.zeros((N,N),bool); B[m]=bad
        for _ in range(2): B|=np.roll(B,1,0)|np.roll(B,-1,0)|np.roll(B,1,1)|np.roll(B,-1,1)
        B&=m; good=m&~B; tot+=B.sum(); print("X row",r,sg,k,"texels",m.sum(),"replaced",B.sum())
        if good.sum()<20: print("X skipped"); continue
        for x in pics.values(): x[B]=np.median(x[good],0).astype(np.uint8)
for k,a in pics.items(): Image.fromarray(a).save(H+f"picker_{k}_clean.png")
exec(open(H+("out.py" if os.path.exists(H+"out.py") else "write_out.py")).read())
