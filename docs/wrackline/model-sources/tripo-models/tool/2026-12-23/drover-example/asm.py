import bpy, math
from mathutils import Matrix, Vector
D=bpy.data
MX=Matrix.Diagonal((-1,1,1,1)); MY=Matrix.Diagonal((1,-1,1,1))
LEGS={"FL":Matrix.Identity(4),"FR":MX,"RL":MY,"RR":MX@MY}
PIV=dict(gun=(0,-.10,1.168),louvre=(0,.6725,.9575),turret=(0,.02,1.06),hub=(.6,-.67,.25))
def rot(p,a,ax): p=Vector(p); return Matrix.Translation(p)@Matrix.Rotation(math.radians(a),4,ax)@Matrix.Translation(-p)
def assemble(src=lambda n:D.objects.get(n), gun=0, louvre=0, turret=0, off=(), pre="A_", tag="", spread=0):
    """Puts the pieces together at given angles. gun up +, louvre open +, turret left +. off: names left out."""
    out=[]
    def add(n,ob,m):
        if ob is None or n in off: return
        for q in [ob]+[d for d in D.objects if d.get("kind")=="dh" and d.get("piece_of")==ob.name]:
            o=q.copy(); o["kind"]="copy"; o.name=pre+n+tag; bpy.context.scene.collection.objects.link(o); o.matrix_world=m; o.hide_render=False; out.append(o)
    I=Matrix.Identity(4); TU=rot(PIV["turret"],turret,"Z")
    for n in ("hull_nose","hull_flank","body_hull","body_frame","weak_vent_glow","weak_vent_dark","plate_hull_F","plate_hull_L"): add(n,src(n),I)
    add("plate_hull_R",src("plate_hull_L"),MX)
    add("plate_hull_B",src("plate_hull_B"),rot(PIV["louvre"],louvre,"X"))
    for n in ("turret_ring","turret_flank","body_turret","plate_turret_L","part_mast","eye_lamp"): add(n,src(n),TU)
    add("plate_turret_R",src("plate_turret_L"),TU@MX)
    add("part_gun",src("part_gun"),TU@rot(PIV["gun"],-gun,"X"))
    for k,m in LEGS.items():
        for n in ("body_arm","body_shin","body_steer","part_wheel"): add(n+"_"+k,src(n),m)
    bpy.context.view_layer.update(); return out
