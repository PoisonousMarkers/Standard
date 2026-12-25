import sys, time
import bpy
sys.path.insert(0,'/tmp/a/src')
import human; from wearer import *
t0=time.time()
R.begin()
h=human.load(); F=Fig(h); print("fig",time.time()-t0)
p=human.Pose(h).solve()
n=boot(F); n+=hand_plates(F)
F.on("shin.L","lowerleg01.L")
C8=[(-1,-.2),(-1,.55),(-.5,1),(.5,1),(1,.55),(1,-.2)]
F.shell("shin.L",h.J["foot.L"],h.J["lowerleg01.L"],(0,-1,0),C8,[(.22,1,1),(.45,1,1),(.86,1,1.05),(.95,.9,1.1)],seams=[("i",1.0)])
n.append("shin.L"); F.mirrored(n)
F.place(p); suit(F,p); print("built",time.time()-t0)
stage()
shot("/tmp/a/out/t2a.png",(-.5,-1,.12),(700,900),16,(0,0,.92),2.05)
shot("/tmp/a/out/t2b.png",(-.6,-1,.5),(700,500),16,(.2,-.05,.15),.5)
shot("/tmp/a/out/t2c.png",(.9,-.6,.5),(700,500),16,(.55,-.28,1.06),.4)
print(time.time()-t0)
