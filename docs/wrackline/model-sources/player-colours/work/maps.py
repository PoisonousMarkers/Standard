"""Turns the new layout into maps: for each filled texel its place, normal, directions, part and how much light reaches it."""
import bpy,sys,pickle,numpy as np,time
from numba import njit
from embreex import rtcore_scene as rtcs
from embreex.mesh_construction import TriangleMesh
R=int(sys.argv[1]);RAYS=int(sys.argv[2]) if len(sys.argv)>2 else 32
prims,rects=pickle.load(open('atlas.pkl','rb'))
@njit(cache=True)
def raster(uv,I,R,tid,bary,first,grow):
    for t in range(len(I)):
        a,b,c=uv[I[t,0]],uv[I[t,1]],uv[I[t,2]]
        d=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
        if abs(d)<1e-9: continue
        x0=max(int(min(a[0],b[0],c[0])-grow),0);x1=min(int(max(a[0],b[0],c[0])+grow)+1,R-1)
        y0=max(int(min(a[1],b[1],c[1])-grow),0);y1=min(int(max(a[1],b[1],c[1])+grow)+1,R-1)
        la=np.hypot(c[0]-b[0],c[1]-b[1]);lb=np.hypot(a[0]-c[0],a[1]-c[1]);lc=np.hypot(b[0]-a[0],b[1]-a[1])
        for y in range(y0,y1+1):
            for x in range(x0,x1+1):
                px,py=x+.5,y+.5
                wa=((b[0]-px)*(c[1]-py)-(b[1]-py)*(c[0]-px))/d
                wb=((c[0]-px)*(a[1]-py)-(c[1]-py)*(a[0]-px))/d
                wc=1-wa-wb
                # signed distance outside, in texels
                out=max(-wa*abs(d)/la,-wb*abs(d)/lb,-wc*abs(d)/lc)
                if out<=grow and out<bary[y,x,2]:
                    s=0.
                    qa,qb,qc=max(wa,0.),max(wb,0.),max(wc,0.);s=qa+qb+qc
                    tid[y,x]=first+t;bary[y,x,0]=qb/s;bary[y,x,1]=qc/s;bary[y,x,2]=max(out,0.)
scene={}
def scene_of(name):
    if name not in scene:
        s=rtcs.EmbreeScene();v=[];i=[];o=0
        for p in prims:
            if p['file']==name or (name!='wracker' and p['file']=='wracker' and name!='gear_holster' and not(name.startswith('vest') and p['mesh']=='body_harness') and not(name=='quiet_boots' and p['mesh']=='body_boots')):
                v.append(p['P']);i.append(p['I']+o);o+=len(p['P'])
        TriangleMesh(s,np.concatenate(v).astype(np.float32),np.concatenate(i).astype(np.int32));scene[name]=s
    return scene[name]
