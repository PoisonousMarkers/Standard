import sys,collections
sys.argv=['make.py','x',sys.argv[1]]
sys.path.insert(0,'.')
import box as B,kit,real as R,tech
cnt=collections.Counter();num=collections.Counter()
import steelbox as M, inspect
seen=set()
B.begin(3)
def tri(o): return sum(len(f.vertices)-2 for f in o.data.polygons)
getattr(M,sys.argv[2])()
for p in B.S.parts.values():
    for o in p['objs']:
        t=tri(o);k=(o.data.materials[0].name,t);cnt[k]+=t;num[k]+=1
for k,v in cnt.most_common(28): print(k,num[k],v)
print(B.triangles())
