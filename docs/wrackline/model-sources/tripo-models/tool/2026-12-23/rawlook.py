"""rawlook.py GLB OUT.jpg : six views of a raw Tripo file"""
import sys; G,OUT=sys.argv[1:3]; sys.path[:0]=["/root/work/lark"]
import bpy, numpy as np
from vis import *
bpy.ops.wm.read_factory_settings(use_empty=True); bpy.ops.import_scene.gltf(filepath=G)
A=[o for o in bpy.data.objects if o.type=="MESH"]; bpy.context.view_layer.update()
P=np.concatenate([np.array([o.matrix_world@v.co for v in o.data.vertices[::37]]) if 0 else np.array([o.matrix_world@o.data.vertices[i].co for i in range(0,len(o.data.vertices),23)]) for o in A]); print("X",len(A),[len(o.data.polygons) for o in A],P.min(0).round(4),P.max(0).round(4),[m.name for o in A for m in o.data.materials])
c=(P.min(0)+P.max(0))/2; W=np.ptp(P,axis=0).max(); print("X centre",c,W)
setup(8,world=.9,sun=2.6,sdir=(-.5,.45,-.75),bg=(.62,.66,.7)); I=[]
for d in ((1,.0001,0),(-1,.0001,0),(0,1,.0001),(0,-1,.0001),(.7,-.9,.45),(-.7,.9,-.45)): I.append(shot(A,d,(900,680),tuple(c),W*1.12))
sheet(I,2,OUT,90)
