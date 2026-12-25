"""Pictures of the finished file. python3 look.py GLB SET[,SET] [samples]"""
import sys; sys.path[:0]=["/root/work/gk","/root/work/drover"]
import bpy, math, json
from mathutils import Matrix, Vector
from asm import PIV, rot, MX, MY, LEGS
from shot import *
D=bpy.data
def load(path):
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=path)
    T=Matrix.Rotation(math.pi,4,"Z"); out={}
    for o in [o for o in D.objects if o.type=="MESH"]:
        if o.parent is None and not o.vertex_groups and not o.data.uv_layers: D.objects.remove(o); continue
        m=o.matrix_world.copy(); o.parent=None; o.modifiers.clear(); o.matrix_world=Matrix.Identity(4); o.data.transform(T@m); out[o.name]=o
    for o in [o for o in D.objects if o.type!="MESH"]: D.objects.remove(o)
    return out
def pose(P, gun=0, louvre=0, turret=0, off=(), steer=0, spin=0):
    TU=rot(PIV["turret"],turret,"Z")
    for n,o in P.items():
        m=Matrix.Identity(4)
        if n in("body_turret","plate_turret_L","plate_turret_R","part_mast","eye_lamp"): m=TU
        if n=="part_gun": m=TU@rot(PIV["gun"],-gun,"X")
        if n=="plate_hull_B": m=rot(PIV["louvre"],louvre,"X")
        if n[:10] in("part_wheel","body_steer"):
            q=LEGS[n[-2:]]@Vector(PIV["hub"]); m=rot(q,steer,"Z")@(rot(q,spin,"X") if n[:4]=="part" else Matrix.Identity(4))
        o.matrix_world=m; o.hide_render=n in off
PLT=("plate_hull_F","plate_hull_L","plate_hull_R","plate_turret_L","plate_turret_R")
SETS=dict(
 a=[((2.2,-2.6,1.55),(0,-.05,.80),60,{}),((-2.4,2.3,1.75),(0,.05,.82),60,{}),((.9,-1.5,1.75),(.05,-.2,1.12),50,{}),((-.8,1.5,1.35),(0,.25,1.0),50,{})],
 b=[((1.25,-1.2,.95),(.42,-.55,.55),45,{}),((.1,-1.4,.55),(.45,-.6,.45),45,{}),((.95,-1.7,1.35),(.0,-.5,1.15),60,{}),((.45,-.35,1.62),(0,.15,1.38),50,{})],
 c=[((2.0,-2.2,1.5),(.05,-.1,.92),65,dict(off=PLT,gun=25)),((.9,1.9,1.15),(0,.45,.88),60,dict(louvre=85)),((1.7,.3,1.15),(.15,-.05,1.0),45,dict(off=PLT+("part_mast",))),((1.6,-1.3,.7),(.5,-.6,.45),60,dict(off=("part_wheel_FL",)))],
 d=[((.75,-1.35,1.55),(0,-.22,1.18),55,dict(gun=25)),((.75,-1.35,1.55),(0,-.22,1.18),55,dict(gun=-15)),((.0,1.7,.9),(0,.5,.86),70,dict(louvre=95)),((1.0,-1.5,1.15),(.05,-.45,.88),60,dict(off=("plate_hull_F",)))],
 e=[((.6,-1.1,2.1),(0,0,1.0),40,{}),((1.2,-1.4,.25),(.1,-.1,.8),45,{}),((.9,1.35,.62),(.4,.6,.5),45,{}),((.55,.95,1.75),(0,.2,1.2),50,{})],
)
if __name__=="__main__":
    P=load(sys.argv[1]); setup(int(sys.argv[3]) if len(sys.argv)>3 else 16)
    bpy.context.scene.render.use_persistent_data=False
    if "clay" in sys.argv: clay()
    for S in sys.argv[2].split(","):
        F=[]
        for i,(c,at,l,k) in enumerate(SETS[S]):
            pose(P,**k); p=f"/root/work/drover/look_{S}{i}.jpg"; shot(p,c,at,size=(1000,750),lens=l); F.append(p)
        sheet(F,f"/home/user/v/drover_{S}{'_clay' if 'clay' in sys.argv else ''}.jpg",2)
