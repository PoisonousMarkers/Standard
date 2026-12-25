"""Tripo's one-piece Halyard -> five closed pieces, high and low, saved in cut.blend"""
import bpy, bmesh, sys, os, numpy as np, time, math
from mathutils import Matrix
bpy.ops.wm.read_factory_settings(use_empty=True)
D,C=bpy.data,bpy.context; T0=time.time()
def say(*a): print(f"[{time.time()-T0:4.0f}s]",*a,flush=True)
bpy.ops.import_scene.gltf(filepath="/root/work/glb/h2.glb")
o=[x for x in C.selected_objects if x.type=='MESH'][0]
al=np.load("/root/work/hg/align.npz"); M=np.array(o.matrix_world)
A=np.eye(4); A[:3,:3]=np.diag(al["s"])@al["r"]; A[:3,3]=al["t"]; A[0,3]=0
o.parent=None; o.matrix_world=Matrix.Identity(4); o.data.transform(Matrix((A@M).tolist()))
bm=bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=1e-7); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(o.data); bm.free()
if "custom_normal" in o.data.attributes: o.data.attributes.remove(o.data.attributes["custom_normal"])
o.name="tripo"
dark=D.materials.new("inner"); dark.use_nodes=True
def new(name,bm):
    me=D.meshes.new(name); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free(); ob=D.objects.new(name,me); C.scene.collection.objects.link(ob); me.materials.append(dark); return ob
def box(name,lo,hi):
    bm=bmesh.new(); bmesh.ops.create_cube(bm,size=1)
    for v in bm.verts: v.co=[lo[i]+(v.co[i]+.5)*(hi[i]-lo[i]) for i in range(3)]
    return new(name,bm)
def poly(name,pts,x0,x1):
    "prism from (y,z) points"
    bm=bmesh.new(); a=[bm.verts.new((x0,y,z)) for y,z in pts]; b=[bm.verts.new((x1,y,z)) for y,z in pts]
    bm.faces.new(a); bm.faces.new(b[::-1])
    for i in range(len(pts)): j=(i+1)%len(pts); bm.faces.new((a[i],b[i],b[j],a[j]))
    return new(name,bm)
def cyl(name,r,y0,y1,z,seg,r2=None):
    bm=bmesh.new(); bmesh.ops.create_cone(bm,cap_ends=True,segments=seg,radius1=r,radius2=r2 or r,depth=1)
    m=Matrix.Translation((0,(y0+y1)/2,z))@Matrix.Rotation(math.pi/2,4,'X')
    for v in bm.verts: v.co.z*=(y1-y0); v.co=m@v.co
    return new(name,bm)
def boo(ob,cut,op):
    m=ob.modifiers.new("b","BOOLEAN"); m.operation=op; m.solver="MANIFOLD"; m.object=cut; C.view_layer.objects.active=ob; bpy.ops.object.modifier_apply(modifier="b"); return ob
def dup(ob,name):
    n=ob.copy(); n.data=ob.data.copy(); n.name=name; C.scene.collection.objects.link(n); return n
def stat(ob):
    bm=bmesh.new(); bm.from_mesh(ob.data); r=(ob.name,sum(len(f.verts)-2 for f in bm.faces),"open",sum(not e.is_manifold for e in bm.edges)); 
    v=np.array([v.co for v in bm.verts]); bm.free(); return r+(v.min(0).round(4).tolist(),v.max(0).round(4).tolist())
BORE,AXIS=.062,.1389
regions=dict(
 sight=[box("c_sight",(-.1,-.20,.1212),(.1,.16,.3))],
 barrel=[box("c_barrel",(-.1,-.60,-.0),(.1,-.3232,.2))],
 magazine=[poly("c_mag",[(.1130,-.0178),(.2130,-.0178),(.2130,-.2),(.1130,-.2)],-.1,.1)],
 bolt=[box("c_boltL",(.0262,.0185,.0625),(.1,.0415,.0775)),box("c_boltR",(-.1,.0185,.0625),(-.0262,.0415,.0775))])
hi={}
body=dup(o,"body")
for n,cs in regions.items():
    parts=[]
    for c in cs:
        parts.append(boo(dup(o,n),c,"INTERSECT")); boo(body,c,"DIFFERENCE")
    if len(parts)>1:
        bpy.ops.object.select_all(action="DESELECT"); [p.select_set(True) for p in parts]; C.view_layer.objects.active=parts[0]; bpy.ops.object.join()
    hi[n]=parts[0]; say(*stat(parts[0]))
hi["body"]=body; say(*stat(body))
for n,ob in hi.items(): ob.name=n+"_hi"
for c in [x for x in D.objects if x.name.startswith("c_")]: D.objects.remove(c)
bpy.ops.wm.save_as_mainfile(filepath="/root/work/hg/cut.blend"); say("saved")
