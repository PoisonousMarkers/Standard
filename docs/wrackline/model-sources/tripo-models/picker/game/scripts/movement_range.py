import sys; sys.argv=["x",sys.argv[1],"picker"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
low=[x for x in have if x.startswith(("body_mount_hull","body_arm","part_wheel","weak"))]; bt,_=tree(low); em=["part_emitter_L","part_emitter_R"]
for up in (.025,.03):
    U=Matrix.Translation((0,up,0)); print("H up",up,"bad angles",[a for a in range(0,360,5) if bt.overlap(tree(em,U@turn("gun",a,"Y"))[0])])
    print("H tilt ok ahead",[g for g in range(-20,21,2) if not bt.overlap(tree(em[:1],U@turn("emitter_L",g,"X"))[0])])
    print("H tilt ok at all turns",[g for g in range(-10,11,2) if not any(bt.overlap(tree(em[:1],U@turn("gun",a,"Y")@turn("emitter_L",g,"X"))[0]) for a in range(0,360,20))])
h=tree(["body_mount_hull"])[0]; gm=tree(em+["body_emitter_mount"])[0]
for c in ("FL","RL"):
    print("H arm",c,"wheel clear of hull",[s for s in range(-24,25,3) if not h.overlap(tree(["part_wheel_"+c],turn("arm_"+c,s,"X"))[0])],"of head",[s for s in range(-24,25,3) if not gm.overlap(tree(["part_wheel_"+c],turn("arm_"+c,s,"X"))[0])])
