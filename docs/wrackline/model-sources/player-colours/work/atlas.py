"""Gives every part of the player and its gear a place of its own in three pictures (cloth, hardware, gear).

Only TEXCOORD_0 changes: each group of points that shares a patch of the old picture keeps its unrolled shape, is brought
back to true proportions, and gets its own rectangle. Writes atlas.npz with the new coordinates and all geometry.
"""
import bpy
import sys, pickle, numpy as np
from glbio import load
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components as cc
M='/tmp/w/eng/games/wrackline/assets/models/'
S='/tmp/w/pc/orig/'
FILES=[S+'wracker.glb']+[S+f+'.glb' for f in('small_pack','pack','big_pack','vest_50','vest_75','quiet_boots')]
def comp(ix,n):
    e=np.concatenate([ix[:,[0,1]],ix[:,[1,2]]]);return cc(coo_matrix((np.ones(len(e)),(e[:,0],e[:,1])),(n,n)),directed=False)
prims=[];seen={}
for f in FILES:
    j,rd=load(f);name=f.split('/')[-1][:-4]
    for m in j['meshes']:
        for k,q in enumerate(m['primitives']):
            a=q['attributes'];P=rd(a['POSITION']).astype(float);mat=j['materials'][q['material']]['name']
            if mat in('Opaque glass','ID blue'):
                prims.append(dict(file=name,mesh=m['name'],k=k,mat=mat,group=None,P=P,N=rd(a['NORMAL']).astype(float),I=rd(q['indices']).reshape(-1,3).astype(int)));continue
            g=('cloth' if mat=='Storm cloth' else 'hard') if name=='wracker' else 'gear'
            d=dict(file=name,mesh=m['name'],k=k,mat=mat,group=g,P=P,N=rd(a['NORMAL']).astype(float),I=rd(q['indices']).reshape(-1,3).astype(int),U0=rd(a['TEXCOORD_0']).astype(float))
            if 'JOINTS_0' in a:
                W=rd(a['WEIGHTS_0']).astype(float);J=rd(a['JOINTS_0']);d['J']=J[np.arange(len(J)),W.argmax(1)]
            key=(P.tobytes(),d['I'].tobytes(),d['U0'].tobytes())
            d['same']=seen.get(key);seen.setdefault(key,len(prims))
            n,l=comp(d['I'],len(P));d['isl']=l
            _,w=np.unique(np.round(P,5),axis=0,return_inverse=True);w=w.ravel();np_,lp=comp(w[d['I']],w.max()+1);d['part']=lp[w]
            prims.append(d)
from mathutils import Vector
from mathutils.bvhtree import BVHTree
body=[p for p in prims if p['file']=='wracker']
rng=np.random.default_rng(1)
rays=rng.normal(size=(20,3));rays/=np.linalg.norm(rays,axis=1)[:,None]
def tree(ps):
    v=[];t=[];o=0
    for p in ps: v.append(p['P']);t.append(p['I']+o);o+=len(p['P'])
    return BVHTree.FromPolygons(np.concatenate(v).tolist(),np.concatenate(t).tolist())
