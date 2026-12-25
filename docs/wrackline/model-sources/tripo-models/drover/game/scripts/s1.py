"""Cuts Tripo's Drover into the game's pieces and adds what Tripo never saw. Out: cut.blend with one dense object for each piece."""
import sys; sys.path[:0]=["/root/work/gk","/root/work/drover"]
import bpy, numpy as np, math
bpy.ops.wm.open_mainfile(filepath="/root/work/drover/dressed.blend")
from parts import *
from mats import own
from gk import _new
from details import *
import json
for o in [o for o in D.objects if o.get("part")]: D.objects.remove(o)
T={p:D.objects["t_"+p] for p in ("hull","turret","gun","mast","arm","shin","wheel")}
INN,GRA,STE,RUB,CAB,GUN,ALU=own("inner"),own("graphite"),own("steel"),own("rubber"),own("cablejacket"),own("gunmetal"),own("anodized")
SHE=own("shell"); COI=own("coil")
out={}
HIPY,HIPZ,LEG=.419,.8692,-.025          # hip axis measured on Tripo's drum; legs moved 25 mm inwards
def bolt(p,n,r=.006,h=.005,m=None): p,n=V(p),V(n).normalized(); return cyl(r,p-n*.02,p+n*h,m or STE,8)
def both(f): return [f(1),f(-1)]
def clip(obs,tool_fn,name):
    """Each solid cut to what lies inside a drawn-in hull, then all in one."""
    return union([boo(o,tool_fn(),"INTERSECT") for o in obs],name)

# ---------------------------------------------------------------------------------------------- hull
H=T["hull"]
SF,SR,SX=-.3998,.3988,.1455; G=.0020     # seams of Tripo's hull: front, rear, long ones on top; half a gap
# bellows off, the hip drum of the arm sits there
for s in (1,-1):
    for y in (-HIPY,HIPY): boo(H,cyl(.1035,(s*.200,y,HIPZ),(s*.40,y,HIPZ),INN,48),"DIFFERENCE")
def regF(g):   # nose
    r=box((-.4,-.9,.7318-g),(.4,SF-G+g,1.2),INN); boo(r,box((-.030+g,-.9,.70),(.030-g,-.46,.7985-g),INN),"DIFFERENCE"); return r
def regS(s,g):
    a,b=sorted((s*(SX+G-g),s*.45)); return box((a,SF+G-g,.60),(b,SR-G+g,1.2),INN)
for ys in (SF,SR):
    w=iron_ring(H,(0,ys,.87),(0,1,0),.0085,.5,lambda c:(np.abs(c[:,0])<.205)&((c[:,2]>.935)|(c[:,2]<.80))); repaint(H,w,"shell",True)
_c=coords(H); _n=normals(H)
_k=(np.abs(np.abs(_c[:,0])-SX)<.0085)&(np.abs(_c[:,1])<.392)&(_c[:,2]>.98)&(_n[:,2]>.2); _z=_c.copy(); _z[_k,2]=1.0305-.0572*np.abs(_c[_k,0]); setco(H,_z); repaint(H,_k,"shell",True)
_c=coords(H); repaint(H,(np.abs(_c[:,0])<.0125)&(((_c[:,1]<-.684)&(_c[:,2]<.80))|((_c[:,1]>.684)&(_c[:,2]<.762))),"steel")
repaint(H,(_c[:,1]>.603)&(_c[:,2]>.75)&(np.abs(_c[:,0])>.196),"graphite",True)
_a=layer(H,"w1"); _q=(_c[:,1]>.50)&(_c[:,1]<.603)&(np.abs(_c[:,2]-.872)<.030); _a[_q,2]=0; layer(H,"w1",_a); repaint(H,_q&(np.abs(_c[:,2]-.872)<.0205),"glass",True)
# vents, front grille: Tripo's off, its paint too
nv,uv=V((.765,0,.644)),V((-.644,0,.765))
def vent(s,g,a,b):
    o=box((-.1105-g,-.0360-g,a),(.1105+g,.0360+g,b),SHE); o.data.transform(frame_of((.215-.644*.008,.054,.9725+.765*.008),(0,1,0),uv,nv)); 
    if s<0: o.data.transform(MX_); o.data.flip_normals()
    return o
MX_=Matrix.Diagonal((-1,1,1,1))
for s in (1,-1):
    _c=coords(H); m=np.c_[_c[:,0]*s,_c[:,1],_c[:,2]]-np.array([.215-.644*.008,.054,.9725+.765*.008]); q=(np.abs(m[:,1])<.128)&(np.abs(m@np.array(uv))<.052)&(np.abs(m@np.array(nv))<.024); boo(H,vent(s,.006,.0003,.04),"DIFFERENCE")
    _c=coords(H); m=np.c_[_c[:,0]*s,_c[:,1],_c[:,2]]-np.array([.215-.644*.008,.054,.9725+.765*.008]); q=(np.abs(m[:,1])<.130)&(np.abs(m@np.array(uv))<.056)&(np.abs(m@np.array(nv))<.024); repaint(H,q,"shell",True)
boo(H,box((-.136,-.75,.8085),(.136,-.6622,.8640),SHE),"DIFFERENCE")
_c=coords(H); repaint(H,(np.abs(_c[:,0])<.146)&(_c[:,1]<-.640)&(_c[:,2]>.800)&(_c[:,2]<.8600)&~((np.abs(_c[:,0])<.0125)&(_c[:,1]<-.684)),"shell",True)
Hd=dup(H,"h_keep")
pF=boo(dup(H,"plate_hull_F"),regF(0),"INTERSECT"); boo(pF,hull_in(.0125,.010,INN),"DIFFERENCE")
pL=boo(dup(H,"plate_hull_L"),regS(1,0),"INTERSECT"); boo(pL,hull_in(.0125,.010,INN),"DIFFERENCE")
def largest(o,n=1):
    I=islands(o,60); nm=I[0].name
    for x in I: say("  piece of",nm,len(x.data.polygons),stat(x)["lo"],stat(x)["hi"])
    for x in I[n:]: D.objects.remove(x)
    return join(I[:n],nm)
