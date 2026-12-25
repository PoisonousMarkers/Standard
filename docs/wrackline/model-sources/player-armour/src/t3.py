import sys, time
sys.path.insert(0,'/tmp/a/src')
import bpy, human, pose; from wearer import *
t0=time.time()
R.begin(); h=human.load(); F=Fig(h)
name=sys.argv[1] if len(sys.argv)>1 else "halyard"
gun(name)
p=pose.body(F, lean=4, twist=8, head=(6,6,0))
sh=p.joint("upperarm01.R"); print("shoulder",sh)
by,bz=pose.GUNS[name]["butt"]
G=pose.gun_matrix((.74,-.30,-.62),(.0,-.35,1),(0,by,bz),sh+arr([.02,-.165,-.03]))
sol=pose.place_gun(G)
print(pose.grip_right(F,p,G,sol)); print(pose.grip_left(F,p,G,sol,pose.GUNS[name]["front"])); print("posed",time.time()-t0)
n=boot(F); n+=hand_plates(F); F.mirrored(n); F.place(p); F.bone["gun"]=None; suit(F,p); print("built",time.time()-t0)
stage()
shot("/tmp/a/out/t3a.png",(-.35,-1,.10),(560,720),12,(0,0,.92),2.05)
c=np.array(G@Vector((0,.151,-.06))); d=np.array(G@Vector((0,pose.GUNS[name]["front"],0)))
shot("/tmp/a/out/t3b.png",(-.9,-.8,.1),(560,360),12,c,.36)
shot("/tmp/a/out/t3c.png",(-.2,-1,-.1),(560,360),12,d,.36)
shot("/tmp/a/out/t3d.png",(1,-.3,.3),(560,360),12,(c+d)/2,.7)
print(time.time()-t0)
from PIL import Image
a=[Image.open(f'/tmp/a/out/t3{c}.png').convert('RGB') for c in 'abcd']
s=Image.new('RGB',(1120,1080)); s.paste(a[0],(0,0)); [s.paste(a[i],(560,360*(i-1))) for i in (1,2,3)]; s.save('/tmp/a/out/t3.jpg')
