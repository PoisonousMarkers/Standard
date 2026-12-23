#!/usr/bin/env python3
"""The line gun and what goes with it: assets/models/props/line_gun, line_hook, line_anchor and line_trolley.glb.

    python3 tools/guns/export_line_gun.py [line_gun,line_hook] [--out DIR] [--samples 8]

A thrower that works with air, like the ones that carry a line to a ship: a bottle for a stock, a short wide tube, the
line on an open drum below it and a motor on the drum that winds it in. Drawn in the metres of guns_c.py (-y is
forward, z up); in the files the origin is where the view wants it:
  line_gun     that of the guns; its piece "drum" turns about its own middle
  line_hook    the point of the hook, its way in -Z; "claw" is one of four, with its hinge at its own origin
  line_anchor  the ground under it, the line leaves in -Z
  line_trolley the line, which runs along Z
"""
import json
import math
import os
import struct
import sys

import bpy  # first: the next ones come with it
import numpy as np
from mathutils import Matrix

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_guns as X  # noqa: E402
import guns_c as G  # noqa: E402
import kit  # noqa: E402
import real as R  # noqa: E402
from guns_c import BORE, bit, gap, groove, guard, hand, name, pad, pins, prism, side, tube  # noqa: E402
from real import V, actuator, beam, box, cut, disc, hose, lathe, part, ring_of, rod, screw, torus  # noqa: E402,F401
from style_c import led  # noqa: E402

R.paint("cord", "#8E8467", under="#6E6650", rough=.94, wear=.25, dust=.5, streak=.25, grain=.0014, bump=.6, rv=.05)
R.paint("lead", "#7C3325", under="#4A4744", rough=.55, wear=.8, dust=.45, streak=.5, grain=.0015, bump=.05, rv=.12)  # antifouling red
R.paint("galv", "#8B908F", under="#5E6060", rough=.55, metal=.75, wear=.4, dust=.45, streak=.55, grain=.003, bump=.12, rv=.18)

DRUM = (0, -.090, -.052)
MUZZLE = -.470


def turns(c, r0, w, n, r):
    """A layer of line on a drum about x."""
    for i in range(n):
        torus((c[0] - w / 2 + (i + .5) * w / n, c[1], c[2]), (1, 0, .0), r0, r, "cord", seg=44, rseg=7)