def bosses(o,P,fn):
    """Bolt sleeves on the inside of a plate."""
    for p,n in P: boo(o,cyl(.011,V(p)-V(n)*.03,V(p)+V(n)*.004,INN,12),"UNION")
    return o
out["plate_hull_F"]=largest(pF); out["plate_hull_L"]=largest(pL)
say("plate F",stat(pF)); say("plate L",stat(pL))
B=dup(H,"body_hull")
boo(B,regF(2*G),"DIFFERENCE"); boo(B,regS(1,2*G),"DIFFERENCE"); boo(B,regS(-1,2*G),"DIFFERENCE")
# frame: a drawn-in core with ribs that reach to just under the plates
IN=lambda: hull_in(.0145,.0105,INN)
core=boo(hull_in(.030,.004,INN),box((-.4,-.8,.6),(.4,.42,1.2),INN),"INTERSECT")
R=[]
for y in (-.265,-.09,.09,.265): R.append(box((-.4,y-.0065,.6),(.4,y+.0065,1.2),GRA))
for z,h in ((.790,.0055),(.838,.0045),(.906,.0045),(.985,.006)): R.append(box((-.4,-.385,z-h),(.4,.385,z+h),GRA))
# nose: rib, webs, longerons
for y in (-.415,-.545): R.append(box((-.4,y-.0065,.6),(.4,y+.0065,1.2),GRA))
for x in (-.150,-.075,.075,.150): R.append(box((x-.0045,-.8,.6),(x+.0045,-.40,1.2),GRA))
for z in (.800,.838,.906): R.append(box((-.4,-.8,z-.0045),(.4,-.40,z+.0045),GRA))
# battery packs low, junction boxes high, cooling fins, on both flanks
for s in (1,-1):
    for y in (-.1775,0,.1775):
        R.append(box((min(s*.1,s*.3),y-.066,.798),(max(s*.1,s*.3),y+.066,.830),ALU))
    a=[box((min(s*.05,s*.3),y-.0065,.918),(max(s*.05,s*.3),y+.0065,.972),GUN) for y in np.arange(-.056,.057,.028)]
    R+=a
    for y in (-.1775,.1775): R.append(box((min(s*.05,s*.3),y-.045,.922),(max(s*.05,s*.3),y+.045,.968),ALU))
R=clip(R,IN,"ribs")
det=[]
for s in (1,-1):
    # cables in the dark band, copper busbar between the battery packs, bolts on the ribs
    for z,r,m in ((.880,.0050,COI),(.8655,.0058,CAB)): det.append(tube([(s*.2365,-.395,z),(s*.2365,.395,z)],r,m,8))
    det.append(tube(smooth([(s*.232,-.225,.872),(s*.236,-.225,.90),(s*.222,-.215,.925),(s*.205,-.20,.945)],3),.0045,CAB,7))
    det.append(tube(smooth([(s*.232,.225,.872),(s*.236,.225,.90),(s*.222,.215,.925),(s*.205,.20,.945)],3),.0045,CAB,7))
    for y in (-.265,-.09,.09,.265):
        det.append(cyl(.0055,(s*.20,y,.790),(s*.2325,y,.790),STE,6)); det.append(cyl(.0055,(s*.17,y,.985),(s*.1945,y,.985),STE,6))
for x in (-.1125,.1125):
    det.append(tube(smooth([(x,-.42,.95),(x*.99,-.50,.938),(x*.9,-.58,.90),(x*.7,-.624,.872)],3),.0065,CAB,8))
# fan behind the nose grille
det.append(lathe([(.030,0),(.036,0),(.036,.020),(.030,.020),(.030,0)],(0,-.612,.856),(0,-1,0),GRA,24)); det.append(cyl(.010,(0,-.58,.856),(0,-.628,.856),STE,12))
for k in range(7):
    a=2*math.pi*k/7; b=box((-.004,-.0012,.008),(.004,.0012,.032),GUN); b.data.transform(Matrix.Translation((0,-.620,.856))@Matrix.Rotation(a,4,"Y")@Matrix.Rotation(.6,4,"Z")); det.append(b)
# rings that hold the hips
hips=[]
for s in (1,-1):
    for y in (-HIPY,HIPY): hips.append(cyl(.1160,(s*.17,y,HIPZ),(s*.31,y,HIPZ),GRA,40))
hips=clip(hips,IN,"hips")
F=union([core,R,hips]+det,"frame")
for s in (1,-1):
    for y in (-HIPY,HIPY): boo(F,cyl(.1035,(s*.200,y,HIPZ),(s*.40,y,HIPZ),INN,48),"DIFFERENCE")
say("frame",stat(F))
# the frame in two pieces of its own: nose, and one flank that serves both sides
nose=boo(dup(F,"hull_nose"),box((-.4,-.9,.6),(.4,-.3996,1.2),INN),"INTERSECT")
flank=boo(F,box((.120,-.3994,.6),(.4,.4015,1.2),INN),"INTERSECT")
I=islands(B,60); tow=[o for o in I if coords(o)[:,1].max()<-.42]; B=[o for o in I if o not in tow]; say("tow",[stat(o) for o in tow],"body",[stat(o) for o in B]); B=join(B,"body_hull")
for o in tow: boo(nose,o,"UNION")
boo(nose,box((-.0215,-.665,.7765),(.0215,-.52,.7945),STE),"UNION")
out["hull_nose"]=nose; out["hull_flank"]=flank
boo(B,box((-.0215,.50,.7270),(.0215,.665,.7450),STE),"UNION")
# seat of the turntable
boo(B,lathe([(0,1.00),(.143,1.00),(.143,1.0290),(.139,1.0322),(.118,1.0322),(.116,1.0300),(0,1.0300)],(0,.02,0),(0,0,1),GRA,56),"UNION")
# rear: louvre plate, frame, radiator
HZ,HY=.9575,.6725                        # hinge pin
rl=box((-.3,.6618,.7530),(.3,.8,1.0),INN); boo(rl,box((-.028,.60,.70),(.028,.8,.7580),INN),"DIFFERENCE")
pB=boo(dup(B,"plate_hull_B"),box((-.3,.6618,.7535),(.3,.8,1.0),INN),"INTERSECT")
boo(B,box((-.3,.6602,.7520),(.3,.8,1.0),INN),"DIFFERENCE")
fr=boo(dup(B,"body_frame"),box((-.3,.6035,.7528),(.3,.6601,.9635),INN),"INTERSECT")
boo(B,box((-.2275,.6035,.7520),(.2275,.8,.9640),INN),"DIFFERENCE")
say("louvre raw",stat(pB)); pB=largest(pB); fr=largest(fr); B=largest(B)
# the opening: 0.384 x 0.172 m, with a well that reaches 5 cm in front of the hull's rear wall
CX,CZ,CW,CH=0,.8560,.384,.172
boo(fr,box((-CW/2,.59,CZ-CH/2),(CW/2,.8,CZ+CH/2),INN),"DIFFERENCE")
well=box((-CW/2,.575,CZ-CH/2),(CW/2,.62,CZ+CH/2),INN); boo(B,well,"DIFFERENCE")
lip=box((-.201,.6440,CZ-CH/2-.009),(.201,.6596,CZ+CH/2+.009),GRA); boo(lip,box((-CW/2+.006,.6,CZ-CH/2+.006),(CW/2-.006,.7,CZ+CH/2-.006),GRA),"DIFFERENCE"); boo(fr,lip,"UNION")
for x in (-.2085,.2085):
    for z in (.777,.856,.935): boo(fr,cyl(.0052,(x,.64,z),(x,.6612,z),STE,8),"UNION")
