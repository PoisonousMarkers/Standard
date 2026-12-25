"""python3 out.py: both sheets and all pieces into gantry.glb"""
import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__)),__import__("os").path.dirname(__import__("os").path.abspath(__file__))]; sys.dont_write_bytecode=True
import bpy, numpy as np
from gk2 import *
from PIL import Image
fresh(); W=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/"; Q=sys.argv[1:]and[int(x) for x in sys.argv[1:]] or [93,91,94]; LO={}
for s in "AB":
    with D.libraries.load(W+f"done_{s}.blend") as (a,b): b.objects=[n for n in a.objects if n.startswith("lo_")]; b.scenes=a.scenes
    AX=eval(b.scenes[0]["axle"]); NC=eval(b.scenes[0]["ncopy"])
    for o in b.objects: C.scene.collection.objects.link(o); LO[o.name[3:].split(".")[0]]=(o,s)
C.view_layer.update(); print("X",sorted((k,v[1],len(v[0].data.polygons)) for k,v in LO.items()))
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1)); I=Matrix.Identity(4); T2=Matrix.Translation((0,1.89,0))
x,y,z,h=5.262,.836,3.49,.945; mv={}
for s,a in (("L",-1),("R",1)):
    for e,b in (("F",-1),("R",1)):
        c=e+s; mv["strut_"+c]=(a*4.092,11.20,b*2.13); mv[f"wheel_{c}-1"]=(a*x,y,b*z-h); mv[f"wheel_{c}1"]=(a*x,y,b*z+h)
sk=skeleton("/mnt/project-files/art/wrackline/codex-night/robots/v02/gantry.glb",move=mv)
wheel=join([dup(LO["wheel1"][0],"w")]+[turned(LO["wheel1_"+r][0],NC[r],AX["wheel1"],"w"+r) for r in("lug","spoke")],"wheel")
S=lambda k:"sheet2" if LO[k][1]=="B" else None
turret=join([dup(LO[k][0],"t"+k) for k in("turret","eye","head")]+[turned(LO["head_pod"][0],8,AX["head"],"tp")],"turret_all")
LO["head_pod_glow"]=(turned(LO["head_pod_glow"][0],8,AX["head"],"tg"),"B")
P_=[("body_mount_bridge",LO["body"][0],"bridge",I,S("body")),("body_mount_bridge",LO["body"][0],"bridge",MX,S("body")),
 ("body_mount_turret",turret,"turret",I,S("turret")),
 *[("body_mount_turret",LO[k][0],"turret",I,"Strike red") for k in LO if k.endswith("_glow") and k not in("core_glow","eye_glow")],
 ("weak_core",LO["core"][0],"core_cell",I,S("core")),("weak_core",LO["core_glow"][0],"core_cell",I,"Strike amber"),
 *([("eye_lamp",LO["eye_glow"][0],"turret",I,"Status")] if "eye_glow" in LO else [])]
for c,m,k in (("FL",I,"1"),("RL",MY,"1"),("RR",MX@MY,"1"),("FR",I,"-1")):
    P_+=[("body_strut_"+c,LO["strut"+k][0],"strut_"+c,m,S("strut"+k)),("part_leg_"+c,LO["leg"+k][0],"leg_"+c,m,S("leg"+k))]
    q=MX if c=="FR" else m; P_+=[("body_steer_"+c,LO["foot1"][0],"steer_"+c,q,S("foot1"))]
    # wheels are turned or moved, never mirrored, so the tread points the same way as in the picture
    for k,yb in (("-1",-1),("1",1)):
        yy=(-3.49 if c[0]=="F" else 3.49)+yb*.945; P_+=[(f"part_wheel_{c}{k}",wheel,f"wheel_{c}{k}",Matrix.Translation((0,yy,0))@(I if c[1]=="L" else MX@MY)@Matrix.Translation((0,4.435,0)),None)]
P=lambda s,k,q:jpeg(np.array(Image.open(W+f"gantry_{s}_{k}.png")),q)
pics={f"{k}{n}":P(s,k,q) for s,n in(("A",""),("B","_b")) for k,q in zip(("albedo","orm","normal"),Q)}
write(W+"gantry.glb",sk,P_,pics,"gantry",glow={"Strike amber":dict(color=(1,.29,.012),strength=1.3,base=(1,.30,.02),tex=4),"Strike red":dict(color=(1,.01,.004),strength=.55,base=(.35,.01,.008),tex=4),"Status":dict(color=(1,1,1),strength=2,tex=4)})
