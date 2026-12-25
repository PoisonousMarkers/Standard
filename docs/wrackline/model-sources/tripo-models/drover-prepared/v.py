"""python v.py item views size : clean pictures on plain grey, no words, one scale for all views"""
import bpy, sys, math, os
sys.path[:0] = ["/root/work/rob", "/root/work/src"]
import items, style_c as C, real as R, bpy, kit
from mathutils import Vector
C.stencil = lambda *a, **k: None
R.stencil = lambda *a, **k: None
kit.text = getattr(kit, "text")
item, views, size = sys.argv[1], sys.argv[2].split(','), int(sys.argv[3])
fn, sc_, fl = items.ITEMS[item]
fn.__globals__['stencil'] = lambda *a, **k: None
def stage(size_, lo, floating):
    sc = bpy.context.scene; kit._cycles(16); sc.cycles.use_denoising = True
    sc.view_settings.view_transform = 'Standard'; sc.view_settings.exposure = .42
    w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    b = w.node_tree.nodes['Background']; b.inputs[0].default_value = (.72, .72, .72, 1); b.inputs[1].default_value = .9
    for n, e, d, a in (('sun', 1.1, (-.3, .5, -.8), 30), ('fill', .6, (.6, -.5, -.4), 40)):
        l = bpy.data.lights.new(n, 'SUN'); l.energy = e; l.angle = math.radians(a); o = bpy.data.objects.new(n, l); sc.collection.objects.link(o); o.rotation_euler = Vector(d).to_track_quat('-Z', 'Y').to_euler()
R._stage = stage; R.begin(); fn()
V = dict(front=(0, -1, 0), left=(1, 0, 0), back=(0, 1, 0), right=(-1, 0, 0), top=(0, -.01, 1), below=(0, -.01, -1), ref=(-.62, -1, .26), rear=(.7, 1, .35), low=(-.6, -1, -.5))
for n in views:
    print(n, R.render(f'/root/work/rob/{item}_{n}.png', view=V[n], size=(size, size), samples=16, scale=sc_, floating=True, lens=120, dof=False, margin=1.08), flush=True)
