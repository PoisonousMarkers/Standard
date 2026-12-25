import sys
sys.path[:0]=["/root/work/gk"]
import bpy, numpy as np, math
bpy.ops.wm.open_mainfile(filepath="/root/work/gk/halyard_cut.blend")
import gk
from gk import *
SIZE=int(sys.argv[1]) if len(sys.argv)>1 else 1024
hi={k:D.objects[k] for k in ("body","bolt","barrel","sight","magazine")}
BORE,AXIS=.062,.1389
inner=flat_material("inner","#232527",.7); steel=flat_material("gunmetal","#3A3C3E",.38,.9); graph=flat_material("graphite","#2E3032",.52); brass=flat_material("brass","#9A7434",.32,1.0)
lum=lambda c:c.max(1)
# Tripo filled the three vents of the fore end and painted the daylight that shone through them
paint(hi["body"],lambda co,no,c:(np.abs(co[:,0])>.012)&(co[:,1]<-.172)&(co[:,1]>-.285)&(co[:,2]>.0135)&(co[:,2]<.0295)&(lum(c())>.30),"#2E3032",.52)
def capsule(y0,z0,y1,z1,h):
    a=math.atan2(z1-z0,y1-y0); r=h/2; P=[]
    for c,(y,z) in ((0,(y1,z1)),(math.pi,(y0,z0))):
        P+=[(y+r*math.cos(a+c+t),z+r*math.sin(a+c+t)) for t in np.linspace(-math.pi/2,math.pi/2,5)]
    return prism(P,"x",-.1,.1,inner)
def finish(name,o):
    if name=="body":
        boo(o,cyl(.0160,(0,-.335,BORE),(0,-.285,BORE),inner,28),"DIFFERENCE")
        boo(o,box((-.026,.121,-.05),(.026,.194,.0142),inner),"DIFFERENCE")
        for k in range(3): boo(o,capsule(-.185-k*.034,.022,-.200-k*.034,.024,.0072),"DIFFERENCE")
        rail=[(-.0131,.1175),(.0131,.1175),(.0131,.1216),(.0123,.1224),(-.0123,.1224),(-.0131,.1216)]
        r=prism(rail,"y",-.090,.078,graph)
        for y in (-.078,.070): boo(r,box((-.05,y-.0011,.1209),(.05,y+.0011,.13),graph),"DIFFERENCE")
        boo(o,r,"UNION")
    if name=="sight":
        boo(o,box((-.1,-.3,.10),(.1,.3,.1224),graph),"DIFFERENCE")
        boo(o,cyl(.0098,(0,.2,AXIS),(0,-.2,AXIS),inner,24),"DIFFERENCE")
    if name=="barrel":
        boo(o,lathe([(0,0),(.0150,0),(.0157,.0007),(.0157,.016),(0,.016)],(0,-.310,BORE),(0,-1,0),steel,28),"UNION")
    if name=="magazine":
        n=prism([(.1226,-.0205),(.1226,.0120),(.1241,.0135),(.1915,.0135),(.1930,.0120),(.1930,-.0205)],"x",-.0250,.0250,graph)
        boo(n,box((-.0185,.128,.0040),(.0185,.188,.03),inner),"DIFFERENCE")
        boo(n,cyl(.0052,(-.019,.150,.0066),(.019,.150,.0066),brass,16),"UNION")
        boo(o,n,"UNION")
    return o
BUD=dict(body=9300,bolt=360,barrel=1500,sight=2000,magazine=1100)
lo={}
for k,o in hi.items():
    l=low(o,BUD[k],k+"_low"); lo[k]=tidy(finish(k,l)); finish(k,o); say(k,stat(lo[k]),"dense open",stat(o)["open"])
unwrap(list(lo.values()),SIZE)
pics=bake([(lo[k],[hi[k]]) for k in lo],SIZE,reach=.0025,ao=.03,samples=(4,32,4))
for k,a in pics.items(): Image.fromarray(a).save(f"/root/work/gk/hal_{k}.png")
sk=skeleton("/mnt/project-files/art/wrackline/codex-guns/v02/files/halyard.glb")
W=dict(body="receiver",bolt="bolt",barrel="receiver",sight="sight",magazine="magazine")
write("/root/work/glb/halyard_game.glb",sk,[(k,lo[k],W[k],None,None) for k in lo],{"albedo":jpeg(pics["albedo"],93),"orm":jpeg(pics["orm"],91),"normal":jpeg(pics["normal"],94)},"halyard",1.3518,(0,-.0318,.0565))
bpy.ops.wm.save_as_mainfile(filepath="/root/work/gk/halyard_done.blend")
