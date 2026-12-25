import sys,time; sys.path.insert(0,"/tmp/a/src")
import bpy, human, pose, designs as DS
from wearer import *
n=sys.argv[1]; t=time.time(); R.begin(); h=human.load(**DS.BODY[n]); F=Fig(h); c=getattr(DS,n)(F)
import shape; F.shape=shape.Shape(**DS.SHAPE[n]); F.shape.apply(F)
p=pose.body(F, lean=c["lean"], twist=c["twist"], head=c["head"], feet=c["feet"])
pose.load_gun(c["gun"],gun); F.bone["gun"]=None
G=pose.gun_matrix((0.2,-1,0),(0,0,1),(0,.15+(c.get('right',{}).get('y',.153)-.153),-.08),p.joint("upperarm01.R")+arr([.06,-.34,-.22]))
sol=pose.place_gun(G)
print(pose.grip_right(F,p,G,sol,**c.get("right",{})), round(time.time()-t))
F.place(p); gloves(F,p); stage()
for m in list(S.parts):
    if m not in ("gun","gloves") and not (m.startswith(("f1","f2","f3","f4","f5","hand")) and m.endswith(".R")):
        for o in S.parts[m]["objs"]: o.hide_render=True
c0=np.array(G@Vector((0,.13+(c.get("right",{}).get("y",.153)-.153),-.07)))
for i,d in enumerate(((-1,-.3,.1),(1,-.3,.1),(.6,1,.2),(-.3,-1,-.2))):
    d2=np.array(G.to_3x3()@Vector(d))
    shot(f"/tmp/a/out/grip_{n}{i}.png", d2, (520,460), 8, c0, .26)
