"""Noise in space, so a pattern runs on across the seams between two patches."""
import numpy as np
from numba import njit,prange
@njit(inline='always')
def h3(x,y,z,s):
    n=np.uint32(x)*np.uint32(374761393)+np.uint32(y)*np.uint32(668265263)+np.uint32(z)*np.uint32(2147483647)+np.uint32(s)*np.uint32(1274126177)
    n=(n^(n>>np.uint32(13)))*np.uint32(1274126177);n=(n^(n>>np.uint32(16)))*np.uint32(2246822519);return n^(n>>np.uint32(13))
@njit(inline='always')
def g(x,y,z,dx,dy,dz,s):
    h=h3(x,y,z,s)&np.uint32(15);u=dx if h<8 else dy;v=dy if h<4 else (dx if h==12 or h==14 else dz)
    return (u if (h&np.uint32(1))==0 else -u)+(v if (h&np.uint32(2))==0 else -v)
@njit(inline='always')
def n3(x,y,z,s):
    i,j,k=int(np.floor(x)),int(np.floor(y)),int(np.floor(z));a,b,c=x-i,y-j,z-k
    u=a*a*a*(a*(a*6-15)+10);v=b*b*b*(b*(b*6-15)+10);w=c*c*c*(c*(c*6-15)+10)
    def L(t,p,q): return p+t*(q-p)
    return L(w,L(v,L(u,g(i,j,k,a,b,c,s),g(i+1,j,k,a-1,b,c,s)),L(u,g(i,j+1,k,a,b-1,c,s),g(i+1,j+1,k,a-1,b-1,c,s))),
             L(v,L(u,g(i,j,k+1,a,b,c-1,s),g(i+1,j,k+1,a-1,b,c-1,s)),L(u,g(i,j+1,k+1,a,b-1,c-1,s),g(i+1,j+1,k+1,a-1,b-1,c-1,s))))
@njit(parallel=True,cache=True)
def _fbm(P,f,o,s,ridge,gain):
    r=np.empty(len(P),np.float32)
    for i in prange(len(P)):
        a=1.;t=0.;q=0.;x,y,z=P[i,0]*f,P[i,1]*f,P[i,2]*f
        for k in range(o):
            n=n3(x+17.3*k,y-9.1*k,z+5.7*k,s+k)
            if ridge: n=1-2*abs(n)*1.5
            t+=a*n;q+=a;a*=gain;x*=2.03;y*=2.03;z*=2.03
        r[i]=t/q
    return r
def fbm(P,f,o=4,s=0,gain=.5): return _fbm(P,f,o,s,False,gain)*1.6      # about -1..1
def ridged(P,f,o=3,s=0,gain=.5): return _fbm(P,f,o,s,True,gain)        # 1 on the crest lines
@njit(parallel=True,cache=True)
def cells(P,f,s):
    """Distance to the nearest and second nearest point of a scatter, and the number of the nearest."""
    r=np.empty((len(P),3),np.float32)
    for i in prange(len(P)):
        x,y,z=P[i,0]*f,P[i,1]*f,P[i,2]*f;a,b,c=int(np.floor(x)),int(np.floor(y)),int(np.floor(z));m=9.;m2=9.;w=0.
        for p in range(a-1,a+2):
            for q in range(b-1,b+2):
                for t in range(c-1,c+2):
                    h=h3(p,q,t,s);u=p+(h&np.uint32(1023))/1023.;v=q+((h>>np.uint32(10))&np.uint32(1023))/1023.;e=t+((h>>np.uint32(20))&np.uint32(1023))/1023.
                    d=np.sqrt((x-u)**2+(y-v)**2+(z-e)**2)
                    if d<m: m2=m;m=d;w=float(h3(p,q,t,s+7)&np.uint32(1023))/1023.
                    elif d<m2: m2=d
        r[i,0]=m;r[i,1]=m2;r[i,2]=w
    return r
def step(a,b,x):
    t=np.clip((x-a)/(b-a),0,1);return t*t*(3-2*t)
