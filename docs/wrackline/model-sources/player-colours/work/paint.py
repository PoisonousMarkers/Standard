"""Paints the player: cloth with folds, taped seams and tide marks, coated metal that has worn at its edges, silt from the
boots up. Shape and wear are the same for every colour set; only the colours differ.

    python paint.py RESOLUTION [set ids...]      (after atlas.py, maps.py and edges.py at that resolution)
"""
import bpy,sys,pickle,os,time,numpy as np,cv2
from noise import fbm,ridged,cells,step
from sets import SETS,BASE
R=int(sys.argv[1]);want=sys.argv[2:]
prims,rects=pickle.load(open('atlas.pkl','rb'))
lin=lambda c:np.where(c<=.04045,c/12.92,((c+.055)/1.055)**2.4)
srgb=lambda c:np.where(c<=.0031308,c*12.92,1.055*np.clip(c,0,None)**(1/2.4)-.055)
col=lambda h:lin(np.array([int(h[i:i+2],16) for i in(0,2,4)])/255.).astype(np.float32)
mix=lambda a,b,t:a+(b-a)*t[:,None]
SILT,MUD,SALT,STEEL=col('857A69'),col('3B352B'),col('B9BDB6'),col('8D9194')
ARM,ELBOW,HAND=np.array([.206,1.414,0]),np.array([.434,1.218,0]),np.array([.67,1.015,0])
CLOTH={'r3c0':'suit','r3c1':'web','r3c2':'web2','r2c3':'rubber','r1c2':'boot','r0c1':'collar','r0c3':'patch','r2c0':'pouch'}
HARD={'r1c0':'dark','r1c1':'trim','r2c1':'mid','r2c2':'light','r1c3':'screw','r0c0':'stripe','r3c3':'accent','r0c2':'cuff'}
def slot(r):
    p=prims[r['p']];u=p['U0'][r['v']].mean(0);t='r%dc%d'%(min(int(u[1]*4),3),min(int(u[0]*4),3));f,m,k=p['file'],p['mesh'],p['mat']
    P=p['P'][r['v']];y=P[:,1].mean()
    if f=='gear_holster': return 'leather'
    if k=='Scuffed ceramic': return 'plate'
    if k=='Coated hardware':
        s=HARD[t]
        if m=='body_helmet' and s=='dark': return 'shell2' if P[:,1].max()<1.6 else 'shell'
        return s
    s=CLOTH[t]
    if m=='hose_mesh': return 'hose'
    if m=='body_arms' and s=='rubber' or m=='body_legs' and s in('web','rubber') and .42<P[:,1].min() and P[:,1].max()<.62: return 'pad'
    if m in('body_boots','quiet_boots_mesh'):
        if s=='boot' and P[:,1].max()<.07: return 'sole'
        if s=='rubber' and P[:,1].max()<.06: return 'sole'
    if f in('pack','small_pack','big_pack'):
        if s in('suit','pouch'): return 'pack' if not(f=='big_pack' and s=='suit') else 'pack2'
        if s=='patch': return 'pack2' if r['A']>.03 else 'patch'
    if f.startswith('vest') and s=='collar': return 'vest'
    return s
SLOT=['suit','web','web2','rubber','boot','sole','collar','patch','pouch','hose','pack','pack2','vest','plate','leather','shell','shell2','stripe','accent','dark','trim','mid','light','screw','cuff','pad']
of=np.array([SLOT.index(slot(r)) for r in rects])
gauss=lambda x,m,w:np.exp(-((x-m)/w)**2)
def limb(P,a,b):
    """Metres along the line a-b, the way out from it, and the angle round it: 0 outside/up, +-pi inside/down, front positive."""
    d=(b-a)/np.linalg.norm(b-a);v=P-a;s=v@d;out=v-s[:,None]*d
    up=np.array([-d[1],d[0],0]);up=up if up[1]>0 or(abs(up[1])<.2 and up[0]>0) else -up
    return s,np.linalg.norm(out,axis=1),np.arctan2(-out[:,2],out@up)