# closed back for the slats, so that nothing of the glow shows between them
boo(pB,box((-.212,.6625,.7600),(.212,.6785,.9500),INN),"UNION")
q=box((-.3,.640,.9560),(.3,HY-.0005,1.0),INN); boo(q,cyl(.0112,(-.4,HY,HZ),(.4,HY,HZ),INN,32),"DIFFERENCE"); boo(pB,q,"DIFFERENCE")   # room to swing up against the frame
for x in (-.13,0,.13): boo(pB,box((x-.006,.6618,.768),(x+.006,.670,.944),GRA),"UNION")
out.update(body_hull=B,body_frame=fr,plate_hull_B=pB)

# ---------------------------------------------------------------------------------------------- radiator: glowing fins between dark tubes
y0,y1=.6300,.6430
glow=flat_material("glow","#FF8A20")
n=29; w=CW-.036; pt=w/n
bm=bmesh.new()
def bx(lo,hi):
    vs=[bm.verts.new((x,y,z)) for x in (lo[0],hi[0]) for y in (lo[1],hi[1]) for z in (lo[2],hi[2])]
    for f in ((0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3)): bm.faces.new([vs[i] for i in f])
for i in range(n):
    x=-w/2+(i+.5)*pt; bx((x-.0029,y0,CZ-CH/2+.013),(x+.0029,y0+.0030,CZ+CH/2-.013))
rad=_new("weak_vent_glow",bm,glow)
bm=bmesh.new()
bx((-CW/2+.0005,.5765,CZ-CH/2+.0005),(CW/2-.0005,y0-.0002,CZ+CH/2-.0005))
for s in (-1,1): bx((s*(CW/2-.0095)-.0090,y0-.0002,CZ-CH/2+.0005),(s*(CW/2-.0095)+.0090,y1,CZ+CH/2-.0005))
for z in (CZ-CH/2+.0070,CZ+CH/2-.0070): bx((-CW/2+.0186,y0-.0002,z-.0065),(CW/2-.0186,y1-.0015,z+.0065))
# dark fins between the glowing ones stand 5 mm higher: seen at an angle they cover part of the glow
for i in range(1,n):
    x=-w/2+i*pt; bx((x-.0013,y0-.0002,CZ-CH/2+.0136),(x+.0013,y0+.0080,CZ+CH/2-.0136))
rdk=_new("weak_vent_dark",bm,GRA)
tubes=[cyl(.0056,(-CW/2+.012,y1-.0065,z),(CW/2-.012,y1-.0065,z),GUN,8) for z in np.linspace(CZ-.0365,CZ+.0365,3)]
rdk=join([rdk]+tubes,"weak_vent_dark")
out["weak_vent_glow"]=rad; out["weak_vent_dark"]=rdk

# ---------------------------------------------------------------------------------------------- turret
U=T["turret"]
import mathutils
def view_hit(ob,loc,at,lens,px,py,mirror=False):
    q=(V(loc)-V(at)).to_track_quat("Z","Y"); d=q@V(((px-500)*36/1000/lens,-(py-375)*36/1000/lens,-1)); return hit(ob,loc,d)[0]
for a_ in (((1.0,.55,1.45),(.05,.1,1.22),55,808,437),((-.55,1.1,1.45),(0,.3,1.24),70,637,467)):
    h_=view_hit(U,*a_); say("spot on the turret",h_)
    if h_: flatten(U,h_,.0125); flatten(U,(-h_.x,h_.y,h_.z),.0125)
_c=coords(U); repaint(U,(_c[:,2]>1.274)&(np.abs(np.abs(_c[:,0])-.07)>.024)&(_c[:,1]<.2),"shell")
for s in (1,-1):
    boo(U,cyl(.0275,(s*.128,-.42,1.158),(s*.128,-.3080,1.158),INN,48),"DIFFERENCE")
    _c=coords(U); q=(np.hypot(_c[:,0]-s*.128,_c[:,2]-1.158)<.040)&(np.hypot(_c[:,0]-s*.128,_c[:,2]-1.158)>.0276)&(_c[:,1]<-.27); repaint(U,q,"shell",True)
