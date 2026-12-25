"""close.py MODEL.glb OUT.jpg "az,el,dist,tx,ty,tz,lens;..." [cols] [w] [h] [samples]: pictures of the finished file in the plain light of the approved pictures. Blender space, front -Y."""
import sys,os,math; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); sys.dont_write_bytecode=True
import bpy,kit,real as R
from mathutils import Vector,Matrix
from PIL import Image
m,out,vs=sys.argv[1:4]; cols,w,h,sm=[int(x) for x in (sys.argv[4:]+["2","900","700","24"][len(sys.argv)-4:])]
R.begin(); sc=bpy.context.scene
bpy.ops.import_scene.gltf(filepath=os.path.abspath(m))
for o in list(sc.objects):
    if o.type=="ARMATURE":
        for b in o.pose.bones:
            if b.custom_shape: s=b.custom_shape; b.custom_shape=None; s.hide_render=True
        o.matrix_world=Matrix.Rotation(math.pi,4,"Z")@o.matrix_world
for o in sc.objects:
    if o.type=="MESH" and o.parent is None and not o.hide_render: o.matrix_world=Matrix.Rotation(math.pi,4,"Z")@o.matrix_world
bpy.context.view_layer.update()
for it in os.environ.get("POSE","").split(","):   # joint:X|Y:degrees (game axes) or joint:up|back:metres; parents first
    if not it: continue
    j,k,v=it.split(":"); v=float(v); b=[o for o in sc.objects if o.type=="ARMATURE"][0].pose.bones[j]; p=b.matrix.translation.copy()
    b.matrix=(Matrix.Translation(p)@Matrix.Rotation(math.radians(v),4,"X" if k=="X" else "Z")@Matrix.Translation(-p) if k in "XY" else Matrix.Translation((0,0,v) if k=="up" else (0,-v,0)))@b.matrix; bpy.context.view_layer.update()
R._stage(1.0,Vector((0,0,0)),False)
for o in sc.objects:
    if o.name in("ground","stones"): o.hide_render=True
sun=bpy.data.objects["sun"]; sun.data.energy,sun.data.angle,sun.data.color=2.2,math.radians(25),(1,.97,.93); sc.cycles.samples=sm; F=[]
hide=os.environ.get("HIDE","").split(",")
for o in sc.objects:
    if o.type=="MESH" and any(x and o.name.startswith(x) for x in hide): o.hide_render=True
for i,v in enumerate(vs.split(";")):
    az,el,di,x,y,z,le=map(float,v.split(",")); a,e=math.radians(az),math.radians(el); d=Vector((math.sin(a)*math.cos(e),-math.cos(a)*math.cos(e),math.sin(e)))
    c=bpy.data.cameras.new("c"); c.lens=le; c.clip_start=.005; o=bpy.data.objects.new("c",c); sc.collection.objects.link(o); o.location=Vector((x,y,z))+d*di; o.rotation_euler=d.to_track_quat("Z","Y").to_euler(); sc.camera=o
    q=Matrix.Rotation(math.radians(35),4,"Z")@-d; sun.rotation_euler=Vector((q.x,q.y,q.z-.6)).to_track_quat("-Z","Y").to_euler()
    sc.render.resolution_x,sc.render.resolution_y=w,h; sc.render.image_settings.file_format="PNG"; sc.render.filepath=f"/tmp/c_{os.getpid()}_{i}.png"; bpy.ops.render.render(write_still=True); F.append(sc.render.filepath)
S=Image.new("RGB",(w*cols,h*-(-len(F)//cols)))
for i,f in enumerate(F): S.paste(Image.open(f).convert("RGB"),(i%cols*w,i//cols*h)); os.remove(f)
S.save(out,quality=90)