class Group:
    def __init__(s,g):
        z=np.load(f'maps_{g}_{R}.npz');s.g=g
        for k in z.files: setattr(s,k,z[k])
        e=np.load(f'edge_{g}_{R}.npy');s.ridge,s.groove=e.T;s.slot=of[s.isl];s.n=len(s.yy);s.y=s.P[:,1]
        s.mu,s.mv=np.linalg.norm(s.Tu,axis=1),np.linalg.norm(s.Tv,axis=1)
        s.idx=np.full((R,R),-1,np.int32);s.idx[s.yy,s.xx]=np.arange(s.n)
        s.mesh=np.array([prims[i]['mesh'] for i in range(len(prims))])[s.prim]
        s.Q=s.P+np.array([0,0,0],np.float32)
        # the two directions of the cloth, in metres
        s.a,s.b=s.xx*np.minimum(s.mu,.02),s.yy*np.minimum(s.mv,.02)
    def on(s,*k): return np.isin(s.slot,[SLOT.index(x) for x in k])
    def side(s,dy,dx):
        yy,xx=np.clip(s.yy+dy,0,R-1),np.clip(s.xx+dx,0,R-1);i=s.idx[yy,xx];return np.where((i>=0)&(s.isl[i]==s.isl),i,np.arange(s.n))
    def normal(s,h):
        l,r,u,d=s.side(0,-1),s.side(0,1),s.side(-1,0),s.side(1,0)
        gx=(h[r]-h[l])/(np.maximum((r!=np.arange(s.n))*1.+(l!=np.arange(s.n)),1)*np.maximum(s.mu,2e-4));gy=(h[d]-h[u])/(np.maximum((d!=np.arange(s.n))*1.+(u!=np.arange(s.n)),1)*np.maximum(s.mv,2e-4))
        n=np.stack([-gx,gy,np.ones_like(gx)],1);n/=np.linalg.norm(n,axis=1)[:,None];return n
    def soft(s,h,px):
        """h without what is smaller than px texels, kept inside its patch."""
        a,b=np.zeros((R,R),np.float32),np.zeros((R,R),np.float32);a[s.yy,s.xx]=h;b[s.yy,s.xx]=1
        k=(0,0);return (cv2.GaussianBlur(a,k,px)/np.maximum(cv2.GaussianBlur(b,k,px),1e-3))[s.yy,s.xx]
def suit(s):
    """Folds and seams of the suit. Returns height in metres, distance to the border of the reinforced panels (inside below 0), and the distance to the other seams."""
    P=s.P.astype(np.float64);S=P*[1,1,1];S[:,0]=np.abs(P[:,0]);h=np.zeros(s.n);d=np.full(s.n,.5);seam=np.full(s.n,.5);J=np.zeros(s.n);q=P.copy();warp=np.stack([fbm(P,7,2,50+i) for i in range(3)],1)*.02
    arm=np.isin(s.mesh,['body_arms','body_hands']);leg=np.isin(s.mesh,['body_legs','body_boots','quiet_boots_mesh']);torso=~arm&~leg
    # arms
    m=arm;t,r,o=limb(S[m],ARM,HAND);el=np.linalg.norm(ELBOW-ARM)
    q[m]=np.c_[t,r*np.sin(o),r*np.cos(o)]*[1,1,1]+[0,0,0]+np.sign(P[m,:1])*[3.1,0,0]
    cap=np.maximum((np.abs(o+.05)-np.radians(np.interp(t,[-.08,.02,.17],[100,92,62])))*np.maximum(r,.03),t-.172-.018*np.cos(o*1.5))
    fore=np.maximum((np.abs(o+.35)-np.radians(np.interp(t,[el+.03,el+.12,.6],[50,84,96])))*np.maximum(r,.03),(el+.035+.02*(o+.35)**2-t));d[m]=np.minimum(cap,fore)
    seam[m]=(np.pi-np.abs(o))*r
    inner=.5-.5*np.cos(o);J[m]=1.0*gauss(t,el,.055)*(.45+.75*inner)+.55*gauss(t,.60,.05)+.75*gauss(t,-.0,.06)*(.25+inner)
    # legs
    m=leg;L=S[m]-[.105,0,0];y=L[:,1];r=np.hypot(L[:,0],L[:,2]);o=np.arctan2(L[:,0],-L[:,2])  # 0 front, pi/2 outside
    q[m]=np.c_[y,L[:,0],L[:,2]]+np.sign(P[m,:1])*[5.7,0,0]
    knee=.655-.10*(o/1.25)**2;d1=np.maximum((np.abs(o-.08)-np.radians(np.interp(y,[.28,.40,.5,.64],[82,70,58,52])))*np.maximum(r,.04),(y-knee)*.8)
    d[m]=d1;seam[m]=np.minimum(np.abs(np.abs(o-np.pi/2))*r,np.where(o<0,np.abs(o+np.pi/2)*r,.5))
    bk=.5-.5*np.cos(o);J[m]=1.05*gauss(y,.505,.065)*(.35+.85*bk)+.9*gauss(y,.33,.05)+.6*gauss(y,.90,.07)*(1.1-bk*.5)
    # body
    m=torso;y=P[m,1];x,z=P[m,0],P[m,2];r=np.hypot(x,z);o=np.arctan2(np.abs(x),-z)  # 0 front, pi back
    q[m]=np.c_[y,x,z]
    yoke=(1.405+.035*np.cos(o*2)-y)
    d[m]=yoke;seam[m]=np.minimum(np.minimum(np.where(z>0,np.abs(x),.5),np.abs(y-1.095)),np.abs(o-np.pi/2*1.04)*np.maximum(r,.05))
    J[m]=.75*gauss(y,1.10,.05)+.8*gauss(y,1.36,.07)*gauss(np.abs(x),.17,.06)+.55*gauss(y,.97,.06)*gauss(o,0,1.0)
    q=(q+warp).astype(np.float32)
    amp=.55+.45*step(-.6,.8,fbm(P,3.5,2,9))
    rings=ridged(q*np.array([1,.26,.26],np.float32),17,3,1,.45);h+=.0062*np.clip(J,0,1.3)*(rings-.55)
    slack=ridged(q*np.array([.33,1,1],np.float32)+.35*q[:,[1,2,0]],9,3,5,.42);h+=.0034*amp*(slack-.5)
    crump=ridged(P+warp*.6,26,3,12,.5);h+=.0011*(.35+.65*np.clip(J,0,1))*(crump-.5)
    return h,d,seam,J
