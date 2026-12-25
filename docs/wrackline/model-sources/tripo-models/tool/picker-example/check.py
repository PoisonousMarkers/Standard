import sys; sys.argv=["x",sys.argv[1],"picker"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
low=[x for x in have if x.startswith(("body_mount_hull","body_arm","part_wheel","weak"))]; top=["body_emitter_mount","part_emitter_L","part_emitter_R","eye_lamp"]
bt,bv=tree(low)
r=[]
for a in range(0,360,15):
    t,V=tree(["part_emitter_L","part_emitter_R"],turn("gun",a,"Y")); r.append((a,len(bt.overlap(t)),round(1000*gap(bt,V[V[:,1]<.36]),1)))
print("X gun turned: cuts, mm of air",r)
for g in (-20,-15,-10,-5,5,10,15,20):
    t,V=tree(["part_emitter_L"],turn("emitter_L",g,"X")); h,_=tree(["body_emitter_mount"]); print("X emitter tilt",g,"cuts body",len(t.overlap(bt)),"cuts head",len(t.overlap(h)))
h0=len(tree(["part_emitter_L"])[0].overlap(tree(["body_emitter_mount"])[0])); print("X emitter level cuts head",h0)
for c in ("FL","RR"):
    a,_=tree(["body_arm_"+c]); h,_=tree(["body_mount_hull"]); z=[]
    for w in (0,3,6,9,14): t,V=tree(["part_wheel_"+c],turn("wheel_"+c,w,"X")); z.append((len(t.overlap(a)),len(t.overlap(h))))
    print("X wheel",c,"arm,hull",z)
    for s in (-12,-6,6,12): t,V=tree(["part_wheel_"+c,"body_arm_"+c],turn("arm_"+c,s,"X")); print("X arm",c,s,"wheel+arm cuts hull",len(t.overlap(h)))
    c2=sk["world"]["wheel_"+c][:3,3]; V=have["part_wheel_"+c][0]; print("X wheel centre off mm",((V.max(0)+V.min(0))/2-c2).round(4)*1000)
