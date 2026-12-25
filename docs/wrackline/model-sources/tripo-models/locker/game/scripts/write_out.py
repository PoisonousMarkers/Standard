"""python3 write_out.py: all pieces into locker.glb"""
import sys, os; H=os.path.dirname(os.path.abspath(__file__))+"/"; sys.path[:0]=[H]; sys.dont_write_bytecode=True
import bpy, numpy as np
from gk2 import *
import design, style_c_locker as K
fresh()
with D.libraries.load(H+"done.blend") as (a,b): b.objects=[n for n in a.objects if n.startswith("lo_")]; b.scenes=a.scenes
AX=eval(b.scenes[0]["axle"]); AX=AX["wheel"] if isinstance(AX,dict) else AX; NC=eval(b.scenes[0]["ncopy"]); LO={}
for o in b.objects: C.scene.collection.objects.link(o); LO[o.name[3:].split(".")[0]]=o
C.view_layer.update()
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=Matrix.Identity(4)
g=lambda v:(round(-v[0],5),round(v[2],5),round(v[1],5)); mv={}
for s,a in(("L",1),("R",-1)):
    for e,b in(("F",-1),("R",1)): mv["fold_"+e+s]=g((a*.386,b*.088,.292)); mv["wheel_"+e+s]=g((a*K.WHEEL.x,b*K.WHEEL.y,K.WHEEL.z))
    mv["salvo_"+s]=g((a*K.PX,0,.634+K.LIFT))
    for row in range(3):
        for col in range(3):                       # 1 to 9: rows from below, from the robot's left to its right
            c=design.tube_centre((2-col)*3+row) if s=="L" else MX@design.tube_centre(col*3+row); mv[f"muzzle_{s}_{row*3+col+1}"]=g(c)
mv["core_cell"]=(0,.594+K.LIFT,.257)
OLD="/mnt/project-files/art/wrackline/codex-night/robots/v02/locker.glb"
sk=skeleton(OLD,move=mv)
wheel=join([dup(LO["wheel"],"w")]+[turned(LO["wheel_"+r],NC[r],AX,"w"+r) for r in("lug","spoke","bolt")],"wheel_all")
tubes=[]
for i,m in enumerate(design.TUBES):
    # each tube is also turned by a third, so the same scratches don't sit nine times in the same place
    t=dup(LO["pod_L_tube"],f"tube{i}"); c=design.tube_centre(4); t.data.transform(m@Matrix.Translation(c)@Matrix.Rotation(math.tau/3*(i*2%3),4,K.F)@Matrix.Translation(-c)); tubes.append(t)
pod=join([dup(LO["pod_L"],"p")]+tubes,"pod_all")
def ring_bolts(on, r=.200, n=24, size=.0050, h=.0040, seen=None):
    """The 24 bolts of the turntable, real six-sided heads. They take their colour from the middle of a hub bolt's head on the sheet."""
    src=LO["wheel_bolt"]; me=src.data; f=max((p for p in me.polygons if abs(p.normal.x)>.9),key=lambda p:p.area); uv=np.mean([me.uv_layers[0].uv[i].vector for i in f.loop_indices],0)
    px=lambda k:np.array(Image.open(H+f"locker_{k}.png"))[int((1-uv[1])*2048),int(uv[0]*2048)][:3].tolist(); print("X ring bolt colour",px("albedo"),"orm",px("orm"),"normal",px("normal"))
    V_,F_=[],[]; zz=set()
    for i in range(n):
        a=math.tau*i/n; c=Vector((r*math.cos(a),r*math.sin(a),.42)); z=max(o.ray_cast(c,Vector((0,0,-1)))[1].z for o in on if o.ray_cast(c,Vector((0,0,-1)))[0]); zz.add(round(z,4)); k=len(V_)
        for q,rr in((-.0010,size),(h,size*.8)): V_+=[(c.x+rr*math.cos(a+math.tau*j/6),c.y+rr*math.sin(a+math.tau*j/6),z+q) for j in range(6)]
        for j in range(6):
            j2=(j+1)%6; F_+=[(k+q+j,k+q+j2,k+q+6+j2) for q in(0,)]+[(k+q+j,k+q+6+j2,k+q+6+j) for q in(0,)]
        F_+=[(k+6,k+6+j,k+7+j) for j in range(1,5)]
    m=D.meshes.new("ring_bolts"); m.from_pydata(V_,[],F_); m.uv_layers.new(name=LO["turret"].data.uv_layers[0].name); u=m.uv_layers[0].uv; [setattr(x,"vector",uv) for x in u]; o=D.objects.new("ring_bolts",m); C.scene.collection.objects.link(o); print("X ring bolts",len(F_),"triangles on heights",sorted(zz)); return o
P_=[("body_mount_case",LO["case"],"case",I,None),("body_mount_turret",join([dup(LO["turret"],"t"),ring_bolts([LO["turret"],LO["case"]])],"turret_all"),"turret",I,None),("body_mount_turret",LO["core"],"turret",I,None),
 ("eye_lamp",LO["turret_glow"],"turret",I,"Status"),("weak_core",LO["core_glow"],"core_cell",I,"Strike amber"),("part_pod_L",pod,"salvo_L",I,None),("part_pod_R",pod,"salvo_R",MX,None)]
for c,m in(("FL",I),("RL",MY),("FR",MX),("RR",MX@MY)):
    # wheels are moved or turned, never mirrored, so the tread points the same way as in the picture
    w={"FL":I,"RL":Matrix.Translation((0,2*K.WHEEL.y,0)),"FR":Matrix.Translation((0,-2*K.WHEEL.y,0))@MX@MY,"RR":MX@MY}[c]
    P_+=[("body_fold_"+c,LO["fold"],"fold_"+c,m,None),("part_wheel_"+c,wheel,"wheel_"+c,w,None)]
P=lambda k,q:jpeg(np.array(Image.open(H+f"locker_{k}.png")),q)
write(H+"locker.glb",sk,P_,dict(albedo=P("albedo",93),orm=P("orm",91),normal=P("normal",94)),"locker",
 glow={"Strike amber":dict(color=(1,.29,.012),strength=1.3,base=(1,.30,.02),tex=1),"Status":dict(color=(1,1,1),strength=2,tex=1)})
