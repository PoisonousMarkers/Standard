import sys; sys.path.insert(0,"/tmp/a/src")
import bpy, pickle, human, pose, designs as DS
from wearer import *
n="regular"; R.begin(); h=human.load(**DS.BODY[n]); F=Fig(h); c=getattr(DS,n)(F)
p=pose.body(F, lean=c["lean"], twist=c["twist"], head=c["head"], feet=c["feet"])
f=pose.load_gun(c["gun"],gun)
_,loc,held=pickle.load(open("/tmp/a/out/regular.grasp","rb"))
_,loc2,G=pickle.load(open("/tmp/a/out/regular.hands","rb"))
p.local=loc; p.solve()
def rep(t):
    for s in (".R",".L"):
        H=Hand(h,s); v=p.skin(H.rest,H.W); d=f.signed(v)
        print(t,s,{(i,j):round(d[H.seg[i,j]].min()*1000,1) for i,j in H.seg}, round(d[H.palm].min()*1000,1))
        w=p.joint("wrist"+s); print(np.round(np.array(G).T[:3,:3]@(w-np.array(G)[:3,3]),4), np.round(np.array(G)[:3,:3].T@p.M["wrist"+s][0],3).tolist())
f.M=G; 
p.local=loc2; p.solve(); rep("after")
for k in loc:
    if "finger" in k and k in loc2 and np.abs(loc[k]-loc2[k]).max()>1e-6: print("changed",k)
s=".R"; B,cen,pole=held[s]; H=Hand(h,s)
# before: the first gun place
print("held", np.linalg.det(B))
