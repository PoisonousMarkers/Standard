"""look.py OUT.png W H SAMPLES  folder:gear,gear:turn:centreY:span:centreX ...   renders each view and lays them side by side."""
import bpy,sys,math,os,numpy as np
from mathutils import Vector as V
out,W,H,S=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]),int(sys.argv[4]);jobs=[a.split(':') for a in sys.argv[5:]]
def studio():
    bpy.ops.wm.read_factory_settings(use_empty=True);sc=bpy.context.scene;sc.render.engine='CYCLES';c=sc.cycles
    c.samples=S;c.use_denoising=True;c.use_adaptive_sampling=True;c.adaptive_threshold=.03;c.max_bounces,c.diffuse_bounces,c.glossy_bounces=5,2,3
    sc.view_settings.view_transform,sc.view_settings.look='AgX','AgX - Medium High Contrast';sc.view_settings.exposure=-.25
    sc.render.resolution_x,sc.render.resolution_y=W,H
    w=bpy.data.worlds.new('w');sc.world=w;w.use_nodes=True;nt=w.node_tree;N,L=nt.nodes.new,nt.links.new;b=nt.nodes['Background']
    tc,sep,rp=N('ShaderNodeTexCoord'),N('ShaderNodeSeparateXYZ'),N('ShaderNodeValToRGB');L(tc.outputs['Generated'],sep.inputs[0]);L(sep.outputs[2],rp.inputs[0]);e=rp.color_ramp.elements
    e[0].position,e[0].color=.0,(.16,.155,.15,1);e[1].position,e[1].color=.9,(.60,.65,.72,1);L(rp.outputs[0],b.inputs[0]);b.inputs[1].default_value=.75
    cam=N('ShaderNodeBackground');cam.inputs[0].default_value=(.36,.375,.38,1);lp,ms=N('ShaderNodeLightPath'),N('ShaderNodeMixShader')
    L(lp.outputs['Is Camera Ray'],ms.inputs[0]);L(b.outputs[0],ms.inputs[1]);L(cam.outputs[0],ms.inputs[2]);L(ms.outputs[0],nt.nodes['World Output'].inputs[0])
    me=bpy.data.meshes.new('f');me.from_pydata([(-30,-30,0),(30,-30,0),(30,30,0),(-30,30,0)],[],[(0,1,2,3)]);fl=bpy.data.objects.new('floor',me);sc.collection.objects.link(fl);fl.is_shadow_catcher=True
    rig=bpy.data.objects.new('rig',None);sc.collection.objects.link(rig)
    for n,p,z,en,cl in(('key',(-2.2,-3.0,3.0),1.3,210,(1,.96,.90)),('fill',(3.0,-2.2,1.6),2.4,60,(.86,.93,1)),('rimL',(-2.4,2.6,2.6),1.2,150,(.90,.95,1)),('rimR',(2.6,2.4,2.2),1.2,120,(.95,.97,1))):
        l=bpy.data.lights.new(n,'AREA');l.shape,l.size,l.energy,l.color='DISK',z,en,cl;o=bpy.data.objects.new(n,l);o.location=p;o.rotation_euler=(V((0,0,1))-V(p)).to_track_quat('-Z','Y').to_euler();o.parent=rig;sc.collection.objects.link(o)
    return sc,rig
last=None;pics=[]
for i,(what,turn,cy,span,*cx) in enumerate(jobs):
    folder,*gear=what.split('+')
    if what!=last:
        sc,rig=studio();bpy.ops.import_scene.gltf(filepath=folder+'/wracker.glb')
        if os.environ.get('POSE'):
            a=next(o for o in bpy.data.objects if o.type=='ARMATURE')
            for s in 'LR':
                for bn,deg in(('arm_'+s,24),('fore_'+s,8)):
                    pb=a.pose.bones.get(bn)
                    if pb:
                        from mathutils import Matrix,Quaternion
                        m=(a.matrix_world@pb.matrix);q=Matrix.Rotation(math.radians(deg*(1 if s=='R' else -1)),4,'Y');h=m.translation.copy();pb.matrix=a.matrix_world.inverted()@Matrix.Translation(h)@q@Matrix.Translation(-h)@m;bpy.context.view_layer.update()
        for g in gear:
            bpy.ops.import_scene.gltf(filepath=f'{folder}/{g}.glb')
            if g.startswith('vest'): [setattr(o,'hide_render',True) for o in bpy.data.objects if o.name.startswith('body_harness')]
            if g=='quiet_boots': [setattr(o,'hide_render',True) for o in bpy.data.objects if o.name.startswith('body_boots')]
        for o in bpy.data.objects:
            if o.type=='MESH' and o.name.startswith('Icosphere'): o.hide_render=True
        last=what
    a=math.radians(float(turn));rig.rotation_euler=(0,0,a);rise=float(cx[1]) if len(cx)>1 else .06;d=V((math.sin(a),-math.cos(a),rise)).normalized();c=bpy.data.cameras.new('c');c.lens=85;c.sensor_fit='VERTICAL';c.sensor_height=36
    o=bpy.data.objects.new('c',c);sc.collection.objects.link(o);side=float(cx[0]) if cx else 0;o.location=V((math.cos(a)*side,math.sin(a)*side,float(cy)))+d*float(span)*85/36;o.rotation_euler=d.to_track_quat('Z','Y').to_euler();sc.camera=o
    p=f'{out}.{i}.png';sc.render.filepath=p;bpy.ops.render.render(write_still=True);pics.append(p)
from PIL import Image
im=[Image.open(p).convert('RGB') for p in pics];n=int(os.environ.get('COLS',len(im)));rows=-(-len(im)//n);S_=Image.new('RGB',(W*n,H*rows))
for i,x in enumerate(im): S_.paste(x,(i%n*W,i//n*H))
S_.save(out,quality=93)
for p in pics: os.remove(p)
