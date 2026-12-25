import bpy, math
from mathutils import Vector
def setup(samples=12, world=.55, sun=3.0, sundir=(-.45,.5,-.75), bg=(.42,.43,.44)):
    sc=bpy.context.scene; sc.render.engine="CYCLES"; sc.cycles.device="CPU"; sc.cycles.samples=samples; sc.cycles.use_denoising=True; sc.cycles.max_bounces=4
    sc.render.threads_mode="AUTO"; sc.view_settings.view_transform="AgX" if "AgX" in [i.identifier for i in sc.view_settings.bl_rna.properties["view_transform"].enum_items] else "Standard"
    try: sc.view_settings.look="AgX - Medium High Contrast"
    except Exception: pass
    w=bpy.data.worlds.new("shotw"); sc.world=w; w.use_nodes=True; b=next(n for n in w.node_tree.nodes if n.type=="BACKGROUND"); b.inputs[0].default_value=(*bg,1); b.inputs[1].default_value=world*2
    for o in [o for o in sc.objects if o.type=="LIGHT"]: bpy.data.objects.remove(o)
    for n,d,e,a in (("key",sundir,sun,4),("fill",(.6,-.4,-.3),.8,40)):
        l=bpy.data.lights.new(n,"SUN"); l.energy=e; l.angle=math.radians(a); o=bpy.data.objects.new(n,l); sc.collection.objects.link(o); o.rotation_euler=Vector(d).to_track_quat("-Z","Y").to_euler()
def shot(path, loc, at, lens=50, size=(1000,750), ortho=None, up="Y"):
    sc=bpy.context.scene; c=bpy.data.cameras.new("c"); o=bpy.data.objects.new("c",c); sc.collection.objects.link(o)
    c.lens=lens; c.clip_start=.01
    if ortho: c.type="ORTHO"; c.ortho_scale=ortho
    o.location=loc; o.rotation_euler=(Vector(loc)-Vector(at)).to_track_quat("Z",up).to_euler()
    sc.camera=o; sc.render.resolution_x,sc.render.resolution_y=size; sc.render.resolution_percentage=100; sc.render.filepath=path; sc.render.image_settings.file_format="JPEG"; sc.render.image_settings.quality=88
    bpy.ops.render.render(write_still=True); bpy.data.objects.remove(o)
def clay():
    m=bpy.data.materials.new("clay"); m.use_nodes=True; b=next(n for n in m.node_tree.nodes if n.type=="BSDF_PRINCIPLED"); b.inputs["Base Color"].default_value=(.5,.5,.5,1); b.inputs["Roughness"].default_value=.45
    bpy.context.view_layer.material_override=m
def unclay(): bpy.context.view_layer.material_override=None
def show(names):
    for o in bpy.context.scene.objects:
        if o.type=="MESH": o.hide_render=not (o.name in names)
def sheet(files,out,cols=2):
    from PIL import Image
    I=[Image.open(f) for f in files]; w,h=I[0].size; S=Image.new("RGB",(w*cols,h*((len(I)+cols-1)//cols)))
    for i,x in enumerate(I): S.paste(x,(i%cols*w,i//cols*h))
    S.save(out,quality=88)