def tape(d,w=.0075,t=.00055):
    """A welded tape over a seam: raised, with a thin groove at each side and one down the middle."""
    a=np.abs(d);return t*(1-step(w-.0012,w+.0012,a))-.00022*gauss(a,w+.0018,.0011)-.00018*gauss(a,0,.0012)
def weave(s,p=.0042):
    k=2*np.pi/p;return .5+.25*(np.sin(k*(s.a+s.b))+.8*np.sin(k*(s.a-s.b)))
def emblem(s):
    """The badge on both sleeves: a ring and three waves with the moon that drew the sea away. 0 ground, 1 stitching."""
    k=s.on('patch')&(s.mesh=='body_arms');o=np.zeros(s.n)
    if not k.any(): return o
    P=s.P[k].astype(np.float64);sg=np.sign(P[:,:1]);P=np.c_[np.abs(P[:,0]),P[:,1:]];d=(HAND-ARM)/np.linalg.norm(HAND-ARM);up=np.array([-d[1],d[0],0]);up*=np.sign(up[1]);N=np.c_[s.N[k,0]*sg[:,0],s.N[k,1:]]
    f=N@up>.75;c=(P[f].min(0)+P[f].max(0))/2;v=-(P-c)@d;u=P[:,2]-c[2];hv,hu=np.abs(v[f]).max(),np.abs(u[f]).max();q=min(hv,hu)
    x,y=u/q,v/q;edge=np.minimum(hu-np.abs(u),hv-np.abs(v))/q;line=lambda e,w:1-step(w*.75,w*1.25,np.abs(e))
    ink=line(edge-.14,.045);moon=1-step(.17,.20,np.hypot(x-.0,y-.36));moon*=step(.15,.18,np.hypot(x+.10,y-.42))
    for i,yy in enumerate((.02,-.24,-.50)): ink=np.maximum(ink,line(y-yy-.055*np.sin(x*9+i*2.2),.045)*(np.abs(x)<.56-.05*i))
    o[k]=np.maximum(ink,moon)*f;return o
