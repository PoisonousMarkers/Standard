"""python look.py DESIGN VIEWS : draw pictures of a figure saved by run.py --save. A view may be NAME or NAME@span."""
import os
import pickle
import sys

sys.path.insert(0, "/tmp/a/src")
import bpy  # noqa: E402
name, views = sys.argv[1:3]
OUT = os.environ.get("OUT", "/tmp/a/out")
from wearer import *  # noqa: E402,F403
import wearer  # noqa: E402

bpy.ops.wm.open_mainfile(filepath=f"{OUT}/{name}.blend")
stage()
bpy.data.objects["fill"].visible_glossy = False      # its wide disc showed as a blob in the curved glass
for n_ in bpy.context.scene.world.node_tree.nodes:      # broad soft cloud: torn cloud looked like a stain in the curved glass
    if n_.type == "TEX_NOISE":
        n_.inputs["Scale"].default_value, n_.inputs["Detail"].default_value = 1.3, 1.0
W = pickle.load(open(f"{OUT}/{name}.views", "rb"))
sm = int(os.environ.get("SAMPLES", 14))
MUL = float(os.environ.get("MUL", 1))
for v in filter(None, views.split(",")):
    d, sz, cen, sp = W[v]
    k_ = -1 if d[1] > 0 else 1           # seen from behind, the light comes from behind the camera too
    for nm_, q_ in (("sun", (.80, .42, -.62)), ("fill", (-.7, .5, -.3)), ("rim", (-.45, -.80, -.35))):
        bpy.data.objects[nm_].rotation_euler = Vector((q_[0] * k_, q_[1] * k_, q_[2])).to_track_quat("-Z", "Y").to_euler()
    if os.environ.get("SKIP") and os.path.exists(f"{OUT}/{name}_{v}.png"):
        continue
    shot(f"{OUT}/{name}_{v}.png", d, tuple(round(q * (MUL if sp > 1.5 else min(MUL, 1.15))) for q in sz), sm if sp > 1.5 else max(12, sm * 2 // 3), cen, sp)
