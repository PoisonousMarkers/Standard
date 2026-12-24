"""view.py KIND OUT t eye(3) at(3) lens [t eye at lens ...]: the baked glb with its parts moved, in grey daylight"""
import sys
sys.path.insert(0,'/home/user/standard/games/wrackline/tools/containers')
import box as B, bpy, math
from mathutils import Vector, Matrix
from PIL import Image
kind,out=sys.argv[1:3]; v=list(map(float,sys.argv[3:])); shots=[v[i:i+8] for i in range(0,len(v),8)]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=f'/tmp/cont/b/{kind}.glb')
obs=[o for o in bpy.data.objects if o.type=='MESH']
sc=bpy.context.scene
w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True
w.node_tree.nodes['Background'].inputs[0].default_value=(.75,.8,.86,1); w.node_tree.nodes['Background'].inputs[1].default_value=1.1
s=bpy.data.lights.new('s','SUN'); s.energy=2.2; s.angle=.3; so=bpy.data.objects.new('s',s); so.rotation_euler=(.75,.35,.3); sc.collection.objects.link(so)
bpy.ops.mesh.primitive_plane_add(size=30); fl=bpy.context.object
m=bpy.data.materials.new('f'); m.use_nodes=True; m.node_tree.nodes['Principled BSDF'].inputs[0].default_value=(.12,.12,.11,1); fl.data.materials.append(m)
cam=bpy.data.cameras.new('c'); co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co); sc.camera=co; cam.clip_start=.02
B.kit._cycles(12); sc.cycles.use_denoising=True; sc.cycles.max_bounces=3; sc.render.resolution_x,sc.render.resolution_y=1000,700
base={o:o.matrix_world.copy() for o in obs}
pics=[]
for i,(t,*r) in enumerate(shots):
    now=B.poses(kind,t); eye,at,lens=Vector(r[:3]),Vector(r[3:6]),r[6]
    for o in obs:
        n=o.name.split('.')[0]
        try: M=B.pose_of(n,now)
        except Exception as e: print('no pose',n,e); continue
        o.matrix_world=M@Matrix.Rotation(math.pi,4,'Z')@base[o]
        o.hide_render=n.startswith('seal') and t>.3
    co.location=eye; co.rotation_euler=(at-eye).to_track_quat('-Z','Y').to_euler(); cam.lens=lens
    sc.render.filepath=f'{out}.{i}.png'; bpy.ops.render.render(write_still=True); pics.append(Image.open(sc.render.filepath).convert('RGB'))
c=2 if len(pics)>1 else 1
S=Image.new('RGB',(1000*c,700*((len(pics)+c-1)//c)))
for i,p in enumerate(pics): S.paste(p,(i%c*1000,i//c*700))
S.save(out,quality=92)