def gun():
    part("body")
    # The housing: valve and breech, in the same shell as the guns.
    up = [(.2150, .014), (.2150, .0820), (.1960, .0980), (-.1080, .0980), (-.1420, .0800), (-.1420, .014)]
    side("shell", up, .066, [gap(.1160), gap(-.0560)] + groove(.095, -.035, .080, .010, .033), ch=.011, deep=.013, bevel=.004)
    prism([(.208, .020), (.208, .080), (.190, .092), (-.104, .092), (-.134, .076), (-.134, .020)], .048, "graphite", bevel=.001)
    lo = [(.2150, .0135), (-.1420, .0135), (-.1500, -.0060), (-.0100, -.0100)] + G.MID + [(.1980, -.0400), (.2150, -.0340)]
    side("graphite", lo, .052, [guard()], ch=.007, deep=.010, bevel=.0035)
    hand()
    pins([(.200, .030), (.200, .076), (.130, .030), (-.070, .030), (-.126, .030), (-.126, .070)], .0328, .0044)
    name("LINE 25 M", .030, .046, .0332, .0125)
    for s in (-1, 1):
        led((s * .0332, .1720, .054), (s, 0, 0), "led_green", .0017)
    # What the drum hangs in: a cheek on each side, with a window you see the line through.
    for s in (-1, 1):
        prism([(-.0220, .006), (-.1500, .006), (-.1420, -.0420), (-.1120, -.0740), (-.0700, -.0740), (-.0340, -.0420)], .0060, "graphite", at=s * .0425, bevel=.0018)
        ring_of(screw, (s * .0455, DRUM[1], DRUM[2]), (s, 0, 0), .0175, 4, start=.6, r=.0032)
    # The motor on its right, the clutch on its left.
    actuator((-.0660, DRUM[1], DRUM[2]), (-1, 0, 0), .0340, .040, body="graphite", face="alu")
    disc((.0500, DRUM[1], DRUM[2]), (1, 0, 0), .0215, .010, "gunmetal")
    lathe([(.0125, 0), (.0150, .003), (.0150, .014), (.0125, .017), (0, .017)], (.0540, DRUM[1], DRUM[2]), (1, 0, 0), "lead", seg=12)
    hose([(-.066, DRUM[1] + .020, DRUM[2] + .030), (-.062, -.040, .000), (-.046, .010, .020), (-.036, .040, .034)], .0042)
    # The tube: ribs to keep it cool in the hand, a red collar at the mouth, and seats for the claws of the hook.
    tube(-.128, MUZZLE + .030, .0290, "gunmetal", bore=0)
    for y in (-.170, -.196, -.222, -.248, -.274):
        lathe([(.0288, 0), (.0322, .002), (.0322, .010), (.0288, .012)], (0, y, BORE), (0, -1, 0), "graphite", seg=48)
    m = kit.lathe([(.0310, 0), (.0365, .005), (.0365, .058), (.0335, .064)], (0, MUZZLE + .064, BORE), (0, -1, 0), "lead", seg=56)
    cut(m, kit.rod((0, MUZZLE + .054, BORE), (0, MUZZLE - .02, BORE), .0235, "gunmetal", seg=40),
        *[bit((.0130, .034, .120), (0, MUZZLE, BORE), "gunmetal", rot=(0, a, 0)) for a in (45, 135)], bevel=.0014)
    rod((0, MUZZLE + .060, BORE), (0, MUZZLE + .052, BORE), .0250, "polymer", seg=32)
    lathe([(.0300, 0), (.0335, .003), (.0335, .013), (.0300, .016)], (0, MUZZLE + .100, BORE), (0, -1, 0), "steel", seg=48)
    # Under it the bar with the front grip and, at the end, the rollers the line runs out over.
    side("graphite", [(-.1400, .018), (-.4180, .018), (-.4300, .010), (-.4300, .000), (-.2560, -.0040), (-.1400, -.0100)], .030, ch=.005, deep=.008, bevel=.0025)
    side("graphite", [(-.1840, .000), (-.2380, .000), (-.2330, -.0300), (-.2260, -.1040), (-.2200, -.1100), (-.1880, -.1100), (-.1820, -.1040), (-.1800, -.0300)], .036, ch=.008, deep=.011, bevel=.005)
    for s in (-1, 1):
        prism([(-.1880, -.0180), (-.2280, -.0180), (-.2200, -.0980), (-.1890, -.0980)], .0030, "grip", at=s * .0176, bevel=.001)
    for s in (-1, 1):
        prism([(-.4080, .016), (-.4080, -.0040), (-.4300, -.0240), (-.4560, -.0240), (-.4600, -.0060), (-.4420, .016)], .0045, "gunmetal", at=s * .0170, bevel=.0012)
    for z in (-.0030, -.0180):
        lathe([(.0062, -.0145), (.0040, -.005), (.0040, .005), (.0062, .0145)], (0, -.4440, z), (1, 0, 0), "brass", seg=24)
    # The line from the drum to them.
    kit.cable([(0, DRUM[1] - .058, -.040), (0, -.170, -.0165), (0, -.300, -.0085), (0, -.444, -.0105)], .0030, "cord")
    # A sight to look over: two posts and a blade.
    box((.026, .020, .010), (0, .100, .102), "graphite", bevel=.002)
    for s in (-1, 1):
        box((.0045, .010, .016), (s * .0095, .100, .113), "graphite", bevel=.0012)
    box((.012, .024, .010), (0, -.098, .100), "graphite", bevel=.002)
    box((.0032, .010, .016), (0, -.098, .111), "led_white", bevel=.0008)
    # The bottle is the stock.
    box((.040, .032, .060), (0, .226, .044), "gunmetal", bevel=.004)
    lathe([(0, 0), (.0130, 0), (.0150, .006), (.0150, .020), (.0250, .032), (.0320, .046), (.0320, .172), (.0290, .186), (.0180, .196), (0, .200)], (0, .234, .050), (0, 1, 0), "lead", seg=48)
    for y in (.300, .384):
        lathe([(.0322, 0), (.0350, .0015), (.0350, .0125), (.0322, .014)], (0, y, .050), (0, 1, 0), "graphite", seg=48)
    lathe([(.0322, 0), (.0326, 0), (.0326, .030), (.0322, .030)], (0, .328, .050), (0, 1, 0), "shell", seg=48)
    prism([(.2150, .006), (.2150, -.0240), (.2400, -.0280), (.4140, -.0600), (.4300, -.0600), (.4300, .0100), (.3900, .0160), (.3700, -.0060), (.2500, .0060)], .020, "graphite", bevel=.003)
    box((.046, .012, .128), (0, .436, .012), "graphite", bevel=.003)
    pad(.4640, -.062, .088, .050)
    # Its gauge, turned to the one who holds it, and the tap.
    lathe([(.0110, 0), (.0135, .002), (.0135, .011), (.0115, .0125)], (.0200, .2300, .062), V(.75, .60, .25), "brass", seg=28)
    q = V(.0200, .2300, .062) + V(.75, .60, .25).normalized() * .0126
    disc(q, V(.75, .60, .25), .0108, .0012, "glass", seg=28, bevel=0)
    disc((-.0260, .2260, .046), (1, 0, 0), .0065, .016, "brass")
    ring_of(lambda p, a, **k: rod(p - V(.003, 0, 0), p + V(.003, 0, 0), .0045, "brass", seg=10), (-.0350, .2260, .046), (1, 0, 0), .0110, 6)
    disc((-.0350, .2260, .046), (1, 0, 0), .0120, .005, "brass")
    hose([(-.0200, .2300, .072), (-.0360, .2000, .086), (-.0390, .1500, .088), (-.0340, .1260, .070)], .0045)

    part("drum", DRUM)
    for s in (-1, 1):
        d = kit.disc((s * .0345, DRUM[1], DRUM[2]), (1, 0, 0), .0740, .0050, "alu", seg=64, bevel=0)
        holes = [kit.disc((s * .0345, DRUM[1] + math.cos(a) * .0560, DRUM[2] + math.sin(a) * .0560), (1, 0, 0), .0095, .03, "alu", seg=20, bevel=0)
                 for a in (k * math.pi / 4 for k in range(8))]
        cut(d, *holes, bevel=.0010)
    disc((0, DRUM[1], DRUM[2]), (1, 0, 0), .0400, .064, "gunmetal")
    turns(DRUM, .0560, .062, 11, .0030)
    turns((DRUM[0], DRUM[1], DRUM[2]), .0605, .050, 9, .0030)
    disc((0, DRUM[1], DRUM[2]), (1, 0, 0), .0555, .063, "cord", bevel=0)