def shared(s):
    """What all sets have in common: height, roughness, metal, and the masks that the colours are laid on with."""
    n=s.n;P=s.P;M={};h=np.zeros(n,np.float64);rough=np.full(n,.7);metal=np.zeros(n)
    big,mid,fine=fbm(P,5,4,21),fbm(P,22,4,22),fbm(P,120,3,23)
    grit=fbm(P,330,2,24)
    if s.g=='cloth' or s.g=='gear':
        su=s.on('suit')if s.g=='cloth' else s.on('suit')
        hs,d,seam,J=suit(s)
        k=su|s.on('collar')&(s.g=='cloth')
        h+=np.where(k,hs,0)
        band=np.where(k,np.minimum(np.abs(d),np.abs(seam)),.5);h+=np.where(su,tape(d)+tape(seam,.006,.0004)*(np.abs(d)>.016),0)
        M['panel']=su&(d<0);M['band']=np.where(su,1-step(.0063,.0078,np.abs(d)),0);M['seamline']=np.where(su,gauss(np.abs(d),.0092,.0016)+gauss(np.abs(seam),.0074,.0014)*(np.abs(d)>.016),0)
        # everything else that is sewn: soft hollows, thick at its edges
        soft=s.on('pouch','pack','pack2','vest','patch','web','web2','leather','collar')
        lump=.0016*fbm(P,11,3,31)+.0009*ridged(P,30,3,32)
        h+=np.where(s.on('pouch','pack','pack2','vest'),lump,0)
        hem=np.minimum(s.ridge,s.groove)
        h+=np.where(soft&~su,-.0005*gauss(s.ridge,.0055,.0012)*(s.ridge<.049),0);M['hem']=np.where(soft&~su,gauss(s.ridge,.0055,.0014),0)
        w=weave(s);h+=np.where(su|s.on('pouch','pack','pack2','vest','collar'),.00011*w,0)
        rib=.5+.5*np.sin(2*np.pi/.0042*s.a);h+=np.where(s.on('web','web2'),.00022*rib,0);M['weave']=np.where(s.on('web','web2'),rib,w)
        h+=np.where(s.on('rubber','boot','sole','hose','pad'),.0005*fbm(P,60,3,33)+.00012*grit,0)
        rough=np.where(su,.60+.05*mid,np.where(s.on('rubber','boot','sole','hose','pad'),.50+.08*mid,np.where(s.on('web','web2'),.82,np.where(s.on('leather'),.55+.06*mid,.74+.04*mid))))
        rough=np.where(su&(d<0),.55+.05*mid,rough);rough=np.where(M['band']>.5,.42,rough)
    hard=s.on('shell','shell2','stripe','accent','dark','trim','mid','light','screw','cuff','plate')
    bare=np.zeros(n)
    if hard.any():
        painted=s.on('shell','shell2','stripe','accent','plate','dark','cuff')
        e=s.ridge+.0016*mid+.0010*fine
        chip=(1-step(.0009,.0021,e))*step(-.55,.1,big+.5*fbm(P,40,2,41))
        spot=step(.47,.56,fbm(P,46,4,42)*.62+fbm(P,190,2,43)*.45+.12*big)*step(-.2,.5,big)
        q=P@np.array([[.31,.90,.30],[.92,-.22,-.31],[.21,-.37,.90]]);scr=step(.90,.97,ridged((q*[1,.035,1]).astype(np.float32),75,2,44,.5))*step(.0,.4,fbm(P,14,2,45))
        shellish=s.on('shell','shell2','stripe');speck=shellish*step(.50,.66,fbm(P,300,2,46)+.50*fbm(P,9,3,47)+.10*(P[:,2]>0))
        bare=np.where(painted,np.clip(np.maximum(chip,np.maximum(spot*.9,scr*.65)),0,1),0)*hard
        halo=np.where(painted,1-step(.002,.0052,s.ridge+.002*mid),0)*(1-bare)*step(-.5,.3,big)
        M['halo']=halo
        h+=np.where(painted&hard,-.00010*bare,0)+np.where(hard,.00003*grit,0)
        rough=np.where(hard,np.where(painted,.40+.09*mid+.06*fine,.42+.12*mid),rough);rough=np.where(hard,rough+(.36-rough)*bare+.25*halo*.4,rough)
        metal=np.where(hard,np.where(painted,.85*bare,.86-.2*step(0,.6,mid)),metal)
        M['scratch']=scr*hard
        M['speck']=speck
    M['bare']=bare
    # dirt: silt that climbed the legs, thrown up from below, dust that settled on top, and what stays in the hollows
    hollow=np.clip(s.near*1.6,0,1)
    low=s.soft(h.astype(np.float32),R/2048*15);flat=s.soft(h.astype(np.float32),R/2048*1.6);cave=np.clip((low-flat)/.0013,-1,1)
    y=s.y;spat=fbm(P,16,5,60);drop=cells(P,85,61)[:,0];climb=step(.52,.0,y+.05*big)
    knee=gauss(y,.50,.07)*(P[:,2]<-.02)*(np.abs(P[:,0])<.22);seat=gauss(y,.93,.07)*(P[:,2]>.05)
    worn=s.file_worn if hasattr(s,'file_worn') else 0
    film=fbm(P,34,5,63);silt=np.clip(1.15*step(.085,.015,y+.05*spat+.03*film)-.22*s.on('sole')*step(-.2,.5,film)+.62*climb*step(.12,.6,.7*spat+.6*film+.65*climb-.36+.40*cave)+.10*climb,0,1)+.55*knee*step(-.1,.6,spat+.25*cave)+.30*seat*step(0,.6,spat)
    silt=np.maximum(silt,step(.17,.10,drop)*step(.95,.25,y+.25*big)*step(-.1,.4,spat)*.8)
    silt+=.55*hollow*step(-.4,.5,mid)*step(1.9,.3,y)+.28*np.clip(cave,0,1)*step(-.2,.6,big)
    top=np.clip(s.N[:,1],0,1)**2*np.clip(s.sky*2.2,0,1);silt+=.20*top*step(-.3,.5,mid)
    hand=np.isin(s.mesh,['body_hands']);silt+=.35*hand*step(0,.6,spat)
    M['silt']=np.clip(silt,0,1)*np.where(s.on('light','mid','screw'),.7,1);M['wetmud']=np.clip(step(.10,.02,y+.03*spat),0,1)
    lvl=y+.022*fbm(P,4,2,70)+.006*fbm(P,24,2,71)
    tide=sum(a*gauss(lvl,m,.0045)*step(-.2,.5,fbm(P,9,2,72+i)) for i,(m,a) in enumerate(((.79,.5),(.83,.8),(.60,.45),(1.02,.3))))+.12*step(.84,.80,lvl)*step(.55,.75,lvl)
    wipe=gauss(s.ridge,0,.0035)*(.6+.4*step(-.4,.4,mid))*np.where(s.on('sole'),1.25,s.on('boot','rubber','pad','dark','trim','web'))  # what rubs along the ground is rubbed clean
    gran=fbm(P,210,2,64);M['silt']=np.clip(step(.16,.62,M['silt']+.16*gran+.10*film-.04)*np.clip(M['silt']*1.5,0,1),0,1)*(1-.65*wipe)
    M['salt']=np.clip(tide*.62*(1-M['silt'])*(~hard)*s.on('suit')+.10*step(.35,.75,fbm(P,45,3,75)+.3*top),0,1)
    M['fade']=np.clip(.55*top+.35*np.clip(-cave,0,1)*step(-.3,.5,big)+.12*big,0,1)
    grub=np.zeros(n)
    if 'band' in M: grub=np.where(s.on('suit'),.55*step(.030,.0,np.minimum(np.abs(d),np.abs(seam))-.010*mid)*step(-.3,.5,big+.4*spat),0)
    grub=np.maximum(grub,np.where(hard,0,.7*step(.03,.45,s.ao+.10*mid)))
    M['grub']=np.clip(grub+.35*step(.1,.8,fbm(P,8,4,81))*(~hard),0,1)
    rub=np.where(hard,0,step(.15,.75,-cave+.35*big))+0.;M['rub']=np.clip(rub+.8*gauss(s.ridge,0,.0030)*(s.ridge<.04)*s.on('web','web2','pouch','pack','pack2','vest','leather','collar','pad'),0,1)
    if s.g=='cloth': M['emblem']=emblem(s);h+=.0003*M['emblem']
    M['cave']=cave;M['big'],M['mid'],M['fine']=big,mid,fine
    rough=rough+(.88-rough)*M['silt']*.85+(.72-rough)*M['salt']*.4
    h+=.00045*M['silt']*step(.3,.8,M['silt'])+.00012*M['silt']*gran;rough=rough+.06*fine*(~hard)
    ao=np.clip(1-np.where(s.on('suit'),.95,1.1)*s.ao,0.10,1)*np.clip(1-np.where(s.on('suit'),.30,.55)*hollow,.2,1)*np.clip(1-.30*np.clip(cave,0,1),0,1)
    M['ao']=ao;M['hollow']=hollow;s.M=M;s.h=h
    return h,np.clip(rough,.08,1),np.clip(metal,0,1),ao
