import bpy, math, numpy as np, os
from mathutils import Vector, Matrix
from PIL import Image
def setup(samples=12,world=.75,sun=2.2,sdir=(-.35,.5,-.8),bg=(.5,.52,.55),expo=0.0,look="Standard"):
    sc=bpy.context.scene; sc.render.engine="CYCLES"; sc.cycles.device="CPU"; sc.cycles.samples=samples
    sc.cycles.use_denoising=True; sc.cycles.max_bounces=5
    sc.view_settings.view_transform=look; sc.view_settings.exposure=expo
    w=bpy.data.worlds.new("vis"); sc.world=w; w.use_nodes=True
    b=next(n for n in w.node_tree.nodes if n.type=="BACKGROUND"); b.inputs[0].default_value=(*bg,1); b.inputs[1].default_value=world
    if "vsun" in bpy.data.objects: bpy.data.objects.remove(bpy.data.objects["vsun"])
    l=bpy.data.lights.new("vsun","SUN"); l.energy=sun; l.angle=.05; o=bpy.data.objects.new("vsun",l); sc.collection.objects.link(o)
    o.rotation_euler=Vector(sdir).to_track_quat("-Z","Y").to_euler()
def shot(objs,direction,size=(800,600),at=None,width=None,lens=80,extra_hidden=()):
    """camera looks from `direction` at `at` (or centre) with `width` metres in view"""
    sc=bpy.context.scene
    for o in sc.objects:
        if o.type=="MESH": o.hide_render=o not in objs
    P=np.concatenate([np.array([o.matrix_world@v.co for v in o.data.vertices]) for o in objs]) if at is None or width is None else None
    d=Vector(direction).normalized(); q=d.to_track_quat("Z","Y")
    c=Vector(at) if at is not None else Vector((P.min(0)+P.max(0))/2)
    if width is None:
        p=(P-np.array(c))@np.array(q.to_matrix()); width=max(np.abs(p[:,0]).max()*2,np.abs(p[:,1]).max()*2*size[0]/size[1])*1.12
    cd=bpy.data.cameras.new("c"); cd.lens=lens; cd.clip_start=.005; co=bpy.data.objects.new("c",cd); sc.collection.objects.link(co)
    co.rotation_euler=q.to_euler(); co.location=c+d*(width*lens/36*max(1,size[1]/size[0]) if size[0]>=size[1] else width*lens/36*size[1]/size[0]); sc.camera=co
    sc.render.resolution_x,sc.render.resolution_y=size; sc.render.resolution_percentage=100
    f=f"/tmp/vis_{os.getpid()}.png"; sc.render.filepath=f; sc.render.image_settings.file_format="PNG"; sc.render.image_settings.color_mode="RGB"
    bpy.ops.render.render(write_still=True); im=Image.open(f).convert("RGB").copy(); bpy.data.objects.remove(co); return im
def sheet(ims,cols,path,q=90):
    w,h=ims[0].size; S=Image.new("RGB",(w*cols,h*((len(ims)+cols-1)//cols)))
    for i,m in enumerate(ims): S.paste(m,(i%cols*w,i//cols*h))
    S.save(path,quality=q)
