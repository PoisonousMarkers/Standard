import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__)),__import__("os").path.dirname(__import__("os").path.abspath(__file__)),"/mnt/project-files/art/wrackline/reference-match"]; sys.dont_write_bytecode=True
import bpy, numpy as np
import style_c_gantry as G, real as R, kit, design
from gk2 import *
import gk2
R.begin(); design.build()
for o in list(kit.S.parts["wheel_drop"]["objs"]): D.objects.remove(o)
kit.S.parts["wheel_drop"]["objs"].clear()
C.view_layer.update(); ALL={n:list(p["objs"]) for n,p in kit.S.parts.items() if p["objs"]}
R.render("",scale=4.0,floating=False,setup=True)
for o in [o for o in C.scene.objects if o.type!="MESH" or o.name in("ground","stones")]: D.objects.remove(o)
for m in D.materials: print("X mat",m.name)
sys.path.insert(0,__import__("os").path.dirname(__import__("os").path.abspath(__file__))); from glow import GL
ready(GL)
for n,obs in ALL.items():
    a=[o for o in obs if o.data.materials[0].name not in GL]; g=[o for o in obs if o.data.materials[0].name in GL]
    for k,q in ((n,a),(n+"_glow",g)):
        if q: o=join(q,"hi_"+k); print("X",k,len(o.data.polygons))
bpy.ops.wm.save_as_mainfile(filepath=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/hi.blend")
