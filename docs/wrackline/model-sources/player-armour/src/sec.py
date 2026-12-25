import sys; sys.path.insert(0,"/tmp/a/src")
import bpy, pose
from wearer import *
for n in ("gaff","keelson","windlass","scupper"):
    R.begin(); f=pose.load_gun(n,gun); f.M=np.eye(4)
    for z in (-.05,-.07,-.09,-.11,-.13,-.15,-.17):
        y=np.arange(-.45,.65,.004); q=np.stack([y*0,y,y*0+z],1); d=f.signed(q)<0
        e=np.flatnonzero(np.diff(d.astype(int))); 
        yy=[round(float(y[i]),3) for i in e]
        x=np.arange(0,.06,.002); 
        print(n,z,yy)
