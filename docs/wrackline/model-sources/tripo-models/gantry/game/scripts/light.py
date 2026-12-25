import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__)),__import__("os").path.dirname(__import__("os").path.abspath(__file__))]
import lowkit, kit, real as R, style_c_gantry as G, bpy, collections, math, numpy as np
from lowkit import O
O.k=8; O.tol=.006; O.ptol=.016; O.tiny=.10; O.bevel_from=.028; O.vent_from=.5; O.pocket_from=.3; O.tyre=40; O.hub=21; O.maxseg=40; O.mat=dict(rubber=1.5); O.fins=2.6
def smooth_drum(p,part):
    """The fine ribs of the hip and knee drums are painted: the light drum runs halfway between rib top and rib floor, so the paint finds both."""
    if not part.startswith(("strut","leg")) or len(p)<40: return p
    r=max(a for a,_ in p); f=(len(p)-14)//4; return p[:5]+[(r*.945,p[5][1]),(r*.945,p[4+4*f][1])]+p[5+4*f:]
O.profile=smooth_drum
O.seg=lambda n,r,m,part: (12 if part=="core" and r<.2 else 30 if part=="eye" and r>.2 else 10 if m=="chrome" else n)
O.cut_from=dict(turret=.03)                                                   # real panel gaps in the armour round the turret
lowkit.install(G); import design
lowkit.MODS.append(design); R.begin(); design.build(); bpy.context.view_layer.update()
for o in list(kit.S.parts["wheel_drop"]["objs"]): bpy.data.objects.remove(o)
# eight pods round the head are the same: keep the front one
H=kit.S.parts["head"]["objs"]
for o in list(H):
    c=np.mean([v.co for v in o.data.vertices],axis=0); r=math.hypot(c[0],c[1])
    if r>.95:
        a=(math.degrees(math.atan2(c[1],c[0]))+90+11.2)%360
        if a<45: o["rep"]="pod"
        else: H.remove(o); bpy.data.objects.remove(o)
O.ncopy["pod"]=8; O.axle["head"]=((0,0,0),(0,0,1))
K=dict(body=2,strut1=3,leg1=3,foot1=4,wheel1=8); T=0
for n,p in kit.S.parts.items():
    p=p["objs"]
    if n=="wheel_drop" or not p: continue
    for o in p: o["part"]=n
    b,g=lowkit.cull(p,.0015); g2=lowkit.cull2(p) if "fast" not in sys.argv else 0
    t=sum(len(o.data.polygons)*(O.ncopy[o["rep"]] if o.get("rep") else 1) for o in p); a=sum(f.area for o in p for f in o.data.polygons); T+=t*K.get(n,1)
    m=collections.Counter()
    for o in p: m[o.data.materials[0].name]+=len(o.data.polygons)
    print("X",n,len(p),b,"buried",g,"unseen",g2,"in file",t*K.get(n,1),"m2",round(a,1),dict(m.most_common(7)))
keep={o.name for o in bpy.data.objects if o.get("part")}
for o in list(bpy.data.objects):
    if o.name not in keep: bpy.data.objects.remove(o)
print("X total",T); bpy.context.scene["axle"]=str(O.axle); bpy.context.scene["ncopy"]=str(O.ncopy); bpy.ops.wm.save_as_mainfile(filepath=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/lo.blend")
