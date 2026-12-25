import bpy, sys, numpy as np
sys.path.insert(0,'/tmp/a/src')
import human
h=human.load()
for n in ("upperarm01.L","lowerarm01.L","wrist.L","finger3-1.L","finger3-3.L","upperleg01.L","lowerleg01.L","foot.L","neck01","head","spine01","spine02","spine03","spine04","spine05","clavicle.L","shoulder01.L","toe1-1.L"): print(n, h.parent[n], h.J[n].round(3), h.T[n].round(3))
bpy.ops.wm.read_factory_settings(use_empty=True)
for k,(g,dx) in enumerate((("body",0),("helper-tights",1.2),("helper-skirt",1.2))):
    me=bpy.data.meshes.new(g); me.from_pydata((h.v+[dx,0,0]).tolist(),[],h.groups[g]); 
    for p in me.polygons:p.use_smooth=True
    o=bpy.data.objects.new(g,me); bpy.context.scene.collection.objects.link(o)
s=bpy.context.scene
cam=bpy.data.cameras.new("c"); cam.lens=60; co=bpy.data.objects.new("c",cam); s.collection.objects.link(co)
from mathutils import Vector
co.location=(.6-1,-5.5,1.2); co.rotation_euler=(Vector((.6,0,.95))-co.location).to_track_quat("-Z","Y").to_euler(); s.camera=co
l=bpy.data.lights.new("s","SUN"); l.energy=3; lo=bpy.data.objects.new("s",l); lo.rotation_euler=(.9,0,-.7); s.collection.objects.link(lo)
w=bpy.data.worlds.new("w"); s.world=w; w.use_nodes=True; w.node_tree.nodes["Background"].inputs[0].default_value=(.4,.4,.4,1)
s.render.engine="CYCLES"; s.cycles.samples=12; s.render.resolution_x=900; s.render.resolution_y=800; s.render.filepath="/tmp/a/out/t1.png"; bpy.ops.render.render(write_still=True)
