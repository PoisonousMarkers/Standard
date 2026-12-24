import sys;sys.path[:0]=['/home/user/standard/games/wrackline/tools/containers']
import box as B,importlib.util
sp=importlib.util.spec_from_file_location('sealed',sys.argv[2]);m=importlib.util.module_from_spec(sp);sp.loader.exec_module(m)
B.begin(3);getattr(m,sys.argv[1])()
L=[(sum(len(f.vertices)-2 for f in o.data.polygons),n,o.data.materials[0].name,tuple(round(x,3) for x in (sum((v.co for v in o.data.vertices),B.V(0,0,0))/len(o.data.vertices)))) for n,p in B.S.parts.items() for o in p['objs']]
for x in sorted(L,reverse=True)[:22]:print(*x)
import collections;c=collections.Counter()
for t,n,ma,_ in L:c[ma]+=t
print(c,sum(c.values()))
