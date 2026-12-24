"""python look_show.py OUT.png helmet|arms|legs|all PART...: the finished files of assets/models/looks on the player, Cycles.
It hides all of the piece they replace; the game keeps its straps and the ankles."""
import os, sys, tempfile
import bpy
from mathutils import Vector
G = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/models/stage-03/")
TMP = tempfile.mkdtemp()
out, zone, *parts = sys.argv[1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=G+"wracker.glb")
hide={"body_helmet":"helmet","body_arms":"arms","body_legs":"legs"}
for o in list(bpy.data.objects):
    h=hide.get(o.name.split(".")[0])
    if h and any(p.startswith(h) for p in parts): bpy.data.objects.remove(o)
for p in parts: bpy.ops.import_scene.gltf(filepath=G+f"../looks/{p}.glb")
for o in bpy.data.objects:
    if o.type=="ARMATURE" or o.type=="EMPTY": o.hide_render=True
    if o.type=="MESH" and o.name.startswith("Ico"): o.hide_render=True
sc=bpy.context.scene; sc.render.engine="CYCLES"; sc.cycles.device="CPU"; sc.cycles.samples=20; sc.cycles.use_denoising=True; sc.cycles.max_bounces=3
w=bpy.data.worlds.new("w"); sc.world=w; w.use_nodes=True; w.node_tree.nodes["Background"].inputs[0].default_value=(.35,.38,.42,1); w.node_tree.nodes["Background"].inputs[1].default_value=.9
def sun(d,e,a):
    l=bpy.data.lights.new("s","SUN"); l.energy=e; l.angle=a; o=bpy.data.objects.new("s",l); sc.collection.objects.link(o); o.rotation_euler=Vector(d).to_track_quat("Z","Y").to_euler()
sun((-.6,-1,.9),3.2,.2); sun((1,.6,.5),1.6,.4)
c=bpy.data.cameras.new("c"); cam=bpy.data.objects.new("c",c); sc.collection.objects.link(cam); sc.camera=cam; c.lens=85
cen,span,W={"helmet":((0,0,1.66),.40,1),"arms":((.42,0,1.26),.62,1),"legs":((0.02,0,.55),1.02,1),"all":((0,0,.92),1.95,.6)}[zone]
from PIL import Image
ims=[]; H=640
for i,v in enumerate(((-.55,-1,.12),(1,-.12,.05),(.6,1,.25),(0.05,-1,0))):
    v=Vector(v).normalized(); c.sensor_fit="VERTICAL"; c.sensor_height=24; d=span/24*85; cam.location=Vector(cen)+v*d; cam.rotation_euler=v.to_track_quat("Z","Y").to_euler()
    sc.render.resolution_x=int(H*W); sc.render.resolution_y=H; sc.render.filepath=f"{TMP}/{i}.png"; bpy.ops.render.render(write_still=True); ims.append(Image.open(sc.render.filepath).convert("RGB"))
r=Image.new("RGB",(sum(i.width for i in ims),H)); x=0
for i in ims: r.paste(i,(x,0)); x+=i.width
r.save(out)
