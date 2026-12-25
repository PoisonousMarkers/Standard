"""python3 lift.py locker.glb: how far the turret joint must rise so that the rocket boxes clear the mudguards"""
import sys; sys.argv=["x",sys.argv[1],"locker"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
pods=[x for x in have if x.startswith("part_pod")]
for tilt in(0,-21):
  for a in(0,6,9,18):
    V=[];F=[];k=0
    for c,s in(("FL",1),("FR",1),("RL",-1),("RR",-1)):
        for x,M in(("body_fold_"+c,turn("fold_"+c,a*s,"X")),("part_wheel_"+c,turn("fold_"+c,a*s,"X"))):
            v=have[x][0]; V+=((np.c_[v,np.ones(len(v))]@np.array(M).T)[:,:3]).tolist(); F+=(have[x][1]+k).tolist(); k+=len(v)
    low=BVHTree.FromPolygons(V,F); out={}
    for t in range(0,65,5):
        for h in(0,.01,.02,.03,.04,.05,.06,.07,.08,.10,.12,.14):
            hit=0
            for p in pods:
                M=Matrix.Translation((0,h,0))@turn("turret",t,"Y")@turn("salvo_"+p[-1],tilt,"X")
                if low.overlap(tree([p],M)[0]): hit=1; break
            if not hit: break
        out[t]=round(h*100) if not hit else ">14"
    print("X tilt",tilt,"arms up",a,"deg: turret must rise cm at each turret angle",out)
