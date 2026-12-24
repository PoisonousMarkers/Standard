import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import make, box as B
from mathutils import Vector
k=sys.argv[1]; make.build(k)
for q in sys.argv[2:]:
    x,z=map(float,q.split(","))
    hits=[]
    for pn,p in B.S.parts.items():
        for o in p["objs"]:
            a=Vector((x,-1,z))
            for _ in range(12):
                ok,loc,n,i=o.ray_cast(a,Vector((0,1,0)))
                if not ok: break
                hits.append((round(loc.y,4),pn,o.data.materials[o.data.polygons[i].material_index].name,"front" if n.y<0 else "back")); a=loc+Vector((0,1e-5,0))
    print(q); [print("   ",h) for h in sorted(hits)[:9]]
