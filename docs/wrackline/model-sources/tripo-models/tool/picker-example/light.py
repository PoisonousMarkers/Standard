import sys; sys.path[:0]=[__import__("os").path.dirname(__import__("os").path.abspath(__file__))]
import lowkit, kit, real as R, style_c_picker as P, bpy, collections
from lowkit import O
O.mat=dict(yoke=2.2,head_lamp=1.4,rubber=1.6,graphite=1.5,cell_glass=1.5); O.tol=.00074; O.tyre=40; O.hub=26; O.skip=()
# rounder where the player looks: the red tubes and the lamp
O.seg=lambda n,r,m,part: 12 if part=="emitter_L" and r<.0105 and m in("slot_red","polymer","alu") else 28 if part=="lamp" and r>.03 else n
# real heads where screws stand out: emitter sides, wheel hubs, tail plate
O.bolt=lambda part,p,n,r: (part=="emitter_L" and abs(r-.0045)<1e-5) or (part.startswith("wheel") and abs(r-.004)<1e-5) or (part=="body" and p.y>.34 and n.y>.9)
lowkit.install(P); R.begin(); P.picker(); bpy.context.view_layer.update(); T=0; K=dict(wheel=4,arm=4,emitter=2)
for n in ("body","arm_FL","wheel_FL","weak_battery","head","lamp","emitter_L"):
    p=R.S.parts[n]["objs"]
    for o in list(p):
        o["part"]=n
        if n=="lamp" and o.data.materials[0].name=="anodized": p.remove(o); bpy.data.objects.remove(o)
    b,g=lowkit.cull(p); g2=lowkit.cull2(p); a=sum(f.area for o in p for f in o.data.polygons); T+=K.get(n.split("_")[0],1)*sum(len(o.data.polygons)*(O.ncopy[o["rep"]] if o.get("rep") else 1) for o in p); print("X",n,len(p),b,"buried",g,"unseen",g2,"left",b-g-g2,"m2",round(a,3))
keep={o.name for o in bpy.data.objects if o.get("part")}
for o in list(bpy.data.objects):
    if o.name not in keep: bpy.data.objects.remove(o)
print("X total",T); bpy.context.scene["axle"]=str(O.axle); bpy.context.scene["ncopy"]=str(O.ncopy); bpy.ops.wm.save_as_mainfile(filepath=__import__("os").path.dirname(__import__("os").path.abspath(__file__))+"/lo.blend")
