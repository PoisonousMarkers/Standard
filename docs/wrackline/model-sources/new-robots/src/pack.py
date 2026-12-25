"""python pack.py <robot>: saves the posed robot alone as out/blend/<robot>.blend and a plain-colour GLB (parts, pivots, parents) as out/glb/<robot>.glb."""
import importlib, sys
sys.path.insert(0, __file__.rsplit("/", 1)[0])
from rk import *
r = sys.argv[1]
mod = importlib.import_module("r_" + r)
sp = mod.SPEC
begin(sp.get("floating", False), sp.get("scale", 1.))
mod.build()
P = assemble()
os.makedirs("/home/user/w/out/blend", exist_ok=True); os.makedirs("/home/user/w/out/glb", exist_ok=True)
sp["pose"](P)
C.scene.frame_set(1)
if sp.get("pose").__name__ == "launching":
    pass
bpy.ops.wm.save_as_mainfile(filepath=f"/home/user/w/out/blend/{r}.blend", check_existing=False)
# plain copy for viewers and the engine: rest pose, flat colours
for o in P.values():
    o.animation_data_clear()
    o.rotation_mode = "XYZ"
    o.rotation_euler = (0, 0, 0)
    o.location = o["rest"]
for m in D.materials:
    if m.name in LIB and m.use_nodes:
        p = LIB[m.name]
        nt = m.node_tree
        nt.nodes.clear()
        b, out = nt.nodes.new("ShaderNodeBsdfPrincipled"), nt.nodes.new("ShaderNodeOutputMaterial")
        nt.links.new(b.outputs[0], out.inputs[0])
        col = (*kit.lin(p["col"]), 1)
        b.inputs["Base Color"].default_value = col
        b.inputs["Roughness"].default_value = p.get("rough", .4)
        b.inputs["Metallic"].default_value = p.get("metal", 0.)
        if p.get("emit"):
            b.inputs["Emission Color"].default_value = col
            b.inputs["Emission Strength"].default_value = min(2., p["emit"])
for o in P.values():
    for k in list(o.keys()):
        del o[k]
bpy.ops.export_scene.gltf(filepath=f"/home/user/w/out/glb/{r}.glb", export_format="GLB", export_apply=True, export_yup=True, export_animations=False)
print("packed", r, os.path.getsize(f"/home/user/w/out/glb/{r}.glb") // 1024, "KB")
