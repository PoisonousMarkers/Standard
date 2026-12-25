import sys; sys.argv=[sys.argv[0]]+sys.argv[1:]
import bpy, numpy as np, math
import sets
from PIL import Image
from mathutils import Vector
for name in sys.argv[1:]:
    _,_,(fx,fy),el,_=sets.build(name); t=math.tan(math.radians(el))
    P=np.array([o.matrix_world@v.co for p in sets.R.S.parts.values() for o in p["objs"] for v in o.data.vertices])
    D=dict(front=(fx,fy,t),left=(-fy,fx,t),back=(-fx,-fy,t),right=(fy,-fx,t)); ims={};ppm={}
    for v,d in D.items():
        m=np.array(Vector(d).to_track_quat("Z","Y").to_matrix()); q=P@m; h=np.ptp(q[:,1]); w=np.ptp(q[:,0])
        im=Image.open(f"{name}_{v}.png").convert("RGB"); a=np.asarray(im).astype(int); bg=a[4,4]; k=np.abs(a-bg).max(2)>14
        r=np.where(k.sum(1)>2)[0]; c=np.where(k.sum(0)>2)[0]; ppm[v]=((r[-1]-r[0])/h+(c[-1]-c[0])/w)/2; ims[v]=(im,(r[0]+r[-1])/2,(c[0]+c[-1])/2,tuple(bg))
        print(name,v,"px/m",(r[-1]-r[0])/h,(c[-1]-c[0])/w)
    s=min(ppm.values())
    for v,(im,cy,cx,bg) in ims.items():
        f=s/ppm[v]; W=round(im.width*f); j=im.resize((W,W),Image.LANCZOS) if f<.999 else im
        S=Image.new("RGB",(2048,2048),bg); S.paste(j,(round(1024-cx*f),round(1024-cy*f))); S.save(f"up_{name}_{v}.png")
