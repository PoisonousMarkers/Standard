# front.py kind out [seed shift]: the colours alone, straight from the front and from the sides, as a check before a bake
import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import make, box as B, bpy, math, cabinets
from mathutils import Vector, Matrix
from PIL import Image
k,out=sys.argv[1:3]; sh=[int(q) for q in sys.argv[3:]] or [None]; pics=[]
b0=B.begin
for d in sh:
    if d is not None: B.begin=lambda s=1,d=d: b0(s+d)
    make.build(k)
    for p in B.S.parts.values():
        for o in p["objs"]: B.dress_mesh(o)
    for m in bpy.data.materials:
        if m.name in B.LIB:
            B.surface(m); nt=m.node_tree; b=next((n for n in nt.nodes if n.type=="BSDF_PRINCIPLED"),None); u=next(n for n in nt.nodes if n.type=="OUTPUT_MATERIAL")
            e=nt.nodes.new("ShaderNodeEmission"); s=b.inputs["Base Color"]
            if s.links: nt.links.new(s.links[0].from_socket,e.inputs[0])
            else: e.inputs[0].default_value=tuple(s.default_value)
            nt.links.new(e.outputs[0],u.inputs[0])
    for m in B.D.materials: pass
    sc=bpy.context.scene; B.kit._cycles(6); sc.cycles.use_denoising=False; sc.cycles.max_bounces=0; sc.view_settings.view_transform="Standard"
    kk=B.KINDS[k]; w,h,_=kk["size"]; f=kk.get("mount",0)
    cam=bpy.data.cameras.new("c"); cam.type="ORTHO"; cam.ortho_scale=h*1.05; co=bpy.data.objects.new("c",cam); sc.collection.objects.link(co); sc.camera=co
    H=1000; sc.render.resolution_y=H
    for way,wide in (((0,-1,0),w),((1,0,0),kk["size"][2])):
        sc.render.resolution_x=int(H*wide/h*1.15); v=Vector(way); co.location=v*3+Vector((0,0,f+h/2)); co.rotation_euler=(-v).to_track_quat("-Z","Y").to_euler()
        sc.render.filepath=f"/tmp/h/cabinets/_f.png"; bpy.ops.render.render(write_still=True); pics.append(Image.open(sc.render.filepath).convert("RGB").copy())
W=sum(p.width for p in pics); s=Image.new("RGB",(W,1000)); x=0
for p in pics: s.paste(p,(x,0)); x+=p.width
s.point(lambda v:min(255,int(v*1.25))).save(out,quality=90)
