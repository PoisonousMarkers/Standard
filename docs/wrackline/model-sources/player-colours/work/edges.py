"""How far each texel is from an edge that sticks out (or runs in), measured along the part it belongs to."""
import bpy,sys,pickle,numpy as np,time
from scipy.spatial import cKDTree
R=int(sys.argv[1]);prims,rects=pickle.load(open('atlas.pkl','rb'))
def lines(p,limit=.45):
    P,I=p['P'],p['I'];_,w=np.unique(np.round(P,5),axis=0,return_inverse=True);w=w.ravel();n=np.cross(P[I[:,1]]-P[I[:,0]],P[I[:,2]]-P[I[:,0]]);A=np.linalg.norm(n,axis=1);n/=A[:,None]+1e-15
    d={};out=[];inn=[]
    for t in range(len(I)):
        if A[t]<1e-12: continue
        for a,b in((0,1),(1,2),(2,0)):
            k=(min(w[I[t,a]],w[I[t,b]]),max(w[I[t,a]],w[I[t,b]]));d.setdefault(k,[]).append((t,I[t,a],I[t,b]))
    for k,v in d.items():
        if len(v)!=2: continue
        (t,a,b),(q,_,_)=v;c=n[t]@n[q]
        if c>np.cos(limit): continue
        s=(P[I[q]].mean(0)-P[a])@n[t]
        m=max(int(np.linalg.norm(P[a]-P[b])/.0015),1);x=P[a]+(P[b]-P[a])*((np.arange(m+1)/m)[:,None]);(out if s<0 else inn).append(np.c_[x,np.full(len(x),p['part'][a]*1.)])
    return [np.concatenate(x) if x else np.zeros((0,4)) for x in(out,inn)]
import os
for g in os.environ.get('G','cloth hard gear').split():
    t0=time.time();z=np.load(f'maps_{g}_{R}.npz');P,pr,pa=z['P'],z['prim'],z['part'];o=np.full((len(P),2),.05,np.float32)
    for pi in np.unique(pr):
        m=np.nonzero(pr==pi)[0];q=np.c_[P[m],pa[m]*1.]
        for k,x in enumerate(lines(prims[pi])):
            if len(x): o[m,k]=np.minimum(cKDTree(x).query(q,workers=-1,distance_upper_bound=.05)[0],.05)
    np.save(f'edge_{g}_{R}.npy',o);print(g,'%.0f s'%(time.time()-t0),flush=True)