trees={}
rects=[]
for pi,p in enumerate(prims):
    if p['group'] is None or p['same'] is not None: continue
    if p['file'] not in trees: trees[p['file']]=tree([q for q in prims if q['file']==p['file']])
    T=trees[p['file']];P,N,I,U=p['P'],p['N'],p['I'],p['U0'];l=p['isl']
    p['nu']=np.zeros_like(U)
    order=np.argsort(l[I[:,0]],kind='stable');tl=l[I[order,0]];cuts=np.searchsorted(tl,np.arange(l.max()+2))
    for i in range(l.max()+1):
        t=I[order[cuts[i]:cuts[i+1]]]
        if len(t)==0: continue
        v=np.unique(t);e1,e2=P[t[:,1]]-P[t[:,0]],P[t[:,2]]-P[t[:,0]];a1,a2=U[t[:,1]]-U[t[:,0]],U[t[:,2]]-U[t[:,0]]
        A=np.linalg.norm(np.cross(e1,e2),axis=1)/2;det=a1[:,0]*a2[:,1]-a1[:,1]*a2[:,0];ok=np.abs(det)>1e-10
        n=np.cross(e1,e2);n=n/(np.linalg.norm(n,axis=1)[:,None]+1e-12);mean=(n*A[:,None]).sum(0);mean/=np.linalg.norm(mean)+1e-12
        x=P[v];U1=None
        if A.sum()>0 and (n@mean)[A>1e-9].min(initial=1)>.62:  # nearly flat: seen straight on, its long side along u
            c=x.mean(0);up=np.array([0,1.,0]) if abs(mean[1])<.9 else np.array([0,0,1.]);a_=np.cross(up,mean);a_/=np.linalg.norm(a_);b_=np.cross(mean,a_)
            q=np.stack([(x-c)@a_,-(x-c)@b_],1);best=None
            for deg in range(0,90,3):
                t_=np.radians(deg);r_=q@np.array([[np.cos(t_),-np.sin(t_)],[np.sin(t_),np.cos(t_)]]);wh_=np.ptp(r_,axis=0)
                if best is None or wh_.prod()<best[0]*.97: best=(wh_.prod(),r_)
            if A.sum()/best[0]>.5: U1=best[1]
        if U1 is None:  # unrolled: every row and column as wide as it is on average
            with np.errstate(all='ignore'):
                du=np.linalg.norm((e1*a2[:,1:2]-e2*a1[:,1:2])/det[:,None],axis=1);dv=np.linalg.norm((e2*a1[:,0:1]-e1*a2[:,0:1])/det[:,None],axis=1)
            cols=[]
            for ax,D in((0,du),(1,dv)):
                val=U[v,ax];kn=np.unique(np.round(val,4));dens_=np.zeros(max(len(kn)-1,1))
                tu=np.round(U[t][:,:,ax],4);a0,a1_=tu.min(1),tu.max(1);wd=np.diff(kn)
                for h in range(len(kn)-1):
                    m=ok&(a0<=kn[h]+1e-6)&(a1_>=kn[h+1]-1e-6);dens_[h]=np.average(D[m],weights=A[m]/(a1_-a0)[m]+1e-15) if m.any() else np.nan
                if np.isnan(dens_).all(): dens_[:]=np.sqrt(max(A.sum(),1e-10))/max(np.ptp(val),1e-6)
                dens_=np.where(np.isnan(dens_),np.nanmean(dens_),dens_)
                pos=np.r_[0,np.cumsum(dens_*wd)] if len(kn)>1 else np.zeros(1)
                cols.append(np.interp(val,kn,pos))
            U1=np.stack(cols,1)
        U1=U1-U1.min(0);p.setdefault('flat',np.zeros_like(U))[v]=U1;wh=np.maximum(np.ptp(U1,axis=0),1e-5)
        # how much of it can be seen
        pick=rng.choice(len(t),min(12,len(t)),p=A/A.sum() if A.sum()>0 else None)
        see=0;tot=0
        for q in pick:
            c=P[t[q]].mean(0);n=np.cross(e1[q],e2[q]);n/=np.linalg.norm(n)+1e-12
            for r in rays:
                if r@n<.05: continue
                tot+=1;see+=T.ray_cast(Vector(c+n*4e-4),Vector(r),1.5)[0] is None
        see/=max(tot,1)
        dens=1.0 if see>.04 else .55 if see>0.005 else .13
        if p['mesh']=='body_helmet' and p['mat']=='Coated hardware' and A.sum()>.02: dens*=1.25
        if p['file']=='gear_holster': dens*=.8
        rects.append(dict(p=pi,v=v,lo=U[v].min(0),wh=wh,dens=dens,A=A.sum(),see=see))
