"""view.py OUT "az,el,zoom,tx,ty,tz;..." [parts]: grey pictures of hi.blend (left) and lo.blend (right) in the current folder. Rasterised by numpy-free EEVEE is not available, so Cycles at few samples."""
import sys,bpy,math,numpy as np,os
from mathutils import Vector,Matrix
from PIL import Image
out,views=sys.argv[1],[tuple(map(float,v.split(","))) for v in sys.argv[2].split(";")]; parts=sys.argv[3].split(",") if len(sys.argv)>3 else None
files=[]
for w in ("hi","lo"):
    bpy.ops.wm.open_mainfile(filepath=os.getcwd()+f"/{w}.blend"); sc=bpy.context.scene
    for o in list(sc.objects):
        n=o.name[3:].split("_glow")[0].split("_tube")[0] if w=="hi" else o.get("part")
        if o.type!="MESH" or (parts and n not in parts): bpy.data.objects.remove(o)
    import ast
    NC=ast.literal_eval(sc.get("ncopy","{}")) if w=="lo" else {}; AX=ast.literal_eval(sc.get("axle","{}")) if w=="lo" else {}
    for o in list(sc.objects):
        r=o.get("rep")
        if r in NC and r!="tube" and (o["part"] in AX):
            c,a=map(Vector,AX[o["part"]])
            for k in range(1,NC[r]):
                m=o.copy(); sc.collection.objects.link(m); m.matrix_world=Matrix.Translation(c)@Matrix.Rotation(math.tau*k/NC[r],4,a)@Matrix.Translation(-c)
    for o in sc.objects:
        for p in o.data.polygons: p.use_smooth=p.use_smooth if w=="hi" else False
    m=bpy.data.materials.new("clay"); m.use_nodes=True; nt=m.node_tree; b=nt.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value=(.45,.45,.45,1); b.inputs["Roughness"].default_value=.5
    bpy.context.view_layer.material_override=m
    sc.render.engine="CYCLES"; sc.cycles.samples=10; sc.cycles.use_denoising=True; sc.cycles.max_bounces=2
    W=bpy.data.worlds.new("w"); sc.world=W; W.use_nodes=True; W.node_tree.nodes["Background"].inputs[0].default_value=(.6,.62,.65,1); W.node_tree.nodes["Background"].inputs[1].default_value=.8
    for i,(az,el,z,x,y,t) in enumerate(views):
        d=Vector((math.sin(math.radians(az))*math.cos(math.radians(el)),-math.cos(math.radians(az))*math.cos(math.radians(el)),math.sin(math.radians(el))))
        cam=bpy.data.cameras.new("c"); cam.type="ORTHO"; cam.ortho_scale=z; cam.clip_start=.01; cam.clip_end=100; o=bpy.data.objects.new("c",cam); sc.collection.objects.link(o); o.location=Vector((x,y,t))+d*12; o.rotation_euler=d.to_track_quat("Z","Y").to_euler(); sc.camera=o
        l=bpy.data.lights.new("s","SUN"); l.energy=2.5; l.angle=.1; s=bpy.data.objects.new("s",l); sc.collection.objects.link(s); s.rotation_euler=(d+Vector((-.5,.1,.8))).to_track_quat("Z","Y").to_euler()
        sc.render.resolution_x,sc.render.resolution_y=900,700; sc.render.filepath=f"/tmp/v_{w}_{i}.png"; bpy.ops.render.render(write_still=True); bpy.data.objects.remove(o); bpy.data.objects.remove(s); files.append((i,w,sc.render.filepath))
S=Image.new("RGB",(1800,700*len(views)))
for i,w,f in files: S.paste(Image.open(f).convert("RGB"),(900*(w=="lo"),700*i))
S.save(out,quality=88)
