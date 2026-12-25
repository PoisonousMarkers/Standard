"""python look.py <file.glb> <out.png> [view] [zoom] [aim]: the finished file from disk, lit simply. view, aim: tuples in the kit's space; `pose` as name=(rx,ry,rz);..."""
import sys, bpy, math
from mathutils import Vector, Euler
f, out = sys.argv[1:3]
view = eval(sys.argv[3]) if len(sys.argv) > 3 else (-.6, -1, .4)
zoom = float(sys.argv[4]) if len(sys.argv) > 4 else 1
aim = eval(sys.argv[5]) if len(sys.argv) > 5 else None
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=f)
sc = bpy.context.scene
for o in list(sc.objects):
    if o.type == "MESH" and not o.data.materials: o.hide_render = True
obs = [o for o in sc.objects if o.type == "MESH" and not o.hide_render]
# the file faces +Y in Blender; look from the kit's side
view, aim = (-view[0], -view[1], view[2]), (aim and (-aim[0], -aim[1], aim[2]))
pts = [o.matrix_world @ Vector(b) for o in obs for b in o.bound_box]
lo, hi = [Vector(f(p[i] for p in pts) for i in range(3)) for f in (min, max)]
c, R = (lo + hi) / 2, (hi - lo).length / 2
if aim: c = Vector(aim)
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam; cam.data.lens = 70
d = Vector(view).normalized(); cam.location = c + d * R * 3.4 / zoom; cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler(); cam.data.clip_start = .01
s = bpy.data.objects.new("s", bpy.data.lights.new("s", "SUN")); s.data.energy = 3.2; s.data.angle = .03; s.rotation_euler = Vector((view[0] * .3 + .5, view[1] * .5, 1.0)).to_track_quat("Z", "Y").to_euler(); sc.collection.objects.link(s)
w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (.50, .55, .60, 1)
sc.render.engine = "CYCLES"; sc.cycles.samples = 24; sc.cycles.use_denoising = True
sc.view_settings.view_transform = "AgX"
sc.render.resolution_x, sc.render.resolution_y = 1300, 950
sc.render.filepath = out; bpy.ops.render.render(write_still=True)
