import sys,os,math
os.environ["STYLES_SRC"]="/root/work/src"; sys.path.insert(0,"/root/work/hal"); sys.path.insert(0,"/root/work/src")
import shape as H, real as R, bpy, kit
from mathutils import Vector
def stage(size_,lo,floating):
    sc=bpy.context.scene; kit._cycles(24); sc.cycles.use_denoising=True
    sc.view_settings.view_transform='Standard'
    w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True
    b=w.node_tree.nodes['Background']; b.inputs[0].default_value=(.72,.72,.72,1); b.inputs[1].default_value=.9
    for n,e,d,a in (('sun',1.1,(-.3,.5,-.8),30),('fill',.6,(.6,-.5,-.4),40)):
        l=bpy.data.lights.new(n,'SUN'); l.energy=e; l.angle=math.radians(a); o=bpy.data.objects.new(n,l); sc.collection.objects.link(o); o.rotation_euler=Vector(d).to_track_quat('-Z','Y').to_euler()
R._stage=stage; H.make()
V=dict(side=(-1,0,0),muzzle=(0,-1,0),other=(1,0,0),butt=(0,1,0),ref=(-1,-.3,.16))
for n in sys.argv[1].split(','):
    print(n,R.render(f'/root/work/hal/{n}.png',view=V[n],size=(1536,1536) if n in('side','other','ref') else (1024,1024),samples=24,scale=.22,floating=True,lens=120,dof=False,margin=1.08),flush=True)
