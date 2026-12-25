import bpy
from mathutils import Matrix
K,OY,OZ=1.3518,.0565,-.0318
bpy.ops.wm.open_mainfile(filepath="/root/work/hg/cut.blend")
o=bpy.data.objects["tripo"]; bpy.ops.object.select_all(action="DESELECT"); o.select_set(True); bpy.context.view_layer.objects.active=o
# Blender x,y,z -> glTF x,z,-y ; game X=-x K, Y=z K+OZ, Z=y K+OY
o.data.transform(Matrix(((-K,0,0,0),(0,-K,0,-OY),(0,0,K,OZ),(0,0,0,1)))); o.name="halyard"
for f in o.data.polygons: f.use_smooth=True
e=bpy.data.objects.new('muzzle',None); bpy.context.scene.collection.objects.link(e); e.location=(0,.552,.052); e.select_set(True)
bpy.ops.export_scene.gltf(filepath="/root/work/hg/halyard_whole.glb",use_selection=True,export_format="GLB",export_tangents=False)
