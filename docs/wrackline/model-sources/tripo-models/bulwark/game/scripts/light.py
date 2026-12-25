"""python3 light.py [fast]: the light version, split by joint, saved as lo.blend"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[H]; sys.dont_write_bytecode=True
import lowkit, kit, real as R, bpy, collections, math, numpy as np
from mathutils import Vector
from lowkit import O
import design
design.LIGHT=True; design.KEEP[0]=R.cut
O.k=2; O.tol=.0026; O.ptol=.0042; O.tiny=.030; O.bevel_from=.0045; O.tyre=40; O.hub=26; O.hubbolts=True; O.maxseg=44; O.fins=.5
O.mat=dict(rubber=1.3)
O.bolt=lambda part,p,n,r: part.startswith(("tmp","side","front","turret","hull","shin","frame","barrel")) and r>.0065
LATHE=kit.lathe                          # the full one, before the cheaper blocks take over
lowkit.install(design)
R.begin(); act0=R.actuator
def actuator(loc,axis,r,w,body="anodized",face="alu",fins=True):
    """The ribs of the hip and knee drums are real, as in the picture."""
    c,a=Vector(loc),Vector(axis).normalized(); prof=[(0,-w/2-r*.08),(r*.70,-w/2-r*.08),(r*.70,-w/2),(r*.86,-w/2),(r*.92,-w/2+w*.04)]
    if fins:
        for i in range(7): z=-w*.40+i*w*.50/7; prof+=[(r,z),(r,z+w*.25/7),(r*.92,z+w*.27/7),(r*.92,z+w*.48/7)]
    prof+=[(r,w*.14),(r,w*.40),(r*.95,w*.44),(r*.95,w/2),(r*.80,w/2),(r*.80,w/2+r*.07),(0,w/2+r*.07)]
    LATHE(prof,c,a,body,28 if fins else 20,0,28)
def finish_hull(ob,bevel=.008,*a,**k):
    m=ob.modifiers.new("b","BEVEL"); m.width,m.segments,m.limit_method,m.angle_limit=.010,1,"ANGLE",math.radians(24); m.use_clamp_overlap=True; return R._apply(ob)
design.finish_hull=finish_hull
lowkit.patch(act0,actuator); lowkit.patch(design.actuator,actuator)
design.build(); bpy.context.view_layer.update(); T=0; parts=design.NEED
for n in parts:
    p=kit.S.parts[n]["objs"]
    for o in p: o["part"]=n
def one(n):
    p=kit.S.parts[n]["objs"]; b,g=lowkit.cull(p,.0004); g2=lowkit.cull2(p,n=500,again=3000) if "fast" not in sys.argv else 0; return b,g,g2
for n in parts:
    p=kit.S.parts[n]["objs"]; b,g,g2=one(n); m=collections.Counter()
    for o in p: m[o.data.materials[0].name+("/"+o["rep"] if o.get("rep") else "")]+=len(o.data.polygons)
    t=design.COPIES.get(n,1)*sum(len(o.data.polygons)*(O.ncopy[o["rep"]] if o.get("rep") else 1) for o in p); T+=t
    print("X",n,len(p),b,"buried",g,"unseen",g2,"in file",t,"m2",round(sum(f.area for o in p for f in o.data.polygons),2),dict(m.most_common(7)))
keep={o.name for o in bpy.data.objects if o.get("part")}
for o in list(bpy.data.objects):
    if o.name not in keep: bpy.data.objects.remove(o)
print("X total",T,O.axle); bpy.context.scene["axle"]=str(O.axle); bpy.context.scene["ncopy"]=str(O.ncopy); bpy.ops.wm.save_as_mainfile(filepath=H+"/lo.blend")
