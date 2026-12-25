"""Feet of the walkers: do planted feet slide, does anything sink into the ground?"""
import sys; sys.path.insert(0,'/home/user/w/src')
from rk import *
import importlib
r=sys.argv[1]; mod=importlib.import_module("r_"+r); begin(False,1); mod.build(); P=assemble()
feet={"lurcher":[f"paw_{k}" for k in ("FL","FR","RL","RR")],"bailiff":["foot_L","foot_R"],"heron":["foot_L","foot_R"]}[r]
off={"lurcher":{"F":FR,"R":None} if 0 else None}.get(r)
def sole(n):
    if r=="lurcher": q=(mod.REAR if n[4]=="R" else mod.FRONT); s=1 if n[5]=="L" else -1
    elif r=="bailiff": q=(mod.HIP,mod.KNEE,mod.HOCK,mod.FOOT); s=1 if n[-1]=="L" else -1
    else: q=(0,0,V(.185,.275,.56),V(.195,.045,.07)); s=1 if n[-1]=="L" else -1
    return P[n].matrix_world @ V((q[3].x-q[2].x)*s, q[3].y-q[2].y, q[3].z-q[2].z)
low=[]
prev={}
worst=0
for f in range(72):
    mod.move(P,f/24); C.view_layer.update(); C.scene.frame_set(1)
    row=[]
    for n in feet:
        p=sole(n); z=bounds(tree(P[n]))[1].z
        row.append(f"{p.x:+.3f} {p.y:+.3f} {p.z:.3f} low{z:+.3f}")
    if f<24 or f%12==0: print(f, " | ".join(row))
