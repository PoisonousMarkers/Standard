"""adds the halves the game cuts (height 1.34) : python3 -I halves.py in.glb out.mdl"""
import sys,os
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from glb2mdl import load,write
def clip(p,f,j,w,h,s):
    V=[];F=[];E=[]
    def add(q): V.append(np.array(q)); return len(V)-1
    for t in f:
        kept=[];a_=None;b_=None
        for k in range(3):
            a,b=p[t[k]].astype(float),p[t[(k+1)%3]].astype(float);da,db=s*(a[1]-h),s*(b[1]-h)
            if da>=0:kept.append(a)
            if (da>=0)!=(db>=0):
                c=a+(b-a)*da/(da-db);c[1]=h;kept.append(c)
                if da>=0:a_=c
                else:b_=c
        if len(kept)<3:continue
        i=[add(q) for q in kept]
        for k in range(1,len(i)-1):F.append((i[0],i[k],i[k+1]))
        if a_ is not None:E.append((a_,b_))
    loops=0
    while E:
        L=list(E.pop());more=True
        while more:
            more=False
            for i,e in enumerate(E):
                if np.linalg.norm(e[0]-L[-1])<1e-5:L.append(e[1]);E.pop(i);more=True;break
        loops+=1;c=add(np.mean(L[:-1],0))
        for a,b in zip(L,L[1:]):F.append((c,add(b),add(a)))
    n=len(V);print(s,loops,'loops',n,'verts');return np.array(V),np.array(F),np.tile(j[0],(n,1)),np.tile(w[0],(n,1))
J,M=load(sys.argv[1])
for n,p,f,j,w in list(M):
    if n.startswith('plate_side_'):
        for s,x in((1,' upper'),(-1,' lower')):M.append((n+x,*clip(p,f,j,w,1.34,s)))
write(sys.argv[2],J,M)