boo(U,box((-.0830,.4303,1.1085),(.0830,.50,1.1945),SHE),"DIFFERENCE")
_c=coords(U); repaint(U,(np.abs(_c[:,0])<.082)&(_c[:,1]>.405)&(_c[:,2]>1.103)&(_c[:,2]<1.200),"shell",True)
TRY,TZ=.1902,1.1242
PY,PZ=-.100,1.168                        # gun axis
boo(U,box((-.4,-.3,.9),(.4,.4,1.0345),INN),"DIFFERENCE")   # clear of the roof all the way round
SW=.0395                                 # half the slot
slot=box((-SW,-.6,1.1240),(SW,PY,1.4),INN)
low_=prism([(-.6,1.122),(-.6,.95),(-.41,1.030),(-.235,1.0855),(PY,1.130),(PY,1.16),(-.36,1.16)],"x",-SW,SW,INN)
slot=union([slot,low_,cyl(.1045,(-SW,PY,PZ),(SW,PY,PZ),INN,56)],"slot"); boo(slot,box((-.1,-.7,.9),(.1,.4,1.0790),INN),"DIFFERENCE")
low2=prism([(-.6,1.10),(-.6,.95),(-.41,1.030),(-.235,1.0855),(-.235,1.10)],"x",-SW,SW,INN); boo(slot,low2,"UNION")
DR=.0985
# the strip of roof over the gun goes with the gun
M=SW-.0025
cover=boo(dup(U,"cover"),box((-M,-.6,1.1995),(M,PY-.002,1.4),GRA),"INTERSECT")
boo(cover,box((-1,-.156,PZ+.0990),(1,.2,1.5),SHE),"DIFFERENCE"); boo(cover,box((-1,-1,.9),(1,-.3870,1.5),SHE),"DIFFERENCE")
boo(U,slot,"DIFFERENCE",True)
def ridge(e):   # outline of the side plate from above, x>0; e: how much larger
    return [(.0925-e,TRY-G+e),(.0925-e,-.100),(.0760-e,-.340),(.0590-e,-.42),(.0590-e,-.60),(.40,-.60),(.40,TRY-G+e)]
def regT(s,e):
    P=ridge(e); P=[(s*x,y) for x,y in P]; return prism(P if s>0 else P[::-1],"z",TZ+.0021-e,1.5,INN)
pT=boo(dup(U,"plate_turret_L"),regT(1,0),"INTERSECT"); boo(pT,turret_in(.0125,INN),"DIFFERENCE"); boo(pT,box((-.1,-1,.9),(SW+.012,1,1.5),INN),"DIFFERENCE"); pT=largest(pT); say("plate turret",stat(pT))
A=dup(U,"body_turret")
boo(A,regT(1,2*G),"DIFFERENCE"); boo(A,regT(-1,2*G),"DIFFERENCE")
IT=lambda: turret_in(.0145,INN)
tc=boo(turret_in(.030,INN),box((-1,-1,1.09),(1,.30,1.5),INN),"INTERSECT")
Q=[]
for y in (-.3325,-.245,-.1305,.0,.155): Q.append(box((-.4,y-.006,1.1),(.4,y+.006,1.5),GRA))
for z,h in ((1.150,.005),(1.206,.005)): Q.append(box((-.4,-.41,z-h),(.4,.21,z+h),GRA))
for s in (1,-1):
    Q.append(box((min(s*.05,s*.3),.030,1.160),(max(s*.05,s*.3),.125,1.197),ALU))
    for y in np.arange(-.100,-.020,.024): Q.append(box((min(s*.05,s*.3),y-.0055,1.214),(max(s*.05,s*.3),y+.0055,1.248),GUN))
    Q.append(cyl(.026,(s*.05,PY,PZ),(s*.30,PY,PZ),GUN,20))
Q=clip(Q,IT,"tribs")
dt=[]
for s in (1,-1):
    dt.append(tube(smooth([(s*.115,.150,1.222),(s*.1175,.07,1.2235),(s*.1175,-.06,1.2225),(s*.112,-.15,1.218),(s*.098,-.25,1.206),(s*.0915,-.322,1.190)],2),.0055,CAB,7))
    dt.append(tube(smooth([(s*.128,.150,1.142),(s*.131,.05,1.140),(s*.131,-.08,1.140),(s*.121,-.20,1.140),(s*.110,-.30,1.142),(s*.097,-.335,1.152)],2),.0050,CAB,7))
    dt.append(cyl(.0165,(s*.085,-.30,1.166),(s*.090,-.362,1.166),GUN,14))      # socket of the camera on the plate
TF=union([tc,Q]+dt,"tframe"); boo(TF,slot,"DIFFERENCE")
say("turret frame",stat(TF)); boo(TF,box((.052,-1,.9),(.4,1,1.5),INN),"INTERSECT"); out["turret_flank"]=TF
# bearings of the gun in the slot walls
for s in (1,-1): boo(A,cyl(.020,(s*(SW-.0022),PY,PZ),(s*.06,PY,PZ),STE,18),"UNION")
A=largest(A); ring=boo(dup(A,"turret_ring"),box((-1,-1,.9),(1,1,1.0662),GRA),"INTERSECT"); boo(A,box((-1,-1,.9),(1,1,1.0662),GRA),"DIFFERENCE"); out.update(plate_turret_L=pT,body_turret=A,turret_ring=ring)

# ---------------------------------------------------------------------------------------------- gun
N=T["gun"]
_c=coords(N); repaint(N,(_c[:,1]>-.90)&(_c[:,1]<-.42)&((np.abs(_c[:,0])>.0225)|(_c[:,2]>1.188)),"graphite"); _a=layer(N,"w1"); _a[:,1]=0; layer(N,"w1",_a)
drum=cyl(DR,(-M+.0004,PY,PZ),(M-.0004,PY,PZ),SHE,56); boo(drum,box((-1,-1,.9),(1,1,PZ-.034),INN),"DIFFERENCE")
cr=box((-.031,-.40,1.195),(.031,-.10,1.2045),GRA)
boo(N,drum,"UNION"); boo(N,cr,"UNION"); boo(N,cover,"UNION")
# a real bore, and the hole Tripo painted
boo(N,cyl(.0125,(0,-1.2,PZ),(0,-1.015,PZ),INN,24),"DIFFERENCE")
N=largest(N); N.name="part_gun"; out["part_gun"]=N; say("gun",stat(N))

