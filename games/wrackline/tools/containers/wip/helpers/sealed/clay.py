import sys,importlib
sys.path[:0]=['/home/user/standard/games/wrackline/tools/containers']
import make,box as B,bpy,math
from mathutils import Vector
import importlib.util
kind=sys.argv[1];src=sys.argv[2]
sp=importlib.util.spec_from_file_location('sealed',src);m=importlib.util.module_from_spec(sp);sys.modules['sealed']=m;sp.loader.exec_module(m)
make.build(kind)
COL={}
sc=bpy.context.scene;sc.render.engine='BLENDER_WORKBENCH';s=sc.display.shading;s.light='STUDIO';s.color_type='MATERIAL';s.show_cavity=True;s.cavity_type='BOTH';s.show_shadows=True
sc.view_settings.view_transform='Standard'
for mt in bpy.data.materials:
  if mt.name in B.LIB: 
    h=B.LIB[mt.name]['col'];mt.diffuse_color=[min(1,(int(h[i:i+2],16)/255)**2.2*9) for i in(1,3,5)]+[1]
cam=bpy.data.cameras.new('c');co=bpy.data.objects.new('c',cam);sc.collection.objects.link(co);sc.camera=co
sc.render.resolution_x,sc.render.resolution_y=1000,800
from PIL import Image
views=eval(sys.argv[3]);ims=[]
for t,eye,at,lens in views:
  now=B.poses(kind,t)
  for n,p in B.S.parts.items():
    for o in p['objs']:o.matrix_world=B.pose_of(n,now);o.hide_render=n.startswith('seal') and t>.15
  co.location=Vector(eye);co.rotation_euler=(Vector(at)-Vector(eye)).to_track_quat('-Z','Y').to_euler();cam.lens=lens;cam.clip_start=.02
  sc.render.filepath='/tmp/h/sealed/_v.png';bpy.ops.render.render(write_still=True);ims.append(Image.open('/tmp/h/sealed/_v.png').convert('RGB'))
W=2;sh=Image.new('RGB',(1000*W,800*((len(ims)+1)//2)))
for i,im in enumerate(ims):sh.paste(im,(i%2*1000,i//2*800))
sh.save(sys.argv[4])
