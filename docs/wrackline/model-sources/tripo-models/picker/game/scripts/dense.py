"""python3 dense.py: the full mockup, split by joint, saved as hi.blend"""
import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__)),"/mnt/project-files/art/wrackline/reference-match"]; sys.dont_write_bytecode=True
import bpy, numpy as np
CH=(4.,.6,1.0);  W=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/"
import style_c_picker as P, real as R
from gk2 import *
import gk2
R.begin(); P.picker(); R.render("",scale=.45,floating=False,setup=True)
for o in [o for o in C.scene.objects if o.type!="MESH" or o.name in("ground","stones")]: D.objects.remove(o)
hiobs={n:list(p["objs"]) for n,p in R.S.parts.items()}; need=("body","arm_FL","wheel_FL","weak_battery","head","lamp","emitter_L")
for n,obs in hiobs.items():
    if n not in need: [D.objects.remove(o) for o in obs]
GL={"cell_glass":1.0,"slot_red":1/1.35,"head_lamp":.2}
ready(GL)
def split(obs): return [o for o in obs if o.data.materials[0].name.split(".")[0] not in GL],[o for o in obs if o.data.materials[0].name.split(".")[0] in GL]
HI,LO={},{}
def take(dst,part,obs,pre):
    a,g=split(obs)
    for k,q in ((part,a),(part+"_glow",g)):
        if q: dst[k]=join(q,pre+k)
for n in need:
    for o in hiobs[n]:
        o.data.validate()
    take(HI,n,hiobs[n],"hi_")
bpy.ops.wm.save_as_mainfile(filepath=W+"hi.blend")
