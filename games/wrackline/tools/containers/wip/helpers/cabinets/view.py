# view.py kind out "t ex,ey,ez ax,ay,az lens" ... : renders my baked glb, near the game's light
import sys; sys.path.insert(0,"/home/user/standard/games/wrackline/tools/containers")
import box as B, bpy, math
from mathutils import Vector, Matrix
from PIL import Image
k,out=sys.argv[1:3]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=f"/tmp/h/cabinets/b/{k}.glb")
sc=bpy.context.scene
obs=[o for o in sc.objects if o.type=="MESH"]; base={o:Matrix.Rotation(math.pi,4,"Z")@o.matrix_world for o in obs}
for o in obs: o.parent=None
def slab(at,s,c):
    bpy.ops.mesh.primitive_cube_add(size=1,location=at); o=bpy.context.object; o.scale=s; m=bpy.data.materials.new("w"); m.use_nodes=True; m.node_tree.nodes["Principled BSDF"].inputs[0].default_value=(*c,1); m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value=.9; o.data.materials.append(m)
d=B.KINDS[k]["size"][2]/2
slab((0,d+.051,2),(8,.1,6),(.30,.29,.27)); slab((0,0,-.05),(8,8,.1),(.2,.2,.19))
w=bpy.data.worlds.new("w"); sc.world=w; w.use_nodes=True; w.node_tree.nodes["Background"].inputs[0].default_value=(.75,.82,.9,1); w.node_tree.nodes["Background"].inputs[1].default_value=.75
l=bpy.data.lights.new("s","SUN"); l.energy=3.2; l.angle=.03; l.color=(1,.94,.85); lo=bpy.data.objects.new("s",l); lo.rotation_euler=(.95,0,-.55); sc.collection.objects.link(lo)
cam=bpy.data.cameras.new("c"); co=bpy.data.objects.new("c",cam); sc.collection.objects.link(co); sc.camera=co; cam.clip_start=.02
sc.render.engine="CYCLES"; sc.cycles.samples=14; sc.cycles.use_denoising=True; sc.cycles.max_bounces=3; sc.view_settings.view_transform="Standard"; sc.render.resolution_x,sc.render.resolution_y=900,700
P=[]
for q in sys.argv[3:]:
    t,e,a,lens=q.split(); t=float(t); e,a=(Vector([float(v) for v in u.split(",")]) for u in (e,a)); now=B.poses(k,t)
    for o in obs:
        n=o.name.split(".")[0]; o.matrix_world=B.pose_of(n,now)@base[o]; o.hide_render=n.startswith("seal") and t>.15
    co.location=e; co.rotation_euler=(a-e).to_track_quat("-Z","Y").to_euler(); cam.lens=float(lens)
    sc.render.filepath=f"/tmp/h/cabinets/_v_{k}.png"; bpy.ops.render.render(write_still=True); P.append(Image.open(sc.render.filepath).convert("RGB").copy())
c=2 if len(P)>1 else 1; s=Image.new("RGB",(900*c,700*((len(P)+c-1)//c)))
for i,im in enumerate(P): s.paste(im,(i%c*900,i//c*700))
s.save(out,quality=90)
