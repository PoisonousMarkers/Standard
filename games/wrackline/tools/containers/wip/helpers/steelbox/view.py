"""view.py glb kind out t shot[,shot..]: the baked model with its parts turned as at time t of the opening. Small Cycles picture, 2 threads."""
import sys,re,json,math,bpy
from mathutils import Vector as V, Matrix, Euler
glb,kind,out,ts,shots=sys.argv[1:6]
J=json.loads(re.sub(r'^\s*//.*$','',open('/home/user/standard/games/wrackline/assets/data/containers.json').read(),flags=re.M))[kind]["opening"]["parts"]
g=lambda p:V((-p[0],p[2],p[1]))
SH=dict(corner=((1.75,-2.2,1.55),(.15,0,.5),38),front=((0,-2.7,1.6),(0,0,.5),40),left=((-1.75,-2.2,1.55),(-.15,0,.5),38),
 lock=((.12,-1.45,.95),(.10,-.6,.62),44),bar=((.62,-1.05,.45),(.30,-.6,.25),38),top=((.62,-1.05,1.45),(.30,-.6,1.08),38),above=((.3,-.75,1.9),(.2,-.6,1.0),40),
 latch=((.62,-.95,.85),(.34,-.31,.55),34),stay=((-.15,-.55,1.05),(-.57,.12,.66),40),end=((1.35,-.7,.7),(.62,0,.36),34),lid=((.4,-.85,1.35),(.1,0,.72),45),foot=((.95,-1.35,.35),(.6,-.5,.12),40),hold=((0,-1.5,1.05),(0,0,.45),50))
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=glb)
sc=bpy.context.scene
nodes={o.name:o for o in sc.objects}
print([ (o.name,o.type,o.parent and o.parent.name) for o in sc.objects])
base={n:Matrix.Rotation(math.pi,4,'Z')@o.matrix_world for n,o in nodes.items()}
sun=bpy.data.lights.new("s","SUN");sun.energy=3.2;sun.angle=.02;so=bpy.data.objects.new("s",sun);so.rotation_euler=Euler((math.radians(48),0,math.radians(-38)));sc.collection.objects.link(so)
w=bpy.data.worlds.new("w");w.use_nodes=True;w.node_tree.nodes["Background"].inputs[0].default_value=(.62,.66,.72,1);w.node_tree.nodes["Background"].inputs[1].default_value=.75;sc.world=w
bpy.ops.mesh.primitive_plane_add(size=12);m=bpy.data.materials.new("f");m.use_nodes=True;m.node_tree.nodes["Principled BSDF"].inputs[0].default_value=(.13,.13,.12,1);bpy.context.object.data.materials.append(m)
sc.render.engine="CYCLES";c=sc.cycles;c.samples=14;c.use_denoising=True;c.max_bounces=3
sc.render.threads_mode="FIXED";sc.render.threads=2
sc.render.resolution_x,sc.render.resolution_y=900,640
sc.view_settings.view_transform='Standard';sc.view_settings.exposure=.45
cam=bpy.data.cameras.new("c");co=bpy.data.objects.new("c",cam);sc.collection.objects.link(co);sc.camera=co
ims=[]
for t in map(float,ts.split(",")):
    done=[]
    for n,o in nodes.items(): o.matrix_world=base[n]
    for p in J:
        a,b=p["when"];k=min(1,max(0,(t-a)/(b-a)));k=k*k*(3-2*k)
        h=g(p["hinge"]);ax=p["axis"];ax=V((-ax[0],ax[2],ax[1]))
        M=Matrix.Translation(h)@Matrix.Rotation(math.radians(p["degrees"])*k,4,ax)@Matrix.Translation(-h)
        if "on" in p: M=done[p["on"]]@M
        done.append(M)
        for n in nodes:
            if n.endswith(p["node"]): nodes[n].matrix_world=M@base[n]
    bpy.context.view_layer.update()
    for s in shots.split(","):
        at,to,f=SH[s];co.location=at;co.rotation_euler=(V(to)-V(at)).to_track_quat("-Z","Y").to_euler();cam.lens_unit="FOV";cam.angle=math.radians(f)
        fn=f"/tmp/h/steelbox/_v{len(ims)}_{kind}.png";sc.render.filepath=fn;bpy.ops.render.render(write_still=True);ims.append(fn)
from PIL import Image
n=len(ims);cols=2 if n>1 else 1;S=Image.new("RGB",(900*cols,640*-(-n//cols)))
for i,f in enumerate(ims): S.paste(Image.open(f).convert("RGB"),(i%cols*900,i//cols*640))
S.save(out,quality=90)
