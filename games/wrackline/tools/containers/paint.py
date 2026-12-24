"""Paints a baked sheet. All grain comes from the place in space."""
import numpy as np
from scipy import ndimage as nd
_v=None
def _vol():
    global _v
    if _v is None:
        r=np.random.default_rng(7).random((96,96,96)).astype(np.float32); r=nd.gaussian_filter(r,.6,mode='wrap'); r-=r.min(); _v=np.argsort(np.argsort(r.ravel())).reshape(r.shape).astype(np.float32)/r.size
    return _v
def noise(P,cell,oct=4,gain=.55,off=0.):
    o=0;a=1;t=0
    for k in range(oct):
        q=(P/(cell/2**k)+off+17.3*k).T.astype(np.float32)%96; o=o+a*nd.map_coordinates(_vol(),q,order=1,mode='grid-wrap'); t+=a; a*=gain
    o=o/t; return np.clip((o-.5)*(1.6 if oct>1 else 1)+.5,0,1)
ss=lambda a,b,x:(lambda t:t*t*(3-2*t))(np.clip((x-a)/(b-a),0,1))
def lin(h): h=h.lstrip('#'); return np.array([int(h[i:i+2],16)/255 for i in(0,2,4)],np.float32)
# colour, colour under the wear, roughness, metal, how easily it wears, kind
M={0:('#3f4947','#80827c',.52,0,1.,'paint'),1:('#263f36','#74766c',.50,0,.9,'paint'),2:('#6b6962','#a9a79e',.42,.9,.5,'steel'),3:('#24282a','#3a3e40',.82,0,.35,'rubber'),
4:('#a3a299','#c0beb4',.36,.95,.4,'steel'),5:('#b1aea3','#a5a297',.48,0,.55,'paint'),6:('#7d5240','#b98766',.36,.95,.6,'copper'),7:('#9c917c','#d2c6ae',.92,0,.3,'cloth'),
8:('#15181a','#2a2d2f',.80,0,.3,'rubber'),9:('#1c2f30','#1c2f30',.10,0,0,'glass'),10:('#4f8fc6','#7d8890',.42,0,.4,'paint'),11:('#5f5a49','#8e8872',.66,0,.7,'paint'),
12:('#33383b','#75787a',.48,.55,.8,'steel'),13:('#57483a','#80694a',.86,0,.4,'fibre'),14:('#4c514c','#8b8c85',.55,0,.9,'paint'),15:('#454c4a','#8d908c',.50,.7,.9,'tread'),16:('#77746b','#8d897f',.93,0,.3,'concrete')}
def paint(d,look,M=M):
    M={**M,**look.get('M',{})}
    cov=d['cov']; P=d['pos'][cov].astype(np.float32); N=d['nor'][cov].astype(np.float32); A=d['ao'][cov].astype(np.float32).clip(0,1); E=1-d['ed'][cov].astype(np.float32).clip(0,1); K=d['cl'][cov]; C=d['comp'][cov]; ppm=float(d['ppm']); S=float(d['S']); lo,hi=d['lo'],d['hi']; h,w=cov.shape
    px=1/ppm; pt=look.get('outdoor',0); amt=look.get('wear',1.)
    if 'open' in look: q=(K==15)&(N[:,1]>.7); A[q]=1; E[q]=0
    # edges: for every body the widest reach at which most of it still counts as flat
    m=C.max()+1; n=np.bincount(C,minlength=m).astype(float)+1e-9; pick=np.full(m,2)
    for k in(1,0):
        flat=np.bincount(C,weights=(E[:,k]<.22),minlength=m)/n; pick[flat>.5]=k
    edge=np.take_along_axis(E,pick[C][:,None],1)[:,0]
    im=np.zeros((h,w),np.float32); im[cov]=edge; wt=nd.gaussian_filter(cov.astype(np.float32),.8); edge=(nd.gaussian_filter(im,.8)/np.maximum(wt,1e-3))[cov]
    md=np.array([np.percentile(edge[C==c],50) if n[c]>1 else 0 for c in range(m)],np.float32); edge=np.clip(edge-md[C]-.02,0,1)
    big=noise(P,S*.35,4); mid=noise(P,S*.07,5,.62,5.); fine=noise(P,px*9,3,.7,31.); gr=noise(P,px*3,2,.7,77.)
    st=P/np.array([px*7,S*.45,px*7],np.float32); streak=noise(st,1.,3,.6,9.)
    side=1-np.abs(N[:,1]); up=np.clip(N[:,1],0,1); dn=np.clip(-N[:,1],0,1); low=1-(P[:,1]-lo[1])/max(hi[1]-lo[1],1e-6)
    col=np.zeros((len(P),3),np.float32); rgh=np.zeros(len(P),np.float32); met=rgh.copy(); H=rgh.copy(); wearable=rgh.copy(); outer=ss(.25,.75,A[:,1])
    for k in np.unique(K):
        q=K==k; b,u,r,me,ws,kind=M[int(k)]; b,u=lin(b),lin(u); B=np.repeat(b[None],q.sum(),0); s=(1+look.get('tone',.16)*(big[q]-.5)+.10*(mid[q]-.5))[:,None]; B=B*s; R=r+.16*(mid[q]-.5)+.05*(fine[q]-.5); Me=np.full(q.sum(),me,np.float32); hh=np.zeros(q.sum(),np.float32)
        body=pick[C[q]]; W=ss(.17,.36,np.minimum(edge[q]*1.5,.6)*(.45+1.35*mid[q])+.16*(fine[q]-.5)*(edge[q]>.08))*outer[q]*ws*amt
        if kind in('paint',):
            chip=ss(.725,.75,mid[q]*.62+fine[q]*.42+edge[q]*.25-.02)*ss(.4,.6,big[q])*outer[q]*.7*amt*(1 if k!=5 else .5)*look.get('chip',1.); w_=np.clip(np.maximum(W,chip),0,1); hh+=.00022*(fine[q]-.5)-.0*w_; hh-=w_*.35*px; Me=np.maximum(Me,w_*.75 if k!=5 else w_*.1); R=R*(1-w_)+.44*w_; hh+=px*(.09*(gr[q]-.5)+.22*(fine[q]-.5)*(1-w_))
        elif kind=='steel':
            w_=W*.9; hh+=px*(.12*(fine[q]-.5)+.06*(gr[q]-.5)); R=R+.12*(fine[q]-.5)-.12*w_; Me=np.clip(Me+.3*w_,0,1)
        elif kind=='copper':
            w_=W*.6; tar=ss(.45,.8,big[q]*.5+(1-A[q][:,0])*.5+mid[q]*.25); B=B*(1-.42*tar[:,None]); R=R+.2*tar; hh+=px*.08*(fine[q]-.5)
        elif kind in('rubber',): w_=W*.5; hh+=px*.16*(gr[q]-.5); B=B*(1+.12*(gr[q]-.5))[:,None]
        elif kind=='glass': w_=W*0; R=np.full(q.sum(),.08+0.,np.float32)+.05*(mid[q]-.5)
        elif kind=='cloth':
            w_=W*.5
            if look.get('weave'):
                c=look['weave']; a=np.abs(N[q]).argmax(1); X=P[q]; uu=np.where(a==0,X[:,2],X[:,0]); vv=np.where(a==1,X[:,2],X[:,1]); t=np.sin(uu*6.283/c)*np.sin(vv*6.283/c); hh+=px*.35*t; B=B*(1+.07*t+.10*(gr[q]-.5))[:,None]
            else: hh+=px*.08*(fine[q]-.5); B=B*(1+.05*(fine[q]-.5))[:,None]
        elif kind=='fibre': w_=W*.6; hh+=px*.25*(fine[q]-.5); B=B*(1+.35*(fine[q]-.5))[:,None]
        elif kind.startswith('wood'):
            ax='xyz'.index(kind[-1]); c=np.full(3,S*.007); c[ax]=S*.16; X=P[q]+.012*S*(mid[q]-.5)[:,None]*(np.arange(3)!=ax); bd=np.floor(C[q]*7.31%13)/13.
            g_=noise(X/c.astype(np.float32),1.,3,.6,3.+C[q].min()); r_=noise(X/(c*np.where(np.arange(3)==ax,2.2,3.4)).astype(np.float32),1.,2,.6,19.); crack=ss(.80,.88,g_)*ss(.45,.7,big[q])
            B=B*(.74+.42*g_+.34*(r_-.5)+.34*(bd-.5))[:,None]*(1-.55*crack)[:,None]; grey=ss(.35,.75,big[q]*.7+mid[q]*.3)*look.get('grey',.55); B=B*(1-grey[:,None])+(B.mean(1,keepdims=True)*np.array([1.03,1.0,.94],np.float32))*grey[:,None]
            w_=W*.55; R=R+.10*(g_-.5); hh+=px*(.55*(g_-.5)-1.1*crack)
        elif kind=='concrete': w_=W*.8; hh+=px*.5*(fine[q]-.5); B=B*(1+.20*(fine[q]-.5)+.22*(mid[q]-.5))[:,None]
        elif kind=='tread':
            c=look.get('tread',.045); X=P[q]; a=(X[:,0]+X[:,2])/c/1.4142; e=(X[:,0]-X[:,2])/c/1.4142; i=np.floor(a)+np.floor(e); fa,fe=a%1-.5,e%1-.5; o=(i%2==0); la=np.where(o,fa,fe); lb=np.where(o,fe,fa); bar=ss(1.,.72,np.sqrt((la/.40)**2+(lb/.13)**2))*(N[q][:,1]>.7); hh+=bar*1.1*px*1.2; w_=np.clip(W+bar*.55*(.4+mid[q]),0,1); B=B*(1-.10*(1-bar)*(N[q][:,1]>.7))[:,None]; R=R-.10*bar
        w_=np.clip(w_,0,1)[:,None]; B=B*(1-w_)+u*w_*(1+.2*(fine[q]-.5))[:,None]
        col[q]=B; rgh[q]=R; met[q]=Me; H[q]=hh; wearable[q]=kind in('paint','steel','tread','concrete') or kind.startswith('wood')
    # hairline scratches, long across the surface and broken up
    rn=lambda a,b,c:(np.sin(a*127.1+b*311.7+c*74.7)*43758.5453)%1
    for z,(ax,o_) in enumerate((((.9,.35,.2),3.),((-.3,.8,.6),41.),((.2,-.5,.85),63.),((.6,.7,-.4),11.),((-.75,.2,.6),23.))):
        ax=np.array(ax)/np.linalg.norm(ax); u_=np.cross(ax,[.3,.2,.93]); u_/=np.linalg.norm(u_); v_=np.cross(ax,u_); cs=S*(.045+.012*z); t=P@ax/(S*.16)+z*.37; n_=np.abs(N@u_)>np.abs(N@v_); c=np.where(n_,P@v_,P@u_)/cs; i=np.floor(c); it=np.floor(t+rn(i,o_,1)); f=t+rn(i,o_,1)-it
        L0=.3+.4*rn(i,it,o_+2); hl=.10+.30*rn(i,it,o_+3); dist=np.abs(c-i-(.2+.6*rn(i,it,o_))-(f-.5)*.35*(rn(i,it,o_+4)-.5))*cs/px; g_=(rn(i,it,o_+5)>.80)*ss(.95,.25,dist)*ss(hl,hl*.6,np.abs(f-L0))*wearable*outer*amt*(.15+.55*mid)*(np.abs(N@ax)<.5); g_[K==5]*=.45
        col=col*(1-g_[:,None])+lin('#85877f')*g_[:,None]; H-=px*.18*g_; rgh=rgh*(1-g_)+.42*g_
    crev=1-A[:,0]; shade=1-A[:,1]; cream=np.isin(K,(5,7)); glass=K==9
    dirt=np.clip(ss(.30,.85,crev*.75+shade*.35+.45*(mid-.5)),0,1)*(.55+.25*pt); dirt=np.where(cream,dirt*.75,dirt); dirt[glass]*=.4
    silt=pt*np.clip(ss(.80,1.25,low*.70+up*.30+.9*(big-.5)+.7*(mid-.5)),0,1)*.75+look.get('dust',.12)*ss(.4,.9,up*.6+shade*.5+.6*(mid-.5))
    if pt:
        # rust: runs down from gaps and bolts on faces that stand
        ru=ss(.52,.80,crev*.55+streak*.62+.45*(mid-.5))*np.clip(side*1.2,.25,1)*wearable*look.get('rust',.6); wet=ss(.62,.85,streak*.8+.4*(big-.3))*side*.16*wearable
        c=lin('#6e3f24')*(1-.35*fine[:,None]); col=col*(1-ru[:,None])+c*ru[:,None]; rgh=rgh*(1-ru)+.88*ru; met=met*(1-ru); col*=(1-wet)[:,None]; rgh+=wet*.3; H+=px*.3*ru*(fine-.5)
    g=lin(look.get('grime','#26231e')); col=col*(1-dirt[:,None])+g*dirt[:,None]*(.8+.4*fine[:,None]); rgh=rgh*(1-dirt)+.86*dirt; met*=1-dirt*.8
    hand=ss(.45,.8,big*.6+mid*.4)*np.where(cream,.20,.10)*(1-.6*glass); col=col*(1-hand[:,None])+lin('#4a4438')*hand[:,None]*(.9+.2*fine[:,None]); rgh+=hand*.35
    s=lin('#6f6656'); silt=np.where(glass,silt*.3,silt)*.6; col=col*(1-silt[:,None])+s*silt[:,None]; rgh=rgh*(1-silt)+.92*silt; met*=1-silt
    col*=(1-.22*shade)[:,None]
    if 'extra' in look: col,rgh,met,H=look['extra'](d,cov,P,N,K,C,col,rgh,met,H,dict(big=big,mid=mid,fine=fine,edge=edge,A=A,px=px))
    occ=np.clip(A[:,1]*.55+A[:,2]*.45,0,1)*np.clip(.55+.45*A[:,0],0,1)
    idx=nd.distance_transform_edt(~cov,return_distances=False,return_indices=True); full=lambda v:(lambda t:t[idx[0],idx[1]])((lambda t:(t.__setitem__(cov,v),t)[1])(np.zeros((h,w)+v.shape[1:],np.float32)))
    base=full(np.clip(col,0,1)); orm=full(np.stack([occ,np.clip(rgh,.06,1),np.clip(met,0,1)],1)); Hf=full(H)*ppm
    gx=(np.roll(Hf,-1,1)-np.roll(Hf,1,1))*.5; gy=(np.roll(Hf,-1,0)-np.roll(Hf,1,0))*.5; same=nd.minimum_filter(cov,3); k=look.get('relief',1.)*same; nn=np.stack([-gx*k,gy*k,np.ones_like(gx)],2); nn/=np.linalg.norm(nn,axis=2,keepdims=True)
    u8=lambda a:(np.clip(a,0,1)*255+.5).astype(np.uint8); return u8(base),u8(orm),u8(nn*.5+.5)
