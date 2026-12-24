# scan.py kind mat z0 z1 half s,s,s... : the kit's pale scratches on the front for several seeds (S.seed added)
import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import make, box as B, bpy
from PIL import Image, ImageDraw
k,mat,z0,z1,half=sys.argv[1],sys.argv[2],*[float(q) for q in sys.argv[3:6]]
P=[]
import cabinets
for s in sys.argv[6].split(","):
    base=sum(map(ord,k))%97
    B.begin(base); B.S.seed+=int(s); getattr(cabinets,k)()
    for q in list(bpy.data.objects): q.hide_render=True
    bpy.ops.mesh.primitive_plane_add(size=1); o=bpy.context.object
    d=float(sys.argv[7])
    me=o.data; 
    for v,(x,z) in zip(me.vertices,((-half,z0),(half,z0),(-half,z1),(half,z1))): v.co=(x,d,z)
    m=B.kit.mat(mat); me.materials.append(m)
    a=me.attributes.new("rest","FLOAT_VECTOR","POINT")
    for i,v in enumerate(me.vertices): a.data[i].vector=v.co
    B.surface(m); nt=m.node_tree; b=next(n for n in nt.nodes if n.type=="BSDF_PRINCIPLED"); out=next(n for n in nt.nodes if n.type=="OUTPUT_MATERIAL"); e=nt.nodes.new("ShaderNodeEmission"); nt.links.new(b.inputs["Base Color"].links[0].from_socket,e.inputs[0]); nt.links.new(e.outputs[0],out.inputs[0])
    sc=bpy.context.scene; o.hide_render=False; c=bpy.data.cameras.new("c"); co=bpy.data.objects.new("c",c); sc.collection.objects.link(co); sc.camera=co; c.type="ORTHO"; c.ortho_scale=max(2*half,z1-z0); co.location=(0,-3,(z0+z1)/2); co.rotation_euler=(1.5708,0,0)
    B.kit._cycles(1); sc.view_settings.view_transform="Standard"; sc.render.resolution_x=int(360*2*half/c.ortho_scale); sc.render.resolution_y=int(360*(z1-z0)/c.ortho_scale)
    sc.render.filepath="/tmp/h/cabinets/_scan.png"; bpy.ops.render.render(write_still=True); im=Image.open(sc.render.filepath).convert("RGB").point(lambda v:min(255,int(v*1.6))); ImageDraw.Draw(im).text((5,5),s,fill=(255,255,0)); P.append(im.copy())
n=6; w,h=P[0].size; S=Image.new("RGB",(w*n,h*((len(P)+n-1)//n)))
for i,im in enumerate(P): S.paste(im,(i%n*w,i//n*h))
S.save(f"/tmp/h/cabinets/scan_{k}.png")
