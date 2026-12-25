"""python3 dense.py: the full mockup, split by joint, saved as hi.blend"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[H]; sys.dont_write_bytecode=True
import bpy, numpy as np
import design, real as R, kit
from gk2 import *
R.begin(); design.build(); R.render("",scale=1.3,floating=False,setup=True)
for o in [o for o in C.scene.objects if o.type!="MESH" or o.name in("ground","stones")]: D.objects.remove(o)
# radiator tubes: bright in the middle, darker to their rims, seen from the back; the lamp ring is evenly lit
nt=D.materials["rad_glass"].node_tree; N,L=nt.nodes.new,nt.links.new; b=next(n for n in nt.nodes if n.type=="BSDF_PRINCIPLED"); ge,sp,rp=N("ShaderNodeNewGeometry"),N("ShaderNodeSeparateXYZ"),N("ShaderNodeValToRGB")
L(ge.outputs["Normal"],sp.inputs[0]); L(sp.outputs[1],rp.inputs[0]); e=rp.color_ramp.elements; e[0].position,e[1].position=.25,1.0; e[0].color,e[1].color=(.10,.10,.10,1),(1,1,1,1); q=e.new(.8); q.color=(.42,.42,.42,1); L(rp.outputs[0],b.inputs["Emission Strength"])
ready(design.GL)
for n in design.NEED:
    obs=list(kit.S.parts[n]["objs"])
    for o in obs: o.data.validate()
    G={}
    for o in obs: G.setdefault(n+("_"+o["rep"] if o.get("rep") else "")+("_glow" if o.data.materials[0].name.split(".")[0] in design.GL else ""),[]).append(o)
    for k,q in G.items(): x=join(q,"hi_"+k); print("X",k,len(x.data.polygons))
bpy.ops.wm.save_as_mainfile(filepath=H+"/hi.blend")
