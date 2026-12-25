"""Quick look: python look_view.py NAME OUT.png  -> the piece on the grey body, four views (workbench)"""
import math, os, sys, tempfile
sys.path[:0] = [os.path.dirname(os.path.abspath(__file__)), os.environ.get("WRACKLINE_FIGURE", "")]  # the approved player's drawing kit, see README.md
import bpy, kit, numpy as np
import look_shapes as LS
from mathutils import Vector, Matrix
G = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/models/stage-03/")
TMP = tempfile.mkdtemp()
name, out = sys.argv[1:3]
kit.reset(); F = LS.GameFig(G+"wracker.glb", G+"wracker.json"); J = LS.ALL[name](F) or {"helmet":"head"}
for p in list(kit.S.parts):
    if p.endswith(".L"):
        for o in list(kit.S.parts[p]["objs"]):
            m = o.data.copy(); m.transform(Matrix.Diagonal((-1,1,1,1))); m.flip_normals(); q = bpy.data.objects.new("m", m); bpy.context.scene.collection.objects.link(q)
j,b = LS.read_glb(G+"wracker.glb"); hide = {"helmet":["body_helmet"],"arms":["body_arms"],"legs":["body_legs"]}[name.split("_")[0]]
for m in j["meshes"]:
    if m["name"] in hide: continue
    for pr in m["primitives"]:
        P = LS.acc(j,b,pr["attributes"]["POSITION"]); P = np.stack([-P[:,0],P[:,2],P[:,1]],1); f = LS.acc(j,b,pr["indices"]).reshape(-1,3)
        me = bpy.data.meshes.new("b"); me.from_pydata(P.tolist(),[],f.tolist()); me.shade_smooth(); o = bpy.data.objects.new("b",me); bpy.context.scene.collection.objects.link(o)
        mt = bpy.data.materials.get("bodyg") or bpy.data.materials.new("bodyg"); mt.diffuse_color=(.09,.10,.11,1); me.materials.append(mt)
COL=dict(shell=(.75,.74,.70,1),darkshell=(.25,.27,.28,1),graphite=(.12,.12,.13,1),trim=(.03,.03,.03,1),visor=(.02,.03,.05,1),led_blue=(.2,.6,1,1),blue=(.15,.3,.5,1),anodized=(.05,.05,.05,1))
for m in bpy.data.materials:
    n=m.name.split(".")[0]
    if n in COL: m.diffuse_color=COL[n]; m.roughness=.4
sc=bpy.context.scene; sc.render.engine="BLENDER_WORKBENCH"; sh=sc.display.shading; sh.light="STUDIO"; sh.color_type="MATERIAL"; sh.show_cavity=True; sh.show_specular_highlight=True
sc.render.film_transparent=False; sc.world=bpy.data.worlds.new("w"); sc.world.color=(.4,.42,.42)
c=bpy.data.cameras.new("c"); cam=bpy.data.objects.new("c",c); sc.collection.objects.link(cam); sc.camera=cam; c.lens=85
cen,span={"helmet":((0,0,1.66),.40),"arms":((.42,0,1.26),.62),"legs":((0.02,0,.55),1.02)}[name.split("_")[0]]
ims=[]
from PIL import Image
for i,v in enumerate(((-.55,-1,.12),(1,-.12,.05),(.6,1,.25),(0.05,1,.12))):
    v=Vector(v).normalized(); d=span/(2*math.tan(c.angle/2)); cam.location=Vector(cen)+v*d; cam.rotation_euler=v.to_track_quat("Z","Y").to_euler()
    sc.render.resolution_x=sc.render.resolution_y=640; sc.render.filepath=f"{TMP}/{i}.png"; bpy.ops.render.render(write_still=True); ims.append(Image.open(sc.render.filepath).convert("RGB"))
w=Image.new("RGB",(2560,640)); [w.paste(im,(640*i,0)) for i,im in enumerate(ims)]; w.save(out)
print("tris",sum(len(o.data.polygons) for p in kit.S.parts.values() for o in p["objs"]), "objs", sum(len(p["objs"]) for p in kit.S.parts.values()))
