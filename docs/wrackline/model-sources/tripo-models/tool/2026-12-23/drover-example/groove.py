import sys; sys.path[:0]=["/root/work/gk"]
import bpy, numpy as np; bpy.ops.wm.open_mainfile(filepath="/root/work/drover/fit.blend")
from gk import *
def bv(n):
    o=D.objects[n]; return bvh_of([o])[0]
def scan(b,org,d,ax,lo,hi,step=.0004):
    """depth along d while moving along axis ax; finds the groove"""
    X=np.arange(lo,hi,step); Y=[]
    for x in X:
        p=list(org); p[ax]=x; h=b.ray_cast(Vector(p),Vector(d)); Y.append(h[3] if h[0] else np.nan)
    Y=np.array(Y); base=np.nanmedian(np.r_[Y[:6],Y[-6:]]); k=Y>base+.0012
    if not k.any(): return "none"
    return f"{X[k][0]:.4f}..{X[k][-1]:.4f} depth {np.nanmax(Y-base)*1000:.1f}mm"
h=bv("t_hull"); t=bv("t_turret")
for y in (-.35,-.25,-.16,-.05,.1,.16,.25,.35): print("turret z groove y",y,scan(t,(.5,y,0),(-1,0,0),2,1.112,1.142),"|",scan(t,(-.5,y,0),(1,0,0),2,1.112,1.142))
for z in (1.10,1.14,1.18): print("turret y grooves z",z,[scan(t,(s*.5,0,z),(-s,0,0),1,c-.012,c+.012) for s in(1,-1) for c in (-.13,.19)])
for x in (0,.05,-.08): print("turret top y grooves",x,[scan(t,(x,0,1.5),(0,0,-1),1,c-.012,c+.012) for c in (-.13,.19)])
for z in (.77,.80,.92,.95): print("hull y grooves",z,[scan(h,(s*.5,0,z),(-s,0,0),1,c-.015,c+.015) for s in(1,-1) for c in (-.40,-.10,.22,.40)])
for x in (0,.1,.16): print("hull top y",x,[scan(h,(x,0,1.5),(0,0,-1),1,c-.015,c+.015) for c in (-.40,-.10,.22,.40)])
for x in (0,.1,.16): print("hull bottom y",x,[scan(h,(x,0,.3),(0,0,1),1,c-.015,c+.015) for c in (-.40,.40)])
for y in (-.25,-.17,0,.1,.28,.33): print("hull top x",y,[scan(h,(0,y,1.5),(0,0,-1),0,c-.012,c+.012) for c in (-.15,.15)])
for y in (-.5,-.3,0,.2,.5): print("hull band z",y,scan(h,(.6,y,0),(-1,0,0),2,.84,.905))
for x in (-.1,0,.1): print("louvre y front z",x,[round(1.0-h.ray_cast(Vector((x,1.0,z)),Vector((0,-1,0)))[3],4) for z in np.arange(.752,.972,.01)])
