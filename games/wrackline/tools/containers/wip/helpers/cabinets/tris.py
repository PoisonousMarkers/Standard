import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import make, box as B, collections
make.build(sys.argv[1])
c=collections.Counter(); n=collections.Counter()
for pn,p in B.S.parts.items():
    for o in p["objs"]:
        t=sum(len(f.vertices)-2 for f in o.data.polygons)
        b=[max(v.co[i] for v in o.data.vertices)-min(v.co[i] for v in o.data.vertices) for i in range(3)]
        key=(o.data.materials[0].name,pn,tuple(round(sorted(b)[-1]*20)/20 for _ in [0]))
        c[key]+=t; n[key]+=1
for k,v in c.most_common(22): print(v,n[k],k)