def hook():
    """Its point at the origin, y goes back along the shank."""
    part("hook")
    lathe([(0, 0), (.0045, .010), (.0085, .030), (.0095, .040), (.0075, .046), (.0075, .064)], (0, 0, 0), (0, 1, 0), "steel", seg=20)
    lathe([(.0110, 0), (.0150, .003), (.0165, .008), (.0165, .024), (.0130, .030)], (0, .062, 0), (0, 1, 0), "gunmetal", seg=32)
    for k in range(4):                                     # ears the claws turn in
        a = math.pi / 4 + k * math.pi / 2
        u, t = V(math.cos(a), 0, math.sin(a)), V(-math.sin(a), 0, math.cos(a))
        for s in (-1, 1):
            c = u * .0190 + t * (s * .0060) + V(0, .0750, 0)
            beam(c - u * .006, c + u * .006, (.013, .0030), (.010, .0030), "gunmetal", up=t, bevel=.0006)
        disc(u * .0210 + V(0, .0750, 0), t, .0028, .0175, "steel", seg=12, bevel=.0004)
    lathe([(.0080, 0), (.0080, .100), (.0110, .104), (.0110, .118), (.0070, .122)], (0, .090, 0), (0, 1, 0), "steel", seg=24)
    lathe([(.0082, 0), (.0100, .002), (.0100, .022), (.0082, .024)], (0, .120, 0), (0, 1, 0), "lead", seg=24)
    torus((0, .216, 0), (1, 0, 0), .0110, .0030, "steel", seg=24, rseg=8)
    # One claw: hinge at the origin, bent out and then in again, and a hard point.
    part("claw")
    P = [(.004, .000), (-.006, .012), (-.026, .024), (-.052, .027), (-.074, .017), (-.090, .000)]   # y, z
    T = [.0100, .0120, .0110, .0092, .0070, .0022]
    kit.loft([(V(0, y, z), .0044 if i < 5 else .0014, w / 2) for i, ((y, z), w) in enumerate(zip(P, T))], "gunmetal", seg=12, axis_up=(1, 0, 0), power=3.2)
    disc((0, 0, .0010), (1, 0, 0), .0062, .0085, "gunmetal", seg=20, bevel=.0008)


