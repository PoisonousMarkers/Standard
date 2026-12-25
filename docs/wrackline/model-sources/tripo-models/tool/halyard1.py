import sys, os
sys.path[:0]=["/root/work/gk","/root/work/hal","/root/work/src"]; os.environ["STYLES_SRC"]="/root/work/src"
import bpy, numpy as np
import shape as H, real as R
import gk
from gk import *
H.make(); refs=[o for p in R.S.parts.values() for o in p["objs"]]
T=load("/root/work/glb/h2.glb","halyard")
fit(T,refs,turns=[np.diag([1.,1,1]),np.diag([-1.,-1,1])])
for o in list(D.objects):
    if o is not T: D.objects.remove(o)
hi={}; body=dup(T,"body"); I=flat_material("inner","#2E3032",.6)
def take(name,tool):
    p=boo(dup(T,name),tool,"INTERSECT",True); boo(body,tool,"DIFFERENCE"); return p
hi["sight"]=take("sight",box((-.1,-.20,.1212),(.1,.16,.3)))
hi["barrel"]=take("barrel",box((-.1,-.60,0),(.1,-.3232,.2)))
hi["magazine"]=take("magazine",prism([(.1130,-.0178),(.2130,-.0178),(.2130,-.2),(.1130,-.2)],"x",-.1,.1))
hi["bolt"]=join([take("bL",box((.0262,.0185,.0625),(.1,.0415,.0775))),take("bR",box((-.1,.0185,.0625),(-.0262,.0415,.0775)))],"bolt")
hi["body"]=body
for k,o in hi.items(): say(k,stat(o))
bpy.ops.wm.save_as_mainfile(filepath="/root/work/gk/halyard_cut.blend")