rng=np.random.default_rng(3)
import os
for g in os.environ.get('G','cloth hard gear').split():
    t0=time.time();tid=np.full((R,R),-1,np.int32);bary=np.full((R,R,3),9.,np.float32)
    Ps=[];Ns=[];Us=[];Is=[];prim=[];part=[];first=0;vo=0;isl=[]
    for pi,p in enumerate(prims):
        if p['group']!=g or p.get('same') is not None: continue
        own=np.zeros(len(p['P']),bool);ii=np.full(len(p['P']),-1)
        for k,r in enumerate(rects):
            if r['p']==pi: own[r['v']]=True;ii[r['v']]=k
        t=p['I'][own[p['I'][:,0]]]
        raster(p['nu']*R,t,R,tid,bary,first,3.6*R/2048 if R>1024 else 2.)
        Ps.append(p['P']);Ns.append(p['N']);Us.append(p['nu']);Is.append(t+vo);prim+= [pi]*len(t);part.append(p['part'][t[:,0]]);isl.append(ii[t[:,0]]);first+=len(t);vo+=len(p['P'])
    P,N,U,I=map(np.concatenate,(Ps,Ns,Us,Is));prim=np.array(prim);part=np.concatenate(part);isl=np.concatenate(isl)
    yy,xx=np.nonzero(tid>=0);t=tid[yy,xx];b=bary[yy,xx];w=np.stack([1-b[:,0]-b[:,1],b[:,0],b[:,1]],1)
    def lerp(X): return (X[I[t]]*w[:,:,None]).sum(1).astype(np.float32)
    p_=lerp(P);n_=lerp(N);n_/=np.linalg.norm(n_,axis=1)[:,None]+1e-12
    e1,e2=P[I[:,1]]-P[I[:,0]],P[I[:,2]]-P[I[:,0]];a1,a2=U[I[:,1]]-U[I[:,0]],U[I[:,2]]-U[I[:,0]];det=a1[:,0]*a2[:,1]-a1[:,1]*a2[:,0];det=np.where(np.abs(det)<1e-14,1e-14,det)
    Tu=(e1*a2[:,1:2]-e2*a1[:,1:2])/det[:,None]/R;Tv=(e2*a1[:,0:1]-e1*a2[:,0:1])/det[:,None]/R  # metres per texel
    gn=np.cross(e1,e2);gn/=np.linalg.norm(gn,axis=1)[:,None]+1e-12
    # light, on every second texel each way when large
    step=2 if R>2048 else 1
    sel=np.nonzero((yy%step==0)&(xx%step==0))[0]
    ao=np.zeros(len(sel),np.float32);near=np.zeros(len(sel),np.float32);sky=np.zeros(len(sel),np.float32)
    files=np.array([prims[q]['file'] for q in prim]);ft=files[t[sel]]
    for name in np.unique(ft):
        s=scene_of(name);m=np.nonzero(ft==name)[0]
        for c in range(0,len(m),400000):
            q=m[c:c+400000];k=sel[q];o=p_[k];n=np.where((gn[t[k]]*n_[k]).sum(1)[:,None]<0,-gn[t[k]],gn[t[k]]).astype(np.float32);nn=n_[k]
            for r in range(RAYS):
                v=rng.normal(size=o.shape).astype(np.float32);v/=np.linalg.norm(v,axis=1)[:,None];dr=nn+v*.98;dr/=np.linalg.norm(dr,axis=1)[:,None]
                bad=(dr*n).sum(1)<.02;dr[bad]=n[bad]
                d=s.run((o+n*6e-4).astype(np.float32),dr.astype(np.float32),query='DISTANCE');d=np.where(d>1e6,9,d)
                ao[q]+=np.clip(1-d/.22,0,1)**.7;near[q]+=np.clip(1-d/.022,0,1);sky[q]+=(d>8)*(dr[:,1]>.2)
    lut=np.zeros((R//step,R//step,3),np.float32);lut[yy[sel]//step,xx[sel]//step]=np.stack([ao,near,sky],1)/RAYS
    fill=np.zeros((R//step,R//step),np.float32);fill[yy[sel]//step,xx[sel]//step]=1
    import cv2
    ids=np.zeros((R//step,R//step),np.int32)-1;ids[yy[sel]//step,xx[sel]//step]=isl[t[sel]]
    # smooth out the grain, not over the border of a patch
    acc=np.zeros_like(lut);cnt=np.zeros_like(fill);rad=2
    for dy in range(-rad,rad+1):
        for dx in range(-rad,rad+1):
            M=np.roll(ids,(dy,dx),(0,1))==ids;L=np.roll(lut,(dy,dx),(0,1));wgt=np.exp(-(dx*dx+dy*dy)/3.)
            acc+=L*(M*wgt)[:,:,None];cnt+=M*wgt
    lut=acc/np.maximum(cnt,1e-6)[:,:,None]
    if step>1:
        big=cv2.resize(lut*fill[:,:,None],(R,R),interpolation=cv2.INTER_LINEAR);bf=cv2.resize(fill,(R,R),interpolation=cv2.INTER_LINEAR);lut=big/np.maximum(bf,1e-3)[:,:,None]
    ao,near,sky=lut[yy,xx].T
    np.savez(f'maps_{g}_{R}.npz',yy=yy.astype(np.int32),xx=xx.astype(np.int32),P=p_,N=n_.astype(np.float32),Tu=Tu[t].astype(np.float32),Tv=Tv[t].astype(np.float32),prim=prim[t].astype(np.int16),part=part[t].astype(np.int16),isl=isl[t].astype(np.int32),out=b[:,2],ao=ao,near=near,sky=sky)
    print(g,len(yy),'texels, %.0f s'%(time.time()-t0),flush=True)