# ---------------------------------------------------------------------------------------------- mast, antennas, lamp
K=T["mast"]
D.objects.remove(K)
parts=[]
for s,h in ((-1,.40),(1,.34)):
    x=s*.075
    parts.append(lathe([(0,-.012),(.0165,-.012),(.0165,.004),(.0135,.0065),(.0130,.022),(.0095,.036),(.0062,.090),(.0044,.096),(.0032,.100),(.0026,.057+h-.004),(.0014,.057+h),(0,.057+h)],(x,.345,1.243),(0,.012,1),own("spoke"),10))
    c=smooth([(s*.030,.180,1.2800),(s*.045,.215,1.2785),(s*.066,.262,1.2765),(s*.075,.305,1.2635),(s*.075,.345,1.2500)],3); parts.append(tube(c,.0052,CAB,8))
    for q in (4,8): parts.append(cyl(.0078,c[q]-(c[q+1]-c[q]).normalized()*.004,c[q]+(c[q+1]-c[q]).normalized()*.004,GRA,8))
# seat of the lamp in the drum's glass band
def arc(r0,r1,z0,z1,a,mat,n=12,name="arc"):
    bm=bmesh.new(); L=[]
    for i in range(n+1):
        t=-math.pi/2-a+2*a*i/n
        L.append([bm.verts.new((r*math.cos(t),.13+r*math.sin(t),z)) for r,z in ((r0,z0),(r1,z0),(r1,z1),(r0,z1))])
    bm.faces.new(L[0]); bm.faces.new(L[-1][::-1])
    for a_,b_ in zip(L,L[1:]):
        for k in range(4): bm.faces.new((a_[k],b_[k],b_[(k+1)%4],a_[(k+1)%4]))
    return _new(name,bm,mat)
LZ=1.4270
bez=arc(.055,.0712,LZ-.0125,LZ+.0125,.70,GRA,40); boo(bez,arc(.0665,.08,LZ-.0080,LZ+.0080,.625,GRA,40),"DIFFERENCE"); parts.append(bez)
ax_=((0,.13,0),(0,0,1))
parts.append(lathe([(0,1.2690),(.0738,1.2690),(.0758,1.2712),(.0758,1.2930),(.0748,1.2975),(.0722,1.3003),(.0690,1.3012),(.0385,1.3018),(.0358,1.3045),(.0354,1.3090),(.0354,1.3700),(.0365,1.3745),(.0400,1.3770),(.0670,1.3785),(.0700,1.3805),(.0718,1.3845),(.0718,1.3930),(.0700,1.3985),(.0672,1.4010),(.0640,1.4016),(.0640,1.4040),(0,1.4040)],*ax_,GRA,96))
for z_ in (1.3215,1.3585): parts.append(lathe([(.030,z_-.0024),(.0362,z_-.0024),(.0370,z_-.0014),(.0370,z_+.0014),(.0362,z_+.0024),(.030,z_+.0024),(.030,z_-.0024)],*ax_,GUN,96))
parts.append(lathe([(0,1.4020),(.0651,1.4020),(.0651,1.4570),(0,1.4570)],*ax_,own("glass"),128))
parts.append(lathe([(0,1.4540),(.0668,1.4540),(.0700,1.4562),(.0714,1.4605),(.0715,1.4680),(.0706,1.4745),(.0680,1.4805),(.0630,1.4852),(.0560,1.4885),(.0420,1.4915),(.0415,1.4905),(.0395,1.4905),(.0390,1.4920),(0,1.4930)],*ax_,SHE,128))
for k in range(6):
    a=math.pi*k/3; parts.append(cyl(.0030,(.0510*math.cos(a),.13+.0510*math.sin(a),1.485),(.0510*math.cos(a),.13+.0510*math.sin(a),1.4912),STE,6))
parts+=hose([(.030,.186,1.287),(.0425,.190,1.312),(.0435,.187,1.336),(.037,.174,1.363),(.0325,.160,1.386)],.0072,(.20,.55,.88),CAB,18)
K=join(parts,"part_mast"); out["part_mast"]=K; say("mast",stat(K))
out["eye_lamp"]=arc(.0660,.0700,LZ-.0074,LZ+.0074,.615,flat_material("lamp","#FFFFFF"),12)

# ---------------------------------------------------------------------------------------------- legs: 25 mm inwards, the shin leans in by another 35 mm so that the wheel can turn
arm,shin=T["arm"],T["shin"]
for o in (arm,shin): o.data.transform(Matrix.Translation((LEG,0,0)))
import light
SHELLP=dict(arm=((.39,-.6428,.7799),(0,.9366,.3506)),shin=((.45,-.763,.579),(0,-.249,.968)))
CABLE={}
def jacket(ob,path):
    """One paint for the whole cable."""
    P,r,rr=light.centre(ob,path); f=np.array([list(p) for p in smooth(P,8)]); q=np.interp(np.arange(len(f)),np.linspace(0,len(f)-1,len(rr)),rr)
    c=coords(ob); d=np.linalg.norm(c[:,None]-f[None],axis=2); j=d.argmin(1); k=np.clip(1.5-(d.min(1)-q[j]*1.05)/.0015,0,1)
    from mats import weigh; weigh(ob,"w2",1,k); weigh(ob,"w4",1,k)
    for l,h in (("w1",0),("w1",1),("w1",2),("w2",0),("w2",2),("w3",2)):
        e=ob.data.color_attributes[l].data; a=np.empty(len(c)*4,np.float32); e.foreach_get("color",a); a=a.reshape(-1,4); a[k>0,h]=0; e.foreach_set("color",a.ravel())
def cable_off(ob,path,name):
    """Measures Tripo's cable, takes it off, remembers the line for a clean one."""
    P,r,rr=light.centre(ob,path); e0=P[0]+(P[0]-P[1]).normalized()*.03; e1=P[-1]+(P[-1]-P[-2]).normalized()*.02
    q=[max(r*1.35,x*1.28) for x in rr]; boo(ob,tube([e0]+P+[e1],[q[0]]+q+[q[-1]],INN,16),"DIFFERENCE"); I=islands(ob,60); say(name,"islands",[len(o.data.polygons) for o in I][:6])
    for o in I[1:]: D.objects.remove(o)
    ob=I[0]; ob.name="t_"+name; repaint(ob,cable_near(ob,P,.022)&(picked_dark(ob)),"graphite"); return ob,P,r,rr
def cable_near(ob,P,reach):
    f=np.array([list(p) for p in smooth(P,8)]); c=coords(ob); return np.min(np.linalg.norm(c[:,None]-f[None],axis=2),axis=1)<reach
