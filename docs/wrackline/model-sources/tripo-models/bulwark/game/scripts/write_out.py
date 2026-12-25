"""python3 write_out.py: all pieces into bulwark.glb"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__))+"/"; sys.path[:0]=[H]; sys.dont_write_bytecode=True
import bpy, numpy as np
from gk2 import *
import design
fresh(); I_=design.IN
with D.libraries.load(H+"done.blend") as (a,b): b.objects=[n for n in a.objects if n.startswith("lo_")]; b.scenes=a.scenes
AX=eval(b.scenes[0]["axle"]); AX=AX["wheel"] if isinstance(AX,dict) else AX; NC=eval(b.scenes[0]["ncopy"]); LO={}
for o in b.objects: C.scene.collection.objects.link(o); LO[o.name[3:].split(".")[0]]=o
C.view_layer.update()
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=Matrix.Identity(4); T4=Matrix.Translation((0,.04,0))
g=lambda x,y,z:(round(-x,5),round(z,5),round(y,5)); mv={}; LEGS=dict(F=(-1.02,-1),M=(.02,.45),R=(1.06,1))
for s,a in(("L",1),("R",-1)):
    for e,(y,l) in LEGS.items(): mv["arm_"+e+s]=g(a*.66,y,1.12); mv["shin_"+e+s]=g(a*(.80-I_),y+l*.5,1.0); mv["steer_"+e+s]=mv["wheel_"+e+s]=g(a*1.10,y+l*.30,.44)
mv.update(lamp=g(-.10,.42,2.375),sight=g(.27,-.16,2.10),eye=g(.24,-.35,2.185),smoke_L=g(.45,.65,1.905),smoke_R=g(-.45,.65,1.905),vent=g(0,1.60,1.27),louvre_rear=g(0,1.613,1.468),louvre_roof=g(0,.7985,1.600))
sk=skeleton("/mnt/project-files/art/wrackline/codex-night/robots/v02/bulwark.glb",move=mv)
def cp(k,m=I): o=dup(LO[k],"c_"+k); o.data.transform(m); (o.data.flip_normals() if m.to_3x3().determinant()<0 else None); return o
wheel=join([dup(LO["wheel"],"w")]+[turned(LO["wheel_"+r],NC[r],AX,"w"+r) for r in("lug","spoke","bolt")],"wheel_all")
# the ram goes from the hull to the foot: each point follows the hull by its place along the ram, the rest follows the shin, so it stays one straight line in every pose
for k in "FM":
    y,l=LEGS[k]; y0=-1.02 if k=="F" else .02; a=np.array((.70-I_,y0+l*.06,.98)); b=np.array((.88-I_,y0+l*.30+l*.02,.60)); d=b-a; me=LO["ram"+k].data
    t=me.attributes.new("tie","FLOAT","POINT"); t.data.foreach_set("value",np.clip(1-(coords(LO["ram"+k])-a)@d/(d@d),0,1).astype(np.float32))
WHERE={"FL":I,"RL":T4@MY,"FR":MX,"RR":MX@T4@MY,"ML":I,"MR":MX}
hull=join([cp("hull")]+[cp("bellows",(Matrix.Translation((0,1.04,0)) if c[0]=="M" else I) if c=="ML" else MX@Matrix.Translation((0,1.04,0)) if c=="MR" else m) for c,m in WHERE.items()],"hull_all")
# the radiator is built looking back; the one on the deck is the same, tipped to look up
UP=Matrix.Translation((0,1.008,1.572))@Matrix.Rotation(math.radians(90),4,"X")@Matrix.Translation((0,-1.584,-1.27))
P_=[("body_hull",hull,"hull",I,None),("body_frame",LO["frame"],"hull",I,None),("body_turret",LO["turret"],"turret",I,None),("body_launcher",LO["launcher"],"turret",I,None),
 ("part_gun",LO["gun"],"gun",I,None),("part_gun",LO["barrel"],"barrel",I,None),("part_sight",LO["sight"],"sight",I,None),("part_mast",LO["mast"],"turret",I,None),("eye_lamp",LO["mast_glow"],"turret",I,"Status"),
 ("plate_louvre_rear",LO["louvre_rear"],"louvre_rear",I,None),("plate_louvre_roof",LO["louvre_roof"],"louvre_roof",I,None),
 ("weak_radiator_rear",LO["rad"],"hull",I,None),("weak_radiator_rear",LO["rad_glow"],"hull",I,"Strike amber"),("weak_radiator_roof",LO["rad"],"hull",UP,None),("weak_radiator_roof",LO["rad_glow"],"hull",UP,"Strike amber")]
P_+=[("plate_"+k,LO[k],"hull",I,None) for k in LO if k.startswith(("side","front"))]+[("plate_"+k,LO[k],"turret",I,None) for k in LO if k.startswith("turret_")]
for c,m in WHERE.items():
    k="M" if c[0]=="M" else "F"; h={"F":"F","M":"M","R":"B"}[c[0]]; x=I if c[1]=="L" else MX
    P_+=[("body_arm_"+c,join([cp("arm"+k,m),cp("harm"+h,x)],"arm_"+c),"arm_"+c,I,None),("body_shin_"+c,join([cp("shin"+k,m),cp("ram"+k,m),cp("hshin"+h,x)],"shin_"+c),"shin_"+c,I,None),("body_steer_"+c,LO["steer"+k],"steer_"+c,m,None)]
    # wheels are moved or turned, never mirrored, so the tread points the same way as in the picture
    y0,y1=-1.32,LEGS[c[0]][0]+LEGS[c[0]][1]*.30; w=Matrix.Translation((0,y1,0))@(I if c[1]=="L" else MX@MY)@Matrix.Translation((0,-y0,0)); P_+=[("part_wheel_"+c,wheel,"wheel_"+c,w,None)]
P=lambda k,q:jpeg(np.array(Image.open(H+f"bulwark_{k}.png")),q)
write(H+"bulwark.glb",sk,P_,dict(albedo=P("albedo",93),orm=P("orm",91),normal=P("normal",94)),"bulwark",
 glow={"Strike amber":dict(color=(1,.29,.012),strength=1.3,base=(1,.30,.02),tex=1),"Status":dict(color=(1,1,1),strength=2,tex=1)})
