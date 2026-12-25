import sys; sys.argv=["x",sys.argv[1],"locker"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
low=[x for x in have if x.startswith(("body_mount_case","body_fold","part_wheel"))]; bt,_=tree(low); up_=["body_mount_turret","eye_lamp","weak_core"]; I=Matrix.Identity(4)
TA=range(-60,61,5)
print("X turret alone cuts chassis",[a for a in TA if tree(["body_mount_turret"],turn("turret",a,"Y"))[0].overlap(bt)][:9])
base=tree(up_)[0]
for s in "LR":
    for g in (-21,-15,-10,-5,0):
        r=[a for a in TA if tree(["part_pod_"+s],turn("turret",a,"Y")@turn("salvo_"+s,g,"X"))[0].overlap(bt)]
        print("X pod",s,"tilt",g,"cuts chassis at turret angles",r,"cuts mount",len(tree(["part_pod_"+s],turn("salvo_"+s,g,"X"))[0].overlap(base)))
def arm(c,a): return turn("fold_"+c,a,"X")
case=tree(["body_mount_case"])[0]
f0={c:len(tree(["body_fold_"+c])[0].overlap(case)) for c in("FL","RL")}; print("X fold at rest cuts case (hidden joins)",f0)
for c,sg in(("FL",1),("RL",-1)):
    for a in(-18,-9,-6,-3,0,3,6,9,18,25):
        M=arm(c,a*sg); w=tree(["part_wheel_"+c],M)[0]; h=M@Vector(sk["world"]["wheel_"+c][:3,3].tolist())
        pods=[t for t in TA if tree(["part_pod_L","part_pod_R"],turn("turret",t,"Y"))[0].overlap(tree(["body_fold_"+c,"part_wheel_"+c],M)[0])]
        print("X arm",c,a*sg,"hub up mm",round((h.y-.18)*1000),"wheel cuts case",len(w.overlap(case)),"arm cuts case",len(tree(["body_fold_"+c],M)[0].overlap(case)),"pods hit it at turret",pods)
    M=arm(c,0); fo=tree(["body_fold_"+c])[0]; print("X wheel spin cuts arm",[len(tree(["part_wheel_"+c],turn("wheel_"+c,q,"X"))[0].overlap(fo)) for q in range(0,30,3)])