def colours(s,C):
    pal=np.zeros((len(SLOT),3),np.float32)
    full={**BASE,**C};full['suit']=C['main'];full.setdefault('piping',C['second'])
    for i,k in enumerate(SLOT): pal[i]=col(full[k])
    M=s.M;c=pal[s.slot].copy();hard=s.on('shell','shell2','stripe','accent','dark','trim','mid','light','screw','cuff','plate')
    if 'panel' in M:
        c=np.where(M['panel'][:,None],col(C['second']),c);tp=col(full['piping'])*.92;c=mix(c,tp,M['band'].astype(np.float32))
    tone=1+.16*M['big']+.10*M['mid']+.05*M['fine'];c=c*np.clip(tone,.5,1.5)[:,None]
    if 'weave' in M: c=np.where(hard[:,None],c,c*(.90+.18*M['weave'])[:,None]);c*=(1-.45*np.clip(M['seamline'],0,1)-.30*np.clip(M['hem'],0,1))[:,None]
    g=c.mean(1,keepdims=True);f=(M['fade']*np.where(hard,.35,1))[:,None];c=c+(g*.25+c*.75)*f*.38+.006*f
    if 'halo' in M: c=mix(c,col(full['primer'])*.8,(.35*M['halo']).astype(np.float32));c=mix(c,STEEL*np.clip(1+.25*M['mid'],.6,1.4)[:,None],M['bare'].astype(np.float32))
    if not hard.all(): c=c*(1-.38*M['grub'])[:,None];g=c.mean(1,keepdims=True);w=(M['rub']*.5)[:,None];c=c+(np.maximum(c*1.35,g*.6+c*.8)+.010-c)*w
    if 'speck' in M: c=mix(c,SALT*.85,(M['speck']*.55).astype(np.float32))
    if 'emblem' in M: c=mix(c,col(full['print']),M['emblem'].astype(np.float32)*.9)
    c=mix(c,SALT,M['salt'].astype(np.float32)*.38)
    dirt=mix(np.repeat(SILT[None],s.n,0)*np.clip(1+.22*M['mid']+.12*M['fine'],.5,1.5)[:,None],MUD,M['wetmud'].astype(np.float32)*.6)
    c=mix(c,dirt,(M['silt']*.86).astype(np.float32))
    c*=(1-.50*np.clip(M['cave'],0,1)*(~hard)-.35*M['hollow']*.8)[:,None]
    return np.clip(c,.0025,.9)
