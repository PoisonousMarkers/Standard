import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import make, box as B
make.build(sys.argv[1])
for pn in sys.argv[2:]:
    for o in B.S.parts[pn]["objs"]:
        v=o.data.vertices; lo=[min(q.co[i] for q in v) for i in range(3)]; hi=[max(q.co[i] for q in v) for i in range(3)]
        print(pn,o.data.materials[0].name,[f"{a:.3f}..{b:.3f}" for a,b in zip(lo,hi)])
