import sys; sys.argv=["x",sys.argv[1],"gantry"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
def n(a,b): return len(a.overlap(b))
br,_=tree(["body_mount_bridge"]); 
print("X turret cuts bridge",[(a,n(br,tree(["body_mount_turret","weak_core","eye_lamp"],turn("turret",a,"Y"))[0])) for a in range(0,360,30)])
legs=[x for x in have if "strut" in x or "leg" in x]; L=tree(legs)[0]
print("X turret cuts legs",[a for a in range(0,360,30) if n(L,tree(["body_mount_turret","weak_core"],turn("turret",a,"Y"))[0])])
for c in ("FL","FR","RL"):
    s,l,f=(tree([x+c])[0] for x in("body_strut_","part_leg_","body_steer_"))
    print("X",c,"strut swing cuts bridge",[(a,n(br,tree(["body_strut_"+c],turn("strut_"+c,a,"X"))[0])) for a in(-30,-20,-10,0,10,20,30)])
    print("X",c,"knee bend cuts strut",[(a,n(s,tree(["part_leg_"+c],turn("leg_"+c,a,"X"))[0])) for a in(-40,-30,-20,-10,0,10,20,30,40)])
    print("X",c,"steer cuts leg",[(a,n(l,tree(["body_steer_"+c],turn("steer_"+c,a,"Y"))[0])) for a in(-90,-45,-20,0,20,45,90)])
    for w in("-1","1"):
        print("X",c,w,"wheel cuts foot",[(a,n(f,tree([f"part_wheel_{c}{w}"],turn(f"wheel_{c}{w}",a,"X"))[0])) for a in(0,4,8,12)])
        V=have[f"part_wheel_{c}{w}"][0]; print("X  centre off mm",(((V.max(0)+V.min(0))/2-sk["world"][f"wheel_{c}{w}"][:3,3])*1000).round(1))