def loaded():
    """The gun with its hook in the mouth, claws shut, as LineGunView shows it: for the picture in the inventory."""
    gun()
    hook()
    claws = R.S.parts["claw"]["objs"]
    mouth = Matrix.Translation((0, MUZZLE - .050, BORE))
    for o in R.S.parts["hook"]["objs"]:
        o.data.transform(mouth)
    for k in range(4):
        at = mouth @ Matrix.Rotation(math.pi / 4 + k * math.pi / 2, 4, "Y") @ Matrix.Translation((0, .075, .021)) @ Matrix.Rotation(.27, 4, "X")
        for o in list(claws)[:2]:
            c = o.copy()
            c.data = o.data.copy()
            c.data.transform(at)
            kit.C.scene.collection.objects.link(c)
            R.S.parts["hook"]["objs"].append(c)
    for o in claws:
        kit.D.objects.remove(o)
    R.S.parts["claw"]["objs"] = []


def anchor():
    """Two legs brace it against the pull, a stay behind holds it down."""
    part("anchor")
    lathe([(.0230, 0), (.0230, .760), (.0260, .764), (.0260, .800), (.0230, .806)], (0, 0, .020), (0, 0, 1), "galv", seg=28)
    lathe([(.0165, 0), (.0165, .860), (.0150, .866)], (0, 0, .800), (0, 0, 1), "steel", seg=24)
    lathe([(0, -.050), (.006, -.020), (.0230, .004), (.0520, .010), (.0560, .018), (.0300, .030), (.0230, .034)], (0, 0, .004), (0, 0, 1), "galv", seg=28)
    lathe([(.0236, 0), (.0310, .004), (.0310, .034), (.0236, .038)], (0, 0, .800), (0, 0, 1), "lead", seg=28)      # the clamp, and its handle
    beam((.028, 0, .820), (.090, .012, .790), (.012, .010), (.009, .006), "lead", bevel=.002)
    for s in (-1, 1):                                      # legs, out in front
        foot = V(s * .330, -.560, .012)
        knee = V(s * .026, -.018, .980)
        mid = knee.lerp(foot, .52)
        rod(knee, mid, .0125, "galv", seg=20)
        rod(knee.lerp(foot, .48), foot + V(0, 0, .02), .0090, "steel", seg=18)
        lathe([(.0128, 0), (.0165, .003), (.0165, .036), (.0128, .040)], knee.lerp(foot, .485), foot - knee, "lead", seg=20)
        lathe([(0, 0), (.0420, .002), (.0440, .008), (.0300, .016), (.0130, .030)], (foot.x, foot.y, 0), (0, 0, 1), "rubber", seg=28)
        disc(knee, (1, 0, 0), .0150, .020, "gunmetal", seg=20)
        rod(V(s * .008, -.004, .420), knee.lerp(foot, .58), .0055, "steel", seg=12)
    box((.074, .050, .046), (0, -.012, .980), "gunmetal", bevel=.004)
    disc((0, 0, .425), (0, 0, 1), .0320, .030, "gunmetal", seg=28)
    # The stay behind it, with a turnbuckle, to a spike in the ground.
    top, low = V(0, .022, 1.610), V(0, .620, .050)
    way = (low - top).normalized()
    rod(top, low, .0032, "steel", seg=8)
    rod(top + way * 1.24, top + way * 1.40, .0100, "lead", seg=8)
    rod((0, .600, .120), (0, .640, -.120), .0100, "steel", r2=.003, seg=14)
    disc((0, .604, .100), (0, -.17, 1), .0220, .010, "galv", seg=24)
    # The head: a roller the line turns round, between two cheeks.
    for s in (-1, 1):
        prism([(-.050, 1.640), (-.056, 1.690), (-.030, 1.742), (.022, 1.742), (.040, 1.690), (.030, 1.600), (-.020, 1.600)], .0060, "lead", at=s * .0240, bevel=.002)
    lathe([(.0300, -.0190), (.0330, -.0160), (.0230, 0), (.0330, .0160), (.0300, .0190)], (0, -.010, 1.6860), (1, 0, 0), "brass", seg=36)
    disc((0, -.010, 1.6860), (1, 0, 0), .0090, .066, "steel", seg=6)
    for x in (-.012, -.005, .003, .010):
        torus((x, -.010, 1.6860), (1, 0, 0), .0290, .0036, "cord", seg=36, rseg=7)
    kit.cable([(.010, .016, 1.672), (.014, .030, 1.600), (.006, .022, 1.480), (.018, .024, 1.380), (.008, .020, 1.300)], .0034, "cord")   # its tail