def picked_dark(ob): return layer(ob,"w2")[:,1]>.3
arm,Pa,ra,rra=cable_off(arm,[(.33+LEG,-.50,.955),(.37+LEG,-.62,.93),(.39+LEG,-.74,.83),(.43+LEG,-.87,.74)],"arm")
def ribs(r0,r1,x0,x1,n):
    """bellows: n round folds between x0 and x1, r0 in the hollows, r1 on the folds"""
    p=(x1-x0)/n; return [(r0+(r1-r0)*max(0,math.sin(math.pi*f))**.62,x0+p*(i+f)) for i in range(n) for f in (0,.12,.28,.5,.72,.88)]+[(r0,x1)]
def dress(ob,name,bolts):
    p,n=SHELLP[name]; w=iron_ring(ob,p,n,.0080,.13); repaint(ob,w,"shell",True)
    for y_,z_ in bolts:
        h,no=hit(ob,(.7,y_+.016,z_+.004),(-1,0,0)); h2,n2=hit(ob,(.7,y_-.016,z_-.004),(-1,0,0)); h3,n3=hit(ob,(.7,y_,z_+.017),(-1,0,0)); h4,n4=hit(ob,(.7,y_,z_-.017),(-1,0,0))
        nn=(h2-h).cross(h4-h3).normalized(); nn=nn if nn.x>0 else -nn; mid=(h+h2+h3+h4)/4; c=coords(ob); q=(np.hypot(c[:,1]-y_,c[:,2]-z_)<.0165)&(c[:,0]>mid.x-.02); d=(c-np.array(mid))@np.array(nn); c=c.copy(); c[q]-=(d[q]*np.clip((.0165-np.hypot(c[q][:,1]-y_,c[q][:,2]-z_))/.003,0,1))[:,None]*np.array(nn); setco(ob,c); repaint(ob,q,"shell",True)
        W_,S_=screw(mid,nn); boo(ob,W_,"UNION"); put("body_"+name,S_)
    return groove(ob,p,n,.0042,.0040,INN)
AU=V((0,-.9342,-.3568)); c=coords(arm); s_=(c-np.array((0,-HIPY,HIPZ)))@np.array(AU); t_=(c-np.array((0,-HIPY,HIPZ)))@np.array((0,-.3568,.9342)); repaint(arm,(s_>.075)&((s_<.300)|((s_<.345)&(np.abs(t_)>.030)))&(c[:,0]>.33),"shell",True)
h_,_=hit(arm,(.7,-.503,.790),(-1,0,0)); boo(arm,cyl(.0150,(.37,-.4800,.8055),(h_.x-.0002,-.4800,.8055),SHE,32),"UNION")     # a pit Tripo left beside the drum
dress(arm,"arm",[(-.6158,.821),(-.6158,.7586),(-.6752,.8024),(-.6764,.7352)])
# hip: Tripo's armour runs out ragged over the drum's face; here it ends on a clean curve round a turned cover
ax=(0,-HIPY,HIPZ); u=V((0,-.381,-.141)).normalized()
boo(arm,cyl(.0900,(.3465,-HIPY,HIPZ),(.60,-HIPY,HIPZ),INN,72),"DIFFERENCE")
neck=box((.3620,.050,-.034),(.386,.130,.034),GRA); neck.data.transform(Matrix.Translation(ax)@Matrix(((1,0,0),(0,u.y,-u.z),(0,u.z,u.y))).to_4x4()); boo(arm,neck,"UNION")
cap=lathe([(0,.330),(.0858,.330),(.0858,.4108),(.0828,.4138),(.0715,.4138),(.0700,.4118),(.0330,.4118),(.0315,.4138),(.0185,.4138),(.0170,.4118),(0,.4118)],ax,(1,0,0),GRA,72); boo(arm,cap,"UNION")
for k in range(8):
    t=math.pi/8+k*math.pi/4; boo(arm,cyl(.0052,(.40,-HIPY+.0525*math.cos(t),HIPZ+.0525*math.sin(t)),(.4146,-HIPY+.0525*math.cos(t),HIPZ+.0525*math.sin(t)),STE,6),"UNION")
boo(arm,cyl(.1010,(.15,-HIPY,HIPZ),(.3440,-HIPY,HIPZ),INN,96),"DIFFERENCE")
boo(arm,lathe([(0,.2235),(.0800,.2235),(.0860,.2290),(.0885,.2330)]+ribs(.0885,.0965,.2340,.2880,6)+[(.0945,.2885),(.0962,.2900),(.0962,.3180),(.0945,.3192),(.0945,.3225),(.0962,.3237),(.0962,.3400),(.0940,.3425),(.0880,.3485),(.0800,.3600),(0,.3600)],ax,(1,0,0),GRA,128),"UNION")
# the cable goes into the drum through a gland
g=V((0,-.655,.755)).normalized(); gx=.305
Pa=[V((gx,-.4650,.9220)),V((gx,-.4755,.9345)),V((gx,-.4880,.9440))]+[p for p in Pa if p.y<-.507]
CABLE["body_arm"]=(Pa,ra); put("body_arm",hose(Pa,ra,(.30,.52,.80),CAB))
boo(arm,lathe([(0,.088),(.0165,.088),(.0165,.1005),(.0150,.1020),(.0122,.1020),(.0122,.1080),(.0108,.1095),(0,.1095)],(gx,-HIPY,HIPZ),g,GRA,28),"UNION")
def lean(ob):
    c=coords(ob); t=np.clip((.70-c[:,2])/.25,0,1); t=t*t*(3-2*t); c=c.copy(); c[:,0]-=.035*t; ob.data.vertices.foreach_set("co",c.ravel()); ob.data.update()
