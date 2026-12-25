"""python render_glb.py in.glb gun out.png  -  a finished game model with the camera, light and ground of render_guns.py (2000 x 1000)."""
import sys

import bpy
from mathutils import Matrix

import guns_c as G
import real as R

src, gun, out = sys.argv[1:4]
R.begin()
before = set(bpy.data.objects)
bpy.ops.import_scene.gltf(filepath=src)
new = [o for o in bpy.data.objects if o not in before]
dg = bpy.context.evaluated_depsgraph_get()
turn, objs = Matrix.Rotation(3.141592653589793, 4, "Z"), []
for o in new:
    if o.type != "MESH" or o.name.startswith("Icosphere"):
        continue
    ev = o.evaluated_get(dg)
    me = bpy.data.meshes.new_from_object(ev, preserve_all_data_layers=True, depsgraph=dg)
    me.transform(turn @ o.matrix_world)
    q = bpy.data.objects.new("game_" + o.name, me)
    bpy.context.scene.collection.objects.link(q)
    objs.append(q)
for o in new:
    bpy.data.objects.remove(o)
R.S.parts.clear()
R.S.parts["game"] = {"objs": objs}
d = R.render(out, view=(-1, -.30, .16), size=(2000, 1000), samples=24, scale=G.GUNS[gun][4], floating=True)
print("GLB", gun, d, sum(len(f.vertices) - 2 for o in objs for f in o.data.polygons), flush=True)