def trolley():
    """Two wheels on the line, between two plates, and a bar for the hands below."""
    part("trolley")
    for y in (-.062, .062):
        lathe([(.0270, -.0120), (.0350, -.0100), (.0215, -.0020), (.0215, .0020), (.0350, .0100), (.0270, .0120)], (0, y, .0250), (1, 0, 0), "brass", seg=40)
        disc((0, y, .0250), (1, 0, 0), .0080, .046, "steel", seg=6)
    for s in (-1, 1):
        p = kit.prism([(-.108, .030), (-.090, .058), (.090, .058), (.108, .030), (.070, -.030), (.026, -.106), (-.026, -.106), (-.070, -.030)], .0060, "lead", at=s * .0180, bevel=0)
        cut(p, kit.prism([(-.036, .012), (.036, .012), (.012, -.040), (-.012, -.040)], .05, "lead", at=s * .0180, bevel=0), bevel=.0018)
        for y, z in ((-.030, .048), (.030, .048), (-.014, -.062), (.014, -.062)):
            screw((s * .0212, y, z), (s, 0, 0), .0050)
    box((.030, .034, .040), (0, 0, -.084), "gunmetal", bevel=.003)
    rod((-.205, 0, -.092), (.205, 0, -.092), .0120, "steel", seg=24)
    for s in (-1, 1):
        lathe([(.0125, 0), (.0170, .003), (.0165, .060), (.0175, .118), (.0215, .124), (.0215, .132), (.0125, .136)], (s * .072, 0, -.092), (s, 0, 0), "grip", seg=28)
        for k in range(6):
            torus((s * (.088 + k * .016), 0, -.092), (1, 0, 0), .0168, .0012, "rubber", seg=24, rseg=6)


# name: builder, what of Blender's metres is the origin, size of its picture, wear
FILES = {"line_gun": (gun, (0, 0, 0), 1024, .20), "line_hook": (hook, (0, 0, 0), 512, .10), "line_anchor": (anchor, (0, 0, 0), 512, .45), "line_trolley": (trolley, (0, 0, 0), 512, .16)}


