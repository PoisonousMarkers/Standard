import bpy,sys,math
from mathutils import Vector
glb,out=sys.argv[1:3]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=glb)
sc=bpy.context.scene;sc.render.engine='CYCLES';sc.cycles.samples=20;sc.cycles.use_denoising=True;sc.render.threads_mode='FIXED';sc.render.threads=2
sc.view_settings.view_transform='AgX'
w=bpy.data.worlds.new('w');sc.world=w;w.use_nodes=True
nt=w.node_tree;g=nt.nodes.new('ShaderNodeTexGradient');c=nt.nodes.new('ShaderNodeTexCoord');m=nt.nodes.new('ShaderNodeMapping');m.inputs['Rotation'].default_value=(0,math.pi/2,0)
r=nt.nodes.new('ShaderNodeValToRGB');r.color_ramp.elements[0].position=.35;r.color_ramp.elements[0].color=(.9,.95,1,1);r.color_ramp.elements[1].position=.6;r.color_ramp.elements[1].color=(.12,.12,.11,1)
b=nt.nodes['Background'] if 'Background' in nt.nodes else nt.nodes.new('ShaderNodeBackground')
nt.links.new(c.outputs['Generated'],m.inputs[0]);nt.links.new(m.outputs[0],g.inputs[0]);nt.links.new(g.outputs[0],r.inputs[0]);nt.links.new(r.outputs[0],b.inputs[0]);b.inputs[1].default_value=.9
s=bpy.data.lights.new('s','SUN');s.energy=2.2;s.angle=.05;o=bpy.data.objects.new('s',s);o.rotation_euler=(-.75,.1,.5);sc.collection.objects.link(o)
bpy.ops.mesh.primitive_plane_add(size=12);bpy.context.object.data.materials.append(bpy.data.materials.new('f'))
cd=bpy.data.cameras.new('c');co=bpy.data.objects.new('c',cd);sc.collection.objects.link(co);sc.camera=co;sc.render.resolution_x,sc.render.resolution_y=1100,800
print([o.name for o in bpy.data.objects])
for i,a in enumerate(sys.argv[3:]):
    e,t,l,op=a.split('/');co.location=Vector(map(float,e.split(',')));t=Vector(map(float,t.split(',')))
    co.rotation_euler=(t-co.location).to_track_quat('-Z','Y').to_euler();cd.lens=float(l)
    for o in bpy.data.objects:
        if o.name.startswith('drawer'): o.location=(0,float(op),0)
        if o.name.startswith('seal'): o.hide_render=float(op)>0
    sc.render.filepath=f'{out}_{i}.png';bpy.ops.render.render(write_still=True)