print(len(rects),'islands')
# Boots and gloves: the right one shares the patch of the left one, mirrored.
from scipy.spatial import cKDTree
twins=[];keep=[];by={}
for r in rects:
    p=prims[r['p']];r['twin']=None;keep.append(r)
    if p['mesh'] not in('body_boots','body_hands','quiet_boots_mesh','body_arms','vest_50_mesh','vest_75_mesh') or (p['mesh']=='body_arms' and p['mat']=='Storm cloth'): continue
    X=p['P'][r['v']]
    for o in by.get((r['p'],len(r['v'])),[]):
        Y=p['P'][o['v']]*[-1,1,1]
        if np.abs(X.mean(0)-Y.mean(0)).max()>1e-4: continue
        for flip in(0,1,2,3):
            u=p['U0'][o['v']]-o['lo'];w=p['U0'][r['v']]-r['lo'];m=u.max(0)
            u=np.where([flip&1,flip&2],m-u,u)
            d,i=cKDTree(np.c_[Y,u*.05]).query(np.c_[X,w*.05])
            if d.max()<4e-4 and len(set(i))==len(i): r['twin']=(o,i);break
        if r['twin']: break
    if r['twin']: keep.pop();twins.append(r)
    else: by.setdefault((r['p'],len(r['v'])),[]).append(r)
rects=keep;print(len(twins),'mirrored twins share',sum(t['A'] for t in twins))
def pack(w,h,R):
    """Lowest place on the skyline, widest and tallest first. Returns the places, or None when they do not fit."""
    order=np.lexsort((-w,-h));xs=[0];ys=[0];out=np.zeros((len(w),2),int)
    for k in order:
        W,H=w[k],h[k];best=None
        for i in range(len(xs)):
            x=xs[i]
            if x+W>R: break
            y=0;j=i
            while j<len(xs) and xs[j]<x+W: y=max(y,ys[j]);j+=1
            if y+H<=R and(best is None or(y,x)<best[:2]): best=(y,x)
        if best is None: return None
        y,x=best;out[k]=(x,y);end=x+W;nx=[];ny=[]
        last=0
        for j in range(len(xs)):
            if xs[j]<=end: last=ys[j]
        for j in range(len(xs)):
            if xs[j]<x: nx.append(xs[j]);ny.append(ys[j])
        nx.append(x);ny.append(y+H)
        if end<R and end not in xs: nx.append(end);ny.append(last)
        for j in range(len(xs)):
            if xs[j]>=end: nx.append(xs[j]);ny.append(ys[j])
        xs,ys=nx,ny
    return out
R=2048;PAD=3
for g in('cloth','hard','gear'):
    rs=[r for r in rects if prims[r['p']]['group']==g]
    wh=np.array([r['wh'] for r in rs]);d=np.array([r['dens'] for r in rs]);turn=wh[:,1]>wh[:,0] if g!='x' else None
    lo,hi=200,4000;best=None
    for _ in range(14):
        s=(lo+hi)/2;px=np.maximum(np.ceil(wh*s*d[:,None]),2).astype(int)
        wide=np.where(turn,px[:,1],px[:,0])+2*PAD;tall=np.where(turn,px[:,0],px[:,1])+2*PAD
        got=pack(wide,tall,R) if wide.max()<=R and (wide*tall).sum()<=R*R else None
        if got is None: hi=s
        else: lo=s;best=(s,got,px)
    s,got,px=best;print(g,len(rs),'px per m %.0f (%.2f mm)'%(s,1000/s),'filled %.2f'%((px[:,0]*px[:,1]).sum()/R/R),'area %.2f'%sum(r['A'] for r in rs))
    for r,at,tn,q in zip(rs,got,turn,px):
        p=prims[r['p']];uv=p['flat'][r['v']]/r['wh']  # 0..1
        uv=uv*q
        if tn: uv=np.stack([uv[:,1],q[0]-uv[:,0]],1)
        p['nu'][r['v']]=(uv+at+PAD)/R
        r['at']=at;r['turn']=bool(tn);r['scale']=s*r['dens']
for r in twins:
    o,i=r['twin'];p=prims[r['p']];p['nu'][r['v']]=p['nu'][o['v'][i]]
for p in prims:
    if p.get('same') is not None: p['nu']=prims[p['same']]['nu']
pickle.dump((prims,rects),open('/tmp/w/pc/work/atlas.pkl','wb'))
