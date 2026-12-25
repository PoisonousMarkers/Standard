"""The approved Gantry, built once for the pictures (dense) and once light. Only the pieces that differ: the rest are mirrored copies."""
import math, kit, real as R, style_c as SC, style_c_gantry as G
from mathutils import Vector
part=kit.part
def cylinder(p1,p2,r,split=.58,barrel="steel",rodmat="chrome"):
    """Rams between thigh and shin: the barrel belongs to the thigh, the rod to the shin and reaches far into the barrel."""
    here=kit.S.current; two=here.startswith("leg"); up_="strut"+here[3:] if two else here
    a,b=Vector(p1),Vector(p2); d=(b-a).normalized(); m=a.lerp(b,split)
    side=d.cross(Vector((1,0,0)) if abs(d.x)<.8 else Vector((0,0,1))).normalized(); u=d.cross(side)
    part(up_)
    G.rod(a+d*r*1.2,m,r,barrel,seg=32)
    for q,w in ((a+d*r*1.5,r*.9),(m-d*r*.5,r*1.1)): G.disc(q,d,r*1.16,w,barrel,seg=32)
    G.lathe([(r*.9,0),(r*.9,r*.4),(r*.62,r*.55),(r*.40,r*.55)],m,d,"gunmetal",seg=32)
    for q in (a+d*r*1.7,m-d*r*.6): G.rod(q,q+u*r*1.6,r*.28,"steel",seg=6)
    ends=((a,up_),(b,here))
    for q,pn in ends:
        part(pn); G.disc(q,side,r*.95,r*1.1,"castiron",seg=28); G.disc(q,side,r*.45,r*1.7,"steel",seg=20)
    part(here); G.rod(m-d*(m-a).length*.55,b-d*r,r*.5,rodmat,seg=28)
G.cylinder=cylinder
_foot_airless=G.airless
def airless(loc,side,r,w,spokes=22):
    here=kit.S.current; part("wheel1" if loc[1]<-3.49 else "wheel_drop"); AIR[0](loc,side,r,w,spokes=spokes); part(here)
AIR=[SC.airless]
def low_z(o): return min((o.matrix_world@v.co).z for v in o.data.vertices)
def build():
    AIR[0]=SC.airless; G.airless=airless
    part("body"); G._side(-1)
    part("turret"); G._turret()
    part("core"); G.box((2.46,.54,.10),(0,1.73,10.13),"graphite",bevel=.012)          # sill that closes the join under the amber box
    for sx,lad in ((1,False),(-1,True)):
        part(f"strut{sx}"); G._strut(sx,-1,lad); part(f"leg{sx}"); G._lower(sx,-1,lad)
        L=kit.S.parts[f"leg{sx}"]["objs"]; go=[o for o in L if low_z(o)>7.2 and o.data.materials[0].name in("graphite","steel","anodized")]
        for o in go: L.remove(o); kit.S.parts[f"strut{sx}"]["objs"].append(o)
        print("X to the thigh",sx,len(go))
    part("foot1"); G._foot(1,-1)
