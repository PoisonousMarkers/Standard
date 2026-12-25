"""python closeup.py GUN out.png cx cy cz span [view x y z] [samples]: orthographic-like close look at one point of a gun, plain light"""
import sys, math, os
import bpy
from mathutils import Vector
import guns_c as G, real as R
g,out,cx,cy,cz,span=sys.argv[1],sys.argv[2],*map(float,sys.argv[3:7]); v=Vector(list(map(float,sys.argv[7:10])) or (-1,-.3,.16)).normalized()
R.begin()
if g in G.GUNS: G.GUNS[g][0](); wear=G.GUNS[g][4]
R.render("",scale=wear,floating=True,setup=True)
for o in bpy.data.objects:
    if o.name in("ground","stones"): o.hide_render=True
sc=bpy.context.scene; c=bpy.data.cameras.new("c"); c.lens=90; o=bpy.data.objects.new("c",c); sc.collection.objects.link(o)
o.location=Vector((cx,cy,cz))+v*span*2.6; o.rotation_euler=v.to_track_quat("Z","Y").to_euler(); c.clip_start=.001; sc.camera=o
sc.render.resolution_x,sc.render.resolution_y=900,600; sc.cycles.samples=16; sc.render.filepath=os.path.abspath(out); bpy.ops.render.render(write_still=True)
