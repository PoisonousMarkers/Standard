"""python3 roof.py bulwark.glb: at which turret angles the open roof louvre is in the way"""
import sys; sys.argv=["x",sys.argv[1],"bulwark"]; exec(open(__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/checklib.py").read())
top=[x for x in have if x.startswith(("body_turret","body_launcher","plate_turret","part_gun","part_mast","part_sight"))]
for a in(0,-40,-80):
    L=tree(["plate_louvre_roof"],turn("louvre_roof",a,"X"))[0]; print("X roof louvre",a,"touched at turret angles",[(t,[x for x in top if tree([x],turn("turret",t,"Y"))[0].overlap(L)]) for t in range(0,360,15) if any(tree([x],turn("turret",t,"Y"))[0].overlap(L) for x in top)])
