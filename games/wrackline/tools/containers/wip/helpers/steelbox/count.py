import sys,collections
sys.path.insert(0,'/home/user/standard/games/wrackline/tools/containers')
import box as B, importlib, steelbox
for kind in sys.argv[1:]:
    B.begin(sum(map(ord,kind))%97); getattr(steelbox,kind)()
    c=collections.Counter(); n=collections.Counter()
    for p,d in B.S.parts.items():
        for o in d["objs"]:
            m=o.data; t=sum(len(f.vertices)-2 for f in m.polygons); k=(p,m.materials[0].name if m.materials else '?',t); c[k]+=t; n[k]+=1
    print(kind,sum(c.values()))
    for k,v in c.most_common(28): print(v,n[k],k)
