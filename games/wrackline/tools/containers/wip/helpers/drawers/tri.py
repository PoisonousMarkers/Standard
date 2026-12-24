import sys; sys.path.insert(0,'/home/user/standard/games/wrackline/tools/containers')
import box as B, drawers, collections
B.begin(5); getattr(drawers,sys.argv[1])(); print(B.triangles(), B.check(sys.argv[1]))
c=collections.Counter(); m=collections.Counter()
for n,p in B.S.parts.items():
    for o in p['objs']:
        t=sum(len(f.vertices)-2 for f in o.data.polygons); k=(o.data.materials[0].name if o.data.materials else '?', t); c[k]+=t; m[k]+=1
for k,t in c.most_common(22): print(k,m[k],t)