def write(path, file, ob, order, origin, colour, rest):
    me = ob.data
    me.calc_loop_triangles()
    get = lambda src, what, n, t: (lambda a: (src.foreach_get(what, a), a)[1])(np.empty(n, t))  # noqa: E731
    co = get(me.vertices, "co", len(me.vertices) * 3, np.float32).reshape(-1, 3)
    lv = get(me.loops, "vertex_index", len(me.loops), np.int32)
    no = get(me.corner_normals, "vector", len(me.loops) * 3, np.float32).reshape(-1, 3)
    uv = get(me.uv_layers.active.data, "uv", len(me.loops) * 2, np.float32).reshape(-1, 2)
    tri = get(me.loop_triangles, "loops", len(me.loop_triangles) * 3, np.int32).reshape(-1, 3)
    face = get(me.loop_triangles, "polygon_index", len(me.loop_triangles), np.int32)
    piece = get(me.attributes["piece"].data, "value", len(me.polygons), np.int32)
    mat = get(me.polygons, "material_index", len(me.polygons), np.int32)
    lamps = np.array([m.name in X.LAMPS for m in me.materials])
    flip = lambda a: np.stack([-a[:, 0], a[:, 2], a[:, 1]], 1).astype(np.float32)  # noqa: E731  Blender's metres to the game's
    blob, views, accessors, meshes, nodes = bytearray(), [], [], [], []

    def add(a, kind, comp, target, bounds=False):
        blob.extend(b"\0" * (-len(blob) % 4))
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(a.tobytes()), "target": target})
        blob.extend(a.tobytes())
        accessors.append({"bufferView": len(views) - 1, "componentType": comp, "count": a.size if kind == "SCALAR" else len(a), "type": kind,
                          **({"min": a.min(0).tolist(), "max": a.max(0).tolist()} if bounds else {})})
        return len(accessors) - 1

    total = 0
    for index, p in enumerate(order):
        zero = np.array(R.S.parts[p]["pivot"] if p == "drum" else origin, np.float32)
        prims = []
        for glow in (False, True):
            t = tri[(piece[face] == index) & (lamps[mat[face]] == glow)]
            if not len(t):
                continue
            total += len(t)
            rows, back = np.unique(np.round(np.concatenate([co[lv[t.ravel()]] - zero, no[t.ravel()], uv[t.ravel()]], 1).astype(np.float32), 6), axis=0, return_inverse=True)
            nor = flip(rows[:, 3:6])
            nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-6)
            prims.append({"attributes": {"POSITION": add(flip(rows[:, :3]), "VEC3", 5126, 34962, True), "NORMAL": add(nor, "VEC3", 5126, 34962),
                                         "TEXCOORD_0": add(np.stack([rows[:, 6], 1 - rows[:, 7]], 1).astype(np.float32), "VEC2", 5126, 34962)},
                          "indices": add(back.reshape(-1).astype(np.uint32), "SCALAR", 5125, 34963), "material": 1 if glow else 0})
        at = flip((zero - np.array(origin, np.float32))[None])[0].tolist()
        nodes.append({"name": p, "mesh": len(meshes), "translation": at})
        meshes.append({"name": p, "primitives": prims})
    images = []
    for data in (X.picture(X.srgb(colour)), X.picture(rest)):
        blob.extend(b"\0" * (-len(blob) % 4))
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
        blob.extend(data)
        images.append({"bufferView": len(views) - 1, "mimeType": "image/jpeg"})
    blob.extend(b"\0" * (-len(blob) % 4))
    doc = {"asset": {"version": "2.0", "generator": "WRACKLINE tools/guns/export_line_gun.py"}, "scene": 0, "scenes": [{"nodes": list(range(len(nodes)))}], "nodes": nodes, "meshes": meshes,
           "accessors": accessors, "bufferViews": views, "buffers": [{"byteLength": len(blob)}], "samplers": [{"magFilter": 9729, "minFilter": 9987}], "images": images,
           "textures": [{"source": 0, "sampler": 0}, {"source": 1, "sampler": 0}],
           "materials": [{"name": "Tool", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 1}, "metallicFactor": 1, "roughnessFactor": 1}, "occlusionTexture": {"index": 1}},
                         {"name": "Lamp", "pbrMetallicRoughness": {"baseColorFactor": [.05, .4, .12, 1], "metallicFactor": 0, "roughnessFactor": .5}, "emissiveFactor": [.06, 1, .20]}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob)) + struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + bytes(blob))
    print(f"[{file}] {total} triangles, {os.path.getsize(path) / 1e6:.2f} MB", flush=True)


def main():
    out = X.arg("--out", os.path.join(X.GAME, "assets/models/props"))
    os.makedirs(out, exist_ok=True)
    for m, colour in X.SHELL.items():
        R.LIB[m]["col"] = colour
    names = [a for a in sys.argv[1:2] if not a.startswith("--")]
    for file in names[0].split(",") if names else FILES:
        build, origin, size, wear = FILES[file]
        R.begin()
        build()
        ob, order = X.join(file)
        X.unwrap(ob)
        colour, rest = X.bake(ob, wear, size, int(X.arg("--samples", 8)))
        write(os.path.join(out, file + ".glb"), file, ob, order, origin, colour, rest)


if __name__ == "__main__":
    main()
