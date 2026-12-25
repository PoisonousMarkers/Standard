"""Light wheel drawn over Tripo's wheel: round rims, every lug where Tripo has it, 22 spokes with two knees, closed pieces."""
from parts import *
from gk import _new
C=(.5998,-.67,.25); TAU=2*math.pi
def lugs(t, x):
    """Start and end angles of the lugs on the line x across the tread, from Tripo's own surface."""
    N=1440; A=np.linspace(0,TAU,N,endpoint=False)
    def rad(x):
        out=[]
        for a in A:
            d=Vector((0,math.cos(a),math.sin(a))); h=t.ray_cast(Vector((x,C[1],C[2]))+d*.4,-d); out.append(.4-h[3])
        return np.array(out)
    P=np.median([rad(x+d) for d in (-.003,-.0015,0,.0015,.003)],axis=0)
    base=np.array([np.median(np.take(P,range(i-55,i+56),mode="wrap")) for i in range(N)]); q=P-base
    up=np.convolve(np.r_[q[-3:],q,q[:3]],np.ones(5)/5,"same")[3:-3]>0
    i0=next(i for i in range(N) if up[i] and not up[i-1]); k=0; out=[]
    while k<N:
        i=i0+k; j=i
        while up[j%N]: j+=1
        if j-i>=6: out.append((i*TAU/N,j*TAU/N))
        k+=max(j-i,1)
    return out
def build(dense, name="part_wheel_low", mat=None):
    F=.25/.2534
    t=bvh_of([dense])[0]; bm=bmesh.new()
    def ring(h,items): return [(a%TAU,bm.verts.new((C[0]+h,C[1]+r*F*math.cos(a),C[2]+r*F*math.sin(a)))) for a,r in items]
    def rnd(h,r,n,ph=0): return ring(h,[(ph+k*TAU/n,r) for k in range(n)])
    def zipper(a,b):
        """Triangles between two rings with any number of points."""
        a=sorted(a,key=lambda q:q[0]); b=sorted(b,key=lambda q:q[0]); na,nb=len(a),len(b)
        A=lambda i:(a[i%na][0]+TAU*(i//na),a[i%na][1]); B=lambda i:(b[i%nb][0]+TAU*(i//nb),b[i%nb][1])
        i,j=0,0
        s=min(range(nb),key=lambda k:abs((b[k][0]-a[0][0]+math.pi)%TAU-math.pi)); j=s
        off=0
        if B(s)[0]-a[0][0]>math.pi: off=-TAU
        while i<na or j<s+nb:
            if j>=s+nb or (i<na and A(i+1)[0]-(B(j+1)[0]+off)<=0): bm.faces.new((A(i)[1],A(i+1)[1],B(j)[1])); i+=1
            else: bm.faces.new((A(i)[1],B(j+1)[1],B(j)[1])); j+=1
    L1,L2=lugs(t,C[0]+.0545),lugs(t,C[0]-.0545); say("lugs",len(L1),len(L2))
    e=.35*math.pi/180
    def bumps(L,shift,hi,lo): return [q for a,b in L for q in ((a+shift-e,lo),(a+shift+e,hi),(b+shift-e,hi),(b+shift+e,lo))]
    LM=[((a+c)/2,(b+d)/2) if abs(a-c)<.1 else (a,b) for (a,b),(c,d) in zip(L1,L2)] if len(L1)==len(L2) else L1
    c=ring(0,bumps(LM,-3.6*math.pi/180,.2534,.2500))
    bore={}
    for s,L in ((1,L1),(-1,L2)):
        q=ring(s*.0545,bumps(L,0,.2492,.2456)); w=ring(s*.0670,[(x,.2385) for a,b in L for x in (a,b)]); n=rnd(s*.0662,.2085,48)
        [bm.faces.new((c[i][1],c[(i+1)%len(c)][1],q[(i+1)%len(q)][1],q[i][1])) for i in range(len(c))] if len(c)==len(q) else zipper(c,q)
        zipper(q,w); zipper(w,n); bore[s]=n
    zipper(bore[1],bore[-1])
    # spokes: middle and width from Tripo, averaged over all 22
    N=22*24; st=[]
    for r in (.1225,.138,.156,.180,.196,.2100):
        rr=min(max(r,.129),.203)*F; k=np.zeros(N)
        for i in range(N):
            a=i*TAU/N; h=t.ray_cast(Vector((.8,C[1]+rr*math.cos(a),C[2]+rr*math.sin(a))),Vector((-1,0,0))); k[i]=1 if h[0] and .8-h[3]>.56 else 0
        f=np.fft.rfft(k-k.mean())[22]; st.append((r,-np.angle(f)/22,k.mean()*TAU/22))
    say("spokes",[(r,round(math.degrees(a),2),round(w*r*1000,1)) for r,a,w in st])
    st[0]=(st[0][0],st[0][1],st[1][2]*1.05); st[-1]=(st[-1][0],st[-1][1],st[-2][2]*1.0)
    st=[st[0],st[2],st[3],st[5]]
    for k in range(22):
        S=[]
        for r,a,w in st:
            a+=k*TAU/22; S.append([bm.verts.new((C[0]+h,C[1]+r*F*math.cos(a+u),C[2]+r*F*math.sin(a+u))) for h,u in ((-.040,-w/2),(.040,-w/2),(.040,w/2),(-.040,w/2))])
        bm.faces.new(S[0]); bm.faces.new(S[-1][::-1])
        for a,b in zip(S,S[1:]):
            for i in range(4): bm.faces.new((a[i],b[i],b[(i+1)%4],a[(i+1)%4]))
    # hub
    pr=[(0,.0715),(.0395,.0735),(.0865,.0752),(.1035,.0480),(.1110,.0580),(.1200,.0585),(.1262,.0415),(.1262,-.0415),(.1200,-.0590),(.1110,-.0585),(.1035,-.0475),(.0850,-.0670),(.0770,-.0740),(0,-.0740)]
    n=28; R=[[bm.verts.new((C[0]+h,C[1]+r*F*math.cos(k*TAU/n),C[2]+r*F*math.sin(k*TAU/n))) for k in range(n if r else 1)] for r,h in pr]
    for a,b in zip(R,R[1:]):
        for k in range(n):
            v=list(dict.fromkeys([a[k%len(a)],a[(k+1)%len(a)],b[(k+1)%len(b)],b[k%len(b)]])); bm.faces.new(v)
    bmesh.ops.triangulate(bm,faces=bm.faces)
    return _new(name,bm,mat)
