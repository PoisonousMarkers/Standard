# clay.py kind out open "ex,ey,ez" "ax,ay,az" lens [more views...]: flat colours only
import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import make, box as B, bpy
from mathutils import Vector
from PIL import Image
k,out=sys.argv[1:3]; make.build(k)
for m in bpy.data.materials:
    p=B.LIB.get(m.name)
    if not p: continue
    b=m.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value=(*[min(1,c*1.6) for c in B.kit.lin(p["col"])],1); b.inputs["Roughness"].default_value=p.get("rough",.5)
    b.inputs["Metallic"].default_value=.6 if p["kind"]=="bare" else 0
sc=bpy.context.scene
w=bpy.data.worlds.new("w"); sc.world=w; w.use_nodes=True; w.node_tree.nodes["Background"].inputs[0].default_value=(.75,.8,.85,1); w.node_tree.nodes["Background"].inputs[1].default_value=.7
l=bpy.data.lights.new("s","SUN"); l.energy=2.5; l.angle=.05; lo=bpy.data.objects.new("s",l); lo.rotation_euler=(.9,.25,-.5); sc.collection.objects.link(lo)
cam=bpy.data.cameras.new("c"); co=bpy.data.objects.new("c",cam); sc.collection.objects.link(co); sc.camera=co; cam.clip_start=.02
B.kit._cycles(12); sc.cycles.use_denoising=True; sc.cycles.max_bounces=3; sc.view_settings.view_transform="Standard"
sc.render.resolution_x,sc.render.resolution_y=800,640
pics=[]; a=sys.argv[3:]
for i in range(0,len(a),4):
    t=float(a[i]); e=Vector([float(q) for q in a[i+1].split(",")]); at=Vector([float(q) for q in a[i+2].split(",")]); now=B.poses(k,t)
    for n,p in B.S.parts.items():
        for o in p["objs"]:
            o.matrix_world=B.pose_of(n,now); o.hide_render=n.startswith("seal") and t>.15
    co.location=e; co.rotation_euler=(at-e).to_track_quat("-Z","Y").to_euler(); cam.lens=float(a[i+3])
    sc.render.filepath=f"/tmp/h/cabinets/_c_{k}{i}.png"; bpy.ops.render.render(write_still=True); pics.append(Image.open(sc.render.filepath).convert("RGB"))
c=min(2,len(pics)); s=Image.new("RGB",(800*c,640*((len(pics)+c-1)//c)))
for i,im in enumerate(pics): s.paste(im,(i%c*800,i//c*640))
s.save(out,quality=90)