lean(shin)
shin,Ps,rs,rrs=cable_off(shin,[(.43+LEG,-.87,.74),(.50+LEG,-.86,.60),(.475,-.80,.47),(.44,-.77,.40),(.465,-.70,.28)],"shin")
Ps=[Ps[0]+(Ps[0]-Ps[1]).normalized()*.022]+Ps+[Ps[-1]+(Ps[-1]-Ps[-2]).normalized()*.028]
KY,KZ=-.7985,.7222
# knee drum: Tripo's sits 3 mm off the axis of the joint and carries the cable's groove; a turned one takes its place
boo(shin,cyl(.0846,(.30,KY,KZ),(.5050,KY,KZ),INN,96),"DIFFERENCE")
boo(shin,lathe([(0,.3755),(.0660,.3755),(.0745,.3830),(.0770,.3870)]+ribs(.0772,.0842,.3885,.4425,6)+[(.0820,.4430),(.0835,.4442),(.0835,.4480),(.0812,.4495),(.0812,.4560),(.0835,.4575),(.0835,.4700),(.0800,.4745),(.0725,.4790),(.0725,.5080),(0,.5080)],(0,KY,KZ),(1,0,0),GRA,128),"UNION")
def shin_neck(mat):
    n_=box((.4500,.055,-.036),(.5000,.118,.036),mat); u_=V((0,.1285,-.4722)).normalized(); n_.data.transform(Matrix.Translation((0,KY,KZ))@Matrix(((1,0,0),(0,u_.y,-u_.z),(0,u_.z,u_.y))).to_4x4()); return n_
boo(shin,shin_neck(GRA),"UNION")
KU=V((0,-.902,-.431)); KC=V((.428,KY,KZ)); Ps=[KC+KU*.066,KC+KU*.088,KC+KU*.1005]+Ps[3:]
CABLE["body_shin"]=(Ps,rs); put("body_shin",hose(Ps,rs,(.20,.42,.66,.90),CAB))
GL=[(0,-.024),(.0165,-.024),(.0165,.0030),(.0150,.0045),(.0112,.0045),(.0112,.0115),(.0098,.0130),(0,.0130)]
for a_,b_ in ((KC+KU*.0715,KC+KU),(Ps[-1],Ps[-2])):         # both ends go into a gland, not into an open notch
    d_=(b_-a_).normalized(); put("body_shin",lathe(GL,a_+d_*.013,d_,GRA,28),lathe([(0,-.024),(.0168,-.024),(.0168,.0044),(.0110,.0130),(0,.0130)],a_+d_*.013,d_,GRA,7))
# lower end: Tripo's fork ran ragged into the armour; a clean one with a tongue between the lower bolts takes its place
FO=V((0,-.7194,.4180)); FU=V((0,.2627,-.9649)); FT=V((0,.9649,.2627)); FE=.0165     # s along the shin, t across; the armour ends at s=FE
def fp(P): return [((FO+FT*t+FU*s_).y,(FO+FT*t+FU*s_).z) for t,s_ in P]
def fpr(P,x0,x1,m,b=0):
    o_=prism(fp(P),"x",x0,x1,m)
    bm=bm_of(o_); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(o_.data); bm.free()
    if b:
        q=o_.modifiers.new("b","BEVEL"); q.width=b; q.segments=2; q.limit_method="ANGLE"; q.angle_limit=math.radians(25); only(o_); bpy.ops.object.modifier_apply(modifier="b")
    return o_
def sym(P): return P+[(-t,s_) for t,s_ in reversed(P)]
boo(shin,fpr([(-.2,FE),(.2,FE),(.2,.40),(-.2,.40)],.30,.70,SHE),"DIFFERENCE")
c=coords(shin); s_=(c-np.array(FO))@np.array(FU); repaint(shin,s_>-.19,"shell",True)
dress(shin,"shin",[(-.8028,.6186),(-.7506,.6366),(-.7470,.4167),(-.6964,.4305)])
for x0,x1 in ((.30,.4535),(.4960,.70)): boo(shin,fpr(sym([(.0075,-.0735),(.0148,-.0120),(.0148,.05)]),x0,x1,INN),"DIFFERENCE")   # the core stays and carries the tongue
shin=largest(shin)
FORK=[fpr(sym([(.0040,-.0700),(.0118,-.0120),(.0118,.0300)]),.4432,.5066,GRA,.0022),
      fpr(sym([(.0118,FE+.0035),(.0300,FE+.0055),(.0405,.0420),(.0465,.1000),(.0490,.1500),(.0400,.1750)]),.4485,.5012,GRA,.0030)]
for x0,x1 in ((.440,.4525),(.4972,.510)): boo(FORK[1],fpr(sym([(.0200,.0420),(.0290,.0480),(.0350,.0980),(.0200,.1040)]),x0,x1,INN,.0012),"DIFFERENCE")
boo(FORK[1],FORK[0],"UNION"); boo(shin,FORK[1],"UNION"); mats.ensure(shin)
# knee cover like the one on the hip
boo(shin,lathe([(0,.505),(.0700,.505),(.0700,.5325),(.0675,.5350),(.0575,.5350),(.0560,.5332),(.0275,.5332),(.0260,.5350),(.0150,.5350),(.0135,.5332),(0,.5332)],(0,KY,KZ),(1,0,0),GRA,72),"UNION")
for k in range(6):
    t=math.pi/6+k*math.pi/3; put("body_shin",cyl(.0046,(.527,KY+.0415*math.cos(t),KZ+.0415*math.sin(t)),(.5358,KY+.0415*math.cos(t),KZ+.0415*math.sin(t)),STE,6))
HUB=V((.600,-.67,.25))
boo(shin,cyl(.0600,(.4765,HUB.y,HUB.z),(.70,HUB.y,HUB.z),INN,48),"DIFFERENCE")   # fork end clear of the eye
eye=lathe([(0,-.022),(.050,-.022),(.056,-.016),(.056,.016),(.050,.0215),(0,.0215)],(.4750,HUB.y,HUB.z),(1,0,0),GRA,32); boo(shin,eye,"UNION")
for k in range(6):
    a=math.pi/6+k*math.pi/3; boo(shin,cyl(.0050,(.44,HUB.y+.040*math.cos(a),HUB.z+.040*math.sin(a)),(.4495,HUB.y+.040*math.cos(a),HUB.z+.040*math.sin(a)),STE,8),"UNION")
