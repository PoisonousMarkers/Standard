"""python3 dense.py: the full mockup, split by joint, saved as hi.blend"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[H]; sys.dont_write_bytecode=True
import bpy, numpy as np
import design, real as R, kit
from gk2 import *
R.begin(); design.build(); R.render("",scale=.7,floating=False,setup=True)
for o in [o for o in C.scene.objects if o.type!="MESH" or o.name in("ground","stones")]: D.objects.remove(o)
# the amber cells are seen from behind: their bright middle and dark rims are painted for that side, not for the eye
nt=D.materials["core_glass"].node_tree; lw=next(n for n in nt.nodes if n.type=="LAYER_WEIGHT"); ge=nt.nodes.new("ShaderNodeNewGeometry"); sp=nt.nodes.new("ShaderNodeSeparateXYZ"); nt.links.new(ge.outputs["Normal"],sp.inputs[0])
ab=nt.nodes.new("ShaderNodeMath"); ab.operation="MAXIMUM"; ab.inputs[1].default_value=0; nt.links.new(sp.outputs[1],ab.inputs[0]); su=nt.nodes.new("ShaderNodeMath"); su.operation="SUBTRACT"; su.inputs[0].default_value=1; nt.links.new(ab.outputs[0],su.inputs[1])
for l in list(lw.outputs["Facing"].links): nt.links.new(su.outputs[0],l.to_socket)
ready(design.GL)
for n in design.NEED:
    obs=list(kit.S.parts[n]["objs"])
    for o in obs: o.data.validate()
    G={}
    for o in obs: G.setdefault(n+("_"+o["rep"] if o.get("rep") else "")+("_glow" if o.data.materials[0].name.split(".")[0] in design.GL else ""),[]).append(o)
    for k,q in G.items(): x=join(q,"hi_"+k); print("X",k,len(x.data.polygons))
bpy.ops.wm.save_as_mainfile(filepath=H+"/hi.blend")