def picture(s,v,empty):
    """Texels to a picture; what lies between the patches takes the colour of its nearest neighbour."""
    im=np.empty((R,R)+v.shape[1:],np.uint8);im[:]=empty;im[s.yy,s.xx]=v;return im
def spread(im,s):
    miss=(s.idx<0).astype(np.uint8);_,lab=cv2.distanceTransformWithLabels(miss,cv2.DIST_L2,3,labelType=cv2.DIST_LABEL_PIXEL);src=np.zeros(lab.max()+1,np.int64);z=np.nonzero(miss.ravel()==0)[0];src[lab.ravel()[z]]=z
    return im.reshape(-1,3)[src[lab.ravel()]].reshape(im.shape)
if __name__=='__main__':
    out=f'out/{R}';os.makedirs(out+'/shared',exist_ok=True)
    for g in os.environ.get('G','cloth hard gear').split():
        t=time.time();s=Group(g);h,ro,me,ao=shared(s);n=s.normal(h)
        q=lambda x:np.clip(np.round(x*255),0,255).astype(np.uint8)
        cv2.imwrite(f'{out}/shared/{g}_normal.png',spread(picture(s,q(n*.5+.5),(128,128,255)),s)[:,:,::-1])
        cv2.imwrite(f'{out}/shared/{g}_orm.png',spread(picture(s,q(np.stack([ao,ro,me],1)),(255,180,0)),s)[:,:,::-1])
        for C in SETS:
            if want and C['id'] not in want: continue
            os.makedirs(f"{out}/{C['id']}",exist_ok=True);cv2.imwrite(f"{out}/{C['id']}/{g}.png",spread(picture(s,q(srgb(colours(s,C))),0),s)[:,:,::-1])
        print(g,'%.0f s'%(time.time()-t),flush=True)
