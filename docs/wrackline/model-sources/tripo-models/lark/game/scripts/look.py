"""python look.py GLB SET OUT  : renders of the finished file"""
import sys; sys.path[:0]=["/root/work/lark"]
import bpy; from vis import *
def grab(p):
    bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=p)
    r=[o for o in bpy.data.objects if o.type=="MESH" and not o.name.startswith("Icosphere")]
    for o in bpy.data.objects:
        if o.type=="MESH" and o not in r: o.hide_render=True
    return r
# imported: X right... game (X,Y,Z) -> blender (X,-Z,Y): nose at +Y
if __name__=="__main__":
    A=grab(sys.argv[1]); O={o.name:o for o in A}; S=sys.argv[2]; I=[]; n=int(sys.argv[4]) if len(sys.argv)>4 else 24
    sk=(.62,.70,.80)
    def far(names,v):
        for k in names: O[k].location=Vector(O[k].location)+Vector(v)
    if S=="over":
        setup(n,world=.8,sun=3,sdir=(-.5,.45,-.75),bg=sk)
        for d in ((-.62,1,-.10),(.7,.9,-.45),(.45,1,.55),(-.75,-.85,.6),(0,1,.02),(.1,.25,-1)): I.append(shot(A,d,(960,720)))
        sheet(I,2,sys.argv[3],90)
    if S=="close":
        setup(n,world=.8,sun=3,sdir=(-.5,.45,-.75),bg=sk)
        for d,at,w in (((.5,1,-.7),(.0,.13,-.15),.36),((.6,1,-.25),(.05,.42,-.04),.42),((.3,1,.35),(.05,.33,.05),.42),((.5,.3,-1),(.29,0,0),.5),((1,.4,.4),(.5,0,.03),.32),((.3,-.6,1),(.0,-.12,.1),.4),((.6,.9,.8),(.29,.0,.05),.5),((.9,.1,-.5),(.15,0,-.12),.55)): I.append(shot(A,d,(960,720),at,w))
        sheet(I,2,sys.argv[3],90)
    if S=="apart":
        setup(n,world=.8,sun=3,sdir=(-.5,.45,-.75),bg=sk)
        L=[O[k] for k in ("body_duct_L",)]; K=[O["body_core"]]; T=[O["body_tail"]]
        I+= [shot(L,(1,.5,.3),(960,720),(-.12,.03,0),.72),shot(L,(1,.9,-.2),(960,720),(-.09,.2,0),.36),shot(K,(1,.6,.3),(960,720),(0,.08,0),.62),shot(K,(-.5,-1,.35),(960,720),(0,-.06,.02),.34),shot(T,(.6,1,.3),(960,720),(0,-.18,.03),.36),shot(T,(.6,1,-.6),(960,720),(0,-.18,.03),.36),shot([O["body_gun"]],(.7,1,.6),(960,720)),shot([O["part_fan_L"]],(.3,.5,1),(960,720)),shot([O["body_skid_L"]],(1,.6,.3),(960,720)),shot([O["weak_camera"],O["weak_camera_ring"]],(.4,1,-.8),(960,720))]
        sheet(I,2,sys.argv[3],90)