out["body_arm"]=largest(arm); out["body_shin"]=largest(shin); arm.name,shin.name="body_arm","body_shin"
say("arm",stat(arm)); say("shin",stat(shin))
# axle: a domed cap that can turn against the fork eye, brake disc, stub with keyway and thread
R0=.1035; dome=[(math.sin(t)*R0,-math.cos(t)*R0) for t in np.linspace(0,.50,6)]
prof=[(0,-R0)]+dome[1:]+[(.0520,-.0830),(.0520,-.0720),(.0300,-.0700),(.0300,-.0560),(.0720,-.0560),(.0720,-.0500),(.0270,-.0500),(.0270,-.0100),(.0225,-.0070),(.0225,.0260),(.0165,.0280),(.0165,.0440),(.0140,.0465),(0,.0465)]
st=lathe(prof,HUB,(1,0,0),GRA,28); 
for k in range(5):
    a=k*2*math.pi/5; boo(st,cyl(.0048,(HUB.x-.058,HUB.y+.040*math.cos(a),HUB.z+.040*math.sin(a)),(HUB.x-.030,HUB.y+.040*math.cos(a),HUB.z+.040*math.sin(a)),STE,6),"UNION")
out["body_steer"]=st; say("steer",stat(st))
# the wheel is drawn new after the reference: Tripo's tread and spokes had melted
import wheel2
D.objects.remove(T["wheel"]); q_=wheel2.build(True); w_=join(q_,"part_wheel"); mats.ensure(w_); out["part_wheel"]=w_
# -------------------------------------------------------------------------------- the crisp parts
gm=own("gunmetal")
d_,l_=grille(frame_of((.215-.644*.008,.054,.9725+.765*.008),(0,1,0),uv,nv),.216,.070,6,h=.0170,rim=.0088,floor=.0030); put("plate_hull_L",d_,l_)
d_,l_=grille(frame_of((0,-.6622,.8360),(-1,0,0),(0,0,1),(0,-1,0)),.236,.0520,5,h=.0205,rim=.0092,floor=.0060); put("plate_hull_F",d_,l_)
for s in (1,-1): put("plate_hull_F",box((s*.1262-.0060,-.6770,.8120),(s*.1262+.0060,-.655,.8600),gm,"lug",.0022),box((s*.1262-.0060,-.6770,.8120),(s*.1262+.0060,-.655,.8600),gm))
d_,l_=grille(frame_of((0,.4303,1.1515),(1,0,0),(0,0,1),(0,1,0)),.148,.0780,6,h=.0090,rim=.0088,floor=-.0050,down=.020); put("body_turret",d_,l_)
c_=(.128,-.330,1.158)
put("plate_turret_L",[lathe([(0,-.030),(.0262,-.030),(.0262,.0150),(.0250,.0180),(.0236,.0192),(.0225,.0290),(.0214,.0302),(.0182,.0302),(.0176,.0290),(.0170,.0225),(0,.0225)],c_,(0,-1,0),own("graphite"),64),
  lathe([(0,.0200),(.0165,.0200),(.0165,.0232),(.0120,.0256),(.0060,.0268),(0,.0271)],c_,(0,-1,0),own("glass"),64),
  lathe([(.0262,.0030),(.0274,.0030),(.0278,.0040),(.0278,.0080),(.0274,.0090),(.0262,.0090),(.0262,.0030)],c_,(0,-1,0),own("anodized"),64)],
  lathe([(0,-.030),(.0266,-.030),(.0266,.0165),(.0238,.0192),(.0220,.0302),(.0180,.0302),(.0169,.0236),(0,.0268)],c_,(0,-1,0),own("graphite"),24))
co_=own("coil")
for k in range(9):
    y_=-.4555-.0503*k; b=box((-.0345,y_-.0185,1.1420),(.0345,y_+.0185,1.1985),co_,"coil",.0030); boo(b,box((-.0305,y_-.0185,1.1920),(.0305,y_+.0185,1.2062),co_,"coil",.0025),"UNION")
    for z_ in (1.1525,1.1875): boo(b,box((-.05,y_-.03,z_-.0006),(.05,y_+.03,z_+.0006),own("inner")),"DIFFERENCE") if 0 else None
    boo(b,box((-.0165,y_-.05,1.10),(.0165,y_+.05,1.30),co_),"DIFFERENCE") if k>3 else None
    put("part_gun",b)
    P_=[(.0343,1.1445),(.0343,1.1960),(.0305,1.2010),(.0285,1.2060),(.0140,1.2060),(.0140,1.1430)]
    for s in (1,-1): put("part_gun",None,prism([(s*x,z) for x,z in P_][::-s],"y",y_-.0183,y_+.0183,co_))
D.objects.remove(out.pop("turret_ring"))
rg=lathe([(0,1.0345),(.2045,1.0345),(.2060,1.0360),(.2062,1.0370),(.2062,1.0470),(.2058,1.0492),(.2040,1.0505),(.1785,1.0510),(.1760,1.0530),(.1745,1.0560),(.1738,1.0590),(.1738,1.0605),(.1720,1.0612),(.1720,1.0628),(.1738,1.0635),(.1738,1.0690),(.1700,1.0725),(0,1.0725)],(0,.02,0),(0,0,1),GRA,160)
rr_=[rg]
for k in range(20):
    a=2*math.pi*(k+.5)/20; p=(.1905*math.cos(a),.02+.1905*math.sin(a),1.0495); rr_.append(cyl(.0062,p,(p[0],p[1],1.0518),GRA,24)); rr_.append(cyl(.0044,p,(p[0],p[1],1.0545),STE,6))
put("body_turret",rr_)

boo(out["part_gun"],cyl(.0125,(0,-1.10,1.168),(0,-1.000,1.168),INN,64),"DIFFERENCE"); boo(out["part_gun"],cyl(.0082,(0,-1.01,1.168),(0,-.93,1.168),INN,48),"DIFFERENCE")      # a round bore
q_=out["body_hull"]; repaint(q_,coords(q_)[:,2]<.7262,"graphite",True)       # belly tray: one paint, no ragged border
for k,o in out.items(): o.name=k; o["piece"]=1
for k,(P_,r_) in CABLE.items(): out[k]["cable"]=json.dumps([[list(p) for p in P_],r_])
keep=set(out.values())|{o for o in D.objects if o.get("piece_of")}
for o in list(D.objects):
    if o not in keep: D.objects.remove(o)
for k,o in out.items(): say(k,stat(o))
bpy.ops.wm.save_as_mainfile(filepath="/root/work/drover/cut.blend")
