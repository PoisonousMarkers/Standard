"""Close-ups of poses: python zoom.py FILE OUT.jpg "pose:joint:dir:span;..." SIZE SAMPLES (joint may be a+b for the middle)"""
import sys; sys.path.insert(0, "/tmp/a/src")
import glbpose as G, bpy, numpy as np, rig
from PIL import Image, ImageDraw
D = dict(f=(-.45, -1, .12), b=(.5, 1, .2), l=(1, -.25, .08), r=(-1, -.25, .08), F=(0, -1, .05), t=(-.3, -1, .9), B=(0, 1, .1), fl=(.8, -1, .15), bl=(.8, 1, .15), br=(-.8, 1, .15), u=(.3, -1, -.6), T=(.2, -.3, 1), ft=(.3,-1,.9), bt=(.3,1,.9))
js, pcs, im = G.read(sys.argv[1]); S, sm = int(sys.argv[4]), int(sys.argv[5]); tiles = []; last = None
for q in sys.argv[3].split(";"):
    n, j, d, s = q.split(":")
    if n != last:
        ms = G.scene(js, im); po = G.mesh(pcs, ms, G.P[n]()); G.light(sm); last = n
        if len(sys.argv) > 6:
            import colorsys
            for i, o in enumerate([o for o in bpy.data.objects if o.type == "MESH"]):
                m = bpy.data.materials.new("p"); m.use_nodes = True; m.node_tree.nodes["Principled BSDF"].inputs[0].default_value = (*colorsys.hsv_to_rgb(i * .381 % 1, .75, .6), 1); o.data.materials.clear(); o.data.materials.append(m)
    c = np.array([float(x) for x in j.split(",")]) if "," in j else np.mean([po[a][0] @ rig.POS[a] + po[a][1] for a in j.split("+")], 0); G.shoot(f"/tmp/a/tp/_z{__import__('os').getpid()}.jpg", D[d], c, float(s), S, S)
    t = Image.open(f"/tmp/a/tp/_z{__import__('os').getpid()}.jpg").copy(); ImageDraw.Draw(t).text((8, 8), q, fill=(20, 20, 20)); tiles.append(t)
c = min(4, len(tiles)); g = Image.new("RGB", (c * S, S * -(-len(tiles) // c)))
for i, t in enumerate(tiles): g.paste(t, (i % c * S, i // c * S))
g.save(sys.argv[2], quality=90)
